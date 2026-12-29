#pragma once
// Backlight PWM (GPIO32 on the HW-656, GPIO38 on the T-Display-S3): levels 25/50/100 %, polarity, optional auto-dim.

#include <stdint.h>

namespace backlight {

void begin();
void tick(uint32_t now);

void cycleLevel();
uint8_t levelPct();          // the chosen level, not the dimmed one
uint8_t levelIndex();
void setLevelIndex(uint8_t i);

void togglePolarity();
bool activeLow();

void setAutoDim(bool on);
bool autoDim();
bool dimmed();

// Call on every button press. Returns true if the backlight was dimmed,
// in which case the press only wakes the screen and should be ignored.
bool wake(uint32_t now);

// No battery connected: dim at once and again 60 s after each press, as if
// auto-dim were on. Off again restores the chosen level (unless auto-dim is on).
void setNoBattery(bool on);

// Critical alarm: full brightness, auto-dim suspended.
void forceFull(bool on);

// Before deep sleep: stop PWM and drive the pin to its "off" level.
void off();

}  // namespace backlight
