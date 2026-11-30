import bpy, sys, math
argv=sys.argv[sys.argv.index('--')+1:]; src,out=argv[0],argv[1]
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.gltf(filepath=src)
obs=[o for o in bpy.context.scene.objects if o.type=='MESH']
import mathutils
mn=mathutils.Vector((1e9,)*3); mx=-mn
for o in obs:
    for v in o.bound_box:
        w=o.matrix_world@mathutils.Vector(v); mn=mathutils.Vector(map(min,mn,w)); mx=mathutils.Vector(map(max,mx,w))
print('bounds',mn,mx)
c=(mn+mx)/2; h=max(mx-mn)
sc=bpy.context.scene; sc.render.engine='BLENDER_WORKBENCH'; sc.render.resolution_x=1600; sc.render.resolution_y=900
sc.display.shading.light='STUDIO'; sc.display.shading.color_type='TEXTURE' if len(argv)>2 else 'MATERIAL'
cam=bpy.data.cameras.new('c'); cam.type='ORTHO'; cam.ortho_scale=h*1.1*16/9/2*1.0
import os
views=[(0,'front'),(90,'side'),(180,'back'),(45,'three')]
from PIL import Image
tiles=[]
for ang,name in views:
    co=bpy.data.objects.new('cam',cam); sc.collection.objects.link(co); sc.camera=co
    a=math.radians(ang); d=h*3
    # glTF import: Y up -> Blender Z up; figure faces -Y in Blender usually
    co.location=(c.x+d*math.sin(a), c.y-d*math.cos(a), c.z)
    co.rotation_euler=(math.radians(90),0,a)
    cam.ortho_scale=h*1.15
    sc.render.resolution_x=600; sc.render.resolution_y=900
    p=f'/tmp/lk_{name}.png'; sc.render.filepath=p; bpy.ops.render.render(write_still=True); tiles.append(p)
ims=[Image.open(p) for p in tiles]; W=Image.new('RGB',(2400,900),(40,40,40))
for i,im in enumerate(ims): W.paste(im.convert('RGB'),(i*600,0))
W.save(out)
