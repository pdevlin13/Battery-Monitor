"""Model of the assembled case for the viewer and the exploded drawing: the
printed parts from case.py plus reference models of the ESP32 board, the shunt
board stack and the power switch (not printed).

    from model import ns, meshes

The board is chosen by the CASE_BOARD environment variable: hw656 (default)
or t-display-s3, as for case.py. Runs case.py in a temporary folder, so the STLs in hardware/enclosure/ are left
alone. Coordinates as in case.py (inside of the base, origin at the inside floor
corner at the USB end).
"""
import os, runpy, shutil, sys, tempfile
from pathlib import Path
from manifold3d import CrossSection, Manifold

BOARD = os.environ.get("CASE_BOARD", "hw656")
HERE = Path(__file__).resolve().parent
CASE = HERE.parent / "case.py"
tmp = tempfile.mkdtemp()
shutil.copy(CASE, tmp)
_cwd = os.getcwd()
os.chdir(tmp)
_argv = sys.argv
sys.argv = ["case.py", BOARD]
try:
    ns = runpy.run_path("case.py")
finally:
    sys.argv = _argv
    os.chdir(_cwd)
    shutil.rmtree(tmp, ignore_errors=True)
g = lambda k: ns[k]
box, cyl = ns["box"], ns["cyl"]

if BOARD == "hw656":
    # ---- ESP32 board (display view only, not printed) ----
    # 31.5 x 63.7 mm, far end 66 mm from the inside of the USB-end wall,
    # holes 2 mm on the post centres (4.0 and 62.2 mm, 26.6 mm across)
    L, W, T = 63.7, 31.5, g('PCB_T')
    x0 = g('BRD_END_X') - L; y0 = (g('IN_W') - W) / 2; z0 = g('PCB_BOT') - g('DIV_POST_DROP')   # board sits on the posts (screwed down)
    pcb = box(x0, y0, z0, x0 + L, y0 + W, z0 + T)
    for x, pp in ((g('NEAR_POST_X'), g('NEAR_PITCH')), (g('FAR_POST_X'), g('POST_PITCH'))):
        for y in (g('IN_W') / 2 - pp / 2, g('IN_W') / 2 + pp / 2):
            pcb -= cyl(x, y, z0 - 1, z0 + T + 1, g('HOLE_D'))
    # display module under the lid window (approximate outline), top flush with the inside of the lid
    wx, wy = g('board_xy')(g('WIN_CX'), g('WIN_CY'))
    DL, DW = 50.0, 27.0
    disp = box(max(wx - DL / 2, x0 + 6), wy - DW / 2, z0 + T, min(wx + DL / 2, x0 + L - 1), wy + DW / 2, g('IN_H') - 0.05)
    act = box(wx - 21.4, wy - 11.4, g('IN_H') - 0.1, wx + 21.4, wy + 11.4, g('IN_H') - 0.04)  # 170x320 active area
    # USB-C receptacle, sticking out ~1.3 mm past the board edge
    uy = y0 + W / 2
    usb = box(x0 - 1.3, uy - 4.5, z0 + T, x0 + 6.2, uy + 4.5, z0 + T + 3.2)
else:
    # ---- LilyGO T-Display-S3 (display view only, not printed), from case.py's S3_* settings ----
    X0, cy = g('S3_X0'), g('IN_W') / 2
    L, W, T = g('S3_PCB_L'), g('S3_PCB_W'), g('S3_PCB_T')
    x0, y0, z0 = X0, cy - W / 2, g('S3_PCB_BF')
    pcb = box(x0, y0, z0, x0 + L, y0 + W, z0 + T)
    pcb += box(x0 + 0.3, y0 + 0.3, z0 + T, x0 + L - 0.3, y0 + W - 0.3, g('S3_DISP_TOP') - g('S3_DISP_T'))   # clear bezel (stand-in)
    pcb += box(x0 + 0.2, cy - 3.6, z0 - g('S3_PARTS_H'), x0 + 5.5, cy + 3.4, z0)          # battery socket (back)
    pcb += box(x0 + 0.2, cy + 5.3, z0 - 2.8, x0 + 5.9, cy + 11.6, z0)                    # 4-pin socket (back)
    for _, ax, ay in g('S3_BTN'):                                                         # BOOT and IO14 (display side)
        pcb += box(X0 + ax - 1.7, cy + ay - 2.1, z0 + T, X0 + ax + 1.7, cy + ay + 2.1, g('S3_BTN_TOP'))
    wx, wy = X0 + g('S3_WIN_C')[0], cy + g('S3_WIN_C')[1]
    DL, DW = g('S3_DISP_X1') - g('S3_DISP_X0'), g('S3_DISP_W')
    disp = box(X0 + g('S3_DISP_X0'), cy - DW / 2, g('S3_DISP_TOP') - g('S3_DISP_T'), X0 + g('S3_DISP_X1'), cy + DW / 2, g('S3_DISP_TOP'))
    act = box(wx - 21.36, wy - 11.35, g('S3_DISP_TOP') - 0.06, wx + 21.36, wy + 11.35, g('S3_DISP_TOP'))   # 170x320 active area, assumed centred
    usb = box(X0 - g('S3_USB_OUT'), g('ucy') - 4.5, z0 + T, X0 + 7.2, g('ucy') + 4.5, z0 + T + 3.16)

