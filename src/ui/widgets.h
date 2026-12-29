#pragma once
// Reusable drawing pieces. All draw into a sprite; nothing touches the panel.

#include <TFT_eSPI.h>

#include "cell.h"

namespace col {
constexpr uint16_t BG      = TFT_BLACK;
constexpr uint16_t VOLTS   = TFT_WHITE;
constexpr uint16_t AMPS    = TFT_CYAN;
constexpr uint16_t WATTS   = TFT_YELLOW;
constexpr uint16_t TEXT    = TFT_WHITE;
constexpr uint16_t LABEL   = 0x8410;      // mid grey: readable in 8-bit colour
constexpr uint16_t OK      = TFT_GREEN;
constexpr uint16_t WARN    = TFT_ORANGE;  // amber
constexpr uint16_t BAD     = TFT_RED;
}  // namespace col

namespace widgets {

// Large 7-segment digits (font 7, 48 px) right-aligned so their right edge
// is at rightX, then the unit in font 4.
void bigValue(TFT_eSprite& s, const char* text, const char* unit, int rightX, int y,
              uint16_t colour);

// Small grey label on the left, value in font 4 right-aligned, in a w-wide cell.
void labelValue(TFT_eSprite& s, int x, int y, int w, const char* label, const char* value,
                uint16_t colour = col::TEXT);

// Horizontal bar; green above 25 %, amber above 10 %, red below.
void socBar(TFT_eSprite& s, int x, int y, int w, int h, float pct);

// 26 x 12 battery icon for the monitor's own cell; "USB" when no cell.
// Green when OK, amber when low.
void cellIcon(TFT_eSprite& s, int x, int y, float pct, CellState state);

// Centred box with a coloured border, for confirms and messages.
void messageBox(TFT_eSprite& s, int y, int h, uint16_t border, const char* line1,
                const char* line2);

// The top-line banners below stop at this x on the Main screen, so the
// monitor cell's voltage and icon at the right of that line stay visible.
constexpr int MAIN_BANNER_W = 244;

// No battery connected: a grey banner over the top line on every screen,
// with the minutes left before the power-save sleep. width 0: full width.
void noBatteryBanner(TFT_eSprite& s, uint32_t sleepInS, int width = 0);

// Alarm overlay for every screen: a banner over the top line (amber for
// warning, red for critical) and, when critical and flashOn, a red border.
// shiftX/shiftY: the picture's shift (ui::setShift). The border is drawn on
// the panel's edge, not the picture's, so a shift doesn't push it off.
// bannerW 0: the banner is full width.
void alarmOverlay(TFT_eSprite& s, bool critical, float filteredV, bool flashOn,
                  int shiftX = 0, int shiftY = 0, int bannerW = 0);

// High current (over the monitor's 10 A peak or 8 A continuous rating): an
// amber banner over the top line, with the largest current seen. width 0:
// full width.
void highCurrentBanner(TFT_eSprite& s, bool continuous, float maxA, int width = 0);

// The two overlays: the reset confirm (centre) and a short message (lower
// half, so the big V and A stay visible).
void confirmReset(TFT_eSprite& s);
// Power-up choice: the saved session's totals, Resume and New with the
// current choice highlighted, and the countdown until it is taken.
void resumePrompt(TFT_eSprite& s, double mAh, double elapsedS, uint32_t secondsLeft,
                  bool resume);
void toast(TFT_eSprite& s, const char* msg);

// Value formatting to the brief's precision. "-" placeholders when !ok.
void fmtVolts(char* b, size_t n, float v, bool ok);
void fmtAmps(char* b, size_t n, float a, bool ok);
void fmtWatts(char* b, size_t n, float w, bool ok);

}  // namespace widgets
