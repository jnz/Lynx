#!/usr/bin/env python3
"""Paints the skin and the clothes of the zombies. Everything is a function of
the place on the body, so no border of the texture is visible.

usage (in the main folder): python3 tools/zombie/textures.py <folder of unwrap.py> [<set> ...]
Needs numpy and Pillow. sets: see SETS

<name>.jpg       color. A clean surface has the color SKIN or CLOTH, the shader dyes it
<name>_orm.jpg   ambient occlusion, roughness, and what keeps its color: blood, hair, eyes
<name>_bump.jpg  normal map
Units: x forward, y left, z up, 1 = 2.4 cm
"""
import os
import sys
import numpy as np
from PIL import Image

SIZE = int(os.environ.get('SIZE', 2048))
MODEL = 'game/baselynx/model/'
SKIN, CLOTH = (.42, .37, .32), (.32, .32, .32) # the same as in closeup.txt

# seed, gore: how much, style. The wounds are in WOUNDS
SETS = {'zombie/': dict(seed=1, gore=1.0, wounds='A'),
        'zombie/pale_': dict(seed=2, gore=.8, wounds='B'),
        'zombie/burnt_': dict(seed=3, gore=1.0, wounds='A', burnt=True),
        'crawler/crawler_': dict(seed=4, gore=1.6, wounds='C')}
# place, size, how far the blood runs
WOUNDS = {'A': [((1.6, 2.6, 63.4), 1.5, 5), ((-1.5, -23.5, 59.5), 2.0, 5), ((.6, 4.5, 11.5), 1.7, 5), ((3.4, -2.3, 67.3), .8, 2), ((4.2, 1.2, 72.0), .7, 3)],
          'B': [((3.9, -2.0, 71.6), 1.0, 4), ((-1.0, 25.5, 59.2), 2.3, 5), ((-2.4, -4.0, 9.0), 1.6, 4), ((1.2, -2.6, 63.0), 1.2, 4)],
          'C': [((3.2, 2.3, 67.4), 1.5, 5), ((-1.4, -22, 59.6), 3.2, 6), ((-1.4, 25, 59.4), 2.6, 5), ((.8, -4.3, 10.5), 2.6, 5), ((-2.4, 4.2, 14), 2.0, 4), ((-1.5, -1.0, 73.6), 1.7, 4), ((4.6, 0, 43.0), 2.0, 3)]}


def smooth(a, b, x):
    t = np.clip((x - a)/(b - a), 0, 1)
    return t*t*(3 - 2*t)
def mix(a, b, t):
    if np.ndim(a) == 2 or np.ndim(b) == 2 or np.ndim(b) == 1 and len(b) == 3:
        t = np.asarray(t)[:, None] if np.ndim(t) else t
    return a + (np.asarray(b, 'f4') - a)*t
def bump(x, center, width): return np.exp(-((x - center)/width)**2)


class Noise:
    """Smooth random numbers in space, -1..1"""
    def __init__(self, seed):
        self.table = np.random.default_rng(seed).uniform(-1, 1, 1 << 18).astype('f4')
    def __call__(self, p, freq=1., octaves=1, gain=.5):
        total, size, weight = 0, 1., 0
        p = np.asarray(p, 'f4')*np.asarray(freq, 'f4') + 300.37
        for o in range(octaves):
            i = np.floor(p).astype('i4')
            f = p - i
            f = f*f*f*(f*(f*6 - 15) + 10)
            def corner(x, y, z):
                h = (i[:, 0] + x)*73856093 ^ (i[:, 1] + y)*19349663 ^ (i[:, 2] + z)*83492791
                return self.table[(h ^ (h >> 13)) & 0x3ffff]
            with np.errstate(over='ignore'):
                a = [[corner(x, y, 0)*(1 - f[:, 2]) + corner(x, y, 1)*f[:, 2] for y in (0, 1)] for x in (0, 1)]
            b = [a[x][0]*(1 - f[:, 1]) + a[x][1]*f[:, 1] for x in (0, 1)]
            total = total + size*(b[0]*(1 - f[:, 0]) + b[1]*f[:, 0])
            weight += size*size
            size *= gain
            p = p*2.03 + 17.1
        return 1.5*total/np.sqrt(weight)
    def ridge(self, p, freq, width, octaves=1):
        """1 on thin lines, 0 elsewhere"""
        return np.exp(-(self(p, freq, octaves)/width)**2)
    def cells(self, p, freq, keep=1.):
        """Distance to the next random point, only some of them count. And a random number of it"""
        p = np.asarray(p, 'f4')*freq + 300.37
        i = np.floor(p).astype('i4')
        best, which = np.full(len(p), 9, 'f4'), np.zeros(len(p), 'f4')
        for x in (-1, 0, 1):
            for y in (-1, 0, 1):
                for z in (-1, 0, 1):
                    with np.errstate(over='ignore'):
                        h = (i[:, 0] + x)*73856093 ^ (i[:, 1] + y)*19349663 ^ (i[:, 2] + z)*83492791
                    r = [self.table[(h*k ^ (h >> 11)) & 0x3ffff]*.5 + .5 for k in (1, 3, 7, 13)]
                    d = np.sqrt(sum((i[:, a] + (x, y, z)[a] + r[a] - p[:, a])**2 for a in range(3)))
                    d = np.where(r[3] < keep, d, 9)
                    near = d < best
                    best[near], which[near] = d[near], r[2][near]
        return best, which


