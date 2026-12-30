"""Builds the supplied radio models: python tools/make_radios.py  ->  resources/models/*.glb

Needs numpy and Pillow, and the Windows fonts Arial / Georgia / Consolas (only drawn into the textures).
Own designs in the style of old radios. Units: meters; the front faces +Z.
"""
import io
import json
import math
import struct
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

OUT = Path(__file__).resolve().parent.parent / "resources" / "models"
FONTS = "C:/Windows/Fonts/"
rng = np.random.default_rng(7)


def font(name, size):
    return ImageFont.truetype(FONTS + name, size)


# ------------------------------------------------------------------------------------ geometry

class Material:
    def __init__(self, color, rough=0.5, metal=0.0, image=None, emit=0.0):
        self.color, self.rough, self.metal, self.image, self.emit = color, rough, metal, image, emit


def srgb(r, g, b):
    return [((c / 255 + 0.055) / 1.055) ** 2.4 if c > 10 else c / 255 / 12.92 for c in (r, g, b)]


class Mesh:
    """Triangles grouped by material."""

    def __init__(self):
        self.groups = {}

    def add(self, mat, pos, nrm, uv, idx):
        g = self.groups.setdefault(id(mat), [mat, [], [], [], [], 0])
        g[1].append(np.asarray(pos, float)), g[2].append(np.asarray(nrm, float)), g[3].append(np.asarray(uv, float))
        g[4].append(np.asarray(idx, int).reshape(-1) + g[5])
        g[5] += len(pos)

    def merge(self, other, matrix=np.eye(3), offset=(0, 0, 0)):
        for mat, p, n, t, i, _ in other.groups.values():
            self.add(mat, np.vstack(p) @ matrix.T + np.array(offset), np.vstack(n) @ matrix.T, np.vstack(t), np.concatenate(i))


def rounded(w, h, r, seg=10):
    """Outline of a rounded rectangle, counter-clockwise: points, outward normals, length along it."""
    pts, nrm = [], []
    for cx, cy, a0 in ((w / 2 - r, h / 2 - r, 0), (r - w / 2, h / 2 - r, 90), (r - w / 2, r - h / 2, 180), (w / 2 - r, r - h / 2, 270)):
        for k in range(seg + 1):
            a = math.radians(a0 + 90 * k / seg)
            nrm.append((math.cos(a), math.sin(a)))
            pts.append((cx + r * math.cos(a), cy + r * math.sin(a)))
    pts, nrm = np.array(pts), np.array(nrm)
    step = np.linalg.norm(np.diff(np.vstack([pts, pts[:1]]), axis=0), axis=1)
    return pts, nrm, np.concatenate([[0], np.cumsum(step)])


def strip(mesh, mat, rings):
    """Surface through closed rings, each (positions, normals, uv) with the first point repeated at the end."""
    n = len(rings[0][0])
    pos, nrm, uv = (np.vstack([r[k] for r in rings]) for k in range(3))
    idx = []
    for r in range(len(rings) - 1):
        for k in range(n - 1):
            a, b, c, d = r * n + k, r * n + k + 1, (r + 1) * n + k, (r + 1) * n + k + 1
            idx += [a, b, d, a, d, c]
    mesh.add(mat, pos, nrm, uv, idx)


def slab(mesh, side, w, h, z0, z1, r, bevel=0.002, front=None, back=None, center=(0, 0), k=8.0, fit=False, seg=10, steps=4):
    """Rounded box from z0 to z1 with rounded front / back edges. fit: the front texture fills the face once."""
    pts, nrm, length = rounded(w, h, r, seg)
    pts, nrm = np.vstack([pts, pts[:1]]), np.vstack([nrm, nrm[:1]])
    c = np.array(center)

    def ring(inset, z, tilt, sign):
        p = pts - nrm * inset
        pos = np.column_stack([p + c, np.full(len(p), z)])
        n = np.column_stack([nrm * math.cos(tilt), np.full(len(p), sign * math.sin(tilt))])
        return pos, n, np.column_stack([length * k, np.full(len(p), z * k)])

    rings = []
    for s in range(steps + 1):
        a = math.pi / 2 * (1 - s / steps)
        rings.append(ring(bevel * (1 - math.cos(a)), z0 + bevel * (1 - math.sin(a)), a, -1))
    for s in range(steps + 1):
        a = math.pi / 2 * s / steps
        rings.append(ring(bevel * (1 - math.cos(a)), z1 - bevel * (1 - math.sin(a)), a, 1))
    strip(mesh, side, rings)
    for mat, z, sign in ((front or side, z1, 1), (back or side, z0, -1)):
        p = (pts - nrm * bevel)[:-1]
        pos = np.column_stack([np.vstack([[0, 0], p]) + c, np.full(len(p) + 1, z)])
        q = np.vstack([[0, 0], p])
        uv = np.column_stack([q[:, 0] / (w - 2 * bevel) + 0.5, 0.5 - q[:, 1] / (h - 2 * bevel)]) if fit and sign > 0 else q * k
        idx = []
        for i in range(len(p)):
            a, b = 1 + i, 1 + (i + 1) % len(p)
            idx += [0, a, b] if sign > 0 else [0, b, a]
        mesh.add(mat, pos, np.tile([0, 0, sign], (len(pos), 1)), uv, idx)


