"""Generate the shunt board v2 (KiCad 7 PCB, Gerbers, drill file and a 1:1 check print).

The shunt board carries the two 10 mOhm shunt resistors, the two 10 Ohm
sense-filter resistors, an optional 100 nF filter capacitor, the four heavy
wire pads (battery and radio, + and -), the VBS tap and the two small ground
pads (ESP32 / INA226 ground wire and the copper lining). It stacks on top of
the blue INA226 module, joined through the module's two unused outer holes with
M3 nylon screws and spacers.

Run with KiCad's Python (KiCad 7):

    /usr/bin/python3 make_shunt_board.py

Outputs, next to this script:
    shunt-board.kicad_pcb    editable board
    gerbers/                 Gerbers and Excellon drill files
    shunt-board-gerbers.zip  the upload for the PCB maker
    shunt-board-1to1.pdf     print at 100 % and lay the module on it to check the holes
    drc.txt                  KiCad design-rule check report

Coordinates are in mm with the origin at the board's bottom-left corner and
Y up, seen from the top (component) side. Y = 0 is the edge towards the ESP32
board; the tab is on the far edge, towards the end wall with the switch.
Viewed from the lid with the USB end towards you, the battery leads land on
the left-hand wing and the radio leads on the right. The INA226 module sits
underneath with its chip side up, facing this board: seen that way its IN+ hole
is on the left and IN- on the right (the seller's photo shows the other side).
"""

import os
import shutil
import subprocess
import zipfile

import pcbnew

HERE = os.path.dirname(os.path.abspath(__file__))
FMM = pcbnew.FromMM

# ---------------------------------------------------------------- dimensions
BW, BH = 32.0, 24.0            # board: across the case x along the case (far edge 1.8 mm short of the end wall)
CHAMFER = 6.0                  # far corners, clear of the case's lid-screw bosses
FIX_HOLE = 2.4                 # two M2 fixing holes in the wings, for posts in the base
FIX_XY = ((2.9, 16.6), (BW - 2.9, 16.6))

# INA226 module (blue, 20.5 x 19.4 mm). Hole positions measured with calipers on the
# prototype's module (14 Dec 2026): 3.3 mm holes, 18.46 mm across the outer holes' outside
# edges, 1.0 mm from hole edge to module edge. Check yours if it's from a different seller.
MOD_W, MOD_H = 20.5, 19.4
MOD_X0 = (BW - MOD_W) / 2      # module centred across the board
MOD_Y0 = BH - MOD_H            # module's hole edge flush with the board's far edge
HOLE_ROW = 2.65                # hole centres in from the module's hole edge (1.0 + 3.3 / 2)
OUTER_PITCH = 15.16            # outer (unused) holes, centre to centre (18.46 - 3.3)
INNER_PITCH = 4.85             # IN- / IN+ holes, centre to centre
MOUNT_DRILL = 3.4              # M3 nylon screw, with a little play
SENSE_DRILL, SENSE_PAD = 1.0, 2.0   # solid wire link down into the module's IN+/IN- holes

# 10 A paths, all on both copper layers, stitched with vias, 2 oz copper:
#   negative: a strip along the near edge (towards the ESP32), BAT- at one end, RAD- at the other
#   positive: a pour on each side of the shunt, BAT+ left, RAD+ right
GND_STRIP = (0.4, 4.8)         # y range of the negative strip: 4.4 mm wide on each layer
POS_Y0, POS_Y1 = 5.4, 14.0     # y range of the + pours
WIRE_DRILL = 2.3               # 16 AWG up to 2.5 mm2 silicone wire
WIRE_PAD = (5.2, 4.0)          # x, y
WIRE_Y = (2.6, 9.4)            # - and + pad centres: 2.8 mm of bare board between them, inside the lead notch

# shunt: 2 x Vishay WSL2512R0100FEA, current flows along x across the A/B gap
SH_PITCH = 6.0                 # pad centres
SH_PAD = (2.0, 3.6)
SH_Y = (7.4, 11.6)             # the two shunts, stacked; pads 5.6-9.2 and 9.8-13.4

