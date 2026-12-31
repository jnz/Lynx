#!/usr/bin/env python3
"""Movements of the players: model/player/{idle,run,idlepistol,runpistol,death}.md5anim

The weapon does not turn with the body: the renderer draws it at the joint handR,
straight forward. So both hands are placed first, where they are on the weapons of
the first person view, and the arms follow. usage: see figure.py. Needs numpy.
"""
import os, sys
import numpy as np
OUT = os.environ.setdefault('OUT', 'game/baselynx/model/player')
os.environ['MESH'] = OUT + '/player.md5mesh'
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '../zombie'))
import animate as z
from animate import BIND, X, Y, Z, Pose, curve, euler, frame, rot, unit, wave, write

SPEED = 20/(4.1/1.80)   # m/s, PLAYER_SPEED in GameLogic.h
# Turn of the hands and way from the right to the left wrist, from the idle animations of the weapons
RIFLE = dict(L=[[.99, -.13, -.02], [.01, -.07, 1], [-.13, -.99, -.07]], R=[[.87, -.03, -.48], [-.22, .87, -.44], [.43, .49, .76]], way=(.330, .112, .040))
PISTOL = dict(L=[[.97, .25, -.06], [-.11, .61, .78], [.23, -.75, .62]], R=[[.84, -.01, -.55], [-.29, .83, -.47], [.46, .55, .69]], way=(.052, .092, .003))
def ortho(m):
    u, _, v = np.linalg.svd(np.array(m, float)); return u @ v

class Soldier(Pose):
    def hand(self, s, wrist, R, pole, lift=0):
        """Places a hand, the elbow points to pole"""
        m = 1 if s == 'L' else -1
        self.add('shoulder' + s, self.R['chest'] @ rot(X, m*lift) @ rot(Z, -m*10))
        self.add('arm' + s, np.eye(3))
        a, b, c = BIND['arm' + s], BIND['forearm' + s], BIND['hand' + s]
        A, B, start = b - a, c - b, self.P['arm' + s]
        la, lb = np.linalg.norm(A), np.linalg.norm(B)
        way = np.asarray(wrist, float) - start; n = np.linalg.norm(way); d = way/n
        self.reach = max(getattr(self, 'reach', 0), n/(la + lb))
        n = min(n, .995*(la + lb))
        side = unit(np.asarray(pole) - d*(d @ np.asarray(pole)))
        k = (la*la + n*n - lb*lb)/(2*la*n)
        u = d*k + side*np.sqrt(1 - k*k); f = d*n - u*la
        h, h0 = np.cross(u, f), np.cross(A, B)
        self.R['arm' + s] = frame(u, h) @ frame(A, h0).T
        F = frame(f, h) @ frame(B, h0).T
        # the forearm takes a part of the turn of the hand
        q = z.quaternion(R @ F.T); w = -np.sqrt(max(0, 1 - q @ q)) # w is negative there
        tw = np.degrees(2*np.arctan2(-q @ unit(f), -w)); f = unit(f)
        self.twist = max(getattr(self, 'twist', 0), abs(tw))
        self.add('forearm' + s, rot(f, .5*tw) @ F)
        self.add('hand' + s, R); self.add('fingers' + s, R)

    def weapon(self, w, wrist, pistol):
        self.hand('R', wrist, ortho(w['R']), (-.25, -.75, -1) if not pistol else (-.1, -.7, -1), 6)
        self.hand('L', np.asarray(wrist) + w['way'], ortho(w['L']), (.0, .55, -1), 8)

