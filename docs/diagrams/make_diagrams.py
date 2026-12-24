"""Draws the build guide's diagrams as SVG files in this folder.

    python docs/diagrams/make_diagrams.py

Plain Python, no packages needed. Edit the coordinates here and rerun,
rather than editing the SVG files by hand.
"""
from pathlib import Path

HERE = Path(__file__).parent
FONT = "font-family:Helvetica,Arial,sans-serif"
INK, POS, NEG, SIG, NOTE = "#1b1f24", "#c62828", "#1b1f24", "#1565c0", "#5f6b7a"


class Svg:
    def __init__(self, w, h):
        self.w, self.h, self.items = w, h, []

    def add(self, s):
        self.items.append(s)

    def line(self, pts, col=INK, w=2, dash=None):
        d = " ".join(f"{x},{y}" for x, y in pts)
        da = f' stroke-dasharray="{dash}"' if dash else ""
        self.add(f'<polyline points="{d}" fill="none" stroke="{col}" stroke-width="{w}" stroke-linejoin="round"{da}/>')

    def rect(self, x, y, w, h, fill="none", col=INK, sw=2, rx=4, dash=None):
        da = f' stroke-dasharray="{dash}"' if dash else ""
        self.add(f'<rect x="{x}" y="{y}" width="{w}" height="{h}" rx="{rx}" fill="{fill}" stroke="{col}" stroke-width="{sw}"{da}/>')

    def dot(self, x, y, col=INK, r=4.5):
        self.add(f'<circle cx="{x}" cy="{y}" r="{r}" fill="{col}"/>')

    def text(self, x, y, s, size=14, anchor="start", col=INK, bold=False, italic=False):
        wt = "bold" if bold else "normal"
        st = "italic" if italic else "normal"
        for i, part in enumerate(s.split("\n")):
            self.add(f'<text x="{x}" y="{y + i * size * 1.25}" font-size="{size}" text-anchor="{anchor}" '
                     f'fill="{col}" font-weight="{wt}" font-style="{st}" style="{FONT}">{esc(part)}</text>')

    def save(self, name):
        body = "\n".join(self.items)
        svg = (f'<svg xmlns="http://www.w3.org/2000/svg" width="{self.w}" height="{self.h}" '
               f'viewBox="0 0 {self.w} {self.h}">\n<rect width="100%" height="100%" fill="#ffffff"/>\n{body}\n</svg>\n')
        (HERE / name).write_text(svg, encoding="utf-8")
        print("wrote", name)


def esc(s):
    return s.replace("&", "&amp;").replace("<", "&lt;").replace(">", "&gt;")


# ---------- schematic symbols ----------
def res_h(g, x0, x1, y, col=INK, label="", above=True):
    """Horizontal resistor (box style) between x0 and x1."""
    m = (x0 + x1) / 2
    g.line([(x0, y), (m - 22, y)], col)
    g.line([(m + 22, y), (x1, y)], col)
    g.rect(m - 22, y - 8, 44, 16, "#ffffff", col, 2, 1)
    if label:
        g.text(m, y - 14 if above else y + 26, label, 13, "middle")


def res_v(g, x, y0, y1, col=INK, label="", right=True):
    m = (y0 + y1) / 2
    g.line([(x, y0), (x, m - 22)], col)
    g.line([(x, m + 22), (x, y1)], col)
    g.rect(x - 8, m - 22, 16, 44, "#ffffff", col, 2, 1)
    if label:
        g.text(x + 14 if right else x - 14, m + 4, label, 13, "start" if right else "end")


def cap_h(g, x0, x1, y, col=INK, label=""):
    m = (x0 + x1) / 2
    g.line([(x0, y), (m - 4, y)], col)
    g.line([(m + 4, y), (x1, y)], col)
    g.line([(m - 4, y - 12), (m - 4, y + 12)], col, 3)
    g.line([(m + 4, y - 12), (m + 4, y + 12)], col, 3)
    if label:
        g.text(m, y - 18, label, 13, "middle")


