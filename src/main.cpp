// Inline battery monitor: setup, main loop and serial commands.
//
// Screens: Main, Graph, Stats, Diagnostics. One button (BOOT on the HW-656,
// IO14 on the T-Display-S3; Milestone 11): single press = next screen, double press = menu; the
// menu, editing and the power-up prompt are described in controls.h.
// Low-voltage alarm (Milestone 6): banner, red flash, backlight (display only).
// Settings live in NVS and are applied at boot. Calibration is by serial
// (calA, calV, zero, ...) and is saved straight away.
// Session (Milestone 9): totals saved to NVS every 60 s, on reset, on
// leaving the menu and before sleep; "Resume / New" offered at power-up.
// A CSV row every 10 s to LittleFS; serial list, dump <n>, clear.
// Bring-up toggles (backlight polarity, rotation, inversion, test pattern)
// are serial commands; type 'help'.

#include <Arduino.h>
#include <Wire.h>
#include <esp_task_wdt.h>
#include <OneButton.h>
#include <math.h>

#include "alarm.h"
#include "cell.h"
#include "power.h"
#include "config.h"
#include "config_kv.h"
#include "graph_data.h"
#include "idle.h"
#include "ina226_math.h"
#include "logger.h"
#include "sensor.h"
#include "settings.h"
#include "settings_nvs.h"
#include "stats.h"
#include "ui/backlight.h"
#include "ui/ui.h"

static OneButton button(PIN_BUTTON, true, true);

static Reading latest = {};
static Stats   session(STATS_EMA_TAU_S, STATS_MAX_GAP_S);
static GraphHistory graph;
static Settings settings = defaultSettings();   // loaded from NVS in setup()
static bool    watch  = false;           // print 1 s averages to serial

static Alarm battAlarm({DEFAULT_WARN_V, DEFAULT_CRIT_V, ALARM_HYSTERESIS_V, ALARM_HOLD_MS},
                       ALARM_FILTER_S, NO_BATTERY_V);
static int8_t alarmOverride = -1;        // bring-up: force a level; -1 = real alarm
static CurrentAlarm hiAlarm({HIGH_PEAK_A, HIGH_PEAK_READINGS, HIGH_CONT_A, HIGH_CONT_MS, HIGH_HOLD_MS,
                             HIGH_MAX_GAP_MS});
static int8_t hiOverride = -1;           // bring-up: force the high-current banner; -1 = real


// 1 s averages, for calibrating against a multimeter.
static struct {
  double   sumV = 0, sumI = 0;
  uint32_t n = 0;
  float    v = NAN, i = NAN;             // last completed second
  uint32_t rate = 0;                     // readings in that second
} avg1s;

// ---------------- Session ----------------
// The session counts from power-up. While the Resume prompt is up nothing
// is saved, so the stored session stays intact until the choice is made.
static SessionRecord saved = {};   // from NVS at power-up
static bool     sessionLive = false;
static uint32_t sessionId = 0;

static void applySettings();   // below, with the other settings code
static void saveSettings();

// flatSleep: about to sleep on a flat cell, so the next power-up offers
// Resume by default. Every ordinary save clears it.
static void saveSession(bool flatSleep = false) {
  if (!sessionLive) return;
  SessionRecord r = {sessionId, (float)settings.startPct, flatSleep, settings.active,
                     session.totals()};
  if (!settings_nvs::saveSession(r)) Serial.println("session: NVS save FAILED");
  logger::flush();
}

// Resume adds the saved totals to what was counted during the prompt; New
// keeps counting from power-up (startMs 0) or from now (a reset).
static void beginSession(bool resume, uint32_t startMs) {
  if (resume) {
    session.merge(saved.totals);
    sessionId = saved.id;
    settings.startPct = (uint8_t)lroundf(saved.startPct);   // as the session began
    if (saved.battery < NUM_BATTERIES && saved.battery != settings.active) {
      settings.active = saved.battery;   // the battery the session was counting
      applySettings();
      saveSettings();
    }
    logger::startSession(sessionId, (uint32_t)saved.totals.elapsedS, startMs);
  } else {
    uint32_t last = max(max(saved.id, sessionId), logger::lastFileId());
    sessionId = last + 1;
    logger::startSession(sessionId, 0, startMs);
  }
  sessionLive = true;
  saveSession();
  Serial.printf("session %lu %s\n", (unsigned long)sessionId, resume ? "resumed" : "started");
}

