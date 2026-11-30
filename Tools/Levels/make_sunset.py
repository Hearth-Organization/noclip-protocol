"""Level 48, the wiki's "The Sunset Beach": an endless beach at a permanent sunset, a warm sea, luxury houses and
hotels on the sand, a tropical forest 200 m inland with farmhouses in it. The models (0 on the ground; front toward -Y,
the sea):

  Assets/Models/Sunset/BeachVilla/  a modern beach house: white blocks, a wall of glass toward the sea, flat roofs,
                                    a timber deck and steps down to the sand, 16 m by 12 m
  Assets/Models/Sunset/Hotel/       a beachfront hotel: 9 storeys, balconies all along its sea face, a glass lobby,
                                    a rooftop rail, 44 m long
  Assets/Models/Sunset/Farmhouse/   a timber farmhouse in the forest: porch, pitched roof, its front door (+Y side
                                    here is the back; the door faces -Y)
  Assets/Models/Sunset/Loungers/    two sun loungers and a striped beach umbrella

usage: python3 Tools/Levels/make_sunset.py      (bpy and Pillow)
Then make_sunset_prefabs.py ASSETDB. Placed by Level0Layout BuildSunsetBeach (scene 41).
"""
import math
import random
import sys
from pathlib import Path

from PIL import Image, ImageDraw, ImageFilter

sys.path.insert(0, str(Path(__file__).resolve().parent))
import make_fields as F  # noqa: E402
import make_paradise as Pd  # noqa: E402

F.OUT = F.ROOT / "Assets" / "Models" / "Sunset"

SLOTS = 9
W = 64 * SLOTS


def slot(k):
    return (k / SLOTS + 0.004, (k + 1) / SLOTS - 0.004)


WHITE, GLASS, DECK, STEEL, ROOF, TIMBER, SHINGLE, STRIPE, CLOTH = (slot(k) for k in range(SLOTS))


def textures(folder, name, rng):
    im = Image.new("RGB", (W, 256))
    d = ImageDraw.Draw(im)
    x = lambda k: 64 * k  # noqa: E731
    d.rectangle((x(0), 0, x(1) - 1, 255), fill=(232, 228, 220))  # smooth white render
    d.rectangle((x(1), 0, x(2) - 1, 255), fill=(70, 96, 112))  # glass, a warm reflection band
    for yy in range(90, 140):
        d.line((x(1), yy, x(2) - 1, yy), fill=(190, 130, 90))
    for k in range(0, 64, 16):
        d.line((x(1) + k, 0, x(1) + k, 255), fill=(40, 40, 44), width=2)
    d.rectangle((x(2), 0, x(3) - 1, 255), fill=(150, 104, 66))  # hardwood decking
    for k in range(0, 64, 6):
        d.line((x(2) + k, 0, x(2) + k, 255), fill=(120, 80, 50))
    d.rectangle((x(3), 0, x(4) - 1, 255), fill=(170, 172, 176))
    d.rectangle((x(4), 0, x(5) - 1, 255), fill=(90, 88, 86))  # flat roofs
    d.rectangle((x(5), 0, x(6) - 1, 255), fill=(128, 92, 58))  # timber boards, weathered
    for yy in range(0, 256, 10):
        d.line((x(5), yy, x(6) - 1, yy), fill=(96, 68, 42), width=2)
    d.rectangle((x(6), 0, x(7) - 1, 255), fill=(96, 56, 44))  # roof shingles
    for yy in range(0, 256, 8):
        d.line((x(6), yy, x(7) - 1, yy), fill=(70, 40, 32))
    for k in range(0, 64, 8):  # umbrella stripes, orange and white
        d.rectangle((x(7) + k, 0, x(7) + k + 3, 255), fill=(236, 120, 50))
        d.rectangle((x(7) + k + 4, 0, x(7) + k + 7, 255), fill=(240, 236, 226))
    d.rectangle((x(8), 0, x(9) - 1, 255), fill=(60, 130, 160))  # lounger cloth
    im.filter(ImageFilter.GaussianBlur(0.4)).save(folder / f"{name}_basecolor.png")


def save(name, v, f, u, rough=0.6):
    folder = F.export(name, v, f, u)
    textures(folder, name, random.Random(name))
    F.save_material(folder, name, f"{name}_basecolor.png", rough=rough, double=True)


