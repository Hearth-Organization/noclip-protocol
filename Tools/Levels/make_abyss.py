"""Level 45, the wiki's "Abyss Inc.": skyscrapers floating in an ink-black void, round a central tower; fire escapes
from one to the next; birds drifting in the void, glowing yellow like stars. The models (0 at the walkable floor's
level, the tower's middle; the walkable storey is z 0 to 3.8, its glass walls open in the middle of each side):

  Assets/Models/Abyss/Tower/      an office tower 40 m square, glass and dark floor bands, from 140 m below the
                                  walkable floor to 110 m above it, its roof plant; the walkable storey's ceiling slab
  Assets/Models/Abyss/HQTower/    the central tower (ours, not a copy of any real one): 60 m square, stepped back in
                                  stages as it rises, pale stone piers between the windows, a spire, 300 m tall
  Assets/Models/Abyss/FireEscape/ 4 m of steel fire-escape walkway, 2 m wide: grating, railings, angle brackets
  Assets/Models/Abyss/VoidBird/   a bird gliding in the void, dark, its wings dotted with yellow glowing points

usage: python3 Tools/Levels/make_abyss.py      (bpy and Pillow)
Then make_abyss_prefabs.py ASSETDB. Placed by Level0Layout BuildAbyssInc (scene 38).
"""
import math
import random
import sys
from pathlib import Path

from PIL import Image, ImageDraw, ImageFilter

sys.path.insert(0, str(Path(__file__).resolve().parent))
import make_fields as F  # noqa: E402
import make_paradise as Pd  # noqa: E402

F.OUT = F.ROOT / "Assets" / "Models" / "Abyss"

SLOTS = 8
W = 64 * SLOTS


def slot(k):
    return (k / SLOTS + 0.004, (k + 1) / SLOTS - 0.004)


GLASS, BAND, STONE, STEEL, GRATE, BIRD, GLOW, LIT = (slot(k) for k in range(SLOTS))
GLOWING = (6, 7)


def textures(folder, name, rng):
    im = Image.new("RGB", (W, 256))
    d = ImageDraw.Draw(im)
    x = lambda k: 64 * k  # noqa: E731
    d.rectangle((x(0), 0, x(1) - 1, 255), fill=(30, 36, 44))  # dark curtain-wall glass, mullions
    for k in range(0, 64, 8):
        d.line((x(0) + k, 0, x(0) + k, 255), fill=(70, 74, 80))
    d.rectangle((x(1), 0, x(2) - 1, 255), fill=(48, 48, 52))  # the floor bands
    d.rectangle((x(2), 0, x(3) - 1, 255), fill=(176, 168, 152))  # pale stone
    for _ in range(80):
        px, py = x(2) + rng.randrange(64), rng.randrange(256)
        c = 150 + rng.randrange(30)
        d.point((px, py), fill=(c, c - 6, c - 20))
    d.rectangle((x(3), 0, x(4) - 1, 255), fill=(64, 66, 70))  # painted steel, chipped
    for _ in range(40):
        px, py = x(3) + rng.randrange(64), rng.randrange(256)
        d.ellipse((px, py, px + 3, py + 2), fill=(110, 70, 44))
    d.rectangle((x(4), 0, x(5) - 1, 255), fill=(30, 30, 32))  # grating: a fine grid
    for k in range(0, 64, 4):
        d.line((x(4) + k, 0, x(4) + k, 255), fill=(80, 82, 86))
    for k in range(0, 256, 4):
        d.line((x(4), k, x(5) - 1, k), fill=(80, 82, 86))
    d.rectangle((x(5), 0, x(6) - 1, 255), fill=(22, 20, 18))  # the bird's dark feathers
    d.rectangle((x(6), 0, x(7) - 1, 255), fill=(255, 214, 90))  # its yellow glow
    d.rectangle((x(7), 0, x(8) - 1, 255), fill=(30, 36, 44))  # a lit window (a few, here and there)
    for _ in range(26):
        px, py = x(7) + rng.randrange(0, 60, 8), rng.randrange(0, 250, 10)
        d.rectangle((px + 1, py + 1, px + 6, py + 8), fill=(230, 214, 160))
    im.filter(ImageFilter.GaussianBlur(0.4)).save(folder / f"{name}_basecolor.png")
    glow = Image.new("RGB", (W, 256), (0, 0, 0))
    for k in GLOWING:
        glow.paste(im.crop((x(k), 0, x(k + 1), 256)), (x(k), 0))
    glow.save(folder / f"{name}_emissive.png")


