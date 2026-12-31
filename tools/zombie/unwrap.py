"""New texture coordinates for model/zombie/zombie.md5mesh, and everything that
textures.py needs to know about the surface. The head gets the most pixels, the
skin below the clothes almost none.

usage (in the main folder): OUT=<folder> blender -b --factory-startup -P tools/zombie/unwrap.py
Then: textures.py, variants.py
"""
import os
import sys
import numpy as np
import bpy
from mathutils import Vector
from mathutils.bvhtree import BVHTree
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from md5 import Model

PATH = 'game/baselynx/model/zombie/zombie.md5mesh'
OUT = os.environ['OUT']
SIZE = 2048

model = Model(PATH)
bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene


def weld(m):
    _, first, inv = np.unique(np.round(m['P'], 3), axis=0, return_index=True, return_inverse=True)
    t = inv.ravel()[m['tris']]
    good = (t[:, 0] != t[:, 1]) & (t[:, 1] != t[:, 2]) & (t[:, 0] != t[:, 2])
    return m['P'][first], m['W'][first], t[good]


def components(count, tris):
    c = np.arange(count)
    while True:
        low = c[tris].min(1)
        new = c.copy()
        for k in range(3):
            np.minimum.at(new, tris[:, k], low)
        if (new == c).all():
            return c
        c = new


parts = [weld(m) for m in model.meshes]
cloth = BVHTree.FromPolygons([Vector(p) for p in parts[0][0]], parts[0][2].tolist())


def groups(k, P, W, T):
    """Scale of the texture for every triangle. Different ones are never in the same island"""
    c = P[T].mean(1)
    if k == 2:
        return np.full(len(T), 2.6)
    if k == 0:
        return np.ones(len(T))
    n = np.cross(P[T[:, 2]] - P[T[:, 0]], P[T[:, 1]] - P[T[:, 0]]) # clockwise
    n /= np.linalg.norm(n, axis=1)[:, None] + 1e-9
    scale = np.ones(len(T))
    for i in range(len(T)):
        if c[i][2] > 63.6 and abs(c[i][1]) < 5:
            scale[i] = 2.3
        elif abs(c[i][1]) > 29.5:
            scale[i] = 1.35
        else:
            corners = [c[i]] + [.8*P[v] + .2*c[i] for v in T[i]]
            if all(cloth.ray_cast(Vector(p + .02*n[i]), Vector(n[i]), 2.5)[0] is not None for p in corners):
                scale[i] = .3
    return scale


def build(name, ks):
    V, T, S, C, src = [], [], [], [], []
    for k in ks:
        P, W, t = parts[k]
        s, comp = groups(k, P, W, t), components(len(P), t)
        for value in np.unique(s): # not connected
            tri = t[s == value]
            used, new = np.unique(tri, return_inverse=True)
            T.append(new.reshape(-1, 3) + sum(map(len, V)))
            V.append(P[used])
            S.append(np.full(len(tri), value))
            C.append(comp[tri[:, 0]] + 10000*k)
            src.append(np.column_stack([np.full(tri.size, k), tri.ravel()]))
    V, T, S, C, src = map(np.concatenate, (V, T, S, C, src))
    me = bpy.data.meshes.new(name)
    me.from_pydata(V.tolist(), [], T[:, ::-1].tolist())
    assert len(me.polygons) == len(T)
    me.uv_layers.new()
    o = bpy.data.objects.new(name, me)
    scene.collection.objects.link(o)
    bpy.context.view_layer.objects.active = o
    for x in scene.objects:
        x.select_set(x == o)
    bpy.ops.object.mode_set(mode='EDIT')
    bpy.ops.mesh.select_all(action='SELECT')
    bpy.ops.uv.smart_project(angle_limit=np.radians(72), island_margin=0, area_weight=.6)
    bpy.ops.uv.select_all(action='SELECT')
    bpy.ops.uv.average_islands_scale()
    bpy.ops.object.mode_set(mode='OBJECT')
    uv = np.zeros(len(me.loops)*2)
    me.uv_layers[0].data.foreach_get('uv', uv)
    uv = uv.reshape(-1, 3, 2)*S[:, None, None] # the islands overlap now, until they are packed
    uv[:, :, 0] += 1000*np.searchsorted(np.unique(S), S)[:, None]
    me.uv_layers[0].data.foreach_set('uv', uv.ravel())
    bpy.ops.object.mode_set(mode='EDIT')
    bpy.ops.mesh.select_all(action='SELECT')
    bpy.ops.uv.select_all(action='SELECT')
    bpy.ops.uv.pack_islands(rotate=True, scale=True, margin_method='FRACTION', margin=10/SIZE)
    bpy.ops.object.mode_set(mode='OBJECT')
    me.uv_layers[0].data.foreach_get('uv', uv.reshape(-1))
    uv = uv.reshape(-1, 3, 2)[:, ::-1].copy() # back to clockwise
    a, b = uv[:, 1] - uv[:, 0], uv[:, 2] - uv[:, 0]
    area = np.abs(a[:, 0]*b[:, 1] - a[:, 1]*b[:, 0]).sum()/2
    print(name, 'uses %.0f%% of the texture' % (100*area), uv.min(), uv.max())
    return o, T, C, src.reshape(-1, 3, 2), uv


