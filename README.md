# Inline Smart Battery Monitor

ESP32 firmware, and build information, for a small inline battery monitor. It sits between a battery and a portable HF or 2 m transceiver (rated 10 A peak and 8 A continuous, which on most portable radios is about 25–30 W output) on SOTA activations, or other similar portable operations. It shows live voltage, current and power, counts the charge used, graphs voltage and current, estimates the time remaining and gives an on-screen low-voltage alarm. Each session is logged to flash so you can graph an activation's power use afterwards.

> **Beta:** this project is still in beta, as it isn't fully tested yet. There will likely be problems I haven't come across, so please bear that in mind before building one. I've built and tested a unit and it works well so far, and there will be hardware and firmware improvements over the coming weeks. If you build one, please share your experience by [opening an issue](https://github.com/pdevlin13/Battery-Monitor/issues).

Setup and calibration are done from a PC with the [desktop app](#desktop-app), `tools/monitor_gui.py`: name your batteries, calibrate against a meter step by step, and download and graph the logs, all in one window.

No Windows? Everything the desktop app does can also be done with plain [serial commands](#serial-commands) from any serial terminal at 115200 baud, on Linux, macOS or anything else: `config` and `set` for the battery settings, `zero`, `calV`, `calA` and `calCell` for calibration, and `list` and `dump` for the logs. The desktop app is written in Python, so it may run on Linux and macOS too, but it has only been tried on Windows.

**Documents:** the [user manual](docs/user-manual.md) covers using it; the [build guide](docs/build-guide.md) covers building one.

**Web flasher:** [install the firmware from your browser](https://pdevlin13.github.io/Battery-Monitor/), in Chrome or Edge on a computer, with nothing to install. See [Flashing from your browser](#flashing-from-your-browser).

**Contents:** [Coming next](#coming-next) · [Features](#features) · [Hardware](#hardware) · [Flashing from your browser](#flashing-from-your-browser) · [Getting the code](#getting-the-code) · [Building](#building) · [Using it](#using-it) · [Calibration](#calibration) · [Desktop app](#desktop-app) · [Serial commands](#serial-commands) · [Getting the logs off](#getting-the-logs-off) · [Tests](#tests) · [Layout](#layout) · [How this was made](#how-this-was-made) · [Licence](#licence)

**Accuracy:** calibrated against a multimeter, the prototype reads current to ±(0.5 % of reading + 20 mA) and voltage to ±20 mV. On the bench it read 0.0 mA with no load and 5.202 A against the meter's 5.20 A, and its voltage matched a Fluke 177. See [Calibration](#calibration) for the details.

<p>
  <img src="docs/images/main_transmit.png" width="320" alt="Main screen while transmitting: 12.71 V, 7.84 A, 99.6 W, 3 h 19 m left, 88 %">
  <img src="docs/images/graph_ssb_10min.png" width="320" alt="Graph screen: 10 minutes of voltage and current during SSB operation">
</p>
<p>
  <img src="docs/images/stats.png" width="320" alt="Stats screen: mAh, Wh, average and peak current, min and max voltage, session time">
  <img src="docs/images/alarm_warning_main.png" width="320" alt="Main screen with the amber low-voltage warning banner">
</p>

*These are the firmware's real screen code, rendered on a PC (see [Screenshots](#screenshots)).*

> **Who this is for:** this is a project for experienced builders, not a kit. It assumes you're comfortable with SMD rework (removing the module's shunt), wiring a high-current path safely, building and flashing ESP32 firmware with PlatformIO, and calibrating against a meter. The [build guide](docs/build-guide.md) shows how the prototype was built; adapt it to your own parts.
>
> It's shared as is, without any warranty. It involves a LiPo cell and a 10 A current path, and the monitor has no fuse of its own, so the battery lead must be fused, with a fuse no greater than 10 A, on the battery side of the monitor. Build and use it at your own risk. I'm happy to help where I can through the [issues page](https://github.com/pdevlin13/Battery-Monitor/issues), but I can't promise support.

## Coming next

Field testing for the LilyGO T-Display-S3: an ESP32-S3 board with the same 1.9" screen, without any header pins. The shunt board PCB is now built and tested (December 2026; results in the [field test](docs/field-test.md#results)), the latest LilyGo S3 build used this PCB instead of hand-cut copper-clad. See [LilyGO T-Display-S3 (beta)](#lilygo-t-display-s3-beta) for what has been tested so far.

## Features

- **Live readings:** volts (2 decimals), amps (2 decimals below 10 A) and watts (1 decimal), updated 4 times a second.
- **Session statistics:** mAh and Wh used, peak current, min and max voltage, average current and session time, all resettable.
- **Four battery profiles:** each has its own name, capacity, chemistry and alarm voltages. Pick Bat 1 to Bat 4 from the menu in the field; the monitor remembers the last one. Presets for LiFePO4 4S, Li-ion 3S, LiPo 3S and SLA.
- **State of charge** from coulomb counting against your battery's capacity and starting charge. Voltage is not used, because chemistries like LiFePO4 have a pretty flat voltage curve.
- **Time remaining** from the remaining capacity and a 10-minute moving average of current, so SSB peaks or CW won't make it jump about.
- **Graphs:** scrolling voltage and current over 2, 10 or 30 minutes.
- **Two-level low-voltage alarm** on screen: an amber warning, then red critical. It judges a 10 s average and needs 5 s below the threshold, so voltage sag on transmit doesn't set it off. It has 0.1 V hysteresis.
- **Monitor cell:** the ESP32 runs from its own Li-ion cell, which the board charges from USB. A battery icon shows its charge. Before the cell runs flat, the monitor saves the session and goes into deep sleep. On test at room temperature, a 2000 mAh cell ran the monitor for about 26 hours from a full charge at 50 % backlight (see the [user manual](docs/user-manual.md)).
- **No battery:** with no battery connected it shows "NO BATTERY" and dims the screen, rather than raising the alarm.
- **High-current warning:** an amber banner if the current goes over the monitor's rating: 10 A (two readings in a row, so a plug-in inrush doesn't count) or 8 A for 30 s.
- **Power save:** switched on with no battery connected for 30 minutes, say by accident in a rucksack, it saves and goes into deep sleep. Switch off and on to wake it. Power save can be turned off in the menu.
- **Session resume:** totals are saved every 60 s. At power-up you get 5 s to choose Resume or New.
- **Logging:** one CSV file per session, a row every 10 s. Download over USB and graph it on the PC.
- **Desktop app:** one window on the PC for live readings, the settings (edit, save to a file, write back), calibration step by step, and downloading and graphing the logs.
- **Calibration over serial** against a multimeter, with no recompiling.
- **Radio friendly:** Wi-Fi and Bluetooth are never switched on. I²C runs at 100 kHz and recovers from errors, in case RF upsets the bus. The firmware never switches the radio's supply.

## Hardware

| Part | Notes |
| --- | --- |
| diymore ESP32 board HW-656 | ESP32-WROOM-32 with a 1.9" 170×320 ST7789 IPS display, CH340C USB and a Li-ion charger on its JST socket. I chose this board based on cost and availability on Amazon|
| or LilyGO T-Display-S3 (beta) | ESP32-S3 with the same 1.9" 170×320 screen, native USB, no header pins and its own cell charger and cell sense. Cheaper (about £12.73 delivered from AliExpress), with its own case. See [LilyGO T-Display-S3 (beta)](#lilygo-t-display-s3-beta) |
| INA226 breakout | Onboard 0.1 Ω shunt removed; IN+/IN− wired to the external shunt |
| Shunt | 2 × Vishay WSL2512R0100FEA (10 mΩ) in parallel = 5 mΩ, high side. Full scale about 16 A. I purchased mine from CPC|
| Input filter | 10 Ω in series with each of IN+ and IN− (matched), 100 nF across them |
| 3.7 V LiPo pouch cell, 33 × 56 × 9 mm, 2000 mAh (1800 mAh is fine) | Powers the monitor only, through a toggle switch. Plugs into the board's 1.25 mm JST socket; sits under the board behind a 3D printed divider, with the HW-656's header pins trimmed |
| No extra button | One of the board's own buttons is the only control, pressed through a flexible tab printed in the case: BOOT on the HW-656, IO14 on the T-Display-S3 |
| Anderson Powerpole 30 A | Battery in, radio out, on flying leads with clip-on ferrites (mix 43 or similar), 16 AWG (1.3 mm²) or heavier flexible silicone wire, rated for at least 10 A continuous |
| 3D-printed PETG case | One version for each board. Display window, printed button tab and strain relief for the leads; lined with conductive-adhesive copper tape bonded to ground and insulated with Kapton tape. STLs and the script that makes them in [hardware/enclosure](hardware/enclosure/README.md) |

Rated in current, not watts: 10 A peak, 8 A continuous (heat-tested on the shunt board PCB: about 47 °C after 30 min at 8 A, from 20 °C; see the [field test](docs/field-test.md#results)) and 16 V maximum. At these currents most portable radios give about 25–30 W output; a 30 W radio peaks at about 6–8 A. Check your radio's current at the power you use, as a 100 W radio turned down can draw more than one built for 30 W. Continuous means full current for minutes at a time, as on long FM or data overs. The monitor has no fuse of its own, so fit an inline fuse rated for the radio, which must be no greater than 10 A, on the battery side of the monitor, close to the battery. Full parts list with prices: [docs/bom.md](docs/bom.md) (about £55 in parts per monitor, counting only what one monitor uses).

### Pins (HW-656)

The T-Display-S3's pins are in [its own section](#lilygo-t-display-s3-beta).

| Function | GPIO |
| --- | --- |
| Display MOSI / SCLK / CS / DC / RST | 23 / 18 / 15 / 2 / 4 (fixed by the board) |
| Display backlight (PWM, high = on) | 32 |
| INA226 SDA / SCL | 21 / 22 |
| Button (BOOT) | 0 |
| Monitor cell sense (100 k / 100 k divider) | 34 |

### Wiring

First check the INA226 module answers on I²C (`i2c` should show `0x40`) before changing anything on it. Then remove its onboard 0.1 Ω shunt (the large resistor marked R100) and leave its pads empty. Left in place it sits across the sense inputs and makes the current readings wrong. Use two irons or flooded solder rather than hot air, which can kill the INA226 next to it. The [build guide](docs/build-guide.md) has the steps and the wiring diagrams.

1. Battery + → Powerpole in → shunt → Powerpole out → radio +. The negative isn't broken: battery − and radio − are joined at one solid point inside the case.
2. INA226 IN+ goes to the battery side of the shunt and IN− to the radio side, both taken at the resistor bodies. VBUS connects to the radio side of the shunt, so it reads the voltage the radio sees. Take it from the shunt pad with its own wire, not from the module's IN− pin: the VBUS pin draws about 16 µA, and through the 10 Ω filter resistor that makes a false 30–50 mA that drifts.
3. The INA226 runs from the board's 3.3 V. A thin wire runs from that negative join to INA226 GND and on to ESP32 GND: the monitor's only link to the main negative. The copper lining bonds to the same point.
4. Monitor cell sense (HW-656 only; the T-Display-S3 has its own): 100 kΩ + 100 kΩ in series from the cell + (board side of the power switch) to GND, midpoint to GPIO34, 100 nF from GPIO34 to GND.

In the prototype the two shunt resistors and the two 10 Ω filter resistors sit on a small piece of copper-clad board, its copper cut into pads with a Dremel. The large pads carry the 10 A path and spread the shunt's heat.

### LilyGO T-Display-S3 (beta)

The firmware also runs on the LilyGO T-Display-S3: an ESP32-S3 board with the same 1.9" 170×320 screen and no header pins. The INA226, shunt, filter and wiring are the same as above; only the board's pins differ:

| Function | GPIO |
| --- | --- |
| Display | 8-bit parallel, fixed by the board |
| Display backlight (PWM, high = on) | 38 |
| INA226 SDA / SCL | 18 / 17 |
| Button | 14 (the IO14 key; BOOT does nothing) |
| Monitor cell sense | 4, through the board's own divider: no divider resistors to fit |

The case is in [hardware/enclosure/t-display-s3](hardware/enclosure/README.md#t-display-s3-version), and each release has its STLs (`t-display-s3-*.stl`).

Tested on the S3 so far: the display, button, INA226 and calibration, the cell reading and charging icon, the desktop app, and 8 A for 10 minutes. Not yet tested: the low-cell sleep, power save, the RF quiet check, and a complete build in the lined PETG case. Treat it as a beta until those are done.

The web flasher is for the HW-656 only. To flash the S3, use the `-s3-` files attached to the release with `esptool` (`pip install esptool`), changing the port to yours:

```sh
python -m esptool --chip esp32s3 --no-stub --port COM7 write_flash 0x0 battery-monitor-<tag>-s3-factory.bin    # first install
python -m esptool --chip esp32s3 --no-stub --port COM7 write_flash 0x10000 battery-monitor-<tag>-s3-update.bin  # update
```

`--no-stub` is needed: esptool's usual loader stops answering on the S3's USB. If the board won't connect, hold BOOT, press and release RST, then let go of BOOT, and try again; press RST afterwards to start the firmware. To build it yourself, use `pio run -e t-display-s3 -t upload`.

[CLAUDE.md](CLAUDE.md) is the full design brief: requirements, measurement maths, alarm logic, the acceptance tests and the open questions for bring-up.

## Flashing from your browser

The quickest way to put the firmware on the board is the **[web flasher](https://pdevlin13.github.io/Battery-Monitor/)**: plug the board in by USB, open the page in Chrome or Edge on a computer, and click a button. There's nothing to install. It has two buttons:

- **Update** keeps your battery settings, calibration and logs. When it asks **Erase device?**, leave it unticked.
- **First install** is for a new board, or to start again; it clears the settings and calibration.

The flasher is for the HW-656; the T-Display-S3 is flashed with `esptool` (see [LilyGO T-Display-S3 (beta)](#lilygo-t-display-s3-beta)). The flasher always has the firmware from the latest [release](https://github.com/pdevlin13/Battery-Monitor/releases). Each release also has the same two firmware files attached, for flashing with `esptool` (the factory file at 0x0, the update file at 0x10000). To change the firmware yourself, get the code and build it as below.

## Getting the code

You'll need [VS Code](https://code.visualstudio.com/) with the [PlatformIO](https://platformio.org/install/ide?install=vscode) extension. Then use one of these:

1. **The latest release (recommended):** open [Releases](https://github.com/pdevlin13/Battery-Monitor/releases), download the **Source code (zip)** for the newest version and unzip it. A release is a version that has been tested on the hardware; the STLs for the case are attached to it too.
2. **The newest code:** on the repository's front page, click the green **Code** button, then **Download ZIP**, and unzip it. This has the latest changes, which may not have been tested on the hardware yet.
3. **Clone it with Git:** click **Code** and copy the URL, then in VS Code press Ctrl+Shift+P, choose **Git: Clone** and paste it. This needs [Git](https://git-scm.com/) installed, but later updates are then a single **Pull** (Ctrl+Shift+P, **Git: Pull**).

In VS Code, use **File → Open Folder** and choose the unzipped or cloned folder (the one with `platformio.ini` in it). PlatformIO recognises the project and downloads the ESP32 tools and libraries it needs the first time you build, which takes a few minutes.

On a phone or tablet, GitHub can hide the **Code** button; switch the browser to its desktop site to see it.

## Building

You need [PlatformIO](https://platformio.org/), either in VS Code or the command line.

```sh
pio run -e esp32dev               # build
pio run -e esp32dev -t upload     # flash
pio run -e t-display-s3 -t upload # build and flash the T-Display-S3 version instead
pio device monitor                # serial console, 115200 baud; type 'help'
```

The first boot formats the log storage, which takes a few seconds.

The PC tools need Python 3 with two packages:

```sh
pip install pyserial matplotlib
```

`pyserial` is for talking to the monitor and `matplotlib` for the graphs. The desktop app uses Tkinter, which comes with Python on Windows; on Linux it's usually a separate package (`python3-tk`). The tools have been tried on Windows only.

## Using it

The [user manual](docs/user-manual.md) covers all of this in more detail, in order. In short:

Everything is done with the board's BOOT button: a single press, a double press, or a long press (1 s). A single press only counts once the double-press window (about 0.35 s) has passed.

| Where | Single press | Double press | Long press |
| --- | --- | --- | --- |
| Screens | Next screen: Main → Graph → Stats → Diagnostics | Open the menu | – |
| Menu | – | Next item | Select the item |
| Editing a value | Step the value (wraps round) | Step twice | Save, back to the menu |
| Reset confirm | Cancel | Cancel | Reset the session |
| Power-up prompt | – | Switch between Resume and New | Confirm now |

The menu items are battery, backlight, graph window, capacity, start charge, chemistry preset (LiFePO4 4S, Li-ion 3S, SLA, LiPo 3S), warning and critical voltage, auto-dim, power save, reset session and exit. Capacity, chemistry and the alarm voltages belong to the battery in use. With no press for 10 s the menu closes (30 s while you're editing a value), and an unsaved edit is dropped. Calibration (shunt, gains, zero) is by serial command or the desktop tool.

<p>
  <img src="docs/images/menu_choosing_battery.png" width="320" alt="Menu choosing battery 2, Bioenno 3A, with its 3000 mAh capacity shown below">
  <img src="docs/images/resume_prompt.png" width="320" alt="Power-up prompt to resume the saved session, with New highlighted">
</p>

### Batteries and chemistries

**Choosing a battery:** the first menu item picks Bat 1 to Bat 4. While you step through them, the rows below show that battery's capacity and alarms. Saving a different battery starts a new session, because the charge used so far belongs to the old one; the last session is still in the log. The choice is remembered across power cycles.

Choosing a chemistry loads its alarm voltages, which you can then adjust: in 0.1 V steps on the monitor, or to any value from 8 to 15 V with the desktop app.

| Chemistry | Warning | Critical | Per cell |
| --- | --- | --- | --- |
| LiFePO4 4S (default) | 12.4 V | 12.0 V | 3.10 / 3.00 V |
| Li-ion 3S | 10.8 V | 10.2 V | 3.60 / 3.40 V |
| LiPo 3S | 10.8 V | 10.5 V | 3.60 / 3.50 V |
| SLA 12 V | 12.0 V | 11.7 V | about 50 % / 20 % left |

The alarm judges a 10 s average, so these are voltages under a light receive load. LiPo stops higher than Li-ion because pouch packs swell if they're run lower. A full 3S pack is only 12.6 V, so check how low your radio will run before relying on the critical level. State of charge doesn't depend on the chemistry: it comes from counting charge against the capacity.

### Power-up

At power-up, if there's a saved session, you get 5 s to choose Resume or New. The default is New, or Resume if the monitor last went to sleep on a flat cell. After a low-cell sleep, charge the cell and switch the monitor off and on.

### Calibration

Calibrate with a bench supply, a load and a multimeter. The easy way is the [desktop app](#desktop-app)'s Calibration tab, which takes you through the steps; the same steps are serial commands too:

1. `zero` with no load connected.
2. `calV <meter volts>` at about 13 V.
3. `calA <meter amps>` at about 5 A.
4. `calCell <meter volts>` across the monitor cell.

> **Warning: don't connect or disconnect the meter while current is flowing.** Switch the load off before putting the meter in series or taking it out, and switch it on only once the meter is connected. With an electronic (constant-current) load, set it to 0 A or switch its input off first: when the circuit breaks, it turns fully on trying to hold its current, so remaking the connection gives a surge. Breaking a 5–8 A circuit makes a voltage spike in the leads that can damage the INA226 without killing it: two modules have read wrongly after the meter's lead was lifted under load, one with a damaged input and one whose readings drifted by about 17 % within hours. Keep the meter in the positive lead. For the same reason, avoid unplugging the radio while it's transmitting.

Each result is saved straight away. A correction that would take a gain outside 0.8–1.2 (more than about 20 %) is refused and nothing changes, because it almost always means a mistyped or misread meter reading. A good module needs a correction of well under 1 %; one of several percent or more suggests a damaged INA226, so check before trusting it. [docs/field-test.md](docs/field-test.md) has the full bring-up and acceptance checklist.

**Accuracy of the prototype after calibration:** current ±(0.5 % of reading + 20 mA), voltage ±20 mV. Measured: 0.0 mA with no load, 5.202 A against a meter's 5.20 A, and voltage matching a Fluke 177. The worst point was +16 mA at 0.14 A.

### In the field

1. At home, set up the batteries you own with the desktop app: names, capacities, chemistries.
2. Charge the monitor's cell from USB.
3. On the summit, connect battery → monitor → radio and switch the monitor on. If it offers to resume the last session, let it start New (the default).
4. If it's not the battery you used last, double press to open the menu, long press on Battery, single press to step to the right one, and long press to save.
5. Operate. Press to move between Main, Graph and Stats.
6. At home, download the session on the desktop app's Logs tab and graph it on the Graph tab.

### If the INA226 isn't found

The Main screen says the sensor is missing, and `i2c` lists nothing. The `i2c` command first reports whether each line idles high, which tells you how far to look:

```
I2C lines:
  SDA (GPIO21): high: pull-up present
  SCL (GPIO22): high: pull-up present
I2C scan:
  0x40  (INA226)
```

- **A line reads low:** the module isn't powered or that wire isn't connected. Check 3.3 V between the module's VCC and GND, and the joints.
- **Both high, nothing found:** check that the module's SDA goes to GPIO21 and SCL to GPIO22. Ignore the "SDA D23 / SCL D18" printed by the display connector: those are the display's SPI lines. Then check for 3.3 V across the chip's own supply pins (pin 6 VS, pin 7 GND) and continuity from the SDA and SCL pads to chip pins 4 and 5. If all of that passes and nothing answers at any address, the chip is dead. That's what happened to the first module here, after R100 came off with hot air.

The firmware keeps retrying in the background and finds the INA226 as soon as it answers, with no reflash or restart. `ina` shows the registers and the retry counters.

### Desktop app

`tools/monitor_gui.py` does everything over USB in one window, which is easier than the button for naming batteries and typing in exact values.

It doesn't need VS Code or PlatformIO. From a Command Prompt (or any terminal), in the folder where you cloned this repository:

```sh
cd path\to\battery-monitor
python tools\monitor_gui.py
```

- `pythonw tools\monitor_gui.py` starts it without a console window. Error messages then go nowhere, so use `python` if something isn't working.
- For a desktop shortcut, set the target to `pythonw <repo>\tools\monitor_gui.py` and "Start in" to the repository folder.
- `tools/monitor_link.py` isn't run on its own: it's the serial code that the app, `download.py` and the tests share.

Choose the port and press **Connect**. It opens the port without toggling DTR or RTS, so the monitor isn't reset and a session carries on counting. While the app is connected nothing else can use the port, so Disconnect before uploading firmware or opening a serial terminal.

- **Live:** volts, amps and watts every second, the session's charge used and time left, the alarm and the monitor's own cell.
- **Settings:** the four batteries (name up to 10 characters, capacity, chemistry and alarm voltages) and the display settings. **Write to monitor** checks the form, sends only what has changed and reads the result back. If the battery in use changes, it asks first, because that starts a new session. **Save to file** and **Load from file** keep a copy as JSON, to set up a second unit the same way or to restore after a reset.
- **Calibration:** the four steps in order, each with a box for the meter reading and the monitor's own reading alongside. It asks before applying a correction of more than 5 %, which usually means the meter is on the wrong range.
- **Logs:** the sessions on the monitor. Download the new ones, or delete the old ones from the monitor. **Graph selected** downloads a session if needed and opens it on the Graph tab.
- **Graph:** the sessions already on the PC, no monitor needed. Pick one to graph voltage (with the alarm lines and any alarm periods shaded) above current, with zoom and pan. Add a title, **Copy summary** (duration, mAh, Wh, average and peak current) for a write-up, and **Save PNG**.
- **Console:** type any serial command.

<p>
  <img src="docs/images/monitor_gui_live.png" width="400" alt="Live tab: 13.42 V, 0.47 A, 6.3 W, with the session, alarm and monitor cell">
  <img src="docs/images/monitor_gui_calibration.png" width="400" alt="Calibration tab: the monitor's readings, the stored gains and the four steps">
</p>
<p>
  <img src="docs/images/monitor_gui_settings.png" width="400" alt="Settings tab with four named batteries">
  <img src="docs/images/monitor_gui_logs.png" width="400" alt="Logs tab listing three sessions">
</p>
<p>
  <img src="docs/images/monitor_gui_graph.png" width="600" alt="Graph tab: a 45-minute SSB session, voltage above current, with the summary below">
</p>

### Serial commands

```
Readings:    watch (1 s averages on/off), ina (registers + counters)
Session:     stats, reset, save (to NVS and flash now)
Logs:        list, dump <n> (CSV; current if no n), clear (all but current)
Settings:    settings (show), defaults (restore and save),
             config (every setting as key=value), set <key>=<value>
Cell:        cell (status), calCell <meter V>, sleep (test deep sleep)
Calibrate:   zero (no load connected), calA <meter A>, calV <meter V>,
             shunt <ohm>, gain <x>, vgain <x>, cal (show)
Button:      press, double, hold (same as pressing it)
Alarm:       alarm (status), alarm warn|crit|off|auto (force for testing)
Bring-up:    pol, inv, rot, pattern, dim, i2c, reinit
Display:     shift (show), shift <x> [y] (move the picture to suit the case window)
```

Type `help` for the list on the monitor itself.

If the display sits slightly off-centre in the case window, `pattern` shows a 1-pixel white border on the panel's outermost pixels: any side you can't see is under the bezel. `shift <x> [y]` then moves the picture by that many pixels (positive is right or down, up to 12). The same amount is lost off the opposite edge, and the screens keep 2–4 pixels of margin there. The setting is saved straight away and isn't affected by `defaults`. The prototype needed `shift 3` with its first lid; the current lid (hardware/enclosure) brings that down to `shift 1`.

`config` and `set` are what the desktop app uses, and work by hand too. Keys are `active` (1–4), `bat1.name` … `bat4.name`, `batN.capacity`, `batN.chem` (`lifepo4`, `liion3s`, `sla` or `lipo3s`; this also loads its alarm preset), `batN.alarm=<warn>,<crit>`, `start`, `backlight` (25, 50, 100), `autodim` (0, 1), `powersave` (0, 1), `graph` (2, 10, 30), `shunt`, `gain`, `vgain`, `zero_ma` and `cellgain`. For example `set bat2.capacity=6000`. Each reply is `# ok …` or `# err <key>: <why>`, and a refused value changes nothing.

## Getting the logs off

Each session is a CSV with a row every 10 s:

```
t_s,V,A,W,mAh,alarm
3610,13.283,0.421,5.60,312.4,0
```

V, A and W are 10 s averages, empty if there were no readings. The alarm column is 0 for none, 1 for warning and 2 for critical.

The desktop app's Logs and Graph tabs are the easy way. The same is available from the command line, for scripts, run from the repository folder. Close the app (or press Disconnect) first: only one program can use the port at a time.

```sh
python tools/download.py COM5            # new sessions into ./logs (Linux: /dev/ttyUSB0)
python tools/download.py COM5 --clear    # then delete all but the current session
python tools/plot.py logs/session_0012.csv --title "My summit, 20 m CW"
```

The download script opens the port without toggling DTR or RTS, so it doesn't reset the board, and the session keeps counting while you download. If the monitor has been erased, its session numbers start again from 1. A download never replaces a different log with the same number: the new one is saved as `session_0012_2.csv`, and so on. `plot.py` draws voltage, with the alarm thresholds and alarm periods marked, above current, and prints a summary for a write-up.

## Tests

The measurement, statistics, alarm, settings, configuration, controls, cell and log code has no Arduino dependencies, so it's unit-tested on the PC. You need a host C++ compiler, such as MinGW-w64 on Windows.

```sh
pio test -e native
```

The PC tools are tested against a simulated monitor that speaks the firmware's serial protocol, so no hardware is needed:

```sh
python tools/test_monitor_link.py
```

### Screenshots

`env:screens` builds the real screen code against a stand-in display that uses TFT_eSPI's own fonts, and writes PNG files:

```sh
pio run -e esp32dev                                    # once, to fetch the fonts
pio run -e screens && .pio/build/screens/program docs/screens
```

## Layout

```
src/
  main.cpp          setup, loop, serial commands
  config.h          pins, defaults, timing
  sensor.*          INA226 driver, calibration, I²C recovery
  stats.*           coulomb counting, averages, SoC, time remaining
  graph_data.*      graph history for the three windows
  alarm.*           filtered voltage, thresholds, hysteresis
  cell.*, power.*   monitor cell and deep sleep
  idle.h            power save: sleep with no battery for 30 min
  settings*.*       settings, battery profiles, presets, NVS storage
  config_kv.*       key=value settings protocol for config / set
  controls.*        single-button state machine
  logfmt.*, logger.*  CSV format and LittleFS logging
  ui/               screens, widgets, backlight
test/               host unit tests
tools/
  monitor_gui.py    desktop app: live readings, settings, calibration, logs
  download.py       copy session logs off the monitor (command line)
  plot.py           graph a session for a write-up (command line)
  monitor_link.py   serial code shared by the tools
  test_monitor_link.py  tests the tools against a simulated monitor
  screenshots/      renders the screens to PNG on the PC
  firmware_images.py  makes the flasher's two firmware files after a build
flasher/            the web flasher page, published on GitHub Pages
.github/workflows/  build check, release files and the flasher page
docs/               user manual, build guide and wiring diagrams, bill of materials,
                    field-test checklist, README images
hardware/enclosure/ 3D-printed case: STLs and the script that generates them
```

## How this was made

Paul (MW0PDV) designed, built and tested the hardware. The design, the brief and the documents were worked through with Claude, Anthropic's AI assistant, in the Claude app. The firmware, the desktop app and the case generator were written by Claude Code, working from the brief in [CLAUDE.md](CLAUDE.md) and from bench results fed back during commissioning. That brief is kept in the repository as the design record: it's where the reasons behind the choices are written down. Commits written with Claude are marked with a co-author line.

## Licence

Copyright (C) 2026 Paul Devlin, MW0PDV.

GNU General Public License v3.0: see [LICENSE](LICENSE). Use it, change it, build your own: but if you share a modified version, or a device running one, you must share its source under the same licence so improvements stay open to everyone.
