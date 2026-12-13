"""Builds the 3D case viewer: the printed parts plus a model of the ESP32
board in place, in one self-contained HTML page (three.js from a CDN).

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

def tm(m):
    m = m.to_mesh(); t = trimesh.Trimesh(np.asarray(m.vert_properties)[:, :3], np.asarray(m.tri_verts))
    t.apply_translation([2, 2, 2]); return t

out = {}
meshes = {k: ns[k] for k in ['base', 'lid', 'divider']}
meshes.update(pcb=pcb, disp=disp, act=act, usb=usb)
for name, m in meshes.items():
    t = tm(m); out[name] = base64.b64encode(t.export(file_type='stl')).decode()

print({k: len(v)//1024 for k, v in out.items()}, 'KB')
print('board x', x0, '..', x0 + L, ' y', y0, '..', y0 + W, ' z', z0, '..', z0 + T, ' window centre', wx, wy)
print('display x', max(wx - DL/2, x0 + 6), min(wx + DL/2, x0 + L - 1))

html = (HERE / "viewer_template.html").read_text(encoding="utf-8").replace("__STL_JSON__", json.dumps(out))
(HERE / "viewer.html").write_text(html, encoding="utf-8")
shutil.rmtree(tmp, ignore_errors=True)
print("wrote", HERE / "viewer.html")
