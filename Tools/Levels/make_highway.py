"""Level 50, the wiki's "The moribund Highway": a perfectly straight highway with no end either way, through a desert
pale under the afternoon sun; cars stand mid-movement between the lanes. The road runs north-south (along Y); the
models (0 on the ground):

  Assets/Models/Highway/LaneMarks/   20 m of the road's paint: solid white edge lines, dashed white lane lines and a
                                     double yellow line down the middle, worn and sun-faded (four lanes, 3.6 m each)
  Assets/Models/Highway/Guardrail/   8 m of galvanised W-beam guardrail on posts, dented here and there
  Assets/Models/Highway/OverheadSign/ a gantry of two posts and a green sign over the road whose lettering has faded
                                     to nothing (the way it points goes nowhere); 22 m wide
  Assets/Models/Highway/MileMarker/  a small green mile-marker post and a reflector delineator
  Assets/Models/Highway/Scrub/       a desert scrub clump (creosote-like), low and grey-green

usage: python3 Tools/Levels/make_highway.py      (bpy and Pillow)
Then make_highway_prefabs.py ASSETDB. Placed by Level0Layout BuildHighway (scene 43).
"""
import random
import sys
from pathlib import Path

from PIL import Image, ImageDraw, ImageFilter

sys.path.insert(0, str(Path(__file__).resolve().parent))
import make_fields as F  # noqa: E402
import make_paradise as Pd  # noqa: E402

F.OUT = F.ROOT / "Assets" / "Models" / "Highway"

SLOTS = 7
W = 64 * SLOTS


def slot(k):
    return (k / SLOTS + 0.004, (k + 1) / SLOTS - 0.004)


WHITE, YELLOW, STEEL, GREEN, POST, SCRUB, REFLECT = (slot(k) for k in range(SLOTS))


def textures(folder, name, rng):
    im = Image.new("RGB", (W, 256))
    d = ImageDraw.Draw(im)
    x = lambda k: 64 * k  # noqa: E731
    d.rectangle((x(0), 0, x(1) - 1, 255), fill=(214, 212, 204))  # road paint, worn: flecks of the black showing
    d.rectangle((x(1), 0, x(2) - 1, 255), fill=(212, 170, 58))
    for k in range(260):
        px, py = rng.randrange(0, 2 * 64), rng.randrange(256)
        d.point((px, py), fill=(40, 40, 40))
    d.rectangle((x(2), 0, x(3) - 1, 255), fill=(168, 172, 174))  # galvanised steel
    for yy in range(0, 256, 3):
        if rng.random() < 0.2:
            d.line((x(2), yy, x(3) - 1, yy), fill=(140, 144, 146))
    d.rectangle((x(3), 0, x(4) - 1, 255), fill=(28, 92, 56))  # sign green, sun-bleached in blotches
    for k in range(30):
        cx, cy = x(3) + rng.randrange(64), rng.randrange(256)
        d.ellipse((cx - 6, cy - 6, cx + 6, cy + 6), fill=(48, 108, 74))
    d.rectangle((x(4), 0, x(5) - 1, 255), fill=(120, 122, 120))  # posts
    d.rectangle((x(5), 0, x(6) - 1, 255), fill=(104, 112, 82))  # scrub leaves
    d.rectangle((x(6), 0, x(7) - 1, 255), fill=(240, 236, 228))  # reflectors, white
    im.filter(ImageFilter.GaussianBlur(0.4)).save(folder / f"{name}_basecolor.png")


def save(name, v, f, u, rough=0.7):
    folder = F.export(name, v, f, u)
    textures(folder, name, random.Random(name))
    F.save_material(folder, name, f"{name}_basecolor.png", rough=rough, double=True)


def tube(x0, y0, z0, x1, y1, z1, r0, r1, v, f, u, uv, segs=6):
    n0 = len(u)
    Pd.limb(x0, y0, z0, x1, y1, z1, r0, r1, v, f, u, segs=segs)
    for i in range(n0, len(u)):
        u[i] = (uv[0] + (uv[1] - uv[0]) * u[i][0] / 0.48, u[i][1])


def paint(x0, y0, x1, y1, v, f, u, uv, z=0.028):
    F.quad([(x0, y0, z), (x1, y0, z), (x1, y1, z), (x0, y1, z)], v, f, u, [(uv[0], 0), (uv[1], 0), (uv[1], 1), (uv[0], 1)])


