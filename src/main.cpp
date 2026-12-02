// Milestones 2-3: INA226 readings, calibration, I2C recovery and session
// statistics (serial "stats" / "reset" until the Stats screen in Milestone 4).
// Milestone 1 bring-up checks are still here until the hardware is confirmed.
//
// Screen: live V, A, W on top; diagnostics (buttons, backlight, cell,
// I2C errors, uptime) along the bottom.
//
// Buttons:
//   A short  = rotate 180° (USB end left/right)
//   A long   = show/hide the display test pattern
//   B short  = cycle backlight 25/50/100 %
//   B long   = toggle backlight polarity (if 100 % looks dimmer than 25 %)
//
// Serial (115200), type 'help'. Calibration values are not saved yet
// (Settings is Milestone 7): note what 'cal' prints and put it in config.h.

#include <Arduino.h>
#include <Wire.h>
#include <esp_task_wdt.h>
#include <TFT_eSPI.h>
#include <OneButton.h>
#include <math.h>

#include "config.h"
#include "ina226_math.h"
#include "sensor.h"
#include "stats.h"

static TFT_eSPI tft;
static TFT_eSprite readout(&tft);
static TFT_eSprite status(&tft);
static OneButton btnA(PIN_BUTTON_A, true, true);
static OneButton btnB(PIN_BUTTON_B, true, true);

static bool    blActiveLow = BL_ACTIVE_LOW;
static uint8_t blIndex     = 1;          // start at 50 %: visible either polarity
static uint8_t rotation    = 1;          // landscape; 3 = flipped
static bool    inverted    = true;       // matches TFT_INVERSION_ON
static bool    showPattern = false;
enum class LedMode { Blink, On, Off };
static LedMode ledMode     = LedMode::Blink;
static uint32_t pressCountA = 0, pressCountB = 0;

static Reading latest = {};
static Stats   session(STATS_EMA_TAU_S, STATS_MAX_GAP_S);
static bool    watch  = false;           // print 1 s averages to serial

// 1 s averages, for calibrating against a multimeter.
static struct {
  double   sumV = 0, sumI = 0;
  uint32_t n = 0;
  float    v = NAN, i = NAN;             // last completed second
  uint32_t rate = 0;                     // readings in that second
} avg1s;

constexpr int READOUT_H = 110;
constexpr int STATUS_Y  = 110;
constexpr int STATUS_H  = 60;

// ---------------- Backlight ----------------
static void backlightApply() {
  uint8_t pct  = BL_LEVELS_PCT[blIndex];
  uint32_t max = (1u << BL_PWM_BITS) - 1;
  uint32_t duty = (uint32_t)pct * max / 100;
  if (blActiveLow) duty = max - duty;
  ledcWrite(BL_PWM_CHANNEL, duty);
}

static void backlightInit() {
  ledcSetup(BL_PWM_CHANNEL, BL_PWM_FREQ_HZ, BL_PWM_BITS);
  ledcAttachPin(PIN_BACKLIGHT, BL_PWM_CHANNEL);
  backlightApply();
}

// ---------------- I2C ----------------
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

// ---------------- Display ----------------
static void drawTestPattern() {
  // 1 px border on the outermost pixels: any missing edge = wrong offset.
  tft.fillRect(0, 0, tft.width(), READOUT_H, TFT_BLACK);
  tft.drawRect(0, 0, tft.width(), tft.height(), TFT_WHITE);
  // Corner markers to show orientation.
  tft.fillRect(1, 1, 10, 10, TFT_RED);                       // top-left red
  tft.fillRect(tft.width() - 11, 1, 10, 10, TFT_GREEN);      // top-right green

  // Labelled colour bars: label must match the colour shown.
  const struct { uint16_t c; const char* n; uint16_t fg; } bars[] = {
    {TFT_RED, "RED", TFT_WHITE}, {TFT_GREEN, "GREEN", TFT_BLACK},
    {TFT_BLUE, "BLUE", TFT_WHITE}, {TFT_WHITE, "WHITE", TFT_BLACK},
    {TFT_ORANGE, "AMBER", TFT_BLACK},
  };
  int bw = (tft.width() - 20) / 5;
  for (int i = 0; i < 5; i++) {
    int x = 10 + i * bw;
    tft.fillRect(x, 16, bw - 4, 40, bars[i].c);
    tft.setTextColor(bars[i].fg, bars[i].c);
    tft.setTextDatum(MC_DATUM);
    tft.drawString(bars[i].n, x + (bw - 4) / 2, 36, 2);
  }

  tft.setTextDatum(TL_DATUM);
  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  tft.drawString("Bring-up  12.34", 10, 64, 4);
  tft.setTextColor(TFT_DARKGREY, TFT_BLACK);
  tft.drawString("Red square = top-left. USB end?", 10, 92, 2);
}