def bead(mesh, mat, w, h, r, thick, z, center=(0, 0), flat=1.0, seg=12, around=12):
    """Round bar along the outline of a rounded rectangle (trim, bezel)."""
    pts, nrm, length = rounded(w, h, r, seg)
    pts, nrm = np.vstack([pts, pts[:1]]) + np.array(center), np.vstack([nrm, nrm[:1]])
    rings = []
    for s in range(around + 1):
        a = -2 * math.pi * s / around
        o, up = math.cos(a), math.sin(a)
        pos = np.column_stack([pts + nrm * thick * o, np.full(len(pts), z + thick * flat * up)])
        rings.append((pos, np.column_stack([nrm * o, np.full(len(pts), up)]), np.column_stack([length, np.full(len(pts), s)])))
    rings.reverse()
    strip(mesh, mat, rings)


def lathe(mesh, mat, profile, center=(0, 0, 0), seg=48, ribs=0, depth=0.0, cap=None, uvfit=True):
    """Turned part around Z. profile: (radius, z) from the outer back edge to the middle of the front.
    Runs of points are smooth, None makes a sharp edge. ribs: grooves around the grip (outermost radius)."""
    outer = max(p[0] for p in profile if p)
    runs, run = [], []
    for p in profile:
        if p is None:
            runs.append(run)
            run = [run[-1]]
        else:
            run.append(p)
    runs.append(run)
    ang = np.linspace(0, 2 * math.pi, seg + 1)
    cs, sn = np.cos(ang), np.sin(ang)
    wave = 1 - depth * (0.5 + 0.5 * np.cos(ang * ribs)) if ribs else np.ones(seg + 1)
    for n, run in enumerate(runs):
        run = np.array(run, float)
        t = np.gradient(run, axis=0) if len(run) > 2 else np.tile(run[1] - run[0], (len(run), 1))
        rings = []
        for (r, z), (dr, dz) in zip(run, t):
            m = wave if ribs and r > outer * 0.93 else np.ones(seg + 1)
            l = math.hypot(dr, dz) or 1
            nr, nz = dz / l, -dr / l
            pos = np.column_stack([cs * r * m, sn * r * m, np.full(seg + 1, z)]) + np.array(center)
            uv = np.column_stack([0.5 + 0.5 * cs * r / outer, 0.5 - 0.5 * sn * r / outer])
            rings.append((pos, np.column_stack([cs * nr, sn * nr, np.full(seg + 1, nz)]), uv))
        strip(mesh, cap if cap and n == len(runs) - 1 else mat, rings)


def disc(mesh, mat, r, z, center=(0, 0), k=None, seg=56):
    ang = np.linspace(0, 2 * math.pi, seg, endpoint=False)
    p = np.vstack([[0, 0], np.column_stack([np.cos(ang), np.sin(ang)]) * r])
    uv = p * k if k else np.column_stack([0.5 + p[:, 0] / (2 * r), 0.5 - p[:, 1] / (2 * r)])
    idx = [v for i in range(seg) for v in (0, 1 + i, 1 + (i + 1) % seg)]
    mesh.add(mat, np.column_stack([p + np.array(center), np.full(seg + 1, z)]), np.tile([0, 0, 1], (seg + 1, 1)), uv, idx)


def rot(axis, deg):
    a = math.radians(deg)
    c, s = math.cos(a), math.sin(a)
    return np.array({"x": [[1, 0, 0], [0, c, -s], [0, s, c]], "y": [[c, 0, s], [0, 1, 0], [-s, 0, c]],
                     "z": [[c, -s, 0], [s, c, 0], [0, 0, 1]]}[axis])


# ------------------------------------------------------------------------------------ textures

def noise(w, h, sx, sy, amount=1.0):
    """Tileable smooth noise around 0."""
    f = np.fft.fft2(rng.standard_normal((h, w)))
    fy, fx = np.fft.fftfreq(h)[:, None], np.fft.fftfreq(w)[None, :]
    n = np.fft.ifft2(f * np.exp(-2 * (math.pi ** 2) * ((fx * sx) ** 2 + (fy * sy) ** 2))).real
    return n / n.std() * amount


def to_image(rgb):
    return Image.fromarray(np.clip(rgb, 0, 255).astype(np.uint8), "RGB")


def wood(size=512):
    grain = noise(size, size, 90, 1.3) * 0.55 + noise(size, size, 160, 5) * 0.6 + noise(size, size, 12, 0.6) * 0.25
    return to_image(np.array([78, 36, 20])[None, None] + grain[..., None] * np.array([17, 10, 6]))


