#include "widgets.h"

#include <math.h>

#include "config.h"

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

void cellIcon(TFT_eSprite& s, int x, int y, float cellV) {
  if (cellV < CELL_PRESENT_V) {
    s.setTextDatum(TL_DATUM);
    s.setTextColor(col::LABEL, col::BG);
    s.drawString("USB", x, y - 1, 2);
    return;
  }
  // Rough linear map for now; Milestone 8 replaces it with a Li-ion curve.
  float pct = (cellV - CELL_SLEEP_V) / (4.2f - CELL_SLEEP_V);
  if (pct < 0) pct = 0;
  if (pct > 1) pct = 1;
  uint16_t c = cellV > CELL_WARN_V + 0.2f ? col::OK : cellV > CELL_WARN_V ? col::WARN : col::BAD;
  s.drawRect(x, y, 23, 12, col::TEXT);
  s.fillRect(x + 23, y + 3, 3, 6, col::TEXT);
  int fill = (int)(19 * pct + 0.5f);
  if (fill > 0) s.fillRect(x + 2, y + 2, fill, 8, c);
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

void alarmOverlay(TFT_eSprite& s, bool critical, float filteredV, bool flashOn) {
  const int W = s.width(), H = s.height();
  if (critical && flashOn)
    for (int i = 0; i < 3; i++) s.drawRect(i, i, W - 2 * i, H - 2 * i, col::BAD);

  uint16_t bg = critical ? col::BAD : col::WARN;
  uint16_t fg = critical ? col::TEXT : col::BG;
  s.fillRect(0, 0, W, 17, bg);
  char b[40];
  snprintf(b, sizeof b, critical ? "BATTERY CRITICAL  %.2f V" : "LOW BATTERY  %.2f V", filteredV);
  s.setTextDatum(TC_DATUM);
  s.setTextColor(fg, bg);
  s.drawString(b, W / 2, 1, 2);
}

void confirmReset(TFT_eSprite& s) {
  messageBox(s, 40, 80, col::BAD, "Reset session?", "A = reset     B = cancel");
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
