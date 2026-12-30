"""Builds the ship radio with a hologram: python tools/make_bordfunk.py  ->  resources/models/Bordfunk.glb

Dark case with armour wings, amber display, honeycomb loudspeaker, glowing dials and a spectrum hologram on top.
The hologram consists of thin glowing solids, because models have no transparency.
Uses the helpers of make_radios.py and make_satcom.py. Units: meters; the front faces +Z.
"""
import math

import numpy as np
from PIL import Image, ImageChops, ImageDraw, ImageFilter, ImageFont

from make_radios import FONTS, Material, Mesh, lathe, rot, save, srgb, text, to_image
from make_satcom import BACK, BOTTOM, FRONT, TOP, bolt_mark, bolts, cut, face, frame, inset, lift, plate, rod, seam, steel, toward

ORANGE, DEEP, BLUE, WHITE = (255, 134, 24), (150, 66, 10), (70, 196, 240), (255, 240, 220)


def din(size, style="Bold SemiCondensed"):
    f = ImageFont.truetype(FONTS + "bahnschrift.ttf", size)
    f.set_variation_by_name(style)
    return f


# ------------------------------------------------------------------------------------ geometry

def arc(mesh, mat, r0, r1, a0, a1, z, center=(0, 0), seg=48):
    """Flat piece of a ring, angles in degrees."""
    a = np.radians(np.linspace(a0, a1, seg + 1))
    cs = np.column_stack([np.cos(a), np.sin(a)])
    p = np.vstack([cs * r0, cs * r1]) + np.array(center)
    n = seg + 1
    mesh.add(mat, lift(p, z), np.tile([0, 0, 1], (2 * n, 1)), p * 3, [v for k in range(seg) for v in (k, n + k, n + k + 1, k, n + k + 1, k + 1)])


def hoop(mesh, mat, r, thick, R=np.eye(3), center=(0, 0, 0), seg=64, sides=6):
    m = Mesh()
    lathe(m, mat, [(r + thick * math.cos(a), thick * math.sin(a)) for a in np.linspace(0, 2 * math.pi, sides + 1)], seg=seg)
    mesh.merge(m, R, center)


def thick(mesh, mat, pts, z0, z1, bevel, edge):
    """Plate with beveled edges on both sides."""
    pts, mid = np.array(pts, float), (z0 + z1) / 2
    plate(mesh, mat, pts, mid, z1, bevel, edge)
    b = Mesh()
    plate(b, mat, (pts * [-1, 1])[::-1], -mid, -z0, bevel, edge)
    mesh.merge(b, BACK)


def ball(mesh, mat, r, center, n=12):
    m = Mesh()
    lathe(m, mat, [(r * math.sin(a), -r * math.cos(a)) for a in np.linspace(0, math.pi, n)], seg=2 * n)
    mesh.merge(m, np.eye(3), center)


def dial(mesh, center, z, r, mats, ribs, glow, point):
    """Knob with a grip, a light dot line on it and a glowing arc around."""
    body, edge, lamp, dark = mats
    m = Mesh()
    lathe(m, dark, [(r * 1.18, 0), (r * 1.18, 0.0012), None, (r * 1.18, 0.0012), (r, 0.0012)], seg=56)
    lathe(m, edge, [(r * 1.04, 0.001), (r * 1.04, 0.0045), (r * 1.0, 0.0055), None, (r * 1.0, 0.0055), (r * 0.8, 0.0055)], seg=56)
    gear = []
    for k in range(ribs):
        for u, q in ((0.0, 0.975), (0.12, 1.0), (0.5, 1.0), (0.62, 0.975), (0.66, 0.92), (0.96, 0.92)):
            a = 2 * math.pi * (k + u) / ribs
            gear.append((r * q * 0.97 * math.cos(a), r * q * 0.97 * math.sin(a)))
    h = r * 0.95
    plate(m, body, gear, 0.004, h, r * 0.06, edge)
    lathe(m, body, [(r * 0.84, h - 0.0005), (r * 0.80, h + r * 0.07), None, (r * 0.80, h + r * 0.07), (r * 0.62, h + r * 0.07), None,
                    (r * 0.62, h + r * 0.07), (r * 0.58, h + r * 0.03), None, (r * 0.58, h + r * 0.03), (0, h + r * 0.03)], seg=48)
    n = Mesh()
    plate(n, lamp, cut(r * 0.10, r * 0.40, r * 0.03, (0, r * 0.70)), h, h + r * 0.10, 0.0002)
    m.merge(n, rot("z", point - 90))
    arc(m, lamp, r * glow[0], r * glow[1], glow[2], glow[3], 0.0010)
    mesh.merge(m, np.eye(3), (*center, z))