def leather(size=512):
    n = np.abs(noise(size, size, 3.2, 3.2)) + 0.4 * np.abs(noise(size, size, 1.4, 1.4))
    v = 27 + 13 * np.clip(n, 0, 1.6)
    return to_image(np.stack([v, v, v * 1.03], -1))


def brushed(w=1024, h=1024, tone=205):
    v = tone + noise(w, h, 60, 0.6) * 7 + noise(w, h, 200, 2.0) * 4
    return to_image(np.stack([v, v, v * 1.01], -1))


def text(d, xy, s, f, fill, anchor="mm"):
    d.text(xy, s, font=f, fill=fill, anchor=anchor)


# ------------------------------------------------------------------------------------ glTF

def save(mesh, name):
    blob, views, accessors, materials, primitives, images, textures, seen = bytearray(), [], [], [], [], [], [], {}

    def view(data, target=None):
        while len(blob) % 4:
            blob.append(0)
        v = {"buffer": 0, "byteOffset": len(blob), "byteLength": len(data)}
        if target:
            v["target"] = target
        blob.extend(data)
        views.append(v)
        return len(views) - 1

    def accessor(a, kind, component, target):
        a = np.ascontiguousarray(a)
        accessors.append({"bufferView": view(a.tobytes(), target), "componentType": component, "count": len(a), "type": kind})
        if kind == "VEC3":
            accessors[-1].update(min=a.min(0).tolist(), max=a.max(0).tolist())
        return len(accessors) - 1

    triangles = 0
    for mat, p, n, t, i, _ in mesh.groups.values():
        n, i = np.vstack(n), np.concatenate(i)
        n = n / np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-9)
        triangles += len(i) // 3
        pbr = {"baseColorFactor": [*mat.color, 1], "roughnessFactor": mat.rough, "metallicFactor": mat.metal}
        if mat.image is not None:
            if id(mat.image) not in seen:
                b = io.BytesIO()
                mat.image.save(b, "PNG", optimize=True)
                seen[id(mat.image)] = len(textures)
                images.append({"bufferView": view(b.getvalue()), "mimeType": "image/png"})
                textures.append({"source": len(images) - 1, "sampler": 0})
            pbr["baseColorTexture"] = {"index": seen[id(mat.image)]}
        materials.append({"pbrMetallicRoughness": pbr, "emissiveFactor": [mat.emit] * 3})
        primitives.append({"attributes": {"POSITION": accessor(np.vstack(p).astype("<f4"), "VEC3", 5126, 34962),
                                          "NORMAL": accessor(n.astype("<f4"), "VEC3", 5126, 34962),
                                          "TEXCOORD_0": accessor(np.vstack(t).astype("<f4"), "VEC2", 5126, 34962)},
                           "indices": accessor(i.astype("<u4"), "SCALAR", 5125, 34963), "material": len(materials) - 1})
    while len(blob) % 4:
        blob.append(0)
    doc = {"asset": {"version": "2.0", "generator": "ED Overlay Board make_radios.py"}, "scene": 0, "scenes": [{"nodes": [0]}],
           "nodes": [{"mesh": 0, "name": name}], "meshes": [{"primitives": primitives}], "materials": materials,
           "accessors": accessors, "bufferViews": views, "buffers": [{"byteLength": len(blob)}]}
    if images:
        doc.update(images=images, textures=textures, samplers=[{"wrapS": 10497, "wrapT": 10497}])
    head = json.dumps(doc, separators=(",", ":")).encode()
    head += b" " * (-len(head) % 4)
    OUT.mkdir(parents=True, exist_ok=True)
    path = OUT / (name + ".glb")
    path.write_bytes(struct.pack("<III", 0x46546C67, 2, 28 + len(head) + len(blob)) + struct.pack("<II", len(head), 0x4E4F534A)
                     + head + struct.pack("<II", len(blob), 0x004E4942) + bytes(blob))
    print(f"{path.name}: {triangles} triangles, {path.stat().st_size // 1024} KB")


# ------------------------------------------------------------------------------------ 1) valve radio

