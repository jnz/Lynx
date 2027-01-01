"""Calculates the indirect light of a level with Cycles, started by build.py"""
import os
import sys
import bpy
import numpy as np
from mathutils import Vector
from mathutils.bvhtree import BVHTree

WORK, SAMPLES = sys.argv[sys.argv.index('--')+1:][:2]
SKY = (0.050, 0.068, 0.095)     # a cloudy night above a town
LAMP = 2.2                      # power of a lamp: this * radius^2

d = np.load(os.path.join(WORK, 'scene.npz'))
size = int(d['size'])
bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene
scene.render.engine = 'CYCLES'
scene.cycles.device = 'CPU'
scene.cycles.samples = int(SAMPLES)
scene.cycles.max_bounces = 5
scene.cycles.diffuse_bounces = 5
scene.cycles.caustics_reflective = scene.cycles.caustics_refractive = False
scene.cycles.sample_clamp_indirect = 3.0
scene.cycles.use_denoising = False
scene.world = bpy.data.worlds.new('sky')
scene.world.use_nodes = True
background = next(n for n in scene.world.node_tree.nodes if n.type == 'BACKGROUND')

image = bpy.data.images.new('light', size, size, alpha=True, float_buffer=True)
image.colorspace_settings.name = 'Non-Color'
glow = []


def make_material(name, color, emission):
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    t = m.node_tree
    t.nodes.clear()
    out, diffuse, tex = (t.nodes.new(x) for x in ('ShaderNodeOutputMaterial', 'ShaderNodeBsdfDiffuse', 'ShaderNodeTexImage'))
    diffuse.inputs['Color'].default_value = (*np.minimum(color, 0.8), 1)
    t.links.new(diffuse.outputs[0], out.inputs[0])
    if emission > 0:
        add, e = t.nodes.new('ShaderNodeAddShader'), t.nodes.new('ShaderNodeEmission')
        e.inputs['Color'].default_value = (*color, 1)
        t.links.new(diffuse.outputs[0], add.inputs[0]); t.links.new(e.outputs[0], add.inputs[1]); t.links.new(add.outputs[0], out.inputs[0])
        glow.append((e, emission))
    tex.image = image
    t.nodes.active = tex
    return m


def add_mesh(name, polygons, uv, index, materials):
    k = polygons.shape[1]
    p = polygons.reshape(-1, 3)[:, [0, 2, 1]]*np.array([1, -1, 1], np.float32)     # z is up in Blender
    mesh = bpy.data.meshes.new(name)
    mesh.vertices.add(len(p)); mesh.vertices.foreach_set('co', p.ravel())
    mesh.loops.add(len(p)); mesh.loops.foreach_set('vertex_index', np.arange(len(p)))
    mesh.polygons.add(len(polygons)); mesh.polygons.foreach_set('loop_start', np.arange(len(polygons))*k); mesh.polygons.foreach_set('loop_total', np.full(len(polygons), k))
    for m in materials: mesh.materials.append(m)
    mesh.polygons.foreach_set('material_index', index)
    l = mesh.uv_layers.new(name='light')
    l.data.foreach_set('uv', uv.reshape(-1, 2).ravel())
    mesh.update(calc_edges=True)
    o = bpy.data.objects.new(name, mesh)
    scene.collection.objects.link(o)
    return o


materials = [make_material('m%i' % i, c[:3], c[3]) for i, c in enumerate(d['color'])]
solid = d['solid']
walls = add_mesh('walls', d['tri'][solid], d['uv'][solid], d['surface'][solid], materials)
details = add_mesh('details', d['tri'][~solid], d['uv'][~solid], d['surface'][~solid], materials)
boxes = add_mesh('boxes', d['quads'], d['quv'], np.zeros(len(d['quads']), int), [make_material('box', np.array((.5, .5, .5)), 0)])
for v in ('camera', 'diffuse', 'glossy', 'transmission', 'shadow', 'volume_scatter'): setattr(boxes, 'visible_'+v, False)
lamps = []
for x, y, z, radius, r, g, b in d['lights']:
    l = bpy.data.lights.new('lamp', 'POINT')
    l.energy = LAMP*radius*radius; l.color = (r, g, b); l.shadow_soft_size = 0.15
    o = bpy.data.objects.new('lamp', l); o.location = (x, -z, y)
    scene.collection.objects.link(o); lamps.append(o)


def bake(lamp, passes):
    """lamp: only the lamps, otherwise only the sky and everything that glows"""
    background.inputs['Color'].default_value = (0, 0, 0, 1) if lamp else (*SKY, 1)
    for e, power in glow: e.inputs['Strength'].default_value = 0 if lamp else power
    for o in lamps: o.hide_render = not lamp
    image.pixels.foreach_set(np.full(size*size*4, -1, np.float32))
    for o in (walls, boxes):
        for x in scene.objects: x.select_set(x == o)
        bpy.context.view_layer.objects.active = o
        bpy.ops.object.bake(type='DIFFUSE', pass_filter=passes, margin=0, use_clear=False)
    a = np.empty(size*size*4, np.float32)
    image.pixels.foreach_get(a)
    return a.reshape(size, size, 4)[..., :3].copy()


a = bake(True, {'INDIRECT'})
b = bake(False, {'DIRECT', 'INDIRECT'})
known = (a.min(2) >= 0) & (b.min(2) >= 0)

# Pixels inside of a wall are black and don't count: from there, we see the back of a polygon
t = np.load(os.path.join(WORK, 'texels.npz'))
pos, normal = t['pos'], t['normal']
tree = BVHTree.FromPolygons([tuple(p) for p in d['tri'][solid].reshape(-1, 3).tolist()], np.arange(3*solid.sum()).reshape(-1, 3).tolist())
dark = known & ((a+b).sum(2) < 0.03) & np.isfinite(pos[..., 1])
for y, x in zip(*np.nonzero(dark)):
    n = Vector(normal[y, x].tolist())
    hit = tree.ray_cast(Vector(pos[y, x].tolist())+n*0.02, n)
    if hit[0] is not None and hit[1].dot(n) > 0: known[y, x] = False
np.savez(os.path.join(WORK, 'baked.npz'), light=np.where(known[..., None], a+b, 0), known=known, lamps=a, sky=b)
print('done')