def tube(x0, y0, z0, x1, y1, z1, r0, r1, v, f, u, uv, segs=6):
    n0 = len(u)
    Pd.limb(x0, y0, z0, x1, y1, z1, r0, r1, v, f, u, segs=segs)
    for i in range(n0, len(u)):
        u[i] = (uv[0] + (uv[1] - uv[0]) * u[i][0] / 0.48, u[i][1])


def beach_villa(name):
    v, f, u = [], [], []
    F.box(-8.0, -2.0, 0.0, 8.0, 6.0, 0.6, v, f, u, *WHITE)  # the plinth
    F.box(-7.5, -1.5, 0.6, 2.0, 5.5, 3.8, v, f, u, *WHITE)  # ground floor block
    F.box(-7.4, -1.52, 1.0, 1.9, -1.5, 3.6, v, f, u, *GLASS)  # its glass wall to the sea
    F.box(-4.0, 0.0, 3.8, 6.5, 6.0, 7.0, v, f, u, *WHITE)  # the upper block, cantilevered over the deck
    F.box(-3.9, -0.02, 4.2, 6.4, 0.0, 6.8, v, f, u, *GLASS)
    for (a, b, c, d_) in ((-7.6, -1.6, 2.1, 5.6), (-4.1, -0.1, 6.6, 6.1)):  # flat roofs, thin overhangs
        F.box(a - 0.3, b - 0.4, 3.8 if a < -5 else 7.0, c + 0.3, d_ + 0.2, (3.8 if a < -5 else 7.0) + 0.25, v, f, u, *ROOF)
    F.box(-8.0, -6.0, 0.35, 8.0, -2.0, 0.6, v, f, u, *DECK)  # the deck
    for k in range(4):  # steps down to the sand
        F.box(-1.5, -6.0 - 0.35 * (k + 1), 0.0, 1.5, -6.0 - 0.35 * k, 0.35 - 0.09 * (k + 1), v, f, u, *DECK)
    for s in (-1, 1):  # the deck's glass rail
        F.box(s * 8.0 - 0.03, -6.0, 0.6, s * 8.0 + 0.03, -2.0, 1.6, v, f, u, *GLASS)
    F.box(2.5, 1.0, 0.6, 7.5, 5.5, 0.7, v, f, u, *GLASS)  # a pool on the plinth (its water)
    save(name, v, f, u, rough=0.35)


def hotel(name):
    v, f, u = [], [], []
    L, D, storeys, H = 22.0, 8.0, 9, 3.4
    F.box(-L, -D, 0.0, L, D, 4.5, v, f, u, *GLASS)  # the glass lobby
    F.box(-L, -D + 1.0, 4.5, L, D, 4.5 + storeys * H, v, f, u, *WHITE)
    for k in range(storeys):  # balconies along the sea face, glass behind
        z = 4.5 + k * H
        F.box(-L + 0.5, -D + 0.98, z + 0.4, L - 0.5, -D + 1.0, z + H - 0.2, v, f, u, *GLASS)
        F.box(-L, -D - 0.6, z, L, -D + 1.0, z + 0.2, v, f, u, *WHITE)  # balcony slab
        F.box(-L, -D - 0.62, z + 0.2, L, -D - 0.58, z + 1.2, v, f, u, *GLASS)  # its glass rail
        for p in range(-int(L), int(L) + 1, 4):  # the dividers between rooms
            F.box(p - 0.1, -D - 0.6, z + 0.2, p + 0.1, -D + 1.0, z + H, v, f, u, *WHITE)
    top = 4.5 + storeys * H
    F.box(-L - 0.3, -D - 0.8, top, L + 0.3, D + 0.3, top + 0.4, v, f, u, *ROOF)
    F.box(-6.0, -2.0, top + 0.4, 6.0, 4.0, top + 3.5, v, f, u, *WHITE)  # the roof plant room
    F.box(-L, -D - 0.3, top + 0.4, L, -D - 0.25, top + 1.4, v, f, u, *STEEL)  # rooftop rail
    F.box(-3.0, -D - 4.0, 4.2, 3.0, -D, 4.5, v, f, u, *WHITE)  # the canopy over the way in
    for s in (-1, 1):
        tube(s * 2.8, -D - 3.8, 0.0, s * 2.8, -D - 3.8, 4.2, 0.12, 0.12, v, f, u, STEEL)
    save(name, v, f, u, rough=0.35)


