#!/usr/bin/env python3
"""A Hearth Forge model into the game, textured from Forge's own reference picture.

Forge (Hunyuan3D 2 on the PC) makes the shape and, from words, the picture it worked from (photo.png, and photo-cut.png
with the background cut away). Its own texture painting needs a module that only builds with the CUDA toolkit, so this
projects the picture onto the shape instead: straight on onto the faces turned toward the camera, the picture mirrored
onto the back, the edge colours spread out past the outline so the sides pick up the nearest colour. Then it decimates
the mesh, bakes the colour into a UV map, sizes it and hands it to Tools/Monsters/make_static.py, which writes the game
mesh (FBX, feet on the ground, facing +Y in the game), its 1024 px textures and material.

  python3 Tools/Forge/forge_to_game.py MADE_DIR NAME FOLDER SIZE_M [--length] [--faces N] [--turn DEG]

MADE_DIR holds Forge's model.glb, photo.png and photo-cut.png (staged from ~/Hearth/Forge/<made name>/). FOLDER is
where the model goes (Assets/Models/Monsters, Assets/Models/Forge/Level1). SIZE_M: its height, or with --length its
longest flat side. Needs Blender's bpy, Pillow, numpy and scipy.
"""
import subprocess
import sys
import tempfile
from pathlib import Path

import numpy as np
from PIL import Image
from scipy import ndimage

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]


def main():
    args = sys.argv[1:]
    opts = {"--faces": "40000", "--turn": "0"}
    for key in list(opts):
        if key in args:
            i = args.index(key)
            opts[key] = args[i + 1]
            del args[i:i + 2]
    length = "--length" in args
    args = [a for a in args if a != "--length"]
    made, name, folder, size = Path(args[0]), args[1], args[2], args[3]
    work = Path(tempfile.mkdtemp(prefix=f"forge-{name}-"))
    cut = np.array(Image.open(made / "photo-cut.png").convert("RGBA"))[..., 3]
    ys, xs = np.nonzero(cut > 128)
    h, w = cut.shape
    box = (xs.min() / w, xs.max() / w, ys.min() / h, ys.max() / h)
    inside = ndimage.binary_erosion(cut > 200, iterations=3)
    idx = ndimage.distance_transform_edt(~inside, return_distances=False, return_indices=True)
    photo = np.array(Image.open(made / "photo.png").convert("RGB").resize((w, h))).astype(np.float32)
    filled = np.where(inside[..., None], photo, photo[idx[0], idx[1]]).clip(0, 255).astype(np.uint8)
    Image.fromarray(filled).save(work / "front.png")
    Image.fromarray(filled[:, ::-1]).save(work / "back.png")
    textured = work / f"{name}.glb"
    subprocess.run([sys.executable, str(HERE / "project_texture.py"), "--", str(made / "model.glb"), str(work / "front.png"),
                    str(work / "back.png"), str(textured), *map(str, box), opts["--faces"]], check=True)
    cmd = [sys.executable, str(ROOT / "Tools" / "Monsters" / "make_static.py"), name, str(textured), folder, size]
    if length:
        cmd.append("--length")
    if opts["--turn"] != "0":
        cmd += ["--turn", opts["--turn"]]
    subprocess.run(cmd, check=True)


if __name__ == "__main__":
    main()
