# Bring-up, bench and field test

Milestone 10 checklist. Work top to bottom: each section assumes the one
before it passed. Serial commands are typed into the PlatformIO monitor at
115200 baud (`pio device monitor`); `help` lists them all.

Record results in the table at the end and fix confirmed values in
`src/config.h` (or `platformio.ini` for the display) so they survive a
`defaults`.

## 1. Bring-up (USB only, no cell, no INA226 load)

| Step | Command / action | Expect | Then |
| --- | --- | --- | --- |
| Boot log | reset | `Battery monitor. CPU 80 MHz. INA226 found. ...` | |
| Display | `pattern` | White frame on all four edges, red square top-left, green top-right, text upright | `pattern` again to leave. A missing edge means a panel offset problem |
| Colours | look at the bars | Each bar is the colour its label says, on a black background | If inverted (white background): `inv`, then set `TFT_INVERSION_ON` in platformio.ini |
| Orientation | look at the box as it sits in use | Text reads the right way up | If not: `rot`, then set `SCREEN_ROTATION` |
| Backlight polarity | B short, three presses | 25 / 50 / 100 % get brighter | If dimmer: `pol`, then set `BL_ACTIVE_LOW` |
| Button | BOOT: single, double, long press | Next screen; menu opens; long press in the menu selects an item | Check the printed tab presses it reliably, with gloves too |
| Cell icon on USB | No cell fitted, `cell` | Charging icon (an outline with a green bolt), no cell voltage | The board's charger may hold the cell pin near 4.2 V with no cell, so it shows a full cell instead. Harmless; note it |
| Charging | Cell fitted, switch on, USB in | Board's charge LED on, `cell` voltage rising | |
| I²C | `i2c` | `0x40 (INA226)` | |
| Logging | `list` | `# logs: 0 sessions ...` (first boot formats: a few s) | |

## 2. Calibration (bench PSU + electronic or resistor load + multimeter)

Do these in order; each is saved straight away.

