"""Level 14, the wiki's "Paradise": a forest oasis under a starlit sky, the moon lighting it. Crimson grass wet with dew
over dark soil, trees whose branches reach up as if to touch the sky, crashing waterfalls, and the bodies of the
"guests" lying in the soil with their bones glistening. The models it needs, made here:

  Assets/Models/Paradise/CrimsonGrassPatch/ an 8 m square of crimson grass, glossy (dew)
  Assets/Models/Paradise/ReachingTree/   a tall tree, every branch turned up toward the sky, a thin dark crown
  Assets/Models/Paradise/Waterfall/      a rock cliff (16 m wide, 14 m high) with white water falling down its face
  Assets/Models/Paradise/Bones/          a skeleton lying half sunk in the soil

usage: python3 Tools/Levels/make_paradise.py      (bpy and Pillow)
Then make_paradise_prefabs.py ASSETDB once the PC has processed them. Placed by Level0Layout BuildParadise (scene 6).
"""
import math
import random
import sys
from pathlib import Path

from PIL import Image, ImageDraw, ImageFilter

sys.path.insert(0, str(Path(__file__).resolve().parent))
import make_fields as F  # noqa: E402  (export, save_material, trunk, blob)

F.OUT = F.ROOT / "Assets" / "Models" / "Paradise"
PATCH = 8.0


def grass(name, per_m2):
    """Blades: a tapered strip, three segments, leaning a little; normals up (as the crops)."""
    rng = random.Random(name)
    verts, faces, uvs = [], [], []
    for _ in range(int(per_m2 * PATCH * PATCH)):
        x, y = (rng.random() - 0.5) * PATCH, (rng.random() - 0.5) * PATCH
        h = rng.uniform(0.25, 0.6) * (0.8 + 0.4 * (0.5 + 0.5 * math.sin(x * 0.7) * math.cos(y * 0.5)))
        a, lean = rng.random() * math.pi, rng.uniform(0.05, 0.35)
        bend = rng.random() * math.tau
        start = len(verts)
        for s in range(4):
            t = s / 3
            w = 0.022 * (1.0 - t * 0.9)
            off = lean * h * t * t
            cx, cy = x + math.cos(bend) * off, y + math.sin(bend) * off
            px, py = math.cos(a) * w, math.sin(a) * w
            verts += [(cx - px, cy - py, h * t), (cx + px, cy + py, h * t)]
            uvs += [(0.0, t), (1.0, t)]
        for s in range(3):
            i = start + s * 2
            faces.append((i, i + 1, i + 3, i + 2))
    target = F.export(name, verts, faces, uvs)  # named "...Patch": normals up
    im = Image.new("RGB", (32, 128))
    px = im.load()
    for yy in range(128):
        t = 1.0 - yy / 127.0
        for xx in range(32):
            k = 0.8 + 0.2 * math.sin(xx * 0.6)
            px[xx, yy] = (int((90 + 160 * t) * k), int((6 + 14 * t) * k), int((12 + 22 * t) * k))
    im.save(target / f"{name}_basecolor.png")
    F.save_material(target, name, f"{name}_basecolor.png", rough=0.22, double=True)