def cap_v(g, x, y0, y1, col=INK, label=""):
    m = (y0 + y1) / 2
    g.line([(x, y0), (x, m - 4)], col)
    g.line([(x, m + 4), (x, y1)], col)
    g.line([(x - 12, m - 4), (x + 12, m - 4)], col, 3)
    g.line([(x - 12, m + 4), (x + 12, m + 4)], col, 3)
    if label:
        g.text(x + 16, m + 4, label, 13)


def switch_h(g, x0, x1, y, col=INK, label=""):
    g.line([(x0, y), (x0 + 12, y)], col)
    g.dot(x0 + 12, y, col, 3)
    g.line([(x0 + 12, y), (x1 - 14, y - 14)], col)
    g.dot(x1 - 12, y, col, 3)
    g.line([(x1 - 12, y), (x1, y)], col)
    if label:
        g.text((x0 + x1) / 2, y + 24, label, 13, "middle")


def fuse_h(g, x0, x1, y, col=INK, label=""):
    m = (x0 + x1) / 2
    g.line([(x0, y), (x1, y)], col)
    g.rect(m - 20, y - 7, 40, 14, "#ffffff", col, 2, 1)
    g.line([(m - 20, y), (m + 20, y)], col, 1.5)
    if label:
        g.text(m, y - 14, label, 13, "middle")


def ground_sym(g, x, y, col=INK):
    g.line([(x, y), (x, y + 10)], col)
    for i, half in enumerate((14, 9, 4)):
        g.line([(x - half, y + 10 + i * 5), (x + half, y + 10 + i * 5)], col)


def pin(g, x, y, name, side, col=INK):
    """Pin stub on a box edge: side 'l', 'r', 't' or 'b'."""
    if side == "l":
        g.text(x + 8, y + 5, name, 13)
    elif side == "r":
        g.text(x - 8, y + 5, name, 13, "end")
    elif side == "t":
        g.text(x, y + 20, name, 13, "middle")
    g.dot(x, y, col, 3)