# 10 Ohm filter resistors, 0.25 W through-hole (DIN0207, 6.3 mm body) laid flat along y, side by side
R_PITCH = 7.62
R_DRILL, R_PAD = 0.9, 1.7
R_X = (14.6, 17.4)             # R1 (IN+, battery side), R2 (IN-, radio side)
R_Y0 = 14.98                   # lower leads above the upper shunt; top leads clear of the IN link holes

POUR_EDGE = 12.6               # + pours reach 0.6 mm onto the outer end of each shunt pad
SMALL_DRILL, SMALL_PAD = 1.0, 1.9
LINING_DRILL, LINING_PAD = 1.6, 3.0   # lining bond: 0.5-1.0 mm2 cable, carries fault current to blow the main fuse

CX = BW / 2
HOLE_Y = MOD_Y0 + MOD_H - HOLE_ROW
MOUNT_X = (CX - OUTER_PITCH / 2, CX + OUTER_PITCH / 2)
# with the module chip side up, its IN+ hole is on the left (seen from above) and IN- on the right
IN_PLUS_X, IN_MINUS_X = CX - INNER_PITCH / 2, CX + INNER_PITCH / 2

# ------------------------------------------------------------------ helpers
OY = 100.0  # KiCad's y runs down: place the board at (50, 100) and flip


def P(x, y):
    return pcbnew.VECTOR2I(FMM(50.0 + x), FMM(OY - y))


board = pcbnew.BOARD()
ds = board.GetDesignSettings()
ds.SetCopperLayerCount(2)
ds.m_TrackMinWidth = FMM(0.2)
ds.m_MinClearance = FMM(0.2)
ds.m_HoleClearance = FMM(0.25)
ds.m_HoleToHoleMin = FMM(0.5)
ds.m_CopperEdgeClearance = FMM(0.3)
ds.m_MinThroughDrill = FMM(0.3)
ds.SetBoardThickness(FMM(1.6))

nets = {}


def net(name):
    if name not in nets:
        n = pcbnew.NETINFO_ITEM(board, name)
        board.Add(n)
        nets[name] = n
    return nets[name]


def footprint(ref, value, x, y):
    fp = pcbnew.FOOTPRINT(board)
    fp.SetReference(ref)
    fp.SetValue(value)
    fp.Reference().SetVisible(False)
    fp.Value().SetVisible(False)
    fp.SetPosition(P(x, y))
    board.Add(fp)
    return fp


def pad(fp, num, x, y, netname, shape="circle", size=(1.7, 1.7), drill=None, npth=False):
    p = pcbnew.PAD(fp)
    p.SetNumber(str(num))
    if npth:
        p.SetAttribute(pcbnew.PAD_ATTRIB_NPTH)
        p.SetLayerSet(pcbnew.PAD.UnplatedHoleMask())
        p.SetShape(pcbnew.PAD_SHAPE_CIRCLE)
        p.SetSize(pcbnew.VECTOR2I(FMM(drill), FMM(drill)))
        p.SetDrillSize(pcbnew.VECTOR2I(FMM(drill), FMM(drill)))
    elif drill:
        p.SetAttribute(pcbnew.PAD_ATTRIB_PTH)
        p.SetLayerSet(pcbnew.PAD.PTHMask())
        p.SetDrillSize(pcbnew.VECTOR2I(FMM(drill), FMM(drill)))
    else:
        p.SetAttribute(pcbnew.PAD_ATTRIB_SMD)
        p.SetLayerSet(pcbnew.PAD.SMDMask())
    if not npth:
        p.SetShape({"circle": pcbnew.PAD_SHAPE_CIRCLE, "rect": pcbnew.PAD_SHAPE_RECT,
                    "round": pcbnew.PAD_SHAPE_ROUNDRECT}[shape])
        if shape == "round":
            p.SetRoundRectRadiusRatio(0.15)
        p.SetSize(pcbnew.VECTOR2I(FMM(size[0]), FMM(size[1])))
        p.SetZoneConnection(pcbnew.ZONE_CONNECTION_FULL)   # solid: these carry current
    fp.Add(p)
    fpos = fp.GetPosition()
    rel = P(x, y) - fpos
    (p.SetFPRelativePosition if hasattr(p, "SetFPRelativePosition") else p.SetPos0)(rel)
    p.SetPosition(P(x, y))
    if netname:
        p.SetNet(net(netname))
    return p


