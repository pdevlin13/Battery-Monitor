#pragma once
// Pins, defaults and timing constants. See CLAUDE.md "Pin map and wiring".

#include <stdint.h>

// ---------------- Pins ----------------
// The board is chosen by the PlatformIO build: esp32dev (diymore HW-656) or
// t-display-s3 (LilyGO T-Display-S3, BOARD_T_DISPLAY_S3). Display pins are
// set in platformio.ini for TFT_eSPI.
#if defined(BOARD_T_DISPLAY_S3)
constexpr const char* BOARD_NAME = "T-Display-S3";
// Display: 8-bit parallel bus on 5-9 and 39-48.
constexpr int PIN_BACKLIGHT   = 38;  // PWM, high = on
constexpr int PIN_I2C_SDA     = 18;  // LilyGO's I2C pins
constexpr int PIN_I2C_SCL     = 17;
constexpr int PIN_BUTTON      = 14;  // IO14 key, the only control. Active low. Not a
                                     // strapping pin, unlike BOOT (GPIO0), which is unused.
constexpr int PIN_CELL_SENSE  = 4;   // ADC1, the board's own 2:1 divider from the cell
constexpr int PIN_LCD_POWER   = 15;  // high = display powered (needed on battery)
#else
constexpr const char* BOARD_NAME = "HW-656";
// Display pins: 23/18/15/2/4 (SPI).
constexpr int PIN_BACKLIGHT   = 32;  // LEDK, PWM. Polarity: see BL_ACTIVE_LOW
constexpr int PIN_I2C_SDA     = 21;
constexpr int PIN_I2C_SCL     = 22;
constexpr int PIN_BUTTON      = 0;   // BOOT button, the only control. Active low; never drive
                                     // (held at power-up = download mode). GPIO33 is free.
constexpr int PIN_CELL_SENSE  = 34;  // ADC1, 100k/100k divider from cell +
constexpr int PIN_LCD_POWER   = -1;  // none: the display is always powered
#endif

// ---------------- Backlight ----------------
// OPEN QUESTION: LEDK suggests low = on. Confirm in bring-up (B long-press
// toggles polarity at runtime) and set this to match.
constexpr bool     BL_ACTIVE_LOW   = false;   // confirmed on the board: high = on
constexpr int      BL_PWM_CHANNEL  = 0;
constexpr uint32_t BL_PWM_FREQ_HZ  = 5000;
constexpr uint8_t  BL_PWM_BITS     = 8;
constexpr uint8_t  BL_LEVELS_PCT[] = {25, 50, 100};
constexpr uint8_t  BL_DEFAULT_INDEX = 1;   // 50 %: visible whichever polarity
constexpr uint8_t  BL_DIM_PCT      = 10;   // auto-dim level
constexpr uint32_t BL_AUTODIM_MS   = 60000;

// ---------------- Display ----------------
// Confirmed at bring-up: rotation 1, USB end on the right. 'rot' toggles.
constexpr uint8_t  SCREEN_ROTATION = 1;
// Serial `shift` moves the picture up to this many pixels to suit the case
// window (about 7.5 px per mm); the screens keep a few pixels of margin.
constexpr int      DISPLAY_SHIFT_MAX = 12;
constexpr uint32_t MENU_TIMEOUT_MS = 10000;    // no press: menu closes, Main returns
constexpr uint32_t EDIT_TIMEOUT_MS = 30000;    // the same while editing a value
constexpr uint32_t TOAST_MS        = 1500;
// The frame goes to the panel in this many strips, with sensor readings
// collected between them (T-Display-S3: ~13 ms each at 80 MHz, so no gap
// reaches the INA226's 35 ms; ui.h).
constexpr int      FRAME_STRIPS    = 4;
constexpr uint8_t  DEFAULT_GRAPH_WINDOW = 0;   // 0 = 2 min, 1 = 10 min, 2 = 30 min

