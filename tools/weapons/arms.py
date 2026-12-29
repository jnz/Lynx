"""Builds the arms: gloves from the hand of the MakeHuman base mesh (CC0) and
sleeves made with a cloth simulation. Result: arms.npz (meters) and the
textures arms.jpg, arms_bump.jpg, arms_orm.jpg.

usage: PBR=<scans> MH=<base.obj, default.mhskel, default_weights.mhw> OUT=<dir> blender -b -P arms.py
"""
import bpy, bmesh, json, math, os, sys
import numpy as np
from mathutils import Vector
from mathutils.bvhtree import BVHTree
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from pbrbake import *

MH, OUT = os.environ['MH'], os.environ['OUT']
unit = lambda v: v/np.linalg.norm(v)
JOINTS = ['LU', 'LF', 'LT', 'LW'] + ['L%i%i' % (f, k) for f in range(1, 6) for k in (1, 2, 3)]
def joint(bone):
    b = bone[:-2]
    if b.startswith('upperarm'): return 'LU'
    if b == 'lowerarm01': return 'LF'
    if b == 'lowerarm02': return 'LT'
    if b == 'wrist' or b.startswith('metacarpal'): return 'LW'
    if b.startswith('finger'): return 'L' + b[6] + b[8]

bpy.ops.wm.read_factory_settings(use_empty=True)
# --- the arm of MakeHuman
lines = open(MH + '/base.obj').read().splitlines()
V = np.array([l.split()[1:4] for l in lines if l.startswith('v ')], float)*.1
V = ALL = V[:, [2, 0, 1]] # x forward, y left, z up
skel = json.load(open(MH + '/default.mhskel'))['joints']
at = lambda b, end='head': ALL[skel['%s.L____%s' % (b, end)]].mean(0)
W = np.zeros((len(V), len(JOINTS)))
for bone, l in json.load(open(MH + '/default_weights.mhw'))['weights'].items():
    if bone.endswith('.L') and joint(bone):
        for i, w in l: W[i, JOINTS.index(joint(bone))] += w
faces, group = [], None
for l in lines:
    if l.startswith('g '): group = l.split()[1]
    if l.startswith('f ') and group == 'body':
        f = [int(x.split('/')[0]) - 1 for x in l.split()[1:]]
        if all(W[i].sum() > .5 for i in f): faces.append(f)
used = sorted({i for f in faces for i in f}); new = {v: i for i, v in enumerate(used)}
V, W = V[used], W[used]/W[used].sum(1, keepdims=True); faces = [[new[i] for i in f] for f in faces]

head = {'LU': at('upperarm01'), 'LF': at('lowerarm01'), 'LT': at('lowerarm02'), 'LW': at('wrist')}
tail = {'LU': head['LF'], 'LF': head['LW'], 'LT': head['LW'], 'LW': at('finger3-1')}
for f in range(1, 6):
    for k in (1, 2, 3):
        head['L%i%i' % (f, k)] = at('finger%i-%i' % (f, k)); tail['L%i%i' % (f, k)] = at('finger%i-%i' % (f, k), 'tail')
X = unit(head['L31'] - head['LW']); thumbward = head['L21'] - head['L51']; thumbward = unit(thumbward - X*X.dot(thumbward))
dorsal = -np.cross(X, thumbward)

def mesh(name, v, f, w=None):
    me = bpy.data.meshes.new(name); me.from_pydata(np.asarray(v).tolist(), [], f)
    o = bpy.data.objects.new(name, me); bpy.context.collection.objects.link(o)
    if w is not None:
        for j, n in enumerate(JOINTS):
            g = o.vertex_groups.new(name=n)
            for i in np.nonzero(w[:, j] > 1e-4)[0]: g.add([int(i)], float(w[i, j]), 'REPLACE')
    for p in me.polygons: p.use_smooth = True
    return o
def coords(o): return np.array([v.co for v in o.data.vertices])
def apply(o):
    me = bpy.data.meshes.new_from_object(o.evaluated_get(bpy.context.evaluated_depsgraph_get()), preserve_all_data_layers=True, depsgraph=bpy.context.evaluated_depsgraph_get())
    o.modifiers.clear(); o.data = me

