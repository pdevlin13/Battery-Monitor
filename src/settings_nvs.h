#pragma once
// Settings persistence in NVS (Preferences). One versioned record: if it is
// missing, the wrong size or an older version, defaults are used.

#include "settings.h"

namespace settings_nvs {

// Returns true if a valid saved record was loaded; false = defaults.
bool load(Settings& out);
bool save(const Settings& s);
void erase();

}  // namespace settings_nvs
