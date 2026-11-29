"""Level 43, the wiki's "Water World": an endless aquarium theme park. The models (front toward +Y, 0 on the ground):

  Assets/Models/WaterWorld/DomeFacade/   96 m of the domed main building's front: white walls, a wide arched way in
                                         (4.4 m at the middle, x 0), and the glass dome rising 34 m behind it (it faces -Y)
  Assets/Models/WaterWorld/TicketBooth/  the ticket booth by the way in: a little kiosk, its window, a striped awning
  Assets/Models/WaterWorld/FoodStand/    a park food stand: counter, menu board, a striped canopy
  Assets/Models/WaterWorld/RestroomHut/  a small park restroom block, two doorways
  Assets/Models/WaterWorld/ParkSign/     a signpost of four arrow boards pointing every way (their words worn off)
  Assets/Models/WaterWorld/FerrisWheel/  a broken, abandoned Ferris wheel, 22 m, cars missing, leaning a little
  Assets/Models/WaterWorld/BigTank/      an aquarium wall: 8 m of glass 3 m high, blue-lit water, sand, rocks, kelp, fish
  Assets/Models/WaterWorld/PipeRun/      6 m of exposed pipes along a staff-hall wall, valves and brackets

usage: python3 Tools/Levels/make_waterworld.py      (bpy and Pillow)
Then make_waterworld_prefabs.py ASSETDB. Placed by Level0Layout BuildWaterWorld (scene 36).
"""
import math
import random
import sys
from pathlib import Path

from PIL import Image, ImageDraw, ImageFilter

sys.path.insert(0, str(Path(__file__).resolve().parent))
import make_fields as F  # noqa: E402
import make_paradise as Pd  # noqa: E402

F.OUT = F.ROOT / "Assets" / "Models" / "WaterWorld"

SLOTS = 12
W = 64 * SLOTS


def slot(k):
    return (k / SLOTS + 0.003, (k + 1) / SLOTS - 0.003)


WHITE, GLASS, STRIPE, STEEL, RUST, WOOD, WATER, SAND, KELP, FISH, COPPER, SIGN = (slot(k) for k in range(SLOTS))
GLOWING = (6, 11)


def textures(folder, name, rng):
    im = Image.new("RGB", (W, 256))
    d = ImageDraw.Draw(im)
    x = lambda k: 64 * k  # noqa: E731
    d.rectangle((x(0), 0, x(1) - 1, 255), fill=(214, 216, 212))  # white render, a little dirty
    for _ in range(60):
        px, py = x(0) + rng.randrange(64), rng.randrange(256)
        d.line((px, py, px, py + rng.randrange(8, 40)), fill=(190, 192, 186))
    d.rectangle((x(1), 0, x(2) - 1, 255), fill=(70, 110, 130))  # tinted glass
    for k in range(0, 256, 32):
        d.line((x(1), k, x(2) - 1, k), fill=(200, 205, 210), width=2)  # its frames
    for k in range(0, 64, 16):
        d.line((x(1) + k, 0, x(1) + k, 255), fill=(200, 205, 210), width=2)
    for k in range(0, 64, 8):  # faded blue and white stripes
        d.rectangle((x(2) + k, 0, x(2) + k + 3, 255), fill=(60, 120, 180))
        d.rectangle((x(2) + k + 4, 0, x(2) + k + 7, 255), fill=(226, 226, 220))
    d.rectangle((x(3), 0, x(4) - 1, 255), fill=(150, 152, 156))
    d.rectangle((x(4), 0, x(5) - 1, 255), fill=(120, 74, 46))  # rusted steel
    for _ in range(80):
        px, py = x(4) + rng.randrange(64), rng.randrange(256)
        d.ellipse((px, py, px + 4, py + 4), fill=(92, 52, 30))
    d.rectangle((x(5), 0, x(6) - 1, 255), fill=(134, 100, 66))  # wood
    for k in range(0, 64, 3):
        d.line((x(5) + k, 0, x(5) + k, 255), fill=(120 + rng.randrange(20), 88, 58))
    for yy in range(256):  # tank water: light at the top, deep blue below
        t = yy / 255.0
        d.line((x(6), yy, x(7) - 1, yy), fill=(int(30 + 30 * (1 - t)), int(120 + 60 * (1 - t)), int(170 + 40 * (1 - t))))
    d.rectangle((x(7), 0, x(8) - 1, 255), fill=(200, 184, 150))  # sand
    d.rectangle((x(8), 0, x(9) - 1, 255), fill=(52, 92, 40))  # kelp
    for k in range(0, 256, 16):  # fish: orange, yellow, blue stripes along the slot
        d.rectangle((x(9), k, x(10) - 1, k + 15), fill=rng.choice([(240, 130, 40), (250, 210, 60), (60, 120, 220), (220, 220, 230), (200, 60, 60)]))
    d.rectangle((x(10), 0, x(11) - 1, 255), fill=(150, 90, 50))  # copper pipe
    d.rectangle((x(11), 0, x(12) - 1, 255), fill=(30, 110, 170))  # a sign's blue face, waves on it (no words)
    for k in range(3):
        y0 = 70 + 50 * k
        for px in range(0, 64, 2):
            d.point((x(11) + px, int(y0 + 8 * math.sin(px / 6.0))), fill=(230, 240, 250))
    im.filter(ImageFilter.GaussianBlur(0.5)).save(folder / f"{name}_basecolor.png")
    glow = Image.new("RGB", (W, 256), (0, 0, 0))
    for k in GLOWING:
        glow.paste(im.crop((x(k), 0, x(k + 1), 256)), (x(k), 0))
    glow.save(folder / f"{name}_emissive.png")


