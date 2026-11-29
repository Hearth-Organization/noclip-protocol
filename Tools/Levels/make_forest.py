"""Level 39, the wiki's "Enchanted Forest": its oaks, the undergrowth and the small ponds by the paths. The models (0 at
the ground under the middle):

  Assets/Models/Forest/OakA/  OakB/  OakC/   broad old oaks: a thick trunk, heavy crooked limbs, a wide dark crown
  Assets/Models/Forest/Undergrowth/          a clump of bushes and ferns over leaf litter, 4 m across
  Assets/Models/Forest/Pond/  PondWater/      a small still pond, 7 m across: its muddy bank and reeds; its water
  Assets/Models/Forest/PathPiece/            3 m of the narrow dirt path, laid along the curves

usage: python3 Tools/Levels/make_forest.py      (bpy and Pillow)
Then make_forest_prefabs.py ASSETDB once the PC has processed them. Placed by Level0Layout BuildEnchantedForest (scene 32).
"""
import json
import math
import random
import sys
from pathlib import Path

from PIL import Image, ImageDraw, ImageFilter

sys.path.insert(0, str(Path(__file__).resolve().parent))
import make_fields as F  # noqa: E402
import make_jungle as J  # noqa: E402  (leaf_texture, frond)
import make_paradise as Pd  # noqa: E402  (limb)

F.OUT = F.ROOT / "Assets" / "Models" / "Forest"


def oak(name, seed):
    rng = random.Random(seed)
    v, f, u = [], [], []
    h = rng.uniform(7.0, 9.5)
    lean = rng.uniform(-0.6, 0.6)
    # the trunk, flaring at the foot, in two crooked pieces
    Pd.limb(0, 0, -0.2, lean * 0.4, 0, h * 0.35, 0.62, 0.45, v, f, u, segs=11)
    Pd.limb(lean * 0.4, 0, h * 0.35, lean, 0.2, h * 0.55, 0.45, 0.34, v, f, u, segs=10)
    for k in range(4):  # roots spreading over the ground
        a = math.tau * k / 4 + rng.uniform(-0.4, 0.4)
        Pd.limb(0, 0, 0.35, math.cos(a) * 1.3, math.sin(a) * 1.3, -0.05, 0.24, 0.06, v, f, u, segs=5)
    tops = []
    for k in range(rng.randrange(4, 6)):  # heavy limbs, nearly level, crooked
        a = math.tau * k / 5 + rng.uniform(-0.5, 0.5)
        z0 = h * rng.uniform(0.45, 0.6)
        out = rng.uniform(2.6, 4.2)
        mx, my, mz = lean + math.cos(a) * out * 0.5, math.sin(a) * out * 0.5, z0 + rng.uniform(0.6, 1.4)
        x1, y1, z1 = lean + math.cos(a + rng.uniform(-0.3, 0.3)) * out, math.sin(a) * out, mz + rng.uniform(0.6, 1.8)
        Pd.limb(lean, 0.2, z0, mx, my, mz, 0.26, 0.17, v, f, u, segs=7)
        Pd.limb(mx, my, mz, x1, y1, z1, 0.17, 0.08, v, f, u, segs=6)
        tops.append((x1, y1, z1))
    # the crown: lumps of leaves over the limbs' ends and one over the middle
    for (x, y, z) in tops + [(lean, 0.2, h * 0.85)]:
        for _ in range(2):
            F.blob(rng, x + rng.uniform(-0.6, 0.6), y + rng.uniform(-0.6, 0.6), z + rng.uniform(0.2, 1.2), rng.uniform(1.6, 2.4),
                   v, f, u, 0.52, 0.98, squash=0.7)
    folder = F.export(name, v, f, u)
    J.leaf_texture(folder / f"{name}_basecolor.png", (70, 58, 46), (46, 64, 34), rng)
    F.save_material(folder, name, f"{name}_basecolor.png", rough=0.8)


def undergrowth(name):
    rng = random.Random(name)
    v, f, u = [], [], []
    for _ in range(5):  # bushes
        F.blob(rng, rng.uniform(-1.4, 1.4), rng.uniform(-1.4, 1.4), 0.35, rng.uniform(0.5, 0.9), v, f, u, 0.52, 0.98, squash=0.65)
    for _ in range(7):  # ferns
        x, y = rng.uniform(-1.8, 1.8), rng.uniform(-1.8, 1.8)
        size = rng.uniform(0.5, 1.0)
        for k in range(6):
            J.frond(rng, x, y, math.tau * k / 6 + rng.uniform(-0.3, 0.3), size, size * 0.5, v, f, u)
    folder = F.export(name, v, f, u)
    J.leaf_texture(folder / f"{name}_basecolor.png", (66, 52, 36), (44, 70, 32), rng)
    F.save_material(folder, name, f"{name}_basecolor.png", rough=0.7, double=True)


