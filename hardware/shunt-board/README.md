# Shunt board PCB

A small PCB that replaces the hand-cut copper-clad shunt board. It carries the two 10 mΩ shunt resistors, the two 10 Ω sense-filter resistors, an optional 100 nF filter capacitor, the four heavy wire pads and the small VBS and ground pads. It stacks on top of the blue INA226 module, joined through the module's two unused outer holes, and has two fixing holes in its wings for fixing the assembly to the case.

![Shunt board, top and underside](preview.png)

> **Built and tested.** The first batch (v2.1) arrived in December 2026. One has been built into a monitor and passed calibration, accuracy and the 8 A heat check (28 Dec 2026; see the [field test](../../docs/field-test.md#results)). v2.1: module hole positions measured with calipers (14 Dec 2026). v2.2: a larger LINING pad, sized for the lining bond's fault current (16 Dec 2026). The first batch was ordered as v2.1; see "LINING on v2.1 boards" below. v2.3: battery and radio sides swapped to match the module with its chip side up (28 Dec 2026). **On v2.1 and v2.2 boards the BAT and RAD labels are on the wrong sides:** see "Wiring v2.1 and v2.2 boards" below.

| File | What it is |
| --- | --- |
| `shunt-board-gerbers.zip` | Gerbers and drill files: upload this to the PCB maker |
| `shunt-board-1to1.pdf` | Copper and silkscreen at 1:1. Print it at 100 % and lay the INA226 module on it |
| `shunt-board.kicad_pcb` | The KiCad 7 board, if you want to edit it by hand |
| `copper-clad-template.pdf` | For a hand-cut copper-clad board instead: the same outline and fixing holes at 1:1 on A4, to stick on the board and cut and drill through (drawn by `docs/diagrams/make_diagrams.py`) |
| `make_shunt_board.py` | Generates all of the above |
| `drc.txt` | KiCad's design-rule check. No errors; the warnings are silkscreen clipped by pads and the board edge |

## Layout

The board is 32 × 24 mm. It sits across the case in the bay opposite the USB end, beyond the ESP32 board. The far corners are chamfered to clear the lid-screw bosses.

Seen from above with the USB end towards you:

- **Module orientation:** the INA226 module sits underneath with its chip side up, facing this board. Seen from above that way, its IN+ hole is on the left and IN− on the right. (The seller's photo shows the other side, where the labels are mirrored.)
- **Negative:** a solid strip along the edge nearest the ESP32, with BAT− at the left-hand end and RAD− at the right. The negative is never broken, and the strip is the single ground point in the wiring brief.
- **Positive:** BAT+ on the left-hand wing and RAD+ on the right, each on a pour that runs to the shunt.
- **Leads:** the battery and radio leads come in through the cable clamps in the side walls. The − and + wire pads on each wing line up with the clamp, the − nearer the edge. They take 2.5 mm² wire through a 2.3 mm plated hole, or lapped onto the pad. Each − and + pair has 2.8 mm of bare board between them, so solder on the thick wire can't bridge them.
- **10 A paths:** the − strip and both + pours are copper on both layers, stitched with vias. The strip is 4.4 mm wide and the + pours 8.6 mm, on each layer. With 2 oz copper that's ample for 10 A.
- **Low-current connections:** everything else (sense, VBS, the ground wires) is thin track or a small pad.
- **Shunt:** RS1 and RS2 (WSL2512R0100FEA) sit side by side across the gap between the two + pours. The pours reach only the outer end of each shunt pad, so the 10 A goes in and out there. There's no copper under the shunt bodies on the top layer.
- **Kelvin sense:** R1 and R2 take the sense from the inner ends of the upper shunt's pads, away from where the load current enters. They're laid flat side by side so they stay at the same temperature, on 7.62 mm (0.3") lead spacing. Their top leads go to the IN− and IN+ link holes, which sit directly above the module's IN− and IN+ holes.
- **C1 (optional, usually left empty):** a pair of surface-mount pads for an 0805 capacitor, between the IN− and IN+ link holes at the far edge, with no holes of their own. The 100 nF filter capacitor normally goes on the INA226 module across IN+ and IN−, as in the build guide, and then C1 stays empty. The pads are there for anyone who'd rather fit it on this board. It's then on the module side of the 10 Ω resistors, just as it is on the module. Fit it in one place, not both. The module is the better place: the INA226 datasheet wants the capacitor as close to the input pins as possible. At C1, the two IN link wires (about 8 mm each, through the spacers) sit between the capacitor and the chip, and form a small loop that can pick up RF after the filter. That doesn't matter at HF, but it starts to on 2 m and more so on 70 cm. With the capacitor on the module, the link wires come before the filter, so whatever they pick up is filtered too.
- **VBS:** a small pad on the radio-side + pour, for VBS's own wire.
- **ESP pad:** a small pad on the − strip for the thin ground wire to the INA226's GND and on to the ESP32. It carries only signal current. It's the one nearer RAD−, so VBS is measured against the radio's own negative.
- **LINING pad:** a 1.6 mm plated hole with a 3.0 mm pad, on the − strip next to BAT−, so it's on the main ground point itself (the battery − / radio − join). It takes the lining's bond cable: at least 0.5 mm² to ISO 6722, Class B (100 °C) or higher, up to 1 mm². In normal use the bond carries almost nothing. But if a + pad or lead ever presses through onto the lining, this is the short-circuit path, and it has to carry enough current to blow the main fuse at once (about 10 A or more, briefly). That's why it's a heavy pad on the strip, not a signal pad, and why it never goes to the INA226's or the ESP32's GND.
- **Ground fill:** the rest of both layers is ground, for screening. It carries no load current.

Taking the sense from the upper shunt's pads rather than exactly between the two shunts leaves a small, fixed gain error of well under 1 %. `calA` removes it.

## Check the module first

The module's hole positions were measured with calipers on the prototype's module. They agree with the seller's 20.5 × 19.4 mm drawing. If your module comes from a different seller, measure it and correct these settings at the top of `make_shunt_board.py` if they differ:

| Setting | Measured | What it is |
| --- | --- | --- |
| `HOLE_ROW` | 2.65 mm | Hole centres in from the module's hole edge (1.0 mm edge plus the 1.65 mm radius) |
| `OUTER_PITCH` | 15.16 mm | Outer (unused) holes, centre to centre (18.46 mm across the outside edges, less one 3.3 mm hole) |
| `INNER_PITCH` | 4.85 mm | IN− and IN+ holes, centre to centre |

The board's mounting holes are 3.4 mm, which gives M3 screws a little play.

Print `shunt-board-1to1.pdf` at 100 % (check the board measures 32 mm across on paper) and lay the module on its outline: the four holes should sit on the two mounting holes and the IN− and IN+ link pads.

Also check the stack against the switch. The module hangs under the board towards the switch end wall, so measure how far the switch body and its lugs reach into the case. The board's far edge sits about 1.8 mm short of the end wall.

## Wiring v2.1 and v2.2 boards

On v2.1 and v2.2 the BAT and RAD labels are on the wrong sides. They were laid out from the seller's photo of the module, which shows the side without the chip. With the module chip side up, as it's meant to be built, its IN+ hole is under the link marked for the radio side. Wired as labelled, the current reads negative. Nothing else changes, because the board is symmetrical apart from the small pads. So on those boards:

- **Battery leads** go to the pads labelled **RAD+ and RAD−** (the left-hand wing, seen from above with the USB end towards you).
- **Radio leads** go to the pads labelled **BAT+ and BAT−** (the right-hand wing).
- **VBS:** you can leave the VBS wire on the pad labelled VBS. On these boards that pad is on the battery side of the shunt, so the voltage reads the battery rather than what the radio sees: up to about 40 mV high at 8 A, and nothing at light load. If that bothers you, solder the VBS wire to the radio-side pour instead. The lower (shunt-end) lead of R2, the right-hand 10 Ω resistor, is the easiest place, and it's still on the shunt side of the filter resistor, as the brief asks.
- **ESP and LINING** can stay where they are. Both are on the − strip, and the strip's few millivolts don't matter.

If the current reads negative on a board already wired as labelled, swap the battery and radio leads over. VBS can stay where it is, as above.

## LINING on v2.1 boards

The first batch was made from v2.1, where LINING is a 1.0 mm hole with a 1.9 mm pad. It's already on the main − strip, so it's in the right place electrically, just small. For the bond cable on those boards, use one of these:

- **0.5 mm² cable through the hole:** the conductor is about 1 mm across, so twist the strands tight and tin them first. Fill the hole with solder.
- **Lapped onto the pad:** tin the end of the cable and solder it flat onto the top of the pad, with plenty of solder.
- **Joined to BAT−:** solder the bond cable onto the BAT− pad alongside the battery's negative lead.

Any of the three carries the fault current to the − strip, which is rated for 10 A.

## Ordering

These settings suit JLCPCB and similar makers:

- 2 layers, FR-4, 1.6 mm
- **2 oz outer copper:** halves the copper's resistance and spreads the shunt's heat better. 1 oz works, but runs warmer.
- Any colour, HASL lead-free or ENIG
- Order number: choose "remove" if it's offered, or leave it to them; there's no space marked for it

## Parts

| Ref | Part |
| --- | --- |
| RS1, RS2 | Vishay WSL2512R0100FEA, 10 mΩ 1 % 1 W 2512 |
| R1, R2 | 10 Ω 0.25 W through-hole metal film (6.3 mm body), matched pair, laid flat on 7.62 mm (0.3") lead spacing |
| C1 | Not needed if the 100 nF is on the module (usual). Otherwise a 100 nF 0805 ceramic, X7R or C0G, 25 V or more |
| H1, H2 | M3 × 12 mm nylon screws and nuts, M3 × 5 mm nylon spacers (or longer spacers to clear whatever is on top of the module, with screws to suit) |
| H3, H4 | M2 × 6 mm self-tapping screws into posts in the base, or cable ties |
| Links | 2 short pieces of stiff tinned copper wire (about 0.7 mm), for IN− and IN+ |

## Assembly

1. **Prepare the module** as in the build guide (section 3): test it, remove R100, check IN+ and IN− aren't shorted, and cut any VBS-to-IN− link.
2. **Wire the module's low side** while you can still reach it: VCC, SDA and SCL to the ESP32, and a wire for VBS and one for GND, long enough to reach the VBS and ESP pads on the shunt board.
3. **Solder the links:** a piece of stiff wire upright in each of the module's IN− and IN+ holes, long enough to pass through the spacers and the shunt board.
4. **Solder the shunt board's parts:** RS1 and RS2 first (a 60–80 W iron, or preheat the board: the 2 oz copper on both layers soaks up heat), then R1 and R2. Leave C1 empty if the 100 nF is on the module. Use a pair of 10 Ω resistors that read the same on a meter.
5. **Stack the boards:** M3 nylon screws through the shunt board, the spacers and the module, with the links coming up through the IN− and IN+ holes. Solder the links on top and trim them.
6. **VBS and ground wires:** VBS to the VBS pad, and the module's GND wire to the ESP pad. Solder the lining's bond cable (at least 0.5 mm², ISO 6722 Class B or higher, no fuse in it) into the LINING pad, with the solder filling the hole.
7. **Heavy wires last,** through the cable clamps: BAT− and BAT+ on the left, RAD− and RAD+ on the right (v2.3 labels; for v2.1 and v2.2 boards see below), with the − nearer the ESP32 end. Use a 60–80 W iron. Check with a meter that BAT+ isn't shorted to BAT− (expect hundreds of kΩ or more).
8. **Calibrate:** run `zero`, then `calA` and `calV`, as in the build guide (section 9).

## Heat

At 10 A the shunt dissipates about 0.5 W, 0.25 W in each resistor. The heat flows through each resistor's terminations into the + pours, which are copper on both layers. Measured at 8 A for 30 minutes (28 Dec 2026), the board's hottest point settled at about 47 °C, a 27 °C rise from 20 °C, against a 28 °C rise on the hand-cut board. Short SSB and CW bursts barely warm it at all.

The module underneath is 5 mm away and gets a little of that heat. The INA226 itself doesn't mind. Keep the board clear of the case walls. The monitor is rated 8 A continuous, heat-tested on this board (see the [field test](../../docs/field-test.md#results)); if you run near that continuously, check the temperature on your own build first.

## Fixing it in the case

Two 2.4 mm holes in the wings, H3 and H4, take M2 self-tapping screws into two posts rising from the base beside the module (`SHB_*` in `hardware/enclosure/case.py`). The posts put the board's top 14.5 mm above the case floor, level with the bottom of the lead notches, and the module's underside 6.3 mm up. That height is a first choice, to be confirmed at the first test fit. Cable ties through the holes also work.

A tab on the far edge doesn't fit any more. The board grew to 24 mm long to fit the − strip along its near edge, and the space beyond it now holds the power switch.

## Regenerating

All dimensions are named settings at the top of `make_shunt_board.py`. It needs KiCad 7's Python module (`pcbnew`) and `kicad-cli`:

```sh
/usr/bin/python3 make_shunt_board.py
```

It writes the board, runs KiCad's design-rule check into `drc.txt`, and exports the Gerbers, the zip and the 1:1 PDF.