# ---------- 1. schematic ----------
def schematic():
    g = Svg(1000, 800)
    g.text(30, 36, "Inline battery monitor: wiring", 22, bold=True)
    g.text(30, 58, "Red: 10 A path (16 AWG or heavier).  Black: main negative.  Blue: low-current signal wiring.", 13, col=NOTE)

    TOP, BOT = 120, 220  # positive and negative rails

    # main battery
    g.rect(30, 95, 100, 150, "#f6f7f9")
    g.text(80, 160, "12 V", 16, "middle", bold=True)
    g.text(80, 180, "battery", 14, "middle")
    g.text(40, TOP + 5, "+", 18, col=POS, bold=True)
    g.text(40, BOT + 5, "−", 18, bold=True)
    fuse_h(g, 130, 230, TOP, POS)
    g.text(180, TOP + 26, "fuse", 12, "middle", col=POS)
    g.line([(130, BOT), (230, BOT)], NEG, 3)

    # Powerpole in
    g.rect(230, TOP - 20, 46, 40, "#ffcdd2", POS, 2, 3)
    g.rect(230, BOT - 20, 46, 40, "#cfd8dc", INK, 2, 3)
    g.text(253, TOP + 36, "Powerpole +", 11, "middle", col=POS, bold=True)
    g.text(253, BOT + 36, "Powerpole −", 11, "middle", bold=True)
    g.text(253, BOT + 54, "in (battery)", 11, "middle", col=NOTE)

    # shunt: A -> two resistors in parallel -> B
    A, B = 360, 560
    g.line([(276, TOP), (A, TOP)], POS, 3)
    g.dot(A, TOP, POS)
    g.line([(A, TOP), (A, 90), (410, 90)], POS, 3)
    g.line([(A, TOP), (A, 150), (410, 150)], POS, 3)
    for y in (90, 150):
        g.rect(410, y - 9, 100, 18, "#ffffff", POS, 2, 1)
        g.line([(510, y), (B, y), (B, TOP)], POS, 3)
    g.text(460, 78, "10 mΩ 2512", 12, "middle")
    g.text(460, 178, "10 mΩ 2512", 12, "middle")
    g.text(460, 120 + 5, "shunt 5 mΩ", 13, "middle", col=POS, bold=True)
    g.dot(B, TOP, POS)
    g.text(A - 8, TOP - 30, "A", 13, "end", bold=True)
    g.text(B + 8, TOP - 30, "B", 13, bold=True)
    g.line([(B, TOP), (830, TOP)], POS, 3)

    # Powerpole out and radio
    g.rect(830, TOP - 20, 46, 40, "#ffcdd2", POS, 2, 3)
    g.rect(830, BOT - 20, 46, 40, "#cfd8dc", INK, 2, 3)
    g.text(853, TOP + 36, "Powerpole +", 11, "middle", col=POS, bold=True)
    g.text(853, BOT + 36, "Powerpole −", 11, "middle", bold=True)
    g.text(853, BOT + 54, "out (radio)", 11, "middle", col=NOTE)
    g.line([(876, TOP), (904, TOP)], POS, 3)
    g.line([(876, BOT), (904, BOT)], NEG, 3)
    g.rect(904, 95, 86, 150, "#f6f7f9")
    g.text(947, 165, "Radio", 16, "middle", bold=True)
    g.text(947, 185, "≤ 10 A peak", 13, "middle")

    # negative rail through the ground point
    G = 670
    g.line([(276, BOT), (830, BOT)], NEG, 3)
    g.dot(G, BOT, NEG, 6)
    g.text(G + 10, BOT - 12, "ground point", 13, bold=True)
    g.text(G + 10, BOT + 22, "one solid join;", 12, col=NOTE)
    g.text(G + 10, BOT + 37, "copper lining bonds here", 12, col=NOTE)

    # ferrites
    for x in (253, 853):
        g.rect(x - 34, 60, 68, 22, "#eceff1", NOTE, 1.5, 8, "4 3")
        g.text(x, 76, "ferrite", 12, "middle", col=NOTE)

    # INA226 module
    IX0, IX1, IY0, IY1 = 330, 600, 345, 530
    g.rect(IX0, IY0, IX1 - IX0, IY1 - IY0, "#e8f1fb", SIG)
    g.text(450, 495, "INA226 module", 15, "middle", bold=True)
    g.text(450, 515, "R100 removed, no VBS–IN− link", 12, "middle", col=NOTE)

    # filter: R1, R2 down from A and B, C across at the module
    INP, INN, VBS = 380, 520, 580
    g.line([(A, TOP), (A, 236)], SIG)
    res_v(g, A, 236, 300, SIG, "10 Ω", right=False)
    g.line([(A, 300), (A, 310), (INP, 310), (INP, IY0)], SIG)
    g.line([(B, TOP), (B, 236)], SIG)
    res_v(g, B, 236, 300, SIG, "10 Ω", right=False)
    g.line([(B, 300), (B, 310), (INN, 310), (INN, IY0)], SIG)
    g.dot(INP, 310, SIG, 3.5)
    g.dot(INN, 310, SIG, 3.5)
    cap_h(g, INP, INN, 310, SIG)
    g.text(450, 300, "100 nF", 12, "middle")
    pin(g, INP, IY0, "IN+", "t", SIG)
    pin(g, INN, IY0, "IN−", "t", SIG)
    # VBS: own wire from the shunt pad (node B)
    g.line([(B, TOP), (B + 30, TOP)], POS, 3)
    g.dot(B + 30, TOP, SIG, 4)
    g.line([(B + 30, TOP), (B + 30, 325), (VBS, 325), (VBS, IY0)], SIG, 2, "7 4")
    g.text(B + 38, 270, "VBS: own wire", 12, col=SIG)
    g.text(B + 38, 285, "from pad B", 12, col=SIG)
    pin(g, VBS, IY0, "VBS", "t", SIG)

    # ESP32 board
    EX0, EX1, EY0, EY1 = 770, 970, 360, 730
    g.rect(EX0, EY0, EX1 - EX0, EY1 - EY0, "#eef7ee", "#2e7d32")
    g.text(870, 755, "ESP32 board (HW-656)", 15, "middle", bold=True)
    pins = {"3V3": 390, "GND": 420, "GPIO21": 450, "GPIO22": 480, "JST +": 560, "GPIO34": 620, "GND ": 680, "JST −": 710}
    for name, y in pins.items():
        pin(g, EX0, y, name.strip(), "l", "#2e7d32")

    # INA226 to ESP32 bus
    for name, y, esp in (("VCC", 390, "3V3"), ("GND", 420, "GND"), ("SDA", 450, "GPIO21"), ("SCL", 480, "GPIO22")):
        pin(g, IX1, y, name, "r", SIG)
        g.line([(IX1, y), (EX0, y)], SIG)
    # thin ground wire from the ground point to INA226 GND / ESP32 GND
    g.line([(G, BOT), (G, 420)], SIG)
    g.dot(G, 420, SIG, 4)
    g.text(G + 8, 320, "thin wire", 12, col=SIG)
    g.text(G + 8, 335, "0.25 mm²", 12, col=SIG)


    # monitor cell, switch, divider
    CP, CN = 560, 710
    g.rect(30, 535, 110, 200, "#f6f7f9")
    g.text(85, 625, "3.7 V", 15, "middle", bold=True)
    g.text(85, 643, "LiPo cell", 13, "middle")
    g.text(40, CP + 5, "+", 18, col=POS, bold=True)
    g.text(40, CN + 5, "−", 18, bold=True)
    g.line([(140, CP), (200, CP)], INK)
    switch_h(g, 200, 270, CP, INK, "on/off")
    g.line([(270, CP), (EX0, CP)], INK)
    g.line([(140, CN), (EX0, CN)], INK)
    DX = 600
    g.dot(DX, CP)
    res_v(g, DX, CP, 620, INK, "100 kΩ", right=False)
    g.dot(DX, 620)
    res_v(g, DX, 620, 680, INK, "100 kΩ", right=False)
    g.line([(DX, 620), (EX0, 620)], INK)
    g.dot(680, 620)
    cap_v(g, 680, 620, 680, INK)
    g.text(696, 654, "100 nF", 12)
    g.line([(DX, 680), (EX0, 680)], INK)
    g.dot(680, 680)
    g.text(300, 550, "switched + (board side of the switch)", 12, col=NOTE)

    g.text(30, 785, "Not to scale. The 100 nF across IN+/IN− sits at the module, on the INA226 side of the 10 Ω resistors.", 12, col=NOTE)
    g.save("wiring.svg")


