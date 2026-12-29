"""Parametric case for the inline battery monitor.

Three parts, printed in PETG:
  base.stl     tray with USB-C cut-out, lead notches, switch hole,
               divider ledges, board posts, shunt board posts (ribbed to the walls),
               lid-hook slots and lid screw bosses
  lid.stl      top with display window, BOOT-button flex tab,
               hooks at the USB end and lead-clamp tongues
  divider.stl  1 mm plate between the board and the LiPo cell,
               with two board standoffs
  usb-cap-hw656.stl (usb-cap-s3.stl for the S3)
               push-in cap for the USB-C opening, printed plate down
  test-usb-end-base.stl, test-usb-end-lid.stl
               the first 14 mm of the base and lid, to check the lid hooks

Coordinates: inside of the base, origin at the inside floor corner
at the USB end. X along the length (USB end = 0), Y across the
width, Z up from the inside floor. All sizes in mm.

Positions marked MEASURE were first taken from photos and have since
been checked on the prototype over six test fits. Check them against
your own board before printing.

Two boards:
  python case.py                 diymore HW-656 (ESP32), STLs here
  python case.py t-display-s3    LilyGO T-Display-S3, STLs in t-display-s3/
The S3 case shares the base: cell bay, shunt board stack, switch bay,
lead notches and lid hooks. Its board sits on four corner seats and is
held down by the lid (see "T-Display-S3" below).
"""
import os, sys
from manifold3d import Manifold, CrossSection
import numpy as np, trimesh

BOARD = sys.argv[1] if len(sys.argv) > 1 else "hw656"
if BOARD not in ("hw656", "t-display-s3"):
    sys.exit(f"unknown board {BOARD!r}: use hw656 or t-display-s3")
S3 = BOARD == "t-display-s3"
OUT = "t-display-s3" if S3 else "."

# ---------------- main dimensions ----------------
IN_L, IN_W, IN_H = 110.0, 37.0, 22.5   # inside length, width, height. Second PLA fit: lid lowered 6 mm so its
                                        # underside (the window bezel) sits flush on the display.
                                        # Seventh revision: 15 mm longer (was 95) so the power switch has its own
                                        # bay beyond the shunt board stack
WALL, FLOOR, TOP = 2.0, 2.0, 2.0        # wall, floor and lid thickness
CLR = 0.2                               # fit clearance

# Vertical stack (from floor): foam 1, cell 9, swell gap 2, divider 1,
# board standoff 6.5 (the board rests on its trimmed header pins and their
# plastic spacer: measured on the PLA test fit), PCB 1.6, display/parts 6.4, gap 1
DIV_Z = 12.0                            # top of the ledges = underside of divider (cell bay +1 mm after the test fit)
DIV_T = 1.0
PIN_STANDOFF = 6.5                      # divider top to board underside
PCB_BOT = DIV_Z + DIV_T + PIN_STANDOFF  # 18.5
PCB_T = 1.6
PCB_TOP = PCB_BOT + PCB_T               # 16.1

