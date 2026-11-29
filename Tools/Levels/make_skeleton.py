"""Level 32, the wiki's "Forest of the Skeleton Queen": an always-dark forest under a starless sky and a crescent moon,
pale skeletons hanging in the trees, clattering. The model it needs (the trees are Level 14's reaching trees and Level
10's field trees):

  Assets/Models/Skeleton/HangingSkeleton/   a pale skeleton hanging by a rope from about 6.5 m, its feet at about 2.3 m

usage: python3 Tools/Levels/make_skeleton.py      (bpy and Pillow)
Then make_skeleton_prefabs.py ASSETDB once the PC has processed it. Placed by Level0Layout BuildSkeletonForest
(scene 24).
"""
import random
import sys
from pathlib import Path

from PIL import Image

sys.path.insert(0, str(Path(__file__).resolve().parent))
import make_fields as F  # noqa: E402
import make_paradise as Pd  # noqa: E402

F.OUT = F.ROOT / "Assets" / "Models" / "Skeleton"


def hanging(name):
    rng = random.Random(name)
    verts, faces, uvs = [], [], []
    top, neck = 6.5, 4.3
    Pd.limb(0, 0, top, 0, 0, neck, 0.02, 0.02, verts, faces, uvs, segs=4)       # the rope (u ~0: dark)
    F.blob(rng, 0.03, 0.0, neck - 0.15, 0.11, verts, faces, uvs, 0.3, 1.0, rings=5, segs=8, squash=1.05)  # skull, head bowed
    Pd.limb(0, 0, neck - 0.28, 0, 0.02, neck - 0.95, 0.025, 0.025, verts, faces, uvs, segs=5)            # spine
    for k in range(5):  # ribs round the spine
        z = neck - 0.38 - k * 0.08
        for s in (-1, 1):
            Pd.limb(0.0, 0.02, z, s * 0.13, 0.08, z - 0.03, 0.01, 0.009, verts, faces, uvs, segs=4)
            Pd.limb(s * 0.13, 0.08, z - 0.03, s * 0.05, 0.14, z - 0.06, 0.009, 0.008, verts, faces, uvs, segs=4)
    hip = neck - 1.0
    Pd.limb(-0.13, 0.02, hip, 0.13, 0.02, hip, 0.035, 0.035, verts, faces, uvs, segs=5)                  # pelvis
    for s in (-1, 1):
        a = rng.uniform(-0.04, 0.04)
        Pd.limb(s * 0.18, 0.0, neck - 0.32, s * 0.22, a, neck - 0.62, 0.018, 0.016, verts, faces, uvs, segs=4)   # upper arms
        Pd.limb(s * 0.22, a, neck - 0.62, s * 0.21, a + 0.03, neck - 0.9, 0.014, 0.012, verts, faces, uvs, segs=4)
        Pd.limb(s * 0.09, 0.02, hip - 0.02, s * 0.1, 0.0, hip - 0.45, 0.024, 0.02, verts, faces, uvs, segs=5)  # thighs
        Pd.limb(s * 0.1, 0.0, hip - 0.45, s * 0.1, 0.03, hip - 0.88, 0.02, 0.016, verts, faces, uvs, segs=5)   # shins
    folder = F.export(name, verts, faces, uvs)
    im = Image.new("RGB", (128, 32), (226, 220, 200))
    for x in range(0, 30):
        for y in range(32):
            im.putpixel((x, y), (60, 48, 36))  # the rope's end of the texture
    im.save(folder / f"{name}_basecolor.png")
    F.save_material(folder, name, f"{name}_basecolor.png", rough=0.5)


if __name__ == "__main__":
    import bpy  # noqa: F401
    F.OUT.mkdir(parents=True, exist_ok=True)
    hanging("HangingSkeleton")
