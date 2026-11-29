"""Level 35, the wiki's "An Empty Car Park": the vehicles the wiki names, parked among the cars. The models (front toward
+Y, 0 at the ground under the middle):

  Assets/Models/CarPark/Ambulance/   a white box ambulance, red stripe, a light bar
  Assets/Models/CarPark/Hearse/      a long black hearse with chrome trim and curtained rear windows
  Assets/Models/CarPark/SchoolBus/   a long yellow school bus with black stripes and a row of windows

usage: python3 Tools/Levels/make_carpark.py      (bpy and Pillow)
Then make_carpark_prefabs.py ASSETDB once the PC has processed them. Placed by Level0Layout BuildEmptyCarPark (scene 27).
"""
import random
import sys
from pathlib import Path

from PIL import Image, ImageDraw, ImageFilter

sys.path.insert(0, str(Path(__file__).resolve().parent))
import make_fields as F  # noqa: E402

F.OUT = F.ROOT / "Assets" / "Models" / "CarPark"

# Texture bands (u): body, accent, glass, rubber/dark trim.
BODY, ACCENT, GLASS, DARK = (0.0, 0.24), (0.26, 0.49), (0.51, 0.74), (0.76, 1.0)


def texture(path, body, accent, glass, rng):
    im = Image.new("RGB", (512, 256), body)
    d = ImageDraw.Draw(im)
    for x0, col in ((0, body), (128, accent), (256, glass), (384, (22, 22, 24))):
        d.rectangle((x0, 0, x0 + 127, 255), fill=col)
        for _ in range(160):  # grime and scuffs
            x, y = x0 + rng.randrange(128), rng.randrange(256)
            g = rng.randrange(-18, 8)
            c = tuple(max(0, min(255, v + g)) for v in col)
            d.ellipse((x, y, x + rng.randrange(2, 8), y + rng.randrange(1, 4)), fill=c)
    for y in range(0, 256, 32):  # a streak of light across the glass
        d.line((256, y, 383, y + 40), fill=tuple(min(255, v + 25) for v in glass), width=3)
    im.filter(ImageFilter.GaussianBlur(0.6)).save(path)


def wheels(xs, ys, r, verts, faces, uvs):
    for x in xs:
        for y in ys:
            F.box(x - 0.14, y - r, 0.0, x + 0.14, y + r, 2 * r, verts, faces, uvs, *DARK)


def ambulance(name):
    rng = random.Random(name)
    v, f, u = [], [], []
    w, L = 1.1, 3.0  # half width, half length
    F.box(-w, -L, 0.35, w, L - 1.6, 2.75, v, f, u, *BODY)               # the box at the back
    F.box(-w + 0.05, L - 1.6, 0.35, w - 0.05, L, 1.25, v, f, u, *BODY)  # the cab's nose
    F.box(-w + 0.05, L - 1.6, 1.25, w - 0.05, L - 0.5, 2.2, v, f, u, *BODY)  # the cab
    F.box(-w + 0.1, L - 0.52, 1.3, w - 0.1, L - 0.49, 2.1, v, f, u, *GLASS)  # windscreen
    for s in (-1, 1):
        F.box(s * w - 0.02, L - 1.45, 1.4, s * w + 0.02, L - 0.6, 2.05, v, f, u, *GLASS)  # cab windows
        F.box(s * (w + 0.01) - 0.02, -L + 0.1, 1.3, s * (w + 0.01) + 0.02, L - 1.7, 1.55, v, f, u, *ACCENT)  # red stripe
    F.box(-w - 0.01, -L - 0.02, 1.3, w + 0.01, -L + 0.02, 1.55, v, f, u, *ACCENT)
    F.box(-0.7, L - 1.4, 2.2, 0.7, L - 1.0, 2.38, v, f, u, *ACCENT)    # light bar
    F.box(-0.5, -L - 0.03, 0.6, 0.5, -L + 0.01, 2.4, v, f, u, *GLASS)  # rear doors' windows
    F.box(-w, L - 0.05, 0.3, w, L + 0.12, 0.6, v, f, u, *DARK)         # bumpers
    F.box(-w, -L - 0.12, 0.3, w, -L + 0.05, 0.55, v, f, u, *DARK)
    wheels((-w + 0.1, w - 0.1), (L - 0.9, -L + 0.9), 0.38, v, f, u)
    folder = F.export(name, v, f, u)
    texture(folder / f"{name}_basecolor.png", (226, 226, 220), (180, 30, 28), (40, 52, 60), rng)
    F.save_material(folder, name, f"{name}_basecolor.png", rough=0.45)