# Board (63.7 x 31.5) position inside the case
BRD_X0, BRD_L, BRD_W = 1.0, 63.7, 31.5
BRD_Y0 = (IN_W - BRD_W) / 2             # centred: 2.75
# Board mounting holes, from the board's USB-end / front edge  (MEASURE)
HOLES = [(2.5, 2.05), (2.5, 29.45), (61.2, 2.05), (61.2, 29.45)]
HOLE_D = 2.0
# Board posts (fourth fit: one snapped at its base when the USB plug was pushed in)
POST_D = 5.5                            # post diameter (was 4.0)
PIN_D = HOLE_D - 0.2                    # locating pin (was HOLE_D - 0.4)
FILLET = 2.0                            # flared foot where each post meets its floor
STOP_T = 2.5                            # end stop behind the board takes the USB plug's push
# Fifth fit, measured with calipers from the inside face of the USB-end wall
# with the board in place:
BRD_END_X = 66.0                        # far end of the board
NEAR_POST_X = 4.0                       # centre of the USB-end mounting holes (divider posts)
FAR_POST_X = 62.2                       # centre of the far-end mounting holes (base posts)
POST_PITCH = 26.6                       # hole spacing across the board, far end (screw posts)
NEAR_PITCH = 28.4                       # hole spacing across the board, USB end (divider posts), sixth fit
SCREW_PILOT, SCREW_DEPTH = 1.6, 6.0     # pilot for an M2 self-tapping screw
# Display window centre and size, from board edges            (MEASURE)
WIN_CX, WIN_CY = 35.0, 15.75
WIN_L, WIN_W = 44.0, 24.0
WIN_GROW_FAR = 0.5                     # sixth fit: 3 px hidden at the far end, window 0.5 mm longer on that side only
WIN_L += WIN_GROW_FAR; WIN_CX += WIN_GROW_FAR / 2
# BOOT button centre from board edges, and its top height     (MEASURE)
BOOT_X, BOOT_Y = 4.5, 8.0              # second PLA fit: moved 3 mm (one nub diameter) towards the centre
BOOT_DEPTH = 1.5                        # button top below the display surface      (MEASURE)
BOOT_TOP = IN_H - BOOT_DEPTH            # lid underside is flush with the display
# USB-C opening (centre on the board's width, at the receptacle)
USB_W, USB_H, USB_ZC = 12.5, 7.0, PCB_TOP + 1.6
USB_DROP = 2.0                          # fourth fit: opening 2 mm lower for the plug's plastic body

# Cell bay and divider support rib
CELL_BAY_L = 58.5                       # cell is 56 long; rib at 58.5-60
RIB_T = 1.5
LEDGE_W = 1.0

# Lead exits: one pair through each long wall, in line across the case       (MEASURE)
NOTCH_W = 9.0                           # lead notch width
NOTCH_BOT = IN_H - 8.0                  # notch is 8 mm deep from the rim
DIV_POST_DROP = 2.0                     # divider standoffs 2 mm lower than the board line (third fit)
ROUTE = 3.0                             # 3 x 3 mm wire passes in the divider
NOTCH_X = 76.0                          # leads cross the case: one in each long wall
CLAMP_GAP = 4.2                         # opening left for each wire pair
# Shunt board stack (hardware/shunt-board/): the 32 x 24 mm shunt board on top of
# the INA226 module (M3 nylon, 5 mm spacers), across the case beyond the ESP32
# board. Two posts take M2 self-tappers through the board's wing holes.
SHB_W, SHB_L = 32.0, 24.0               # across x along the case
SHB_X0 = 69.2                           # near edge, 0.4 mm past the end stop; wire pads line up with the lead notches
SHB_Y0 = (IN_W - SHB_W) / 2             # centred across the case
SHB_HOLES = ((2.9, 16.6), (SHB_W - 2.9, 16.6))   # M2 holes, from make_shunt_board.py FIX_XY (board x across, y along)
SHB_TOP = NOTCH_BOT                     # board top level with the notch floor, so the heavy leads run straight onto their pads
SHB_T = 1.6
SHB_BOT = SHB_TOP - SHB_T               # 12.9: top of the posts
SHB_SPACER = 5.0                        # M3 nylon spacers between the shunt board and the module
SHB_POST_D = 4.5                        # keeps 0.6 mm clear of the INA226 module beside it
# Power switch: hole in the far end wall. CESFONJER mini toggle (M6): body 12.8 x 6.8 x 9 mm
# deep, lugs 4 mm more, so it ends about 13 mm inside the wall, clear of the INA226 module
SW_D, SW_Y, SW_Z = 6.2, IN_W / 2, 6.0
SW_BODY = (12.8, 6.8, 9.0)              # across, high, deep (for the viewer and the clearance check)
SW_LUGS = 4.0
# Lid screws: M2.5 self-tappers into corner bosses at the far end
BOSS_D, PILOT_D, SCREW_CLR = 6.0, 2.2, 2.8
BOSS_XY = [(IN_L - 2.8, 2.8), (IN_L - 2.8, IN_W - 2.8)]   # overlap the walls slightly
# Lid locating skirt
SKIRT_T, SKIRT_H = 1.2, 2.0
# BOOT flex tab
TAB_W, TAB_L, TAB_SLOT, TAB_THIN = 7.0, 11.0, 0.8, 0.8
# Lid hooks at the USB end (#24): two tongues hang from the lid just inside the
# USB-end wall, either side of the USB opening, and a barb on each goes into a
# slot through the wall. Fit: lower the USB end with the lid about 1.5 mm
# towards the far end, slide it towards the USB end so the barbs enter the slots,
# then lower the far end and screw it. Reverse to open: no flexing, nothing to break.
HOOK_W = 6.0                            # tongue width (across the case)
HOOK_Y = (6.5, IN_W - 6.5)              # tongue centres: between the side walls and the USB opening
HOOK_T = 1.2                            # tongue thickness (same as the skirt it grows from)
HOOK_BARB = 0.9                         # how far the barb reaches into the wall
HOOK_BARB_H = 1.2                       # barb height
HOOK_BAR = 2.0                          # wall left above the slot: this is what the barb catches under
HOOK_PLAY = 0.15                        # clearance above and below the barb, and each side
# the tongue stops above the ESP32 board's top (z 19.1), so the lid can slide
# over the board's edge during fitting
SLOT_TOP = IN_H - HOOK_BAR              # 20.5
BARB_TOP = SLOT_TOP - HOOK_PLAY         # 20.35
BARB_BOT = BARB_TOP - HOOK_BARB_H       # 19.15
# Buttons pressed through flex tabs in the lid: (x, y, top z, free end towards -1 front / +1 back wall)
ucy = BRD_Y0 + BRD_W / 2                # centre line of the USB-C socket
TAB_W_ = TAB_W