def track(x0, y0, x1, y1, netname, w=0.4, layer=pcbnew.F_Cu):
    t = pcbnew.PCB_TRACK(board)
    t.SetStart(P(x0, y0))
    t.SetEnd(P(x1, y1))
    t.SetWidth(FMM(w))
    t.SetLayer(layer)
    t.SetNet(net(netname))
    board.Add(t)


def via(x, y, netname, drill=0.4, size=0.8):
    v = pcbnew.PCB_VIA(board)
    v.SetPosition(P(x, y))
    v.SetDrill(FMM(drill))
    v.SetWidth(FMM(size))
    v.SetNet(net(netname))
    board.Add(v)


def line(x0, y0, x1, y1, layer, w=0.15):
    s = pcbnew.PCB_SHAPE(board)
    s.SetShape(pcbnew.SHAPE_T_SEGMENT)
    s.SetStart(P(x0, y0))
    s.SetEnd(P(x1, y1))
    s.SetLayer(layer)
    s.SetWidth(FMM(w))
    board.Add(s)


def poly(points, layer, w=0.15):
    for (a, b) in zip(points, points[1:] + points[:1]):
        line(a[0], a[1], b[0], b[1], layer, w)


def text(s, x, y, layer=pcbnew.F_SilkS, h=0.9, angle=0, bold=False):
    t = pcbnew.PCB_TEXT(board)
    t.SetText(s)
    t.SetPosition(P(x, y))
    t.SetLayer(layer)
    t.SetTextSize(pcbnew.VECTOR2I(FMM(h), FMM(h)))
    t.SetTextThickness(FMM(0.18 if bold else 0.15))
    if angle:
        t.SetTextAngleDegrees(angle)
    if layer == pcbnew.B_SilkS:
        t.SetMirrored(True)
    board.Add(t)


def zone(netname, layer, points, priority=0):
    z = pcbnew.ZONE(board)
    z.SetLayer(layer)
    z.SetNet(net(netname))
    z.SetAssignedPriority(priority)
    z.SetLocalClearance(FMM(0.5))
    z.SetMinThickness(FMM(0.3))
    z.SetPadConnection(pcbnew.ZONE_CONNECTION_FULL)
    z.SetIsFilled(False)
    ol = z.Outline()
    ol.NewOutline()
    for (x, y) in points:
        ol.Append(FMM(50.0 + x), FMM(OY - y))
    board.Add(z)
    return z


# ------------------------------------------------------------------ outline
outline = [(0, 0), (BW, 0), (BW, BH - CHAMFER), (BW - CHAMFER, BH), (CHAMFER, BH), (0, BH - CHAMFER)]
poly(outline, pcbnew.Edge_Cuts, 0.1)

# ------------------------------------------------------------------ parts
# wire pads: - on the edge strip, + above; battery on the left wing, radio on the right
wx_l, wx_r = 0.6 + WIRE_PAD[0] / 2, BW - 0.6 - WIRE_PAD[0] / 2
for ref, x, y, n, lab in (("J1", wx_l, WIRE_Y[1], "BAT_POS", "BAT+"), ("J2", wx_l, WIRE_Y[0], "GND", "BAT-"),
                          ("J3", wx_r, WIRE_Y[1], "RAD_POS", "RAD+"), ("J4", wx_r, WIRE_Y[0], "GND", "RAD-")):
    fp = footprint(ref, lab, x, y)
    pad(fp, 1, x, y, n, "round", WIRE_PAD, WIRE_DRILL)

