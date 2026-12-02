// Inline battery monitor: setup, main loop and serial commands.
//
// Screens: Main, Graph, Stats, Diagnostics (Milestones 4-5).
//   A short = next screen          A long on Stats = reset session (confirm)
//                                  A long on Graph = window 2/10/30 min
// Low-voltage alarm (Milestone 6): banner, red flash, LED, backlight.
//   B short = backlight 25/50/100  B long = Settings (Milestone 7)
// Settings live in NVS and are applied at boot. Calibration from the menu
// or serial (calA, calV, zero, ...) is saved straight away.
// Session (Milestone 9): totals saved to NVS every 60 s, on reset, on
// leaving Settings and before sleep; "Resume / New" offered at power-up.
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
#include "graph_data.h"
#include "ina226_math.h"
#include "logger.h"
#include "sensor.h"
#include "settings.h"
#include "settings_nvs.h"
#include "stats.h"
#include "ui/backlight.h"
#include "ui/ui.h"

static OneButton btnA(PIN_BUTTON_A, true, true);
static OneButton btnB(PIN_BUTTON_B, true, true);

static Reading latest = {};
static Stats   session(STATS_EMA_TAU_S, STATS_MAX_GAP_S);
static GraphHistory graph;
static Settings settings = defaultSettings();   // loaded from NVS in setup()
static bool    watch  = false;           // print 1 s averages to serial

static Alarm battAlarm({DEFAULT_WARN_V, DEFAULT_CRIT_V, ALARM_HYSTERESIS_V, ALARM_HOLD_MS},
                       ALARM_FILTER_S);
static int8_t alarmOverride = -1;        // bring-up: force a level; -1 = real alarm

enum class LedMode { Auto, Off, On };    // Auto = follows the alarm
static LedMode ledMode = LedMode::Auto;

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

