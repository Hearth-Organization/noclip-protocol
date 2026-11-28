"""Level 19, the wiki's attic: a dank, dilapidated, cluttered maze of attic spaces, the ceilings triangular slopes that
taper to the floor, floorboards mixed with pink insulation, no natural light: only a warm, fire-like orange glow
shining up through some of the floorboards. The models it needs:

  Assets/Models/Attic/AtticSlope/      a 4 m run of sloping roof: boards on rafters, from the ceiling down to the floor
  Assets/Models/Attic/InsulationPatch/ a lumpy pink mat of loose insulation between the joists
  Assets/Models/Attic/GlowBoards/      a 2 x 1.2 m patch of floorboards with the orange glow coming up between them

usage: python3 Tools/Levels/make_attic.py      (bpy and Pillow)
Then make_attic_prefabs.py ASSETDB once the PC has processed them. Placed by Level0Layout BuildAttic (scene 11).
"""
import json
import math
import random
import sys
from pathlib import Path

from PIL import Image, ImageDraw, ImageFilter

sys.path.insert(0, str(Path(__file__).resolve().parent))
import make_fields as F  # noqa: E402

F.OUT = F.ROOT / "Assets" / "Models" / "Attic"


def boards_texture(path, rng, base=(92, 74, 56)):
    im = Image.new("RGB", (512, 256), base)
    d = ImageDraw.Draw(im)
    for y in range(0, 256, 32):
        d.line((0, y, 511, y), fill=(52, 40, 30), width=3)
        for _ in range(30):
            x = rng.randrange(512)
            d.line((x, y + 4, x + rng.randrange(20, 80), y + 4 + rng.randrange(-2, 3)), fill=(76 + rng.randrange(20), 60, 44), width=1)
    for _ in range(400):  # dust
        x, y = rng.randrange(512), rng.randrange(256)
        d.point((x, y), fill=(140, 128, 112))
    im.filter(ImageFilter.GaussianBlur(0.7)).save(path)


def slope(name):
    """Built along X (4 m), the wall at y = 0, the roof falling from z = 2.4 at the wall to the floor 1.6 m out; boards
    on both faces (u 0..1), rafters under it every 0.6 m."""
    rng = random.Random(name)
    verts, faces, uvs = [], [], []
    L, H, D = 4.0, 2.4, 1.6
    for side in (1, -1):
        p = [(-L / 2, 0.0, H), (L / 2, 0.0, H), (L / 2, D, 0.0), (-L / 2, D, 0.0)]
        uv = [(0, 0), (2, 0), (2, 1.4), (0, 1.4)]
        F.quad(p if side > 0 else p[::-1], verts, faces, uvs, uv if side > 0 else uv[::-1])
    x = -L / 2 + 0.3
    while x < L / 2:
        F.box(x - 0.04, 0.02, 0.0, x + 0.04, 0.12, H - 0.1, verts, faces, uvs, 0.0, 0.2)  # stud at the wall
        # the rafter: a thin box along the slope, as a skewed quad pair
        for dx in (-0.04, 0.04):
            F.quad([(x + dx, 0.0, H - 0.1), (x + dx, D - 0.1, 0.0), (x + dx, D - 0.2, 0.0), (x + dx, 0.0, H - 0.25)], verts, faces, uvs,
                   [(0, 0), (1, 0), (1, 0.1), (0, 0.1)])
        x += 0.6
    folder = F.export(name, verts, faces, uvs)
    boards_texture(folder / f"{name}_basecolor.png", rng, (78, 64, 50))
    F.save_material(folder, name, f"{name}_basecolor.png", rough=0.9, double=True)


def insulation(name):
    rng = random.Random(name)
    verts, faces, uvs = [], [], []
    for _ in range(9):
        F.blob(rng, rng.uniform(-0.8, 0.8), rng.uniform(-0.45, 0.45), 0.04, rng.uniform(0.25, 0.42), verts, faces, uvs, 0.0, 1.0,
               rings=4, segs=8, squash=0.35)
    folder = F.export(name, verts, faces, uvs)
    im = Image.new("RGB", (128, 128), (214, 128, 140))
    d = ImageDraw.Draw(im)
    for _ in range(900):
        x, y = rng.randrange(128), rng.randrange(128)
        v = rng.randrange(-30, 30)
        d.point((x, y), fill=(214 + v // 2, 128 + v, 140 + v))
    im.filter(ImageFilter.GaussianBlur(0.8)).save(folder / f"{name}_basecolor.png")
    F.save_material(folder, name, f"{name}_basecolor.png", rough=1.0)


def glow_boards(name):
    """Floorboards 1 cm proud of the floor with gaps; under them a plane that glows orange (the material's emissive
    map is black on the boards, orange in the gaps)."""
    rng = random.Random(name)
    verts, faces, uvs = [], [], []
    W, Dp = 2.0, 1.2
    F.quad([(-W / 2, -Dp / 2, 0.005), (W / 2, -Dp / 2, 0.005), (W / 2, Dp / 2, 0.005), (-W / 2, Dp / 2, 0.005)], verts, faces, uvs,
           [(0.5, 0.0), (1.0, 0.0), (1.0, 1.0), (0.5, 1.0)])  # the glow (u 0.5..1)
    y = -Dp / 2
    while y < Dp / 2 - 0.05:
        w = rng.uniform(0.13, 0.17)
        F.box(-W / 2, y, 0.012, W / 2, y + w, 0.03, verts, faces, uvs, 0.0, 0.48, tile=8.0)
        y += w + rng.uniform(0.012, 0.03)
    folder = F.export(name, verts, faces, uvs)
    base = Image.new("RGB", (512, 256))
    d = ImageDraw.Draw(base)
    boards = Image.new("RGB", (256, 256))
    boards_texture(folder / "tmp.png", rng, (70, 52, 38))
    boards = Image.open(folder / "tmp.png").resize((256, 256))
    (folder / "tmp.png").unlink()
    base.paste(boards, (0, 0))
    d.rectangle((256, 0, 511, 255), fill=(255, 140, 50))
    base.save(folder / f"{name}_basecolor.png")
    glow = Image.new("RGB", (512, 256), (0, 0, 0))
    ImageDraw.Draw(glow).rectangle((256, 0, 511, 255), fill=(255, 120, 35))
    glow.save(folder / f"{name}_emissive.png")
    F.save_material(folder, name, f"{name}_basecolor.png", rough=0.9, extra={
        "emissive.enable": True, "emissive.textureMap": f"{name}_emissive.png", "emissive.color": [1.0, 0.55, 0.2, 1.0],
        "emissive.intensity": 5.0})


if __name__ == "__main__":
    import bpy  # noqa: F401
    F.OUT.mkdir(parents=True, exist_ok=True)
    slope("AtticSlope")
    insulation("InsulationPatch")
    glow_boards("GlowBoards")