# ---------------- T-Display-S3 ----------------
# LilyGO T-Display-S3 (ESP32-S3, 1.9" ST7789). Part positions from LilyGO's 3D
# model (dimensions/t-display-s3-full.stl in Xinyuan-LilyGO/T-Display-S3, Dec
# 2026); outline and USB-C from the first board (21 Dec 2026). The model leaves
# out the clear plastic bezel between the PCB and the display, which fills that
# gap and runs to both ends of the board, and the board has no usable fixing
# holes. So nothing grips the board's sides or ends above the PCB: it sits on
# four corner seats (two on the base at the far end, two on the divider at the
# USB end), each with a low lip that locates the PCB's edge, and the lid holds
# it down on the display. The first draft's lid clips broke and hit the bezel.
# Board coordinates: along from the PCB's USB-end edge, across from its centre
# line (+ is the BOOT side). No headers: wires are soldered to the pads from
# the back, with S3_SOLDER of clear space under the board.
if S3:
    S3_PCB_L, S3_PCB_W, S3_PCB_T = 61.0, 25.8, 1.2  # measured outline; thickness from the model (MEASURE)
    S3_DISP_W, S3_DISP_T = 26.0, 1.53
    S3_DISP_X0, S3_DISP_X1 = 6.66, 56.53            # panel ends, from the PCB's USB-end edge
    S3_DISP_GAP = 3.65                              # PCB's display-side face to the panel (the bezel's height)
    S3_PARTS_H = 3.5                                # tallest part on the back (battery socket)
    S3_SOLDER = 2.0                                 # clear space under the board for the soldered wires
    S3_USB_OUT = 2.0                                # USB-C stands 2 mm past the PCB's end (measured)
    # PCB's USB-end edge, snug against the end wall (second print): the USB-C
    # goes into the wall opening, its face 0.2 mm inside the outer face
    S3_X0 = 0.2
    S3_DISP_TOP = IN_H                              # display flush under the lid, which holds the board down
    S3_PCB_DF = S3_DISP_TOP - S3_DISP_T - S3_DISP_GAP   # 17.32: display-side face of the PCB
    S3_PCB_BF = S3_PCB_DF - S3_PCB_T                    # 16.12: back face, where the wires are soldered
    # divider as high as the board's back allows: 0.4 mm under its tallest part,
    # which leaves 3.9 mm under the PCB for the solder joints and wires
    DIV_Z = min(S3_PCB_BF - S3_PARTS_H - 0.4, S3_PCB_BF - S3_SOLDER) - DIV_T   # 11.22
    # USB-C socket: on the display side of the PCB, centre 1.58 mm above it
    ucy = IN_W / 2 - 0.13
    USB_ZC = S3_PCB_DF + 1.58
    # BOOT (GPIO0) and IO14 face the display side, either side of the USB-C;
    # RST presses in from the edge and is left alone: a power cycle restarts it
    S3_BTN = (("BOOT", 2.3, 8.8), ("IO14", 2.3, -9.3))
    S3_BTN_TOP = S3_PCB_DF + 2.5
    TAB_W_ = 4.4                                    # narrower than the HW-656's, to clear the lid hooks
    # the buttons are 2.5 mm from the end wall: tongues start 0.9 mm in, end 3 mm past
    # the button (clear of the corner hooks), and the nubs are 2.4 mm. The lid's
    # skirt is cut away under each tab: on the third print the nubs fused to it
    S3_TAB_X0, S3_TAB_FREE, S3_NUB_D = 0.9, 3.0, 2.4
    # window: centred on the panel; same size as the HW-656's window, which shows the same 1.9" 170 x 320 panel
    # window 2.14 mm past the panel's centre, away from the USB end (the panel's
    # inactive strip is at the USB end): the third print, with the board snug at
    # the USB end, showed this (the third draft's 4.14 was 2 mm too far)
    S3_WIN_C = ((S3_DISP_X0 + S3_DISP_X1) / 2 + 2.14, 0.0)
    # corner seats under the PCB's back, where there are no parts or pads:
    # (from, to) along the PCB, depth in from its edge, side (-1 IO14 side, +1 BOOT side)
    S3_STOP_AT = S3_PCB_L                           # far-end stop, beyond the PCB's far edge
    # far seats start at the cell bay's end wall, so they stay out of the bay
    S3_FAR_A0 = CELL_BAY_L - S3_X0
    S3_SEATS = (((0.6, 4.2), 1.4, -1), ((13.8, 17.6), 2.4, 1),        # USB end, on the divider
                ((S3_FAR_A0, S3_STOP_AT), 3.0, -1), ((S3_FAR_A0, S3_STOP_AT), 3.0, 1))   # far end, on the base
    SEAT_CLR = 0.3                                  # PCB edge to the lip
    # side guides on the divider along both long edges of the PCB (second print:
    # the board moved side to side). Kept off the pad rows (from 23 mm) and the
    # RST button, which stands out of the BOOT-side edge 9.4-11.2 mm from the USB end
    S3_GUIDES = (((1.0, 20.0), -1), ((12.5, 20.0), 1))
    GUIDE_CLR, GUIDE_T = 0.2, 1.2
    # lid hooks into the corners: in the middle of each side they sat partly over
    # the buttons. 4 mm wide, clear of the PCB's corners now it sits at the wall
    HOOK_W = 4.0
    HOOK_Y = (1.0 + HOOK_W / 2, IN_W - 1.0 - HOOK_W / 2)
    SEAT_LIP_T, SEAT_LIP_H = 1.2, 1.0               # lip thickness, height above the PCB's back face (stays under the bezel)

