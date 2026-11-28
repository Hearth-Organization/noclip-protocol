"""Level 11, the wiki's "The City That Never Sleeps": an empty city on a block grid, skyscraper clusters down to low
brick shops, concrete, dark brick and mirror glass, parked cars, billboards. The buildings it needs, made here:

  Assets/Models/City/GlassTower/    a 72 m mirror-glass skyscraper on a 22 x 22 m footprint, with a setback crown
  Assets/Models/City/OfficeBlock/   a 34 m grey concrete office block (20 x 26 m), dark ribbon windows
  Assets/Models/City/BrickBlock/    a 16 m dark-brick apartment block (18 x 24 m), sash windows
  Assets/Models/City/ShopRow/       a two-storey brick shop row (12 x 26 m) with glass shop fronts and a sign band
  Assets/Models/City/Billboard/     a billboard on two steel legs (8 x 4 m board, 9 m tall)

Each is one mesh and one facade texture tiled per bay (u: metres / bay width, v: metres / storey), roofs a flat tone.
Built in game coordinates (front faces -Y) and turned half way round before export, as make_houses.py does.

usage: python3 Tools/Levels/make_city.py   (bpy and Pillow)
Then make_city_prefabs.py ASSETDB. Placed by Level0Layout BuildCity (scene 3).
"""
import json
import math
import random
from pathlib import Path

import bpy
from PIL import Image, ImageDraw, ImageFilter

ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / "Assets" / "Models" / "City"

# name: (width, depth, height, bay width, storey height, texture painter, crown)
BUILDINGS = {
    "GlassTower": (22.0, 22.0, 72.0, 3.0, 3.6, "glass", True),
    "OfficeBlock": (20.0, 26.0, 34.0, 4.0, 3.8, "office", False),
    "BrickBlock": (18.0, 24.0, 16.0, 3.4, 3.2, "brick", False),
    "ShopRow": (12.0, 26.0, 8.0, 4.0, 8.0, "shop", False),
}


