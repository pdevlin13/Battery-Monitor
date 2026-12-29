# Inline Battery Monitor – Firmware Brief

Dec 2, 2026 · Paul Devlin, MW0PDV

> The working brief that Claude Code built the firmware from, kept as the design record. To build one, start with the [README](README.md) and the [build guide](docs/build-guide.md).

## Purpose

Build firmware for a small inline battery monitor that sits between a 12 V battery and a portable HF or 2 m (145 MHz) transceiver (10 A peak, 8 A continuous: about 25–30 W output on most radios) on SOTA activations. It shows live voltage, current and power, counts charge used, graphs voltage and current, estimates time remaining and gives a visual low-voltage alarm.

The hardware is ordered. This brief is for Claude Code: it defines the hardware, pin map, behaviour and milestones so development can start once the parts arrive.

## Hardware

All parts are ordered. The ratings are in current, not watts: 10 A peak, 8 A continuous (heat-tested on the shunt board PCB: about 47 °C after 30 min at 8 A, from 20 °C) and 16 V maximum. At these currents most portable radios give about 25–30 W output (a 30 W radio draws about 6–8 A peak), but a 100 W radio turned down can draw more for the same power, so check your radio's current at the power you use. Continuous means full current for minutes at a time, as on long FM or data overs. The continuous-current check (Testing and acceptance) passed on the shunt board PCB on 28 Dec 2026: the board settled at about 47 °C (a 27 °C rise) after 30 min at 8 A, with the case walls only slightly warm and zero within a few mA afterwards.

