"""Builds the satcom receiver: python tools/make_satcom.py  ->  resources/models/Satellitenradio.glb

A sci-fi radio for the cockpit: armoured case, amber screen, big knob on the right end, folding dish on top.
Uses the helpers of make_radios.py. Units: meters; the front faces +Z.
"""
import math

import numpy as np
from PIL import Image, ImageChops, ImageDraw, ImageFilter

import make_radios as base
from make_radios import Material, Mesh, disc, font, lathe, noise, rot, save, srgb, text, to_image

rng = np.random.default_rng(21)
AMBER, AMBER_DIM, PAINT = (255, 138, 34), (168, 74, 14), (204, 136, 40)
FRONT, TOP, RIGHT, LEFT, BACK, BOTTOM = np.eye(3), rot("x", -90), rot("y", 90), rot("y", -90), rot("y", 180), rot("x", 90)
PX = 4200  # texture pixels per meter


# ------------------------------------------------------------------------------------ geometry (flat shaded)

def face(mesh, mat, p, uv=None):
    """Convex polygon, counter-clockwise seen from outside."""
    p = np.array(p, float)
    n = np.cross(p[1] - p[0], p[2] - p[0])
    if np.linalg.norm(n) < 1e-14:
        n = np.cross(p[2] - p[0], p[-1] - p[0])
    n = n / max(np.linalg.norm(n), 1e-12)
    if uv is None:  # steel: planar, seen along the main direction
        a = np.argmax(np.abs(n))
        uv = np.delete(p, a, 1) * 3.0
    mesh.add(mat, p, np.tile(n, (len(p), 1)), uv, [v for i in range(1, len(p) - 1) for v in (0, i, i + 1)])


def inset(pts, d):
    """Moves every edge of a counter-clockwise outline inwards by d."""
    pts = np.array(pts, float)
    out = []
    for i in range(len(pts)):
        a, b, c = pts[i - 1], pts[i], pts[(i + 1) % len(pts)]
        e, f = (b - a) / np.linalg.norm(b - a), (c - b) / np.linalg.norm(c - b)
        n, m = np.array([-e[1], e[0]]), np.array([-f[1], f[0]])
        out.append(b + (n + m) * d / (1 + n @ m))
    return np.array(out)


def lift(pts, z):
    return np.column_stack([pts, np.full(len(pts), z)])


def ring(mesh, mat, lo, hi):
    for i in range(len(lo)):
        j = (i + 1) % len(lo)
        face(mesh, mat, [lo[i], lo[j], hi[j], hi[i]])


def plate(mesh, mat, pts, z0, z1, bevel=0.0012, edge=None, front=None):
    """Prism with a beveled front edge. front: material whose texture fills the outline's box once."""
    pts = np.array(pts, float)
    top = inset(pts, bevel)
    ring(mesh, mat, lift(pts, z0), lift(pts, z1 - bevel))
    ring(mesh, edge or mat, lift(pts, z1 - bevel), lift(top, z1))
    lo, size = pts.min(0), np.ptp(pts, 0)
    c = np.vstack([[top.mean(0)], top])
    uv = np.column_stack([(c[:, 0] - lo[0]) / size[0], 1 - (c[:, 1] - lo[1]) / size[1]]) if front else c * 3.0
    mesh.add(front or mat, lift(c, z1), np.tile([0, 0, 1], (len(c), 1)), uv,
             [v for i in range(len(top)) for v in (0, 1 + i, 1 + (i + 1) % len(top))])


def frame(mesh, mat, outer, inner, z0, z1, bevel=0.0012, edge=None, inside=None):
    """Raised frame between two outlines with the same number of points."""
    o, i = inset(outer, bevel), inset(inner, -bevel)
    ring(mesh, mat, lift(outer, z0), lift(outer, z1 - bevel))
    ring(mesh, edge or mat, lift(outer, z1 - bevel), lift(o, z1))
    ring(mesh, mat, lift(o, z1), lift(i, z1))
    ring(mesh, edge or mat, lift(i, z1), lift(inner, z1 - bevel))
    ring(mesh, inside or mat, lift(inner, z1 - bevel), lift(inner, z0))


def cut(w, h, c, center=(0, 0)):
    """Rectangle with cut corners; c: one size or (bottom right, top right, top left, bottom left)."""
    a, b, e, f = (c,) * 4 if np.isscalar(c) else c
    w, h = w / 2, h / 2
    return np.array([(w - a, -h), (w, a - h), (w, h - b), (w - b, h), (e - w, h), (-w, h - e), (-w, f - h), (f - w, -h)]) + np.array(center)


