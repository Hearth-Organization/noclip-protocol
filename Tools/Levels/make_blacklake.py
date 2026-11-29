"""Level 41, the wiki's "The Black Lake": a boiling, flaming tar pit in charcoal-black desert under grey fog. The models
(0 at the ground or the tar's surface under the middle; front toward +Y):

  Assets/Models/BlackLake/TelegraphPole/  a leaning wooden telegraph pole, 9 m, its crossarm and glass insulators
  Assets/Models/BlackLake/Pylon/          a steel lattice power pylon, 28 m, two crossarms and insulator strings
  Assets/Models/BlackLake/SunkenRoof/     a house's gable roof and chimney poking up out of the tar
  Assets/Models/BlackLake/Pier/           20 m of tarred wooden pier on posts, deck at 0.9 m, a few planks gone
  Assets/Models/BlackLake/DeadBush/       a dry dead bush of charcoal twigs
  Assets/Models/BlackLake/TarFlame/       a patch of burning tar: tongues of flame over a scorched crust

usage: python3 Tools/Levels/make_blacklake.py      (bpy and Pillow)
Then make_blacklake_prefabs.py ASSETDB once the PC has processed them. Placed by Level0Layout BuildBlackLake (scene 34).
"""
import math
import random
import sys
from pathlib import Path

from PIL import Image, ImageDraw, ImageFilter

sys.path.insert(0, str(Path(__file__).resolve().parent))
import make_fields as F  # noqa: E402
import make_paradise as Pd  # noqa: E402  (limb)

F.OUT = F.ROOT / "Assets" / "Models" / "BlackLake"

SLOTS = 9
W = 64 * SLOTS


def slot(k):
    return (k / SLOTS + 0.004, (k + 1) / SLOTS - 0.004)


WOOD, STEEL, TAR, SHINGLE, BRICK, WIRE, FLAME, CHAR, GLASS = (slot(k) for k in range(SLOTS))
GLOWING = (6,)


