// Milestone 1: bring-up.
//
// Checks: display pins and orientation, colour order / inversion, backlight
// PWM and polarity, both buttons, alarm LED. Also shows the monitor cell ADC
// and scans I2C so the INA226 can be confirmed before Milestone 2.
//
// Buttons:
//   A short  = rotate 180° (USB end left/right)
//   A long   = toggle display inversion
//   B short  = cycle backlight 25/50/100 %
//   B long   = toggle backlight polarity (if 100 % looks dimmer than 25 %)
// Serial (115200): help, bl <pct>, pol, inv, rot, led on|off|blink, i2c

#include <Arduino.h>
#include <Wire.h>
#include <esp_task_wdt.h>
#include <TFT_eSPI.h>
#include <OneButton.h>

#include "config.h"

static TFT_eSPI tft;
static TFT_eSprite status(&tft);
static OneButton btnA(PIN_BUTTON_A, true, true);
static OneButton btnB(PIN_BUTTON_B, true, true);

static bool    blActiveLow = BL_ACTIVE_LOW;
static uint8_t blIndex     = 1;          // start at 50 %: visible either polarity
static uint8_t rotation    = 1;          // landscape; 3 = flipped
static bool    inverted    = true;       // matches TFT_INVERSION_ON
enum class LedMode { Blink, On, Off };
static LedMode ledMode     = LedMode::Blink;
static uint32_t pressCountA = 0, pressCountB = 0;
static int     i2cFound    = -1;         // -1 = not scanned yet

constexpr int STATUS_Y = 110;
constexpr int STATUS_H = 60;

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
static int i2cScan() {
  int found = 0;
  Serial.println("I2C scan:");
  for (uint8_t a = 1; a < 127; a++) {
    Wire.beginTransmission(a);
    if (Wire.endTransmission() == 0) {
      Serial.printf("  0x%02X%s\n", a, a == INA226_ADDR ? "  (INA226 expected)" : "");
      found++;
    }
  }
  if (!found) Serial.println("  none");
  return found;
}

// ---------------- Display ----------------
static void drawTestPattern() {
  tft.setRotation(rotation);
  tft.invertDisplay(inverted);
  tft.fillScreen(TFT_BLACK);

  // 1 px border on the outermost pixels: any missing edge = wrong offset.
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

static void drawStatus() {
  status.fillSprite(TFT_BLACK);
  status.setTextColor(TFT_WHITE, TFT_BLACK);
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

  uint32_t s = millis() / 1000;
  char i2c[16];
  if (i2cFound < 0) snprintf(i2c, sizeof i2c, "-");
  else snprintf(i2c, sizeof i2c, "%d dev", i2cFound);
  snprintf(line, sizeof line, "Cell %.2fV  I2C %s  %02lu:%02lu:%02lu",
           cellmV / 1000.0f, i2c,
           (unsigned long)(s / 3600), (unsigned long)(s / 60 % 60), (unsigned long)(s % 60));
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
static void handleCommand(String cmd) {
  cmd.trim();
  if (cmd == "help" || cmd.isEmpty()) {
    Serial.println("bl <25|50|100>, pol, inv, rot, led on|off|blink, i2c");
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
    rotation = rotation == 1 ? 3 : 1; drawTestPattern();
  } else if (cmd == "led on") {
    ledMode = LedMode::On;
  } else if (cmd == "led off") {
    ledMode = LedMode::Off;
  } else if (cmd == "led blink") {
    ledMode = LedMode::Blink;
  } else if (cmd == "i2c") {
    i2cFound = i2cScan();
  } else {
    Serial.printf("unknown: %s\n", cmd.c_str());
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
  status.setColorDepth(16);
  status.createSprite(320, STATUS_H);
  drawTestPattern();

  Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL, I2C_FREQ_HZ);
  i2cFound = i2cScan();

  btnA.setPressMs(BUTTON_LONG_MS);
  btnB.setPressMs(BUTTON_LONG_MS);
  btnA.attachClick([] { pressCountA++; rotation = rotation == 1 ? 3 : 1; drawTestPattern(); });
  btnA.attachLongPressStart([] { pressCountA++; inverted = !inverted; tft.invertDisplay(inverted); });
  btnB.attachClick([] { pressCountB++; blIndex = (blIndex + 1) % sizeof BL_LEVELS_PCT; backlightApply(); });
  btnB.attachLongPressStart([] { pressCountB++; blActiveLow = !blActiveLow; backlightApply(); });

  esp_task_wdt_init(WDT_TIMEOUT_S, true);
  esp_task_wdt_add(nullptr);

  Serial.printf("Bring-up ready. CPU %u MHz. Type 'help'.\n", getCpuFrequencyMhz());
}

void loop() {
  uint32_t now = millis();
  esp_task_wdt_reset();

  btnA.tick();
  btnB.tick();
  pollSerial();
  ledUpdate(now);

  static uint32_t lastDraw = 0;
  if (now - lastDraw >= UI_REFRESH_MS) {
    lastDraw = now;
    drawStatus();
  }
}
