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
  {"LiPo 3S",    10.8f, 10.5f},   // 3.6 / 3.5 V per cell: LiPo packs swell if run lower
};

constexpr float MIN_V = 8.0f, MAX_V = 15.0f, V_STEP = 0.1f;
constexpr float V_SPAN = 1.0f;   // menu: thresholds within +/-1 V of the preset
constexpr float MIN_SHUNT = 0.001f, MAX_SHUNT = 0.020f;
constexpr float MIN_GAIN = 0.8f, MAX_GAIN = 1.2f;
constexpr float MAX_ZERO_A = 0.1f;

// Round to the step so repeated presses don't accumulate float error.
float snap(float v, float stepSize) { return roundf(v / stepSize) * stepSize; }

// Next 0.1 V step up within [lo, hi], wrapping to lo.
float stepWrap(float v, float lo, float hi) {
  lo = snap(lo, V_STEP);
  hi = snap(hi, V_STEP);
  float n = snap(v, V_STEP) + V_STEP;
  return (n > hi + V_STEP / 2 || n < lo - V_STEP / 2) ? lo : snap(n, V_STEP);
}

}  // namespace

Settings defaultSettings() {
  Settings s = {};
  for (int i = 0; i < NUM_BATTERIES; i++) {
    Battery& b = s.bat[i];
    snprintf(b.name, sizeof b.name, "Bat %d", i + 1);
    b.capacityMah = (uint32_t)DEFAULT_CAPACITY_MAH;
    b.chemistry   = Chemistry::LiFePO4_4S;
    b.warnV       = DEFAULT_WARN_V;
    b.critV       = DEFAULT_CRIT_V;
  }
  s.active         = 0;
  s.startPct       = (uint8_t)DEFAULT_START_PCT;
  s.shuntOhm       = DEFAULT_SHUNT_OHM;
  s.currentGain    = DEFAULT_GAIN;
  s.zeroA          = DEFAULT_ZERO_A;
  s.voltGain       = DEFAULT_VOLT_GAIN;
  s.backlightIndex = BL_DEFAULT_INDEX;
  s.autoDim        = false;
  s.graphWindow    = DEFAULT_GRAPH_WINDOW;
  s.cellGain       = 1.0f;
  s.powerSave      = true;
  return s;
}

const char* chemistryName(Chemistry c) {
  return (int)c < (int)Chemistry::Count ? kPresets[(int)c].name : "?";
}

void presetThresholds(Chemistry c, float* warnV, float* critV) {
  if ((int)c >= (int)Chemistry::Count) c = Chemistry::LiFePO4_4S;
  *warnV = kPresets[(int)c].warnV;
  *critV = kPresets[(int)c].critV;
}

void applyPreset(Battery& b, Chemistry c) {
  if ((int)c >= (int)Chemistry::Count) c = Chemistry::LiFePO4_4S;
  b.chemistry = c;
  presetThresholds(c, &b.warnV, &b.critV);
}

bool validName(const char* n) {
  size_t len = 0;
  for (; len < BATTERY_NAME_LEN && n[len]; len++)
    if (n[len] < 0x20 || n[len] > 0x7E) return false;
  return len >= 1 && len < BATTERY_NAME_LEN;
}

bool validate(Settings& s) {
  bool ok = true;
  auto fixf = [&](float& v, float lo, float hi, float def) {
    if (!(v >= lo && v <= hi)) { v = def; ok = false; }
  };
  for (int i = 0; i < NUM_BATTERIES; i++) {
    Battery& b = s.bat[i];
    b.name[BATTERY_NAME_LEN - 1] = 0;
    if (!validName(b.name)) { snprintf(b.name, sizeof b.name, "Bat %d", i + 1); ok = false; }
    if (b.capacityMah < 100 || b.capacityMah > 100000) { b.capacityMah = (uint32_t)DEFAULT_CAPACITY_MAH; ok = false; }
    if ((int)b.chemistry >= (int)Chemistry::Count) { b.chemistry = Chemistry::LiFePO4_4S; ok = false; }
    fixf(b.warnV, MIN_V, MAX_V, kPresets[(int)b.chemistry].warnV);
    fixf(b.critV, MIN_V, MAX_V, kPresets[(int)b.chemistry].critV);
    if (!(b.critV < b.warnV)) { applyPreset(b, b.chemistry); ok = false; }
  }
  if (s.active >= NUM_BATTERIES) { s.active = 0; ok = false; }
  if (s.startPct < 1 || s.startPct > 100) { s.startPct = (uint8_t)DEFAULT_START_PCT; ok = false; }
  fixf(s.shuntOhm, MIN_SHUNT, MAX_SHUNT, DEFAULT_SHUNT_OHM);
  fixf(s.currentGain, MIN_GAIN, MAX_GAIN, DEFAULT_GAIN);
  fixf(s.voltGain, MIN_GAIN, MAX_GAIN, DEFAULT_VOLT_GAIN);
  fixf(s.zeroA, -MAX_ZERO_A, MAX_ZERO_A, DEFAULT_ZERO_A);
  fixf(s.cellGain, MIN_GAIN, MAX_GAIN, 1.0f);
  if (s.backlightIndex >= sizeof BL_LEVELS_PCT) { s.backlightIndex = BL_DEFAULT_INDEX; ok = false; }
  if (s.graphWindow >= 3) { s.graphWindow = DEFAULT_GRAPH_WINDOW; ok = false; }
  return ok;
}

