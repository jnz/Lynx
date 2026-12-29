#!/usr/bin/env python3
"""Makes more zombies from model/zombie/zombie.md5mesh: other bodies, clothes
and skin. All of them share the skeleton and the animations.

usage (in the main folder): python3 tools/zombie/variants.py
Needs numpy and Pillow.
"""
import os
import re
import numpy as np
from PIL import Image

DIR = 'game/baselynx/model/zombie/'


def rotation(q):
    x, y, z = q
    w = -np.sqrt(max(0, 1 - x*x - y*y - z*z))
    return np.array([[1-2*(y*y+z*z), 2*(x*y-z*w), 2*(x*z+y*w)], [2*(x*y+z*w), 1-2*(x*x+z*z), 2*(y*z-x*w)],
                     [2*(x*z-y*w), 2*(y*z+x*w), 1-2*(x*x+y*y)]])


class Model:
    def __init__(self, path):
        text = open(path).read()
        num = r'\(\s*([-\d.e]+)\s+([-\d.e]+)\s+([-\d.e]+)\s*\)'
        self.head = text[:text.index('mesh {')]
        joints = re.findall(r'"([^"]+)"\s+(-?\d+)\s+' + num + r'\s*' + num, self.head)
        self.names = [j[0] for j in joints]
        self.pos = np.array([j[2:5] for j in joints], float)
        self.rot = np.array([rotation(np.array(j[5:8], float)) for j in joints])
        self.meshes = []
        for block in text.split('mesh {')[1:]:
            v = np.array(re.findall(r'\tvert \d+ \( ([-\d.e]+) ([-\d.e]+) \) (\d+) (\d+)', block), float)
            t = np.array(re.findall(r'\ttri \d+ (\d+) (\d+) (\d+)', block), int)
            w = np.array([(a, b, c, d, e) for a, b, c, d, e in re.findall(r'\tweight \d+ (\d+) ([-\d.e]+) ' + num, block)], float)
            W = np.zeros((len(v), len(joints)))
            P = np.zeros((len(v), 3))
            for i, (_, _, start, count) in enumerate(v):
                for j, bias, *p in w[int(start):int(start + count)]:
                    j = int(j)
                    W[i, j] += bias
                    P[i] += bias*(self.pos[j] + self.rot[j] @ p)
            self.meshes.append(dict(shader=re.search(r'shader "([^"]+)"', block)[1], uv=v[:, :2], tris=t, W=W, P=P))

    def joints(self, *keys):
        """Mask of the joints with one of these words in the name"""
        return np.array([any(k in n for k in keys) for n in self.names])

    def save(self, path):
        out = [self.head.rstrip(), '']
        for m in self.meshes:
            verts, weights = [], []
            for uv, W, P in zip(m['uv'], m['W'], m['P']):
                js = [j for j in np.argsort(-W)[:4] if W[j] > .01]
                s = W[js].sum()
                verts.append('( %.5f %.5f ) %i %i' % (*uv, len(weights), len(js)))
                weights += ['%i %.4f ( %.5f %.5f %.5f )' % (j, W[j]/s, *(self.rot[j].T @ (P - self.pos[j]))) for j in js]
            out += ['mesh {', '\tshader "%s"' % m['shader'], '', '\tnumverts %i' % len(verts)]
            out += ['\tvert %i %s' % x for x in enumerate(verts)] + ['', '\tnumtris %i' % len(m['tris'])]
            out += ['\ttri %i %i %i %i' % (i, *t) for i, t in enumerate(m['tris'])] + ['', '\tnumweights %i' % len(weights)]
            out += ['\tweight %i %s' % x for x in enumerate(weights)] + ['}', '']
        open(path, 'w').write('\n'.join(out))


def thicken(model, belly, chest, limbs, head=1.0):
    """Factors for the width. The arms move outwards together with the shoulders"""
    top = model.pos[model.names.index('neck')][2]
    low = model.pos[model.names.index('pelvis')][2]
    spine = model.pos[model.joints('belly', 'chest', 'pelvis')].mean(0)
    trunk = model.joints('belly', 'chest', 'pelvis', 'neck', 'thigh') # the thighs carry the hips
    for m in model.meshes:
        P, W = m['P'], m['W']
        new = P.copy()
        for j, name in enumerate(model.names): # around the bone
            if any(k in name for k in ('arm', 'thigh', 'shin')):
                child = j + 1
                a = model.pos[child] - model.pos[j]
                a /= np.linalg.norm(a)
                d = P - model.pos[j]
                new += W[:, j:j+1]*(d - np.outer(d @ a, a))*(limbs - 1)
            elif name == 'head':
                new += W[:, j:j+1]*(P - model.pos[j])*(head - 1)
        h = np.clip((P[:, 2] - low)/(top - low), -.5, 1)
        k = 1 + (belly - 1)*np.exp(-((h - .20)/np.where(h < .20, .24, .32))**2) + (chest - 1)*np.exp(-((h - .72)/.28)**2)
        w = W[:, trunk].sum(1)
        front = P[:, 0] > spine[0]
        new[:, 0] += w*(P[:, 0] - spine[0])*(k - 1)*np.where(front, 1.35, .6)
        new[:, 1] += w*(P[:, 1] - spine[1])*(k - 1)*.8
        m['P'] = new