// ---------------- Monitor cell ----------------
static CellMonitor cellMon({CELL_PRESENT_V, CELL_USB_V, CELL_WARN_V, CELL_WARN_CLEAR_V, CELL_SLEEP_V,
                            CELL_SLEEP_HOLD_MS, CELL_TAU_S});
static uint32_t sleepAt = 0;       // non-zero: deep sleep at this millis()
static bool     sleepResume = false;   // offer Resume first at the next power-up
static IdleTimer noBattery(NO_BATTERY_V, NO_BATTERY_SLEEP_MS);

// resume: a low-cell sleep, so the next power-up offers Resume by default.
static void startSleep(uint32_t now, const char* title, const char* why, bool resume) {
  if (sleepAt) return;
  sleepResume = resume;
  saveSession(resume);   // again just before sleeping, in loop()
  ui::showMessage(title, why);   // shown by the next 4 Hz redraw
  sleepAt = now + CELL_SLEEP_MSG_MS;
  if (!sleepAt) sleepAt = 1;
}

static void cellUpdate(uint32_t now) {
  static uint32_t last = 0;
  if (now - last < CELL_SAMPLE_MS && last) return;
  last = now;
  CellState before = cellMon.state();
  cellMon.add(power::readCellVolts(settings.cellGain), now);
  CellState after = cellMon.state();
  if (after == before) return;

  Serial.printf("monitor cell %s (%.2f V)\n",
                after == CellState::Usb ? "absent (USB)" : after == CellState::Ok ? "ok"
                : after == CellState::Low ? "LOW" : "FLAT", cellMon.volts());
  if (after == CellState::Low) ui::toast("Monitor cell low");
  if (after == CellState::Flat)
    startSleep(now, "Monitor cell flat", "Saved. Charge, then switch off/on", true);
}

// Idle I2C lines sit high through the module's pull-ups. With the ESP32's
// weak pull-down on, a line still reads high only if a pull-up is really there.
static void i2cLines() {
  Wire.end();
  const int pins[] = {PIN_I2C_SDA, PIN_I2C_SCL};
  const char* const names[] = {"SDA", "SCL"};
  for (int i = 0; i < 2; i++) {
    pinMode(pins[i], INPUT_PULLDOWN);
    delayMicroseconds(200);
    bool high = digitalRead(pins[i]);
    Serial.printf("  %s (GPIO%d): %s\n", names[i], pins[i],
                  high ? "high: pull-up present" : "low: no pull-up (module unpowered or not connected?)");
  }
  Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL, I2C_FREQ_HZ);
  Wire.setTimeOut(I2C_TIMEOUT_MS);
}

static void i2cScan() {
  int found = 0;
  Serial.println("I2C lines:");
  i2cLines();
  Serial.println("I2C scan:");
  for (uint8_t a = 1; a < 127; a++) {
    Wire.beginTransmission(a);
    if (Wire.endTransmission() == 0) {
      Serial.printf("  0x%02X%s\n", a, a == INA226_ADDR ? "  (INA226)" : "");
      found++;
    }
    esp_task_wdt_reset();
  }
  if (!found) Serial.println("  none");
}

static AlarmLevel alarmLevel() {
  return alarmOverride >= 0 ? (AlarmLevel)alarmOverride : battAlarm.level();
}

static HighCurrent highCurrent() {
  return hiOverride >= 0 ? (HighCurrent)hiOverride : hiAlarm.state(millis());
}