# --- glove
fore = unit(head['LW'] - head['LF'])
cut = [f for f in faces if (V[f] - head['LW']).dot(fore).min() > -.075]
glove = mesh('glove', V, cut, W)
b = bmesh.new(); b.from_mesh(glove.data); bmesh.ops.delete(b, geom=[v for v in b.verts if not v.link_faces], context='VERTS'); b.to_mesh(glove.data); b.free()
glove.modifiers.new('s', 'SUBSURF').levels = 1; apply(glove)
P = coords(glove); N = np.array([v.normal for v in glove.data.vertices])
names = [g.name for g in glove.vertex_groups]
GW = np.zeros((len(P), len(JOINTS)))
for v in glove.data.vertices:
    for g in v.groups: GW[v.index, JOINTS.index(names[g.group])] = g.weight
GW /= GW.sum(1, keepdims=True)
main = GW.argmax(1)
axis = np.array([unit(tail[JOINTS[j]] - head[JOINTS[j]]) if j > 2 else X for j in range(len(JOINTS))])
fdors = [] # direction of the back of every finger bone
for j, n in enumerate(JOINTS):
    d = dorsal if n[1] != '1' else unit(dorsal*.45 + thumbward*.9)
    a = axis[j]; fdors.append(unit(d - a*a.dot(d)))
fdors = np.array(fdors)
blend = GW @ fdors
dors = (N*blend).sum(1)
along = (P - head['LW']).dot(X)
tip = np.zeros(len(P)); fold = np.zeros(len(P)); run = np.zeros(len(P))
for f in range(1, 6):
    e = tail['L%i3' % f]; a = unit(e - head['L%i3' % f])
    m = GW[:, [JOINTS.index('L%i%i' % (f, k)) for k in (1, 2, 3)]].sum(1)
    tip = np.maximum(tip, m*np.clip(1 + (P - e).dot(a)/.024, 0, 1))
    chain = 0
    for k in (1, 2, 3):
        n = 'L%i%i' % (f, k); a = unit(tail[n] - head[n]); s = (P - head[n]).dot(a)
        own = main == JOINTS.index(n); run[own] = (s + chain)[own]; chain += np.linalg.norm(tail[n] - head[n])
        fold = np.maximum(fold, m*np.exp(-(s/(.0065 if k > 1 else .009))**2))
wristfold = np.exp(-((P - head['LW']).dot(fore)/.012)**2); run[main <= 3] = along[main <= 3]
# thickness, padded knuckles, a tight strap at the wrist and an open end
smooth = lambda x: np.clip(x, 0, 1)**2*(3 - 2*np.clip(x, 0, 1))
finger = GW[:, 4:].sum(1)
# hard guard over the knuckles, and pads on the back of the fingers: attributes are the distance to the edge (meters)
flat = lambda p: np.stack([(p - head['LW']).dot(X), (p - head['LW']).dot(thumbward)], -1)
K = [flat(head['L%i1' % f]) + [.001, 0] for f in range(2, 6)]
K = np.array([K[0] + (K[0] - K[1])*.32] + K + [K[3] + (K[3] - K[2])*.30]); Q = flat(P)
guard = np.full(len(P), -1.); knuckle = np.zeros(len(P))
for i in range(5):
    e = K[i+1] - K[i]; u = np.clip(((Q - K[i]) @ e)/e.dot(e), 0, 1); d = .0105 - np.linalg.norm(Q - K[i] - u[:, None]*e, axis=1)
    m = d > guard; guard[m] = d[m]; knuckle[m] = (i + u)[m] # 1 to 4: on a knuckle
guard = np.minimum(guard, (dors - .30)*.030)
pad = np.full(len(P), -.02)
for f in range(2, 6):
    for k in (1, 2):
        n = 'L%i%i' % (f, k); a = unit(tail[n] - head[n]); L = np.linalg.norm(tail[n] - head[n]); x = (P - head[n]).dot(a)
        own = GW[:, [JOINTS.index('L%i%i' % (f, q)) for q in (1, 2, 3)]].sum(1) > .5; lo = .0165 if k == 1 else .0055
        d = np.minimum(np.minimum(x - lo, L - .0045 - x), (dors - .50)*.016); pad = np.where(own, np.maximum(pad, d), pad)
