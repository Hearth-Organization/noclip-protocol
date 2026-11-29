"""Level 40, the wiki's "Roller Rockin' Pizza!": an endless 1980s pizza arcade. The arcade cabinets, pinball tables,
claw machines and party tables are the clutter set's; these are the rest (front toward +Y, 0 on the floor):

  Assets/Models/Arcade/BowlingLane/   one lane: 4.6 m of approach, the foul line at y 0, 18.3 m of maple to the ten
                                      pins, gutters, the capping either side, the pinsetter hood and back wall (y 20.2)
  Assets/Models/Arcade/BallReturn/    the ball return between two lanes, a few balls in its rack
  Assets/Models/Arcade/RevolvingDoor/ the exit hall's revolving door: a glass drum 2.8 m across, four glass wings
  Assets/Models/Arcade/PizzaCounter/  a 4 m pizza counter: red front, steel top, sneeze glass, pizzas under heat lamps,
                                      and the dispenser of glowing green sauce (the wiki's "Universal Sauce")
  Assets/Models/Arcade/NeonPlanet/    a neon wall sign, a ringed planet and stars in magenta and cyan tubes (our own)

usage: python3 Tools/Levels/make_arcade.py      (bpy and Pillow)
Then make_arcade_prefabs.py ASSETDB once the PC has processed them. Placed by Level0Layout BuildPizzaArcade (scene 33).
"""
import math
import random
import sys
from pathlib import Path

from PIL import Image, ImageDraw, ImageFilter

sys.path.insert(0, str(Path(__file__).resolve().parent))
import make_fields as F  # noqa: E402
import make_paradise as Pd  # noqa: E402  (limb)

F.OUT = F.ROOT / "Assets" / "Models" / "Arcade"

SLOTS = 10
W = 64 * SLOTS


def slot(k):
    return (k / SLOTS + 0.004, (k + 1) / SLOTS - 0.004)


LANE, STEEL, BLACK, PIN, RED, GLASS, MAGENTA, CYAN, SAUCE, PIZZA = (slot(k) for k in range(SLOTS))
GLOWING = (6, 7, 8)


def textures(folder, name, rng):
    im = Image.new("RGB", (W, 256))
    d = ImageDraw.Draw(im)
    x = lambda k: 64 * k  # noqa: E731
    # maple lane boards: narrow strips running the lane's length, oiled and glossy
    d.rectangle((x(0), 0, x(1) - 1, 255), fill=(206, 164, 110))
    for i in range(0, 64, 3):
        c = rng.randrange(-18, 18)
        d.line((x(0) + i, 0, x(0) + i, 255), fill=(196 + c, 154 + c, 100 + c))
    d.rectangle((x(1), 0, x(2) - 1, 255), fill=(176, 178, 184))
    d.rectangle((x(2), 0, x(3) - 1, 255), fill=(18, 18, 22))
    d.rectangle((x(3), 0, x(4) - 1, 255), fill=(238, 236, 230))  # pins: white, two red stripes at the neck
    d.rectangle((x(4), 0, x(5) - 1, 255), fill=(178, 28, 40))
    d.rectangle((x(5), 0, x(6) - 1, 255), fill=(60, 76, 86))
    d.rectangle((x(6), 0, x(7) - 1, 255), fill=(255, 60, 210))
    d.rectangle((x(7), 0, x(8) - 1, 255), fill=(50, 235, 255))
    d.rectangle((x(8), 0, x(9) - 1, 255), fill=(130, 255, 60))
    for _ in range(60):  # the sauce's star-like specks
        px, py = x(8) + rng.randrange(64), rng.randrange(256)
        d.point((px, py), fill=(250, 255, 220))
    d.rectangle((x(9), 0, x(10) - 1, 255), fill=(226, 180, 80))  # pizza: cheese, crust, pepperoni
    for _ in range(26):
        px, py = x(9) + rng.randrange(60), rng.randrange(250)
        d.ellipse((px, py, px + 6, py + 6), fill=(160, 40, 30))
    im = im.filter(ImageFilter.GaussianBlur(0.5))
    im.save(folder / f"{name}_basecolor.png")
    glow = Image.new("RGB", (W, 256), (0, 0, 0))
    for k in GLOWING:
        glow.paste(im.crop((x(k), 0, x(k + 1), 256)), (x(k), 0))
    glow.save(folder / f"{name}_emissive.png")


