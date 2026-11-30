"""Level 49, the wiki's "The Unfilled River of Phlegethon": an endless abandoned trench system of a war like the
First World War, no man's land beyond it. The trench floor is at 0; the ground above is 2.2 m up. The models (front
toward +Y, the trench side):

  Assets/Models/Trenches/Revetment/   4 m of trench wall: rotting planks held by posts, corroded iron sheet, a row of
                                      worn sandbags on top (its back, y 0, against the earth)
  Assets/Models/Trenches/Duckboards/  4 m of duckboards over the mud, 1 m wide, a slat or two broken
  Assets/Models/Trenches/BarbedWire/  6 m of rusted barbed wire on crooked iron pickets, for no man's land
  Assets/Models/Trenches/Mortar/      a squat mortar of an odd make (too many legs, its bore a shape no one uses)
  Assets/Models/Trenches/Dugout/      a dugout's timber frame: a 5 m room lined in planks, beams across its roof,
                                      a doorway on its +Y side

usage: python3 Tools/Levels/make_trenches.py      (bpy and Pillow)
Then make_trenches_prefabs.py ASSETDB. Placed by Level0Layout BuildTrenches (scene 42).
"""
import math
import random
import sys
from pathlib import Path

from PIL import Image, ImageDraw, ImageFilter

sys.path.insert(0, str(Path(__file__).resolve().parent))
import make_fields as F  # noqa: E402
import make_paradise as Pd  # noqa: E402

F.OUT = F.ROOT / "Assets" / "Models" / "Trenches"

SLOTS = 6
W = 64 * SLOTS


def slot(k):
    return (k / SLOTS + 0.004, (k + 1) / SLOTS - 0.004)


PLANK, IRON, SANDBAG, WIRE, MUD, DARK = (slot(k) for k in range(SLOTS))


def textures(folder, name, rng):
    im = Image.new("RGB", (W, 256))
    d = ImageDraw.Draw(im)
    x = lambda k: 64 * k  # noqa: E731
    d.rectangle((x(0), 0, x(1) - 1, 255), fill=(84, 66, 46))  # rotting planks, horizontal, dark gaps, mould
    for yy in range(0, 256, 14):
        d.line((x(0), yy, x(1) - 1, yy), fill=(40, 30, 20), width=2)
    for _ in range(90):
        px, py = x(0) + rng.randrange(64), rng.randrange(256)
        d.ellipse((px, py, px + 4, py + 3), fill=(66, 70, 44))
    d.rectangle((x(1), 0, x(2) - 1, 255), fill=(92, 60, 40))  # corroded iron, its ribs
    for k in range(0, 64, 8):
        d.line((x(1) + k, 0, x(1) + k, 255), fill=(70, 44, 30), width=3)
    for _ in range(120):
        px, py = x(1) + rng.randrange(64), rng.randrange(256)
        d.point((px, py), fill=(140, 82, 44))
    d.rectangle((x(2), 0, x(3) - 1, 255), fill=(130, 114, 82))  # worn sandbags: burlap weave, stains
    for k in range(0, 64, 2):
        d.line((x(2) + k, 0, x(2) + k, 255), fill=(118, 102, 72))
    for _ in range(30):
        px, py = x(2) + rng.randrange(64), rng.randrange(256)
        d.ellipse((px, py, px + 8, py + 6), fill=(96, 82, 60))
    d.rectangle((x(3), 0, x(4) - 1, 255), fill=(70, 46, 32))  # rusted wire and pickets
    d.rectangle((x(4), 0, x(5) - 1, 255), fill=(58, 46, 34))  # mud
    d.rectangle((x(5), 0, x(6) - 1, 255), fill=(18, 16, 14))
    im.filter(ImageFilter.GaussianBlur(0.5)).save(folder / f"{name}_basecolor.png")


def save(name, v, f, u, rough=0.9):
    folder = F.export(name, v, f, u)
    textures(folder, name, random.Random(name))
    F.save_material(folder, name, f"{name}_basecolor.png", rough=rough, double=True)


def tube(x0, y0, z0, x1, y1, z1, r0, r1, v, f, u, uv, segs=6):
    n0 = len(u)
    Pd.limb(x0, y0, z0, x1, y1, z1, r0, r1, v, f, u, segs=segs)
    for i in range(n0, len(u)):
        u[i] = (uv[0] + (uv[1] - uv[0]) * u[i][0] / 0.48, u[i][1])


def revetment(name):
    rng = random.Random(name)
    v, f, u = [], [], []
    for k in range(4):  # panels: planks or iron sheet, leaning a little back
        a, b = -2.0 + k, -1.0 + k
        uv = IRON if rng.random() < 0.3 else PLANK
        lean = rng.uniform(0.0, 0.12)
        q = len(v)
        v += [(a, 0.12, 0.0), (b, 0.12, 0.0), (b, 0.12 - lean, 2.2), (a, 0.12 - lean, 2.2)]
        u += [(uv[0], 0), (uv[1], 0), (uv[1], 1), (uv[0], 1)]
        f.append((q, q + 1, q + 2, q + 3))
    for px in (-2.0, 0.0, 2.0):  # posts
        tube(px, 0.2, -0.2, px + rng.uniform(-0.05, 0.05), 0.15, 2.35, 0.08, 0.07, v, f, u, PLANK, segs=5)
    for k in range(5):  # sandbags along the parapet
        bx = -2.0 + 0.85 * k + rng.uniform(-0.05, 0.05)
        F.blob(rng, bx + 0.4, 0.15, 2.32, 0.42, v, f, u, *SANDBAG, rings=4, segs=8, squash=0.42)
    save(name, v, f, u)


