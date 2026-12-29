"""The figure of the players, writes model/player/player.md5mesh and the textures.

The body is the MakeHuman base mesh (CC0), the clothes are a cloth simulation on
top of it, the equipment is made here. The skeleton has the same joints as the
one of the zombies.

usage (in the main folder), PBR and MH: see tools/weapons/HOWTO.md
  PBR=<scans> MH=<makehuman> OUT=<temp. dir> blender -b --factory-startup -P tools/player/figure.py
  python3 tools/player/animate.py
"""
import bpy, bmesh, json, math, os, sys
import numpy as np
from mathutils import Vector
from mathutils.bvhtree import BVHTree
from mathutils.kdtree import KDTree
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '../weapons'))
from pbrbake import *
import models
from models import add, prism, tube, loft, material, engine_normals

MH, OUT = os.environ['MH'], os.environ['OUT']
GAME = os.environ.get('GAME', 'game/baselynx/model')
SIZE = 1.75/1.671       # MakeHuman to a man of 1.75 m, without boots and helmet
SCALE = 4.1/1.80/.055   # MD5 units per meter
FLOOR = .822*SIZE + .022 # the sole
unit = lambda v: np.asarray(v, float)/np.linalg.norm(v)
bpy.ops.wm.read_factory_settings(use_empty=True)

# --- Body -------------------------------------------------------------------
lines = open(MH + '/base.obj').read().splitlines()
V = np.array([l.split()[1:4] for l in lines if l.startswith('v ')], float)*.1*SIZE
V = V[:, [2, 0, 1]] + [0, 0, FLOOR] # x forward, y left, z up
skel = json.load(open(MH + '/default.mhskel'))
at = lambda b, end='head': V0[skel['joints']['%s____%s' % (b, end)]].mean(0)
V0 = V.copy()
faces, group = [], None
for l in lines:
    if l.startswith('g '): group = l.split()[1]
    if l.startswith('f ') and group == 'body': faces.append([int(x.split('/')[0]) - 1 for x in l.split()[1:]])

NAMES, PARENT, BIND = [], [], []
def joint(name, parent, pos): NAMES.append(name); PARENT.append(NAMES.index(parent) if parent else -1); BIND.append(np.asarray(pos, float))
joint('origin', None, (0, 0, 0)); joint('pelvis', 'origin', at('root', 'tail')); joint('belly', 'pelvis', at('spine03'))
joint('chest', 'belly', at('spine02')); joint('neck', 'chest', at('neck01')); joint('head', 'neck', at('head'))
for s in 'LR':
    b = lambda n, end='head': at(n + '.' + s, end)
    joint('shoulder' + s, 'chest', b('clavicle')); joint('arm' + s, 'shoulder' + s, b('upperarm01')); joint('forearm' + s, 'arm' + s, b('lowerarm01'))
    joint('hand' + s, 'forearm' + s, b('wrist')); joint('fingers' + s, 'hand' + s, b('finger3-1'))
    joint('thigh' + s, 'pelvis', b('upperleg01')); joint('shin' + s, 'thigh' + s, b('lowerleg01')); joint('foot' + s, 'shin' + s, b('foot')); joint('toes' + s, 'foot' + s, b('toe2-1'))
BIND = np.array(BIND); J = NAMES.index
def target(bone):
    while bone:
        n, _, s = bone.partition('.')
        for start, to in (('root', 'pelvis'), ('pelvis', 'pelvis'), ('spine05', 'pelvis'), ('spine04', 'belly'), ('spine03', 'belly'), ('spine', 'chest'), ('breast', 'chest'), ('neck', 'neck'), ('head', 'head'),
                          ('clavicle', 'shoulder'), ('shoulder', 'shoulder'), ('upperarm', 'arm'), ('lowerarm', 'forearm'), ('wrist', 'hand'), ('metacarpal', 'hand'), ('finger', 'fingers'),
                          ('upperleg', 'thigh'), ('lowerleg', 'shin'), ('foot', 'foot'), ('toe', 'toes')):
            if n.startswith(start): return J(to + (s if to + s in NAMES else ''))
        bone = skel['bones'][bone]['parent']
W = np.zeros((len(V), len(NAMES))); FW = {}
for bone, l in json.load(open(MH + '/default_weights.mhw'))['weights'].items():
    for i, w in l: W[i, target(bone)] += w
    if bone.startswith('finger'): FW[bone] = l
W /= np.maximum(W.sum(1, keepdims=True), 1e-9)

