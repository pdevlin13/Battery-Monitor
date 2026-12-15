#pragma once
// INA226 driver: configuration, calibration, reads and I2C error recovery.
//
// Call sensor::poll() on every loop pass. It never blocks for long: each I2C
// transfer is bounded by I2C_TIMEOUT_MS, and a lost device is re-initialised
// in the background with a back-off.

#include <stdint.h>

class Print;

struct Calibration {
  float shuntOhm;     // nominal 0.005
  float currentGain;  // multimeter A / displayed A
  float zeroA;        // no-load offset, subtracted before the gain
  float voltGain;     // multimeter V / displayed V
};

struct Reading {
  float    busV;      // voltage the radio sees (IN- side of the shunt)
  float    currentA;  // positive = discharge into the radio
  float    powerW;    // busV * currentA, after corrections
  uint32_t tUs;       // micros() when read; subtract as uint32_t (wraps at ~71 min)
};

struct SensorStats {
  uint32_t readings;   // good readings since boot
  uint32_t retries;    // failed I2C attempts that were retried
  uint32_t i2cErrors;  // transfers that failed after all retries
  uint32_t reinits;    // re-initialisation attempts
  uint32_t stale;      // times no new result arrived in time
};

namespace sensor {

bool begin(const Calibration& cal);
void setCalibration(const Calibration& cal);
const Calibration& calibration();

// Returns true and fills *out when a new result has been read.
bool poll(Reading* out);

// Device configured and results arriving on time.
bool ok();
const SensorStats& stats();

// Measure the no-load offset over the next ZERO_SAMPLES readings.
// Disconnect the load first. zeroing() is true until it finishes.
void startZero();
bool zeroing();

void forceReinit();
// Before deep sleep: stop converting (about 0.33 mA saved). begin() at
// the next power-up configures it again.
void powerDown();
void dumpRegisters(Print& out);

}  // namespace sensor
