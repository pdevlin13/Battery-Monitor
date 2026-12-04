#pragma once
// User settings: defaults, chemistry presets, validation and the Settings
// menu's items. No Arduino code here, so it can be unit-tested on the host;
// NVS load/save is in settings_nvs.cpp.

#include <stddef.h>
#include <stdint.h>

enum class Chemistry : uint8_t { LiFePO4_4S, LiIon_3S, SLA_12V, Count };

struct Settings {
  uint32_t  capacityMah;
  uint8_t   startPct;
  Chemistry chemistry;
  float     warnV, critV;
  float     shuntOhm, currentGain, zeroA, voltGain;
  uint8_t   backlightIndex;   // into BL_LEVELS_PCT
  bool      autoDim;
  uint8_t   graphWindow;      // into GraphHistory::WINDOW_MIN
  float     cellGain;         // monitor cell divider correction (serial calCell)
};

Settings defaultSettings();
const char* chemistryName(Chemistry c);

// Sets the alarm thresholds for the chemistry.
void applyPreset(Settings& s, Chemistry c);

// Repairs anything out of range (e.g. from a corrupt record). Returns true
// if nothing needed fixing.
bool validate(Settings& s);

// ---------------- Menu ----------------
// The single-button menu. Each press steps a value up and wraps at the end;
// precise calibration (shunt, gains, zero) is by serial command only.
namespace menu {

enum Item : uint8_t {
  Backlight, GraphWin, Capacity, StartPct, Chem, WarnV, CritV, AutoDim, Reset, Exit, COUNT
};

const char* label(int item);
// The value as shown; empty for the actions (Reset, Exit).
void format(const Settings& s, int item, char* buf, size_t len);
// One step up, wrapping round at the end of the range.
void step(Settings& s, int item);
bool isAction(int item);

// Capacities offered in the menu (any other value can be set over serial).
extern const uint32_t CAPACITIES[];
extern const int NUM_CAPACITIES;

}  // namespace menu