def save(name, v, f, u, glow=0.0, rough=0.6):
    folder = F.export(name, v, f, u)
    textures(folder, name, random.Random(name))
    extra = {}
    if glow > 0:
        extra = {"emissive.enable": True, "emissive.textureMap": f"{name}_emissive.png", "emissive.color": [1.0, 1.0, 1.0, 1.0], "emissive.intensity": glow}
    F.save_material(folder, name, f"{name}_basecolor.png", rough=rough, double=True, extra=extra)


def tube(x0, y0, z0, x1, y1, z1, r0, r1, v, f, u, uv, segs=6):
    n0 = len(u)
    Pd.limb(x0, y0, z0, x1, y1, z1, r0, r1, v, f, u, segs=segs)
    for i in range(n0, len(u)):
        u[i] = (uv[0] + (uv[1] - uv[0]) * u[i][0] / 0.48, u[i][1])


def dome_facade(name):
    v, f, u = [], [], []
    L, H, door = 48.0, 9.0, 2.2
    F.box(-L, -0.5, 0.0, -door, 0.5, H, v, f, u, *WHITE)  # the front wall, either side of the way in
    F.box(door, -0.5, 0.0, L, 0.5, H, v, f, u, *WHITE)
    F.box(-door, -0.5, 4.2, door, 0.5, H, v, f, u, *WHITE)  # over the way in
    for k in range(-40, 41, 8):  # tall glass panels along it
        if abs(k) < 6:
            continue
        F.box(k - 2.6, -0.52, 1.0, k + 2.6, -0.5, 7.5, v, f, u, *GLASS)
    F.box(-9.0, -0.62, 6.6, 9.0, -0.5, 8.6, v, f, u, *SIGN)  # the sign over the way in: blue, waves (no words)
    segs, rings, R = 24, 8, 46.0  # the glass dome behind, a quarter sphere over the building's first hall
    for i in range(rings):
        for j in range(segs):
            a0, a1 = math.pi * j / segs, math.pi * (j + 1) / segs
            p0, p1 = (math.pi / 2) * i / rings, (math.pi / 2) * (i + 1) / rings
            def pt(a, p):
                return (R * math.cos(a) * math.cos(p), 1.0 + R * 0.6 * math.sin(a) * math.cos(p), H + 25.0 * math.sin(p))
            s = len(v)
            v += [pt(a0, p0), pt(a1, p0), pt(a1, p1), pt(a0, p1)]
            u += [(GLASS[0], 0), (GLASS[1], 0), (GLASS[1], 1), (GLASS[0], 1)]
            f.append((s, s + 1, s + 2, s + 3))
    save(name, v, f, u, glow=1.5, rough=0.2)


def ticket_booth(name):
    v, f, u = [], [], []
    F.box(-1.2, -1.0, 0.0, 1.2, 1.0, 1.0, v, f, u, *WHITE)
    F.box(-1.2, -1.0, 1.0, 1.2, -0.95, 2.0, v, f, u, *GLASS)  # the window
    F.box(-1.2, 0.95, 1.0, 1.2, 1.0, 2.0, v, f, u, *WHITE)
    for s in (-1, 1):
        F.box(s * 1.2 - 0.05, -1.0, 1.0, s * 1.2 + 0.05, 1.0, 2.0, v, f, u, *WHITE)
    F.box(-1.4, -1.5, 2.0, 1.4, 1.2, 2.25, v, f, u, *STRIPE)  # the awning
    F.box(-0.7, -1.05, 2.3, 0.7, -0.95, 2.8, v, f, u, *SIGN)
    save(name, v, f, u, glow=0.8)