def farmhouse(name):
    v, f, u = [], [], []
    w, d, h = 5.0, 4.0, 3.0
    F.box(-w, -d, 0.0, w, d, 0.5, v, f, u, *TIMBER)  # its raised floor
    F.box(-w, -d, 0.5, w, d, 0.5 + h, v, f, u, *TIMBER)  # the walls
    for s in (-1, 1):  # the roof's two slopes
        q = len(v)
        v += [(s * (w + 0.6), -d - 2.6, 0.5 + h), (s * (w + 0.6), d + 0.6, 0.5 + h), (0, d + 0.6, 0.5 + h + 2.6), (0, -d - 2.6, 0.5 + h + 2.6)]
        u += [(SHINGLE[0], 0), (SHINGLE[1], 0), (SHINGLE[1], 1), (SHINGLE[0], 1)]
        f.append((q, q + 1, q + 2, q + 3) if s > 0 else (q + 3, q + 2, q + 1, q))
    for s in (-1, 1):  # gable ends
        q = len(v)
        yy = (d + 0.6) if s > 0 else (-d - 2.6)
        v += [(-w - 0.6, yy, 0.5 + h), (w + 0.6, yy, 0.5 + h), (0, yy, 0.5 + h + 2.6)]
        u += [(TIMBER[0], 0), (TIMBER[1], 0), ((TIMBER[0] + TIMBER[1]) / 2, 1)]
        f.append((q, q + 1, q + 2) if s < 0 else (q + 2, q + 1, q))
    F.box(-w, -d - 2.4, 0.3, w, -d, 0.5, v, f, u, *DECK)  # the porch
    for px in (-w + 0.3, -1.5, 1.5, w - 0.3):
        tube(px, -d - 2.2, 0.5, px, -d - 2.2, 0.5 + h, 0.1, 0.1, v, f, u, TIMBER)
    for px in (-3.0, 3.0):  # windows
        F.box(px - 0.6, -d - 0.02, 1.5, px + 0.6, -d, 2.6, v, f, u, *GLASS)
    for k in range(3):
        F.box(-1.0, -d - 2.4 - 0.3 * (k + 1), 0.0, 1.0, -d - 2.4 - 0.3 * k, 0.4 - 0.12 * (k + 1), v, f, u, *DECK)
    save(name, v, f, u, rough=0.85)


def loungers(name):
    v, f, u = [], [], []
    for s in (-1, 1):
        x = s * 0.8
        F.box(x - 0.32, -0.9, 0.25, x + 0.32, 0.6, 0.32, v, f, u, *CLOTH)
        q = len(v)  # the raised back
        v += [(x - 0.32, 0.6, 0.32), (x + 0.32, 0.6, 0.32), (x + 0.32, 1.1, 0.85), (x - 0.32, 1.1, 0.85)]
        u += [(CLOTH[0], 0), (CLOTH[1], 0), (CLOTH[1], 1), (CLOTH[0], 1)]
        f.append((q, q + 1, q + 2, q + 3))
        f.append((q + 3, q + 2, q + 1, q))
        for (lx, ly) in ((x - 0.3, -0.85), (x + 0.3, -0.85), (x - 0.3, 0.55), (x + 0.3, 0.55)):
            tube(lx, ly, 0.0, lx, ly, 0.27, 0.015, 0.015, v, f, u, STEEL, segs=4)
    tube(0, 0.2, -0.3, 0, 0.2, 2.3, 0.025, 0.025, v, f, u, STEEL, segs=5)
    segs = 10  # the umbrella's canopy
    q = len(v)
    for j in range(segs):
        a = math.tau * j / segs
        v.append((1.3 * math.cos(a), 0.2 + 1.3 * math.sin(a), 1.95))
        u.append((STRIPE[0] + (STRIPE[1] - STRIPE[0]) * j / segs, 0.0))
    v.append((0, 0.2, 2.35))
    u.append(((STRIPE[0] + STRIPE[1]) / 2, 1.0))
    for j in range(segs):
        f.append((q + j, q + (j + 1) % segs, q + segs))
    save(name, v, f, u, rough=0.7)


if __name__ == "__main__":
    import bpy  # noqa: F401
    F.OUT.mkdir(parents=True, exist_ok=True)
    beach_villa("BeachVilla")
    hotel("Hotel")
    farmhouse("Farmhouse")
    loungers("Loungers")