// For the banner: the largest current since it was raised; forced, the live reading.
static float highCurrentA() {
  return hiOverride >= 0 ? fabsf(latest.currentA) : hiAlarm.maxA();
}

// Critical forces the backlight to full and suspends auto-dim.
static void alarmUpdate() {
  static AlarmLevel last = AlarmLevel::None;
  AlarmLevel lvl = alarmLevel();
  backlight::forceFull(lvl == AlarmLevel::Crit);
  static bool noBatt = false;
  if (battAlarm.noBattery() != noBatt) {
    noBatt = battAlarm.noBattery();
    backlight::setNoBattery(noBatt);
    Serial.println(noBatt ? "no battery connected" : "battery connected");
  }
  if (lvl != last) {
    static const char* const names[] = {"cleared", "WARNING", "CRITICAL"};
    Serial.printf("alarm %s (filtered %.3f V)\n", names[(int)lvl], battAlarm.filteredV());
    last = lvl;
  }
  static HighCurrent lastHi = HighCurrent::None;
  HighCurrent hi = highCurrent();
  if (hi != lastHi) {
    if (hi == HighCurrent::None) Serial.println("high current cleared");
    else Serial.printf("HIGH CURRENT: %s (%.2f A)\n",
                       hi == HighCurrent::Peak ? "over 10 A" : "over 8 A for 30 s", highCurrentA());
    lastHi = hi;
  }
}

static void resetSession(const char* toast = "Session reset") {
  if (!sessionLive) { Serial.println("answer the Resume prompt first"); return; }
  session.reset();
  beginSession(false, millis());   // new log file too
  ui::toast(toast);
}

// ---------------- Settings ----------------
// Push the settings out to every module that uses them.
static void applySettings() {
  sensor::setCalibration({settings.shuntOhm, settings.currentGain, settings.zeroA, settings.voltGain});
  const Battery& bat = activeBattery(settings);
  battAlarm.setConfig({bat.warnV, bat.critV, ALARM_HYSTERESIS_V, ALARM_HOLD_MS});
  backlight::setLevelIndex(settings.backlightIndex);
  backlight::setAutoDim(settings.autoDim);
}

static void saveSettings() {
  if (!settings_nvs::save(settings)) Serial.println("settings: NVS save FAILED");
}

// Calibration changed by serial command or a finished zero: keep the copy
// in settings in step, and save it.
static void syncCalibration() {
  const Calibration& c = sensor::calibration();
  settings.shuntOhm = c.shuntOhm;
  settings.currentGain = c.currentGain;
  settings.zeroA = c.zeroA;
  settings.voltGain = c.voltGain;
  saveSettings();
}

static void printLine(const char* line, void*) { Serial.println(line); }

// The same key=value lines the desktop tool reads (see config_kv.h).
static void printSettings() { configLines(settings, printLine, nullptr); }

// Settings changed (menu, 'set' or 'defaults'): apply and save them. A
// different battery starts a new session, so the charge used and the log
// always belong to one battery.
static void changeSettings(const Settings& next) {
  uint8_t was = settings.active;
  settings = next;
  validate(settings);
  applySettings();
  saveSettings();
  if (settings.active != was && sessionLive) {
    char b[32];
    snprintf(b, sizeof b, "%s: new session", activeBattery(settings).name);
    resetSession(b);
  }
}

static void doAction(Action a) {
  switch (a) {
    case Action::ResetSession: resetSession(); break;
    case Action::SaveSetting: {
      bool newBattery = ui::draft().active != settings.active;
      changeSettings(ui::draft());
      if (!newBattery) ui::toast("Saved");
      break;
    }
    case Action::PreviewBacklight:
      backlight::setLevelIndex(ui::draft().backlightIndex);
      break;
    case Action::MenuClosed:
      backlight::setLevelIndex(settings.backlightIndex);   // undo an unsaved preview
      saveSession();
      break;
    case Action::ResumeSession:
      beginSession(true, 0);
      ui::toast("Session resumed");
      break;
    case Action::NewSession:
      beginSession(false, 0);
      ui::toast("New session");
      break;
    default: break;
  }
}

