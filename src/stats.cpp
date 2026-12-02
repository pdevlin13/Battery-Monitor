#include "stats.h"

#include <math.h>
#include <stdio.h>

Stats::Stats(float emaTauS, float maxGapS) : tau_(emaTauS), maxGap_(maxGapS) { reset(); }

void Stats::reset() {
  t_ = {};
  ema_ = 0.0f;
  haveLast_ = false;
  lastUs_ = 0;
  lastA_ = lastV_ = 0.0f;
}

void Stats::restore(const SessionTotals& t) {
  reset();
  t_ = t;
  // The average restarts from the first new reading; the old one is stale.
}

void Stats::merge(const SessionTotals& e) {
  if (e.readings == 0) return;
  if (t_.readings == 0) {
    t_.peakA = e.peakA;
    t_.minV = e.minV;
    t_.maxV = e.maxV;
  } else {
    if (e.peakA > t_.peakA) t_.peakA = e.peakA;
    if (e.minV < t_.minV) t_.minV = e.minV;
    if (e.maxV > t_.maxV) t_.maxV = e.maxV;
  }
  t_.mAh += e.mAh;
  t_.Wh += e.Wh;
  t_.elapsedS += e.elapsedS;
  t_.gapS += e.gapS;
  t_.readings += e.readings;
  // The running average and last reading carry on from the current session.
}

bool validTotals(const SessionTotals& t) {
  const double d[] = {t.mAh, t.Wh, t.elapsedS, t.gapS};
  for (double x : d)
    if (!isfinite(x) || x < 0) return false;
  if (t.gapS > t.elapsedS + 1.0) return false;
  if (t.readings == 0) return t.mAh == 0 && t.Wh == 0;
  if (!isfinite(t.peakA) || !isfinite(t.minV) || !isfinite(t.maxV)) return false;
  return t.minV <= t.maxV;
}

void Stats::add(float v, float a, uint32_t tUs) {
  if (t_.readings == 0) {
    t_.peakA = a;
    t_.minV = t_.maxV = v;
  } else {
    if (a > t_.peakA) t_.peakA = a;
    if (v < t_.minV) t_.minV = v;
    if (v > t_.maxV) t_.maxV = v;
  }
  t_.readings++;

  // Discharge only: charging and negative offset noise are not counted.
  float aPos = a > 0.0f ? a : 0.0f;

  if (!haveLast_) {
    ema_ = aPos;           // seed with the first reading after reset/restore
  } else {
    double dt = (uint32_t)(tUs - lastUs_) * 1e-6;  // unsigned: survives wrap
    t_.elapsedS += dt;
    if (dt <= maxGap_) {
      // Trapezoid between this reading and the last.
      float lastPos = lastA_ > 0.0f ? lastA_ : 0.0f;
      double amps  = 0.5 * (aPos + lastPos);
      double watts = 0.5 * (v * aPos + lastV_ * lastPos);
      t_.mAh += amps * dt * (1000.0 / 3600.0);
      t_.Wh  += watts * dt / 3600.0;
      // Time-based EMA, so an uneven reading rate doesn't change its speed.
      float k = 1.0f - expf(-(float)dt / tau_);
      ema_ += k * (aPos - ema_);
    } else {
      t_.gapS += dt;
    }
  }

  haveLast_ = true;
  lastUs_ = tUs;
  lastA_ = a;
  lastV_ = v;
}

float Stats::avgA() const {
  double hours = (t_.elapsedS - t_.gapS) / 3600.0;
  return hours > 0 ? (float)(t_.mAh / 1000.0 / hours) : 0.0f;
}

float Stats::emaA() const { return ema_; }

float socPct(float capacityMah, float startPct, double usedMah) {
  if (capacityMah <= 0) return 0.0f;
  double pct = (capacityMah * startPct / 100.0 - usedMah) / capacityMah * 100.0;
  if (pct < 0) pct = 0;
  if (pct > 100) pct = 100;
  return (float)pct;
}

float hoursRemaining(float capacityMah, float startPct, double usedMah, float avgA,
                     float minA, float maxH) {
  if (avgA < minA) return -1.0f;
  double left = capacityMah * startPct / 100.0 - usedMah;
  if (left <= 0) return 0.0f;
  double h = left / (avgA * 1000.0);
  return h > maxH ? -1.0f : (float)h;
}

void formatHms(uint32_t s, char* buf, size_t len) {
  snprintf(buf, len, "%02lu:%02lu:%02lu", (unsigned long)(s / 3600),
           (unsigned long)(s / 60 % 60), (unsigned long)(s % 60));
}

void formatRemaining(float hours, char* buf, size_t len) {
  if (hours < 0) { snprintf(buf, len, "--:--"); return; }
  uint32_t m = (uint32_t)(hours * 60.0f + 0.5f);
  snprintf(buf, len, "%02lu:%02lu", (unsigned long)(m / 60), (unsigned long)(m % 60));
}
