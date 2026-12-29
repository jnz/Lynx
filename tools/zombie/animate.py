#!/usr/bin/env python3
"""Movements of the zombies, writes model/zombie/{idle,run,attack,death,deathfront}.md5anim.

Everything is calculated here, there are no recordings. The feet are placed
first, the legs follow. usage: see rig.py. Needs numpy.
"""
import os, re, sys
import numpy as np

OUT = os.environ.get('OUT', 'game/baselynx/model/zombie')
SCALE = 4.1/1.80/.055   # MD5 units per meter, like in rig.py
SPEED = 10/(4.1/1.80)   # m/s, speed of the normal zombie in GameObjZombie.cpp
X, Y, Z = np.eye(3)

joints = re.findall(r'\t"(\w+)"\t(-?\d+) \( (\S+) (\S+) (\S+) \)', open(os.environ.get('MESH', OUT + '/zombie.md5mesh')).read().split('mesh {')[0])
NAMES = [j[0] for j in joints]
PARENT = [int(j[1]) for j in joints]
BIND = {j[0]: np.array(j[2:], float)/SCALE for j in joints}


def rot(axis, deg):
    a, (x, y, z) = np.radians(deg), axis
    K = np.array([[0, -z, y], [z, 0, -x], [-y, x, 0]])
    return np.eye(3) + np.sin(a)*K + (1 - np.cos(a))*K @ K

def euler(pitch=0, roll=0, yaw=0):
    """pitch: forward, roll: to the right side, yaw: to the left"""
    return rot(Z, yaw) @ rot(Y, pitch) @ rot(X, roll)

def unit(v):
    return np.asarray(v, float)/np.linalg.norm(v)

def frame(u, h):
    u = unit(u)
    h = unit(h - u*(u @ h))
    return np.stack([u, h, np.cross(u, h)], 1)

def aim(bone, hinge, u, h):
    """Rotation of a bone with a joint like an elbow to the direction u with the hinge h"""
    return frame(u, h) @ frame(bone, hinge).T

def curve(keys, period=None):
    """Smooth curve through (time, value...), without overshooting. A loop with a period"""
    k = np.array(keys, float)
    if period:
        k = np.concatenate([k - np.eye(k.shape[1])[0]*period, k, k + np.eye(k.shape[1])[0]*period])
    t, v = k[:, 0], k[:, 1:]
    h = np.diff(t)[:, None]
    d = np.diff(v, axis=0)/h
    m = np.zeros_like(v)
    a, b = d[:-1], d[1:]
    with np.errstate(divide='ignore', invalid='ignore'):
        m[1:-1] = np.where(a*b > 0, 2*a*b/(a + b), 0)
    def f(x):
        if period:
            x = x % period
        i = int(np.clip(np.searchsorted(t, x, 'right') - 1, 0, len(t) - 2))
        s, w = (x - t[i])/h[i, 0], h[i, 0]
        return ((2*s**3 - 3*s**2 + 1)*v[i] + (s**3 - 2*s**2 + s)*w*m[i] + (3*s**2 - 2*s**3)*v[i+1] + (s**3 - s**2)*w*m[i+1])
    return f


