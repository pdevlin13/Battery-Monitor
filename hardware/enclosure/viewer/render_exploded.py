"""Draws the labelled exploded view of the case for the docs.

    python hardware/enclosure/viewer/render_exploded.py

Writes docs/diagrams/enclosure-exploded.png from the same model as the 3D
viewer (model.py), so it follows any change to case.py: rerun it after
regenerating the STLs. Plain software rendering (orthographic, z-buffer, flat
shading, outlined edges), no GPU or browser needed.
Needs: pip install manifold3d numpy opencv-python-headless pillow
"""
import sys
from pathlib import Path
import cv2
import numpy as np
from PIL import Image, ImageDraw, ImageFont

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import model                                    # noqa: E402
from model import ns, meshes, box               # noqa: E402

OUT = HERE.parents[2] / "docs" / "diagrams" / "enclosure-exploded.png"
g = ns.get

# ---------------- parts, colours and how far each is lifted out ----------------
# the LiPo cell isn't in the viewer: a plain block in its bay, for the drawing
cell = box(1.25, 2.0, 1.0, 57.25, 35.0, 10.0)
IL = g("IN_L")
PARTS = [  # name, manifold, colour, offset (x, y, z) in mm
    ("base", meshes["base"], "#8fa3bf", (0, 0, 0)),
    ("cell", cell, "#c9ccd1", (0, 0, 28)),
    ("divider", meshes["divider"], "#6cc28f", (0, 0, 40)),
    ("pcb", meshes["pcb"], "#1d3f7a", (0, 0, 56)),
    ("disp", meshes["disp"], "#24282f", (0, 0, 56)),
    ("usb", meshes["usb"], "#c8ccd2", (0, 0, 56)),
    ("shunt", meshes["shunt"], "#2f7d4a", (0, 0, 30)),
    ("ina", meshes["ina"], "#2a5bd7", (0, 0, 30)),
    ("sw", meshes["sw"], "#4a4f57", (0, 0, 0)),        # in place: body inside, lever out of the far end wall
    ("lid", meshes["lid"], "#e8742a", (0, 0, 84)),
]
OFF = {n: np.array(o, float) for n, _, _, o in PARTS}

# Labels: text, part it belongs to, anchor point on that part (case coordinates, before lifting)
bx, by = g("board_xy")(g("BOOT_X"), g("BOOT_Y"))
wx, wy = g("board_xy")(g("WIN_CX"), g("WIN_CY"))
nx = g("NOTCH_X")
LABELS = [
    ("Lid", "lid", (60, 30, g("IN_H") + 2)),
    ("BOOT button tab", "lid", (bx, by + 3, g("IN_H") + 2)),
    ("Display window", "lid", (wx - 10, wy - g("WIN_W") / 2 - 1.5, g("IN_H") + 2)),
    ("Lid hooks", "lid", (g("CLR") - g("HOOK_BARB"), 6.5, g("BARB_BOT") + 0.6)),
    ("Lead clamp tongue", "lid", (nx, -g("WALL"), g("NOTCH_BOT") + g("CLAMP_GAP") + 1.2)),
    ("Lid screw holes", "lid", (IL - 2.8, 2.8, g("IN_H") + 2)),
    ("ESP32 board and display", "disp", (wx - 15, wy - 8, g("IN_H") - 0.1)),
    ("USB-C socket", "usb", (1.0, 18.5, 20.5)),
    ("Divider", "divider", (40, 6, g("DIV_Z") + 1)),
    ("Board standoffs", "divider", (4 - 2.7, 4.3, 15.0)),
    ("LiPo cell", "cell", (30, 2.0, 7)),
    ("Shunt board", "shunt", (75, 6, g("SHB_TOP"))),
    ("INA226 module", "ina", (82, 8.25, 7.0)),
    ("Power switch", "sw", (IL - 4.5, 21.5, g("SW_Z") + g("SW_BODY")[1] / 2)),
    ("USB-C opening", "base", (-2, 18.5 - 6.25, 21)),
    ("Lid hook slots", "base", (-2, 6.5, 19.8)),
    ("Lead notch", "base", (nx, -1.0, g("NOTCH_BOT"))),
    ("Cell bay", "base", (40, 33, 0.05)),
    ("Shunt board posts", "base", (85.8, 31.6, 12.9)),
    ("Lid screw bosses", "base", (IL - 2.8, 2.8, g("IN_H"))),
]

