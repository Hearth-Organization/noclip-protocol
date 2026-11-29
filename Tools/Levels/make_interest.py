"""Level 42, the wiki's "a place of interest": dull violet light with no source, a huge mass low in the sky, plains of
dried grass under tilted grey pillars that hang in the air, islands on basalt spires over a bottomless abyss, a foggy
black pier, irregular buildings grown into each other like branches, a black iridescent ocean that never stops
turning. The models (0 at the ground, or the top of the spire, under the middle):

  Assets/Models/Interest/PillarA/ PillarB/ PillarC/  grey stone pillars, 26-34 m long, hanging tilted (10, 22, 35 deg)
  Assets/Models/Interest/SpireIsland/   a basalt spire of clustered columns down 220 m, its top a 13 m island of dry grass
  Assets/Models/Interest/StackedHouses/ irregular grey buildings, their foundations sunk into each other, stacked up
  Assets/Models/Interest/BlackPier/     24 m of a black pier, 3 m wide, its legs going down out of sight
  Assets/Models/Interest/Whirlpool/     a slow black whirlpool on the ocean, 28 m across, oily colours on its arms

usage: python3 Tools/Levels/make_interest.py      (bpy and Pillow)
Then make_interest_prefabs.py ASSETDB. Placed by Level0Layout BuildPlaceOfInterest (scene 35).
"""
import math
import random
import sys
from pathlib import Path

from PIL import Image, ImageDraw, ImageFilter

sys.path.insert(0, str(Path(__file__).resolve().parent))
import make_fields as F  # noqa: E402
import make_paradise as Pd  # noqa: E402

F.OUT = F.ROOT / "Assets" / "Models" / "Interest"

SLOTS = 6
W = 64 * SLOTS


def slot(k):
    return (k / SLOTS + 0.004, (k + 1) / SLOTS - 0.004)


STONE, BASALT, GRASS, PLASTER, BLACK, OIL = (slot(k) for k in range(SLOTS))


