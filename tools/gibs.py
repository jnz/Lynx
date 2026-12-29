#!/usr/bin/env python3
"""Writes the pieces of the zombies: model/gibs (skull, ribs, bone, meat), see Gibs.cpp

usage (in the main folder): python3 tools/gibs.py
Needs numpy and Pillow.
"""
import os
import numpy as np
from PIL import Image

OUT = 'game/baselynx/model/gibs/'
SCALE = .055 # MD5_SCALE_F in ModelMD5.cpp
rng = np.random.default_rng(7)

def noise(p, freq, seed):
    """Smooth noise from a few waves, -1..1"""
    r = np.random.default_rng(seed); s = 0
    for _ in range(6):
        d = r.normal(size=3); d /= np.linalg.norm(d)
        s = s + np.sin(p @ d*freq*r.uniform(.6, 1.6) + r.uniform(0, 6.3))
    return s/6

def sphere(n, m, shape):
    """Grid of a closed body, shape(direction) returns the positions"""
    v, uv, t = [], [], []
    for j in range(m + 1):
        for i in range(n + 1): # the first and the last column are at the same place
            a, b = 2*np.pi*(i % n)/n, np.pi*j/m
            v.append((np.sin(b)*np.cos(a), np.sin(b)*np.sin(a), np.cos(b))); uv.append((i/n, j/m))
    for j in range(m):
        for i in range(n):
            q = j*(n + 1) + i
            if j > 0: t.append((q, q + n + 1, q + 1))
            if j < m - 1: t.append((q + 1, q + n + 1, q + n + 2))
    return shape(np.array(v)), np.array(uv), np.array(t)

def join(parts):
    v, uv, t, k = [], [], [], 0
    for a, b, c in parts: v.append(a); uv.append(b); t.append(c + k); k += len(a)
    return np.concatenate(v), np.concatenate(uv), np.concatenate(t)

def meat():
    return sphere(14, 10, lambda d: d*[.24, .17, .14]*(1 + .30*noise(d, 3, 1) + .12*noise(d, 8, 2))[:, None])

def bone():
    def shape(d):
        x = d[:, 2]
        r = .035 + .035*np.abs(x)**5 + .012*np.abs(np.sin(d[:, 0]*3))*(np.abs(x) > .8)
        ring = d[:, :2]/np.maximum(np.linalg.norm(d[:, :2], axis=1), 1e-6)[:, None]
        cap = np.sqrt(np.clip(1 - np.clip((np.abs(x) - .9)/.1, 0, 1)**2, 0, 1))
        return np.column_stack((x*.30, ring*(r*cap)[:, None]))
    # a piece of meat is still on it
    lump = sphere(9, 6, lambda d: d*[.09, .062, .062]*(1 + .3*noise(d, 4, 5))[:, None] + [-.10, .01, 0])
    v, uv, t = sphere(9, 12, shape)
    return join([(v, uv*[1, .45], t), (lump[0], lump[1]*[1, .4] + [0, .58], lump[2])])

def skull():
    def shape(d):
        p = d*[.21, .165, .185]
        front = np.clip(d[:, 0], 0, 1)
        p[:, 1] *= 1 - .30*np.clip(-d[:, 2], 0, 1)*front # jaw
        p[:, 0] *= 1 + .10*np.clip(-d[:, 2], 0, 1)
        for side in (-1, 1): # eyes
            e = np.array([.86, side*.42, .12]); e /= np.linalg.norm(e)
            p *= (1 - .32*np.exp(-np.sum((d - e)**2, 1)/.035))[:, None]
        e = np.array([.95, 0, -.22]); e /= np.linalg.norm(e)
        p *= (1 - .18*np.exp(-np.sum((d - e)**2, 1)/.012))[:, None]
        return p
    return sphere(24, 18, shape)

def ribs():
    parts = []
    def rod(path, r, uv0, uv1):
        path = np.array(path); n, m = 6, len(path)
        tang = np.gradient(path, axis=0); tang /= np.linalg.norm(tang, axis=1)[:, None]
        side = np.cross(tang, [0.1, .2, 1.0]); side /= np.linalg.norm(side, axis=1)[:, None]
        up = np.cross(tang, side)
        v, uv, t = [], [], []
        for j in range(m):
            k = r*(.25 if j in (0, m - 1) else 1)
            for i in range(n + 1):
                a = 2*np.pi*(i % n)/n
                v.append(path[j] + k*(side[j]*np.cos(a) + up[j]*np.sin(a))); uv.append((i/n, uv0 + (uv1 - uv0)*j/(m - 1)))
        for j in range(m - 1):
            for i in range(n):
                q = j*(n + 1) + i
                t += [(q, q + 1, q + n + 1), (q + 1, q + n + 2, q + n + 1)]
        parts.append((np.array(v), np.array(uv), np.array(t)))
    for k in range(4):
        x = -.18 + .12*k; size = .20 - .02*abs(k - 1.5)
        for side in (-1, 1):
            if k == 3 and side == 1: continue # broken off
            end = 2.5 if (k, side) != (1, -1) else 1.5
            rod([(x + .05*np.sin(a), side*size*np.sin(a), size*np.cos(a)*.8) for a in np.linspace(.1, end, 9)], .017, .0, .42)
    rod([(x, 0, .16) for x in np.linspace(-.26, .26, 8)], .034, .0, .42)
    lump = sphere(9, 7, lambda d: d*[.17, .12, .07]*(1 + .35*noise(d, 4, 9))[:, None] + [0, .04, .11])
    parts.append((lump[0], lump[1]*[1, .4] + [0, .58], lump[2]))
    return join(parts)

