"""Level 24, the wiki's "The Moon": the Moon of a plastic 1:1 model of the solar system, its surface light grey lead
paint, under a sky of the other plastic planets and a clear plastic Sun with a light inside. Mining shafts cut into
the plastic with their gantries and headframes (the Bluehole, its plastic tinted blue by paint thinner), the
PlasticWorks mining facility, a road to its gate. The models it needs:

  Assets/Models/Moon/Headframe/     a steel lattice headframe over a shaft: legs, braces, the pulley wheel up top
  Assets/Models/Moon/ShaftCollar/   the shaft's mouth: a raised collar round a black square hole, tinted blue
  Assets/Models/Moon/PlasticWorks/  the mining facility: a long shed, two silos, a gate in the fence
  Assets/Models/Moon/MoonRocks/     a few lumps of grey painted plastic
  Assets/Materials/Outdoor/planet_*.material: the painted plastic planets of the sky (spheres kept round the eye)

usage: python3 Tools/Levels/make_moon.py      (bpy and Pillow)
Then make_moon_prefabs.py ASSETDB once the PC has processed them. Placed by Level0Layout BuildMoon (scene 16).
"""
import math
import random
import sys
from pathlib import Path

from PIL import Image, ImageDraw, ImageFilter

sys.path.insert(0, str(Path(__file__).resolve().parent))
import make_fields as F  # noqa: E402
import make_paradise as Pd  # noqa: E402

F.OUT = F.ROOT / "Assets" / "Models" / "Moon"


def strip_texture(path, colours, rng, noise=12):
    """A texture of vertical strips, one per colour (u = index / count)."""
    w = 64 * len(colours)
    im = Image.new("RGB", (w, 64))
    d = ImageDraw.Draw(im)
    for i, c in enumerate(colours):
        d.rectangle((i * 64, 0, i * 64 + 63, 63), fill=c)
        for _ in range(120):
            x, y = i * 64 + rng.randrange(64), rng.randrange(64)
            g = rng.randrange(-noise, noise)
            d.point((x, y), fill=tuple(max(0, min(255, v + g)) for v in c))
    im.save(path)


def band(i, n):
    return (i + 0.1) / n, (i + 0.9) / n


def headframe(name):
    rng = random.Random(name)
    verts, faces, uvs = [], [], []
    H, S = 18.0, 3.0
    u0, u1 = band(0, 2)
    for sx in (-1, 1):
        for sy in (-1, 1):
            Pd.limb(sx * S, sy * S, 0.0, sx * 0.9, sy * 0.9, H, 0.18, 0.12, verts, faces, uvs, segs=5)
    for k in range(1, 6):  # cross braces
        z0, z1 = H * (k - 1) / 6, H * k / 6
        for a, b in (((-1, -1), (1, -1)), ((1, -1), (1, 1)), ((1, 1), (-1, 1)), ((-1, 1), (-1, -1))):
            f0, f1 = 1 - (z0 / H) * 0.7, 1 - (z1 / H) * 0.7
            Pd.limb(a[0] * S * f0, a[1] * S * f0, z0, b[0] * S * f1, b[1] * S * f1, z1, 0.06, 0.06, verts, faces, uvs, segs=4)
    # the platform and the pulley wheel
    F.box(-1.4, -1.4, H, 1.4, 1.4, H + 0.3, verts, faces, uvs, *band(1, 2))
    seg = 16
    for k in range(seg):
        a0, a1 = math.tau * k / seg, math.tau * (k + 1) / seg
        Pd.limb(0, math.cos(a0) * 1.6, H + 2.0 + math.sin(a0) * 1.6, 0, math.cos(a1) * 1.6, H + 2.0 + math.sin(a1) * 1.6,
                0.09, 0.09, verts, faces, uvs, segs=4)
    for k in range(4):
        a = math.pi * k / 4
        Pd.limb(0, -math.cos(a) * 1.6, H + 2.0 - math.sin(a) * 1.6, 0, math.cos(a) * 1.6, H + 2.0 + math.sin(a) * 1.6,
                0.04, 0.04, verts, faces, uvs, segs=3)
    Pd.limb(0, 0, H + 2.0, 0, 0, 0.5, 0.03, 0.03, verts, faces, uvs, segs=3)  # the cable down the shaft
    folder = F.export(name, verts, faces, uvs)
    strip_texture(folder / f"{name}_basecolor.png", [(70, 74, 82), (110, 104, 92)], rng)
    F.save_material(folder, name, f"{name}_basecolor.png", rough=0.6)


