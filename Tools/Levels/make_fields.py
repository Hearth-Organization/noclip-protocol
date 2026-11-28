"""Level 10, the wiki's "Bumper Crop": endless wheat and barley fields split into plots by rows of trees, dirt roads
with tyre tracks, still lakes, empty barns and sheds, under a flat grey sky. The models it needs, made here:

  Assets/Models/Fields/WheatPatch/     an 8 m square of ripe wheat (stalks ~1.1 m with heavy heads)
  Assets/Models/Fields/BarleyPatch/    the same of barley: paler, the heads bowed over
  Assets/Models/Fields/FieldTree/      a broad leafy tree for the plot rows (bark and leaves in one 2x1 texture)
  Assets/Models/Fields/FieldShrub/     a low round shrub for the gaps in the rows
  Assets/Models/Fields/Barn/           an empty red wooden barn (14 x 10 m, gable roof) with open doors
  Assets/Models/Fields/Shed/           a small wooden tool shed
  Assets/Materials/Outdoor/field_road.material, field_soil.material, field_water.material

usage: python3 Tools/Levels/make_fields.py      (bpy and Pillow)
Then make_field_prefabs.py ASSETDB once the PC has processed them. Placed by Level0Layout BuildFields (scene 2).
"""
import json
import math
import random
import sys
from pathlib import Path

import bpy
from PIL import Image, ImageDraw, ImageFilter

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "Tools" / "Levels"))
OUT = ROOT / "Assets" / "Models" / "Fields"
PATCH = 8.0


def save_material(folder, name, texture, rough=0.8, double=False, extra=None):
    values = {"baseColor.textureMap": texture, "roughness.factor": rough, "metallic.factor": 0.0, "specularF0.factor": 0.35}
    if double:
        values["general.doubleSided"] = True
    values.update(extra or {})
    json.dump({"materialType": "@gemroot:Atom_Feature_Common@/Assets/Materials/Types/StandardPBR.materialtype",
               "materialTypeVersion": 5, "propertyValues": values}, open(folder / f"{name}.material", "w"), indent=4)


def export(name, verts, faces, uvs):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    mesh = bpy.data.meshes.new(name)
    mesh.from_pydata(verts, [], faces)
    mesh.update()
    layer = mesh.uv_layers.new(name="UVMap")
    for poly in mesh.polygons:
        for li in poly.loop_indices:
            layer.data[li].uv = uvs[mesh.loops[li].vertex_index]
    mesh.shade_smooth()
    if name.endswith("Patch"):
        # Crops lit like a canopy: every normal straight up, so a stalk with the sun behind it isn't a black line.
        mesh.normals_split_custom_set_from_vertices([(0.0, 0.0, 1.0)] * len(verts))
    obj = bpy.data.objects.new(name, mesh)
    bpy.context.scene.collection.objects.link(obj)
    obj.data.materials.append(bpy.data.materials.new(name))
    folder = OUT / name
    folder.mkdir(parents=True, exist_ok=True)
    bpy.context.view_layer.objects.active = obj
    obj.select_set(True)
    # Built in game coordinates; O3DE's import turns models half way round, so turn it first (as make_houses.py).
    obj.rotation_euler[2] = math.pi
    bpy.ops.export_scene.fbx(filepath=str(folder / f"{name}.fbx"), use_selection=True, object_types={"MESH"},
                             path_mode="STRIP", axis_forward="-Y", axis_up="Z", apply_scale_options="FBX_SCALE_ALL")
    print(name, len(verts), "vertices", len(faces), "faces")
    return folder


