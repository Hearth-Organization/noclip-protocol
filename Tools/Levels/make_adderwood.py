"""Level 47, the wiki's "The Adderwood": an old-growth forest of oaks and conifers over 30 m tall, moss and lichen
on everything, a damp fog, one winding trail, streams, mushrooms, dead trees with hollows. The models (0 at the ground
under the middle):

  Assets/Models/Adderwood/GiantPine/  a conifer 36 m tall, its trunk mossy at the foot, tiers of dark needles
  Assets/Models/Adderwood/GiantOak/   an old oak 30 m tall, a massive mossy trunk, buttress roots, a high crown
  Assets/Models/Adderwood/HollowTree/ a dead tree's broken trunk, 7 m, a dark hollow at its foot big enough to step in
  Assets/Models/Adderwood/Mushrooms/  a cluster of pale and brown mushrooms on a mossy hump
  Assets/Models/Adderwood/MossLog/    a fallen trunk, 12 m, furred in moss, bracket fungi on it
  Assets/Models/Adderwood/Megalith/   the glade's ring of standing stones, 16 m across, lichened, a fallen lintel

usage: python3 Tools/Levels/make_adderwood.py      (bpy and Pillow)
Then make_adderwood_prefabs.py ASSETDB. Placed by Level0Layout BuildAdderwood (scene 40).
"""
import math
import random
import sys
from pathlib import Path

from PIL import Image, ImageDraw, ImageFilter

sys.path.insert(0, str(Path(__file__).resolve().parent))
import make_fields as F  # noqa: E402
import make_paradise as Pd  # noqa: E402

F.OUT = F.ROOT / "Assets" / "Models" / "Adderwood"

SLOTS = 8
W = 64 * SLOTS


def slot(k):
    return (k / SLOTS + 0.004, (k + 1) / SLOTS - 0.004)


BARK, MOSS, NEEDLE, LEAF, DEAD, CAP, STONE, DARK = (slot(k) for k in range(SLOTS))