def save(name, v, f, u, glow=2.2, rough=0.35):
    folder = F.export(name, v, f, u)
    textures(folder, name, random.Random(name))
    F.save_material(folder, name, f"{name}_basecolor.png", rough=rough, extra={
        "emissive.enable": True, "emissive.textureMap": f"{name}_emissive.png", "emissive.color": [1.0, 1.0, 1.0, 1.0],
        "emissive.intensity": glow})


def tube(x0, y0, z0, x1, y1, z1, r0, r1, v, f, u, uv, segs=6):
    n0 = len(u)
    Pd.limb(x0, y0, z0, x1, y1, z1, r0, r1, v, f, u, segs=segs)
    for i in range(n0, len(u)):
        u[i] = (uv[0] + (uv[1] - uv[0]) * u[i][0] / 0.48, u[i][1])


def cylinder(cx, cy, z0, z1, r, v, f, u, uv, segs=16):
    """An upright disc or drum with its top capped."""
    tube(cx, cy, z0, cx, cy, z1, r, r, v, f, u, uv, segs=segs)
    s = len(v)
    for j in range(segs):
        a = math.tau * j / segs
        v.append((cx + r * math.cos(a), cy + r * math.sin(a), z1))
        u.append((uv[0] + (uv[1] - uv[0]) * (0.5 + 0.5 * math.cos(a)), 0.5 + 0.5 * math.sin(a)))
    f.append(tuple(range(s, s + segs)))


def pin(x, y, v, f, u):
    """A tenpin, 38 cm: the belly, the neck, the head."""
    prof = [(0.0, 0.026), (0.06, 0.05), (0.14, 0.06), (0.22, 0.045), (0.27, 0.024), (0.31, 0.026), (0.35, 0.03), (0.38, 0.0)]
    for (z0, r0), (z1, r1) in zip(prof, prof[1:]):
        tube(x, y, z0, x, y, z1, r0, max(r1, 0.004), v, f, u, PIN, segs=8)
    for z in (0.25, 0.275):  # the two red stripes round the neck
        tube(x, y, z, x, y, z + 0.012, 0.03, 0.028, v, f, u, RED, segs=8)


def bowling_lane(name):
    v, f, u = [], [], []
    F.box(-0.53, -4.6, 0.0, 0.53, 18.9, 0.03, v, f, u, *LANE, tile=1.0)          # the approach and the lane
    F.box(-0.53, -0.012, 0.03, 0.53, 0.012, 0.031, v, f, u, *BLACK)              # the foul line
    for k in range(7):  # the aiming arrows, 4.6 m down
        ax = -0.39 + 0.13 * k
        F.box(ax - 0.012, 4.4 + abs(k - 3) * 0.15, 0.03, ax + 0.012, 4.6 + abs(k - 3) * 0.15, 0.031, v, f, u, *BLACK)
    for s in (-1, 1):
        F.box(min(s * 0.53, s * 0.78), 0.0, -0.0, max(s * 0.53, s * 0.78), 18.9, 0.012, v, f, u, *BLACK)  # gutter
        F.box(min(s * 0.78, s * 0.95), -4.6, 0.0, max(s * 0.78, s * 0.95), 18.9, 0.1, v, f, u, *STEEL)   # capping
    rows = [(0,), (-0.5, 0.5), (-1, 0, 1), (-1.5, -0.5, 0.5, 1.5)]
    for r, row in enumerate(rows):
        for c in row:
            pin(c * 0.305, 18.29 + r * 0.264, v, f, u)
    F.box(-0.95, 18.9, 0.0, 0.95, 20.2, 0.02, v, f, u, *BLACK)                  # the pit
    F.box(-0.95, 18.95, 0.75, 0.95, 20.0, 1.45, v, f, u, *BLACK)               # the pinsetter hood
    F.box(-0.95, 18.93, 1.2, 0.95, 18.95, 1.3, v, f, u, *CYAN)                 # its neon stripe
    F.box(-0.95, 18.93, 0.85, 0.95, 18.95, 0.9, v, f, u, *MAGENTA)
    F.box(-0.95, 20.0, 0.0, 0.95, 20.2, 2.6, v, f, u, *BLACK)                  # the back wall
    save(name, v, f, u, glow=2.0, rough=0.12)


