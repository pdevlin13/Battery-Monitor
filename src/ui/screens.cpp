#include "screens.h"

#include <Arduino.h>

#include "backlight.h"
#include "config.h"
#include "widgets.h"

using namespace widgets;

namespace screens {

// Critical alarm: the voltage figure flashes red.
static uint16_t voltsColour(const UiModel& m) {
  return m.alarm == AlarmLevel::Crit && m.flashOn ? col::BAD : col::VOLTS;
}

// ---------------- Main ----------------
// y   0-16  uptime | sensor state | cell icon   (alarm banner from M6)
// y  24-72  big V            big A
// y  80-106 W                time left
// y 114-136 SoC bar          SoC %
// y 146-162 mAh used, Wh, capacity
void drawMain(TFT_eSprite& s, const UiModel& m) {
  char b[32], u[16];
  bool ok = m.sensorOk;
  bool live = ok && !m.noBattery;   // dashes rather than 0.00 with no battery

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

  if (m.cellState != CellState::Usb) {
    snprintf(b, sizeof b, "%.2fV", m.cellV);
    s.setTextDatum(TR_DATUM);
    s.setTextColor(m.cellState == CellState::Ok    ? col::LABEL
                   : m.cellState == CellState::Low ? col::WARN : col::BAD, col::BG);
    s.drawString(b, 284, 1, 2);
  }
  cellIcon(s, 290, 3, m.cellPct, m.cellState);

  // Big V and A
  fmtVolts(b, sizeof b, m.reading.busV, live);
  bigValue(s, b, "V", 136, 24, voltsColour(m));
  fmtAmps(b, sizeof b, m.reading.currentA, live);
  bigValue(s, b, "A", 296, 24, col::AMPS);

  // W and time remaining
  fmtWatts(b, sizeof b, m.reading.powerW, live);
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
  snprintf(b, sizeof b, "%s, %.0f mAh", m.batteryName ? m.batteryName : "", m.capacityMah);
  s.setTextDatum(TR_DATUM);
  s.setTextColor(col::LABEL, col::BG);
  s.drawString(b, 316, 148, 2);
}

// ---------------- Graph ----------------
// y   0-15  window | live V and A
// y  18-89  V trace (alarm thresholds dashed)      max / V / min labels
// y  96-167 A trace (always includes 0 A)          max / A / min labels
// Each point is 2 px wide: a dim min-max band with the mean as a bright line.
namespace {
constexpr int PX = 2;                              // pixels per point
constexpr int PLOT_X = 2;
constexpr int PLOT_W = Trace::CAPACITY * PX;       // 240
constexpr int PLOT_H = 72;
constexpr int V_Y = 18, A_Y = 96;
constexpr uint16_t FRAME_COL = 0x4208;             // grey (0x2945 turns olive in 8-bit)
constexpr uint16_t DIM_V = 0x630C;                 // grey band behind V
constexpr uint16_t DIM_A = 0x0310;                 // dark cyan band behind A

int yFor(float val, const AxisRange& r, int top) {
  float f = (r.hi - val) / (r.hi - r.lo);
  int y = top + (int)(f * (PLOT_H - 1) + 0.5f);
  return y < top ? top : y > top + PLOT_H - 1 ? top + PLOT_H - 1 : y;
}

void dashedLine(TFT_eSprite& s, int y, uint16_t c) {
  for (int x = PLOT_X; x < PLOT_X + PLOT_W; x += 6) s.drawFastHLine(x, y, 3, c);
}

void plot(TFT_eSprite& s, const Trace& t, bool amps, const AxisRange& r, int top,
          uint16_t bright, uint16_t dim) {
  s.drawRect(PLOT_X - 1, top - 1, PLOT_W + 2, PLOT_H + 2, FRAME_COL);
  if (!r.valid) return;
  if (amps && r.lo < 0) dashedLine(s, yFor(0.0f, r, top), FRAME_COL);

  // Newest (the interval in progress) at the right edge.
  int prevX = -1, prevY = 0;
  for (int age = Trace::CAPACITY - 1; age >= 0; age--) {
    const TracePoint* p;
    if (age == 0) p = &t.partial();
    else if (age <= t.count()) p = &t.at(t.count() - age);
    else continue;
    if (!p->n) { prevX = -1; continue; }   // gap: break the line

    int x = PLOT_X + (Trace::CAPACITY - 1 - age) * PX;
    int yHi = yFor(amps ? p->aMax : p->vMax, r, top);
    int yLo = yFor(amps ? p->aMin : p->vMin, r, top);
    int yMean = yFor(amps ? p->aMean : p->vMean, r, top);
    s.fillRect(x, yHi, PX, yLo - yHi + 1, dim);
    if (prevX >= 0) s.drawLine(prevX, prevY, x, yMean, bright);
    s.drawFastHLine(x, yMean, PX, bright);
    prevX = x + PX - 1;
    prevY = yMean;
  }
}

void sideLabels(TFT_eSprite& s, const AxisRange& r, bool amps, int top, uint16_t c) {
  const int x = 318;
  char b[12];
  s.setTextDatum(TR_DATUM);
  s.setTextColor(c, col::BG);
  s.drawString(amps ? "A" : "V", x, top + PLOT_H / 2 - 13, 4);
  if (!r.valid) return;
  s.setTextColor(col::TEXT, col::BG);
  if (amps) fmtAmps(b, sizeof b, r.dataMax, true);
  else      fmtVolts(b, sizeof b, r.dataMax, true);
  s.drawString(b, x, top - 1, 2);
  if (amps) fmtAmps(b, sizeof b, r.dataMin, true);
  else      fmtVolts(b, sizeof b, r.dataMin, true);
  s.setTextDatum(BR_DATUM);
  s.drawString(b, x, top + PLOT_H + 1, 2);
}
}  // namespace

void drawGraph(TFT_eSprite& s, const UiModel& m) {
  char b[32], v[12], a[12];

  snprintf(b, sizeof b, "GRAPH  %u min", m.graphMinutes);
  s.setTextDatum(TL_DATUM);
  s.setTextColor(col::LABEL, col::BG);
  s.drawString(b, 4, 0, 2);

  fmtVolts(v, sizeof v, m.reading.busV, m.sensorOk);
  fmtAmps(a, sizeof a, m.reading.currentA, m.sensorOk);
  snprintf(b, sizeof b, "%s V", v);
  s.setTextDatum(TR_DATUM);
  s.setTextColor(voltsColour(m), col::BG);
  s.drawString(b, 236, 0, 2);
  snprintf(b, sizeof b, "%s A", a);
  s.setTextColor(col::AMPS, col::BG);
  s.drawString(b, 318, 0, 2);

  if (!m.graph) return;
  const Trace& t = *m.graph;
  AxisRange vr = voltRange(t);
  AxisRange ar = ampRange(t);

  if (vr.valid) {   // thresholds first so the trace draws over them
    if (m.warnV > vr.lo && m.warnV < vr.hi) dashedLine(s, yFor(m.warnV, vr, V_Y), col::WARN);
    if (m.critV > vr.lo && m.critV < vr.hi) dashedLine(s, yFor(m.critV, vr, V_Y), col::BAD);
  }
  plot(s, t, false, vr, V_Y, col::VOLTS, DIM_V);
  plot(s, t, true, ar, A_Y, col::AMPS, DIM_A);

  sideLabels(s, vr, false, V_Y, col::VOLTS);
  sideLabels(s, ar, true, A_Y, col::AMPS);

  if (!vr.valid) {
    s.setTextDatum(MC_DATUM);
    s.setTextColor(col::LABEL, col::BG);
    s.drawString("No readings yet", PLOT_X + PLOT_W / 2, 92, 2);
  }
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
  s.drawString("Double: menu, then Reset session", 4, 152, 2);
  if (t.gapS >= 1.0) {
    snprintf(b, sizeof b, "gaps %.0f s", t.gapS);
    s.setTextDatum(TR_DATUM);
    s.setTextColor(col::WARN, col::BG);
    s.drawString(b, 316, 152, 2);
  }
}

// ---------------- Menu ----------------
// Five rows of the ten items, scrolling with the selection. While editing,
// the value being changed is framed in yellow and shows the draft.
void drawMenu(TFT_eSprite& s, const Settings& live, const Settings& draft, int item,
              bool editing) {
  constexpr int ROWS = 5, ROW_H = 26, TOP = 20;
  constexpr uint16_t SEL_BG = 0x4208;   // neutral grey after 8-bit reduction
  char b[24];

  s.setTextDatum(TL_DATUM);
  s.setTextColor(col::LABEL, col::BG);
  s.drawString(editing ? "MENU: EDITING" : "MENU", 4, 0, 2);
  snprintf(b, sizeof b, "%d / %d", item + 1, (int)menu::COUNT);
  s.setTextDatum(TR_DATUM);
  s.drawString(b, 316, 0, 2);

  int first = item - ROWS / 2;
  if (first > menu::COUNT - ROWS) first = menu::COUNT - ROWS;
  if (first < 0) first = 0;

  for (int r = 0; r < ROWS && first + r < menu::COUNT; r++) {
    int i = first + r, y = TOP + r * ROW_H;
    bool sel = i == item;
    uint16_t bg = sel ? SEL_BG : col::BG;
    if (sel) s.fillRect(0, y, 316, ROW_H, bg);

    s.setTextDatum(ML_DATUM);
    s.setTextColor(sel ? col::TEXT : col::LABEL, bg);
    s.drawString(menu::label(i), 6, y + ROW_H / 2, 2);

    menu::format(editing ? draft : live, i, b, sizeof b);   // draft: a battery choice previews its own rows
    s.setTextDatum(MR_DATUM);
    s.setTextColor(sel ? col::WATTS : col::TEXT, bg);
    int w = s.drawString(b, 310, y + ROW_H / 2, 4);   // font 4 is 26 px: fills the row
    if (sel && editing) {
      s.drawRect(310 - w - 5, y, w + 10, ROW_H, col::WATTS);
      s.drawRect(310 - w - 4, y + 1, w + 8, ROW_H - 2, col::WATTS);
    }
  }

  // Scroll position
  int barH = 130 * ROWS / menu::COUNT;
  int barY = TOP + (130 - barH) * first / (menu::COUNT - ROWS);
  s.fillRect(318, barY, 2, barH, col::LABEL);

  const char* hint = editing                ? "Press: change       Hold: save"
                     : item == menu::Reset  ? "Double: next item   Hold: reset..."
                     : item == menu::Exit   ? "Double: next item   Hold: exit"
                                            : "Double: next item   Hold: change";
  s.setTextDatum(TL_DATUM);
  s.setTextColor(col::LABEL, col::BG);
  s.drawString(hint, 4, 153, 2);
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
  static const char* const kLevel[] = {"none", "WARNING", "CRITICAL"};
  static const char* const kCell[] = {"USB", "ok", "LOW", "FLAT"};
  snprintf(b, sizeof b, "Filtered %.3f V  alarm %s   Cell %.2f V %s", m.filteredV,
           kLevel[(int)m.alarm], m.cellV, kCell[(int)m.cellState]);
  line(m.alarm == AlarmLevel::None ? col::TEXT : m.alarm == AlarmLevel::Warn ? col::WARN : col::BAD);
  snprintf(b, sizeof b, "BL %u%% %s  dim %s  rot %u  inv %s", backlight::levelPct(),
           backlight::activeLow() ? "act-LOW" : "act-HIGH", backlight::autoDim() ? "on" : "off",
           ui::rotation(), ui::inverted() ? "on" : "off");
  line(col::TEXT);
  bool down = digitalRead(PIN_BUTTON) == LOW;
  snprintf(b, sizeof b, "Button %s", down ? "DOWN" : "up");
  line(down ? col::WARN : col::TEXT);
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
