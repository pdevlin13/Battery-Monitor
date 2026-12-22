"""Builds the 3D case viewer: the printed parts plus models of the ESP32
board and the shunt board stack in place, in one self-contained HTML page (three.js from a CDN).

    python hardware/enclosure/viewer/build_viewer.py

    CASE_BOARD=t-display-s3 python hardware/enclosure/viewer/build_viewer.py

Writes hardware/enclosure/viewer/viewer.html, or viewer-t-display-s3.html for
the S3 (not kept in git: it embeds the
STLs, so it's large). Open it in a browser, or publish it as a page.
The model comes from model.py, which runs case.py in a temporary folder, so the
STLs in hardware/enclosure/ are left alone. Needs: pip install manifold3d trimesh numpy
"""
import base64, json, os, sys
from pathlib import Path
import numpy as np, trimesh

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from model import BOARD, meshes, x0, y0, z0, L, W, T, wx, wy, DL, DW

def tm(m):
    m = m.to_mesh(); t = trimesh.Trimesh(np.asarray(m.vert_properties)[:, :3], np.asarray(m.tri_verts))
    t.apply_translation([2, 2, 2]); return t

out = {}
for name, m in meshes.items():
    t = tm(m); out[name] = base64.b64encode(t.export(file_type='stl')).decode()

print({k: len(v)//1024 for k, v in out.items()}, 'KB')
print('board x', x0, '..', x0 + L, ' y', y0, '..', y0 + W, ' z', z0, '..', z0 + T, ' window centre', wx, wy)
print('display x', max(wx - DL/2, x0 + 6), min(wx + DL/2, x0 + L - 1))

html = (HERE / "viewer_template.html").read_text(encoding="utf-8")
if BOARD == "t-display-s3":
    # the page's text for the S3 version
    S3_TEXT = {
        "<title>Battery monitor case</title>": "<title>Battery monitor case (T-Display-S3)</title>",
        "<h1>Battery monitor case</h1>": "<h1>Battery monitor case (T-Display-S3)</h1>",
        "PETG enclosure: base, lid and 1&nbsp;mm cell divider, with the shunt board stack. Lid hooks at the USB end and shunt board posts are new and not yet test-fitted.":
            "Version for the LilyGO T-Display-S3: the board sits on four corner seats and the lid holds it down. Fourth draft: base and divider as test-fitted, lid not yet printed.",
        "lid shown see-through, ESP32 board in place": "lid shown see-through, T-Display-S3 in place",
        "switch hole, board posts, two M2 posts for the shunt board": "switch hole, two corner seats for the S3, two M2 posts for the shunt board",
        "<b>Lid</b> · display window, BOOT flex tab (flush with the top) with nub,": "<b>Lid</b> · display window, flex tabs over BOOT and IO14,",
        "<b>Divider 58 × 36.6 × 1 mm</b> · two board standoffs at the USB end, 3 × 3 mm wire pass at each end":
            "<b>Divider 58 × 36.6 × 1 mm</b> · two corner seats for the S3&rsquo;s USB end, plate 0.8 mm lower than on the HW-656 case, 3 × 3 mm wire pass at each end; 3.9 mm clear under the board",
        "<b>ESP32 board 63.7 × 31.5 mm</b> (reference only, not printed) · far end 66 mm from the USB-end wall, 2 mm holes at 4 mm (28.4 mm apart) and 62.2 mm (26.6 mm apart) · display outline approximate":
            "<b>T-Display-S3, PCB 61 × 25.8 mm</b> (reference only, not printed) · display up under the window, on four corner seats with low lips at the PCB edges and side guides on the divider, held down by the lid · clear bezel shown as a block · active area assumed centred on the panel",
    }
    for a, b in S3_TEXT.items():
        assert a in html, a
        html = html.replace(a, b)
name = "viewer.html" if BOARD == "hw656" else f"viewer-{BOARD}.html"
html = html.replace("__STL_JSON__", json.dumps(out))
(HERE / name).write_text(html, encoding="utf-8")
print("wrote", HERE / name)