static void saveSession() {
  if (!sessionLive) return;
  SessionRecord r = {sessionId, (float)settings.startPct, session.totals()};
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
static CellMonitor cellMon({CELL_PRESENT_V, CELL_WARN_V, CELL_WARN_CLEAR_V, CELL_SLEEP_V,
                            CELL_SLEEP_HOLD_MS, CELL_TAU_S});
static uint32_t sleepAt = 0;   // non-zero: deep sleep at this millis()

static void startSleep(uint32_t now, const char* why) {
  if (sleepAt) return;
  saveSession();   // again just before sleeping, in loop()
  ui::showMessage("Monitor cell flat", why);   // shown by the next 4 Hz redraw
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
  if (after == CellState::Flat) startSleep(now, "Saved. Sleeping: charge cell");
}

static void i2cScan() {
  int found = 0;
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

// Warning: 1 Hz slow flash. Critical: 4 Hz fast flash.
static void ledUpdate(uint32_t now) {
  bool on = false;
  switch (ledMode) {
    case LedMode::On:  on = true; break;
    case LedMode::Off: on = false; break;
    case LedMode::Auto:
      switch (alarmLevel()) {
        case AlarmLevel::Warn: on = (now / 500) % 2; break;
        case AlarmLevel::Crit: on = (now / 125) % 2; break;
        default:               on = false; break;
      }
  }
  digitalWrite(PIN_ALARM_LED, on);
}

// Critical forces the backlight to full and suspends auto-dim.
static void alarmUpdate() {
  static AlarmLevel last = AlarmLevel::None;
  AlarmLevel lvl = alarmLevel();
  backlight::forceFull(lvl == AlarmLevel::Crit);
  if (lvl != last) {
    static const char* const names[] = {"cleared", "WARNING", "CRITICAL"};
    Serial.printf("alarm %s (filtered %.3f V)\n", names[(int)lvl], battAlarm.filteredV());
    last = lvl;
  }
}

static void resetSession() {
  if (!sessionLive) { Serial.println("answer the Resume prompt first"); return; }
  session.reset();
  beginSession(false, millis());   // new log file too
  ui::toast("Session reset");
}

// ---------------- Settings ----------------
// Push the settings out to every module that uses them.
static void applySettings() {
  sensor::setCalibration({settings.shuntOhm, settings.currentGain, settings.zeroA, settings.voltGain});
  battAlarm.setConfig({settings.warnV, settings.critV, ALARM_HYSTERESIS_V, ALARM_HOLD_MS});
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

static void printSettings() {
  char b[24];
  for (int i = 0; i < menu::COUNT; i++) {
    if (menu::isAction(i) && i != menu::Zero) continue;
    menu::format(settings, i, b, sizeof b);
    Serial.printf("  %-13s %s\n", menu::label(i), b);
  }
}

static void doAction(ui::Action a) {
  char b[24];
  switch (a) {
    case ui::Action::ResetSession: resetSession(); break;
    case ui::Action::OpenSettings: ui::openSettings(settings); break;
    case ui::Action::SaveSettings:
      settings = ui::settingsDraft();
      validate(settings);
      applySettings();
      saveSettings();
      saveSession();
      ui::toast("Settings saved");
      Serial.println("settings saved:");
      printSettings();
      break;
    case ui::Action::ResumeSession:
      beginSession(true, 0);
      ui::toast("Session resumed");
      break;
    case ui::Action::NewSession:
      beginSession(false, 0);
      ui::toast("New session");
      break;
    case ui::Action::ZeroCurrent:
      sensor::startZero();
      ui::toast("Zeroing: no load");
      break;
    case ui::Action::NextGraphWindow:
      settings.graphWindow = (settings.graphWindow + 1) % GraphHistory::WINDOWS;
      saveSettings();
      snprintf(b, sizeof b, "Graph %u min", GraphHistory::WINDOW_MIN[settings.graphWindow]);
      ui::toast(b);
      break;
    case ui::Action::NextBacklight:
      backlight::cycleLevel();
      settings.backlightIndex = backlight::levelIndex();
      saveSettings();
      snprintf(b, sizeof b, "Backlight %u%%", backlight::levelPct());
      ui::toast(b);
      break;
    default: break;
  }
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
  m.capacityMah  = settings.capacityMah;
  m.socPct       = socPct(settings.capacityMah, settings.startPct, t.mAh);
  m.hoursLeft    = hoursRemaining(settings.capacityMah, settings.startPct, t.mAh, session.emaA());
  m.uptimeS      = millis() / 1000;
  m.cellV        = cellMon.volts();
  m.cellPct      = cellMon.percent();
  m.cellState    = cellMon.state();
  m.graph        = &graph.trace(settings.graphWindow);
  m.graphMinutes = GraphHistory::WINDOW_MIN[settings.graphWindow];
  m.warnV        = settings.warnV;
  m.critV        = settings.critV;
  m.alarm        = alarmLevel();
  m.filteredV    = battAlarm.filteredV();
  m.flashOn      = (millis() / 500) % 2;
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
  formatRemaining(hoursRemaining(settings.capacityMah, settings.startPct, t.mAh, session.emaA()),
                  rem, sizeof rem);
  Serial.printf("session %s (uptime %s, sensor gaps %.1f s)\n", el, up, t.gapS);
  Serial.printf("  used    %.1f mAh  %.3f Wh\n", t.mAh, t.Wh);
  if (t.readings)
    Serial.printf("  peak    %.2f A   min %.2f V  max %.2f V\n", t.peakA, t.minV, t.maxV);
  Serial.printf("  average %.3f A (session)  %.3f A (3 min)\n", session.avgA(), session.emaA());
  Serial.printf("  SoC     %.1f %% (started %u %% of %lu mAh), %s left\n",
                socPct(settings.capacityMah, settings.startPct, t.mAh), settings.startPct,
                (unsigned long)settings.capacityMah, rem);
}

static void printHelp() {
  Serial.println(
    "Readings:    watch (1 s averages on/off), ina (registers + counters)\n"
    "Session:     stats, reset, save (to NVS and flash now)\n"
    "Logs:        list, dump <n> (CSV; current if no n), clear (all but current)\n"
    "Settings:    settings (show), defaults (restore and save)\n"
    "Cell:        cell (status), calCell <meter V>, sleep (test deep sleep)\n"
    "Calibrate:   zero (no load connected), calA <meter A>, calV <meter V>,\n"
    "             shunt <ohm>, gain <x>, vgain <x>, cal (show)\n"
    "Buttons:     a, along, b, blong (same as pressing them)\n"
    "Alarm:       alarm (status), alarm warn|crit|off|auto (force for testing)\n"
    "Bring-up:    pol, inv, rot, pattern, dim, led on|off|auto, i2c, reinit");
}

// calA/calV scale the gain so the last 1 s average matches the meter.
static void calibrateTo(bool current, float meter) {
  Calibration c = sensor::calibration();
  float shown = current ? avg1s.i : avg1s.v;
  if (!sensor::ok() || isnan(shown)) { Serial.println("no readings"); return; }
  if (current) {
    if (fabsf(shown) < 0.2f) { Serial.println("use at least 0.2 A (1 A or 5 A is better)"); return; }
    c.currentGain = ina226::gainToMatch(c.currentGain, shown, meter);
  } else {
    if (shown < 5.0f) { Serial.println("use at least 5 V"); return; }
    c.voltGain = ina226::gainToMatch(c.voltGain, shown, meter);
  }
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
    startSleep(millis(), "Sleep test: press A to wake");
  } else if (cmd == "settings") {
    printSettings();
  } else if (cmd == "defaults") {
    settings = defaultSettings(); applySettings(); saveSettings();
    Serial.println("defaults restored and saved"); printSettings();
  } else if (cmd == "cal") {
    printCal();
  } else if (cmd == "reinit") {
    sensor::forceReinit(); Serial.printf("reinit: %s\n", sensor::ok() ? "ok" : "failed");
  } else if (cmd == "i2c") {
    i2cScan();
  } else if (cmd == "a") {
    doAction(ui::buttonA(false));
  } else if (cmd == "along") {
    doAction(ui::buttonA(true));
  } else if (cmd == "b") {
    doAction(ui::buttonB(false));
  } else if (cmd == "blong") {
    doAction(ui::buttonB(true));
  } else if (cmd == "pol") {
    backlight::togglePolarity();
    Serial.printf("backlight %s\n", backlight::activeLow() ? "active-low" : "active-high");
  } else if (cmd == "inv") {
    ui::toggleInversion(); Serial.printf("inversion %s\n", ui::inverted() ? "on" : "off");
  } else if (cmd == "rot") {
    ui::toggleRotation(); Serial.printf("rotation %u\n", ui::rotation());
  } else if (cmd == "pattern") {
    ui::togglePattern();
  } else if (cmd == "dim") {
    settings.autoDim = !settings.autoDim;
    backlight::setAutoDim(settings.autoDim);
    saveSettings();
    Serial.printf("auto-dim %s\n", settings.autoDim ? "on" : "off");
  } else if (cmd == "led on") {
    ledMode = LedMode::On;
  } else if (cmd == "led off") {
    ledMode = LedMode::Off;
  } else if (cmd == "led auto") {
    ledMode = LedMode::Auto;
  } else if (cmd == "alarm") {
    const AlarmConfig& c = battAlarm.config();
    Serial.printf("alarm level %d%s, filtered %.3f V, warn %.2f V, crit %.2f V, hyst %.2f V, hold %lu ms\n",
                  (int)alarmLevel(), alarmOverride >= 0 ? " (forced)" : "", battAlarm.filteredV(),
                  c.warnV, c.critV, c.hysteresisV, (unsigned long)c.holdMs);
  } else if (cmd == "alarm warn") {
    alarmOverride = (int8_t)AlarmLevel::Warn;
  } else if (cmd == "alarm crit") {
    alarmOverride = (int8_t)AlarmLevel::Crit;
  } else if (cmd == "alarm off") {
    alarmOverride = (int8_t)AlarmLevel::None;
  } else if (cmd == "alarm auto") {
    alarmOverride = -1;
  } else {
    Serial.printf("unknown: %s (try 'help')\n", cmd.c_str());
  }
}

static void pollSerial() {
  static String buf;
  while (Serial.available()) {
    char c = Serial.read();
    if (c == '\n' || c == '\r') {
      if (buf.length()) handleCommand(buf);
      buf = "";
    } else if (buf.length() < 40) {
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

  power::releaseSleepHolds();   // before touching the LED or backlight pins
  Serial.setTxBufferSize(2048);   // room for log dumps without blocking
  Serial.begin(115200);
  pinMode(PIN_ALARM_LED, OUTPUT);
  digitalWrite(PIN_ALARM_LED, LOW);
  analogSetPinAttenuation(PIN_CELL_SENSE, ADC_11db);

  ui::begin();
  logger::begin();   // first boot formats the partition: a few seconds

  bool loaded = settings_nvs::load(settings);
  bool found = sensor::begin({settings.shuntOhm, settings.currentGain, settings.zeroA, settings.voltGain});
  applySettings();

  btnA.setPressMs(BUTTON_LONG_MS);
  btnB.setPressMs(BUTTON_LONG_MS);
  btnA.attachClick([] { doAction(ui::buttonA(false)); });
  btnA.attachLongPressStart([] { doAction(ui::buttonA(true)); });
  btnB.attachClick([] { doAction(ui::buttonB(false)); });
  btnB.attachLongPressStart([] { doAction(ui::buttonB(true)); });

  // Offer the saved session if it has anything in it. After a low-cell
  // sleep the default is Resume: a press of A to look at a still-flat cell
  // mustn't replace the saved session with an empty one.
  bool haveSaved = settings_nvs::loadSession(saved);
  if (!haveSaved) saved = {};
  if (haveSaved && saved.totals.readings > 0)
    ui::resumePrompt(saved.totals, RESUME_PROMPT_MS, power::wokeFromSleep());
  else
    beginSession(false, 0);

  esp_task_wdt_init(WDT_TIMEOUT_S, true);
  esp_task_wdt_add(nullptr);

  Serial.printf("Battery monitor. CPU %u MHz. INA226 %s. Settings %s. Woken by %s. Type 'help'.\n",
                getCpuFrequencyMhz(), found ? "found" : "NOT found",
                loaded ? "loaded" : "not saved yet: using defaults", power::wakeReason());
}

// A zero started from the menu or serial finishes ~2 s later: save it.
static void zeroUpdate() {
  static bool was = false;
  bool now = sensor::zeroing();
  if (was && !now) {
    syncCalibration();
    ui::setDraftZero(settings.zeroA);   // so saving the menu doesn't undo it
    char b[24];
    snprintf(b, sizeof b, "Zero %+.1f mA", settings.zeroA * 1000.0f);
    ui::toast(b);
    Serial.printf("zero saved: %+.2f mA\n", settings.zeroA * 1000.0f);
  }
  was = now;
}

void loop() {
  uint32_t now = millis();
  esp_task_wdt_reset();

  btnA.tick();
  btnB.tick();
  pollSerial();
  ledUpdate(now);
  doAction(ui::tick(now));   // the Resume prompt's default when it times out

  Reading r;
  if (sensor::poll(&r)) {
    latest = r;
    addReading(r);
    session.add(r.busV, r.currentA, r.tUs);
    graph.add(r.busV, r.currentA, now);
    battAlarm.add(r.busV, now);
    logger::add(r.busV, r.currentA);
  }
  alarmUpdate();
  zeroUpdate();
  cellUpdate(now);
  if (sleepAt && (int32_t)(now - sleepAt) >= 0) {
    saveSession();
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
    ui::draw(buildModel());
  }
}
