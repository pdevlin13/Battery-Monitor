#pragma once
// Monitor cell ADC and deep sleep (hardware side of cell.*).

#include <stdint.h>

namespace power {

// Call first thing in setup(): releases the pin holds set before sleeping.
void releaseSleepHolds();
// "power-on", "button A", ... for the boot log.
const char* wakeReason();

// Cell volts: 16 averaged samples through the calibrated ADC, scaled for the
// 2:1 divider and the cell calibration gain.
float readCellVolts(float gain);

// Display off (backlight, and on the T-Display-S3 the display's power, held
// off through sleep), then deep sleep with no wake source: only a power
// cycle (or EN) restarts it. Waking on the BOOT button isn't safe: it would
// still be held as the chip restarts, and GPIO0 low at reset means download
// mode. Does not return.
[[noreturn]] void deepSleep();

}  // namespace power
