"""An old car with four doors, 4.5 m long. The front is at +x. Its texture (materials.py) has the sides
in the lower half, everything that is seen from above in the upper half, and the lamps between them."""
import math

LENGTH, TOP = 10.4, 4.2     # of the texture, in units
AXLES, RADIUS, ARCH = (-3.05, 3.05), 0.72, 0.93
WIDTH = [(-5.2, 1.5), (-5.08, 1.68), (-4.8, 1.83), (-4.0, 1.93), (-2.0, 1.97), (1.5, 1.97), (3.6, 1.92), (4.6, 1.82), (4.95, 1.68), (5.1, 1.5)]
SHOULDER = [(-5.2, 1.93), (-5.08, 2.04), (-4.6, 2.13), (-3.0, 2.18), (1.8, 2.10), (3.6, 2.0), (4.6, 1.88), (4.95, 1.78), (5.1, 1.66)]


def curve(points, x):
    for (a, p), (b, q) in zip(points, points[1:]):
        if x <= b: return p + (q-p)*max(0.0, (x-a)/(b-a))
    return points[-1][1]


def side_uv(x, y): return (x+LENGTH/2)/LENGTH, 0.02 + (y-0.35)/2.35*0.40
def top_uv(x, z): return (x+LENGTH/2)/LENGTH, 0.5 + (z+TOP/2)/TOP*0.48


def section(x, low):
    """One side of the body from the bottom to the middle of the hood: (point, texture)"""
    w, h = curve(WIDTH, x), curve(SHOULDER, x)
    out = []
    for t in (0, 0.25, 0.5, 0.72, 0.9, 1):
        y = low + (h-low)*t
        z = w - (0.13*((y-1.35)/0.85)**2 if y < 1.35 else 0.11*((y-1.35)/0.75)**2)
        out.append(((x, y, z), side_uv(x, y)))
    z = out[-1][0][2]
    out.append(((x, h+0.06, z-0.08), side_uv(x, h+0.09)))
    out += [((x, h+a, z*b), top_uv(x, z*b)) for a, b in ((0.09, 0.90), (0.13, 0.5), (0.145, 0.0))]
    return out


def revolve(m, profile, surface, sides=16):
    """Around the z axis, from the edge to the middle"""
    for (r0, z0), (r1, z1) in zip(profile, profile[1:]):
        for k in range(sides):
            a, b = 2*math.pi*k/sides, 2*math.pi*(k+1)/sides
            p = [(r0*math.cos(a), r0*math.sin(a), z0), (r0*math.cos(b), r0*math.sin(b), z0), (r1*math.cos(b), r1*math.sin(b), z1), (r1*math.cos(a), r1*math.sin(a), z1)]
            uv = [(0.5+q[0]*0.4, 0.5+q[1]*0.4) for q in p]
            if r1 < 1e-6: p, uv = p[:3], uv[:3]
            m.poly(p, surface, uv)


