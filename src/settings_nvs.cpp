#include "settings_nvs.h"

#include <Preferences.h>
#include <stddef.h>
#include <string.h>

namespace {
constexpr const char* NS  = "batmon";
constexpr const char* KEY = "settings";
// Bump when Settings changes layout. A mismatch loads defaults, which
// loses calibration: once units are in use, migrate old records instead.
// v2: cellGain added; v3: four battery profiles (before any unit had saved settings);
// v4: powerSave added at the end. A v3 record is the same bytes without it, so
// it loads with power save on.
constexpr uint16_t VERSION = 4;
constexpr uint16_t V3_SIZE = offsetof(Settings, powerSave);

constexpr const char* SESSION_KEY = "session";
constexpr uint16_t SESSION_VERSION = 3;   // v2 flatSleep, v3 battery (no unit in use yet)

struct SessionBlob {
  uint16_t version;
  uint16_t size;
  SessionRecord r;
};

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
  const size_t v3Len = offsetof(Record, s) + V3_SIZE;
  size_t len = p.isKey(KEY) ? p.getBytesLength(KEY) : 0;
  size_t n = len == sizeof r || len == v3Len ? p.getBytes(KEY, &r, sizeof r) : 0;
  p.end();
  if (n == sizeof r && r.version == VERSION && r.size == sizeof(Settings)) {
    out = r.s;
  } else if (n == v3Len && r.version == 3 && r.size == V3_SIZE) {
    memcpy(&out, &r.s, V3_SIZE);   // out keeps the default for everything after
  } else {
    return false;
  }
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

bool loadSession(SessionRecord& out) {
  Preferences p;
  if (!p.begin(NS, true)) return false;
  SessionBlob b;
  size_t n = p.isKey(SESSION_KEY) && p.getBytesLength(SESSION_KEY) == sizeof b ? p.getBytes(SESSION_KEY, &b, sizeof b) : 0;
  p.end();
  if (n != sizeof b || b.version != SESSION_VERSION || b.size != sizeof(SessionRecord)) return false;
  if (!validTotals(b.r.totals) || !(b.r.startPct >= 0 && b.r.startPct <= 100)) return false;
  out = b.r;
  return true;
}

bool saveSession(const SessionRecord& r) {
  SessionBlob b = {SESSION_VERSION, (uint16_t)sizeof(SessionRecord), r};
  Preferences p;
  if (!p.begin(NS, false)) return false;
  bool ok = p.putBytes(SESSION_KEY, &b, sizeof b) == sizeof b;
  p.end();
  return ok;
}

void loadDisplayShift(int& x, int& y) {
  x = y = 0;
  Preferences p;
  if (!p.begin(NS, true)) return;
  if (p.isKey("dshift")) {
    int16_t v = p.getShort("dshift", 0);   // x in the low byte, y in the high
    x = (int8_t)(v & 0xFF);
    y = (int8_t)((v >> 8) & 0xFF);
  }
  p.end();
}

bool saveDisplayShift(int x, int y) {
  Preferences p;
  if (!p.begin(NS, false)) return false;
  int16_t v = (int16_t)(((y & 0xFF) << 8) | (x & 0xFF));
  bool ok = p.putShort("dshift", v) == sizeof v;
  p.end();
  return ok;
}

}  // namespace settings_nvs
