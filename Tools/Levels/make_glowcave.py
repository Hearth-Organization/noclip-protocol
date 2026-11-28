"""Level 23, the wiki's "Petrified Garden": below its lightless forest, glow rooms: big damp caverns like underground
forests, lit by bioluminescent growths in many colours, glowing fungi and bushes, and deep in them overgrown ruins
of famous buildings (columns, broken walls) with pottery lying about. The models it needs:

  Assets/Models/GlowCave/GlowFungusBlue/   a cluster of mushrooms whose caps glow blue-green
  Assets/Models/GlowCave/GlowFungusPink/   the same, glowing pink-violet
  Assets/Models/GlowCave/GlowBush/         a bush whose leaves glow a soft green
  Assets/Models/GlowCave/RuinColumn/       a broken fluted column on its base, moss on it
  Assets/Models/GlowCave/Pottery/          a few amphorae and bowls, one tipped over

usage: python3 Tools/Levels/make_glowcave.py      (bpy and Pillow)
Then make_glowcave_prefabs.py ASSETDB once the PC has processed them. Placed by Level0Layout BuildGlowCave (scene 15).
"""
import math
import random
import sys
from pathlib import Path

from PIL import Image, ImageDraw, ImageFilter

sys.path.insert(0, str(Path(__file__).resolve().parent))
import make_fields as F  # noqa: E402
import make_paradise as Pd  # noqa: E402

F.OUT = F.ROOT / "Assets" / "Models" / "GlowCave"


def two_tone(path, stem, glow, rng):
    im = Image.new("RGB", (256, 128), stem)
    d = ImageDraw.Draw(im)
    for _ in range(300):
        x, y = rng.randrange(128), rng.randrange(128)
        d.point((x, y), fill=tuple(max(0, c - 20) for c in stem))
    d.rectangle((128, 0, 255, 127), fill=glow)
    for _ in range(200):
        x, y = 128 + rng.randrange(128), rng.randrange(128)
        d.ellipse((x, y, x + 3, y + 3), fill=tuple(min(255, c + 40) for c in glow))
    im.save(path)
    em = Image.new("RGB", (256, 128), (0, 0, 0))
    ImageDraw.Draw(em).rectangle((128, 0, 255, 127), fill=glow)
    em.save(str(path).replace("_basecolor", "_emissive"))


def emissive_material(folder, name, rough, intensity, colour):
    F.save_material(folder, name, f"{name}_basecolor.png", rough=rough, double=True, extra={
        "emissive.enable": True, "emissive.textureMap": f"{name}_emissive.png", "emissive.color": colour + [1.0],
        "emissive.intensity": intensity})


def cap(rng, x, y, z, r, verts, faces, uvs):
    """A mushroom cap: a flattened dome (u 0.5..1, the glowing half)."""
    F.blob(rng, x, y, z, r, verts, faces, uvs, 0.52, 0.98, rings=4, segs=8, squash=0.45)


def fungus(name, glow):
    rng = random.Random(name)
    verts, faces, uvs = [], [], []
    for _ in range(9):
        x, y = rng.uniform(-0.5, 0.5), rng.uniform(-0.5, 0.5)
        hgt = rng.uniform(0.12, 0.6)
        r = hgt * rng.uniform(0.35, 0.6)
        Pd.limb(x, y, 0.0, x + rng.uniform(-0.04, 0.04), y + rng.uniform(-0.04, 0.04), hgt, r * 0.22, r * 0.18, verts, faces, uvs, segs=5)
        cap(rng, x, y, hgt, r, verts, faces, uvs)
    folder = F.export(name, verts, faces, uvs)
    two_tone(folder / f"{name}_basecolor.png", (200, 192, 170), glow, rng)
    emissive_material(folder, name, 0.5, 3.0, [c / 255.0 for c in glow])


def glow_bush(name, glow):
    rng = random.Random(name)
    verts, faces, uvs = [], [], []
    for _ in range(6):
        F.blob(rng, rng.uniform(-0.6, 0.6), rng.uniform(-0.6, 0.6), rng.uniform(0.4, 0.9), rng.uniform(0.4, 0.7), verts, faces, uvs,
               0.52, 0.98, rings=4, segs=7, squash=0.85)
    folder = F.export(name, verts, faces, uvs)
    two_tone(folder / f"{name}_basecolor.png", (40, 50, 34), glow, rng)
    emissive_material(folder, name, 0.6, 3.5, [c / 255.0 for c in glow])


