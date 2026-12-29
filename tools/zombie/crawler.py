#!/usr/bin/env python3
"""Movements of the crawling zombie on hands and feet, writes model/crawler/*.md5anim.

The skeleton is the one of model/zombie/zombie.md5mesh. usage: see rig.py
"""
import os
import numpy as np
import animate as a
from animate import X, Y, Z, BIND, rot, euler, unit, aim, curve, wave, Pose

a.OUT = os.environ.get('CRAWLER', 'game/baselynx/model/crawler')
SPEED = 11.5            # units/s, like in GameObjZombie.cpp


class Crawler(Pose):
    twist = 0

    def hand(self, s, wrist, pole, pitch=0, yaw=0, curl=8, free=0):
        """wrist: where it is, pole: where the elbow points to (y: away from the body),
        pitch: fingers down, yaw: fingers outwards,
        free: 1 = the hand just follows the forearm"""
        m = 1 if s == 'L' else -1
        self.add('shoulder' + s, self.R['chest'] @ rot(X, m*-4))
        p = np.asarray(wrist, float)
        self.add('arm' + s, np.eye(3))
        start = self.P['arm' + s]
        A, B = BIND['forearm' + s] - BIND['arm' + s], BIND['hand' + s] - BIND['forearm' + s]
        la, lb = np.linalg.norm(A), np.linalg.norm(B)
        d = p - start
        n = np.linalg.norm(d)
        self.stretch = max(self.stretch, n/(la + lb))
        d, n = d/n, min(n, .995*(la + lb))
        e = np.array(pole, float)*[1, m, 1]
        e = unit(e - d*(e @ d))
        c = (la*la + n*n - lb*lb)/(2*la*n)
        u = d*c + e*np.sqrt(1 - c*c)
        f = unit(d*n - u*la)
        h = np.cross(u, f)
        self.R['arm' + s] = aim(A, -m*Z, u, h)
        F = aim(B, -m*Z, f, h)
        H = rot(Z, m*yaw) @ rot(Y, pitch) @ rot(Z, -m*90)
        # The forearm turns half of the way to the hand
        D = H @ F.T
        if free > 0:
            angle = np.degrees(np.arccos(np.clip((np.trace(D) - 1)/2, -1, 1)))
            axis = np.array([D[2, 1] - D[1, 2], D[0, 2] - D[2, 0], D[1, 0] - D[0, 1]])
            D = rot(unit(axis + 1e-9), angle*(1 - free))
            H = D @ F
        t = np.degrees(2*np.arctan2(np.array([D[2, 1] - D[1, 2], D[0, 2] - D[2, 0], D[1, 0] - D[0, 1]]) @ f/2, 1 + np.trace(D)))
        self.twist = max(self.twist, abs(t))
        self.add('forearm' + s, rot(f, .5*t) @ F)
        self.add('hand' + s, H)
        self.add('fingers' + s, H @ rot(X, -m*curl))


def knee(m):
    return np.array(KNEE)*[1, m, 1]

def body(lift, pitch, roll=0, yaw=0, spine=(-4, -8), neck=-34, head=-38, turn=0, tilt=0, bend=0):
    """lift: pelvis. bend: the spine to the left"""
    p = Crawler(euler(pitch, 0, yaw) if not roll else rot(X, roll) @ euler(pitch, 0, yaw), np.asarray(lift, float) - BIND['pelvis'])
    # The trunk is horizontal: roll is the movement to the sides
    p.turn('belly', pitch=spine[0], roll=.5*bend)
    p.turn('chest', pitch=spine[1], roll=.5*bend)
    p.turn('neck', pitch=neck, roll=-.5*bend + .4*turn)
    p.turn('head', pitch=head, roll=.5*tilt, yaw=.6*turn)
    return p

HAND = .068     # height of the wrist
OUT = (-.25, 1, .55)  # elbows
KNEE = (.75, 1, .45)

def idle(t):
    p = t/3.2
    breath = wave(p, 1, 0, 2)
    jerk = np.exp(-((p - .35)/.02)**2) - np.exp(-((p - .41)/.02)**2) + .8*np.exp(-((p - .8)/.025)**2)
    pose = body((-.30, .015*wave(p, 1), .39 + .006*breath), 92, spine=(-6 + breath, -8 + 1.5*breath), turn=wave(p, 14, .1) + 16*jerk, tilt=wave(p, 10, .3) + 14*jerk, bend=wave(p, 4, .2))
    pose.hand('L', (.34, .32, HAND), OUT, yaw=15)
    pose.hand('R', (.22, -.35, HAND), OUT, yaw=25)
    pose.leg('L', (-.34, .36, .03), 38, yaw=28, front=knee(1))
    pose.leg('R', (-.14, -.38, .03), 30, yaw=32, front=knee(-1))
    return pose

