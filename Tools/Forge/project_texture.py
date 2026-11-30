"""Blender half of forge_to_game.py: decimate, UV, project the picture (front onto faces toward -Y, back onto the
rest), bake it into one colour map, export a textured GLB.
  python3 project_texture.py -- SRC FRONT BACK OUT X0 X1 Y0 Y1 FACES      (X0..Y1: the outline's box, 0..1 of the picture)
"""
import math
import sys

import bpy
import mathutils

argv = sys.argv[sys.argv.index("--") + 1:]
src, front, back, out = argv[:4]
X0, X1, Y0, Y1 = (float(a) for a in argv[4:8])
FACES = int(argv[8])
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.gltf(filepath=src)
meshes = [o for o in bpy.context.scene.objects if o.type == "MESH"]
for o in bpy.context.scene.objects:
    o.select_set(o in meshes)
bpy.context.view_layer.objects.active = meshes[0]
if len(meshes) > 1:
    bpy.ops.object.join()
ob = bpy.context.view_layer.objects.active
bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
if len(ob.data.polygons) > FACES:
    dec = ob.modifiers.new("d", "DECIMATE")
    dec.ratio = FACES / len(ob.data.polygons)
    bpy.ops.object.modifier_apply(modifier="d")
bpy.ops.object.shade_smooth()
bpy.ops.object.mode_set(mode="EDIT")
bpy.ops.mesh.select_all(action="SELECT")
bpy.ops.uv.smart_project(angle_limit=math.radians(66), island_margin=0.004)
bpy.ops.object.mode_set(mode="OBJECT")
bb = [ob.matrix_world @ mathutils.Vector(v) for v in ob.bound_box]
xmin, xmax = min(v.x for v in bb), max(v.x for v in bb)
zmin, zmax = min(v.z for v in bb), max(v.z for v in bb)
sx, sz = (X1 - X0) / (xmax - xmin), (Y1 - Y0) / (zmax - zmin)
mat = bpy.data.materials.new("forge")
mat.use_nodes = True
N, L = mat.node_tree.nodes, mat.node_tree.links
for n in list(N):
    N.remove(n)
geo = N.new("ShaderNodeNewGeometry")
sep = N.new("ShaderNodeSeparateXYZ")
L.new(geo.outputs["Position"], sep.inputs[0])


def lin(inp, a, b):
    m = N.new("ShaderNodeMath")
    m.operation = "MULTIPLY_ADD"
    L.new(inp, m.inputs[0])
    m.inputs[1].default_value = a
    m.inputs[2].default_value = b
    return m.outputs[0]


u = lin(sep.outputs["X"], sx, X0 - xmin * sx)
v = lin(sep.outputs["Z"], sz, 1 - Y1 - zmin * sz)
comb = N.new("ShaderNodeCombineXYZ")
L.new(u, comb.inputs[0])
L.new(v, comb.inputs[1])


def img(path, mirror=False):
    t = N.new("ShaderNodeTexImage")
    t.image = bpy.data.images.load(path)
    t.extension = "EXTEND"
    t.interpolation = "Cubic"
    if mirror:
        m = N.new("ShaderNodeMath")
        m.operation = "SUBTRACT"
        m.inputs[0].default_value = 1.0
        L.new(u, m.inputs[1])
        c2 = N.new("ShaderNodeCombineXYZ")
        L.new(m.outputs[0], c2.inputs[0])
        L.new(v, c2.inputs[1])
        L.new(c2.outputs[0], t.inputs[0])
    else:
        L.new(comb.outputs[0], t.inputs[0])
    return t


tf, tb = img(front), img(back, mirror=True)
sn = N.new("ShaderNodeSeparateXYZ")
L.new(geo.outputs["Normal"], sn.inputs[0])
wgt = N.new("ShaderNodeMapRange")
L.new(sn.outputs["Y"], wgt.inputs[0])
wgt.inputs[1].default_value, wgt.inputs[2].default_value = 0.25, -0.25
wgt.inputs[3].default_value, wgt.inputs[4].default_value = 0.0, 1.0
mix = N.new("ShaderNodeMix")
mix.data_type = "RGBA"
L.new(wgt.outputs[0], mix.inputs["Factor"])
L.new(tb.outputs["Color"], mix.inputs[6])
L.new(tf.outputs["Color"], mix.inputs[7])
em = N.new("ShaderNodeEmission")
L.new(mix.outputs[2], em.inputs[0])
o = N.new("ShaderNodeOutputMaterial")
L.new(em.outputs[0], o.inputs[0])
bake = bpy.data.images.new("color_forge", 2048, 2048)
tn = N.new("ShaderNodeTexImage")
tn.image = bake
N.active = tn
ob.data.materials.clear()
ob.data.materials.append(mat)
sc = bpy.context.scene
sc.render.engine = "CYCLES"
sc.cycles.device = "CPU"
sc.cycles.samples = 1
sc.render.bake.margin = 8
bpy.ops.object.bake(type="EMIT")
for n in list(N):
    N.remove(n)
bs = N.new("ShaderNodeBsdfPrincipled")
t = N.new("ShaderNodeTexImage")
t.image = bake
L.new(t.outputs["Color"], bs.inputs["Base Color"])
# a flat normal map and an occlusion/roughness/metal map (no occlusion, rough, not metal), the maps make_static.py wants
flat = bpy.data.images.new("normalgl_forge", 8, 8)
flat.pixels = [0.5, 0.5, 1.0, 1.0] * 64
orm = bpy.data.images.new("orm_forge", 8, 8)
orm.pixels = [1.0, 0.82, 0.0, 1.0] * 64
for im in (flat, orm):
    im.pack()
tn2 = N.new("ShaderNodeTexImage")
tn2.image = flat
tn2.image.colorspace_settings.name = "Non-Color"
nm = N.new("ShaderNodeNormalMap")
L.new(tn2.outputs["Color"], nm.inputs["Color"])
L.new(nm.outputs["Normal"], bs.inputs["Normal"])
tn3 = N.new("ShaderNodeTexImage")
tn3.image = orm
tn3.image.colorspace_settings.name = "Non-Color"
sp = N.new("ShaderNodeSeparateColor")
L.new(tn3.outputs["Color"], sp.inputs[0])
L.new(sp.outputs[1], bs.inputs["Roughness"])
L.new(sp.outputs[2], bs.inputs["Metallic"])
o = N.new("ShaderNodeOutputMaterial")
L.new(bs.outputs[0], o.inputs[0])
bake.pack()
bpy.ops.export_scene.gltf(filepath=out, export_format="GLB", use_selection=False)
print("faces", len(ob.data.polygons))
