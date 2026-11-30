"""Level 0's dark figure (the wiki's "Threshold": wanderers describe dark figures stalking them through the corridors).
A silhouette more than a body: too tall (2.15 m), too thin, arms too long, no face, matte black that drinks the light.
It stands at the end of a hall and watches; look straight at it and it's gone (EndlessLevelComponent UpdateThreshold).
Facing -Y in Blender (the game's +Y).

  Assets/Models/Figure/DarkFigure/

usage: python3 Tools/Levels/make_figure.py      (bpy and Pillow)
Then make_figure_prefabs.py ASSETDB.
"""
import random
import sys
from pathlib import Path

from PIL import Image

sys.path.insert(0, str(Path(__file__).resolve().parent))
import make_fields as F  # noqa: E402
import make_paradise as Pd  # noqa: E402

F.OUT = F.ROOT / "Assets" / "Models" / "Figure"
BLACK = (0.01, 0.99)


def tube(x0, y0, z0, x1, y1, z1, r0, r1, v, f, u, segs=8):
    n0 = len(u)
    Pd.limb(x0, y0, z0, x1, y1, z1, r0, r1, v, f, u, segs=segs)
    for i in range(n0, len(u)):
        u[i] = (0.5, u[i][1])


def figure(name):
    rng = random.Random(name)
    v, f, u = [], [], []
    # legs, a little apart, slightly bent
    for s in (-1, 1):
        tube(s * 0.11, 0.0, 0.0, s * 0.10, 0.02, 0.55, 0.045, 0.06, v, f, u)
        tube(s * 0.10, 0.02, 0.55, s * 0.12, -0.01, 1.08, 0.06, 0.085, v, f, u)
    tube(0.0, 0.0, 1.0, 0.0, 0.03, 1.62, 0.13, 0.16, v, f, u, segs=10)  # the torso, narrow
    tube(0.0, 0.03, 1.62, 0.0, 0.05, 1.80, 0.16, 0.06, v, f, u, segs=10)  # shoulders into the neck
    tube(0.0, 0.05, 1.78, 0.0, 0.02, 1.92, 0.045, 0.045, v, f, u)  # a long neck
    F.blob(rng, 0.0, 0.0, 2.02, 0.12, v, f, u, *BLACK, rings=8, segs=12, squash=1.25)  # the head, no face
    # the arms, hanging too low, fingers past the knees
    for s in (-1, 1):
        tube(s * 0.19, 0.04, 1.70, s * 0.24, 0.02, 1.25, 0.04, 0.035, v, f, u)
        tube(s * 0.24, 0.02, 1.25, s * 0.25, -0.02, 0.78, 0.035, 0.025, v, f, u)
        for k in range(4):  # long fingers
            tube(s * 0.25, -0.02, 0.78, s * (0.23 + 0.015 * k), -0.04 + 0.02 * k, 0.56, 0.009, 0.004, v, f, u, segs=4)
    folder = F.export(name, v, f, u)
    Image.new("RGB", (64, 64), (4, 4, 5)).save(folder / f"{name}_basecolor.png")
    F.save_material(folder, name, f"{name}_basecolor.png", rough=0.95, double=True)


if __name__ == "__main__":
    import bpy  # noqa: F401
    F.OUT.mkdir(parents=True, exist_ok=True)
    figure("DarkFigure")
