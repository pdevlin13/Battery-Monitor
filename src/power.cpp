#include "power.h"

#include <Arduino.h>
#include <esp_sleep.h>

#include "config.h"
#include "ui/ui.h"

namespace power {

void releaseSleepHolds() {
  gpio_hold_dis((gpio_num_t)PIN_BACKLIGHT);
  gpio_deep_sleep_hold_dis();
}

const char* wakeReason() {
  switch (esp_sleep_get_wakeup_cause()) {
    case ESP_SLEEP_WAKEUP_UNDEFINED: return "power-on or reset";
    default:                         return "other";
  }
}

float readCellVolts(float gain) {
  uint32_t sum = 0;
  for (int i = 0; i < 16; i++) sum += analogReadMilliVolts(PIN_CELL_SENSE);
  return sum / 16.0f / 1000.0f * CELL_DIVIDER_RATIO * gain;
}

void deepSleep() {
  ui::sleepDisplay();   // backlight off and panel into sleep mode

  // Pins float in deep sleep: hold the backlight off.
  gpio_hold_en((gpio_num_t)PIN_BACKLIGHT);
  gpio_deep_sleep_hold_en();

  esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_ALL);   // power cycle only

  Serial.println("deep sleep");
  Serial.flush();
  esp_deep_sleep_start();
}

}  // namespace power