bool gainInRange(float g) { return g >= MIN_GAIN && g <= MAX_GAIN; }  // false for NaN

// ---------------- Menu ----------------
namespace menu {

const uint32_t CAPACITIES[] = {1000, 1500, 2000, 2500, 3000, 4000, 5000, 6000, 8000, 10000};
const int NUM_CAPACITIES = sizeof CAPACITIES / sizeof CAPACITIES[0];

const char* label(int item) {
  static const char* const kLabels[COUNT] = {
    "Battery", "Backlight", "Graph window", "Capacity", "Start charge", "Chemistry",
    "Warning",   "Critical",     "Auto-dim", "Power save", "Reset session", "Exit",
  };
  return item >= 0 && item < COUNT ? kLabels[item] : "";
}

bool isAction(int item) { return item == Reset || item == Exit; }

void format(const Settings& s, int item, char* b, size_t n) {
  switch (item) {
    case Backlight: snprintf(b, n, "%u %%", BL_LEVELS_PCT[s.backlightIndex % sizeof BL_LEVELS_PCT]); break;
    case GraphWin: {
      static const uint8_t kMin[] = {2, 10, 30};
      snprintf(b, n, "%u min", kMin[s.graphWindow % 3]);
      break;
    }
    case BatteryItem: snprintf(b, n, "%u: %s", s.active % NUM_BATTERIES + 1, activeBattery(s).name); break;
    case Capacity:  snprintf(b, n, "%lu mAh", (unsigned long)activeBattery(s).capacityMah); break;
    case StartPct:  snprintf(b, n, "%u %%", s.startPct); break;
    case Chem:      snprintf(b, n, "%s", chemistryName(activeBattery(s).chemistry)); break;
    case WarnV:     snprintf(b, n, "%.1f V", activeBattery(s).warnV); break;
    case CritV:     snprintf(b, n, "%.1f V", activeBattery(s).critV); break;
    case AutoDim:   snprintf(b, n, "%s", s.autoDim ? "On" : "Off"); break;
    case PowerSave: snprintf(b, n, "%s", s.powerSave ? "On" : "Off"); break;
    default: if (n) b[0] = 0;
  }
}

void step(Settings& s, int item) {
  Battery& bat = activeBattery(s);
  switch (item) {
    case BatteryItem:
      s.active = (uint8_t)((s.active + 1) % NUM_BATTERIES);
      break;
    case Backlight:
      s.backlightIndex = (uint8_t)((s.backlightIndex + 1) % sizeof BL_LEVELS_PCT);
      break;
    case GraphWin:
      s.graphWindow = (uint8_t)((s.graphWindow + 1) % 3);
      break;
    case Capacity: {   // next listed value above; a value set by serial joins the list there
      int i = 0;
      while (i < NUM_CAPACITIES && CAPACITIES[i] <= bat.capacityMah) i++;
      bat.capacityMah = CAPACITIES[i < NUM_CAPACITIES ? i : 0];
      break;
    }
    case StartPct: {   // 10 % steps, 10-100, wrapping
      int p = ((int)s.startPct / 10 + 1) * 10;
      s.startPct = (uint8_t)(p > 100 ? 10 : p);
      break;
    }
    case Chem:
      applyPreset(bat, (Chemistry)(((int)bat.chemistry + 1) % (int)Chemistry::Count));
      break;
    case WarnV: {      // stays above critical
      const Preset& p = kPresets[(int)bat.chemistry];
      float lo = fmaxf(p.warnV - V_SPAN, bat.critV + V_STEP);
      bat.warnV = stepWrap(bat.warnV, lo, fmaxf(p.warnV + V_SPAN, lo));
      break;
    }
    case CritV: {      // stays below warning
      const Preset& p = kPresets[(int)bat.chemistry];
      float hi = fminf(p.critV + V_SPAN, bat.warnV - V_STEP);
      bat.critV = stepWrap(bat.critV, fminf(p.critV - V_SPAN, hi), hi);
      break;
    }
    case AutoDim:
      s.autoDim = !s.autoDim;
      break;
    case PowerSave:
      s.powerSave = !s.powerSave;
      break;
    default:
      break;
  }
}

}  // namespace menu