def valve_dial(w=2048, h=470):
    """Dark dial glass with golden scales. Two knobs sit at the left and right."""
    im = Image.new("RGB", (w, h), (30, 15, 11))
    d = ImageDraw.Draw(im)
    gold, dim = (226, 190, 122), (150, 116, 66)
    for y in range(18, h - 10, 13):
        d.line([(24, y), (w - 24, y)], fill=(66, 38, 24), width=2)
    x0, x1 = 480, w - 480
    d.rectangle([x0 - 30, 18, x1 + 30, h - 22], fill=(24, 12, 9), outline=dim, width=3)
    f, small = font("arialbd.ttf", 36), font("arial.ttf", 20)
    rows = [("kHz", "AM", [1600, 1400, 1200, 1000, 900, 800, 700, 600, 550]), ("m", "SW 1", [49, 60, 75, 90, 125]),
            ("m", "SW 2", [13, 16, 19, 25, 31, 41])]
    places = ["LAVE", "DISO", "LEESTI", "ZAONCE", "SOL", "ACHENAR", "HUTTON", "COLONIA", "JAMESON", "MAIA", "MEROPE", "RHEA"]
    n = 0
    for r, (left, right, values) in enumerate(rows):
        y = 62 + r * 88
        text(d, (x0 - 66, y), left, f, gold)
        text(d, (x1 + 72, y), right, f, gold)
        for i, v in enumerate(values):
            x = x0 + 40 + (x1 - x0 - 80) * i / (len(values) - 1)
            text(d, (x, y), str(v), f, gold)
            if i + 1 < len(values):
                xm = x + (x1 - x0 - 80) / (len(values) - 1) / 2
                if r == 0:
                    d.ellipse([xm - 5, y - 5, xm + 5, y + 5], fill=gold)
                else:
                    text(d, (xm, y - 12), places[n % len(places)], small, dim)
                    text(d, (xm, y + 12), places[(n + 5) % len(places)], small, dim)
                    n += 1
        d.line([(x0 - 10, y + 44), (x1 + 10, y + 44)], fill=dim, width=2)
    y = 340
    d.rectangle([x0 - 20, y - 24, x1 + 20, y + 62], fill=(150, 112, 62))
    for i in range(81):
        x = x0 + 10 + (x1 - x0 - 20) * i / 80
        d.line([(x, y + 62), (x, y + (34 if i % 5 else 22))], fill=(34, 17, 12), width=3)
    for i, v in enumerate(range(108, 86, -2)):
        text(d, (x0 + 40 + (x1 - x0 - 80) * i / 10, y), str(v), font("arialbd.ttf", 34), (34, 17, 12))
    text(d, (x0 - 66, y + 12), "MHz", f, gold)
    text(d, (x1 + 72, y + 12), "FM", f, gold)
    d.line([(x0 + 330, 24), (x0 + 330, h - 30)], fill=(214, 40, 24), width=6)  # needle
    return im


def cloth(w=1024, h=512):
    v = noise(w, h, 0.7, 6) * 5 + noise(w, h, 6, 0.7) * 5
    im = np.array([226, 211, 172])[None, None] + v[..., None]
    im[:, ::8] *= 0.93
    im[::8] *= 0.93
    return to_image(im)