def ball_return(name):
    rng = random.Random(name)
    v, f, u = [], [], []
    F.box(-0.32, -0.6, 0.0, 0.32, 0.6, 0.62, v, f, u, *RED)
    F.box(-0.35, -0.65, 0.62, 0.35, 0.65, 0.66, v, f, u, *STEEL)
    F.box(-0.36, -0.7, 0.66, -0.3, 0.7, 0.78, v, f, u, *STEEL)                 # the rack's rails
    F.box(0.3, -0.7, 0.66, 0.36, 0.7, 0.78, v, f, u, *STEEL)
    F.box(-0.25, 0.5, 0.66, 0.25, 0.75, 1.0, v, f, u, *BLACK)                 # the hood the balls come out of
    for k in range(4):
        F.blob(rng, 0.0, -0.45 + 0.24 * k, 0.77, 0.11, v, f, u, *(MAGENTA, CYAN, RED, SAUCE)[k % 4], rings=6, segs=10, squash=1.0)
    save(name, v, f, u, glow=0.6)


def revolving_door(name):
    v, f, u = [], [], []
    R, H, segs = 1.4, 2.5, 20
    cylinder(0, 0, 0.0, 0.02, R + 0.1, v, f, u, STEEL, segs=segs)              # the floor plate
    cylinder(0, 0, H, H + 0.35, R + 0.12, v, f, u, STEEL, segs=segs)           # the canopy
    for side in (0, 1):  # the drum's two curved glass sides, open front (+Y) and back
        a0 = (0.2 + side) * math.pi
        for k in range(6):
            a, b = a0 + 0.6 * math.pi * k / 6, a0 + 0.6 * math.pi * (k + 1) / 6
            s = len(v)
            for (aa, z) in ((a, 0.02), (b, 0.02), (b, H), (a, H)):
                v.append((R * math.cos(aa), R * math.sin(aa), z))
                u.append((GLASS[0] + (GLASS[1] - GLASS[0]) * (k / 6), z / H))
            f.append((s, s + 1, s + 2, s + 3))
        for a in (a0, a0 + 0.6 * math.pi):  # steel posts at the drum's openings
            tube(R * math.cos(a), R * math.sin(a), 0.0, R * math.cos(a), R * math.sin(a), H, 0.03, 0.03, v, f, u, STEEL)
    tube(0, 0, 0.0, 0, 0, H, 0.05, 0.05, v, f, u, STEEL)                        # the middle post
    for k in range(4):  # the four glass wings, framed in steel
        a = math.pi / 4 + k * math.pi / 2
        c, s_ = math.cos(a), math.sin(a)
        s = len(v)
        for (r, z) in ((0.06, 0.05), (R - 0.04, 0.05), (R - 0.04, H - 0.05), (0.06, H - 0.05)):
            v.append((r * c, r * s_, z))
            u.append((GLASS[0] + (GLASS[1] - GLASS[0]) * r / R, z / H))
        f.append((s, s + 1, s + 2, s + 3))
        f.append((s + 3, s + 2, s + 1, s))
        tube(0.06 * c, 0.06 * s_, 0.9, (R - 0.05) * c, (R - 0.05) * s_, 0.9, 0.015, 0.015, v, f, u, STEEL)  # push bar
    save(name, v, f, u, glow=0.0, rough=0.08)