# ---------- 2. shunt board ----------
def shunt_board():
    g = Svg(1000, 610)
    g.text(30, 36, "Shunt board: single-sided copper-clad, pads cut with a Dremel", 20, bold=True)
    g.text(30, 58, "Top view, not to scale. Copper in orange; the white lines are the isolation cuts.", 13, col=NOTE)
    CU, EDGE = "#d9a066", "#9a6a33"
    X = 200  # board left edge

    def pad(x, y, w, h):
        g.add(f'<rect x="{x}" y="{y}" width="{w}" height="{h}" rx="3" fill="{CU}" stroke="#ffffff" stroke-width="6"/>')

    g.rect(X - 6, 114, 672, 362, "#efe4cc", "#a08a60", 1.5, 6)
    pad(X, 120, 660, 50)            # ground strip
    pad(X, 180, 320, 290)           # pad A
    pad(X + 340, 180, 320, 290)     # pad B
    pad(X + 220, 390, 90, 70)       # S+ island in pad A
    pad(X + 350, 390, 90, 70)       # S- island in pad B
    g.text(X + 330, 151, "Ground strip (optional): battery − and radio − joined here, 10 A", 13, "middle", bold=True)
    g.text(X + 18, 210, "Pad A: battery side", 15, bold=True)
    g.text(X + 642, 210, "Pad B: radio side", 15, "end", bold=True)
    g.text(X + 265, 430, "S+", 14, "middle", bold=True)
    g.text(X + 395, 430, "S−", 14, "middle", bold=True)

    # the two 10 mOhm shunt resistors across the centre cut
    for y in (250, 320):
        g.rect(X + 285, y - 16, 90, 32, "#2b2b2b", "#111", 1.5, 2)
        g.text(X + 330, y + 5, "10 mΩ", 12, "middle", col="#ffffff", bold=True)
    # the 10 ohm filter resistors, from right at the shunt ends to the islands
    for x in (X + 290, X + 370):
        g.rect(x - 9, 372, 18, 34, "#4e6e8e", "#22384f", 1.5, 2)
    g.text(X + 272, 385, "10 Ω", 12, "end")
    g.text(X + 388, 385, "10 Ω", 12)
    g.text(X + 272, 400, "0.25 W", 11, "end", col=NOTE)
    g.text(X + 388, 400, "0.25 W", 11, col=NOTE)
    g.text(X + 18, 270, "Sense taken right at", 12, col="#4a3418")
    g.text(X + 18, 285, "the shunt ends", 12, col="#4a3418")
    g.text(X + 18, 300, "(Kelvin connection)", 12, col="#4a3418")

    # heavy wires land at the far ends of the pads
    g.line([(40, 380), (X + 40, 380)], POS, 9)
    g.dot(X + 40, 380, "#777", 8)
    g.text(40, 368, "from Powerpole in (+)", 13, col=POS)
    g.line([(X + 620, 380), (960, 380)], POS, 9)
    g.dot(X + 620, 380, "#777", 8)
    g.text(960, 368, "to Powerpole out (+)", 13, "end", col=POS)
    for x0, x1, lab, anchor, tx in ((40, X + 40, "from Powerpole in (−)", "start", 40), (X + 620, 960, "to Powerpole out (−)", "end", 960)):
        g.line([(x0, 145), (x1, 145)], NEG, 9)
        g.dot(x1 if x0 == 40 else x0, 145, "#777", 8)
        g.text(tx, 133, lab, 13, anchor)

    # VBS from pad B near the shunt end
    g.dot(X + 420, 285, SIG, 5)
    g.line([(X + 420, 285), (960, 285)], SIG, 2, "7 4")
    g.text(960, 275, "to VBS (own wire)", 12, "end", col=SIG)
    # sense wires down to the module
    for x, lab in ((X + 265, "to IN+"), (X + 395, "to IN−")):
        g.dot(x, 445, SIG, 5)
        g.line([(x, 445), (x, 520)], SIG, 3)
        g.text(x, 538, lab, 13, "middle", col=SIG)
    # thin ground tap
    g.dot(X + 560, 145, SIG, 5)
    g.line([(X + 560, 145), (X + 560, 92)], SIG, 2)
    g.text(X + 568, 96, "thin wire to INA226 GND, then ESP32 GND", 12, col=SIG)

    g.text(30, 572, "Shunt: 2 × Vishay WSL2512R0100FEA in parallel = 5 mΩ. Sense wires to the module about 30 mm (untwisted on the prototype; twist them if longer).", 12, col=NOTE)
    g.text(30, 592, "The 100 nF capacitor goes across IN+ and IN− at the INA226 module. Keep the cuts wide enough that solder can't bridge them.", 12, col=NOTE)
    g.save("shunt-board.svg")