def box(x0, y0, z0, x1, y1, z1):
    return Manifold.cube([x1 - x0, y1 - y0, z1 - z0]).translate([x0, y0, z0])

def cyl(x, y, z0, z1, d, seg=48):
    return Manifold.cylinder(z1 - z0, d / 2, d / 2, seg).translate([x, y, z0])

def post(x, y, z0, z1):
    """Board post with a flared foot and a locating pin on top."""
    m = cyl(x, y, z0, z1, POST_D)
    m += Manifold.cylinder(min(FILLET, z1 - z0), POST_D / 2 + FILLET, POST_D / 2, 48).translate([x, y, z0])
    m += cyl(x, y, z1, z1 + 1.4, PIN_D)
    return m

def board_xy(bx, by):
    return BRD_X0 + bx, BRD_Y0 + by

# ---------------- base ----------------
base = box(-WALL, -WALL, -FLOOR, IN_L + WALL, IN_W + WALL, IN_H)
base -= box(0, 0, 0, IN_L, IN_W, IN_H + 1)
# divider ledges: thin shelves just above the cell on both long walls and
# the USB end, so the cell bay keeps the full inside width below them
LEDGE_Z0 = DIV_Z - 1.2
base += box(0, 0, LEDGE_Z0, CELL_BAY_L, LEDGE_W, DIV_Z)
base += box(0, IN_W - LEDGE_W, LEDGE_Z0, CELL_BAY_L, IN_W, DIV_Z)
base += box(0, 0, LEDGE_Z0, LEDGE_W, IN_W, DIV_Z)
base -= box(-0.1, IN_W / 2 - ROUTE / 2, LEDGE_Z0 - 0.1, LEDGE_W + 0.1, IN_W / 2 + ROUTE / 2, DIV_Z + 0.1)  # gap in the end shelf at the pass
# cross rib closing the cell bay (supports the divider's fourth edge)
base += box(CELL_BAY_L, 0, 0, CELL_BAY_L + RIB_T, IN_W, DIV_Z)
base -= box(CELL_BAY_L - 0.1, IN_W / 2 - ROUTE / 2, DIV_Z - ROUTE, CELL_BAY_L + RIB_T + 0.1, IN_W / 2 + ROUTE / 2, DIV_Z + 0.1)  # slot in the rib at the pass
# floor posts for the two board holes beyond the divider (HW-656; the S3 clips into the lid)
# far-end board posts: screw-fixed (M2 self-tapper), same top as the divider
# posts, which the test fits showed is where the board's underside really sits
if not S3:
    far_top = PCB_BOT - DIV_POST_DROP
    for fy in (IN_W / 2 - POST_PITCH / 2, IN_W / 2 + POST_PITCH / 2):
        base += cyl(FAR_POST_X, fy, 0, far_top, POST_D)
        base += Manifold.cylinder(FILLET, POST_D / 2 + FILLET, POST_D / 2, 48).translate([FAR_POST_X, fy, 0])
        base -= cyl(FAR_POST_X, fy, far_top - SCREW_DEPTH, far_top + 1, SCREW_PILOT)
    # end stop behind the board's far edge: pushing the USB plug in loads the
    # case floor here, not the posts
    sx0 = BRD_END_X + 0.3
    base += box(sx0, IN_W / 2 - 6, 0, sx0 + STOP_T, IN_W / 2 + 6, far_top + PCB_T + 1.0)