class Pose:
    def __init__(self, pelvis, lift):
        """pelvis: rotation, lift: movement of the pelvis"""
        self.R = {'origin': np.eye(3), 'pelvis': pelvis}
        self.P = {'origin': np.zeros(3), 'pelvis': BIND['pelvis'] + lift}
        self.stretch = 0

    def add(self, name, R):
        """R: rotation in the world"""
        p = NAMES[PARENT[NAMES.index(name)]]
        self.P[name] = self.P[p] + self.R[p] @ (BIND[name] - BIND[p])
        self.R[name] = R

    def turn(self, name, **angles):
        self.add(name, self.R[NAMES[PARENT[NAMES.index(name)]]] @ euler(**angles))

    def arm(self, s, upper, fore, twist=0, wrist=15, curl=35):
        """Directions relative to the chest (x forward, y away from the body, z up)"""
        m = 1 if s == 'L' else -1
        C = self.R['chest']
        u, f = (C @ (unit(v)*[1, m, 1]) for v in (upper, fore))
        self.add('shoulder' + s, C @ rot(X, m*np.clip(12 + 22*unit(upper)[2], -6, 30)))
        # A straight elbow has no axis: mix it with the one of an arm that is just lifted
        side = m*Y
        k = np.cross(side, u)
        lifted = -m*Z + np.cross(k, -m*Z) + np.cross(k, np.cross(k, -m*Z))/(1.05 + side @ u)
        h = np.cross(u, f) + .5*lifted
        b = lambda n, c: BIND[c + s] - BIND[n + s]
        self.add('arm' + s, aim(b('arm', 'forearm'), -m*Z, u, h))
        F = aim(b('forearm', 'hand'), -m*Z, f, h)
        self.add('forearm' + s, rot(f, m*twist*.45) @ F)
        H = rot(f, m*twist) @ F
        self.add('hand' + s, H @ rot(X, -m*wrist))
        self.add('fingers' + s, H @ rot(X, -m*(wrist + curl)))

    def leg(self, s, ball, pitch, yaw=0, knee=0, toes=None, front=None):
        """ball: where the ball of the foot is, pitch: heel up. knee: outwards,
        front: where the knee points to"""
        m = 1 if s == 'L' else -1
        F = rot(Z, m*yaw) @ rot(Y, pitch)
        ankle = np.asarray(ball) - F @ (BIND['toes' + s] - BIND['foot' + s])
        self.add('thigh' + s, np.eye(3))
        hip = self.P['thigh' + s]
        A, B = BIND['shin' + s] - BIND['thigh' + s], BIND['foot' + s] - BIND['shin' + s]
        a, b = np.linalg.norm(A), np.linalg.norm(B)
        d = ankle - hip
        n = np.linalg.norm(d)
        self.stretch = max(self.stretch, n/(a + b))
        n, d = min(n, .995*(a + b)), d/n
        front = rot(Z, m*(yaw*.6 + knee)) @ (X if front is None else unit(front))
        front = unit(front - d*(front @ d))
        c = (a*a + n*n - b*b)/(2*a*n)
        u = d*c + front*np.sqrt(1 - c*c)
        h = np.cross(d, -front)
        self.R['thigh' + s] = aim(A, Y, u, h)
        self.add('shin' + s, aim(B, Y, d*n - u*a, h))
        self.add('foot' + s, F)
        self.add('toes' + s, rot(Z, m*yaw) @ rot(Y, max(0, pitch - 40) if toes is None else toes))


def wave(p, amount, phase=0, times=1):
    return amount*np.sin(2*np.pi*(times*p + phase))

# --- Idle: tired, the weight goes from one leg to the other ------------------

def idle(t):
    p = t/4.4
    sway = wave(p, 1)
    pose = Pose(euler(4 + wave(p, 1, .1, 2), -2.5*sway, 6 + wave(p, 2, .2)), np.array([-.01, .022*sway, -.045 + wave(p, .006, .2, 2)]))
    breath = wave(p, 1, 0, 2)
    pose.turn('belly', pitch=9 + breath, roll=3*sway, yaw=-3)
    pose.turn('chest', pitch=13 + 1.5*breath, roll=2.5 + 2*wave(p, 1, -.06), yaw=wave(p, 3, .15))
    twitch = np.exp(-((p - .62)/.018)**2) - .6*np.exp(-((p - .67)/.02)**2)
    pose.turn('neck', pitch=9 - breath, roll=5 + 5*twitch, yaw=wave(p, 5, -.1))
    pose.turn('head', pitch=-11 + wave(p, 3, .3), roll=8 + wave(p, 3, .05) + 8*twitch, yaw=wave(p, 6, -.15) + 9*twitch)
    pose.arm('L', (.10 + .03*breath, .27, -1), (.38 + wave(p, .05, -.1), .10, -1), twist=-65, wrist=12, curl=32)
    pose.arm('R', (-.04 + wave(p, .03, -.12), .22, -1), (.62 + wave(p, .05, .2) + .25*twitch, -.12, -1), twist=-50, wrist=38, curl=48)
    pose.leg('L', (.13, .135, .025), 0, yaw=10)
    pose.leg('R', (.00, -.150, .025), 0, yaw=24)
    return pose

