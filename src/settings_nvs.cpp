#include "settings_nvs.h"

#include <Preferences.h>

namespace {
constexpr const char* NS  = "batmon";
constexpr const char* KEY = "settings";
// Bump when Settings changes layout. A mismatch loads defaults, which
// loses calibration: once units are in use, migrate old records instead.
// v2: cellGain added (before any unit had saved settings).
constexpr uint16_t VERSION = 2;

struct Record {
  uint16_t version;
  uint16_t size;
  Settings s;
};
}  // namespace

namespace settings_nvs {

bool load(Settings& out) {
  out = defaultSettings();
  Preferences p;
  if (!p.begin(NS, true)) return false;
  Record r;
  size_t n = p.getBytesLength(KEY) == sizeof r ? p.getBytes(KEY, &r, sizeof r) : 0;
  p.end();
  if (n != sizeof r || r.version != VERSION || r.size != sizeof(Settings)) return false;
  out = r.s;
  validate(out);   // repair anything out of range
  return true;
}

bool save(const Settings& s) {
  Record r = {VERSION, (uint16_t)sizeof(Settings), s};
  Preferences p;
  if (!p.begin(NS, false)) return false;
  bool ok = p.putBytes(KEY, &r, sizeof r) == sizeof r;
  p.end();
  return ok;
}

void erase() {
  Preferences p;
  if (p.begin(NS, false)) {
    p.remove(KEY);
    p.end();
  }
}

}  // namespace settings_nvs
