"""Level 28, the wiki's "Final Virtue": windswept grassland under a permanent overcast with a faint blue glow; a safe
zone about 13.5 km across ringed by mountains, the black tar of the Living Abyss beyond them and in lakes between
the peaks; Stormstone Keep, a crumbling European castle near the middle; the Stormstone Circle of six weathered
rune stones about 1.6 km from it. The models it needs:

  Assets/Models/Virtue/StormstoneKeep/  a ruined castle: curtain walls round a court, corner towers, a great tower, a gate
  Assets/Models/Virtue/RuneStone/       a tall weathered standing stone with a carved rune
  Assets/Models/Virtue/BrokenStone/     a broken standing stone, its top lying beside it
  Assets/Models/Virtue/Mountain/        a rocky peak (about 220 m across, 140 m high) for the ring round the safe zone

usage: python3 Tools/Levels/make_virtue.py      (bpy and Pillow)
Then make_virtue_prefabs.py ASSETDB once the PC has processed them. Placed by Level0Layout BuildVirtue (scene 20).
"""
import math
import random
import sys
from pathlib import Path

from PIL import Image, ImageDraw, ImageFilter

sys.path.insert(0, str(Path(__file__).resolve().parent))
import make_fields as F  # noqa: E402
import make_paradise as Pd  # noqa: E402

F.OUT = F.ROOT / "Assets" / "Models" / "Virtue"


def stone_texture(path, rng, base=(120, 122, 124), rune=False):
    im = Image.new("RGB", (256, 256), base)
    d = ImageDraw.Draw(im)
    for _ in range(1400):
        x, y = rng.randrange(256), rng.randrange(256)
        g = rng.randrange(-28, 18)
        d.ellipse((x, y, x + rng.randrange(2, 9), y + rng.randrange(2, 6)), fill=tuple(max(0, c + g) for c in base))
    for _ in range(60):  # lichen
        x, y = rng.randrange(256), rng.randrange(256)
        d.ellipse((x, y, x + rng.randrange(4, 14), y + rng.randrange(3, 9)), fill=(110, 124, 90))
    if rune:
        cx, cy = 128, 110
        for _ in range(5):
            a = rng.random() * math.tau
            l = rng.randrange(18, 40)
            d.line((cx, cy, cx + math.cos(a) * l, cy + math.sin(a) * l), fill=(48, 50, 54), width=5)
        d.ellipse((cx - 8, cy - 8, cx + 8, cy + 8), outline=(48, 50, 54), width=4)
    im.filter(ImageFilter.GaussianBlur(0.7)).save(path)


def tower(x, y, r, h, verts, faces, uvs, broken, rng, segs=12):
    start = len(verts)
    rings = 4
    for k in range(rings + 1):
        z = h * k / rings
        for i in range(segs):
            a = math.tau * i / segs
            zz = z - (rng.uniform(0, h * 0.25) if (broken and k == rings and i % 3 == 0) else 0.0)
            verts.append((x + math.cos(a) * r, y + math.sin(a) * r, zz))
            uvs.append((i / segs, z / 6.0))
    for k in range(rings):
        for i in range(segs):
            p0 = start + k * segs + i
            p1 = start + k * segs + (i + 1) % segs
            faces.append((p0, p1, p1 + segs, p0 + segs))
            faces.append((p0 + segs, p1 + segs, p1, p0))  # inside too: the towers are open shells
    # crenellations
    for i in range(0, segs, 2):
        a = math.tau * (i + 0.5) / segs
        F.box(x + math.cos(a) * r - 0.5, y + math.sin(a) * r - 0.5, h, x + math.cos(a) * r + 0.5, y + math.sin(a) * r + 0.5, h + 1.2,
              verts, faces, uvs, 0.0, 1.0, tile=6.0)