# The hands are closed around a grip
def rot(axis, deg):
    (x, y, z), a = unit(axis), math.radians(deg); K = np.array([[0, -z, y], [z, 0, -x], [-y, x, 0]])
    return np.eye(3) + math.sin(a)*K + (1 - math.cos(a))*K @ K
for s, m in (('L', 1), ('R', -1)):
    X = unit(at('finger3-1.' + s) - at('wrist.' + s)); t = at('finger2-1.' + s) - at('finger5-1.' + s); t = unit(t - X*X.dot(t)); D = -m*np.cross(X, t)
    new = V.copy()
    for f in range(1, 6):
        M = np.eye(4); total = np.zeros(len(V)); moved = np.zeros_like(V)
        for k in (1, 2, 3):
            n = 'finger%i-%i.%s' % (f, k, s); h, e = at(n), at(n, 'tail')
            bend = [(8, 28, 30), (58, 72, 40), (64, 74, 42), (68, 76, 42), (72, 78, 42)][f - 1][k - 1]
            d = D if f > 1 else unit(D*.45 + t*.9)
            R = rot(np.cross(d, e - h), bend)
            if f == 1 and k == 1: R = rot(X, m*38) @ R
            T = np.eye(4); T[:3, :3] = R; T[:3, 3] = h - R @ h; M = M @ T
            for i, w in FW[n]: moved[i] += w*(M[:3, :3] @ V[i] + M[:3, 3]); total[i] += w
        i = total > 0; new[i] += moved[i] - total[i, None]*V[i]
    V = new

used = sorted({i for f in faces for i in f}); index = {v: i for i, v in enumerate(used)}
V, W, faces = V[used], W[used], [[index[i] for i in f] for f in faces]
def mesh(name, v, f, mat=None):
    me = bpy.data.meshes.new(name); me.from_pydata(np.asarray(v).tolist(), [], [list(map(int, x)) for x in f])
    o = bpy.data.objects.new(name, me); bpy.context.collection.objects.link(o)
    if mat: me.materials.append(material(mat))
    for p in me.polygons: p.use_smooth = True
    return o
coords = lambda o: np.array([v.co for v in o.data.vertices])
normals = lambda o: np.array([v.normal for v in o.data.vertices])
def apply(o):
    me = bpy.data.meshes.new_from_object(o.evaluated_get(bpy.context.evaluated_depsgraph_get())); o.modifiers.clear(); o.data = me
def modify(o, kind, **k):
    m = o.modifiers.new('m', kind)
    for a, b in k.items(): setattr(m, a, b)
    apply(o)
part = lambda W, *names: W[:, [i for i, n in enumerate(NAMES) if any(n.startswith(x) for x in names)]].sum(1)
def near(P, Q, X, k=6):
    """Values X of the points Q at the points P"""
    tree = KDTree(len(Q))
    for i, q in enumerate(Q): tree.insert(q, i)
    tree.balance(); out = np.zeros((len(P), X.shape[1]))
    for i, p in enumerate(P):
        n = tree.find_n(p, k); w = 1/np.maximum([x[2] for x in n], .002)**2
        out[i] = (X[[x[1] for x in n]]*w[:, None]).sum(0)/w.sum()
    return out

# --- Clothes: a hull around the body, then a simulation with too much cloth ---
body = mesh('body', V, faces); N = normals(body); z = V[:, 2]
hand, foot, head, arm = part(W, 'hand', 'fingers'), part(W, 'foot', 'toes'), part(W, 'head'), part(W, 'arm', 'forearm')
BOOT, BLOUSE = .235, .33 # height of the boots and of the trousers above them
thick = .015 + .004*part(W, 'thigh') + 0*z
thick = np.where(part(W, 'shin') + foot > .5, np.interp(z, [BOOT - .001, BOOT, BLOUSE, .55], [.009, .024, .026, .019]), thick)
thick = np.where(part(W, 'neck') > .5, .012, thick); thick = np.where(head > .5, .004, thick); thick = np.where(hand > .5, .002, thick)
P = V + N*thick[:, None]
sole = (z < .06) & (foot > .3); P[sole, 2] = np.where(N[sole, 2] < -.2, 0, P[sole, 2])
hull = mesh('hull', P, faces); modify(hull, 'REMESH', mode='VOXEL', voxel_size=.0085); modify(hull, 'SMOOTH', iterations=2, factor=.5)
P = coords(hull); HW = near(P, V, W); z = P[:, 2]
hand, head = part(HW, 'hand', 'fingers'), part(HW, 'head')
free = (hand < .25) & (head < .3) & (z > BOOT + .012) & (part(HW, 'neck') < .5)
cache = OUT + '/player_cloth.npy'
if os.path.exists(cache) and len(np.load(cache)) == len(P): SP = np.load(cache)
else:
    body.modifiers.new('c', 'COLLISION'); body.collision.thickness_outer = .004; body.collision.cloth_friction = 15
    hull.shape_key_add(name='Basis'); rest = hull.shape_key_add(name='rest'); rest.data.foreach_set('co', (P*1.085).astype(np.float32).ravel()); rest.value = 0; hull.active_shape_key_index = 0
    pin = hull.vertex_groups.new(name='pin'); pin.add([int(i) for i in np.nonzero(~free)[0]], 1.0, 'REPLACE')
    m = hull.modifiers.new('cloth', 'CLOTH'); c = m.settings
    c.quality = 8; c.mass = .3; c.rest_shape_key = rest; c.vertex_group_mass = 'pin'; c.air_damping = 3
    c.tension_stiffness = c.compression_stiffness = 20; c.shear_stiffness = 6; c.bending_stiffness = 4
    m.collision_settings.distance_min = .003; m.point_cache.frame_end = 45
    sc = bpy.context.scene; sc.gravity = (0, 0, -4); sc.frame_end = 45
    for f in range(1, 46): sc.frame_set(f)
    SP = np.array([v.co for v in hull.evaluated_get(bpy.context.evaluated_depsgraph_get()).to_mesh().vertices])
    np.save(cache, SP)
