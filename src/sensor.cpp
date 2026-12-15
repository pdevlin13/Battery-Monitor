#include "sensor.h"

#include <Arduino.h>
#include <Wire.h>

#include "config.h"
#include "ina226_math.h"

using namespace ina226;

namespace {

// 1.1 ms shunt + 1.1 ms bus, 16 averages: a new result every ~35 ms.
constexpr Avg      kAvg     = AVG_16;
constexpr ConvTime kConv    = CT_1100US;
constexpr uint16_t kConfig  = configWord(kAvg, kConv, kConv);
constexpr uint32_t kPeriodMs = conversionPeriodUs(kAvg, kConv, kConv) / 1000;
static_assert(kConfig == 0x4527, "AVG 16, 1.1 ms, continuous shunt + bus");

Calibration cal_ = {DEFAULT_SHUNT_OHM, DEFAULT_GAIN, DEFAULT_ZERO_A, DEFAULT_VOLT_GAIN};
uint16_t    calReg_ = 0;
float       lsbA_   = CURRENT_LSB_A;

SensorStats st_ = {};
bool     present_       = false;
uint32_t lastPollMs_    = 0;
uint32_t lastVerifyMs_  = 0;
uint32_t lastResultMs_  = 0;
uint32_t nextReinitMs_  = 0;

int    zeroLeft_ = 0;
double zeroSum_  = 0;

// ---------------- Raw I2C, one attempt ----------------
bool writeOnce(uint8_t reg, uint16_t v) {
  Wire.beginTransmission(INA226_ADDR);
  Wire.write(reg);
  Wire.write((uint8_t)(v >> 8));
  Wire.write((uint8_t)(v & 0xFF));
  return Wire.endTransmission() == 0;
}

bool readOnce(uint8_t reg, uint16_t& v) {
  Wire.beginTransmission(INA226_ADDR);
  Wire.write(reg);
  if (Wire.endTransmission() != 0) return false;
  if (Wire.requestFrom((int)INA226_ADDR, 2) != 2) return false;
  uint8_t hi = Wire.read();
  uint8_t lo = Wire.read();
  v = (uint16_t)(hi << 8 | lo);
  return true;
}

// ---------------- With retry ----------------
bool writeReg(uint8_t reg, uint16_t v) {
  for (int i = 0; i < I2C_TRIES; i++) {
    if (writeOnce(reg, v)) return true;
    st_.retries++;
  }
  st_.i2cErrors++;
  return false;
}

bool readReg(uint8_t reg, uint16_t& v) {
  for (int i = 0; i < I2C_TRIES; i++) {
    if (readOnce(reg, v)) return true;
    st_.retries++;
  }
  st_.i2cErrors++;
  return false;
}

// ---------------- Recovery ----------------
// If RF upsets a transfer mid-byte, the INA226 can be left holding SDA low.
// Clocking SCL until it lets go, then sending a STOP, frees the bus.
void busClear() {
  Wire.end();
  pinMode(PIN_I2C_SDA, INPUT_PULLUP);
  pinMode(PIN_I2C_SCL, OUTPUT_OPEN_DRAIN);
  digitalWrite(PIN_I2C_SCL, HIGH);
  delayMicroseconds(5);
  for (int i = 0; i < 9 && digitalRead(PIN_I2C_SDA) == LOW; i++) {
    digitalWrite(PIN_I2C_SCL, LOW);
    delayMicroseconds(5);
    digitalWrite(PIN_I2C_SCL, HIGH);
    delayMicroseconds(5);
  }
  pinMode(PIN_I2C_SDA, OUTPUT_OPEN_DRAIN);  // STOP: SDA rises while SCL high
  digitalWrite(PIN_I2C_SDA, LOW);
  delayMicroseconds(5);
  digitalWrite(PIN_I2C_SDA, HIGH);
  delayMicroseconds(5);

  Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL, I2C_FREQ_HZ);
  Wire.setTimeOut(I2C_TIMEOUT_MS);
}

// Registers can be lost to a brown-out or RF glitch. CAL = 0 would make the
// current read as zero with no I2C error, so check what's actually there.
bool verify() {
  uint16_t c, k;
  return readReg(REG_CONFIG, c) && readReg(REG_CAL, k) &&
         (c & 0x0FFF) == (kConfig & 0x0FFF) && k == calReg_;
}

bool configure() {
  uint16_t id;
  if (!readReg(REG_MFG_ID, id) || id != MFG_ID) return false;
  if (!writeReg(REG_CONFIG, kConfig) || !writeReg(REG_CAL, calReg_)) return false;
  return verify();
}

void reinit(uint32_t now) {
  st_.reinits++;
  busClear();
  present_ = configure();
  lastResultMs_ = lastVerifyMs_ = now;
  nextReinitMs_ = now + SENSOR_REINIT_BACKOFF_MS;
}

// Re-initialise at once, unless the last attempt was under
// SENSOR_REINIT_BACKOFF_MS ago; poll() then tries again when it expires.
void fail(uint32_t now) {
  present_ = false;
  if ((int32_t)(now - nextReinitMs_) >= 0) reinit(now);
}