outfit, body = build('outfit', [0]), build('body', [1, 2])

# Ambient occlusion
scene.render.engine = 'CYCLES'
scene.cycles.samples = 48
scene.world = bpy.data.worlds.new('w')
scene.world.light_settings.distance = 7
scene.render.bake.margin = 6
result = {}
for o, T, C, src, uv in (outfit, body):
    mat = bpy.data.materials.new(o.name)
    mat.use_nodes = True
    o.data.materials.append(mat)
    image = bpy.data.images.new(o.name, SIZE//2, SIZE//2, float_buffer=True)
    node = mat.node_tree.nodes.new('ShaderNodeTexImage')
    node.image = image
    mat.node_tree.nodes.active = node
for o, T, C, src, uv in (outfit, body):
    for x in scene.objects:
        x.select_set(x == o)
    bpy.context.view_layer.objects.active = o
    bpy.ops.object.bake(type='AO')
    px = np.zeros((SIZE//2)**2*4, 'f4')
    bpy.data.images[o.name].pixels.foreach_get(px)
    ao = px.reshape(SIZE//2, SIZE//2, 4)[::-1, :, 0]
    # The normals are smooth across the borders of the texture
    P = np.concatenate([parts[k][0][v][None] for k, v in src.reshape(-1, 2)]).reshape(-1, 3, 3)
    face = np.cross(P[:, 2] - P[:, 0], P[:, 1] - P[:, 0])
    N = np.zeros_like(P)
    for k in np.unique(src[:, :, 0]):
        sel = src[:, 0, 0] == k
        total = np.zeros((len(parts[k][0]), 3))
        for c in range(3):
            np.add.at(total, src[sel][:, c, 1], face[sel])
        N[sel] = total[src[sel][:, :, 1]]
    N /= np.linalg.norm(N, axis=2)[:, :, None] + 1e-9
    # Open borders of the clothes
    t = src[:, :, 1]
    count = {}
    for tri in t:
        for a, b in ((0, 1), (1, 2), (2, 0)):
            e = tuple(sorted((tri[a], tri[b])))
            count[e] = count.get(e, 0) + 1
    rim = [parts[src[0, 0, 0]][0][list(e)] for e, n in count.items() if n == 1] if o.name == 'outfit' else []
    result[o.name] = dict(P=P, N=N, uv=np.dstack([uv[:, :, 0], 1 - uv[:, :, 1]]), part=src[:, 0, 0], comp=C, ao=ao, rim=np.array(rim))
    np.savez_compressed('%s/%s.npz' % (OUT, o.name), **result[o.name])

# The same meshes with the new coordinates
meshes = []
for name in ('outfit', 'body'):
    src = (outfit if name == 'outfit' else body)[3]
    uv = result[name]['uv']
    for k in np.unique(src[:, 0, 0]):
        sel = src[:, 0, 0] == k
        key = np.column_stack([src[sel][:, :, 1].ravel(), np.round(uv[sel].reshape(-1, 2), 5)])
        verts, tris = np.unique(key, axis=0, return_inverse=True)
        v = verts[:, 0].astype(int)
        meshes.append(dict(shader=name, uv=verts[:, 1:], tris=tris.reshape(-1, 3), W=parts[k][1][v], P=parts[k][0][v]))
        print(name, len(v), 'vertices', sel.sum(), 'triangles')
model.meshes = meshes
model.save(os.environ.get('MESH', PATH))
