"""Makes the level "crossing": geometry, lightmap and the text files.

    LYNX_PROPS=<output of props.py> python3 build.py <kdcompile> <work folder> [--size 2048] [--samples 96] [--nobake]

The lamps of a level are calculated by the graphics card, with shadows. So the lightmap only has
the rest: what the walls reflect, the sky and the glowing signs. Blender calculates it (bake.py).

Every solid polygon has its own part of the lightmap. Details (everything of one "piece" in kit.py)
only have a box around them with a few pixels: every triangle takes the side it looks at.
"""
import argparse
import os
import shutil
import subprocess
import sys
import numpy as np
from PIL import Image
import crossing
from kit import SURFACES, base, material

HERE = os.path.dirname(os.path.abspath(__file__))
GAME = os.path.join(HERE, '../../game/baselynx')
NAME = 'crossing'
HIDDEN = ('clip', 'fence', 'sky')     # no lightmap
AXES = np.array([(1, 0, 0), (-1, 0, 0), (0, 1, 0), (0, -1, 0), (0, 0, 1), (0, 0, -1)], float)


def surface_material(surface): return SURFACES[surface.split('_')[1]] if surface.startswith(('clip_', 'fence_')) else material(surface)


class Atlas:
    """Places rectangles in rows. The pixels at the border are centered on the edges of a polygon,
    so two neighbors have the same light at their common edge"""
    def __init__(self, size):
        self.size, self.parts = size, []    # (pixels wide, pixels high, origin, step to the right, step down, normal)

    def add(self, origin, du, dv, normal, nu, nv):
        self.parts.append((nu, nv, origin, du, dv, normal))
        return len(self.parts)-1

    def pack(self):
        self.pos = [None]*len(self.parts)
        x = y = row = 0
        for i in sorted(range(len(self.parts)), key=lambda i: (-self.parts[i][1], -self.parts[i][0])):
            w, h = self.parts[i][0]+2, self.parts[i][1]+2
            if x+w > self.size: x, y, row = 0, y+row, 0
            if y+h > self.size: return None
            self.pos[i] = (x+1, y+1)
            x += w; row = max(row, h)
        return y+row

    def uv(self, i, a, b):
        """a, b: 0..1 inside of the part"""
        return (self.pos[i][0]+0.5+a*(self.parts[i][0]-1))/self.size, (self.pos[i][1]+0.5+b*(self.parts[i][1]-1))/self.size


