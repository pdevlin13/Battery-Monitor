#include "alarm.h"

#include <math.h>

// ---------------- VoltFilter ----------------
VoltFilter::VoltFilter(int seconds)
    : seconds_(seconds < 1 ? 1 : seconds > MAX_SECONDS ? MAX_SECONDS : seconds) {
  reset();
}

void VoltFilter::reset() {
  head_ = filled_ = 0;
  cur_ = {0, 0};
  sum_ = 0;
  n_ = 0;
  started_ = false;
}

void VoltFilter::push(const Bucket& b) {
  if (filled_ == seconds_) {   // drop the oldest second
    const Bucket& old = ring_[head_];
    sum_ -= old.sum;
    n_ -= old.n;
  } else {
    filled_++;
  }
  ring_[head_] = b;
  head_ = (head_ + 1) % seconds_;
  sum_ += b.sum;
}

void VoltFilter::add(float v, uint32_t now) {
  if (!started_) {
    started_ = true;
    start_ = now;
  }
  uint32_t elapsed = now - start_;
  if (elapsed >= (uint32_t)(seconds_ + 1) * 1000u) {
    // Silent for longer than the window: old readings no longer count.
    reset();
    started_ = true;
    start_ = now;
  } else {
    while (now - start_ >= 1000u) {
      push(cur_);
      cur_ = {0, 0};
      start_ += 1000u;
    }
  }
  cur_.sum += v;
  cur_.n++;
  n_++;
}

float VoltFilter::value() const {
  return n_ ? (float)((sum_ + cur_.sum) / n_) : 0.0f;
}

// ---------------- Alarm ----------------
Alarm::Alarm(const AlarmConfig& cfg, int filterSeconds, float absentV)
    : cfg_(cfg), filter_(filterSeconds), absentV_(absentV) {}

void Alarm::reset() {
  filter_.reset();
  warn_ = Level();
  crit_ = Level();
  noBattery_ = false;
}

void Alarm::Level::update(float v, float threshold, const AlarmConfig& c, uint32_t now) {
  if (active) {
    if (v > threshold + c.hysteresisV) {
      active = false;
      below = false;
    }
    return;
  }
  if (v < threshold) {
    if (!below) {
      below = true;
      belowSince = now;
    } else if (now - belowSince >= c.holdMs) {
      active = true;
    }
  } else {
    below = false;   // must stay below for the whole hold time
  }
}

void Alarm::add(float volts, uint32_t now) {
  if (volts < absentV_) {
    if (!noBattery_) reset();   // clears any alarm and the average
    noBattery_ = true;
    return;
  }
  noBattery_ = false;
  filter_.add(volts, now);
  float v = filter_.value();
  warn_.update(v, cfg_.warnV, cfg_, now);
  crit_.update(v, cfg_.critV, cfg_, now);
}

AlarmLevel Alarm::level() const {
  if (crit_.active) return AlarmLevel::Crit;
  if (warn_.active) return AlarmLevel::Warn;
  return AlarmLevel::None;
}

// ---------------- High-current alarm ----------------
void CurrentAlarm::reset() {
  over_ = 0;
  started_ = false;
  sum_ = 0;
  n_ = 0;
  run_ = false;
  reason_ = HighCurrent::None;
  maxA_ = 0;
}

void CurrentAlarm::add(float amps, uint32_t now) {
  float a = fabsf(amps);
  bool showing = state(now) != HighCurrent::None;
  if (!showing) { reason_ = HighCurrent::None; maxA_ = 0; }

  over_ = a > cfg_.peakA ? over_ + 1 : 0;

  // Close each whole second as it ends; a gap in the readings ends the run.
  bool contHit = false;
  if (!started_) { started_ = true; bucketStart_ = now; }
  uint32_t since = now - bucketStart_;
  if (since >= 1000u) {
    // Seconds with no readings at all (a short pause) are skipped, not counted against the run.
    bool longGap = since >= 1000u + cfg_.maxGapMs;
    bool overCont = n_ > 0 && sum_ / n_ > cfg_.contA && !longGap;
    uint32_t end = bucketStart_ + 1000u * (since / 1000u);
    if (overCont) {
      if (!run_) { run_ = true; runStart_ = bucketStart_; }
      contHit = end - runStart_ >= cfg_.contMs;
    } else {
      run_ = false;
    }
    bucketStart_ = longGap ? now : end;
    sum_ = 0;
    n_ = 0;
  }
  sum_ += a;
  n_++;

  HighCurrent hit = HighCurrent::None;
  if (contHit) hit = HighCurrent::Continuous;
  else if (over_ >= cfg_.peakReadings) hit = HighCurrent::Peak;
  if (hit != HighCurrent::None) {
    // Continuous is the more serious (heat), so it isn't downgraded to Peak.
    if (reason_ != HighCurrent::Continuous || !showing) reason_ = hit;
    until_ = now + cfg_.holdMs;
    if (a > maxA_) maxA_ = a;
  }
}

HighCurrent CurrentAlarm::state(uint32_t now) const {
  if (reason_ == HighCurrent::None || (int32_t)(now - until_) >= 0) return HighCurrent::None;
  return reason_;
}