def bark_texture(path, leaf):
    im = Image.new("RGB", (512, 256))
    d = ImageDraw.Draw(im)
    rng = random.Random(41)
    d.rectangle((0, 0, 255, 255), fill=(46, 36, 32))
    for _ in range(260):
        x = rng.randrange(256)
        d.line((x, 0, x + rng.randrange(-5, 5), 255), fill=(28 + rng.randrange(20), 22 + rng.randrange(12), 20), width=2)
    d.rectangle((256, 0, 511, 255), fill=leaf)
    for _ in range(2400):
        x, y = 256 + rng.randrange(256), rng.randrange(256)
        g = rng.randrange(30)
        d.ellipse((x, y, x + 5, y + 4), fill=(leaf[0] + g, leaf[1] + g // 2, leaf[2] + g // 2))
    im.filter(ImageFilter.GaussianBlur(0.6)).save(path)


def limb(x0, y0, z0, x1, y1, z1, r0, r1, verts, faces, uvs, segs=6):
    """A tapered cylinder from one point to another (any direction)."""
    dx, dy, dz = x1 - x0, y1 - y0, z1 - z0
    ln = math.sqrt(dx * dx + dy * dy + dz * dz) or 1.0
    ax, ay, az = dx / ln, dy / ln, dz / ln
    # two vectors at right angles to the axis
    ux, uy, uz = (1.0, 0.0, 0.0) if abs(az) > 0.9 or abs(ay) > 0.9 else (0.0, 0.0, 1.0)
    px, py, pz = ay * uz - az * uy, az * ux - ax * uz, ax * uy - ay * ux
    pl = math.sqrt(px * px + py * py + pz * pz) or 1.0
    px, py, pz = px / pl, py / pl, pz / pl
    qx, qy, qz = ay * pz - az * py, az * px - ax * pz, ax * py - ay * px
    start = len(verts)
    for k, (cx, cy, cz, r) in enumerate(((x0, y0, z0, r0), (x1, y1, z1, r1))):
        for j in range(segs):
            a = math.tau * j / segs
            c, s = math.cos(a) * r, math.sin(a) * r
            verts.append((cx + px * c + qx * s, cy + py * c + qy * s, cz + pz * c + qz * s))
            uvs.append((0.48 * j / segs, float(k)))
    for j in range(segs):
        a, b = start + j, start + (j + 1) % segs
        faces.append((a, b, b + segs, a + segs))


def reaching_tree(name, height, seed):
    rng = random.Random(seed)
    verts, faces, uvs = [], [], []
    limb(0, 0, -0.3, 0, 0, height * 0.75, 0.42, 0.16, verts, faces, uvs, segs=9)
    for i in range(9):
        z0 = height * rng.uniform(0.3, 0.7)
        a = math.tau * i / 9 + rng.uniform(-0.3, 0.3)
        out = rng.uniform(1.0, 2.6)
        up = height * rng.uniform(0.25, 0.45)  # steeply up: reaching for the sky
        x1, y1, z1 = math.cos(a) * out, math.sin(a) * out, z0 + up
        limb(0, 0, z0, x1, y1, z1, 0.14, 0.05, verts, faces, uvs)
        # twigs from the tip, still upward, and a small dark tuft of leaves
        for _ in range(3):
            b = a + rng.uniform(-0.8, 0.8)
            x2, y2, z2 = x1 + math.cos(b) * 0.6, y1 + math.sin(b) * 0.6, z1 + rng.uniform(1.4, 2.6)
            limb(x1, y1, z1, x2, y2, z2, 0.05, 0.012, verts, faces, uvs, segs=4)
            for _ in range(2):  # fingers at the very top, splayed up like hands
                c = b + rng.uniform(-1.0, 1.0)
                limb(x2, y2, z2, x2 + math.cos(c) * 0.35, y2 + math.sin(c) * 0.35, z2 + rng.uniform(0.7, 1.2), 0.012, 0.004,
                     verts, faces, uvs, segs=3)
    folder = F.export(name, verts, faces, uvs)
    bark_texture(folder / f"{name}_basecolor.png", (24, 30, 22))
    F.save_material(folder, name, f"{name}_basecolor.png", rough=0.7)


def waterfall(name):
    """A cliff face of lumpy rock (u 0..0.5) with water (u 0.5..1) falling from the lip into the foot: a curved sheet
    and a few loose strands, and foam at the bottom."""
    rng = random.Random(name)
    verts, faces, uvs = [], [], []
    W, H, D = 16.0, 14.0, 6.0
    nx, nz = 16, 14
    # The cliff: a lumpy ring of rock (an 8 x 3 m ellipse at the foot, leaning in a little) with a rough top.
    ring, rows = 28, 10
    start = len(verts)
    for k in range(rows + 1):
        z = H * k / rows
        for i in range(ring):
            a = math.tau * i / ring
            lump = 1.0 + (0.0 if k == 0 else rng.uniform(-0.12, 0.12)) + 0.08 * math.sin(3 * a + k)
            shrink = 1.0 - 0.12 * k / rows
            front = math.sin(a) < -0.5  # the face the water falls down: flatter
            verts.append((math.cos(a) * W / 2 * lump * shrink, math.sin(a) * D / 2 * (0.85 if front else lump) * shrink,
                          z + (rng.uniform(-0.4, 0.6) if k == rows else 0.0)))
            uvs.append((0.48 * i / ring, 2.0 * k / rows))
    for k in range(rows):
        for i in range(ring):
            p0 = start + k * ring + i
            p1 = start + k * ring + (i + 1) % ring
            faces.append((p0, p1, p1 + ring, p0 + ring))
    top = start + rows * ring
    centre = len(verts)
    verts.append((0.0, 0.0, H + 0.4))
    uvs.append((0.24, 1.0))
    for i in range(ring):
        faces.append((top + i, top + (i + 1) % ring, centre))
    # The water: a 5 m wide sheet from the lip, bowing out a little as it falls, both sides drawn.
    for side in (1, -1):
        start = len(verts)
        rows = 12
        for k in range(rows + 1):
            t = k / rows
            z = H * (1 - t)
            out = -D / 2 * 0.88 * (1.0 - 0.12 * (1 - t)) - 0.5 - 1.6 * math.sin(math.pi * t * 0.6)
            for i in range(5):
                x = -2.5 + 5.0 * i / 4
                verts.append((x * (1 + 0.15 * t), out + 0.2 * math.sin(i * 1.7 + k), z))
                uvs.append((0.52 + 0.46 * i / 4, 3.0 * t))
        for k in range(rows):
            for i in range(4):
                a = start + k * 5 + i
                f = (a, a + 1, a + 6, a + 5)
                faces.append(f if side > 0 else f[::-1])
    # Foam and spray at the foot: flattened white lumps.
    for _ in range(9):
        F.blob(rng, rng.uniform(-3.2, 3.2), -D / 2 - rng.uniform(1.0, 3.2), 0.1, rng.uniform(0.6, 1.2), verts, faces, uvs,
               0.55, 0.95, rings=4, segs=7, squash=0.35)
    folder = F.export(name, verts, faces, uvs)
    im = Image.new("RGB", (512, 512))
    d = ImageDraw.Draw(im)
    d.rectangle((0, 0, 255, 511), fill=(48, 46, 50))
    for _ in range(900):
        x, y = rng.randrange(256), rng.randrange(512)
        g = rng.randrange(36)
        d.ellipse((x, y, x + rng.randrange(4, 18), y + rng.randrange(3, 10)), fill=(36 + g, 34 + g, 38 + g))
    for x in range(256, 512):
        for y in range(0, 512, 2):
            v = 170 + int(60 * math.sin(x * 0.31 + y * 0.05) * math.sin(y * 0.2))
            d.line((x, y, x, y + 1), fill=(v - 20, v, min(255, v + 25)))
    im.filter(ImageFilter.GaussianBlur(1.0)).save(folder / f"{name}_basecolor.png")
    F.save_material(folder, name, f"{name}_basecolor.png", rough=0.25, double=True)


def bones(name):
    """A skeleton on its back, half sunk: skull, spine, ribs, arms and legs, all pale and glossy."""
    rng = random.Random(name)
    verts, faces, uvs = [], [], []
    z = 0.02
    F.blob(rng, 0, 0.82, z + 0.06, 0.11, verts, faces, uvs, 0.0, 1.0, rings=5, segs=8, squash=0.95)  # skull
    limb(0, 0.7, z, 0, -0.05, z, 0.025, 0.025, verts, faces, uvs, segs=5)  # spine
    for k in range(6):  # ribs: arcs either side, low to the ground
        y = 0.6 - k * 0.07
        for s in (-1, 1):
            pts = [(s * 0.02, y, z + 0.03), (s * 0.12, y - 0.02, z + 0.09), (s * 0.18, y - 0.05, z + 0.03)]
            for a, b in zip(pts, pts[1:]):
                limb(*a, *b, 0.011, 0.009, verts, faces, uvs, segs=4)
    limb(-0.13, -0.05, z, 0.13, -0.05, z, 0.04, 0.04, verts, faces, uvs, segs=5)  # pelvis
    for s in (-1, 1):
        a = rng.uniform(-0.3, 0.3)
        limb(s * 0.18, 0.66, z, s * (0.3 + 0.1 * a), 0.38, z, 0.018, 0.016, verts, faces, uvs, segs=4)  # arms
        limb(s * (0.3 + 0.1 * a), 0.38, z, s * (0.32 + 0.2 * a), 0.12, z, 0.014, 0.012, verts, faces, uvs, segs=4)
        limb(s * 0.1, -0.07, z, s * (0.14 + 0.05 * a), -0.5, z, 0.024, 0.02, verts, faces, uvs, segs=5)  # legs
        limb(s * (0.14 + 0.05 * a), -0.5, z, s * (0.16 + 0.08 * a), -0.92, z, 0.02, 0.016, verts, faces, uvs, segs=5)
    # The soil heaped round it, so it lies in the ground rather than on it: a low dark mound.
    F.blob(rng, 0, 0.3, -0.12, 0.75, verts, faces, uvs, 0.0, 0.02, rings=5, segs=10, squash=0.22)
    folder = F.export(name, verts, faces, uvs)
    im = Image.new("RGB", (128, 64), (226, 216, 190))
    ImageDraw.Draw(im).rectangle((0, 0, 3, 63), fill=(40, 28, 24))  # u 0..0.02: soil
    im.save(folder / f"{name}_basecolor.png")
    F.save_material(folder, name, f"{name}_basecolor.png", rough=0.18)


if __name__ == "__main__":
    import bpy  # noqa: F401  (make_fields needs it)
    F.OUT.mkdir(parents=True, exist_ok=True)
    grass("CrimsonGrassPatch", 26)
    reaching_tree("ReachingTree", 13.0, 14)
    waterfall("Waterfall")
    bones("Bones")