void applyCalibration() {
  calReg_ = calValue(cal_.shuntOhm, CURRENT_LSB_A);
  lsbA_   = actualCurrentLsb(calReg_, cal_.shuntOhm);
}

}  // namespace

namespace sensor {

bool begin(const Calibration& cal) {
  cal_ = cal;
  applyCalibration();
  Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL, I2C_FREQ_HZ);
  Wire.setTimeOut(I2C_TIMEOUT_MS);
  uint32_t now = millis();
  present_ = configure();
  lastResultMs_ = lastVerifyMs_ = now;
  nextReinitMs_ = now;  // first failure re-initialises straight away
  return present_;
}

void setCalibration(const Calibration& cal) {
  bool calChanged = cal.shuntOhm != cal_.shuntOhm;
  cal_ = cal;
  applyCalibration();
  if (calChanged && present_ && !writeReg(REG_CAL, calReg_)) fail(millis());
}

const Calibration& calibration() { return cal_; }

bool poll(Reading* out) {
  uint32_t now = millis();

  if (!present_) {
    if ((int32_t)(now - nextReinitMs_) >= 0) reinit(now);
    return false;
  }
  if (now - lastPollMs_ < SENSOR_POLL_MS) return false;
  lastPollMs_ = now;

  if (now - lastVerifyMs_ >= SENSOR_VERIFY_MS) {
    lastVerifyMs_ = now;
    if (!verify()) { fail(now); return false; }
  }

  uint16_t mask;
  if (!readReg(REG_MASK, mask)) { fail(now); return false; }
  if (!(mask & MASK_CVRF)) {
    if (now - lastResultMs_ > SENSOR_STALE_MS) { st_.stale++; fail(now); }
    return false;
  }

  uint16_t rawBus, rawCur;
  if (!readReg(REG_BUS, rawBus) || !readReg(REG_CURRENT, rawCur)) { fail(now); return false; }
  uint32_t t = micros();

  float v = busVolts(rawBus, cal_.voltGain);
  if (v > 36.0f) { st_.i2cErrors++; fail(now); return false; }  // beyond the chip's range: garbage

  if (zeroLeft_ > 0) {
    zeroSum_ += currentAmps(rawCur, lsbA_);  // uncorrected
    if (--zeroLeft_ == 0) cal_.zeroA = (float)(zeroSum_ / ZERO_SAMPLES);
  }

  float i = currentAmps(rawCur, lsbA_, cal_.currentGain, cal_.zeroA);
  *out = {v, i, v * i, t};
  st_.readings++;
  lastResultMs_ = now;
  return true;
}

bool ok() { return present_ && millis() - lastResultMs_ <= SENSOR_STALE_MS; }

const SensorStats& stats() { return st_; }

void startZero() {
  zeroSum_  = 0;
  zeroLeft_ = ZERO_SAMPLES;
}

bool zeroing() { return zeroLeft_ > 0; }

void forceReinit() { reinit(millis()); }

void powerDown() {
  if (present_) writeReg(REG_CONFIG, kConfig & ~0x0007);   // MODE = 000: power-down
}

void dumpRegisters(Print& out) {
  const struct { uint8_t r; const char* n; } regs[] = {
    {REG_CONFIG, "CONFIG"}, {REG_SHUNT, "SHUNT"}, {REG_BUS, "BUS"}, {REG_POWER, "POWER"},
    {REG_CURRENT, "CURRENT"}, {REG_CAL, "CAL"}, {REG_MASK, "MASK"},
    {REG_MFG_ID, "MFG_ID"}, {REG_DIE_ID, "DIE_ID"},
  };
  for (auto& g : regs) {
    uint16_t v;
    if (readReg(g.r, v)) out.printf("  %-8s 0x%04X  %6d\n", g.n, v, (int16_t)v);
    else                 out.printf("  %-8s read failed\n", g.n);
  }
  uint16_t sh;
  if (readReg(REG_SHUNT, sh))
    out.printf("  shunt %.4f mV = %.4f A at %.5f ohm (uncorrected)\n",
               (int16_t)sh * SHUNT_LSB_V * 1000, (int16_t)sh * SHUNT_LSB_V / cal_.shuntOhm,
               cal_.shuntOhm);
  out.printf("  CAL want %u, LSB %.4f mA, period %lu ms, present %d\n", calReg_,
             lsbA_ * 1000, (unsigned long)kPeriodMs, present_);
  out.printf("  gain %.5f  zero %.5f A  vgain %.5f\n", cal_.currentGain, cal_.zeroA, cal_.voltGain);
  out.printf("  readings %lu  retries %lu  errors %lu  reinits %lu  stale %lu\n",
             (unsigned long)st_.readings, (unsigned long)st_.retries,
             (unsigned long)st_.i2cErrors, (unsigned long)st_.reinits, (unsigned long)st_.stale);
}

}  // namespace sensor