# ------------------------------------------------------------------ crops
def stalk(rng, x0, y0, height, lean, head, bow, verts, faces, uvs):
    """A stalk (a thin strip in two crossed planes, so it never vanishes edge-on) ending in a fat ear. u: 0..0.5 the
    stem, 0.5..1 the ear (the texture's halves)."""
    bend = rng.random() * math.tau
    first = rng.random() * math.pi
    for face_dir in (first,):
        segs = 4
        start = len(verts)
        for s in range(segs + 1):
            t = s / segs
            w = 0.012
            off = lean * height * t * t
            cx, cy, cz = x0 + math.cos(bend) * off, y0 + math.sin(bend) * off, height * t
            px, py = math.cos(face_dir) * w, math.sin(face_dir) * w
            verts += [(cx - px, cy - py, cz), (cx + px, cy + py, cz)]
            uvs += [(0.0, t * 0.9), (0.24, t * 0.9)]
        for s in range(segs):
            i = start + s * 2
            faces.append((i, i + 1, i + 3, i + 2))
        # The ear: a wider spindle from the top, bowing over by `bow`.
        top = (x0 + math.cos(bend) * lean * height, y0 + math.sin(bend) * lean * height, height)
        start = len(verts)
        ear = head
        for s in range(4):
            t = s / 3
            w = 0.018 * math.sin(math.pi * (0.15 + 0.7 * t))
            drop = bow * ear * t * t
            cx = top[0] + math.cos(bend) * (ear * t * math.sin(bow + 0.2))
            cy = top[1] + math.sin(bend) * (ear * t * math.sin(bow + 0.2))
            cz = top[2] + ear * t * math.cos(bow) - drop * 0.3
            px, py = math.cos(face_dir) * w, math.sin(face_dir) * w
            verts += [(cx - px, cy - py, cz), (cx + px, cy + py, cz)]
            uvs += [(0.5, t), (1.0, t)]
        for s in range(3):
            i = start + s * 2
            faces.append((i, i + 1, i + 3, i + 2))


def crop_texture(path, stem_lo, stem_hi, ear_lo, ear_hi):
    im = Image.new("RGB", (64, 256))
    px = im.load()
    for y in range(256):
        t = 1.0 - y / 255.0
        for x in range(64):
            lo, hi = (stem_lo, stem_hi) if x < 32 else (ear_lo, ear_hi)
            k = t if x < 32 else (0.5 + 0.5 * math.sin(y * 0.9) * 0.6 + 0.2 * t)
            px[x, y] = tuple(int(max(0, min(1, lo[i] + (hi[i] - lo[i]) * k)) * 255) for i in range(3))
    im.save(path)


def crop(name, per_m2, lo, hi, lean, head, bow, stem, ear):
    rng = random.Random(name)
    verts, faces, uvs = [], [], []
    for _ in range(int(per_m2 * PATCH * PATCH)):
        x, y = (rng.random() - 0.5) * PATCH, (rng.random() - 0.5) * PATCH
        wave = 0.5 + 0.25 * math.sin(x * 0.9) * math.cos(y * 1.3)
        stalk(rng, x, y, lo + (hi - lo) * max(0, min(1, wave + rng.uniform(-0.25, 0.25))), lean * rng.uniform(0.5, 1.4),
              head * rng.uniform(0.8, 1.2), bow * rng.uniform(0.7, 1.3), verts, faces, uvs)
    folder = export(name, verts, faces, uvs)
    crop_texture(folder / f"{name}_basecolor.png", *stem, *ear)
    save_material(folder, name, f"{name}_basecolor.png", rough=0.7, double=True)


# ------------------------------------------------------------------ trees and shrubs
def blob(rng, cx, cy, cz, r, verts, faces, uvs, u0, u1, rings=6, segs=9, squash=0.85):
    """A lumpy sphere of leaves (or a cylinder when r is a tuple: trunk)."""
    start = len(verts)
    for i in range(rings + 1):
        th = math.pi * i / rings
        for j in range(segs):
            ph = math.tau * j / segs
            k = 1.0 + 0.18 * math.sin(3 * ph + i) * math.sin(2 * th + j) + rng.uniform(-0.06, 0.06)
            verts.append((cx + r * k * math.sin(th) * math.cos(ph), cy + r * k * math.sin(th) * math.sin(ph),
                          cz + r * squash * k * math.cos(th)))
            uvs.append((u0 + (u1 - u0) * j / segs, i / rings))
    for i in range(rings):
        for j in range(segs):
            a = start + i * segs + j
            b = start + i * segs + (j + 1) % segs
            faces.append((a, b, b + segs, a + segs))


def trunk(x, y, z0, z1, r0, r1, verts, faces, uvs, segs=8):
    start = len(verts)
    for k, (z, r) in enumerate(((z0, r0), (z1, r1))):
        for j in range(segs):
            a = math.tau * j / segs
            verts.append((x + r * math.cos(a), y + r * math.sin(a), z))
            uvs.append((0.48 * j / segs, k * 1.0))
    for j in range(segs):
        a, b = start + j, start + (j + 1) % segs
        faces.append((a, b, b + segs, a + segs))


