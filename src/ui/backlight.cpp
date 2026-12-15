#include "backlight.h"

#include <Arduino.h>

#include "config.h"

namespace {
bool     activeLow_ = BL_ACTIVE_LOW;
uint8_t  index_     = BL_DEFAULT_INDEX;
bool     autoDim_   = false;
bool     dimmed_    = false;
bool     forced_    = false;
bool     noBattery_ = false;
uint32_t lastPress_ = 0;

void apply() {
  uint8_t pct = forced_ ? 100 : dimmed_ ? BL_DIM_PCT : BL_LEVELS_PCT[index_];
  uint32_t max = (1u << BL_PWM_BITS) - 1;
  uint32_t duty = (uint32_t)pct * max / 100;
  if (activeLow_) duty = max - duty;
  ledcWrite(BL_PWM_CHANNEL, duty);
}
}  // namespace

namespace backlight {

void begin() {
  ledcSetup(BL_PWM_CHANNEL, BL_PWM_FREQ_HZ, BL_PWM_BITS);
  ledcAttachPin(PIN_BACKLIGHT, BL_PWM_CHANNEL);
  lastPress_ = millis();
  apply();
}

void tick(uint32_t now) {
  if ((autoDim_ || noBattery_) && !forced_ && !dimmed_ && (int32_t)(now - lastPress_) >= (int32_t)BL_AUTODIM_MS) {
    dimmed_ = true;
    apply();
  }
}

void cycleLevel() {
  index_ = (index_ + 1) % sizeof BL_LEVELS_PCT;
  apply();
}

uint8_t levelPct() { return BL_LEVELS_PCT[index_]; }
uint8_t levelIndex() { return index_; }

void setLevelIndex(uint8_t i) {
  if (i < sizeof BL_LEVELS_PCT) index_ = i;
  apply();
}

void togglePolarity() {
  activeLow_ = !activeLow_;
  apply();
}

bool activeLow() { return activeLow_; }

void setAutoDim(bool on) {
  autoDim_ = on;
  lastPress_ = millis();
  if (!on && dimmed_) { dimmed_ = false; apply(); }
}

bool autoDim() { return autoDim_; }
bool dimmed() { return dimmed_; }

bool wake(uint32_t now) {
  lastPress_ = now;
  if (!dimmed_) return false;
  dimmed_ = false;
  apply();
  return true;
}

void off() {
  ledcDetachPin(PIN_BACKLIGHT);
  pinMode(PIN_BACKLIGHT, OUTPUT);
  digitalWrite(PIN_BACKLIGHT, activeLow_ ? HIGH : LOW);
}

void setNoBattery(bool on) {
  if (on == noBattery_) return;
  noBattery_ = on;
  if (on && !forced_) dimmed_ = true;        // dim straight away
  if (!on && !autoDim_) dimmed_ = false;     // battery back: normal level
  lastPress_ = millis();
  apply();
}

void forceFull(bool on) {
  if (on == forced_) return;
  forced_ = on;
  if (on) dimmed_ = false;
  lastPress_ = millis();
  apply();
}

}  // namespace backlight