# --- Run: leaned forward, one leg is lame ------------------------------------

RUN = .64
STANCE = .30        # part of the time a foot is on the ground
STEP = SPEED*RUN*STANCE
def foot(lame):
    """Way of the ball of the foot over the phase: x, z, pitch"""
    front, back = .50*STEP + .02, -.50*STEP + .02
    v = -.6*STEP/STANCE*(1 - STANCE)
    up = .55 if lame else 1
    z = curve([(0, .025), (STANCE*.5, .025), (STANCE, .025), (.45, .025 + .20*up), (.62, .025 + .23*up), (.82, .025 + .12*up), (.95, .045)], 1)
    a = curve([(0, -2), (.05, 0), (STANCE*.45, 3), (STANCE, 48), (.45, 74*(.8 if lame else 1)), (.66, 38), (.85, -6), (.95, -8)], 1)
    def f(p):
        p %= 1
        if p < STANCE:
            x = front + (back - front)*p/STANCE
        else:
            s = (p - STANCE)/(1 - STANCE)
            x = (2*s**3 - 3*s**2 + 1)*back + (s**3 - 2*s**2 + s)*v + (3*s**2 - 2*s**3)*front + (s**3 - s**2)*v
        return x, z(p)[0], a(p)[0]
    return f
GOOD, LAME = foot(False), foot(True)

def run(t):
    p = t/RUN
    s = np.cos(2*np.pi*(p - .02))       # 1: the left foot is in front
    bob = -np.cos(4*np.pi*(p - .13))    # lowest in the middle of the stance
    pose = Pose(euler(15 + 2*bob, 4*np.sin(2*np.pi*(p + .02)), -9*s), np.array([0, .018*np.sin(2*np.pi*(p + .02)), -.085 + .030*bob + wave(p, .008, .3)]))
    pose.turn('belly', pitch=9 + wave(p, 2, .1, 2), roll=-3*np.sin(2*np.pi*p), yaw=6*s)
    pose.turn('chest', pitch=11 + wave(p, 3, .0, 2), roll=5 + wave(p, 4, -.1), yaw=11*np.cos(2*np.pi*(p - .06)))
    pose.turn('neck', pitch=-8 + wave(p, 3, -.05, 2), roll=5, yaw=-4*s)
    pose.turn('head', pitch=-16 + wave(p, 5, -.12, 2), roll=11 + wave(p, 5, -.2), yaw=-6*s)
    # The left arm reaches for the victim, the right one hangs and follows late
    pose.arm('L', (.95 - .16*s, .30, -.42 + wave(p, .10, .1, 2)), (1, -.12 + wave(p, .07, .3), .22 + wave(p, .14, -.05, 2)), twist=-10, wrist=8 + wave(p, 12, -.1, 2), curl=28)
    late = np.cos(2*np.pi*(p - .10))
    pose.arm('R', (.05 + .50*late, .34, -.95), (.80 + .45*late, -.10, -.62 + .30*late), twist=-40, wrist=25 + wave(p, 14, -.1), curl=42)
    x, z, a = GOOD(p)
    pose.leg('L', (x, .085, z), a, yaw=6)
    x, z, a = LAME(p + .5)
    pose.leg('R', (x, -.105, z), a, yaw=20, knee=4)
    return pose

# --- Attack: raises the arms and strikes, the hit is after 0.5 s --------------

ATTACK = 1.0        # like ATTACK_INTERVAL in GameObjZombie.cpp
body = curve([(0, 12, 0, 0, -.03), (.28, -7, 14, -.05, -.01), (.40, 2, 8, .02, -.03), (.50, 30, -17, .13, -.10), (.60, 33, -20, .13, -.11), (.80, 20, -6, .05, -.06)], ATTACK)
right = curve([(0, .75, .35, -.50, 1, -.05, .10), (.27, .35, .55, .85, .05, .10, 1), (.38, .55, .40, .85, .55, -.05, .90), (.50, 1, .05, -.25, 1, -.25, -.45), (.60, .75, -.10, -.75, .75, -.45, -.75), (.80, .60, .25, -.70, 1, -.20, -.20)], ATTACK)
left = curve([(0, .85, .30, -.40, 1, -.10, .15), (.31, .55, .60, .50, .35, .05, 1), (.44, .75, .45, .45, .85, -.05, .60), (.56, 1, .10, -.35, 1, -.30, -.35), (.66, .75, -.05, -.75, .80, -.40, -.60), (.84, .65, .25, -.65, 1, -.20, .0)], ATTACK)
hands = curve([(0, 10, 30), (.28, -30, 12), (.42, -25, 15), (.52, 30, 45), (.65, 35, 55), (.82, 15, 35)], ATTACK)

