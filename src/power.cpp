#include "power.h"

#include <Arduino.h>
#include <driver/rtc_io.h>
#include <esp_sleep.h>

#include "config.h"
#include "ui/ui.h"

namespace power {

void releaseSleepHolds() {
  gpio_hold_dis((gpio_num_t)PIN_ALARM_LED);
  gpio_hold_dis((gpio_num_t)PIN_BACKLIGHT);
  gpio_deep_sleep_hold_dis();
  rtc_gpio_deinit((gpio_num_t)PIN_BUTTON_A);   // back to a normal GPIO
}

const char* wakeReason() {
  switch (esp_sleep_get_wakeup_cause()) {
    case ESP_SLEEP_WAKEUP_EXT0:      return "button A (from sleep)";
    case ESP_SLEEP_WAKEUP_UNDEFINED: return "power-on or reset";
    default:                         return "other";
  }
}

bool wokeFromSleep() { return esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_EXT0; }

float readCellVolts(float gain) {
  uint32_t sum = 0;
  for (int i = 0; i < 16; i++) sum += analogReadMilliVolts(PIN_CELL_SENSE);
  return sum / 16.0f / 1000.0f * CELL_DIVIDER_RATIO * gain;
}

void deepSleep() {
  ui::sleepDisplay();   // backlight off and panel into sleep mode

  // Pins float in deep sleep: hold the LED and backlight off.
  digitalWrite(PIN_ALARM_LED, LOW);
  gpio_hold_en((gpio_num_t)PIN_ALARM_LED);
  gpio_hold_en((gpio_num_t)PIN_BACKLIGHT);
  gpio_deep_sleep_hold_en();

  // Wake on button A (GPIO33, RTC-capable), pressed = low.
  rtc_gpio_pullup_en((gpio_num_t)PIN_BUTTON_A);
  rtc_gpio_pulldown_dis((gpio_num_t)PIN_BUTTON_A);
  esp_sleep_enable_ext0_wakeup((gpio_num_t)PIN_BUTTON_A, 0);

  Serial.println("deep sleep");
  Serial.flush();
  esp_deep_sleep_start();
}

}  // namespace power