# ---------------- view ----------------
AZ, EL = np.radians(-122), np.radians(34)   # camera from the front-left, above: USB end and front wall in view
d = np.array([np.cos(EL) * np.cos(AZ), np.cos(EL) * np.sin(AZ), np.sin(EL)])   # towards the camera
right = np.cross([0, 0, 1], d); right /= np.linalg.norm(right)
up = np.cross(d, right)
LIGHT = np.array([-0.35, -0.75, 0.9]); LIGHT /= np.linalg.norm(LIGHT)

SS = 2                     # supersampling
PX = 9.0 * SS              # pixels per mm
W_IMG, H_IMG = 2000, 1500  # final size
MARGIN_L, MARGIN_R = 330, 330


def tris(m, off):
    me = m.to_mesh()
    v = np.asarray(me.vert_properties)[:, :3] + off
    f = np.asarray(me.tri_verts)
    return v[f]


all_t, all_c, all_id = [], [], []
for i, (name, m, col, off) in enumerate(PARTS):
    t = tris(m, OFF[name]); all_t.append(t)
    rgb = np.array([int(col[k:k + 2], 16) for k in (1, 3, 5)], float)
    n = np.cross(t[:, 1] - t[:, 0], t[:, 2] - t[:, 0])
    n /= np.linalg.norm(n, axis=1, keepdims=True) + 1e-12
    shade = 0.52 + 0.48 * np.clip(n @ LIGHT, 0, 1) + 0.08 * np.clip(n @ d, 0, 1)
    all_c.append(np.clip(rgb[None] * shade[:, None], 0, 255))
    all_id.append(np.full(len(t), i))
T = np.concatenate(all_t); C = np.concatenate(all_c); PID = np.concatenate(all_id)
N = np.cross(T[:, 1] - T[:, 0], T[:, 2] - T[:, 0]); N /= np.linalg.norm(N, axis=1, keepdims=True) + 1e-12


def project(p):
    p = np.asarray(p, float)
    return np.stack([p @ right, -(p @ up), p @ d], -1)


P = project(T)
lo = P[..., :2].reshape(-1, 2).min(0); hi = P[..., :2].reshape(-1, 2).max(0)
draw_w = (W_IMG - MARGIN_L - MARGIN_R) * SS; draw_h = (H_IMG - 120) * SS
scale = min(draw_w / (hi[0] - lo[0]), draw_h / (hi[1] - lo[1]))
ox = MARGIN_L * SS + (draw_w - (hi[0] - lo[0]) * scale) / 2 - lo[0] * scale
oy = 60 * SS + (draw_h - (hi[1] - lo[1]) * scale) / 2 - lo[1] * scale


def to_px(p):
    q = project(p)
    return np.stack([q[..., 0] * scale + ox, q[..., 1] * scale + oy, q[..., 2]], -1)


S = to_px(T)
HS, WS = H_IMG * SS, W_IMG * SS
zbuf = np.full((HS, WS), -np.inf, np.float32)
img = np.full((HS, WS, 3), 255, np.float32)
fid = np.full((HS, WS), -1, np.int32)

for k in range(len(S)):
    if N[k] @ d <= 0:      # back face
        continue
    a, b, c = S[k]
    x0, x1 = int(max(np.floor(min(a[0], b[0], c[0])), 0)), int(min(np.ceil(max(a[0], b[0], c[0])), WS - 1))
    y0, y1 = int(max(np.floor(min(a[1], b[1], c[1])), 0)), int(min(np.ceil(max(a[1], b[1], c[1])), HS - 1))
    if x1 < x0 or y1 < y0:
        continue
    xs, ys = np.meshgrid(np.arange(x0, x1 + 1) + 0.5, np.arange(y0, y1 + 1) + 0.5)
    den = (b[1] - c[1]) * (a[0] - c[0]) + (c[0] - b[0]) * (a[1] - c[1])
    if abs(den) < 1e-9:
        continue
    l1 = ((b[1] - c[1]) * (xs - c[0]) + (c[0] - b[0]) * (ys - c[1])) / den
    l2 = ((c[1] - a[1]) * (xs - c[0]) + (a[0] - c[0]) * (ys - c[1])) / den
    l3 = 1 - l1 - l2
    inside = (l1 >= -1e-6) & (l2 >= -1e-6) & (l3 >= -1e-6)
    z = l1 * a[2] + l2 * b[2] + l3 * c[2]
    zb = zbuf[y0:y1 + 1, x0:x1 + 1]
    win = inside & (z > zb + 1e-4)
    zb[win] = z[win]
    img[y0:y1 + 1, x0:x1 + 1][win] = C[k]
    fid[y0:y1 + 1, x0:x1 + 1][win] = k

