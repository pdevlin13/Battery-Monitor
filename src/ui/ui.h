#pragma once
// Screens, navigation and overlays. main.cpp fills a UiModel and calls
// ui::draw() at 4 Hz; button events come in through ui::buttonA/B and
// return an Action for main.cpp to carry out. No measurement logic here.

#include <stdint.h>

#include "alarm.h"
#include "cell.h"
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
  float         capacityMah;

  uint32_t      uptimeS;
  float         cellV;         // monitor cell, smoothed
  float         cellPct;
  CellState     cellState;

  const Trace*  graph;         // history for the selected window
  uint8_t       graphMinutes;
  float         warnV, critV;  // alarm thresholds, drawn on the V graph

  AlarmLevel    alarm;
  float         filteredV;     // what the alarm judges (~10 s average)
  bool          flashOn;       // critical: border and V figure flash red
};

namespace ui {

// Count ends the A-button cycle; Settings is reached with long B.
enum class Screen : uint8_t { Main, Graph, Stats, Diag, Count, Settings };
enum class Action : uint8_t {
  None, ResetSession, OpenSettings, SaveSettings, ZeroCurrent, NextGraphWindow, NextBacklight
};

void begin();
void tick(uint32_t now);           // confirm and toast timeouts, auto-dim
void draw(const UiModel& m);

Action buttonA(bool longPress);
Action buttonB(bool longPress);

void toast(const char* msg);
Screen screen();

// A message that stays over every screen (e.g. before deep sleep).
void showMessage(const char* line1, const char* line2);
// Backlight off and the panel into sleep mode, for deep sleep.
void sleepDisplay();

// Settings menu: works on a copy; SaveSettings means read settingsDraft().
void openSettings(const Settings& current);
const Settings& settingsDraft();
void setDraftZero(float zeroA);   // a zero measured while in the menu

// Bring-up
void toggleRotation();
void toggleInversion();
void togglePattern();
uint8_t rotation();
bool inverted();

}  // namespace ui