// ---------------- I2C / INA226 ----------------
constexpr uint32_t I2C_FREQ_HZ      = 100000;
constexpr uint8_t  INA226_ADDR      = 0x40;
constexpr float    DEFAULT_SHUNT_OHM = 0.005f;   // 2 x 10 mOhm in parallel
constexpr float    CURRENT_LSB_A     = 0.0005f;  // 0.5 mA -> CAL = 2048
constexpr float    DEFAULT_GAIN      = 1.000f;
constexpr float    DEFAULT_ZERO_A    = 0.0f;     // no-load offset, set with 'zero'
constexpr float    DEFAULT_VOLT_GAIN = 1.000f;
constexpr uint16_t I2C_TIMEOUT_MS    = 10;       // bounds any one transfer
constexpr int      I2C_TRIES         = 3;        // attempts before re-init
constexpr uint32_t SENSOR_POLL_MS    = 5;        // check for a new result
constexpr uint32_t SENSOR_VERIFY_MS  = 1000;     // re-read CONFIG and CAL
constexpr uint32_t SENSOR_STALE_MS   = 250;      // ~7 missed results = fault
constexpr uint32_t SENSOR_REINIT_BACKOFF_MS = 1000;
constexpr int      ZERO_SAMPLES      = 64;       // ~2.3 s of results

// ---------------- Monitor cell ----------------
constexpr float CELL_DIVIDER_RATIO = 2.0f;  // 100k / 100k (both boards)
constexpr float CELL_WARN_V        = 3.5f;
constexpr float CELL_SLEEP_V       = 3.3f;
constexpr float CELL_PRESENT_V     = 2.5f;  // below this: no cell, on USB power
constexpr float CELL_USB_V         = 4.4f;  // above this: on USB (T-Display-S3 reads
                                            // ~4.6 V on USB; a LiPo is 4.2 V full)
constexpr float CELL_WARN_CLEAR_V  = 3.6f;  // low warning clears above this
constexpr uint32_t CELL_SLEEP_HOLD_MS = 10000;  // at/below CELL_SLEEP_V this long
constexpr float CELL_TAU_S         = 10.0f; // smoothing of the cell reading
constexpr uint32_t CELL_SAMPLE_MS  = 1000;
constexpr uint32_t CELL_SLEEP_MSG_MS = 3000; // "sleeping" message before sleep

// ---------------- Power save ----------------
// Switched on by accident (in a rucksack): with no battery for this long,
// save and deep sleep; a power cycle wakes it. Any battery reading, button
// press or serial command restarts the time.
constexpr float    NO_BATTERY_V        = 5.0f;              // below this: no battery
constexpr uint32_t NO_BATTERY_SLEEP_MS = 30UL * 60 * 1000;  // 30 min

// ---------------- Timing ----------------
constexpr uint32_t UI_REFRESH_MS      = 250;    // numbers at 4 Hz
constexpr float    STATS_EMA_TAU_S    = 600.0f; // current average for time remaining (10 min:
                                                // steady through a pile-up, issue #26)
constexpr float    STATS_MAX_GAP_S    = 1.0f;   // longer sensor gaps aren't integrated
constexpr uint32_t NVS_SAVE_MS        = 60000;  // session totals and log rows
constexpr uint32_t RESUME_PROMPT_MS   = 5000;   // "Resume / New session" at power-up
constexpr uint32_t LOG_INTERVAL_MS    = 10000;
constexpr uint32_t BUTTON_LONG_MS     = 1000;
constexpr uint32_t BUTTON_DOUBLE_MS   = 350;    // double-press window; a single waits this long
constexpr uint32_t WDT_TIMEOUT_S      = 5;

// ---------------- Alarm defaults (LiFePO4 4S) ----------------
constexpr float DEFAULT_WARN_V      = 12.4f;
constexpr float DEFAULT_CRIT_V      = 12.0f;
constexpr float ALARM_HYSTERESIS_V  = 0.1f;
constexpr uint32_t ALARM_HOLD_MS    = 5000;
constexpr int      ALARM_FILTER_S   = 10;    // moving-average window for the alarm

// ---------------- High-current alarm (the monitor's own rating) ----------------
// Fixed, not per battery: they protect the shunt and wiring, not the pack.
constexpr float    HIGH_PEAK_A        = 10.0f;   // peak rating
constexpr int      HIGH_PEAK_READINGS = 2;       // in a row (~70 ms): ignores a plug-in inrush
constexpr float    HIGH_CONT_A        = 8.0f;    // continuous rating
constexpr uint32_t HIGH_CONT_MS       = 30000;   // every 1 s average over it for this long
constexpr uint32_t HIGH_HOLD_MS       = 10000;   // banner stays this long after it's back within
constexpr uint32_t HIGH_MAX_GAP_MS    = 5000;    // a longer gap in the readings restarts the 30 s

// ---------------- Session defaults ----------------
constexpr float DEFAULT_CAPACITY_MAH = 2500.0f;
constexpr float DEFAULT_START_PCT    = 100.0f;