def texture(name, layout):
    """Upper part bone, lower part meat, or only one of them"""
    N = 256; v, u = np.mgrid[0:N, 0:N]/N
    ring = np.stack([np.cos(2*np.pi*u), np.sin(2*np.pi*u), 3*v], -1) # no seam
    n1, n2 = noise(ring, 5, 11), noise(ring, 17, 12)
    n3 = noise(ring*[1, 1, 3], 30, 13)
    fibre = .5 + .5*np.sin(26*v + 5*n1 + 2.5*n2)
    meatcolor = np.stack([.30 + .20*fibre + .08*n3, .025 + .05*fibre + .02*n3, .022 + .035*fibre], -1)
    fat = np.clip(n1*n2*5 - .7, 0, 1)[..., None]
    meatcolor = meatcolor*(1 - fat) + np.array([.62, .40, .27])*fat
    bonecolor = np.array([.66, .56, .42])*(1 + .10*n3 + .08*n2)[..., None]
    blood = np.clip(n1*2.2 + n2*1.2 + .25, 0, 1)[..., None]
    bonecolor = bonecolor*(1 - blood*.85) + np.array([.27, .02, .015])*blood*.85
    if name == 'skull': # dark eyes and nose
        d = np.stack([np.sin(np.pi*v)*np.cos(2*np.pi*u), np.sin(np.pi*v)*np.sin(2*np.pi*u), np.cos(np.pi*v)], -1)
        for e, s in (((.86, .42, .12), .030), ((.86, -.42, .12), .030), ((.95, 0, -.22), .010)):
            e = np.array(e)/np.linalg.norm(e)
            bonecolor = bonecolor*(1 - .93*np.exp(-(np.sum((d - e)**2, -1)/s)**2))[..., None]
        teeth = np.exp(-((v - .68)/.035)**4)*(np.cos(2*np.pi*u) > .55)
        bonecolor = bonecolor*(1 - teeth*(.35 + .5*(np.abs(np.sin(2*np.pi*u*17)) < .35)))[..., None]
    c = {'bone': np.where(v[..., None] < .5, bonecolor, meatcolor), 'skull': bonecolor, 'meat': meatcolor}[layout]
    Image.fromarray((np.clip(c, 0, 1)*255).astype('uint8')).save(OUT + name + '.jpg', quality=90)

def write(name, model):
    v, uv, t = model
    # Outside is clockwise: compare with the direction away from the center of the volume
    a, b, c = (v[t[:, i]] for i in range(3))
    if np.sum(np.cross(a, b)*c) > 0: t = t[:, ::-1]
    v = v/SCALE
    out = ['MD5Version 10', 'commandline ""', '', 'numJoints 1', 'numMeshes 1', '', 'joints {',
           '\t"origin"\t-1 ( 0 0 0 ) ( 0 0 0 )', '}', '', 'mesh {', '\tshader "%s"' % name, '', '\tnumverts %i' % len(v)]
    out += ['\tvert %i ( %.5f %.5f ) %i 1' % (i, a, b, i) for i, (a, b) in enumerate(uv)]
    out += ['', '\tnumtris %i' % len(t)] + ['\ttri %i %i %i %i' % (i, *k) for i, k in enumerate(t)]
    out += ['', '\tnumweights %i' % len(v)] + ['\tweight %i 0 1 ( %.5f %.5f %.5f )' % (i, *p) for i, p in enumerate(v)] + ['}', '']
    open(OUT + name + '.md5mesh', 'w').write('\n'.join(out))
    print('%s: %i triangles' % (name, len(t)))

os.makedirs(OUT, exist_ok=True)
for name, func, layout in (('skull', skull, 'skull'), ('ribs', ribs, 'bone'), ('bone', bone, 'bone'), ('meat', meat, 'meat')):
    write(name, func()); texture(name, layout)
