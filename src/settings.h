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
namespace menu {

enum Item : uint8_t {
  Capacity, StartPct, Chem, WarnV, CritV, Shunt, Gain, VoltGain, Zero,
  Backlight, AutoDim, GraphWin, COUNT
};

const char* label(int item);
void format(const Settings& s, int item, char* buf, size_t len);
// Change a value by one step (dir = +1 or -1). Zero is an action, not a value.
void step(Settings& s, int item, int dir);
bool isAction(int item);

}  // namespace menu