# --- Run: diagonal, left hand and right foot at the same time ------------------

RUN, STANCE = .34, .30
STEP = SPEED/(4.1/1.80)*RUN*STANCE
def cycle(p, center, height, ground, power):
    """x and z of a hand or a foot, and how far it is off the ground (0..1)"""
    p %= 1
    front, back = center + .5*STEP, center - .5*STEP
    if p < STANCE:
        return front + (back - front)*p/STANCE, ground, 0
    s = (p - STANCE)/(1 - STANCE)
    v = -power*STEP/STANCE*(1 - STANCE)
    x = (2*s**3 - 3*s**2 + 1)*back + (s**3 - 2*s**2 + s)*v + (3*s**2 - 2*s**3)*front + (s**3 - s**2)*v
    up = np.sin(np.pi*s)**2
    return x, ground + height*up, up

def run(t):
    p = t/RUN
    s, c = np.sin(2*np.pi*p), np.cos(2*np.pi*p)
    hop = -np.cos(4*np.pi*(p - STANCE/2))
    pose = body((-.27, .025*s, .375 + .02*hop), 91 + 4*np.sin(4*np.pi*p), yaw=5*c, spine=(-6 + 3*hop, -6 - 3*hop), neck=-33 - 3*hop, head=-38, turn=-6*c, tilt=8*c, bend=-13*c)
    for side, m, phase in (('L', 1, 0), ('R', -1, .5)):
        x, z, up = cycle(p + phase, .22, .12, HAND, .35)
        pose.hand(side, (x, m*(.30 + .05*up), z + .16*np.sin(np.radians(55*up))), OUT, pitch=55*up, yaw=12, curl=8 + 30*up)
        x, z, up = cycle(p + phase + .5, -.20, .14, .03, .35)
        q = (p + phase + .5) % 1
        pose.leg(side, (x, m*(.33 + .06*up), z), 26 + 40*min(q/STANCE, 1)*(1 if q < STANCE else np.cos(.5*np.pi*(q - STANCE)/(1 - STANCE))), yaw=24, front=knee(m))
    return pose

# --- Attack: rears up and strikes, the hit is after 0.5 s ---------------------

trunk = curve([(0, -.28, .39, 91, -36, -42), (.26, -.30, .50, 40, -14, -26), (.38, -.24, .52, 40, -12, -34), (.50, -.06, .46, 66, -30, -40), (.62, -.05, .41, 82, -36, -40), (.85, -.22, .39, 91, -36, -42)], 1)
claw = curve([(0, .28, .30, HAND, 0), (.14, .32, .33, .30, 40), (.30, .26, .36, .98, -60), (.40, .42, .34, 1.02, -50), (.50, .72, .12, .62, 40), (.58, .66, .02, .30, 60), (.72, .42, .24, HAND + .02, 5), (.90, .28, .30, HAND, 0)], 1)

def attack(t):
    x, z, pitch, neck, head = trunk(t)
    pose = body((x, 0, z), pitch, neck=neck, head=head, tilt=wave(t, 10, .1), bend=wave(t, 8, .55))
    for side, m, late in (('R', -1, 0), ('L', 1, .05)):
        x, y, z, a_ = claw(t - late)
        up = np.clip((z - HAND)/.5, 0, 1)
        pose.hand(side, (x, m*y, z), np.array(OUT)*(1 - up) + np.array([-.1, 1, -.5])*up, pitch=a_, yaw=12*(1 - up), curl=8 + 30*up)
    pose.leg('L', (-.30, .34, .03), 36, yaw=26, front=knee(1))
    pose.leg('R', (-.24, -.36, .03), 34, yaw=30, front=knee(-1))
    return pose

# --- Death ------------------------------------------------------------------

roll = curve([(0, 0, .39, 0), (.12, -14, .41, .02), (.30, 60, .46, -.10), (.50, 150, .30, -.36), (.62, 186, .15, -.45), (.74, 176, .15, -.45), (.86, 180, .135, -.45), (a.DEATH, 180, .135, -.45)])
air = curve([(0, 0, 0), (.15, .1, 0), (.55, 1, 0), (.8, 1, 0), (1.35, 1, 1), (a.DEATH, 1, 1)])

