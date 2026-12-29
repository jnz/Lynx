"""Pictures of the finished MD5 files, seen from the eye of the player.

usage: GAME=game/baselynx/model blender -b -P preview.py -- <output> <weapon> <clip>:<seconds> ...
VIEW=x,y,z,tx,ty,tz (meters) looks from another place.
"""
import bpy, math, os, re, sys
import numpy as np
from mathutils import Matrix, Vector
GAME = os.environ['GAME']; out, name, *shots = sys.argv[sys.argv.index('--') + 1:]
num = r'\(\s*([-\d.e]+)\s+([-\d.e]+)\s+([-\d.e]+)\s*\)'
def rotation(q):
    x, y, z = q; w = -math.sqrt(max(0, 1 - x*x - y*y - z*z))
    return np.array([[1-2*(y*y+z*z), 2*(x*y-z*w), 2*(x*z+y*w)], [2*(x*y+z*w), 1-2*(x*x+z*z), 2*(y*z-x*w)], [2*(x*z-y*w), 2*(y*z+x*w), 1-2*(x*x+y*y)]])
def load(path):
    text = open(path).read(); fps = int(re.search(r'frameRate (\d+)', text)[1])
    info = [(int(p), int(f), int(s)) for p, f, s in re.findall(r'"[^"]*"\s+(-?\d+) (\d+) (\d+)', text)]
    base = np.array(re.findall(num + r'\s*' + num, re.search(r'baseframe \{(.*?)\n\}', text, re.S)[1]), float); frames = []
    for block in re.findall(r'\nframe \d+ \{(.*?)\}', text, re.S):
        data = [float(x) for x in block.split()]; world = []
        for (p, f, s), b in zip(info, base):
            v = b.copy()
            for i in range(6):
                if f & (1 << i): v[i] = data[s]; s += 1
            m = np.eye(4); m[:3, :3] = rotation(v[3:]); m[:3, 3] = v[:3]; world.append(m if p < 0 else world[p] @ m)
        frames.append(np.array(world))
    return fps, frames
bpy.ops.wm.read_factory_settings(use_empty=True)
root = os.path.join(GAME, name); text = open('%s/%s.md5mesh' % (root, name)).read(); objs = []
for block in text.split('mesh {')[1:]:
    shader = re.search(r'shader "([^"]+)"', block)[1]
    W = np.array([l.replace('(', '').replace(')', '').split()[2:7] for l in block.splitlines() if l.startswith('\tweight ')], float)
    V = np.array([l.replace('(', '').replace(')', '').split()[2:6] for l in block.splitlines() if l.startswith('\tvert ')], float)
    T = [list(map(int, t[::-1])) for t in re.findall(r'\ttri \d+ (\d+) (\d+) (\d+)', block)]
    me = bpy.data.meshes.new(shader); me.from_pydata([(0, 0, 0)]*len(V), [], T); uv = me.uv_layers.new()
    for l in me.loops: uv.data[l.index].uv = (V[l.vertex_index, 0], 1 - V[l.vertex_index, 1])
    for p in me.polygons: p.use_smooth = True
    o = bpy.data.objects.new(shader, me); bpy.context.collection.objects.link(o)
    m = bpy.data.materials.new(shader); m.use_nodes = True; me.materials.append(m); t = m.node_tree; b = t.nodes['Principled BSDF']
    def tex(s):
        n = t.nodes.new('ShaderNodeTexImage'); n.image = bpy.data.images.load(os.path.abspath('%s/%s%s.jpg' % (root, shader, s)))
        if s: n.image.colorspace_settings.name = 'Non-Color'
        return n.outputs[0]
    t.links.new(tex(''), b.inputs['Base Color']); s = t.nodes.new('ShaderNodeSeparateColor'); t.links.new(tex('_orm'), s.inputs[0])
    t.links.new(s.outputs[1], b.inputs['Roughness']); t.links.new(s.outputs[2], b.inputs['Metallic'])
    n = t.nodes.new('ShaderNodeNormalMap'); t.links.new(tex('_bump'), n.inputs[1]); t.links.new(n.outputs[0], b.inputs['Normal'])
    objs.append((o, W, V[:, 2:].astype(int)))
sc = bpy.context.scene; cam = sc.camera = bpy.data.objects.new('c', bpy.data.cameras.new('c')); sc.collection.objects.link(cam)
cam.data.clip_start = .3; cam.data.angle = math.radians(90)
cam.matrix_world = Matrix(((0, 0, -1, 0), (-1, 0, 0, 0), (0, 1, 0, 0), (0, 0, 0, 1)))
if 'VIEW' in os.environ:
    v = [float(x)*58 for x in os.environ['VIEW'].split(',')]; a, b = Vector(v[:3]), Vector(v[3:])
    cam.location = a; cam.rotation_euler = (a - b).to_track_quat('Z', 'Y').to_euler(); cam.data.angle = math.radians(50)
w = sc.world = bpy.data.worlds.new('w'); w.use_nodes = True; w.node_tree.nodes['Background'].inputs[0].default_value = (.42, .47, .52, 1); w.node_tree.nodes['Background'].inputs[1].default_value = .55
l = bpy.data.objects.new('s', bpy.data.lights.new('s', 'SUN')); l.data.energy = 3.5; l.data.angle = .1; l.rotation_euler = (-.5, -.6, 0); sc.collection.objects.link(l)
sc.render.engine = 'CYCLES'; sc.cycles.samples = int(os.environ.get('SAMPLES', 12)); sc.cycles.use_denoising = True
sc.render.resolution_x, sc.render.resolution_y = map(int, os.environ.get('SIZE', '640x480').split('x')); anims = {}
for i, shot in enumerate(shots):
    clip, t = shot.split(':')
    if clip not in anims: anims[clip] = load('%s/%s.md5anim' % (root, clip))
    fps, frames = anims[clip]; world = frames[min(round(float(t)*fps), len(frames) - 1)]
    for o, W, V in objs:
        M = world[W[:, 0].astype(int)]; p = (M[:, :3, 3] + np.einsum('ijk,ik->ij', M[:, :3, :3], W[:, 2:]))*W[:, 1:2]
        o.data.vertices.foreach_set('co', np.add.reduceat(p, V[:, 0]).astype(np.float32).ravel()); o.data.update()
    sc.render.filepath = os.path.abspath('%s_%02i.png' % (out, i)); bpy.ops.render.render(write_still=True)