def pond(name):
    """A small pond's muddy bank and reeds: a low ring of mud rising to 0.28 m round a 7 m hollow (the flat ground
    collider stays at 0, so the water sits up in the bank). Its water is its own model, PondWater, at 0.16 m."""
    rng = random.Random(name)
    v, f, u = [], [], []
    segs, R = 32, 3.5
    profile = [(1.35, 0.0), (1.12, 0.16), (1.02, 0.28), (0.96, 0.22), (0.9, 0.08)]  # (radius share, height)

    def k(a):
        return 1 + 0.08 * math.sin(3 * a + 1.3) + 0.05 * math.sin(7 * a)
    start = len(v)
    for i, (share, z) in enumerate(profile):
        for j in range(segs):
            a = math.tau * j / segs
            v.append((R * share * k(a) * math.cos(a), R * share * k(a) * math.sin(a), z + rng.uniform(-0.02, 0.02) * (0 < i < 4)))
            u.append((0.02 + 0.2 * j / segs, i / (len(profile) - 1)))
    for i in range(len(profile) - 1):
        for j in range(segs):
            a0 = start + i * segs + j
            b0 = start + i * segs + (j + 1) % segs
            f.append((b0, a0, a0 + segs, b0 + segs))
    for _ in range(70):  # reeds, in clumps round the bank
        a = rng.uniform(0, math.tau)
        r = R * k(a) * rng.uniform(0.92, 1.1)
        x, y = r * math.cos(a), r * math.sin(a)
        n0 = len(u)
        Pd.limb(x, y, 0.05, x + rng.uniform(-0.15, 0.15), y + rng.uniform(-0.15, 0.15), rng.uniform(0.8, 1.6), 0.018, 0.006, v, f, u, segs=3)
        for vv in range(n0, len(u)):
            u[vv] = (0.27 + 0.2 * u[vv][0] / 0.48, u[vv][1])
    folder = F.export(name, v, f, u)
    im = Image.new("RGB", (512, 256))
    d = ImageDraw.Draw(im)
    d.rectangle((0, 0, 127, 255), fill=(58, 46, 34))     # wet mud, darker toward the water (v = 1)
    for _ in range(500):
        x, y = rng.randrange(128), rng.randrange(256)
        c = 46 + rng.randrange(22) - y // 16
        d.ellipse((x, y, x + 6, y + 4), fill=(c, int(c * 0.82), int(c * 0.6)))
    for _ in range(140):  # moss and fallen leaves on the bank
        x, y = rng.randrange(128), rng.randrange(120)
        d.ellipse((x, y, x + 5, y + 3), fill=rng.choice([(62, 74, 36), (110, 72, 34), (88, 54, 28)]))
    d.rectangle((128, 0, 255, 255), fill=(84, 92, 50))   # reeds
    for _ in range(200):
        x = 128 + rng.randrange(128)
        d.line((x, 0, x, 255), fill=(70 + rng.randrange(30), 80 + rng.randrange(24), 44), width=2)
    im.filter(ImageFilter.GaussianBlur(0.7)).save(folder / f"{name}_basecolor.png")
    F.save_material(folder, name, f"{name}_basecolor.png", rough=0.55, double=True)


def pond_water(name):
    """The pond's still surface (0.16 m up, inside the bank), drawn with Assets/Materials/Outdoor/pond_water."""
    v, f, u = [], [], []
    segs, R = 32, 3.5 * 0.97
    for j in range(segs):
        a = math.tau * j / segs
        k = 1 + 0.08 * math.sin(3 * a + 1.3) + 0.05 * math.sin(7 * a)
        v.append((R * k * math.cos(a), R * k * math.sin(a), 0.16))
        u.append((0.5 + 0.5 * k * math.cos(a), 0.5 + 0.5 * k * math.sin(a)))
    v.append((0.0, 0.0, 0.16))
    u.append((0.5, 0.5))
    for j in range(segs):
        f.append((j, (j + 1) % segs, segs))
    F.export(name, v, f, u)


def path_piece(name, seed):
    """3 m of the wiki's narrow dirt path, about 2 m wide with ragged edges, a hair above the forest floor. Laid end to
    end along the curves by BuildEnchantedForest (each turned its own way, overlapping a little)."""
    rng = random.Random(seed)
    v, f, u = [], [], []
    rows, cols = 7, 5
    for i in range(rows):
        y = -1.6 + 3.2 * i / (rows - 1)
        for j in range(cols):
            t = j / (cols - 1)
            half = 1.0 + rng.uniform(-0.18, 0.18)
            x = (t * 2 - 1) * half * (1.0 if j in (0, cols - 1) else 1.0)
            z = 0.012 + (0.006 if 0 < j < cols - 1 else 0.0)
            v.append((x, y, z))
            u.append((t, y / 3.2 + 0.5))
    for i in range(rows - 1):
        for j in range(cols - 1):
            a = i * cols + j
            f.append((a, a + 1, a + cols + 1, a + cols))
    folder = F.export(name, v, f, u)
    im = Image.new("RGB", (256, 256), (118, 94, 66))
    d = ImageDraw.Draw(im)
    for _ in range(1800):  # packed earth, gravel
        x, y = rng.randrange(256), rng.randrange(256)
        c = 92 + rng.randrange(56)
        d.ellipse((x, y, x + rng.randrange(2, 5), y + rng.randrange(2, 4)), fill=(c, int(c * 0.8), int(c * 0.6)))
    for _ in range(160):  # pale stones
        x, y = rng.randrange(256), rng.randrange(256)
        c = 120 + rng.randrange(40)
        d.ellipse((x, y, x + 3, y + 3), fill=(c, c - 6, c - 16))
    for _ in range(260):  # leaves and moss drifting in from the edges
        x = rng.choice([rng.randrange(0, 50), rng.randrange(206, 256), rng.randrange(256)])
        y = rng.randrange(256)
        d.ellipse((x, y, x + 6, y + 4), fill=rng.choice([(118, 74, 34), (96, 58, 28), (140, 96, 40), (60, 72, 34), (52, 62, 30)]))
    im.filter(ImageFilter.GaussianBlur(0.6)).save(folder / f"{name}_basecolor.png")
    F.save_material(folder, name, f"{name}_basecolor.png", rough=0.95)


if __name__ == "__main__":
    import bpy  # noqa: F401
    F.OUT.mkdir(parents=True, exist_ok=True)
    oak("OakA", 391)
    oak("OakB", 392)
    oak("OakC", 393)
    undergrowth("Undergrowth")
    pond("Pond")
    pond_water("PondWater")
    path_piece("PathPiece", 397)
