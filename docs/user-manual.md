# Inline battery monitor: user manual

How to use the monitor once it's built: connecting it, reading the screens, the button and menu, batteries and alarms, the desktop app, logs and firmware updates. For building one, see the [build guide](build-guide.md); for the reasons behind the design, see [CLAUDE.md](../CLAUDE.md).

> Notes marked **To come** are waiting on testing and will be filled in after the field test.

## Contents

1. [Specification](#1-specification)
2. [Safety](#2-safety)
3. [Connecting it](#3-connecting-it)
4. [Switching on](#4-switching-on)
5. [The screens](#5-the-screens)
6. [The button and the menu](#6-the-button-and-the-menu)
7. [Batteries, state of charge and time left](#7-batteries-state-of-charge-and-time-left)
8. [The low-voltage alarm](#8-the-low-voltage-alarm)
9. [The monitor's own cell](#9-the-monitors-own-cell)
10. [The desktop app](#10-the-desktop-app)
11. [Calibration](#11-calibration)
12. [Logs](#12-logs)
13. [Firmware updates](#13-firmware-updates)
14. [On the air](#14-on-the-air)
15. [Troubleshooting](#15-troubleshooting)
16. [Serial commands](#16-serial-commands)

## 1. Specification

| | |
| --- | --- |
| Use | Between a 12 V battery and an HF or 2 m radio: about 25–30 W output on most portable radios |
| Ratings | 10 A peak, 8 A continuous (heat-tested on the shunt board PCB: about 47 °C after 30 min at 8 A, from 20 °C), 16 V maximum. Continuous means full current for minutes at a time, as on long FM or data overs. These are current ratings: check your radio's current at the power you use, as a 100 W radio turned down can draw more for the same output |
| Readings | Volts (2 decimals), amps (2 decimals below 10 A), watts (1 decimal), 4 times a second |
| Accuracy after calibration | Current ±(0.5 % of reading + 20 mA), voltage ±20 mV |
| Sensor | INA226 across a 5 mΩ shunt in the positive lead, about 28 readings a second |
| Display | 1.9" colour IPS, 320 × 170 |
| Control | One button |
| Session data | mAh, Wh, peak current, min and max voltage, average current, session time |
| Batteries | Four named profiles; presets for LiFePO4 4S, Li-ion 3S, LiPo 3S and SLA |
| Alarm | On screen only: amber warning and red critical for a low battery; amber banner for high current |
| Logging | One CSV file per session, a row every 10 s, downloaded over USB |
| Power | Its own 3.7 V LiPo cell, charged over USB-C. Run time: about 26 hours from a full charge at 50 % backlight (2000 mAh cell, room temperature) |
| Radios | Wi-Fi and Bluetooth are never switched on |
| Connectors | Anderson Powerpoles, battery in and radio out |
| Case | 3D-printed PETG, about 114 × 41 × 26.5 mm |

## 2. Safety

- **Fuse the battery lead.** The monitor has no fuse of its own. Use an inline fuse rated for your radio, which must be no greater than 10 A, on the battery side of the monitor, close to the battery, so it protects the monitor as well as the radio.
- **Keep within 10 A peak and 16 V.** At 10 A the shunt warms up (about 0.5 W); short transmit bursts keep it much cooler.
- **Powerpole polarity:** there's no reverse-polarity protection, so the Powerpoles must be assembled to the usual convention (red +).
- **Ground loops:** if the radio is also connected to earthed equipment, such as a mains power supply or a PC over a CAT lead, don't have the monitor's USB plugged into a PC at the same time. It makes a ground loop through the monitor's thin internal ground wire.
- **The LiPo cell:** charge it from USB only, don't leave the monitor charging in a hot car, and stop using it if the case starts to bulge.

## 3. Connecting it

1. Plug the **battery** into the Powerpole marked as the input, and the **radio** into the output.
2. Switch the **monitor** on with its toggle switch.

The switch powers the monitor only. The radio's supply runs straight through the monitor whether it's on or off, and the firmware can never interrupt it, so the radio keeps working even if the monitor is switched off, has gone to sleep or has crashed.

The order doesn't matter: you can connect the battery and radio before or after switching the monitor on.

## 4. Switching on

If a session was saved, the monitor shows a **Resume / New session** prompt for 5 seconds:

<img src="images/resume_prompt.png" width="320" alt="Power-up prompt with Resume and New, New highlighted">

| To | Do |
| --- | --- |
| Take the highlighted choice | Wait 5 seconds |
| Switch between Resume and New | Double press |
| Confirm straight away | Long press |

- **New** is highlighted normally: start a fresh session for a new activation.
- **Resume** is highlighted after the monitor went to sleep on a flat cell, so the session carries on once the cell is charged.
- A single press does nothing here, so a press just to see whether the screen comes on can't wipe a saved session.

Readings taken while the prompt is up count towards whichever session you choose.

## 5. The screens

A single press moves to the next screen: **Main → Graph → Stats → Diagnostics → Main**.

### Main

<img src="images/main_transmit.png" width="320" alt="Main screen while transmitting">

- **Top row:** session time (`UP hh:mm:ss`), the sensor's state, and the monitor cell's voltage and battery icon.
- **Large figures:** voltage on the left, current on the right.
- **Power** in watts, in yellow.
- **Time left** at the current rate (see [section 7](#7-batteries-state-of-charge-and-time-left)).
- **State of charge:** the bar and percentage.
- **Bottom row:** mAh and Wh used this session, and the battery in use with its capacity.

### Graph

<img src="images/graph_ssb_10min.png" width="320" alt="Graph screen with 10 minutes of voltage and current">

Voltage on top and current below, scrolling, with the highest and lowest values labelled. The alarm voltages show as dashed lines when they're within the range on screen. The window is 2, 10 or 30 minutes, set in the menu.

### Stats

<img src="images/stats.png" width="320" alt="Stats screen">

mAh and Wh used, average and peak current, lowest and highest voltage, and session time. The peak comes from readings about 35 ms long, so it shows transmit peaks but not sub-millisecond spikes.

### Diagnostics

For bring-up and checking: the sensor's state and reading rate, I²C error and retry counters, the raw readings, the filtered voltage the alarm uses, the monitor cell, and the backlight and display settings. You won't need it in normal use.

## 6. The button and the menu

Everything is done with one button, pressed through the flexible tab in the lid. On the T-Display-S3 version it's the IO14 key; BOOT does nothing. There are three kinds of press:

- **Single press:** a short press. It only counts once the double-press window (about a third of a second) has passed, so the screen responds a moment after you let go.
- **Double press:** two quick presses.
- **Long press:** hold for 1 second.

| Where | Single press | Double press | Long press |
| --- | --- | --- | --- |
| Screens | Next screen | Open the menu | – |
| Menu | – | Next item | Select the item |
| Editing a value | Step the value (wraps round) | Step twice | Save, back to the menu |
| Reset confirm | Cancel | Cancel | Reset the session |
| Power-up prompt | – | Switch Resume / New | Confirm now |

### Menu items

| Item | Steps | Notes |
| --- | --- | --- |
| Battery | Bat 1 → Bat 4 | The rows below preview that battery's settings. Saving a different battery starts a new session |
| Backlight | 25, 50, 100 % | |
| Graph window | 2, 10, 30 min | |
| Capacity | 1000 to 10000 mAh | Of the battery in use. Other values from the desktop app |
| Start charge | 10 % steps | How full the battery was at the start. Other values from the desktop app |
| Chemistry | LiFePO4 4S, Li-ion 3S, SLA, LiPo 3S | Loads that chemistry's alarm voltages |
| Warning V, Critical V | 0.1 V steps | Of the battery in use |
| Auto-dim | On, off | Dims the backlight after 60 s without a press |
| Power save | On, off | On (the default): sleeps after 30 minutes with no battery connected. See [The monitor's own cell](#9-the-monitors-own-cell) |
| Reset session | | Needs a second long press to confirm |
| Exit | | |

<img src="images/menu_choosing_battery.png" width="320" alt="Menu choosing battery 2, with its capacity shown below">

**Example, choosing another battery:** double press to open the menu, long press on **Battery**, single press until the right one shows, then long press to save.

With no press for 10 seconds the menu closes and Main returns; while you're editing a value you get 30 seconds. An edit that wasn't saved with a long press is dropped.

## 7. Batteries, state of charge and time left

### Battery profiles

The monitor holds four batteries, Bat 1 to Bat 4, each with its own name (up to 10 characters), capacity, chemistry and alarm voltages. Set them up once with the [desktop app](#10-the-desktop-app), then pick the one in use from the menu in the field. The choice is remembered when you switch off.

Changing battery starts a new session, because the charge used so far belongs to the old battery. The old session stays in the log.

### Chemistries

Choosing a chemistry loads these alarm voltages, which you can then adjust:

| Chemistry | Warning | Critical | Per cell |
| --- | --- | --- | --- |
| LiFePO4 4S (default) | 12.4 V | 12.0 V | 3.10 / 3.00 V |
| Li-ion 3S | 10.8 V | 10.2 V | 3.60 / 3.40 V |
| LiPo 3S | 10.8 V | 10.5 V | 3.60 / 3.50 V |
| SLA 12 V | 12.0 V | 11.7 V | about 50 % / 20 % left |

A full 3S pack is only 12.6 V, so check how low your radio will run before relying on the critical level.

### State of charge

The percentage comes from counting the charge used against the battery's capacity, not from its voltage. That works with LiFePO4, whose voltage hardly changes over most of its charge.

State of charge = (capacity × start charge − mAh used) ÷ capacity

Two things make it accurate:
- **Capacity:** set it to the battery's real capacity. An older battery may have less than its label says.
- **Start charge:** set it to how full the battery was when you started. If you begin with a part-used battery, lower it from 100 %.

### Time left

Time left is the charge remaining divided by your recent average current. The average mostly reflects the last 10 minutes, so a short pile-up only nudges it, while a lasting change, such as a new band, mode or power level, shows within a few contacts. Expect it to drop a little during a busy spell and creep back afterwards.

It shows `--:--` when the average current is below 50 mA (nothing much is drawing current) or the estimate is over 99 hours.

## 8. The low-voltage alarm

The alarm is on screen only; there's no buzzer.

<img src="images/alarm_warning_main.png" width="320" alt="Main screen with the amber warning banner"> <img src="images/alarm_critical_main.png" width="320" alt="Main screen at critical: red BATTERY CRITICAL banner, red border and red voltage figure">

*Warning (left) and critical (right). At critical the red border and voltage figure flash.*

- **Warning:** an amber banner on every screen.
- **Critical:** the screen border and the voltage figure flash red, and the backlight goes to full brightness. Auto-dim stays off until the alarm clears.

**How it decides:**
- It judges the voltage averaged over 10 seconds, not the instant reading, so the voltage dipping while you transmit doesn't set it off.
- A level is raised only after that average has been below the threshold for 5 seconds.
- It clears only when the voltage rises 0.1 V above the threshold, so it doesn't flicker on and off at the edge.

**No battery:** with no battery connected (under 5 V), there's no alarm. Instead a grey "NO BATTERY" banner shows on every screen, with the minutes left before the monitor goes to sleep to save its cell (see [section 9](#9-the-monitors-own-cell)). Main shows dashes for V, A and W, and the screen dims; a press brightens it for 60 seconds. When you connect a battery, the banner goes, the screen returns to its normal brightness and the alarm starts judging the new battery afresh.

<img src="images/main_no_battery.png" width="320" alt="Main screen with the grey NO BATTERY banner and dashes for V, A and W">

**High current:** an amber "HIGH CURRENT" banner shows on every screen when the current goes over the monitor's own rating:

- **Over 10 A** for two readings in a row (about 70 ms). The banner shows the largest current seen. A single spike, such as the inrush when you plug a radio in, doesn't count.
- **Over 8 A for 30 seconds** (every 1-second average over 8 A). A long FM over at high power can do this; SSB peaks don't, because the average current is much lower.

It stays for 10 seconds after the current is back within the limit, so a short peak doesn't go unseen. It's a warning, not a cut-out: the monitor never interrupts the radio's power. Turn the power down, or use a radio that draws less. If the battery is critical at the same time, the red critical banner shows instead.

<img src="images/high_current_main.png" width="320" alt="Main screen with the amber HIGH CURRENT 10.8 A banner">

**FM and long overs:** FM draws full current for the whole over, unlike SSB. Long overs pull the 10 s average down and can raise a warning a little early. That's a sign the battery is getting low under load, but check the receive voltage before stopping.

## 9. The monitor's own cell

The monitor runs from its own small LiPo cell, separate from the radio battery, so it uses none of your radio's power.

**Charging:** plug a USB-C lead into the monitor, **with the monitor switched on**; the cell only charges with the switch on. The board's charge light shows:
- **On:** charging.
- **Off:** full.
- **Blinking:** no cell connected.

Charging with no radio battery connected, the monitor goes to sleep after 30 minutes (see No-battery sleep below). That's normal: the charger works on its own, so the cell carries on charging while the monitor sleeps, and the charge light still shows its progress. To keep the screen on while charging, leave the desktop app connected, or turn **Power save** off in the menu. Afterwards, unplug USB, then switch off and on to wake it.

**The cell icon** at the top right of every screen shows its charge:
- **Charging (an outline with a green lightning bolt):** running from USB. The cell's voltage isn't shown, as it can't be read while USB is in.
- **Normal:** the cell's voltage is shown alongside the icon.
- **Low (amber):** below 3.5 V. Charge it soon.
- **Flat (red):** about to sleep.

**Low-cell sleep:** at 3.3 V the monitor saves the session and goes to sleep, so nothing is lost. It doesn't wake on its own:
1. Charge the cell.
2. Switch the monitor off and on.
3. At the prompt, Resume is already highlighted, so the session carries on.

**No-battery sleep:** if the monitor is switched on with no battery connected for 30 minutes, for example by accident in a rucksack, it counts down on the "NO BATTERY" banner, then shows "No battery 30 min", saves the session and goes to sleep, so its cell isn't run flat. Connecting a battery, or pressing the button, starts the 30 minutes again, and so does the desktop app while it's connected. To wake it, switch it off and on; the prompt defaults to New. If USB is plugged in, the board runs from USB and the switch won't restart it: unplug USB first.

To stop it sleeping, for a long session on the bench or on charge, turn **Power save** off in the menu (or untick it in the desktop app's Settings tab). The banner then shows just "NO BATTERY", with no countdown. Remember to turn it back on before packing the monitor away.

**Run time:** about 26 hours from a full charge at 50 % backlight with auto-dim off, measured at room temperature with a 2000 mAh cell; an 1800 mAh cell gives about 23 hours. That's enough for a busy weekend of activations, with plenty to spare. A LiPo gives less in the cold, so on a winter summit expect less; keeping the monitor in a pocket until it's needed helps. The cell icon turns yellow at 3.5 V; on the test that was at least 45 minutes before the sleep, so charge it soon after you see it.

## 10. The desktop app

`tools/monitor_gui.py` is the desktop app for setup, calibration and logs. It has been tested on Windows. It's easier than the button for naming batteries and typing in exact values.

**Install once:**
1. Install [Python 3](https://www.python.org/downloads/), ticking "Add Python to PATH".
2. In a Command Prompt, run `pip install pyserial matplotlib`.
3. Get the project files (see [Getting the code](../README.md#getting-the-code) in the README).
4. Windows may need the board's CH340 USB driver, free from [WCH](https://www.wch-ic.com/downloads/CH341SER_EXE.html), if the monitor doesn't appear as a COM port.

**Start it:** in a Command Prompt, in the project folder, run `python tools\monitor_gui.py`. Choose the monitor's port and press **Connect**. Connecting doesn't restart the monitor, so a session in progress keeps counting.

| Tab | What it does |
| --- | --- |
| Live | Volts, amps and watts every second, charge used, time left, the alarm and the monitor cell |
| Settings | The four batteries and the display settings. **Write to monitor** sends only what changed. **Save to file** keeps a copy, to restore later or set up a second unit |
| Calibration | The four calibration steps, with the monitor's reading shown alongside yours |
| Logs | The sessions on the monitor: download new ones, delete old ones. If the monitor has been erased, its numbers start again from 1; a new log whose number is already used on the PC is saved with `_2` added, so the old one is kept |
| Graph | Sessions on the PC, graphed with the alarm lines. **Copy summary** for a write-up, **Save PNG** for a picture. Works without the monitor connected |
| Console | Type any [serial command](#16-serial-commands) |

<img src="images/monitor_gui_settings.png" width="400" alt="Settings tab with four named batteries">

Only one program can use the monitor's port at a time. Press **Disconnect** before updating the firmware or opening another serial program.

## 11. Calibration

Calibrate once after building, and again if you change the shunt or the wiring. You need a bench power supply of about 13 V, a load that draws about 5 A, and a multimeter.

On the desktop app's **Calibration** tab, in this order:

1. **Zero:** with no load connected. The result should be a few mA at most.
2. **Voltage:** at about 13 V, type in the meter's reading across the radio Powerpole.
3. **Current:** at about 5 A, type in the meter's reading with the meter in series.
4. **Monitor cell:** type in the meter's reading across the cell.

> **Warning: don't connect or disconnect the meter while current is flowing.** Switch the load off before putting the meter in series or taking it out, and switch it on only once the meter is connected. With an electronic (constant-current) load, set it to 0 A or switch its input off first: when the circuit breaks, it turns fully on trying to hold its current, so remaking the connection gives a surge. Breaking a 5–8 A circuit makes a voltage spike in the leads that can damage the INA226 without killing it: two modules have read wrongly after the meter's lead was lifted under load, one with a damaged input and one whose readings drifted by about 17 % within hours. Keep the meter in the positive lead. For the same reason, avoid unplugging the radio while it's transmitting.

Each step is saved on the monitor straight away. The app asks before applying a correction of more than 5 %, which usually means the meter is on the wrong range. A good module needs a correction of well under 1 %; one of several percent or more suggests a damaged INA226, so check before trusting it.

<img src="images/monitor_gui_calibration.png" width="400" alt="Calibration tab with the four steps">

After calibration the prototype read 0.0 mA with no load and 5.202 A against a meter's 5.20 A. A zero of tens of mA usually points to a wiring fault (see [Troubleshooting](#15-troubleshooting)).

## 12. Logs

Each session is saved on the monitor as a CSV file, with a row every 10 seconds: time, volts, amps, watts, mAh and alarm level (0 none, 1 warning, 2 critical). Volts, amps and watts are 10-second averages. Totals are saved every 60 seconds, so a sudden power cut loses at most the last minute.

**To get them off:** connect the monitor to the PC and use the desktop app's **Logs** tab to download them, then the **Graph** tab to graph them. Old sessions can be deleted from the monitor on the Logs tab; when the monitor's storage is 80 % full, it deletes the oldest itself.

<img src="images/monitor_gui_graph.png" width="500" alt="Graph tab: a 45-minute SSB session">

## 13. Firmware updates

The easiest way is the [web flasher](https://pdevlin13.github.io/Battery-Monitor/), in Chrome or Edge on a computer:

1. Close the desktop app, so the USB port is free.
2. Save a copy of your settings first (Settings tab, **Save to file**) and note the calibration (type `cal` on the Console tab). An update keeps them, but a copy costs nothing.
3. Plug the monitor in, open the flasher and click **Update firmware**. When it asks **Erase device?**, leave it unticked, or the settings, calibration and logs are cleared.

**First install** is only for a new board or to start again: it clears the settings and calibration, so you'd need to calibrate again.

If the flasher won't connect, hold the BOOT button while you click Connect and let go once flashing starts.

The web flasher is for the HW-656 only. To update a **T-Display-S3**, use `esptool` with the release's `-s3-update.bin` file, as the [README](../README.md#lilygo-t-display-s3-beta) shows. It keeps the settings and calibration in the same way.

## 14. On the air

- **Interference:** Wi-Fi and Bluetooth are never switched on, and the case is screened. A 5 W 2 m handheld transmitting right on top of the case didn't move the readings. Full RF tests on HF and 2 m: **To come**.
- **If you hear a birdie** that follows the monitor being switched on, note the frequency. The display's clock can be moved in the firmware to shift it.
- **Ferrites:** keep the clip-on ferrites on both leads where they leave the case. On 80–40 m, a mix 31 ferrite works better than mix 43 if RF gets into the monitor.
- **USB:** unplug it from the PC while transmitting (see [Safety](#2-safety)).

## 15. Troubleshooting

| Problem | What to check |
| --- | --- |
| Screen blank | The monitor's switch is on; the cell isn't flat (charge it from USB with the switch on). If it was left on with no battery, it sleeps after 30 minutes: switch off and on (unplug USB first if it's plugged in) |
| Screen blank after the BOOT tab was held at switch-on | It started in download mode. Switch off and on without pressing it |
| Monitor restarts on its own | The EN (reset) button is being pressed: check nothing presses on it. Otherwise, check the cell's charge |
| Main says the sensor is missing | The INA226 isn't answering. Run `i2c` on the Console tab; the [README](../README.md#if-the-ina226-isnt-found) has the steps. The monitor keeps retrying and recovers on its own when it answers |
| Current reads tens of mA with nothing connected | Run Zero again with no load. If it's still high, VBS may be wired through the filter resistor rather than straight from the shunt pad (see the build guide) |
| State of charge looks wrong | The capacity and start charge for the battery in use (Settings tab) |
| Time left drifts during a pile-up | Normal: it follows your current averaged over about 10 minutes (see [section 7](#time-left)) |
| Alarm came on during a long FM over | See [section 8](#8-the-low-voltage-alarm): check the voltage on receive |
| Desktop app can't find the monitor | The USB lead carries data, the CH340 driver is installed, and no other program has the port open |
| Picture slightly off-centre in the window | `pattern` on the Console tab shows the screen's edges; `shift <x> [y]` moves the picture a few pixels |

## 16. Serial commands

The desktop app covers everything most people need. For anything else, type commands on its Console tab, or in any serial terminal at 115200 baud; `help` lists them all. The full list is in the [README](../README.md#serial-commands). Some useful ones:

| Command | Does |
| --- | --- |
| `stats` | Session totals |
| `cal` | Shows the calibration |
| `cell` | The monitor cell's state |
| `alarm` | The alarm's state |
| `config` | Every setting, as key=value |
| `set bat2.capacity=6000` | Changes one setting |
| `list`, `dump <n>` | The logs on the monitor, and one as CSV |
| `save` | Saves the session now |
| `pattern`, `shift <x> [y]` | Display edges, and moving the picture |
