"""Level 44, the wiki's "Corroding Retail Outlet": an empty outlet of many rooms eaten by a black, viscous acid that
gives off black steam; some lights still buzz; some windows show the Frontrooms. The models (0 on the floor; front
toward +Y):

  Assets/Models/Outlet/Storefront/      a 12 m shop front: glass panes on a low base, a 2.4 m doorway in the middle,
                                        an empty sign band above (its letters long gone), all of it pitted by acid
  Assets/Models/Outlet/AcidPuddle/      a spreading puddle of black acid, 3-4 m across, oily and glossy, a pale
                                        corroded ring round it
  Assets/Models/Outlet/BlackSteam/      black steam rising off the acid: a column of soft dark wisps, 3 m
  Assets/Models/Outlet/FrontWindow/     a window in a wall showing the Frontrooms: a sunny ordinary street (our own
                                        painting) glowing through it, the frame scuffed

usage: python3 Tools/Levels/make_outlet.py      (bpy and Pillow)
Then make_outlet_prefabs.py ASSETDB. Placed by Level0Layout BuildRetailOutlet (scene 37).
"""
import math
import random
import sys
from pathlib import Path

from PIL import Image, ImageDraw, ImageFilter

sys.path.insert(0, str(Path(__file__).resolve().parent))
import make_fields as F  # noqa: E402
import make_paradise as Pd  # noqa: E402

F.OUT = F.ROOT / "Assets" / "Models" / "Outlet"

SLOTS = 8
W = 64 * SLOTS


def slot(k):
    return (k / SLOTS + 0.004, (k + 1) / SLOTS - 0.004)


GLASS, METAL, BAND, ACID, CRUST, STEAM, VIEW, FRAME = (slot(k) for k in range(SLOTS))
GLOWING = (6,)


def textures(folder, name, rng):
    im = Image.new("RGB", (W, 256))
    d = ImageDraw.Draw(im)
    x = lambda k: 64 * k  # noqa: E731
    d.rectangle((x(0), 0, x(1) - 1, 255), fill=(64, 74, 78))  # dirty shop glass
    for _ in range(40):
        px, py = x(0) + rng.randrange(64), rng.randrange(256)
        d.line((px, py, px + rng.randrange(-8, 8), py + rng.randrange(-8, 8)), fill=(110, 118, 120))  # scratches
    d.rectangle((x(1), 0, x(2) - 1, 255), fill=(120, 122, 124))  # aluminium frame, pitted
    for _ in range(120):
        px, py = x(1) + rng.randrange(64), rng.randrange(256)
        d.ellipse((px, py, px + 3, py + 3), fill=(70, 66, 60))
    d.rectangle((x(2), 0, x(3) - 1, 255), fill=(160, 150, 136))  # the faded sign band, ghosts of letters
    for k in range(5):
        d.rectangle((x(2) + 6 + 11 * k, 100, x(2) + 13 + 11 * k, 150), fill=(148, 138, 124))
    d.rectangle((x(3), 0, x(4) - 1, 255), fill=(6, 6, 7))  # the acid: coal black
    for _ in range(30):
        px, py = x(3) + rng.randrange(64), rng.randrange(256)
        d.ellipse((px, py, px + 6, py + 3), fill=(20, 22, 18))
    d.rectangle((x(4), 0, x(5) - 1, 255), fill=(150, 144, 120))  # the crust it leaves: pale, yellowed
    for _ in range(200):
        px, py = x(4) + rng.randrange(64), rng.randrange(256)
        c = 110 + rng.randrange(60)
        d.point((px, py), fill=(c, c - 6, c - 30))
    d.rectangle((x(5), 0, x(6) - 1, 255), fill=(14, 14, 16))  # black steam
    # The Frontrooms through the window: blue sky, a low sun, houses across a street, a lawn, a parked car (ours)
    d.rectangle((x(6), 0, x(7) - 1, 255), fill=(150, 196, 236))
    d.rectangle((x(6), 150, x(7) - 1, 255), fill=(110, 160, 80))
    d.rectangle((x(6), 186, x(7) - 1, 214), fill=(90, 90, 96))
    for hx in (2, 24, 46):
        d.rectangle((x(6) + hx, 110, x(6) + hx + 16, 150), fill=(220, 210, 190))
        d.polygon([(x(6) + hx - 2, 110), (x(6) + hx + 8, 96), (x(6) + hx + 18, 110)], fill=(140, 70, 60))
        d.rectangle((x(6) + hx + 6, 132, x(6) + hx + 10, 150), fill=(110, 80, 60))
    d.ellipse((x(6) + 40, 20, x(6) + 56, 36), fill=(255, 244, 200))
    d.rectangle((x(6) + 14, 190, x(6) + 30, 202), fill=(180, 40, 40))
    d.rectangle((x(7), 0, x(8) - 1, 255), fill=(200, 196, 186))  # the window frame
    im.filter(ImageFilter.GaussianBlur(0.6)).save(folder / f"{name}_basecolor.png")
    glow = Image.new("RGB", (W, 256), (0, 0, 0))
    for k in GLOWING:
        glow.paste(im.crop((x(k), 0, x(k + 1), 256)), (x(k), 0))
    glow.save(folder / f"{name}_emissive.png")