# shunt resistors: pad 1 on the battery side (A), pad 2 on the radio side (B)
for i, y in enumerate(SH_Y):
    fp = footprint(f"RS{i + 1}", "WSL2512 10m", CX, y)
    pad(fp, 1, CX - SH_PITCH / 2, y, "BAT_POS", "rect", SH_PAD)
    pad(fp, 2, CX + SH_PITCH / 2, y, "RAD_POS", "rect", SH_PAD)

# 10 Ohm filter resistors
r_top = R_Y0 + R_PITCH
for ref, x, lo, hi in (("R1", R_X[0], "BAT_POS", "IN_POS"), ("R2", R_X[1], "RAD_POS", "IN_NEG")):
    fp = footprint(ref, "10R", x, R_Y0 + R_PITCH / 2)
    pad(fp, 1, x, R_Y0, lo, "circle", (R_PAD, R_PAD), R_DRILL)
    pad(fp, 2, x, r_top, hi, "circle", (R_PAD, R_PAD), R_DRILL)
    mid = R_Y0 + R_PITCH / 2
    poly([(x - 1.25, mid - 3.15), (x + 1.25, mid - 3.15), (x + 1.25, mid + 3.15), (x - 1.25, mid + 3.15)],
         pcbnew.F_SilkS, 0.12)

# Kelvin taps: from the inner end of the upper shunt's pads to the lower resistor leads.
# The + pours stop at POUR_EDGE, so they touch only the outer end of the shunt pads:
# load current enters there and the taps carry only the INA226's few microamps.
upper_pad_top = SH_Y[1] + SH_PAD[1] / 2
track(CX - SH_PITCH / 2 + 0.6, upper_pad_top - 0.4, R_X[0], R_Y0, "BAT_POS", 0.4)
track(CX + SH_PITCH / 2 - 0.6, upper_pad_top - 0.4, R_X[1], R_Y0, "RAD_POS", 0.4)

# sense links down to the module's IN- / IN+ holes, and the optional 100 nF across them
fp = footprint("TP1", "IN+", IN_PLUS_X, HOLE_Y)
pad(fp, 1, IN_PLUS_X, HOLE_Y, "IN_POS", "circle", (SENSE_PAD, SENSE_PAD), SENSE_DRILL)
fp = footprint("TP2", "IN-", IN_MINUS_X, HOLE_Y)
pad(fp, 1, IN_MINUS_X, HOLE_Y, "IN_NEG", "circle", (SENSE_PAD, SENSE_PAD), SENSE_DRILL)
track(R_X[0], r_top, IN_PLUS_X, HOLE_Y, "IN_POS", 0.5)
track(R_X[1], r_top, IN_MINUS_X, HOLE_Y, "IN_NEG", 0.5)
cy = HOLE_Y + 1.5
fp = footprint("C1", "100n 0805", CX, cy)
pad(fp, 1, CX - 0.95, cy, "IN_POS", "round", (1.0, 1.25))
pad(fp, 2, CX + 0.95, cy, "IN_NEG", "round", (1.0, 1.25))

# mounting holes through the module's two unused outer holes (M3 nylon), and the fixing holes
for i, x in enumerate(MOUNT_X):
    fp = footprint(f"H{i + 1}", "M3", x, HOLE_Y)
    pad(fp, "", x, HOLE_Y, None, drill=MOUNT_DRILL, npth=True)
for i, (x, y) in enumerate(FIX_XY):
    fp = footprint(f"H{i + 3}", "M2", x, y)
    pad(fp, "", x, y, None, drill=FIX_HOLE, npth=True)

# small pads (low current): VBS tap on the radio-side pour; ESP ground wire on the - strip, nearer RAD-
gy = sum(GND_STRIP) / 2
for ref, x, y, n in (("TP3", BW - 10.6, 11.0, "RAD_POS"), ("TP4", BW - 10.4, gy, "GND")):
    fp = footprint(ref, n, x, y)
    pad(fp, 1, x, y, n, "circle", (SMALL_PAD, SMALL_PAD), SMALL_DRILL)