def cutarm(model, side, part, blood):
    """Removes the hand and the forearm behind part*length. blood: texture coordinate of the wound"""
    a, b = (model.pos[model.names.index(n + side)] for n in ('forearm', 'hand'))
    axis = (b - a)/np.linalg.norm(b - a)
    lower = np.array([n in ('forearm' + side, 'hand' + side, 'fingers' + side) for n in model.names])
    rng = np.random.default_rng(5)
    for m in model.meshes:
        gone = (m['W'][:, lower].sum(1) > .5) & ((m['P'] - a) @ axis > part*np.linalg.norm(b - a))
        keep = m['tris'][~gone[m['tris']].any(1)]
        # Open edges that were not there before
        key = np.round(m['P'], 3)
        _, same = np.unique(key, axis=0, return_inverse=True)
        same = same.ravel()
        def edges(tris):
            e = {}
            for t in tris:
                for x, y in ((t[0], t[1]), (t[1], t[2]), (t[2], t[0])):
                    e[(same[x], same[y])] = (x, y)
            return {k: v for k, v in e.items() if (k[1], k[0]) not in e}
        old = edges(m['tris'])
        rim = [v for k, v in edges(keep).items() if k not in old]
        if rim:
            points = sorted({v for e in rim for v in e})
            c = m['P'][points].mean(0)
            n = len(m['P'])
            bone = c + axis*1.6 + rng.normal(0, .15, 3)
            index = {v: n + 1 + i for i, v in enumerate(points)}
            m['P'] = np.concatenate([m['P'], [bone], m['P'][points]])
            m['W'] = np.concatenate([m['W'], m['W'][points[:1]], m['W'][points]])
            m['uv'] = np.concatenate([m['uv'], np.array(blood)[None] + rng.normal(0, .004, (len(points) + 1, 2))])
            keep = np.concatenate([keep, [(n, index[y], index[x]) for x, y in rim]])
        used, tris = np.unique(keep, return_inverse=True)
        m['P'], m['W'], m['uv'], m['tris'] = m['P'][used], m['W'][used], m['uv'][used], tris.reshape(-1, 3)


def paint(source, target, folder, color, blood, contrast=1.0, bloodcolor=(1, 1, 1), rough=1.0):
    """New color of the skin or the cloth, blood: how much of it stays"""
    x = np.asarray(Image.open(DIR + source + '.jpg').convert('RGB'), float)/255
    red = np.clip((x[..., 0] - 1.75*np.maximum(x[..., 1], x[..., 2]))/.22, 0, 1)[..., None]*blood
    lum = x.mean(2, keepdims=True)
    clean = lum[red[..., 0] < .05]
    level = np.clip(lum/clean.mean(), .25, 2.2)**contrast
    out = np.array(color)*level*(1 - red) + x*np.array(bloodcolor)*red
    Image.fromarray((np.clip(out, 0, 1)*255).astype(np.uint8)).save(folder + target + '.jpg', quality=93, subsampling=0)
    orm = np.asarray(Image.open(DIR + source + '_orm.jpg').convert('RGB'), float)
    orm[..., 1] = np.clip(orm[..., 1]*(red[..., 0] + (1 - red[..., 0])*rough), 40, 255)
    Image.fromarray(orm.astype(np.uint8)).save(folder + target + '_orm.jpg', quality=92, subsampling=0)
    Image.open(DIR + source + '_bump.jpg').save(folder + target + '_bump.jpg', quality=93, subsampling=0)


def bloodspot():
    """Texture coordinate in the middle of a lot of blood"""
    x = np.asarray(Image.open(DIR + 'body.jpg').convert('RGB').resize((64, 64), Image.BOX), float)
    y, x = np.unravel_index((x[..., 0] - 2*x[..., 1]).argmax(), (64, 64))
    return (x + .5)/64, (y + .5)/64


def variant(name, skin, cloth, shape=None, folder=DIR):
    os.makedirs(folder, exist_ok=True)
    model = Model(DIR + 'zombie.md5mesh')
    if shape:
        shape(model)
    for m in model.meshes:
        source = m['shader']
        m['shader'] = name + '_' + source
        paint(source, m['shader'], folder, **(skin if source == 'body' else cloth))
    model.save(folder + name + '.md5mesh')
    print(name, sum(len(m['tris']) for m in model.meshes), 'triangles')


variant('pale', dict(color=(.42, .45, .37), blood=.45), dict(color=(.13, .19, .30), blood=.25, contrast=.8),
        lambda m: thicken(m, 1.0, 1.05, 1.05))
variant('fat', dict(color=(.47, .37, .29), blood=.6), dict(color=(.40, .34, .20), blood=.55, contrast=.8),
        lambda m: thicken(m, 1.75, 1.25, 1.28, 1.08))
variant('burnt', dict(color=(.055, .046, .042), blood=.55, contrast=1.6, bloodcolor=(.75, .5, .4), rough=.75),
        dict(color=(.030, .028, .027), blood=.3, contrast=1.5), lambda m: thicken(m, .85, .92, .82, .97))
variant('armless', dict(color=(.40, .33, .29), blood=.9), dict(color=(.24, .10, .055), blood=.7, contrast=.9),
        lambda m: cutarm(m, 'L', .35, bloodspot()))
# This one has its own movements, see crawler.py
variant('crawler', dict(color=(.40, .19, .15), blood=.9, contrast=1.35, rough=.7), dict(color=(.10, .095, .085), blood=.5),
        lambda m: thicken(m, .82, .95, .92), folder='game/baselynx/model/crawler/')