def keep(name):
    rng = random.Random(name)
    verts, faces, uvs = [], [], []
    S, T, H = 22.0, 2.0, 10.0  # half size, wall thickness, wall height
    # curtain walls, the gate in the south (-Y) wall, a breach in the east one
    for (x0, y0, x1, y1) in ((-S, S - T, S, S), (-S, -S, -S + T, S), (-S, -S, -3.0, -S + T), (3.0, -S, S, -S + T)):
        F.box(x0, y0, 0.0, x1, y1, H, verts, faces, uvs, 0.0, 1.0, tile=6.0)
    F.box(S - T, -S, 0.0, S, 2.0, H, verts, faces, uvs, 0.0, 1.0, tile=6.0)
    F.box(S - T, 8.0, 0.0, S, S, H, verts, faces, uvs, 0.0, 1.0, tile=6.0)
    F.box(S - T, 2.0, 0.0, S, 8.0, 3.0, verts, faces, uvs, 0.0, 1.0, tile=6.0)  # the breach's rubble line
    F.box(-3.0, -S, H - 3.0, 3.0, -S + T, H, verts, faces, uvs, 0.0, 1.0, tile=6.0)  # over the gate
    for sx in (-1, 1):
        for sy in (-1, 1):
            tower(sx * S, sy * S, 4.0, 15.0, verts, faces, uvs, broken=(sx > 0 and sy > 0), rng=rng)
    # the great tower in the north of the court, a door in its south face
    gx0, gy0, gx1, gy1 = -8.0, 4.0, 8.0, 16.0
    for (x0, y0, x1, y1) in ((gx0, gy1 - 1.5, gx1, gy1), (gx0, gy0, gx0 + 1.5, gy1), (gx1 - 1.5, gy0, gx1, gy1),
                             (gx0, gy0, -1.2, gy0 + 1.5), (1.2, gy0, gx1, gy0 + 1.5)):
        F.box(x0, y0, 0.0, x1, y1, 24.0, verts, faces, uvs, 0.0, 1.0, tile=6.0)
    F.box(-1.2, gy0, 3.0, 1.2, gy0 + 1.5, 24.0, verts, faces, uvs, 0.0, 1.0, tile=6.0)
    F.box(gx0, gy0, 23.5, gx1, gy1, 24.0, verts, faces, uvs, 0.0, 1.0, tile=6.0)  # its roof
    # fallen stones in the court
    for _ in range(12):
        F.blob(rng, rng.uniform(-18, 18), rng.uniform(-18, 0), 0.3, rng.uniform(0.5, 1.2), verts, faces, uvs, 0.0, 1.0, rings=3, segs=6,
               squash=0.6)
    folder = F.export(name, verts, faces, uvs)
    stone_texture(folder / f"{name}_basecolor.png", rng, (112, 110, 106))
    F.save_material(folder, name, f"{name}_basecolor.png", rough=0.9, double=True)


def standing_stone(name, broken):
    rng = random.Random(name)
    verts, faces, uvs = [], [], []
    h = 2.2 if broken else 4.2
    rows, segs = 6, 8
    start = len(verts)
    for k in range(rows + 1):
        z = h * k / rows
        for i in range(segs):
            a = math.tau * i / segs
            w = 0.8 * (1.0 - 0.25 * k / rows) * (1.0 + rng.uniform(-0.08, 0.08))
            d = 0.45 * (1.0 - 0.2 * k / rows)
            zz = z + (rng.uniform(-0.4, 0.1) if (broken and k == rows) else 0.0)
            verts.append((math.cos(a) * w, math.sin(a) * d, zz))
            uvs.append((i / segs, z / h))
    for k in range(rows):
        for i in range(segs):
            p0 = start + k * segs + i
            p1 = start + k * segs + (i + 1) % segs
            faces.append((p0, p1, p1 + segs, p0 + segs))
    top = len(verts)
    verts.append((0.0, 0.0, h + (0.0 if broken else 0.25)))
    uvs.append((0.5, 1.0))
    for i in range(segs):
        faces.append((start + rows * segs + i, start + rows * segs + (i + 1) % segs, top))
    if broken:  # the top lying in the grass
        Pd.limb(1.2, 0.4, 0.4, 3.0, 1.0, 0.35, 0.55, 0.45, verts, faces, uvs, segs=8)
    folder = F.export(name, verts, faces, uvs)
    stone_texture(folder / f"{name}_basecolor.png", rng, (128, 130, 132), rune=True)
    F.save_material(folder, name, f"{name}_basecolor.png", rough=0.9)


def mountain(name):
    rng = random.Random(name)
    verts, faces, uvs = [], [], []
    R, H = 110.0, 140.0
    rings, segs = 12, 24
    start = len(verts)
    for k in range(rings + 1):
        t = k / rings
        for i in range(segs):
            a = math.tau * i / segs
            r = R * (1.0 - t) ** 1.2 * (1.0 + rng.uniform(-0.18, 0.18) * (1 - t))
            z = H * t + (rng.uniform(-6, 6) if 0 < k < rings else 0.0)
            verts.append((math.cos(a) * max(r, 2.0), math.sin(a) * max(r, 2.0) * 0.8, z - 2.0))
            uvs.append((4.0 * i / segs, 4.0 * t))
    for k in range(rings):
        for i in range(segs):
            p0 = start + k * segs + i
            p1 = start + k * segs + (i + 1) % segs
            faces.append((p0, p1, p1 + segs, p0 + segs))
    folder = F.export(name, verts, faces, uvs)
    im = Image.new("RGB", (256, 256), (74, 76, 80))
    d = ImageDraw.Draw(im)
    for _ in range(1800):
        x, y = rng.randrange(256), rng.randrange(256)
        g = rng.randrange(-20, 20)
        d.point((x, y), fill=(74 + g, 76 + g, 80 + g))
    for y in range(0, 60):  # snow and pale rock toward the top (v near 1 = top; v tiles 4x: top strip)
        d.line((0, y, 255, y), fill=(150, 154, 160))
    im.filter(ImageFilter.GaussianBlur(1.0)).save(folder / f"{name}_basecolor.png")
    F.save_material(folder, name, f"{name}_basecolor.png", rough=0.95)


if __name__ == "__main__":
    import bpy  # noqa: F401
    F.OUT.mkdir(parents=True, exist_ok=True)
    keep("StormstoneKeep")
    standing_stone("RuneStone", False)
    standing_stone("BrokenStone", True)
    mountain("Mountain")