def lane_marks(name):
    rng = random.Random(name)
    v, f, u = [], [], []
    for s in (-1, 1):
        paint(s * 7.2 - 0.08, 0.0, s * 7.2 + 0.08, 20.0, v, f, u, WHITE)  # edge lines
        for k in range(2):  # dashes: 3 m paint, 9 m gap (two per 20 m, offset so they repeat every 12 m... near enough)
            y = 2.0 + 10.0 * k
            if rng.random() > 0.08:  # one worn away now and then
                paint(s * 3.6 - 0.07, y, s * 3.6 + 0.07, y + 3.0, v, f, u, WHITE)
    for s in (-1, 1):  # the double yellow line
        paint(s * 0.16 - 0.06, 0.0, s * 0.16 + 0.06, 20.0, v, f, u, YELLOW)
    save(name, v, f, u, rough=0.85)


def guardrail(name):
    rng = random.Random(name)
    v, f, u = [], [], []
    for px in (-4.0, -2.0, 0.0, 2.0, 4.0):
        F.box(px - 0.08, -0.06, 0.0, px + 0.08, 0.06, 0.75, v, f, u, *STEEL)
    dent = rng.uniform(-4.0, 4.0)
    for k in range(16):  # the W-beam in 0.5 m pieces, one dented in
        a, b = -4.0 + 0.5 * k, -3.5 + 0.5 * k
        dy = -0.06 if abs((a + b) * 0.5 - dent) < 0.8 else 0.0
        F.box(a, 0.06 + dy, 0.48, b, 0.14 + dy, 0.55, v, f, u, *STEEL)
        F.box(a, 0.10 + dy, 0.55, b, 0.16 + dy, 0.62, v, f, u, *STEEL)
        F.box(a, 0.06 + dy, 0.62, b, 0.14 + dy, 0.70, v, f, u, *STEEL)
    save(name, v, f, u, rough=0.45)


def overhead_sign(name):
    v, f, u = [], [], []
    for s in (-1, 1):
        tube(s * 11.0, 0.0, 0.0, s * 11.0, 0.0, 7.4, 0.22, 0.2, v, f, u, POST)
    F.box(-11.0, -0.15, 6.6, 11.0, 0.15, 6.8, v, f, u, *POST)  # the trusses
    F.box(-11.0, -0.15, 7.2, 11.0, 0.15, 7.4, v, f, u, *POST)
    F.box(-7.5, -0.4, 5.6, -0.5, -0.3, 8.6, v, f, u, *GREEN)  # two blank signs
    F.box(0.5, -0.4, 5.9, 6.5, -0.3, 8.3, v, f, u, *GREEN)
    for (a, b) in ((-7.5, -0.5), (0.5, 6.5)):  # their white borders
        F.box(a, -0.42, 8.2 if a < 0 else 7.95, b, -0.4, 8.3 if a < 0 else 8.05, v, f, u, *WHITE)
    save(name, v, f, u, rough=0.55)


def mile_marker(name):
    v, f, u = [], [], []
    F.box(-0.04, -0.02, 0.0, 0.04, 0.02, 1.2, v, f, u, *POST)
    F.box(-0.16, -0.04, 0.8, 0.16, -0.02, 1.25, v, f, u, *GREEN)
    F.box(1.0 - 0.03, -0.02, 0.0, 1.0 + 0.03, 0.02, 1.1, v, f, u, *WHITE)  # the delineator
    F.box(1.0 - 0.04, -0.04, 0.95, 1.0 + 0.04, -0.02, 1.08, v, f, u, *REFLECT)
    save(name, v, f, u, rough=0.5)


def scrub(name):
    rng = random.Random(name)
    v, f, u = [], [], []
    for k in range(9):
        a = rng.uniform(0, 6.28)
        r = rng.uniform(0.0, 0.5)
        x, y = r * __import__("math").cos(a), r * __import__("math").sin(a)
        tube(0.0, 0.0, 0.0, x * 1.6, y * 1.6, rng.uniform(0.5, 0.9), 0.025, 0.01, v, f, u, POST, segs=4)
        F.blob(rng, x * 1.5, y * 1.5, rng.uniform(0.45, 0.8), rng.uniform(0.25, 0.4), v, f, u, *SCRUB, rings=4, segs=7, squash=0.7)
    save(name, v, f, u, rough=0.9)


if __name__ == "__main__":
    import bpy  # noqa: F401
    F.OUT.mkdir(parents=True, exist_ok=True)
    lane_marks("LaneMarks")
    guardrail("Guardrail")
    overhead_sign("OverheadSign")
    mile_marker("MileMarker")
    scrub("Scrub")
