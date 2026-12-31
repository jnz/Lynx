#!/usr/bin/env python3
"""Makes more zombies from model/zombie/zombie.md5mesh: other bodies and textures.
All of them share the skeleton and the animations. First: unwrap.py, textures.py

usage (in the main folder): python3 tools/zombie/variants.py
Needs numpy and Pillow.
"""
import os
import numpy as np
from PIL import Image
from md5 import Model

DIR = 'game/baselynx/model/zombie/'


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


def bloodspot():
    """Texture coordinate in the middle of a lot of flesh"""
    x = np.asarray(Image.open(DIR + 'body.jpg').convert('RGB').resize((64, 64), Image.BOX), float)
    y, x = np.unravel_index((x[..., 0] - 2*x[..., 1]).argmax(), (64, 64))
    return (x + .5)/64, (y + .5)/64


def variant(name, textures, shape=None, folder=DIR):
    os.makedirs(folder, exist_ok=True)
    model = Model(DIR + 'zombie.md5mesh')
    if shape:
        shape(model)
    for m in model.meshes:
        m['shader'] = textures + m['shader']
    model.save(folder + name + '.md5mesh')
    print(name, sum(len(m['tris']) for m in model.meshes), 'triangles')


# The shader gives every zombie its own colors, so some of them share the textures
variant('pale', 'pale_', lambda m: thicken(m, 1.0, 1.05, 1.05))
variant('fat', 'pale_', lambda m: thicken(m, 1.75, 1.25, 1.28, 1.08))
variant('burnt', 'burnt_', lambda m: thicken(m, .85, .92, .82, .97))
variant('armless', '', lambda m: cutarm(m, 'L', .35, bloodspot()))
# This one has its own movements, see crawler.py
variant('crawler', 'crawler_', lambda m: thicken(m, .82, .95, .92), folder='game/baselynx/model/crawler/')
