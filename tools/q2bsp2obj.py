#!/usr/bin/env python3
"""Converts a Quake 2 level (.bsp) to the files that are used by kdcompile.

usage: q2bsp2obj.py level.bsp texturefolder outputfolder [scale]

texturefolder: contains the original textures (.wal) with the names as in the
level, "/" can also be "_". Only the size of the textures is used.

Written to the output folder: level.obj, lightmap.obj, lightmap.jpg, lights.txt,
ladders.txt and textures.txt (all textures, for materials.txt; _lit = this is a
lamp). Then run kdcompile in this folder:
> kdcompile level.obj level.lbsp

Needs Pillow (python-pillow).
"""
import math, os, struct, sys
from PIL import Image

LUMPS = 'entities planes vertices vis nodes texinfo faces lighting leafs leaffaces ' \
        'leafbrushes edges surfedges models brushes brushsides'.split()
CONTENTS_SOLID, CONTENTS_LADDER = 0x1, 0x20000000
SURF_LIGHT, SURF_SKY, SURF_NODRAW = 0x1, 0x4, 0x80
LUXEL = 2          # pixels per light value in the lightmap
BORDER = 2         # pixels around every face
LAMP_MIN = 100     # brightness of a surface that is a lamp
LIGHT_SCALE = 2.0  # Quake 2 is showing the light brighter than it is stored
LIGHT_RADIUS = 2.0 # radius of a lamp with the brightness 1 in Quake units
LIGHT_MIN = 26     # no completely black corners


def texture_size(folder, name):
    for path in (name + '.wal', name.replace('/', '_') + '.wal'):
        path = os.path.join(folder, path)
        if os.path.exists(path):
            with open(path, 'rb') as f:
                return struct.unpack('<2I', f.read(40)[32:40])
    print('Texture not found, using 64x64:', name)
    return 64, 64


def entities(text):
    ent = None
    for line in text.split('\n'):
        line = line.strip()
        if line == '{':
            ent = {}
        elif line == '}' and ent is not None:
            yield ent
        elif line.startswith('"') and ent is not None:
            parts = line.split('"')
            ent[parts[1]] = parts[3]


def pack(sizes):
    """Shelf packing. Returns the size of the square and the positions."""
    order = sorted(range(len(sizes)), key=lambda i: (-sizes[i][1], -sizes[i][0]))
    size = 256
    while True:
        x = y = row = 0
        pos = [None]*len(sizes)
        for i in order:
            w, h = sizes[i]
            if x + w > size:
                x, y, row = 0, y + row, 0
            if x + w > size or y + h > size:
                break
            pos[i] = (x, y)
            x += w
            row = max(row, h)
        else:
            return size, pos
        size *= 2


def find_lights(ents, faces, scale):
    """Returns (position, radius, color): the lights and the bright surfaces."""
    def convert(p):
        return (p[0]*scale, p[2]*scale, -p[1]*scale)
    lights = []
    for ent in ents:
        if ent.get('classname') == 'light' and 'origin' in ent:
            color = [float(c) for c in ent.get('_color', '1 0.82 0.6').split()]
            top = max(max(color), 0.01)
            lights.append((convert([float(x) for x in ent['origin'].split()]),
                           min(float(ent.get('light', 300))*scale*LIGHT_RADIUS, 45.0), [c/top for c in color]))
    for name, points, normal in faces:
        size = max(math.dist(points[0], p) for p in points)
        center = [sum(p[k] for p in points)/len(points) + normal[k]*10 for k in range(3)]
        lights.append((convert(center), min(max(size*scale*3.0, 14.0), 30.0), [0.65, 0.52, 0.36]))
    # Many of them are very close to each other
    result = []
    for light in sorted(lights, key=lambda l: -l[1]):
        if all(math.dist(light[0], r[0]) > 0.35*r[1] for r in result):
            result.append(light)
    return result


