#pragma once
// Monitor cell ADC and deep sleep (hardware side of cell.*).

#include <stdint.h>

namespace power {

// Call first thing in setup(): releases the pin holds set before sleeping.
void releaseSleepHolds();
// "power-on", "button A", ... for the boot log.
const char* wakeReason();
bool wokeFromSleep();   // true after a low-cell (or 'sleep' test) deep sleep

// Cell volts: 16 averaged samples through the calibrated ADC, scaled for the
// 100k/100k divider and the cell calibration gain.
float readCellVolts(float gain);

// Display off (backlight held off through sleep), wake on button A, sleep.
// Does not return.
[[noreturn]] void deepSleep();

}  // namespace power
