"""Level 46, the wiki's "Arabian Desert": open sand, scattered sandstone ruins (the only shelter), rare oases. The models
(0 on the sand under the middle; front toward +Y):

  Assets/Models/Desert/Dune/       a long dune, 60 m by 26 m, 9 m high, its crest sharp on the lee side, ripples on it
  Assets/Models/Desert/RuinWalls/  the broken sandstone walls of a small building, 10 m square, a doorway, fallen blocks
  Assets/Models/Desert/RuinArch/   a sandstone arch standing alone, 6 m, half buried
  Assets/Models/Desert/Temple/     the big ruin: a 24 m colonnade round a stepped platform, broken columns, a doorway
                                   in its back wall (where the office door is)
  Assets/Models/Desert/Oasis/      an oasis: a pool's sandy bank, reeds, rocks (its water and its palms are placed)
  Assets/Models/Desert/OasisWater/ the oasis pool's still water, 9 m across

usage: python3 Tools/Levels/make_desert.py      (bpy and Pillow)
Then make_desert_prefabs.py ASSETDB. Placed by Level0Layout BuildDesert (scene 39).
"""
import math
import random
import sys
from pathlib import Path

from PIL import Image, ImageDraw, ImageFilter

sys.path.insert(0, str(Path(__file__).resolve().parent))
import make_fields as F  # noqa: E402
import make_paradise as Pd  # noqa: E402

F.OUT = F.ROOT / "Assets" / "Models" / "Desert"

SLOTS = 6
W = 64 * SLOTS


def slot(k):
    return (k / SLOTS + 0.004, (k + 1) / SLOTS - 0.004)


SAND, STONE, DARKSTONE, REED, ROCK, WET = (slot(k) for k in range(SLOTS))