thick = .0019 + .0006*(dors > 0) - .0014*fold*np.clip(-dors*1.5, 0, 1) + .0009*fold*np.clip(dors*1.5, 0, 1)
thick = thick + smooth(guard/.0045 + .3)*(.0022 + .0020*np.cos(math.pi*(knuckle - 1))**2) + .0012*smooth(pad/.003 + .3)
s = (P - head['LW']).dot(fore)
thick = thick + .0010*np.exp(-((s + .012)/.012)**4) + .0030*np.exp(-((s - .004)/.022)**2) + .0042*np.clip((-s - .028)/.03, 0, 1)
P = P + N*thick[:, None]
glove.data.vertices.foreach_set('co', P.astype(np.float32).ravel())
for n, a in (('dors', dors), ('tip', tip), ('fold', np.maximum(fold, wristfold)), ('run', run), ('s', s), ('finger', finger), ('guard', guard), ('knuckle', knuckle), ('pad', pad)):
    glove.data.attributes.new(n, 'FLOAT', 'POINT').data.foreach_set('value', a.astype(np.float32))

# --- sleeve: a tube that is longer than the arm gets folds
S0, NU, NV = .034, 56, 124 # end of the sleeve behind the wrist
wr, el, up = head['LW'], head['LF'], head['LU'] + (head['LU'] - head['LF'])*.12 # longer than the arm, the open end must not be visible
def center(t): # t in meters from the wrist
    L1, L2 = np.linalg.norm(wr - el), np.linalg.norm(el - up)
    def line(t): return wr + (el - wr)*t/L1 if t < L1 else el + (up - el)*(t - L1)/L2
    return sum(line(np.clip(t + d, 0, L1 + L2)) for d in np.linspace(-.035, .035, 9))/9
L1 = np.linalg.norm(wr - el); LEN = L1 + np.linalg.norm(el - up) - .02
ts = np.linspace(S0, LEN, NV); C = np.array([center(t) for t in ts]); T = np.gradient(C, axis=0); T /= np.linalg.norm(T, axis=1, keepdims=True)
armtree = BVHTree.FromPolygons([Vector(v) for v in V], faces)
A = unit(dorsal - T[0]*T[0].dot(dorsal)); rows = []
def radius(t): # a jacket: narrow at the wrist, the muscles below the elbow, wide above it
    return np.interp(t, [0, .03, .09, .17, .25, .33, .60], [.0345, .0355, .0440, .0545, .0595, .0620, .0690])
rng = np.random.default_rng(3)
for i in range(NV):
    A = unit(A - T[i]*T[i].dot(A)); B = np.cross(T[i], A)
    t = ts[i]; r = radius(t)
    rows.append([C[i] + r*(math.cos(a)*A + math.sin(a)*B*1.06) for a in np.arange(NU)*2*math.pi/NU])
rows = np.array(rows); SV = rows.reshape(-1, 3) + rng.normal(0, .0006, (NV*NU, 3))*(np.repeat(np.arange(NV), NU) > 3)[:, None]
SF = [[i*NU + j, i*NU + (j + 1) % NU, (i + 1)*NU + (j + 1) % NU, (i + 1)*NU + j] for i in range(NV - 1) for j in range(NU)]
body = mesh('body', V, faces); body.modifiers.new('c', 'COLLISION'); body.collision.thickness_outer = .004; body.collision.cloth_friction = 12
sleeve = mesh('sleeve', SV, SF)
sleeve.shape_key_add(name='Basis'); rest = sleeve.shape_key_add(name='rest')
long = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(C, axis=0), axis=1))])*1.065
flat = np.array([[1.05*radius(t)*math.cos(2*math.pi*j/NU), 1.05*radius(t)*math.sin(2*math.pi*j/NU), z] for z, t in zip(long, ts) for j in range(NU)])
rest.data.foreach_set('co', flat.astype(np.float32).ravel())
rest.value = 0; sleeve.active_shape_key_index = 0
pin = sleeve.vertex_groups.new(name='pin')
pin.add(list(range(NU*2)) + list(range((NV - 1)*NU, NV*NU)), 1.0, 'REPLACE')
m = sleeve.modifiers.new('cloth', 'CLOTH'); c = m.settings
c.quality = 12; c.mass = .25; c.rest_shape_key = rest; c.vertex_group_mass = 'pin'
c.tension_stiffness = c.compression_stiffness = 22; c.shear_stiffness = 6; c.bending_stiffness = 14.0; c.air_damping = 3
m.collision_settings.use_self_collision = True; m.collision_settings.self_distance_min = .0022; m.collision_settings.distance_min = .003
sc = bpy.context.scene; sc.gravity = (0, 0, -3); sc.frame_end = 70
m.point_cache.frame_end = 70
for f in range(1, 71): sc.frame_set(f)
ev = sleeve.evaluated_get(bpy.context.evaluated_depsgraph_get()).to_mesh(); SP = np.array([v.co for v in ev.vertices])
print('sleeve moved', np.linalg.norm(SP - SV, axis=1).mean(), np.isfinite(SP).all())
# the simulation leaves small spikes, only the folds should stay
G = SP.reshape(NV, NU, 3)
for i in range(2):
    H = .5*G + .125*(np.roll(G, 1, 1) + np.roll(G, -1, 1)); H[1:-1] += .125*(G[:-2] + G[2:]); H[[0, -1]] = G[[0, -1]]; G = H