# ---------- 3. copper-clad board cut to the PCB's outline, with fixing holes ----------
# Board coordinates in mm: x across the case, y from the edge nearest the ESP32 (0) to the far edge (24).
# Outline and holes match hardware/shunt-board/make_shunt_board.py, so the board fits the case's posts.
CC_W, CC_H, CC_CH = 32.0, 24.0, 6.0
CC_FIX = ((2.9, 16.6), (29.1, 16.6)); CC_FIX_D = 2.4
CC_M3 = ((8.42, 21.35), (23.58, 21.35)); CC_M3_D = 3.4
CC_PADS = {  # name: (x0, y0, x1, y1)
    "strip": (0.6, 0.6, 31.4, 4.6),
    "rad": (0.6, 5.6, 14.6, 13.2),
    "bat": (17.4, 5.6, 31.4, 13.2),
    "sm": (10.8, 15.6, 14.6, 19.6),
    "sp": (17.4, 15.6, 21.2, 19.6),
}


def cc_outline():
    return [(0, 0), (CC_W, 0), (CC_W, CC_H - CC_CH), (CC_W - CC_CH, CC_H), (CC_CH, CC_H), (0, CC_H - CC_CH)]


def copper_clad():
    S, OX, OY = 20.0, 240, 150            # px per mm; board's near-left corner at (OX, OY + 24 mm)
    X = lambda x: OX + x * S
    Y = lambda y: OY + (CC_H - y) * S      # far edge at the top
    g = Svg(1200, 880)
    g.text(30, 36, "Copper-clad shunt board with fixing holes", 20, bold=True)
    g.text(30, 58, "Cut to the PCB's outline so it fits the same posts in the case. Top view, copper side; dimensions in mm.", 13, col=NOTE)
    CU = "#d9a066"
    pts = " ".join(f"{X(x)},{Y(y)}" for x, y in cc_outline())
    g.add(f'<polygon points="{pts}" fill="#efe4cc" stroke="#7a6640" stroke-width="2"/>')
    for k, (x0, y0, x1, y1) in CC_PADS.items():
        g.rect(X(x0), Y(y1), (x1 - x0) * S, (y1 - y0) * S, CU, "#9a6a33", 1.2, 3)
    for (x, y), d in [(p, CC_FIX_D) for p in CC_FIX] + [(p, CC_M3_D) for p in CC_M3]:
        g.add(f'<circle cx="{X(x)}" cy="{Y(y)}" r="{(d / 2 + 1.0) * S}" fill="none" stroke="#7a6640" stroke-width="1" stroke-dasharray="4 3"/>')
        g.add(f'<circle cx="{X(x)}" cy="{Y(y)}" r="{d / 2 * S}" fill="#ffffff" stroke="#333" stroke-width="1.5"/>')
    for y in (7.6, 11.4):
        g.rect(X(16 - 3.2), Y(y + 1.6), 6.4 * S, 3.2 * S, "#2b2b2b", "#111", 1.5, 2)
        g.text(X(16), Y(y) + 5, "10 mΩ", 12, "middle", col="#ffffff", bold=True)
    for x in (12.7, 19.3):
        g.rect(X(x) - 10, Y(17.0), 20, 4.0 * S, "#4e6e8e", "#22384f", 1.5, 3)
    g.text(X(12.7) - 16, Y(14.6), "10 Ω", 12, "end")
    g.text(X(19.3) + 16, Y(14.6), "10 Ω", 12)
    g.text(X(16), Y(2.6) + 5, "Negative strip: battery − and radio − (the ground point)", 13, "middle", bold=True)
    g.text(X(1.4), Y(12.2) + 4, "Radio +", 13, bold=True)
    g.text(X(30.6), Y(12.2) + 4, "Battery +", 13, "end", bold=True)
    g.text(X(12.7), Y(17.8) + 4, "S−", 13, "middle", bold=True)
    g.text(X(19.3), Y(17.8) + 4, "S+", 13, "middle", bold=True)
    g.text(X(16), Y(22.0), "sense wires", 11, "middle", col=SIG)
    g.text(X(16), Y(22.0) + 14, "to IN− and IN+", 11, "middle", col=SIG)
    for x, y, col in ((3.0, 9.4, POS), (29.0, 9.4, POS), (3.0, 2.6, NEG), (29.0, 2.6, NEG)):
        g.dot(X(x), Y(y), col, 7)
    for x in (12.7, 19.3):
        g.dot(X(x), Y(19.0), SIG, 4)
    g.dot(X(11.0), Y(6.6), SIG, 5)
    g.dot(X(16.0), Y(1.6), SIG, 5)
    L, R = OX - 40, X(CC_W) + 40          # callout text anchors
    def callout(x, y, tx, ty, text, anchor, col=INK):
        g.line([(X(x), Y(y)), (tx, ty)], col, 1.2)
        g.text(tx + (6 if anchor == "start" else -6), ty + 4, text, 12, anchor, col=col)
    callout(3.0, 9.4, L, Y(9.4), "radio + lead", "end", POS)
    callout(3.0, 2.6, L, Y(2.6), "radio − lead", "end")
    callout(29.0, 9.4, R, Y(9.4), "battery + lead", "start", POS)
    callout(29.0, 2.6, R, Y(2.6), "battery − lead", "start")
    callout(2.9, 16.6, L, Y(16.6), "M2 fixing hole, Ø2.4", "end")
    callout(29.1, 16.6, R, Y(16.6), "M2 fixing hole, Ø2.4", "start")
    callout(8.42, 21.35, L, Y(22.6), "M3 hole, Ø3.4 (optional)", "end")
    callout(23.58, 21.35, R, Y(22.6), "M3 hole, Ø3.4 (optional)", "start")
    g.line([(X(11.0), Y(6.6)), (X(11.0), Y(-2.2))], SIG, 1.2)
    g.text(X(11.0), Y(-2.2) + 16, "VBS wire (radio side, near the shunt)", 12, "end", col=SIG)
    g.line([(X(16.0), Y(1.6)), (X(16.0), Y(-2.2))], SIG, 1.2)
    g.text(X(16.0) + 6, Y(-2.2) + 16, "thin ground wire to INA226 GND", 12, col=SIG)
    def dim_h(x0, x1, y, text):
        g.line([(X(x0), y), (X(x1), y)], NOTE, 1)
        for x in (x0, x1):
            g.line([(X(x), y - 5), (X(x), y + 5)], NOTE, 1)
        g.text((X(x0) + X(x1)) / 2, y - 6, text, 12, "middle", col=NOTE)
    def dim_v(y0, y1, x, text):
        g.line([(x, Y(y0)), (x, Y(y1))], NOTE, 1)
        for y in (y0, y1):
            g.line([(x - 5, Y(y)), (x + 5, Y(y))], NOTE, 1)
        g.text(x + 8, (Y(y0) + Y(y1)) / 2 + 4, text, 12, col=NOTE)
    dim_h(0, CC_W, Y(-5.0), "32 (edge nearest the ESP32 board)")
    dim_h(0, 2.9, Y(-7.0), "2.9")
    dim_h(CC_M3[0][0], CC_M3[1][0], Y(CC_H) - 16, "15.16")
    dim_v(0, CC_H, 1150, "24")
    dim_v(0, 16.6, 1120, "16.6")
    dim_v(0, 21.35, 1090, "21.35")
    g.text(X(16), Y(CC_H) - 42, "Far edge (power switch end); corners chamfered 6 × 6", 12, "middle", col=NOTE)
    g.text(30, 820, "Keep all copper at least 1 mm clear of every hole (dashed rings): the screws and posts must not touch a + pad or the lining.", 12, col=NOTE)
    g.text(30, 838, "The M3 holes are only needed to stack the INA226 module underneath on nylon spacers, as with the PCB.", 12, col=NOTE)
    g.text(30, 856, "Print the 1:1 template, hardware/shunt-board/copper-clad-template.pdf, at 100 % to mark the cuts and holes.", 12, col=NOTE)
    g.save("copper-clad-board.svg")