def valve_radio():
    m = Mesh()
    W, H, D, front = 0.46, 0.265, 0.17, 0.085
    case = Material([1, 1, 1], 0.22, image=wood())
    gold = Material(srgb(222, 186, 116), 0.24, 1.0)
    cream = Material(srgb(233, 220, 186), 0.35)
    dark = Material(srgb(26, 14, 11), 0.5)
    fabric = Material([1, 1, 1], 0.95, image=cloth())
    dial = Material([1, 1, 1], 0.12, image=valve_dial())

    slab(m, case, W, H, front - D, front - 0.004, 0.060, 0.012, k=4.0, seg=16, steps=6)
    bead(m, gold, W - 0.034, H - 0.034, 0.046, 0.0042, front - 0.0025, seg=16)
    bead(m, cream, W - 0.050, H - 0.050, 0.039, 0.0052, front - 0.0025, seg=16)
    fw, fh = W - 0.060, H - 0.060
    slab(m, dark, fw, fh, front - 0.012, front - 0.0025, 0.034, 0.001)
    # loudspeaker cloth above, dial below (both with small corners, inside of the bezel)
    gh = 0.108
    gy = fh / 2 - 0.004 - gh / 2
    slab(m, fabric, fw - 0.010, gh, front - 0.008, front - 0.001, 0.028, 0.0008, k=14)
    m2 = Mesh()  # shifted afterwards
    m2.merge(m)
    m.groups.clear()
    parts = list(m2.groups.values())
    for mat, p, n, t, i, _ in parts:
        shift = (0, gy, 0) if mat is fabric else (0, 0, 0)
        m.add(mat, np.vstack(p) + shift, np.vstack(n), np.vstack(t), np.concatenate(i))
    for k in range(9):  # horizontal bars across the cloth
        y = gy - gh / 2 + 0.009 + k * (gh - 0.018) / 8
        bar = fw - (0.034 if k in (0, 8) else 0.018)
        slab(m, gold, bar, 0.0022, front - 0.001, front + 0.0016, 0.0010, 0.0008, center=(0, y), seg=3, steps=2)
    for k in range(1, 12):  # thin wires down, set off from bar to bar
        x = (k - 6) * (fw - 0.02) / 12
        for row in range(8):
            y = gy - gh / 2 + 0.009 + (row + 0.5) * (gh - 0.018) / 8
            slab(m, gold, 0.0008, (gh - 0.018) / 8, front - 0.001, front + 0.0004, 0.0003, 0.0002,
                 center=(x + (0.004 if row % 2 else -0.004), y), seg=1, steps=1)
    dh = 0.082
    dy = gy - gh / 2 - 0.005 - dh / 2
    bead(m, gold, fw - 0.012, 0.0001, 0.00004, 0.0022, front + 0.0005, center=(0, gy - gh / 2 - 0.002), seg=2)
    slab(m, dark, fw - 0.022, dh, front - 0.006, front + 0.0012, 0.006, 0.0008, front=dial, center=(0, dy), fit=True)
    for sx in (-1, 1):  # tuning and volume knob
        c = (sx * (fw / 2 - 0.047), dy + 0.001, front)
        lathe(m, gold, [(0.0305, 0.001), (0.0305, 0.004), (0.0285, 0.0055), None, (0.0285, 0.0055), (0.022, 0.0055)], c, 64)
        lathe(m, cream, [(0.0245, 0.005), (0.0245, 0.017), (0.0235, 0.0195), (0.021, 0.0205), None, (0.021, 0.0205), (0.0185, 0.0180)],
              c, 96, ribs=32, depth=0.05)
        lathe(m, gold, [(0.0186, 0.0180), (0.0175, 0.0186), (0.016, 0.0186), None, (0.016, 0.0186), (0.009, 0.0178), (0, 0.0174)], c, 48)
    for k in range(7):  # keys
        slab(m, cream, 0.0255, 0.0105, front - 0.004, front + 0.0095, 0.0022, 0.0018,
             center=((k - 3) * 0.0272, dy - dh / 2 + 0.0015), seg=5, steps=3)
    for sx in (-1, 1):  # half-hidden thumb wheels beside the keys
        w = Mesh()
        lathe(w, cream, [(0.016, -0.004), (0.016, 0.004), (0.0145, 0.005), None, (0.0145, 0.005), (0, 0.005)], seg=72, ribs=36, depth=0.06)
        m.merge(w, rot("x", -90), (sx * 0.120, dy - dh / 2 + 0.002, front - 0.006))
    eye_x = fw / 2 - 0.058  # magic eye, softly glowing
    slab(m, gold, 0.044, 0.017, front - 0.001, front + 0.0042, 0.0045, 0.0014, center=(eye_x, gy + 0.030))
    slab(m, Material(srgb(120, 235, 150), 0.2, emit=0.85), 0.032, 0.0070, front, front + 0.0052, 0.0025, 0.0006,
         center=(eye_x, gy + 0.030), seg=5)
    slab(m, gold, 0.070, 0.022, front - 0.001, front + 0.0042, 0.0055, 0.0014, center=(eye_x - 0.004, gy - 0.020))
    for k in range(3):
        slab(m, cream, 0.0185, 0.0125, front, front + 0.0078, 0.002, 0.0014, center=(eye_x - 0.004 + (k - 1) * 0.0200, gy - 0.020), seg=5)
    for sx in (-1, 1):
        for z in (front - 0.030, front - D + 0.035):
            foot = Mesh()
            lathe(foot, cream, [(0.0108, 0), (0.0082, 0.020), None, (0.0082, 0.020), (0, 0.020)], seg=28)
            m.merge(foot, rot("x", 90), (sx * (W / 2 - 0.075), -H / 2 + 0.002, z))
    slab(m, dark, W - 0.09, H - 0.09, front - D - 0.0015, front - D + 0.004, 0.02, 0.001)  # back panel
    save(m, "Roehrenradio")


# ------------------------------------------------------------------------------------ 2) portable radio

def portable_dial(w=2048, h=400):
    im = Image.new("RGB", (w, h), (12, 12, 13))
    d = ImageDraw.Draw(im)
    white, green, blue, red = (232, 232, 226), (96, 214, 130), (84, 152, 240), (235, 70, 50)
    bands = [("AM", white, [54, 60, 70, 80, 100, 120, 140, 160], "kHz"), ("FM", green, [88, 92, 96, 100, 104, 108], "MHz"),
             ("TV 1", white, [2, 3, 4, 5, 6], "Ch"), ("AIR", green, [108, 115, 120, 128, 136], "MHz"),
             ("WB", blue, [162, 163], "MHz"), ("PSB", green, [145, 155, 165, 175], "MHz"), ("TV 2", blue, [7, 9, 11, 13], "Ch")]
    f = font("arialbd.ttf", 34)
    for i in range(121):
        x = 210 + (w - 420) * i / 120
        d.line([(x, 14), (x, 14 + (26 if i % 10 == 0 else 14))], fill=blue, width=3)
    for r, (name, color, values, unit) in enumerate(bands):
        y = 66 + r * 47
        text(d, (40, y), name, f, color, "lm")
        text(d, (w - 40, y), unit, f, color, "rm")
        d.line([(200, y + 23), (w - 200, y + 23)], fill=(120, 120, 116), width=2)
        for i, v in enumerate(values):
            text(d, (250 + (w - 500) * (i + 0.12 * (r % 3)) / (len(values) - 0.7), y), str(v), f, color)
    d.line([(w * 0.47, 8), (w * 0.47, h - 10)], fill=red, width=7)
    return im


