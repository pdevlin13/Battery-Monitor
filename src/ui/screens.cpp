#include "screens.h"

#include <Arduino.h>

#include "backlight.h"
#include "config.h"
#include "widgets.h"

using namespace widgets;

namespace screens {

// ---------------- Main ----------------
// y   0-16  uptime | sensor state | cell icon   (alarm banner from M6)
// y  24-72  big V            big A
// y  80-106 W                time left
// y 114-136 SoC bar          SoC %
// y 146-162 mAh used, Wh, capacity
void drawMain(TFT_eSprite& s, const UiModel& m) {
  char b[32], u[16];
  bool ok = m.sensorOk;

  // Top bar
  formatHms(m.uptimeS, u, sizeof u);
  snprintf(b, sizeof b, "UP %s", u);
  s.setTextDatum(TL_DATUM);
  s.setTextColor(col::LABEL, col::BG);
  s.drawString(b, 4, 1, 2);

  if (m.zeroing || !ok) {
    s.setTextDatum(TC_DATUM);
    s.setTextColor(m.zeroing ? col::WARN : col::BAD, col::BG);
    s.drawString(m.zeroing ? "ZEROING" : "NO SENSOR", 170, 1, 2);
  }

  if (m.cellV >= CELL_PRESENT_V) {
    snprintf(b, sizeof b, "%.2fV", m.cellV);
    s.setTextDatum(TR_DATUM);
    s.setTextColor(col::LABEL, col::BG);
    s.drawString(b, 284, 1, 2);
  }
  cellIcon(s, 290, 3, m.cellV);

  // Big V and A
  fmtVolts(b, sizeof b, m.reading.busV, ok);
  bigValue(s, b, "V", 136, 24, col::VOLTS);
  fmtAmps(b, sizeof b, m.reading.currentA, ok);
  bigValue(s, b, "A", 296, 24, col::AMPS);

  // W and time remaining
  fmtWatts(b, sizeof b, m.reading.powerW, ok);
  strncat(b, " W", sizeof b - strlen(b) - 1);
  s.setTextDatum(TL_DATUM);
  s.setTextColor(col::WATTS, col::BG);
  s.drawString(b, 4, 80, 4);

  formatRemaining(m.hoursLeft, b, sizeof b);
  s.setTextDatum(TR_DATUM);
  s.setTextColor(col::TEXT, col::BG);
  s.drawString(b, 282, 80, 4);
  s.setTextColor(col::LABEL, col::BG);
  s.drawString("left", 316, 88, 2);

  // State of charge
  socBar(s, 4, 114, 236, 22, m.socPct);
  snprintf(b, sizeof b, "%.0f%%", m.socPct);
  s.setTextDatum(TR_DATUM);
  s.setTextColor(col::TEXT, col::BG);
  s.drawString(b, 316, 112, 4);

  // Used so far
  snprintf(b, sizeof b, "%.0f mAh   %.2f Wh", m.totals.mAh, m.totals.Wh);
  s.setTextDatum(TL_DATUM);
  s.setTextColor(col::TEXT, col::BG);
  s.drawString(b, 4, 148, 2);
  snprintf(b, sizeof b, "of %.0f mAh", m.capacityMah);
  s.setTextDatum(TR_DATUM);
  s.setTextColor(col::LABEL, col::BG);
  s.drawString(b, 316, 148, 2);
}

// ---------------- Stats ----------------
void drawStats(TFT_eSprite& s, const UiModel& m) {
  const SessionTotals& t = m.totals;
  bool have = t.readings > 0;
  char b[24];

  s.setTextDatum(TL_DATUM);
  s.setTextColor(col::LABEL, col::BG);
  s.drawString("SESSION STATS", 4, 1, 2);

  // Left values are short numbers; the right column needs room for hh:mm:ss.
  const int L = 4, LW = 132, R = 150, RW = 166;
  snprintf(b, sizeof b, "%.0f", t.mAh);
  labelValue(s, L, 20, LW, "Used mAh", b);
  snprintf(b, sizeof b, "%.2f", t.Wh);
  labelValue(s, L, 52, LW, "Energy Wh", b);
  fmtAmps(b, sizeof b, m.avgA, have);
  labelValue(s, L, 84, LW, "Average A", b, col::AMPS);
  fmtAmps(b, sizeof b, t.peakA, have);
  labelValue(s, L, 116, LW, "Peak A", b, col::AMPS);

  fmtVolts(b, sizeof b, t.minV, have);
  labelValue(s, R, 20, RW, "Min V", b, col::VOLTS);
  fmtVolts(b, sizeof b, t.maxV, have);
  labelValue(s, R, 52, RW, "Max V", b, col::VOLTS);
  formatHms((uint32_t)t.elapsedS, b, sizeof b);
  labelValue(s, R, 84, RW, "Session", b);
  formatHms(m.uptimeS, b, sizeof b);
  labelValue(s, R, 116, RW, "Uptime", b);

  s.drawFastVLine(143, 22, 120, col::LABEL);

  s.setTextDatum(TL_DATUM);
  s.setTextColor(col::LABEL, col::BG);
  s.drawString("Hold A: reset session", 4, 152, 2);
  if (t.gapS >= 1.0) {
    snprintf(b, sizeof b, "gaps %.0f s", t.gapS);
    s.setTextDatum(TR_DATUM);
    s.setTextColor(col::WARN, col::BG);
    s.drawString(b, 316, 152, 2);
  }
}

// ---------------- Diagnostics (bring-up and field test) ----------------
void drawDiag(TFT_eSprite& s, const UiModel& m) {
  char b[64];
  int y = 1;
  auto line = [&](uint16_t c) {
    s.setTextColor(c, col::BG);
    s.drawString(b, 4, y, 2);
    y += 17;
  };
  s.setTextDatum(TL_DATUM);

  snprintf(b, sizeof b, "DIAGNOSTICS");
  line(col::LABEL);
  const SensorStats& st = m.sensorStats;
  snprintf(b, sizeof b, "INA226 %s  %lu/s  %lu readings", m.sensorOk ? "OK" : "FAULT",
           (unsigned long)m.readingsPerS, (unsigned long)st.readings);
  line(m.sensorOk ? col::OK : col::BAD);
  snprintf(b, sizeof b, "I2C retry %lu  err %lu  reinit %lu  stale %lu",
           (unsigned long)st.retries, (unsigned long)st.i2cErrors,
           (unsigned long)st.reinits, (unsigned long)st.stale);
  line(st.i2cErrors ? col::WARN : col::TEXT);
  snprintf(b, sizeof b, "Raw %.3f V  %.4f A  %.2f W", m.reading.busV, m.reading.currentA,
           m.reading.powerW);
  line(col::TEXT);
  snprintf(b, sizeof b, "Cell %.2f V%s", m.cellV, m.cellV < CELL_PRESENT_V ? " (USB)" : "");
  line(col::TEXT);
  snprintf(b, sizeof b, "BL %u%% %s  dim %s  rot %u  inv %s", backlight::levelPct(),
           backlight::activeLow() ? "act-LOW" : "act-HIGH", backlight::autoDim() ? "on" : "off",
           ui::rotation(), ui::inverted() ? "on" : "off");
  line(col::TEXT);
  bool a = digitalRead(PIN_BUTTON_A) == LOW, bb = digitalRead(PIN_BUTTON_B) == LOW;
  snprintf(b, sizeof b, "Buttons A:%s B:%s", a ? "DOWN" : "up", bb ? "DOWN" : "up");
  line(a || bb ? col::WARN : col::TEXT);
  snprintf(b, sizeof b, "Heap %lu free, %lu min", (unsigned long)ESP.getFreeHeap(),
           (unsigned long)ESP.getMinFreeHeap());
  line(col::TEXT);
  snprintf(b, sizeof b, "Built " __DATE__ " " __TIME__);
  line(col::LABEL);
}

// ---------------- Test pattern (bring-up) ----------------
void drawTestPattern(TFT_eSPI& tft) {
  tft.fillScreen(TFT_BLACK);
  // 1 px border on the outermost pixels: any missing edge = wrong offset.
  tft.drawRect(0, 0, tft.width(), tft.height(), TFT_WHITE);
  tft.fillRect(1, 1, 10, 10, TFT_RED);                    // top-left red
  tft.fillRect(tft.width() - 11, 1, 10, 10, TFT_GREEN);   // top-right green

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
  tft.drawString("Test pattern  12.34", 10, 70, 4);
  tft.setTextColor(TFT_DARKGREY, TFT_BLACK);
  tft.drawString("Red square = top-left. USB end?", 10, 104, 2);
  tft.drawString("'pattern' over serial to return", 10, 124, 2);
}

}  // namespace screens
