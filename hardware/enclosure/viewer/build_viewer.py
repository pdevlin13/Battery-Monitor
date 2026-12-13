"""Builds the 3D case viewer: the printed parts plus models of the ESP32
board and the shunt board stack in place, in one self-contained HTML page (three.js from a CDN).

    python hardware/enclosure/viewer/build_viewer.py

Writes hardware/enclosure/viewer/viewer.html (not kept in git: it embeds the
STLs, so it's large). Open it in a browser, or publish it as a page.
The model comes from model.py, which runs case.py in a temporary folder, so the
STLs in hardware/enclosure/ are left alone. Needs: pip install manifold3d trimesh numpy
"""
import base64, json, sys
from pathlib import Path
import numpy as np, trimesh

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from model import meshes, x0, y0, z0, L, W, T, wx, wy, DL, DW

def tm(m):
    m = m.to_mesh(); t = trimesh.Trimesh(np.asarray(m.vert_properties)[:, :3], np.asarray(m.tri_verts))
    t.apply_translation([2, 2, 2]); return t

out = {}
for name, m in meshes.items():
    t = tm(m); out[name] = base64.b64encode(t.export(file_type='stl')).decode()

print({k: len(v)//1024 for k, v in out.items()}, 'KB')
print('board x', x0, '..', x0 + L, ' y', y0, '..', y0 + W, ' z', z0, '..', z0 + T, ' window centre', wx, wy)
print('display x', max(wx - DL/2, x0 + 6), min(wx + DL/2, x0 + L - 1))

html = (HERE / "viewer_template.html").read_text(encoding="utf-8").replace("__STL_JSON__", json.dumps(out))
(HERE / "viewer.html").write_text(html, encoding="utf-8")
print("wrote", HERE / "viewer.html")
