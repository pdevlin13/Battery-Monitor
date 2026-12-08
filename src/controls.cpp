#include "controls.h"

void Controls::startPrompt(bool defaultResume, uint32_t now, uint32_t timeoutMs) {
  mode_ = Mode::Prompt;
  resume_ = defaultResume;
  promptEnd_ = now + timeoutMs;
}

uint32_t Controls::promptLeftMs(uint32_t now) const {
  int32_t left = (int32_t)(promptEnd_ - now);
  return mode_ == Mode::Prompt && left > 0 ? (uint32_t)left : 0;
}

Action Controls::closeMenu(uint8_t toScreen) {
  mode_ = Mode::Screens;
  screen_ = toScreen;
  return Action::MenuClosed;
}

Action Controls::press(Press p, const Settings& live, uint32_t now) {
  lastPress_ = now;
  switch (mode_) {
    case Mode::Prompt:
      if (p == Press::Double) resume_ = !resume_;
      if (p != Press::Long) return Action::None;
      mode_ = Mode::Screens;
      return resume_ ? Action::ResumeSession : Action::NewSession;

    case Mode::Screens:
      if (p == Press::Single) screen_ = (uint8_t)((screen_ + 1) % SCREENS);
      if (p == Press::Double) {
        mode_ = Mode::Menu;
        before_ = screen_;
        item_ = 0;
      }
      return Action::None;

    case Mode::Menu:
      if (p == Press::Double) item_ = (uint8_t)((item_ + 1) % menu::COUNT);
      if (p != Press::Long) return Action::None;
      if (item_ == menu::Exit) return closeMenu(before_);
      if (item_ == menu::Reset) {
        mode_ = Mode::ConfirmReset;
        return Action::None;
      }
      draft_ = live;
      mode_ = Mode::Edit;
      return Action::None;

    case Mode::Edit:
      if (p == Press::Long) {
        mode_ = Mode::Menu;
        return Action::SaveSetting;
      }
      // A quick double tap means two steps, not a lost press.
      menu::step(draft_, item_);
      if (p == Press::Double) menu::step(draft_, item_);
      return item_ == menu::Backlight ? Action::PreviewBacklight : Action::None;

    case Mode::ConfirmReset:
      if (p == Press::Long) {
        mode_ = Mode::Screens;
        screen_ = before_;
        return Action::ResetSession;
      }
      mode_ = Mode::Menu;   // anything else cancels
      return Action::None;
  }
  return Action::None;
}

Action Controls::tick(uint32_t now) {
  if (mode_ == Mode::Prompt) {
    if ((int32_t)(now - promptEnd_) < 0) return Action::None;
    mode_ = Mode::Screens;
    return resume_ ? Action::ResumeSession : Action::NewSession;
  }
  uint32_t limit = mode_ == Mode::Edit ? editTimeout_ : timeout_;
  // Signed: a press handled after `now` was read is in the "future", not 49 days ago.
  if (mode_ != Mode::Screens && (int32_t)(now - lastPress_) >= (int32_t)limit) return closeMenu(0);
  return Action::None;
}