def food_stand(name):
    v, f, u = [], [], []
    F.box(-1.8, -0.6, 0.0, 1.8, 0.6, 1.05, v, f, u, *WOOD)
    F.box(-1.9, -0.7, 1.05, 1.9, 0.7, 1.1, v, f, u, *STEEL)
    F.box(-1.8, 0.6, 1.1, 1.8, 0.7, 2.3, v, f, u, *WHITE)
    F.box(-1.4, 0.58, 1.6, 1.4, 0.6, 2.2, v, f, u, *SIGN)  # menu board
    for s in (-1, 1):
        tube(s * 1.8, -0.65, 1.1, s * 1.8, -0.65, 2.6, 0.04, 0.04, v, f, u, STEEL)
    q = len(v)  # the striped canopy, sloping
    v += [(-2.1, -1.3, 2.5), (2.1, -1.3, 2.5), (2.1, 0.8, 2.9), (-2.1, 0.8, 2.9)]
    u += [(STRIPE[0], 0), (STRIPE[1], 0), (STRIPE[1], 1), (STRIPE[0], 1)]
    f.append((q, q + 1, q + 2, q + 3))
    save(name, v, f, u, glow=0.5)


def restroom_hut(name):
    v, f, u = [], [], []
    F.box(-3.0, -2.0, 0.0, 3.0, 2.0, 2.8, v, f, u, *WHITE)
    F.box(-3.2, -2.2, 2.8, 3.2, 2.2, 3.1, v, f, u, *STEEL)
    for dx in (-1.5, 1.5):
        F.box(dx - 0.5, -2.02, 0.0, dx + 0.5, -1.98, 2.1, v, f, u, *RUST)  # the doors
        F.box(dx - 0.25, -2.04, 2.25, dx + 0.25, -2.0, 2.6, v, f, u, *SIGN)
    save(name, v, f, u, glow=0.4)


def park_sign(name):
    rng = random.Random(name)
    v, f, u = [], [], []
    tube(0, 0, 0, 0, 0, 3.2, 0.06, 0.06, v, f, u, STEEL)
    for k in range(4):
        a = math.tau * k / 4 + rng.uniform(-0.3, 0.3)
        z = 1.9 + 0.32 * k
        c, s = math.cos(a), math.sin(a)
        q = len(v)
        pts = [(0.1, -0.12), (1.0, -0.12), (1.25, 0.0), (1.0, 0.12), (0.1, 0.12)]  # an arrow board
        for (px, pz) in pts:
            v.append((c * px, s * px, z + pz))
            u.append((SIGN[0] + (SIGN[1] - SIGN[0]) * px / 1.25, 0.5 + pz * 2))
        f.append(tuple(range(q, q + 5)))
        f.append(tuple(reversed(range(q, q + 5))))
    save(name, v, f, u, glow=0.3)


def ferris_wheel(name):
    rng = random.Random(name)
    v, f, u = [], [], []
    R, hub = 10.0, 11.5
    for s in (-1, 1):  # the A-frame legs
        tube(-5.0, s * 1.2, 0.0, 0, s * 0.8, hub, 0.18, 0.12, v, f, u, RUST)
        tube(5.0, s * 1.2, 0.0, 0, s * 0.8, hub, 0.18, 0.12, v, f, u, RUST)
    tube(0, -1.0, hub, 0, 1.0, hub, 0.3, 0.3, v, f, u, RUST)
    n = 16
    for side in (-0.7, 0.7):
        for k in range(n):  # the rim and spokes, a few broken away
            a0, a1 = math.tau * k / n, math.tau * (k + 1) / n
            if rng.random() < 0.12:
                continue
            tube(R * math.cos(a0), side, hub + R * math.sin(a0), R * math.cos(a1), side, hub + R * math.sin(a1), 0.08, 0.08, v, f, u, RUST, segs=4)
            if k % 2 == 0:
                tube(0, side, hub, R * math.cos(a0), side, hub + R * math.sin(a0), 0.05, 0.05, v, f, u, RUST, segs=4)
    for k in range(0, n, 2):  # the cars that are left, hanging
        if rng.random() < 0.4:
            continue
        a = math.tau * k / n
        cx, cz = R * math.cos(a), hub + R * math.sin(a)
        F.box(cx - 0.7, -0.6, cz - 1.9, cx + 0.7, 0.6, cz - 0.7, v, f, u, *STRIPE)
        tube(cx, 0, cz - 0.7, cx, 0, cz, 0.03, 0.03, v, f, u, STEEL)
    save(name, v, f, u, rough=0.7)