print('cloth: %i vertices, moved %.1f mm' % (len(P), 1000*np.linalg.norm(SP - P, axis=1)[free].mean()), np.isfinite(SP).all())
F = [list(p.vertices) for p in hull.data.polygons if hand[list(p.vertices)].max() < .75]
kind = np.where(head > .45, 3, np.where(part(HW, 'neck') > .55, 3, np.where(z < BOOT + .012, 2, 1)))
bpy.data.objects.remove(hull)
def split(o):
    """Materials of the hull"""
    k = near(coords(o), SP, np.stack([kind == 2, kind == 3], 1).astype(float), 3)
    for n in ('uniform', 'boot', 'mask', 'sole'): o.data.materials.append(material(n))
    for p in o.data.polygons: a = k[list(p.vertices)].mean(0); p.material_index = 1 if a[0] > .5 else 2 if a[1] > .5 else 0
    P = coords(o)
    for p in o.data.polygons:
        if P[list(p.vertices), 2].mean() < .028: p.material_index = 3
def clean(o):
    b = bmesh.new(); b.from_mesh(o.data); bmesh.ops.delete(b, geom=[v for v in b.verts if not v.link_faces], context='VERTS'); b.to_mesh(o.data); b.free()
high = mesh('high', SP, F); clean(high); low = mesh('low', SP, F); clean(low)
modify(high, 'SUBSURF', levels=1)
modify(low, 'SMOOTH', iterations=2, factor=.5); modify(low, 'DECIMATE', ratio=9000/(2*len(F)), use_collapse_triangulate=True)
split(high); split(low)
hf = [f for f in faces if part(W, 'hand', 'fingers')[f].min() > .45]
for o in (high, low): # gloves
    g = mesh('glove', V + N*.0025, hf, 'glove'); clean(g)
    if o is low: modify(g, 'DECIMATE', ratio=.42, use_collapse_triangulate=True)
    else: modify(g, 'SUBSURF', levels=1)
    bpy.ops.object.select_all(action='DESELECT'); g.select_set(True); o.select_set(True); bpy.context.view_layer.objects.active = o; bpy.ops.object.join()

# --- Equipment --------------------------------------------------------------
tree = BVHTree.FromPolygons([Vector(p) for p in SP], F)
limbs = part(HW, 'arm', 'forearm', 'hand', 'head') # the trunk is without them
trunk = BVHTree.FromPolygons([Vector(p) for p in SP], [f for f in F if limbs[f].max() < .4])
def hit(start, dir, tree=tree):
    p = tree.ray_cast(Vector(start), Vector(dir), 1.0)[0]
    return None if p is None else np.array(p)