static void onPress(Press p) {
  noBattery.activity(millis());
  static const char* const names[] = {"single", "double", "long"};
  doAction(ui::press(p, settings));
  char where[48];
  ui::describe(where, sizeof where);
  Serial.printf("button: %s -> %s\n", names[(int)p], where);
}

static UiModel buildModel() {
  UiModel m;
  const SessionTotals& t = session.totals();
  m.reading      = latest;
  m.sensorOk     = sensor::ok();
  m.zeroing      = sensor::zeroing();
  m.readingsPerS = avg1s.rate;
  m.sensorStats  = sensor::stats();
  m.totals       = t;
  m.avgA         = session.avgA();
  const Battery& bat = activeBattery(settings);
  m.capacityMah  = bat.capacityMah;
  m.batteryName  = bat.name;
  m.socPct       = socPct(bat.capacityMah, settings.startPct, t.mAh);
  m.hoursLeft    = hoursRemaining(bat.capacityMah, settings.startPct, t.mAh, session.emaA());
  m.uptimeS      = millis() / 1000;
  m.cellV        = cellMon.volts();
  m.cellPct      = cellMon.percent();
  m.cellState    = cellMon.state();
  m.graph        = &graph.trace(settings.graphWindow);
  m.graphMinutes = GraphHistory::WINDOW_MIN[settings.graphWindow];
  m.settings     = &settings;
  m.warnV        = bat.warnV;
  m.critV        = bat.critV;
  m.alarm        = alarmLevel();
  m.filteredV    = battAlarm.filteredV();
  m.highCurrent  = highCurrent();
  m.highCurrentA = highCurrentA();
  m.flashOn      = (millis() / 500) % 2;
  m.noBattery    = battAlarm.noBattery() && sensor::ok();
  m.sleepInS     = settings.powerSave ? noBattery.leftMs(millis()) / 1000 : UI_NO_SLEEP;
  return m;
}

// ---------------- Serial ----------------
static void printCal() {
  const Calibration& c = sensor::calibration();
  Serial.printf("cal: shunt %.6f ohm, gain %.5f, zero %.5f A, vgain %.5f\n",
                c.shuntOhm, c.currentGain, c.zeroA, c.voltGain);
}

static void printStats() {
  const SessionTotals& t = session.totals();
  char el[16], up[16], rem[8];
  formatHms((uint32_t)t.elapsedS, el, sizeof el);
  formatHms(millis() / 1000, up, sizeof up);
  const Battery& bat = activeBattery(settings);
  formatRemaining(hoursRemaining(bat.capacityMah, settings.startPct, t.mAh, session.emaA()),
                  rem, sizeof rem);
  Serial.printf("session %s (uptime %s, sensor gaps %.1f s)\n", el, up, t.gapS);
  Serial.printf("  used    %.1f mAh  %.3f Wh\n", t.mAh, t.Wh);
  if (t.readings)
    Serial.printf("  peak    %.2f A   min %.2f V  max %.2f V\n", t.peakA, t.minV, t.maxV);
  Serial.printf("  average %.3f A (session)  %.3f A (10 min)\n", session.avgA(), session.emaA());
  Serial.printf("  SoC     %.1f %% (started %u %% of %s, %lu mAh), %s left\n",
                socPct(bat.capacityMah, settings.startPct, t.mAh), settings.startPct, bat.name,
                (unsigned long)bat.capacityMah, rem);
}

