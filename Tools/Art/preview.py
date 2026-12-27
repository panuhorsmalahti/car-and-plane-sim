"""Quick look at the meshes built so far: preview(path, eye, target, layers) in game centimetres."""
import bpy
from mathutils import Vector
import model


def preview(path, eye, target, layers, lens=45, size=(1200, 760), offsets={}):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    for (layer, finish), (pts, faces, smooth, uvs) in model.meshes.items():
        if layer not in layers: continue
        for at in offsets.get(layer, [(0, 0, 0)]):
            data = bpy.data.meshes.new(layer)
            data.from_pydata([(p.x+at[0], -p.y-at[1], p.z+at[2]) for p in pts], [], [f[::-1] for f in faces])
            data.polygons.foreach_set('use_smooth', smooth)
            thing = bpy.data.objects.new(layer, data)
            scene.collection.objects.link(thing)
            mat = bpy.data.materials.get(finish) or bpy.data.materials.new(finish)
            values = model.paint[finish]
            mat.use_nodes = True
            node = mat.node_tree.nodes['Principled BSDF']
            node.inputs['Base Color'].default_value = (*values[:3], 1)
            node.inputs['Metallic'].default_value = values[3]
            node.inputs['Roughness'].default_value = values[4]
            data.materials.append(mat)
    ground = bpy.data.meshes.new('ground')
    ground.from_pydata([(-9e4, -9e4, 0), (9e4, -9e4, 0), (9e4, 9e4, 0), (-9e4, 9e4, 0)], [], [(0, 1, 2, 3)])
    scene.collection.objects.link(bpy.data.objects.new('ground', ground))
    world = bpy.data.worlds.new('sky'); scene.world = world
    world.use_nodes = True
    world.node_tree.nodes['Background'].inputs[0].default_value = (.45, .6, .8, 1)
    sun = bpy.data.objects.new('sun', bpy.data.lights.new('sun', 'SUN'))
    sun.data.energy = 3.5; sun.rotation_euler = (.75, .25, .6)
    scene.collection.objects.link(sun)
    cam = bpy.data.objects.new('cam', bpy.data.cameras.new('cam'))
    e, t = (Vector((p[0], -p[1], p[2])) for p in (eye, target))
    cam.location = e
    cam.rotation_euler = (t-e).to_track_quat('-Z', 'Y').to_euler()
    cam.data.lens = lens; cam.data.clip_end = 1e6; cam.data.clip_start = 1
    scene.collection.objects.link(cam)
    scene.camera = cam
    scene.render.engine = 'BLENDER_EEVEE'
    scene.eevee.taa_render_samples = 16
    scene.view_settings.view_transform = 'Standard'
    scene.render.resolution_x, scene.render.resolution_y = size
    scene.render.filepath = path
    bpy.ops.render.render(write_still=True)
