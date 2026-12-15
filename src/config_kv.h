#pragma once
// Settings as key=value text, for the desktop tool (tools/config_gui.py)
// and the serial 'config' and 'set' commands. No Arduino code: host-tested.
//
//   version=1
//   active=1                      battery in use, 1-4
//   bat1.name=Bat 1               1-10 printable characters
//   bat1.capacity=2500            mAh, 100-100000
//   bat1.chem=lifepo4             lifepo4 | liion3s | sla | lipo3s (setting it loads
//                                 that chemistry's alarm thresholds)
//   bat1.alarm=12.40,12.00        warning,critical V; warning > critical
//   ... bat2 to bat4 ...
//   start=100                     start charge %, 1-100
//   backlight=50                  25 | 50 | 100
//   autodim=0                     0 | 1
//   powersave=1                   0 | 1: sleep after 30 min with no battery
//   graph=2                       2 | 10 | 30 minutes
//   shunt=0.005000                ohm
//   gain=1.00000  vgain=1.00000   current and voltage gain, 0.8-1.2
//   zero_ma=0.00                  no-load offset, mA
//   cellgain=1.0000               monitor cell divider gain, 0.8-1.2

#include <stddef.h>

#include "settings.h"

constexpr int CONFIG_VERSION = 1;

// Calls out(line, ctx) once per key, in the order above, without newlines.
void configLines(const Settings& s, void (*out)(const char* line, void* ctx), void* ctx);

// Applies one key=value. On failure s is unchanged and err says why.
bool configSet(Settings& s, const char* key, const char* value, char* err, size_t errLen);

// Splits "key=value" in place (at the first '='); false if there is none.
bool splitKeyValue(char* line, char** key, char** value);

const char* chemistryToken(Chemistry c);
