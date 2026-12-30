# Build guide

How the prototype was built, in the order it goes together. This is a guide for experienced builders: it assumes you can do SMD rework, wire a 10 A path safely, flash an ESP32 with PlatformIO and calibrate against a meter. The reasons behind each choice are in [CLAUDE.md](../CLAUDE.md), the design brief. Parts and prices are in the [bill of materials](bom.md).

**Desktop app:** setup and calibration are done from a PC with `tools/monitor_gui.py`, one window with live readings, battery settings, step-by-step calibration, log download and graphs, plus a serial console. You'll need it at the end of the build (section 9), and its Console tab is handy for the checks along the way. [Desktop app](../README.md#desktop-app) in the README says how to run it; it needs Python 3 with `pyserial` and `matplotlib`.

> **Draft.** Photos of each stage are still to add.

> **Check the open issues before you start.** Known problems, fixes in progress and anything still being tested are listed on the [issues page](https://github.com/pdevlin13/Battery-Monitor/issues). Read them before ordering parts or printing the case, as some may change what you need or how it goes together, and check again before each stage.

## Safety first

- **Fuse the battery lead.** The monitor has no fuse of its own. Fit an inline fuse rated for the radio, which **must be no greater than 10 A**, on the battery side of the monitor, close to the battery. That way it protects the radio's supply and the monitor's 10 A path. A fuse doesn't blow at its rating: a 10 A fuse carries 10 A indefinitely, takes minutes to blow at about 13 A and seconds at 20 A, but a short circuit, which can be hundreds of amps from a LiFePO4 battery, blows it in milliseconds. The monitor's shunt is rated 20 A (2 W), and its wiring and 30 A Powerpoles more, so a 10 A fuse protects it with margin. If your radio needs a bigger fuse than 10 A, it draws more than this monitor is built for.
- **Use wire rated for at least 10 A continuous.** The prototype uses 16 AWG (1.3 mm²) high-strand silicone wire, which is flexible and comfortably rated for this. Wire isn't all equal, though: ratings depend on the strand count, the copper (avoid copper-clad aluminium) and the insulation, so check the maker's rating for the wire you use. Heavier wire, such as 2.5 mm², is fine if it fits the cable clamps.
- **LiPo pouch cells catch fire when pierced or shorted.** The ESP32 board's header pins point straight at the cell, so trim them, cover the stubs with Kapton and fit the printed divider. Leave the cell room to swell, and never clamp it tight.
- **Copper lining is a conductor next to your wiring.** All of it must be covered with Kapton before anything goes into the case, except the small patches on the wall tops where the lid's lining touches (section 7), which are outside the space where the wiring goes.
- **Polarity.** There's no reverse-polarity protection. Assemble the Powerpoles to the usual convention (red +) and check the board's JST socket against the cell's leads with a meter before plugging in.
- **The shunt warms up under continuous high current.** The monitor is rated 10 A peak and 8 A continuous, heat-tested on a built unit (see the [field test](field-test.md#results)). At 8 A the 5 mΩ shunt dissipates about 0.32 W, 0.16 W in each resistor (about 0.5 W at the 10 A peak), and the wiring and Powerpole contacts add a little more. Each resistor is rated 1 W at up to 70 °C and can run up to 170 °C, so this is well within its limits. **Measured, 28 Dec 2026:** after 30 minutes at 8 A, the hottest point on the board settled at about 47 °C on the shunt board PCB (a 27 °C rise from 20 °C) and about 51 °C on the hand-cut copper-clad board (a 28 °C rise from 23 °C), with the case walls only slightly warm. On a hot day, add the extra air temperature to those figures. Normal SOTA use, with short transmit bursts, runs much cooler. Keep the shunt board clear of the case walls (PETG softens from about 75 °C), and if you run near 8 A continuously, check the temperature with a thermocouple or by touch on your own build first.
- Build and use it at your own risk.

## Tools

- Temperature-controlled soldering iron with a fine tip, and ideally a second iron for removing R100 (or plenty of fresh solder)
- Multimeter, with a mA range for calibration
- Flush cutters
- Dremel or a sharp knife and straight edge, for cutting copper-clad board
- 3D printer that handles PETG
- For calibration: a bench power supply (about 13 V), a load of about 5 A, and the meter in series (switch the load off before connecting or disconnecting the meter: see section 9)

## Diagrams

![Wiring diagram](diagrams/wiring.svg)

![Shunt board layout](diagrams/shunt-board.svg)

![Exploded view of the case](diagrams/enclosure-exploded.png)

The wiring and shunt board diagrams are drawn by `diagrams/make_diagrams.py`. Edit that and rerun it, rather than editing the SVG files by hand. The exploded view is drawn from the case model by `hardware/enclosure/viewer/render_exploded.py`.

## Building the T-Display-S3 version (beta)

The monitor can also be built on a LilyGO T-Display-S3 in place of the HW-656. The INA226, shunt board, wiring, lining and switch are the same, so follow the steps below with these changes:

- **Step 1, the case:** print `t-display-s3-base.stl`, `t-display-s3-lid.stl` and `t-display-s3-divider.stl` (attached to each release, or `python case.py t-display-s3`). The board sits on four corner seats and the lid holds it down by the display, with no screws. The [enclosure README](../hardware/enclosure/README.md#t-display-s3-version) has the details.
- **Step 2, the board:** it has no header pins, so solder the wires straight to the pads on the back: SDA to GPIO18, SCL to GPIO17, plus 3V3 and GND. Keep the joints low: there's 3.9 mm between the board and the divider. Flash it with `esptool`, not the web flasher (see the [README](../README.md#lilygo-t-display-s3-beta)).
- **Step 6, the cell:** fit no divider resistors. The S3 reads its cell on GPIO4 through its own divider. The cell's plug goes in the board's battery socket, with the switch in its + lead as before.
- **The button** is IO14, pressed through the second tab in the lid. BOOT has a tab too but does nothing in the firmware.

<img src="images/build/t-display-s3-build.jpg" width="480" alt="The T-Display-S3 build with the lid off: the shunt board PCB stack at the far end with the leads held by cable ties, the lined and Kapton-covered case, the I2C and power wires running down one side, and the T-Display-S3 on its corner seats at the USB end">

*The T-Display-S3 build with the lid off. The shunt board PCB stack sits at the far end, with cable ties holding the leads. The I²C and power wires run down one side to the board, which sits on its corner seats at the USB end.*

## 1. Print the case

Print the three parts in `hardware/enclosure/`: `base.stl`, `lid.stl` and `divider.stl`. They're already laid flat for printing.

- Use **PETG**. PLA is fine for a test fit but softens at 55–60 °C.
- Do a test fit with the bare ESP32 board before lining anything. The board should sit on the divider's two locating pins at the USB end and on the two screw posts at the far end, and the USB-C plug should go in with the lid on.

The case was refined over six test fits on the prototype. If your board differs, every dimension is a named setting at the top of `case.py`; the [enclosure README](../hardware/enclosure/README.md) explains them and how to regenerate the STLs.

## 2. Prepare the ESP32 board

1. **Flash and test it first**, while it's easy to get at. Use the [web flasher](https://pdevlin13.github.io/Battery-Monitor/) (First install), or build and upload the firmware yourself (see [Building](../README.md#building) in the README). Then run `pattern` on the desktop app's Console tab (or any serial terminal at 115200 baud): you should see a white frame on all four edges. Check the BOOT button changes screens.
2. **Trim the header pins** to about 1–2 mm with flush cutters. Only five are used: GPIO21, GPIO22, GPIO34, 3V3 and GND. Wires are soldered straight to those stubs.
3. **Cover all the stubs with Kapton** once the wires are on.
4. **Check the JST socket's polarity** against the cell's leads with a meter before you plug the cell in. The silkscreen marking may not match your cell's lead.

## 3. Prepare the INA226 module

The module comes with a 0.1 Ω shunt (R100) fitted. It has to come off, because it sits across the sense inputs and makes the current readings wrong.

1. **Test it as it comes.** Connect only VCC (3.3 V), GND, SDA (GPIO21) and SCL (GPIO22), with nothing on IN+, IN− or VBS. Run `i2c`: it must show `0x40 (INA226)`. Then `reinit` and `ina` should read about 0 V and 0 A, with MFG_ID 0x5449. This tells a faulty module apart from one damaged while you modify it.
2. **Remove R100**, the large black 2512 resistor between the IN+ and IN− terminals. The easiest way, as on the prototype: nibble across the middle of it with flush cutters to split it in two, then lift each half off its pad with the iron, one at a time. Go gently, so the cutters don't lever the pads off the board. Otherwise, use two irons, or flood both ends with fresh solder and lift it whole. **Don't use hot air**: the INA226 is a few millimetres away and can be killed by heat with no visible sign. That's what happened to the prototype's first module. If hot air is all you have, cover the chip with Kapton and keep the nozzle on R100.
3. **Leave the pads empty.** The new shunt goes on its own board, not in R100's place.
4. **Test again** with `i2c`, and check with a meter that IN+ and IN− are no longer shorted (a few ohms or less means something still bridges them).
5. **Cut any VBS-to-IN− link** on the module. VBS needs its own wire from the shunt pad (section 5). Linked at the module, the VBS pin's 16 µA flows through the 10 Ω filter resistor and reads as a false 30–50 mA that drifts.

<img src="images/build/ina226-r100-removed.jpg" width="400" alt="The INA226 module with R100 removed: the two long pads between the IN+ and IN− terminals are empty, the 100 nF capacitor is still fitted, no header pins, nylon spacers on the outer holes">

*The INA226 module with R100 removed. The two long pads it sat on are empty, the small 100 nF capacitor stays on the module, and the module has no header pins. The nylon spacers are on the outer holes, ready for the shunt board PCB.*

## 4. Build the shunt board

The two shunt resistors and the two 10 Ω filter resistors sit on a small piece of single-sided copper-clad board. See the shunt board diagram above.

> **Prefer a PCB?** There's an optional printed circuit board that does the same job; see [The optional shunt board PCB](#the-optional-shunt-board-pcb) at the end of this section. The steps below are for the hand-cut copper-clad board.

1. **Cut the copper into pads** with a Dremel or a knife: a large pad A (battery side) and pad B (radio side), with a narrow gap between them, and a small island in each for the sense connections, S+ and S−. Crude is fine, but keep every cut wide enough that solder can't bridge it. A strip along one edge can be the ground point, where battery − and radio − join (optional: a soldered splice works too).
2. **Solder the two 10 mΩ resistors** (Vishay WSL2512R0100FEA) side by side across the gap between pads A and B. In parallel they make 5 mΩ.
3. **Solder the 10 Ω filter resistors** from pad A to S+ and from pad B to S−, right at the ends of the shunt resistors, not where the heavy wires land. The copper the 10 A flows through has a little resistance of its own, and taking the sense right at the shunt's ends keeps it out of the reading. This is called a Kelvin, or four-wire, connection. On the prototype these are ordinary 0.25 W through-hole resistors, laid flat with their leads soldered to the pads; SMD parts work just as well. Use a matched pair (pick two that read the same on a meter) and mount them side by side, so they stay at the same temperature.
4. **Land the heavy wires** (16 AWG or heavier) at the far ends of pads A and B, away from the sense connections.
5. **Take the sense wires** from S+ to the module's IN+ and from S− to IN−. On the prototype they're about 30 mm long and untwisted; twist them if your run is longer.
6. **Fit the 100 nF ceramic** (X7R or C0G) across IN+ and IN− at the module, on the module side of the 10 Ω resistors. Not electrolytic or tantalum: the voltage across it reverses when the battery is charging.
7. **Run VBS on its own wire** from pad B, near the shunt ends, to the module's VBS pin.

The large copper pads carry the 10 A and spread the shunt's heat (about 0.5 W at 10 A), which keeps the readings stable.

**Fix the board down.** A loose board can shift as the leads are moved, and a + pad can then press through the Kapton onto the copper lining. That's a dead short from the battery's positive to its negative, limited only by the fuse. Don't rely on the leads or the Kapton to hold it. The neatest answer is the [PCB](#the-optional-shunt-board-pcb). For copper-clad, cut the board to the PCB's outline and drill its two M2 fixing holes, so it screws to the same posts in the case:

![Copper-clad shunt board cut to the PCB's outline, with fixing holes](diagrams/copper-clad-board.svg)

- **Template:** print [copper-clad-template.pdf](../hardware/shunt-board/copper-clad-template.pdf) at 100 % (check its 10 mm bar), stick a copy on the copper side, then cut and drill through it.
- **Keep copper clear of the holes:** at least 1 mm all round each hole, so neither the screws nor the lined posts can touch a + pad.
- **The M3 holes are optional:** they let you stack the INA226 module underneath on nylon spacers, as with the PCB.
- **Check before going further:** with a meter, there should be no continuity between either + pad and the negative strip, or between any pad and the fixing holes.

### The optional shunt board PCB

Instead of the hand-cut board, you can order a small PCB for the same circuit from `hardware/shunt-board/`. It's 32 × 24 mm, two layers with 2 oz copper, and it stacks on top of the INA226 module, joined through the module's two unused outer holes with M3 nylon screws and 5 mm spacers.

- **The circuit is the same:** the two 10 mΩ shunt resistors, the two 10 Ω through-hole filter resistors on the Kelvin connection, and pads for the four heavy wires, VBS and ground.
- **The negative** is a solid strip along the edge facing the ESP32 board, so it's also the single ground point.
- **The 10 A paths** run on both layers.
- **The sense connections** are short wire links straight up from the module's IN+ and IN− holes, so there are no separate sense wires.
- **The 100 nF capacitor** still goes on the module, as in step 6. The PCB has optional pads for it, but leave them empty.
- **Two M2 holes** in its wings fix the stack to posts in the case with M2 × 6 mm self-tapping screws. The board is joined to the module with M3 × 12 mm nylon screws and nuts: 10 mm is too short to engage the nut fully through the board, spacer and module.

**Built and tested:** the first batch of boards (v2.1) arrived in December 2026, and one has been built into a monitor and passed the calibration, accuracy and 8 A heat checks (see the [field test](field-test.md#results)). The module's hole positions were measured with calipers on the prototype's module and agree with the seller's drawing. If your INA226 module comes from a different seller, measure it before ordering. The [shunt board README](../hardware/shunt-board/README.md) has the checks, ordering, parts list and assembly steps.

<p>
  <img src="images/build/shunt-pcb-populated.jpg" width="400" alt="The shunt board PCB with both WSL2512 shunt resistors and the two 10 ohm filter resistors fitted; C1 pads left empty">
  <img src="images/build/shunt-pcb-stack-back.jpg" width="340" alt="The INA226 module stacked on the shunt board PCB with nylon screws, IN+ and IN− soldered through the module's terminal holes, a separate VBS wire and the I2C, VCC and GND wires on the module's pads">
</p>

*Left: the shunt board PCB with both 2512 shunt resistors and the two 10 Ω filter resistors fitted, side by side. The optional C1 pads are empty, and the LINING and ESP holes are still open for the bond and ground wires. Right: the INA226 module stacked on the PCB with nylon screws. IN+ and IN− are soldered through the module's terminal holes, VBS has its own wire to the board's VBS pad (never linked to IN− at the module), and VCC, GND, SDA and SCL are wired straight to the module's pads.*


**Labels on v2.1 and v2.2 boards:** the BAT and RAD labels are on the wrong sides. With the INA226 module chip side up, connect the battery to the pads labelled RAD and the radio to the pads labelled BAT. VBS can stay on its pad, which then reads up to about 40 mV high at 8 A; if that bothers you, take it from R2's shunt-end lead instead. The [shunt board README](../hardware/shunt-board/README.md#wiring-v21-and-v22-boards) has the details. v2.3 corrects the labels.

## 5. Wire the main current path

Follow the wiring diagram.

1. **Positive:** battery Powerpole + → pad A → shunt → pad B → radio Powerpole +.
2. **Negative:** battery − and radio − are joined at **one solid point** inside the case (the ground strip or a soldered splice, good for 10 A). The negative is never broken.
3. **Thin ground wire:** from that ground point to the INA226's GND, and on to an ESP32 GND pin. 0.25 mm² is plenty. This must be the **only** connection between the main negative and the ESP32.
4. **Signal wires:** INA226 VCC to the board's 3V3, SDA to GPIO21, SCL to GPIO22.
5. **Leads through the case:** the battery and radio leads leave through the notches in the long walls; the lid's tongues drop into the notches and clamp them. Clip a ferrite (mix 43) onto each lead where it leaves the case. The clamp alone won't stop a hard tug on a lead pulling on the shunt board's joints, so restrain each lead inside the case as well: on the prototype a blob of hot-melt glue holds each lead to the case just inside its notch. A small cable tie pulled tight round the lead just inside the wall, so it can't pass back through the notch, also works. Either way, leave a little slack between the restraint and the solder joints, and give each lead a firm pull to check it doesn't move.

**Where it all goes:** the INA226 module and the shunt board sit stacked in the space beyond the ESP32 board's far end, by the lead notches, with the shunt board on top. It's a snug fit. Don't run wires over the top of the shunt board: it carries the 10 A and gets warm under load (see Safety first).

> **Ground loops:** if the radio is also connected to earthed equipment (a mains PSU, or a PC over a CAT lead), plugging the monitor's USB into a PC makes a ground loop through the thin ground wire. Unplug USB while the radio is in use.

## 6. Monitor cell, switch and cell sense

1. **Switch:** a miniature toggle in the far end wall (6.2 mm hole), in the cell's **positive** lead between the cell and the board's JST plug. It switches the monitor only, never the radio path. The cell only charges from USB when the switch is on.
2. **Cell sense divider:** two 100 kΩ 1 % resistors in series from the JST socket's + pin (the board side of the switch) to GND, with the midpoint to GPIO34, and a 100 nF ceramic from GPIO34 to GND. Use the board's GND pin next to GPIO34, not the main ground point. Taking the + from the board side of the switch means the divider draws nothing when the monitor is off.
3. **Where the divider goes:** on the prototype, one 100 kΩ resistor is soldered to the switch's board-side terminal, with a wire from its other end to GPIO34. The other sits on the inside of the ESP32 board's header pins, from GPIO34 to GND, under the Kapton.

## 7. Line the case

The copper lining screens the electronics from your own transmitter's RF.

<img src="images/build/lining-prototype.jpg" width="640" alt="The prototype's base and lid lined with copper tape, before the Kapton goes on">

*Lining with copper tape is a fiddly job. The prototype build shown here, in the first version of the case and before the Kapton goes on, could be better: smaller, flat pieces cut to fit each wall and pressed well into the corners give a neater result than larger pieces folded to shape. Note the strips folded over the top edge near where the lid screws down: the lid's lining presses on them, for ground continuity to the lid.*

**Tape:** use copper foil tape with **conductive adhesive**, the kind that conducts on both sides. With ordinary foil tape the adhesive insulates, so strips only connect where bare copper touches copper, and the lining can end up as separate islands. Conductive adhesive makes every overlap a joint.

1. **Clean** the inside of the base and lid with isopropyl alcohol so the tape sticks to PETG.
2. **Line the walls and floor** of the base with overlapping strips (3–5 mm overlap). Press each overlap down hard with a fingernail or the back of a spoon.
3. **Stop the copper 1–2 mm short of every opening:** the display window, the USB opening, the lid-hook slots beside it, the lead notches and the switch hole. That leaves room for the Kapton to wrap over the cut edge.
4. **Keep the copper off the BOOT tab** and its hinge. Foil on a flexing tab cracks and stiffens it.
5. **Line the inside of the lid** around the window.
6. **Bond the lining to ground at one point.** Don't solder onto foil that's already on the PETG: the heat can melt the plastic. On the prototype, the end of the bond wire is stripped back about 20 mm, laid flat on the base's lining and taped down with another piece of conductive copper tape, so there's no soldering at all. Soldering the wire to a small tab of copper tape before sticking the tab down also works. Use automotive cable of at least 0.5 mm² to ISO 6722, temperature Class B (100 °C) or higher, which comfortably carries anything the 10 A fuse lets through, and take the other end **straight to the main ground point** (the negative strip or splice from section 5), not to the INA226's or the ESP32's GND pin, and with no fuse in it. In normal use the bond carries almost nothing, but if a + pad or lead ever presses through onto the lining, this wire is the short-circuit path: it must carry enough current to blow the main fuse at once, and keep that current out of the electronics. A fuse in the bond would blow first and leave the lining silently sitting at battery positive.
7. **Bond the lid's lining too.** On the prototype, a few strips of the base's lining are folded over the top edge of the walls, close to where the lid screws down. When the lid is screwed on, its lining presses against them, which bonds the lid to ground with no wire. Leave those folded-over patches, and the parts of the lid's lining that land on them, free of Kapton. (A short flexible wire from the lid's lining to the ground point works too.)
8. **Leave test tabs outside the case.** Once the case is closed you can't reach the lining, so bring a short tail of copper tape out through the joint between lid and base from each: one from the lid's lining, folded over its edge onto the outside, and one from the base's lining onto the outside of the wall below it. Put them at the screwed end, beside the folded-over patches from step 7: the screws clamp the lid's foil onto the base's there, so the tabs test the joint that actually carries the bond. They let you check the lid-to-base bond, and each half to ground, with the lid screwed down (section 8, step 8). After testing, trim them off flush at the joint with a sharp craft knife.
9. **Check continuity** with a meter between the far corners of the lining and the bond wire: it should read well under 1 Ω everywhere. If a strip reads open, press its overlaps down again or bridge it with another strip.
10. **Cover all the rest of the copper with Kapton,** leaving only the lid contact patches from step 7 and the test tabs from step 8 bare. Overlap the Kapton strips, and wrap a second layer over every cut edge: the window, the USB opening, the lead notches and the switch hole. Those are the places where a lead or a component pin can rub through.

> **On the prototype** the lining was first left unbonded (it was forgotten before the case was closed). Even then, a 5 W 2 m handheld transmitting FM on 145.375 MHz, held directly on top of the case, didn't move the readings at all. It has since been bonded as in step 6. Bond yours anyway: that's what makes the lining a proper screen rather than a floating piece of metal, and the full-power HF checks are still to come.

## 8. Assemble

1. **Foam and cell:** a 1 mm foam pad on the floor of the cell bay, then the cell, with about 1 mm clearance all round. Don't wedge it in.
2. **Cell lead:** route it through the wire pass at the end of the divider.
3. **Divider:** drop it onto the shelves above the cell bay. It can move 0.5–1 mm in its bay; that's normal, as the board locates it.
4. **Board:** sit the board's USB-end holes on the divider's locating pins and its far-end holes on the screw posts. Fix the far end with two **M2 self-tapping screws, 6 mm long or less**. Don't overtighten into PETG.
5. **Switch, shunt board, INA226 and leads**, as in sections 5 and 6.
6. **Before connecting a battery, check for shorts with a meter.** Measure between:
   - the battery Powerpole's + and −
   - the radio Powerpole's + and −
   - the battery + and the copper lining (the bond wire, or a bare contact patch on a wall top)

   Each should read hundreds of kΩ or more (the INA226's voltage input), never a few ohms. A low reading means the main positive is touching the negative or the lining somewhere: find it before going further. Also check that no copper shows anywhere except the lid contact patches and the test tabs.
7. **Lid:** hook it in at the USB end first: hold it about 1.5 mm towards the far end, lower the USB end so the two hooks drop in inside the end wall, slide it towards the USB end so the barbs go into the slots, then lower the far end. Fit two M2.5 × 8 mm countersunk self-tapping screws at the far end (6–10 mm fits). Check the BOOT tab presses the button with a click, and that the EN (reset) button isn't easy to press by accident.
8. **With the lid screwed down,** repeat the three checks in step 6, using the test tabs from section 7 for the lining. Closing the lid can press a lead or a pad against the lining. Then check the bonding through the tabs:
   - lid tab to base tab: well under 1 Ω
   - each tab to the battery Powerpole's −: well under 1 Ω

   When everything passes, trim the tabs off flush at the joint with a sharp craft knife, taking care not to score the case or lift the tape inside.

   <img src="images/build/lining-test-tabs.jpg" width="480" alt="The closed prototype case with two copper test tabs at the switch end, one from the lid and one from the base"> <img src="images/build/lining-test-tabs-side.jpg" width="480" alt="Side view of the test tabs folded out through the joint between lid and base">

   *Test tabs on the prototype, at the screwed end: the lid's tab folds over the edge of the lid, and the base's tab sits on the wall just below the joint. Both are trimmed off once the checks pass.*

## 9. Bring-up and calibration

Connect the monitor to the PC by USB, start the desktop app (`python tools/monitor_gui.py`), choose the port and press Connect. The full checklist is in [docs/field-test.md](field-test.md). In short:

> **Warning: don't connect or disconnect the meter while current is flowing.** Switch the load off before putting the meter in series or taking it out, and switch it on only once the meter is connected. With an electronic (constant-current) load, set it to 0 A or switch its input off first: when the circuit breaks, it turns fully on trying to hold its current, so remaking the connection gives a surge. Breaking a 5–8 A circuit makes a voltage spike in the leads that can damage the INA226 without killing it: two modules have read wrongly after the meter's lead was lifted under load, one with a damaged input and one whose readings drifted by about 17 % within hours. Keep the meter in the positive lead. For the same reason, avoid unplugging the radio while it's transmitting.

1. **Console tab:** `pattern` should show the white frame on all four edges. If an edge is hidden by the bezel, `shift <x> [y]` moves the picture to suit the window. `i2c` should show `0x40 (INA226)`.
2. **Calibration tab:** work through the four steps in order, typing in your meter's reading for each: zero with no load connected, voltage at about 13 V, current at about 5 A, then the monitor cell. The tab shows the monitor's own reading alongside, and asks before applying a correction of more than 5 %, which usually means the meter is on the wrong range. Zero should come out at a few mA at most; tens of mA means VBS is wired through the filter resistor (section 3, step 5). A good module needs a correction of well under 1 %; one of several percent or more suggests a damaged INA226, so check before trusting it.
3. **Settings tab:** set up your batteries' names, capacities, chemistries and alarm voltages, write them to the monitor, and save a copy to a file.

Each step is also available as a serial command (`zero`, `calV`, `calA`, `calCell`, `config`, `set`) for anyone who prefers a terminal.

After calibration the prototype reads current to ±(0.5 % of reading + 20 mA) and voltage to ±20 mV.

## 10. On the air

Check the monitor is quiet on your bands, listening with it switched on and off, and that transmitting at full power beside it causes no resets or display glitches. The RF checks are in section 4 of [field-test.md](field-test.md). If you use it on 70 cm, read the UHF notes in [CLAUDE.md](../CLAUDE.md#vhf-and-uhf-use) first.