def panel(name, y0, y1, z0, z1, side, off, mat, corner=.02, joint='spine', nu=15, nv=17, soft=6, taper=0, bow=1.0):
    """Stiff plate on the front (side 1) or on the back (-1) of the body. taper: narrower at the top"""
    ys, zs = np.linspace(-1, 1, nu), np.linspace(z0, z1, nv); G = np.full((nv, nu), np.nan); Y = np.zeros((nv, nu))
    for i, q in enumerate(zs):
        for j, u in enumerate(ys):
            e = min(q - z0, z1 - q); cut = max(0, corner - e); w = (y1 - y0)/2 - cut - taper*(q - z0)/(z1 - z0)
            Y[i, j] = (y0 + y1)/2 + u*w; h = hit((side*.6, Y[i, j], q), (-side, 0, 0), trunk if joint == 'spine' else tree)
            if h is not None and h[0]*side > -.05: G[i, j] = h[0]*side
    G = np.where(np.isnan(G), np.nanmin(G), G)
    for _ in range(soft):
        E = np.pad(G, 1, mode='edge'); G = np.maximum(G - .004, (E[1:-1, 1:-1]*2 + E[2:, 1:-1] + E[:-2, 1:-1] + E[1:-1, 2:] + E[1:-1, :-2])/6)
    top = [(side*(G[i, j] + off), Y[i, j], zs[i]) for i in range(nv) for j in range(nu)]
    c = np.mean(top, 0); low_ = [(x - side*(off + .012), y, z) for x, y, z in top]
    n = nu*nv; f = [[i*nu + j, i*nu + j + 1, (i + 1)*nu + j + 1, (i + 1)*nu + j] for i in range(nv - 1) for j in range(nu - 1)]
    rim = [j for j in range(nu)] + [i*nu + nu - 1 for i in range(1, nv)] + [(nv - 1)*nu + j for j in range(nu - 2, -1, -1)] + [i*nu for i in range(nv - 2, 0, -1)]
    f += [[a, b, b + n, a + n] for a, b in zip(rim, rim[1:] + rim[:1])]
    o = add(name, top + low_, f, material(mat), .005, 2, joint)
    if o.data.polygons[(nv//2)*(nu - 1) + nu//2].normal.x*side < 0: o.data.flip_normals()
    return o
def box(name, center, size, mat, joint, yaw=0, tilt=0, bevel=.006, seg=2, dir=None):
    """size: depth (x), width (y), height (z). yaw: to the left"""
    d, w, h = np.array(size)/2; R = rot((0, 0, 1), yaw) @ rot((0, 1, 0), tilt)
    v = [tuple(np.asarray(center) + R @ np.array((x*d, y*w, q*h))) for x in (-1, 1) for y in (-1, 1) for q in (-1, 1)]
    return add(name, v, [[0, 1, 3, 2], [4, 6, 7, 5], [0, 4, 5, 1], [2, 3, 7, 6], [0, 2, 6, 4], [1, 5, 7, 3]], material(mat), bevel, seg, joint)
def on(yaw, z, off, c=(0, 0)):
    """Point on the clothes in the direction yaw around the body"""
    d = np.array([math.cos(math.radians(yaw)), math.sin(math.radians(yaw)), 0]); o = np.array([c[0], c[1], z]); h = hit(o + d*.45, -d, trunk if z < TOP else tree)
    return (o + d*.17 if h is None else h) + d*off
def belt(name, z0, z1, off, mat, joint, n=40, c=(0, 0), clip=None):
    """Closed band around the body"""
    pts = []
    zs = [z0, z0 + .006, (z0 + z1)/2, z1 - .006, z1]; inside = [off - .02, off - .001, off, off - .001, off - .02]
    R = np.array([[np.linalg.norm(on(360*i/n, q, 0, c)[:2] - c) for i in range(n)] for q in np.linspace(z0, z1, 5)]).max(0)
    for _ in range(3): R = np.maximum(R*.98, (np.roll(R, 1) + np.roll(R, -1) + 2*R)/4)
    for q, o_ in zip(zs, inside): pts += [(c[0] + (R[i] + o_)*math.cos(2*math.pi*i/n), c[1] + (R[i] + o_)*math.sin(2*math.pi*i/n), q) for i in range(n)]
    return add(name, pts, [[k*n + i, k*n + (i + 1) % n, (k + 1)*n + (i + 1) % n, (k + 1)*n + i] for k in range(4) for i in range(n)], material(mat), 0, 1, joint)

before = set(bpy.data.objects)
z_ = {n: BIND[J(n)][2] for n in ('pelvis', 'belly', 'chest', 'neck', 'head')}; TOP = z_['neck'] - .055; WAIST = z_['belly'] + .005
print('heights', {k: round(v, 3) for k, v in z_.items()}, 'top of the head %.3f' % SP[:, 2].max())
c0 = tuple(BIND[J('belly')][:2])
belt('cummerbund', WAIST + .02, WAIST + .17, .012, 'vest', 'spine', c=c0)
for i in range(3): belt('webbing', WAIST + .040 + i*.045, WAIST + .062 + i*.045, .0145, 'webbing', 'spine', c=c0)
panel('front plate', -.150, .150, WAIST - .005, TOP, 1, .026, 'vest', .045, taper=.028)
panel('back plate', -.155, .155, WAIST, TOP + .035, -1, .026, 'vest', .045, taper=.028)
for y in (-1, 1): # straps over the shoulders
    pts = []
    for i in range(13):
        a = math.pi*(i/12*1.1 - .05); d = np.array([math.cos(a), 0, math.sin(a)]); o_ = np.array([BIND[J('chest')][0] + .02, y*.088, TOP - .035])
        for w in (-.024, .024):
            h = hit(o_ + [0, w, 0] + d*.35, -d, trunk); pts.append(h + d*.014)
    pts = np.array(pts); inner = pts - np.array([[math.cos(math.pi*(i//2/12*1.1 - .05)), 0, math.sin(math.pi*(i//2/12*1.1 - .05))] for i in range(26)])*.016
    f = [[2*i, 2*i + 1, 2*i + 3, 2*i + 2] for i in range(12)]; f += [[2*i + 26, 2*i, 2*i + 2, 2*i + 28] for i in range(12)] + [[2*i + 1, 2*i + 27, 2*i + 29, 2*i + 3] for i in range(12)]
    add('strap', [tuple(p) for p in np.concatenate([pts, inner])], f, material('vest'), .003, 2, 'chest')
def front(y, q): return hit((.6, y, q), (-1, 0, 0), trunk)[0] + .026
for i, y in enumerate((-.088, 0, .088)): # magazines
    x = front(y*.8, WAIST + .09); yaw = y*190
    box('pouch', (x + .010 - abs(y)*.10, y, WAIST + .075), (.036, .076, .125), 'pouch', 'spine', yaw)
    box('flap', (x + .013 - abs(y)*.10, y, WAIST + .122), (.040, .080, .045), 'pouch', 'spine', yaw, bevel=.008)
    box('pull', (x + .034 - abs(y)*.06, y*1.05, WAIST + .098), (.004, .018, .030), 'webbing', 'spine', yaw, bevel=.001)
box('admin pouch', (front(.03, TOP - .10) + .006, .035, TOP - .095), (.024, .130, .070), 'pouch', 'chest', 4)
box('patch', (front(-.06, TOP - .055) + .002, -.070, TOP - .080), (.006, .060, .038), 'signal', 'chest', -8, bevel=.001)
r_ = on(62, WAIST + .20, .030, c0) # radio
box('radio', r_ + [.0, .0, -.03], (.036, .062, .120), 'pouch', 'chest', 62); o = tube(r_[2] + .02, r_[2] + .19, .0045, 0, material('polymer'), axis='X', v=10, joint='chest')
for v in o.data.vertices: x, y, q = v.co; v.co = (r_[0] + y - .008, r_[1] + q, x)
# Backpack
bx = lambda q: hit((-.6, 0, q), (1, 0, 0), trunk)[0] - .026
q = WAIST + .175
box('pack', (bx(q) - .050, 0, q), (.110, .250, .330), 'pack', 'chest', 0, 3, bevel=.030, seg=4); box('pack pocket', (bx(q) - .112, 0, q - .055), (.040, .190, .170), 'pack', 'chest', 0, 3, bevel=.014, seg=3)
box('pack lid', (bx(q) - .058, 0, q + .150), (.120, .258, .050), 'pack', 'chest', 0, 3, bevel=.018, seg=3); box('signal', (bx(q) - .121, 0, q + .080), (.006, .120, .045), 'signal', 'chest', 0, 3, bevel=.001)
for y in (-.075, .075): box('pack strap', (bx(q) - .062, y, q + .01), (.112, .022, .345), 'webbing', 'chest', 0, 3, bevel=.012)
# Belt with pouches, holster at the right leg
bz = z_['pelvis'] + .035; cp = tuple(BIND[J('pelvis')][:2])
belt('belt', bz, bz + .045, .010, 'webbing', 'pelvis', c=cp); box('buckle', on(0, bz + .022, .012, cp), (.010, .050, .040), 'metal', 'pelvis', bevel=.003)
for yaw, w in ((52, .09), (100, .11), (140, .10), (-140, .11), (180, .12)):
    box('belt pouch', on(yaw, bz + .0, .032, cp) - [0, 0, .025], (.050, w, .115), 'pouch', 'pelvis', yaw, bevel=.012, seg=3); box('belt flap', on(yaw, bz + .0, .035, cp) + [0, 0, .015], (.054, w + .004, .045), 'pouch', 'pelvis', yaw, bevel=.010)
t = BIND[J('thighR')]*.72 + BIND[J('shinR')]*.28; h = hit(t + [0, -.4, 0], (0, 1, 0))
box('holster', h + [0, -.016, 0], (.085, .034, .185), 'polymer', 'thighR', 0, 6, bevel=.010, seg=3); box('pistol', h + [-.012, -.016, .112], (.040, .028, .080), 'polymer', 'thighR', 0, 18, bevel=.007)
for q in (.05, -.05): # leg straps
    pts, n = [], 28; c = t + [0, 0, q]
    for k, o_ in ((-.014, .000), (-.012, .008), (.012, .008), (.014, .000)):
        for i in range(n):
            d = np.array([math.cos(2*math.pi*i/n), math.sin(2*math.pi*i/n), 0]); g = hit(c + d*.16 + [0, 0, k], -d); pts.append(tuple((c + d*.08 if g is None else g) + d*o_ + [0, 0, 0]))
    add('leg strap', pts, [[k*n + i, k*n + (i + 1) % n, (k + 1)*n + (i + 1) % n, (k + 1)*n + i] for k in range(3) for i in range(n)], material('webbing'), 0, 1, 'thighR')
for s, m in (('L', 1), ('R', -1)):
    k = BIND[J('shin' + s)] # knee pads
    y = k[1]; o = panel('knee', y - .060, y + .060, k[2] - .085, k[2] + .075, 1, .018, 'polymer', .030, 'knee' + s, 9, 9, 3)
    panel('knee cap', y - .042, y + .042, k[2] - .055, k[2] + .045, 1, .027, 'pouch', .022, 'knee' + s, 7, 7, 3)
    # Signal band around the upper arm, so that nobody takes a friend for a zombie
    a, b = BIND[J('arm' + s)], BIND[J('forearm' + s)]; ax = unit(b - a); e1 = unit(np.cross(ax, (1, 0, 0))); e2 = np.cross(ax, e1); c = a + (b - a)*.56; pts, n = [], 24
    for k_, o_ in ((-.026, -.004), (-.024, .005), (.024, .005), (.026, -.004)):
        for i in range(n):
            d = math.cos(2*math.pi*i/n)*e1 + math.sin(2*math.pi*i/n)*e2; g = hit(c + ax*k_ + d*.13, -d); pts.append(tuple((c + d*.06 + ax*k_ if g is None else g) + d*o_))
    add('band', pts, [[k_*n + i, k_*n + (i + 1) % n, (k_ + 1)*n + (i + 1) % n, (k_ + 1)*n + i] for k_ in range(3) for i in range(n)], material('signal'), 0, 1, 'arm' + s)
# Helmet: grows on the head, the rim is higher at the front than at the ears
hc = np.array([BIND[J('head')][0] + .012, 0, z_['head'] + .062*SIZE]); nu, nv = 40, 14
def rim(a): # height of the rim over the angle, 0 = front
    a = abs((a + 180) % 360 - 180); return np.interp(a, [0, 40, 62, 80, 112, 130, 180], [.030, .026, .004, -.036, -.040, -.030, -.030])
def dome(off, grow=0):
    R = np.zeros((nv, nu)); D = np.zeros((nv, nu, 3))
    for j in range(nu):
        a = 360*j/nu; r0 = math.atan2(rim(a) - grow, .115)
        for i in range(nv):
            e = r0 + (math.pi/2 - r0)*(i/(nv - 1))**.9; d = np.array([math.cos(e)*math.cos(math.radians(a)), math.cos(e)*math.sin(math.radians(a)), math.sin(e)])
            g = hit(hc + d*.4, -d); R[i, j] = .11 if g is None else np.linalg.norm(g - hc); D[i, j] = d
    for _ in range(14): E = np.concatenate([R[:1], R, R[-1:]]); R = np.maximum(R*.995, (np.roll(R, 1, 1) + np.roll(R, -1, 1) + E[2:] + E[:-2])/4)
    R[-1] = R[-1].mean()
    return hc + D*(R + off)[..., None], D
P1, D1 = dome(.017); P2 = P1 - D1*.012
pts = [tuple(p) for p in np.concatenate([P1.reshape(-1, 3), P2[0]])]
f = [[i*nu + j, i*nu + (j + 1) % nu, (i + 1)*nu + (j + 1) % nu, (i + 1)*nu + j] for i in range(nv - 1) for j in range(nu)] + [[nv*nu + j, nv*nu + (j + 1) % nu, (j + 1) % nu, j] for j in range(nu)]
helmet = add('helmet', pts, f, material('helmet'), 0, 1, 'head')
b = bmesh.new(); b.from_mesh(helmet.data); bmesh.ops.remove_doubles(b, verts=b.verts, dist=.0005); bmesh.ops.recalc_face_normals(b, faces=b.faces); b.to_mesh(helmet.data); b.free()
fx = P1[2, 0]
box('mount', fx + [.004, 0, .004], (.014, .034, .030), 'polymer', 'head', 0, -14, bevel=.003)
for m in (1, -1):
    a = P1[2, (nu//4 if m > 0 else 3*nu//4)]
    box('rail', a + [0, m*.004, .012], (.105, .010, .020), 'polymer', 'head', bevel=.003)
    box('ear', a + [-.004, m*.0, -.046], (.068, .034, .072), 'polymer', 'head', bevel=.014, seg=3)
g = P1[3, nu//2]; box('signal', g + [-.001, 0, .010], (.005, .052, .026), 'signal', 'head', 0, 8, bevel=.001)
eye = at('eye.L')[2] - 0; eye = V0[skel['joints']['eye.L____head']].mean(0)[2]
belt('goggle strap', eye - .012, eye + .012, .006, 'webbing', 'head', c=tuple(BIND[J('head')][:2] + [.02, 0]))
panel('face mask', -.050, .050, eye - .112, eye - .022, 1, .007, 'pouch', .022, 'head', 13, 9, 5)
panel('goggles', -.070, .070, eye - .030, eye + .029, 1, .018, 'polymer', .016, 'head', 13, 9, 8); panel('lens', -.061, .061, eye - .021, eye + .020, 1, .0225, 'lens', .012, 'head', 13, 7, 8)
gear = [o for o in bpy.data.objects if o not in before]

# --- Weights, texture coordinates, textures ---------------------------------
BODYP, BODYW = coords(body), W
def weights(name, P):
    A = near(P, BODYP, BODYW, 12)
    if name in NAMES: A[:] = 0; A[:, J(name)] = 1
    elif name == 'spine':
        A[:] = 0; t = np.clip((P[:, 2] - (WAIST + .02))/.16, 0, 1); A[:, J('chest')] = t; A[:, J('belly')] = 1 - t
    elif name.startswith('knee'):
        A[:] = 0; A[:, J('thigh' + name[-1])] = .45; A[:, J('shin' + name[-1])] = .55
    return A
copies = [o.copy() for o in gear] # with rounded edges, the game gets them as normals
for o in copies: bpy.context.collection.objects.link(o)
for o in gear:
    for m in list(o.modifiers):
        if m.width < .008: o.modifiers.remove(m)
        else: m.segments = 1 if m.segments < 4 else 2
bpy.context.view_layer.update(); deps = bpy.context.evaluated_depsgraph_get()
for o in gear + copies:
    me = bpy.data.meshes.new_from_object(o.evaluated_get(deps)); o.modifiers.clear(); o.data = me
    for p in me.polygons: p.use_smooth = True
VW = [near(coords(low), BODYP, BODYW, 6)] + [weights(o['joint'], coords(o)) for o in gear]
def join(first, others):
    bpy.ops.object.select_all(action='DESELECT')
    for o in others: o.select_set(True)
    first.select_set(True); bpy.context.view_layer.objects.active = first; bpy.ops.object.join(); return bpy.context.object
nlow = len(low.data.vertices); start = 0
for o in [low] + gear: # Blender joins them in another order
    n = len(o.data.vertices); o.data.attributes.new('id', 'INT', 'POINT').data.foreach_set('value', list(range(start, start + n))); start += n
low = join(low, gear); high = join(high, copies); VW = np.concatenate(VW)[[a.value for a in low.data.attributes['id'].data]]
bpy.data.objects.remove(body)
bpy.ops.object.select_all(action='DESELECT'); low.select_set(True); bpy.context.view_layer.objects.active = low
bpy.ops.object.mode_set(mode='EDIT'); bpy.ops.mesh.select_all(action='SELECT'); bpy.ops.uv.smart_project(angle_limit=math.radians(66), island_margin=.002, area_weight=.4); bpy.ops.object.mode_set(mode='OBJECT')
me = low.data; me.calc_loop_triangles(); uv = me.uv_layers.active.data; P = coords(low)
verts, look, tris = [], {}, []
for t in me.loop_triangles:
    a = []
    for l in t.loops:
        k = (me.loops[l].vertex_index, round(uv[l].uv[0], 5), round(uv[l].uv[1], 5))
        if k not in look: look[k] = len(verts); verts.append(k)
        a.append(look[k])
    tris.append(a[::-1]) # clockwise
f3 = lambda v: '( %.5f %.5f %.5f )' % tuple(v); ws, vl = [], []
for n, (v, a, b) in enumerate(verts):
    top = [j for j in np.argsort(-VW[v])[:4] if VW[v, j] > .02]; s = VW[v, top].sum()
    vl.append('\tvert %i ( %.5f %.5f ) %i %i' % (n, a, 1 - b, len(ws), len(top))); ws += ['%i %.4f %s' % (j, VW[v, j]/s, f3((P[v] - BIND[j])*SCALE)) for j in top]
out = ['MD5Version 10', 'commandline ""', '', 'numJoints %i' % len(NAMES), 'numMeshes 1', '', 'joints {'] + ['\t"%s"\t%i %s ( 0 0 0 )' % (n, p, f3(b*SCALE)) for n, p, b in zip(NAMES, PARENT, BIND)]
out += ['}', '', 'mesh {', '\tshader "player"', '', '\tnumverts %i' % len(verts)] + vl + ['', '\tnumtris %i' % len(tris)] + ['\ttri %i %i %i %i' % (n, *t) for n, t in enumerate(tris)]
out += ['', '\tnumweights %i' % len(ws)] + ['\tweight %i %s' % x for x in enumerate(ws)] + ['}', '']
folder = GAME + '/player'; os.makedirs(folder, exist_ok=True); open(folder + '/player.md5mesh', 'w').write('\n'.join(out))
print('player: %i triangles, %i vertices, %i of the clothes' % (len(tris), len(verts), nlow))

def cloth(color, asset='Fabric077', size=.10, **k): return Surface(asset, size, color, **dict(dict(rough=.88, bump=.5, contrast=.8, edge=0), **k))
SURFACES = dict(
    uniform=cloth((.150, .140, .090)), mask=cloth((.052, .054, .050), 'Fabric030', .06), glove=cloth((.040, .040, .038), 'Fabric061', .045), boot=Surface('Leather031', .09, (.095, .062, .036), rough=.72, contrast=1.1, edge=0),
    vest=cloth((.070, .076, .052), 'Fabric030', .05, wear=(.13, .13, .095), wearmetal=0, wearrough=.9, edge=.002), pouch=cloth((.082, .086, .056), 'Fabric030', .05, wear=(.14, .14, .10), wearmetal=0, wearrough=.9, edge=.002),
    pack=cloth((.090, .078, .050), 'Fabric030', .05, wear=(.15, .13, .09), wearmetal=0, wearrough=.9, edge=.003), webbing=cloth((.050, .052, .040), 'Fabric061', .04),
    helmet=Surface('Rubber004', .06, (.110, .108, .072), rough=.66, bump=.8, contrast=.7, wear=(.16, .155, .11), wearrough=.6, edge=.002), polymer=Surface('Plastic012A', .05, (.030, .031, .031), rough=.58, bump=.8, wear=(.08, .08, .078), wearrough=.45, edge=.0015),
    sole=Surface('Rubber004', .04, (.024, .023, .022), rough=.85, bump=2.0, edge=0), metal=Surface('Metal046B', .1, (.16, .16, .165), metal=1, rough=.45, edge=.001), lens=Surface('Plastic012A', .3, (.020, .016, .010), rough=.10, bump=0, contrast=.1, edge=0), signal=cloth((.42, .62, .03), 'Fabric061', .05, contrast=.5))
def camo(n, col, metal, rough, height):
    for scale, a, b, c in ((9, .53, .56, (.40, .48, .33)), (13, .57, .60, (.42, .31, .25)), (21, .63, .65, (.20, .20, .19))):
        col = n.mix(n.step(a, b, n.noise(scale, 3, .45)), col, n.mix(1.0, col, c, 'MULTIPLY'))
    dirt = n.step(.45, .75, n.noise(7, 6, .65))
    return n.mix(n.mul(dirt, .45), col, (.075, .062, .044)), metal, rough, height
def dusty(n, col, metal, rough, height):
    return n.mix(n.mul(n.step(.42, .72, n.noise(9, 6, .65)), .5), col, (.13, .105, .072)), metal, rough, height
engine_normals(low.data)
bpy.ops.wm.save_as_mainfile(filepath=OUT + '/player.blend')
if 'NOBAKE' not in os.environ:
    bake(low, OUT, 'player', SURFACES, 2048, dict(uniform=camo, helmet=camo, boot=dusty, vest=dusty, pack=dusty, pouch=dusty), margin=8, aodist=.08, source=high, cage=.010)
    import shutil
    for s in ('', '_bump', '_orm'): shutil.copyfile('%s/player%s.jpg' % (OUT, s), '%s/player%s.jpg' % (folder, s))
