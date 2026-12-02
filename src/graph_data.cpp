#include "graph_data.h"

namespace {
const TracePoint kEmpty = {0, 0, 0, 0, 0, 0, 0};
}

Trace::Trace(uint32_t intervalMs) : interval_(intervalMs) { reset(); }

void Trace::reset() {
  head_ = count_ = 0;
  cur_ = kEmpty;
  vSum_ = aSum_ = 0;
  started_ = false;
}

const TracePoint& Trace::at(int i) const {
  int idx = (head_ - count_ + i + CAPACITY) % CAPACITY;
  return buf_[idx];
}

void Trace::close() {
  if (cur_.n) {
    cur_.vMean = (float)(vSum_ / cur_.n);
    cur_.aMean = (float)(aSum_ / cur_.n);
  }
  buf_[head_] = cur_;
  head_ = (head_ + 1) % CAPACITY;
  if (count_ < CAPACITY) count_++;
  cur_ = kEmpty;
  vSum_ = aSum_ = 0;
}

void Trace::tick(uint32_t now) {
  if (!started_) return;
  // After a very long gap (e.g. deep sleep), the whole window is gaps.
  if (now - start_ >= (uint32_t)(CAPACITY + 1) * interval_) {
    reset();
    for (int i = 0; i < CAPACITY; i++) close();
    started_ = true;
    start_ = now - (now - start_) % interval_;
    return;
  }
  while (now - start_ >= interval_) {
    close();
    start_ += interval_;
  }
}

void Trace::add(float v, float a, uint32_t now) {
  if (!started_) {
    started_ = true;
    start_ = now;
  }
  tick(now);
  if (cur_.n == 0) {
    cur_.vMin = cur_.vMax = v;
    cur_.aMin = cur_.aMax = a;
  } else {
    if (v < cur_.vMin) cur_.vMin = v;
    if (v > cur_.vMax) cur_.vMax = v;
    if (a < cur_.aMin) cur_.aMin = a;
    if (a > cur_.aMax) cur_.aMax = a;
  }
  if (cur_.n < UINT16_MAX) cur_.n++;
  vSum_ += v;
  aSum_ += a;
  // Keep the mean of the partial point usable for live drawing.
  cur_.vMean = (float)(vSum_ / cur_.n);
  cur_.aMean = (float)(aSum_ / cur_.n);
}

// ---------------- GraphHistory ----------------
constexpr uint8_t GraphHistory::WINDOW_MIN[];

GraphHistory::GraphHistory() {
  for (int w = 0; w < WINDOWS; w++)
    traces_[w] = Trace((uint32_t)WINDOW_MIN[w] * 60000u / Trace::CAPACITY);
}

void GraphHistory::add(float v, float a, uint32_t now) {
  for (auto& t : traces_) t.add(v, a, now);
}

void GraphHistory::tick(uint32_t now) {
  for (auto& t : traces_) t.tick(now);
}

void GraphHistory::reset() {
  for (auto& t : traces_) t.reset();
}

// ---------------- Axis ranges ----------------
namespace {
// Visit every point with data, including the interval in progress.
template <typename F>
bool forEachPoint(const Trace& t, F f) {
  bool any = false;
  for (int i = 0; i < t.count(); i++)
    if (t.at(i).n) { f(t.at(i)); any = true; }
  if (t.partial().n) { f(t.partial()); any = true; }
  return any;
}
}  // namespace

AxisRange voltRange(const Trace& t, float minSpan) {
  AxisRange r = {false, 1e9f, -1e9f, 0, 0};
  r.valid = forEachPoint(t, [&](const TracePoint& p) {
    if (p.vMin < r.dataMin) r.dataMin = p.vMin;
    if (p.vMax > r.dataMax) r.dataMax = p.vMax;
  });
  if (!r.valid) return {false, 0, 0, 0, 1};
  float span = r.dataMax - r.dataMin;
  if (span < minSpan) span = minSpan;
  float mid = 0.5f * (r.dataMin + r.dataMax);
  r.lo = mid - 0.55f * span;   // 5 % padding top and bottom
  r.hi = mid + 0.55f * span;
  return r;
}

AxisRange ampRange(const Trace& t, float minSpan) {
  AxisRange r = {false, 1e9f, -1e9f, 0, 0};
  r.valid = forEachPoint(t, [&](const TracePoint& p) {
    if (p.aMin < r.dataMin) r.dataMin = p.aMin;
    if (p.aMax > r.dataMax) r.dataMax = p.aMax;
  });
  if (!r.valid) return {false, 0, 0, 0, minSpan};
  r.lo = r.dataMin < 0 ? r.dataMin * 1.05f : 0.0f;
  float top = r.dataMax > 0 ? r.dataMax : 0.0f;
  if (top - r.lo < minSpan) top = r.lo + minSpan;
  r.hi = top + 0.05f * (top - r.lo);
  return r;
}