1. **Zero**: load disconnected, `zero`. Expect `zero saved: ±x mA` (a few mA at most). Tens of mA means VBS is wired after the IN− filter resistor, so the VBUS pin's current (about 16 µA) flows through it: take VBS to the shunt pad itself (wiring step 2 in CLAUDE.md). On the prototype that was 33–50 mA, drifting, and went to −0.2 mA once VBS was moved.
2. **Voltage**: PSU at 13.0 V, `watch` to see 1 s averages, then `calV <meter V>` with the meter on the radio-side Powerpole.
3. **Current**: 5 A load, meter in series in the positive lead, `calA <meter A>`. Then check 1 A without recalibrating. Switch the load off (an electronic load to 0 A or its input off) before connecting or disconnecting the meter: breaking the current under load can damage the INA226 (see the README's Calibration section). A gain more than a few percent from 1.000 suggests a damaged module.
4. **Monitor cell**: cell fitted, meter across it, `calCell <meter V>`.
5. `cal` and `settings` to note the values in the results table.

## 3. Acceptance checks (from CLAUDE.md)

| Check | How | Pass |
| --- | --- | --- |
| Current accuracy | `watch` at 0.1, 1 and 5 A against the meter | ±2 mA at 0.1 A; ±1 % at 1 and 5 A |
| Voltage accuracy | `watch` at 11.0, 13.0 and 14.6 V | ±20 mV |
| Charge counting | `reset`, constant load (e.g. 2.00 A) for 1 h, `stats` | mAh within ±2 % of A × h |
| Alarm, slow | Lower PSU 12.6 → 12.3 V and hold | Warning 5 s after the 10 s average passes 12.4 V (~10–15 s); clears only above 12.5 V |
| Alarm, TX | PSU 12.6 V, pulse 6 A (2 s on / 3 s off) for 2 min | No warning |
| Alarm, critical | Down to 11.9 V | Red border and V figure flash, backlight full |
| Time remaining | Steady 1 A for 5 min, then bursty (SSB pattern) for 5 min | Bursty estimate within ±10 % over 5 min |
| Resume | Run 3 min, `stats`, power off, on, double press to Resume, long press | Totals back to within 60 s |
| Monitor cell | Full cell, 50 % backlight, no USB, until it sleeps | ≥ 12 h; "Monitor cell flat", clean sleep at 3.3 V. Then switch off and on: the prompt should default to Resume |
| High current | 11 A for a second or two; plug a radio in (its inrush); then 8.5 A steady for 40 s; then pulses to 9 A (1 s on, 1 s off) for a minute. `alarm` shows the state | Amber "HIGH CURRENT" banner with the largest current after the 11 A step, but not from the plug-in inrush; "over 8 A for 30 s" about 30 s into the steady 8.5 A; nothing from the pulses; each clears 10 s after. `alarm high` / `alarm auto` force and release the banner to check how it looks |
| No battery | Unplug the battery, then plug it back in | Grey "NO BATTERY" banner with the minutes to sleep, dashes on Main, dimmed backlight, no alarm. On reconnecting: banner gone, normal brightness, no false warning |
| Power save | No battery, no USB, leave it switched on | "No battery 30 min", deep sleep after 30 min. A battery or a press restarts the time. Switch off and on: the prompt defaults to New |
| Sleep current | `sleep`, meter in the cell lead | Note it (divider alone ≈ 20 µA; the INA226 is powered down first) |
| Log export | Desktop app, Logs tab: Download new, then Graph selected (opens the Graph tab) (or `python tools/download.py COMx` and `python tools/plot.py logs/*.csv`) | One CSV per session; each graphs |
| Battery switch | Menu → Battery → Bat 2, hold to save; then power off and on | "Bat 2: new session"; Main shows Bat 2's name and capacity; after the power cycle Bat 2 is still in use |
| Continuous current | Lid on, 8 A steady load for 15 min. Run `zero` cold and again straight after; check the shunt's temperature (thermocouple through the lead gap, or by touch as soon as the lid is off) | Shunt under about 70 °C, case walls no more than warm, zero within a few mA of its cold value |
| Desktop app | `python tools/monitor_gui.py`, Connect, Settings tab: Read, rename a battery and change its capacity, Write; Save to file, change a value, Load from file | Read-back matches the form; uptime keeps counting (no reset); the file restores the form |

Monitor cell run: also note whether the board browns out before 3.3 V
(open question about the regulator). If the screen goes wrong or the board
resets before the flat message, raise `CELL_SLEEP_V` and `CELL_WARN_V`.

## 4. RF checks (at home, radio into a dummy load or antenna)

| Check | How | Pass |
| --- | --- | --- |
| RF quiet | Listen on 80–10 m and 2 m, monitor switched on and off, at each band's quiet spot | No new birdies, no raised noise floor. If there are: note the frequencies; the SPI clock (40 MHz) and backlight PWM (5 kHz) are the first suspects |
| RF immunity | SSB then CW on HF, then FM on 2 m, at 20–30 W output, 10 min of normal overs each (not a continuous carrier), unit beside the radio. This tests RF pickup, not current: the current and heat limits are the continuous-current check in section 3 | No resets (uptime keeps counting), `ina` shows few or no I²C errors and re-inits, no display corruption |

## 5. On a real activation

Before leaving: charge the monitor cell, choose the battery you're taking
(Menu → Battery; set up its name, capacity and alarms beforehand with
the desktop app), set start %, and `reset` (or New at power-up).

During: just operate. Note roughly when you change mode or band.

After: download it on the desktop app's Logs tab and graph it on the Graph tab (or `python tools/download.py COMx`, then `python tools/plot.py logs/session_NNNN.csv`).

Look for:

- **Did a warning come on during overs but clear between them?** The
  alarm judges a 10 s average, so long CW overs (high duty) pull it down
  even when the resting voltage is fine. If this happens well before the
  battery is really low, options are a longer `ALARM_FILTER_S` (e.g. 30 s),
  a longer `ALARM_HOLD_MS`, or judging the alarm only on receive-current
  readings. Keep the CSV, so you can compare the options against a real
  activation.
- **Was time remaining steady enough to trust?** If it swings with each
  over, lengthen `STATS_EMA_TAU_S` (600 s now; it was 180 s until issue #26).
- **Did the 10 s rows show the activation well enough for the blog?** If
  a shorter interval would help, `LOG_INTERVAL_MS` can drop to 5 s
  (halves how many hours fit in the log storage).
- **Battery used vs SoC shown at the end**: if the pack ran out at a
  different % than the screen said, the capacity setting is off: real
  usable capacity ≈ mAh used when it hit the critical alarm. Put the
  corrected figure into that battery's profile.

## Results

| Item | Value |
| --- | --- |
| Inversion / rotation / backlight polarity | |
| Zero offset (mA) | **PCB shunt board with a new INA226 module, 28 Dec 2026:** −1.08 (`zero`); reads 0.0 to 0.1 mA with no load from 11 V to 14.6 V. **Copper-clad prototype:** −0.2 (after moving VBS to the shunt pad) |
| Current gain / voltage gain / cell gain | **PCB shunt board with a new INA226 module, 28 Dec 2026:** 0.99930 / 0.99979 / 1.000 (cell not recalibrated). The PCB shunt is within 0.07 % of its nominal 5 mΩ; the prototype needed a 4 % correction. **Copper-clad prototype:** 0.9605 / 1.0001 / 1.000 (not calibrated: the case was sealed first. Reads 4.22 V on charge and 4.19 V just off it, as expected for a full LiPo, so within about 1 %) |
| Accuracy at 0.1 / 1 / 5 A | **PCB shunt board with a new INA226 module, 28 Dec 2026:** 0 A: 0.0 mA. 0.13 A: 131.4 against 132.2 mA on the meter's mA range (−0.8 mA, inside ±2 mA), with a 100 Ω resistor as the load and the meter in series. 1.2 A: 1.208 against 1.211 A (−0.23 %). 5 A: 4.993 against 4.99 A (+0.06 %; the meter showed two decimals). All pass. **Copper-clad prototype:** 0 A: 0.0 mA. 0.14 A: +16 mA (153.4 against 137 mA on the meter's mA range; cause not found, possibly the USB ground loop bypassing the meter). 1 A: not rechecked since the VBS move. 5.2 A: 5.202 against 5.20 (+0.04 %) |
| Accuracy at 11 / 13 / 14.6 V | **PCB shunt board with a new INA226 module, 28 Dec 2026:** 11.012 / 13.011 / 14.610 V against 11.01 / 13.01 / 14.61 V on the meter at the monitor, no load: within the meter's 10 mV resolution, so inside ±20 mV. Pass. **Copper-clad prototype:** Matches a Fluke 177 (±15 mV at 14 V) |
| **Stated tolerance** | **Current ±(0.5 % of reading + 20 mA); voltage ±20 mV.** The 0.1 A target (±2 mA) is not met as measured; accepted for field use (20 mA is about 20 mAh per hour) |
| 1 h charge count error | |
| Continuous current (8 A heat check) | **Copper-clad prototype board**, 28 Dec 2026. 8 A steady load for 30 min, room 23 °C at the start. Lid closed but not screwed down; lifted briefly at each check, so the steady figure may read a few degrees low. Hottest point on the board, by IR thermal camera (emissivity 0.91): 45.7 °C at 5 min, 47.5 °C at 10 min, 51.0 °C at 20 min, 51.0 °C at 25 min, 50.6 °C at 30 min. **Settled at about 51 °C, a rise of about 28 °C, well under the 70 °C pass mark**, and levelling off from 20 min. Zero before and after, and the case wall temperature, weren't recorded. Images below. The shunt board PCB was then tested the same way the same day (next row) |
| Continuous current (8 A heat check), PCB board | **PCB shunt board with a new INA226 module**, 28 Dec 2026. 8 A steady load for 30 min, from 16:15, board at 20 °C at the start. Hottest point on the board, by IR camera: 43.4 °C at 5 min, 46.1 °C at 10 min, 46.6 °C at 20 min, 47.2 °C at 30 min. **Settled at about 47 °C, a rise of about 27 °C, well under the 70 °C pass mark** (IR images below): the same rise as the prototype board (28 °C). Case walls only slightly warm. Zero 0.0 to 0.1 mA cold, 1.0 to 1.6 mA straight after the load came off: within a few mA. Current reading steady to within 0.2 % throughout, and 0 I²C errors at 8 A. **Passes all three criteria.** One INA226 re-initialise when the load was switched off at the PSU (its registers had reset; the firmware restored them by itself). The bench load is a cheap electronic load. **First radio test, the same day:** about 3 minutes of FM overs at up to 8.7 A (10 s average), with many key-ups and unkeys, gave no re-initialise and no I²C errors, so the bench load looks like the cause. Zero afterwards 1.1 mA with nothing connected (the radio drew about 3.4 mA while switched off). This isn't yet the full RF immunity check (10 minutes of overs with USB unplugged) |
| Monitor cell run time; voltage at sleep; any brown-out | 2000 mAh cell, 21–22 Dec 2026, room temperature, 50 % backlight, auto-dim off, a battery connected throughout (so power save didn't apply). Fully charged at 15:35; 3.65 V at 08:25 (16 h 50 min). USB in from 08:25 to 08:41 (readings taken on USB read about 0.15 V high, so ignore them), then 3.67 V at 08:41, 3.63 V at 12:03, 3.43 V at 17:54 with the cell icon yellow (low-cell warning). Slept at 18:41. **26 h 50 min on the cell, about 26 h from a full charge** after allowing about 1 h for the USB top-up: an average of about 75 mA if the cell gave its rated 2000 mAh. No brown-out: the session was saved before the sleep, and on power-up Resume restored it with nothing lost (935.3 mAh before and after; the log has one 18 s gap). The "Monitor cell flat" message wasn't seen |
| Sleep current | |
| RF quiet / immunity notes | 2 m: 5 W handheld, FM on 145.375 MHz, held directly on top of the case: readings didn't move. Copper lining not yet bonded to ground at the time; bonded on 14 Dec 2026, at first to the INA226 module's GND pin, then moved to the main negative as the build guide now says, so repeat the checks. Activation, 13 Dec 2026: 2 m FM and SSB at 10 W for 43 min, no resets, no gaps in the log (every 10 s row had readings), display fine. Bench, IC-7000 at 30 W FM: about 8.9 A, a short test only (the IC-7000 is a 100 W radio turned down, so it draws more than a radio built for 30 W). The full checks (SSB and CW on HF, FM on 2 m, at 20–30 W, 10 min each) are still to do (#40) |
| Field: alarm behaviour, time-remaining stability | Activation, 13 Dec 2026, session 53: 2 m FM and SSB at 10 W, 43 min, 768 mAh, 9.9 Wh (31 % of the 2500 mAh profile). Receive 0.42–0.48 A; transmit up to 2.8 A as a 10 s average. 13.81 V at the start (surface charge), about 13.1 V on receive and 12.7 V on long FM overs (about 0.13 Ω of battery and lead resistance). No alarms: the lowest 10 s average, 12.65 V, was 0.25 V above the warning. Near the end of a discharge, long FM overs will pull the 10 s average about 0.4 V below the resting voltage, so watch for an early warning on a deep discharge (see section 5). Time remaining: not noted |

### Heat check images: copper-clad prototype (28 Dec 2026)

IR camera images of the copper-clad shunt board during the 8 A check, lid lifted. The camera's clock was about 9 h 3 min fast, so the times in the file names are off; corrected, the images line up with the checks below. The temperatures in the table above are the ones read at each check.

| About 5 min | About 10 min | About 20 min | After the test (about 1 h in) |
| --- | --- | --- | --- |
| ![IR image of the shunt board at 8 A, about 5 min in](images/heat-test/20261228_202919_ir.jpg) | ![IR image of the shunt board at 8 A, about 10 min in](images/heat-test/20261228_203325_ir.jpg) | ![IR image of the shunt board at 8 A, about 20 min in](images/heat-test/20261228_204320_ir.jpg) | ![IR image of the shunt board after the test](images/heat-test/20261228_213158_ir.jpg) |

### Heat check images: shunt board PCB (28 Dec 2026)

IR camera images of the PCB stack during its 8 A check, which started at 16:15. The camera's clock was right for this test, so the file names give the time. The temperatures in the table above are the ones read at each check.

| 5 min (16:20) | 10 min (16:25) | 20 min (16:35) | 30 min (16:45) |
| --- | --- | --- | --- |
| ![IR image of the PCB shunt board at 8 A, 5 min in](images/heat-test/pcb_20261228_162002_ir.jpg) | ![IR image of the PCB shunt board at 8 A, 10 min in](images/heat-test/pcb_20261228_162458_ir.jpg) | ![IR image of the PCB shunt board at 8 A, 20 min in](images/heat-test/pcb_20261228_163459_ir.jpg) | ![IR image of the PCB shunt board at 8 A, 30 min in](images/heat-test/pcb_20261228_164454_ir.jpg) |
