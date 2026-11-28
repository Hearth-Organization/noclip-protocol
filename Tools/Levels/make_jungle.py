"""Level 16, the wiki's "Altered Topography" in its rainforest phase: a heavy rainforest, dense plant life, a fixed
dawn in persistent fog, much of it in shade; one tree covered in sand is the way out. The models it needs:

  Assets/Models/Jungle/FernPatch/    an 8 m square of ferns and low leaves over the forest floor
  Assets/Models/Jungle/JungleTree/   a tall rainforest tree: buttress roots, a straight trunk, a wide high canopy, vines
  Assets/Models/Jungle/JungleBush/   a big leafy understorey bush
  Assets/Models/Jungle/SandTree/     the tree covered in sand (the exit), the same tree crusted pale yellow

usage: python3 Tools/Levels/make_jungle.py      (bpy and Pillow)
Then make_jungle_prefabs.py ASSETDB once the PC has processed them. Placed by Level0Layout BuildJungle (scene 8).
"""
import math
import random
import sys
from pathlib import Path

from PIL import Image, ImageDraw, ImageFilter

sys.path.insert(0, str(Path(__file__).resolve().parent))
import make_fields as F  # noqa: E402
import make_paradise as Pd  # noqa: E402  (limb)

F.OUT = F.ROOT / "Assets" / "Models" / "Jungle"
PATCH = 8.0


def leaf_texture(path, bark, leaf, rng):
    im = Image.new("RGB", (512, 256))
    d = ImageDraw.Draw(im)
    d.rectangle((0, 0, 255, 255), fill=bark)
    for _ in range(260):
        x = rng.randrange(256)
        d.line((x, 0, x + rng.randrange(-4, 4), 255), fill=tuple(max(0, c - 18 - rng.randrange(14)) for c in bark), width=2)
    d.rectangle((256, 0, 511, 255), fill=leaf)
    for _ in range(2600):
        x, y = 256 + rng.randrange(256), rng.randrange(256)
        g = rng.randrange(36) - 12
        d.ellipse((x, y, x + 7, y + 4), fill=(max(0, leaf[0] + g // 2), max(0, leaf[1] + g), max(0, leaf[2] + g // 2)))
    im.filter(ImageFilter.GaussianBlur(0.6)).save(path)


def frond(rng, x, y, a, length, lift, verts, faces, uvs, width=0.16):
    """A fern frond: a strip arching up and out then drooping, wide in the middle."""
    start = len(verts)
    segs = 6
    for s in range(segs + 1):
        t = s / segs
        r = length * t
        z = lift * math.sin(math.pi * t * 0.8) * (1 - 0.3 * t)
        w = width * math.sin(math.pi * min(1.0, t * 1.1 + 0.05))
        cx, cy = x + math.cos(a) * r, y + math.sin(a) * r
        px, py = -math.sin(a) * w, math.cos(a) * w
        verts += [(cx - px, cy - py, z), (cx + px, cy + py, z + 0.02)]
        uvs += [(0.52, t), (0.98, t)]
    for s in range(segs):
        i = start + s * 2
        faces.append((i, i + 1, i + 3, i + 2))


def fern_patch(name, per_m2):
    rng = random.Random(name)
    verts, faces, uvs = [], [], []
    for _ in range(int(per_m2 * PATCH * PATCH)):
        x, y = (rng.random() - 0.5) * PATCH, (rng.random() - 0.5) * PATCH
        size = rng.uniform(0.5, 1.2)
        for k in range(6):
            frond(rng, x, y, math.tau * k / 6 + rng.uniform(-0.3, 0.3), size * rng.uniform(0.8, 1.1), size * 0.55, verts, faces, uvs)
    folder = F.export(name, verts, faces, uvs)
    leaf_texture(folder / f"{name}_basecolor.png", (60, 46, 30), (40, 78, 30), rng)
    F.save_material(folder, name, f"{name}_basecolor.png", rough=0.55, double=True)


def jungle_tree(name, height, seed, bark, leaf):
    rng = random.Random(seed)
    verts, faces, uvs = [], [], []
    Pd.limb(0, 0, -0.3, 0, 0, height * 0.8, 0.55, 0.3, verts, faces, uvs, segs=10)
    for k in range(5):  # buttress roots: flat fins flaring out at the foot
        a = math.tau * k / 5 + rng.uniform(-0.2, 0.2)
        out = rng.uniform(1.3, 2.0)
        Pd.limb(math.cos(a) * 0.3, math.sin(a) * 0.3, 1.8, math.cos(a) * out, math.sin(a) * out, -0.1, 0.18, 0.08, verts, faces, uvs, segs=5)
    # The crown: big boughs near the top spreading wide, each carrying a broad flat mass of leaves.
    for k in range(6):
        a = math.tau * k / 6 + rng.uniform(-0.3, 0.3)
        z0 = height * rng.uniform(0.62, 0.78)
        out = rng.uniform(3.0, 5.0)
        x1, y1, z1 = math.cos(a) * out, math.sin(a) * out, z0 + rng.uniform(1.5, 3.0)
        Pd.limb(0, 0, z0, x1, y1, z1, 0.22, 0.09, verts, faces, uvs, segs=6)
        F.blob(rng, x1, y1, z1 + 0.6, rng.uniform(2.2, 3.0), verts, faces, uvs, 0.52, 1.0, rings=5, segs=8, squash=0.45)
        # a vine hanging from the bough
        if rng.random() < 0.6:
            vx, vy = x1 * 0.7, y1 * 0.7
            Pd.limb(vx, vy, z1 - 0.3, vx + rng.uniform(-0.3, 0.3), vy + rng.uniform(-0.3, 0.3), rng.uniform(1.0, 4.0), 0.03, 0.02,
                    verts, faces, uvs, segs=3)
    F.blob(rng, 0, 0, height + 0.8, 3.2, verts, faces, uvs, 0.52, 1.0, rings=5, segs=9, squash=0.4)
    folder = F.export(name, verts, faces, uvs)
    leaf_texture(folder / f"{name}_basecolor.png", bark, leaf, rng)
    F.save_material(folder, name, f"{name}_basecolor.png", rough=0.75)


def bush(name, seed):
    rng = random.Random(seed)
    verts, faces, uvs = [], [], []
    for _ in range(5):
        F.blob(rng, rng.uniform(-0.8, 0.8), rng.uniform(-0.8, 0.8), rng.uniform(0.6, 1.1), rng.uniform(0.7, 1.1), verts, faces, uvs,
               0.52, 1.0, rings=5, segs=8, squash=0.8)
    for k in range(10):  # big leaves sticking out
        frond(rng, 0, 0, math.tau * k / 10, rng.uniform(1.2, 1.8), 1.2, verts, faces, uvs, width=0.3)
    folder = F.export(name, verts, faces, uvs)
    leaf_texture(folder / f"{name}_basecolor.png", (58, 44, 30), (34, 70, 28), rng)
    F.save_material(folder, name, f"{name}_basecolor.png", rough=0.6, double=True)


if __name__ == "__main__":
    import bpy  # noqa: F401
    F.OUT.mkdir(parents=True, exist_ok=True)
    fern_patch("FernPatch", 1.6)
    jungle_tree("JungleTree", 18.0, 16, (82, 70, 56), (36, 72, 30))
    bush("JungleBush", 17)
    jungle_tree("SandTree", 16.0, 18, (196, 170, 112), (188, 164, 108))