static void redrawAll() {
  tft.setRotation(rotation);
  tft.invertDisplay(inverted);
  tft.fillScreen(TFT_BLACK);
  if (showPattern) drawTestPattern();
}

// Big digits in font 7 (7-segment), unit in font 4 beside them.
static void drawValue(const char* text, const char* unit, int rightX, uint16_t colour) {
  readout.setTextColor(colour, TFT_BLACK);
  readout.setTextDatum(TR_DATUM);
  readout.drawString(text, rightX - 18, 4, 7);
  readout.setTextDatum(TL_DATUM);
  readout.drawString(unit, rightX - 16, 26, 4);
}

static void drawReadout() {
  readout.fillSprite(TFT_BLACK);
  bool ok = sensor::ok();
  char v[12], a[12], w[24];

  if (ok) {
    float i = latest.currentA;
    if (fabsf(i) < 0.005f) i = 0.0f;           // no "-0.00"
    snprintf(v, sizeof v, "%.2f", latest.busV);
    snprintf(a, sizeof a, fabsf(i) < 10.0f ? "%.2f" : "%.1f", i);
    snprintf(w, sizeof w, "%.1f W", latest.powerW < 0.05f && latest.powerW > -0.05f ? 0.0f : latest.powerW);
  } else {
    strcpy(v, "--.--");
    strcpy(a, "-.--");
    strcpy(w, "--.- W");
  }

  drawValue(v, "V", 160, TFT_WHITE);
  drawValue(a, "A", 320, TFT_CYAN);

  readout.setTextDatum(TL_DATUM);
  readout.setTextColor(TFT_YELLOW, TFT_BLACK);
  readout.drawString(w, 10, 66, 4);

  char mah[16];
  snprintf(mah, sizeof mah, "%.0f mAh", session.totals().mAh);
  readout.setTextColor(TFT_WHITE, TFT_BLACK);
  readout.drawString(mah, 120, 66, 4);

  readout.setTextDatum(TR_DATUM);
  char s[24];
  if (sensor::zeroing()) {
    readout.setTextColor(TFT_ORANGE, TFT_BLACK);
    snprintf(s, sizeof s, "ZEROING...");
  } else if (ok) {
    readout.setTextColor(TFT_GREEN, TFT_BLACK);
    snprintf(s, sizeof s, "INA OK %lu/s", (unsigned long)avg1s.rate);
  } else {
    readout.setTextColor(TFT_RED, TFT_BLACK);
    snprintf(s, sizeof s, "NO SENSOR");
  }
  readout.drawString(s, 310, 92, 2);

  readout.pushSprite(0, 0);
}

