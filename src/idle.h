#pragma once
// Power save: deep sleep when no battery has been seen for a while, in case
// the monitor is switched on by accident in a rucksack. "No battery" means no
// reading at or above minV, which also covers the INA226 not answering.
// Any battery reading, button press or serial command restarts the time.
// No Arduino code, so it is unit-tested on the host.

#include <stdint.h>

class IdleTimer {
 public:
  IdleTimer(float minV, uint32_t limitMs) : minV_(minV), limitMs_(limitMs) {}

  void reading(float busV, uint32_t nowMs) {
    if (busV >= minV_) last_ = nowMs;
  }
  void activity(uint32_t nowMs) { last_ = nowMs; }

  // Signed: an activity stamped after `now` was read is not 49 days ago.
  uint32_t idleMs(uint32_t nowMs) const {
    int32_t d = (int32_t)(nowMs - last_);
    return d > 0 ? (uint32_t)d : 0;
  }
  bool expired(uint32_t nowMs) const { return idleMs(nowMs) >= limitMs_; }
  uint32_t leftMs(uint32_t nowMs) const {
    uint32_t idle = idleMs(nowMs);
    return idle < limitMs_ ? limitMs_ - idle : 0;
  }

 private:
  float    minV_;
  uint32_t limitMs_;
  uint32_t last_ = 0;   // millis() starts at 0: power-up counts as activity
};
