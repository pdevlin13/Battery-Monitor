#include "cell.h"

#include <math.h>

CellMonitor::CellMonitor(const CellConfig& cfg) : cfg_(cfg) {}

void CellMonitor::add(float v, uint32_t now) {
  if (state_ == CellState::Flat) return;   // latched until reset / wake

  // No cell (HW-656 on USB reads ~0 V), or USB lifting the reading past
  // anything a LiPo gives (T-Display-S3 on USB reads ~4.6 V, cell or not).
  if (v < cfg_.presentV || v > cfg_.usbV) {
    state_ = CellState::Usb;
    seeded_ = false;
    below_ = false;
    filtered_ = v;
    return;
  }

  if (!seeded_) {
    seeded_ = true;
    filtered_ = v;
    state_ = CellState::Ok;
  } else {
    float dt = (now - lastMs_) * 0.001f;
    filtered_ += (1.0f - expf(-dt / cfg_.tauS)) * (v - filtered_);
  }
  lastMs_ = now;

  // Low warning with hysteresis.
  if (state_ == CellState::Low) {
    if (filtered_ > cfg_.warnClearV) state_ = CellState::Ok;
  } else if (filtered_ <= cfg_.warnV) {
    state_ = CellState::Low;
  }

  // Flat: must stay at or below sleepV for the whole hold time.
  if (filtered_ <= cfg_.sleepV) {
    if (!below_) {
      below_ = true;
      belowSince_ = now;
    } else if (now - belowSince_ >= cfg_.sleepHoldMs) {
      state_ = CellState::Flat;
    }
  } else {
    below_ = false;
  }
}

float CellMonitor::percent() const {
  return state_ == CellState::Usb ? 0.0f : liionPercent(filtered_);
}

float liionPercent(float v) {
  // Typical Li-ion voltage at ~100 mA load against charge.
  static const float kV[]   = {3.30f, 3.45f, 3.68f, 3.74f, 3.77f, 3.79f, 3.82f, 3.87f, 3.92f, 4.00f, 4.10f, 4.20f};
  static const float kPct[] = {0,     5,     10,    20,    30,    40,    50,    60,    70,    80,    90,    100};
  const int n = sizeof kV / sizeof kV[0];
  if (v <= kV[0]) return 0.0f;
  if (v >= kV[n - 1]) return 100.0f;
  for (int i = 1; i < n; i++)
    if (v <= kV[i]) return kPct[i - 1] + (kPct[i] - kPct[i - 1]) * (v - kV[i - 1]) / (kV[i] - kV[i - 1]);
  return 100.0f;
}