| Part | Detail | Notes for firmware |
| --- | --- | --- |
| MCU + display | diymore ESP32 board HW-656 (ESP32-WROOM-32, CH340C USB), 1.9" 170×320 ST7789 IPS | Classic ESP32 with DevKit V1 pinout, not S3. Use PlatformIO board `esp32dev` |
| Current/voltage sensor | INA226 breakout (I²C, 36 V bus) | Onboard 0.1 Ω R100 shunt removed; IN+/IN− wired to the external shunt |
| Shunt | 2 × Vishay WSL2512R0100FEA (10 mΩ, 1 W) in parallel = 5 mΩ, 2 W | High-side, in the positive lead. Full scale about 16 A |
| Monitor power | 3.7 V LiPo pouch cell (33 × 56 × 9 mm, 2000 mAh; 1800 mAh cells of the same size are fine) into the board's onboard JST socket (1.25 mm pitch) | Independent of the radio battery. ESP32 GND joined to main battery negative. The board charges the cell from USB (charge LED: blinking = no cell, on = charging, off = full) |
| Button | The board's BOOT button (GPIO0), pressed through a flexible tab printed in the case | Single-button UI (see Display and controls). The EN (reset) button is left uncovered: a power cycle restarts the monitor |
| Power switch | Toggle in the cell's positive lead | Switches the monitor only, never the radio path. The cell only charges from USB with the switch on |
| Enclosure | 3D-printed PETG case, lined inside with copper foil tape bonded to ground, then covered with Kapton tape to insulate it | Lining gives RF screening; display window; printed flexible tab over the BOOT button; 3D-printed strain relief for the battery and radio leads. 110 × 37 × 22.5 mm inside, sized around the assembled hardware (see `hardware/enclosure/`) |
| Connectors | Anderson Powerpole 30 A in (battery) and out (radio) on flying leads | 16 AWG (1.3 mm²) or heavier flexible silicone main wiring, rated for at least 10 A continuous (check the maker's rating), clip-on ferrites (mix 43 or similar) on both flying leads where they leave the case |

The alarm is on the display only: there is no alarm LED or buzzer. There is no reverse-polarity protection; the Powerpoles are polarised, so as long as they are assembled to the usual convention (red +) the battery can't be connected the wrong way round. The monitor has no fuse of its own: the battery supply to the radio must be suitably fused (an inline fuse rated for the radio, which must be no greater than 10 A, on the battery side of the monitor, close to the battery; a short blows a 10 A fuse in milliseconds, while the shunt is rated 20 A and the wiring and Powerpoles more), which also protects the monitor's main current path.

## Pin map and wiring

Display pins are fixed by the board (from its silkscreen); the rest are proposed and should be confirmed during bring-up.

| Function | GPIO | Notes |
| --- | --- | --- |
| TFT MOSI (SDA) | 23 | Fixed by board |
| TFT SCLK (SCL) | 18 | Fixed by board |
| TFT CS | 15 | Fixed by board (strapping pin, already handled by board design) |
| TFT DC (RS) | 2 | Fixed by board (strapping pin). The board's GPIO2 indicator LED is on this line, so it flickers as the display updates |
| TFT RST | 4 | Fixed by board |
| TFT backlight (LEDK) | 32 | PWM dimming. Active-high (high = on), confirmed at bring-up despite the LEDK label |
| INA226 SDA | 21 | Default I²C, 100 kHz |
| INA226 SCL | 22 | Default I²C |
| Button | 0 | BOOT button, the only button. If it is held at power-up the ESP32 starts in download mode; a power cycle clears it. Not used to wake from deep sleep for the same reason |
| Cell voltage sense | 34 | ADC1, input only. 100 kΩ / 100 kΩ divider from the cell + on the board side of the power switch, 100 nF to GND (wiring step 6) |

GPIO33 is free (it was the panel button in the two-button design). Avoid GPIO12 (boot strapping) and GPIO1/3 (USB serial).

The board's headers come pre-soldered and point down at the cell. A pin pressed into a LiPo pouch can short it and start a fire, so trim the header pins to about 1–2 mm with flush cutters (wires are soldered straight to the few pins used: 21, 22, 34, 3V3 and GND), cover the stubs with Kapton, and print a 1 mm PETG divider in the case between the board and the cell, supported by the case walls on all four sides. Give the cell about 1 mm of clearance all round and a thin foam pad, not a tight clamp: pouch cells swell slightly with age and heat.

Wiring essentials:

Before wiring, check the INA226 module works, then prepare it. First connect only VCC (3.3 V), GND, SDA (GPIO21) and SCL (GPIO22), with R100 still fitted and nothing on IN+, IN− or VBS, and run `i2c`: it must show `0x40 (INA226)`, and `reinit` then `ina` should read about 0 V and 0 A with MFG_ID 0x5449. That separates a faulty module from damage done while modifying it. Then remove its onboard shunt, the large black 2512 resistor marked R100 (0.1 Ω) between the IN+ and IN− terminals. Left in place it sits across the sense inputs: with the 10 Ω filter resistors in series it shorts out almost all of the shunt signal, and without them it takes about 5 % of the load current through the thin sense wires. Either way the current readings are wrong. Use two irons, or flood both ends with plenty of fresh solder and lift it, so it comes off cleanly without tearing the pads. Avoid hot air: the INA226 is a few millimetres away and can be killed by heat with no visible sign (the first module at bring-up stopped answering on I²C after R100 came off with hot air). If hot air is the only option, cover the chip with Kapton tape and keep the nozzle on R100. Run the `i2c` check again afterwards. Leave the pads empty: the new shunt goes off the module, not in R100's place. Check with a meter afterwards that IN+ and IN− are no longer shorted together (a few ohms or less means something is still bridging them). Also check whether the module's VBS pin is joined to IN− on the board: if it is, cut that link, because VBS must be wired to the shunt pad itself (step 2).

1. Battery + → Powerpole in → shunt → Powerpole out → radio +. The negative is never broken: inside the case the battery − and radio − leads are joined at one solid point, either a soldered splice or a pad on the shunt board sized for 10 A. This ground point is tapped (step 3); it is the monitor's only connection to the main negative.
2. INA226 IN+ to the battery side of the shunt, IN− to the radio side, taken at the resistor bodies (Kelvin). VBUS to the radio side of the shunt so it reads the voltage the radio sees, with its own wire from the shunt pad, on the shunt side of the IN− filter resistor (step 4), never linked to IN− at the module. The VBUS pin draws about 16 µA (its input is about 830 kΩ); through the 10 Ω filter resistor that is about 160 µV, which reads as a false 30–50 mA across the 5 mΩ shunt and drifts. Found at bring-up: `zero` came out at 33 mA and later read 50 mA; moving VBS to the shunt pad brought it to −0.2 mA.
3. INA226 VCC from the board's 3.3 V. A thin wire (0.25 mm² is plenty: it carries only the monitor's signal currents) runs from the ground point in step 1 to INA226 GND, and on from there to an ESP32 GND pin. The copper lining (step 5) bonds to the same ground point. Don't make a second connection between the main negative and the ESP32 by another route. With the radio also tied to earthed equipment (a mains PSU, or a PC over a CAT lead), plugging the monitor's USB into a PC makes a ground loop through this thin wire: unplug USB while the radio is in use.
4. Input filter on IN+/IN− per the INA226 datasheet: a 10 Ω resistor in series with each input and a 100 nF ceramic capacitor across IN+ to IN−, on the INA226 side of the resistors and close to its pins. The value isn't critical: 100 nF to 1 µF works (corner about 80 kHz down to 8 kHz). Use ceramic (X7R or C0G): it works well at RF, and the voltage across it reverses when the battery is being charged, which rules out polarised electrolytic and tantalum parts. The capacitor alone does almost nothing, because the 5 mΩ shunt drives it from almost no source resistance. Keep both resistors 10 Ω or less. Use two of the same type, picked as a close pair on a meter, and mount them side by side so they stay at the same temperature. Any mismatch only adds a small steady offset, which `zero` removes, so 5 % parts are fine. Redo `zero` after fitting the filter, and `calA` takes out any small gain error.
   Build note from the prototype: the two shunt resistors and the two 10 Ω filter resistors are mounted on a small piece of single-sided copper-clad board, with the copper divided into pads by isolation cuts made with a Dremel (crude is fine). The large copper pads carry the 10 A path and spread the shunt's heat (about 0.5 W at 10 A), which keeps the resistors cool and their readings stable. Keep the cuts wide enough that solder can't bridge them, and keep the sense wires from the filter resistors to the INA226 short: about 30 mm on the prototype, untwisted, which is short enough not to need twisting. Twist them if a longer run is needed.