# ---- shunt board stack (display view only): shunt board on top, INA226 below ----
SX0, SY0, SW, SL = g('SHB_X0'), g('SHB_Y0'), g('SHB_W'), g('SHB_L')
CH = 6.0                                 # far corners chamfered, as in make_shunt_board.py
outline = [(0, 0), (SL - CH, 0), (SL, CH), (SL, SW - CH), (SL - CH, SW), (0, SW)]   # x along, y across
shunt = Manifold.extrude(CrossSection([outline]), g('SHB_T')).translate([SX0, SY0, g('SHB_BOT')])
for hx, hy in g('SHB_HOLES'):
    shunt -= cyl(SX0 + hy, SY0 + hx, g('SHB_BOT') - 1, g('SHB_TOP') + 1, 2.4)
# the two shunt resistors and the 10 ohm pair, roughly where make_shunt_board.py puts them
parts = box(SX0 + 5.6, SY0 + 13.0, g('SHB_TOP'), SX0 + 13.4, SY0 + 19.0, g('SHB_TOP') + 0.6)
for rx in (14.6, 17.4):
    parts += Manifold.cylinder(6.3, 1.25, 1.25, 24).rotate([0, 90, 0]).translate([SX0 + 9.0, SY0 + rx, g('SHB_TOP') + 1.25])
shunt += parts
MW, ML = 20.5, 19.4
mt = g('SHB_BOT') - g('SHB_SPACER')
ina = box(SX0 + SL - ML, SY0 + (SW - MW) / 2, mt - 1.6, SX0 + SL, SY0 + (SW + MW) / 2, mt)
hole_x = SX0 + SL - 3.0
for y in (SY0 + SW / 2 - 7.35, SY0 + SW / 2 + 7.35):
    ina -= cyl(hole_x, y, mt - 2, mt + 1, 3.0)
    ina += cyl(hole_x, y, mt, g('SHB_BOT'), 5.0) - cyl(hole_x, y, mt - 1, g('SHB_BOT') + 1, 3.2)   # nylon spacers
ina += box(SX0 + SL - ML / 2 - 1.5, SY0 + SW / 2 - 1.5, mt, SX0 + SL - ML / 2 + 1.5, SY0 + SW / 2 + 1.5, mt + 1.0)  # the INA226 chip
# the power switch (CESFONJER mini toggle), body against the inside of the far end wall
bw, bh, bd = g('SW_BODY'); IL, sy, sz = g('IN_L'), g('SW_Y'), g('SW_Z')
sw = box(IL - bd, sy - bw / 2, sz - bh / 2, IL, sy + bw / 2, sz + bh / 2)
for dy in (-4.7, 0, 4.7):
    sw += box(IL - bd - g('SW_LUGS'), sy + dy - 1, sz - 0.25, IL - bd, sy + dy + 1, sz + 0.25)
# M6 bushing through the end wall, outer nut, and the lever (horizontal, out of the far end)
sw += Manifold.cylinder(8.8, 3.0, 3.0, 32).rotate([0, 90, 0]).translate([IL, sy, sz])
sw += Manifold.cylinder(1.6, 5.0, 5.0, 6).rotate([0, 90, 0]).translate([IL + g('WALL'), sy, sz])
sw += Manifold.cylinder(10.6, 1.5, 1.1, 24).rotate([0, 90, 0]).translate([IL + 8.8, sy, sz])
print('switch body to module gap:', round(SX0 + SL - (IL - bd - g('SW_LUGS')), 2) * -1, 'mm,  switch ∩ base:', round((sw ^ ns['base']).volume(), 3))
print('shunt stack ∩ base:', round((shunt ^ ns['base']).volume() + (ina ^ ns['base']).volume(), 3), 'mm3,  ∩ lid:', round((shunt ^ ns['lid']).volume(), 3))

meshes = {k: ns[k] for k in ['base', 'lid', 'divider']}
meshes.update(pcb=pcb, disp=disp, act=act, usb=usb, shunt=shunt, ina=ina, sw=sw)
