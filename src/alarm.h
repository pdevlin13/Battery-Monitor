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

// ---------------- High-current alarm ----------------
// Over the monitor's own rating (10 A peak, 8 A continuous): an amber banner.
// Peak: peakReadings readings in a row over peakA (two 35 ms readings, so a
// single plug-in inrush spike doesn't count). Continuous: every whole-second
// average over contA for contMs, so a steady FM over counts but bursty SSB
// (short peaks over 8 A, a much lower average) doesn't, and a reading
// jittering around 8 A doesn't keep restarting the time. A gap in the
// readings shorter than maxGapMs (the main loop pauses for about a second
// at each 60 s save) doesn't end the run; a longer one does. Either way the banner stays for holdMs after the current is
// back within the limit, so a short peak is still seen. Judged on the size of
// the current, so heavy charging through the monitor counts too.

enum class HighCurrent : uint8_t { None, Peak, Continuous };

struct CurrentAlarmConfig {
  float    peakA;
  int      peakReadings;
  float    contA;
  uint32_t contMs;
  uint32_t holdMs;
  uint32_t maxGapMs;
};

class CurrentAlarm {
 public:
  explicit CurrentAlarm(const CurrentAlarmConfig& cfg) : cfg_(cfg) {}

  void reset();
  // Every sensor reading: amps and millis().
  void add(float amps, uint32_t nowMs);

  // None once holdMs has passed since the condition last held.
  HighCurrent state(uint32_t nowMs) const;
  // Largest current since the banner was raised (for the banner text).
  float maxA() const { return maxA_; }

 private:
  CurrentAlarmConfig cfg_;
  int         over_ = 0;            // readings in a row over peakA
  bool        started_ = false;     // the current 1 s bucket has begun
  uint32_t    bucketStart_ = 0;
  double      sum_ = 0;             // |amps| in the current second
  uint32_t    n_ = 0;
  bool        run_ = false;         // every whole second so far averaged over contA
  uint32_t    runStart_ = 0;
  HighCurrent reason_ = HighCurrent::None;
  uint32_t    until_ = 0;           // shown until this time
  float       maxA_ = 0;
};
