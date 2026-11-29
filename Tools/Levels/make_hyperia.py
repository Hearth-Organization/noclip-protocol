"""Level 29, the wiki's "Hyperian" island: forests, plains and hills, vivid with unique flowers and tall thick trees with
red trunks and white leaves; small towns of wooden buildings between the mountains, ringed by crop fields and
scattered huts; watchtowers on the hills; a pale pink sky and an everlasting sun. The models it needs:

  Assets/Models/Hyperia/RedTree/      a tall thick tree, red trunk, white leaves
  Assets/Models/Hyperia/FlowerPatch/  an 8 m square of bright flowers in many colours
  Assets/Models/Hyperia/WoodHouse/    a two-storey wooden town house with a gable roof and a door
  Assets/Models/Hyperia/WoodHut/      a small wooden hut
  Assets/Models/Hyperia/Watchtower/   a wooden watchtower: four posts, a railed platform, a roof

usage: python3 Tools/Levels/make_hyperia.py      (bpy and Pillow)
Then make_hyperia_prefabs.py ASSETDB once the PC has processed them. Placed by Level0Layout BuildHyperia (scene 21).
"""
import math
import random
import sys
from pathlib import Path

from PIL import Image, ImageDraw, ImageFilter

sys.path.insert(0, str(Path(__file__).resolve().parent))
import make_fields as F  # noqa: E402
import make_paradise as Pd  # noqa: E402

F.OUT = F.ROOT / "Assets" / "Models" / "Hyperia"