5. Enclosure lining: bond the copper foil at one point straight to the main ground point (the battery − / radio − join) with a short cable of at least 0.5 mm² to ISO 6722, Class B (100 °C) or higher, which comfortably carries anything the 10 A fuse lets through, not through the INA226 or ESP32 GND pins and with no fuse in it: if a + conductor ever touches the lining, the bond must carry enough current to blow the main fuse at once, and keep that current out of the electronics. Overlap the strips. Use tape with conductive adhesive, so every overlap is a joint; with ordinary foil tape the adhesive insulates and the joins only conduct where bare copper touches. Cover all of it with Kapton so nothing on the boards, the shunt or the Powerpole leads can touch it, paying particular attention to cut edges around the display window, button and lead exits.
6. Monitor cell sense: two 100 kΩ resistors (1 %) in series from the cell's + to GND, with the midpoint to GPIO34 and a 100 nF ceramic from GPIO34 to GND at the board. Take the + from the board side of the power switch (the JST socket's + pin), so the divider draws nothing when the monitor is switched off; its 18 µA when on is negligible. At 4.2 V the midpoint is 2.1 V, inside the ESP32 ADC's range at 11 dB attenuation. Use the board GND pin next to it, not the main ground point. `calCell` trims any resistor error against a meter.

## Functional requirements

The device must provide the following, all from power-up with no setup needed beyond battery capacity.

1. **Live readings:** voltage (V, 2 decimals), current (A, 2 decimals below 10 A), power (W, 1 decimal).
2. **Session statistics:** mAh and Wh used, peak current, minimum and maximum voltage, average current, all resettable.
3. **Uptime:** time since power-up as hh:mm:ss.
4. **Graphs:** scrolling voltage and current traces on one screen, with a selectable time window.
5. **State of charge:** percentage from coulomb counting against a user-set capacity and starting charge. Not from voltage: LiFePO4 is too flat.
6. **Time remaining:** estimated from remaining capacity and a rolling average current.
7. **Low-voltage alarm (visual only):** two levels, amber warning and red critical, shown on screen. Also an amber high-current banner when the current goes over the monitor's own rating (issue #81).
8. **Monitor cell status:** small battery icon for the ESP32's own Li-ion cell, with deep sleep before it runs flat.
9. **Logging:** session data stored to flash and exportable as CSV, so activation power use can be graphed for blog write-ups.

## Measurement and calculations

Use a 0.5 mA current LSB with the 5 mΩ shunt, giving a calibration register of 2048 and a full scale of about 16.4 A.

