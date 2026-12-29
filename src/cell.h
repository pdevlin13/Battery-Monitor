#pragma once
// Monitor cell (the ESP32's own Li-ion) state logic. No Arduino code, so it
// can be unit-tested on the host; ADC reads and deep sleep are in power.cpp.

#include <stdint.h>

enum class CellState : uint8_t {
  Usb,   // no cell reading, or a reading only USB can give: never sleeps
  Ok,
  Low,   // at or below warnV; clears above warnClearV
  Flat,  // at or below sleepV for sleepHoldMs: save and deep sleep (latched)
};

struct CellConfig {
  float    presentV;     // below this the cell is absent (USB power)
  float    usbV;         // above this it's USB, not a cell (no LiPo reads it)
  float    warnV;
  float    warnClearV;
  float    sleepV;
  uint32_t sleepHoldMs;
  float    tauS;         // smoothing time constant
};

class CellMonitor {
 public:
  explicit CellMonitor(const CellConfig& cfg);

  // Cell voltage (already scaled for the divider and calibration).
  void add(float volts, uint32_t nowMs);

  CellState state() const { return state_; }
  float volts() const { return filtered_; }
  float percent() const;

 private:
  CellConfig cfg_;
  CellState  state_ = CellState::Usb;
  bool       seeded_ = false;
  float      filtered_ = 0;
  uint32_t   lastMs_ = 0;
  bool       below_ = false;
  uint32_t   belowSince_ = 0;
};

// Approximate Li-ion state of charge from voltage under light load.
float liionPercent(float volts);
