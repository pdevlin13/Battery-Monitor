#include "config_kv.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "config.h"

namespace {

const char* const kChemTokens[(int)Chemistry::Count] = {"lifepo4", "liion3s", "sla", "lipo3s"};
const uint8_t kGraphMin[] = {2, 10, 30};

bool parseFloat(const char* v, float* out) {
  char* end;
  float f = strtof(v, &end);
  if (end == v || *end) return false;
  *out = f;
  return true;
}

bool parseLong(const char* v, long* out) {
  char* end;
  long n = strtol(v, &end, 10);
  if (end == v || *end) return false;
  *out = n;
  return true;
}

void fail(char* err, size_t n, const char* msg) { snprintf(err, n, "%s", msg); }

struct LineOut {
  void (*out)(const char*, void*);
  void* ctx;
  void operator()(const char* fmt, ...) __attribute__((format(printf, 2, 3))) {
    char b[64];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(b, sizeof b, fmt, ap);
    va_end(ap);
    out(b, ctx);
  }
};

// "batN.field" -> battery index and field; false if not a battery key.
bool batteryKey(const char* key, int* index, const char** field) {
  if (strncmp(key, "bat", 3) != 0 || key[3] < '1' || key[3] > '0' + NUM_BATTERIES ||
      key[4] != '.')
    return false;
  *index = key[3] - '1';
  *field = key + 5;
  return true;
}

}  // namespace

const char* chemistryToken(Chemistry c) {
  return (int)c < (int)Chemistry::Count ? kChemTokens[(int)c] : "?";
}

void configLines(const Settings& s, void (*out)(const char*, void*), void* ctx) {
  LineOut line = {out, ctx};
  line("version=%d", CONFIG_VERSION);
  line("active=%u", (unsigned)(s.active % NUM_BATTERIES + 1));
  for (int i = 0; i < NUM_BATTERIES; i++) {
    const Battery& bat = s.bat[i];
    line("bat%d.name=%s", i + 1, bat.name);
    line("bat%d.capacity=%lu", i + 1, (unsigned long)bat.capacityMah);
    line("bat%d.chem=%s", i + 1, chemistryToken(bat.chemistry));
    line("bat%d.alarm=%.2f,%.2f", i + 1, (double)bat.warnV, (double)bat.critV);
  }
  line("start=%u", (unsigned)s.startPct);
  line("backlight=%u", (unsigned)BL_LEVELS_PCT[s.backlightIndex % sizeof BL_LEVELS_PCT]);
  line("autodim=%d", s.autoDim ? 1 : 0);
  line("powersave=%d", s.powerSave ? 1 : 0);
  line("graph=%u", (unsigned)kGraphMin[s.graphWindow % 3]);
  line("shunt=%.6f", (double)s.shuntOhm);
  line("gain=%.5f", (double)s.currentGain);
  line("vgain=%.5f", (double)s.voltGain);
  line("zero_ma=%.2f", (double)(s.zeroA * 1000.0f));
  line("cellgain=%.4f", (double)s.cellGain);
}

bool configSet(Settings& s, const char* key, const char* value, char* err, size_t n) {
  Settings t = s;
  long iv;
  float fv;
  int bi = -1;
  const char* field = "";
  bool alarmKey = false;

  if (batteryKey(key, &bi, &field)) {
    Battery& b = t.bat[bi];
    if (!strcmp(field, "name")) {
      if (!validName(value)) return fail(err, n, "name: 1-10 printable characters"), false;
      snprintf(b.name, sizeof b.name, "%s", value);
    } else if (!strcmp(field, "capacity")) {
      if (!parseLong(value, &iv) || iv < 100 || iv > 100000)
        return fail(err, n, "capacity: 100-100000 mAh"), false;
      b.capacityMah = (uint32_t)iv;
    } else if (!strcmp(field, "chem")) {
      int c = 0;
      while (c < (int)Chemistry::Count && strcmp(value, kChemTokens[c])) c++;
      if (c == (int)Chemistry::Count) return fail(err, n, "chem: lifepo4, liion3s, sla or lipo3s"), false;
      applyPreset(b, (Chemistry)c);
    } else if (!strcmp(field, "alarm")) {
      alarmKey = true;
      char buf[32];
      snprintf(buf, sizeof buf, "%s", value);
      char* comma = strchr(buf, ',');
      float w, c;
      if (!comma) return fail(err, n, "alarm: warning,critical"), false;
      *comma = 0;
      if (!parseFloat(buf, &w) || !parseFloat(comma + 1, &c))
        return fail(err, n, "alarm: warning,critical"), false;
      b.warnV = w;
      b.critV = c;
    } else {
      return fail(err, n, "unknown key"), false;
    }
  } else if (!strcmp(key, "active")) {
    if (!parseLong(value, &iv) || iv < 1 || iv > NUM_BATTERIES) return fail(err, n, "active: 1-4"), false;
    t.active = (uint8_t)(iv - 1);
  } else if (!strcmp(key, "start")) {
    if (!parseLong(value, &iv) || iv < 1 || iv > 100) return fail(err, n, "start: 1-100 %"), false;
    t.startPct = (uint8_t)iv;
  } else if (!strcmp(key, "backlight")) {
    int i = 0;
    if (!parseLong(value, &iv)) iv = -1;
    while (i < (int)sizeof BL_LEVELS_PCT && BL_LEVELS_PCT[i] != iv) i++;
    if (i == (int)sizeof BL_LEVELS_PCT) return fail(err, n, "backlight: 25, 50 or 100"), false;
    t.backlightIndex = (uint8_t)i;
  } else if (!strcmp(key, "autodim")) {
    if (!parseLong(value, &iv) || (iv != 0 && iv != 1)) return fail(err, n, "autodim: 0 or 1"), false;
    t.autoDim = iv == 1;
  } else if (!strcmp(key, "powersave")) {
    if (!parseLong(value, &iv) || (iv != 0 && iv != 1)) return fail(err, n, "powersave: 0 or 1"), false;
    t.powerSave = iv == 1;
  } else if (!strcmp(key, "graph")) {
    int i = 0;
    if (!parseLong(value, &iv)) iv = -1;
    while (i < 3 && kGraphMin[i] != iv) i++;
    if (i == 3) return fail(err, n, "graph: 2, 10 or 30"), false;
    t.graphWindow = (uint8_t)i;
  } else if (!strcmp(key, "shunt") || !strcmp(key, "gain") || !strcmp(key, "vgain") ||
             !strcmp(key, "zero_ma") || !strcmp(key, "cellgain")) {
    if (!parseFloat(value, &fv)) return fail(err, n, "not a number"), false;
    if (!strcmp(key, "shunt")) t.shuntOhm = fv;
    else if (!strcmp(key, "gain")) t.currentGain = fv;
    else if (!strcmp(key, "vgain")) t.voltGain = fv;
    else if (!strcmp(key, "zero_ma")) t.zeroA = fv / 1000.0f;
    else t.cellGain = fv;
  } else if (!strcmp(key, "version")) {
    return fail(err, n, "version is read-only"), false;
  } else {
    return fail(err, n, "unknown key"), false;
  }

  // Anything validate() would have to repair is out of range: refuse it.
  Settings check = t;
  if (!validate(check)) {
    fail(err, n, alarmKey ? "alarm: 8-15 V, warning above critical" : "out of range");
    return false;
  }
  s = t;
  return true;
}

bool splitKeyValue(char* line, char** key, char** value) {
  char* eq = strchr(line, '=');
  if (!eq || eq == line) return false;
  *eq = 0;
  *key = line;
  *value = eq + 1;
  return true;
}