def shaft_collar(name):
    rng = random.Random(name)
    verts, faces, uvs = [], [], []
    hole, wall = 2.6, 1.0
    for x0, y0, x1, y1 in ((-hole - wall, -hole - wall, hole + wall, -hole), (-hole - wall, hole, hole + wall, hole + wall),
                           (-hole - wall, -hole, -hole, hole), (hole, -hole, hole + wall, hole)):
        F.box(x0, y0, 0.0, x1, y1, 0.6, verts, faces, uvs, *band(0, 2))
    # the hole: a black square just above the floor, and its walls going down out of sight
    F.quad([(-hole, -hole, 0.02), (hole, -hole, 0.02), (hole, hole, 0.02), (-hole, hole, 0.02)], verts, faces, uvs,
           [(0.55, 0.1), (0.95, 0.1), (0.95, 0.9), (0.55, 0.9)])
    folder = F.export(name, verts, faces, uvs)
    strip_texture(folder / f"{name}_basecolor.png", [(120, 148, 176), (4, 6, 10)], rng)
    F.save_material(folder, name, f"{name}_basecolor.png", rough=0.7)


def plastic_works(name):
    rng = random.Random(name)
    verts, faces, uvs = [], [], []
    shed = band(0, 3)
    F.box(-15, -9, 0, 15, 9, 9, verts, faces, uvs, *shed)
    for side in (-1, 1):  # a shallow pitched roof
        F.quad([(-15.5, side * 9.5, 9), (15.5, side * 9.5, 9), (15.5, 0, 11), (-15.5, 0, 11)][:: (1 if side < 0 else -1)], verts, faces, uvs,
               [(0.4, 0), (0.6, 0), (0.6, 1), (0.4, 1)])
    for x in (20.0, 26.0):  # silos
        Pd.limb(x, 4.0, 0.0, x, 4.0, 16.0, 2.4, 2.4, verts, faces, uvs, segs=12)
    # the fence and its gate on the road side (-Y)
    gate = band(2, 3)
    for x0, x1 in ((-30, -3), (3, 30)):
        F.box(x0, -18, 0, x1, -17.9, 2.4, verts, faces, uvs, *gate)
    for x in (-3.2, 3.0):
        F.box(x, -18.1, 0, x + 0.2, -17.8, 3.2, verts, faces, uvs, *gate)
    F.box(-3.2, -18.1, 3.0, 3.2, -17.8, 3.4, verts, faces, uvs, *gate)
    folder = F.export(name, verts, faces, uvs)
    strip_texture(folder / f"{name}_basecolor.png", [(196, 198, 200), (150, 152, 156), (80, 84, 88)], rng)
    F.save_material(folder, name, f"{name}_basecolor.png", rough=0.55, double=True)


def moon_rocks(name):
    rng = random.Random(name)
    verts, faces, uvs = [], [], []
    for _ in range(4):
        F.blob(rng, rng.uniform(-1.5, 1.5), rng.uniform(-1.5, 1.5), 0.1, rng.uniform(0.3, 0.9), verts, faces, uvs, 0.0, 1.0,
               rings=4, segs=7, squash=0.6)
    folder = F.export(name, verts, faces, uvs)
    strip_texture(folder / f"{name}_basecolor.png", [(178, 178, 176)], rng, noise=20)
    F.save_material(folder, name, f"{name}_basecolor.png", rough=0.35)  # paint: a little sheen


if __name__ == "__main__":
    import bpy  # noqa: F401
    F.OUT.mkdir(parents=True, exist_ok=True)
    headframe("Headframe")
    shaft_collar("ShaftCollar")
    plastic_works("PlasticWorks")
    moon_rocks("MoonRocks")
