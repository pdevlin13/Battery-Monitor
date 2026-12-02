#include "settings.h"

#include <math.h>
#include <stdio.h>

#include "config.h"

namespace {

struct Preset { const char* name; float warnV, critV; };

// Thresholds judged on the ~10 s filtered voltage under light load.
const Preset kPresets[(int)Chemistry::Count] = {
  {"LiFePO4 4S", 12.4f, 12.0f},   // brief defaults
  {"Li-ion 3S",  10.8f, 10.2f},   // 3.6 / 3.4 V per cell
  {"SLA 12V",    12.0f, 11.7f},   // about 50 % / 20 % at light load
};

const uint32_t kCapacities[] = {500,  1000, 1500, 2000, 2500, 3000, 3500,  4000,  4500,
                                5000, 6000, 7000, 8000, 9000, 10000, 12000, 15000, 20000};
constexpr int kNumCapacities = sizeof kCapacities / sizeof kCapacities[0];

constexpr float MIN_V = 8.0f, MAX_V = 15.0f, V_STEP = 0.1f;
constexpr float MIN_SHUNT = 0.001f, MAX_SHUNT = 0.020f, SHUNT_STEP = 0.00001f;  // 0.01 mOhm
constexpr float MIN_GAIN = 0.8f, MAX_GAIN = 1.2f, GAIN_STEP = 0.001f;
constexpr float MAX_ZERO_A = 0.1f;

float clampf(float v, float lo, float hi) {
  if (!(v >= lo)) return lo;   // also NaN
  return v > hi ? hi : v;
}

// Round to the step so repeated presses don't accumulate float error.
float snap(float v, float stepSize) { return roundf(v / stepSize) * stepSize; }

int nearestCapacity(uint32_t mah) {
  int best = 0;
  for (int i = 1; i < kNumCapacities; i++) {
    uint32_t d = mah > kCapacities[i] ? mah - kCapacities[i] : kCapacities[i] - mah;
    uint32_t b = mah > kCapacities[best] ? mah - kCapacities[best] : kCapacities[best] - mah;
    if (d < b) best = i;
  }
  return best;
}

}  // namespace

Settings defaultSettings() {
  Settings s;
  s.capacityMah    = (uint32_t)DEFAULT_CAPACITY_MAH;
  s.startPct       = (uint8_t)DEFAULT_START_PCT;
  s.chemistry      = Chemistry::LiFePO4_4S;
  s.warnV          = DEFAULT_WARN_V;
  s.critV          = DEFAULT_CRIT_V;
  s.shuntOhm       = DEFAULT_SHUNT_OHM;
  s.currentGain    = DEFAULT_GAIN;
  s.zeroA          = DEFAULT_ZERO_A;
  s.voltGain       = DEFAULT_VOLT_GAIN;
  s.backlightIndex = BL_DEFAULT_INDEX;
  s.autoDim        = false;
  s.graphWindow    = DEFAULT_GRAPH_WINDOW;
  s.cellGain       = 1.0f;
  return s;
}

const char* chemistryName(Chemistry c) {
  return (int)c < (int)Chemistry::Count ? kPresets[(int)c].name : "?";
}

void applyPreset(Settings& s, Chemistry c) {
  if ((int)c >= (int)Chemistry::Count) c = Chemistry::LiFePO4_4S;
  s.chemistry = c;
  s.warnV = kPresets[(int)c].warnV;
  s.critV = kPresets[(int)c].critV;
}

bool validate(Settings& s) {
  bool ok = true;
  auto fixf = [&](float& v, float lo, float hi, float def) {
    if (!(v >= lo && v <= hi)) { v = def; ok = false; }
  };
  if (s.capacityMah < 100 || s.capacityMah > 100000) { s.capacityMah = (uint32_t)DEFAULT_CAPACITY_MAH; ok = false; }
  if (s.startPct < 1 || s.startPct > 100) { s.startPct = (uint8_t)DEFAULT_START_PCT; ok = false; }
  if ((int)s.chemistry >= (int)Chemistry::Count) { s.chemistry = Chemistry::LiFePO4_4S; ok = false; }
  fixf(s.warnV, MIN_V, MAX_V, kPresets[(int)s.chemistry].warnV);
  fixf(s.critV, MIN_V, MAX_V, kPresets[(int)s.chemistry].critV);
  if (!(s.critV < s.warnV)) { applyPreset(s, s.chemistry); ok = false; }
  fixf(s.shuntOhm, MIN_SHUNT, MAX_SHUNT, DEFAULT_SHUNT_OHM);
  fixf(s.currentGain, MIN_GAIN, MAX_GAIN, DEFAULT_GAIN);
  fixf(s.voltGain, MIN_GAIN, MAX_GAIN, DEFAULT_VOLT_GAIN);
  fixf(s.zeroA, -MAX_ZERO_A, MAX_ZERO_A, DEFAULT_ZERO_A);
  fixf(s.cellGain, MIN_GAIN, MAX_GAIN, 1.0f);
  if (s.backlightIndex >= sizeof BL_LEVELS_PCT) { s.backlightIndex = BL_DEFAULT_INDEX; ok = false; }
  if (s.graphWindow >= 3) { s.graphWindow = DEFAULT_GRAPH_WINDOW; ok = false; }
  return ok;
}

