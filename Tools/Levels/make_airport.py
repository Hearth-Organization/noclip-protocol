"""Level 36, the wiki's "Timeless Airport": an endless empty airport. The models (front toward +Y, 0 on the floor):

  Assets/Models/Airport/CheckInRow/      a 7 m row of three check-in desks, bag scales, a back wall with purple signs
  Assets/Models/Airport/BaggageBelt/     a baggage carousel, 10 x 4 m, its belt of black slats and a few cases left on it
  Assets/Models/Airport/GateSign/        a purple gate sign hanging from the 6 m ceiling on two rods
  Assets/Models/Airport/DepartureBoard/  a freestanding board of departure screens (all of them blue and glowing)
  Assets/Models/Airport/Travelator/      a 20 m moving walkway with its handrails (stood on through the layout's walkables)

usage: python3 Tools/Levels/make_airport.py      (bpy and Pillow)
Then make_airport_prefabs.py ASSETDB once the PC has processed them. Placed by Level0Layout BuildAirport (scene 28).
"""
import random
import sys
from pathlib import Path

from PIL import Image, ImageDraw, ImageFilter

sys.path.insert(0, str(Path(__file__).resolve().parent))
import make_fields as F  # noqa: E402

F.OUT = F.ROOT / "Assets" / "Models" / "Airport"

STEEL, RUBBER, DESK, SIGN, SCREEN = (0.01, 0.19), (0.21, 0.39), (0.41, 0.59), (0.61, 0.79), (0.81, 0.99)


def textures(folder, name, rng):
    """One atlas for all of them: steel, black rubber slats, pale desk laminate, purple sign (glows), blue screens (glow)."""
    im = Image.new("RGB", (640, 256))
    d = ImageDraw.Draw(im)
    d.rectangle((0, 0, 127, 255), fill=(150, 152, 156))
    for y in range(0, 256, 6):
        d.line((0, y, 127, y), fill=(140 + rng.randrange(20), 142, 148))
    d.rectangle((128, 0, 255, 255), fill=(26, 26, 28))
    for y in range(0, 256, 16):
        d.line((128, y, 255, y), fill=(10, 10, 12), width=2)
    d.rectangle((256, 0, 383, 255), fill=(214, 210, 204))
    d.rectangle((384, 0, 511, 255), fill=(110, 40, 170))
    for y in range(20, 256, 64):  # white lettering bars on the purple
        d.rectangle((400, y, 490, y + 14), fill=(235, 225, 255))
    d.rectangle((512, 0, 639, 255), fill=(20, 40, 90))
    for y in range(4, 256, 12):  # rows of departures
        d.rectangle((518, y, 520 + rng.randrange(40, 110), y + 6), fill=(160, 200, 255) if rng.random() < 0.8 else (255, 200, 80))
    im = im.filter(ImageFilter.GaussianBlur(0.5))
    im.save(folder / f"{name}_basecolor.png")
    glow = Image.new("RGB", (640, 256), (0, 0, 0))
    glow.paste(im.crop((384, 0, 640, 256)), (384, 0))
    glow.save(folder / f"{name}_emissive.png")


def save(name, v, f, u, glow=1.6):
    folder = F.export(name, v, f, u)
    textures(folder, name, random.Random(name))
    F.save_material(folder, name, f"{name}_basecolor.png", rough=0.5, extra={
        "emissive.enable": True, "emissive.textureMap": f"{name}_emissive.png", "emissive.color": [1.0, 1.0, 1.0, 1.0],
        "emissive.intensity": glow})


def check_in_row(name):
    v, f, u = [], [], []
    F.box(-3.5, 1.4, 0.0, 3.5, 1.6, 2.6, v, f, u, *DESK)              # the back wall
    F.box(-3.4, 1.38, 1.9, 3.4, 1.4, 2.5, v, f, u, *SIGN)             # its purple sign band
    for i in range(3):
        x = -2.4 + 2.4 * i
        F.box(x - 1.0, -0.2, 0.0, x + 1.0, 0.45, 1.1, v, f, u, *DESK)  # the desk
        F.box(x - 1.05, -0.25, 1.1, x + 1.05, 0.5, 1.15, v, f, u, *STEEL)  # its top
        F.box(x + 1.0, -0.4, 0.0, x + 1.4, 0.45, 0.25, v, f, u, *STEEL)   # bag scale
        F.box(x + 1.05, -0.35, 0.25, x + 1.35, 0.4, 0.27, v, f, u, *RUBBER)
        F.box(x - 0.3, 0.05, 1.15, x + 0.3, 0.1, 1.5, v, f, u, *SCREEN)  # the agent's screen (facing the queue)
        F.box(x - 0.25, -0.1, 1.15, x + 0.25, 0.05, 1.18, v, f, u, *STEEL)
        F.box(x - 0.35, 1.0, 1.6, x + 0.35, 1.38, 1.85, v, f, u, *SCREEN)  # desk number screen on the back wall
    F.box(-3.5, 0.45, 0.0, 3.5, 1.4, 0.45, v, f, u, *RUBBER)           # the belt behind the desks
    save(name, v, f, u)