def textures(folder, name, rng):
    im = Image.new("RGB", (W, 256))
    d = ImageDraw.Draw(im)
    x = lambda k: 64 * k  # noqa: E731
    d.rectangle((x(0), 0, x(1) - 1, 255), fill=(78, 64, 50))  # deep-furrowed bark, moss in the furrows
    for k in range(0, 64, 4):
        d.line((x(0) + k, 0, x(0) + k + rng.randrange(-3, 4), 255), fill=(52, 42, 32), width=2)
    for _ in range(140):
        px, py = x(0) + rng.randrange(64), rng.randrange(256)
        d.ellipse((px, py, px + 3, py + 5), fill=(70, 96, 44))
    d.rectangle((x(1), 0, x(2) - 1, 255), fill=(66, 104, 40))  # moss: thick, cushiony, two greens
    for _ in range(600):
        px, py = x(1) + rng.randrange(64), rng.randrange(256)
        c = rng.randrange(-20, 24)
        d.point((px, py), fill=(66 + c, 104 + c, 40 + c // 2))
    d.rectangle((x(2), 0, x(3) - 1, 255), fill=(30, 52, 32))  # conifer needles, dark
    for _ in range(500):
        px, py = x(2) + rng.randrange(64), rng.randrange(256)
        d.line((px, py, px + rng.randrange(-3, 4), py + 2), fill=(44, 72, 40))
    d.rectangle((x(3), 0, x(4) - 1, 255), fill=(56, 86, 38))  # oak leaves
    for _ in range(500):
        px, py = x(3) + rng.randrange(64), rng.randrange(256)
        d.ellipse((px, py, px + 3, py + 2), fill=(70 + rng.randrange(20), 100 + rng.randrange(20), 44))
    d.rectangle((x(4), 0, x(5) - 1, 255), fill=(110, 104, 92))  # dead silver-grey wood
    for k in range(0, 64, 5):
        d.line((x(4) + k, 0, x(4) + k, 255), fill=(90, 84, 74))
    d.rectangle((x(5), 0, x(6) - 1, 127), fill=(226, 214, 190))  # mushroom caps: pale above, brown below
    d.rectangle((x(5), 128, x(6) - 1, 255), fill=(132, 92, 56))
    d.rectangle((x(6), 0, x(7) - 1, 255), fill=(124, 122, 114))  # stone, lichen spots
    for _ in range(160):
        px, py = x(6) + rng.randrange(64), rng.randrange(256)
        d.ellipse((px, py, px + 4, py + 3), fill=rng.choice([(150, 160, 100), (180, 170, 110), (100, 120, 80)]))
    d.rectangle((x(7), 0, x(8) - 1, 255), fill=(10, 9, 8))  # the hollow's dark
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


def cone(cx, cy, z0, z1, r, v, f, u, uv, segs=12, droop=0.0):
    """A tier of needles: a ring at z0, radius r, up to a point at z1 (its rim drooping)."""
    s = len(v)
    for j in range(segs):
        a = math.tau * j / segs
        v.append((cx + r * math.cos(a), cy + r * math.sin(a), z0 - droop * (j % 2)))
        u.append((uv[0] + (uv[1] - uv[0]) * j / segs, 0.0))
    v.append((cx, cy, z1))
    u.append(((uv[0] + uv[1]) / 2, 1.0))
    for j in range(segs):
        f.append((s + j, s + (j + 1) % segs, s + segs))


def giant_pine(name):
    rng = random.Random(name)
    v, f, u = [], [], []
    tube(0, 0, -0.5, 0, 0, 34.0, 1.1, 0.15, v, f, u, BARK, segs=12)
    tube(0, 0, -0.3, 0, 0, 2.5, 1.35, 1.15, v, f, u, MOSS, segs=12)  # the moss up its foot
    for k in range(9):  # tiers of needles from 12 m to the top
        z0 = 12.0 + k * 2.6
        r = 6.0 * (1 - k / 10) + rng.uniform(-0.4, 0.4)
        cone(rng.uniform(-0.3, 0.3), rng.uniform(-0.3, 0.3), z0, z0 + 4.2, r, v, f, u, NEEDLE, segs=14, droop=0.6)
    for _ in range(6):  # dead lower branches
        a = rng.uniform(0, math.tau)
        z = rng.uniform(4, 11)
        tube(0, 0, z, math.cos(a) * 2.5, math.sin(a) * 2.5, z - 0.8, 0.08, 0.02, v, f, u, DEAD, segs=4)
    save(name, v, f, u)


def giant_oak(name):
    rng = random.Random(name)
    v, f, u = [], [], []
    tube(0, 0, -0.5, 0.3, 0, 16.0, 1.6, 0.9, v, f, u, BARK, segs=14)
    tube(0, 0, -0.3, 0.05, 0, 4.0, 1.9, 1.6, v, f, u, MOSS, segs=14)
    for k in range(6):  # buttress roots, mossed
        a = math.tau * k / 6 + rng.uniform(-0.2, 0.2)
        tube(0, 0, 1.4, math.cos(a) * 3.2, math.sin(a) * 3.2, -0.1, 0.6, 0.15, v, f, u, MOSS, segs=6)
    tops = []
    for k in range(6):  # great limbs, then the crown
        a = math.tau * k / 6 + rng.uniform(-0.3, 0.3)
        z0 = rng.uniform(12, 16)
        x1, y1, z1 = math.cos(a) * rng.uniform(6, 9), math.sin(a) * rng.uniform(6, 9), z0 + rng.uniform(6, 10)
        tube(0.3, 0, z0, x1, y1, z1, 0.6, 0.25, v, f, u, BARK, segs=8)
        tops.append((x1, y1, z1))
    for (x, y, z) in tops + [(0.3, 0, 26.0)]:
        for _ in range(2):
            F.blob(rng, x + rng.uniform(-1.5, 1.5), y + rng.uniform(-1.5, 1.5), z + rng.uniform(0, 2.5), rng.uniform(3.5, 5.0), v, f, u, *LEAF, rings=6, segs=9, squash=0.7)
    save(name, v, f, u)


def hollow_tree(name):
    rng = random.Random(name)
    v, f, u = [], [], []
    segs = 14
    for j in range(segs):  # a hollow shell: the trunk's wall with an opening on its -Y side
        a0, a1 = math.tau * j / segs, math.tau * (j + 1) / segs
        mid = (a0 + a1) / 2
        opening = abs(((mid + math.pi / 2 + math.pi) % math.tau) - math.pi) < 0.55
        top = rng.uniform(4.5, 7.5)
        z0 = 2.2 if opening else -0.3
        for (r, uv) in ((1.4, DEAD), (1.1, DARK)):
            q = len(v)
            v += [(r * math.cos(a0), r * math.sin(a0), z0), (r * math.cos(a1), r * math.sin(a1), z0),
                  (r * math.cos(a1), r * math.sin(a1), top), (r * math.cos(a0), r * math.sin(a0), top)]
            u += [(uv[0], 0), (uv[1], 0), (uv[1], 1), (uv[0], 1)]
            f.append((q, q + 1, q + 2, q + 3) if r > 1.2 else (q + 3, q + 2, q + 1, q))
    F.box(-1.1, -1.1, -0.05, 1.1, 1.1, 0.02, v, f, u, *DARK)
    for _ in range(4):
        a = rng.uniform(0, math.tau)
        tube(math.cos(a) * 1.2, math.sin(a) * 1.2, 0.4, math.cos(a) * 3.0, math.sin(a) * 3.0, -0.1, 0.3, 0.1, v, f, u, MOSS, segs=5)
    save(name, v, f, u)


def mushrooms(name):
    rng = random.Random(name)
    v, f, u = [], [], []
    F.blob(rng, 0, 0, 0.0, 0.9, v, f, u, *MOSS, rings=5, segs=10, squash=0.35)
    for _ in range(11):
        x, y = rng.uniform(-0.7, 0.7), rng.uniform(-0.7, 0.7)
        h = rng.uniform(0.08, 0.3)
        tube(x, y, 0.1, x, y, 0.1 + h, 0.025, 0.02, v, f, u, CAP, segs=5)
        F.blob(rng, x, y, 0.12 + h, rng.uniform(0.05, 0.13), v, f, u, *CAP, rings=4, segs=7, squash=0.45)
    save(name, v, f, u, rough=0.6)


def moss_log(name):
    rng = random.Random(name)
    v, f, u = [], [], []
    tube(-6.0, 0, 0.45, 6.0, 0.3, 0.55, 0.55, 0.45, v, f, u, MOSS, segs=10)
    tube(-6.2, 0, 0.45, -5.7, 0, 0.45, 0.58, 0.58, v, f, u, DEAD, segs=10)  # the broken end
    for _ in range(5):  # bracket fungi
        x = rng.uniform(-5, 5)
        F.box(x - 0.25, -0.58, 0.5, x + 0.25, -0.4, 0.56, v, f, u, *CAP)
    for _ in range(3):
        x = rng.uniform(-5, 5)
        tube(x, 0, 0.9, x + rng.uniform(-0.6, 0.6), rng.uniform(-0.6, 0.6), 1.9, 0.06, 0.02, v, f, u, DEAD, segs=4)
    save(name, v, f, u)


def megalith(name):
    rng = random.Random(name)
    v, f, u = [], [], []
    n, R = 11, 8.0
    for k in range(n):
        a = math.tau * k / n
        if rng.random() < 0.12:
            continue
        x, y, h = R * math.cos(a), R * math.sin(a), rng.uniform(3.0, 4.6)
        w = rng.uniform(0.9, 1.4)
        c, s = math.cos(a), math.sin(a)
        q = len(v)
        for (lx, ly, z) in ((-w, -0.45, -0.3), (w, -0.45, -0.3), (w, 0.45, -0.3), (-w, 0.45, -0.3),
                            (-w * 0.8, -0.35, h), (w * 0.8, -0.35, h * 0.95), (w * 0.8, 0.35, h * 0.95), (-w * 0.8, 0.35, h)):
            # stone's local x along the ring, y outward
            v.append((x + lx * -s + ly * c, y + lx * c + ly * s, z))
            u.append((STONE[0] + (STONE[1] - STONE[0]) * (lx / w * 0.5 + 0.5), z / h))
        for quad in ((0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7), (4, 5, 6, 7)):
            f.append(tuple(q + i for i in quad))
    F.box(-2.5, R - 0.6, 0.0, 2.5, R + 0.6, 0.7, v, f, u, *STONE)  # a fallen lintel
    F.box(-1.4, -1.0, 0.0, 1.4, 1.0, 0.8, v, f, u, *STONE)  # the altar stone at the middle
    save(name, v, f, u)


if __name__ == "__main__":
    import bpy  # noqa: F401
    F.OUT.mkdir(parents=True, exist_ok=True)
    giant_pine("GiantPine")
    giant_oak("GiantOak")
    hollow_tree("HollowTree")
    mushrooms("Mushrooms")
    moss_log("MossLog")
    megalith("Megalith")
