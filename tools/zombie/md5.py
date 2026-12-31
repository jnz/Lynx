"""Reads and writes MD5 meshes, for the scripts of the zombies"""
import re
import numpy as np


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