def find_ladders(lump, scale):
    """(min, max, direction). Every rung is a brush, so join what is touching."""
    planes = list(struct.iter_unpack('<4fi', lump['planes']))
    sides = list(struct.iter_unpack('<Hh', lump['brushsides']))
    boxes, solid = [], []
    for first, count, contents in struct.iter_unpack('<3i', lump['brushes']):
        if not contents & CONTENTS_LADDER:
            if contents & CONTENTS_SOLID:
                solid.append([planes[p][:4] for p, _ in sides[first:first + count]])
            continue
        box = [[-1e9]*3, [1e9]*3]
        for plane, _ in sides[first:first + count]:
            p = planes[plane]
            for k in range(3):
                if p[k] > 0.999: box[1][k] = min(box[1][k], p[3])
                if p[k] < -0.999: box[0][k] = max(box[0][k], -p[3])
        i = 0
        while i < len(boxes):
            gap = 1 # Quake units
            if all(box[0][k] <= boxes[i][1][k] + gap and box[1][k] >= boxes[i][0][k] - gap for k in range(3)):
                other = boxes.pop(i)
                box = [[min(a, b) for a, b in zip(box[0], other[0])], [max(a, b) for a, b in zip(box[1], other[1])]]
                i = 0 # it is larger now
            else:
                i += 1
        boxes.append(box)
    result = []
    for a, b in boxes:
        # The thin axis. How much of both sides is blocked by a wall?
        axis = 0 if b[0] - a[0] < b[1] - a[1] else 1
        blocked = []
        for side in (1, -1):
            point = [(a[k] + b[k])/2 for k in range(3)]
            point[axis] += side*((b[axis] - a[axis])/2 + 12)
            count = 0
            for i in range(16):
                point[2] = a[2] + (b[2] - a[2])*(i + 0.5)/16
                count += any(all(sum(p[k]*point[k] for k in range(3)) < p[3] for p in planes) for planes in solid)
            blocked.append(count)
        for i, side in enumerate((1, -1)):
            if blocked[i] < 8: # the wall is behind the ladder
                x, y = (-side, 0) if axis == 0 else (0, -side)
                result.append(((a[0]*scale, a[2]*scale, -b[1]*scale), (b[0]*scale, b[2]*scale, -a[1]*scale), (x, -y)))
    return result


