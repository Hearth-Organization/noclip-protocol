"""Level 27, the wiki's "Bunker Springs": a small enclosed limestone cave round a warm, clear spring pool fed by two
little waterfalls from openings in the walls; a pile of rocks rises from the water toward the way out. The models:

  Assets/Models/Springs/SpringFall/   a little waterfall: a limestone lip in the wall, a ribbon of water to the pool
  Assets/Models/Springs/RockPile/     a heap of pale rocks rising from the water (the path to the exit)

usage: python3 Tools/Levels/make_springs.py      (bpy and Pillow)
Then make_springs_prefabs.py ASSETDB once the PC has processed them. Placed by Level0Layout BuildSprings (scene 19).
"""
import math
import random
import sys
from pathlib import Path

from PIL import Image, ImageDraw, ImageFilter

sys.path.insert(0, str(Path(__file__).resolve().parent))
import make_fields as F  # noqa: E402

F.OUT = F.ROOT / "Assets" / "Models" / "Springs"


def texture(path, rng):
    """u 0..0.5 limestone, 0.5..1 water (pale, streaked)."""
    im = Image.new("RGB", (256, 256), (196, 188, 168))
    d = ImageDraw.Draw(im)
    for _ in range(500):
        x, y = rng.randrange(128), rng.randrange(256)
        g = rng.randrange(-30, 20)
        d.ellipse((x, y, x + rng.randrange(3, 10), y + rng.randrange(2, 6)), fill=(196 + g, 188 + g, 168 + g))
    for x in range(128, 256):
        for y in range(0, 256, 2):
            v = 190 + int(50 * math.sin(x * 0.4 + y * 0.07) * math.sin(y * 0.3))
            d.line((x, y, x, y + 1), fill=(v - 30, v - 5, min(255, v + 20)))
    im.filter(ImageFilter.GaussianBlur(0.8)).save(path)


def spring_fall(name):
    rng = random.Random(name)
    verts, faces, uvs = [], [], []
    # the lip: a lumpy shelf of rock jutting from the wall (the wall at y = 0, the room toward -Y) at 2.6 m
    for _ in range(5):
        F.blob(rng, rng.uniform(-0.8, 0.8), -0.3, 2.6 + rng.uniform(-0.2, 0.3), rng.uniform(0.35, 0.6), verts, faces, uvs, 0.02, 0.48,
               rings=4, segs=7, squash=0.7)
    # the ribbon of water, both faces, bowing out as it falls
    for side in (1, -1):
        start = len(verts)
        rows = 8
        for k in range(rows + 1):
            t = k / rows
            z = 2.6 * (1 - t)
            y = -0.55 - 0.5 * math.sin(math.pi * t * 0.6)
            for i in range(3):
                x = (-0.35 + 0.35 * i) * (1 + 0.3 * t)
                verts.append((x, y, z))
                uvs.append((0.52 + 0.46 * i / 2, 2.0 * t))
        for k in range(rows):
            for i in range(2):
                a = start + k * 3 + i
                f = (a, a + 1, a + 4, a + 3)
                faces.append(f if side > 0 else f[::-1])
    for _ in range(4):  # foam where it lands
        F.blob(rng, rng.uniform(-0.5, 0.5), -1.0 - rng.uniform(0, 0.5), 0.05, rng.uniform(0.25, 0.45), verts, faces, uvs, 0.55, 0.95,
               rings=3, segs=6, squash=0.3)
    folder = F.export(name, verts, faces, uvs)
    texture(folder / f"{name}_basecolor.png", rng)
    F.save_material(folder, name, f"{name}_basecolor.png", rough=0.3, double=True)


def rock_pile(name):
    rng = random.Random(name)
    verts, faces, uvs = [], [], []
    for k in range(12):
        t = k / 11
        F.blob(rng, rng.uniform(-0.7, 0.7), -1.6 + 3.2 * t, -0.2 + 0.9 * t + rng.uniform(0, 0.2), rng.uniform(0.4, 0.7), verts, faces, uvs,
               0.02, 0.48, rings=4, segs=7, squash=0.6)
    folder = F.export(name, verts, faces, uvs)
    texture(folder / f"{name}_basecolor.png", rng)
    F.save_material(folder, name, f"{name}_basecolor.png", rough=0.8)


if __name__ == "__main__":
    import bpy  # noqa: F401
    F.OUT.mkdir(parents=True, exist_ok=True)
    spring_fall("SpringFall")
    rock_pile("RockPile")