def duckboards(name):
    rng = random.Random(name)
    v, f, u = [], [], []
    for s in (-1, 1):
        F.box(s * 0.45 - 0.05, 0.0, 0.03, s * 0.45 + 0.05, 4.0, 0.12, v, f, u, *PLANK)  # runners
    k = 0.05
    while k < 4.0:
        if rng.random() > 0.07:
            F.box(-0.5, k, 0.12, 0.5, k + 0.12, 0.16, v, f, u, *PLANK)
        k += 0.2
    save(name, v, f, u)


def barbed_wire(name):
    rng = random.Random(name)
    v, f, u = [], [], []
    for px in (-3.0, -1.0, 1.0, 3.0):
        tube(px, 0, -0.2, px + rng.uniform(-0.2, 0.2), rng.uniform(-0.2, 0.2), 1.3, 0.03, 0.025, v, f, u, WIRE, segs=4)
    for k in range(48):  # the coil: loops along its length
        a0, a1 = k * 0.9, (k + 1) * 0.9
        x0, x1 = -3.0 + 6.0 * k / 48, -3.0 + 6.0 * (k + 1) / 48
        tube(x0, 0.5 * math.cos(a0), 0.6 + 0.5 * math.sin(a0), x1, 0.5 * math.cos(a1), 0.6 + 0.5 * math.sin(a1), 0.008, 0.008, v, f, u, WIRE, segs=3)
    for z in (0.4, 1.0):  # straight strands
        tube(-3.0, 0.0, z, 3.0, 0.0, z + rng.uniform(-0.1, 0.1), 0.006, 0.006, v, f, u, WIRE, segs=3)
    save(name, v, f, u)


def mortar(name):
    v, f, u = [], [], []
    F.box(-0.5, -0.5, 0.0, 0.5, 0.5, 0.12, v, f, u, *IRON)  # its baseplate
    tube(0, 0, 0.1, 0.0, 0.5, 1.4, 0.13, 0.11, v, f, u, IRON, segs=5)  # the barrel: five-sided bore
    for k in range(5):  # too many legs
        a = math.tau * k / 5
        tube(0.0, 0.35, 0.9, 0.8 * math.cos(a), 0.35 + 0.8 * math.sin(a), 0.0, 0.025, 0.025, v, f, u, IRON, segs=4)
    for k in range(4):
        F.box(0.9 + 0.3 * k, -0.4, 0.0, 1.15 + 0.3 * k, -0.15, 0.4, v, f, u, *PLANK)  # shells' crate, stacked
    save(name, v, f, u, rough=0.6)


def dugout(name):
    rng = random.Random(name)
    v, f, u = [], [], []
    hw, h = 2.5, 2.2
    for s in (-1, 1):  # plank walls (the -Y wall whole, +Y with its doorway)
        q = len(v)
        v += [(s * hw, -hw, 0.0), (s * hw, hw, 0.0), (s * hw, hw, h), (s * hw, -hw, h)]
        u += [(PLANK[0], 0), (PLANK[1], 0), (PLANK[1], 1), (PLANK[0], 1)]
        f.append((q, q + 1, q + 2, q + 3) if s < 0 else (q + 3, q + 2, q + 1, q))
    F.box(-hw, -hw - 0.05, 0.0, hw, -hw + 0.05, h, v, f, u, *PLANK)
    F.box(-hw, hw - 0.05, 0.0, -0.6, hw + 0.05, h, v, f, u, *PLANK)
    F.box(0.6, hw - 0.05, 0.0, hw, hw + 0.05, h, v, f, u, *PLANK)
    F.box(-0.6, hw - 0.05, 1.9, 0.6, hw + 0.05, h, v, f, u, *PLANK)
    for k in range(-2, 3):  # beams across the roof, the dark earth behind
        F.box(-hw, k * 1.1 - 0.12, h - 0.25, hw, k * 1.1 + 0.12, h, v, f, u, *PLANK)
    F.box(-hw, -hw, h, hw, hw, h + 0.05, v, f, u, *DARK)
    for px in (-hw + 0.1, hw - 0.1):
        for py in (-hw + 0.1, hw - 0.1):
            tube(px, py, 0.0, px, py, h, 0.09, 0.09, v, f, u, PLANK, segs=5)
    F.box(-hw, -hw, 0.0, hw, hw, 0.03, v, f, u, *MUD)
    save(name, v, f, u)


if __name__ == "__main__":
    import bpy  # noqa: F401
    F.OUT.mkdir(parents=True, exist_ok=True)
    revetment("Revetment")
    duckboards("Duckboards")
    barbed_wire("BarbedWire")
    mortar("Mortar")
    dugout("Dugout")
