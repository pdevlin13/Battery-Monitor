#include "alarm.h"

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