# ------------------------------------------------------------------------------------ textures

def display(w=1600, h=900):
    im = Image.new("RGB", (w, h), (13, 8, 7))
    d = ImageDraw.Draw(im)
    gen = np.random.default_rng(3)
    small, mid = din(34), din(44)
    glow = Image.new("RGB", (w, h))
    peak, x0, x1, base = 918, 50, 1550, 690
    for x in range(x0, x1 + 1, 50):
        d.line([(x, 420), (x, base)], fill=(48, 24, 12), width=1)
    for y in range(420, base + 1, 45):
        d.line([(x0, y), (x1, y)], fill=(48, 24, 12), width=1)
    for t, last in ((ImageDraw.Draw(glow), False), (d, True)):
        gen = np.random.default_rng(3)
        # head line
        t.polygon([(40, 40), (520, 40), (476, 102), (40, 102)], fill=ORANGE)
        if last:
            text(d, (62, 71), "BORDFUNK", din(52), (26, 12, 4), "lm")
        text(t, (560, 72), "KANAL 07", mid, WHITE, "lm")
        text(t, (1560, 72), "EMPFANG STABIL", mid, BLUE, "rm")
        t.line([(40, 122), (1560, 122)], fill=DEEP, width=4)
        # frequency and station
        text(t, (46, 164), "FREQUENZ", small, ORANGE, "lm")
        text(t, (40, 292), "104.70", din(218), ORANGE, "lm")
        text(t, (58 + d.textlength("104.70", font=din(218)), 344), "MHz", din(82), ORANGE, "lm")
        text(t, (838, 164), "SENDER", small, ORANGE, "lm")
        text(t, (836, 226), "DEEP SPACE FM", din(92), WHITE, "lm")
        text(t, (838, 296), "SIGNALQUELLE  4,2 LJ", mid, ORANGE, "lm")
        for k in range(24):
            x = 838 + k * 30
            t.rectangle([x, 334, x + 22, 366], fill=ORANGE if k < 18 else (70, 32, 10))
        # spectrum out of small blocks
        for x in range(x0 + 4, x1 - 8, 13):
            u = lambda c, s: math.exp(-((x - c) / s) ** 2)
            v = 46 + 120 * u(390, 95) + 95 * u(1290, 150) + 30 * u(640, 160) + 26 * math.sin(x * 0.02) * math.sin(x * 0.007)
            v *= gen.uniform(0.72, 1.12)
            blue = abs(x + 4 - peak) < 46
            if blue:
                v = 60 + 235 * math.exp(-((x + 4 - peak) / 26) ** 2)
            for y in range(0, int(v), 11):
                c = BLUE if blue else WHITE if v > 150 and y > v - 24 else ORANGE
                t.rectangle([x, base - y - 8, x + 9, base - y], fill=c)
        t.line([(peak, 408), (peak, base)], fill=BLUE, width=5)
        t.polygon([(peak - 16, 742), (peak + 16, 742), (peak, 712)], fill=BLUE)
        t.line([(x0, base + 8), (x1, base + 8)], fill=ORANGE, width=4)
        for k in range(91):
            x = x0 + 10 + k * 16.4
            t.line([(x, base + 8), (x, base + (34 if k % 10 == 0 else 24 if k % 5 == 0 else 17))], fill=ORANGE, width=3)
            if k % 10 == 0:
                text(t, (x, base + 58), str(94 + k // 5), small, ORANGE)
        # foot line
        text(t, (46, 832), "LAUTSTÄRKE", mid, ORANGE, "lm")
        for k in range(18):
            x = 300 + k * 20
            t.rectangle([x, 812, x + 13, 852], fill=ORANGE if k < 12 else (70, 32, 10))
        text(t, (712, 832), "RAUSCHFILTER", mid, ORANGE, "lm")
        text(t, (978, 832), "AKTIV", mid, WHITE, "lm")
        text(t, (1560, 832), "VERSCHLÜSSELT", mid, WHITE, "rm")
        if not last:
            glow = glow.filter(ImageFilter.GaussianBlur(12)).point(lambda v: int(v * 0.6))
            im.paste(ImageChops.add(im, glow))
    a = np.asarray(im).astype(float)
    a[::4] *= 0.88
    return to_image(a)


def key(label, color, w=300, h=170):
    im = Image.new("RGB", (w, h), (15, 14, 15))
    d = ImageDraw.Draw(im)
    d.rectangle([8, 8, w - 9, h - 9], outline=tuple(v // 4 for v in color), width=4)
    f = din(84 if len(label) < 4 else 72, "Bold")
    halo = Image.new("RGB", (w, h))
    text(ImageDraw.Draw(halo), (w / 2, h / 2), label, f, color)
    im = ImageChops.add(im, halo.filter(ImageFilter.GaussianBlur(9)).point(lambda v: int(v * 0.7)))
    text(ImageDraw.Draw(im), (w / 2, h / 2), label, f, color)
    return im


# ------------------------------------------------------------------------------------ the radio

def hologram(m, cx, y, cz, glow, dim, blue, core):
    """Spectrum ring, wire globe and orbits above the projector."""
    flat = TOP
    lift_, R = 0.030, 0.078
    rng = np.random.default_rng(11)
    for r, t, mat in ((R, 0.0010, glow), (R - 0.0055, 0.0005, dim), (R * 0.72, 0.0005, dim), (R * 0.45, 0.0005, dim)):
        hoop(m, mat, r, t, flat, (cx, y + lift_, cz), 96)
    for k in range(20):  # light beam: lines from the projector to the ring
        a = 2 * math.pi * k / 20
        v = np.array([math.cos(a), 0, math.sin(a)])
        rod(m, dim, v * 0.026 + (cx, y + 0.002, cz), v * R + (cx, y + lift_, cz), 0.00035, 4)
    n = 76
    for k in range(n):
        a = 2 * math.pi * k / n
        deg = (math.degrees(a) + 360) % 360  # 270 is the back, 180 the left
        peak = math.exp(-(((deg - 246) / 17) ** 2))
        hgt = 0.0085 + 0.006 * rng.random() + 0.034 * peak + 0.008 * math.exp(-(((deg - 100) / 40) ** 2)) + 0.004 * math.sin(k * 0.9)
        is_blue = 238 < deg < 258
        b, w = Mesh(), 0.0011
        p = [(-w, -w), (w, -w), (w, w), (-w, w)]
        lo, hi = lift(p, 0.0012), lift(p, max(hgt, 0.004))
        for i in range(4):
            face(b, blue if is_blue else glow, [lo[i], lo[(i + 1) % 4], hi[(i + 1) % 4], hi[i]])
        face(b, blue if is_blue else glow, hi)
        m.merge(b, rot("y", -math.degrees(a)) @ flat, (cx + (R - 0.003) * math.cos(a), y + lift_, cz + (R - 0.003) * math.sin(a)))
    c, r = np.array([cx, y + lift_ + 0.030, cz]), 0.021
    for k in range(6):
        hoop(m, glow, r, 0.00045, rot("z", 14) @ rot("y", k * 30), c, 40, 4)
    for s in (-0.75, -0.4, 0.0, 0.4, 0.75):
        hoop(m, glow, r * math.sqrt(1 - s * s), 0.00045, rot("z", 14) @ flat, c + rot("z", 14) @ np.array([0, r * s, 0]), 40, 4)
    ball(m, core, 0.0078, c)
    ellipse = np.diag([1.0, 0.62, 1.0])
    for mat, R1 in ((glow, rot("z", 28) @ rot("x", 62)), (blue, rot("z", -38) @ rot("x", 66))):
        hoop(m, mat, 0.034, 0.0006, R1 @ ellipse, c, 72, 5)
    ball(m, blue, 0.0018, c + rot("z", -38) @ rot("x", 66) @ np.array([0.034, 0, 0]), 7)
    ball(m, core, 0.0018, c + rot("z", 28) @ rot("x", 62) @ np.array([-0.034, 0, 0]), 7)


def bordfunk():
    m = Mesh()
    W, H, D = 0.360, 0.155, 0.130
    f = D / 2
    paint = steel(512, 512, 58, 2.0)
    body = Material([1, 1, 1], 0.46, 0.35, image=paint)
    wing = Material([0.82, 0.82, 0.84], 0.40, 0.45, image=paint)
    edge = Material(srgb(116, 117, 121), 0.34, 0.6)
    black = Material(srgb(13, 13, 14), 0.5)
    knob = Material(srgb(38, 38, 41), 0.42, 0.3)
    metal = Material(srgb(150, 152, 158), 0.28, 0.9)
    lamp = Material(srgb(*ORANGE), 0.4, emit=1.0)
    bright = Material(srgb(255, 176, 60), 0.4, emit=1.0)
    dim = Material(srgb(190, 84, 14), 0.4, emit=1.0)
    blue = Material(srgb(*BLUE), 0.4, emit=1.0)
    core = Material(srgb(255, 226, 150), 0.4, emit=1.0)

    # ---- case with a painted front
    thick(m, body, cut(W, H, 0.014), -f, f - 0.004, 0.003, edge)
    px = 4600
    im = steel(int(0.348 * px), int(0.143 * px), 62, 1.4)
    d = ImageDraw.Draw(im)
    w, h = im.size
    at = lambda x, y: (w / 2 + x * px, h / 2 - y * px)
    for x in (-0.0965, 0.1035):
        seam(d, [at(x, 0.08), at(x, -0.08)])
    seam(d, [at(0.1035, -0.0665), at(0.18, -0.0665)])
    for x, y in ((-0.1665, 0.0635), (-0.1665, -0.0635), (-0.1010, 0.0635), (-0.1010, -0.0635), (0.1080, -0.0600), (0.1665, -0.0600)):
        bolt_mark(d, *at(x, y), 11)
    plate(m, body, cut(0.348, 0.143, 0.011), f - 0.005, f, 0.0014, edge, Material([1, 1, 1], 0.48, 0.3, image=im))

    # ---- honeycomb loudspeaker, lit from behind
    c = np.array([-0.1330, 0.0])
    outer, inner = cut(0.064, 0.116, 0.010), cut(0.058, 0.110, 0.008)
    frame(m, black, outer + c, inner + c, f - 0.001, f + 0.0042, 0.0012, edge)
    plate(m, black, inner + c, f - 0.001, f + 0.0010, 0.0001)
    a = np.radians(np.arange(6) * 60 + 30)
    hexagon = np.column_stack([np.cos(a), np.sin(a)])
    step = 0.0064
    for row in range(-9, 10):
        for col in range(-5, 6):
            x, y = (col + 0.5 * (row % 2)) * step, row * step * 0.866
            if abs(x) < 0.0262 and abs(y) < 0.0520 and abs(x) + abs(y) < 0.0725:
                g = 1 - 0.45 * min(1, math.hypot(x / 0.03, y / 0.055))
                face(m, (lamp, dim)[g < 0.68], lift(hexagon * 0.0027 + c + (x, y), f + 0.0014))

    # ---- display in a glowing frame
    c = np.array([0.0035, 0.0105])
    q = lambda e: inset(np.array([(-0.0965 + 0.012, -0.0545), (0.0965 - 0.004, -0.0545), (0.0965, -0.0505), (0.0965, 0.0425), (0.0845, 0.0545),
                                  (-0.0845, 0.0545), (-0.0965, 0.0425), (-0.0965, -0.0425)]), e) + c
    frame(m, black, q(0), q(0.0070), f - 0.001, f + 0.0060, 0.0014, edge)
    plate(m, black, q(0.0064), f - 0.001, f + 0.0030, 0.0001, front=Material([1, 1, 1], 0.12, image=display(), emit=0.97))
    o, i = q(0.0022), q(0.0042)  # light strip, open at the lower right
    for k in range(8):
        if k in (0, 1, 2):
            continue
        j = (k + 1) % 8
        face(m, bright, [*lift(np.array([o[k], o[j], i[j], i[k]]), f + 0.0063)])

    # ---- keys below
    names = (("SCAN", BLUE), ("BAND", ORANGE), ("I", ORANGE), ("II", ORANGE), ("III", ORANGE), ("SOS", (255, 44, 32)), ("AUX", ORANGE), ("PWR", ORANGE))
    for k, (label, col) in enumerate(names):
        x = -0.0790 + k * 0.0236
        plate(m, black, cut(0.0222, 0.0142, 0.0015, (x, -0.0570)), f - 0.001, f + 0.0012, 0.0004)
        plate(m, black, cut(0.0208, 0.0126, 0.0014, (x, -0.0570)), f, f + 0.0058, 0.0010, edge,
              Material([1, 1, 1], 0.4, image=key(label, col), emit=0.92))

    # ---- tuning dial and two small knobs
    mats = (knob, edge, lamp, black)
    c = np.array([0.1370, 0.0165])
    dial(m, c, f, 0.0205, mats, 22, (1.24, 1.38, 62, 318), 58)
    for k in range(41):  # scale
        a = math.radians(-35 + k * 250 / 40)
        major = k % 5 == 0
        v, r0, r1 = np.array([math.cos(a), math.sin(a)]), 0.0296, 0.0338 if major else 0.0318
        s = np.array([-v[1], v[0]]) * (0.00055 if major else 0.00032)
        face(m, lamp, lift(np.array([v * r0 - s, v * r1 - s, v * r1 + s, v * r0 + s]) + c, f + 0.0006))
    for x, point in ((0.1205, 70), (0.1535, 25)):
        dial(m, (x, -0.0375), f, 0.0088, mats, 12, (1.26, 1.50, 40, 250), point)
    plate(m, Material(srgb(188, 78, 22), 0.55, 0.1), cut(0.058, 0.0050, 0.0012, (0.1370, 0.0605)), f - 0.001, f + 0.0010, 0.0004)

    # ---- armour wings with light chevrons
    right = np.array([(0.166, -0.088), (0.199, -0.079), (0.216, -0.056), (0.216, -0.034), (0.204, 0.000), (0.216, 0.034), (0.216, 0.060), (0.206, 0.073), (0.166, 0.094)])
    for side in (1, -1):
        s = lambda p: np.array(p) if side > 0 else (np.array(p) * [-1, 1])[::-1]
        thick(m, wing, s(right), -f - 0.004, f + 0.012, 0.0028, edge)
        z = f + 0.012
        for y in (1, -1):
            strip = np.array([(0.1905, 0), (0.1960, 0), (0.2055, 0.031), (0.2000, 0.031)]) * [1, y]
            plate(m, bright, s(strip if y > 0 else strip[::-1]), z - 0.0005, z + 0.0008, 0.0003)
        bolts(m, metal, [(side * 0.1960, 0.0600), (side * 0.1960, -0.0600), (side * 0.1760, 0.0790), (side * 0.1760, -0.0750)], z, 0.0032)
        t = Mesh()  # reinforcement on the outside
        for z0 in (-0.045, -0.015, 0.015):
            plate(t, black, cut(0.018, 0.022, 0.004, (-side * z0, 0.0465)), 0.2150, 0.2180, 0.0008, edge)
            plate(t, black, cut(0.018, 0.016, 0.004, (-side * z0, -0.0450)), 0.2150, 0.2180, 0.0008, edge)
        m.merge(t, rot("y", 90 * side))

    # ---- top: fins, projector, antennas
    top = H / 2
    t = Mesh()
    plate(t, wing, cut(0.262, 0.080, 0.010, (0, 0.002)), top - 0.001, top + 0.0045, 0.0016, edge)
    for sx in (-1, 1):
        for k in range(5):
            x = sx * (0.058 + k * 0.0145)
            plate(t, black, np.array([(x - 0.0068, -0.026), (x + 0.0012, -0.026), (x + 0.0068, 0.030), (x - 0.0012, 0.030)]), top + 0.004, top + 0.0095, 0.0011, edge)
    y = top + 0.0045
    lathe(t, body, [(0.0400, 0), (0.0400, 0.0050), (0.0385, 0.0065), None, (0.0385, 0.0065), (0.0340, 0.0065), None, (0.0340, 0.0065), (0.0325, 0.0050), None,
                    (0.0325, 0.0050), (0, 0.0050)], (0, 0, y), 64)
    lathe(t, bright, [(0.0330, 0.0050), (0.0326, 0.0062), (0.0300, 0.0062), (0.0296, 0.0048)], (0, 0, y), 64)
    lathe(t, knob, [(0.0270, 0.004), (0.0270, 0.0072), (0.0260, 0.0080), None, (0.0260, 0.0080), (0.0180, 0.0080)], (0, 0, y), 48)
    lathe(t, core, [(0.0182, 0.0078), (0.0170, 0.0090), (0.0090, 0.0098), (0, 0.0100)], (0, 0, y), 40)
    for x, by, l, r in ((0.128, -0.024, 0.150, 0.0011), (0.108, -0.030, 0.082, 0.0008)):
        lathe(t, knob, [(0.0062, 0), (0.0062, 0.0120), (0.0050, 0.0135), None, (0.0050, 0.0135), (0.0032, 0.0135), (0.0028, 0.020), None, (0.0028, 0.020), (0, 0.020)], (x, -by, top), 24)
        lathe(t, metal, [(r * 1.5, 0.018), (r * 1.5, l * 0.45), None, (r * 1.5, l * 0.45), (r, l * 0.45), (r, l), None, (r, l), (0, l)], (x, -by, top), 12)
        if l > 0.1:
            plate(t, lamp, cut(0.0062, 0.0062, 0.0012, (x, -by)), top + l, top + l + 0.0066, 0.0010)
        else:
            lathe(t, metal, [(0.0014, l - 0.001), (0.0014, l + 0.002), (0, l + 0.0025)], (x, -by, top), 10)
    m.merge(t, TOP)
    hologram(m, 0, y + 0.009, 0, lamp, dim, blue, core)

    # ---- feet and back
    t = Mesh()
    for x in (-0.115, 0.115):
        for z in (-0.036, 0.036):
            plate(t, black, cut(0.050, 0.030, 0.005, (x, z)), H / 2 - 0.001, H / 2 + 0.0130, 0.0022, edge)
    m.merge(t, BOTTOM)
    t = Mesh()
    frame(t, wing, cut(0.170, 0.096, 0.010, (0.058, 0)), cut(0.156, 0.082, 0.006, (0.058, 0)), f - 0.001, f + 0.0040, 0.0014, edge)
    plate(t, black, cut(0.158, 0.084, 0.006, (0.058, 0)), f - 0.001, f + 0.0006, 0.0001)
    for k in range(9):
        plate(t, body, cut(0.154, 0.0048, 0.001, (0.058, -0.0344 + k * 0.0086)), f, f + 0.0032, 0.0009, edge)
    plate(t, wing, cut(0.094, 0.096, 0.010, (-0.092, 0)), f - 0.001, f + 0.0040, 0.0014, edge)
    for x, yy in ((-0.116, 0.022), (-0.092, 0.022), (-0.068, 0.022), (-0.116, -0.012), (-0.092, -0.012), (-0.068, -0.012)):
        r = 0.0085
        lathe(t, metal, [(r, 0), (r, 0.0070), None, (r, 0.0070), (r * 0.7, 0.0070), None, (r * 0.7, 0.0070), (r * 0.7, 0.003), None, (r * 0.7, 0.003), (0, 0.003)], (x, yy, f + 0.004), 28)
    plate(t, lamp, cut(0.060, 0.0030, 0.0008, (-0.092, -0.0350)), f + 0.0038, f + 0.0048, 0.0003)
    m.merge(t, BACK)
    return m


if __name__ == "__main__":
    save(bordfunk(), "Bordfunk")
