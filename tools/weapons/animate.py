"""Hands on the weapons and all animations. Everything is made here, nothing is
measured from another game. The fingers close until they touch the weapon, and
the arms follow with inverse kinematics.

usage: OUT=<dir of arms.npz and <weapon>.npz> GAME=game/baselynx/model blender -b -P animate.py -- pistol ...

Units are meters and seconds. View: the eye is at 0, x forward, y left, z up.
"""
import math, os, shutil, sys
import numpy as np
from mathutils import Vector
from mathutils.bvhtree import BVHTree

OUT, GAME = os.environ['OUT'], os.environ['GAME']
SCALE = 58.0 # MD5 units per meter
rad = math.radians
unit = lambda v: np.asarray(v, float)/np.linalg.norm(v)
MIRROR = np.diag([1., -1, 1, 1])

# --- Math -------------------------------------------------------------------

def mat(R=np.eye(3), t=(0, 0, 0)):
    m = np.eye(4); m[:3, :3] = R; m[:3, 3] = t; return m
def rot(axis, a):
    x, y, z = unit(axis); c, s = math.cos(a), math.sin(a); C = 1 - c
    return np.array([[x*x*C+c, x*y*C-z*s, x*z*C+y*s], [y*x*C+z*s, y*y*C+c, y*z*C-x*s], [z*x*C-y*s, z*y*C+x*s, z*z*C+c]])
def about(p, R, move=(0, 0, 0)): p = np.asarray(p, float); return mat(R, p - R @ p + move)
def euler(r): # degrees, x: roll to the right, y: muzzle down, z: to the left
    return rot((0, 0, 1), rad(r[2])) @ rot((0, 1, 0), rad(r[1])) @ rot((1, 0, 0), rad(r[0]))
def tf(m, p): return np.asarray(p) @ m[:3, :3].T + m[:3, 3]
def quat(R): # x, y, z, w
    K = np.array([[R[0,0]-R[1,1]-R[2,2], 0, 0, 0], [R[1,0]+R[0,1], R[1,1]-R[0,0]-R[2,2], 0, 0],
                  [R[2,0]+R[0,2], R[2,1]+R[1,2], R[2,2]-R[0,0]-R[1,1], 0], [R[2,1]-R[1,2], R[0,2]-R[2,0], R[1,0]-R[0,1], R[0,0]+R[1,1]+R[2,2]]])/3
    return np.linalg.eigh(K)[1][:, -1]
def unquat(q):
    x, y, z, w = unit(q)
    return np.array([[1-2*(y*y+z*z), 2*(x*y-z*w), 2*(x*z+y*w)], [2*(x*y+z*w), 1-2*(x*x+z*z), 2*(y*z-x*w)], [2*(x*z-y*w), 2*(y*z+x*w), 1-2*(x*x+y*y)]])
def pchip(ts, ys, t):
    """Smooth curve through the keys that never overshoots"""
    ts = np.asarray(ts, float); ys = np.asarray(ys, float)
    if len(ts) == 1 or t <= ts[0]: return ys[0]
    if t >= ts[-1]: return ys[-1]
    i = int(np.searchsorted(ts, t, side='right')) - 1; h = ts[i+1] - ts[i]
    def slope(k):
        if k <= 0 or k >= len(ts) - 1: return np.zeros_like(ys[0])
        h0, h1 = ts[k] - ts[k-1], ts[k+1] - ts[k]; a, b = (ys[k] - ys[k-1])/h0, (ys[k+1] - ys[k])/h1
        w0, w1 = 2*h1 + h0, h1 + 2*h0
        with np.errstate(divide='ignore', invalid='ignore'): m = (w0 + w1)/(w0/a + w1/b)
        return np.where(a*b > 0, m, 0)
    u = (t - ts[i])/h
    return (1+2*u)*(1-u)**2*ys[i] + u*(1-u)**2*h*slope(i) + u*u*(3-2*u)*ys[i+1] + u*u*(u-1)*h*slope(i+1)
def curve(keys, t): return pchip([k[0] for k in keys], [k[1] for k in keys], t)

# --- The arm (the right one is a mirrored left one) -------------------------

A = np.load(OUT + '/arms.npz')
JN = [str(j) for j in A['joints']]; HEAD = dict(zip(JN, A['head'])); TAIL = dict(zip(JN, A['tail']))
HX, HT, HD = A['X'], A['thumbward'], A['dorsal']
AV, AW, NGLOVE = A['v'], A['w'], int(A['glove'])
HV, HW = AV[:NGLOVE], AW[:NGLOVE]
HS = (HV - HEAD['LW']).dot(unit(HEAD['LW'] - HEAD['LF'])) # distance to the wrist
FLEX = {}
for j, d in zip(JN, A['fdors']):
    if len(j) == 3: FLEX[j] = unit(np.cross(d, TAIL[j] - HEAD[j]))
FN = [['L%i%i' % (f, k) for k in (1, 2, 3)] for f in range(1, 6)]
rng = np.random.default_rng(1)
def samples(j, n=70, least=.6):
    i = np.nonzero((HW[:, JN.index(j)] > least) & (HS > .012))[0]
    return rng.permutation(i)[:n]
PAD = {j: samples(j) for j in FLEX}; PALM = samples('LW', 400, .8)

class Grip:
    """Angles of the fingers (degrees): bend[finger][joint], spread, thumb: opposition, to the side"""
    def __init__(self, bend, spread=(0, 0, 0, 0, 0), opp=25., side=0.):
        self.v = np.concatenate([np.asarray(bend, float).ravel(), spread, [opp, side]])
    def mats(self): return fingers(self.v)
def fingers(v):
    """Movement of every finger bone relative to the hand"""
    out = {}
    for f in range(5):
        T = np.eye(4)
        for k, j in enumerate(FN[f]):
            R = rot(FLEX[j], rad(v[f*3 + k]))
            if k == 0:
                R = rot(HD, rad(v[15 + f])) @ R
                if f == 0: R = rot(HX, rad(v[20])) @ rot(HD, rad(v[21])) @ R
            T = T @ about(HEAD[j], R); out[j] = T
    return out
OPEN = Grip([[5, 8, 5]] + [[18, 22, 12]]*4)
RELAX = Grip([[12, 18, 15], [28, 35, 18], [32, 40, 22], [36, 44, 24], [38, 46, 26]], opp=20)

class Solid:
    def __init__(self, v, tris): self.v, self.tris = np.asarray(v), np.asarray(tris); self.tree = BVHTree.FromPolygons([Vector(p) for p in self.v], self.tris.tolist())
    def depth(self, pts):
        """How deep is the deepest point inside of a part"""
        best = -1.
        for p in pts:
            q, n, _, d = self.tree.find_nearest(Vector(p), .03)
            if q is not None and (Vector(p) - q).dot(n) < 0: best = max(best, d)
        return best
def skin(v, idx, W, fm):
    """Positions of vertices of the glove"""
    p = np.zeros((len(idx), 3))
    for k, j in enumerate(JN):
        w = HW[idx, k]
        if w.max() > 1e-4: p += w[:, None]*tf(W @ fm.get(j, np.eye(4)), HV[idx])
    return p
def mirrored(solid): return Solid(solid.v*[1, -1, 1], solid.tris[:, ::-1])

def frame(x=None, t=None, d=None):
    """Rotation of the hand: x fingers, t to the thumb, d back of the hand. d counts, the other one is made perpendicular"""
    d = unit(d)
    if t is not None: t = np.asarray(t, float); t = unit(t - d*d.dot(t)); x = np.cross(d, t)
    else: x = np.asarray(x, float); x = unit(x - d*d.dot(x)); t = np.cross(x, d)
    return np.stack([x, t, d], 1) @ np.stack([HX, HT, HD], 1).T