// ---------------- Menu ----------------
namespace menu {

const char* label(int item) {
  static const char* const kLabels[COUNT] = {
    "Capacity",      "Start charge", "Chemistry",     "Warning",
    "Critical",      "Shunt",        "Current gain",  "Voltage gain",
    "Zero current",  "Backlight",    "Auto-dim",      "Graph window",
  };
  return item >= 0 && item < COUNT ? kLabels[item] : "";
}

bool isAction(int item) { return item == Zero; }

void format(const Settings& s, int item, char* b, size_t n) {
  switch (item) {
    case Capacity:  snprintf(b, n, "%lu mAh", (unsigned long)s.capacityMah); break;
    case StartPct:  snprintf(b, n, "%u %%", s.startPct); break;
    case Chem:      snprintf(b, n, "%s", chemistryName(s.chemistry)); break;
    case WarnV:     snprintf(b, n, "%.1f V", s.warnV); break;
    case CritV:     snprintf(b, n, "%.1f V", s.critV); break;
    case Shunt:     snprintf(b, n, "%.2f mOhm", s.shuntOhm * 1000.0f); break;
    case Gain:      snprintf(b, n, "%.3f", s.currentGain); break;
    case VoltGain:  snprintf(b, n, "%.3f", s.voltGain); break;
    case Zero:      snprintf(b, n, "%+.1f mA", s.zeroA * 1000.0f); break;
    case Backlight: snprintf(b, n, "%u %%", BL_LEVELS_PCT[s.backlightIndex % sizeof BL_LEVELS_PCT]); break;
    case AutoDim:   snprintf(b, n, "%s", s.autoDim ? "On" : "Off"); break;
    case GraphWin: {
      static const uint8_t kMin[] = {2, 10, 30};
      snprintf(b, n, "%u min", kMin[s.graphWindow % 3]);
      break;
    }
    default: if (n) b[0] = 0;
  }
}

void step(Settings& s, int item, int dir) {
  dir = dir < 0 ? -1 : 1;
  switch (item) {
    case Capacity: {
      int i = nearestCapacity(s.capacityMah) + dir;
      if (i < 0) i = 0;
      if (i >= kNumCapacities) i = kNumCapacities - 1;
      s.capacityMah = kCapacities[i];
      break;
    }
    case StartPct: {
      int p = (int)s.startPct + 5 * dir;
      p = (p + 2) / 5 * 5;   // keep on 5 % steps
      s.startPct = (uint8_t)(p < 5 ? 5 : p > 100 ? 100 : p);
      break;
    }
    case Chem: {
      int c = ((int)s.chemistry + dir + (int)Chemistry::Count) % (int)Chemistry::Count;
      applyPreset(s, (Chemistry)c);
      break;
    }
    case WarnV:   // stays above critical
      s.warnV = clampf(snap(s.warnV + dir * V_STEP, V_STEP), s.critV + V_STEP, MAX_V);
      break;
    case CritV:   // stays below warning
      s.critV = clampf(snap(s.critV + dir * V_STEP, V_STEP), MIN_V, s.warnV - V_STEP);
      break;
    case Shunt:
      s.shuntOhm = clampf(snap(s.shuntOhm + dir * SHUNT_STEP, SHUNT_STEP), MIN_SHUNT, MAX_SHUNT);
      break;
    case Gain:
      s.currentGain = clampf(snap(s.currentGain + dir * GAIN_STEP, GAIN_STEP), MIN_GAIN, MAX_GAIN);
      break;
    case VoltGain:
      s.voltGain = clampf(snap(s.voltGain + dir * GAIN_STEP, GAIN_STEP), MIN_GAIN, MAX_GAIN);
      break;
    case Backlight: {
      int n = sizeof BL_LEVELS_PCT;
      s.backlightIndex = (uint8_t)((s.backlightIndex + dir + n) % n);
      break;
    }
    case AutoDim:
      s.autoDim = !s.autoDim;
      break;
    case GraphWin:
      s.graphWindow = (uint8_t)((s.graphWindow + dir + 3) % 3);
      break;
    default:
      break;
  }
}

}  // namespace menu