def textures(folder, name, rng):
    im = Image.new("RGB", (W, 256))
    d = ImageDraw.Draw(im)
    x = lambda k: 64 * k  # noqa: E731
    d.rectangle((x(0), 0, x(1) - 1, 255), fill=(128, 126, 130))  # weathered grey stone, streaks
    for _ in range(90):
        px, py = x(0) + rng.randrange(64), rng.randrange(256)
        c = 110 + rng.randrange(36)
        d.line((px, py, px + rng.randrange(-2, 3), py + rng.randrange(6, 30)), fill=(c, c, c + 3))
    d.rectangle((x(1), 0, x(2) - 1, 255), fill=(42, 42, 46))  # basalt, its column seams
    for k in range(0, 64, 9):
        d.line((x(1) + k, 0, x(1) + k, 255), fill=(26, 26, 30), width=2)
    d.rectangle((x(2), 0, x(3) - 1, 255), fill=(150, 132, 92))  # dried grass
    for _ in range(500):
        px, py = x(2) + rng.randrange(64), rng.randrange(256)
        c = rng.randrange(-30, 25)
        d.line((px, py, px + rng.randrange(-2, 3), py + rng.randrange(3, 8)), fill=(150 + c, 132 + c, 90 + c // 2))
    d.rectangle((x(3), 0, x(4) - 1, 255), fill=(150, 148, 152))  # flat grey plaster
    d.rectangle((x(4), 0, x(5) - 1, 255), fill=(12, 12, 14))
    for yy in range(256):  # oily iridescence: violet, teal, gold bands on black
        t = yy / 255.0
        c = (int(30 + 40 * math.sin(t * 9.0)), int(26 + 36 * math.sin(t * 9.0 + 2.1)), int(40 + 44 * math.sin(t * 9.0 + 4.2)))
        d.line((x(5), yy, x(6) - 1, yy), fill=tuple(max(4, v) for v in c))
    im.filter(ImageFilter.GaussianBlur(0.6)).save(folder / f"{name}_basecolor.png")


def save(name, v, f, u, rough=0.8, extra=None):
    folder = F.export(name, v, f, u)
    textures(folder, name, random.Random(name))
    F.save_material(folder, name, f"{name}_basecolor.png", rough=rough, double=True, extra=extra or {})


def tube(x0, y0, z0, x1, y1, z1, r0, r1, v, f, u, uv, segs=6):
    n0 = len(u)
    Pd.limb(x0, y0, z0, x1, y1, z1, r0, r1, v, f, u, segs=segs)
    for i in range(n0, len(u)):
        u[i] = (uv[0] + (uv[1] - uv[0]) * u[i][0] / 0.48, u[i][1])


def pillar(name, tilt_deg, length, seed):
    rng = random.Random(seed)
    v, f, u = [], [], []
    t = math.radians(tilt_deg)
    half = length / 2
    dx, dz = math.sin(t) * half, math.cos(t) * half
    # a square-ish stone shaft (8 sides, flattened corners), chipped at the ends
    tube(-dx, 0, -dz, dx, 0, dz, 2.0 + rng.uniform(-0.2, 0.2), 1.8, v, f, u, STONE, segs=8)
    for e in (-1, 1):  # broken caps of rubble at the ends
        for _ in range(3):
            cx, cz = e * dx * 1.02 + rng.uniform(-0.6, 0.6), e * dz * 1.02 + rng.uniform(-0.6, 0.6)
            F.blob(rng, cx, rng.uniform(-0.6, 0.6), cz, rng.uniform(0.6, 1.1), v, f, u, *STONE, rings=4, segs=6, squash=0.8)
    save(name, v, f, u, rough=0.9)


def spire_island(name):
    rng = random.Random(name)
    v, f, u = [], [], []
    for k in range(9):  # clustered basalt columns, tapering as they go down out of sight
        a = math.tau * k / 9 + rng.uniform(-0.2, 0.2)
        r = 0.0 if k == 0 else rng.uniform(2.0, 4.0)
        x, y = r * math.cos(a), r * math.sin(a)
        top = -0.2 - rng.uniform(0.0, 0.6)
        tube(x, y, top, x * 0.4, y * 0.4, -220.0, rng.uniform(2.0, 2.8), 1.0, v, f, u, BASALT, segs=6)
    q = len(v)  # the island's top: a rough disc of dry grass over a lip of rock
    segs, R = 18, 6.5
    for j in range(segs):
        a = math.tau * j / segs
        rr = R * (1 + 0.12 * math.sin(3 * a + 0.5))
        v.append((rr * math.cos(a), rr * math.sin(a), 0.0))
        u.append((GRASS[0] + (GRASS[1] - GRASS[0]) * (0.5 + 0.5 * math.cos(a)), 0.5 + 0.5 * math.sin(a)))
    v.append((0, 0, 0.05))
    u.append(((GRASS[0] + GRASS[1]) / 2, 0.5))
    for j in range(segs):
        f.append((q + j, q + (j + 1) % segs, q + segs))
    for j in range(segs):  # the lip, down to the columns
        a, b = math.tau * j / segs, math.tau * (j + 1) / segs
        ra, rb = R * (1 + 0.12 * math.sin(3 * a + 0.5)), R * (1 + 0.12 * math.sin(3 * b + 0.5))
        s = len(v)
        v += [(ra * math.cos(a), ra * math.sin(a), 0.0), (rb * math.cos(b), rb * math.sin(b), 0.0),
              (rb * 0.7 * math.cos(b), rb * 0.7 * math.sin(b), -2.2), (ra * 0.7 * math.cos(a), ra * 0.7 * math.sin(a), -2.2)]
        u += [(BASALT[0], 0.0), (BASALT[1], 0.0), (BASALT[1], 1.0), (BASALT[0], 1.0)]
        f.append((s + 3, s + 2, s + 1, s))
    save(name, v, f, u, rough=0.85)


def stacked_houses(name):
    rng = random.Random(name)
    v, f, u = [], [], []

    def block(x, y, z, depth):
        w, d_, h = rng.uniform(2.5, 5.0), rng.uniform(2.5, 5.0), rng.uniform(2.4, 4.0)
        F.box(x - w / 2, y - d_ / 2, z, x + w / 2, y + d_ / 2, z + h, v, f, u, *PLASTER)
        for _ in range(rng.randrange(1, 3)):  # black window holes, irregular
            wx = x + rng.uniform(-w / 3, w / 3)
            F.box(wx - 0.35, y - d_ / 2 - 0.02, z + h * 0.4, wx + 0.35, y - d_ / 2 + 0.02, z + h * 0.75, v, f, u, *BLACK)
        if depth > 0:  # more grow out of it, sunk into it, leaning off like branches
            for _ in range(rng.randrange(1, 3)):
                block(x + rng.uniform(-2.5, 2.5), y + rng.uniform(-2.5, 2.5), z + h * rng.uniform(0.55, 0.9), depth - 1)
    block(0, 0, 0, 3)
    block(rng.uniform(2, 4), rng.uniform(-2, 2), -0.5, 2)
    save(name, v, f, u, rough=0.9)


def black_pier(name):
    rng = random.Random(name)
    v, f, u = [], [], []
    L, half = 24.0, 1.5
    F.box(-half, 0.0, -0.12, half, L, 0.0, v, f, u, *BLACK)  # the deck, one black sheet of planks
    for k in range(0, int(L), 1):
        F.box(-half, k + 0.02, 0.0, half, k + 0.06, 0.01, v, f, u, *STONE)  # faint seams between the planks
    for s in (-1, 1):
        F.box(s * half - 0.06, 0.0, 0.9, s * half + 0.06, L, 1.0, v, f, u, *BLACK)  # rails
        for k in range(0, int(L) + 1, 4):
            tube(s * (half - 0.05), k, 1.0, s * (half - 0.05), k, 0.0, 0.05, 0.05, v, f, u, BLACK, segs=4)
            # the legs: not its own; they go down out of sight, not quite under it
            tube(s * (half - 0.2), k, -0.1, s * (half + rng.uniform(0.5, 3.0)), k + rng.uniform(-1.5, 1.5), -90.0, 0.18, 0.3, v, f, u, BLACK, segs=6)
    save(name, v, f, u, rough=0.4)


def whirlpool(name):
    v, f, u = [], [], []
    rings, segs, R = 10, 40, 14.0
    for i in range(rings + 1):
        r = R * i / rings
        for j in range(segs):
            a = math.tau * j / segs + (1 - i / rings) * 2.6  # the arms twisting in
            z = 0.02 - 0.9 * (1 - i / rings) ** 2  # it dips toward the eye
            v.append((r * math.cos(a), r * math.sin(a), z))
            u.append((OIL[0] + (OIL[1] - OIL[0]) * (j % 8) / 8.0, i / rings))
    for i in range(rings):
        for j in range(segs):
            a0 = i * segs + j
            b0 = i * segs + (j + 1) % segs
            f.append((a0, b0, b0 + segs, a0 + segs))
    save(name, v, f, u, rough=0.05, extra={"specularF0.factor": 0.6})


if __name__ == "__main__":
    import bpy  # noqa: F401
    F.OUT.mkdir(parents=True, exist_ok=True)
    pillar("PillarA", 10, 26.0, 421)
    pillar("PillarB", 22, 30.0, 422)
    pillar("PillarC", 35, 34.0, 423)
    spire_island("SpireIsland")
    stacked_houses("StackedHouses")
    black_pier("BlackPier")
    whirlpool("Whirlpool")
