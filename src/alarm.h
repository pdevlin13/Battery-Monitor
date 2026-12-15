#pragma once
// Low-voltage alarm logic. No Arduino or display code, so it can be
// unit-tested on the host (pio test -e native).
//
// The voltage is judged on a ~10 s moving average so transmit sag doesn't
// trigger it. A level is raised only after the filtered voltage has stayed
// below its threshold for holdMs, and clears only above threshold +
// hysteresis.
//
// Readings below absentV mean no battery is connected: no alarm, and the
// average starts again from the battery's own voltage when one is connected,
// so the 0 V readings can't raise a false alarm on reconnecting.

#include <stdint.h>

enum class AlarmLevel : uint8_t { None, Warn, Crit };

// Moving average over the last `seconds` whole seconds plus the second in
// progress. Each reading counts equally; at the INA226's steady ~28/s that
// is a time average.
class VoltFilter {
 public:
  static constexpr int MAX_SECONDS = 30;
  explicit VoltFilter(int seconds = 10);

  void reset();
  void add(float volts, uint32_t nowMs);
  bool valid() const { return n_ > 0; }
  float value() const;

 private:
  struct Bucket { double sum; uint32_t n; };
  Bucket   ring_[MAX_SECONDS];
  int      seconds_, head_ = 0, filled_ = 0;
  Bucket   cur_ = {0, 0};
  double   sum_ = 0;     // over ring_ (not cur_)
  uint32_t n_ = 0;       // readings over ring_ and cur_
  uint32_t start_ = 0;
  bool     started_ = false;

  void push(const Bucket& b);
};

struct AlarmConfig {
  float    warnV;
  float    critV;
  float    hysteresisV;
  uint32_t holdMs;
};

class Alarm {
 public:
  explicit Alarm(const AlarmConfig& cfg, int filterSeconds = 10, float absentV = 0.0f);

  void setConfig(const AlarmConfig& cfg) { cfg_ = cfg; }
  const AlarmConfig& config() const { return cfg_; }
  void reset();

  // Every sensor reading: instantaneous volts and millis().
  void add(float volts, uint32_t nowMs);

  AlarmLevel level() const;
  bool  noBattery() const { return noBattery_; }
  bool  filteredValid() const { return filter_.valid(); }
  float filteredV() const { return filter_.value(); }

 private:
  // One threshold with its 5 s hold and hysteresis.
  struct Level {
    bool     active = false;
    bool     below = false;
    uint32_t belowSince = 0;
    void update(float v, float threshold, const AlarmConfig& c, uint32_t now);
  };

  AlarmConfig cfg_;
  VoltFilter  filter_;
  Level       warn_, crit_;
  float       absentV_;
  bool        noBattery_ = false;
};