# outlines: where the part changes, the depth jumps, or the surface turns a corner
pid = np.where(fid >= 0, PID[np.maximum(fid, 0)], -1)
nrm = np.where(fid[..., None] >= 0, N[np.maximum(fid, 0)], 0)
edge = np.zeros((HS, WS), bool)
zf = np.where(np.isfinite(zbuf), zbuf, -1e4)
for dy, dx in ((0, 1), (1, 0)):
    a_p, b_p = pid[:HS - dy, :WS - dx], pid[dy:, dx:]
    a_z, b_z = zf[:HS - dy, :WS - dx], zf[dy:, dx:]
    a_n, b_n = nrm[:HS - dy, :WS - dx], nrm[dy:, dx:]
    both = (a_p >= 0) & (b_p >= 0)
    e = (a_p != b_p) | (both & ((np.abs(a_z - b_z) > 1.5) | ((a_n * b_n).sum(-1) < 0.9)))
    edge[:HS - dy, :WS - dx] |= e
edge = cv2.dilate(edge.astype(np.uint8), np.ones((2, 2), np.uint8)).astype(bool)
img[edge] = img[edge] * 0.25 + np.array([20, 24, 30]) * 0.75

im = cv2.resize(img.astype(np.uint8), (W_IMG, H_IMG), interpolation=cv2.INTER_AREA)
pil = Image.fromarray(im)
dr = ImageDraw.Draw(pil)
FONT_DIR = Path("/usr/share/fonts/opentype/inter")
try:
    f_lab = ImageFont.truetype(str(FONT_DIR / "Inter-Medium.otf"), 24)
    f_title = ImageFont.truetype(str(FONT_DIR / "Inter-SemiBold.otf"), 34)
    f_note = ImageFont.truetype(str(FONT_DIR / "Inter-Regular.otf"), 20)
except OSError:
    f_lab = f_title = f_note = ImageFont.load_default()

# anchors in final pixels; keep only those whose point is visible (not hidden behind another part)
items = []
for text, part, p in LABELS:
    q = to_px(np.array(p, float) + OFF[part])
    x, y = q[0] / SS, q[1] / SS
    zi = zbuf[int(np.clip(q[1], 0, HS - 1)), int(np.clip(q[0], 0, WS - 1))]
    if q[2] < zi - 1.0:
        print("hidden anchor:", text)
    items.append([text, x, y])

INK = (27, 31, 36)
cx = np.mean([it[1] for it in items])
left = sorted([it for it in items if it[1] < cx], key=lambda it: it[2])
rightl = sorted([it for it in items if it[1] >= cx], key=lambda it: it[2])


def spread(col, top=70, bot=H_IMG - 60, gap=40):
    ys = [it[2] for it in col]
    for i in range(1, len(ys)):          # push down
        ys[i] = max(ys[i], ys[i - 1] + gap)
    over = ys[-1] - bot if ys else 0
    if over > 0:                          # then pull back up from the bottom
        ys[-1] -= over
        for i in range(len(ys) - 2, -1, -1):
            ys[i] = min(ys[i], ys[i + 1] - gap)
    for i in range(len(ys)):
        ys[i] = max(ys[i], top + i * gap)
    return ys


for col, side in ((left, "L"), (rightl, "R")):
    ys = spread(col)
    for (text, x, y), ty in zip(col, ys):
        tw = dr.textlength(text, font=f_lab)
        if side == "L":
            tx = 40; ex = tx + tw + 12
        else:
            tx = W_IMG - 40 - tw; ex = tx - 12
        elbow = ex + (40 if side == "L" else -40)
        dr.line([(ex, ty), (elbow, ty), (x, y)], fill=INK, width=2)
        dr.ellipse([x - 5, y - 5, x + 5, y + 5], fill=INK, outline=(255, 255, 255), width=2)
        dr.text((tx, ty), text, font=f_lab, fill=INK, anchor="lm")

dr.text((40, 24), "Battery monitor case, exploded", font=f_title, fill=INK, anchor="lt")
note = (f"Inside {g('IN_L'):.0f} × {g('IN_W'):.0f} × {g('IN_H')} mm, outside {g('IN_L') + 4:.0f} × {g('IN_W') + 4:.0f} × "
        f"{g('IN_H') + 4} mm. Printed parts: base (blue-grey), divider (green), lid (orange). "
        "Board, cell, shunt stack and switch shown for reference; the switch is shown in place.")
dr.text((40, H_IMG - 30), note, font=f_note, fill=(95, 107, 122), anchor="lm")
OUT.parent.mkdir(parents=True, exist_ok=True)
pil.save(OUT)
print("wrote", OUT, pil.size)