def attack(t):
    pitch, yaw, fwd, down = body(t)
    pose = Pose(euler(6 + .25*pitch, 0, .4*yaw), np.array([fwd, wave(t, .012), -.03 + down]))
    pose.turn('belly', pitch=.35*pitch, yaw=.4*yaw, roll=2)
    pose.turn('chest', pitch=6 + .45*body(t - .02)[0], yaw=.8*body(t - .015)[1], roll=3)
    late = body(t - .05)
    pose.turn('neck', pitch=-.35*pitch, yaw=-.5*yaw, roll=4)
    pose.turn('head', pitch=-6 - .30*late[0], yaw=-.6*late[1], roll=8 + wave(t, 4, .2))
    r, l = right(t), left(t)
    wrist, curl = hands(t)
    pose.arm('R', r[:3], r[3:], twist=-15, wrist=wrist, curl=curl)
    wrist, curl = hands(t - .06)
    pose.arm('L', l[:3], l[3:], twist=-15, wrist=wrist, curl=curl)
    pose.leg('L', (.27, .135, .025), 0, yaw=8)
    pose.leg('R', (-.12, -.150, .025), curve([(0, 8), (.28, 2), (.52, 34), (.65, 36), (.85, 14)], ATTACK)(t)[0], yaw=22)
    return pose

# --- Death: at the end the body sinks into the floor --------------------------

DEATH, SINK = 6.3, 5.3  # the game stops before SINK and waits, see BODY_REST_TIME in Obj.h
def sink(t):
    s = np.clip((t - SINK)/(DEATH - SINK - .1), 0, 1)
    return -.62*s*s*(3 - 2*s)

# On the back. Pelvis: x, z, pitch / spine, neck, head: pitch / arms / legs: x, z, pitch of the ball, front of the knee: x, z
fall = curve([(0, .0, -.04, 6), (.10, -.05, -.06, -6), (.30, -.22, -.26, -24), (.52, -.42, -.62, -52), (.70, -.50, -.835, -80), (.80, -.51, -.815, -84), (.92, -.52, -.843, -88), (DEATH, -.52, -.843, -88)])
bend = curve([(0, 14, 8, -8), (.09, -16, -14, -18), (.30, 12, 16, 10), (.52, 20, 26, 18), (.68, 5, 2, 0), (.78, 1, -9, -6), (.90, 2, 6, 4), (1.05, 1, -1, -1), (DEATH, 1, -1, -1)])
lay = curve([(0, .55, .35, -.7, 1, 0, 0), (.12, .75, .50, .10, .85, .15, .50), (.35, .95, .45, .25, .90, .10, .45), (.60, .55, .75, .15, .60, .45, .55), (.78, -.01, .95, .05, .10, .85, .50), (.95, -.04, .95, -.10, .06, .80, .60), (DEATH, -.04, .95, -.10, .06, .80, .60)])
lax = curve([(0, .10, .35, -.9, .6, 0, -.8), (.14, .55, .60, -.40, .9, .05, .10), (.38, .60, .70, -.30, .85, .10, .10), (.62, .30, .85, -.45, .30, .45, -.60), (.76, -.01, .75, -.65, .10, .35, -.95), (DEATH, -.02, .75, -.65, .09, .35, -.95)])
heel = curve([(0, .13, .025, 0, 1, 0), (.25, .15, .03, -4, 1, .2), (.45, .20, .10, -28, .8, .6), (.62, .28, .26, -62, .4, 1), (.75, .33, .23, -66, .1, 1), (.90, .335, .185, -60, .1, 1), (DEATH, .335, .185, -60, .1, 1)])
slip = curve([(0, .00, .025, 0, 1, 0), (.30, -.02, .025, 6, 1, .2), (.55, .02, .025, 2, .8, .7), (.75, .06, .025, 0, .5, 1), (1.0, .07, .025, 0, .5, 1), (DEATH, .07, .025, 0, .5, 1)])
over = curve([(0, 0), (.7, 0), (1.3, 1), (DEATH, 1)]) # the right knee falls to the side