def main():
    if len(sys.argv) < 4:
        sys.exit(__doc__)
    with open(sys.argv[1], 'rb') as f:
        data = f.read()
    texfolder, out = sys.argv[2], sys.argv[3]
    scale = float(sys.argv[4]) if len(sys.argv) > 4 else 1.0/11.0
    if data[:4] != b'IBSP' or struct.unpack('<i', data[4:8])[0] != 38:
        sys.exit('Not a Quake 2 level')
    lump = {}
    for i, name in enumerate(LUMPS):
        offset, length = struct.unpack('<2i', data[8 + i*8:16 + i*8])
        lump[name] = data[offset:offset + length]

    vertices = list(struct.iter_unpack('<3f', lump['vertices']))
    edges = list(struct.iter_unpack('<2H', lump['edges']))
    surfedges = [e[0] for e in struct.iter_unpack('<i', lump['surfedges'])]
    texinfo = list(struct.iter_unpack('<8f2i32si', lump['texinfo']))
    light = lump['lighting']
    # only the first model, the others are doors, lifts, ...
    firstface, numfaces = struct.unpack('<2i', lump['models'][40:48])

    planes = list(struct.iter_unpack('<4fi', lump['planes']))
    faces, sizes, texsize, lamps = [], [], {}, []
    allfaces = list(struct.iter_unpack('<Hhihh4Bi', lump['faces']))
    for f in allfaces[firstface:firstface + numfaces]:
        info = texinfo[f[4]]
        flags, name = info[8], info[10].split(b'\0')[0].decode('latin1')
        if flags & SURF_NODRAW and not flags & SURF_SKY:
            continue
        points = []
        for e in surfedges[f[2]:f[2] + f[3]]:
            points.append(vertices[edges[e][0] if e >= 0 else edges[-e][1]])
        if name not in texsize:
            texsize[name] = texture_size(texfolder, name)
        if flags & SURF_LIGHT and not flags & SURF_SKY and info[9] >= LAMP_MIN:
            n = planes[f[0]][:3]
            lamps.append((name, points, [-c for c in n] if f[1] else n))
        s = [sum(p[k]*info[k] for k in range(3)) + info[3] for p in points]
        t = [sum(p[k]*info[4 + k] for k in range(3)) + info[7] for p in points]
        smin, tmin = math.floor(min(s)/16), math.floor(min(t)/16)
        w = math.ceil(max(s)/16) - smin + 1
        h = math.ceil(max(t)/16) - tmin + 1
        offset = f[9]
        if offset < 0 or flags & SURF_SKY or offset + w*h*3 > len(light):
            offset, w, h = -1, 1, 1
        faces.append((name, points, s, t, smin, tmin, w, h, offset, flags))
        sizes.append((w*LUXEL + 2*BORDER, h*LUXEL + 2*BORDER))

    atlas, pos = pack(sizes)
    lightmap = Image.new('RGB', (atlas, atlas))
    obj, lm, count = [], [], 0
    index, materials = {}, {}
    vlines = []
    for face, (px, py) in zip(faces, pos):
        name, points, s, t, smin, tmin, w, h, offset, flags = face
        if offset >= 0:
            raw = bytes(min(255, int(max(LIGHT_MIN, b*LIGHT_SCALE))) for b in light[offset:offset + w*h*3])
        else:
            raw = b'\xff'*3 if flags & SURF_SKY else bytes([LIGHT_MIN])*3
        img = Image.frombytes('RGB', (w, h), raw)
        # the border repeats the outer light values
        big = Image.new('RGB', (w + 2, h + 2))
        src, dst = img.load(), big.load()
        for y in range(h + 2):
            for x in range(w + 2):
                dst[x, y] = src[min(max(x - 1, 0), w - 1), min(max(y - 1, 0), h - 1)]
        big = big.resize(((w + 2)*LUXEL, (h + 2)*LUXEL), Image.BILINEAR)
        cut = LUXEL - BORDER
        big = big.crop((cut, cut, cut + w*LUXEL + 2*BORDER, cut + h*LUXEL + 2*BORDER))
        lightmap.paste(big, (px, py))

        mtl = name.replace('/', '_')
        if flags & SURF_LIGHT and not flags & SURF_SKY: # same texture, but this one is a lamp
            mtl += '_lit'
        materials[mtl] = texsize[name]
        obj.append('usemtl ' + mtl)
        tw, th = texsize[name]
        ids = []
        for p, ps, pt in zip(points, s, t):
            if p not in index:
                index[p] = len(index) + 1
                # Quake: z is pointing up, Lynx: y is pointing up
                vlines.append('v %.5f %.5f %.5f' % (p[0]*scale, p[2]*scale, -p[1]*scale))
            u, v = px + BORDER + LUXEL/2, py + BORDER + LUXEL/2
            if offset >= 0:
                u += (ps/16 - smin)*LUXEL
                v += (pt/16 - tmin)*LUXEL
            count += 1
            ids.append((index[p], count))
            obj.append('vt %.6f %.6f' % (ps/tw, -pt/th))
            lm.append('vt %.6f %.6f' % (u/atlas, 1.0 - v/atlas))
        for i in range(1, len(ids) - 1): # Quake faces are clockwise
            obj.append('f ' + ' '.join('%i/%i/1' % ids[k] for k in (0, i + 1, i)))

    spawns = []
    for ent in entities(lump['entities'].decode('latin1')):
        if ent.get('classname') in ('info_player_start', 'info_player_deathmatch') and 'origin' in ent:
            o = [float(x) for x in ent['origin'].split()]
            # The feet are 24 units below the origin, the radius of a player is 2.0
            spawns.append('spawn %.3f %.3f %.3f' % (o[0]*scale, (o[2] - 24)*scale + 2.1, -o[1]*scale))

    lights = find_lights(entities(lump['entities'].decode('latin1')), lamps, scale)

    os.makedirs(out, exist_ok=True)
    with open(os.path.join(out, 'lights.txt'), 'w') as f:
        f.write('ambient 0.7\nfog 0.012 0.05 0.06 0.08\n')
        for pos, radius, color in lights:
            f.write('light %.2f %.2f %.2f %.1f %.2f %.2f %.2f\n' % (*pos, radius, *color))
    ladders = find_ladders(lump, scale)
    with open(os.path.join(out, 'ladders.txt'), 'w') as f:
        for low, high, direction in ladders:
            f.write('ladder %.3f %.3f %.3f %.3f %.3f %.3f %i %i\n' % (*low, *high, *direction))
    with open(os.path.join(out, 'level.obj'), 'w') as f:
        f.write('\n'.join(vlines + spawns + ['vn 0 1 0'] + obj) + '\n')
    with open(os.path.join(out, 'lightmap.obj'), 'w') as f:
        f.write('\n'.join(lm) + '\n')
    lightmap.save(os.path.join(out, 'lightmap.jpg'), quality=95, subsampling=0)
    with open(os.path.join(out, 'textures.txt'), 'w') as f:
        for name in sorted(materials):
            f.write('%s %ix%i\n' % ((name,) + materials[name]))
    print('%i faces, %i vertices, %i spawn points, %i lights, %i ladders, lightmap %ix%i' %
          (len(faces), len(index), len(spawns), len(lights), len(ladders), atlas, atlas))


if __name__ == '__main__':
    main()