def ready(t, pistol):
    """Both feet on the ground, the left one in front, the weapon at the shoulder"""
    p = t/4.0
    sway, breath = wave(p, 1), wave(p, 1, .1)
    pose = Soldier(euler(4, -.6*sway, -20 if not pistol else -8), np.array([.01, .010*sway, -.060 + .003*breath]))
    pose.turn('belly', pitch=5 + .6*breath, yaw=-6 if not pistol else 0)
    pose.turn('chest', pitch=6 + .8*breath, yaw=-8 if not pistol else 0, roll=1)
    back = 34 if not pistol else 8
    look = wave(p, 5, .3)
    pose.turn('neck', pitch=-2, yaw=.5*back + .4*look, roll=3 if not pistol else 0)
    pose.turn('head', pitch=-9, yaw=.5*back + .6*look, roll=5 if not pistol else 0)
    if pistol: pose.weapon(PISTOL, (.375 + .002*breath, -.050 + .003*sway, 1.375 + .005*breath), True)
    else: pose.weapon(RIFLE, (.195 + .002*breath, -.145 + .003*sway, 1.350 + .005*breath), False)
    foot = BIND['toesL'][2]
    pose.leg('L', (.27, .135, foot), 0, yaw=-6)
    pose.leg('R', (-.10, -.165, foot), 0, yaw=26)
    return pose

RUN = .50
STANCE = .21        # part of the time a foot is on the ground
STEP = SPEED*RUN*STANCE
BALL = BIND['toesL'][2]
def foot(p):
    """Way of the ball of the foot over the phase: x, z, pitch"""
    p %= 1
    front, back = .46*STEP + .03, -.54*STEP + .03
    v = -.55*STEP/STANCE*(1 - STANCE)
    if p < STANCE: x = front + (back - front)*p/STANCE
    else:
        s = (p - STANCE)/(1 - STANCE)
        x = (2*s**3 - 3*s**2 + 1)*back + (s**3 - 2*s**2 + s)*v + (3*s**2 - 2*s**3)*front + (s**3 - s**2)*v
    up = curve([(0, 0), (STANCE*.5, 0), (STANCE, .005), (.36, .24), (.55, .37), (.75, .24), (.92, .06)], 1)(p)[0]
    a = curve([(0, -3), (.04, 0), (STANCE*.45, 5), (STANCE, 50), (.36, 84), (.58, 52), (.80, -2), (.94, -8)], 1)(p)[0]
    return x, BALL + up, a

def running(t, pistol):
    p = t/RUN
    s = np.cos(2*np.pi*(p - .03))       # 1: the left foot is in front
    bob = -np.cos(4*np.pi*(p - .10))    # lowest in the middle of the stance
    pose = Soldier(euler(12 + 1.5*bob, 3*np.sin(2*np.pi*p), -10*s - 6), np.array([0, .012*np.sin(2*np.pi*(p + .02)), -.085 + .028*bob]))
    pose.turn('belly', pitch=6, roll=-2*np.sin(2*np.pi*p), yaw=6*s - (6 if not pistol else 0))
    pose.turn('chest', pitch=5 + wave(p, 1.5, 0, 2), yaw=5*s - (14 if not pistol else 0))
    pose.turn('neck', pitch=-7, yaw=-.5*s + (12 if not pistol else 3))
    pose.turn('head', pitch=-14 + wave(p, 1.5, -.1, 2), yaw=-.5*s + (13 if not pistol else 3), roll=3 if not pistol else 0)
    late = -np.cos(4*np.pi*(p - .16)); side = np.sin(2*np.pi*(p - .05))
    if pistol: pose.weapon(PISTOL, (.420 + .008*late, -.045 + .014*side, 1.270 + .022*late), True)
    else: pose.weapon(RIFLE, (.235 + .008*late, -.140 + .014*side, 1.245 + .022*late), False)
    x, h, a = foot(p); pose.leg('L', (x, .085, h), a, yaw=2)
    x, h, a = foot(p + .5); pose.leg('R', (x, -.085, h), a, yaw=4)
    return pose

for name, clip, time, fps, speed in (('idle', ready, 4.0, 12, 0), ('run', running, RUN, 48, 20)):
    for pistol in (False, True):
        f = lambda t: clip(t, pistol)
        write(name + ('pistol' if pistol else ''), f, time, fps, speed=speed)
        poses = [f(time*i/20) for i in range(20)]
        print('   arms stretched to %.2f, forearms twisted up to %.0f degrees' % (max(p.reach for p in poses), max(p.twist for p in poses)))
write('death', z.death, z.DEATH, 24, loop=False) # the same fall as the zombies, without a weapon