def ruin_column(name):
    """A fluted column broken off at about 3 m on a square base, a fallen drum beside it; u 0..0.7 stone, 0.7..1 moss."""
    rng = random.Random(name)
    verts, faces, uvs = [], [], []
    F.box(-0.7, -0.7, 0.0, 0.7, 0.7, 0.35, verts, faces, uvs, 0.0, 0.68)
    segs, rings, top = 16, 6, 3.1
    start = len(verts)
    for k in range(rings + 1):
        z = 0.35 + (top - 0.35) * k / rings
        for i in range(segs):
            a = math.tau * i / segs
            r = 0.45 * (1.0 - 0.06 * k / rings) * (0.93 if i % 2 else 1.0)  # fluting
            jag = rng.uniform(-0.35, 0.2) if k == rings else 0.0
            verts.append((math.cos(a) * r, math.sin(a) * r, z + jag))
            uvs.append((0.68 * i / segs, z / 3.0))
    for k in range(rings):
        for i in range(segs):
            p0 = start + k * segs + i
            p1 = start + k * segs + (i + 1) % segs
            faces.append((p0, p1, p1 + segs, p0 + segs))
    # moss creeping up the base and the column's foot
    for _ in range(6):
        a = rng.random() * math.tau
        F.blob(rng, math.cos(a) * 0.55, math.sin(a) * 0.55, rng.uniform(0.2, 0.9), rng.uniform(0.18, 0.3), verts, faces, uvs, 0.72, 0.98,
               rings=3, segs=6, squash=0.6)
    # a fallen drum
    Pd.limb(1.0, -0.4, 0.42, 2.0, 0.2, 0.42, 0.42, 0.42, verts, faces, uvs, segs=12)
    folder = F.export(name, verts, faces, uvs)
    im = Image.new("RGB", (512, 256), (176, 168, 150))
    d = ImageDraw.Draw(im)
    for _ in range(900):
        x, y = rng.randrange(358), rng.randrange(256)
        g = rng.randrange(-25, 15)
        d.point((x, y), fill=(176 + g, 168 + g, 150 + g))
    for _ in range(40):  # faded graffiti scratches
        x, y = rng.randrange(340), rng.randrange(240)
        d.line((x, y, x + rng.randrange(4, 14), y + rng.randrange(-3, 3)), fill=(120, 110, 96))
    d.rectangle((358, 0, 511, 255), fill=(52, 82, 40))
    im.filter(ImageFilter.GaussianBlur(0.6)).save(folder / f"{name}_basecolor.png")
    F.save_material(folder, name, f"{name}_basecolor.png", rough=0.85)


def pottery(name):
    rng = random.Random(name)
    verts, faces, uvs = [], [], []

    def vessel(x, y, height, belly, neck, tipped):
        segs, rings = 12, 8
        start = len(verts)
        for k in range(rings + 1):
            t = k / rings
            r = neck + (belly - neck) * math.sin(math.pi * min(1.0, t * 1.15)) if t < 0.85 else neck * (1.0 + (t - 0.85) * 2.0)
            for i in range(segs):
                a = math.tau * i / segs
                px, py, pz = math.cos(a) * r, math.sin(a) * r, height * t
                if tipped:
                    px, py, pz = pz - height * 0.5, py, px + belly
                verts.append((x + px, y + py, pz))
                uvs.append((i / segs, t))
        for k in range(rings):
            for i in range(segs):
                p0 = start + k * segs + i
                p1 = start + k * segs + (i + 1) % segs
                faces.append((p0, p1, p1 + segs, p0 + segs))

    vessel(0.0, 0.0, 0.7, 0.22, 0.07, False)
    vessel(0.45, 0.2, 0.5, 0.17, 0.06, False)
    vessel(-0.2, 0.55, 0.6, 0.2, 0.07, True)
    vessel(0.3, -0.45, 0.16, 0.2, 0.18, False)  # a bowl
    folder = F.export(name, verts, faces, uvs)
    im = Image.new("RGB", (128, 128), (150, 86, 52))
    d = ImageDraw.Draw(im)
    for y in range(20, 128, 26):
        d.line((0, y, 127, y), fill=(40, 30, 24), width=3)
    im.save(folder / f"{name}_basecolor.png")
    F.save_material(folder, name, f"{name}_basecolor.png", rough=0.75, double=True)


if __name__ == "__main__":
    import bpy  # noqa: F401
    F.OUT.mkdir(parents=True, exist_ok=True)
    fungus("GlowFungusBlue", (40, 220, 210))
    fungus("GlowFungusPink", (230, 70, 210))
    glow_bush("GlowBush", (90, 230, 110))
    ruin_column("RuinColumn")
    pottery("Pottery")