def save(name, v, f, u, glow=0.0, rough=0.5, extra=None):
    folder = F.export(name, v, f, u)
    textures(folder, name, random.Random(name))
    e = dict(extra or {})
    if glow > 0:
        e.update({"emissive.enable": True, "emissive.textureMap": f"{name}_emissive.png", "emissive.color": [1.0, 1.0, 1.0, 1.0], "emissive.intensity": glow})
    F.save_material(folder, name, f"{name}_basecolor.png", rough=rough, double=True, extra=e)


def storefront(name):
    rng = random.Random(name)
    v, f, u = [], [], []
    L, door, H = 6.0, 1.2, 3.0
    for s in (-1, 1):
        a, b = sorted((s * door, s * L))
        F.box(a, -0.08, 0.0, b, 0.08, 0.45, v, f, u, *METAL)  # the low base
        k = a
        while k < b - 0.1:  # glass panes between mullions, a few gone
            k2 = min(b, k + 1.5)
            if rng.random() > 0.15:
                F.box(k + 0.04, -0.015, 0.45, k2 - 0.04, 0.015, H - 0.5, v, f, u, *GLASS)
            F.box(k2 - 0.05, -0.06, 0.45, k2 + 0.05, 0.06, H - 0.5, v, f, u, *METAL)
            k = k2
    F.box(-L, -0.1, H - 0.5, L, 0.1, H, v, f, u, *BAND)  # the sign band
    for s in (-1, 1):
        F.box(s * door - 0.06, -0.08, 0.0, s * door + 0.06, 0.08, H - 0.5, v, f, u, *METAL)
    for _ in range(6):  # acid crust running down from the band
        cx = rng.uniform(-L + 0.5, L - 0.5)
        F.box(cx - 0.15, -0.12, H - 1.4 - rng.uniform(0, 0.8), cx + 0.15, -0.1, H - 0.5, v, f, u, *CRUST)
    save(name, v, f, u, rough=0.3)


def acid_puddle(name):
    rng = random.Random(name)
    v, f, u = [], [], []
    for (R, z, uv, rough_scale) in ((2.1, 0.004, CRUST, 1.25), (1.7, 0.012, ACID, 1.0)):
        q = len(v)
        segs = 24
        phase = [rng.uniform(0, 6.28) for _ in range(3)]
        for j in range(segs):
            a = math.tau * j / segs
            r = R * rough_scale * (1 + 0.18 * math.sin(3 * a + phase[0]) + 0.1 * math.sin(5 * a + phase[1]) + 0.06 * math.sin(9 * a + phase[2]))
            v.append((r * math.cos(a), r * math.sin(a), z))
            u.append((uv[0] + (uv[1] - uv[0]) * (0.5 + 0.5 * math.cos(a)), 0.5 + 0.5 * math.sin(a)))
        v.append((0, 0, z + 0.01))
        u.append(((uv[0] + uv[1]) / 2, 0.5))
        for j in range(segs):
            f.append((q + j, q + (j + 1) % segs, q + segs))
    save(name, v, f, u, rough=0.05, extra={"specularF0.factor": 0.6})


def black_steam(name):
    rng = random.Random(name)
    v, f, u = [], [], []
    for _ in range(14):  # soft dark wisps, rising and spreading
        z = rng.uniform(0.2, 3.0)
        r = 0.15 + 0.18 * z
        F.blob(rng, rng.uniform(-0.3, 0.3) * z, rng.uniform(-0.3, 0.3) * z, z, r, v, f, u, *STEAM, rings=4, segs=7, squash=1.2)
    save(name, v, f, u, rough=1.0, extra={"opacity.mode": "Blended", "opacity.factor": 0.45, "opacity.alphaSource": "None", "opacity.alphaAffectsSpecular": 0.0})


def front_window(name):
    v, f, u = [], [], []
    w, z0, z1 = 1.1, 0.9, 2.3
    q = len(v)  # the view, set back a little into the wall
    v += [(-w, 0.06, z0), (w, 0.06, z0), (w, 0.06, z1), (-w, 0.06, z1)]
    u += [(VIEW[0], 0.0), (VIEW[1], 0.0), (VIEW[1], 1.0), (VIEW[0], 1.0)]
    f.append((q + 3, q + 2, q + 1, q))
    for (a, b, c, d_) in ((-w - 0.1, z0 - 0.1, w + 0.1, z0), (-w - 0.1, z1, w + 0.1, z1 + 0.1), (-w - 0.1, z0, -w, z1), (w, z0, w + 0.1, z1), (-0.03, z0, 0.03, z1)):
        F.box(a, -0.02, b, c, 0.08, d_, v, f, u, *FRAME)
    F.box(-w - 0.15, -0.12, z0 - 0.16, w + 0.15, 0.08, z0 - 0.1, v, f, u, *FRAME)  # the sill
    save(name, v, f, u, glow=2.2, rough=0.4)


if __name__ == "__main__":
    import bpy  # noqa: F401
    F.OUT.mkdir(parents=True, exist_ok=True)
    storefront("Storefront")
    acid_puddle("AcidPuddle")
    black_steam("BlackSteam")
    front_window("FrontWindow")