static void drawStatus() {
  status.fillSprite(TFT_BLACK);
  status.setTextDatum(TL_DATUM);

  bool a = digitalRead(PIN_BUTTON_A) == LOW;
  bool b = digitalRead(PIN_BUTTON_B) == LOW;
  uint32_t cellmV = analogReadMilliVolts(PIN_CELL_SENSE) * CELL_DIVIDER_RATIO;

  char line[64];
  snprintf(line, sizeof line, "A:%s (%lu)  B:%s (%lu)",
           a ? "DOWN" : "up", (unsigned long)pressCountA,
           b ? "DOWN" : "up", (unsigned long)pressCountB);
  status.setTextColor(a || b ? TFT_YELLOW : TFT_WHITE, TFT_BLACK);
  status.drawString(line, 10, 0, 2);

  status.setTextColor(TFT_WHITE, TFT_BLACK);
  snprintf(line, sizeof line, "BL %u%% %s  inv:%s  rot:%u",
           BL_LEVELS_PCT[blIndex], blActiveLow ? "act-LOW" : "act-HIGH",
           inverted ? "on" : "off", rotation);
  status.drawString(line, 10, 18, 2);

  const SensorStats& st = sensor::stats();
  uint32_t s = millis() / 1000;
  snprintf(line, sizeof line, "Cell %.2fV  err %lu  re %lu  %02lu:%02lu:%02lu",
           cellmV / 1000.0f, (unsigned long)st.i2cErrors, (unsigned long)st.reinits,
           (unsigned long)(s / 3600), (unsigned long)(s / 60 % 60), (unsigned long)(s % 60));
  status.setTextColor(st.i2cErrors ? TFT_ORANGE : TFT_WHITE, TFT_BLACK);
  status.drawString(line, 10, 36, 2);

  status.pushSprite(0, STATUS_Y);
}

// ---------------- LED ----------------
static void ledUpdate(uint32_t now) {
  bool held = digitalRead(PIN_BUTTON_A) == LOW || digitalRead(PIN_BUTTON_B) == LOW;
  bool on;
  switch (ledMode) {
    case LedMode::On:  on = true; break;
    case LedMode::Off: on = false; break;
    default:           on = held || (now / 500) % 2;  // 1 Hz, solid while a button is held
  }
  digitalWrite(PIN_ALARM_LED, on);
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
  formatRemaining(hoursRemaining(DEFAULT_CAPACITY_MAH, DEFAULT_START_PCT, t.mAh, session.emaA()),
                  rem, sizeof rem);
  Serial.printf("session %s (uptime %s, sensor gaps %.1f s)\n", el, up, t.gapS);
  Serial.printf("  used    %.1f mAh  %.3f Wh\n", t.mAh, t.Wh);
  if (t.readings)
    Serial.printf("  peak    %.2f A   min %.2f V  max %.2f V\n", t.peakA, t.minV, t.maxV);
  Serial.printf("  average %.3f A (session)  %.3f A (3 min)\n", session.avgA(), session.emaA());
  Serial.printf("  SoC     %.1f %% of %.0f mAh, %s left\n",
                socPct(DEFAULT_CAPACITY_MAH, DEFAULT_START_PCT, t.mAh), DEFAULT_CAPACITY_MAH, rem);
}

static void printHelp() {
  Serial.println(
    "Readings:    watch (1 s averages on/off), ina (registers + counters)\n"
    "Session:     stats, reset\n"
    "Calibrate:   zero (no load connected), calA <meter A>, calV <meter V>,\n"
    "             shunt <ohm>, gain <x>, vgain <x>, cal (show)\n"
    "Bring-up:    bl <25|50|100>, pol, inv, rot, pattern, led on|off|blink,\n"
    "             i2c (scan), reinit");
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
  printCal();
}