# lining bond: on the main - strip (the battery - / radio - join), sized for fault current, not a signal pad
fp = footprint("TP5", "LINING", 10.4, gy)
pad(fp, 1, 10.4, gy, "GND", "circle", (LINING_PAD, LINING_PAD), LINING_DRILL)

# ------------------------------------------------------------------ copper
inset = 0.4
g0, g1 = GND_STRIP
for layer in (pcbnew.F_Cu, pcbnew.B_Cu):
    zone("GND", layer, [(inset, g0), (BW - inset, g0), (BW - inset, g1), (inset, g1)], 3)
    zone("BAT_POS", layer, [(inset, POS_Y0), (POUR_EDGE, POS_Y0), (POUR_EDGE, POS_Y1), (inset, POS_Y1)], 3)
    zone("RAD_POS", layer, [(BW - POUR_EDGE, POS_Y0), (BW - inset, POS_Y0), (BW - inset, POS_Y1),
                            (BW - POUR_EDGE, POS_Y1)], 3)
# the rest of both layers is ground fill for screening (carries no load current)
body = [(inset, inset), (BW - inset, inset), (BW - inset, BH - CHAMFER - 0.2), (BW - CHAMFER - 0.2, BH - inset),
        (CHAMFER + 0.2, BH - inset), (inset, BH - CHAMFER - 0.2)]
zone("GND", pcbnew.F_Cu, body, 1)
zone("GND", pcbnew.B_Cu, body, 1)
# keep copper away from the nylon screw heads and spacers on both layers
import math
for (x, y, r) in [(MOUNT_X[0], HOLE_Y, 3.2), (MOUNT_X[1], HOLE_Y, 3.2)]:
    z = pcbnew.ZONE(board)
    z.SetIsRuleArea(True)
    z.SetDoNotAllowCopperPour(True)
    z.SetDoNotAllowVias(True)
    z.SetDoNotAllowTracks(True)
    z.SetDoNotAllowPads(False)
    z.SetDoNotAllowFootprints(False)
    ls = pcbnew.LSET()
    ls.AddLayer(pcbnew.F_Cu)
    ls.AddLayer(pcbnew.B_Cu)
    z.SetLayerSet(ls)
    ol = z.Outline()
    ol.NewOutline()
    for k in range(24):
        a = 2 * math.pi * k / 24
        ol.Append(FMM(50 + x + r * math.cos(a)), FMM(OY - y - r * math.sin(a)))
    board.Add(z)

# no copper under the shunt bodies, between the A and B pads (top layer)
z = pcbnew.ZONE(board)
z.SetIsRuleArea(True)
z.SetDoNotAllowCopperPour(True)
z.SetDoNotAllowVias(True)
z.SetDoNotAllowTracks(False)
z.SetDoNotAllowPads(False)
z.SetDoNotAllowFootprints(False)
z.SetLayer(pcbnew.F_Cu)
ol = z.Outline()
ol.NewOutline()
for (x, y) in [(CX - SH_PITCH / 2 + 1.0, POS_Y0), (CX + SH_PITCH / 2 - 1.0, POS_Y0),
               (CX + SH_PITCH / 2 - 1.0, SH_Y[1] + SH_PAD[1] / 2), (CX - SH_PITCH / 2 + 1.0, SH_Y[1] + SH_PAD[1] / 2)]:
    ol.Append(FMM(50 + x), FMM(OY - y))
board.Add(z)

# stitching vias: tie each 10 A copper area's two layers together along the current path
for x in (7.2, 9.4, 11.4):
    for y in (6.3, 8.6, 12.9):
        if (x, y) != (11.4, 8.6):
            via(x, y, "BAT_POS")
            via(BW - x, y, "RAD_POS")
