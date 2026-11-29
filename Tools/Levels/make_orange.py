"""Level 38, the wiki's "The Polluted Orange": its palms (most blown over by the wind) and the rusting boats on the
shore. The models (0 at the ground under the trunk's foot):

  Assets/Models/Orange/Palm/         a date palm, its trunk leaning and curving, a crown of drooping fronds
  Assets/Models/Orange/FallenPalm/   the same palm torn up and lying on its side, roots and earth in the air
  Assets/Models/Orange/Sailboat/     a small rusting sailboat with its mast and a torn sail, no paddles, beached

usage: python3 Tools/Levels/make_orange.py      (bpy and Pillow)
Then make_orange_prefabs.py ASSETDB once the PC has processed them. Placed by Level0Layout BuildOrangeTown (scene 30).
"""
import math
import random
import sys
from pathlib import Path

from PIL import Image, ImageDraw, ImageFilter

sys.path.insert(0, str(Path(__file__).resolve().parent))
import make_fields as F  # noqa: E402
import make_paradise as Pd  # noqa: E402  (limb)

F.OUT = F.ROOT / "Assets" / "Models" / "Orange"
BARK, FROND, RUST, CLOTH = (0.01, 0.24), (0.26, 0.49), (0.51, 0.74), (0.76, 0.99)


def texture(path, rng):
    im = Image.new("RGB", (512, 256))
    d = ImageDraw.Draw(im)
    d.rectangle((0, 0, 127, 255), fill=(118, 96, 72))           # bark: ringed, fibrous
    for y in range(0, 256, 9):
        d.line((0, y, 127, y + rng.randrange(-2, 3)), fill=(84, 66, 48), width=3)
    d.rectangle((128, 0, 255, 255), fill=(98, 112, 58))         # fronds: dusty green
    for x in range(128, 256, 4):
        d.line((x, 0, x + rng.randrange(-3, 4), 255), fill=(74, 88, 42) if rng.random() < 0.5 else (124, 128, 74), width=2)
    d.rectangle((256, 0, 383, 255), fill=(122, 70, 40))         # rusting hull
    for _ in range(500):
        x, y = 256 + rng.randrange(128), rng.randrange(256)
        c = rng.choice([(150, 84, 44), (86, 50, 32), (170, 150, 120)])
        d.ellipse((x, y, x + rng.randrange(2, 9), y + rng.randrange(2, 6)), fill=c)
    d.rectangle((384, 0, 511, 255), fill=(196, 184, 160))       # sail cloth, stained
    for _ in range(80):
        x, y = 384 + rng.randrange(128), rng.randrange(256)
        d.ellipse((x, y, x + rng.randrange(6, 30), y + rng.randrange(4, 18)), fill=(168, 150, 120))
    im.filter(ImageFilter.GaussianBlur(0.6)).save(path)


def palm(v, f, u, rng, lying=False):
    """The trunk as a curved run of tapered pieces, then fronds from its top."""
    height = rng.uniform(7.0, 10.0)
    lean = rng.uniform(0.15, 0.35)
    pts = []
    for i in range(9):
        t = i / 8
        if lying:  # along the ground, rising a little to the crown
            pts.append((t * height, 0.0, 0.45 + 0.4 * t * t))
        else:
            pts.append((lean * height * t * t, 0.0, height * t))
    for i in range(8):
        (x0, y0, z0), (x1, y1, z1) = pts[i], pts[i + 1]
        Pd.limb(x0, y0, z0, x1, y1, z1, 0.24 - 0.012 * i, 0.23 - 0.012 * (i + 1), v, f, u, segs=7)
        for vv in range(len(u) - 14, len(u)):
            u[vv] = (BARK[0] + (BARK[1] - BARK[0]) * (u[vv][0] % 1.0), u[vv][1])
    tx, ty, tz = pts[-1]
    for k in range(11):  # the fronds: long strips arching out and down
        a = math.tau * k / 11 + rng.uniform(-0.2, 0.2)
        ln = rng.uniform(2.6, 3.6)
        ca, sa = math.cos(a), math.sin(a)
        prev = None
        for j in range(5):
            s = j / 4
            r = ln * s
            droop = (s * s) * ln * 0.55
            cx, cy, cz = tx + ca * r, ty + sa * r, tz + 0.3 * math.sin(math.pi * s) - droop
            if lying:  # the crown lies over on its side too
                cx, cy, cz = tx + ca * r * 0.7, ty + sa * r, max(0.05, tz + ca * r * 0.4 - droop * 0.5)
            w = 0.45 * math.sin(math.pi * min(1.0, s + 0.15))
            left = (cx - sa * w, cy + ca * w, cz)
            right = (cx + sa * w, cy - ca * w, cz)
            if prev:
                F.quad([prev[0], prev[1], right, left], v, f, u,
                       [(FROND[0], s), (FROND[1], s), (FROND[1], s + 0.25), (FROND[0], s + 0.25)])
            prev = (left, right)
    if lying:  # the torn-up roots and the earth they took with them
        F.blob(rng, -0.45, 0.0, 0.75, 0.95, v, f, u, *BARK)