def hearse(name):
    rng = random.Random(name)
    v, f, u = [], [], []
    w, L = 0.98, 2.9
    F.box(-w, -L, 0.3, w, L, 0.95, v, f, u, *BODY)                     # the body
    F.box(-w + 0.06, L - 1.2, 0.95, w - 0.06, L, 1.05, v, f, u, *BODY)  # the bonnet
    F.box(-w + 0.06, -L + 0.05, 0.95, w - 0.06, L - 1.25, 1.55, v, f, u, *BODY)  # the long roof line
    F.box(-w + 0.1, L - 1.28, 1.0, w - 0.1, L - 1.22, 1.5, v, f, u, *GLASS)  # windscreen
    for s in (-1, 1):
        F.box(s * w - 0.02, L - 2.2, 1.02, s * w + 0.02, L - 1.35, 1.48, v, f, u, *GLASS)  # front side windows
        F.box(s * w - 0.02, -L + 0.4, 1.02, s * w + 0.02, L - 2.35, 1.48, v, f, u, *DARK)  # curtained rear windows
        F.box(s * w - 0.025, -L + 0.2, 0.85, s * w + 0.025, L - 0.2, 0.9, v, f, u, *ACCENT)  # chrome trim
        F.box(s * w - 0.03, -L + 1.0, 1.1, s * w + 0.03, -L + 1.4, 1.4, v, f, u, *ACCENT)   # the landau bar
    F.box(-w, L - 0.05, 0.28, w, L + 0.1, 0.5, v, f, u, *ACCENT)  # bumpers
    F.box(-w, -L - 0.1, 0.28, w, -L + 0.05, 0.5, v, f, u, *ACCENT)
    wheels((-w + 0.1, w - 0.1), (L - 0.85, -L + 1.0), 0.34, v, f, u)
    folder = F.export(name, v, f, u)
    texture(folder / f"{name}_basecolor.png", (16, 16, 18), (170, 172, 176), (30, 34, 40), rng)
    F.save_material(folder, name, f"{name}_basecolor.png", rough=0.25, extra={"metallic.factor": 0.2})


def school_bus(name):
    rng = random.Random(name)
    v, f, u = [], [], []
    w, L = 1.25, 5.5
    F.box(-w, -L, 0.45, w, L - 1.3, 3.0, v, f, u, *BODY)               # the body
    F.box(-w + 0.15, L - 1.3, 0.45, w - 0.15, L, 1.6, v, f, u, *BODY)  # the bonnet
    F.box(-w + 0.1, L - 1.34, 1.7, w - 0.1, L - 1.28, 2.75, v, f, u, *GLASS)  # windscreen
    for s in (-1, 1):
        for k in range(9):  # the row of windows
            y0 = -L + 0.5 + k * 1.02
            F.box(s * w - 0.02, y0, 1.85, s * w + 0.02, y0 + 0.8, 2.6, v, f, u, *GLASS)
        for z in (1.0, 1.5):  # black stripes along the side
            F.box(s * (w + 0.01) - 0.02, -L + 0.05, z, s * (w + 0.01) + 0.02, L - 1.35, z + 0.08, v, f, u, *DARK)
    F.box(-w - 0.01, -L - 0.03, 1.9, w + 0.01, -L + 0.01, 2.6, v, f, u, *GLASS)  # back window
    F.box(-0.5, -L - 0.04, 0.5, 0.5, -L, 1.8, v, f, u, *ACCENT)          # emergency door
    F.box(-w, L - 0.05, 0.35, w, L + 0.15, 0.6, v, f, u, *DARK)          # bumpers
    F.box(-w, -L - 0.15, 0.35, w, -L + 0.05, 0.6, v, f, u, *DARK)
    wheels((-w + 0.12, w - 0.12), (L - 1.0, -L + 1.6), 0.5, v, f, u)
    folder = F.export(name, v, f, u)
    texture(folder / f"{name}_basecolor.png", (232, 170, 20), (200, 40, 30), (44, 50, 56), rng)
    F.save_material(folder, name, f"{name}_basecolor.png", rough=0.5)


if __name__ == "__main__":
    import bpy  # noqa: F401
    F.OUT.mkdir(parents=True, exist_ok=True)
    ambulance("Ambulance")
    hearse("Hearse")
    school_bus("SchoolBus")