def perforated(w=1024, h=512, nx=36, ny=18):
    im = Image.new("RGB", (w * 2, h * 2), (30, 30, 31))
    d = ImageDraw.Draw(im)
    for y in range(ny):
        for x in range(nx):
            cx, cy, r = (x + 0.5) * w * 2 / nx, (y + 0.5) * h * 2 / ny, w * 2 / nx * 0.30
            d.ellipse([cx - r, cy - r + 3, cx + r, cy + r + 3], fill=(74, 74, 76))
            d.ellipse([cx - r, cy - r, cx + r, cy + r], fill=(3, 3, 3))
    return im.resize((w, h), Image.LANCZOS)


def band_plate(w=640, h=640):
    v = noise(w, h, 40, 1.2)[..., None] * np.array([12, 8, 5]) + np.array([92, 58, 38])
    im = to_image(v)
    d = ImageDraw.Draw(im)
    ink = (238, 224, 196)
    d.rectangle([26, 26, w - 26, h - 26], outline=ink, width=5)
    text(d, (w / 2, 96), "BAND SELECTOR", font("arialbd.ttf", 54), ink)
    for i, s in enumerate(("AM", "FM", "TV", "AIR", "WB")):
        text(d, (w / 2 + (i - 2) * 102, 190), s, font("arialbd.ttf", 36), ink)
    d.line([(60, 480), (w - 60, 480)], fill=ink, width=4)
    text(d, (w / 2, 545), "7 BAND  ·  SOLID STATE", font("arial.ttf", 38), ink)
    return im


def portable_radio():
    m = Mesh()
    W, H, D, front = 0.300, 0.200, 0.085, 0.0425
    skin = Material([1, 1, 1], 0.62, image=leather())
    chrome = Material(srgb(214, 214, 218), 0.14, 1.0)
    black = Material(srgb(20, 20, 21), 0.35)
    gold = Material(srgb(188, 142, 82), 0.35, 1.0)
    grille = Material([1, 1, 1], 0.55, image=perforated())
    dial = Material([1, 1, 1], 0.10, image=portable_dial())
    plate = Material([1, 1, 1], 0.45, image=band_plate())

    slab(m, skin, W, H, front - D, front - 0.003, 0.010, 0.004, k=12)
    bead(m, chrome, W - 0.006, H - 0.006, 0.008, 0.0022, front - 0.0022)
    bead(m, chrome, W - 0.004, H - 0.004, 0.009, 0.0016, front - D + 0.010)
    slab(m, black, W - 0.010, H - 0.010, front - 0.006, front, 0.006, 0.0012)
    fw = W - 0.022
    # dial with chrome frame, tuning knob on the right
    dw, dh, dy = 0.206, 0.052, H / 2 - 0.042
    dx = -fw / 2 + dw / 2
    slab(m, black, dw, dh, front - 0.001, front + 0.0016, 0.002, 0.0006, front=dial, center=(dx, dy), fit=True)
    bead(m, chrome, fw + 0.004, dh + 0.008, 0.004, 0.0017, front + 0.0010, center=(0, dy))
    c = (fw / 2 - 0.032, dy, front)
    lathe(m, black, [(0.0265, 0.000), (0.0265, 0.003), None, (0.0265, 0.003), (0.02, 0.003)], c, 64)
    lathe(m, chrome, [(0.0225, 0.002), (0.0225, 0.016), (0.0215, 0.0178), None, (0.0215, 0.0178), (0.0165, 0.0184), None,
                      (0.0165, 0.0184), (0.0155, 0.0172), (0.008, 0.0166), (0, 0.0164)], c, 128, ribs=64, depth=0.035)
    # golden strip and the three sliders below it
    y = dy - dh / 2 - 0.0125
    slab(m, gold, fw + 0.004, 0.0085, front - 0.001, front + 0.0022, 0.001, 0.0006, center=(0, y))
    y -= 0.0155
    for k, x in enumerate((-0.108, -0.056, 0.012)):
        slab(m, Material(srgb(6, 6, 6), 0.8), 0.044, 0.0034, front - 0.001, front + 0.0004, 0.0012, 0.0002, center=(x, y), seg=4)
        slab(m, chrome, 0.0068, 0.0110, front, front + 0.0082, 0.0012, 0.0010, center=(x + (-0.010, 0.004, 0.015)[k], y), seg=4)
    lathe(m, chrome, [(0.0048, 0), (0.0048, 0.0018), None, (0.0048, 0.0018), (0.0026, 0.0018), None, (0.0026, 0.0018), (0.0026, 0.0002)],
          (fw / 2 - 0.032, y, front), 32)
    disc(m, Material(srgb(4, 4, 4), 0.9), 0.0026, front + 0.0004, (fw / 2 - 0.032, y))
    # loudspeaker grille and the band selector
    top = y - 0.0115
    gh = top - (-H / 2 + 0.012)
    gy = top - gh / 2
    gw = 0.186
    slab(m, black, gw, gh, front - 0.001, front + 0.0018, 0.002, 0.0006, front=grille, center=(-fw / 2 + gw / 2, gy), fit=True)
    pw = fw - gw - 0.004
    px = fw / 2 - pw / 2
    slab(m, black, pw, gh, front - 0.001, front + 0.0022, 0.002, 0.0006, front=plate, center=(px, gy), fit=True)
    for k in range(5):
        slab(m, chrome, 0.0112, 0.0190, front, front + (0.0070 if k == 1 else 0.0105), 0.0010, 0.0010,
             center=(px + (k - 2) * pw * 0.159, gy - 0.004), seg=4)
    # telescopic antenna at the back right, strap lugs at the sides
    ax, az, base = W / 2 - 0.028, front - D + 0.018, H / 2
    a = Mesh()
    lathe(a, black, [(0.0085, -0.002), (0.0085, 0.004), (0.007, 0.006), None, (0.007, 0.006), (0, 0.006)], seg=32)
    z = 0.004
    for r, l in ((0.0034, 0.052), (0.0027, 0.046), (0.0021, 0.042), (0.0015, 0.036)):
        lathe(a, chrome, [(r, z), (r, z + l), None, (r, z + l), (0, z + l)], seg=20)
        z += l
    lathe(a, chrome, [(0.0034, z), (0.0038, z + 0.001), (0.0038, z + 0.008), (0.003, z + 0.010), (0, z + 0.0105)], seg=20)
    m.merge(a, rot("x", -90), (ax, base, az))
    for sx in (-1, 1):
        lug = Mesh()
        lathe(lug, chrome, [(0.0075, -0.001), (0.0075, 0.004), (0.006, 0.0055), (0, 0.006)], seg=32)
        m.merge(lug, rot("y", 90 * sx), (sx * W / 2, H / 2 - 0.030, front - D / 2))
    save(m, "Kofferradio")