def copper_clad_template():
    """1:1 template on an A4 page, in real millimetres: two copies of the outline, copper areas
    and hole centres, to print at 100 % and stick on the copper side as a cutting and drilling guide."""
    W, H = 210.0, 297.0
    it = []
    def t(x, y, s, size=3.2, anchor="start", bold=False):
        it.append(f'<text x="{x}" y="{y}" font-size="{size}" text-anchor="{anchor}" '
                  f'font-weight="{"bold" if bold else "normal"}" style="{FONT}">{esc(s)}</text>')
    t(20, 22, "Copper-clad shunt board: 1:1 template", 6, bold=True)
    t(20, 31, "Print at 100 % (actual size, no scaling). Check the 10 mm bar, then stick a copy on the copper side.", 3.4)
    t(20, 37, "Shaded: copper to keep. White: cut away or leave bare. Dashed rings: keep copper at least 1 mm clear of every hole.", 3.4)
    t(20, 43, "Holes: M2 fixing Ø2.4 (both needed); M3 Ø3.4 (optional, to stack the INA226 module underneath on nylon spacers).", 3.4)
    t(20, 49, "The edge nearest the ESP32 board is at the bottom of each copy. Two copies, in case one is spoiled.", 3.4)
    it.append('<path d="M20,58h10M20,56.5v3M30,56.5v3" stroke="#000" stroke-width="0.3"/>')
    t(33, 59.2, "10 mm", 3.2)
    for ox in (30.0, 110.0):
        oy = 70.0
        X = lambda x: ox + x
        Y = lambda y: oy + (CC_H - y)
        pts = " ".join(f"{X(x)},{Y(y)}" for x, y in cc_outline())
        it.append(f'<polygon points="{pts}" fill="none" stroke="#000" stroke-width="0.25"/>')
        for k, (x0, y0, x1, y1) in CC_PADS.items():
            it.append(f'<rect x="{X(x0)}" y="{Y(y1)}" width="{x1 - x0}" height="{y1 - y0}" fill="#e8c9a0" stroke="#000" stroke-width="0.15"/>')
        for (x, y), d in [(q, CC_FIX_D) for q in CC_FIX] + [(q, CC_M3_D) for q in CC_M3]:
            it.append(f'<circle cx="{X(x)}" cy="{Y(y)}" r="{d / 2 + 1}" fill="#ffffff" stroke="#000" stroke-width="0.12" stroke-dasharray="0.6 0.4"/>')
            it.append(f'<circle cx="{X(x)}" cy="{Y(y)}" r="{d / 2}" fill="none" stroke="#000" stroke-width="0.2"/>')
            it.append(f'<path d="M{X(x) - 0.8},{Y(y)}h1.6M{X(x)},{Y(y) - 0.8}v1.6" stroke="#000" stroke-width="0.12"/>')
        t(X(16), Y(2.6) + 0.6, "NEGATIVE", 1.7, "middle", True)
        t(X(7.6), Y(9.4) + 0.6, "RADIO +", 1.7, "middle", True)
        t(X(24.4), Y(9.4) + 0.6, "BATT +", 1.7, "middle", True)
        t(X(12.7), Y(17.6) + 0.6, "S−", 1.7, "middle", True)
        t(X(19.3), Y(17.6) + 0.6, "S+", 1.7, "middle", True)
        t(X(16), Y(-5), "edge nearest the ESP32", 2.4, "middle")
    svg = (f'<svg xmlns="http://www.w3.org/2000/svg" width="{W}mm" height="{H}mm" viewBox="0 0 {W} {H}">\n'
           f'<rect width="100%" height="100%" fill="#ffffff"/>\n' + "\n".join(it) + "\n</svg>\n")
    out = HERE.parent.parent / "hardware" / "shunt-board" / "copper-clad-template.svg"
    out.write_text(svg, encoding="utf-8")
    print("wrote", out.relative_to(HERE.parent.parent))

if __name__ == "__main__":
    schematic()
    shunt_board()
    copper_clad()
    copper_clad_template()