def textures(folder, name, rng):
    im = Image.new("RGB", (W, 256))
    d = ImageDraw.Draw(im)
    x = lambda k: 64 * k  # noqa: E731
    d.rectangle((x(0), 0, x(1) - 1, 255), fill=(214, 182, 132))  # sand, wind ripples across it
    for yy in range(0, 256, 5):
        d.line((x(0), yy, x(1) - 1, yy + rng.randrange(-2, 3)), fill=(198, 166, 118))
    for _ in range(300):
        px, py = x(0) + rng.randrange(64), rng.randrange(256)
        c = rng.randrange(-20, 16)
        d.point((px, py), fill=(214 + c, 182 + c, 132 + c))
    d.rectangle((x(1), 0, x(2) - 1, 255), fill=(198, 160, 110))  # sandstone blocks, weathered
    for yy in range(0, 256, 16):
        d.line((x(1), yy, x(2) - 1, yy), fill=(160, 126, 84), width=2)
        for k in range(0, 64, 22):
            ox = (yy // 16 % 2) * 11
            d.line((x(1) + k + ox, yy, x(1) + k + ox, yy + 16), fill=(160, 126, 84), width=2)
    for _ in range(120):
        px, py = x(1) + rng.randrange(64), rng.randrange(256)
        d.ellipse((px, py, px + 2, py + 2), fill=(176, 140, 96))
    d.rectangle((x(2), 0, x(3) - 1, 255), fill=(150, 114, 76))  # the shaded, older stone
    d.rectangle((x(3), 0, x(4) - 1, 255), fill=(110, 120, 60))
    d.rectangle((x(4), 0, x(5) - 1, 255), fill=(140, 116, 86))
    d.rectangle((x(5), 0, x(6) - 1, 255), fill=(150, 124, 86))  # wet sand at the water's edge
    im.filter(ImageFilter.GaussianBlur(0.5)).save(folder / f"{name}_basecolor.png")


def save(name, v, f, u, rough=0.9, extra=None):
    folder = F.export(name, v, f, u)
    textures(folder, name, random.Random(name))
    F.save_material(folder, name, f"{name}_basecolor.png", rough=rough, double=True, extra=extra or {})


def tube(x0, y0, z0, x1, y1, z1, r0, r1, v, f, u, uv, segs=6):
    n0 = len(u)
    Pd.limb(x0, y0, z0, x1, y1, z1, r0, r1, v, f, u, segs=segs)
    for i in range(n0, len(u)):
        u[i] = (uv[0] + (uv[1] - uv[0]) * u[i][0] / 0.48, u[i][1])


def dune(name):
    v, f, u = [], [], []
    nx, ny, L, D, H = 30, 14, 30.0, 13.0, 9.0
    for i in range(nx + 1):
        for j in range(ny + 1):
            xx = -L + 2 * L * i / nx
            t = j / ny  # 0 windward foot to 1 lee foot
            crest = 0.62  # the crest, toward the lee side; sharp there
            along = math.cos(math.pi * xx / (2 * L)) ** 1.4
            if t < crest:
                z = H * along * (t / crest) ** 1.3
            else:
                z = H * along * (1 - (t - crest) / (1 - crest)) ** 0.7
            v.append((xx, -D + 2 * D * t, max(0.0, z) - 0.05))
            u.append((SAND[0] + (SAND[1] - SAND[0]) * i / nx, t * 4.0))
    for i in range(nx):
        for j in range(ny):
            a = i * (ny + 1) + j
            f.append((a, a + ny + 1, a + ny + 2, a + 1))
    save(name, v, f, u)


def ruin_walls(name):
    rng = random.Random(name)
    v, f, u = [], [], []
    hw, t = 5.0, 0.5
    for (x0, y0, x1, y1) in ((-hw, -hw, -1.0, -hw + t), (1.0, -hw, hw, -hw + t), (-hw, hw - t, hw, hw), (-hw, -hw, -hw + t, hw), (hw - t, -hw, hw, hw)):
        # each wall broken down to a ragged top, block by block
        steps = max(1, int(max(x1 - x0, y1 - y0) / 1.0))
        for k in range(steps):
            if (x1 - x0) > (y1 - y0):
                a, b = x0 + (x1 - x0) * k / steps, x0 + (x1 - x0) * (k + 1) / steps
                F.box(a, y0, 0.0, b, y1, rng.uniform(0.8, 3.6), v, f, u, *STONE)
            else:
                a, b = y0 + (y1 - y0) * k / steps, y0 + (y1 - y0) * (k + 1) / steps
                F.box(x0, a, 0.0, x1, b, rng.uniform(0.8, 3.6), v, f, u, *STONE)
    F.box(-1.2, -hw - 0.1, 2.4, 1.2, -hw + t + 0.1, 3.0, v, f, u, *DARKSTONE)  # the lintel over the doorway
    for _ in range(6):  # fallen blocks
        bx, by = rng.uniform(-hw - 3, hw + 3), rng.uniform(-hw - 3, hw + 3)
        F.box(bx - 0.5, by - 0.3, 0.0, bx + 0.5, by + 0.3, 0.5, v, f, u, *STONE)
    F.box(-hw + t, -hw + t, 0.0, hw - t, hw - t, 0.25, v, f, u, *SAND)  # sand drifted in
    save(name, v, f, u)


def ruin_arch(name):
    v, f, u = [], [], []
    for s in (-1, 1):
        F.box(s * 2.0 - 0.6, -0.6, -1.0, s * 2.0 + 0.6, 0.6, 4.2, v, f, u, *STONE)
    n = 9
    for k in range(n):  # the arch's voussoirs
        a0, a1 = math.pi * k / n, math.pi * (k + 1) / n
        x0, z0 = 2.0 * math.cos(a0), 4.2 + 1.6 * math.sin(a0)
        x1, z1 = 2.0 * math.cos(a1), 4.2 + 1.6 * math.sin(a1)
        F.box(min(x0, x1) - 0.3, -0.6, min(z0, z1) - 0.4, max(x0, x1) + 0.3, 0.6, max(z0, z1) + 0.3, v, f, u, *STONE)
    F.box(-3.5, -2.5, -0.1, 3.5, 2.5, 0.4, v, f, u, *SAND)  # half buried
    save(name, v, f, u)


def temple(name):
    rng = random.Random(name)
    v, f, u = [], [], []
    for k, (s, z0, z1) in enumerate(((14.0, 0.0, 0.6), (12.5, 0.6, 1.2), (11.0, 1.2, 1.8))):  # the stepped platform
        F.box(-s, -s, z0, s, s, z1, v, f, u, *(STONE if k % 2 == 0 else DARKSTONE))
    for k in range(-5, 6):  # the colonnade, columns broken off at different heights
        for (cx, cy) in ((k * 2.0, -10.0), (k * 2.0, 10.0), (-10.0, k * 2.0), (10.0, k * 2.0)):
            top = 1.8 + (rng.uniform(1.5, 7.5) if rng.random() > 0.2 else 0.6)
            tube(cx, cy, 1.8, cx, cy, top, 0.45, 0.4, v, f, u, STONE, segs=8)
            if top > 8.5:
                F.box(cx - 0.7, cy - 0.7, top, cx + 0.7, cy + 0.7, top + 0.5, v, f, u, *STONE)
    F.box(-6.0, 6.0, 1.8, -1.2, 7.0, 7.5, v, f, u, *DARKSTONE)  # the inner sanctum's back wall, its doorway
    F.box(1.2, 6.0, 1.8, 6.0, 7.0, 7.5, v, f, u, *DARKSTONE)
    F.box(-1.2, 6.0, 4.4, 1.2, 7.0, 7.5, v, f, u, *DARKSTONE)
    for _ in range(10):  # fallen drums of columns
        bx, by = rng.uniform(-16, 16), rng.uniform(-16, 16)
        tube(bx, by, 0.35, bx + rng.uniform(-1.4, 1.4), by + rng.uniform(-1.4, 1.4), 0.35, 0.4, 0.4, v, f, u, STONE, segs=8)
    save(name, v, f, u)


def oasis(name):
    rng = random.Random(name)
    v, f, u = [], [], []
    segs, R = 28, 4.5
    prof = [(1.5, 0.0), (1.15, 0.12), (1.0, 0.2), (0.95, 0.12)]
    s0 = len(v)
    for i, (share, z) in enumerate(prof):
        for j in range(segs):
            a = math.tau * j / segs
            k = 1 + 0.1 * math.sin(3 * a + 0.4)
            v.append((R * share * k * math.cos(a), R * share * k * math.sin(a), z))
            u.append(((SAND if i == 0 else WET)[0] + 0.1 * j / segs, i / 3))
    for i in range(len(prof) - 1):
        for j in range(segs):
            a0 = s0 + i * segs + j
            b0 = s0 + i * segs + (j + 1) % segs
            f.append((b0, a0, a0 + segs, b0 + segs))
    for _ in range(40):
        a = rng.uniform(0, math.tau)
        r = R * rng.uniform(0.95, 1.1)
        x, y = r * math.cos(a), r * math.sin(a)
        tube(x, y, 0.1, x + rng.uniform(-0.1, 0.1), y + rng.uniform(-0.1, 0.1), rng.uniform(0.7, 1.5), 0.02, 0.006, v, f, u, REED, segs=3)
    for _ in range(5):
        a = rng.uniform(0, math.tau)
        F.blob(rng, R * 1.2 * math.cos(a), R * 1.2 * math.sin(a), 0.2, rng.uniform(0.3, 0.7), v, f, u, *ROCK, rings=4, segs=7, squash=0.6)
    save(name, v, f, u)


def oasis_water(name):
    v, f, u = [], [], []
    segs, R = 28, 4.5 * 0.97
    for j in range(segs):
        a = math.tau * j / segs
        k = 1 + 0.1 * math.sin(3 * a + 0.4)
        v.append((R * k * math.cos(a), R * k * math.sin(a), 0.16))
        u.append((0.5 + 0.5 * k * math.cos(a), 0.5 + 0.5 * k * math.sin(a)))
    v.append((0, 0, 0.16))
    u.append((0.5, 0.5))
    for j in range(segs):
        f.append((j, (j + 1) % segs, segs))
    F.export(name, v, f, u)


if __name__ == "__main__":
    import bpy  # noqa: F401
    F.OUT.mkdir(parents=True, exist_ok=True)
    dune("Dune")
    ruin_walls("RuinWalls")
    ruin_arch("RuinArch")
    temple("Temple")
    oasis("Oasis")
    oasis_water("OasisWater")
