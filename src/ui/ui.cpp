#include "ui.h"

#include <Arduino.h>
#include <TFT_eSPI.h>

#include "backlight.h"
#include "config.h"
#include "screens.h"
#include "widgets.h"

namespace {
TFT_eSPI    tft;
TFT_eSprite frame(&tft);   // whole screen, 8-bit colour (54 KB)

Controls controls(MENU_TIMEOUT_MS, EDIT_TIMEOUT_MS);
uint8_t  rotation_ = SCREEN_ROTATION;
bool     inverted_ = true;   // matches TFT_INVERSION_ON
bool     pattern_  = false;
int8_t   shiftX_ = 0, shiftY_ = 0;   // picture offset to suit the case window

char     toast_[32]  = "";
uint32_t toastUntil_ = 0;

char     msg1_[32] = "", msg2_[48] = "";   // persistent message, if any

SessionTotals promptSaved_ = {};

void applyPanel() {
  tft.setRotation(rotation_);
  tft.invertDisplay(inverted_);
  if (pattern_) screens::drawTestPattern(tft);
  else tft.fillScreen(TFT_BLACK);   // clear the strip a shifted frame doesn't cover
}
}  // namespace

namespace ui {

void begin() {
  backlight::begin();
  tft.init();
  frame.setColorDepth(8);
  if (!frame.createSprite(320, 170)) Serial.println("UI: no memory for frame sprite");
  tft.fillScreen(TFT_BLACK);
  applyPanel();
}

Action tick(uint32_t now) {
  backlight::tick(now);
  if (toast_[0] && (int32_t)(now - toastUntil_) >= 0) toast_[0] = 0;
  return controls.tick(now);
}

void draw(const UiModel& m, void (*between)()) {
  if (pattern_) return;   // test pattern is drawn straight to the panel
  frame.fillSprite(col::BG);
  Mode mode = controls.mode();
  if (mode == Mode::Menu || mode == Mode::Edit || mode == Mode::ConfirmReset) {
    screens::drawMenu(frame, *m.settings, controls.draft(), controls.item(),
                      mode == Mode::Edit);
  } else {
    switch (controls.screen()) {
      case 0: screens::drawMain(frame, m); break;
      case 1: screens::drawGraph(frame, m); break;
      case 2: screens::drawStats(frame, m); break;
      default: screens::drawDiag(frame, m); break;
    }
  }
  // On Main, the banners leave the cell voltage and icon at the right showing.
  bool onMain = !(mode == Mode::Menu || mode == Mode::Edit || mode == Mode::ConfirmReset) &&
                controls.screen() == 0;
  int bannerW = onMain ? widgets::MAIN_BANNER_W : 0;
  // One banner line: battery critical, then high current, then low battery,
  // then no battery. The critical border flashes whatever the banner shows.
  bool hi = m.highCurrent != HighCurrent::None;
  if (m.noBattery && m.alarm == AlarmLevel::None && !hi)
    widgets::noBatteryBanner(frame, m.sleepInS, bannerW);
  if (m.alarm != AlarmLevel::None)
    widgets::alarmOverlay(frame, m.alarm == AlarmLevel::Crit, m.filteredV, m.flashOn,
                          shiftX_, shiftY_, bannerW);
  if (hi && m.alarm != AlarmLevel::Crit)
    widgets::highCurrentBanner(frame, m.highCurrent == HighCurrent::Continuous, m.highCurrentA,
                               bannerW);
  if (mode == Mode::Prompt) {
    uint32_t left = (controls.promptLeftMs(millis()) + 999) / 1000;
    widgets::resumePrompt(frame, promptSaved_.mAh, promptSaved_.elapsedS, left,
                          controls.promptResume());
  } else if (msg1_[0]) {
    widgets::messageBox(frame, 40, 80, col::BAD, msg1_, msg2_[0] ? msg2_ : nullptr);
  } else if (mode == Mode::ConfirmReset) {
    widgets::confirmReset(frame);
  } else if (toast_[0]) {
    widgets::toast(frame, toast_);
  }
  // Full-width strips: TFT_eSPI sends each as one block.
  const int h = frame.height();
  for (int i = 0; i < FRAME_STRIPS; i++) {
    if (between) between();
    int y0 = h * i / FRAME_STRIPS, y1 = h * (i + 1) / FRAME_STRIPS;
    frame.pushSprite(shiftX_, shiftY_ + y0, 0, y0, frame.width(), y1 - y0);
  }
}

Action press(Press p, const Settings& live) {
  // A press while auto-dimmed only wakes the backlight (not at the prompt,
  // which is never dimmed, so its answer can't be lost).
  if (controls.mode() != Mode::Prompt && backlight::wake(millis())) return Action::None;
  if (pattern_) { togglePattern(); return Action::None; }
  return controls.press(p, live, millis());
}

const Settings& draft() { return controls.draft(); }

void describe(char* buf, size_t n) {
  static const char* const screens[] = {"Main", "Graph", "Stats", "Diagnostics"};
  char value[24];
  const int item = controls.item();
  switch (controls.mode()) {
    case Mode::Screens:
      snprintf(buf, n, "screen: %s", screens[controls.screen() % Controls::SCREENS]);
      break;
    case Mode::Menu:
      snprintf(buf, n, "menu: %s", menu::label(item));
      break;
    case Mode::Edit:
      menu::format(controls.draft(), item, value, sizeof value);
      snprintf(buf, n, "edit: %s = %s", menu::label(item), value);
      break;
    case Mode::ConfirmReset:
      snprintf(buf, n, "reset confirm");
      break;
    case Mode::Prompt:
      snprintf(buf, n, "prompt: %s", controls.promptResume() ? "Resume" : "New");
      break;
  }
}

bool inMenu() {
  Mode m = controls.mode();
  return m == Mode::Menu || m == Mode::Edit || m == Mode::ConfirmReset;
}

void toast(const char* msg) {
  strncpy(toast_, msg, sizeof toast_ - 1);
  toast_[sizeof toast_ - 1] = 0;
  toastUntil_ = millis() + TOAST_MS;
}

void resumePrompt(const SessionTotals& saved, uint32_t timeoutMs, bool defaultResume) {
  promptSaved_ = saved;
  controls.startPrompt(defaultResume, millis(), timeoutMs);
}

bool prompting() { return controls.mode() == Mode::Prompt; }

void showMessage(const char* line1, const char* line2) {
  snprintf(msg1_, sizeof msg1_, "%s", line1);
  snprintf(msg2_, sizeof msg2_, "%s", line2 ? line2 : "");
}

void sleepDisplay() {
  backlight::off();
  tft.writecommand(0x10);   // ST7789 SLPIN: panel draws a few uA
}

void toggleRotation() {
  rotation_ = rotation_ == 1 ? 3 : 1;
  applyPanel();
}

void toggleInversion() {
  inverted_ = !inverted_;
  applyPanel();
}

void togglePattern() {
  pattern_ = !pattern_;
  applyPanel();
}

uint8_t rotation() { return rotation_; }
bool inverted() { return inverted_; }

void setShift(int x, int y) {
  shiftX_ = (int8_t)constrain(x, -DISPLAY_SHIFT_MAX, DISPLAY_SHIFT_MAX);
  shiftY_ = (int8_t)constrain(y, -DISPLAY_SHIFT_MAX, DISPLAY_SHIFT_MAX);
  if (!pattern_) tft.fillScreen(TFT_BLACK);
}
int shiftX() { return shiftX_; }
int shiftY() { return shiftY_; }

}  // namespace ui