# ------------------------------------------------------------------------------------ 3) kitchen radio

def kitchen_front(w=2048, h=1100):
    im = brushed(w, h)
    d = ImageDraw.Draw(im)
    ink, f = (40, 40, 44), font("arialbd.ttf", 32)
    sx, sy = w / 0.262, h / 0.1405  # pixels per meter
    at = lambda x, y: (w / 2 + x * sx, h / 2 - y * sy)
    for row, names in enumerate((("Standby", "Mode", "Clock", "Alarm", "Snooze"), ("Sleep", "Preset", "Mono", "<<", ">>"))):
        for i, s in enumerate(names):
            text(d, at(0.0195 + i * 0.0172, -0.0065 - row * 0.0225 + 0.0085), s, f, ink)
    text(d, at(-0.0125, -0.0010), "Volume", font("arialbd.ttf", 38), ink)
    text(d, at(0.1100, -0.0010), "Tune", font("arialbd.ttf", 38), ink)
    text(d, at(0.0490, -0.0535), "Remote", f, ink)
    return im


def lcd(w=1024, h=330):
    im = Image.new("RGB", (w, h), (120, 146, 255))
    d = ImageDraw.Draw(im)
    ink, ghost = (18, 22, 62), (110, 134, 240)

    def digit(x, y, s, segments, t=20):
        a, b = 92 * s, 92 * s
        box = {"a": [(x, y), (x + a, y)], "b": [(x + a, y), (x + a, y + b)], "c": [(x + a, y + b), (x + a, y + 2 * b)],
               "d": [(x, y + 2 * b), (x + a, y + 2 * b)], "e": [(x, y + b), (x, y + 2 * b)], "f": [(x, y), (x, y + b)], "g": [(x, y + b), (x + a, y + b)]}
        for k in sorted(box, key=lambda k: k in segments):
            (x0, y0), (x1, y1) = box[k]
            g = 13
            if y0 == y1:
                x0, x1 = x0 + g, x1 - g
            else:
                y0, y1 = y0 + g, y1 - g
            d.line([(x0, y0), (x1, y1)], fill=ink if k in segments else ghost, width=t)

    seg = {"1": "bc", "2": "abged", "9": "abcdfg", "3": "abgcd", "0": "abcdef"}
    for x, c in ((330, "9"), (480, "1"), (660, "2")):  # 91.2
        digit(x, 72, 1.0, seg[c])
    d.ellipse([608, 244, 632, 268], fill=ink)
    text(d, (150, 100), "FM", font("arialbd.ttf", 52), ink)
    text(d, (890, 100), "ST", font("arialbd.ttf", 46), ink)
    text(d, (890, 170), "MHz", font("arialbd.ttf", 46), ink)
    return im


def speaker_mesh(size=512, n=24):
    im = Image.new("RGB", (size * 2, size * 2), (44, 44, 46))
    d = ImageDraw.Draw(im)
    s = size * 2 / n
    for y in range(n + 1):
        for x in range(-1, n + 1):
            cx, cy = (x + 0.5 * (y % 2)) * s, y * s
            d.ellipse([cx - s * 0.36, cy - s * 0.36, cx + s * 0.36, cy + s * 0.36], fill=(5, 5, 6))
    return im.resize((size, size), Image.LANCZOS)