SP = G.reshape(-1, 3)
# hem at the wrist: the cloth goes back inside
G = SP.reshape(NV, NU, 3); c0 = G[0].mean(0)
hem = [c0 + (G[0] - c0)*k + fore*d for k, d in ((.80, -.030), (.88, -.010), (.945, .0006), (.985, .0018))]
G = np.concatenate([hem, G]); NVH = NV + 4
SP = G.reshape(-1, 3); tt = np.concatenate([[S0 + .03, S0 + .01, S0, S0], ts])
SF = [[i*NU + j, i*NU + (j + 1) % NU, (i + 1)*NU + (j + 1) % NU, (i + 1)*NU + j] for i in range(NVH - 1) for j in range(NU)]
SW = np.zeros((len(SP), len(JOINTS)))
tv = np.repeat(tt, NU); e = np.clip((tv - L1)/.10 + .5, 0, 1); e = e*e*(3 - 2*e); tw = np.clip(1 - tv/(L1*.8), 0, 1)
SW[:, 0] = e; SW[:, 1] = (1 - e)*(1 - tw); SW[:, 2] = (1 - e)*tw
for o in (sleeve, body): bpy.data.objects.remove(o)
sleeve = mesh('sleeve', SP, SF)
hemattr = np.repeat(np.concatenate([[-.03, -.01, 0, 0], ts - S0]), NU)
sleeve.data.attributes.new('s', 'FLOAT', 'POINT').data.foreach_set('value', hemattr.astype(np.float32))
seam = np.tile(np.minimum(np.arange(NU), NU - np.arange(NU))*2*math.pi*.05/NU, NVH)
sleeve.data.attributes.new('run', 'FLOAT', 'POINT').data.foreach_set('value', seam.astype(np.float32))
# right direction of the faces
for o in (sleeve, glove):
    b = bmesh.new(); b.from_mesh(o.data); bmesh.ops.recalc_face_normals(b, faces=b.faces); b.to_mesh(o.data); b.free()
f0 = sleeve.data.polygons[NU*40]
if Vector(f0.normal).dot(Vector(f0.center) - Vector(G[44].mean(0))) < 0: sleeve.data.flip_normals()

# --- UV: the glove on the left side, the sleeve on the right side
uvl = sleeve.data.uv_layers.new(name='UVMap')
for p in sleeve.data.polygons:
    for l in p.loop_indices:
        v = sleeve.data.loops[l].vertex_index; i, j = divmod(v, NU)
        if j == 0 and any(sleeve.data.loops[k].vertex_index % NU == NU - 1 for k in p.loop_indices): j = NU
        uvl.data[l].uv = (.64 + .35*j/NU, .008 + .984*i/(NVH - 1))
bpy.ops.object.select_all(action='DESELECT'); bpy.context.view_layer.objects.active = glove; glove.select_set(True)
glove.data.uv_layers.new(name='UVMap')
bpy.ops.object.mode_set(mode='EDIT'); bpy.ops.mesh.select_all(action='SELECT')
bpy.ops.uv.smart_project(angle_limit=math.radians(72), island_margin=.004, area_weight=.3)
bpy.ops.object.mode_set(mode='OBJECT')
for d in glove.data.uv_layers.active.data: d.uv = (d.uv[0]*.625 + .003, d.uv[1])

surfaces = dict(
    glove=Surface('Fabric061', .030, (.040, .042, .040), rough=.88, bump=1.5, contrast=1.0, dirt=.4),
    sleeve=Surface('Fabric077', (.11, .20, 1), (.115, .112, .075), rough=.90, bump=.35, contrast=.75, mapping='uv'))
