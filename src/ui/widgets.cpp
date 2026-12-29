#include "widgets.h"

#include <math.h>

#include "config.h"
#include "stats.h"

namespace widgets {

void bigValue(TFT_eSprite& s, const char* text, const char* unit, int rightX, int y,
              uint16_t colour) {
  s.setTextColor(colour, col::BG);
  s.setTextDatum(TR_DATUM);
  s.drawString(text, rightX, y, 7);
  s.setTextDatum(TL_DATUM);
  s.drawString(unit, rightX + 3, y + 22, 4);
}

void labelValue(TFT_eSprite& s, int x, int y, int w, const char* label, const char* value,
                uint16_t colour) {
  s.setTextDatum(BL_DATUM);
  s.setTextColor(col::LABEL, col::BG);
  s.drawString(label, x, y + 24, 2);
  s.setTextDatum(BR_DATUM);
  s.setTextColor(colour, col::BG);
  s.drawString(value, x + w, y + 26, 4);
}

void socBar(TFT_eSprite& s, int x, int y, int w, int h, float pct) {
  if (pct < 0) pct = 0;
  if (pct > 100) pct = 100;
  uint16_t c = pct > 25 ? col::OK : pct > 10 ? col::WARN : col::BAD;
  s.drawRect(x, y, w, h, col::LABEL);
  int fill = (int)((w - 4) * pct / 100.0f + 0.5f);
  if (fill > 0) s.fillRect(x + 2, y + 2, fill, h - 4, c);
}

void cellIcon(TFT_eSprite& s, int x, int y, float pct, CellState state) {
  if (state == CellState::Usb) {
    // On USB the cell can't be read (the HW-656 has none plugged in; the
    // T-Display-S3's charger lifts the reading): an outline with a bolt.
    s.drawRect(x, y, 23, 12, col::TEXT);
    s.fillRect(x + 23, y + 3, 3, 6, col::TEXT);
    s.fillTriangle(x + 14, y + 1, x + 7, y + 7, x + 12, y + 7, col::OK);
    s.fillTriangle(x + 11, y + 5, x + 16, y + 5, x + 9, y + 11, col::OK);
    return;
  }
  uint16_t c = state == CellState::Ok ? col::OK : state == CellState::Low ? col::WARN : col::BAD;
  s.drawRect(x, y, 23, 12, state == CellState::Ok ? col::TEXT : c);
  s.fillRect(x + 23, y + 3, 3, 6, state == CellState::Ok ? col::TEXT : c);
  int fill = (int)(19 * pct / 100.0f + 0.5f);
  if (fill < 1) fill = 1;   // always a sliver, so the icon never looks empty-but-OK
  s.fillRect(x + 2, y + 2, fill, 8, c);
}

void messageBox(TFT_eSprite& s, int y, int h, uint16_t border, const char* line1,
                const char* line2) {
  int x = 30, w = s.width() - 60;
  s.fillRect(x, y, w, h, col::BG);
  s.drawRect(x, y, w, h, border);
  s.drawRect(x + 1, y + 1, w - 2, h - 2, border);
  s.setTextDatum(MC_DATUM);
  s.setTextColor(col::TEXT, col::BG);
  if (line2) {
    s.drawString(line1, x + w / 2, y + h / 2 - 12, 4);
    s.setTextColor(col::LABEL, col::BG);
    s.drawString(line2, x + w / 2, y + h / 2 + 16, 2);
  } else {
    s.drawString(line1, x + w / 2, y + h / 2, 4);
  }
}

void alarmOverlay(TFT_eSprite& s, bool critical, float filteredV, bool flashOn,
                  int shiftX, int shiftY, int bannerW) {
  const int W = s.width(), H = s.height();
  if (critical && flashOn) {
    // The part of the picture that lands on the panel (the sprite is panel-sized).
    int x0 = shiftX < 0 ? -shiftX : 0, y0 = shiftY < 0 ? -shiftY : 0;
    int bw = W - abs(shiftX), bh = H - abs(shiftY);
    for (int i = 0; i < 3; i++) s.drawRect(x0 + i, y0 + i, bw - 2 * i, bh - 2 * i, col::BAD);
  }

  uint16_t bg = critical ? col::BAD : col::WARN;
  uint16_t fg = critical ? col::TEXT : col::BG;
  int bw = bannerW > 0 ? bannerW : W;
  s.fillRect(0, 0, bw, 17, bg);
  char b[40];
  snprintf(b, sizeof b, critical ? "BATTERY CRITICAL  %.2f V" : "LOW BATTERY  %.2f V", filteredV);
  s.setTextDatum(TC_DATUM);
  s.setTextColor(fg, bg);
  s.drawString(b, bw / 2, 1, 2);
}

void highCurrentBanner(TFT_eSprite& s, bool continuous, float maxA, int width) {
  int w = width > 0 ? width : s.width();
  s.fillRect(0, 0, w, 17, col::WARN);
  char b[40];
  if (continuous) snprintf(b, sizeof b, "HIGH CURRENT  over 8 A for 30 s");
  else snprintf(b, sizeof b, "HIGH CURRENT  %.1f A", maxA);
  s.setTextDatum(TC_DATUM);
  s.setTextColor(col::BG, col::WARN);
  s.drawString(b, w / 2, 1, 2);
}

void noBatteryBanner(TFT_eSprite& s, uint32_t sleepInS, int width) {
  int w = width > 0 ? width : s.width();
  s.fillRect(0, 0, w, 17, col::LABEL);
  char b[40];
  if (sleepInS == UINT32_MAX)   // power save off
    snprintf(b, sizeof b, "NO BATTERY");
  else
    snprintf(b, sizeof b, "NO BATTERY   sleep in %lu min", (unsigned long)((sleepInS + 59) / 60));
  s.setTextDatum(TC_DATUM);
  s.setTextColor(col::BG, col::LABEL);
  s.drawString(b, w / 2, 1, 2);
}

void confirmReset(TFT_eSprite& s) {
  messageBox(s, 40, 80, col::BAD, "Reset session?", "Hold again: reset   Press: cancel");
}

void resumePrompt(TFT_eSprite& s, double mAh, double elapsedS, uint32_t secondsLeft,
                  bool resume) {
  const int x = 30, y = 24, w = s.width() - 60, h = 122, cx = x + w / 2;
  s.fillRect(x, y, w, h, col::BG);
  s.drawRect(x, y, w, h, col::AMPS);
  s.drawRect(x + 1, y + 1, w - 2, h - 2, col::AMPS);
  char b[40], t[16];
  s.setTextDatum(TC_DATUM);
  s.setTextColor(col::TEXT, col::BG);
  s.drawString("Resume session?", cx, y + 8, 4);
  formatHms((uint32_t)elapsedS, t, sizeof t);
  snprintf(b, sizeof b, "Saved: %.0f mAh in %s", mAh, t);
  s.drawString(b, cx, y + 38, 2);

  // The two choices; the highlighted one is taken when the time runs out.
  const char* names[2] = {"Resume", "New"};
  for (int i = 0; i < 2; i++) {
    bool on = (i == 0) == resume;
    int bx = cx - 104 + i * 108, by = y + 60, bw = 100, bh = 26;
    if (on) s.fillRect(bx, by, bw, bh, col::AMPS);
    else s.drawRect(bx, by, bw, bh, col::LABEL);
    s.setTextDatum(MC_DATUM);
    s.setTextColor(on ? col::BG : col::LABEL, on ? col::AMPS : col::BG);
    s.drawString(names[i], bx + bw / 2, by + bh / 2, 2);
  }

  snprintf(b, sizeof b, "Double: switch   Hold: OK   (%lu s)", (unsigned long)secondsLeft);
  s.setTextDatum(TC_DATUM);
  s.setTextColor(col::WARN, col::BG);
  s.drawString(b, cx, y + 98, 2);
}

void toast(TFT_eSprite& s, const char* msg) {
  messageBox(s, 106, 52, col::LABEL, msg, nullptr);
}

void fmtVolts(char* b, size_t n, float v, bool ok) {
  if (!ok) { snprintf(b, n, "--.--"); return; }
  snprintf(b, n, "%.2f", v);
}

void fmtAmps(char* b, size_t n, float a, bool ok) {
  if (!ok) { snprintf(b, n, "-.--"); return; }
  if (fabsf(a) < 0.005f) a = 0.0f;   // no "-0.00"
  snprintf(b, n, fabsf(a) < 9.995f ? "%.2f" : "%.1f", a);
}

void fmtWatts(char* b, size_t n, float w, bool ok) {
  if (!ok) { snprintf(b, n, "--.-"); return; }
  if (fabsf(w) < 0.05f) w = 0.0f;
  snprintf(b, n, "%.1f", w);
}

}  // namespace widgets