def death(t):
    x, z, pitch = fall(t)
    down = np.array([0, 0, sink(t)])
    pose = Pose(euler(pitch, 0, 0) @ rot(X, 0), np.array([x, 0, z]) + down)
    spine, neck, head = bend(t)
    flat = np.clip((t - .4)/.5, 0, 1)
    pose.turn('belly', pitch=.4*spine)
    pose.turn('chest', pitch=.6*spine, yaw=4*(1 - flat))
    pose.turn('neck', pitch=neck, roll=4)
    pose.turn('head', pitch=head, roll=6, yaw=-38*flat*over(t)[0] - 6)
    l, r = lay(t), lax(t)
    pose.arm('L', l[:3], l[3:], twist=-20, wrist=10 - 22*flat, curl=30 - 12*flat)
    pose.arm('R', r[:3], r[3:], twist=-35 + 30*flat, wrist=18 - 28*flat, curl=40 - 20*flat)
    x, z, a, kx, kz = heel(t)
    pose.leg('L', (x, .15, z) + down, a, yaw=14, toes=min(0, a), front=(kx, 0, kz))
    x, z, a, kx, kz = slip(t)
    o = over(t)[0]
    pose.leg('R', (x, -.150 - .05*o, z + .015*o) + down, a, yaw=24 + 25*o, toes=0, front=(kx, .75*o, kz))
    return pose

# On the knees first, then on the face
kneel = curve([(0, .0, -.04, 6), (.18, .07, -.20, 12), (.40, .26, -.455, 4), (.50, .27, -.44, 6), (.62, .30, -.455, 16), (.85, .60, -.63, 52), (1.02, .75, -.825, 84), (1.12, .765, -.81, 88), (1.24, .77, -.83, 90), (DEATH, .77, -.83, 90)])
slump = curve([(0, 14, 8, -8), (.20, 26, 14, 8), (.42, 34, 26, 22), (.60, 20, 14, 16), (.85, 12, -8, -14), (1.02, 1, -14, -20), (1.14, -5, -4, -8), (1.28, -1, -8, -8), (DEATH, -1, -8, -8)])
drop = curve([(0, .55, .35, -.7, 1, 0, 0), (.25, .15, .35, -1, .45, .05, -1), (.45, .05, .30, -1, .25, .05, -1), (.70, .30, .50, -.75, .65, .20, -.60), (.95, .30, .85, .15, .30, .35, .85), (1.10, .10, .85, .45, .06, .10, 1), (DEATH, .10, .85, .45, .06, .10, 1)])
hang = curve([(0, .10, .35, -.9, .6, 0, -.8), (.25, -.05, .30, -1, .30, .05, -1), (.45, .10, .28, -1, .15, .05, -1), (.70, -.10, .40, -1, .10, .10, -1), (1.05, .04, .42, -1, .08, .10, -1), (DEATH, .04, .42, -1, .08, .10, -1)])
toe = curve([(0, .10, .025, 0, 1, 0), (.18, .07, .025, 38, 1, 0), (.38, -.02, .03, 105, 1, -.2), (.60, -.08, .03, 135, 1, -.4), (.80, -.14, .033, 146, 1, -.3), (1.02, -.23, .035, 154, .5, -1), (1.2, -.24, .035, 155, .3, -1), (DEATH, -.24, .035, 155, .3, -1)])

