#pragma once
// User settings: defaults, chemistry presets, validation and the Settings
// menu's items. No Arduino code here, so it can be unit-tested on the host;
// NVS load/save is in settings_nvs.cpp.

#include <stddef.h>
#include <stdint.h>

enum class Chemistry : uint8_t { LiFePO4_4S, LiIon_3S, SLA_12V, LiPo_3S, Count };

constexpr int NUM_BATTERIES = 4;
constexpr int BATTERY_NAME_LEN = 11;   // 10 characters + terminator

// A battery profile, selected in the field as Bat 1-4. Names are set from
// the desktop tool (tools/config_gui.py) or serial; the menu can't type.
struct Battery {
  char      name[BATTERY_NAME_LEN];
  uint32_t  capacityMah;
  Chemistry chemistry;
  float     warnV, critV;
};

struct Settings {
  Battery   bat[NUM_BATTERIES];
  uint8_t   active;           // 0-3: the battery in use
  uint8_t   startPct;         // charge at the start of a session (not per battery)
  float     shuntOhm, currentGain, zeroA, voltGain;
  uint8_t   backlightIndex;   // into BL_LEVELS_PCT
  bool      autoDim;
  uint8_t   graphWindow;      // into GraphHistory::WINDOW_MIN
  float     cellGain;         // monitor cell divider correction (serial calCell)
  bool      powerSave;        // sleep after 30 min with no battery (idle.h).
                              // Kept last: settings_nvs migrates v3 records by length.
};

Settings defaultSettings();
const char* chemistryName(Chemistry c);

inline Battery& activeBattery(Settings& s) { return s.bat[s.active % NUM_BATTERIES]; }
inline const Battery& activeBattery(const Settings& s) { return s.bat[s.active % NUM_BATTERIES]; }

// Sets the alarm thresholds for the chemistry.
void applyPreset(Battery& b, Chemistry c);
void presetThresholds(Chemistry c, float* warnV, float* critV);

// Repairs anything out of range (e.g. from a corrupt record). Returns true
// if nothing needed fixing.
bool validate(Settings& s);
// The limits validate() applies to the current, voltage and cell gains
// (0.8-1.2), for checking a calibration result before it's saved.
bool gainInRange(float g);
// A battery name is 1-10 printable ASCII characters.
bool validName(const char* name);

// ---------------- Menu ----------------
// The single-button menu. Each press steps a value up and wraps at the end;
// precise calibration (shunt, gains, zero) is by serial command only.
namespace menu {

// Capacity, Chemistry, Warning and Critical edit the selected battery.
enum Item : uint8_t {
  BatteryItem, Backlight, GraphWin, Capacity, StartPct, Chem, WarnV, CritV, AutoDim, PowerSave, Reset, Exit,
  COUNT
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