def gloveextra(n, col, metal, rough, height):
    # leather inside and at the fingers, stitched to the cloth of the back
    lc, lr, lh = scan(n, Surface('Leather031', .05, (.088, .058, .034), rough=.58, contrast=1.25))
    d, t, run, s, guard, pad = (n.attr(a) for a in ('dors', 'tip', 'run', 's', 'guard', 'pad'))
    edge = n.math('MAXIMUM', n.sub(.05, d), n.mul(n.sub(n.attr('finger'), .72), .8)) # > 0: leather
    leather = n.step(-.012, .012, edge)
    col = n.mix(leather, col, lc); rough = n.lerp(leather, rough, lr)
    height = n.lerp(leather, height, n.add(n.mul(lh, .0007), .0006))
    dash = n.step(-.25, .25, n.math('SINE', n.mul(run, 2*math.pi/.0030)))
    thread = n.mul(n.mul(n.step(.055, .080, edge), n.step(.140, .115, edge)), dash)
    col = n.mix(thread, col, (.27, .22, .15)); height = n.add(height, n.mul(thread, .0003))
    col = n.mix(n.mul(n.mul(n.step(-.05, 0, edge), n.step(.05, 0, edge)), .6), col, (.018, .014, .010))
    # seams between the inner and the outer side of the fingers
    side = n.mul(n.step(.055, .02, n.math('ABSOLUTE', n.sub(d, .18))), n.step(.78, .9, n.attr('finger')))
    col = n.mix(n.mul(side, .7), col, (.030, .020, .012)); height = n.sub(height, n.mul(side, .0006))
    # creases at the joints
    # (lines across the finger, not quite straight)
    fold = n.attr('fold'); wave = n.math('SINE', n.add(n.mul(run, 2*math.pi/.0036), n.mul(n.noise(140, 3), 7.0)))
    crease = n.mul(n.mul(fold, n.step(.35, 1, wave)), n.step(.30, .55, n.noise(170, 2)))
    height = n.sub(height, n.mul(crease, .00055)); col = n.mix(n.mul(crease, .45), col, (.020, .014, .009))
    # the used side is polished and dark, the finger tips have the dirt of the weapon
    worn = n.mul(n.step(.42, .72, n.noise(60)), leather)
    col = n.mix(n.mul(worn, .45), col, (.046, .031, .019)); rough = n.sub(rough, n.mul(worn, .12))
    col = n.mix(n.mul(n.mul(n.step(.35, .95, t), n.step(.30, .62, n.noise(120))), .65), col, (.024, .019, .015))
    # rubber: the guard of the knuckles with a groove between two of them, ribs on the pads
    black = (.020, .021, .022)
    def rubber(dist, h, relief):
        nonlocal col, rough, height
        m = n.step(-.0003, .0002, dist)
        gap = n.mul(n.step(-.0011, -.0003, dist), n.step(.0006, 0, dist)) # dark line around it
        col = n.mix(n.mul(gap, .7), col, (.010, .009, .008)); col = n.mix(m, col, black)
        scuff = n.mul(m, n.step(.56, .74, n.noise(210, 5, .7))); col = n.mix(n.mul(scuff, .5), col, (.085, .080, .072))
        rough = n.lerp(m, rough, n.add(.50, n.mul(scuff, .25)))
        height = n.lerp(m, height, n.add(n.add(.0008, n.mul(n.step(0, .0022, dist), h)), relief))
    between = n.math('ABSOLUTE', n.math('COSINE', n.mul(n.attr('knuckle'), math.pi)))
    rubber(guard, .0014, n.add(n.mul(n.step(.16, .30, between), .0010), n.mul(n.mul(n.step(.62, .70, between), n.step(.0035, .0042, guard)), -.0005)))
    rubber(pad, .0008, n.mul(n.math('SINE', n.mul(run, 2*math.pi/.0042)), .00018))
    # strap at the wrist with a tab of rubber, a knitted end behind it
    knit = n.step(-.0285, -.0295, s); rib = n.math('SINE', n.mul(s, 2*math.pi/.0021))
    col = n.mix(knit, col, (.030, .031, .030)); rough = n.lerp(knit, rough, .92); height = n.lerp(knit, height, n.mul(rib, .00025))
    strap = n.mul(n.step(-.0285, -.0275, s), n.step(-.0055, -.0065, s))
    tab = n.mul(strap, n.mul(n.step(.30, .33, d), n.mul(n.step(-.0265, -.0255, s), n.step(-.0075, -.0085, s))))
    weave = n.mul(n.math('SINE', n.mul(s, 2*math.pi/.0011)), .00006)
    border = n.mul(strap, n.math('MAXIMUM', n.step(-.0262, -.0270, s), n.step(-.0080, -.0072, s)))
    col = n.mix(strap, col, (.078, .052, .031)); col = n.mix(n.mul(border, .6), col, (.028, .020, .013)); col = n.mix(tab, col, black)
    rough = n.lerp(strap, rough, .78); rough = n.lerp(tab, rough, .5)
    height = n.lerp(strap, height, n.add(.0014, weave)); height = n.lerp(tab, height, n.add(.0026, n.mul(n.step(.5, .9, n.math('SINE', n.mul(s, 2*math.pi/.0040))), -.0005)))
    return col, metal, rough, height