def save(name, v, f, u, glow=0.0, rough=0.3):
    folder = F.export(name, v, f, u)
    textures(folder, name, random.Random(name))
    e = {}
    if glow > 0:
        e = {"emissive.enable": True, "emissive.textureMap": f"{name}_emissive.png", "emissive.color": [1.0, 1.0, 1.0, 1.0], "emissive.intensity": glow}
    F.save_material(folder, name, f"{name}_basecolor.png", rough=rough, double=True, extra=e)


def tube(x0, y0, z0, x1, y1, z1, r0, r1, v, f, u, uv, segs=6):
    n0 = len(u)
    Pd.limb(x0, y0, z0, x1, y1, z1, r0, r1, v, f, u, segs=segs)
    for i in range(n0, len(u)):
        u[i] = (uv[0] + (uv[1] - uv[0]) * u[i][0] / 0.48, u[i][1])


def walls_with_doors(hw, z0, z1, door, v, f, u, uv, t=0.1):
    """The four glass walls of a storey, each open for `door` metres at its middle (the fire escapes' doors)."""
    for s in (-1, 1):
        for (a, b) in ((-hw, -door / 2), (door / 2, hw)):
            F.box(a, s * hw - t, z0, b, s * hw + t, z1, v, f, u, *uv)
            F.box(s * hw - t, a, z0, s * hw + t, b, z1, v, f, u, *uv)


def tower(name, hw, below, above, seed):
    rng = random.Random(seed)
    v, f, u = [], [], []
    walls_with_doors(hw, 0.0, 3.8, 2.4, v, f, u, GLASS)
    F.box(-hw, -hw, 3.8, hw, hw, 4.3, v, f, u, *BAND)  # the walkable storey's ceiling slab
    F.box(-hw, -hw, -0.6, hw, hw, -0.1, v, f, u, *BAND)  # and the slab under its floor
    for (z0, z1) in ((-below, -0.6), (4.3, above)):  # the rest of the tower: glass with floor bands, some windows lit
        F.box(-hw, -hw, z0, hw, hw, z1, v, f, u, *(LIT if rng.random() < 0.5 else GLASS))
        z = z0
        while z < z1:
            F.box(-hw - 0.15, -hw - 0.15, z, hw + 0.15, hw + 0.15, z + 0.5, v, f, u, *BAND)
            z += 3.8
    F.box(-hw * 0.4, -hw * 0.4, above, hw * 0.4, hw * 0.4, above + 5.0, v, f, u, *STEEL)  # roof plant
    tube(hw * 0.2, hw * 0.2, above + 5.0, hw * 0.2, hw * 0.2, above + 16.0, 0.3, 0.1, v, f, u, STEEL)
    save(name, v, f, u, glow=0.9)