static void printHelp() {
  Serial.println(
    "Readings:    watch (1 s averages on/off), ina (registers + counters)\n"
    "Session:     stats, reset, save (to NVS and flash now)\n"
    "Logs:        list, dump <n> (CSV; current if no n), clear (all but current)\n"
    "Settings:    settings or config (all as key=value), set <key>=<value>,\n"
    "             defaults (restore and save). Keys: see config_kv.h\n"
    "Cell:        cell (status), calCell <meter V>, sleep (test deep sleep)\n"
    "Calibrate:   zero (no load connected), calA <meter A>, calV <meter V>,\n"
    "             shunt <ohm>, gain <x>, vgain <x>, cal (show)\n"
    "Button:      press, double, hold (same as pressing it)\n"
    "Alarm:       alarm (status), alarm warn|crit|high|off|auto (force for testing)\n"
    "Bring-up:    pol, inv, rot, pattern, dim, i2c, reinit\n"
    "Display:     shift (show), shift <x> [y] (move the picture to suit the case window)");
}

// calA/calV scale the gain so the last 1 s average matches the meter.
// A result outside the limits validate() applies (0.8-1.2) is refused and
// nothing changes: saved, it would be reset to 1.0 at the next power-up.
static void calibrateTo(bool current, float meter) {
  Calibration c = sensor::calibration();
  float shown = current ? avg1s.i : avg1s.v;
  if (!sensor::ok() || isnan(shown)) { Serial.println("no readings"); return; }
  if (!(meter > 0)) { Serial.println("out of range: the meter reading must be above 0"); return; }
  float& gain = current ? c.currentGain : c.voltGain;
  if (current) {
    if (fabsf(shown) < 0.2f) { Serial.println("use at least 0.2 A (1 A or 5 A is better)"); return; }
  } else {
    if (shown < 5.0f) { Serial.println("use at least 5 V"); return; }
  }
  float g = ina226::gainToMatch(gain, shown, meter);
  if (!gainInRange(g)) {
    Serial.printf("out of range: correction to gain %.5f (gains 0.8-1.2): check the meter reading\n", g);
    return;
  }
  gain = g;
  sensor::setCalibration(c);
  syncCalibration();
  printCal();
}

