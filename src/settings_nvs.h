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

}  // namespace settings_nvs