def death(t):
    """Turns over to the back, the arms and legs in the air first"""
    r, z, y = roll(t)
    up, down = air(t)
    shake = (1 - down)*up*np.sin(2*np.pi*t*5.5)
    sink = np.array([0, 0, a.sink(t)])
    flat = np.clip((t - .3)/.4, 0, 1)
    pose = body(np.array([-.28, y, z]) + sink, 91 - 2*flat, roll=r, spine=(-6*(1 - flat), -8*(1 - flat)), neck=-34 + 30*flat, head=-38 + 36*flat, turn=22*down, bend=6*shake)
    V = rot(X, r)
    mid = np.array([0, y, 0])
    for side, m, k in (('L', 1, 1), ('R', -1, -1)):
        ground = np.array([.32 if m > 0 else .24, m*.32, HAND])
        air_ = mid + [.36 + .04*k*shake, -m*(.20 + .03*shake), .50 + .05*k*shake]
        rest = mid + [.10 if m > 0 else .42, -m*(.52 if m > 0 else .46), .06]
        w = ground + (air_ - ground)*up + (rest - air_)*down*up
        pole = V @ (np.array(OUT)*[1, m, 1])
        pole = pole*(1 - down) + np.array([-.3, -m, .25])*down
        # The palm is up at the end, like the rest of the body
        pose.hand(side, w + sink, pole*[1, m, 1], pitch=-70*up*(1 - down) + 0*down, yaw=12 - (60 if m > 0 else 100)*down, curl=10 + 35*up, free=np.clip((t - .10)/.15, 0, 1))
        ground = np.array([-.30 if m > 0 else -.18, m*.36, .03])
        air_ = mid + [-.72 + .04*k*shake, -m*(.26 - .03*shake), .58 - .06*k*shake]
        rest = mid + [-.98 if m > 0 else -.82, -m*(.20 if m > 0 else .34), .16]
        w = ground + (air_ - ground)*up + (rest - air_)*down*up
        w = w + np.array([-.42, 0, 0])*np.sin(np.pi*up)*(1 - down) # not through the hips
        pole = V @ knee(m)
        pole = pole*(1 - down) + np.array([.1, -m*.7, 1])*down
        pose.leg(side, w + sink, 36 + (150 - 36)*up + 55*down, yaw=0, front=pole, toes=0)
    return pose

flop = curve([(0, .39, 91, -36, -42), (.10, .41, 85, -20, -20), (.32, .16, 88, -36, -34), (.42, .175, 88, -12, -14), (.55, .135, 90, -6, -8), (a.DEATH, .135, 90, -6, -8)])
spread = curve([(0, 0), (.10, .1), (.42, 1), (a.DEATH, 1)])

def deathfront(t):
    """The arms and legs give way, it falls on the belly"""
    z, pitch, neck, head = flop(t)
    k = spread(t)[0]
    sink = np.array([0, 0, a.sink(t)])
    pose = body(np.array([-.28 + .10*k, 0, z]) + sink, pitch, spine=(-6*(1 - k), -8*(1 - k)), neck=neck, head=head, turn=34*k)
    for side, m in (('L', 1), ('R', -1)):
        g, e = np.array([.32 if m > 0 else .24, m*.32, HAND]), np.array([.66 if m > 0 else .16, m*(.34 if m > 0 else .62), .05])
        pose.hand(side, g + (e - g)*k + sink, np.array(OUT)*(1 - k) + np.array([-.6, 1, .12])*k, yaw=12 + (0 if m > 0 else 50)*k, curl=14)
        g, e = np.array([-.30 if m > 0 else -.18, m*.36, .03]), np.array([-1.0 if m > 0 else -.62, m*(.20 if m > 0 else .52), .035])
        pose.leg(side, g + (e - g)*k + sink, 36 + 112*k, yaw=26, front=knee(m)*(1 - k) + np.array([.3, m, .1])*k, toes=0)
    return pose


if __name__ == '__main__':
    os.makedirs(a.OUT, exist_ok=True)
    a.write('idle', idle, 3.2, 15)
    a.write('run', run, RUN, 60, speed=SPEED)
    a.write('attack', attack, 1.0, 30)
    a.write('death', death, a.DEATH, 24, loop=False)
    a.write('deathfront', deathfront, a.DEATH, 24, loop=False)