def kitchen_radio():
    m = Mesh()
    W, H, D, front = 0.300, 0.170, 0.150, 0.075
    case = Material(srgb(24, 24, 27), 0.42)
    alu = Material([1, 1, 1], 0.36, 1.0, image=kitchen_front())
    metal = Material(srgb(206, 206, 210), 0.26, 1.0)
    black = Material(srgb(9, 9, 10), 0.3)
    grille = Material([1, 1, 1], 0.6, image=speaker_mesh())

    # the case stands a little in front of the aluminium: four walls around it
    slab(m, case, W, H, front - D, front - 0.012, 0.010, 0.004, k=10)
    pts, nrm, length = rounded(W, H, 0.010, 10)
    inner, innern, _ = rounded(W - 0.028, H - 0.028, 0.004, 10)
    pts, nrm, inner, innern = (np.vstack([a, a[:1]]) for a in (pts, nrm, inner, innern))

    def ring(p, z, n, nz):
        return np.column_stack([p, np.full(len(p), z)]), np.column_stack([n, np.full(len(p), nz)]), np.column_stack([length, np.full(len(p), z)])

    b = 0.004
    rings = [ring(pts, front - 0.018, nrm, 0)]
    for s in range(5):
        a = math.pi / 2 * s / 4
        rings.append(ring(pts - nrm * b * (1 - math.cos(a)), front - b * (1 - math.sin(a)), nrm * math.cos(a), math.sin(a)))
    rings.append(ring(inner + innern * 0.001, front, innern * 0, 1))
    strip(m, case, rings)
    strip(m, case, [ring(inner + innern * 0.001, front, -innern, 0.3), ring(inner, front - 0.012, -innern, 0)])
    base = front - 0.007
    slab(m, case, W - 0.028, H - 0.028, front - 0.014, base, 0.004, 0.0004, front=alu, fit=True)

    c = (-0.0815, 0.004)  # loudspeaker
    lathe(m, metal, [(0.0500, 0), (0.0500, 0.0022), (0.0485, 0.0036), (0.0455, 0.0036), (0.0440, 0.0020), (0.0440, -0.001)], (*c, base), 96)
    # slightly domed grille
    ang = np.linspace(0, 2 * math.pi, 73)
    rings = []
    for r in np.linspace(0.0442, 0.0001, 9):
        z = base + 0.0005 + 0.0045 * (1 - (r / 0.0442) ** 2)
        n = np.column_stack([np.cos(ang) * r * 4.6, np.sin(ang) * r * 4.6, np.ones(73)])
        p = np.column_stack([np.cos(ang) * r, np.sin(ang) * r])
        rings.append((np.column_stack([p + np.array(c), np.full(73, z)]), n, p * 24))
    strip(m, grille, rings)

    slab(m, metal, 0.094, 0.034, base - 0.001, base + 0.0030, 0.003, 0.0012, center=(0.0505, 0.0400))
    slab(m, black, 0.086, 0.0265, base, base + 0.0034, 0.0015, 0.0004, center=(0.0505, 0.0400))
    slab(m, black, 0.0715, 0.0230, base, base + 0.0037, 0.0008, 0.0001, center=(0.0505, 0.0400), fit=True,
         front=Material([1, 1, 1], 0.2, image=lcd(), emit=0.95))
    for row in range(2):
        for i in range(5):
            slab(m, metal, 0.0158, 0.0058, base - 0.001, base + 0.0052, 0.0022, 0.0012,
                 center=(0.0195 + i * 0.0172, -0.0065 - row * 0.0225), seg=5, steps=3)
    for x in (-0.0125, 0.1100):
        k = (x, -0.0190, base)
        lathe(m, black, [(0.0128, 0), (0.0128, 0.0010), None, (0.0128, 0.0010), (0.010, 0.0010)], k, 48)
        lathe(m, metal, [(0.0112, 0.0008), (0.0108, 0.0150), (0.0100, 0.0162), None, (0.0100, 0.0162), (0.005, 0.0160), (0, 0.0160)], k, 72)
        slab(m, black, 0.0012, 0.0055, base + 0.0158, base + 0.0165, 0.0005, 0.0002, center=(x, -0.0190 + 0.0062), seg=3, steps=1)
    slab(m, black, 0.020, 0.0050, base - 0.001, base + 0.0012, 0.0018, 0.0005, center=(0.0490, -0.0470), seg=5)  # remote sensor
    for sx in (-1, 1):
        for z in (front - 0.022, front - D + 0.022):
            foot = Mesh()
            lathe(foot, black, [(0.009, 0), (0.009, 0.006), None, (0.009, 0.006), (0, 0.006)], seg=28)
            m.merge(foot, rot("x", 90), (sx * (W / 2 - 0.028), -H / 2 + 0.001, z))
    save(m, "Kuechenradio")


if __name__ == "__main__":
    valve_radio()
    portable_radio()
    kitchen_radio()