def boat(v, f, u, rng):
    """A small open hull, beached and listing, a mast, a torn sail."""
    L, W = 5.2, 1.7
    for i in range(6):  # the hull in slices, narrowing to the bow
        t0, t1 = i / 6, (i + 1) / 6
        w0 = W * (1 - 0.8 * max(0, t0 - 0.55) / 0.45) / 2
        w1 = W * (1 - 0.8 * max(0, t1 - 0.55) / 0.45) / 2
        y0, y1 = -L / 2 + L * t0, -L / 2 + L * t1
        wm = (w0 + w1) / 2
        F.box(-wm, y0, 0.1, wm, y1, 0.25, v, f, u, *RUST)          # the bottom
        F.box(-wm - 0.05, y0, 0.25, -wm + 0.05, y1, 0.95, v, f, u, *RUST)  # the sides
        F.box(wm - 0.05, y0, 0.25, wm + 0.05, y1, 0.95, v, f, u, *RUST)
    F.box(-W / 2, -L / 2 - 0.05, 0.25, W / 2, -L / 2 + 0.05, 0.95, v, f, u, *RUST)  # the transom
    Pd.limb(0.0, 0.4, 0.25, 0.05, 0.45, 5.0, 0.07, 0.05, v, f, u, segs=6)          # the mast
    for vv in range(len(u) - 12, len(u)):
        u[vv] = (RUST[0] + (RUST[1] - RUST[0]) * (u[vv][0] % 1.0), u[vv][1])
    Pd.limb(0.0, 0.45, 1.4, 0.0, -1.8, 1.5, 0.04, 0.04, v, f, u, segs=5)            # the boom
    for vv in range(len(u) - 10, len(u)):
        u[vv] = (RUST[0] + (RUST[1] - RUST[0]) * (u[vv][0] % 1.0), u[vv][1])
    # the sail, torn: a ragged triangle hanging off the mast
    F.quad([(0.02, 0.45, 1.5), (0.02, -1.6, 1.55), (0.06, -0.6, 3.2), (0.05, 0.45, 4.6)], v, f, u,
           [(CLOTH[0], 0), (CLOTH[1], 0), (CLOTH[1], 1), (CLOTH[0], 1)])


def build(name, kind):
    rng = random.Random(name)
    v, f, u = [], [], []
    if kind == "palm":
        palm(v, f, u, rng)
    elif kind == "fallen":
        palm(v, f, u, rng, lying=True)
    else:
        boat(v, f, u, rng)
    folder = F.export(name, v, f, u)
    texture(folder / f"{name}_basecolor.png", rng)
    F.save_material(folder, name, f"{name}_basecolor.png", rough=0.8, extra={"general.doubleSided": True})  # fronds and sail: both sides


if __name__ == "__main__":
    import bpy  # noqa: F401
    F.OUT.mkdir(parents=True, exist_ok=True)
    build("Palm", "palm")
    build("FallenPalm", "fallen")
    build("Sailboat", "boat")