def s3_seat(along, depth, side, z0):
    """Seat block under the PCB's back face from z0, with a lip beside the PCB's
    edge (and beyond its far end, for the far seats)."""
    a0, a1 = S3_X0 + along[0], S3_X0 + along[1]
    e = IN_W / 2 + side * S3_PCB_W / 2                  # the PCB's edge
    yi, yo = e - side * depth, e + side * (SEAT_CLR + SEAT_LIP_T)
    zt = S3_PCB_BF + SEAT_LIP_H
    m = box(a0, min(yi, yo), z0, a1, max(yi, yo), S3_PCB_BF)
    m += box(a0, min(e + side * SEAT_CLR, yo), z0, a1, max(e + side * SEAT_CLR, yo), zt)    # side lip
    if along[1] >= S3_STOP_AT:                          # end lip beyond the far end
        xe = S3_X0 + S3_STOP_AT + SEAT_CLR
        m += box(xe, min(yi, yo), z0, xe + SEAT_LIP_T, max(yi, yo), zt)
    return m

if S3:
    for along, depth, side in S3_SEATS:
        if along[0] > 30:
            base += s3_seat(along, depth, side, 0)
# shunt board posts (M2 self-tapper), flared foot like the board posts, each
# joined to the nearer long wall by a full-height rib: a free-standing post
# snapped while the shunt board was being fitted (28 Dec 2026)
SHB_RIB_W = 3.0                         # rib thickness along the case
for hx, hy in SHB_HOLES:
    px, py = SHB_X0 + hy, SHB_Y0 + hx
    base += cyl(px, py, 0, SHB_BOT, SHB_POST_D)
    base += Manifold.cylinder(FILLET, SHB_POST_D / 2 + FILLET, SHB_POST_D / 2, 48).translate([px, py, 0])
    wy0, wy1 = (-0.01, py) if py < IN_W / 2 else (py, IN_W + 0.01)
    base += box(px - SHB_RIB_W / 2, wy0, 0, px + SHB_RIB_W / 2, wy1, SHB_BOT)
    base -= cyl(px, py, SHB_BOT - SCREW_DEPTH, SHB_BOT + 1, SCREW_PILOT)