static void handleCommand(String cmd) {
  cmd.trim();
  Calibration c = sensor::calibration();
  if (cmd == "help" || cmd.isEmpty()) {
    printHelp();
  } else if (cmd == "watch") {
    watch = !watch;
  } else if (cmd == "stats") {
    printStats();
  } else if (cmd == "reset") {
    resetSession();
  } else if (cmd == "save") {
    if (sessionLive) { saveSession(); Serial.println("session saved"); }
    else Serial.println("answer the Resume prompt first");
  } else if (cmd == "list") {
    logger::list(Serial);
  } else if (cmd == "dump" || cmd.startsWith("dump ")) {
    long n = cmd.length() > 5 ? cmd.substring(5).toInt() : (long)logger::sessionId();
    if (n > 0) logger::dump((uint32_t)n, Serial);
    else Serial.println("# usage: dump <n> (see list)");
  } else if (cmd == "clear") {
    logger::clearOld(Serial);
  } else if (cmd == "ina") {
    sensor::dumpRegisters(Serial);
  } else if (cmd == "zero") {
    sensor::startZero(); Serial.println("zeroing: keep the load disconnected");
  } else if (cmd.startsWith("calA ")) {
    calibrateTo(true, cmd.substring(5).toFloat());
  } else if (cmd.startsWith("calV ")) {
    calibrateTo(false, cmd.substring(5).toFloat());
  } else if (cmd.startsWith("shunt ") || cmd.startsWith("gain ") || cmd.startsWith("vgain ")) {
    int sp = cmd.indexOf(' ');
    String key = cmd.substring(0, sp);
    float v = cmd.substring(sp + 1).toFloat();
    if (key == "shunt") c.shuntOhm = v;
    else if (key == "gain") c.currentGain = v;
    else c.voltGain = v;
    // Same limits as the menu; out-of-range values are refused, not saved.
    Settings trial = settings;
    trial.shuntOhm = c.shuntOhm; trial.currentGain = c.currentGain; trial.voltGain = c.voltGain;
    if (!validate(trial)) { Serial.println("out of range: shunt 0.001-0.02 ohm, gains 0.8-1.2"); return; }
    sensor::setCalibration(c); syncCalibration(); printCal();
  } else if (cmd == "cell") {
    Serial.printf("monitor cell %.3f V smoothed, %.0f %%, state %d (0 USB, 1 ok, 2 low, 3 flat), "
                  "raw %.3f V, gain %.4f\n", cellMon.volts(), cellMon.percent(), (int)cellMon.state(),
                  power::readCellVolts(settings.cellGain), settings.cellGain);
  } else if (cmd.startsWith("calCell ")) {
    float meter = cmd.substring(8).toFloat();
    float raw = power::readCellVolts(1.0f);
    float g = raw > 2.5f ? meter / raw : 0;
    if (g < 0.8f || g > 1.2f) { Serial.println("needs a cell fitted and a meter reading within 20 %"); return; }
    settings.cellGain = g;
    saveSettings();
    Serial.printf("cell gain %.4f saved\n", g);
  } else if (cmd == "sleep") {
    startSleep(millis(), "Monitor cell flat", "Sleep test: switch off/on to wake", true);
  } else if (cmd == "settings") {
    printSettings();
  } else if (cmd == "defaults") {
    changeSettings(defaultSettings());
    Serial.println("defaults restored and saved"); printSettings();
  } else if (cmd == "cal") {
    printCal();
  } else if (cmd == "reinit") {
    sensor::forceReinit(); Serial.printf("reinit: %s\n", sensor::ok() ? "ok" : "failed");
  } else if (cmd == "i2c") {
    i2cScan();
  } else if (cmd == "press") {
    onPress(Press::Single);
  } else if (cmd == "double") {
    onPress(Press::Double);
  } else if (cmd == "hold") {
    onPress(Press::Long);
  } else if (cmd == "config") {
    Serial.println("# begin config");
    printSettings();
    Serial.println("# end config");
  } else if (cmd.startsWith("set ")) {
    // One key=value per command; replies "# ok key=value" or "# err key: why".
    char line[100], err[64];
    snprintf(line, sizeof line, "%s", cmd.c_str() + 4);
    char *key, *value;
    Settings next = settings;
    if (!splitKeyValue(line, &key, &value)) {
      Serial.println("# err usage: set key=value");
    } else if (!configSet(next, key, value, err, sizeof err)) {
      Serial.printf("# err %s: %s\n", key, err);
    } else {
      changeSettings(next);
      Serial.printf("# ok %s=%s\n", key, value);
    }
  } else if (cmd == "pol") {
    backlight::togglePolarity();
    Serial.printf("backlight %s\n", backlight::activeLow() ? "active-low" : "active-high");
  } else if (cmd == "inv") {
    ui::toggleInversion(); Serial.printf("inversion %s\n", ui::inverted() ? "on" : "off");
  } else if (cmd == "rot") {
    ui::toggleRotation(); Serial.printf("rotation %u\n", ui::rotation());
  } else if (cmd == "pattern") {
    ui::togglePattern();
  } else if (cmd == "shift" || cmd.startsWith("shift ")) {
    if (cmd.length() > 6) {
      int x = 0, y = 0;
      if (sscanf(cmd.c_str() + 6, "%d %d", &x, &y) < 1) {
        Serial.println("# usage: shift <x> [y]  (pixels, + = right/down)");
        return;
      }
      ui::setShift(x, y);
      settings_nvs::saveDisplayShift(ui::shiftX(), ui::shiftY());
    }
    Serial.printf("display shift x=%d y=%d (max %d)\n", ui::shiftX(), ui::shiftY(), DISPLAY_SHIFT_MAX);
  } else if (cmd == "dim") {
    settings.autoDim = !settings.autoDim;
    backlight::setAutoDim(settings.autoDim);
    saveSettings();
    Serial.printf("auto-dim %s\n", settings.autoDim ? "on" : "off");
  } else if (cmd == "alarm") {
    const AlarmConfig& c = battAlarm.config();
    Serial.printf("alarm level %d%s, filtered %.3f V, warn %.2f V, crit %.2f V, hyst %.2f V, hold %lu ms\n",
                  (int)alarmLevel(), alarmOverride >= 0 ? " (forced)" : "", battAlarm.filteredV(),
                  c.warnV, c.critV, c.hysteresisV, (unsigned long)c.holdMs);
    static const char* const hiNames[] = {"none", "over 10 A", "over 8 A for 30 s"};
    Serial.printf("high current %s%s, limits %.1f A peak (%d readings), %.1f A for %lu s, hold %lu s\n",
                  hiNames[(int)highCurrent()], hiOverride >= 0 ? " (forced)" : "", HIGH_PEAK_A,
                  HIGH_PEAK_READINGS, HIGH_CONT_A, (unsigned long)(HIGH_CONT_MS / 1000),
                  (unsigned long)(HIGH_HOLD_MS / 1000));
  } else if (cmd == "alarm warn") {
    alarmOverride = (int8_t)AlarmLevel::Warn;
  } else if (cmd == "alarm crit") {
    alarmOverride = (int8_t)AlarmLevel::Crit;
  } else if (cmd == "alarm high") {
    hiOverride = (int8_t)HighCurrent::Peak;
  } else if (cmd == "alarm off") {
    alarmOverride = (int8_t)AlarmLevel::None;
    hiOverride = (int8_t)HighCurrent::None;
  } else if (cmd == "alarm auto") {
    alarmOverride = -1;
    hiOverride = -1;
  } else {
    Serial.printf("unknown: %s (try 'help')\n", cmd.c_str());
  }
}

