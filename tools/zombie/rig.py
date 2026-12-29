"""Skeleton and weights for the zombie, writes model/zombie/zombie.md5mesh.

The body is "Male City Zombie" by Rikindle3D, CC0 (opengameart.org). Only the
mesh and the textures are used: its skeleton, weights and animations are not.

usage (in the main folder):
  SRC=<folder with InfectedCityMan.fbx> blender -b --factory-startup -P tools/zombie/rig.py
  python3 tools/zombie/animate.py     # the movements
  python3 tools/zombie/crawler.py     # the same for the crawler
  python3 tools/zombie/variants.py    # the other zombies
"""
import bpy, os
import numpy as np
from collections import defaultdict
from PIL import Image

SRC = os.environ['SRC']
OUT = os.environ.get('OUT', 'game/baselynx/model/zombie')
SCALE = 4.1/1.80/.055 # MD5 units per meter
RATIO = .24           # of the triangles
# Joints, measured from cross sections of the mesh. Meters, x forward, y left, z up
JOINTS = {
    'origin':   (None, (0, 0, 0)),
    'pelvis':   ('origin', (.015, 0, .960)),
    'belly':    ('pelvis', (.030, 0, 1.080)),
    'chest':    ('belly', (.000, 0, 1.250)),
    'neck':     ('chest', (-.045, 0, 1.490)),
    'head':     ('neck', (-.005, 0, 1.590)),
}
for s, m in (('L', 1), ('R', -1)):
    JOINTS.update({
        'shoulder' + s: ('chest', (-.035, m*.045, 1.450)),
        'arm' + s:      ('shoulder' + s, (-.052, m*.190, 1.422)),
        'forearm' + s:  ('arm' + s, (-.064, m*.470, 1.414)),
        'hand' + s:     ('forearm' + s, (-.052, m*.720, 1.404)),
        'fingers' + s:  ('hand' + s, (-.030, m*.820, 1.394)),
        'thigh' + s:    ('pelvis', (.012, m*.092, .915)),
        'shin' + s:     ('thigh' + s, (-.006, m*.100, .500)),
        'foot' + s:     ('shin' + s, (-.045, m*.088, .090)),
        'toes' + s:     ('foot' + s, (.085, m*.100, .025)),
    })
ENDS = {'head': (.01, 0, 1.79), 'pelvis': (.03, 0, 1.08)}
for s, m in (('L', 1), ('R', -1)):
    ENDS['fingers' + s] = (-.045, m*.930, 1.380)
    ENDS['toes' + s] = (.165, m*.105, .020)
NAMES = list(JOINTS)

bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.fbx(filepath=SRC + '/InfectedCityMan.fbx')
source = [o for o in bpy.data.objects if o.type == 'MESH'][0]
# A fresh mesh, nothing but shape, texture coordinates and materials
old = source.data
P = np.array([(source.matrix_world @ v.co)[:] for v in old.vertices])
P = np.stack([-P[:, 1], P[:, 0], P[:, 2]], 1)
me = bpy.data.meshes.new('zombie')
me.from_pydata(P.tolist(), [], [list(p.vertices) for p in old.polygons])
uv = me.uv_layers.new(name='uv')
for a, b in zip(uv.data, old.uv_layers.active.data):
    a.uv = b.uv
for m in old.materials:
    me.materials.append(bpy.data.materials.new(m.name.split('.')[0] + '_'))
for a, b in zip(me.polygons, old.polygons):
    a.material_index = b.material_index
for o in list(bpy.data.objects):
    bpy.data.objects.remove(o)
ob = bpy.data.objects.new('zombie', me)
bpy.context.collection.objects.link(ob)

# Bones
arm = bpy.data.objects.new('rig', bpy.data.armatures.new('rig'))
bpy.context.collection.objects.link(arm)
bpy.context.view_layer.objects.active = arm
bpy.ops.object.mode_set(mode='EDIT')
for n in NAMES[1:]:
    parent, pos = JOINTS[n]
    b = arm.data.edit_bones.new(n)
    children = [c for c in NAMES if JOINTS[c][0] == n]
    b.head = pos
    b.tail = ENDS.get(n) or JOINTS['neck' if n == 'chest' else children[0]][1]
    if parent != 'origin':
        b.parent = arm.data.edit_bones[parent]
bpy.ops.object.mode_set(mode='OBJECT')

# Weights: skin and clothes are many open pieces. A closed hull around all of
# them gets the weights, and every vertex takes them from there.
hull = bpy.data.objects.new('hull', me.copy())
bpy.context.collection.objects.link(hull)
m = hull.modifiers.new('r', 'REMESH')
m.mode, m.voxel_size = 'VOXEL', .012
hull.data = bpy.data.meshes.new_from_object(hull.evaluated_get(bpy.context.evaluated_depsgraph_get()))
hull.modifiers.clear()
def select(*obs):
    bpy.ops.object.select_all(action='DESELECT')
    for o in obs:
        o.select_set(True)
    bpy.context.view_layer.objects.active = obs[-1]