def layout(polys, size, density):
    atlas = Atlas(size)
    light = [None]*len(polys)   # (part, [(a, b) of every corner])
    sheets, pieces = {}, {}
    for i, (c, uv, s, piece, sheet) in enumerate(polys):
        if s.startswith(HIDDEN): continue
        if sheet: sheets.setdefault(sheet, []).append(i); continue
        if s.startswith('detail_'): pieces.setdefault(piece if piece else -i-1, []).append(i); continue
        c = np.array(c)
        n = np.cross(c[1]-c[0], c[2]-c[0]); n /= np.linalg.norm(n)
        e = np.roll(c, -1, 0)-c
        u = e[np.argmax((e**2).sum(1))]; u = u/np.linalg.norm(u); v = np.cross(n, u)
        a, b = c @ u, c @ v
        w, h = np.ptp(a), np.ptp(b)
        o = c[0] + u*(a.min()-a[0]) + v*(b.min()-b[0])
        nu, nv = (int(max(2, min(np.ceil(x*density)+1, 500))) for x in (w, h))
        part = atlas.add(o, u*w/(nu-1), v*h/(nv-1), n, nu, nv)
        light[i] = (part, [((x-a.min())/max(w, 1e-6), (y-b.min())/max(h, 1e-6)) for x, y in zip(a, b)])
    for l in sheets.values():   # from above
        p = np.array([q for i in l for q in polys[i][0]])
        lo, hi = p.min(0), p.max(0)
        nu, nv = (int(np.ceil((hi[k]-lo[k])*density*0.8)+1) for k in (0, 2))
        part = atlas.add(np.array([lo[0], np.nan, lo[2]]), np.array([(hi[0]-lo[0])/(nu-1), 0, 0]), np.array([0, 0, (hi[2]-lo[2])/(nv-1)]), np.array([0, 1.0, 0]), nu, nv)
        for i in l: light[i] = (part, [((q[0]-lo[0])/(hi[0]-lo[0]), (q[2]-lo[2])/(hi[2]-lo[2])) for q in polys[i][0]])
    boxes = []
    for l in pieces.values():
        p = np.array([q for i in l for q in polys[i][0]])
        lo, hi = p.min(0)-0.04, p.max(0)+0.04
        sides = {}
        for i in l:
            c = np.array(polys[i][0])
            n = np.cross(c[1]-c[0], c[2]-c[0])
            if not n.any() and len(c) > 3: n = np.cross(c[2]-c[0], c[3]-c[0])
            k = int(np.argmax(AXES @ n))
            a0, a1 = [(1, 2), (2, 0), (0, 1)][k//2]
            if k not in sides:
                size2 = hi-lo
                nu, nv = (int(max(2, min(round(size2[x]/1.3)+1, 9))) for x in (a0, a1))
                o = lo.copy(); o[k//2] = hi[k//2] if k % 2 == 0 else lo[k//2]
                du, dv = np.zeros(3), np.zeros(3); du[a0] = size2[a0]/(nu-1); dv[a1] = size2[a1]/(nv-1)
                sides[k] = atlas.add(o, du, dv, AXES[k], nu, nv)
            light[i] = (sides[k], [((q[a0]-lo[a0])/(hi[a0]-lo[a0]), (q[a1]-lo[a1])/(hi[a1]-lo[a1])) for q in polys[i][0]])
        boxes.append(list(sides.values()))
    return atlas, light, boxes


def texels(atlas, polys, light):
    """Position and normal of every pixel in the lightmap"""
    n = atlas.size
    pos, normal, part = np.full((n, n, 3), np.nan, np.float32), np.zeros((n, n, 3), np.float32), np.full((n, n), -1, np.int32)
    for i, (w, h, o, du, dv, nr) in enumerate(atlas.parts):
        x, y = atlas.pos[i]
        pos[y:y+h, x:x+w] = o + np.arange(w)[None, :, None]*du + np.arange(h)[:, None, None]*dv
        normal[y:y+h, x:x+w] = nr
        part[y:y+h, x:x+w] = i
    return pos, normal, part


def smooth(image, known, pos, normal, part, cell, rounds=1):
    """Averages the light of neighbors in the level, not in the picture, so there are no seams"""
    use = (part >= 0) & np.isfinite(pos[..., 0])
    p, v, k = pos[use].astype(np.float64)/cell, image[use].astype(np.float32), known[use]
    side = np.argmax(normal[use] @ AXES.T.astype(np.float32), 1).astype(np.int64)
    low = p.min(0)-2
    p -= low
    dim = (p.max(0)+3).astype(np.int64)
    i0 = np.floor(p).astype(np.int64); f = (p-i0).astype(np.float32)
    def corners():
        for c in range(8):
            o = np.array([c & 1, c >> 1 & 1, c >> 2 & 1])
            i = i0+o
            yield ((side*dim[0]+i[:, 0])*dim[1]+i[:, 1])*dim[2]+i[:, 2], np.prod(np.where(o, f, 1-f), 1)
    keys = np.unique(np.concatenate([np.unique(key) for key, _ in corners()]))
    for _ in range(rounds):
        total, weight = np.zeros((len(keys), 3)), np.zeros(len(keys))
        for key, w in corners():
            at = np.searchsorted(keys, key); w = w*k
            weight += np.bincount(at, w, len(keys))
            for c in range(3): total[:, c] += np.bincount(at, w*v[:, c], len(keys))
        mean = (total/np.maximum(weight, 1e-9)[:, None]).astype(np.float32)
        out, ws = np.zeros_like(v), np.zeros(len(v), np.float32)
        for key, w in corners():
            at = np.searchsorted(keys, key); w = (w*(weight[at] > 1e-6)).astype(np.float32)
            out += w[:, None]*mean[at]; ws += w
        good = ws > 1e-3
        v[good] = out[good]/ws[good][:, None]; k = k | good
    image, known = image.copy(), known.copy()
    image[use], known[use] = v, k
    return image, known


def finish(work, atlas, boxes, exposure):
    d = np.load(os.path.join(work, 'baked.npz'))
    light, pos, normal, part = d['light'], *(np.load(os.path.join(work, 'texels.npz'))[k] for k in ('pos', 'normal', 'part'))
    known = d['known'] & (part >= 0)
    detail = np.zeros(len(atlas.parts)+1, bool)
    for b in boxes: detail[b] = True
    detail = detail[part]
    # Details: what is inside of a wall gets the light of the rest
    for b in boxes:
        cut = [(slice(atlas.pos[i][1], atlas.pos[i][1]+atlas.parts[i][1]), slice(atlas.pos[i][0], atlas.pos[i][0]+atlas.parts[i][0])) for i in b]
        all_known = [light[c][known[c]] for c in cut]
        rest = np.concatenate(all_known) if sum(map(len, all_known)) else np.zeros((1, 3), np.float32)
        for c, k in zip(cut, all_known):
            light[c][~known[c]] = k.mean(0) if len(k) else rest.mean(0)*0.7
    solid = (part >= 0) & ~detail
    s, k = smooth(light, known & solid, pos, normal, np.where(solid, part, -1), 0.75, 2)
    light[solid] = s[solid]
    left = solid & ~k
    if left.any(): light[left] = light[solid & k].mean(0)*0.5
    print('without light: %i pixels' % left.sum())
    # The border around every part, the filter of the texture reads it
    filled = part >= 0
    for _ in range(2):
        for axis, step in ((0, 1), (0, -1), (1, 1), (1, -1)):
            f2, l2 = np.roll(filled, step, axis), np.roll(light, step, axis)
            new = f2 & ~filled
            light[new] = l2[new]; filled = filled | new
    x = 1-np.exp(-light*exposure)
    x = np.clip(x, 0, 1)**(1/1.7)
    grey = x.mean(2, keepdims=True)
    x = np.clip(grey + (x-grey)*0.85, 0, 1)
    x = 0.035 + 0.965*x
    print('lightmap: mean', (x[solid].mean(0)*255).round(), 'percentiles 5 50 95:', (np.percentile(x[solid].mean(1), (5, 50, 95))*255).round())
    Image.fromarray((x[::-1]*255+0.5).astype(np.uint8)).save(os.path.join(GAME, 'level', NAME, 'lightmap.jpg'), quality=92, subsampling=0)


def main():
    a = argparse.ArgumentParser()
    a.add_argument('kdcompile'); a.add_argument('work')
    a.add_argument('--size', type=int, default=2048); a.add_argument('--samples', type=int, default=96)
    a.add_argument('--exposure', type=float, default=1.0); a.add_argument('--threads', type=int, default=12)
    a.add_argument('--nobake', action='store_true', help='keep the light of the last time')
    a = a.parse_args()
    out = os.path.join(GAME, 'level', NAME)
    os.makedirs(out, exist_ok=True); os.makedirs(a.work, exist_ok=True)
    m = crossing.make()
    polys = [p for p in m.polys]
    # As many pixels as possible
    lo, hi = 0.5, 12.0
    for _ in range(7):
        mid = (lo+hi)/2
        atlas, light, boxes = layout(polys, a.size, mid)
        if atlas.pack(): lo = mid
        else: hi = mid
    atlas, light, boxes = layout(polys, a.size, lo); atlas.pack()
    print('%i polygons, %.2f pixels per unit, %i parts' % (len(polys), lo, len(atlas.parts)))

    # Level compiler
    verts, index, vt, vl, faces = [], {}, [], [], {}
    tri, tuv, tsurf, solid = [], [], [], []
    surfaces = sorted({p[2] for p in polys})
    for i, (c, uv, s, _, _) in enumerate(polys):
        lm = [atlas.uv(light[i][0], *q) for q in light[i][1]] if light[i] else [(0, 0)]*len(c)
        ids, first = [], len(vt)
        for q in c:
            key = tuple(round(x, 4) for x in q)
            if key not in index: index[key] = len(verts); verts.append(key)
            ids.append(index[key])
        vt += uv; vl += lm
        for k in range(1, len(c)-1):
            t = (0, k, k+1)
            if len({ids[j] for j in t}) < 3: continue
            e = np.array([verts[ids[j]] for j in t])
            if np.linalg.norm(np.cross(e[1]-e[0], e[2]-e[0])) < 1e-7: continue
            faces.setdefault(s, []).append([(ids[j]+1, first+j+1) for j in t])
            if not s.startswith(HIDDEN):
                tri.append(e); tuv.append([lm[j] for j in t]); tsurf.append(surfaces.index(s)); solid.append(not s.startswith('detail_'))
    with open(os.path.join(a.work, NAME+'.obj'), 'w') as f, open(os.path.join(a.work, 'lightmap.obj'), 'w') as g:
        f.writelines('v %.4f %.4f %.4f\n' % v for v in verts)
        f.writelines('vt %.5f %.5f\n' % (u, v) for u, v in vt)
        g.writelines('vt %.6f %.6f\n' % t for t in vl)
        f.writelines('spawn %.2f %.2f %.2f\n' % p for p in m.spawns)
        for s in surfaces:
            if s in faces:
                f.write('usemtl %s\n' % s)
                f.writelines('f %i/%i/1 %i/%i/1 %i/%i/1\n' % sum(t, ()) for t in faces[s])
    print('%i triangles, %i of them solid' % (sum(map(len, faces.values())), sum(solid)))
    with open(os.path.join(out, 'materials.txt'), 'w') as f:
        f.write('# texture in the level, material (folder in baselynx/material), scale, brightness of lamps (optional)\n# Made by tools/level/build.py\n')
        for s in surfaces:
            x = surface_material(s)
            f.write(' '.join([s, x[0], '1'] + ([str(x[2])] if len(x) > 2 else [])) + '\n')
    with open(os.path.join(out, 'lights.txt'), 'w') as f:
        f.write('\n'.join(['# Made by tools/level/build.py'] + crossing.SETTINGS) + '\n')
        f.writelines('light %.2f %.2f %.2f %.1f %.2f %.2f %.2f\n' % (*p, r, *c) for p, r, c in m.lights)
    with open(os.path.join(out, 'ladders.txt'), 'w') as f:
        f.writelines('ladder %.2f %.2f %.2f %.2f %.2f %.2f %i %i\n' % (*p, *q, *d) for p, q, d in m.ladders)
    subprocess.run([os.path.abspath(a.kdcompile), NAME+'.obj', os.path.join(os.path.abspath(out), NAME+'.lbsp')], cwd=a.work, check=True, stderr=subprocess.DEVNULL, stdout=subprocess.DEVNULL)

    # Light
    if not a.nobake:
        pos, normal, part = texels(atlas, polys, light)
        for i, (w, h, o, du, dv, nr) in enumerate(atlas.parts):
            if np.isnan(o[1]): # the sheet: its height is in the level
                x, y = atlas.pos[i]
                for v in range(h):
                    for u in range(w): pos[y+v, x+u, 1] = crossing.ground(pos[y+v, x+u, 0], pos[y+v, x+u, 2])
        np.savez(os.path.join(a.work, 'texels.npz'), pos=pos, normal=normal, part=part)
        color = []
        for s in surfaces:
            x = surface_material(s)
            c = (np.asarray(Image.open(os.path.join(GAME, 'material', x[0], 'color.jpg')).resize((32, 32), Image.BOX), float)/255).mean((0, 1)) if not s.startswith(HIDDEN) else np.zeros(3)
            color.append([*(c**1.3), x[2] if len(x) > 2 else 0])
        isbox = np.zeros(len(atlas.parts), bool)
        for b in boxes: isbox[b] = True
        quads, quv = [], []
        for i in np.nonzero(isbox)[0]:
            w, h, o, du, dv, nr = atlas.parts[i]
            quads.append([o-(du+dv)/2, o+du*(w-0.5)-dv/2, o+du*(w-0.5)+dv*(h-0.5), o-du/2+dv*(h-0.5)])
            x, y = atlas.pos[i]
            quv.append([(x/a.size, y/a.size), ((x+w)/a.size, y/a.size), ((x+w)/a.size, (y+h)/a.size), (x/a.size, (y+h)/a.size)])
            if np.dot(np.cross(du, dv), nr) < 0: quads[-1].reverse(); quv[-1].reverse()
        np.savez(os.path.join(a.work, 'scene.npz'), tri=np.array(tri, np.float32), uv=np.array(tuv, np.float32), surface=np.array(tsurf), solid=np.array(solid), color=np.array(color),
                 quads=np.array(quads, np.float32), quv=np.array(quv, np.float32), lights=np.array([[*p, r, *c] for p, r, c in m.lights]), size=a.size)
        subprocess.run(['blender', '-b', '--factory-startup', '-t', str(a.threads), '-P', os.path.join(HERE, 'bake.py'), '--', a.work, str(a.samples)], check=True, stdout=open(os.path.join(a.work, 'bake.log'), 'w'), stderr=subprocess.STDOUT)
    finish(a.work, atlas, boxes, a.exposure)


main()
