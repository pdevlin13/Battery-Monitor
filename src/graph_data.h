#pragma once
// History for the Graph screen. No Arduino or display code, so it can be
// unit-tested on the host (pio test -e native).
//
// A Trace keeps the last CAPACITY points for one time window. Each point
// summarises every reading in its interval (min, max, mean of V and A), so a
// 2 s transmit burst still shows as a peak in a 15 s point. An interval with
// no readings is stored as a gap (n == 0) so the time axis stays honest.

#include <stdint.h>

struct TracePoint {
  float    vMin, vMax, vMean;
  float    aMin, aMax, aMean;
  uint16_t n;   // readings in the interval; 0 = gap
};

class Trace {
 public:
  static constexpr int CAPACITY = 120;   // 2 min at 1 s, as in the brief

  explicit Trace(uint32_t intervalMs = 1000);

  void reset();
  void add(float volts, float amps, uint32_t nowMs);
  void tick(uint32_t nowMs);   // closes intervals that passed with no readings

  int count() const { return count_; }            // completed points
  const TracePoint& at(int i) const;              // 0 = oldest
  const TracePoint& partial() const { return cur_; }  // interval in progress
  uint32_t intervalMs() const { return interval_; }

 private:
  void close();

  TracePoint buf_[CAPACITY];
  int        head_ = 0, count_ = 0;   // head_ = next slot to write
  TracePoint cur_;
  double     vSum_ = 0, aSum_ = 0;
  uint32_t   interval_;
  uint32_t   start_ = 0;              // start of the interval in progress
  bool       started_ = false;
};

// The three selectable windows, all recorded at once.
class GraphHistory {
 public:
  static constexpr int WINDOWS = 3;
  static constexpr uint8_t WINDOW_MIN[WINDOWS] = {2, 10, 30};

  GraphHistory();
  void add(float volts, float amps, uint32_t nowMs);
  void tick(uint32_t nowMs);
  void reset();
  const Trace& trace(int window) const { return traces_[window]; }

 private:
  Trace traces_[WINDOWS];
};

struct AxisRange {
  bool  valid;          // false when there is no data at all
  float dataMin, dataMax;  // for the min/max labels
  float lo, hi;         // padded range for the plot
};

// Voltage: centred on the data, at least minSpan tall.
// Current: always includes 0, at least minSpan tall.
AxisRange voltRange(const Trace& t, float minSpan = 0.2f);
AxisRange ampRange(const Trace& t, float minSpan = 0.5f);