def sweep(mesh, mat, path, half, up=(0, 1, 0), smooth=False, sides=4, flat=1.0):
    """Bar (4 sides with cut edges) or cable (smooth, more sides) along a path."""
    path, up = np.array(path, float), np.array(up, float)
    if smooth:
        a = np.linspace(0, 2 * math.pi, sides, endpoint=False)
        sec = np.column_stack([np.cos(a), np.sin(a)]) * half
    else:
        sec = cut(2 * half, 2 * half * flat, half * 0.45 * min(1, flat))
    rows, normals = [], []
    for i, p in enumerate(path):
        a = path[i] - path[i - 1] if i else path[1] - path[0]
        b = path[i + 1] - path[i] if i + 1 < len(path) else a
        a, b = a / np.linalg.norm(a), b / np.linalg.norm(b)
        t = (a + b) / np.linalg.norm(a + b)
        s = np.cross(up, t)
        s /= np.linalg.norm(s)
        u = np.cross(t, s)
        k = 1 / max(math.sqrt((1 + a @ b) / 2), 0.5)
        rows.append(p + sec[:, :1] * s * k + sec[:, 1:] * u)
        normals.append(sec[:, :1] * s + sec[:, 1:] * u)
    n = len(sec)
    if smooth:
        idx = []
        for r in range(len(rows) - 1):
            for k in range(n):
                a, b, c, d = r * n + k, r * n + (k + 1) % n, (r + 1) * n + k, (r + 1) * n + (k + 1) % n
                idx += [a, b, d, a, d, c]
        mesh.add(mat, np.vstack(rows), np.vstack(normals), np.zeros((n * len(rows), 2)), idx)
    else:
        for r in range(len(rows) - 1):
            ring(mesh, mat, rows[r], rows[r + 1])
    face(mesh, mat, rows[-1])
    face(mesh, mat, rows[0][::-1])