def red_tree(name):
    rng = random.Random(name)
    verts, faces, uvs = [], [], []
    H = 16.0
    Pd.limb(0, 0, -0.3, 0, 0, H * 0.6, 0.75, 0.45, verts, faces, uvs, segs=10)
    for i in range(6):
        a = math.tau * i / 6 + rng.uniform(-0.3, 0.3)
        z0 = H * rng.uniform(0.4, 0.6)
        x1, y1, z1 = math.cos(a) * 3.0, math.sin(a) * 3.0, z0 + rng.uniform(2.5, 4.0)
        Pd.limb(0, 0, z0, x1, y1, z1, 0.3, 0.12, verts, faces, uvs, segs=6)
        F.blob(rng, x1, y1, z1 + 1.0, rng.uniform(2.4, 3.2), verts, faces, uvs, 0.52, 1.0, rings=5, segs=8, squash=0.8)
    F.blob(rng, 0, 0, H * 0.85, 4.0, verts, faces, uvs, 0.52, 1.0, rings=6, segs=10, squash=0.8)
    folder = F.export(name, verts, faces, uvs)
    im = Image.new("RGB", (512, 256))
    d = ImageDraw.Draw(im)
    d.rectangle((0, 0, 255, 255), fill=(150, 36, 30))
    for _ in range(260):
        x = rng.randrange(256)
        d.line((x, 0, x + rng.randrange(-5, 5), 255), fill=(110 + rng.randrange(30), 24, 22), width=2)
    d.rectangle((256, 0, 511, 255), fill=(232, 232, 226))
    for _ in range(2400):
        x, y = 256 + rng.randrange(256), rng.randrange(256)
        g = rng.randrange(30)
        d.ellipse((x, y, x + 6, y + 4), fill=(210 + g // 2, 212 + g // 2, 206 + g // 2))
    im.filter(ImageFilter.GaussianBlur(0.6)).save(folder / f"{name}_basecolor.png")
    F.save_material(folder, name, f"{name}_basecolor.png", rough=0.8)


def flower_patch(name):
    """Stems with a little coloured head each; the head's colour comes from its u band (eight colours)."""
    rng = random.Random(name)
    verts, faces, uvs = [], [], []
    colours = [(230, 40, 60), (250, 200, 40), (120, 70, 220), (250, 120, 200), (60, 150, 240), (255, 150, 40), (250, 250, 250), (200, 40, 160)]
    n = len(colours)
    for _ in range(int(9 * 64)):
        x, y = (rng.random() - 0.5) * 8.0, (rng.random() - 0.5) * 8.0
        h = rng.uniform(0.2, 0.5)
        a = rng.random() * math.pi
        w = 0.01
        start = len(verts)
        verts += [(x - math.cos(a) * w, y - math.sin(a) * w, 0), (x + math.cos(a) * w, y + math.sin(a) * w, 0),
                  (x + math.cos(a) * w, y + math.sin(a) * w, h), (x - math.cos(a) * w, y - math.sin(a) * w, h)]
        uvs += [(0.0, 0.0), (0.05, 0.0), (0.05, 0.5), (0.0, 0.5)]
        faces.append((start, start + 1, start + 2, start + 3))
        # the head: a small flat star of four petals (two crossed quads)
        k = rng.randrange(n)
        u0, u1 = (k + 0.2) / n, (k + 0.8) / n
        r = rng.uniform(0.04, 0.08)
        for b in (0.0, math.pi / 2):
            s = len(verts)
            ca, sa = math.cos(a + b) * r, math.sin(a + b) * r
            verts += [(x - ca, y - sa, h), (x - sa * 0.3, y + ca * 0.3, h + 0.01), (x + ca, y + sa, h), (x + sa * 0.3, y - ca * 0.3, h + 0.01)]
            uvs += [(u0, 0.6), (u1, 0.6), (u1, 0.95), (u0, 0.95)]
            faces.append((s, s + 1, s + 2, s + 3))
    folder = F.export(name, verts, faces, uvs)
    im = Image.new("RGB", (64 * n, 64), (60, 120, 40))
    d = ImageDraw.Draw(im)
    for i, c in enumerate(colours):
        d.rectangle((i * 64, 36, i * 64 + 63, 63), fill=c)
    d.rectangle((0, 0, 4, 34), fill=(60, 120, 40))
    im.save(folder / f"{name}_basecolor.png")
    F.save_material(folder, name, f"{name}_basecolor.png", rough=0.6, double=True)


def planks(path, rng, base):
    im = Image.new("RGB", (1024, 512), base)
    d = ImageDraw.Draw(im)
    for x in range(0, 512, 22):
        d.line((x, 0, x, 511), fill=tuple(max(0, c - 40) for c in base), width=2)
        for _ in range(6):
            y = rng.randrange(512)
            d.line((x + 3, y, x + 18, y + rng.randrange(-2, 3)), fill=tuple(max(0, c - 15) for c in base), width=1)
    d.rectangle((512, 0, 767, 511), fill=(70, 52, 40))  # roof shingles
    for y in range(0, 512, 16):
        d.line((512, y, 767, y), fill=(52, 38, 30), width=3)
    d.rectangle((768, 0, 1023, 511), fill=(90, 64, 42))  # dark wood (doors, posts)
    im.filter(ImageFilter.GaussianBlur(0.5)).save(path)


def wood_house(name, w, l, wall, ridge, door):
    rng = random.Random(name)
    F.barn(name, w, l, wall, ridge, door)  # walls, gable ends with a door gap, a roof: the barn's shape
    folder = F.OUT / name
    planks(folder / f"{name}_basecolor.png", rng, (172, 128, 84))


def watchtower(name):
    rng = random.Random(name)
    verts, faces, uvs = [], [], []
    S, H = 1.6, 8.0
    dark = (0.76, 1.0)
    for sx in (-1, 1):
        for sy in (-1, 1):
            Pd.limb(sx * S * 1.3, sy * S * 1.3, 0.0, sx * S, sy * S, H + 2.5, 0.14, 0.12, verts, faces, uvs, segs=5)
    for z in (2.5, 5.0):  # braces
        F.box(-S * 1.25, -S * 1.25, z, S * 1.25, -S * 1.15, z + 0.15, verts, faces, uvs, *dark)
        F.box(-S * 1.25, S * 1.15, z, S * 1.25, S * 1.25, z + 0.15, verts, faces, uvs, *dark)
    F.box(-S - 0.4, -S - 0.4, H, S + 0.4, S + 0.4, H + 0.2, verts, faces, uvs, 0.0, 0.5)  # platform
    for sx in (-1, 1):  # rails
        F.box(sx * (S + 0.35) - 0.05, -S - 0.4, H + 0.9, sx * (S + 0.35) + 0.05, S + 0.4, H + 1.0, verts, faces, uvs, *dark)
        F.box(-S - 0.4, sx * (S + 0.35) - 0.05, H + 0.9, S + 0.4, sx * (S + 0.35) + 0.05, H + 1.0, verts, faces, uvs, *dark)
    for side in (-1, 1):  # a little pitched roof
        a, b = (-S - 0.7, side * (S + 0.7), H + 2.5), (S + 0.7, side * (S + 0.7), H + 2.5)
        c, d = (S + 0.7, 0.0, H + 3.6), (-S - 0.7, 0.0, H + 3.6)
        p = [a, b, c, d]
        F.quad(p if side < 0 else p[::-1], verts, faces, uvs, [(0.5, 0), (0.75, 0), (0.75, 1), (0.5, 1)])
        F.quad(p[::-1] if side < 0 else p, verts, faces, uvs, [(0.5, 1), (0.75, 1), (0.75, 0), (0.5, 0)])
    # a ladder up one side
    Pd.limb(-0.4, -S * 1.3, 0.0, -0.4, -S - 0.4, H, 0.05, 0.05, verts, faces, uvs, segs=4)
    Pd.limb(0.4, -S * 1.3, 0.0, 0.4, -S - 0.4, H, 0.05, 0.05, verts, faces, uvs, segs=4)
    folder = F.export(name, verts, faces, uvs)
    planks(folder / f"{name}_basecolor.png", rng, (160, 118, 78))
    F.save_material(folder, name, f"{name}_basecolor.png", rough=0.85, double=True)


if __name__ == "__main__":
    import bpy  # noqa: F401
    F.OUT.mkdir(parents=True, exist_ok=True)
    red_tree("RedTree")
    flower_patch("FlowerPatch")
    wood_house("WoodHouse", 7.0, 9.0, 5.4, 8.2, 1.4)
    wood_house("WoodHut", 3.2, 3.6, 2.4, 3.4, 1.0)
    watchtower("Watchtower")