def big_tank(name):
    rng = random.Random(name)
    v, f, u = [], [], []
    L, H, D = 4.0, 3.0, 1.6  # half length; height; depth back into the wall (the glass at y 0, the tank behind, +Y)
    F.box(-L - 0.2, -0.1, 0.0, L + 0.2, D + 0.1, 0.5, v, f, u, *WHITE)  # its plinth
    F.box(-L - 0.2, -0.1, 0.5 + H, L + 0.2, D + 0.1, 0.8 + H, v, f, u, *WHITE)  # and its lit top
    F.box(-L, 0.0, 0.5, L, D, 0.5 + H, v, f, u, *WATER)  # the lit water (glowing), seen through the glass
    F.box(-L, 0.02, 0.5, L, D, 0.8, v, f, u, *SAND)
    for _ in range(5):
        F.blob(rng, rng.uniform(-L + 0.5, L - 0.5), rng.uniform(0.6, D - 0.2), 0.8, rng.uniform(0.2, 0.45), v, f, u, *RUST, rings=4, segs=7, squash=0.7)
    for _ in range(9):  # kelp
        kx, ky = rng.uniform(-L + 0.3, L - 0.3), rng.uniform(0.6, D - 0.1)
        tube(kx, ky, 0.8, kx + rng.uniform(-0.3, 0.3), ky, 0.5 + H * rng.uniform(0.6, 0.95), 0.05, 0.02, v, f, u, KELP, segs=4)
    for _ in range(16):  # fish, out in front of the water's back
        fx, fy, fz = rng.uniform(-L + 0.4, L - 0.4), rng.uniform(0.2, 0.6), rng.uniform(1.0, H)
        size = rng.uniform(0.08, 0.25)
        F.blob(rng, fx, fy, fz, size, v, f, u, *FISH, rings=4, segs=6, squash=0.5)
        q = len(v)  # the tail
        v += [(fx + size * 0.9, fy, fz), (fx + size * 1.7, fy, fz + size * 0.6), (fx + size * 1.7, fy, fz - size * 0.6)]
        u += [(FISH[0], 0.5), (FISH[1], 0.4), (FISH[1], 0.6)]
        f.append((q, q + 1, q + 2))
    F.box(-L, -0.02, 0.5, L, 0.0, 0.5 + H, v, f, u, *GLASS)  # the glass's frame lines (thin, see-through enough)
    save(name, v, f, u, glow=1.6, rough=0.15)


def pipe_run(name):
    v, f, u = [], [], []
    for k, (z, r, uv) in enumerate(((2.4, 0.11, RUST), (2.1, 0.07, COPPER), (1.85, 0.05, STEEL), (0.35, 0.09, RUST))):
        tube(-3.0, 0.18 + 0.05 * k, z, 3.0, 0.18 + 0.05 * k, z, r, r, v, f, u, uv, segs=8)
    for bx in (-2.5, 0.0, 2.5):
        F.box(bx - 0.04, 0.0, 0.25, bx + 0.04, 0.35, 2.6, v, f, u, *STEEL)  # brackets
    tube(1.0, 0.25, 2.1, 1.0, 0.25, 1.2, 0.05, 0.05, v, f, u, COPPER)  # a drop to a valve
    for a in range(6):
        t = math.tau * a / 6
        tube(1.0, 0.25, 1.2, 1.0 + 0.16 * math.cos(t), 0.33, 1.2 + 0.16 * math.sin(t), 0.015, 0.015, v, f, u, RUST, segs=3)
    save(name, v, f, u, rough=0.5)


if __name__ == "__main__":
    import bpy  # noqa: F401
    F.OUT.mkdir(parents=True, exist_ok=True)
    dome_facade("DomeFacade")
    ticket_booth("TicketBooth")
    food_stand("FoodStand")
    restroom_hut("RestroomHut")
    park_sign("ParkSign")
    ferris_wheel("FerrisWheel")
    big_tank("BigTank")
    pipe_run("PipeRun")
