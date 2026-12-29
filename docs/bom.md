# Bill of materials

If you need to buy all of the parts to build a monitor, the cost is about **£59** (Dec 2026, UK). I already had a lot of the parts in stock.Prices are rough estimates: check suppliers before ordering. This is a project for experienced builders, not a kit: see [Who this is for](../README.md) in the README.

Not included: the inline fuse on the battery lead. The monitor has no fuse of its own, so fit an inline fuse rated for the radio, which must be no greater than 10 A, on the battery side of the monitor, close to the battery.

## Parts

| Item | Specification / example part | Qty | Est. £ each | Line £ | Notes |
| --- | --- | --- | --- | --- | --- |
| Microcontroller + display | diymore ESP32 board HW-656 (ESP32-WROOM-32, CH340C) with 1.9" 170×320 ST7789 IPS display | 1 | 16.98 | 16.98 | DevKit V1 pinout. Charges a Li-ion cell on its JST socket from USB |
| Current/voltage monitor | INA226 breakout module (I²C, 36 V bus rating) | 1 | 5.69 | 5.69 | Remove the module's onboard 0.1 Ω (R100) shunt and wire IN+/IN− to the external shunt |
| Current shunt | Vishay WSL2512R0100FEA, 10 mΩ 1 % 1 W 2512 (CPC RE10136) | 2 | 0.27 | 0.54 | Fitted in parallel = 5 mΩ, 2 W. 50 mV at 10 A; INA226 full scale about 16 A |
| Sense filter | 2 × 10 Ω 0.25 W resistors (matched pair; through-hole as built, or SMD) + 100 nF ceramic, X7R or C0G (100 nF–1 µF fine) | 1 set | 1.00 | 1.00 | 10 Ω in series with each of IN+/IN−, capacitor across them close to the INA226 |
| Cell sense divider | 2 × 100 kΩ resistors, 1 % | 1 set | 0.10 | 0.10 | From the cell's + (switched side, so it draws nothing when off) to GND, midpoint to GPIO34, so the ESP32 can read the cell voltage |
| Monitor power cell | 3.7 V LiPo pouch cell with protection, about 33 × 56 × 9 mm, 2000 mAh (1800 mAh is fine) | 1 | – | – | Builder's own; not costed. Powers the monitor independently of the radio battery. Trim the board's header pins and fit a printed divider so no pin can reach the pouch |
| JST lead | 2-pin JST lead, 1.25 mm pitch, to match the board's battery socket | 1 | 1.00 | 1.00 | Only if the cell's lead doesn't fit. Check polarity with a meter before plugging in |
| Monitor on/off switch | Miniature toggle switch with an M6 bushing, rated 1 A or more. The prototype uses a CESFONJER M6 mini toggle: body 12.8 × 6.8 mm and 9 mm deep, with 4 mm lugs, so it reaches about 13 mm inside the case | 1 | 1.50 | 1.50 | In the cell's positive lead. Switches the monitor only, never the radio path. The case is sized around this switch: it fits the 6.2 mm hole in the far end wall, and its lugs end about 3.8 mm short of the INA226 module. Check that a different switch is no bigger |
| Main current connectors | Anderson Powerpole 30 A housing + contact | 4 | 1.00 | 4.00 | One red/black pair in (battery), one pair out (radio) |
| Main current wiring | 16 AWG (1.3 mm²) or heavier flexible silicone wire, red + black | 2 m | 2.00 | 4.00 | Check your wire is rated for at least 10 A continuous: ratings vary between makes, so go by the maker's figure. The prototype uses 16 AWG high-strand silicone wire. 2.5 mm² suits long leads, if it fits the cable clamps (4.2 mm per pair). Wire straight to the shunt pads; don't run 10 A along stripboard tracks |
| RF suppression | Clip-on ferrite, mix 43 or similar | 2 | 3.00 | 6.00 | One on each lead pair where it leaves the case. Good on 2 m and upper HF; add mix 31 for 80–40 m or a UHF-rated mix (e.g. 61) for 70 cm if needed (see CLAUDE.md, VHF and UHF use) |
| Enclosure | 3D-printed PETG case with printed strain relief for the leads and a flexible tab over the board's BOOT button (the only control) | 1 | 2.00 | 2.00 | Filament cost. Not PLA: it softens in a hot car or summer sun |
| Enclosure lining | Copper foil tape with conductive adhesive (conducts on both sides), about 25 mm wide | 1 roll | 4.00 | 4.00 | RF screening. Overlap the strips; bond at one point straight to the main ground point (the battery − / radio − join), not to the INA226's or the ESP32's GND. See the [build guide](build-guide.md) |
| Lining insulation | Kapton (polyimide) tape, about 25 mm wide | 1 roll | 4.00 | 4.00 | Covers all the copper; watch cut edges at the window, button and lead exits |
| Circuit board | Small piece of single-sided copper-clad board for the shunt and filter resistors (as built), or the shunt board PCB in `hardware/shunt-board/` (built and tested, December 2026; 2 layers, 2 oz copper, plus 2 × M3 × 12 mm nylon screws with nuts, 2 × M3 × 5 mm nylon spacers and 2 × M2 × 6 mm self-tapping screws) | 1 | 4.00 | 4.00 | Cut the copper into pads with a Dremel or knife; the large pads carry 10 A and spread the shunt's heat. Keep the shunt path short |
| Sundries | 2 × M2 × 6 mm self-tapping screws (ESP32 board; no longer than 6 mm); 2 × M2.5 × 8 mm countersunk self-tapping screws (lid; 6–10 mm fits); 1 mm foam pad for the cell; 0.25 mm² hook-up wire; short length of at least 0.5 mm² ISO 6722 Class B (100 °C) automotive cable for the lining bond; heatshrink; hot-melt glue or small cable ties to restrain the leads inside the case | 1 | 4.00 | 4.00 | |
| **Total** | All parts, as listed above | | | **58.81** | |

How it goes together, with wiring diagrams: [build-guide.md](build-guide.md). The reasons behind the design: [CLAUDE.md](../CLAUDE.md).