def tree_texture(path):
    im = Image.new("RGB", (512, 256))
    d = ImageDraw.Draw(im)
    rng = random.Random(7)
    d.rectangle((0, 0, 255, 255), fill=(74, 58, 42))
    for _ in range(220):
        x = rng.randrange(256)
        d.line((x, 0, x + rng.randrange(-6, 6), 255), fill=(52 + rng.randrange(25), 40 + rng.randrange(18), 30), width=2)
    d.rectangle((256, 0, 511, 255), fill=(52, 74, 34))
    for _ in range(2600):
        x, y = 256 + rng.randrange(256), rng.randrange(256)
        g = rng.randrange(40)
        d.ellipse((x, y, x + 6, y + 4), fill=(40 + g, 66 + g, 26 + g // 2))
    im.filter(ImageFilter.GaussianBlur(0.6)).save(path)


def field_tree(name, height, crown, lumps, seed):
    rng = random.Random(seed)
    verts, faces, uvs = [], [], []
    trunk(0, 0, 0, height * 0.55, crown * 0.11, crown * 0.07, verts, faces, uvs)
    for _ in range(lumps):
        a = rng.random() * math.tau
        rr = crown * rng.uniform(0.2, 0.55)
        blob(rng, math.cos(a) * rr, math.sin(a) * rr, height * rng.uniform(0.6, 0.82), crown * rng.uniform(0.45, 0.7),
             verts, faces, uvs, 0.52, 1.0)
    blob(rng, 0, 0, height * 0.8, crown * 0.7, verts, faces, uvs, 0.52, 1.0)
    folder = export(name, verts, faces, uvs)
    tree_texture(folder / f"{name}_basecolor.png")
    save_material(folder, name, f"{name}_basecolor.png", rough=0.85)


# ------------------------------------------------------------------ barn and shed
def box(x0, y0, z0, x1, y1, z1, verts, faces, uvs, u0, u1, tile=4.0):
    """A box, faces outward, UVs from world size (planks run vertically), squeezed into [u0, u1] horizontally."""
    c = [(x0, y0, z0), (x1, y0, z0), (x1, y1, z0), (x0, y1, z0), (x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1)]
    for quad, (ax, bx) in (((0, 1, 5, 4), (x1 - x0, z1 - z0)), ((1, 2, 6, 5), (y1 - y0, z1 - z0)), ((2, 3, 7, 6), (x1 - x0, z1 - z0)),
                           ((3, 0, 4, 7), (y1 - y0, z1 - z0)), ((4, 5, 6, 7), (x1 - x0, y1 - y0))):
        s = len(verts)
        for k, vi in enumerate(quad):
            verts.append(c[vi])
            uu = (0, 1, 1, 0)[k] * ax / tile
            vv = (0, 0, 1, 1)[k] * bx / tile
            uvs.append((u0 + (u1 - u0) * (uu % 1.0 if uu < 1 else min(uu, 8) / 8), vv))
        faces.append(tuple(range(s, s + 4)))


def quad(p, verts, faces, uvs, uv):
    s = len(verts)
    verts += p
    uvs += uv
    faces.append(tuple(range(s, s + len(p))))


def barn_texture(path):
    """u 0..0.5 red planks with white trim lines, 0.5..0.75 dark roof, 0.75..1 weathered grey wood."""
    im = Image.new("RGB", (1024, 512))
    d = ImageDraw.Draw(im)
    rng = random.Random(3)
    d.rectangle((0, 0, 511, 511), fill=(128, 40, 32))
    for x in range(0, 512, 24):
        d.line((x, 0, x, 511), fill=(84, 24, 20), width=2)
        for _ in range(6):
            y = rng.randrange(512)
            d.line((x + 3, y, x + 20, y + rng.randrange(-2, 3)), fill=(110 + rng.randrange(30), 34, 28), width=1)
    d.rectangle((512, 0, 767, 511), fill=(58, 56, 54))
    for y in range(0, 512, 18):
        d.line((512, y, 767, y), fill=(42, 40, 39), width=3)
    d.rectangle((768, 0, 1023, 511), fill=(120, 110, 96))
    for x in range(768, 1024, 20):
        d.line((x, 0, x, 511), fill=(92, 84, 72), width=2)
    im.filter(ImageFilter.GaussianBlur(0.5)).save(path)


def barn(name, w, l, wall, ridge, door):
    """Walls as thin boxes with a door gap in each gable end; a gable roof; the inside open and empty."""
    verts, faces, uvs = [], [], []
    t = 0.18
    red = (0.0, 0.5)
    hw, hl = w / 2, l / 2
    # Long walls
    box(-hw, -hl, 0, -hw + t, hl, wall, verts, faces, uvs, *red)
    box(hw - t, -hl, 0, hw, hl, wall, verts, faces, uvs, *red)
    # Gable ends with a door gap (door wide x 0.8*wall tall)
    for y in (-hl, hl - t):
        box(-hw, y, 0, -door / 2, y + t, wall, verts, faces, uvs, *red)
        box(door / 2, y, 0, hw, y + t, wall, verts, faces, uvs, *red)
        box(-door / 2, y, wall * 0.82, door / 2, y + t, wall, verts, faces, uvs, *red)
        # gable triangle, both faces
        for yy, order in ((y, 1), (y + t, -1)):
            p = [(-hw, yy, wall), (hw, yy, wall), (0, yy, ridge)]
            quad(p if order > 0 else p[::-1], verts, faces, uvs, [(0, 0), (0.5, 0), (0.25, 1)] if order > 0 else [(0.25, 1), (0.5, 0), (0, 0)])
    # Roof: two slopes, overhanging, both sides drawn
    o = 0.5
    for side in (-1, 1):
        a, b = (side * (hw + o), -hl - o, wall - o * (ridge - wall) / hw), (0, -hl - o, ridge)
        c2, d2 = (0, hl + o, ridge), (side * (hw + o), hl + o, a[2])
        top = [a, b, c2, d2] if side < 0 else [b, a, d2, c2]
        quad(top, verts, faces, uvs, [(0.5, 0), (0.75, 0), (0.75, 1), (0.5, 1)])
        quad(top[::-1], verts, faces, uvs, [(0.5, 1), (0.75, 1), (0.75, 0), (0.5, 0)])
    # Open doors, swung out flat against the end walls
    for y in (-hl - 0.06, hl + 0.06):
        box(-door / 2 - door / 2, y - 0.05, 0, -door / 2, y + 0.05, wall * 0.8, verts, faces, uvs, 0.76, 1.0)
        box(door / 2, y - 0.05, 0, door, y + 0.05, wall * 0.8, verts, faces, uvs, 0.76, 1.0)
    folder = export(name, verts, faces, uvs)
    barn_texture(folder / f"{name}_basecolor.png")
    save_material(folder, name, f"{name}_basecolor.png", rough=0.85, double=True)


def ground_materials():
    """The road and soil reuse the catalog's dirt texture; water is a dark, glassy still surface."""
    mats = ROOT / "Assets" / "Materials" / "Outdoor"
    base = "@gemroot:Atom_Feature_Common@/Assets/Materials/Types/StandardPBR.materialtype"
    for name, values in {
        "field_road": {"baseColor.color": [0.78, 0.68, 0.55, 1], "baseColor.textureMap": "../../Textures/Catalog/dirt_basecolor.png",
                       "normal.textureMap": "../../Textures/Catalog/dirt_normal.png", "uv.tileU": 2.5, "uv.tileV": 2.5, "roughness.factor": 0.95},
        "field_soil": {"baseColor.color": [0.55, 0.47, 0.36, 1], "baseColor.textureMap": "../../Textures/Catalog/dirt_basecolor.png",
                       "normal.textureMap": "../../Textures/Catalog/dirt_normal.png", "uv.tileU": 5.0, "uv.tileV": 5.0, "roughness.factor": 0.95},
        "field_water": {"baseColor.color": [0.16, 0.2, 0.22, 1], "roughness.factor": 0.04, "metallic.factor": 0.0, "specularF0.factor": 0.6},
    }.items():
        json.dump({"materialType": base, "materialTypeVersion": 5, "propertyValues": values}, open(mats / f"{name}.material", "w"), indent=4)


if __name__ == "__main__":
    OUT.mkdir(parents=True, exist_ok=True)
    crop("WheatPatch", 13, 0.9, 1.25, 0.08, 0.11, 0.25, ((0.42, 0.38, 0.18), (0.78, 0.66, 0.34)), ((0.62, 0.50, 0.24), (0.86, 0.72, 0.40)))
    crop("BarleyPatch", 12, 0.75, 1.05, 0.12, 0.09, 1.1, ((0.46, 0.46, 0.26), (0.80, 0.76, 0.52)), ((0.70, 0.66, 0.44), (0.90, 0.86, 0.64)))
    field_tree("FieldTree", 8.5, 3.2, 7, 11)
    field_tree("FieldShrub", 2.2, 1.5, 3, 12)
    barn("Barn", 10.0, 14.0, 4.2, 7.2, 3.6)
    barn("Shed", 3.0, 4.0, 2.4, 3.3, 1.2)
    ground_materials()
