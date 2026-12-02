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

ui::Screen screen_   = ui::Screen::Main;
uint8_t    rotation_ = SCREEN_ROTATION;
bool       inverted_ = true;   // matches TFT_INVERSION_ON
bool       pattern_  = false;

bool     confirm_      = false;
uint32_t confirmUntil_ = 0;
char     toast_[32]    = "";
uint32_t toastUntil_   = 0;

void applyPanel() {
  tft.setRotation(rotation_);
  tft.invertDisplay(inverted_);
  if (pattern_) screens::drawTestPattern(tft);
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

void tick(uint32_t now) {
  if (confirm_ && (int32_t)(now - confirmUntil_) >= 0) confirm_ = false;
  if (toast_[0] && (int32_t)(now - toastUntil_) >= 0) toast_[0] = 0;
  backlight::tick(now);
}

void draw(const UiModel& m) {
  if (pattern_) return;   // test pattern is drawn straight to the panel
  frame.fillSprite(col::BG);
  switch (screen_) {
    case Screen::Main:  screens::drawMain(frame, m); break;
    case Screen::Graph: screens::drawGraph(frame, m); break;
    case Screen::Stats: screens::drawStats(frame, m); break;
    case Screen::Diag:  screens::drawDiag(frame, m); break;
    default: break;
  }
  if (m.alarm != AlarmLevel::None)
    widgets::alarmOverlay(frame, m.alarm == AlarmLevel::Crit, m.filteredV, m.flashOn);
  if (confirm_)
    widgets::confirmReset(frame);
  else if (toast_[0])
    widgets::toast(frame, toast_);
  frame.pushSprite(0, 0);
}

Action buttonA(bool longPress) {
  uint32_t now = millis();
  if (backlight::wake(now)) return Action::None;
  if (pattern_) { togglePattern(); return Action::None; }
  if (confirm_) {
    confirm_ = false;
    return Action::ResetSession;
  }
  if (longPress) {
    if (screen_ == Screen::Stats) {
      confirm_ = true;
      confirmUntil_ = now + CONFIRM_TIMEOUT_MS;
    }
    if (screen_ == Screen::Graph) return Action::NextGraphWindow;
    return Action::None;
  }
  screen_ = (Screen)(((uint8_t)screen_ + 1) % (uint8_t)Screen::Count);
  return Action::None;
}

Action buttonB(bool longPress) {
  uint32_t now = millis();
  if (backlight::wake(now)) return Action::None;
  if (pattern_) { togglePattern(); return Action::None; }
  if (confirm_) {
    confirm_ = false;
    toast("Cancelled");
    return Action::None;
  }
  if (longPress) return Action::OpenSettings;
  backlight::cycleLevel();
  char b[24];
  snprintf(b, sizeof b, "Backlight %u%%", backlight::levelPct());
  toast(b);
  return Action::None;
}

void toast(const char* msg) {
  strncpy(toast_, msg, sizeof toast_ - 1);
  toast_[sizeof toast_ - 1] = 0;
  toastUntil_ = millis() + TOAST_MS;
}

Screen screen() { return screen_; }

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

}  // namespace ui