static void pollSerial() {
  static String buf;
  while (Serial.available()) {
    char c = Serial.read();
    if (c == '\n' || c == '\r') {
      if (buf.length()) {
        noBattery.activity(millis());   // the desktop app polls: keep awake
        handleCommand(buf);
      }
      buf = "";
    } else if (buf.length() < 100) {   // 'set bat1.name=...' fits
      buf += c;
    }
  }
}

// ---------------- Averages ----------------
static void addReading(const Reading& r) {
  avg1s.sumV += r.busV;
  avg1s.sumI += r.currentA;
  avg1s.n++;
}

static void rollAverage() {
  avg1s.rate = avg1s.n;
  avg1s.v = avg1s.n ? avg1s.sumV / avg1s.n : NAN;
  avg1s.i = avg1s.n ? avg1s.sumI / avg1s.n : NAN;
  avg1s.sumV = avg1s.sumI = 0;
  avg1s.n = 0;
  if (watch && !logger::dumping()) {   // keep the CSV clean
    if (isnan(avg1s.v)) Serial.println("no readings");
    else Serial.printf("%.4f V  %.4f A  %.3f W  (%lu readings)\n",
                       avg1s.v, avg1s.i, avg1s.v * avg1s.i, (unsigned long)avg1s.rate);
  }
}