# lid screw bosses
for x, y in BOSS_XY:
    base += cyl(x, y, 0, IN_H, BOSS_D)
    base -= cyl(x, y, IN_H - 10, IN_H + 1, PILOT_D)
# USB-C opening in the USB end wall
# open to the top edge: the lid closes it from above
base -= box(-WALL - 1, ucy - USB_W / 2, USB_ZC - USB_H / 2 - USB_DROP, 1, ucy + USB_W / 2, IN_H + 1)
# slots for the lid hooks, through the USB-end wall (bridged over the top when printed)
for hy in HOOK_Y:
    base -= box(-WALL - 1, hy - HOOK_W / 2 - HOOK_PLAY, BARB_BOT - HOOK_PLAY, 0.1, hy + HOOK_W / 2 + HOOK_PLAY, SLOT_TOP)
# lead notches in the far end wall
nx0, nx1 = NOTCH_X - NOTCH_W / 2, NOTCH_X + NOTCH_W / 2
base -= box(nx0, -WALL - 1, NOTCH_BOT, nx1, 1, IN_H + 1)               # front wall
base -= box(nx0, IN_W - 1, NOTCH_BOT, nx1, IN_W + WALL + 1, IN_H + 1)  # back wall
# switch hole in the far end wall
base -= Manifold.cylinder(WALL + 2, SW_D / 2, SW_D / 2, 48).rotate([0, 90, 0]).translate([IN_L - 1, SW_Y, SW_Z])

# ---------------- divider ----------------
divider = box(CLR, CLR, DIV_Z, CELL_BAY_L - CLR, IN_W - CLR, DIV_Z + DIV_T)
# 3 x 3 mm wire passes centred on each end of the divider
for x0 in (CLR - 0.1, CELL_BAY_L - CLR - ROUTE):
    divider -= box(x0, IN_W / 2 - ROUTE / 2, DIV_Z - 0.1, x0 + ROUTE + 0.1, IN_W / 2 + ROUTE / 2, DIV_Z + DIV_T + 0.1)
if S3:   # USB-end seats and side guides for the S3, on the divider
    for along, depth, side in S3_SEATS:
        if along[0] < 30:
            divider += s3_seat(along, depth, side, DIV_Z + DIV_T - 0.01)
    for (a0, a1), side in S3_GUIDES:
        e = IN_W / 2 + side * (S3_PCB_W / 2 + GUIDE_CLR)
        divider += box(S3_X0 + a0, min(e, e + side * GUIDE_T), DIV_Z + DIV_T - 0.01,
                       S3_X0 + a1, max(e, e + side * GUIDE_T), S3_PCB_BF + SEAT_LIP_H)
for y in ((IN_W / 2 - NEAR_PITCH / 2, IN_W / 2 + NEAR_PITCH / 2) if not S3 else ()):   # the S3 needs no standoffs
    x = NEAR_POST_X
    top = PCB_BOT - DIV_POST_DROP
    # trim the flared foot to the plate so it can't foul the case walls
    divider += post(x, y, DIV_Z + DIV_T, top) ^ box(CLR, CLR, DIV_Z, CELL_BAY_L - CLR, IN_W - CLR, top + 2)

# ---------------- lid ----------------
lid = box(-WALL, -WALL, IN_H, IN_L + WALL, IN_W + WALL, IN_H + TOP)
# locating skirt just inside the walls
sk = box(CLR, CLR, IN_H - SKIRT_H, IN_L - CLR, IN_W - CLR, IN_H)
sk -= box(CLR + SKIRT_T, CLR + SKIRT_T, IN_H - SKIRT_H - 1, IN_L - CLR - SKIRT_T, IN_W - CLR - SKIRT_T, IN_H + 1)
for x, y in BOSS_XY:                       # clear the screw bosses
    sk -= cyl(x, y, IN_H - SKIRT_H - 1, IN_H + 1, BOSS_D + 2 * CLR + 0.4)