def baggage_belt(name):
    rng = random.Random(name)
    v, f, u = [], [], []
    hx, hy = 5.0, 2.0
    F.box(-hx, -hy, 0.0, hx, hy, 0.45, v, f, u, *STEEL)                # the body
    F.box(-hx + 0.25, -hy + 0.25, 0.45, hx - 0.25, hy - 0.25, 0.5, v, f, u, *RUBBER)  # the belt
    F.box(-hx + 1.0, -0.5, 0.5, hx - 1.0, 0.5, 0.8, v, f, u, *STEEL)  # the middle spine
    F.box(-0.6, -0.6, 0.8, 0.6, 0.6, 2.2, v, f, u, *STEEL)            # the chute column
    F.box(-0.55, -0.62, 1.6, 0.55, -0.6, 2.1, v, f, u, *SCREEN)       # its flight screen
    for _ in range(rng.randrange(2, 5)):  # cases nobody came for
        x = rng.uniform(-hx + 0.8, hx - 0.8)
        y = rng.choice((-1, 1)) * (hy - 0.6)
        w, l, h = rng.uniform(0.35, 0.5), rng.uniform(0.5, 0.75), rng.uniform(0.2, 0.3)
        F.box(x - l / 2, y - w / 2, 0.5, x + l / 2, y + w / 2, 0.5 + h, v, f, u, *(SIGN if rng.random() < 0.3 else RUBBER))
    save(name, v, f, u, glow=1.2)


def gate_sign(name):
    v, f, u = [], [], []
    F.box(-1.4, -0.08, 3.6, 1.4, 0.08, 4.3, v, f, u, *SIGN)             # the sign, both faces purple
    F.box(-1.45, -0.1, 3.55, 1.45, 0.1, 3.6, v, f, u, *STEEL)
    for x in (-1.1, 1.1):
        F.box(x - 0.02, -0.02, 4.3, x + 0.02, 0.02, 6.0, v, f, u, *STEEL)  # rods to the ceiling
    save(name, v, f, u, glow=2.2)


def departure_board(name):
    v, f, u = [], [], []
    F.box(-1.6, -0.15, 0.0, 1.6, 0.15, 0.3, v, f, u, *STEEL)
    F.box(-0.15, -0.1, 0.3, 0.15, 0.1, 1.2, v, f, u, *STEEL)
    F.box(-1.6, -0.2, 1.2, 1.6, 0.2, 3.0, v, f, u, *STEEL)
    for row in range(2):
        for col in range(2):
            x0, z0 = -1.5 + 1.52 * col, 1.3 + 0.86 * row
            F.box(x0, -0.22, z0, x0 + 1.46, 0.22, z0 + 0.8, v, f, u, *SCREEN)  # screens both sides
    F.box(-1.6, -0.21, 2.9, 1.6, 0.21, 3.15, v, f, u, *SIGN)
    save(name, v, f, u, glow=2.0)


def travelator(name):
    v, f, u = [], [], []
    hl, hw = 10.0, 0.8
    F.box(-hw, -hl, 0.0, hw, hl, 0.15, v, f, u, *STEEL)               # the deck
    F.box(-hw + 0.1, -hl + 0.6, 0.15, hw - 0.1, hl - 0.6, 0.16, v, f, u, *RUBBER)  # the moving tread
    for s in (-1, 1):
        x = s * (hw + 0.05)
        F.box(x - 0.06, -hl, 0.0, x + 0.06, hl, 0.95, v, f, u, *DESK)  # the glass-ish side panel
        F.box(x - 0.08, -hl, 0.95, x + 0.08, hl, 1.05, v, f, u, *RUBBER)  # the black handrail
        F.box(x - 0.09, -hl, 0.15, x + 0.09, -hl + 0.6, 0.25, v, f, u, *SIGN)  # purple light strips at the ends
        F.box(x - 0.09, hl - 0.6, 0.15, x + 0.09, hl, 0.25, v, f, u, *SIGN)
    save(name, v, f, u)


if __name__ == "__main__":
    import bpy  # noqa: F401
    F.OUT.mkdir(parents=True, exist_ok=True)
    check_in_row("CheckInRow")
    baggage_belt("BaggageBelt")
    gate_sign("GateSign")
    departure_board("DepartureBoard")
    travelator("Travelator")
