"""Construction kit for levels: walls with windows, stairs, lamps, cars...

The unit is the one of the game: 2.3 units are one meter, y is up. Nothing in here needs
Blender. The name of a surface says what it is good for, see README.markdown:
"brick" is solid, "detail_brick" is only visible, "clip" is only solid.
"""
import math
import os
import random
import numpy as np
import cars

# surface: material in baselynx/material, size of one picture in units, brightness of a lamp
SURFACES = {
    'asphalt': ('asphalt_02', 14), 'pavement': ('concrete_pavement', 9), 'kerb': ('dirty_concrete', 7),
    'concrete': ('dirty_concrete', 11), 'cracked': ('cracked_concrete_wall', 10), 'plaster': ('damaged_plaster', 11),
    'brick': ('red_brick_03', 5), 'block': ('concrete_block_wall', 9), 'stone': ('marble_01', 9),
    'tiles': ('Tiles141', 7), 'walltiles': ('Bricks108A', 5), 'planks': ('brown_planks_03', 6),
    'crate': ('city_crate', 1), 'rust': ('Rust004', 7), 'metal': ('metal_plate_02', 8), 'plate': ('metal_plate', 5),
    'grate': ('city_grate', 4), 'vent': ('city_vent', 1), 'sky': ('city_sky', 1),
    'lamp': ('city_lamp', 1, 2.0), 'coldlamp': ('city_lamp_cold', 1, 1.8),
    'pane': ('city_window_pane', 1), 'panelit': ('city_window_curtain', 1, 0.7), 'panecold': ('city_window_tv', 1, 0.55),
    'paint': ('city_roadpaint', 4), 'shutter': ('city_shutter_metal', 4), 'black': ('city_black', 4),
    'redmetal': ('city_metal_red', 8), 'bluemetal': ('city_metal_blue', 8), 'whitemetal': ('city_metal_white', 8),
    'greenmetal': ('city_metal_green', 8), 'neonred': ('city_lamp_red', 1, 1.6), 'neonteal': ('city_lamp_teal', 1, 1.5),
    'amber': ('city_lamp_amber', 1, 1.5), 'posters': ('city_posters', 1), 'containerred': ('city_container_metal_red', 5),
    'containerblue': ('city_container_metal_blue', 5), 'wood': ('brown_planks_03', 4), 'bark': ('city_bark', 3),
}


# The ground and the plants of the park
SURFACES.update({
    **{'car'+c: ('city_carmetal_'+c, 1) for c in ('red', 'blue', 'white', 'green', 'burnt')},
    'carglass': ('city_car_glass', 1), 'hubcap': ('city_hubcap_metal', 1), 'numberplate': ('city_numberplate_metal', 1),
    'aircon': ('city_aircon_metal', 1), 'embers': ('city_lamp_embers', 1, 1.5),
    'leafground': ('leaves_forest_ground', 9), 'gravel': ('gravel_floor_02', 8),
    'slates': ('roof_slates_02', 7), 'grassblade': ('city_leaf', 1), 'ivy': ('city_leaf', 1), 'bush': ('city_leaf', 1),
})


def piece(f):
    """All details of one piece share a small part of the lightmap, see bake.py"""
    def g(self, *a, **k):
        outer = self.part
        if outer is None:
            self.parts += 1
            self.part = self.parts
        try: return f(self, *a, **k)
        finally: self.part = outer
    return g


def material(surface):
    """(material, size of the texture in the level, brightness) of a surface"""
    name = base(surface)
    if name.startswith('p_'): return (name[2:], 1)
    return SURFACES[name]


def base(name):
    return name[7:] if name.startswith('detail_') else name


def add(a, b): return (a[0]+b[0], a[1]+b[1], a[2]+b[2])
def sub(a, b): return (a[0]-b[0], a[1]-b[1], a[2]-b[2])
def mul(a, f): return (a[0]*f, a[1]*f, a[2]*f)
def dot(a, b): return a[0]*b[0] + a[1]*b[1] + a[2]*b[2]
def cross(a, b): return (a[1]*b[2]-a[2]*b[1], a[2]*b[0]-a[0]*b[2], a[0]*b[1]-a[1]*b[0])
def length(a): return math.sqrt(dot(a, a))
def norm(a): return mul(a, 1.0/max(length(a), 1e-9))


UP = (0.0, 1.0, 0.0)
PROPS = os.environ.get('LYNX_PROPS', 'props')   # output of props.py