def hq_tower(name):
    v, f, u = [], [], []
    hw = 30.0
    walls_with_doors(hw, 0.0, 3.8, 3.0, v, f, u, GLASS)
    F.box(-hw, -hw, 3.8, hw, hw, 4.6, v, f, u, *STONE)
    F.box(-hw, -hw, -0.8, hw, hw, -0.1, v, f, u, *STONE)
    F.box(-hw, -hw, -160.0, hw, hw, -0.8, v, f, u, *LIT)  # below: lit offices (the labs)
    stages = [(30.0, 4.6, 60.0), (24.0, 60.0, 130.0), (18.0, 130.0, 200.0), (12.0, 200.0, 250.0), (7.0, 250.0, 270.0)]
    for (s, z0, z1) in stages:  # stepped back as it rises
        F.box(-s, -s, z0, s, s, z1, v, f, u, *LIT)
        for k in range(-int(s), int(s) + 1, 6):  # pale stone piers up its faces
            for side in (-1, 1):
                F.box(k - 0.5, side * s - 0.3, z0, k + 0.5, side * s + 0.3, z1, v, f, u, *STONE)
                F.box(side * s - 0.3, k - 0.5, z0, side * s + 0.3, k + 0.5, z1, v, f, u, *STONE)
        F.box(-s - 0.5, -s - 0.5, z1 - 1.0, s + 0.5, s + 0.5, z1, v, f, u, *STONE)  # the parapet at each setback
    tube(0, 0, 270.0, 0, 0, 330.0, 2.5, 0.2, v, f, u, STEEL, segs=8)  # the spire
    save(name, v, f, u, glow=1.0)


def fire_escape(name):
    v, f, u = [], [], []
    L, hw = 4.0, 1.0
    F.box(-hw, 0.0, -0.06, hw, L, 0.0, v, f, u, *GRATE)
    for s in (-1, 1):
        F.box(s * hw - 0.04, 0.0, -0.25, s * hw + 0.04, L, -0.06, v, f, u, *STEEL)  # stringers
        F.box(s * hw - 0.03, 0.0, 1.0, s * hw + 0.03, L, 1.06, v, f, u, *STEEL)  # handrail
        F.box(s * hw - 0.03, 0.0, 0.5, s * hw + 0.03, L, 0.54, v, f, u, *STEEL)  # mid rail
        for k in (0.0, 2.0, 4.0):
            F.box(s * hw - 0.03, k - 0.03, 0.0, s * hw + 0.03, k + 0.03, 1.0, v, f, u, *STEEL)  # posts
        tube(s * hw, 2.0, -0.25, s * hw * 0.3, 2.0, -1.4, 0.03, 0.03, v, f, u, STEEL, segs=4)  # an angle brace, to nothing
    save(name, v, f, u, rough=0.5)


def void_bird(name):
    rng = random.Random(name)
    v, f, u = [], [], []
    F.blob(rng, 0, 0, 0, 0.35, v, f, u, *BIRD, rings=5, segs=8, squash=0.45)
    for s in (-1, 1):  # long gliding wings, swept back
        q = len(v)
        v += [(s * 0.2, 0.2, 0.0), (s * 1.6, -0.3, 0.15), (s * 2.4, -0.9, 0.25), (s * 1.4, -0.6, 0.12), (s * 0.2, -0.3, 0.0)]
        u += [(BIRD[0], 0.0), (BIRD[1], 0.2), (BIRD[1], 0.5), (BIRD[0], 0.8), (BIRD[0], 1.0)]
        f.append((q, q + 1, q + 2, q + 3, q + 4))
        f.append((q + 4, q + 3, q + 2, q + 1, q))
        for k in range(7):  # the glowing points along the wing, like stars
            t = (k + 1) / 8
            F.blob(rng, s * (0.2 + 2.1 * t), -0.1 - 0.7 * t, 0.12 + 0.12 * t, 0.06, v, f, u, *GLOW, rings=3, segs=5, squash=1.0)
    q = len(v)  # the tail
    v += [(-0.2, -0.4, 0.0), (0.2, -0.4, 0.0), (0.4, -1.1, 0.05), (-0.4, -1.1, 0.05)]
    u += [(BIRD[0], 0), (BIRD[1], 0), (BIRD[1], 1), (BIRD[0], 1)]
    f.append((q, q + 1, q + 2, q + 3))
    save(name, v, f, u, glow=8.0)


if __name__ == "__main__":
    import bpy  # noqa: F401
    F.OUT.mkdir(parents=True, exist_ok=True)
    tower("Tower", 20.0, 140.0, 110.0, 451)
    hq_tower("HQTower")
    fire_escape("FireEscape")
    void_bird("VoidBird")