// ---------------- Setup / loop ----------------
void setup() {
  // Wi-Fi and Bluetooth are never initialised, so both radios stay off.
  // Don't include WiFi.h or call btStop(): either links a full radio
  // stack (~580 KB of flash) just to turn off something that was never on.

  power::releaseSleepHolds();   // before touching the backlight pin
  if (PIN_LCD_POWER >= 0) {       // T-Display-S3: the display needs its power on
    pinMode(PIN_LCD_POWER, OUTPUT);
    digitalWrite(PIN_LCD_POWER, HIGH);
  }
  Serial.setTxBufferSize(2048);   // room for log dumps without blocking
#if ARDUINO_USB_CDC_ON_BOOT
  // The S3's own USB: with USB plugged in but nothing reading, drop output
  // rather than wait for it, so the main loop never stalls on a print.
  Serial.setTxTimeoutMs(0);
#endif
  Serial.begin(115200);
  analogSetPinAttenuation(PIN_CELL_SENSE, ADC_11db);

  ui::begin();
  {
    int sx, sy;
    settings_nvs::loadDisplayShift(sx, sy);
    ui::setShift(sx, sy);
  }
  logger::begin();   // first boot formats the partition: a few seconds

  bool loaded = settings_nvs::load(settings);
  bool found = sensor::begin({settings.shuntOhm, settings.currentGain, settings.zeroA, settings.voltGain});
  applySettings();

  button.setPressMs(BUTTON_LONG_MS);
  button.setClickMs(BUTTON_DOUBLE_MS);
  button.attachClick([] { onPress(Press::Single); });
  button.attachDoubleClick([] { onPress(Press::Double); });
  button.attachLongPressStart([] { onPress(Press::Long); });

  // Offer the saved session if it has anything in it. After a low-cell
  // sleep the default is Resume: switching on to look at a still-flat cell
  // mustn't replace the saved session with an empty one.
  bool haveSaved = settings_nvs::loadSession(saved);
  if (!haveSaved) saved = {};
  if (haveSaved && saved.totals.readings > 0)
    ui::resumePrompt(saved.totals, RESUME_PROMPT_MS, saved.flatSleep);
  else
    beginSession(false, 0);

  esp_task_wdt_init(WDT_TIMEOUT_S, true);
  esp_task_wdt_add(nullptr);

  Serial.printf("Battery monitor (%s). CPU %u MHz. INA226 %s. Settings %s. Woken by %s. Type 'help'.\n",
                BOARD_NAME, getCpuFrequencyMhz(), found ? "found" : "NOT found",
                loaded ? "loaded" : "not saved yet: using defaults", power::wakeReason());
}

// A zero started from the menu or serial finishes ~2 s later: save it.
static void zeroUpdate() {
  static bool was = false;
  bool now = sensor::zeroing();
  if (was && !now) {
    syncCalibration();
    char b[24];
    snprintf(b, sizeof b, "Zero %+.1f mA", settings.zeroA * 1000.0f);
    ui::toast(b);
    Serial.printf("zero saved: %+.2f mA\n", settings.zeroA * 1000.0f);
  }
  was = now;
}

// A new INA226 result, if there is one, into every total, graph and alarm.
// Called by the loop and between the strips of a screen update.
static void takeReading() {
  Reading r;
  if (!sensor::poll(&r)) return;
  uint32_t now = millis();
  latest = r;
  addReading(r);
  session.add(r.busV, r.currentA, r.tUs);
  graph.add(r.busV, r.currentA, now);
  battAlarm.add(r.busV, now);
  hiAlarm.add(r.currentA, now);
  logger::add(r.busV, r.currentA);
  noBattery.reading(r.busV, now);
}

void loop() {
  uint32_t now = millis();
  esp_task_wdt_reset();

  button.tick();
  pollSerial();
  doAction(ui::tick(millis()));   // after the button and serial: the prompt default, menu timeout

  takeReading();
  alarmUpdate();
  zeroUpdate();
  cellUpdate(now);
  if (!sleepAt && settings.powerSave && noBattery.expired(now)) {
    Serial.printf("no battery for %lu min: sleeping\n", (unsigned long)(NO_BATTERY_SLEEP_MS / 60000));
    startSleep(now, "No battery 30 min", "Sleeping. Switch off/on to wake", false);
  }
  if (sleepAt && (int32_t)(now - sleepAt) >= 0) {
    saveSession(sleepResume);
    sensor::powerDown();
    power::deepSleep();
  }
  logger::tick(now, session.totals().mAh, (int)alarmLevel());

  static uint32_t lastSave = 0;
  if (now - lastSave >= NVS_SAVE_MS) {
    lastSave = now;
    saveSession();
  }
  graph.tick(now);   // records gaps while the sensor is silent

  static uint32_t lastSecond = 0;
  if (now - lastSecond >= 1000) {
    lastSecond = now;
    rollAverage();
  }

  static uint32_t lastDraw = 0;
  if (now - lastDraw >= UI_REFRESH_MS) {
    lastDraw = now;
    ui::draw(buildModel(), takeReading);   // readings collected while it's sent
  }
}