via(10.6, 11.0, "BAT_POS")
for x in (13.4, 15.2):
    for y in (1.2, 4.0):
        via(x, y, "GND")
via(7.2, 1.2, "GND")
via(BW - 7.2, 1.2, "GND")
for (x, y) in [(5.6, 15.0), (BW - 5.6, 15.0), (11.6, 16.2), (BW - 11.6, 16.2), (3.0, 19.6), (BW - 3.0, 19.6)]:
    via(x, y, "GND")

# join the upper ground fill to the - strip: a track up the centre channel, between the R1 and R2 leads
track(CX, POS_Y0, CX, R_Y0 + 2.4, "GND", 0.4, pcbnew.B_Cu)

# ------------------------------------------------------------------ silkscreen
F, B = pcbnew.F_SilkS, pcbnew.B_SilkS
text("BAT-", 8.0, WIRE_Y[0] + 1.25, h=0.8)
text("RAD-", BW - 8.0, WIRE_Y[0] + 1.25, h=0.8)
text("BAT+", 8.3, WIRE_Y[1] - 1.8, h=0.8)
text("RAD+", BW - 8.3, WIRE_Y[1] - 1.8, h=0.8)
text("ESP", BW - 10.4, gy - 1.5, h=0.8)
text("LINING", 14.2, gy, h=0.8)
text("VBS", BW - 8.6, 11.0, h=0.8)
text("R1", R_X[0] - 2.1, R_Y0 + 3.8)
text("R2", R_X[1] + 2.1, R_Y0 + 3.8)
text("2x10m", CX, (SH_Y[0] + SH_Y[1]) / 2, angle=90)
# underside: where the INA226 module sits
x0, y0 = MOD_X0, MOD_Y0
poly([(x0, y0), (x0 + MOD_W, y0), (x0 + MOD_W, y0 + MOD_H), (x0, y0 + MOD_H)], B, 0.12)
text("MW0PDV shunt board v2.3", CX, y0 + 9.5, B, h=0.8)
text("INA226 below, chip side up", CX, y0 + 7.8, B, h=0.8)

# ------------------------------------------------------------------ fill, check, export
pcb = os.path.join(HERE, "shunt-board.kicad_pcb")
board.Save(pcb)
board = pcbnew.LoadBoard(pcb)          # the zone filler needs a board loaded from file
pcbnew.ZONE_FILLER(board).Fill(board.Zones())
board.Save(pcb)

pcbnew.WriteDRCReport(board, os.path.join(HERE, "drc.txt"), pcbnew.EDA_UNITS_MILLIMETRES, True)

gdir = os.path.join(HERE, "gerbers")
shutil.rmtree(gdir, ignore_errors=True)
os.makedirs(gdir)
layers = "F.Cu,B.Cu,F.Paste,F.SilkS,B.SilkS,F.Mask,B.Mask,Edge.Cuts"
subprocess.run(["kicad-cli", "pcb", "export", "gerbers", "--layers", layers, "--no-x2",
                "--subtract-soldermask", "-o", gdir + "/", pcb], check=True, capture_output=True)
subprocess.run(["kicad-cli", "pcb", "export", "drill", "--format", "excellon", "--excellon-separate-th",
                "--drill-origin", "absolute", "--generate-map", "--map-format", "pdf", "-o", gdir + "/", pcb],
               check=True, capture_output=True)
with zipfile.ZipFile(os.path.join(HERE, "shunt-board-gerbers.zip"), "w", zipfile.ZIP_DEFLATED) as zf:
    for f in sorted(os.listdir(gdir)):
        if not f.endswith(".pdf"):
            zf.write(os.path.join(gdir, f), f)
subprocess.run(["kicad-cli", "pcb", "export", "pdf", "--layers", "F.Cu,F.SilkS,B.SilkS,Edge.Cuts",
                "--include-border-title", "-o", os.path.join(HERE, "shunt-board-1to1.pdf"), pcb],
               check=True, capture_output=True)
print("done:", pcb)
