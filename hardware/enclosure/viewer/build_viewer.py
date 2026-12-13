"""Builds the 3D case viewer: the printed parts plus models of the ESP32
board and the shunt board stack in place, in one self-contained HTML page (three.js from a CDN).

    python hardware/enclosure/viewer/build_viewer.py

Writes hardware/enclosure/viewer/viewer.html (not kept in git: it embeds the
STLs, so it's large). Open it in a browser, or publish it as a page.
Runs case.py in a temporary folder, so the STLs in hardware/enclosure/ are
left alone. Needs: pip install manifold3d trimesh numpy
"""
import base64, json, os, runpy, shutil, tempfile
from pathlib import Path
import numpy as np, trimesh

HERE = Path(__file__).resolve().parent
CASE = HERE.parent / "case.py"
tmp = tempfile.mkdtemp()
shutil.copy(CASE, tmp)
os.chdir(tmp)
ns = runpy.run_path("case.py")
g = lambda k: ns[k]
box, cyl = ns["box"], ns["cyl"]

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

# ---- shunt board stack (display view only): shunt board on top, INA226 below ----
from manifold3d import CrossSection, Manifold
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
print('switch to module gap:', round(SX0 + SL - (IL - bd - g('SW_LUGS')), 2) * -1, 'mm,  switch ∩ base:', round((sw ^ ns['base']).volume(), 3))
print('shunt stack ∩ base:', round((shunt ^ ns['base']).volume() + (ina ^ ns['base']).volume(), 3), 'mm3,  ∩ lid:', round((shunt ^ ns['lid']).volume(), 3))

def tm(m):
    m = m.to_mesh(); t = trimesh.Trimesh(np.asarray(m.vert_properties)[:, :3], np.asarray(m.tri_verts))
    t.apply_translation([2, 2, 2]); return t

out = {}
meshes = {k: ns[k] for k in ['base', 'lid', 'divider']}
meshes.update(pcb=pcb, disp=disp, act=act, usb=usb, shunt=shunt, ina=ina, sw=sw)
for name, m in meshes.items():
    t = tm(m); out[name] = base64.b64encode(t.export(file_type='stl')).decode()

print({k: len(v)//1024 for k, v in out.items()}, 'KB')
print('board x', x0, '..', x0 + L, ' y', y0, '..', y0 + W, ' z', z0, '..', z0 + T, ' window centre', wx, wy)
print('display x', max(wx - DL/2, x0 + 6), min(wx + DL/2, x0 + L - 1))

html = (HERE / "viewer_template.html").read_text(encoding="utf-8").replace("__STL_JSON__", json.dumps(out))
(HERE / "viewer.html").write_text(html, encoding="utf-8")
shutil.rmtree(tmp, ignore_errors=True)
print("wrote", HERE / "viewer.html")
