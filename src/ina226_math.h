#pragma once
// INA226 register map and conversion maths. No Arduino code here, so it can
// be unit-tested on the host (pio test -e native).

#include <stdint.h>
#include <math.h>

namespace ina226 {

// Registers (datasheet SBOS547, section 7.6)
constexpr uint8_t REG_CONFIG  = 0x00;
constexpr uint8_t REG_SHUNT   = 0x01;  // signed, 2.5 uV LSB
constexpr uint8_t REG_BUS     = 0x02;  // unsigned, 1.25 mV LSB
constexpr uint8_t REG_POWER   = 0x03;
constexpr uint8_t REG_CURRENT = 0x04;  // signed, current LSB set by CAL
constexpr uint8_t REG_CAL     = 0x05;
constexpr uint8_t REG_MASK    = 0x06;  // Mask/Enable; reading it clears CVRF
constexpr uint8_t REG_MFG_ID  = 0xFE;
constexpr uint8_t REG_DIE_ID  = 0xFF;

constexpr uint16_t MFG_ID    = 0x5449;  // "TI"
constexpr uint16_t MASK_CVRF = 0x0008;  // conversion ready flag

constexpr float BUS_LSB_V   = 0.00125f;
constexpr float SHUNT_LSB_V = 0.0000025f;

enum Avg : uint16_t { AVG_1, AVG_4, AVG_16, AVG_64, AVG_128, AVG_256, AVG_512, AVG_1024 };
enum ConvTime : uint16_t { CT_140US, CT_204US, CT_332US, CT_588US, CT_1100US, CT_2116US, CT_4156US, CT_8244US };
constexpr uint16_t MODE_SHUNT_BUS_CONT = 7;

constexpr uint16_t AVG_COUNT[]  = {1, 4, 16, 64, 128, 256, 512, 1024};
constexpr uint16_t CONV_US[]    = {140, 204, 332, 588, 1100, 2116, 4156, 8244};

// Bit 14 is reserved and reads as 1, so it is set here to keep read-back equal.
constexpr uint16_t configWord(Avg avg, ConvTime busCt, ConvTime shuntCt,
                              uint16_t mode = MODE_SHUNT_BUS_CONT) {
  return 0x4000 | (uint16_t)(avg << 9) | (uint16_t)(busCt << 6) |
         (uint16_t)(shuntCt << 3) | mode;
}

// Time between new results in continuous shunt + bus mode.
constexpr uint32_t conversionPeriodUs(Avg avg, ConvTime busCt, ConvTime shuntCt) {
  return (uint32_t)AVG_COUNT[avg] * (CONV_US[busCt] + CONV_US[shuntCt]);
}

// CAL = 0.00512 / (I_LSB * R_shunt), rounded and kept in the 15-bit field.
inline uint16_t calValue(float shuntOhm, float currentLsbA) {
  float c = 0.00512f / (currentLsbA * shuntOhm);
  if (!(c >= 1.0f)) return 1;  // also catches NaN
  if (c > 32767.0f) return 32767;
  return (uint16_t)lroundf(c);
}

// The current LSB actually achieved once CAL has been rounded.
inline float actualCurrentLsb(uint16_t cal, float shuntOhm) {
  return 0.00512f / ((float)cal * shuntOhm);
}

inline float busVolts(uint16_t raw, float voltGain = 1.0f) {
  return (float)raw * BUS_LSB_V * voltGain;
}

// Current in amps from the CURRENT register: the no-load offset is removed
// first, then the gain applied, so changing the gain keeps the zero valid.
inline float currentAmps(uint16_t raw, float lsbA, float gain = 1.0f, float zeroA = 0.0f) {
  return ((float)(int16_t)raw * lsbA - zeroA) * gain;
}

// New gain so that a reading shown with oldGain matches the meter.
inline float gainToMatch(float oldGain, float shown, float meter) {
  return oldGain * meter / shown;
}

}  // namespace ina226