def curve(points, n=20):
    """Smooth line through points (Catmull-Rom)."""
    p = np.array([points[0], *points, points[-1]], float)
    out = []
    for i in range(1, len(p) - 2):
        for t in np.linspace(0, 1, n // (len(p) - 3) + 1, endpoint=False):
            a, b, c, d = p[i - 1:i + 3]
            out.append(0.5 * (2 * b + (c - a) * t + (2 * a - 5 * b + 4 * c - d) * t ** 2 + (3 * b - a - 3 * c + d) * t ** 3))
    return np.array(out + [p[-2]])


def toward(direction):
    """Rotation that turns +Z to the direction, +Y stays up."""
    z = np.array(direction, float) / np.linalg.norm(direction)
    x = np.cross([0, 1, 0], z)
    x /= np.linalg.norm(x)
    return np.column_stack([x, np.cross(z, x), z])


def rod(mesh, mat, a, b, r, seg=16, collar=0.0):
    a, b = np.array(a, float), np.array(b, float)
    l = np.linalg.norm(b - a)
    m = Mesh()
    lathe(m, mat, [(0, 0), (r, 0), None, (r, 0), (r, l), None, (r, l), (0, l)], seg=seg)
    if collar:
        for z in (l * 0.12, l * 0.55):
            lathe(m, mat, [(r, z), (r + collar, z), None, (r + collar, z), (r + collar, z + l * 0.08), None,
                           (r + collar, z + l * 0.08), (r, z + l * 0.08)], seg=seg)
    d = (b - a) / l
    mesh.merge(m, toward(d if abs(d[1]) < 0.999 else d + [1e-3, 0, 0]), a)


# ------------------------------------------------------------------------------------ textures

def steel(w, h, tone=84, scratches=1.0):
    """Worn grey paint: clouds, grime, scratches down to the bare metal."""
    v = tone + noise(w, h, 60, 60) * 5 + noise(w, h, 14, 5) * 2.5 + noise(w, h, 1.2, 1.2) * 1.4
    wear = noise(w, h, 22, 9) + 0.6 * noise(w, h, 4, 3)
    v = np.where(wear > 2.5, v + 34, v)                # chipped paint
    v = v - np.clip(noise(w, h, 40, 90) - 0.7, 0, 2) * 9  # grime
    im = to_image(np.stack([v * 0.985, v, v * 1.045], -1))
    d = ImageDraw.Draw(im)
    for _ in range(int(w * h / 26000 * scratches)):
        x, y, a, l = rng.uniform(0, w), rng.uniform(0, h), rng.normal(0.5, 0.5), rng.uniform(8, 60)
        g = int(rng.choice([46, 128, 146]))
        d.line([(x, y), (x + l * math.cos(a), y + l * math.sin(a))], fill=(g, g, g + 4), width=1)
    return im


def seam(d, pts, w=4):
    """Panel gap: dark line with a light lower edge."""
    d.line([(x + 2, y + 3) for x, y in pts], fill=(134, 136, 142), width=2)
    d.line(pts, fill=(24, 25, 28), width=w)


def bolt_mark(d, x, y, r=9):
    d.ellipse([x - r, y - r, x + r, y + r], fill=(38, 39, 43))
    d.ellipse([x - r + 3, y - r + 2, x + r - 3, y + r - 4], fill=(126, 128, 134))
    d.line([(x - r + 4, y), (x + r - 4, y - 2)], fill=(40, 41, 45), width=2)


def hazard(im, box, step=34):
    """Worn diagonal warning stripes."""
    x0, y0, x1, y1 = box
    w, h = x1 - x0, y1 - y0
    mask = Image.new("L", (w, h), 0)
    d = ImageDraw.Draw(mask)
    for k in range(-h, w + h, step):
        d.polygon([(k, h), (k + step * 0.5, h), (k + step * 0.5 + h * 0.7, 0), (k + h * 0.7, 0)], fill=235)
    worn = Image.fromarray(((noise(w, h, 3, 3) + 0.5 * noise(w, h, 12, 12)) < 1.0).astype(np.uint8) * 255)
    im.paste(PAINT, (x0, y0), ImageChops.multiply(mask, worn))


def stencil(im, xy, s, size, color=PAINT, anchor="lm", bold=True):
    mask = Image.new("L", im.size, 0)
    text(ImageDraw.Draw(mask), xy, s, font("arialbd.ttf" if bold else "arial.ttf", size), 235, anchor)
    worn = Image.fromarray((noise(*im.size, 2, 2) < 1.5).astype(np.uint8) * 255)
    im.paste(color, (0, 0), ImageChops.multiply(mask, worn))


def screen(w=1536, h=640):
    """Amber display: waveform, spectrum, radar and small readouts."""
    im = Image.new("RGB", (w, h), (38, 13, 3))
    d = ImageDraw.Draw(im)
    for x in range(0, w, 32):
        d.line([(x, 0), (x, h)], fill=(66, 25, 6) if x % 128 else (94, 37, 8), width=1)
    for y in range(0, h, 32):
        d.line([(0, y), (w, y)], fill=(66, 25, 6) if y % 128 else (94, 37, 8), width=1)
    glow = Image.new("RGB", (w, h))
    for t, layer in ((ImageDraw.Draw(glow), 1), (d, 0)):
        # waveform with three bursts
        x0, x1, mid = 150, 990, 285
        t.line([(x0 - 40, mid), (x1 + 40, mid)], fill=AMBER, width=3)
        gen = np.random.default_rng(5)
        for x in range(x0, x1, 7):
            u = (x - x0) / (x1 - x0)
            env = 0.10 + 0.62 * math.exp(-((u - 0.17) / 0.055) ** 2) + math.exp(-((u - 0.48) / 0.075) ** 2) \
                + 0.86 * math.exp(-((u - 0.80) / 0.05) ** 2) + 0.28 * math.exp(-((u - 0.33) / 0.05) ** 2)
            a = 178 * env * gen.uniform(0.35, 1) * min(1, 6 * u, 6 * (1 - u))
            t.line([(x, mid - a), (x, mid + a * gen.uniform(0.75, 1))], fill=(255, 170, 74), width=4)
        # curved limits left and right
        t.arc([88, 60, 420, 510], 118, 242, fill=AMBER, width=4)
        t.arc([720, 60, 1052, 510], -62, 62, fill=AMBER, width=4)
        for x in range(150, 990, 11):  # spectrum
            a = 8 + 58 * abs(math.sin(x * 0.013) * math.sin(x * 0.041)) * gen.uniform(0.3, 1)
            t.rectangle([x, 578 - a, x + 6, 578], fill=(214, 100, 22))
        # radar
        cx, cy = 1290, 235
        for r in (142, 100, 58, 22):
            t.ellipse([cx - r, cy - r, cx + r, cy + r], outline=AMBER, width=4 if r in (142, 22) else 2)
        t.line([(cx - 168, cy), (cx + 168, cy)], fill=AMBER, width=2)
        t.line([(cx, cy - 168), (cx, cy + 168)], fill=AMBER, width=2)
        t.pieslice([cx - 140, cy - 140, cx + 140, cy + 140], -72, -40, fill=(196, 88, 18))
        for x, y in ((cx + 64, cy - 78), (cx - 48, cy + 34), (cx + 20, cy + 88)):
            t.ellipse([x - 7, y - 7, x + 7, y + 7], fill=(255, 214, 150))
        # frame parts and readouts
        t.rectangle([176, 26, 420, 44], fill=AMBER)
        t.line([(420, 35), (1010, 35)], fill=AMBER_DIM, width=4)
        t.ellipse([44, 26, 116, 98], outline=AMBER, width=5)
        t.ellipse([62, 44, 98, 80], outline=AMBER, width=4)
        for k in range(9):
            t.rectangle([40, 150 + k * 26, 40 + int(gen.uniform(16, 52)), 160 + k * 26], fill=(214, 100, 22))
        t.rectangle([1092, 566, 1490, 598], outline=AMBER, width=3)
        t.rectangle([1098, 572, 1340, 592], fill=(230, 112, 26))
        f, s = font("consolab.ttf", 34), font("consola.ttf", 26)
        text(t, (1092, 446), "1575.42 MHz", f, (255, 186, 98), "lm")
        text(t, (1092, 490), "L1  LOCK  -127 dBm", s, AMBER, "lm")
        text(t, (1092, 528), "AZ 214.6   EL 38.2", s, AMBER, "lm")
        text(t, (1500, 40), "RX", f, (255, 186, 98), "rm")
        text(t, (440, 62), "SIGNAL // CH 07", s, AMBER, "lm")
        text(t, (150, 610), "0        250       500       750      1000 Hz", font("consola.ttf", 22), AMBER_DIM, "lm")
        if layer:
            glow = glow.filter(ImageFilter.GaussianBlur(13)).point(lambda v: int(v * 0.75))
            im.paste(ImageChops.add(im, glow))
    arr = np.asarray(im).astype(float)
    arr[::4] *= 0.86  # scan lines
    yy, xx = np.mgrid[-1:1:h * 1j, -1:1:w * 1j]
    return to_image(arr * (1.04 - 0.22 * (xx ** 4 + yy ** 4))[..., None])


def gold_mesh(size=512):
    v = np.array([208, 174, 92])[None, None] + (noise(size, size, 70, 70) * 7)[..., None] * np.array([1, 0.9, 0.5])
    im = to_image(np.broadcast_to(v, (size, size, 3)))
    d = ImageDraw.Draw(im)
    for k in range(0, size, 32):
        for a, b in (((k, 0), (k, size)), ((0, k), (size, k))):
            d.line([a, b], fill=(132, 94, 30), width=4)
            d.line([(a[0] + 4, a[1] + 4), (b[0] + 4, b[1] + 4)], fill=(236, 200, 112), width=2)
    return im


# ------------------------------------------------------------------------------------ the receiver

def bolts(mesh, mat, points, z, r=0.0036):
    for x, y in points:
        a = np.radians(np.arange(6) * 60 + 17)
        plate(mesh, mat, np.column_stack([np.cos(a), np.sin(a)]) * r + (x, y), z - 0.001, z + 0.0018, 0.0006)


def vent(mesh, w, h, n, z, mats, center=(0, 0), lean=0.35):
    """Framed opening with slats running upwards."""
    body, edge, dark = mats
    c = np.array(center)
    outer, inner = cut(w, h, 0.005), cut(w - 0.009, h - 0.009, 0.003)
    frame(mesh, body, outer + c, inner + c, z - 0.001, z + 0.003, 0.0010, edge)
    plate(mesh, dark, inner + c, z - 0.001, z + 0.0004, 0.0001)
    for k in range(n):
        x = (k + 0.5) / n * (w - 0.012) - (w - 0.012) / 2
        hw, hh, s = (w - 0.012) / n * 0.27, h / 2 - 0.0045, lean * 0.006
        plate(mesh, body, np.array([(x - hw - s, -hh), (x + hw - s, -hh), (x + hw + s, hh), (x - hw + s, hh)]) + c, z, z + 0.0024, 0.0007, edge)


def satcom():
    m = Mesh()
    L, H, D = 0.420, 0.172, 0.205  # case without handles and dish
    body = Material([1, 1, 1], 0.50, 0.25, image=steel(512, 512, 82, 2.5))
    cap = Material([0.72, 0.72, 0.74], 0.46, 0.30, image=body.image)
    edge = Material(srgb(182, 185, 192), 0.34, 0.5)       # worn, bare edges
    dark = Material(srgb(17, 18, 21), 0.6)
    grip = Material(srgb(116, 119, 126), 0.40, 0.45)
    metal = Material(srgb(158, 161, 168), 0.28, 0.9)
    lamp = Material(srgb(*AMBER), 0.4, emit=1.0)
    mats = (body, edge, dark)

    # ---- middle part: profile (depth, height) along X
    fy, cf = H - 0.012, 0.030  # height, cut of the upper front edge
    prof = lambda d, h, a, b: np.array([(d / 2 - b, -h / 2), (d / 2, b - h / 2), (d / 2, h / 2 - b), (d / 2 - b, h / 2),
                                        (a - d / 2, h / 2), (-d / 2, h / 2 - a), (-d / 2, b - h / 2), (b - d / 2, -h / 2)])
    # local x of RIGHT is -Z: the front is at negative x
    d0 = D - 0.012
    mid = Mesh()
    p = prof(d0, fy, cf, 0.018)
    ring(mid, body, lift(p, -0.165), lift(p, 0.165))
    m.merge(mid, RIGHT)

    # ---- front, sloped edge and top as painted sheets on it
    sheet = lambda w, h, r: Material([1, 1, 1], 0.50, 0.25, image=r)
    wl = 0.310
    fh = fy - cf - 0.018
    im = steel(int(wl * PX), int(fh * PX), 78)
    d = ImageDraw.Draw(im)
    w, h = im.size
    hazard(im, (14, 16, 84, h - 16))
    seam(d, [(100, 0), (100, h)])
    seam(d, [(1106, 0), (1106, h)])
    seam(d, [(1106, 236), (w, 236)])
    stencil(im, (1126, 40), "PWR BUS 28V", 20)
    for y in (24, h - 24):
        bolt_mark(d, w - 24, y), bolt_mark(d, 1130, y)
    s = Mesh()
    plate(s, body, cut(wl, fh, 0.003), -0.002, 0.0022, 0.0009, edge, sheet(wl, fh, im))
    fc = (0, (0.018 - cf) / 2, d0 / 2)
    m.merge(s, FRONT, fc)

    sl = cf * math.sqrt(2)
    im = steel(int(wl * PX), int(sl * PX), 86)
    d = ImageDraw.Draw(im)
    w, h = im.size
    hazard(im, (14, 12, 96, h - 12))
    stencil(im, (180, h // 2 + 6), "SAT-COM // L-BAND RECV", 44)
    seam(d, [(120, 0), (120, h)]), seam(d, [(150, h), (150, 34), (176, 10), (760, 10), (786, 34), (786, h)])
    for x in (138, 806, w - 22):
        bolt_mark(d, x, 26), bolt_mark(d, x, h - 26)
    s = Mesh()
    plate(s, body, cut(wl, sl - 0.003, 0.003), -0.002, 0.0022, 0.0009, edge, sheet(wl, sl, im))
    vent(s, 0.086, 0.032, 8, 0.0022, mats, (0.090, 0), 0.5)
    m.merge(s, rot("x", -45), (0, fy / 2 - cf / 2, d0 / 2 - cf / 2))

    td = d0 - cf - 0.018
    im = steel(int(wl * PX), int(td * PX), 82)
    d = ImageDraw.Draw(im)
    w, h = im.size
    seam(d, [(650, 0), (650, h)]), seam(d, [(650, h - 110), (w, h - 110)])
    hazard(im, (690, h - 88, 1010, h - 40)), hazard(im, (w - 92, 26, w - 30, 300))
    stencil(im, (40, h - 30), "ROTATING  -  KEEP CLEAR", 24)
    for x, y in ((26, 26), (626, 26), (676, 26), (w - 120, 26), (676, h - 134), (w - 26, h - 26)):
        bolt_mark(d, x, y)
    s = Mesh()
    plate(s, body, cut(wl, td, 0.003), -0.002, 0.0022, 0.0009, edge, sheet(wl, td, im))
    vent(s, 0.092, 0.076, 11, 0.0022, mats, (0.062, 0.012), 0.0)
    top_z = (cf - 0.018) / 2  # its middle, towards the back
    m.merge(s, TOP, (0, fy / 2, -top_z))
    top_y = fy / 2 + 0.0022

    # ---- screen with a stepped frame
    sx, sw, sh = -0.0265, 0.226, 0.099
    q = lambda e: inset(np.array([(-0.113, -0.0415), (-0.105, -0.0495), (0.034, -0.0495), (0.044, -0.0425), (0.106, -0.0425), (0.113, -0.0355),
                                  (0.113, 0.0405), (0.104, 0.0495), (-0.105, 0.0495), (-0.113, 0.0415)]), e)
    s = Mesh()
    frame(s, cap, q(0), q(0.0072), 0, 0.0085, 0.0016, edge, inside=Material(srgb(126, 56, 12), 0.5, emit=0.5))
    frame(s, lamp, q(0.0070), q(0.0082), 0.0010, 0.0040, 0.0003)
    plate(s, dark, q(0.0078), 0, 0.0030, 0.0001, front=Material([1, 1, 1], 0.15, image=screen(), emit=0.97))
    bolts(s, metal, [(-0.1085, 0.022), (-0.1085, -0.022), (0.1090, 0.022), (0.1090, -0.016)], 0.0085, 0.0021)
    m.merge(s, FRONT, (fc[0] + sx, fc[1], fc[2] + 0.0022))
    s = Mesh()  # small parts right of the screen
    vent(s, 0.048, 0.034, 6, 0.0022, mats, (0.126, -0.0345), 0.5)
    for k in range(3):
        plate(s, dark, cut(0.0105, 0.0070, 0.0015, (0.112 + k * 0.0135, 0.0120)), 0.002, 0.0048, 0.0008,
              front=[lamp, Material(srgb(120, 52, 10), 0.4, emit=0.6), Material(srgb(74, 30, 6), 0.4, emit=0.5)][k])
    lathe(s, metal, [(0.0068, 0), (0.0068, 0.0045), (0.0060, 0.0055), None, (0.0060, 0.0055), (0.0032, 0.0055), None, (0.0032, 0.0055), (0.0032, 0.003), (0, 0.003)],
          (0.116, -0.0050, 0.0022), 24)
    lathe(s, metal, [(0.0068, 0), (0.0068, 0.0045), (0.0060, 0.0055), None, (0.0060, 0.0055), (0.0032, 0.0055), None, (0.0032, 0.0055), (0.0032, 0.003), (0, 0.003)],
          (0.136, -0.0050, 0.0022), 24)
    m.merge(s, FRONT, fc)

    # ---- armoured ends
    outline = prof(D + 0.004, H, 0.034, 0.026)
    for side, R in ((1, RIGHT), (-1, LEFT)):
        o = outline if side > 0 else (outline * [-1, 1])[::-1]
        e = Mesh()
        plate(e, cap, o, 0.146, L / 2 - 0.006, 0.0085, edge)
        ring(e, cap, lift(inset(o, 0.012), 0.146), lift(o, 0.146))
        for z in (0.158, ):  # groove around
            ring(e, dark, lift(inset(o, -0.0004), z), lift(inset(o, -0.0004), z + 0.0022))
        c = inset(o, 0.016)
        z = L / 2 - 0.006
        im = steel(900, 760, 72)
        dd = ImageDraw.Draw(im)
        cx, cy = 450, 380
        for sx_, sy_ in ((1, 1), (1, -1), (-1, 1), (-1, -1)):
            seam(dd, [(cx + sx_ * 200, cy + sy_ * 96), (cx + sx_ * 330, cy + sy_ * 226), (cx + sx_ * 330, cy + sy_ * 300)])
            seam(dd, [(cx + sx_ * 90, cy + sy_ * 214), (cx + sx_ * 186, cy + sy_ * 310), (cx + sx_ * 186, cy + sy_ * 380)])
        stencil(im, (cx, 58), "/\\/\\/\\", 40, anchor="mm")
        stencil(im, (cx, 706), "TUNE" if side > 0 else "AUDIO", 34, anchor="mm")
        stencil(im, (72, cy), "07", 60, anchor="mm")
        plate(e, body, c, z - 0.001, z + 0.0035, 0.0014, edge, sheet(1, 1, im))
        f = z + 0.0035
        w2, h2 = np.ptp(c, 0) / 2
        bolts(e, metal, [(x * (w2 - 0.017), y * (h2 - 0.013)) for x in (-1, 1) for y in (-1, 1)], f, 0.0050)
        for sx_ in (-1, 1):  # short armour strips next to the middle
            for sy_ in (-1, 1):
                a = np.array([(0.046, 0.018), (0.060, 0.012), (0.066, 0.018), (0.066, 0.034), (0.060, 0.040)])
                a = a * [sx_, sy_]
                plate(e, cap, a if sx_ * sy_ > 0 else a[::-1], f - 0.001, f + 0.003, 0.0012, edge)
        if side > 0:  # the big knob in its glowing ring
            lathe(e, cap, [(0.0530, 0), (0.0530, 0.0040), (0.0515, 0.0055), None, (0.0515, 0.0055), (0.0455, 0.0055), None, (0.0455, 0.0055), (0.0445, 0.002)], (0, 0, f - 0.0005), 72)
            lathe(e, lamp, [(0.0452, 0.0012), (0.0452, 0.0042), (0.0440, 0.0050), (0.0410, 0.0050), (0.0398, 0.0040)], (0, 0, f - 0.0005), 72)
            lathe(e, dark, [(0.0400, 0.001), (0.0400, 0.0030), None, (0.0400, 0.0030), (0.030, 0.0030)], (0, 0, f), 48)
            gear = []
            for k in range(12):  # deep notches for the fingers
                for da, rad in ((-10.5, 0.0368), (-3.5, 0.0375), (3.5, 0.0375), (10.5, 0.0368), (12.2, 0.0325), (17.8, 0.0325)):
                    a = math.radians(k * 30 + da)
                    gear.append((rad * math.cos(a), rad * math.sin(a)))
            plate(e, grip, gear, f + 0.002, f + 0.0245, 0.0016, edge)
            lathe(e, grip, [(0.0318, 0.0240), (0.0318, 0.0262), (0.0306, 0.0274), None, (0.0306, 0.0274), (0.0285, 0.0274), None,
                            (0.0285, 0.0274), (0.0280, 0.0262), None, (0.0280, 0.0262), (0, 0.0262)], (0, 0, f), 72)
            lathe(e, metal, [(0.0388, 0.002), (0.0388, 0.0065), (0.0380, 0.0075), None, (0.0380, 0.0075), (0.030, 0.0085)], (0, 0, f), 72)
            lathe(e, lamp, [(0.0308, 0.0270), (0.0304, 0.0281), (0.0290, 0.0281), (0.0286, 0.0268)], (0, 0, f), 72)
            plate(e, lamp, cut(0.0036, 0.0130, 0.0008, (0, 0.0195)), f + 0.026, f + 0.0275, 0.0004)
        else:  # loudspeaker
            lathe(e, cap, [(0.0530, 0), (0.0530, 0.0040), (0.0515, 0.0055), None, (0.0515, 0.0055), (0.0455, 0.0055), None, (0.0455, 0.0055), (0.0445, 0.001)], (0, 0, f - 0.0005), 72)
            disc(e, Material([1, 1, 1], 0.6, image=base.speaker_mesh()), 0.0450, f + 0.0012, k=20)
            for k in (-1, 0, 1):
                plate(e, cap, cut(0.092 if not k else 0.076, 0.0060, 0.0015, (0, k * 0.0240)), f + 0.001, f + 0.0052, 0.0010, edge)
        m.merge(e, R)

        # grips: upright one at the front, one along the top edge
        x = side * 0.184
        zf = (D + 0.004) / 2
        sweep(m, grip, [(x, 0.030, zf - 0.004), (x, 0.030, zf + 0.012), (x, 0.022, zf + 0.020), (x, -0.052, zf + 0.020), (x, -0.060, zf + 0.012), (x, -0.060, zf - 0.004)],
              0.0068, up=(1, 0, 0), flat=1.25)
        g = Mesh()
        for y in (0.030, -0.060):
            plate(g, cap, cut(0.026, 0.017, 0.004, (x, y)), zf - 0.001, zf + 0.0045, 0.0012, edge)
        for y in (-0.0375, -0.0225, -0.0075, 0.0075):  # ribs behind the grip
            plate(g, dark, cut(0.020, 0.0060, 0.0015, (x, y)), zf - 0.001, zf + 0.0016, 0.0006)
        m.merge(g)
        y, x2 = H / 2, side * 0.180
        z0, z1 = 0.052, -0.066
        sweep(m, grip, [(x2, y - 0.004, z0), (x2, y + 0.012, z0), (x2, y + 0.022, z0 - 0.012), (x2, y + 0.022, z1 + 0.012), (x2, y + 0.012, z1), (x2, y - 0.004, z1)],
              0.0066, up=(1, 0, 0), flat=1.25)
        g = Mesh()
        for z in (z0, z1):
            plate(g, cap, cut(0.026, 0.019, 0.004, (x2, -z)), y - 0.001, y + 0.0045, 0.0012, edge)
        m.merge(g, TOP)

    # ---- back: cooling slats and sockets; feet
    s = Mesh()
    vent(s, 0.150, 0.092, 15, 0, mats, (0.060, -0.002), 0.0)
    plate(s, cap, cut(0.110, 0.092, 0.008, (-0.080, -0.002)), -0.001, 0.0035, 0.0014, edge)
    for x, y, r in ((-0.108, 0.018, 0.013), (-0.074, 0.018, 0.013), (-0.108, -0.022, 0.009), (-0.082, -0.022, 0.009), (-0.056, -0.022, 0.009)):
        lathe(s, metal, [(r, 0), (r, 0.009), None, (r, 0.009), (r * 0.72, 0.009), None, (r * 0.72, 0.009), (r * 0.72, 0.004)], (x, y, 0.0035), 32)
        disc(s, dark, r * 0.74, 0.0085, (x, y))
        lathe(s, metal, [(r * 0.2, 0.004), (r * 0.2, 0.0085), None, (r * 0.2, 0.0085), (0, 0.0085)], (x, y, 0.0035), 12)
    m.merge(s, BACK, (0, 0, -d0 / 2))
    s = Mesh()
    for x in (-0.178, 0.178):
        for y in (-0.055, 0.055):
            plate(s, dark, cut(0.034, 0.040, 0.007, (x, y)), H / 2 - 0.001, H / 2 + 0.007, 0.002)
    for x in (-0.09, 0.0, 0.09):
        plate(s, cap, cut(0.060, 0.110, 0.008, (x, 0)), fy / 2 - 0.001, fy / 2 + 0.003, 0.0014, edge)
    m.merge(s, BOTTOM)

    # ---- dish: turntable, fork, folding mesh reflector with ribs, feed in the middle
    bx, bz = -0.078, -top_z - 0.004
    s = Mesh()
    plate(s, cap, cut(0.124, 0.124, 0.022), -0.001, 0.0030, 0.0014, edge)
    bolts(s, metal, [(x * 0.048, y * 0.048) for x in (-1, 1) for y in (-1, 1)], 0.0030, 0.0034)
    lathe(s, body, [(0.0500, 0.002), (0.0500, 0.0085), (0.0485, 0.0100), None, (0.0485, 0.0100), (0.0410, 0.0100), None,
                    (0.0410, 0.0100), (0.0410, 0.0155), (0.0395, 0.0170), None, (0.0395, 0.0170), (0, 0.0170)], seg=64)
    lathe(s, dark, [(0.0415, 0.0112), (0.0415, 0.0126)], seg=64)
    bolts(s, metal, [(0.0452 * math.cos(a), 0.0452 * math.sin(a)) for a in np.radians(np.arange(12) * 30)], 0.0100, 0.0021)
    m.merge(s, TOP, (bx, top_y, bz))
    y0 = top_y + 0.017

    aim = np.array([-0.12, 0.44, 0.86])
    aim /= np.linalg.norm(aim)
    yaw = rot("y", math.degrees(math.atan2(aim[0], aim[2])))  # the fork turns with the dish
    at = lambda x, y, z: yaw @ np.array([x, y, z]) + np.array([bx, y0, bz])
    fork = Mesh()  # local: X is the hinge axis, +Z where the dish looks
    lower, elbow, head = (0.026, 0.014), (-0.024, 0.060), (-0.014, 0.088)  # (z, y)
    for x in (-0.017, 0.017):
        a = Mesh()  # seen from +X: local x is -Z
        def arm(p0, p1, w0, w1, t):
            p0, p1 = np.array([-p0[0], p0[1]]), np.array([-p1[0], p1[1]])
            u = (p1 - p0) / np.linalg.norm(p1 - p0)
            v = np.array([u[1], -u[0]])
            pts = np.array([p0 - v * w0 / 2 - u * w0 * 0.2, p0 - u * w0 / 2, p0 + v * w0 / 2 - u * w0 * 0.2, p1 + v * w1 / 2 + u * w1 * 0.2, p1 + u * w1 / 2, p1 - v * w1 / 2 + u * w1 * 0.2])
            plate(a, cap, pts, -t, t, 0.0010, edge)
            face(a, cap, lift(pts, -t)[::-1])
        arm(lower, elbow, 0.021, 0.017, 0.0040)
        arm(elbow, head, 0.017, 0.014, 0.0028)
        fork.merge(a, RIGHT, (x, 0, 0))
        fork.merge(_block(cap, edge), np.diag([0.012, 0.022, 0.034]), (x, 0.008, lower[0] - 0.004))
    for (z, y), r in ((lower, 0.0085), (elbow, 0.0080), (head, 0.0070)):
        rod(fork, metal, (-0.0245, y, z), (0.0245, y, z), r, 24)
        rod(fork, dark, (-0.0252, y, z), (0.0252, y, z), r * 0.45, 12)
    rod(fork, grip, (0, 0.004, -0.026), (0, 0.036, -0.026), 0.0068, 20, 0.0012)  # piston
    rod(fork, metal, (0, 0.034, -0.026), (0, elbow[1], elbow[0]), 0.0036, 16)
    fork.merge(_block(cap, edge), np.diag([0.022, 0.010, 0.020]), (0, 0.004, -0.026))
    m.merge(fork, yaw, (bx, y0, bz))

    dish_c = at(0, head[1] + 0.012, head[0] + 0.024)  # vertex of the reflector
    R, deep, ribs = 0.088, 0.030, 10
    prof_z = lambda r: deep * (r / R) ** 2
    s = Mesh()
    gold = Material([1, 1, 1], 0.42, 0.25, image=gold_mesh(), emit=0.22)
    ang = np.radians(np.arange(ribs) * 360 / ribs + 9)
    radii = np.linspace(0.010, R, 7)
    for k in range(ribs):
        a, b = ang[k], ang[(k + 1) % ribs]
        for r0, r1 in zip(radii, radii[1:]):
            P = [np.array([r * math.cos(t), r * math.sin(t), prof_z(r)]) for r, t in ((r0, a), (r1, a), (r1, b), (r0, b))]
            face(s, gold, P, np.array(P)[:, :2] * 9)
        tip = lambda r, t, up=0.0022: (r * math.cos(t), r * math.sin(t), prof_z(r) + up)
        rad = np.array([math.cos(a), math.sin(a), 0])
        sweep(s, metal, [tip(r, a) for r in np.linspace(0.012, R + 0.003, 8)], 0.0015, up=np.cross([0, 0, 1], rad), smooth=True, sides=8)
        for r in (0.040, 0.067):
            rod(s, grip, tip(r - 0.003, a), tip(r + 0.003, a), 0.0027, 10)
        rod(s, grip, tip(R - 0.002, a), tip(R + 0.007, a), 0.0025, 10)
        rod(s, metal, tip(R, a, 0.0), tip(R, b, 0.0), 0.0009, 6)
        sweep(s, grip, [tip(r, a, -0.0016) for r in np.linspace(0.018, R, 5)], 0.0012, up=np.cross([0, 0, 1], rad), smooth=True, sides=6)
    lathe(s, cap, [(0.0170, -0.010), (0.0170, 0.0030), (0.0155, 0.0045), None, (0.0155, 0.0045), (0.0100, 0.0045), None, (0.0100, 0.0045), (0.0100, 0.0090), None, (0.0100, 0.0090), (0, 0.0090)], seg=40)
    bolts(s, metal, [(0.0128 * math.cos(t), 0.0128 * math.sin(t)) for t in np.radians(np.arange(6) * 60)], 0.0045, 0.0014)
    lathe(s, metal, [(0.0062, 0.009), (0.0055, 0.030), None, (0.0055, 0.030), (0.0042, 0.030), None, (0.0042, 0.030), (0.0042, 0.052), None, (0.0042, 0.052), (0.0080, 0.053),
                     (0.0080, 0.057), None, (0.0080, 0.057), (0.0052, 0.058), None, (0.0052, 0.058), (0.0052, 0.064), None, (0.0052, 0.064), (0.0088, 0.065), (0.0088, 0.068), None,
                     (0.0088, 0.068), (0.0045, 0.069), (0.0038, 0.076), None, (0.0038, 0.076), (0, 0.077)], seg=28)
    lathe(s, lamp, [(0.0060, 0.0600), (0.0060, 0.0618)], seg=24)
    lathe(s, cap, [(0.0001, -0.024), (0.0120, -0.024), None, (0.0120, -0.024), (0.0120, -0.010), None, (0.0120, -0.010), (0.0170, -0.010)], seg=32)
    m.merge(s, toward(aim), dish_c)
    rear = dish_c - aim * 0.018
    rod(m, grip, at(-0.013, head[1], head[0]), rear + (at(-0.008, 0, 0) - at(0, 0, 0)), 0.0050, 14)
    rod(m, grip, at(0.013, head[1], head[0]), rear + (at(0.008, 0, 0) - at(0, 0, 0)), 0.0050, 14)

    # cables from the feed down into the case, on the side of the knob
    for k, col in enumerate(((26, 27, 30), (150, 34, 24), (38, 62, 104), (170, 112, 36), (30, 31, 34))):
        o = (k - 2) * 0.0046
        mat = Material(srgb(*col), 0.5)
        sock = np.array([bx + 0.060 + abs(o) * 0.4, top_y, bz + 0.012 + o * 1.7])
        path = curve([rear + [0.006, o * 0.4, -0.004 + o * 0.3], at(0.026 + o * 0.3, 0.072 + o, -0.040), at(0.034, 0.034 + o * 0.7, -0.034 + o * 0.6),
                      sock + [-0.010, 0.012 + 0.2 * abs(o), 0], sock + [0.004, 0.0035, 0]], 28)
        sweep(m, mat, path, 0.0021 if k % 2 else 0.0026, up=(0.31, 0.2, 0.93), smooth=True, sides=8)
        rod(m, metal, sock + [0.002, 0.0035, 0], sock + [0.013, 0.0030, 0], 0.0033, 10)
    s = Mesh()
    plate(s, cap, cut(0.015, 0.040, 0.003, (bx + 0.075, -(bz + 0.012))), top_y - 0.001, top_y + 0.0070, 0.0012, edge)
    m.merge(s, TOP)
    return m


def _block(mat, edge):
    """Unit cube with beveled edges at the front."""
    b = Mesh()
    for R in (FRONT, TOP, RIGHT, LEFT, BACK, BOTTOM):
        f = Mesh()
        face(f, mat, lift(np.array([(-0.5, -0.5), (0.5, -0.5), (0.5, 0.5), (-0.5, 0.5)]), 0.5))
        b.merge(f, R)
    return b


if __name__ == "__main__":
    save(satcom(), "Satellitenradio")
