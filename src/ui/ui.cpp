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
ui::Screen before_   = ui::Screen::Main;   // where Settings returns to
uint8_t    rotation_ = SCREEN_ROTATION;
bool       inverted_ = true;   // matches TFT_INVERSION_ON
bool       pattern_  = false;

bool     confirm_      = false;
uint32_t confirmUntil_ = 0;
char     toast_[32]    = "";
uint32_t toastUntil_   = 0;

char     msg1_[32] = "", msg2_[48] = "";   // persistent message, if any

bool          prompt_ = false;   // power-up resume prompt
bool          promptResume_ = false;
uint32_t      promptUntil_ = 0;
SessionTotals promptSaved_ = {};

Settings draft_;               // edited copy while in Settings
int      item_ = 0;

void applyPanel() {
  tft.setRotation(rotation_);
  tft.invertDisplay(inverted_);
  if (pattern_) screens::drawTestPattern(tft);
}

// Settings: A = next item, long A = step back, B = change (or run the
// action), long B = save and exit.
ui::Action settingsButton(bool isA, bool longPress) {
  if (isA && !longPress) {
    item_ = (item_ + 1) % menu::COUNT;
  } else if (isA) {
    if (!menu::isAction(item_)) menu::step(draft_, item_, -1);
  } else if (!longPress) {
    if (menu::isAction(item_)) return ui::Action::ZeroCurrent;
    menu::step(draft_, item_, +1);
  } else {
    screen_ = before_;
    return ui::Action::SaveSettings;
  }
  return ui::Action::None;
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
  if (prompt_ && (int32_t)(now - promptUntil_) >= 0) {
    prompt_ = false;
    return promptResume_ ? Action::ResumeSession : Action::NewSession;
  }
  if (confirm_ && (int32_t)(now - confirmUntil_) >= 0) confirm_ = false;
  if (toast_[0] && (int32_t)(now - toastUntil_) >= 0) toast_[0] = 0;
  return Action::None;
}

void draw(const UiModel& m) {
  if (pattern_) return;   // test pattern is drawn straight to the panel
  frame.fillSprite(col::BG);
  switch (screen_) {
    case Screen::Main:     screens::drawMain(frame, m); break;
    case Screen::Graph:    screens::drawGraph(frame, m); break;
    case Screen::Stats:    screens::drawStats(frame, m); break;
    case Screen::Diag:     screens::drawDiag(frame, m); break;
    case Screen::Settings: screens::drawSettings(frame, draft_, item_, m); break;
    default: break;
  }
  if (m.alarm != AlarmLevel::None)
    widgets::alarmOverlay(frame, m.alarm == AlarmLevel::Crit, m.filteredV, m.flashOn);
  if (prompt_) {
    int32_t ms = (int32_t)(promptUntil_ - millis());
    uint32_t left = ms > 0 ? (ms + 999) / 1000 : 0;
    widgets::resumePrompt(frame, promptSaved_.mAh, promptSaved_.elapsedS, left, promptResume_);
  } else if (msg1_[0])
    widgets::messageBox(frame, 40, 80, col::BAD, msg1_, msg2_[0] ? msg2_ : nullptr);
  else if (confirm_)
    widgets::confirmReset(frame);
  else if (toast_[0])
    widgets::toast(frame, toast_);
  frame.pushSprite(0, 0);
}

Action buttonA(bool longPress) {
  uint32_t now = millis();
  if (prompt_) {
    prompt_ = false;
    return Action::ResumeSession;
  }
  if (backlight::wake(now)) return Action::None;
  if (pattern_) { togglePattern(); return Action::None; }
  if (screen_ == Screen::Settings) return settingsButton(true, longPress);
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
  if (prompt_) {
    prompt_ = false;
    return Action::NewSession;
  }
  if (backlight::wake(now)) return Action::None;
  if (pattern_) { togglePattern(); return Action::None; }
  if (screen_ == Screen::Settings) return settingsButton(false, longPress);
  if (confirm_) {
    confirm_ = false;
    toast("Cancelled");
    return Action::None;
  }
  if (longPress) return Action::OpenSettings;
  return Action::NextBacklight;
}

void openSettings(const Settings& current) {
  confirm_ = false;
  draft_ = current;
  item_ = 0;
  if (screen_ != Screen::Settings) before_ = screen_;
  screen_ = Screen::Settings;
}

const Settings& settingsDraft() { return draft_; }
void setDraftZero(float zeroA) { draft_.zeroA = zeroA; }

void toast(const char* msg) {
  strncpy(toast_, msg, sizeof toast_ - 1);
  toast_[sizeof toast_ - 1] = 0;
  toastUntil_ = millis() + TOAST_MS;
}

Screen screen() { return screen_; }

void resumePrompt(const SessionTotals& saved, uint32_t timeoutMs, bool defaultResume) {
  promptSaved_ = saved;
  promptResume_ = defaultResume;
  promptUntil_ = millis() + timeoutMs;
  prompt_ = true;
}

bool prompting() { return prompt_; }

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

}  // namespace ui