sk -= box(nx0 - 1, -1, IN_H - SKIRT_H - 1, nx1 + 1, 3, IN_H + 1)          # clear the lead notches
sk -= box(-1, ucy - USB_W / 2 - 1, IN_H - SKIRT_H - 1, 3, ucy + USB_W / 2 + 1, IN_H + 1)  # clear the USB plug
sk -= box(nx0 - 1, IN_W - 3, IN_H - SKIRT_H - 1, nx1 + 1, IN_W + 1, IN_H + 1)
lid += sk
# notch in the lid's USB-end edge so the plug's plastic body clears the lid
lid -= box(-WALL - 1, ucy - USB_W / 2, IN_H - 1, 0.5, ucy + USB_W / 2, IN_H + TOP + 1)   # wall thickness only, clear of the BOOT tab
# display window, chamfered outwards
wx, wy = board_xy(WIN_CX, WIN_CY) if not S3 else (S3_X0 + S3_WIN_C[0], IN_W / 2 + S3_WIN_C[1])
win = CrossSection.square([WIN_L, WIN_W], center=True)
lid -= Manifold.extrude(win, TOP + 0.02, scale_top=[(WIN_L + 2 * TOP) / WIN_L, (WIN_W + 2 * TOP) / WIN_W]).translate([wx, wy, IN_H - 0.01])
# screw clearance holes with a countersink-style recess
for x, y in BOSS_XY:
    lid -= cyl(x, y, IN_H - 1, IN_H + TOP + 1, SCREW_CLR)
    lid -= Manifold.cylinder(1.2, SCREW_CLR / 2, 2.6, 48).translate([x, y, IN_H + TOP - 1.2 + 0.01])
# hold-down posts on the two label-end board holes
# (no hold-down posts: the board is screwed to the far posts)
# clamp tongues that drop into the lead notches
lid += box(nx0 + CLR, -WALL, NOTCH_BOT + CLAMP_GAP, nx1 - CLR, -CLR, IN_H)
lid += box(nx0 + CLR, IN_W + CLR, NOTCH_BOT + CLAMP_GAP, nx1 - CLR, IN_W + WALL, IN_H)
# hooks at the USB end (#24): tongue down from the skirt, barb into the wall slot
for hy in HOOK_Y:
    lid += box(CLR, hy - HOOK_W / 2, BARB_BOT, CLR + HOOK_T, hy + HOOK_W / 2, IN_H)
    lid += box(CLR - HOOK_BARB, hy - HOOK_W / 2, BARB_BOT, CLR, hy + HOOK_W / 2, BARB_TOP)
# button flex tabs: U-shaped slot, thinned tongue, nub over the button
def flex_tab(lid, bx, by, top, side, free=4.0, x0=None, nub_d=3.0, deep=False):
    """Tongue runs across the width: free end towards the nearer long wall
    (side -1 front, +1 back), hinge towards the middle. deep: also cut away
    anything below the tongue down past the skirt, so nothing fixed is left
    near the nub."""
    t_x0 = bx - TAB_W_ / 2 if x0 is None else x0
    t_x1 = t_x0 + TAB_W_
    if side < 0:
        t_y0 = max(by - free, CLR + SKIRT_T + 0.6); t_y1 = t_y0 + TAB_L; f0, f1 = t_y0 - TAB_SLOT, t_y0
    else:
        t_y1 = min(by + free, IN_W - CLR - SKIRT_T - 0.6); t_y0 = t_y1 - TAB_L; f0, f1 = t_y1, t_y1 + TAB_SLOT
    zlo, zhi = (IN_H - SKIRT_H - 1 if deep else IN_H - 1), IN_H + TOP + 1
    s0, s1 = min(t_y0, f0), max(t_y1, f1)
    lid -= box(t_x0 - TAB_SLOT, s0, zlo, t_x0, s1, zhi)                   # USB-end slot
    lid -= box(t_x1, s0, zlo, t_x1 + TAB_SLOT, s1, zhi)                   # window-side slot
    lid -= box(t_x0 - TAB_SLOT, f0, zlo, t_x1 + TAB_SLOT, f1, zhi)        # free end
    lid -= box(t_x0, t_y0, zlo, t_x1, t_y1, IN_H + TAB_THIN)              # thin the tongue from below, top stays flush
    lid += cyl(bx, by, top + 0.4, IN_H + TAB_THIN + 0.01, nub_d)          # nub
    return lid