def close(W, solid, start, limit, press=.0012, step=3., free=()):
    """Bends all fingers until they touch"""
    v = start.v.copy(); stop = np.zeros(15, bool)
    limit = np.asarray(limit, float).ravel()
    speed = np.tile([1., 1.15, .75], 5); speed[:3] = [.55, .9, .9]
    for n in range(60):
        for f in range(5):
            if f in free: continue
            for k in range(3):
                i = f*3 + k
                if stop[i]: continue
                old = v[i]; v[i] = min(limit[i], v[i] + step*speed[i])
                if v[i] >= limit[i]: stop[i] = True
                fm = fingers(v)
                for m in range(k, 3):
                    j = FN[f][m]
                    if solid.depth(skin(None, PAD[j], W, {**fm})) > press:
                        v[i] = old; stop[i] = True
                        break
        if stop[[i for i in range(15) if i//3 not in free]].all(): break
    g = Grip(np.zeros((5, 3))); g.v = v; return g
LIMIT = [[35, 50, 60]] + [[88, 105, 70]]*4

class Pose:
    def __init__(self, side, part, W, grip, pole=None): self.side, self.part, self.W, self.grip, self.pole = side, part, W, grip, pole
    def moved(self, move=(0, 0, 0), turn=(0, 0, 0), pivot=None, grip=None, part=None):
        """The same hand at another place. pivot: default is the middle of the hand"""
        W = MIRROR @ self.W @ MIRROR if self.side == 'R' else self.W
        c = tf(W, HEAD['L31']*[1, -1, 1] if self.side == 'R' else HEAD['L31']) if pivot is None else pivot
        W = about(c, euler(turn), move) @ W
        return Pose(self.side, part or self.part, MIRROR @ W @ MIRROR if self.side == 'R' else W, grip or self.grip, self.pole)

def grasp(side, part, solid, p, d, x=None, t=None, start=OPEN, limit=LIMIT, back=.012, down=.016, press=.0015, free=(), pinch=False, fixed=False):
    """The hand takes the part at the point p. d: direction of the back of the hand.
    fixed: p is exactly back/down from the middle of the hand, for things smaller than the palm"""
    f = lambda v: None if v is None else np.asarray(v, float)*([1, -1, 1] if side == 'R' else 1)
    p, d, x, t = f(p), unit(f(d)), f(x), f(t)
    if side == 'R': solid = mirrored(solid)
    R = frame(x, t, d)
    if pinch:
        tips = fingers(start.v); c = sum(w*tf(tips['L%i3' % k], TAIL['L%i3' % k] - .3*(TAIL['L%i3' % k] - HEAD['L%i3' % k])) for k, w in ((1, .5), (2, .25), (3, .25)))
        W = mat(R, p - R @ c)
    else:
        c = .5*(HEAD['L21'] + HEAD['L41']) - HX*back - HD*down
        W0 = mat(R, p - R @ c); fm = fingers(start.v)
        W = W0
        for off in () if fixed else np.arange(.045, -.03, -.0015): # move the palm to the surface
            W = mat(np.eye(3), d*off) @ W0
            if solid.depth(skin(None, PALM, W, fm)) > press: break
    g = close(W, solid, start, limit, free=free)
    return Pose(side, part, W, g)
def touch(pose, finger, p):
    """Moves one finger so that its pad is at the point p"""
    p = np.asarray(p, float)*([1, -1, 1] if pose.side == 'R' else 1); f = finger - 1; v = pose.grip.v.copy()
    j = FN[f][2]; padpoint = TAIL[j] - .35*(TAIL[j] - HEAD[j]) - HD*.008
    def err(a, b, s):
        w = v.copy(); w[f*3:f*3+3] = a, b, .55*b; w[15 + f] = s
        return np.linalg.norm(tf(pose.W @ fingers(w)[j], padpoint) - p) + 2e-5*abs(s)
    best = min((err(a, b, s), a, b, s) for a in range(-5, 90, 8) for b in range(5, 100, 8) for s in range(-20, 21, 8))
    for st in (4, 2, 1, .5):
        for _ in range(6): best = min([best] + [(err(a, b, s), a, b, s) for a in (best[1]-st, best[1], best[1]+st) for b in (max(0, best[2]-st), best[2], best[2]+st) for s in (best[3]-st, best[3], best[3]+st)])
    _, a, b, s = best; v[f*3:f*3+3] = a, b, .55*b; v[15 + f] = s; pose.grip.v = v
    print('   finger %i: %.1f mm from the target, bend %.0f %.0f, side %.0f' % (finger, best[0]*1000, a, b, s))
    return pose
def pocket(pos=(.17, .20, -.36)):
    """Left hand at the pocket, below the view: thumb up, half way between palm up and palm down"""
    R = frame(x=(.8, -.35, -.35), d=(.35, .93, .1))
    return Pose('L', 'cam', mat(R, np.array(pos) - R @ HEAD['L31']), RELAX)
def handmesh(pose):
    """Surface of a posed hand, as an obstacle for the other one"""
    i = np.nonzero(HS > -.005)[0]; new = -np.ones(NGLOVE, int); new[i] = np.arange(len(i))
    T = A['tris']; T = T[(T < NGLOVE).all(1)]; T = new[T]; T = T[(T >= 0).all(1)]
    v = skin(None, i, pose.W, fingers(pose.grip.v))
    return (v*[1, -1, 1], T[:, ::-1]) if pose.side == 'R' else (v, T)

UPPER, LOWER = np.linalg.norm(HEAD['LF'] - HEAD['LU']), np.linalg.norm(HEAD['LW'] - HEAD['LF'])
_u, _l = unit(HEAD['LF'] - HEAD['LU']), unit(HEAD['LW'] - HEAD['LF'])
WRIST = 25., 50. # degrees, it gets stiff from the first one on and never reaches the second one
def between(a, b):
    """Shortest rotation from a to b"""
    c = np.cross(a, b); s = np.linalg.norm(c)
    return rot(c, math.atan2(s, a.dot(b))) if s > 1e-9 else np.eye(3)
def arm(W, shoulder, pole):
    """Returns the movement (relative to the bind pose) of upper arm and forearm"""
    wrist = tf(W, HEAD['LW'])
    way = wrist - shoulder; dist = np.linalg.norm(way); way /= dist
    if dist > .985*(UPPER + LOWER): dist = .985*(UPPER + LOWER)
    dist = max(dist, .16)
    start = wrist - way*dist
    side = pole - way*way.dot(pole); side = unit(side)
    x = (UPPER**2 - LOWER**2 + dist**2)/(2*dist)
    elbow = start + way*x + side*math.sqrt(max(0, UPPER**2 - x*x))
    # A wrist does not bend as far as the inverse kinematics want: then the elbow
    # gives way, and with it the shoulder, nobody sees that one
    l, h = unit(wrist - elbow), W[:3, :3] @ _l
    a = math.degrees(math.acos(np.clip(l.dot(h), -1, 1)))
    if a > WRIST[0]:
        room = WRIST[1] - WRIST[0]; b = WRIST[0] + room*(1 - math.exp(-(a - WRIST[0])/room))
        l = rot(np.cross(h, l), rad(b)) @ h; elbow = wrist - l*LOWER
    u = unit(elbow - shoulder - .5*LOWER*pole/np.linalg.norm(pole)); start = elbow - u*UPPER
    # The arm rolls together with the hand. A plane through the elbow would turn
    # around within a moment when the arm is straight
    RF = between(h, l) @ W[:3, :3]; RU = between(RF @ _u, u) @ RF
    angle = math.degrees(math.acos(np.clip(l.dot(h), -1, 1)))
    F = mat(RF, elbow - RF @ HEAD['LF'])
    return {'LU': mat(RU, start - RU @ HEAD['LU']), 'LF': F, 'LT': F, 'LW': W}, angle

# --- Weapons ----------------------------------------------------------------

class Weapon:
    parents = {}
    def __init__(self, name, trigger, pos, turn, pivots={}):
        d = np.load('%s/%s.npz' % (OUT, name)); self.name, self.d = name, d
        self.parts = ['body'] + [str(j) for j in d['joints'] if j != 'body']
        self.vj = np.array([self.parts.index(str(j)) for j in d['joints']])[d['joint']]
        self.trigger = np.array(trigger, float); self.pivots = {**{p: (0, 0, 0) for p in self.parts}, **pivots}
        self.rest = mat(euler(turn), pos) @ mat(t=-self.trigger)
        self.solid = self.only(*self.parts)
        self.poses = {}
        self.shoulder = dict(L=np.array([.03, .17, -.35]), R=np.array([-.12, -.20, -.40]))
        self.pole = dict(L=np.array([-.15, .15, -1.]), R=np.array([-.10, -.10, -1.]))
    def only(self, *parts):
        T = self.d['tris']; keep = np.isin(self.vj[T[:, 0]], [self.parts.index(p) for p in parts])
        return Solid(self.d['v'], T[keep])
    def plus(self, *poses):
        v, t = [self.solid.v], [self.solid.tris]
        for p in poses: a, b = handmesh(p); t.append(b + sum(map(len, v))); v.append(a)
        return Solid(np.concatenate(v), np.concatenate(t))
    def frame(self, t, gun=None, parts={}, L=None, R=None, bump=()):
        """World matrices of all joints. gun: keys (t, (x, y, z, roll, pitch, yaw)), parts: the same
        for every part, L and R: keys (t, name of the pose), bump: (t, strength, time, 6 values)"""
        g = curve(gun, t) if gun else np.zeros(6)
        for t0, freq, damp, amp in bump:
            if t > t0: g = g + np.asarray(amp, float)*math.sin(2*math.pi*freq*(t - t0))*math.exp(-(t - t0)*damp)
        G = mat(t=g[:3]) @ about(tf(self.rest, self.trigger), euler(g[3:])) @ self.rest
        world = {'cam': np.eye(4), 'body': G}
        for p in sorted(self.parts[1:], key=lambda p: p in self.parents):
            k = curve(parts[p], t) if p in parts else np.zeros(6)
            world[p] = world[self.parents.get(p, 'body')] @ about(self.pivots[p], euler(k[3:]), k[:3])
        out = {p: world[p] for p in self.parts}
        for side, keys in (('L', L), ('R', R)):
            keys = keys or [(0, 'hold' + side)]
            ps = [self.poses[n] for _, n in keys]; ts = [k[0] for k in keys]
            Ws = [world[p.part] @ (MIRROR @ p.W @ MIRROR if side == 'R' else p.W) for p in ps]
            c = HEAD['L31']*([1, -1, 1] if side == 'R' else 1)
            qs = [quat(W[:3, :3]) for W in Ws]
            for i in range(1, len(qs)):
                if qs[i].dot(qs[i-1]) < 0: qs[i] = -qs[i]
            q = pchip(ts, qs, t); p = pchip(ts, [tf(W, c) for W in Ws], t); v = pchip(ts, [p_.grip.v for p_ in ps], t)
            R_ = unquat(q); W = mat(R_, p - R_ @ c)
            if side == 'R': W = MIRROR @ W @ MIRROR
            m = np.array([1, -1, 1]) if side == 'R' else 1
            pole = pchip(ts, [self.pole[side] if p_.pole is None else np.array(p_.pole, float) for p_ in ps], t)
            a, bend = arm(W, self.shoulder[side]*m + .35*(g[:3]*m), pole*m)
            self.worst = max(self.worst, (bend, side, round(t, 2)))
            for j, f in fingers(v).items(): a[j] = W @ f
            for j, M in a.items(): out[side + j[1:]] = MIRROR @ M @ MIRROR if side == 'R' else M
        return out

ARMPARENT = {'U': None, 'F': 'U', 'T': 'F', 'W': 'T'}
def skeleton(w):
    """names, parents, positions in the bind pose (no rotation there)"""
    names, parent, pos = ['origin'], [-1], [np.zeros(3)]
    for p in w.parts: names.append(p); parent.append(0 if p == 'body' else names.index('body')); pos.append(np.array(w.pivots[p], float))
    for side in 'LR':
        for j in JN:
            k = j[1:]; names.append(side + k)
            if k in ARMPARENT: par = ARMPARENT[k] and side + ARMPARENT[k]
            else: par = side + ('W' if k[1] == '1' else k[0] + str(int(k[1]) - 1))
            parent.append(names.index(par) if par else 0); pos.append(HEAD[j]*([1, -1, 1] if side == 'R' else 1))
    return names, parent, pos

def writemesh(w, path):
    names, parent, pos = skeleton(w)
    fmt = lambda v: '( %.6f %.6f %.6f )' % tuple(v)
    out = ['MD5Version 10', 'commandline ""', '', 'numJoints %i' % len(names), 'numMeshes 2', '', 'joints {']
    out += ['\t"%s"\t%i %s ( 0 0 0 )' % (n, p, fmt(q*SCALE)) for n, p, q in zip(names, parent, pos)] + ['}', '']
    def mesh(shader, tris, uvs, weights, points):
        """weights: function vertex -> [(joint, weight)]"""
        verts, look, idx = [], {}, []
        for T, U in zip(tris, uvs):
            t = []
            for v, uv in zip(T, U):
                k = (int(v), round(float(uv[0]), 5), round(float(uv[1]), 5))
                if k not in look: look[k] = len(verts); verts.append(k)
                t.append(look[k])
            idx.append(t[::-1]) # clockwise
        o = ['mesh {', '\tshader "%s"' % shader, '', '\tnumverts %i' % len(verts)]; ws = []
        for i, (v, a, b) in enumerate(verts):
            l = weights(v); o.append('\tvert %i ( %.5f %.5f ) %i %i' % (i, a, 1 - b, len(ws), len(l)))
            ws += ['%i %.5f %s' % (j, x, fmt((points[v] - pos[j])*SCALE)) for j, x in l]
        o += ['', '\tnumtris %i' % len(idx)] + ['\ttri %i %i %i %i' % (i, *t) for i, t in enumerate(idx)]
        return o + ['', '\tnumweights %i' % len(ws)] + ['\tweight %i %s' % (i, x) for i, x in enumerate(ws)] + ['}', '']
    n = len(AV); P = np.concatenate([AV, AV*[1, -1, 1]]); T = np.concatenate([A['tris'], A['tris'][:, ::-1] + n]); U = np.concatenate([A['uv'], A['uv'][:, ::-1]])
    def armweights(v):
        side = 'LR'[v >= n]; r = AW[v % n]; top = np.argsort(-r)[:4]; top = [k for k in top if r[k] > .01]; s = sum(r[k] for k in top)
        return [(names.index(side + JN[k][1:]), r[k]/s) for k in top]
    out += mesh('../arms/arms', T, U, armweights, P)
    out += mesh(w.name, w.d['tris'], w.d['uv'], lambda v: [(names.index(w.parts[w.vj[v]]), 1.0)], w.d['v'])
    open(path, 'w').write('\n'.join(out))

def writeanim(w, path, frames, fps):
    names, parent, pos = skeleton(w); rows = []
    for fr in frames + [frames[-1]]: # the engine does not show the last frame
        world = [np.eye(4)] + [fr[n] @ mat(t=p) for n, p in zip(names[1:], pos[1:])]; row = []
        for i, p in enumerate(parent):
            m = world[i] if p < 0 else np.linalg.inv(world[p]) @ world[i]
            q = quat(m[:3, :3]); q = -q if q[3] > 0 else q
            row.append(np.append(m[:3, 3]*SCALE, q[:3]))
        rows.append(row)
    rows = np.array(rows); base = rows[0]; moving = np.abs(rows - base).max(0) > 2e-4
    assert np.isfinite(rows).all()
    out = ['MD5Version 10', 'commandline ""', '', 'numFrames %i' % len(rows), 'numJoints %i' % len(names), 'frameRate %i' % fps, 'numAnimatedComponents %i' % moving.sum(), '', 'hierarchy {']
    start = 0
    for i, n in enumerate(names):
        out.append('\t"%s"\t%i %i %i' % (n, parent[i], sum(1 << k for k in range(6) if moving[i][k]), start)); start += moving[i].sum()
    out += ['}', '', 'bounds {'] + ['\t( -30 -30 -30 ) ( 40 30 30 )']*len(rows) + ['}', '', 'baseframe {']
    out += ['\t( %.5f %.5f %.5f ) ( %.6f %.6f %.6f )' % tuple(b) for b in base] + ['}', '']
    for f, row in enumerate(rows):
        out += ['frame %i {' % f] + ['\t' + ' '.join('%.4f' % x if i < 3 else '%.5f' % x for i, x in zip(np.nonzero(m)[0], r[m])) for r, m in zip(row, moving) if m.any()] + ['}', '']
    open(path, 'w').write('\n'.join(out))

def export(w, clips):
    d = os.path.join(GAME, w.name); os.makedirs(d, exist_ok=True)
    writemesh(w, '%s/%s.md5mesh' % (d, w.name))
    for name, (duration, fps, args) in clips.items():
        w.worst = (0,)
        n = round(duration*fps); writeanim(w, '%s/%s.md5anim' % (d, name), [w.frame(i/fps, **args) for i in range(n + 1)], fps)
        print('%s %s: %.2f s, wrist bent up to %.0f degrees (%s, %s s)' % (w.name, name, duration, *w.worst))
    for s in ('', '_bump', '_orm'):
        shutil.copyfile('%s/%s%s.jpg' % (OUT, w.name, s), '%s/%s%s.jpg' % (d, w.name, s))
        os.makedirs(GAME + '/arms', exist_ok=True); shutil.copyfile('%s/arms%s.jpg' % (os.environ.get('ARMS', OUT), s), '%s/arms/arms%s.jpg' % (GAME, s))

# --- The same for all weapons -----------------------------------------------

def idle(): # breathing, a loop of 4 s
    s = lambda t, a, p: a*math.sin(2*math.pi*(t/4 + p))
    return (4.0, 15, dict(gun=[(t, (s(t, .0008, .1), s(t, .0007, .35), s(t, .0022, 0), s(t, .25, .2), s(t, .22, .55), s(t, .18, .8))) for t in np.arange(0, 4.01, .25)]))
def raising(time=.4):
    return (time, 60, dict(gun=[(0, (-.10, .01, -.24, -18, 38, 10)), (time*.62, (.0, 0, .004, 1.5, -2.2, 0)), (time, (0,)*6)]))
def kick(back, up, time, side=.6, end=None):
    """Recoil: fast back, slow forward"""
    return [(0, (0,)*6), (.022, (-back, 0, back*.12, -side*2, -up*.8, -side)), (.05, (-back*.75, 0, back*.2, -side*2.4, -up, -side*1.2)), (time*.6, (-back*.12, 0, 0, side*.3, up*.10, side*.2)), (time, (0,)*6)] + (end or [])
Z = (0,)*6

BELOW = dict(d=(.42, .36, -.83), x=(.72, -.52, .46)) # left hand under the forend, the elbow is below

def rifle_hands(w, grip, lefthand, against=None):
    """Pistol grip: right hand"""
    r = grasp('R', 'body', w.solid, grip, d=(-.22, -.97, .05), t=(.30, 0, 1), start=Grip([[0, 5, 5]] + [[15, 20, 10]]*4, opp=30, side=-8), free=(1,))
    w.poses['holdR'] = touch(r, 2, w.trigger + [.004, -.004, 0])

def mp5():
    w = Weapon('mp5', (-.016, 0, -.050), (.30, -.095, -.150), (0, -3.5, 2.5), pivots=dict(toob=(.052, 0, -.05), barrel=(.2485, 0, .011), thingy=(.03, 0, .012), trigger=(-.018, 0, -.036)))
    rifle_hands(w, (-.080, 0, -.082), None)
    fore = w.only('body')
    w.poses['holdL'] = grasp('L', 'body', fore, (.190, 0, -.016), start=Grip([[5, 10, 5]] + [[12, 18, 8]]*4, opp=5, side=-18), **BELOW)
    mag = w.only('toob')
    m = grasp('L', 'toob', mag, (.064, 0, -.125), d=(-.25, .95, -.15), t=(.05, 0, 1), start=Grip([[5, 10, 5]] + [[18, 25, 10]]*4, opp=25))
    w.poses['mag'] = m
    w.poses['magopen'] = m.moved((-.01, .045, -.01), (12, 0, 0), grip=RELAX)
    w.poses['away'] = w.poses['holdL'].moved((-.02, .05, -.05), (0, 0, 10), grip=RELAX)
    # HK slap: the handle is pulled back and turned up into its notch, the flat hand hits it
    knob = w.only('barrel'); HOOK = Grip([[10, 15, 15]] + [[35, 35, 15]]*4, opp=40)
    w.poses['pull'] = grasp('L', 'barrel', knob, (.246, .030, .013), d=(-.45, .62, .64), x=(.50, -.80, .10), start=HOOK, limit=[[40, 45, 45]] + [[75, 80, 45]]*4, pinch=True)
    w.poses['pullopen'] = w.poses['pull'].moved((.012, .035, .010), grip=RELAX)
    LOCK = (-.098, 0, 0, 36, 0, 0)
    up = Solid(tf(about(w.pivots['barrel'], euler(LOCK[3:]), LOCK[:3]), knob.v), knob.tris)
    FLAT = Grip([[5, 8, 5]] + [[5, 7, 4]]*4, spread=(0, 3, 1, -1, -3), opp=5, side=-10)
    w.poses['slap'] = grasp('L', 'body', up, up.v[np.unique(up.tris)].mean(0), d=(-.10, .42, .90), x=(.80, -.60, 0), start=FLAT, limit=FLAT.v[:15])
    w.poses['slapup'] = w.poses['slap'].moved((-.030, .035, .115), (0, -22, 0))
    w.poses['slapdown'] = w.poses['slap'].moved((.005, .045, -.055), (-15, 8, 0))
    out = (-.05, .06, -.30, -25, -15, 0)
    export(w, {
        'idle': idle(), 'raise': raising(.5),
        'fire': (.20, 60, dict(gun=kick(.012, .8, .20, .15), parts=dict(thingy=[(0, Z), (.03, (-.035, 0, 0, 0, 0, 0)), (.075, Z)], trigger=[(0, (0, 0, 0, 0, 12, 0)), (.08, Z)]))),
        'reload': (2.6, 60, dict(
            gun=[(0, Z), (.26, (-.010, .010, .012, 9, -5, -3)), (.46, (-.022, .010, .014, 11, -7, -4)), (.62, (-.004, .012, .016, 14, -8, -4)), (.88, (.006, .012, .012, 20, -11, -6)), (1.25, (.010, .015, .022, 22, -13, -7)),
                 (1.70, (.008, .012, .020, 17, -10, -5)), (1.95, (-.010, .012, .014, 6, -7, -4)), (2.09, (-.010, .012, .016, 5, -7.5, -4)), (2.20, (-.004, .008, .002, 4, -2, -2)), (2.6, Z)],
            parts=dict(toob=[(0, Z), (.86, Z), (.98, (.012, 0, -.075, 0, 8, 0)), (1.17, out), (1.27, out), (1.52, (.010, 0, -.085, 0, 9, 0)), (1.60, (.003, 0, -.040, 0, 3, 0)), (1.70, Z)],
                barrel=[(0, Z), (.32, Z), (.46, (-.098, 0, 0, 0, 0, 0)), (.54, LOCK), (2.105, LOCK), (2.125, (-.098, 0, 0, 4, 0, 0)), (2.165, Z)],
                thingy=[(0, Z), (.32, Z), (.46, (-.070, 0, 0, 0, 0, 0)), (2.125, (-.070, 0, 0, 0, 0, 0)), (2.165, Z)]),
            L=[(0, 'holdL'), (.16, 'pullopen'), (.28, 'pull'), (.55, 'pull'), (.65, 'pullopen'), (.77, 'magopen'), (.85, 'mag'), (1.72, 'mag'), (1.80, 'magopen'), (1.98, 'slapup'), (2.04, 'slapup'), (2.11, 'slap'), (2.18, 'slapdown'), (2.34, 'away'), (2.54, 'holdL')],
            bump=[(.45, 8, 16, (-.003, 0, 0, 0, -.6, 0)), (.87, 7, 16, (0, 0, -.004, 0, 1.2, 0)), (1.69, 8, 13, (0, 0, .010, 1.5, -2.2, 0)), (2.11, 9, 12, (.004, 0, -.009, -2.5, 2.4, 0)), (2.165, 11, 16, (.006, 0, 0, 0, 1.0, 0))]))})

def thumb_to(pose, solid, target, deepest=.0015, along=None):
    """The same grip with the tip of the thumb at another place. It goes around the solid.
    along: place of the last joint, so that the thumb lies along the weapon"""
    mirror = np.array([1, -1, 1]) if pose.side == 'R' else 1
    p = np.asarray(target, float)*mirror; solid = mirrored(solid) if pose.side == 'R' else solid
    idx = np.concatenate([samples(j, 90, .5) for j in FN[0]])
    tip = TAIL['L13'] - .25*(TAIL['L13'] - HEAD['L13']) - HD*.006; use = [0, 1, 2, 15, 20, 21]; v0 = pose.grip.v
    lo, hi = np.array([-40, -5, -10, -45, -40, -60]), np.array([50, 65, 65, 45, 75, 45])
    def err(q):
        g = v0.copy(); g[use] = q; m = fingers(g); deep = max(solid.depth(skin(None, idx, pose.W, m)), 0)
        far = 0 if along is None else .7*np.linalg.norm(tf(pose.W @ m['L13'], HEAD['L13']) - np.asarray(along, float)*mirror)
        return np.linalg.norm(tf(pose.W @ m['L13'], tip) - p) + far + 8*max(deep - deepest, 0) + 2e-5*np.abs(q - v0[use]).sum(), deep
    starts = [v0[use]] + [np.array([a, b, 10, s, o, t], float) for a in (-25, 5) for b in (5, 35) for s in (-20, 15) for o in (-20, 15, 45) for t in (-35, 0)]
    found = sorted(((*err(q), q.copy()) for q in starts), key=lambda e: e[0])[:4]; results = []
    for best in found:
        for st in (16, 8, 4, 2, 1):
            for _ in range(8):
                old = best[0]
                for i in range(6):
                    for d in (-st, st):
                        q = best[2].copy(); q[i] = np.clip(q[i] + d, lo[i], hi[i]); e = (*err(q), q)
                        if e[0] < best[0]: best = e
                if best[0] == old: break
        results.append(best)
    best = min(results, key=lambda e: e[0])
    out = pose.moved(grip=Grip(np.zeros((5, 3)))); out.grip.v = v0.copy(); out.grip.v[use] = best[2]
    print('   thumb: %.1f mm, %.1f mm inside, %s' % (best[0]*1000, best[1]*1000, best[2])); return out

def pistol():
    """Poses and times of the reload were measured in a video of a replica: the pistol is turned
    until the opening of the grip points to the left hand"""
    w = Weapon('pistol', (.019, 0, -.030), (.365, -.052, -.112), (0, -2.0, 2.4), pivots=dict(thingy=(0, 0, .012), toob=(-.044, 0, -.09)))
    # yaw: how far the hand is behind the grip
    def right(yaw, x, z): return grasp('R', 'body', w.solid, (x, 0, z), d=(-math.sin(rad(yaw)), -math.cos(rad(yaw)), 0), t=(.30, 0, 1), start=Grip([[0, 5, 5]] + [[15, 20, 10]]*4, opp=30, side=-8), free=(1,))
    # Both thumbs lie on the left side of the frame, one in front of the other
    w.poses['holdR'] = thumb_to(touch(right(8, -.062, -.066), 2, w.trigger + [.004, -.004, 0]), w.solid, (-.022, .018, -.018), deepest=.005, along=(-.046, .020, -.020)) # the glove is soft
    both = w.plus(w.poses['holdR'])
    w.poses['holdL'] = grasp('L', 'body', both, (-.005, .010, -.068), d=(.42, .88, -.22), x=(.84, -.46, -.12), start=Grip([[0, 5, 5]] + [[20, 25, 10]]*4, opp=8, side=-5), press=.003)
    w.poses['holdL'] = thumb_to(w.poses['holdL'], both, (.038, .012, -.014), deepest=.002, along=(.012, .020, -.018))
    m = grasp('L', 'toob', w.only('toob'), (-.046, 0, -.098), d=(-.1, .75, -.66), x=(.75, -.5, 0), start=Grip([[5, 10, 5]] + [[20, 25, 10]]*4, opp=30))
    w.poses['mag'] = m
    w.poses['push'] = m.moved((-.004, .0, -.012), grip=RELAX)
    w.poses['open'] = m.moved((-.03, .05, -.10), (0, 0, 10), grip=RELAX)
    w.poses['away'] = w.poses['holdL'].moved((-.01, .07, -.05), (0, 0, 10), grip=RELAX)
    w.poses['pocket'] = pocket()
    # The thumb pushes the slide stop down
    # For this, the hand turns around the grip and the finger leaves the trigger
    r = right(52, -.049, -.048)
    w.poses['thumbR'], w.poses['pressR'] = (thumb_to(r, w.solid, t) for t in ((-.013, .029, .012), (-.013, .025, .004)))
    out = lambda d: (-.36*d, 0, -d, 0, 0, 0) # along the grip
    fallen, low = (-.10, -.34, -.16, 0, 20, 0), (-.13, -.16, -.27, 0, 0, 0)
    turned = (-.055, .030, .060, 66, -27, 40)
    gun = [(0, Z), (.10, (-.012, .006, .016, 14, -9, 8)), (.24, (-.050, .026, .054, 60, -25, 36)), (.55, turned), (.80, (-.055, .032, .058, 68, -28, 38)), (1.00, (-.050, .034, .052, 58, -26, 42))]
    seated = [(1.05, 9, 15, (0, .004, .010, 2, -3.0, 1))]
    mag = [(0, Z), (.19, Z), (.29, out(.085)), (.42, fallen), (.47, low), (.56, low), (.79, out(.112)), (.90, out(.060)), (.97, out(.030)), (1.05, Z)]
    L = [(0, 'holdL'), (.13, 'away'), (.36, 'pocket'), (.55, 'mag'), (1.06, 'mag'), (1.14, 'push'), (1.24, 'open')]
    BACK = (-.041, 0, 0, 0, 0, 0)
    export(w, {
        'idle': idle(), 'raise': raising(),
        'fire': (.20, 60, dict(gun=kick(.022, 4.5, .20, .4), parts=dict(thingy=[(0, Z), (.022, BACK), (.045, BACK), (.085, Z)]))),
        # The last shot: the slide stays open
        'fireempty': (.10, 60, dict(gun=kick(.022, 4.5, .20, .4), parts=dict(thingy=[(0, Z), (.022, BACK)]))),
        'reload': (1.5, 60, dict(gun=gun + [(1.18, (-.030, .020, .034, 30, -15, 24)), (1.36, (-.006, .003, .006, 4, -3, 3)), (1.5, Z)],
            parts=dict(toob=mag), L=L + [(1.46, 'holdL')], bump=seated)),
        'reloadempty': (1.5, 60, dict(gun=gun + [(1.16, (-.040, .026, .042, 38, -19, 30)), (1.24, (-.034, .020, .034, 30, -15, 24)), (1.40, (-.005, .002, .005, 4, -3, 3)), (1.5, Z)],
            parts=dict(toob=mag, thingy=[(0, BACK), (1.20, BACK), (1.225, Z)]), L=L + [(1.46, 'holdL')], R=[(0, 'holdR'), (1.00, 'holdR'), (1.13, 'thumbR'), (1.20, 'pressR'), (1.25, 'pressR'), (1.38, 'holdR')], bump=seated + [(1.22, 11, 18, (.008, 0, -.004, -1.5, 2.4, 0))]))})

def hammer_grip(w, p, side_d=(-.12, -.97, .20)):
    """The hand around the small of a classic stock"""
    r = grasp('R', 'body', w.solid, p, d=side_d, t=(.50, .10, .86), start=Grip([[0, 5, 5]] + [[15, 20, 10]]*4, opp=35, side=-5), free=(1,))
    w.poses['holdR'] = touch(r, 2, w.trigger + [.004, -.004, 0])

def thumb_beside(w, target, name='holdR'):
    """The thumb lies along the right side of the stock and does not go over the top,
    where the bolt is. target: place of its tip. It must not go into the weapon"""
    pose = w.poses[name]; p = np.asarray(target, float)*[1, -1, 1]; solid = mirrored(w.solid); idx = np.concatenate([samples(j, 150, .5) for j in FN[0]])
    tip = TAIL['L13'] - .35*(TAIL['L13'] - HEAD['L13'])
    def err(q):
        g = pose.grip.v.copy(); g[:3] = q[0], q[1], .6*q[1]; g[15], g[20], g[21] = q[2], q[3], q[4]; m = fingers(g)
        deep = max(solid.depth(skin(None, idx, pose.W, m)), 0)
        return np.linalg.norm(tf(pose.W @ m['L13'], tip) - p) + 12*max(deep - .001, 0) + 2e-5*np.abs(q).sum(), g, deep
    lo, hi = np.array([-20, 0, -30, -30, -45]), np.array([40, 55, 30, 45, 35])
    best = min(((*err(q), q) for q in (np.array([a, b, 0, o, s], float) for a in (-10, 5, 20) for b in (5, 25, 45) for o in (-15, 5, 25) for s in (-35, -15, 5, 25))), key=lambda b: b[0])
    for st in (8, 4, 2, 1):
        for _ in range(5):
            for i in range(5):
                for d in (-st, st):
                    q = best[3].copy(); q[i] = np.clip(q[i] + d, lo[i], hi[i]); e = (*err(q), q)
                    if e[0] < best[0]: best = e
    pose.grip.v = best[1]
    print('   thumb: %.1f mm from the target, %.1f mm inside, %s' % (np.linalg.norm(tf(pose.W @ fingers(best[1])['L13'], tip) - p)*1000, best[2]*1000, best[3]))

def shotgun():
    w = Weapon('shotgun', (-.016, 0, -.050), (.31, -.100, -.155), (0, -3.5, 2.6), pivots=dict(toob=(.19, 0, -.02), thingy=(.023, 0, .01), barrel=(.031, 0, -.018)))
    rifle_hands(w, (-.080, 0, -.082), None)
    w.poses['holdL'] = grasp('L', 'toob', w.only('body', 'toob'), (.185, 0, -.018), start=Grip([[5, 10, 5]] + [[12, 18, 8]]*4, opp=5, side=-18), **BELOW)
    shell = w.only('barrel')
    PINCH = Grip([[8, 15, 15]] + [[42, 38, 14], [46, 42, 16], [52, 50, 20], [56, 56, 24]], opp=48, side=0)
    s = grasp('L', 'barrel', shell, (.024, 0, -.018), d=(.20, .45, -.87), x=(.75, -.52, .40), start=PINCH, limit=[[40, 45, 45]] + [[62, 62, 40]]*4, pinch=True)
    w.poses['shell'] = s
    w.poses['let'] = s.moved((-.005, .012, -.030), grip=PINCH)
    w.poses['deep'] = s.moved((-.10, .08, -.16), (0, 20, 0), part='body')
    pump = [(0, Z), (.36, Z), (.47, (-.078, 0, 0, 0, 0, 0)), (.53, (-.078, 0, 0, 0, 0, 0)), (.66, Z)]
    down = (-.10, .06, -.20, -10, -30, 0)
    export(w, {
        'idle': idle(), 'raise': raising(),
        'fire': (.86, 60, dict(gun=[(0, Z), (.022, (-.045, 0, .004, -2, -3.5, -.6)), (.06, (-.036, 0, .010, -3, -5.2, -1)), (.24, (-.004, 0, .002, 0, -.6, 0)), (.34, (0, .002, .004, 3, -1.5, 1)), (.47, (-.012, .004, .008, 7, -4, 2)), (.64, (.006, .002, .002, 4, -.5, 1)), (.84, Z)],
            parts=dict(toob=pump, thingy=[(k, tuple(x*.62 for x in v)) for k, v in pump]), bump=[(.47, 9, 16, (-.005, 0, .001, 1, -.8, 0)), (.655, 9, 14, (.006, 0, -.002, -1, 1.0, 0))])),
        # one shell, this is repeated
        'reload': (.45, 60, dict(gun=[(0, (.0, .020, .045, 30, -14, -8)), (.24, (.0, .021, .049, 31, -16, -8)), (.30, (.006, .020, .050, 30, -16.5, -8)), (.45, (.0, .020, .045, 30, -14, -8))],
            parts=dict(barrel=[(0, down), (.02, down), (.17, (-.030, 0, -.042, 0, -28, 0)), (.24, (-.016, 0, -.016, 0, -12, 0)), (.32, (.012, 0, 0, 0, 0, 0)), (.38, (.030, 0, .004, 0, 0, 0)), (.40, (.030, 0, .004, 0, 0, 0))]),
            L=[(0, 'shell'), (.30, 'shell'), (.37, 'let'), (.45, 'deep')]))})

def double():
    hinge = (.093, 0, -.021)
    w = Weapon('double', (-.016, 0, -.050), (.19, -.098, -.155), (0, -3.8, 3.8), pivots=dict(barrel=hinge, toob=(.068, 0, .004), thingy=(0, 0, .015)))
    w.parents = dict(toob='barrel')
    hammer_grip(w, (-.092, 0, -.036))
    w.poses['holdL'] = grasp('L', 'barrel', w.only('barrel'), (.205, 0, -.012), start=Grip([[5, 10, 5]] + [[12, 18, 8]]*4, opp=5, side=-18), **BELOW)
    PINCH = Grip([[8, 15, 15]] + [[42, 38, 14], [46, 42, 16], [52, 50, 20], [56, 56, 24]], opp=40, side=0)
    s = grasp('L', 'toob', w.only('toob'), (.046, 0, .006), d=(.10, .15, .95), x=(.40, -.88, -.30), start=PINCH, limit=[[45, 50, 45]] + [[70, 70, 40]]*4, pinch=True)
    s.pole = (-.10, 1., -.45); w.poses['shells'] = s
    w.poses['push'] = s.moved((-.012, .008, .014), grip=Grip([[5, 10, 10]] + [[30, 24, 8]]*4, opp=30))
    w.poses['over'] = s.moved((-.02, .09, -.02), (0, 0, 0), part='body', grip=RELAX)
    w.poses['away'] = w.poses['holdL'].moved((-.03, .06, -.04), (0, 0, 8), grip=RELAX)
    w.poses['pocket'] = pocket()
    fetch = (-.14, .16, -.40, 0, -45, 10); A_ = 32
    export(w, {
        'idle': idle(), 'raise': raising(),
        'fire': (.48, 60, dict(gun=kick(.060, 7.5, .48, 1.0))),
        'reload': (2.2, 60, dict(
            gun=[(0, Z), (.16, (.0, .005, .008, 5, -3, 2)), (.36, (.020, .020, .005, 12, 9, 6)), (.52, (.030, .020, -.010, 14, -4, 6)), (.80, (.060, .026, -.075, 12, 6, 7)), (1.25, (.070, .030, -.100, 12, 7, 7)), (1.70, (.060, .024, -.080, 10, 6, 5)), (1.98, (.020, .010, -.010, 5, -4, 2)), (2.2, Z)],
            parts=dict(thingy=[(0, Z), (.10, Z), (.17, (0, 0, 0, 0, 0, -26)), (1.93, (0, 0, 0, 0, 0, -26)), (2.0, Z)],
                barrel=[(0, Z), (.15, Z), (.34, (0, 0, 0, 0, A_, 0)), (1.80, (0, 0, 0, 0, A_, 0)), (1.96, Z)],
                toob=[(0, Z), (.36, Z), (.44, (-.05, 0, 0, 0, 0, 0)), (.52, (-.15, -.03, .02, 0, -35, 0)), (.64, (-.34, -.26, -.06, 0, -150, -20)), (.72, (-.40, -.45, -.50, 0, -45, 10)), (.84, fetch), (.97, fetch), (1.28, (-.105, .012, .012, 0, -8, 0)), (1.38, (-.070, 0, 0, 0, 0, 0)), (1.70, Z)]),
            L=[(0, 'holdL'), (.40, 'holdL'), (.52, 'away'), (.72, 'pocket'), (.95, 'shells'), (1.71, 'shells'), (1.77, 'push'), (1.90, 'away'), (2.06, 'holdL')],
            bump=[(.33, 8, 14, (0, 0, -.006, 0, 1.6, 0)), (1.70, 9, 16, (.004, 0, 0, 0, .8, 0)), (1.95, 9, 13, (0, 0, .009, 1, -2.2, 0))]))})

def boltaction(w, knob, stroke, lift):
    """Poses of the right hand at the bolt, and the keys of a cycle"""
    # The knob is in the hand, between the palm and the fingers around it
    BOLT = Grip([[12, 15, 10]] + [[44, 46, 22], [46, 50, 24], [42, 42, 18], [46, 46, 20]], opp=30)
    b = grasp('R', 'thingy', w.only('thingy'), knob, d=(-.35, -.90, .10), x=(.75, -.25, .50), start=BOLT, limit=[[40, 55, 60]] + [[80, 95, 60]]*4, back=-.020, down=.024, fixed=True)
    w.poses['bolt'] = b
    w.poses['boltup'] = b.moved((0, 0, 0), (lift*.75, 0, 0), pivot=np.array(knob))
    w.poses['near'] = w.poses['holdR'].moved((.0, -.05, .0), (0, 0, 0), grip=RELAX)
    def cycle(t0, t1): # opening from t0 to t1
        return [(t0, Z), (t0 + .4*(t1 - t0), (0, 0, 0, -lift, 0, 0)), (t1, (-stroke, 0, 0, -lift, 0, 0))]
    def closing(t0, t1): return [(t0, (-stroke, 0, 0, -lift, 0, 0)), (t0 + .6*(t1 - t0), (0, 0, 0, -lift, 0, 0)), (t1, Z)]
    return cycle, closing

def sniper():
    w = Weapon('sniper', (-.016, 0, -.050), (.31, -.100, -.160), (0, -3.5, 2.6), pivots=dict(thingy=(-.052, 0, .004), toob=(.063, 0, -.05)))
    rifle_hands(w, (-.080, 0, -.082), None)
    w.poses['holdL'] = grasp('L', 'body', w.only('body'), (.205, 0, -.022), start=Grip([[5, 10, 5]] + [[12, 18, 8]]*4, opp=5, side=-18), **BELOW)
    opening, closing = boltaction(w, (-.052, -.054, .004), .072, 45) # more would hit the scope
    m = grasp('L', 'toob', w.only('toob'), (.063, 0, -.078), d=(-.15, .60, -.78), x=(.72, -.62, -.2), start=Grip([[5, 10, 5]] + [[18, 25, 10]]*4, opp=25))
    w.poses['mag'] = m; w.poses['magopen'] = m.moved((-.01, .035, -.03), grip=RELAX)
    w.poses['away'] = w.poses['holdL'].moved((-.02, .05, -.05), (0, 0, 10), grip=RELAX)
    out = (-.06, .08, -.30, -20, -15, 0)
    export(w, {
        'idle': idle(), 'raise': raising(),
        'fire': (1.26, 60, dict(gun=[(0, Z), (.022, (-.050, 0, .005, -2, -3.5, -.6)), (.06, (-.040, 0, .012, -3, -5.5, -1)), (.28, (-.003, 0, .002, 0, -.5, 0)), (.48, (.050, .018, -.028, 3, 1, 3)), (.74, (.060, .022, -.032, 7, 0, 4)), (.98, (.055, .018, -.030, 4, 1, 3)), (1.24, Z)],
            parts=dict(thingy=opening(.52, .76) + closing(.82, 1.02)),
            R=[(0, 'holdR'), (.16, 'holdR'), (.32, 'near'), (.48, 'bolt'), (.60, 'boltup'), (.94, 'boltup'), (1.03, 'bolt'), (1.13, 'near'), (1.25, 'holdR')],
            bump=[(.75, 9, 16, (-.005, 0, 0, 1, -.8, 0)), (.93, 9, 16, (.005, 0, 0, -1, .8, 0))])),
        # low like the K98
        'reload': (2.6, 60, dict(
            gun=[(0, Z), (.28, (.045, .016, -.045, 5, 0, 2)), (.65, (.060, .028, -.135, 9, 1, 3)), (1.1, (.065, .032, -.160, 11, 1, 3)), (1.7, (.065, .032, -.160, 11, 1, 3)), (2.05, (.058, .024, -.110, 7, 1, 3)), (2.32, (.048, .018, -.045, 5, 0, 2)), (2.6, Z)],
            parts=dict(thingy=opening(.24, .50) + closing(2.16, 2.36), toob=[(0, Z), (.62, Z), (.78, (0, 0, -.070, 0, 4, 0)), (1.08, out), (1.28, out), (1.80, (0, 0, -.085, 0, 6, 0)), (1.95, (0, 0, -.040, 0, 1, 0)), (2.13, Z)]),
            R=[(0, 'holdR'), (.10, 'near'), (.22, 'bolt'), (.34, 'boltup'), (2.28, 'boltup'), (2.37, 'bolt'), (2.46, 'near'), (2.58, 'holdR')],
            L=[(0, 'holdL'), (.28, 'holdL'), (.37, 'away'), (.46, 'magopen'), (.61, 'mag'), (2.15, 'mag'), (2.26, 'magopen'), (2.38, 'away'), (2.52, 'holdL')],
            bump=[(.49, 9, 16, (-.005, 0, 0, 1, -.8, 0)), (2.12, 8, 14, (0, 0, .008, 1, -1.8, 0)), (2.28, 9, 16, (.005, 0, 0, -1, .8, 0))]))})

def k98():
    w = Weapon('k98', (-.016, 0, -.056), (.100, -.091, -.159), (0, -4.3, 5.6), pivots=dict(thingy=(-.062, 0, .006), toob=(.026, 0, -.016), bottomhatch=(.03, 0, -.04)))
    hammer_grip(w, (-.092, 0, -.042))
    w.poses['holdR'] = touch(w.poses['holdR'].moved((-.004, -.005, -.004)), 2, w.trigger + [.004, -.004, 0])
    thumb_beside(w, (-.050, -.036, -.032))
    w.poses['holdL'] = grasp('L', 'body', w.only('body'), (.205, 0, -.018), start=Grip([[5, 10, 5]] + [[12, 18, 8]]*4, opp=5, side=-18), **BELOW)
    opening, closing = boltaction(w, (-.062, -.056, .0), .088, 68)
    PINCH = Grip([[8, 15, 15]] + [[42, 38, 14], [46, 42, 16], [52, 50, 20], [56, 56, 24]], opp=40, side=0)
    c = grasp('L', 'toob', w.only('toob'), (.006, 0, .008), d=(.05, .20, .95), x=(.45, -.85, -.30), start=PINCH, limit=[[45, 50, 45]] + [[70, 70, 40]]*4, pinch=True)
    c.pole = (-.10, 1., -.45); w.poses['clip'] = c
    w.poses['clipout'] = c.moved((-.03, .06, .02), part='body', grip=RELAX)
    w.poses['thumb'] = c.moved((-.004, .004, .016), grip=Grip([[22, 8, 5]] + [[25, 30, 12], [28, 34, 14], [34, 40, 16], [40, 46, 20]], opp=35))
    w.poses['away'] = w.poses['holdL'].moved((-.03, .06, -.04), (0, 0, 8), grip=RELAX)
    w.poses['pocket'] = pocket()
    top, fetch = .066, (-.12, .16, -.28, 0, -20, 10)
    export(w, {
        'idle': idle(), 'raise': raising(),
        'fire': (1.46, 60, dict(gun=[(0, Z), (.022, (-.052, 0, .005, -2, -3.8, -.6)), (.06, (-.042, 0, .012, -3, -6, -1)), (.30, (-.003, 0, .002, 0, -.5, 0)), (.52, (.060, .020, -.030, 3, 1, 3)), (.80, (.075, .024, -.034, 8, 0, 4)), (1.10, (.065, .020, -.032, 4, 1, 3)), (1.42, Z)],
            parts=dict(thingy=opening(.56, .82) + closing(.90, 1.14)),
            R=[(0, 'holdR'), (.18, 'holdR'), (.35, 'near'), (.52, 'bolt'), (.65, 'boltup'), (1.04, 'boltup'), (1.15, 'bolt'), (1.27, 'near'), (1.42, 'holdR')],
            bump=[(.81, 9, 16, (-.006, 0, 0, 1, -.8, 0)), (1.04, 9, 16, (.006, 0, 0, -1, .8, 0))])),
        # low, so the left hand is not in front of the eyes
        'reload': (2.8, 60, dict(
            gun=[(0, Z), (.30, (.045, .016, -.045, 5, 0, 2)), (.75, (.065, .030, -.150, 8, 3, 4)), (1.2, (.070, .034, -.175, 10, 4, 5)), (1.7, (.070, .034, -.178, 10, 4, 5)), (2.2, (.060, .024, -.120, 6, 2, 4)), (2.5, (.050, .018, -.050, 5, 1, 3)), (2.8, Z)],
            parts=dict(thingy=opening(.24, .52) + closing(2.38, 2.60),
                toob=[(0, Z), (.05, Z), (.10, (0, 0, -.004, 0, 0, 0)), (.52, (0, 0, -.004, 0, 0, 0)), (.53, fetch), (.98, fetch), (1.36, (-.006, .004, top + .028, 0, 6, 0)), (1.55, (0, 0, top, 0, 0, 0)), (1.72, (0, 0, top, 0, 0, 0)), (2.02, (0, 0, .006, 0, 0, 0)), (2.12, Z)]),
            R=[(0, 'holdR'), (.10, 'near'), (.22, 'bolt'), (.35, 'boltup'), (2.50, 'boltup'), (2.61, 'bolt'), (2.69, 'near'), (2.79, 'holdR')],
            L=[(0, 'holdL'), (.30, 'holdL'), (.46, 'away'), (.68, 'pocket'), (.95, 'clip'), (1.58, 'clip'), (1.72, 'thumb'), (2.10, 'thumb'), (2.26, 'clipout'), (2.44, 'away'), (2.62, 'holdL')],
            bump=[(.51, 9, 16, (-.006, 0, 0, 1, -.8, 0)), (1.54, 9, 16, (0, 0, -.004, 0, 1, 0)), (2.04, 9, 16, (0, 0, -.006, 0, 1.4, 0)), (2.52, 9, 16, (.006, 0, 0, -1, .8, 0))]))})

def grenadelauncher():
    drum = (0, 0, -.004)
    w = Weapon('grenadelauncher', (-.016, 0, -.050), (.31, -.110, -.170), (0, -3.5, 2.6), pivots=dict(barrel=(.152, 0, -.050), thingy=drum, toob=drum))
    w.parents = dict(thingy='barrel', toob='thingy')
    hammer_grip(w, (-.092, 0, -.036))
    thumb_beside(w, (-.050, -.022, .000))
    w.poses['holdL'] = grasp('L', 'barrel', w.only('barrel'), (.255, 0, -.010), start=Grip([[5, 10, 5]] + [[8, 12, 6]]*4, opp=5, side=-18), **BELOW)
    # All three grenades at once, the fingers are around the cases
    s = grasp('L', 'toob', w.only('toob'), (.040, 0, -.004), d=(-.85, .30, .42), x=(.15, -.62, .77), start=Grip([[5, 10, 8]] + [[25, 25, 12]]*4, opp=35), limit=[[45, 50, 45]] + [[75, 80, 45]]*4)
    s.pole = (-.10, 1., -.45); w.poses['rounds'] = s
    w.poses['push'] = s.moved((-.012, .006, .006), grip=Grip([[5, 10, 10]] + [[20, 18, 8]]*4, opp=30))
    w.poses['over'] = s.moved((-.05, .09, .0), (0, 0, 0), part='body', grip=RELAX)
    w.poses['away'] = w.poses['holdL'].moved((-.03, .06, -.04), (0, 0, 8), grip=RELAX)
    w.poses['pocket'] = pocket()
    fetch = (-.16, .16, -.42, 0, -45, 10); A_ = 30
    export(w, {
        'idle': idle(), 'raise': raising(),
        # The next chamber: the drum looks the same after a third of a turn
        'fire': (.34, 60, dict(gun=kick(.048, 6.0, .34, .9), parts=dict(thingy=[(0, (0, 0, 0, -120, 0, 0)), (.08, (0, 0, 0, -120, 0, 0)), (.27, Z)]), bump=[(.27, 10, 18, (0, 0, 0, 1.2, 0, 0))])),
        'reload': (2.4, 60, dict(
            gun=[(0, Z), (.16, (.0, .005, .008, 5, -3, 2)), (.38, (.005, .020, .010, 12, 9, 6)), (.56, (-.010, .020, .030, 14, -6, 6)), (.86, (.010, .022, .000, 12, 8, 7)), (1.35, (.012, .024, -.002, 12, 9, 7)), (1.90, (.010, .020, .004, 10, 7, 5)), (2.15, (.0, .008, .016, 5, -4, 2)), (2.4, Z)],
            parts=dict(barrel=[(0, Z), (.15, Z), (.36, (0, 0, 0, 0, A_, 0)), (1.95, (0, 0, 0, 0, A_, 0)), (2.13, Z)],
                toob=[(0, Z), (.38, Z), (.46, (-.05, 0, 0, 0, 0, 0)), (.56, (-.17, -.03, .02, 0, -35, 0)), (.68, (-.36, -.26, -.06, 0, -150, -20)), (.76, (-.42, -.45, -.50, 0, -45, 10)), (.88, fetch), (1.02, fetch), (1.36, (-.120, .012, .012, 0, -8, 0)), (1.48, (-.085, 0, 0, 0, 0, 0)), (1.82, Z)]),
            L=[(0, 'holdL'), (.42, 'holdL'), (.54, 'away'), (.76, 'pocket'), (1.00, 'rounds'), (1.83, 'rounds'), (1.90, 'push'), (2.04, 'away'), (2.24, 'holdL')],
            bump=[(.35, 8, 14, (0, 0, -.007, 0, 1.8, 0)), (1.81, 9, 16, (.005, 0, 0, 0, .9, 0)), (2.12, 9, 13, (0, 0, .010, 1, -2.4, 0))]))})

def launcher():
    w = Weapon('launcher', (-.016, 0, -.055), (.32, -.125, -.195), (0, -3.0, 2.6), pivots=dict(toob=(.060, 0, -.05)))
    rifle_hands(w, (-.084, 0, -.084), None)
    w.poses['holdL'] = grasp('L', 'body', w.only('body'), (.250, 0, .005), start=Grip([[5, 10, 5]] + [[8, 12, 6]]*4, opp=5, side=-18), **BELOW)
    m = grasp('L', 'toob', w.only('toob'), (.062, 0, -.130), d=(-.15, .95, -.28), t=(.10, 0, 1), start=Grip([[5, 10, 5]] + [[12, 18, 8]]*4, opp=25))
    w.poses['mag'] = m; w.poses['magopen'] = m.moved((-.01, .045, -.02), (10, 0, 0), grip=RELAX)
    w.poses['away'] = w.poses['holdL'].moved((-.02, .06, -.05), (0, 0, 10), grip=RELAX)
    out = (-.06, .08, -.36, -20, -12, 0)
    export(w, {
        'idle': idle(), 'raise': raising(),
        'fire': (.60, 60, dict(gun=kick(.050, 5.0, .60, .9))),
        'reload': (2.5, 60, dict(
            gun=[(0, Z), (.30, (-.010, .012, .016, 14, -7, -2)), (.55, (-.006, .016, .024, 20, -11, -4)), (1.1, (.004, .018, .030, 22, -13, -6)), (1.85, (.0, .016, .028, 19, -11, -4)), (2.15, (-.004, .010, .014, 8, -5, -1)), (2.5, Z)],
            parts=dict(toob=[(0, Z), (.50, Z), (.68, (0, 0, -.110, 0, 3, 0)), (.98, out), (1.20, out), (1.72, (0, 0, -.130, 0, 5, 0)), (1.88, (0, 0, -.060, 0, 1, 0)), (2.05, Z)]),
            L=[(0, 'holdL'), (.16, 'away'), (.34, 'magopen'), (.48, 'mag'), (2.07, 'mag'), (2.17, 'magopen'), (2.29, 'away'), (2.45, 'holdL')],
            bump=[(.50, 7, 15, (0, 0, -.005, 0, 1.4, 0)), (2.04, 8, 13, (0, 0, .012, 1.5, -2.6, 0))]))})

def defib():
    """A paddle in every hand. CGameObjPlayer::REVIVE_TIME: the shock is at 1.5 s, the weapon needs .14 s to go away"""
    c = (0, .20, 0); R0 = np.array((.36, -.10, -.19))
    w = Weapon('defib', (0, 0, 0), tuple(R0), (0, 0, 0), pivots=dict(toob=c)); w.parents = dict(toob='cam')
    fist = Grip([[0, 5, 5]] + [[25, 30, 12]]*4, opp=30, side=-8)
    w.poses['holdR'] = grasp('R', 'body', w.only('body'), (-.004, 0, -.004), d=(-.30, -.95, .05), t=(.15, 0, 1), start=fist)
    w.poses['holdL'] = grasp('L', 'toob', w.only('toob'), (-.004, .20, -.004), d=(-.30, .95, .05), t=(.15, 0, 1), start=fist)
    S_ = 1.36 # shock
    #       time   x     y     z    roll pitch yaw (to the other hand)
    keys = [(0,   .22, .150, -.52,  0,  30,  20), (.24, .345, .092, -.185, 4, 6, 72), (.30, .345, .088, -.180, 4, 4, 78), (.80, .345, .088, -.180, 4, 4, 78),
            (.96, .360, .120, -.160, 0,   6,  14), (1.18, .490, .105, -.165, 0, 14, 5), (S_, .505, .104, -.172, 0, 15, 5),
            (S_ + .05, .465, .112, -.135, 0, 8, 8), (S_ + .16, .492, .105, -.162, 0, 13, 5), (1.82, .24, .160, -.56, 0, 40, 15)]
    def rub(t, s): # against each other, to spread the gel
        return s*.022*math.sin(2*math.pi*(t - .32)*4.2) if .32 < t < .32 + 2/4.2 else 0.
    times = sorted({k[0] for k in keys} | set(np.arange(.30, .82, .02).round(3)))
    at = lambda t: pchip([k[0] for k in keys], [np.array(k[1:]) for k in keys], t)
    right, left = [], []
    for t in times:
        x, y, z, r, p, a = at(t)
        right.append((t, (x - R0[0] + rub(t, .5), -y - R0[1], z - R0[2] + rub(t, 1), -r, p, a)))
        left.append((t, (x - c[0] - rub(t, .5), y - c[1], z - c[2] - rub(t, 1), r, p, -a)))
    clip = dict(gun=right, parts=dict(toob=left))
    away = dict(gun=[(0, right[-1][1])], parts=dict(toob=[(0, left[-1][1])]))
    export(w, {'fire': (1.82, 60, clip), 'idle': (.5, 4, away)})

WEAPONS = dict(defib=defib, grenadelauncher=grenadelauncher, mp5=mp5, pistol=pistol, shotgun=shotgun, double=double, sniper=sniper, k98=k98, launcher=launcher)
if __name__ == '__main__':
    for n in sys.argv[sys.argv.index('--') + 1:] if '--' in sys.argv else WEAPONS: WEAPONS[n]()