```latex
CAL = \frac{0.00512}{I_{LSB} \cdot R_{shunt}} = \frac{0.00512}{0.0005 \cdot 0.005} = 2048
```

**INA226 configuration**

- Shunt and bus conversion time 1.1 ms, averaging 16: a new reading about every 35 ms (about 28 Hz), continuous shunt + bus mode.
- Bus voltage LSB 1.25 mV; power LSB 12.5 mW (25 × current LSB).
- Store shunt resistance and a gain correction factor in settings so calibration against a multimeter is a serial command, not a recompile.
- On any I²C error, retry, then re-initialise the INA226. RF from the transmitter can upset the bus.

**Charge and energy**

- Integrate on every reading using measured elapsed time (`micros()`), not an assumed interval: mAh += I × dt, Wh += V × I × dt.
- Count discharge only; ignore small negative readings (offset noise) below 5 mA.
- Peak current is taken from the 35 ms readings, so it reflects short TX peaks but not sub-millisecond spikes.

**State of charge and time remaining**

- SoC % = (capacity × start % − mAh used) ÷ capacity.
- Time remaining = remaining mAh ÷ average current, using an exponential moving average with about a 10-minute time constant, because SSB and CW current is bursty. (3 minutes at first; the 13 Dec 2026 activation showed it swinging with each pile-up, issue #26.)
- Show "--:--" when average current is below 50 mA or the estimate exceeds 99 h.

**Alarm logic**

- Judge voltage on a filtered value (about 10 s average), not the instantaneous reading, so TX sag does not trigger it.
- Raise a level only after the filtered voltage stays below threshold for 5 s; clear only above threshold + 0.1 V (hysteresis).
- Default thresholds for 4S LiFePO4: warning 12.4 V, critical 12.0 V. Both adjustable.

**High-current alarm**

- Over the monitor's own rating, not the battery's, so the limits are fixed in `config.h` (`HIGH_*`), not in the menu or the battery profiles.
- Peak: two 35 ms readings in a row over 10 A (about 70 ms), so a single plug-in inrush spike doesn't raise it.
- Continuous: every 1 s average over 8 A for 30 s. A steady FM over counts; bursty SSB, with short peaks over 8 A and a much lower average, doesn't. A gap in the readings under 5 s (the main loop pauses for about a second at each 60 s save) doesn't restart the 30 s; a longer one does.
- Judged on the size of the current, so heavy charging through the monitor counts too. The banner stays for 10 s after the current is back within the limit, so a short peak is still seen.

## Display and controls

Four screens in landscape (320×170), high-contrast large digits on black, drawn with sprites to avoid flicker.

| Screen | Content |
| --- | --- |
| Main | Large V and A, W, SoC bar with %, time remaining, uptime, cell icon, alarm banner |
| Graph | Scrolling V (top) and A (bottom) traces with min/max labels; window 2, 10 or 30 min |
| Stats | mAh, Wh, peak A, min V, max V, average A, uptime |
| Menu | Battery (1–4), backlight, graph window, capacity, start %, chemistry preset, warning V, critical V, auto-dim, power save, reset session, exit. Capacity, chemistry and the alarm voltages are the active battery's. Calibration (shunt, gains, zero) is by serial command or the desktop tool only |

**Button (single-button controls)**

One button, read with OneButton's click, double-click and long-press events. A single press is recognised only after the double-press window (about 0.35 s) has passed.

| Where | Single press | Double press | Long press (1 s) |
| --- | --- | --- | --- |
| Main / Graph / Stats / Diagnostics | Next screen | Open the menu | Nothing |
| Menu | Nothing | Next item | Select the item |
| Editing a value | Step the value (wraps at the end) | Step it twice, so a quick double tap isn't lost | Save and return to the menu |
| Reset confirm | Cancel | Cancel | Reset the session |
| Power-up prompt | Nothing | Switch between Resume and New | Confirm straight away |

- With no press for 10 s in the menu, or 30 s while editing a value, the menu closes and the Main screen returns; an unsaved edit is discarded. Editing gets longer so there's time to read the screen and count steps (found at bring-up: 10 s was too short).
- Reset session needs a second long press to confirm, so a squashed button can't clear a session.
- Value steps: battery 1 → 2 → 3 → 4 (shown with its name; while choosing, the rows below preview that battery's values), capacity from a list (1000, 1500, 2000, 2500, 3000, 4000, 5000, 6000, 8000, 10000 mAh; any other value by serial command), start % in 10 % steps, voltages in 0.1 V steps, backlight 25/50/100 %, graph window 2/10/30 min, chemistry and auto-dim from their options.
- Precise settings (shunt, current and voltage gain, zero) stay on the serial commands; they are set once at the bench.

**Alarm display**

- Warning: amber banner on every screen.
- Critical: whole screen border and voltage figure flash red, backlight forced to full and auto-dim suspended.
- High current: amber banner on every screen, "HIGH CURRENT" with the largest current seen, or "over 8 A for 30 s". One banner line: battery critical shows first, then high current, then the low-battery warning, then no battery.
- No battery (a reading below 5 V): no alarm. A grey "NO BATTERY" banner on every screen with the minutes until the power-save sleep, dashes for V, A and W on Main, and the backlight dimmed (a press brightens it for 60 s). The alarm's 10 s average starts again when a battery is connected, so the 0 V readings can't raise a false alarm.

**Refresh and backlight**

- Numbers update at 4 Hz; graph adds a point every 1 s for the 2 min window (scaled for longer windows).
- Backlight via PWM on GPIO32, levels 25/50/100 %, with optional auto-dim after 60 s of no button press.

## Settings, persistence and logging

Settings live in NVS (`Preferences`); session logs live in LittleFS and are exported over USB serial.

**Settings (NVS), with defaults**

- Four battery profiles, each with a name (up to 10 characters), capacity, chemistry and warning / critical voltage. Defaults: "Bat 1" to "Bat 4", 2500 mAh, LiFePO4 4S, 12.4 V / 12.0 V
- Active battery (default 1), remembered across power cycles; start charge: 100 %
- Chemistry preset: LiFePO4 4S (sets alarm defaults); also Li-ion 3S, LiPo 3S and SLA presets
- Shunt resistance: 0.005 Ω; current gain: 1.000; voltage gain: 1.000; zero offset: 0 mA (measured with no load)
- Calibration changed over serial (`calA`, `calV`, `zero`, `shunt`, `gain`, `vgain`) is saved straight away
- Backlight level, auto-dim on/off, graph window, power save on/off (default on)

**Battery profiles**

- In the field the user picks Bat 1 to Bat 4 from the menu. Saving a different battery starts a new session (the totals belong to the battery they were drawn from; the old session stays in the log). The session record stores the battery index, and Resume restores it.

**Configuration protocol and desktop app**

- `config` prints every setting as `key=value` between `# begin config` and `# end config`; `set key=value` changes one and answers `# ok key=value` or `# err key: why`, changing nothing on an error. Keys: `active`, `batN.name`, `batN.capacity`, `batN.chem` (`lifepo4`, `liion3s`, `lipo3s`, `sla`; loads that chemistry's alarm preset), `batN.alarm=warn,crit`, `start`, `backlight`, `autodim`, `powersave`, `graph`, `shunt`, `gain`, `vgain`, `zero_ma`, `cellgain`. The format lives in `config_kv.*`, which is host-tested.
- `tools/monitor_gui.py` (Python + Tkinter) is the one desktop app, with tabs for live readings (`watch` plus `stats`, `cell` and `alarm` every 5 s), settings, calibration, logs, graphs and a serial console. Settings: reads the config, edits it in a form, saves and loads JSON files, and writes back only what changed: a battery's alarm after its chemistry, and `active` last, after asking, since it starts a new session. Calibration: `zero`, `calV`, `calA` and `calCell` with the meter reading typed in and the monitor's reading alongside; it asks before a correction over 5 %, and a calibration always updates the form, so a later Write can't put old gains back. Logs: list, download and `clear`. Graph: the session CSVs on the PC, graphed in the tab (`plot.draw`) with title and alarm lines, the summary to copy and save as PNG; it works without the monitor. It holds one connection open, used by a worker thread, opened without toggling DTR/RTS; the serial code is in `tools/monitor_link.py`, shared with `download.py`, and `tools/test_monitor_link.py` tests it all against a simulated monitor.

**Session persistence**

- Save running totals (mAh, Wh, peak, min V, max V, session time, start %, battery) to NVS every 60 seconds, on session reset, on leaving the menu and before low-cell sleep. NVS is wear-levelled, so a small record every minute is safe for years. At most the last minute is lost on a power cut.
- At power-up, offer "Resume session / New session" for 5 s with the default highlighted: a double press switches choice, a long press confirms at once, otherwise the highlighted choice is taken when the 5 s ends. The default is New, except after a low-cell sleep, when it is Resume (the last save before sleeping sets a flag in the session record; any later save clears it). A single press does nothing at the prompt, so a press just to check a still-flat cell can't replace the saved session with an empty one. Nothing is saved until the choice is made, and readings taken while the prompt is up count towards whichever session is chosen.

**Logging**

- One CSV row every 10 s to LittleFS: seconds since start, V, A, W, mAh, alarm level. V, A and W are averages over the 10 s (empty when there were no readings). Rows are buffered and written with the 60 s save.
- One file per session, oldest deleted when flash is 80 % full.
- Serial commands at 115200 baud: `list`, `dump <n>` (prints the CSV; no `n` = current session), `clear` (deletes every session except the current one), `save` (save now). A dump is sent a line at a time from the main loop, so measurement carries on.
- All data comes off over USB serial; there is no Wi-Fi or Bluetooth download (see Constraints). The desktop app's Logs tab, or the command-line `tools/download.py`, saves each session as a `.csv` file, opening the port without toggling DTR/RTS so it doesn't reset the board. Session numbers restart at 1 if the flash is erased, so a download replaces a file only when it holds the same rows and more; a different log with the same number is saved as `session_NNNN_2.csv`.

## Constraints

The monitor must not interfere with the receiver and must run all day on its own cell.

- **Radios off:** Wi-Fi and Bluetooth are never initialised, so they stay off. Do not include `WiFi.h`, call `WiFi.mode()` or `btStop()`, or use any BT library: each links a full radio stack (about 580 KB of flash between them) to switch off something that was never on.
- **Low power:** CPU at 80 MHz; target under 100 mA average from the cell at 50 % backlight.
- **Monitor cell:** read through the GPIO34 divider using calibrated ADC; warn at 3.5 V, save session and enter deep sleep at 3.3 V. The sleep has no wake source: charge the cell, then switch off and on. Waking on the BOOT button isn't used because the button would still be held as the chip restarts, and GPIO0 low at reset starts the download mode.
- **Power save:** if no battery has been seen (no reading of 5 V or more) for 30 minutes, save the session and deep sleep the same way, so a monitor switched on by accident in a rucksack doesn't run its cell flat. Any battery reading, button press or serial command restarts the time, so the desktop app keeps it awake on the bench. The next power-up defaults to New. Power save is on by default and can be turned off in the menu or with `powersave=0`, for long bench or charging sessions; the "NO BATTERY" banner then shows no countdown. Before either sleep, put the INA226 into power-down (about 0.33 mA saved). On USB power the switch doesn't restart the board: unplug USB, then switch off and on.
- **Robustness against RF:** I²C at 100 kHz, error retry and re-init, task watchdog enabled, no blocking delays in the main loop.
- **Safety of the radio path:** firmware never switches or interrupts the main current; a firmware crash must not affect the radio.
- **Strapping pins:** do not drive GPIO0 at boot; leave GPIO12 unused.

## VHF and UHF use

The monitor is used on HF and 2 m (145 MHz). It isn't used on 70 cm here, but builders who want UHF should read the last list.

**2 m (145 MHz)**

- Mix 43 ferrites work well at 145 MHz. On the low HF bands (80–40 m) mix 31 is more effective, so if HF RF gets into the unit there, add a mix 31 clip-on as well.
- FM draws full current for the whole over, unlike bursty SSB. Long overs pull the 10 s alarm average down and could raise a warning early. If the field test shows this, lengthen `ALARM_FILTER_S` or judge the alarm on receive-current readings only.
- ESP32 clock harmonics fall at 120 and 160 MHz (40 MHz crystal and SPI clock, 80 MHz CPU), close to but not on 2 m. If a birdie lands on a frequency in use, change the display SPI clock in `platformio.ini` to move it.

**Notes for 70 cm (433 MHz) builders**

- Mix 43 is weak at 433 MHz: add a UHF-rated clip-on (mix 61 or similar) to each lead.
- The 100 nF filter capacitor has little effect at UHF. The input filter is a low-pass filter, but a real capacitor has a little inductance of its own (about 1 nH, more with its pads and leads). Above its self-resonant frequency, somewhere around 10–30 MHz for 100 nF, it behaves as an inductor: at 433 MHz it is roughly 10–20 Ω, no longer the near-short the filter needs. Smaller values resonate higher (1 nF at about 150–250 MHz, 100 pF higher still), so fit a 100 pF or 1 nF ceramic in parallel with the 100 nF, and across the INA226 supply pins, right on the pins with the shortest possible connections. The capacitor also only filters RF that differs between IN+ and IN−; RF arriving on both together is left to the ferrites and the lining, which matter more as the frequency rises.
- Keep openings in the copper lining under about 7 cm (a tenth of a wavelength) and overlap the joins well.
- Keep the I²C wires short and twisted with ground; if the bus errors on transmit, add 100 Ω in series with SDA and SCL.
- The 40 MHz clock's 11th harmonic is 440 MHz, the top edge of the UK 70 cm band: listen for it, and move the SPI clock if it matters.
- The case sits closer to a handheld's antenna than to an HF antenna, so test RF immunity at full power with the antenna in its normal place.

## Toolchain and structure

PlatformIO with the Arduino framework, board `esp32dev`, kept in a git repo with this brief as `CLAUDE.md`.

**Libraries (suggested)**

- Display: TFT\_eSPI with a custom setup for ST7789 170×320 and the pins above (LovyanGFX is an acceptable alternative)
- INA226: RobTillaart INA226, or a small register-level driver if it gets in the way of calibration
- Buttons: OneButton
- Storage: Preferences (NVS) and LittleFS

**Source layout**

```
src/
  main.cpp        setup, main loop, scheduler
  config.h        pins, defaults, timing constants
  sensor.*        INA226 init, calibration, reads, error recovery
  stats.*         coulomb counting, peaks, averages, SoC, time remaining
  alarm.*         filtered voltage, thresholds, hysteresis
  cell.*          monitor cell ADC, low-cell sleep
  idle.h          power save: no battery for 30 min, sleep
  settings.*      NVS load/save, battery profiles, presets
  config_kv.*     key=value settings protocol (config / set)
  controls.*      single-button state machine
  logger.*        LittleFS CSV, serial commands
  ui/             screens (main, graph, stats, settings), widgets, backlight
```

Keep measurement and statistics free of display code so they can be unit-tested on the host (`pio test -e native`).

## Milestones

Build in this order, each milestone working on the hardware before the next starts.

1. **Bring-up:** display test pattern with the board's pins, backlight PWM and its polarity confirmed, button tested.
2. **Sensor:** INA226 configured and calibrated; raw V, A, W on screen; I²C error recovery.
3. **Statistics:** mAh, Wh, peak, min/max V, average, uptime; host unit tests for the maths.
4. **Main and Stats screens** with button navigation and session reset.
5. **Graph screen** with scrolling V and A traces and selectable window.
6. **Alarm:** filtered voltage, two levels, hysteresis and on-screen indication.
7. **Settings:** menu, NVS storage, presets; SoC and time remaining.
8. **Monitor cell:** voltage icon, low-cell save and deep sleep.
9. **Logging:** LittleFS CSV, session resume, serial export.
10. **Field test** on a real activation and tune averaging and thresholds.
11. **Single-button controls:** replace the two-button scheme built in milestones 4–7 with the single-button controls above (menu, value steps, timeout, power-up prompt). Update the serial button-simulation commands, the README's "Using it" section and `docs/field-test.md` to match. GPIO33 is no longer used.
12. **Battery profiles and desktop configuration:** four named battery profiles chosen from the menu, the `config` / `set` protocol and the desktop configuration tool.
13. **Desktop app:** merge the configuration tool, calibration and log download and graphs into one window, `tools/monitor_gui.py`, with live readings and a serial console. `download.py` and `plot.py` stay as command-line tools.
14. **Power save:** deep sleep after 30 minutes with no battery connected, in case the monitor is switched on by accident (`idle.h`, host-tested). A menu setting turns it off.
15. **High-current alarm:** amber banner over 10 A peak or 8 A for 30 s, the monitor's own rating (issue #81, `alarm.*`, host-tested).

## Testing and acceptance

The firmware is done when every check below passes on the built unit.

| Check | Method | Pass |
| --- | --- | --- |
| Current accuracy | Bench PSU + load, compare with a multimeter at 0.1 A, 1 A and 5 A | Within ±2 mA at 0.1 A; within ±1 % at 1 A and 5 A after calibration |
| Voltage accuracy | Compare at 11, 13 and 14.6 V | Within ±20 mV |
| Charge counting | Known constant load for 1 hour | mAh within ±2 % of current × time |
| Alarm | Lower PSU through thresholds; pulse load to mimic TX | Triggers after 5 s below threshold; no trigger from 6 A TX pulses; clears with hysteresis |
| High current | Bench load: 11 A for a second or two; plug a radio in (inrush); then 8.5 A steady for 40 s; then 9 A pulses, 1 s on and 1 s off | Banner after two readings over 10 A, not from the plug-in inrush; "over 8 A for 30 s" after 30 s at 8.5 A; nothing from bursty pulses; clears 10 s after |
| No battery | Unplug the battery, then plug it back in | "NO BATTERY" banner and dimmed backlight, no alarm; no false alarm on reconnecting |
| Time remaining | Steady and bursty loads | Stable to within ±10 % over 5 min of bursty load |
| RF quiet | Monitor on and off while listening on 80–10 m and 2 m | No new birdies or raised noise floor |
| RF immunity | Transmit SSB and CW on HF, and FM on 2 m, at 20–30 W output, for 10 min of normal overs each (not a continuous carrier) next to the unit. This tests RF pickup; current and heat are the continuous-current check | No resets, I²C lock-ups or display corruption |
| Continuous current | Lid on, 8 A steady load for 15 min. Note the shunt's temperature (thermocouple through the lead gap, or by touch as soon as the lid is off) and run `zero` cold and again after the load | Shunt under about 70 °C, case walls no more than warm, zero within a few mA of its cold value |
| Monitor cell | Run from full charge with 50 % backlight | At least 12 hours; clean save and sleep at 3.3 V |
| Power save | Switch on with no battery connected, no USB, and leave it | "No battery 30 min" and deep sleep after 30 min; a battery connected, or a press, restarts the time; the next power-up defaults to New. With power save off in the menu, no countdown and no sleep |
| Resume | Power off mid-session, power on, choose Resume | Totals restored to within the last 60 s |
| Battery profiles | Choose another battery from the menu; power cycle | New session on the new battery's capacity and alarms; the choice survives the power cycle |
| Desktop app | With `monitor_gui.py`: read, edit, write and read back the settings; save and load a file; calibrate; download and graph a session | Values match; no reset of the board |

## Open questions

Resolve these during bring-up; none blocks starting.

- [x] Backlight polarity on GPIO32 (LEDK): high = on (active-high), confirmed on the board.
- [x] Does the board's JST socket include a USB charger? Yes, confirmed from the product photo.
- [x] JST socket size: 1.25 mm pitch (a 1.25 mm lead fits).
- [x] JST socket polarity: checked with a meter against the cell's leads before plugging in; correct.
- [x] Does the board's regulator keep running as the cell falls toward 3.3 V? Yes: on the run-down test (22 Dec 2026) it ran to the 3.3 V sleep, saved the session and resumed it with nothing lost, so the thresholds stay at 3.5 V and 3.3 V.
- [x] Default main battery: LiFePO4 4S, 2500 mAh.
- [x] Printed tab over BOOT: position, travel and stiffness settled over the test fits. EN (reset) sits close to BOOT and was pressed by mistake early in bring-up, restarting the monitor; the final lid keeps the tab clear of it.
- [x] Enclosure size: settled over six test fits at 95 × 37 × 22.5 mm inside (99 × 41 × 26.5 mm outside), then lengthened to 110 mm inside (114 mm outside) for the shunt board PCB stack, so the power switch clears the INA226 module. The fit log is in `hardware/enclosure/README.md`.
- [x] Screen orientation: rotation 1, USB end on the right, reads the right way up. Display colours correct with no inversion.