class Surface:
    """The place on the body for every pixel"""
    def __init__(self, path):
        d = np.load(path)
        self.index = -np.ones((SIZE, SIZE), 'i4') # of the triangle
        bary = np.zeros((SIZE, SIZE, 2), 'f4')
        away = np.full((SIZE, SIZE), 9., 'f4')
        uv = d['uv']*SIZE - .5
        pad = 5.
        for t, (a, b, c) in enumerate(uv):
            x0, y0 = np.maximum(np.floor(np.minimum(np.minimum(a, b), c) - pad), 0).astype(int)
            x1, y1 = np.minimum(np.ceil(np.maximum(np.maximum(a, b), c) + pad), SIZE - 1).astype(int)
            det = (b[0] - a[0])*(c[1] - a[1]) - (b[1] - a[1])*(c[0] - a[0])
            if abs(det) < 1e-6:
                continue
            y, x = np.mgrid[y0:y1+1, x0:x1+1]
            v = ((x - a[0])*(c[1] - a[1]) - (y - a[1])*(c[0] - a[0]))/det
            w = ((b[0] - a[0])*(y - a[1]) - (b[1] - a[1])*(x - a[0]))/det
            # Pixels outside of the triangle: the nearest place on its border
            u = 1 - v - w
            out = np.maximum(0, np.maximum(-u*abs(det)/np.linalg.norm(c - b), np.maximum(-v*abs(det)/np.linalg.norm(c - a), -w*abs(det)/np.linalg.norm(b - a))))
            box = np.s_[y0:y1+1, x0:x1+1]
            m = (out < away[box]) & (out <= pad)
            self.index[box][m] = t
            away[box][m] = out[m]
            bary[box][m] = np.stack([v, w], 2)[m]
        self.mask = self.index >= 0
        t = self.index[self.mask]
        v, w = bary[self.mask].T
        u = 1 - v - w
        P = d['P'].astype('f4')
        self.p = (P[t, 0]*u[:, None] + P[t, 1]*v[:, None] + P[t, 2]*w[:, None]).astype('f4')
        self.n = sum(d['N'][t, k]*np.clip(q, 0, 1)[:, None] for k, q in enumerate((u, v, w))).astype('f4')
        self.n /= np.linalg.norm(self.n, axis=1)[:, None] + 1e-9
        self.part, self.comp = d['part'][t], d['comp'][t]
        self.rim = d['rim']
        self.compsize = {c: (d['comp'] == c).sum() for c in np.unique(d['comp'])}
        self.center = {c: P[d['comp'] == c].reshape(-1, 3) for c in np.unique(d['comp'])}
        ao = np.asarray(Image.fromarray(d['ao'].astype('f4')).resize((SIZE, SIZE), Image.BILINEAR))
        self.ao = np.clip(ao[self.mask], 0, 1)
        # Size of a pixel along the tangent and the bitangent
        a, b = uv[:, 1] - uv[:, 0], uv[:, 2] - uv[:, 0]
        det = a[:, 0]*b[:, 1] - a[:, 1]*b[:, 0]
        det = np.where(np.abs(det) < 1e-6, 1e-6, det)[:, None]
        e, f = P[:, 1] - P[:, 0], P[:, 2] - P[:, 0]
        self.du = np.linalg.norm((e*b[:, 1:2] - f*a[:, 1:2])/det, axis=1)[t]
        self.dv = np.linalg.norm((f*a[:, 0:1] - e*b[:, 0:1])/det, axis=1)[t]

    def image(self, values):
        """The empty space gets the color of its surroundings"""
        values = np.asarray(values, 'f4')
        c = values.shape[1] if values.ndim > 1 else 1
        full = np.zeros((SIZE, SIZE, c), 'f4')
        full[self.mask] = values.reshape(-1, c)
        levels, weight = [full], [self.mask[:, :, None].astype('f4')]
        while levels[-1].shape[0] > 1:
            half = [x.reshape(x.shape[0]//2, 2, x.shape[1]//2, 2, -1).sum((1, 3)) for x in (levels[-1], weight[-1])]
            k = np.maximum(half[1], 1e-9)
            levels.append(half[0]/k)
            weight.append((half[1] > 0).astype('f4'))
        out = levels[-1]
        for l, w in zip(levels[-2::-1], weight[-2::-1]):
            out = np.where(w > 0, l, out.repeat(2, 0).repeat(2, 1))
        return out

    def blur(self, values, radius):
        """Average of the surroundings in the texture"""
        x = np.zeros((SIZE, SIZE), 'f4')
        x[self.mask] = values
        w = self.mask.astype('f4')
        for _ in range(2):
            for axis in (0, 1):
                for a in (x, w):
                    c = np.cumsum(np.pad(a, [(radius + 1, radius) if k == axis else (0, 0) for k in (0, 1)]), axis, dtype='f8')
                    n = SIZE
                    a[:] = (np.take(c, range(2*radius + 1, n + 2*radius + 1), axis) - np.take(c, range(0, n), axis))/(2*radius + 1)
        return (x/np.maximum(w, 1e-6))[self.mask]

    def normals(self, height):
        """height: in units. The image has the first row at the top, y of the normal is up"""
        h = np.zeros((SIZE, SIZE), 'f4')
        h[self.mask] = height
        def slope(axis):
            a, b = np.roll(h, -1, axis), np.roll(h, 1, axis)
            ma, mb = np.roll(self.mask, -1, axis), np.roll(self.mask, 1, axis)
            a, b = np.where(ma, a, h), np.where(mb, b, h)
            return ((a - b)/np.maximum(ma.astype(int) + mb, 1))[self.mask]
        n = np.stack([-slope(1)/self.du, slope(0)/self.dv, np.ones(len(height), 'f4')], 1)
        n[:, :2] *= np.minimum(1, 1.6/np.maximum(np.linalg.norm(n[:, :2], axis=1), 1e-6))[:, None]
        return n/np.linalg.norm(n, axis=1)[:, None]


def wounds(s, noise, places, gore):
    """0..1: hole in the skin, torn rim, blood around it"""
    p = s.p
    hole, rim, blood = (np.zeros(len(p), 'f4') for _ in range(3))
    rough = .45*noise(p, .9, 4, .6)
    for c, size, run in places:
        d = p - np.array(c, 'f4')
        near = np.linalg.norm(d, axis=1) < 3*size + 3*run
        d, e = d[near], rough[near]
        arm = abs(c[1]) > 12
        r = np.linalg.norm(d, axis=1)/(size*min(1.3, gore**.4)) + e
        hole[near] = np.maximum(hole[near], 1 - smooth(.80, .95, r))
        rim[near] = np.maximum(rim[near], bump(r, 1.02, .16))
        # It runs down, in the arms to the hand
        down = np.sign(c[1])*d[:, 1] if arm else -d[:, 2]
        side = np.linalg.norm(d[:, [0, 2] if arm else [0, 1]], axis=1)/size
        lane = noise(p[near]*([1, .10, 1] if arm else [1, 1, .10]), 2.6, 2)
        length = run*(1 + 1.2*lane)
        drip = smooth(1.5, .5, side + .3*np.abs(lane))*smooth(-.5*size, .5*size, down)*smooth(length*1.15, length*.8, down)
        blood[near] = np.maximum(blood[near], np.maximum(1 - smooth(1.1, 1.9, r + .5*e), drip*smooth(-.35, .1, lane)))
    return hole, rim, blood


def paintbody(s, seed, gore, wounds_, burnt=False):
    noise = Noise(seed)
    p, n = s.p, s.n
    x, y, z = p.T
    side = np.abs(y)
    N = len(p)
    warp = np.stack([noise(p + k*31.7, .8, 2) for k in range(3)], 1)
    fine, mid, large = noise(p, 9., 3), noise(p, 2.2, 3), noise(p + warp*.6, .33, 3)
    color = np.tile(np.array(SKIN, 'f4'), (N, 1))
    rough, keep, h = np.full(N, .62, 'f4') + .06*mid, np.zeros(N, 'f4'), np.zeros(N, 'f4')
    head = smooth(63.2, 64.4, z)*(side < 5)
    arm = smooth(12, 15, side)

    # Rotten skin: green and grey areas, purple where the blood has settled
    color = mix(color, (.385, .38, .305), .55*smooth(-.1, .9, large))
    color = mix(color, (.47, .41, .37), .6*smooth(.0, 1., noise(p + 50, .5, 3)))
    livor = np.clip(smooth(16, 3, z) + smooth(29, 37, side), 0, 1)
    color = mix(color, (.27, .22, .26), smooth(.25, .95, .7*livor + .35*noise(p + 90, .7, 4)))
    bruise = smooth(.55, 1.1, noise(p + warp + 130, .42, 3))
    color = mix(color, (.30, .20, .25), .65*bruise)
    color *= (1 + .07*mid + .05*fine)[:, None]
    # Elbows, knees and knuckles are red
    red = np.maximum.reduce([bump(side, 19.5, 1.5)*smooth(.2, .8, -n[:, 0]), bump(z, 20.8, 1.7)*smooth(.2, .8, n[:, 0]), .8*bump(side, 34.2, .8)*smooth(.2, .8, n[:, 2])])
    color = mix(color, (.44, .25, .21), .55*red*smooth(-.6, .5, mid))

    # Veins below the skin
    q = p + .55*warp
    where = np.clip(.35 + .6*noise(p + 70, .45, 2) + .5*bump(z, 64.5, 2.2)*(side < 4) + .35*arm, 0, 1)
    veins = np.maximum(noise.ridge(q, .55, .035), .7*noise.ridge(q + 40, 1.15, .045))*where
    color = mix(color, (.20, .23, .25), .55*veins)
    h += .012*veins

    # Wrinkles and pores
    h += .010*fine + .010*mid
    creases = noise.ridge(p*[1, .35, 1] + .25*warp, 3.2, .10)
    joints = np.maximum.reduce([bump(side, 19.5, 1.6), bump(side, 30.0, 1.0), bump(z, 20.8, 2.2), bump(z, 3.8, 1.), smooth(33.5, 34.5, side)])
    h -= .022*creases*joints
    color *= (1 - .22*creases*joints)[:, None]
    neckline = noise.ridge(p*[.35, .35, 1] + .2*warp, 1.7, .09)*bump(z, 63.2, 1.4)
    h -= .02*neckline

    # Sores: a dark crust with a red border
    d, r = noise.cells(p + .12*warp, .62, .33)
    size = .10 + .20*r
    sore = 1 - smooth(size*.75, size, d + .05*mid)
    color = mix(color, (.45, .20, .17), .65*smooth(size*2.2, size, d))
    color = mix(color, (.13, .055, .045), .9*sore)
    h += .035*bump(d, size, .05) - .03*sore*(1 + mid)
    keep = np.maximum(keep, .8*sore)
    rough = mix(rough, .45, sore)
    # Small spots
    d, r = noise.cells(p, 2.4, .35)
    color = mix(color, (.24, .16, .13), .5*smooth(.05 + .10*r, .02, d))

    # Fingers and toes: black tips, dark nails
    tips = np.maximum(smooth(35.8, 38.4, side), smooth(4.8, 6.4, x)*smooth(2.2, 1.2, z))
    color = mix(color, (.095, .08, .075), .85*tips*smooth(-.9, .3, mid + .6*tips))
    under = smooth(.9, .2, z)
    color = mix(color, (.12, .095, .075), .75*under)

    # Face
    eye = np.stack([x - 4.0, side - 1.27, z - 69.42], 1)
    ed = np.linalg.norm(eye/[1.6, 1.15, .85], axis=1)
    socket = head*smooth(1.7, .45, ed + .12*mid)*(x > 1.5)
    color = mix(color, (.15, .085, .095), .82*socket)
    lids = head*smooth(.92, .55, np.linalg.norm(eye/[1.5, 1.0, .42], axis=1))
    color = mix(color, (.30, .085, .07), .7*lids)
    h -= .03*noise.ridge(np.stack([ed*2.2, y*.2, z*.2], 1) + .1*warp, 2.2, .12)*socket # bags below the eyes
    front = head*smooth(1.8, 3.2, x)
    cheek = front*np.exp(-((side - 2.05)/.75)**2 - ((z - 67.3)/1.15)**2)
    color = mix(color, (.21, .16, .155), .6*cheek)
    fold = front*bump(side - (1.05 + .32*(67.6 - z)), 0, .10)*smooth(65.9, 66.4, z)*smooth(68, 67.4, z)
    brow = front*smooth(70.5, 71.1, z)*smooth(73.0, 72.2, z)*noise.ridge(np.stack([z*1.0 + .10*warp[:, 2] + .06*side, y*.12, x*0], 1), 1.45, .13)
    frown = front*bump(side, .33, .09)*smooth(69.6, 70., z)*smooth(71.2, 70.5, z)
    crow = head*smooth(2.1, 2.5, side)*(x > 1.8)*bump(z, 69.3, .7)*noise.ridge(np.stack([(z - 69.3)/(side - 1.2).clip(.5), x*0, x*0], 1), 5., .15)
    lines = np.clip(fold + .8*brow + frown + .7*crow, 0, 1)
    h -= .055*lines
    color *= (1 - .45*lines)[:, None]
    lip = front*smooth(1.45, 1.05, side)*smooth(.62, .34, np.abs(z - 66.22) + .22*side)*(x > 3.4)
    crack = noise.ridge(p*[1, 1, .12], 5.5, .16)
    color = mix(color, mix(np.tile(np.array((.21, .085, .085), 'f4'), (N, 1)), (.07, .02, .02), .8*crack), .9*lip)
    h -= .03*lip*crack
    keep = np.maximum(keep, .75*lip)
    nostril = front*(x > 4.4)*(n[:, 2] < -.45)*bump(side, .42, .3)*bump(z, 67.2, .4)
    color = mix(color, (.035, .015, .015), .9*nostril)
    ear = head*smooth(2.95, 3.2, side)*bump(x, -.1, 1.5)*bump(z, 68.7, 1.6)
    color = mix(color, (.30, .19, .18), .45*ear)
    stubble = front*smooth(67.0, 66.4, z + .4*bump(side, .0, .8)*0)*smooth(.3, .6, side + 66.9 - z)
    d, _ = noise.cells(p, 7.5)
    beard = stubble*smooth(.38, .15, d)
    color = mix(color, (.10, .085, .08), .65*beard + .15*stubble)

    # Hair: thin, some of it has fallen out
    line = np.interp(x, [-4, -2, -1.2, -.9, .8, 1.6, 2.2, 3, 4, 5], [65.6, 66.2, 67.6, 70.1, 70.1, 69.7, 71.3, 72.5, 72.75, 72.8])
    bald = noise(p + 200, .75, 3)
    scalp = smooth(-.25, .35, z - line + .35*noise(p, 2.5, 2))*(z > 65.3)*(side < 5)*(1 - ear*(z < 70))
    thick = scalp*smooth(-.55, .05, bald + .35)
    out = np.stack([x + .6, y, (z - 72.4)*.8], 1) # the strands point away from the crown
    strands = noise(np.stack([np.arctan2(out[:, 1], -out[:, 0])*7.5, z*.22, x*.22], 1) + .16*warp, 6.5, 3, .8)
    strands2 = noise(np.stack([np.arctan2(out[:, 1], out[:, 0] + 8)*22, z*.20, x*.20], 1) + .20*warp, 5., 3, .8)
    strand = np.where(z > 72.3, strands2, strands)
    cover = smooth(.25, .75, thick + .45*strand*(thick > .02) + .05)*smooth(.02, .3, thick)
    hair = mix(np.tile(np.array((.050, .040, .033), 'f4'), (N, 1)), (.17, .135, .105), smooth(-.2, 1.2, strand))
    color = mix(color, (.22, .19, .165), .5*scalp)
    color = mix(color, hair, .95*cover)
    h += cover*(.04 + .018*strand)
    rough = mix(rough, .62, cover)
    keep = np.maximum(keep, cover)
    eyebrow = front*np.exp(-((z - 70.15 - .12*side + .10*(side - 1.4)**2)/.17)**2)*smooth(.45, .75, side)*smooth(2.4, 1.9, side)
    hairs = smooth(-.3, .4, noise(np.stack([y*1.4 + z, z*5, x*.3], 1), 3.0, 2))
    color = mix(color, (.06, .048, .04), .85*eyebrow*hairs)
    keep = np.maximum(keep, .7*eyebrow*hairs)

    # Blood around the mouth and on the hands, it has eaten
    lane = noise(p*[1, 1, .10], 2.4, 2)
    meal = head*smooth(1.6, 3.0, x)*smooth(.35, .9, np.exp(-(side/1.5)**2)*smooth(63.6, 65.8, z + .9*lane)*smooth(67.2, 66.3, z + .25*mid) + .28*mid + .12*fine)
    throat = smooth(.1, .5, lane)*smooth(2.0, 1.0, side)*(x > -.2)*smooth(65.3, 64.5, z)*smooth(58.5, 62.5, z + 2*lane)
    hands = smooth(30.5, 36, side + 1.6*noise(p + 11, .8, 3))*smooth(-.4, .5, mid + .3*large)
    hole, rim, blood = wounds(s, noise, WOUNDS[wounds_], gore)
    splash = smooth(.80, .98, noise(p + 300, 1.3, 4)*.7 + .25*gore*smooth(-.4, .8, large))
    blood = np.clip(np.maximum.reduce([blood, .95*meal*min(1, gore), .85*throat, .75*hands*min(1, gore), .6*splash]), 0, 1)
    if gore > 1.2: # large parts of the skin are gone
        strip = smooth(.30, .42, noise(p + warp + 400, .42, 4))*(1 - cover)*(1 - socket)
        hole, rim = np.maximum(hole, strip), np.maximum(rim, bump(noise(p + warp + 400, .42, 4), .28, .05))
    dry = smooth(-.7, .8, noise(p + 500, 1.8, 3))
    bloody = mix(np.tile(np.array((.20, .012, .010), 'f4'), (N, 1)), (.085, .018, .014), dry)
    wet = blood*(.80 + .2*smooth(-.3, .5, fine))
    color = mix(color, bloody, .93*wet)
    rough = mix(rough, .30 + .28*dry, wet)
    h += .012*wet
    keep = np.maximum(keep, wet)
    # Flesh: fibers along the limb, a bit of fat at the rim
    along = np.where(arm > .5, 1, 2)
    stretch = np.where((along == 1)[:, None], np.array([[1, .13, 1]], 'f4'), np.array([[1, 1, .13]], 'f4'))
    fibers = noise(p*stretch + .22*warp, 5., 3, .7)
    flesh = mix(np.tile(np.array((.23, .028, .024), 'f4'), (N, 1)), (.38, .12, .095), smooth(.0, 1.3, fibers))
    flesh = mix(flesh, (.055, .008, .010), smooth(.1, -1.0, fibers + .5*mid))
    color = mix(color, (.46, .33, .24), .8*rim*(1 - hole)*smooth(-.4, .4, fine + mid))
    color = mix(color, flesh, hole)
    h += .07*rim - .16*hole + .05*hole*fibers
    rough = mix(rough, .33, hole)
    keep = np.clip(np.maximum(keep, np.maximum(hole, .8*rim)), 0, 1)

    # Teeth, gums and eyes
    for c in np.unique(s.comp[s.part == 2]):
        m = s.comp == c
        q = p[m]
        lo, hi = s.center[c].min(0), s.center[c].max(0)
        if lo[2] > 68: # eyeball
            dirn = q - (lo + hi)/2
            dirn /= np.linalg.norm(dirn, axis=1)[:, None]
            r = np.degrees(np.arccos(np.clip(dirn @ [.995, 0, -.10], -1, 1))) + .8*mid[m]
            v = noise.ridge(q + .15*warp[m], 3.5, .09, 2)*smooth(22, 55, r)
            e = mix(np.tile(np.array((.52, .47, .36), 'f4'), (m.sum(), 1)), (.36, .10, .07), np.clip(.85*v + .45*smooth(35, 80, r), 0, 1))
            iris = mix(np.tile(np.array((.44, .47, .42), 'f4'), (m.sum(), 1)), (.20, .23, .21), smooth(-.5, 1, noise(np.stack([np.arctan2(dirn[:, 1], dirn[:, 2])*5, r*.04, r*0], 1), 2.5, 2)))
            iris = mix(iris, (.06, .06, .055), smooth(20, 25, r))
            iris = mix(iris, (.035, .035, .035), .85*smooth(9.5, 7.5, r))
            color[m] = mix(e, iris, smooth(27.5, 25.5, r))
            rough[m], h[m] = .16, 0
        elif hi[0] - lo[0] < 1.2: # a tooth
            t = smooth(.0, .55, np.abs(q[:, 2] - 66.2))
            color[m] = mix(np.tile(np.array((.44, .37, .22), 'f4'), (m.sum(), 1)), (.17, .06, .035), np.clip(t + .35*mid[m], 0, 1))
            rough[m], h[m] = .32, .004*mid[m]
        else: # gums
            color[m] = mix(np.tile(np.array((.17, .035, .035), 'f4'), (m.sum(), 1)), (.05, .012, .014), smooth(-.5, .8, mid[m]))
            rough[m], h[m] = .3, .02*mid[m]
        keep[m] = 1
    if burnt:
        color, rough, h, keep = char(p, noise, warp, color, rough, h, keep, np.maximum(hole, .6*blood), s.part == 2)
    return color, rough, h, keep


def char(p, noise, warp, color, rough, h, keep, open_, skip):
    """After a fire: a black crust with cracks, below them is raw flesh"""
    crust = noise(p, 3.2, 4, .65)
    big = noise.ridge(p + .5*warp, .62, .050, 2)
    small = noise.ridge(p + .3*warp + 60, 1.9, .07)
    crack = np.clip(big + .55*small, 0, 1)
    new = np.array((.066, .057, .052), 'f4')*(1 + .45*crust[:, None])
    new = mix(new, (.17, .16, .15), .55*smooth(.5, 1.3, noise(p + 80, .9, 4)))
    raw = mix(np.tile(np.array((.26, .045, .025), 'f4'), (len(p), 1)), (.10, .012, .010), smooth(-.5, .8, noise(p, 4., 2)))
    new = mix(new, raw, np.clip(big*1.1 + .8*open_*smooth(-.4, .6, crust), 0, 1))
    new = np.where(skip[:, None], color*[.6, .5, .45], new)
    return new, np.where(skip, rough, .82 - .35*crack), np.where(skip, h, .5*h + .026*crust - .08*crack), np.ones(len(p), 'f4')


def rimdistance(p, rim):
    """Distance to the open borders of the clothes, 9 = far away"""
    t = np.linspace(0, 1, 9)[:, None, None]
    points = (rim[None, :, 0]*(1 - t) + rim[None, :, 1]*t).reshape(-1, 3).astype('f4')
    best = np.full(len(p), 9., 'f4')
    cell = 2.5
    keys = np.floor(p/cell).astype(int)
    order = np.lexsort(keys.T)
    borders = np.nonzero(np.any(np.diff(keys[order], axis=0), axis=1))[0] + 1
    for group in np.split(order, borders):
        c = (keys[group[0]] + .5)*cell
        near = points[np.abs(points - c).max(1) < cell*1.5]
        if len(near):
            for part in np.array_split(group, len(group)//20000 + 1):
                best[part] = np.sqrt(((p[part, None] - near[None])**2).sum(2).min(1))
    return best


def stitches(along, distance, gap=.24, width=.045):
    """Seam: short threads in a line. Returns the thread"""
    return bump(distance, 0, width)*smooth(-.55, -.1, np.sin(along*2*np.pi/gap))


def paintcloth(s, seed, gore, wounds_, burnt=False):
    noise = Noise(seed + 100)
    p, n = s.p, s.n
    x, y, z = p.T
    side = np.abs(y)
    N = len(p)
    shirt = np.isin(s.comp, [c for c, v in s.center.items() if v[:, 2].max() > 50])
    pants = ~shirt
    warp = np.stack([noise(p + k*31.7, .45, 2) for k in range(3)], 1)
    fine, mid, large = noise(p, 8., 3), noise(p, 1.8, 3), noise(p + warp, .25, 3)
    color = np.tile(np.array(CLOTH, 'f4'), (N, 1))*(1 + .07*mid + .05*fine)[:, None]
    rough, keep, h = np.full(N, .88, 'f4'), np.zeros(N, 'f4'), np.zeros(N, 'f4')
    edge = rimdistance(p, s.rim)

    # Folds: stretched noise, sharp on the ridge
    def folds(q, freq, stretch):
        a = noise(q*np.asarray(stretch, 'f4') + .9*warp, freq, 2, .45)
        return 1.1 - 1.5*np.sqrt(a*a + .035) # round, not a crease
    sleeve = shirt*smooth(8, 10.5, side)
    trunk = shirt*(1 - sleeve)
    a = np.sign(y)*(z - 57)*.7
    pull = np.stack([x, (y*.7 + a), (z*.7 - np.sign(y)*y*.7)], 1) # from the armpits down to the belly
    f = trunk*(.60*smooth(47, 56, z)*folds(pull, .55, (.4, 1, .22)) + .75*smooth(50, 44, z)*folds(p, .62, (.3, .28, 1)) + .40*folds(p + 60, .5, (1, 1, .16)))
    f += sleeve*.8*folds(p + 20, .75, (.45, 1, .45))
    knee = bump(z, 21.5, 4.5)
    crotch = bump(z, 32.5, 3.2)*smooth(5.6, 2.5, side)
    whisk = np.stack([x*.3, (z - 32)*.75 - side*.65, side*.2], 1)
    f += pants*(.45*folds(p + 90, .5, (1, 1, .20)) + .8*knee*folds(p, .75, (.35, .35, 1)) + .45*crotch*folds(whisk, .8, (1, 1, 1)) + .7*smooth(17, 13, z)*folds(p + 5, .9, (.35, .35, 1)))
    h += .17*f + .012*fine
    # Sun and washing: the ridges are pale, the valleys dark
    color *= (1 + .20*np.clip(f, -1.2, 1))[:, None]

    seams, thread = np.zeros(N, 'f4'), np.zeros(N, 'f4')
    def seam(where, distance, along, double=0.):
        nonlocal seams, thread
        seams = np.maximum(seams, where*bump(distance, 0, .07))
        for d in ((-double, double) if double else (.16,)):
            thread = np.maximum(thread, where*stitches(along, distance - d))
    # Shirt: sides, shoulders, sleeves, buttons at the chest
    seam(trunk*(side > 3.5)*(z < 56.5), x + .2, z)
    seam(trunk*(side > 2.5)*(z > 59.5), x + 1.6, y)
    seam(shirt*bump(z, 59, 6), side - 8.4 - .10*(z - 59), z*.8 + x, .13)
    seam(sleeve*(n[:, 2] < 0), x + 2.4, y)
    front = trunk*(n[:, 0] > .3)
    placket = front*smooth(.62, .56, np.abs(y - .1))*smooth(50.6, 50.75, z)
    seam(front*(z > 50.6)*(z < 60), np.abs(y - .1) - .60, z)
    seam(front*(np.abs(y - .1) < .6), z - 50.65, y)
    h += .035*placket
    bz = (z - 52.0)/2.0
    bd = np.hypot(y - .1, (bz - np.round(bz))*2.0)
    button = front*smooth(.27, .23, bd)*(z > 51)*(z < 58)
    holes = smooth(.07, .04, np.hypot(np.abs(y - .1) - .075, np.abs((bz - np.round(bz))*2.0) - .075))
    h += .06*button - .05*button*holes + .02*button*bump(bd, .20, .035)
    # Jeans: waistband, fly, pockets, seams
    top = pants*(z > 36)
    waist = np.interp(y, [-6.5, -4, 0, 4, 6.5], [41.6, 40.6, 40.2, 40.9, 41.6]) - 1.35
    waist = np.where(x < 0, 41.4, waist)
    band = top*smooth(waist - .05, waist + .05, z)
    seam(top, z - waist, np.arctan2(y, x)*6)
    h += .05*band
    loops = np.min([np.abs(np.arctan2(y, x) - k) for k in (-2.65, -1.75, -.75, .75, 1.75, 2.65, 3.14, -3.14)], axis=0)*5.2
    loop = top*smooth(.30, .25, loops)*smooth(waist - .5, waist - .35, z)
    h += .07*loop
    ahead, behind = pants*(n[:, 0] > .15), pants*(n[:, 0] < -.15)
    seam(ahead*(z > 31)*(z < waist), y - .05, z)
    curve_ = 1.15*np.sqrt(np.clip((z - 34.6)/2., 0, 1))
    seam(ahead*(z > 34.6)*(z < waist), y - curve_ - .05, z, .09)
    pocket = np.hypot((side - 6.6)/3.0, (z - 40.6)/4.6)*3.4 - 3.4
    seam(ahead*(side > 2.8)*(z < waist), pocket, side + z, .10)
    h -= .05*ahead*smooth(0, -.12, pocket)*(z < waist)*(side > 2.8)
    px, pz = side - 3.1, z - 36.0
    box = np.maximum(np.abs(px) - 1.75 - .06*pz, np.maximum(pz - 2.1, -pz - 2.0 + .35*np.abs(px)))
    patch = behind*smooth(.04, -.04, box)
    seam(behind*(box < .3), box, px + pz, .0)
    seam(behind*(box < .1), box + .25, px + pz)
    h += .05*patch
    seam(behind*(z > 37)*(z < 41), z - 38.9 - .35*(side - 3), y, .09)
    leg = np.interp(z, [0, 3.7, 20.7, 37.9], [-1.9, -1.9, -.2, .5])
    outer = np.sign(y)*n[:, 1]
    seam(pants*(outer > .5)*(z < waist), x - leg, z, .09)
    seam(pants*(outer < -.5)*(z < 30), x - leg, z)
    # Knees, thighs and seat are worn out
    worn = pants*np.clip(.9*bump(z, 21, 3.4)*smooth(0, .8, n[:, 0]) + .55*bump(z, 30, 6)*smooth(.3, 1, n[:, 0])*bump(side, 4, 2) + .45*bump(z, 35, 3)*smooth(.3, 1, -n[:, 0]), 0, 1)
    slub = noise(p*[1, 1, .12], 6.5, 2)
    color *= (1 + pants*(.10*slub + .55*worn*smooth(-.8, .9, slub + mid)))[:, None]

    h -= .05*seams
    # Next to a seam the cloth is pale and puckered
    near = s.blur(seams, SIZE//340)
    color *= (1 + .9*np.clip(near, 0, .25)*smooth(-.6, .6, mid) - .45*seams)[:, None]
    h += .10*np.clip(near, 0, .3)*noise(p, 3.5, 2)
    h += .035*thread
    yarn = np.where(pants[:, None], np.array([[.42, .27, .13]], 'f4'), color*1.35)
    color = color + (yarn - color)*(.85*thread)[:, None]
    keep = np.maximum(keep, .75*thread*pants)
    color = mix(color, np.array((.17, .15, .13), 'f4')*(1 + .3*mid[:, None])*(1 - .75*holes[:, None]), button)
    rough = mix(rough, .4, button)
    keep = np.maximum(keep, button)
    # The button of the jeans
    bd = np.hypot(y - .45, z - waist - .7)
    metal = ahead*smooth(.36, .32, bd)*(z > 38)
    color = mix(color, (.30, .23, .14), metal)
    h += metal*(.07 + .03*bump(bd, .25, .05))
    rough, keep = mix(rough, .38, metal), np.maximum(keep, metal)

    # Torn borders: frayed threads, dirt
    q = p + .2*warp
    threads = noise(q*[1.6, 1.6, .5], 5.5, 2, .7)
    fray = smooth(.75, .0, edge + .22*threads + .15*mid)
    color *= (1 + .55*fray*smooth(-.3, .7, threads) - .55*fray*smooth(.2, -.9, threads))[:, None]
    h += fray*.05*threads
    # Holes that do not go through, and stitches of old repairs
    d, r = noise.cells(p + .35*warp, .23, .30)
    size = .10 + .10*r
    tear = 1 - smooth(size*.7, size, d + .06*mid + .03*threads)
    rim = bump(d + .06*mid, size*1.15, .035)
    color = mix(color*(1 + .5*rim*smooth(-.5, .5, threads))[:, None], (.045, .034, .030), .93*tear)
    h -= .07*tear
    h += .04*rim
    keep = np.maximum(keep, tear)

    # Dirt from the ground, sweat, and a lot of old blood
    mud = np.clip(smooth(30, 13, z)*.75 + smooth(.1, 1.1, large)*.55, 0, 1)*smooth(-.8, .7, mid + .4*noise(p + 40, .8, 3))
    color = mix(color, (.155, .125, .092), .62*mud)
    ring = bump(noise(p + 700, .38, 3), .55, .05)
    color *= (1 - .22*ring)[:, None]
    lane = noise(p*[1, 1, .09], 1.7, 2)
    chest = trunk*(x > -.5)*np.exp(-((side - .4)/3.2)**2)*smooth(45, 58, z + 5.*lane)
    flow = smooth(.38, .72, chest + .22*mid + .10*fine)
    far = noise(p + 40*seed, .26, 4, .55)
    spots = smooth(.60, .95, far + .15*(gore - 1) + .10*fine + .08*mid)
    halo = np.clip(smooth(.38, .62, far + .15*(gore - 1)) + smooth(.25, .5, chest + .2*mid), 0, 1)
    d, r = noise.cells(p, .9, .4)
    drops = smooth(.13*r + .04, .13*r, d*(1 + .2*mid))*smooth(-.6, .2, large)
    hip = pants*smooth(.60, 1.0, noise(p*[1, 1, .45] + .5*warp + 77*seed, .5, 4, .6) + .08*fine)
    blood = np.clip(np.maximum.reduce([flow, spots, .8*hip, .8*drops]), 0, 1)
    color = mix(color, (.19, .10, .075), .42*halo)
    dry = smooth(-.6, .8, noise(p + 500, 1.1, 3))
    bloody = mix(np.tile(np.array((.110, .010, .009), 'f4'), (N, 1)), (.062, .020, .016), dry)*(1 + .18*fine + .18*mid + .22*f)[:, None]
    color = mix(color, bloody, .90*blood*(1 - .25*smooth(.2, 1., fine + .4*slub)))
    rough = mix(rough, .48 + .3*dry, blood)
    keep = np.clip(np.maximum(keep, np.maximum(.95*blood, .45*halo)), 0, 1)
    if burnt:
        hole = np.maximum(tear, smooth(.5, .7, noise(p + 60, .6, 4)))
        color, rough, h, keep = char(p, noise, warp, color, rough, h, keep, 0*hole, np.zeros(N, bool))
        lum = color.mean(1, keepdims=True)
        color = .8*np.minimum(lum, .12)*np.array([1.05, 1, .95]) # cloth has no flesh
        h += .10*f
    return color, rough, h, keep


def save(path, image, quality=92):
    Image.fromarray(np.clip(image*255 + .5, 0, 255).astype(np.uint8)).save(path, quality=quality, subsampling=0, optimize=True)


if __name__ == '__main__':
    folder, *names = sys.argv[1:]
    out = os.environ.get('MODEL', MODEL)
    for part, paint in (('body', paintbody), ('outfit', paintcloth)):
        if os.environ.get('PART', part) != part:
            continue
        s = Surface('%s/%s.npz' % (folder, part))
        for name in names or SETS:
            o = dict(SETS[name])
            color, rough, h, keep = paint(s, o['seed'], o['gore'], o['wounds'], o.get('burnt', False))
            # Dirt collects in the cavities, the edges are worn
            cavity = s.blur(h, SIZE//256) - h
            ao = np.clip(s.ao*(1 - 3.5*np.clip(cavity, 0, .12)), 0, 1)
            color = color*(1 - 2.2*np.clip(cavity, -.03, .10))[:, None]*(.72 + .28*np.sqrt(s.ao))[:, None]
            os.makedirs(os.path.dirname(out + name), exist_ok=True)
            save(out + name + part + '.jpg', s.image(color))
            save(out + name + part + '_orm.jpg', s.image(np.stack([ao, np.clip(rough, .12, 1), keep], 1)), 90)
            save(out + name + part + '_bump.jpg', s.image(s.normals(h)*.5 + .5), 90)
            print(name + part, len(h), 'pixels, height %.2f..%.2f' % (h.min(), h.max()))