def build(m, paint, burnt):
    paint, glass = 'detail_car'+('burnt' if burnt else paint), 'detail_black' if burnt else 'detail_carglass'
    def flip(points): return [(x, y, -z) for x, y, z in points]
    def both(points, surface, uv=None):
        m.poly(points, surface, uv)
        m.poly(flip(points)[::-1], surface, uv[::-1] if uv else None)

    # Body: sections along the car. Around the wheels, they start at the arch
    stations = [(x, 0.72) for x in (-5.2,)] + [(x, 0.5) for x in (-5.08, -4.8, -4.4)]
    for i, a in enumerate(AXLES):
        stations.append((a-ARCH, 0.5))
        stations += [(a-ARCH*math.cos(math.pi*k/10), RADIUS+ARCH*math.sin(math.pi*k/10)) for k in range(11)]
        stations.append((a+ARCH, 0.5))
        if i == 0: stations += [(x, 0.5) for x in (-1.2, -0.3, 0.6, 1.5)]
    stations += [(4.3, 0.5), (4.6, 0.5), (4.95, 0.5), (5.1, 0.72)]
    rings = [section(*s) for s in stations]
    for r, q in zip(rings, rings[1:]):
        for j in range(len(r)-1):
            c = [r[j], q[j], q[j+1], r[j+1]]
            both([p for p, _ in c], paint, [t for _, t in c])
    for ring, front in ((rings[0], False), (rings[-1], True)):     # the ends
        for (a, _), (b, _) in zip(ring, ring[1:]):
            c = [a, (a[0], a[1], -a[2]), (b[0], b[1], -b[2]), b]
            if not front: c = c[::-1]
            m.poly(c, paint, [side_uv(0.35+0.5*p[2], p[1]) for p in c])
    m.rect((-5.0, 0.52, -1.6), (10.0, 0, 0), (0, 0, 3.2), 'detail_black')
    for a in AXLES:     # inside of the arches
        edge = [section(a-ARCH*math.cos(math.pi*k/10), RADIUS+ARCH*math.sin(math.pi*k/10))[0][0] for k in range(11)]
        for p, q in zip(edge, edge[1:]):
            both([(p[0], p[1], 1.0), (q[0], q[1], 1.0), q, p], 'detail_black')
            both([(p[0], 0.5, 1.02), (q[0], 0.5, 1.02), (q[0], q[1], 1.02), (p[0], p[1], 1.02)], 'detail_black')
        for s in (1, -1): m.tube([(x, y, s*(z+0.01)) for x, y, z in edge], 0.045, paint if burnt else 'detail_black', 4)

    # Cabin: five faces, the edges between them are rounded
    y0, y1, w0, w1 = 2.02, 3.2, 1.80, 1.36
    p = {(i, s): (x, y, s*w) for i, (x, y, w) in enumerate(((-3.3, y0, w0), (1.98, y0, w0), (0.5, y1, w1), (-2.05, y1, w1))) for s in (1, -1)}
    add = lambda a, b, f=1.0: tuple(u+v*f for u, v in zip(a, b))
    sub = lambda a, b: tuple(u-v for u, v in zip(a, b))
    unit = lambda a: tuple(u/math.sqrt(sum(v*v for v in a)) for u in a)
    def face(keys, bevel=0.10):
        c = [p[k] for k in keys]
        return {k: add(add(c[i], unit(sub(c[(i+1) % 4], c[i])), bevel), unit(sub(c[i-1], c[i])), bevel) for i, k in enumerate(keys)}
    right, left = [(0, 1), (1, 1), (2, 1), (3, 1)], [(1, -1), (0, -1), (3, -1), (2, -1)]
    front, back, roof = [(1, 1), (1, -1), (2, -1), (2, 1)], [(0, -1), (0, 1), (3, 1), (3, -1)], [(3, 1), (2, 1), (2, -1), (3, -1)]
    faces = {n: face(k) for n, k in (('r', right), ('l', left), ('f', front), ('b', back), ('t', roof))}
    def draw(c): m.poly(c, paint, [top_uv(q[0], q[2]) for q in c])
    for name, keys in (('r', right), ('l', left), ('f', front), ('b', back)): draw([faces[name][k] for k in keys])
    top = [faces['t'][k] for k in roof]
    middle = (-0.78, y1+0.07, 0.0)
    for i in range(4): draw([top[i], top[(i+1) % 4], middle])
    for a, b, k, l in (('r', 't', (2, 1), (3, 1)), ('t', 'l', (2, -1), (3, -1)), ('f', 'r', (2, 1), (1, 1)), ('l', 'f', (2, -1), (1, -1)),
                       ('r', 'b', (3, 1), (0, 1)), ('b', 'l', (3, -1), (0, -1)), ('f', 't', (2, -1), (2, 1)), ('t', 'b', (3, -1), (3, 1))):
        c = [faces[a][k], faces[b][k], faces[b][l], faces[a][l]]
        n = [u for u in ((c[1][1]-c[0][1])*(c[2][2]-c[0][2])-(c[1][2]-c[0][2])*(c[2][1]-c[0][1]), (c[1][2]-c[0][2])*(c[2][0]-c[0][0])-(c[1][0]-c[0][0])*(c[2][2]-c[0][2]),
                         (c[1][0]-c[0][0])*(c[2][1]-c[0][1])-(c[1][1]-c[0][1])*(c[2][0]-c[0][0]))]
        outside = sub(c[0], (-0.7, 2.5, 0.0))
        draw(c if sum(u*v for u, v in zip(n, outside)) > 0 else c[::-1])
    for k, f in (((2, 1), 'rft'), ((2, -1), 'flt'), ((3, 1), 'brt'), ((3, -1), 'lbt')): draw([faces[n][k] for n in f])
    # Glass with a black rubber frame
    def window(name, keys, s0, s1, t0, t1, lean0=0.0, lean1=0.0):
        a, b, c, d = (faces[name][k] for k in keys)
        u, v = sub(b, a), sub(d, a)
        n = unit((u[1]*v[2]-u[2]*v[1], u[2]*v[0]-u[0]*v[2], u[0]*v[1]-u[1]*v[0]))
        def at(s, t, out):
            lo, hi = add(a, sub(b, a), s), add(d, sub(c, d), s)
            return add(add(lo, sub(hi, lo), t), n, out)
        for g, out, surface in ((0.0, 0.012, 'detail_black'), (0.045, 0.022, glass)):
            k = g*math.sqrt(sum(q*q for q in v))/math.sqrt(sum(q*q for q in u)) # the same width on all sides
            m.poly([at(s0+k+lean0, t0+g, out), at(s1-k+lean1, t0+g, out), at(s1-k, t1-g, out), at(s0+k, t1-g, out)], surface, [(0, 0), (1, 0), (1, 1), (0, 1)])
    for name, keys, turn in (('r', right, False), ('l', left, True)):
        for s0, s1, l0, l1 in ((0.10, 0.50, 0.05, 0.0), (0.545, 0.93, 0.0, 0.0)):
            if turn: s0, s1, l0, l1 = 1-s1, 1-s0, -l1, -l0
            window(name, keys, s0, s1, 0.20, 0.93, l0, l1)
    window('f', front, 0.05, 0.95, 0.14, 0.94); window('b', back, 0.07, 0.93, 0.20, 0.92)

    # Lamps, grille, number plates: between the two halves of the texture
    def plate(x, z0, z1, y0, y1, u0, u1, front):
        c = [(x, y0, z1), (x, y0, z0), (x, y1, z0), (x, y1, z1)] if front else [(x, y0, z0), (x, y0, z1), (x, y1, z1), (x, y1, z0)]
        m.poly(c, paint, [(u0, 0.432), (u1, 0.432), (u1, 0.488), (u0, 0.488)])
    for s in (1, -1):
        plate(5.115, min(s*0.84, s*1.42), max(s*0.84, s*1.42), 1.14, 1.56, 0.005, 0.195, True)
        plate(-5.215, min(s*0.86, s*1.44), max(s*0.86, s*1.44), 1.36, 1.78, 0.205, 0.395, False)
    plate(5.118, -0.80, 0.80, 1.18, 1.53, 0.605, 0.995, True)
    # Every car has its own number, there are 2 x 8 in the picture
    m.cars = getattr(m, 'cars', -1) + 1
    u, v = (m.cars % 2)/2, (m.cars//2 % 8)/8
    for x, turn, low in ((-5.222, False, 1.38), (5.30, True, 0.73)):
        c = [(x, low, -0.58), (x, low, 0.58), (x, low+0.27, 0.58), (x, low+0.27, -0.58)]
        if turn: c = [(x, y, -z) for x, y, z in c]
        m.poly(c, 'detail_numberplate', [(u, v), (u+0.5, v), (u+0.5, v+0.125), (u, v+0.125)])
    # Bumpers, mirrors, handles
    for s in (1, -1):
        e = 5.1 if s > 0 else 5.2
        m.tube([(s*(e-0.75), 0.86, -1.94), (s*(e-0.15), 0.86, -1.80), (s*(e+0.12), 0.86, -1.35), (s*(e+0.17), 0.86, 0), (s*(e+0.12), 0.86, 1.35), (s*(e-0.15), 0.86, 1.80), (s*(e-0.75), 0.86, 1.94)], 0.17, 'detail_rust' if burnt else 'detail_black', 6, True)
        for x in (-0.50, -2.12): m.box((x-0.16, 1.80, s*1.95-0.05), (x+0.16, 1.88, s*1.95+0.05), 'detail_black')
        if not burnt: m.box((1.18, 2.22, s*1.95-0.16), (1.36, 2.46, s*1.95+0.16), 'detail_black')
    # Wheels. Without tires after a fire
    for a in AXLES:
        for s in (1, -1):
            m.push((a, RADIUS, 1.69*s), 0 if s > 0 else 180)
            if not burnt: revolve(m, [(0.40, -0.22), (0.64, -0.22), (0.72, -0.12), (0.72, 0.12), (0.65, 0.21), (0.47, 0.23)], 'detail_black')
            revolve(m, [(0.48, -0.1), (0.48, 0.22), (0.44, 0.13), (0.24, 0.10), (0.17, 0.17), (0.0, 0.18)], 'detail_rust' if burnt else 'detail_hubcap', 14)
            m.pop()
