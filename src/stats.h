#pragma once
// Session statistics: coulomb counting, energy, peaks, averages, state of
// charge and time remaining. No Arduino or display code, so it can be
// unit-tested on the host (pio test -e native).

#include <stddef.h>
#include <stdint.h>

// Everything needed to resume a session; plain data so it can be saved as-is.
struct SessionTotals {
  double   mAh;        // discharge only
  double   Wh;
  double   elapsedS;   // session time, including any sensor gaps
  double   gapS;       // time not integrated because readings stopped
  float    peakA;
  float    minV;       // instantaneous, so includes TX sag
  float    maxV;
  uint32_t readings;   // 0 = no readings yet (peak/min/max not valid)
};

class Stats {
 public:
  // emaTauS: time constant of the current average used for time remaining.
  // maxGapS: longer gaps between readings are timed but not integrated.
  explicit Stats(float emaTauS = 600.0f, float maxGapS = 1.0f);

  void reset();
  void restore(const SessionTotals& t);   // replace the totals outright
  // Power-up "Resume": add an earlier saved session to what has been counted
  // since power-up, so readings taken while the prompt was up still count.
  void merge(const SessionTotals& earlier);

  // Call with every sensor reading. tUs is micros(); wrap-around is handled.
  void add(float volts, float amps, uint32_t tUs);

  const SessionTotals& totals() const { return t_; }
  float avgA() const;   // session average: charge / time
  float emaA() const;   // ~10 min moving average, for time remaining

 private:
  SessionTotals t_;
  float    tau_, maxGap_;
  float    ema_;
  bool     haveLast_;
  uint32_t lastUs_;
  float    lastA_, lastV_;
};

// Saved totals look sane (finite, not negative, min <= max). Used to reject
// a damaged record before offering to resume it.
bool validTotals(const SessionTotals& t);

// SoC % = (capacity x start % - used) / capacity, clamped to 0-100.
float socPct(float capacityMah, float startPct, double usedMah);

// Hours left at the averaged current, or a negative value when unknown
// (average below minA, or estimate above maxH).
float hoursRemaining(float capacityMah, float startPct, double usedMah, float avgA,
                     float minA = 0.05f, float maxH = 99.0f);

// "hh:mm:ss"; hours keep counting past 99.
void formatHms(uint32_t seconds, char* buf, size_t len);
// "hh:mm", or "--:--" when hours < 0 (unknown).
void formatRemaining(float hours, char* buf, size_t len);