select(hull, arm)
bpy.ops.object.parent_set(type='ARMATURE_AUTO')
W = np.zeros((len(hull.data.vertices), len(NAMES)))
for v in hull.data.vertices:
    for g in v.groups:
        W[v.index, NAMES.index(hull.vertex_groups[g.group].name)] = g.weight
print('hull: %i vertices, %i without weight' % (len(W), (W.sum(1) < .01).sum()))
m = ob.modifiers.new('d', 'DECIMATE')
m.ratio, m.use_collapse_triangulate = RATIO, True
me = bpy.data.meshes.new_from_object(ob.evaluated_get(bpy.context.evaluated_depsgraph_get()))
P = np.array([v.co[:] for v in me.vertices])
H = np.array([v.co[:] for v in hull.data.vertices])
good = W.sum(1) > .01
H, W = H[good], W[good]
VW = np.zeros((len(P), len(NAMES)))
for i in range(0, len(P), 500):
    d = np.linalg.norm(P[i:i+500, None] - H[None], axis=2)
    near = np.argsort(d, 1)[:, :8]
    k = 1/np.maximum(np.take_along_axis(d, near, 1), .002)**2
    VW[i:i+500] = (W[near]*k[..., None]).sum(1)
VW /= VW.sum(1, keepdims=True)

def weights(v):
    top = [j for j in np.argsort(-VW[v])[:4] if VW[v, j] > .02]
    return [(j, VW[v, j]/VW[v, top].sum()) for j in top]
f3 = lambda v: '( %.5f %.5f %.5f )' % tuple(v)
bind = np.array([JOINTS[n][1] for n in NAMES])
data, out, count = me.uv_layers.active.data, [], 0
for i, mat in enumerate(me.materials):
    look, verts, tris = {}, [], []
    for p in me.polygons:
        if p.material_index != i:
            continue
        t = []
        for l in p.loop_indices:
            k = (me.loops[l].vertex_index, round(data[l].uv[0], 5), round(data[l].uv[1], 5))
            if k not in look:
                look[k] = len(verts)
                verts.append(k)
            t.append(look[k])
        tris.append(t[::-1])
    if not tris:
        continue
    count += 1
    ws, lines = [], []
    for n, (v, a, b) in enumerate(verts):
        w = weights(v)
        lines.append('\tvert %i ( %.5f %.5f ) %i %i' % (n, a, 1 - b, len(ws), len(w)))
        ws += ['%i %.4f %s' % (j, x, f3((P[v] - bind[j])*SCALE)) for j, x in w]
    name = 'outfit' if 'Outfit' in mat.name else 'body'
    print(mat.name, '->', name, len(verts), 'vertices', len(tris), 'triangles')
    out += ['mesh {', '\tshader "%s"' % name, '', '\tnumverts %i' % len(verts)] + lines
    out += ['', '\tnumtris %i' % len(tris)] + ['\ttri %i %i %i %i' % (n, *t) for n, t in enumerate(tris)]
    out += ['', '\tnumweights %i' % len(ws)] + ['\tweight %i %s' % x for x in enumerate(ws)] + ['}', '']
head = ['MD5Version 10', 'commandline ""', '', 'numJoints %i' % len(NAMES), 'numMeshes %i' % count, '', 'joints {']
head += ['\t"%s"\t%i %s ( 0 0 0 )' % (n, NAMES.index(JOINTS[n][0]) if JOINTS[n][0] else -1, f3(b*SCALE)) for n, b in zip(NAMES, bind)]
os.makedirs(OUT, exist_ok=True)
open(OUT + '/zombie.md5mesh', 'w').write('\n'.join(head + ['}', ''] + out))

for name, tex in (('body', 'City_Infected_Man_Body1'), ('outfit', 'City_Man_Infected_Outfit1')):
    for s, kind in (('', 'BaseColor'), ('_bump', 'Normal'), ('_orm', 'OcclusionRoughnessMetallic')):
        path = '%s/%s%s.jpg' % (OUT, name, s)
        image = Image.open('%s/InfectedCityMan_%s_%s.png' % (SRC, tex, kind)).convert('RGB').resize((1024, 1024), Image.LANCZOS)
        if os.path.exists(path):
            print(path, 'difference to the old one: %.2f' % np.abs(np.asarray(image, float) - np.asarray(Image.open(path), float)).mean())
        else:
            image.save(path, quality=93, subsampling=0)