def sleeveextra(n, col, metal, rough, height):
    s, run = n.attr('s'), n.attr('run')
    def row(x, at, dist=.0030):
        d = n.step(-.2, .3, n.math('SINE', n.mul(dist and x[1], 2*math.pi/dist)))
        return n.mul(n.step(.0006, .0002, n.math('ABSOLUTE', n.sub(x[0], at))), d)
    uv = n.new('SeparateXYZ'); n.t.links.new(n.new('TexCoord').outputs['UV'], uv.inputs[0])
    around = n.mul(uv.outputs[0], .30/.35)
    thread = n.math('MAXIMUM', n.math('MAXIMUM', row((s, around), .020), row((s, around), .0235)), n.math('MAXIMUM', row((run, s), .0030), row((run, s), .0062)))
    trench = n.math('MAXIMUM', n.step(.0012, 0, n.math('ABSOLUTE', n.sub(s, .0260))), n.step(.0010, 0, run))
    col = n.mix(n.mul(thread, .8), col, (.20, .19, .13)); col = n.mix(n.mul(trench, .5), col, (.03, .03, .02))
    height = n.sub(n.add(height, n.mul(thread, .0003)), n.mul(trench, .0008))
    # faded and dirty places
    col = n.mix(n.mul(n.step(.42, .7, n.noise(16, 6, .65)), .45), col, (.155, .148, .105))
    col = n.mix(n.mul(n.step(.55, .75, n.noise(9, 7, .7)), .45), col, (.055, .048, .034))
    col = n.mix(n.mul(n.step(.012, 0, s), .4), col, (.05, .045, .033))
    return col, metal, rough, height
for o in (glove, sleeve): o.data.materials.clear(); o.data.materials.append(bpy.data.materials.new(o.name))
# scale of the cloth: uv 0..1 is about 0.86 m around and 0.5 m along
surfaces['sleeve'].size = (.10/.86, .10/.5, 1)

nG, nS = len(glove.data.vertices), len(sleeve.data.vertices)
AP = np.concatenate([coords(glove), coords(sleeve)]); AW = np.concatenate([GW, SW])
tris, uvs = [], []
for o, off in ((glove, 0), (sleeve, nG)):
    o.data.calc_loop_triangles(); u = o.data.uv_layers.active.data
    for t in o.data.loop_triangles:
        tris.append([o.data.loops[l].vertex_index + off for l in t.loops]); uvs.append([tuple(u[l].uv) for l in t.loops])
np.savez(OUT + '/arms.npz', v=AP, w=AW, tris=np.array(tris), uv=np.array(uvs), joints=np.array(JOINTS), glove=nG,
         head=np.array([head[j] for j in JOINTS]), tail=np.array([tail[j] for j in JOINTS]),
         dorsal=dorsal, X=X, thumbward=thumbward, fdors=fdors)
print('glove %i, sleeve %i vertices, %i triangles' % (nG, nS, len(tris)))
glove.select_set(True); sleeve.select_set(True); bpy.context.view_layer.objects.active = glove
bpy.ops.object.join()
bake(glove, OUT, 'arms', surfaces, 2048, dict(glove=gloveextra, sleeve=sleeveextra), aodist=.03)
bpy.ops.wm.save_as_mainfile(filepath=OUT + '/arms.blend')