static void handleCommand(String cmd) {
  cmd.trim();
  Calibration c = sensor::calibration();
  if (cmd == "help" || cmd.isEmpty()) {
    printHelp(); return;
  } else if (cmd == "watch") {
    watch = !watch; return;
  } else if (cmd == "stats") {
    printStats(); return;
  } else if (cmd == "reset") {
    session.reset(); Serial.println("session reset"); return;
  } else if (cmd == "ina") {
    sensor::dumpRegisters(Serial); return;
  } else if (cmd == "zero") {
    sensor::startZero(); Serial.println("zeroing: keep the load disconnected"); return;
  } else if (cmd.startsWith("calA ")) {
    calibrateTo(true, cmd.substring(5).toFloat()); return;
  } else if (cmd.startsWith("calV ")) {
    calibrateTo(false, cmd.substring(5).toFloat()); return;
  } else if (cmd.startsWith("shunt ")) {
    float r = cmd.substring(6).toFloat();
    if (r < 0.001f || r > 0.1f) { Serial.println("shunt must be 0.001-0.1 ohm"); return; }
    c.shuntOhm = r; sensor::setCalibration(c); printCal(); return;
  } else if (cmd.startsWith("gain ")) {
    c.currentGain = cmd.substring(5).toFloat(); sensor::setCalibration(c); printCal(); return;
  } else if (cmd.startsWith("vgain ")) {
    c.voltGain = cmd.substring(6).toFloat(); sensor::setCalibration(c); printCal(); return;
  } else if (cmd == "cal") {
    printCal(); return;
  } else if (cmd == "reinit") {
    sensor::forceReinit(); Serial.printf("reinit: %s\n", sensor::ok() ? "ok" : "failed"); return;
  } else if (cmd == "i2c") {
    i2cScan(); return;
  } else if (cmd.startsWith("bl ")) {
    int pct = cmd.substring(3).toInt();
    for (uint8_t i = 0; i < sizeof BL_LEVELS_PCT; i++)
      if (BL_LEVELS_PCT[i] == pct) blIndex = i;
    backlightApply();
  } else if (cmd == "pol") {
    blActiveLow = !blActiveLow; backlightApply();
  } else if (cmd == "inv") {
    inverted = !inverted; tft.invertDisplay(inverted);
  } else if (cmd == "rot") {
    rotation = rotation == 1 ? 3 : 1; redrawAll();
  } else if (cmd == "pattern") {
    showPattern = !showPattern; redrawAll();
  } else if (cmd == "led on") {
    ledMode = LedMode::On;
  } else if (cmd == "led off") {
    ledMode = LedMode::Off;
  } else if (cmd == "led blink") {
    ledMode = LedMode::Blink;
  } else {
    Serial.printf("unknown: %s (try 'help')\n", cmd.c_str());
    return;
  }
  Serial.printf("ok: BL %u%% %s, inv %d, rot %u\n", BL_LEVELS_PCT[blIndex],
                blActiveLow ? "active-low" : "active-high", inverted, rotation);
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
  if (watch) {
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

  Serial.begin(115200);
  pinMode(PIN_ALARM_LED, OUTPUT);
  digitalWrite(PIN_ALARM_LED, LOW);
  analogSetPinAttenuation(PIN_CELL_SENSE, ADC_11db);

  backlightInit();
  tft.init();
  readout.setColorDepth(16);
  readout.createSprite(320, READOUT_H);
  status.setColorDepth(16);
  status.createSprite(320, STATUS_H);
  redrawAll();

  bool found = sensor::begin({DEFAULT_SHUNT_OHM, DEFAULT_GAIN, DEFAULT_ZERO_A, DEFAULT_VOLT_GAIN});

  btnA.setPressMs(BUTTON_LONG_MS);
  btnB.setPressMs(BUTTON_LONG_MS);
  btnA.attachClick([] { pressCountA++; rotation = rotation == 1 ? 3 : 1; redrawAll(); });
  btnA.attachLongPressStart([] { pressCountA++; showPattern = !showPattern; redrawAll(); });
  btnB.attachClick([] { pressCountB++; blIndex = (blIndex + 1) % sizeof BL_LEVELS_PCT; backlightApply(); });
  btnB.attachLongPressStart([] { pressCountB++; blActiveLow = !blActiveLow; backlightApply(); });

  esp_task_wdt_init(WDT_TIMEOUT_S, true);
  esp_task_wdt_add(nullptr);

  Serial.printf("Battery monitor, Milestone 2. CPU %u MHz. INA226 %s. Type 'help'.\n",
                getCpuFrequencyMhz(), found ? "found" : "NOT found");
}

void loop() {
  uint32_t now = millis();
  esp_task_wdt_reset();

  btnA.tick();
  btnB.tick();
  pollSerial();
  ledUpdate(now);

  Reading r;
  if (sensor::poll(&r)) {
    latest = r;
    addReading(r);
    session.add(r.busV, r.currentA, r.tUs);
  }

  static uint32_t lastSecond = 0;
  if (now - lastSecond >= 1000) {
    lastSecond = now;
    rollAverage();
  }

  static uint32_t lastDraw = 0;
  if (now - lastDraw >= UI_REFRESH_MS) {
    lastDraw = now;
    if (!showPattern) drawReadout();
    drawStatus();
  }
}