def pizza_counter(name):
    v, f, u = [], [], []
    F.box(-2.0, -0.4, 0.0, 2.0, 0.4, 0.95, v, f, u, *RED)                      # the counter's red front
    F.box(-2.05, -0.45, 0.95, 2.05, 0.45, 1.0, v, f, u, *STEEL)                # steel top
    F.box(-1.9, -0.42, 1.0, 1.9, -0.4, 1.38, v, f, u, *GLASS)                  # the sneeze glass
    F.box(-1.9, -0.42, 1.38, 1.9, 0.1, 1.4, v, f, u, *GLASS)
    for k in range(4):  # pizzas on stands under the heat lamps
        px = -1.4 + 0.9 * k
        tube(px, 0.05, 1.0, px, 0.05, 1.1, 0.02, 0.02, v, f, u, STEEL)
        cylinder(px, 0.05, 1.1, 1.12, 0.2, v, f, u, PIZZA)
        tube(px, 0.05, 1.7, px, 0.05, 1.62, 0.12, 0.09, v, f, u, BLACK)
        cylinder(px, 0.05, 1.6, 1.61, 0.08, v, f, u, RED)  # the lamp's red-hot face
    F.box(-2.0, 0.0, 1.7, 2.0, 0.12, 1.76, v, f, u, *STEEL)                    # the lamp bar
    tube(-1.95, 0.06, 1.0, -1.95, 0.06, 1.76, 0.02, 0.02, v, f, u, STEEL)
    tube(1.95, 0.06, 1.0, 1.95, 0.06, 1.76, 0.02, 0.02, v, f, u, STEEL)
    # the sauce dispenser at the end: a steel stand, a glowing green tank with specks, a tap
    F.box(1.55, -0.25, 1.0, 1.95, 0.25, 1.15, v, f, u, *STEEL)
    cylinder(1.75, 0.0, 1.15, 1.6, 0.16, v, f, u, SAUCE)
    F.box(1.68, -0.24, 1.25, 1.82, -0.14, 1.3, v, f, u, *STEEL)
    F.box(-2.0, 0.4, 0.0, 2.0, 0.45, 2.2, v, f, u, *BLACK)                     # the back board
    F.box(-1.8, 0.38, 1.85, 1.8, 0.4, 2.1, v, f, u, *MAGENTA)                  # its neon menu band
    save(name, v, f, u, glow=2.4, rough=0.3)


def neon_planet(name):
    v, f, u = [], [], []
    F.box(-1.0, -0.06, 1.3, 1.0, 0.0, 2.9, v, f, u, *BLACK)                    # the black backing board on the wall
    cx, cz, r = 0.0, 2.1, 0.5

    def ring(points, uv, closed=True):
        for (a, b) in zip(points, points[1:] + (points[:1] if closed else [])):
            tube(a[0], -0.1, a[1], b[0], -0.1, b[1], 0.018, 0.018, v, f, u, uv, segs=5)
    ring([(cx + r * math.cos(t * math.tau / 24), cz + r * math.sin(t * math.tau / 24)) for t in range(24)], MAGENTA)
    ring([(cx + 0.95 * math.cos(t * math.tau / 28), cz - 0.1 + 0.2 * math.sin(t * math.tau / 28)) for t in range(28)
          if not (5 < t < 9)], CYAN, closed=False)  # the ring, passing behind the planet's top
    for (sx, sz) in ((-0.8, 2.7), (0.75, 2.75), (-0.65, 1.5), (0.85, 1.55)):
        ring([(sx - 0.08, sz), (sx + 0.08, sz)], CYAN, closed=False)
        ring([(sx, sz - 0.08), (sx, sz + 0.08)], CYAN, closed=False)
    save(name, v, f, u, glow=3.0)


if __name__ == "__main__":
    import bpy  # noqa: F401
    F.OUT.mkdir(parents=True, exist_ok=True)
    bowling_lane("BowlingLane")
    ball_return("BallReturn")
    revolving_door("RevolvingDoor")
    pizza_counter("PizzaCounter")
    neon_planet("NeonPlanet")