class Mesh:
    def __init__(self):
        self.polys = []     # (corners, texture coordinates, surface, piece, sheet)
        self.stack = []     # (position, angle around y)
        self.lights = []
        self.spawns = []
        self.ladders = []
        self.rnd = random.Random(7)
        self.part = None    # number of the current piece
        self.parts = 0
        self.sheet = None   # polygons with the same sheet share a part of the lightmap, seen from above
        self.props = {}
        self.patch = 0      # a different number for everything with its own texture coordinates

    # Everything until pop() is moved and turned
    def push(self, pos, angle=0.0): self.stack.append((pos, math.radians(angle)))
    def pop(self): self.stack.pop()

    def place(self, p):
        for pos, angle in reversed(self.stack):
            c, s = math.cos(angle), math.sin(angle)
            p = (p[0]*c + p[2]*s + pos[0], p[1] + pos[1], -p[0]*s + p[2]*c + pos[2])
        return p

    def poly(self, corners, surface, uv=None):
        """3 or 4 corners, counterclockwise from the front. Without uv, the texture is projected"""
        n = cross(sub(corners[1], corners[0]), sub(corners[2], corners[0]))
        if length(n) < 1e-6 and len(corners) == 4:
            n = cross(sub(corners[2], corners[0]), sub(corners[3], corners[0]))
        if length(n) < 1e-6:
            return
        n = norm(n)
        if uv is None:
            size = material(surface)[1] if not surface.startswith(('clip', 'fence')) else 8
            u = norm(cross(UP, n)) if abs(n[1]) < 0.8 else (1.0, 0.0, 0.0)
            v = cross(n, u)
            # Corners with the same position and texture coordinates share their normal. This number
            # is different for every direction, so the edges stay sharp
            shift = 0.37*n[0] + 0.61*n[1] + 0.83*n[2]
            uv = [(dot(c, u)/size + shift, dot(c, v)/size + shift) for c in corners]
        self.polys.append(([self.place(c) for c in corners], uv, surface, self.part, self.sheet))

    def rect(self, p, u, v, surface, picture=False):
        """p: lower left corner, u: to the right, v: up. picture: the whole texture once"""
        uv = [(0, 0), (1, 0), (1, 1), (0, 1)] if picture else None
        self.poly([p, add(p, u), add(add(p, u), v), add(p, v)], surface, uv)

    @piece
    def box(self, a, b, surface, skip='', top=None, picture=False):
        """skip: sides that nobody can see, a part of '+x-x+y-y+z-z'"""
        (x0, y0, z0), (x1, y1, z1) = a, b
        w, h, d = x1-x0, y1-y0, z1-z0
        if '+x' not in skip: self.rect((x1, y0, z1), (0, 0, -d), (0, h, 0), surface, picture)
        if '-x' not in skip: self.rect((x0, y0, z0), (0, 0, d), (0, h, 0), surface, picture)
        if '+z' not in skip: self.rect((x0, y0, z1), (w, 0, 0), (0, h, 0), surface, picture)
        if '-z' not in skip: self.rect((x1, y0, z0), (-w, 0, 0), (0, h, 0), surface, picture)
        if '+y' not in skip: self.rect((x0, y1, z1), (w, 0, 0), (0, 0, -d), top or surface, picture)
        if '-y' not in skip: self.rect((x0, y0, z0), (w, 0, 0), (0, 0, d), surface, picture)

    def floor(self, x0, z0, x1, z1, y, surface, cell=24.0):
        """In pieces, or the lightmap has one huge part"""
        nx, nz = max(1, round((x1-x0)/cell)), max(1, round((z1-z0)/cell))
        for i in range(nx):
            for j in range(nz):
                a, b = x0 + (x1-x0)*i/nx, x0 + (x1-x0)*(i+1)/nx
                c, d = z0 + (z1-z0)*j/nz, z0 + (z1-z0)*(j+1)/nz
                self.rect((a, y, d), (b-a, 0, 0), (0, 0, c-d), surface)

    def ceiling(self, x0, z0, x1, z1, y, surface, cell=24.0):
        nx, nz = max(1, round((x1-x0)/cell)), max(1, round((z1-z0)/cell))
        for i in range(nx):
            for j in range(nz):
                a, b = x0 + (x1-x0)*i/nx, x0 + (x1-x0)*(i+1)/nx
                c, d = z0 + (z1-z0)*j/nz, z0 + (z1-z0)*(j+1)/nz
                self.rect((a, y, c), (b-a, 0, 0), (0, 0, d-c), surface)

    @piece
    def tube(self, points, radius, surface, sides=6, caps=False):
        """Round and smooth, along a list of points. radius: a number, or one for every point"""
        radii = radius if isinstance(radius, (list, tuple)) else [radius]*len(points)
        self.patch += 1
        size = material(surface)[1]
        rings, along = [], 0.0
        side = None
        for i, p in enumerate(points):
            d = norm(sub(points[min(i+1, len(points)-1)], points[max(i-1, 0)]))
            if side is None:
                side = norm(cross(d, UP if abs(d[1]) < 0.9 else (1.0, 0.0, 0.0)))
            side = norm(sub(side, mul(d, dot(side, d))))
            other = cross(d, side)
            if i: along += length(sub(p, points[i-1]))
            ring = []
            for k in range(sides+1):
                a = 2*math.pi*(k % sides)/sides
                c = add(p, add(mul(side, radii[i]*math.cos(a)), mul(other, radii[i]*math.sin(a))))
                ring.append((c, (k/sides*max(1, round(2*math.pi*radii[0]/size)) + 0.013*self.patch, along/size)))
            rings.append(ring)
        for r, q in zip(rings, rings[1:]):
            for k in range(sides):
                c = [r[k], r[k+1], q[k+1], q[k]]
                self.poly([x[0] for x in c], surface, [x[1] for x in c])
        if caps:
            for ring, flip in ((rings[0], True), (rings[-1], False)):
                for k in range(1, sides-1):
                    c = [ring[0][0], ring[k][0], ring[k+1][0]]
                    self.poly(c[::-1] if flip else c, surface)

    @piece
    def cable(self, a, b, sag, radius=0.07):
        points = []
        for i in range(9):
            t = i/8
            points.append((a[0]+(b[0]-a[0])*t, a[1]+(b[1]-a[1])*t - sag*4*t*(1-t), a[2]+(b[2]-a[2])*t))
        self.tube(points, radius, 'detail_black', 3)

    def light(self, p, radius, color): self.lights.append((self.place(p), radius, color))
    def spawn(self, x, y, z): self.spawns.append(self.place((x, y, z)))

    # ------------------------------------------------------------------------------- walls

    def wall(self, p, u, width, height, surface, openings=(), depth=0.6, cell=26.0):
        """A wall from its lower left corner, u: direction to the right, seen from the front.
        openings: (x0, y0, x1, y1, kind) inside of the wall, see opening(). depth: of the openings"""
        n = cross(u, UP)
        at = lambda x, y, d=0.0: (p[0]+u[0]*x-n[0]*d, p[1]+y, p[2]+u[2]*x-n[2]*d)
        xs = sorted({0.0, width, *(o[0] for o in openings), *(o[2] for o in openings)})
        ys = sorted({0.0, height, *(o[1] for o in openings), *(o[3] for o in openings)})
        for y0, y1 in zip(ys, ys[1:]):
            start = None
            for x0, x1 in zip(xs, xs[1:]):
                hole = any(o[0] <= x0 and x1 <= o[2] and o[1] <= y0 and y1 <= o[3] for o in openings)
                if not hole and start is None: start = x0
                if start is not None and (hole or x1 == width):
                    end = x0 if hole else x1
                    parts = max(1, round((end-start)/cell))
                    for i in range(parts):
                        a, b = start+(end-start)*i/parts, start+(end-start)*(i+1)/parts
                        self.poly([at(a, y0), at(b, y0), at(b, y1), at(a, y1)], surface)
                    start = None
        for o in openings:
            self.opening(at, o, surface, depth if o[4] in ('hole', 'way') else min(depth, 0.6))

    @piece
    def opening(self, at, o, surface, depth):
        """kind: hole, way (a hole, the floor is already there), window, lit, cold, dark (a window with a frame), boards, shutter, door, vent"""
        x0, y0, x1, y1, kind = o
        p_high = at(x0, y0)[1] > 15     # nobody sees the sides of the frame from the street
        if kind == 'skip':
            return
        # The sides
        self.poly([at(x0, y0), at(x0, y0, depth), at(x0, y1, depth), at(x0, y1)], surface)
        self.poly([at(x1, y0, depth), at(x1, y0), at(x1, y1), at(x1, y1, depth)], surface)
        self.poly([at(x0, y1), at(x0, y1, depth), at(x1, y1, depth), at(x1, y1)], surface)
        if y0 > 0.01 and kind != 'way':
            self.poly([at(x0, y0, depth), at(x0, y0), at(x1, y0), at(x1, y0, depth)], surface)
        if kind in ('hole', 'way'):
            return
        d = depth
        back = lambda s, picture=True: self.poly([at(x0, y0, d), at(x1, y0, d), at(x1, y1, d), at(x0, y1, d)], s,
                                                 [(0, 0), (1, 0), (1, 1), (0, 1)] if picture else None)
        def bar(a0, b0, a1, b1, front, s):  # a board in front of the back side, front: how far
            f = d - front
            c = [(a0, b0), (a1, b0), (a1, b1), (a0, b1)]
            self.poly([at(x, y, f) for x, y in c], s)
            if p_high: return
            for (xa, ya), (xb, yb) in zip(c, c[1:] + c[:1]):
                self.poly([at(xa, ya, d), at(xb, yb, d), at(xb, yb, f), at(xa, ya, f)], s)
        if kind in ('window', 'lit', 'cold', 'boards'):
            back({'window': 'pane', 'lit': 'panelit', 'cold': 'panecold', 'boards': 'black'}[kind])
            frame = 'detail_wood'
            t = 0.16
            for a in ((x0, y0, x0+t, y1), (x1-t, y0, x1, y1), (x0+t, y0, x1-t, y0+t), (x0+t, y1-t, x1-t, y1)):
                bar(*a, 0.16, frame)
            if kind == 'boards':
                y = y0 + 0.2
                while y < y1 - 0.9:
                    h = 0.7 + 0.3*self.rnd.random()
                    tilt = 0.35*(self.rnd.random() - 0.5)
                    f = d - 0.3
                    self.poly([at(x0-0.2, y-tilt, f), at(x1+0.2, y+tilt, f), at(x1+0.2, y+h+tilt, f), at(x0-0.2, y+h-tilt, f)], 'detail_planks')
                    y += h + 0.25 + 0.7*self.rnd.random()
            else:
                xm = (x0+x1)/2
                bar(xm-0.08, y0+t, xm+0.08, y1-t, 0.14, frame)
                ym = y0 + 0.66*(y1-y0)
                bar(x0+t, ym-0.06, x1-t, ym+0.06, 0.10, frame)
            # sill and lintel, in front of the wall
            for (a, b, c, e, out) in ((x0-0.25, y0-0.28, x1+0.25, y0, 0.3), (x0-0.3, y1, x1+0.3, y1+0.45, 0.14)):
                s = 'detail_concrete'
                q = [at(a, b, -out), at(c, b, -out), at(c, e, -out), at(a, e, -out)]
                w = [at(a, b), at(c, b), at(c, e), at(a, e)]
                self.poly(q, s)
                for i in range(4):
                    j = (i+1) % 4
                    self.poly([w[i], w[j], q[j], q[i]], s)
        elif kind == 'shutter':
            back('shutter', False)
        elif kind == 'vent':
            back('vent')
        elif kind == 'door':
            back('metal', False)
            xm = (x0+x1)/2
            bar(xm-0.06, y0, xm+0.06, y1, 0.08, 'detail_rust')
            for a, b in ((x0+0.4, xm-0.4), (xm+0.4, x1-0.4)):
                bar(a, y0+0.6, b, y0+2.2, 0.07, 'detail_metal')
                bar(a, y0+2.7, b, y1-0.5, 0.07, 'detail_metal')

    def thickwall(self, p, u, width, height, outside, inside, openings=(), thick=1.0, top=True):
        """Both sides of a wall, the openings of the kind 'hole' go through"""
        n = cross(u, UP)
        self.wall(p, u, width, height, outside, [(*o[:4], o[4]) for o in openings], thick)
        q = (p[0]+u[0]*width-n[0]*thick, p[1], p[2]+u[2]*width-n[2]*thick)
        self.wall(q, mul(u, -1), width, height, inside,
                  [(width-o[2], o[1], width-o[0], o[3], 'skip') for o in openings if o[4] == 'hole'])
        if top:
            a, b = add(p, (0, height, 0)), add(p, (u[0]*width, height, u[2]*width))
            self.poly([a, b, add(b, mul(n, -thick)), add(a, mul(n, -thick))], outside)

    @piece
    def ledge(self, p, u, width, height, out, surface='detail_concrete'):
        """Something along a wall, p: at the wall"""
        n = cross(u, UP)
        a, b = p, add(p, mul(u, width))
        o = mul(n, out)
        h = (0, height, 0)
        self.poly([add(a, o), add(b, o), add(add(b, o), h), add(add(a, o), h)], surface)
        self.poly([add(add(a, o), h), add(add(b, o), h), add(b, h), add(a, h)], surface)
        self.poly([a, b, add(b, o), add(a, o)], surface)
        self.poly([a, add(a, o), add(add(a, o), h), add(a, h)], surface)
        self.poly([add(b, o), b, add(b, h), add(add(b, o), h)], surface)

    def facade(self, p, u, width, height, surface, floors=None, ground='window', every=6.5, lit=0.10, first=None,
               cornice=True, openings=(), size=(3.0, 4.6), pipes=True):
        """The front of a house with windows. first: the height of the lowest row"""
        windows = list(openings)
        count = max(1, int((width-2.0)/every))
        gap = width/count
        y = 2.6 if first is None else first
        row = 0
        while y + size[1] < height - 1.8:
            for i in range(count):
                x = gap*(i+0.5) - size[0]/2
                if any(x < o[2]+0.5 and x+size[0] > o[0]-0.5 and y < o[3]+0.5 and y+size[1] > o[1]-0.5 for o in openings):
                    continue
                r = self.rnd.random()
                kind = 'lit' if r < lit*0.7 else 'cold' if r < lit else 'boards' if r < lit + (0.35 if row == 0 else 0.08) else 'window'
                if row == 0 and ground == 'none':
                    continue
                windows.append((x, y, x+size[0], y+size[1], kind))
            y += 8.0
            row += 1
        self.wall(p, u, width, height, surface, windows)
        n = cross(u, UP)
        if cornice:
            self.ledge(add(p, (0, height-1.3, 0)), u, width, 0.5, 0.45)
            self.ledge(add(p, (0, height-0.8, 0)), u, width, 0.8, 0.8)
            if height > 16:
                band = max([8.2] + [o[3]+0.3 for o in openings if o[1] < 2]) # not in front of a gate
                self.ledge(add(p, (0, band, 0)), u, width, 0.45, 0.3)
        # Rain pipes
        for x in (0.8, width-0.8) if pipes else ():
            q = add(add(p, mul(u, x)), mul(n, 0.35))
            self.tube([add(q, (0, height-1.0, 0)), q], 0.22, 'detail_rust', 6, True)
            for h in range(4, int(height)-2, 7):
                self.tube([add(q, (0, h, 0)), add(q, (0, h+0.35, 0))], 0.3, 'detail_rust', 6, True)

    def house(self, x0, z0, x1, z1, height, surface, sides='+x-x+z-z', y=0.0, **kw):
        """Nobody can enter it. sides: with windows"""
        w, d = x1-x0, z1-z0
        for side, p, u, size in (('+x', (x1, y, z1), (0, 0, -1), d), ('-x', (x0, y, z0), (0, 0, 1), d),
                                 ('+z', (x0, y, z1), (1, 0, 0), w), ('-z', (x1, y, z0), (-1, 0, 0), w)):
            if side in sides:
                self.facade(p, u, size, height, surface, **kw)
        self.floor(x0, z0, x1, z1, y+height, 'concrete', 40)

    # ------------------------------------------------------------------------------- things

    @piece
    def stairs(self, x0, z0, width, run, rise, surface='concrete', steps=None):
        """Up in the direction -z, from (x0..x0+width, z0). The feet are on a ramp"""
        steps = steps or max(1, round(rise/0.5))
        for i in range(steps):
            z, y = z0 - run*i/steps, rise*i/steps
            self.rect((x0, y, z), (width, 0, 0), (0, rise/steps, 0), 'detail_'+surface)
            self.rect((x0, y+rise/steps, z), (width, 0, 0), (0, 0, -run/steps), 'detail_'+surface)
            for x, flip in ((x0, True), (x0+width, False)):
                c = [(x, 0, z), (x, 0, z-run/steps), (x, y+rise/steps, z-run/steps), (x, y+rise/steps, z)]
                self.poly(c[::-1] if flip else c, 'detail_'+surface)
        s = 0.5*run/steps
        end, x1 = z0-run, x0+width
        self.poly([(x0, 0, z0+s), (x1, 0, z0+s), (x1, rise, end+s), (x0, rise, end+s)], 'clip_concrete')
        self.poly([(x0, rise, end+s), (x1, rise, end+s), (x1, rise, end), (x0, rise, end)], 'clip_concrete')
        for x, flip in ((x0, True), (x1, False)):
            c = [(x, 0, z0+s), (x, 0, end), (x, rise, end), (x, rise, end+s)]
            self.poly(c[::-1] if flip else c, 'clip_concrete')
        for kind in ('detail_', 'clip_'):   # the back, for stairs without a wall behind them
            self.rect((x1, 0, end), (-width, 0, 0), (0, rise, 0), kind+(surface if kind == 'detail_' else 'concrete'))

    @piece
    def rail(self, a, b, height=2.3, solid=True, surface='detail_rust'):
        d = sub(b, a)
        size = length(d)
        count = max(1, round(size/3.0))
        for i in range(count+1):
            p = add(a, mul(d, i/count))
            self.tube([p, add(p, (0, height, 0))], 0.1, surface, 5)
        for h in (height, height*0.55):
            self.tube([add(a, (0, h, 0)), add(b, (0, h, 0))], 0.1 if h == height else 0.07, surface, 5)
        if solid:
            u = norm(d)
            n = mul(cross(u, UP), 0.1)
            self.poly([add(a, n), add(b, n), add(add(b, n), (0, height, 0)), add(add(a, n), (0, height, 0))], 'fence_metal')
            self.poly([sub(b, n), sub(a, n), add(sub(a, n), (0, height, 0)), add(sub(b, n), (0, height, 0))], 'fence_metal')
            self.poly([add(add(a, n), (0, height, 0)), add(add(b, n), (0, height, 0)), add(sub(b, n), (0, height, 0)), add(sub(a, n), (0, height, 0))], 'fence_metal')

    def clipbox(self, a, b, surface='clip_metal'): self.box(a, b, surface)

    @piece
    def streetlamp(self, x, z, angle, y=0.5, on=True):
        """The arm points to +x before the turn"""
        self.push((x, y, z), angle)
        self.box((-0.55, 0, -0.55), (0.55, 1.1, 0.55), 'detail_concrete')
        self.tube([(0, 1, 0), (0, 5, 0), (0, 14, 0)], [0.32, 0.26, 0.2], 'detail_metal', 8)
        self.tube([(0, 13.2, 0), (0.6, 14.3, 0), (2.4, 14.9, 0), (4.6, 15.0, 0)], [0.17, 0.16, 0.14, 0.14], 'detail_metal', 6)
        self.tube([(0, 11.6, 0), (2.0, 14.75, 0)], 0.08, 'detail_metal', 5)
        self.box((4.3, 14.75, -0.55), (7.0, 15.2, 0.55), 'detail_metal')
        self.box((4.6, 15.2, -0.35), (6.6, 15.45, 0.35), 'detail_metal')
        self.rect((4.5, 14.74, -0.42), (2.3, 0, 0), (0, 0, 0.84), 'detail_lamp' if on else 'detail_pane', True)
        self.clipbox((-0.4, 0, -0.4), (0.4, 14, 0.4))
        if on:
            self.light((5.6, 14.0, 0), 43.0, (1.0, 0.82, 0.60))
        self.pop()

    @piece
    def walllamp(self, p, angle, radius=24.0, color=(1.0, 0.78, 0.5), surface='detail_lamp'):
        """In front of a wall that looks in the direction +z before the turn"""
        self.push(p, angle)
        self.tube([(0, 0.5, 0), (0, 0.9, 0.6), (0, 0.6, 1.1)], 0.07, 'detail_black', 5)
        self.tube([(0, 0.65, 1.1), (0, 0.1, 1.1)], [0.15, 0.6], 'detail_metal', 8)
        self.rect((-0.35, 0.12, 0.75), (0.7, 0, 0), (0, 0, 0.7), surface, True)
        self.light((0, -0.5, 1.4), radius, color)
        self.pop()

    @piece
    def tubelamp(self, x, y, z, along='x', radius=30.0, color=(0.72, 0.86, 1.0), on=True):
        """Below a ceiling"""
        self.push((x, y, z), 0 if along == 'x' else 90)
        self.box((-2.0, -0.35, -0.35), (2.0, 0, 0.35), 'detail_metal', '+y')
        self.rect((-1.9, -0.36, -0.25), (3.8, 0, 0), (0, 0, 0.5), 'detail_coldlamp' if on else 'detail_pane', True)
        if on:
            self.light((0, -0.9, 0), radius, color)
        self.pop()

    @piece
    def car(self, x, z, angle, paint='red', y=0.0, burnt=False):
        """See cars.py, the front is at +x before the turn"""
        self.push((x, y - (0.24 if burnt else 0), z), angle)
        cars.build(self, paint, burnt)
        self.clipbox((-5.2, 0, -1.95), (5.2, 2.2, 1.95))
        self.clipbox((-3.0, 2.2, -1.6), (1.6, 3.2, 1.6))
        self.pop()

    @piece
    def container(self, x, z, angle, color='containerred', y=0.0, size=14.0):
        """A box with ribs, 6 m long"""
        self.push((x, y, z), angle)
        h, w, l = 5.9, 2.8, size/2
        s = color
        self.box((-l, 0.3, -w), (l, h, w), s, '-y')
        self.box((-l, 0, -w), (l, 0.3, w), 'black', '+y-y' if y < 2 else '+y')   # on top of another one: with a bottom
        n = int(size/1.1)
        for i in range(n):
            a = -l + 0.5 + (size-1.0)*(i+0.25)/n
            for side in (-1, 1):
                z0, z1 = (w, w+0.13) if side > 0 else (-w-0.13, -w)
                self.box((a, 0.6, z0), (a+0.5*(size-1)/n, h-0.35, z1), 'detail_'+s, '-z' if side > 0 else '+z')
        for px in (-l, l-0.35):
            for pz in (-w-0.15, w-0.2):
                self.box((px, 0, pz), (px+0.35, h+0.1, pz+0.35), 'detail_'+s)
        for dz in (-1.9, -0.7, 0.7, 1.9):
            self.tube([(l+0.12, 0.5, dz), (l+0.12, h-0.3, dz)], 0.09, 'detail_metal', 5)
        self.pop()

    @piece
    def dumpster(self, x, z, angle, y=0.0):
        self.push((x, y, z), angle)
        s = 'detail_greenmetal'
        b, t = [(-2.3, 0.4, 1.1), (2.3, 0.4, 1.1), (2.3, 0.4, -1.1), (-2.3, 0.4, -1.1)], [(-2.7, 2.7, 1.5), (2.7, 2.7, 1.5), (2.7, 3.1, -1.5), (-2.7, 3.1, -1.5)]
        for i in range(4):
            j = (i+1) % 4
            self.poly([b[i], b[j], t[j], t[i]], s)
        self.poly(t, 'detail_black')
        for px in (-1.8, 1.8):
            for pz in (-0.8, 0.8):
                self.tube([(px-0.1, 0.22, pz), (px+0.1, 0.22, pz)], 0.22, 'detail_black', 8, True)
        self.clipbox((-2.6, 0, -1.4), (2.6, 2.95, 1.4))
        self.pop()

    def barrel(self, x, z, y=0.0, old=False):
        self.prop('oldbarrel' if old else 'barrel', x, z, self.rnd.random()*360, y)

    def crate(self, x, z, size, y=0.0, angle=0.0):
        self.push((x, y, z), angle)
        s = size/2
        self.box((-s, 0, -s), (s, size, s), 'crate', '-y', picture=True)
        self.pop()

    def barrier(self, x, z, angle, y=0.0):
        """Two parts of a concrete wall, 7 m long together"""
        self.push((x, y, z), angle)
        self.prop('concretebarrier', -2.15, 0, 2, 0, 1.15)
        self.prop('concretebarrier', 2.15, 0.15, -3, 0, 1.15)
        self.pop()

    @piece
    def tree(self, x, z, y=0.0, height=13.0):
        """Dead, without leaves"""
        self.push((x, y, z), self.rnd.random()*360)
        def branch(p, d, size, radius, level):
            pts, rad, q = [p], [radius], p
            parts = 3 if level < 2 else 2 if level < 4 else 1
            for i in range(parts):
                d = norm(add(d, tuple(0.35*(self.rnd.random()-0.5) for _ in range(3))))
                q = add(q, mul(d, size/parts))
                pts.append(q)
                rad.append(radius*(1-0.54*(i+1)/parts))
            self.tube(pts, rad, 'detail_bark', 7 if level == 0 else 5 if level < 2 else 3)
            if level < 4:
                for i in range(3 if level < 3 else 2):
                    a = 2*math.pi*(i/3 + 0.3*self.rnd.random())
                    s = norm(cross(d, (math.cos(a), 0.2, math.sin(a))))
                    branch(pts[-1] if i < 2 else pts[-2], norm(add(mul(d, 0.8), mul(s, 0.75))), size*0.68, rad[-1]*0.72, level+1)
        branch((0, 0, 0), UP, height*0.36, 0.55, 0)
        self.clipbox((-0.5, 0, -0.5), (0.5, 6, 0.5), 'clip_planks')
        self.pop()

    @piece
    def bench(self, x, z, angle, y=0.0):
        self.push((x, y, z), angle)
        for i in range(3):
            self.box((-2.2, 1.0, -0.6+0.42*i), (2.2, 1.12, -0.25+0.42*i), 'detail_wood')
        for h in (1.5, 2.0):
            self.box((-2.2, h, -0.85), (2.2, h+0.35, -0.73), 'detail_wood')
        for px in (-1.7, 1.55):
            self.box((px, 0, -0.55), (px+0.15, 1.0, 0.5), 'detail_black')
            self.box((px, 1.0, -0.95), (px+0.15, 2.4, -0.85), 'detail_black')
        self.clipbox((-2.2, 0, -0.9), (2.2, 1.1, 0.6), 'clip_planks')
        self.pop()

    @piece
    def rubble(self, x, z, radius, y=0.0, count=26, surface='detail_concrete'):
        for _ in range(count):
            a, r = self.rnd.random()*6.28, radius*math.sqrt(self.rnd.random())
            s = (0.2 + 0.9*self.rnd.random()**2)*(1.2 - 0.6*r/radius)
            self.push((x+r*math.cos(a), y, z+r*math.sin(a)), self.rnd.random()*360)
            c = [(px*s*(0.6+0.7*self.rnd.random()), py*s*(0.5+0.8*self.rnd.random()), pz*s*(0.6+0.7*self.rnd.random()))
                 for py in (-0.1, 1) for pz in (-1, 1) for px in (-1, 1)]
            sf = surface if self.rnd.random() < 0.6 else 'detail_brick'
            for f in ((2, 3, 7, 6), (1, 0, 4, 5), (3, 1, 5, 7), (0, 2, 6, 4), (6, 7, 5, 4)):
                self.poly([c[f[0]], c[f[1]], c[f[2]]], sf)
                self.poly([c[f[0]], c[f[2]], c[f[3]]], sf)
            self.pop()

    def acunit(self, p, angle):
        """Air conditioner at a wall"""
        self.push(p, angle)
        self.airbox(0, 0.62, 0)
        for px in (-0.8, 0.7):
            self.box((px, -0.1, 0), (px+0.1, 0, 1.2), 'detail_rust')
        self.pop()

    @piece
    def airbox(self, x, z, angle, y=0.0, scale=1.0, clip=False):
        """The air conditioner itself: a fan in the front, slots at the sides. See materials.py for the picture"""
        self.push((x, y, z), angle)
        w, h, d = 1.1*scale, 1.6*scale, 0.5*scale
        def side(p, u, up, a, b): self.poly([p, add(p, u), add(add(p, u), up), add(p, up)], 'detail_aircon', [(a, 0.01), (b, 0.01), (b, 0.99), (a, 0.99)])
        side((-w, 0, d), (2*w, 0, 0), (0, h, 0), 0.005, 0.66)
        side((w, 0, -d), (-2*w, 0, 0), (0, h, 0), 0.67, 0.995); side((w, 0, d), (0, 0, -2*d), (0, h, 0), 0.67, 0.995); side((-w, 0, -d), (0, 0, 2*d), (0, h, 0), 0.67, 0.995)
        self.poly([(-w, h, d), (w, h, d), (w, h, -d), (-w, h, -d)], 'detail_aircon', [(0.68, 0.02), (0.75, 0.02), (0.75, 0.06), (0.68, 0.06)])
        self.poly([(-w, 0, -d), (w, 0, -d), (w, 0, d), (-w, 0, d)], 'detail_black')
        cx, cy, r = -0.245*w, 0.5*h, 0.43*h
        for k in (1.0, 0.62, 0.28): self.tube([(cx+k*r*math.cos(a*math.pi/8), cy+k*r*math.sin(a*math.pi/8), d+0.03) for a in range(17)], 0.025*scale, 'detail_black', 4)
        for a in range(4): self.tube([(cx-r*math.cos(a*math.pi/4), cy-r*math.sin(a*math.pi/4), d+0.035), (cx+r*math.cos(a*math.pi/4), cy+r*math.sin(a*math.pi/4), d+0.035)], 0.018*scale, 'detail_black', 4)
        if clip: self.clipbox((-w, 0, -d), (w, h, d))
        self.pop()

    @piece
    def board(self, x, z, angle, width, height, surface, y=0.0):
        """A free standing board with two legs"""
        self.push((x, y, z), angle)
        low = 1.2
        self.box((0, low, -0.12), (width, low+height, 0.12), 'detail_wood')
        self.rect((0.12, low+0.12, 0.13), (width-0.24, 0, 0), (0, height-0.24, 0), surface, True)
        for px in (0.3, width-0.5): self.box((px, 0, -0.34), (px+0.2, low+height+0.2, -0.12), 'detail_wood', '-y')
        self.clipbox((0, 0, -0.34), (width, low+height, 0.15), 'clip_planks')
        self.pop()

    @piece
    def sign(self, p, angle, width, height, surface, frame='detail_black', part=None):
        """part: of the picture, (left, bottom, right, top)"""
        self.push(p, angle)
        self.box((0, 0, 0), (width, height, 0.25), frame, '-z')
        a, b, c, d = part or (0, 0, 1, 1)
        self.poly([(0.1, 0.1, 0.26), (width-0.1, 0.1, 0.26), (width-0.1, height-0.1, 0.26), (0.1, height-0.1, 0.26)], surface, [(a, b), (c, b), (c, d), (a, d)])
        self.pop()

    # ------------------------------------------------------------------------------- scans and plants

    @piece
    def prop(self, name, x, z, angle=0.0, y=0.0, scale=1.0, clip=True, tilt=0.0, ground=None):
        """A model of props.py. clip: players and bullets hit its box. tilt: falls to the side, in degree.
        ground: height(x, z) of a hill. It lies on it, y is only added to that"""
        if name not in self.props:
            with np.load(os.path.join(PROPS, name+'.npz')) as f:
                self.props[name] = (f['pos'].astype(float), f['uv'].astype(float), f['mat'], [str(n) for n in f['names']])
        pos, uv, mat, names = self.props[name]
        if name == 'tyre': pos = np.stack([pos[..., 2], pos[..., 1], -pos[..., 0]], 2)     # so that it can fall over
        pos = pos*scale
        if tilt:
            c, s = math.cos(math.radians(tilt)), math.sin(math.radians(tilt))
            pos = np.stack([pos[..., 0]*c - pos[..., 1]*s, pos[..., 0]*s + pos[..., 1]*c, pos[..., 2]], 2)
            pos[..., 1] -= pos[..., 1].min()
        if ground:  # turned and moved until it touches the ground in a few places
            c, s = math.cos(math.radians(angle)), math.sin(math.radians(angle))
            p = pos.reshape(-1, 3)
            at = lambda px, pz: ground(x + px*c + pz*s, z - px*s + pz*c)
            hx, hz = max(0.5, p[:, 0].max()*0.7), max(0.5, p[:, 2].max()*0.7)
            sx, sz = (at(hx, 0)-at(-hx, 0))/(2*hx), (at(0, hz)-at(0, -hz))/(2*hz)
            pos = pos + np.stack([0*pos[..., 0], pos[..., 0]*sx + pos[..., 2]*sz, 0*pos[..., 0]], 2)
            p = pos.reshape(-1, 3)
            y += float(np.quantile([at(px, pz)-py for px, py, pz in p[p[:, 1] < np.quantile(p[:, 1], 0.5)]], 0.6))
        self.push((x, y, z), angle)
        o, ex, ey, ez = (np.array(self.place(p)) for p in ((0, 0, 0), (1, 0, 0), (0, 1, 0), (0, 0, 1)))
        world = pos @ np.stack([ex-o, ey-o, ez-o]) + o
        surfaces = ['detail_p_'+n for n in names]
        for p, t, k in zip(world.tolist(), uv.tolist(), mat.tolist()):
            self.polys.append((p, t, surfaces[k], self.part, None))
        if clip:
            lo, hi = pos.reshape(-1, 3).min(0), pos.reshape(-1, 3).max(0)
            f = 0.9
            self.clipbox((lo[0]*f, min(0, lo[1]), lo[2]*f), (hi[0]*f, hi[1]*0.97, hi[2]*f), clip if isinstance(clip, str) else 'clip_metal')
        self.pop()

    def leaf(self, p, d, side, size, width, surface, number):
        """Two triangles with a fold, both sides. The texture has 4x4 leaves"""
        tip, a, b = add(p, mul(d, size)), add(add(p, mul(d, size*0.45)), mul(side, width/2)), add(add(p, mul(d, size*0.45)), mul(side, -width/2))
        u, v = (number % 4)/4, (number//4 % 4)/4
        t = [(u+0.125, v), (u+0.25, v+0.11), (u+0.125, v+0.25), (u, v+0.11)]
        q = [p, a, tip, b]
        for c in ((0, 1, 2), (0, 2, 3)):
            self.poly([q[i] for i in c], surface, [t[i] for i in c])
            self.poly([q[i] for i in reversed(c)], surface, [(t[i][0]+1, t[i][1]+1) for i in reversed(c)])

    @piece
    def grass(self, x, z, y=0.0, radius=1.0, count=9, height=1.1):
        """A few blades"""
        r = self.rnd.random
        for _ in range(count):
            a, d = r()*6.28, radius*math.sqrt(r())
            lean = (0.9*(r()-0.5), 1.0, 0.9*(r()-0.5))
            b = r()*3.14
            self.leaf((x+d*math.cos(a), y-0.05, z+d*math.sin(a)), norm(lean), (math.cos(b), 0, math.sin(b)), height*(0.5+0.7*r()), 0.16, 'detail_grassblade', int(r()*4))

    @piece
    def bush(self, x, z, y=0.0, radius=2.0, height=2.6, count=220, clip=True):
        r = self.rnd.random
        self.push((x, y, z), r()*360)
        k = 6   # the dark middle
        DARK = [(0.53, 0.53), (0.72, 0.53), (0.72, 0.72), (0.53, 0.72)]
        for i in range(k):
            a, b = 2*math.pi*i/k, 2*math.pi*(i+1)/k
            f = 0.62*radius
            p0, p1 = (f*math.cos(a), 0, f*math.sin(a)), (f*math.cos(b), 0, f*math.sin(b))
            t0, t1 = (p0[0]*0.8, height*0.62, p0[2]*0.8), (p1[0]*0.8, height*0.62, p1[2]*0.8)
            self.poly([p1, p0, t0, t1], 'detail_bush', DARK)
            self.poly([t1, t0, (0, height*0.8, 0)], 'detail_bush', DARK[:3])
        for _ in range(count):
            a, e = r()*6.28, math.acos(1-1.0*r())
            n = (math.sin(e)*math.cos(a), math.cos(e), math.sin(e)*math.sin(a))
            f = 0.72 + 0.3*r()
            p = (n[0]*radius*f, n[1]*height*f*0.93 + 0.1, n[2]*radius*f)
            d = norm(add(n, (1.3*(r()-0.5), 0.5*(r()-0.2), 1.3*(r()-0.5))))
            s = norm(cross(d, (r()-0.5, r()-0.5, r()-0.5)))
            self.leaf(p, d, s, 0.55+0.35*r(), 0.42, 'detail_bush', 4+int(r()*8))
        self.pop()
        if clip and radius > 1.4:
            self.clipbox((x-radius*0.7, y, z-radius*0.7), (x+radius*0.7, y+height*0.8, z+radius*0.7), 'clip_planks')

    @piece
    def ivy(self, p, u, width, height, count=260):
        """Climbs up a wall from p, u: to the right. A few stems with leaves around them"""
        n, r = cross(u, UP), self.rnd.random
        stems = []
        for _ in range(max(3, int(width/1.6))):
            x, y, d = width*(0.15+0.7*r()), 0.0, 0.0
            top = height*(0.45+0.55*r())
            while y < top:
                stems.append((x, y)); d = 0.75*d + 0.35*(r()-0.5); x += d; y += 0.35
        for _ in range(count):
            x, y = stems[int(r()*len(stems))]
            x = min(max(x + 1.1*(r()-0.5)*(1.3-0.6*y/height), 0), width); y = max(0.1, y + 0.8*(r()-0.5))
            q = add(add(add(p, mul(u, x)), (0, y, 0)), mul(n, 0.05+0.16*r()))
            d = norm(add(add(mul(u, 1.5*(r()-0.5)), (0, -0.9+0.5*r(), 0)), mul(n, 0.3*r())))
            self.leaf(q, d, norm(add(cross(d, n), mul(n, 0.4*(r()-0.5)))), 0.5+0.3*r(), 0.44, 'detail_ivy', 12+int(r()*4))