if not S3:
    bx, by = board_xy(BOOT_X, BOOT_Y)
    lid = flex_tab(lid, bx, by, BOOT_TOP, -1)
else:
    for _, ax, cy in S3_BTN:
        lid = flex_tab(lid, S3_X0 + ax, IN_W / 2 + cy, S3_BTN_TOP, 1 if cy > 0 else -1,
                       free=S3_TAB_FREE, x0=S3_TAB_X0, nub_d=S3_NUB_D, deep=True)

# ---------------- export (each part placed flat for printing) ----------------
os.makedirs(OUT, exist_ok=True)
def export(m, name, flip=False):
    name = os.path.join(OUT, name)
    mesh = m.to_mesh()
    t = trimesh.Trimesh(vertices=np.asarray(mesh.vert_properties)[:, :3], faces=np.asarray(mesh.tri_verts))
    if flip:
        t.apply_transform(trimesh.transformations.rotation_matrix(np.pi, [1, 0, 0]))
    t.apply_translation(-t.bounds[0])
    t.export(name)
    print(f"{name}: {t.extents.round(1)} mm, watertight={t.is_watertight}, {len(t.faces)} faces")

export(base, "base.stl")
export(lid, "lid.stl", flip=True)      # print top face down
export(divider, "divider.stl")
# USB-C cap: a plate over the opening in the USB end with a plug that pushes
# into it, through the base wall and the lid's notch. The plug is hollow, so it
# clears a socket that reaches into the wall (the T-Display-S3's), and has
# small ribs on its sides for a push fit. A hole in the plate below takes a cord.
CAP_CLR = 0.15                          # plug to opening, each side
CAP_RIB = 0.25                          # ribs stand this far proud: 0.1 mm interference
CAP_PLATE_T, CAP_MARGIN = 1.6, 1.5      # plate thickness, overlap past the opening
CAP_CORD_D = 2.2                        # cord hole
USB_SHELL_W, USB_SHELL_H = 8.94, 3.26   # USB-C receptacle shell, for the pocket
cap_z0 = USB_ZC - USB_H / 2 - USB_DROP  # bottom of the opening
cap_z1 = IN_H + TOP                     # the opening runs up through the lid's notch
cy0, cy1 = ucy - USB_W / 2, ucy + USB_W / 2
plate = box(-WALL - CAP_PLATE_T, cy0 - CAP_MARGIN, cap_z0 - CAP_MARGIN - 3.0, -WALL, cy1 + CAP_MARGIN, cap_z1)
plug = box(-WALL - 0.01, cy0 + CAP_CLR, cap_z0 + CAP_CLR, -0.1, cy1 - CAP_CLR, cap_z1)
for zr in (cap_z0 + 2.0, (cap_z0 + cap_z1) / 2, cap_z1 - 2.0):      # crush ribs on both sides
    for yr in (cy0 + CAP_CLR - CAP_RIB, cy1 - CAP_CLR):
        plug += box(-WALL + 0.3, yr, zr - 0.5, -0.1, yr + CAP_RIB, zr + 0.5)
plug -= box(-WALL + 0.0, ucy - USB_SHELL_W / 2 - 0.4, USB_ZC - USB_SHELL_H / 2 - 0.4,
            1.0, ucy + USB_SHELL_W / 2 + 0.4, USB_ZC + USB_SHELL_H / 2 + 0.4)
usb_cap = plate + plug
usb_cap -= Manifold.cylinder(CAP_PLATE_T + 2, CAP_CORD_D / 2, CAP_CORD_D / 2, 32).rotate([0, 90, 0]).translate(
    [-WALL - CAP_PLATE_T - 1, ucy, cap_z0 - CAP_MARGIN - 1.6])
# printed plate down: the outer face on the bed, plug upwards
export(usb_cap.rotate([0, -90, 0]), "usb-cap-s3.stl" if S3 else "usb-cap-hw656.stl")
# short test pieces of the USB end, to check the lid hooks before printing the whole case
TEST_L = 14.0
cut = box(-WALL - 1, -WALL - 1, -FLOOR - 1, TEST_L, IN_W + WALL + 1, IN_H + TOP + 1)
export(base ^ cut, "test-usb-end-base.stl")
export(lid ^ cut, "test-usb-end-lid.stl", flip=True)