def textures(folder, name, rng):
    im = Image.new("RGB", (W, 256))
    d = ImageDraw.Draw(im)
    x = lambda k: 64 * k  # noqa: E731
    d.rectangle((x(0), 0, x(1) - 1, 255), fill=(92, 84, 74))  # weathered grey wood, its grain along v
    for i in range(0, 64, 2):
        c = rng.randrange(-16, 16)
        d.line((x(0) + i, 0, x(0) + i + rng.randrange(-2, 3), 255), fill=(88 + c, 80 + c, 70 + c))
    d.rectangle((x(1), 0, x(2) - 1, 255), fill=(128, 130, 132))  # galvanised steel, rust spots
    for _ in range(60):
        px, py = x(1) + rng.randrange(64), rng.randrange(256)
        d.ellipse((px, py, px + 3, py + 5), fill=(112, 76, 52))
    d.rectangle((x(2), 0, x(3) - 1, 255), fill=(10, 10, 11))  # tar
    d.rectangle((x(3), 0, x(4) - 1, 255), fill=(62, 54, 52))  # asphalt shingles, rows
    for y in range(0, 256, 10):
        d.line((x(3), y, x(4) - 1, y), fill=(36, 32, 30), width=2)
        for k in range(0, 64, 12):
            d.line((x(3) + k + (y // 10 % 2) * 6, y, x(3) + k + (y // 10 % 2) * 6, y + 10), fill=(44, 38, 36))
    d.rectangle((x(4), 0, x(5) - 1, 255), fill=(98, 52, 40))  # brick
    for y in range(0, 256, 8):
        d.line((x(4), y, x(5) - 1, y), fill=(70, 66, 60))
        for k in range(0, 64, 16):
            d.line((x(4) + k + (y // 8 % 2) * 8, y, x(4) + k + (y // 8 % 2) * 8, y + 8), fill=(70, 66, 60))
    d.rectangle((x(5), 0, x(6) - 1, 255), fill=(20, 20, 20))
    for yy in range(256):  # flame: white-yellow at the root (v = 0, bottom of the image) to deep orange at the tips
        t = 1.0 - yy / 255.0
        d.line((x(6), yy, x(7) - 1, yy), fill=(255, int(240 - 150 * t), int(150 - 140 * t)))
    d.rectangle((x(7), 0, x(8) - 1, 255), fill=(24, 22, 21))  # charred wood, cracks
    for _ in range(40):
        px, py = x(7) + rng.randrange(64), rng.randrange(256)
        d.line((px, py, px + rng.randrange(-6, 6), py + rng.randrange(4, 14)), fill=(8, 8, 8))
    d.rectangle((x(8), 0, x(9) - 1, 255), fill=(120, 168, 150))  # old green glass insulators
    im.filter(ImageFilter.GaussianBlur(0.5)).save(folder / f"{name}_basecolor.png")
    glow = Image.new("RGB", (W, 256), (0, 0, 0))
    for k in GLOWING:
        glow.paste(im.crop((x(k), 0, x(k + 1), 256)), (x(k), 0))
    glow.save(folder / f"{name}_emissive.png")


def save(name, v, f, u, glow=0.0, rough=0.7):
    folder = F.export(name, v, f, u)
    textures(folder, name, random.Random(name))
    extra = {}
    if glow > 0.0:
        extra = {"emissive.enable": True, "emissive.textureMap": f"{name}_emissive.png", "emissive.color": [1.0, 1.0, 1.0, 1.0],
                 "emissive.intensity": glow}
    F.save_material(folder, name, f"{name}_basecolor.png", rough=rough, double=True, extra=extra)


def tube(x0, y0, z0, x1, y1, z1, r0, r1, v, f, u, uv, segs=6):
    n0 = len(u)
    Pd.limb(x0, y0, z0, x1, y1, z1, r0, r1, v, f, u, segs=segs)
    for i in range(n0, len(u)):
        u[i] = (uv[0] + (uv[1] - uv[0]) * u[i][0] / 0.48, u[i][1])


def telegraph_pole(name):
    rng = random.Random(name)
    v, f, u = [], [], []
    lx, ly = rng.uniform(-0.5, 0.5), rng.uniform(-0.3, 0.3)  # it leans
    top = (lx, ly, 9.0)
    tube(0, 0, -0.5, *top, 0.16, 0.12, v, f, u, WOOD, segs=8)
    at = lambda t: (lx * t, ly * t, -0.5 + 9.5 * t)  # noqa: E731
    cx, cy, cz = at(0.92)
    tube(cx - 1.2, cy, cz, cx + 1.2, cy, cz, 0.06, 0.06, v, f, u, WOOD)  # the crossarm
    for k in (-1.0, -0.4, 0.4, 1.0):
        tube(cx + k, cy, cz + 0.05, cx + k, cy, cz + 0.18, 0.012, 0.012, v, f, u, STEEL)
        tube(cx + k, cy, cz + 0.18, cx + k, cy, cz + 0.3, 0.045, 0.03, v, f, u, GLASS)
        if rng.random() < 0.5:  # a snapped wire hanging down
            tube(cx + k, cy, cz + 0.25, cx + k + rng.uniform(-0.4, 0.4), cy + rng.uniform(-0.4, 0.4), cz - rng.uniform(1.5, 4.0), 0.008, 0.008, v, f, u, WIRE, segs=3)
    tube(cx - 0.9, cy, cz - 0.7, cx, cy, cz - 0.05, 0.02, 0.02, v, f, u, STEEL)  # braces
    tube(cx + 0.9, cy, cz - 0.7, cx, cy, cz - 0.05, 0.02, 0.02, v, f, u, STEEL)
    save(name, v, f, u, rough=0.85)


def pylon(name):
    v, f, u = [], [], []
    H = 28.0
    base, waist, peak = 3.6, 1.2, 0.6

    def half(z):
        if z < 18.0:
            return base + (waist - base) * z / 18.0
        return waist + (peak - waist) * (z - 18.0) / (H - 18.0)
    corners = [(-1, -1), (1, -1), (1, 1), (-1, 1)]
    levels = [0.0, 3.0, 6.0, 9.0, 12.0, 15.0, 18.0, 21.0, 24.5, H]
    for (sx, sy) in corners:  # the four legs
        for z0, z1 in zip(levels, levels[1:]):
            tube(sx * half(z0), sy * half(z0), z0 - (0.6 if z0 == 0 else 0.0), sx * half(z1), sy * half(z1), z1, 0.07, 0.06, v, f, u, STEEL, segs=4)
    for z0, z1 in zip(levels, levels[1:]):  # bracing on each face: a ring, and a cross
        for k in range(4):
            ax, ay = corners[k]
            bx, by = corners[(k + 1) % 4]
            tube(ax * half(z1), ay * half(z1), z1, bx * half(z1), by * half(z1), z1, 0.035, 0.035, v, f, u, STEEL, segs=4)
            tube(ax * half(z0), ay * half(z0), z0, bx * half(z1), by * half(z1), z1, 0.03, 0.03, v, f, u, STEEL, segs=4)
            tube(bx * half(z0), by * half(z0), z0, ax * half(z1), ay * half(z1), z1, 0.03, 0.03, v, f, u, STEEL, segs=4)
    for z, reach in ((19.0, 6.5), (24.0, 4.8)):  # the crossarms and their insulator strings
        for s in (-1, 1):
            hz = half(z)
            tube(s * hz, -hz, z, s * reach, 0, z, 0.05, 0.04, v, f, u, STEEL, segs=4)
            tube(s * hz, hz, z, s * reach, 0, z, 0.05, 0.04, v, f, u, STEEL, segs=4)
            tube(s * hz, 0, z + 1.4, s * reach, 0, z, 0.04, 0.04, v, f, u, STEEL, segs=4)
            for k in range(8):
                zz = z - 0.15 - 0.22 * k
                tube(s * reach, 0, zz, s * reach, 0, zz - 0.12, 0.11, 0.11, v, f, u, GLASS, segs=8)
    save(name, v, f, u, rough=0.5)


def sunken_roof(name):
    rng = random.Random(name)
    v, f, u = [], [], []
    w, d, rise, eave = 4.2, 5.2, 2.8, 0.15  # half width, half depth; the eaves just over the tar
    for s in (-1, 1):  # the two slopes (thick enough to read from both sides)
        q = len(v)
        for (xx, yy, zz) in ((s * (w + 0.4), -d - 0.3, eave), (s * (w + 0.4), d + 0.3, eave), (0, d + 0.3, eave + rise), (0, -d - 0.3, eave + rise)):
            v.append((xx, yy, zz))
        u += [(SHINGLE[0], 0.0), (SHINGLE[1], 0.0), (SHINGLE[1], 1.0), (SHINGLE[0], 1.0)]
        f.append((q, q + 1, q + 2, q + 3) if s > 0 else (q + 3, q + 2, q + 1, q))
    for s in (-1, 1):  # the gable ends: siding, one with a broken attic window
        q = len(v)
        for (xx, zz) in ((-w, -1.0), (w, -1.0), (0, eave + rise - 0.05)):
            v.append((xx, s * d, zz))
        u += [(WOOD[0], 0.0), (WOOD[1], 0.0), ((WOOD[0] + WOOD[1]) / 2, 1.0)]
        f.append((q, q + 1, q + 2) if s < 0 else (q + 2, q + 1, q))
    F.box(-0.5, -d - 0.02, 1.1, 0.5, -d + 0.02, 1.9, v, f, u, *TAR)  # the attic window's black hole
    cx = rng.uniform(-2.0, 2.0)
    F.box(cx - 0.45, 1.0, eave + rise * (1 - abs(cx) / w) - 0.5, cx + 0.45, 1.9, eave + rise + 1.1, v, f, u, *BRICK)
    F.box(-w - 0.4, -d - 0.32, eave - 0.05, w + 0.4, -d - 0.26, eave + 0.12, v, f, u, *WOOD)  # a gutter, tarred
    tube(w * 0.6, d * 0.5, eave + rise * 0.4, w * 0.6 + 0.3, d * 0.5 - 0.2, eave + rise * 0.4 + 1.6, 0.02, 0.015, v, f, u, STEEL, segs=4)  # a bent aerial
    save(name, v, f, u, rough=0.75)


def pier(name):
    rng = random.Random(name)
    v, f, u = [], [], []
    deck, L, half = 0.9, 20.0, 1.2
    y = 0.0
    while y < L:  # planks across, a few gone
        if not (y > 3.0 and rng.random() < 0.06):
            F.box(-half, y + 0.01, deck - 0.05, half + rng.uniform(-0.1, 0.1), y + 0.19, deck, v, f, u, *WOOD)
        y += 0.2
    for s in (-1, 1):
        F.box(s * half - 0.08, 0.0, deck - 0.3, s * half + 0.08, L, deck - 0.05, v, f, u, *CHAR)  # stringers, tarred
        for k in range(0, int(L) + 1, 3):
            tube(s * (half - 0.05), k, -2.5, s * (half - 0.05), k, deck + 1.0 * (k % 6 == 0 or rng.random() < 0.7), 0.1, 0.1, v, f, u, CHAR, segs=6)
        F.box(s * half - 0.05, 0.0, deck + 0.9, s * half + 0.05, L * rng.uniform(0.6, 1.0), deck + 1.0, v, f, u, *WOOD)  # the rail
    save(name, v, f, u, rough=0.8)


def dead_bush(name):
    rng = random.Random(name)
    v, f, u = [], [], []

    def branch(x, y, z, a, tilt, length, r, depth):
        x1 = x + math.cos(a) * math.sin(tilt) * length
        y1 = y + math.sin(a) * math.sin(tilt) * length
        z1 = z + math.cos(tilt) * length
        tube(x, y, z, x1, y1, z1, r, r * 0.6, v, f, u, CHAR, segs=4)
        if depth > 0:
            for _ in range(2 + (rng.random() < 0.4)):
                branch(x1, y1, z1, a + rng.uniform(-0.9, 0.9), min(1.3, tilt + rng.uniform(-0.2, 0.4)), length * 0.65, r * 0.6, depth - 1)
    for k in range(6):
        branch(0, 0, 0, math.tau * k / 6 + rng.uniform(-0.3, 0.3), rng.uniform(0.3, 0.8), rng.uniform(0.4, 0.7), 0.025, 3)
    save(name, v, f, u, rough=0.9)


def tar_flame(name):
    rng = random.Random(name)
    v, f, u = [], [], []
    q = len(v)
    segs = 14
    for j in range(segs):  # the scorched crust, a low mound
        a = math.tau * j / segs
        r = 1.4 * (1 + 0.15 * math.sin(3 * a))
        v.append((r * math.cos(a), r * math.sin(a), 0.02))
        u.append((TAR[0] + (TAR[1] - TAR[0]) * (0.5 + 0.5 * math.cos(a)), 0.5 + 0.5 * math.sin(a)))
    v.append((0, 0, 0.12))
    u.append(((TAR[0] + TAR[1]) / 2, 0.5))
    for j in range(segs):
        f.append((q + j, q + (j + 1) % segs, q + segs))
    for _ in range(16):  # tongues of flame, leaning with the heat
        x, y = rng.uniform(-0.9, 0.9), rng.uniform(-0.9, 0.9)
        h = rng.uniform(0.5, 1.6) * (1.2 - math.hypot(x, y) * 0.6)
        tube(x, y, 0.05, x + rng.uniform(-0.25, 0.25), y + rng.uniform(-0.25, 0.25), h, rng.uniform(0.1, 0.22), 0.01, v, f, u, FLAME, segs=6)
    save(name, v, f, u, glow=6.0, rough=0.9)


if __name__ == "__main__":
    import bpy  # noqa: F401
    F.OUT.mkdir(parents=True, exist_ok=True)
    telegraph_pole("TelegraphPole")
    pylon("Pylon")
    sunken_roof("SunkenRoof")
    pier("Pier")
    dead_bush("DeadBush")
    tar_flame("TarFlame")