def paint(kind, path):
    rng = random.Random(kind)
    S = 256
    im = Image.new("RGB", (S, S))
    d = ImageDraw.Draw(im)
    if kind == "glass":
        # Mirror panels reflecting a grey sky, thin dark mullions, a spandrel band at each floor.
        for y in range(S):
            t = y / S
            c = int(120 + 60 * t)
            d.line((0, y, S, y), fill=(c - 30, c - 12, c + 8))
        d.rectangle((0, 0, S, 26), fill=(54, 60, 66))
        for x in (0, S // 2):
            d.rectangle((x, 0, x + 5, S), fill=(40, 44, 48))
    elif kind == "office":
        d.rectangle((0, 0, S, S), fill=(118, 116, 110))
        d.rectangle((0, 70, S, 190), fill=(36, 42, 48))         # the ribbon window
        for x in range(0, S, 64):
            d.rectangle((x, 70, x + 4, 190), fill=(120, 118, 112))
        for _ in range(400):
            x, y = rng.randrange(S), rng.randrange(S)
            if not 70 <= y <= 190:
                g = rng.randrange(-14, 10)
                d.point((x, y), fill=(118 + g, 116 + g, 110 + g))
    elif kind == "brick":
        d.rectangle((0, 0, S, S), fill=(78, 44, 36))
        for row in range(0, S, 8):
            off = 0 if (row // 8) % 2 else 12
            for x in range(-24 + off, S, 24):
                g = rng.randrange(-12, 12)
                d.rectangle((x + 1, row + 1, x + 22, row + 6), fill=(84 + g, 46 + g // 2, 38 + g // 2))
        d.rectangle((70, 60, 186, 210), fill=(200, 196, 186))   # stone surround
        d.rectangle((78, 66, 178, 204), fill=(28, 32, 36))       # the sash window
        d.rectangle((78, 132, 178, 138), fill=(200, 196, 186))
        d.rectangle((125, 66, 131, 204), fill=(200, 196, 186))
    elif kind == "shop":
        # Two storeys in one tile: a shop front below (glass, a door, a sign band), a brick floor with two windows above.
        d.rectangle((0, 0, S, S), fill=(92, 52, 40))
        for row in range(0, 120, 8):
            off = 0 if (row // 8) % 2 else 12
            for x in range(-24 + off, S, 24):
                g = rng.randrange(-12, 12)
                d.rectangle((x + 1, row + 1, x + 22, row + 6), fill=(98 + g, 56 + g // 2, 42 + g // 2))
        for x in (40, 150):
            d.rectangle((x, 30, x + 60, 100), fill=(30, 34, 38))
        colour = rng.choice([(150, 30, 30), (30, 70, 120), (40, 100, 60), (180, 140, 40)])
        d.rectangle((0, 120, S, 146), fill=colour)                # sign band
        d.rectangle((0, 146, S, S), fill=(40, 46, 52))             # shop glass
        d.rectangle((96, 160, 160, S), fill=(24, 26, 28))          # door
        for x in (0, 250):
            d.rectangle((x, 146, x + 6, S), fill=(60, 60, 60))
    im.filter(ImageFilter.GaussianBlur(0.4)).save(path)


def building(name, w, l, h, bay, storey, kind, crown):
    verts, faces, uvs = [], [], []

    def block(x0, y0, z0, x1, y1, z1):
        c = [(x0, y0, z0), (x1, y0, z0), (x1, y1, z0), (x0, y1, z0), (x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1)]
        for quad, length in (((0, 1, 5, 4), x1 - x0), ((1, 2, 6, 5), y1 - y0), ((2, 3, 7, 6), x1 - x0), ((3, 0, 4, 7), y1 - y0)):
            s = len(verts)
            for k, vi in enumerate(quad):
                verts.append(c[vi])
                uvs.append(((0, 1, 1, 0)[k] * length / bay, (z0 + (0, 0, 1, 1)[k] * (z1 - z0)) / storey))
            faces.append(tuple(range(s, s + 4)))
        s = len(verts)
        verts.extend(c[4:8])
        uvs.extend([(0.03, 0.97)] * 4)   # the roof: a flat bit of facade with no window
        faces.append((s, s + 1, s + 2, s + 3))

    block(-w / 2, -l / 2, 0, w / 2, l / 2, h)
    if crown:
        block(-w * 0.35, -l * 0.35, h, w * 0.35, l * 0.35, h + 8.0)
        block(-1.0, -1.0, h + 8.0, 1.0, 1.0, h + 18.0)   # the mast
    else:
        rng = random.Random(name)
        for _ in range(3):  # plant on the roof
            x, y = rng.uniform(-w * 0.3, w * 0.3), rng.uniform(-l * 0.3, l * 0.3)
            block(x - 1.2, y - 1.0, h, x + 1.2, y + 1.0, h + 1.6)
    export(name, verts, faces, uvs, kind)


def billboard():
    verts, faces, uvs = [], [], []

    def box(x0, y0, z0, x1, y1, z1, u0, u1, v0, v1):
        c = [(x0, y0, z0), (x1, y0, z0), (x1, y1, z0), (x0, y1, z0), (x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1)]
        for quad in ((0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7), (4, 5, 6, 7), (3, 2, 1, 0)):
            s = len(verts)
            for k, vi in enumerate(quad):
                verts.append(c[vi])
                uvs.append((u0 + (u1 - u0) * (0, 1, 1, 0)[k], v0 + (v1 - v0) * (0, 0, 1, 1)[k]))
            faces.append(tuple(range(s, s + 4)))
    for x in (-2.5, 2.5):
        box(x - 0.2, -0.2, 0, x + 0.2, 0.2, 5.2, 0.0, 0.05, 0.0, 0.05)
    box(-4.0, -0.15, 5.0, 4.0, 0.15, 9.0, 0.0, 1.0, 0.0, 1.0)
    export("Billboard", verts, faces, uvs, "billboard")


def billboard_texture(path):
    """A faded advert: sky blue, a big pale shape and a block of 'text' (no real words or brands)."""
    im = Image.new("RGB", (512, 256), (92, 128, 150))
    d = ImageDraw.Draw(im)
    d.rectangle((0, 0, 24, 24), fill=(70, 70, 70))
    d.ellipse((40, 40, 220, 220), fill=(214, 204, 170))
    for i, y in enumerate(range(60, 200, 34)):
        d.rectangle((260, y, 470 - i * 30, y + 18), fill=(236, 232, 220))
    im.filter(ImageFilter.GaussianBlur(1.2)).save(path)


def export(name, verts, faces, uvs, kind):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    mesh = bpy.data.meshes.new(name)
    mesh.from_pydata(verts, [], faces)
    mesh.update()
    layer = mesh.uv_layers.new(name="UVMap")
    for poly in mesh.polygons:
        for li in poly.loop_indices:
            layer.data[li].uv = uvs[mesh.loops[li].vertex_index]
    obj = bpy.data.objects.new(name, mesh)
    bpy.context.scene.collection.objects.link(obj)
    obj.data.materials.append(bpy.data.materials.new(name))
    obj.rotation_euler[2] = math.pi
    folder = OUT / name
    folder.mkdir(parents=True, exist_ok=True)
    bpy.context.view_layer.objects.active = obj
    obj.select_set(True)
    bpy.ops.export_scene.fbx(filepath=str(folder / f"{name}.fbx"), use_selection=True, object_types={"MESH"},
                             path_mode="STRIP", axis_forward="-Y", axis_up="Z", apply_scale_options="FBX_SCALE_ALL")
    tex = folder / f"{name}_basecolor.png"
    billboard_texture(tex) if kind == "billboard" else paint(kind, tex)
    values = {"baseColor.textureMap": tex.name, "roughness.factor": 0.12 if kind == "glass" else 0.8,
              "metallic.factor": 0.6 if kind == "glass" else 0.0, "specularF0.factor": 0.5}
    json.dump({"materialType": "@gemroot:Atom_Feature_Common@/Assets/Materials/Types/StandardPBR.materialtype",
               "materialTypeVersion": 5, "propertyValues": values}, open(folder / f"{name}.material", "w"), indent=4)
    print(name, len(verts), "vertices")


if __name__ == "__main__":
    for n, spec in BUILDINGS.items():
        building(n, *spec)
    billboard()
