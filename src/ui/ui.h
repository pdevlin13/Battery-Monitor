#pragma once
// Screens, navigation and overlays. main.cpp fills a UiModel and calls
// ui::draw() at 4 Hz; button presses come in through ui::press() and return
// an Action for main.cpp to carry out (the rules are in controls.h). No
// measurement logic here.

#include <stdint.h>

#include "alarm.h"
#include "cell.h"
#include "controls.h"
#include "graph_data.h"
#include "sensor.h"
#include "settings.h"
#include "stats.h"

struct UiModel {
  Reading       reading;
  bool          sensorOk;
  bool          zeroing;
  uint32_t      readingsPerS;
  SensorStats   sensorStats;

  SessionTotals totals;
  float         avgA;          // session average
  float         socPct;
  float         hoursLeft;     // < 0 = unknown, shown as --:--
  float         capacityMah;   // of the selected battery
  const char*   batteryName;

  uint32_t      uptimeS;
  float         cellV;         // monitor cell, smoothed
  float         cellPct;
  CellState     cellState;

  const Trace*  graph;         // history for the selected window
  uint8_t       graphMinutes;
  float         warnV, critV;  // alarm thresholds, drawn on the V graph

  const Settings* settings;    // in use: the menu shows these values

  AlarmLevel    alarm;
  float         filteredV;     // what the alarm judges (~10 s average)
  HighCurrent   highCurrent;   // over the monitor's rating: amber banner
  float         highCurrentA;  // largest current since it was raised
  bool          flashOn;       // critical: border and V figure flash red
  bool          noBattery;     // reading below NO_BATTERY_V: banner, no figures
  uint32_t      sleepInS;      // power save: seconds until the no-battery sleep;
                               // UI_NO_SLEEP when power save is off
};

constexpr uint32_t UI_NO_SLEEP = UINT32_MAX;

namespace ui {

void begin();
// Confirm and toast timeouts, auto-dim, and the controls' own timeouts (the
// prompt's default, closing an idle menu).
Action tick(uint32_t now);
// Draws the frame, then sends it to the panel in strips, calling `between`
// (if given) once the frame is drawn and between strips. On the T-Display-S3
// sending the whole frame takes ~52 ms at 80 MHz, longer than the INA226's
// 35 ms; collecting readings between strips means none is missed.
void draw(const UiModel& m, void (*between)() = nullptr);

// One button: single, double and long presses (OneButton events).
Action press(Press p, const Settings& live);
const Settings& draft();   // the value being edited: read it on SaveSetting
// Where the controls are now, for the serial log, e.g. "edit: Capacity = 3000 mAh".
void describe(char* buf, size_t n);

void toast(const char* msg);
bool inMenu();             // menu, an edit or the reset confirm is showing

// Power-up "Resume / New session" (see controls.h).
void resumePrompt(const SessionTotals& saved, uint32_t timeoutMs, bool defaultResume);
bool prompting();

// A message that stays over every screen (e.g. before deep sleep).
void showMessage(const char* line1, const char* line2);
// Backlight off and the panel into sleep mode, for deep sleep.
void sleepDisplay();

// Bring-up
void toggleRotation();
void toggleInversion();
void togglePattern();
uint8_t rotation();
bool inverted();

// Moves the whole picture by (x, y) pixels so it sits centred in the case
// window; the same amount is lost off the opposite edge. Clamped to
// +/-DISPLAY_SHIFT_MAX. The test pattern is not shifted: it shows the panel.
void setShift(int x, int y);
int shiftX();
int shiftY();

}  // namespace ui
