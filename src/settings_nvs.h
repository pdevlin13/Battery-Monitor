#pragma once
// Settings persistence in NVS (Preferences). One versioned record: if it is
// missing, the wrong size or an older version, defaults are used.

#include "settings.h"
#include "stats.h"

// The running session, saved every 60 s so a power cut loses at most a minute.
struct SessionRecord {
  uint32_t      id;         // log file number (sNNNN.csv)
  float         startPct;   // start charge the SoC is counted from
  bool          flatSleep;  // saved just before a low-cell sleep: offer Resume by default
  uint8_t       battery;    // Settings::active when saved: Resume selects it again
  SessionTotals totals;
};

namespace settings_nvs {

// Returns true if a valid saved record was loaded; false = defaults.
bool load(Settings& out);
bool save(const Settings& s);
void erase();

// Session: false when there is none, or it is damaged or an old layout.
bool loadSession(SessionRecord& out);
bool saveSession(const SessionRecord& r);

// Display picture shift (serial `shift`). Its own key, so it is kept apart
// from the Settings record and adding it didn't reset the calibration.
// Missing = 0, 0.
void loadDisplayShift(int& x, int& y);
bool saveDisplayShift(int x, int y);

}  // namespace settings_nvs
