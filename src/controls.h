#pragma once
// Single-button controls (CLAUDE.md, "Display and controls"): what each
// press does on the screens, in the menu, while editing a value, at the
// reset confirm and at the power-up prompt. No Arduino or display code, so
// it is unit-tested on the host; ui.cpp draws whatever state it is in.
//
//   Where              Single          Double            Long
//   Screens            next screen     open the menu     -
//   Menu               -               next item         select the item
//   Editing a value    step it         step it twice     save, back to menu
//   Reset confirm      cancel          cancel            reset the session
//   Power-up prompt    -               switch choice     confirm now
//
// With no press for the timeout, the menu (or an unsaved edit) closes and
// the Main screen returns. Editing a value gets longer than browsing, so
// there's time to read the screen and count steps.

#include <stdint.h>

#include "settings.h"

enum class Press : uint8_t { Single, Double, Long };

enum class Mode : uint8_t { Screens, Menu, Edit, ConfirmReset, Prompt };

enum class Action : uint8_t {
  None,
  SaveSetting,       // an edit was saved: copy draft() into the settings
  PreviewBacklight,  // show draft().backlightIndex while editing it
  MenuClosed,        // the menu was left (Exit or timeout): restore, save session
  ResetSession,
  ResumeSession,
  NewSession,
};

class Controls {
 public:
  static constexpr uint8_t SCREENS = 4;   // Main, Graph, Stats, Diagnostics

  explicit Controls(uint32_t menuTimeoutMs = 10000, uint32_t editTimeoutMs = 30000)
      : timeout_(menuTimeoutMs), editTimeout_(editTimeoutMs) {}

  void startPrompt(bool defaultResume, uint32_t now, uint32_t timeoutMs);

  // live: the settings in use, copied into draft() when an edit starts.
  Action press(Press p, const Settings& live, uint32_t now);
  // Timeouts: the prompt's default, or closing the menu.
  Action tick(uint32_t now);

  Mode mode() const { return mode_; }
  uint8_t screen() const { return screen_; }       // 0 = Main
  uint8_t item() const { return item_; }           // menu::Item
  const Settings& draft() const { return draft_; }
  bool promptResume() const { return resume_; }
  uint32_t promptLeftMs(uint32_t now) const;

 private:
  Action closeMenu(uint8_t toScreen);

  uint32_t timeout_, editTimeout_;
  Mode     mode_ = Mode::Screens;
  uint8_t  screen_ = 0, before_ = 0;   // before_: where the menu was opened
  uint8_t  item_ = 0;
  Settings draft_ = {};
  uint32_t lastPress_ = 0;
  bool     resume_ = false;
  uint32_t promptEnd_ = 0;
};