def deathfront(t):
    x, z, pitch = kneel(t)
    down = np.array([0, 0, sink(t)])
    flat = np.clip((t - .75)/.4, 0, 1)
    pose = Pose(euler(pitch, 0, 0), np.array([x, 0, z]) + down)
    spine, neck, head = slump(t)
    pose.turn('belly', pitch=.4*spine)
    pose.turn('chest', pitch=.6*spine, roll=4*(1 - flat))
    pose.turn('neck', pitch=neck, roll=4*(1 - flat), yaw=22*flat)
    pose.turn('head', pitch=head, roll=8*(1 - flat), yaw=44*flat)
    l, r = drop(t), hang(t)
    pose.arm('L', l[:3], l[3:], twist=-10, wrist=5, curl=25)
    pose.arm('R', r[:3], r[3:], twist=-70, wrist=10, curl=30)
    x, z, a, kx, kz = toe(t)
    pose.leg('L', (x, .13, z) + down, a, yaw=8, toes=.5*max(0, min(a, 60)*(1 - flat)), front=(kx, 0, kz))
    x, z, a, kx, kz = toe(max(0, t - .04))
    pose.leg('R', (x - .05, -.16, z) + down, a, yaw=16, toes=.5*max(0, min(a, 60)*(1 - flat)), front=(kx, 0, kz))
    return pose


def quaternion(m):
    """x y z of the quaternion with a negative w"""
    K = np.array([[m[0, 0]-m[1, 1]-m[2, 2], 0, 0, 0], [m[0, 1]+m[1, 0], m[1, 1]-m[0, 0]-m[2, 2], 0, 0],
                  [m[0, 2]+m[2, 0], m[1, 2]+m[2, 1], m[2, 2]-m[0, 0]-m[1, 1], 0], [m[2, 1]-m[1, 2], m[0, 2]-m[2, 0], m[1, 0]-m[0, 1], np.trace(m)]])
    q = np.linalg.eigh(K)[1][:, -1]
    return (-q if q[3] > 0 else q)[:3]

def write(name, clip, duration, fps, loop=True, speed=0):
    """speed: of the zombie in units/s, the engine adapts the animation to the real one"""
    n = round(duration*fps)
    poses = [clip(i/fps) for i in range(n)]
    poses.append(poses[0] if loop else clip(duration))
    rows = []
    for pose in poses:
        row = []
        for j, p in zip(NAMES, PARENT):
            R, P = (np.eye(3), np.zeros(3)) if p < 0 else (pose.R[NAMES[p]], pose.P[NAMES[p]])
            row.append(np.append(R.T @ (pose.P[j] - P)*SCALE, quaternion(R.T @ pose.R[j])))
        rows.append(row)
    rows = np.array(rows)
    assert np.isfinite(rows).all()
    moving = np.abs(rows - rows[0]).max(0) > 2e-4
    out = ['MD5Version 10', 'commandline "%s"' % ('speed %g' % speed if speed else ''), '', 'numFrames %i' % len(rows), 'numJoints %i' % len(NAMES), 'frameRate %i' % fps,
           'numAnimatedComponents %i' % moving.sum(), '', 'hierarchy {']
    start = 0
    for j, p, m in zip(NAMES, PARENT, moving):
        out.append('\t"%s"\t%i %i %i' % (j, p, sum(1 << k for k in range(6) if m[k]), start))
        start += m.sum()
    out += ['}', '', 'bounds {'] + ['\t( -30 -30 0 ) ( 40 30 80 )']*len(rows) + ['}', '', 'baseframe {']
    out += ['\t( %.5f %.5f %.5f ) ( %.6f %.6f %.6f )' % tuple(b) for b in rows[0]] + ['}', '']
    for f, row in enumerate(rows):
        out += ['frame %i {' % f] + ['\t' + ' '.join('%.5f' % x for x in r[m]) for r, m in zip(row, moving) if m.any()] + ['}', '']
    open('%s/%s.md5anim' % (OUT, name), 'w').write('\n'.join(out))
    step, joint = max((np.degrees(np.arccos(np.clip((np.trace(a.R[j].T @ b.R[j]) - 1)/2, -1, 1))), j) for a, b in zip(poses, poses[1:]) for j in NAMES)
    print('%s: %i frames, legs stretched to %.2f, fastest joint %s, %.0f degrees per frame' % (name, len(rows), max(p.stretch for p in poses), joint, step))

if __name__ == '__main__':
    write('idle', idle, 4.4, 15)
    write('run', run, RUN, 50, speed=10)
    write('attack', attack, ATTACK, 30)
    write('death', death, DEATH, 24, loop=False)
    write('deathfront', deathfront, DEATH, 24, loop=False)
