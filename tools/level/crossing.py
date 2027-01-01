"""The level "crossing": a street crossing in an old town at night. It is the floor plan, the
pieces are in kit.py. Start build.py to make the level.

x is east, z is south. Every corner of the crossing has another idea:
  north-west: a bar with two floors, a courtyard and an alley behind it
  north-east: a parking garage, the upper deck is open. A bridge leads to the bar
  south-east: a warehouse with a gallery, and a yard with containers
  south-west: a square with arcades
  west: a park with hills, a bandstand and the house of the gardener
Each of them has at least two ways in, so nobody is trapped.
"""
import math
from kit import Mesh

E = 95.0        # half of the size of the town
W = -192.0      # end of the park
S = 0.5         # height of the sidewalk
F = 9.5         # second floor, bridge and deck
R = (1, 0, 0)   # directions of a wall, seen from the front: it looks to the south,
L = (-1, 0, 0)  # north,
N = (0, 0, -1)  # east,
D = (0, 0, 1)   # and west


def tunnel(m, x0, x1, z0, z1, h, y=S):
    """A way through a house, from west to east"""
    m.poly([(x1, y, z1), (x0, y, z1), (x0, y+h, z1), (x1, y+h, z1)], 'block')
    m.poly([(x0, y, z0), (x1, y, z0), (x1, y+h, z0), (x0, y+h, z0)], 'block')
    m.ceiling(x0, z0, x1, z1, y+h, 'plaster')
    m.tubelamp((x0+x1)/2, y+h, (z0+z1)/2, 'x', 24, (1.0, 0.8, 0.55))


def weeds(m, lines, y, count):
    """Grass and weeds in the gaps along some lines (x0, z0, x1, z1)"""
    size = [math.hypot(c-a, d-b) for a, b, c, d in lines]
    for _ in range(count):
        a, b, c, d = m.rnd.choices(lines, size)[0]
        t = m.rnd.random()
        x, z = a+(c-a)*t + 0.5*(m.rnd.random()-0.5), b+(d-b)*t + 0.5*(m.rnd.random()-0.5)
        k = m.rnd.random()
        if k < 0.94: m.grass(x, z, y, 0.35+0.4*m.rnd.random(), 7+int(8*m.rnd.random()), 0.5+0.7*m.rnd.random())
        else: m.prop(m.rnd.choice(('weed1', 'weed2', 'weed3', 'nettle3')), x, z, m.rnd.random()*360, y, 2.2, False)


def streets(m):
    m.floor(-10, -E, 10, E, 0, 'asphalt')
    m.floor(-E, -9, -10, 9, 0, 'asphalt')
    m.floor(10, -9, E, 9, 0, 'asphalt')
    # The sidewalks belong to the ground of the blocks, this is their edge
    for sx in (-1, 1):
        for sz in (-1, 1):
            x, z = sx*10, sz*9
            far = sz*E
            a, b = min(z, far), max(z, far)
            if sx > 0: m.rect((x, 0, a), (0, 0, b-a), (0, S, 0), 'kerb')
            else: m.rect((x, 0, b), (0, 0, a-b), (0, S, 0), 'kerb')
            far = sx*E
            a, b = min(x, far), max(x, far)
            if sz > 0: m.rect((b, 0, z), (a-b, 0, 0), (0, S, 0), 'kerb')
            else: m.rect((a, 0, z), (b-a, 0, 0), (0, S, 0), 'kerb')
    # Lines on the road
    def paint(x0, z0, x1, z1): m.rect((x0, 0.03, z1), (x1-x0, 0, 0), (0, 0, z0-z1), 'detail_paint')
    for s in (-1, 1):
        for i in range(8):
            z = 22 + i*9
            paint(-0.2, min(s*z, s*(z+4.5)), 0.2, max(s*z, s*(z+4.5)))
            x = 22 + i*9
            paint(min(s*x, s*(x+4.5)), -0.2, max(s*x, s*(x+4.5)), 0.2)
        for i in range(8):
            a = -9 + i*2.4
            paint(a, min(s*12, s*17), a+1.2, max(s*12, s*17))
            if i < 7:
                paint(min(s*13, s*18), a+0.8, max(s*13, s*18), a+2.0)
        paint(-9.6 if s < 0 else 0.3, s*18.6-0.3, -0.3 if s < 0 else 9.6, s*18.6+0.3)
    for x, z in ((4, -28), (-5, 33), (3, 62), (-38, 4), (44, -3)): # manholes
        m.tube([(x, -0.1, z), (x, 0.05, z)], 1.0, 'detail_plate', 14, True)


def northwest(m):
    """The bar at the corner x -45..-17, z -60..-15"""
    m.floor(-E, -E, -10, -9, S, 'pavement', 22)
    x0, x1, z0, z1, h = -45, -17, -60, -15, 36.0
    # Front to the main street: door at z -50, shop windows, upper floor with the way to the bridge
    g = 9.0     # height of a floor, including the ceiling
    m.thickwall((x1, S, z1), N, z1-z0, F-S-0.6, 'brick', 'plaster',
                [(29.25, 0, 34.75, 6.0, 'hole'), (4, 1.6, 10, 6.2, 'hole'), (13, 1.6, 19, 6.2, 'hole'), (39, 2.4, 42, 6.4, 'boards')], top=False)
    m.thickwall((x0, S, z1), R, x1-x0, F-S-0.6, 'brick', 'plaster',
                [(17, 0, 23, 6.0, 'hole'), (4, 1.6, 11, 6.2, 'hole')], top=False)
    m.thickwall((x0, S, z0), D, z1-z0, F-S-0.6, 'brick', 'plaster',
                [(2.2, 0, 7.8, 6.0, 'hole'), (26, 2.4, 29, 6.4, 'boards'), (34, 2.4, 37, 6.4, 'boards')], top=False)
    m.thickwall((x1, S, z0), L, x1-x0, F-S-0.6, 'brick', 'plaster', [(20, 2.4, 23, 6.4, 'vent')], top=False)
    # Broken glass in the shop windows: a frame is left
    for z in (-19, -28):
        m.rail((x1-0.5, S+1.6, z), (x1-0.5, S+1.6, z-6), 0.25, False, 'detail_wood')
    m.rail((x0+4, S+1.6, z1-0.5), (x0+11, S+1.6, z1-0.5), 0.25, False, 'detail_wood')
    # Upper floor
    y, hh = F-0.6, 8.6
    low = y - S
    row = [(a, 2.9, a+3, 7.3, k) for a, k in ((3, 'hole'), (9, 'boards'), (15, 'hole'), (32, 'lit'), (38, 'boards'))]
    m.thickwall((x1, y, z1), N, z1-z0, hh, 'brick', 'plaster', [(19.5, 0.6, 24.5, 6.6, 'hole'), *row], top=False)
    m.thickwall((x0, y, z1), R, x1-x0, hh, 'brick', 'plaster', [(5, 2.9, 8, 7.3, 'hole'), (12.5, 2.9, 15.5, 7.3, 'boards'), (20, 2.9, 23, 7.3, 'hole')], top=False)
    m.thickwall((x0, y, z0), D, z1-z0, hh, 'brick', 'plaster', [(9, 2.9, 12, 7.3, 'cold'), (24.4, 0.6, 29.6, 6.6, 'hole'), (37, 2.9, 40, 7.3, 'boards')], top=False)
    m.thickwall((x1, y, z0), L, x1-x0, hh, 'brick', 'plaster', [(8, 2.9, 11, 7.3, 'boards')], top=False)
    top = y + hh
    for p, u, w in (((x1, top, z1), N, z1-z0), ((x0, top, z1), R, x1-x0), ((x0, top, z0), D, z1-z0), ((x1, top, z0), L, x1-x0)):
        m.facade(p, u, w, h-top, 'brick', first=2.2, lit=0.14)
    m.floor(x0, z0, x1, z1, h, 'concrete')
    for p, u, w in (((x1, F-1.1, z1), N, z1-z0), ((x0, F-1.1, z1), R, x1-x0), ((x0, F-1.1, z0), D, z1-z0)):
        m.ledge(p, u, 19.3 if u == N else w, 0.6, 0.4)
        if u == N: m.ledge((x1, F-1.1, z1-24.7), u, w-24.7, 0.6, 0.4)
    # Inside: floor, slab with a hole for the stairs (x -38..-19, z -59..-53), ceiling
    i0, i1, k0, k1 = x0+1, x1-1, z0+1, z1-1
    m.floor(i0, -41, i1, k1, S+0.02, 'tiles')
    m.floor(i0, k0, i1, -41, S+0.02, 'planks')
    sz, sx0, sx1 = -52.4, -39.5, -19    # hole for the stairs
    for a, b, c, d in ((i0, sz, i1, k1), (i0, k0, sx0, sz), (sx1, k0, i1, sz)):
        m.floor(a, b, c, d, F, 'planks')
        m.ceiling(a, b, c, d, F-1.0, 'plaster')
    m.rect((sx0, F-1, k0), (sx1-sx0, 0, 0), (0, 1, 0), 'plaster')
    m.rect((sx1, F-1, sz), (sx0-sx1, 0, 0), (0, 1, 0), 'concrete')
    m.rect((sx0, F-1, sz), (0, 0, k0-sz), (0, 1, 0), 'concrete')
    m.rect((sx1, F-1, k0), (0, 0, sz-k0), (0, 1, 0), 'concrete')
    m.ceiling(i0, k0, i1, k1, top-0.4, 'plaster')
    m.push((sx0+15, S, sz), 90) # up to the west
    m.stairs(0, 0, sz-k0, 15, F-S, 'planks')
    m.pop()
    m.rail((sx0, F, sz), (sx1, F, sz))
    m.rail((sx1, F, sz), (sx1, F, k0))
    # Wall between the bar and the stairs, with two doors
    m.thickwall((i0, S, -41), R, i1-i0, F-S-1, 'plaster', 'plaster', [(4.25, 0, 9.75, 6, 'hole'), (20.25, 0, 25.75, 6, 'hole')], 0.8, False)
    m.thickwall((i0, F, -41), R, 16, top-F-0.4, 'plaster', 'plaster', [(4.25, 0, 9.75, 6, 'hole')], 0.8, False)
    m.rect((i0+16, F, -41), (0, 0, -0.8), (0, top-F-0.4, 0), 'plaster')
    # The bar itself: counter, shelf with bottles, tables
    m.box((-42.5, S, -36), (-40, S+2.5, -22), 'planks', '-y')
    m.box((-42.8, S+2.5, -36.3), (-39.6, S+2.75, -21.7), 'wood')
    for h in (2.2, 3.6, 5.0):
        m.box((i0, S+h, -35), (i0+0.9, S+h+0.15, -23), 'detail_wood', '-x')
        for i in range(17):
            if m.rnd.random() < 0.7:
                z = -34.6 + i*0.68
                s = m.rnd.choice(('detail_greenmetal', 'detail_pane', 'detail_rust'))
                m.tube([(i0+0.45, S+h+0.15, z), (i0+0.45, S+h+0.75, z), (i0+0.45, S+h+0.9, z), (i0+0.45, S+h+1.15, z)], [0.16, 0.16, 0.06, 0.06], s, 7)
    for i in range(5):
        m.prop('barchair', -38.2+m.rnd.random()*0.5, -35+i*2.9, m.rnd.random()*360, S, 1.15, False, 0 if i != 3 else 90)
    m.prop('sofa', -20.2, -31.5, -90, S); m.prop('bookshelf', -18.8, -27.2, -90, S); m.prop('tv', -41, -24.5, 70, S+2.75, 1, False)
    m.prop('chair', -23.2, -25.2, 130, S); m.prop('chair', -27, -22.6, -40, S); m.prop('chair', -33.5, -20.8, 10, S, 1, False, 90)
    m.prop('pottedplant', -18.9, -17, 0, S, 1.4); m.prop('sofa', -43, -24, 90, F); m.prop('bookshelf', -43.2, -28.4, 90, F); m.prop('tv', -36.5, -16.9, 200, F)
    m.prop('carton', -30, -43, 20, F, 1.4); m.prop('carton', -31.6, -42.8, 70, F, 1.2); m.prop('roundtable', -24, -20, 0, F, 1.15); m.prop('chair', -22.4, -19, -60, F)
    def table(x, z, y, tipped=False):
        m.push((x, y, z), m.rnd.random()*90)
        if tipped:
            at = lambda d: (0.94*d, 1.24-0.345*d, 0)    # lies on the edges of its top and of its foot
            m.tube([at(0), at(0.15)], 1.3, 'detail_wood', 12, True)
            m.tube([at(0.15), at(1.8)], 0.13, 'detail_black', 6)
            m.tube([at(1.8), at(1.9)], 0.62, 'detail_black', 10, True)
            m.clipbox((-0.4, 0, -1.1), (0.6, 2.4, 1.1), 'clip_planks')
        else:
            m.tube([(0, 1.75, 0), (0, 1.9, 0)], 1.3, 'detail_wood', 12, True)
            m.tube([(0, 0, 0), (0, 1.75, 0)], 0.13, 'detail_black', 6)
            m.tube([(0, 0, 0), (0, 0.1, 0)], 0.62, 'detail_black', 10, True)
            m.clipbox((-0.9, 0, -0.9), (0.9, 1.9, 0.9), 'clip_planks')
        m.pop()
    table(-25, -24, S); table(-33, -18.5, S); table(-28.5, -38, S, True); table(-31, -33, S)
    table(-30, -20, F); table(-40, -30, F, True); table(-39, -19, F)
    m.crate(-28, -43.6, 2.6, S, 8); m.crate(-30.5, -43.4, 2.0, S, 30); m.crate(-20, -44, 2.6, F, 12)
    m.tubelamp(-31, F-1.0, -48, 'x', 28)
    m.walllamp((-20, S+5.6, k1), 180, 26, (1.0, 0.62, 0.34)); m.walllamp((-36, S+5.6, -40.9), 0, 26, (1.0, 0.62, 0.34))
    m.tubelamp(-30, top-0.4, -30, 'z', 32, (1.0, 0.8, 0.55)); m.tubelamp(-41, top-0.4, -50, 'z', 24, (1.0, 0.8, 0.55), False)
    # Neon sign above the corner
    m.sign((x1+0.02, F+7.2, z1-1.5), 90, 9, 2.6, 'detail_neonred')
    m.light((x1+2.6, F+8.0, z1-6), 30, (1.0, 0.12, 0.10))

    # Alley between the bar and the next house, z -68..-60, and the courtyard
    m.facade((-78, S, -68), R, 61, 30, 'plaster', ground='boards', lit=0.08, openings=[(30, 0, 34, 6, 'door')])
    m.facade((-17, S, -68), N, 27, 30, 'plaster', lit=0.12)
    m.floor(-78, -E, -17, -68, S+30, 'concrete')
    m.facade((-78, S, -15), N, 80, 27, 'cracked', lit=0.10, openings=[(8, 0, 12, 6, 'door'), (47.4, 0, 52.8, 7, 'way')])
    tunnel(m, -94.4, -78.6, -67.8, -62.4, 7)
    m.facade((-95, -1, -80), D, 65, 28.5, 'plaster', lit=0.1, openings=[(12.2, 1.5, 17.6, 8.5, 'way')])
    m.floor(-E, -E, -78, -15, S+27, 'concrete')
    m.wall((-E, S, -15), R, E-78, 27, 'cracked', [(3, 2.6, 6, 7.2, 'boards'), (10, 2.6, 13, 7.2, 'window'), (3, 11, 6, 15.6, 'lit'), (10, 11, 13, 15.6, 'window'), (3, 19, 6, 23.6, 'window'), (10, 19, 13, 23.6, 'window')])
    # House above the gateway, x -78..-45, z -30..-15, gate x -66..-57
    gate = (12, 0, 21, 8.0, 'hole')
    m.facade((-78, S, -15), R, 33, 28, 'stone', lit=0.14, openings=[gate])
    m.facade((-45, S, -30), L, 33, 28, 'plaster', lit=0.1, openings=[(33-21, 0, 33-12, 8.0, 'hole')])
    m.poly([(-66, S, -15.6), (-66, S, -29.4), (-66, S+8, -29.4), (-66, S+8, -15.6)], 'block')
    m.poly([(-57, S, -29.4), (-57, S, -15.6), (-57, S+8, -15.6), (-57, S+8, -29.4)], 'block')
    m.ceiling(-66, -29.4, -57, -15.6, S+8, 'plaster')
    m.floor(-78, -30, -45, -15, S+28, 'concrete')
    m.tubelamp(-61.5, S+8, -22, 'z', 26, (1.0, 0.8, 0.55))
    # Courtyard: shed, dumpsters, laundry, a wall lamp, a car
    m.box((-78, S, -62), (-66, S+6.5, -48), 'block', '-x-y', 'rust')
    m.box((-78.4, S+6.5, -62.4), (-65.4, S+6.9, -47.6), 'rust', '-x')
    m.rect((-66+0.03, S, -52), (0, 0, -5), (0, 5.2, 0), 'detail_shutter')
    m.crate(-64, -48.5, 3.4, S, 10)
    m.dumpster(-58, -66.2, 0, S); m.dumpster(-30, -66.2, 0, S)
    m.barrel(-63.5, -58, S); m.barrel(-62.3, -59.4, S, True)
    m.prop('coveredcar', -71, -39.5, -12, S)
    m.prop('trashcan', -46.5, -61.4, 0, S); m.prop('trashbag', -44.9, -61, 30, S, 1.1, False); m.prop('trashbag', -52.6, -49, 130, S, 1.3, False); m.prop('trashcan2', -26.5, -66.8, 10, S)
    m.prop('trashbag', -33.8, -66.7, 80, S, 1.2, False); m.prop('tyre', -64.7, -53.6, 20, S, 1.1, False, 90); m.prop('tyre', -64.6, -53.8, 50, S+0.45, 1.1, False, 90); m.prop('tyre', -65.45, -60.6, 0, S, 1.1, False, -14)
    m.prop('handtruck', -68.6, -46.8, 180, S); m.prop('generator', -76.4, -46, 90, S, 1.2); m.prop('planter', -76.9, -31.6, 90, S); m.prop('plasticchair', -73.6, -45.6, 40, S); m.prop('plasticchair', -71, -44.6, -100, S, 1, False, 90)
    m.prop('woodcrate', -53.4, -46, 78, S); m.prop('utility', -56.2, -31, 180, S-0.2); m.prop('propane', -76.8, -43.4, 0, S)
    m.ivy((-78, S, -33), N, 9, 13, 420); m.ivy((-55, S, -30), L, 10, 11, 380); m.ivy((-62, S, -68), R, 8, 15, 420)
    weeds(m, [(-77.3, -31, -77.3, -47), (-62, -67.3, -35, -67.3), (-56, -30.8, -47, -30.8), (-45.6, -33, -45.6, -47)], S, 26)
    for z in (-36, -43):
        m.cable((-78, 18, z), (-45, 17, z+1.5), 1.6, 0.05)
    m.walllamp((-77.9, S+7.5, -44), 90, 30); m.walllamp((-44+0.0-1.1, S+7.0, -50), -90, 28); m.walllamp((-22, S+7.2, -67.9), 0, 26)
    m.acunit((-40, S+10, -67.95), 0); m.acunit((-58, S+18, -67.95), 0); m.acunit((-45.05, S+12, -37), -90)
    # Wooden balcony at the back door of the upper floor, with stairs into the courtyard
    m.box((-51.5, F-0.5, -36.5), (-45, F, -30), 'planks', '+x')
    for z in (-36.1, -30.4):
        m.box((-51.3, S, z-0.25), (-50.8, F-0.5, z+0.25), 'wood', '-y+y')
    m.rail((-51.5, F, -30.1), (-51.5, F, -36.5), 2.3, True, 'detail_wood')
    m.push((-51.5, S, -36.5), 180)
    m.pop()
    m.push((-45.3, S, -50.5), 180) # up to the south
    m.stairs(0, 0, 5.8, 14, F-S, 'planks')
    m.pop()
    m.rail((-51.3, S, -50.5), (-51.3, F, -36.5), 2.3, True, 'detail_wood')
    m.spawn(-60, S+2.5, -40); m.spawn(-55, S+2.5, -64); m.spawn(-54, S+2.5, -38); m.spawn(-30, S+2.5, -28); m.spawn(-34, F+2.5, -46)


def bridge(m):
    m.box((-17, F-1.0, -40), (17, F, -34), 'concrete', '+x-x')
    for z in (-40, -34):
        s = -1 if z < -37 else 1
        m.box((-17, F, z-0.25), (17, F+2.0, z+0.25), 'concrete', '+x-x')
        m.box((-17, F+2.0, z-0.4), (17, F+2.3, z+0.4), 'detail_rust', '+x-x')
        for i in range(12): # ribs, as in an old factory
            x = -16.2 + i*2.95
            m.box((x-0.25, F-1.6, z-0.55), (x+0.25, F+2.0, z+0.55), 'detail_concrete')
        m.box((-17, F-1.9, z-0.35), (17, F-1.0, z+0.35), 'detail_rust', '+x-x')
    for i in range(8):
        x = -14.5 + i*4.1
        m.box((x-0.2, F-1.5, -40), (x+0.2, F-1.0, -34), 'detail_rust', '+y')
    m.tubelamp(0, F-1.5, -37, 'x', 30, (1.0, 0.75, 0.45))
    m.rect((17, F-1.2, -40.3), (0, 0, 6.6), (0, 1.2, 0), 'concrete')    # the edge of the deck behind it
    for x, w, part in ((-6.4, 2.0, (0.03, 0.405, 0.46, 0.965)), (-3.6, 3.0, (0.485, 0.565, 0.965, 0.975)), (0.4, 3.0, (0.035, 0.03, 0.455, 0.375)), (4.3, 2.1, (0.5, 0.025, 0.955, 0.545))):
        m.sign((x, F-0.9, -33.4), 0, w, 2.5, 'detail_posters', part=part)


def northeast(m):
    """Parking garage x 17..75, z -75..-15"""
    x0, x1, z0, z1 = 17, 75, -75, -15
    m.floor(10, -E, E, -9, S, 'pavement', 22)
    m.floor(x0+0.5, z0, x1, z1-0.5, S+0.03, 'concrete', 20)
    # Upper deck with a hole for the ramp, x 60..72, z -62..-30
    for a, b, c, d in ((x0, z0, 60, z1), (72, z0, x1, z1), (60, z0, 72, -62), (60, -30, 72, z1)):
        m.floor(a, b, c, d, F, 'concrete', 20)
        m.ceiling(a, b, c, d, F-1.2, 'concrete', 20)
    m.rect((60, F-1.2, -62), (12, 0, 0), (0, 1.2, 0), 'concrete')
    m.rect((72, F-1.2, -30), (-12, 0, 0), (0, 1.2, 0), 'concrete')
    m.poly([(60, F-1.2, -30), (60, F-1.2, -62), (60, F, -62), (60, F, -30)], 'concrete')
    m.poly([(72, F-1.2, -62), (72, F-1.2, -30), (72, F, -30), (72, F, -62)], 'concrete')
    # The ramp: from z -30 (ground) up to z -62
    m.poly([(60, S, -30), (72, S, -30), (72, F, -62), (60, F, -62)], 'concrete')
    m.poly([(60, S, -62), (60, S, -30), (60, F, -62)], 'concrete')
    m.poly([(72, S, -30), (72, S, -62), (72, F, -62)], 'concrete')
    m.rect((72, S, -62), (-12, 0, 0), (0, F-S-1.2, 0), 'concrete')
    for x in (60, 72):
        m.rail((x, F, -61.5), (x, F, -30), 2.3, True, 'detail_metal')
    m.rail((60, F, -30), (72, F, -30), 2.3, True, 'detail_metal')
    # Columns and beams
    for i in range(5):
        for j in range(5):
            x, z = x0+0.9 + i*(x1-x0-1.8)/4, z0+0.9 + j*(z1-z0-1.8)/4
            if 59 < x < 73 and -63 < z < -29:
                continue
            m.box((x-0.9, S, z-0.9), (x+0.9, F-1.2, z+0.9), 'concrete', '+y-y')
            for k in range(3): # black and yellow would be nicer, but the paint is old
                m.box((x-0.94, S+0.5+k*0.9, z-0.94), (x+0.94, S+0.95+k*0.9, z+0.94), 'detail_paint', '+y-y')
    for j in range(5):
        z = z0+0.9 + j*(z1-z0-1.8)/4
        m.box((x0, F-1.9, z-0.45), (59.5, F-1.2, z+0.45), 'detail_concrete', '+y')
    # Parapets. In the west, there is a gap for the bridge
    def parapet(a, b):
        ax, az, bx, bz = min(a[0], b[0]), min(a[1], b[1]), max(a[0], b[0]), max(a[1], b[1])
        m.box((ax-0.3, F-1.2, az-0.3), (bx+0.3, F+1.9, bz+0.3), 'concrete')
        m.box((ax-0.4, F+1.9, az-0.4), (bx+0.4, F+2.1, bz+0.4), 'detail_rust')
    parapet((x0, z1), (x1, z1)); parapet((x0, z1), (x0, -33.7)); parapet((x0, -40.3), (x0, -68)); parapet((x0, -73), (x0, z0))
    parapet((x1, z0), (x1, z1)); parapet((x0, z0), (x1, z0))
    # Low walls on the ground, with entrances at the main street (z -32..-20) and the other street (x 40..56)
    def low(a, b):
        ax, az, bx, bz = min(a[0], b[0]), min(a[1], b[1]), max(a[0], b[0]), max(a[1], b[1])
        m.box((ax-0.3, S, az-0.3), (bx+0.3, S+2.2, bz+0.3), 'concrete', '-y')
    low((x0, z0+1.8), (x0, -46)); low((x0, -42), (x0, -33)); low((x0+1.8, z1), (38, z1)); low((58, z1), (x1, z1))
    for x in (38.6, 57.4):
        m.tube([(x, S, z1), (x, S+2.6, z1)], 0.35, 'detail_rust', 8, True)
    m.tube([(38.6, S+2.0, z1+0.6), (46, S+7.2, z1+0.6)], 0.14, 'detail_whitemetal', 6, True) # broken barrier
    m.box((58.5, S, -14), (61, S+5.2, -11.5), 'metal', '-y')                          # ticket box
    m.rect((58.8, S+2.4, -11.47), (1.9, 0, 0), (0, 2, 0), 'detail_panecold', True)
    # Parking lots
    for i in range(7):
        x = 21 + i*5.4
        for z, h in ((-73, S), (-73, F), (-27, F)):
            m.rect((x, h+0.05, z+9), (0.25, 0, 0), (0, 0, -9), 'detail_paint')
    m.prop('coveredcar', 23.8, -68.5, 0, S+0.03); m.prop('tyre', 28.6, -73, 30, S, 1.1, False, 90); m.prop('carton', 20, -16.5, 30, S, 1.6); m.car(40, -69, -92, 'white', S+0.03); m.car(50.5, -68, 84, 'red', S+0.03, True)
    m.car(39.2, -52.8, 14, 'green', S+0.03)
    m.car(29.3, -69, 91, 'red', F); m.car(45.5, -22.5, -87, 'white', F, True); m.prop('coveredcar', 50, -50, 120, F); m.prop('cementbag', 33, -18, 20, F); m.prop('cementbag', 33.2, -18.2, 100, F+0.4); m.prop('generator', 36.4, -17.3, 5, F, 1.2); m.prop('tyre', 72.9, -27.6, 70, F, 1.1, False, 90); m.prop('trashbag', 19, -74, 0, F, 1.2, False)
    weeds(m, [(18, -16.2, 60, -16.2), (18.2, -60, 18.2, -42)], F, 16)
    m.barrier(30, -55, 10, F); m.barrier(38, -35, 84, F); m.barrier(66, -24, 4, S); m.barrel(70, -71, F); m.barrel(71.5, -69.5, F)
    m.crate(22, -18.5, 3, F, 20); m.crate(25.5, -18.3, 2.4, F, 3)
    for x, z, on in ((28, -28, True), (46, -28, False), (28, -60, False), (46, -60, True), (54, -42, True)):
        m.tubelamp(x, F-1.2, z, 'x', 32, on=on)
    # Lamp posts on the deck
    for x, z, a in ((46, -73, -90), (73, -40, 180)):
        m.streetlamp(x, z, a, F)
    # A ladder from the alley behind the corner up to the deck
    m.ladders.append(((x0-0.9, S, -72.7), (x0-0.3, F, -68.3), (1, 0)))
    for z in (-71.9, -69.1):
        m.tube([(x0-0.7, S, z), (x0-0.7, F+2.6, z)], 0.1, 'detail_rust', 5)
    for i in range(12):
        m.tube([(x0-0.7, S+0.8+i*0.95, -71.9), (x0-0.7, S+0.8+i*0.95, -69.1)], 0.07, 'detail_rust', 4)
    m.box((x0-0.3, S, -73.3), (x0+0.3, F-1.2, -67.7), 'concrete', '-y+y')
    m.box((x0-0.3, F-1.2, -73.3), (x0+0.3, F, -67.7), 'concrete', '-y')
    # Houses around
    m.facade((10+7, S, -E), D, E-75.3, 30, 'brick')
    m.facade((17, S+0, -75.3), R, 58.4, 30, 'brick', lit=0.1, ground='none')
    m.floor(17, -E, 76, -75.3, S+30, 'concrete')
    m.facade((75.3, S, -E), D, E-15, 26, 'cracked', lit=0.12, ground='none')
    m.floor(75.3, -E, E, -15, S+26, 'concrete')
    m.facade((75.3, S, -15), R, E-75.3, 26, 'cracked')
    m.spawn(30, S+2.5, -40); m.spawn(55, S+2.5, -70); m.spawn(25, F+2.5, -50); m.spawn(66, F+2.5, -68)


def southeast(m):
    """Yard x 17..75, z 15..32, and the warehouse x 27..75, z 32..82"""
    m.floor(10, 9, E, E, S, 'pavement', 22)
    x0, x1, z0, z1, h = 27, 75, 32, 82, 20.0
    gate = (18, 0, 30, 9.0, 'hole')
    m.thickwall((x1, S, z0), L, x1-x0, h, 'brick', 'block', [gate, (4, 11, 14, 15, 'window'), (34, 11, 44, 15, 'cold'), (19, 11, 29, 15, 'window')], top=False)
    m.thickwall((x0, S, z0), D, z1-z0, h, 'brick', 'block', [(8, 0, 14, 6, 'hole'), (34, F-S, 40, F-S+6, 'hole'), (16, 11, 28, 15, 'window')], top=False)
    m.wall((x1-1, S, z1-1), L, x1-x0-2, h, 'block')
    m.wall((x1-1, S, z0+1), D, z1-z0-2, h, 'block')
    m.floor(x0+1, z0+1, x1-1, z1-1, S+0.03, 'concrete', 16)
    m.ceiling(x0+1, z0+1, x1-1, z1-1, S+h-0.5, 'rust', 16)
    m.floor(x0, z0, x1, z1, S+h, 'concrete', 24)
    for i in range(6): # roof beams
        z = z0+4 + i*8.4
        m.box((x0+1, S+h-1.7, z-0.2), (x1-1, S+h-1.5, z+0.2), 'detail_rust')
        m.box((x0+1, S+h-0.8, z-0.2), (x1-1, S+h-0.5, z+0.2), 'detail_rust')
        for k in range(12):
            x = x0+2 + k*3.8
            m.tube([(x, S+h-1.6, z), (x+1.9, S+h-0.6, z), (x+3.8, S+h-1.6, z)], 0.1, 'detail_rust', 4)
    # Half open roll-up door
    m.box((x1-30, S+7.0, z0-0.25), (x1-18, S+9.0, z0), 'shutter')
    # Gallery along the west and the south wall, 6 wide
    gx, gz = x0+8.5, z1-8.5
    m.box((x0+1, F-0.5, z0+10), (gx, F, z1-1), 'plate', '-x+z', 'plate')
    m.box((gx, F-0.5, gz), (x1-7, F, z1-1), 'plate', '-x+z', 'plate')
    m.rail((gx, F, z0+10), (gx, F, gz)); m.rail((gx, F, gz), (x1-7, F, gz)); m.rail((x0+1, F, z0+10), (gx, F, z0+10))
    for z in (44, 56, 68):
        m.box((gx-0.6, S, z-0.3), (gx, F-0.5, z+0.3), 'rust', '+y-y')
    for x in (46, 58):
        m.box((x-0.3, S, gz), (x+0.3, F-0.5, gz+0.6), 'rust', '+y-y')
    # Stairs to the gallery at the east wall, up to the south
    m.push((x1-7, S, gz-18), 180)
    m.stairs(-6, 0, 6, 18, F-S, 'plate')
    m.pop()
    m.box((x1-7, F-0.5, gz), (x1-1, F, z1-1), 'plate', '+x+z-x', 'plate')
    m.rail((x1-7, S, gz-18), (x1-7, F, gz))
    # Shelves and crates
    for x in (41, 51):
        for z in (44, 57):
            for hh in (0.3, 4.0, 7.7):
                m.box((x-1.6, S+hh, z), (x+1.6, S+hh+0.25, z+10), 'detail_planks')
                for k in range(4):
                    if m.rnd.random() < 0.65:
                        s = 1.4 + m.rnd.random()
                        m.push((x, S+hh+0.25, z+1.5+k*2.4), m.rnd.random()*20-10)
                        m.box((-s/2, 0, -s/2), (s/2, s, s/2), 'detail_crate', '-y', picture=True)
                        m.pop()
            for px in (x-1.6, x+1.45):
                for pz in (z, z+4.9, z+9.85):
                    m.box((px, S, pz), (px+0.15, S+11, pz+0.15), 'detail_bluemetal')
            m.clipbox((x-1.6, S, z), (x+1.6, S+11, z+10))
    m.crate(60, 46, 4, S, 12); m.crate(64.5, 44.5, 4, S, -5); m.crate(62, 45.2, 3, S+4, 30); m.crate(30.6, 38.6, 3, S, 15); m.crate(58, 70, 4, S, 40)
    m.prop('shelves', 32.2, 34.4, 0, S, 1.3); m.prop('shelves', 39.5, 34.4, 0, S, 1.3); m.prop('handtruck', 56, 50, 30, S); m.prop('generator', 72, 47, 90, S, 1.3); m.prop('propane', 72.6, 50, 0, S)
    m.prop('woodcrate', 64, 52, 20, S, 1.3); m.prop('carton', 49, 72, 40, S, 1.5); m.prop('carton', 50.5, 73, 10, S, 1.3); m.prop('cementbag', 42, 38, 75, S); m.prop('cementbag', 42.2, 38.2, 95, S+0.4); m.prop('sofa', 30.6, 79.9, 180, F); m.prop('tv', 33.8, 79.9, 200, F)
    m.barrel(72.9, 36.6, S); m.barrel(73, 38.5, S, True); m.barrel(71.4, 35, S)
    for x, z, on in ((38, 50, True), (58, 40, True), (58, 64, True), (38, 70, False)):
        m.tube([(x, S+h-1.6, z), (x, S+14.2, z)], 0.05, 'detail_black', 4)
        m.tube([(x, S+14.2, z), (x, S+13.2, z)], [0.3, 1.1], 'detail_metal', 10)
        m.rect((x-0.6, S+13.25, z-0.6), (1.2, 0, 0), (0, 0, 1.2), 'detail_lamp' if on else 'detail_pane', True)
        if on: m.light((x, S+12.4, z), 36, (1.0, 0.80, 0.52))
    # Yard: fence at the street with two gaps, containers
    for a, b in ((24, 40), (50, 75)):
        m.rail((a, S, 15.5), (b, S, 15.5), 6.4, True, 'detail_rust')
        for i in range(int((b-a)/0.9)):
            m.tube([(a+0.45+i*0.9, S, 15.5), (a+0.45+i*0.9, S+6.9, 15.5)], 0.06, 'detail_rust', 3)
    m.container(31, 24.5, 8, 'containerblue', S, 11); m.container(66, 20, 2, 'containerred', S); m.container(65.2, 20.3, -3, 'containerblue', S+6.0)
    m.container(69, 27.6, 1, 'containerred', S, 11)
    m.crate(57.2, 24, 3.2, S, 14)
    m.dumpster(20.0, 46, 90, S); m.rubble(21, 74, 4, S); m.prop('trashbag', 19, 42.4, 0, S, 1.3, False); m.prop('trashbag', 19.4, 41, 70, S, 1.1, False); m.prop('tyre', 30, 30, 0, S, 1.1, False, 90); m.prop('tyre', 30.1, 30.1, 30, S+0.45, 1.1, False, 90); m.prop('tyre', 30, 29.9, 70, S+0.9, 1.1, False, 90)
    weeds(m, [(28, 31.4, 44, 31.4), (26.4, 33, 26.4, 46), (17.6, 20, 17.6, 80), (74.4, 17, 74.4, 30), (24, 16.1, 40, 16.1)], S, 46)
    m.ivy((27, S, 62), D, 9, 14, 420)
    m.walllamp((x1-15, S+10.3, z0-0.05), 180, 34); m.walllamp((x0-0.05, S+7.5, z0+11), -90, 28); m.walllamp((x0-0.05, F+6.2, z0+30.2), -90, 30)
    # Outside of the upper door: platform and stairs down into the alley x 17..27
    m.box((x0-7, F-0.5, 66), (x0, F, 72), 'plate', '+x')
    m.rail((x0-7, F, 66), (x0-7, F, 72)); m.rail((x0-7, F, 72), (x0, F, 72))
    m.push((x0-7, S, 48), 180)
    m.stairs(-7, 0, 7, 18, F-S, 'plate')
    m.pop()
    m.rail((x0-7, S, 48), (x0-7, F, 66))
    # The roof: a ladder from the alley. The gaps of the parapet are for everybody who can jump
    t = S+h
    m.ladders.append(((x0-0.9, S, 74.8), (x0-0.3, t, 79.2), (1, 0)))
    for z in (75.6, 78.4): m.tube([(x0-0.6, S, z), (x0-0.6, t+2.6, z), (x0+0.8, t+2.6, z), (x0+0.8, t, z)], 0.1, 'detail_rust', 5)
    for i in range(21): m.tube([(x0-0.6, S+0.8+i*0.95, 75.6), (x0-0.6, S+0.8+i*0.95, 78.4)], 0.07, 'detail_rust', 4)
    for a, b, c, d in ((x0, z0, 44, z0+0.6), (52, z0, x1, z0+0.6), (x0, z0+0.6, x0+0.6, 66), (x0, 72, x0+0.6, 74.4), (x0, 79.6, x0+0.6, z1)):
        m.box((a, t, b), (c, t+1.7, d), 'brick', '-y')
        m.box((a-0.1, t+1.7, b-0.1), (c+0.1, t+1.95, d+0.1), 'detail_concrete')
    for x, z in ((38, 46), (60, 70)):
        m.box((x-2.5, t, z-1.8), (x+2.5, t+2.6, z+1.8), 'metal', '-y'); m.box((x-2.7, t+2.6, z-2.0), (x+2.7, t+2.8, z+2.0), 'detail_rust')
        m.rect((x-2.0, t+0.5, z+1.82), (4.0, 0, 0), (0, 1.7, 0), 'detail_vent', True)
    m.airbox(50, 60, 0, t, 1.35, True); m.airbox(54, 60, 0, t, 1.35, True); m.prop('woodcrate', 68, 40, 70, t, 1.3); m.prop('plasticchair', 46, 36, 190, t); m.prop('trashbag', 30, 50, 0, t, 1.2, False)
    for x, z in ((34, 62), (70, 55)): m.tube([(x, t, z), (x, t+2.4, z), (x, t+2.6, z)], [0.5, 0.5, 0.7], 'detail_metal', 10, True)
    weeds(m, [(28, 33, 74, 33), (28, 34, 28, 64), (30, 81.4, 74, 81.4)], t, 24)
    m.poly([(75, S+24, 82), (17, S+24, 82), (17, 74, 82), (75, 74, 82)], 'fence_metal')     # the houses in the south are out of bounds
    # Houses: corner at the main street is only a wall, x 17; the south end
    m.facade((27, S, 82), L, 10, 24, 'plaster', lit=0.2)
    m.facade((17, S, 82), D, E-82, 24, 'plaster', lit=0.2)
    m.floor(17, 82, 75, E, S+24, 'concrete')
    m.facade((75, S+h, 82), L, 48, 24-h, 'plaster', cornice=False, ground='none')
    m.facade((75, S, 15), D, 80, 30, 'brick', lit=0.1, ground='none')
    m.facade((E, S, 15), L, E-75, 30, 'brick')
    m.floor(75, 15, E, E, S+30, 'concrete')
    m.spawn(45, S+2.5, 25); m.spawn(60, S+2.5, 55); m.spawn(34, S+2.5, 62); m.spawn(22, S+2.5, 78); m.spawn(52, F+2.5, 78)


def southwest(m):
    """Square x -72..-10, z 9..66, with arcades in the south"""
    m.floor(-E, 9, -10, E, S, 'pavement', 20)
    # Arcades: the house stands on columns, z 66..74
    w = 62
    bays = 7
    step = w/bays
    m.facade((-10-7, S+10, 66), L, w-7, 24, 'stone', first=2.4, lit=0.16, pipes=False)
    for i in range(bays+1):
        x = -72 + i*(w-7)/bays
        m.box((x-1.1 if i else x, S, 66), (x+1.1 if i < bays else x, S+10, 68.2), 'stone', '+y-y')
        m.box((x-1.35 if i else x, S, 65.75), (x+1.35 if i < bays else x, S+1.1, 68.4), 'detail_concrete', '-y')
        m.box((x-1.35 if i else x, S+7.2, 65.75), (x+1.35 if i < bays else x, S+7.9, 68.4), 'detail_concrete')
        if i < bays: # the arch
            import math
            a, b = x+1.1, x+(w-7)/bays-1.1
            mid, r = (a+b)/2, (b-a)/2
            pts = [(mid - r*math.cos(math.pi*k/10), S+7.9+min(r, 2.0)*math.sin(math.pi*k/10)) for k in range(11)]
            for (xa, ya), (xb, yb) in zip(pts, pts[1:]):
                m.poly([(xb, yb, 66), (xa, ya, 66), (xa, S+10, 66), (xb, S+10, 66)], 'stone')
                m.poly([(xa, ya, 68.2), (xb, yb, 68.2), (xb, S+10, 68.2), (xa, S+10, 68.2)], 'stone')
                m.poly([(xa, ya, 66), (xb, yb, 66), (xb, yb, 68.2), (xa, ya, 68.2)], 'stone')
    m.ceiling(-72, 68.2, -17, 75, S+10, 'plaster')
    shops = [(3+i*7.7, 0 if i in (2, 5) else 1.2, 3+i*7.7+5, 6.5, k) for i, k in enumerate(('shutter', 'boards', 'door', 'shutter', 'boards', 'door', 'shutter'))]
    m.wall((-17, S, 75), L, w-7, 10, 'plaster', shops)
    m.floor(-72, 66, -17, E, S+34, 'concrete')
    m.facade((-17, S+10, E), N, E-66, 24, 'stone', first=2.4, lit=0.16, pipes=False)
    m.wall((-17, S, E), N, E-75, 10, 'stone', [(6, 2, 9, 6.6, 'boards')])
    m.sign((-38, S+8.0, 74.9), 180, 7, 1.9, 'detail_neonteal')
    m.light((-41.5, S+7.4, 71.5), 28, (0.10, 0.85, 0.75))
    m.walllamp((-60, S+7.5, 74.9), 180, 26); m.walllamp((-24, S+7.5, 74.9), 180, 26)
    # Houses in the west
    m.facade((-72, S, E), N, E-15, 32, 'plaster', lit=0.14, openings=[(50, 0, 54, 6, 'door'), (20.3, 0, 26.5, 7, 'way')])
    tunnel(m, -94.4, -72.6, 68.5, 74.7, 7)
    m.facade((-95, -1, 15), D, 65, 33.5, 'cracked', lit=0.12, openings=[(53.5, 1.5, 59.7, 8.5, 'way')])
    m.wall((-72, S, 15), L, E-72, 32, 'plaster', [(4+k*7, 2.6+j*8, 7+k*7, 7.2+j*8, 'window' if (j+k) % 3 else 'lit') for k in range(3) for j in range(3)])
    m.floor(-E, 15, -72, E, S+32, 'concrete')
    # Monument in the middle
    cx, cz = -42, 40
    for i, (r, h) in enumerate(((7.5, 0.5), (6.2, 1.0), (5.0, 1.5))):
        m.tube([(cx, S+h-0.5, cz), (cx, S+h, cz)], r, 'stone', 8, True)
    m.box((cx-1.7, S+1.5, cz-1.7), (cx+1.7, S+6, cz+1.7), 'stone', '-y')
    m.box((cx-2.1, S+6, cz-2.1), (cx+2.1, S+6.6, cz+2.1), 'concrete')
    m.poly([(cx-1.1, S+6.6, cz+1.1), (cx+1.1, S+6.6, cz+1.1), (cx+0.7, S+16, cz+0.7), (cx-0.7, S+16, cz+0.7)], 'stone')
    for a in range(1, 4):
        m.push((cx, 0, cz), a*90)
        m.poly([(-1.1, S+6.6, 1.1), (1.1, S+6.6, 1.1), (0.7, S+16, 0.7), (-0.7, S+16, 0.7)], 'stone')
        m.pop()
    for a in range(4):
        m.push((cx, 0, cz), a*90)
        m.poly([(-0.7, S+16, 0.7), (0.7, S+16, 0.7), (0, S+17.4, 0)], 'stone')
        m.pop()
    for a in range(4):
        m.push((cx, S, cz), a*90+45)
        m.bench(0, 11.5, 180)
        m.pop()
    # Trees in stone boxes
    for x, z in ((-62, 24), (-62, 54), (-24, 24), (-24, 56), (-43, 21)):
        m.box((x-2.2, S, z-2.2), (x+2.2, S+1.3, z+2.2), 'concrete', '-y', 'bark')
        m.tree(x, z, S+1.2, 13 + 3*m.rnd.random())
    # Kiosk
    m.box((-34, S, 51), (-27, S+6.2, 57), 'greenmetal', '-y')
    m.box((-35, S+6.2, 50), (-26, S+6.7, 58), 'metal')
    m.rect((-33, S+2.2, 57.04), (5, 0, 0), (0, 3, 0), 'detail_shutter'); m.rect((-28, S+2.2, 50.96), (-5, 0, 0), (0, 3, 0), 'detail_black')
    m.sign((-26.95, S+1.4, 56.4), 90, 4.6, 3.4, 'detail_posters')
    m.prop('tyre', -30, 64, 10, S, 1.1, False, 90); m.prop('trashcan', -25.6, 51.9, 90, S); m.prop('trashcan2', -52, 64.6, 0, S); m.prop('trashbag', -50.6, 64.5, 0, S, 1.2, False)
    m.prop('carton', -47, 73.9, 12, S, 1.5); m.prop('carton', -45.2, 74, 80, S, 1.3); m.prop('gnome', -60, 54, 200, S+1.3, 1, False); m.prop('planter', -65, 74.2, 0, S, 1.3); m.prop('planter', -20, 74.2, 0, S, 1.3)
    m.ivy((-72, S, 46), N, 12, 19, 620); m.ivy((-72, S, 64), N, 6, 9, 220)
    weeds(m, [(-71.4, 16, -71.4, 64), (-37, 34, -47, 34), (-37, 46, -47, 46), (-70, 65.3, -18, 65.3)], S, 50)
    m.streetlamp(-54, 33, 30, S); m.streetlamp(-29, 42, 200, S)
    m.car(-20, 36, 105, 'red', S); m.rubble(-66, 62, 3.5, S)
    m.barrier(-50, 13, 4, S); m.barrier(-58, 13.3, -5, S); m.barrier(-36, 12.6, 2, S)
    m.spawn(-50, S+2.5, 58); m.spawn(-66, S+2.5, 38); m.spawn(-45, S+2.5, 71); m.spawn(-30, S+2.5, 32); m.spawn(-15, S+2.5, 62)


PATHS = [((-95, 0), (-118, 0), (-140, -3)), ((-140, -3), (-120, -45), (-95, -65.1)), ((-140, -3), (-122, 48), (-95, 71.6)),
         ((-140, -3), (-172, -34)), ((-140, -3), (-166, 30), (-122, 48))]


def path_distance(x, z):
    """To the next path of the park, < 0: on a place"""
    best = min(math.hypot(x+140, z+3)-7.5, math.hypot(x+174, z+40)-9.5)
    for line in PATHS:
        for (ax, az), (bx, bz) in zip(line, line[1:]):
            dx, dz = bx-ax, bz-az
            t = min(1, max(0, ((x-ax)*dx+(z-az)*dz)/(dx*dx+dz*dz)))
            best = min(best, math.hypot(x-ax-t*dx, z-az-t*dz) + 1.1*math.sin(x/9)*math.cos(z/7)*min(1, max(0, (-97-x)/10)))
    return best


def ground(x, z):
    """Height of the park"""
    d = path_distance(x, z)
    w = min(1, max(0, (d-3)/13))
    w = w*w*(3-2*w)
    gate = min(1, max(0, (-96-x)/13, (abs(z)-10)/5))     # flat at the gate to the street
    return S*min(1, max(0, (abs(z)-9)/35)) + gate*w*max(0.4, 3.2 + 2.6*math.sin(x/13+1)*math.cos(z/16) + 1.5*math.sin(z/9+x/21))


GRID = (32, 54)     # squares of the park


def soil_height(x, z):
    """Like ground(), but for the triangles that are really there: the hills are a bit flatter"""
    nx, nz = GRID
    u, v = (x-W-3)/(-95-W-3)*nx, (z+80)/160*nz
    i, j = min(nx-1, max(0, int(u))), min(nz-1, max(0, int(v)))
    u, v = min(1, max(0, u-i)), min(1, max(0, v-j))
    h = lambda a, b: ground(W+3 + (-95-W-3)*(i+a)/nx, -80 + 160*(j+b)/nz)
    d, c, a, b = h(0, 0), h(1, 0), h(0, 1), h(1, 1)
    if (i+j) % 2: return d + (c-d)*u + (a-d)*v if u+v < 1 else b + (a-b)*(1-u) + (c-b)*(1-v)     # the same edges as in park()
    return d + (c-d)*u + (b-c)*v if u > v else d + (b-a)*u + (a-d)*v


def park(m):
    """x -192..-95, z -80..80"""
    # The ground: a grid, the paths are cut out of it
    nx, nz = GRID
    px = lambda i: W+3 + (-95-W-3)*i/nx
    pz = lambda j: -80 + 160*j/nz
    WIDTH = 3.4
    grid = {(i, j): (path_distance(px(i), pz(j))-WIDTH, (px(i), ground(px(i), pz(j)), pz(j))) for i in range(nx+1) for j in range(nz+1)}
    m.sheet = 'park'
    def soil(c):
        for s, name in ((1, 'leafground'), (-1, 'gravel')):
            q = []
            for (da, a), (db, b) in zip(c, c[1:]+c[:1]):
                if da*s > 0: q.append(a)
                if da*db < 0: q.append(tuple(u+(v-u)*da/(da-db) for u, v in zip(a, b)))
            size = 9 if s > 0 else 8
            if len(q) > 2: m.poly(q, name, [(p[0]/size, -p[2]/size) for p in q])
    for i in range(nx):
        for j in range(nz):
            a, b, c, d = grid[i, j+1], grid[i+1, j+1], grid[i+1, j], grid[i, j]
            if (i+j) % 2: soil([a, b, c]); soil([a, c, d])
            else: soil([a, b, d]); soil([b, c, d])
    m.sheet = None
    # The border: a wall with a fence in the west, houses in the north and in the south
    x = W+3
    m.wall((x, -1, 80), N, 160, 9.5, 'brick')
    m.ledge((x, 8.1, 80), N, 160, 0.5, 0.5); m.floor(x-1.5, -80, x, 80, 8.5, 'concrete', 30)
    for i in range(80):
        z = -79 + i*2
        m.tube([(x-0.6, 8.5, z), (x-0.6, 11.0, z), (x-0.6, 11.5, z)], [0.09, 0.09, 0.0], 'detail_black', 4)
    for h in (9.0, 10.6): m.box((x-0.7, h, -80), (x-0.5, h+0.15, 80), 'detail_black')
    m.poly([(x, 8.5, 80), (x, 8.5, -80), (x, 74, -80), (x, 74, 80)], 'fence_metal')
    for z in range(-72, 80, 13): m.tree(x-2.2, z, 2, 15+4*m.rnd.random())
    m.facade((x, -1, -80), R, 45, 27, 'brick', lit=0.14, ground='boards'); m.facade((x+45, -1, -80), R, -95-x-45, 31, 'stone', lit=0.12, ground='boards')
    m.facade((-95, -1, 80), L, 50, 29, 'plaster', lit=0.12, ground='boards'); m.facade((-145, -1, 80), L, -145-x, 25, 'brick', lit=0.14, ground='boards')
    m.floor(x, -E, x+45, -80, 26, 'slates', 48); m.floor(x+45, -E, -95, -80, 30, 'slates', 48); m.floor(-145, 80, -95, E, 28, 'slates', 48); m.floor(x, 80, -145, E, 24, 'slates', 48)
    m.floor(-101, -16, -90, 16, -0.25, 'concrete')
    # Gate to the street
    for z in (-12, 12):
        s = 1 if z > 0 else -1
        m.box((-97.2, -1, z-3.0), (-94, 11, z+3.0), 'stone', '-y'); m.box((-97.6, 11, z-3.4), (-93.6, 11.8, z+3.4), 'concrete')
        m.streetlamp(-99.5, z+2.0*s, 180, ground(-99.5, z+2*s)-0.1, z > 0)
        for i in range(8): # one wing of the gate is open
            p = (-97-i*1.0, 0, s*(8.9+0.03*i))
            m.tube([p, add_y(p, 8.0+0.28*i), add_y(p, 8.7+0.28*i)], [0.1, 0.1, 0], 'detail_black', 4)
        for h in (0.8, 4.2, 7.4): m.tube([(-96.6, h, s*8.9), (-104.2, h, s*9.1)], 0.1, 'detail_black', 4)
        m.clipbox((-104.3, -1, s*9-0.15), (-97.2, 9, s*9+0.15), 'fence_metal')
    m.tube([(-95.6, 9.6, -9), (-95.6, 12.4, -4.5), (-95.6, 13.3, 0), (-95.6, 12.4, 4.5), (-95.6, 9.6, 9)], 0.16, 'detail_black', 5)
    m.tube([(-95.6, 8.8, -9), (-95.6, 11.5, -4.5), (-95.6, 12.3, 0), (-95.6, 11.5, 4.5), (-95.6, 8.8, 9)], 0.1, 'detail_black', 5)
    # Bandstand
    cx, cz, n = -140, -3, 8
    at = lambda k, r, y: (cx+r*math.cos(2*math.pi*(k+0.5)/n), y, cz-r*math.sin(2*math.pi*(k+0.5)/n))
    for k in range(n):
        m.poly([at(k, 7, -0.5), at(k+1, 7, -0.5), at(k+1, 7, 1.2), at(k, 7, 1.2)], 'stone')
        m.poly([(cx, 1.2, cz), at(k, 7, 1.2), at(k+1, 7, 1.2)], 'planks')
        m.poly([at(k, 7.9, 9.0), at(k+1, 7.9, 9.0), (cx, 13.5, cz)], 'slates'); m.poly([at(k+1, 7.9, 9.0), at(k, 7.9, 9.0), (cx, 9.0, cz)], 'planks')
        a, b = at(k, 6.5, 1.2), at(k+1, 6.5, 1.2)
        m.tube([a, add_y(a, 7.8)], 0.22, 'detail_metal', 8); m.clipbox((a[0]-0.25, 1.2, a[2]-0.25), (a[0]+0.25, 9, a[2]+0.25))
        if k % 2 == 0: m.rail(a, b, 2.0, True, 'detail_wood')
        m.tube([add_y(a, 7.2), add_y(b, 7.2)], 0.14, 'detail_metal', 5)
    m.tube([(cx, 13.3, cz), (cx, 14.4, cz), (cx, 15.4, cz)], [0.3, 0.2, 0.0], 'detail_metal', 6)
    m.tubelamp(cx, 9.0, cz, 'x', 34, (1.0, 0.76, 0.46))
    m.prop('plasticchair', cx-3, cz+2, 30, 1.2); m.prop('plasticchair', cx-1.2, cz+3.3, 80, 1.2, 1, False, 90); m.prop('chair', cx+2.4, cz-3, 200, 1.2)
    # House of the gardener: two doors
    x0, x1, z0, z1 = -184, -168, -52, -38
    y, h = 0.5, 7.0
    m.thickwall((x0, y-1.5, z1), R, 16, h+1.5, 'brick', 'plaster', [(8, 1.56, 13, 7.0, 'hole'), (2, 3.6, 5.5, 7.0, 'hole')], 0.8)
    m.thickwall((x1, y-1.5, z1), N, 14, h+1.5, 'brick', 'plaster', [(6.5, 1.56, 11.5, 7.0, 'hole')], 0.8)
    m.thickwall((x1, y-1.5, z0), L, 16, h+1.5, 'brick', 'plaster', [(6, 3.6, 10, 7.0, 'boards')], 0.8); m.thickwall((x0, y-1.5, z0), D, 14, h+1.5, 'brick', 'plaster', [(5, 3.6, 9, 7.0, 'lit')], 0.8)
    m.floor(x0+0.8, z0+0.8, x1-0.8, z1-0.8, y+0.06, 'tiles'); m.ceiling(x0+0.8, z0+0.8, x1-0.8, z1-0.8, y+h-0.2, 'planks')
    m.rect((x0-1, y+h, z1+1), (18, 0, 0), (0, 4.5, -8), 'slates'); m.rect((x1+1, y+h, z0-1), (-18, 0, 0), (0, 4.5, 8), 'slates')
    m.rect((x0-1, y+h-0.02, z0-1), (18, 0, 0), (0, 0, 16), 'planks')
    for xx, f in ((x0-1, False), (x1+1, True)):
        c = [(xx, y+h, z0-1), (xx, y+h, z1+1), (xx, y+h+4.5, z0+7)]
        m.poly(c[::-1] if f else c, 'planks')
    m.tubelamp(-176, y+h-0.2, -45, 'x', 24, (1.0, 0.8, 0.52)); m.walllamp((-169.5, y+6.2, z1), 0, 26)
    f = y+0.06
    m.prop('bookshelf', -182.3, -49.5, 90, f); m.prop('roundtable', -178, -49.6, 0, f, 1.2); m.prop('chair', -175.9, -49.3, -70, f); m.prop('smallplant', -178, -49.4, 0, f+2.0, 1.3, False); m.prop('tv', -182, -44.4, 70, f)
    m.prop('handtruck', -181.6, -40.3, 180, f); m.prop('cementbag', -171, -50.3, 0, f); m.prop('cementbag', -171.2, -50.1, 80, f+0.4); m.prop('carton', -173.4, -50.3, 15, f, 1.4)
    # Lamps, benches and plants
    for a, b, t in ((-112, 4.6, 180), (-128, -24.5, 30), (-116.5, 46.5-8, 200), (-157, 19, 60), (-107, -60, 0), (-155, -24, 100), (-104, 60.5, 0), (-148, 42, 0)):
        h = soil_height(a, b)
        m.prop('parklamp', a, b, t, h-0.38, 1.1, False); m.clipbox((a-0.35, h, b-0.35), (a+0.35, h+8, b+0.35)); m.light((a, h+8.0, b), 32, (1.0, 0.74, 0.42)) if (a, b) not in ((-107, -60), (-155, -24)) else None
    for a, b, t in ((-104, -4.8, 0), (-131, -9, 60), (-149, 3, -110), (-125.5, 33, 100), (-162, 21, 130)):
        m.bench(a, b, t, soil_height(a, b)-0.05)
    m.prop('firepit', -150, 62, 0, -0.12, 1.2, ground=soil_height)
    fire = lambda r, a, h: (-150+r*math.cos(a), soil_height(-150+r*math.cos(a), 62-r*math.sin(a))+h, 62-r*math.sin(a))
    for k in range(14):     # embers, and what is left of the wood
        a, b = 2*math.pi*k/14, 2*math.pi*(k+1)/14
        uv = lambda r, a: (0.5+0.48*r*math.cos(a), 0.5+0.48*r*math.sin(a))
        m.poly([fire(1.35, a, 0.12), fire(1.35, b, 0.12), fire(0.7, b, 0.32), fire(0.7, a, 0.32)], 'detail_embers', [uv(1, a), uv(1, b), uv(0.5, b), uv(0.5, a)])
        m.poly([fire(0.7, a, 0.32), fire(0.7, b, 0.32), fire(0, 0, 0.40)], 'detail_embers', [uv(0.5, a), uv(0.5, b), uv(0, 0)])
    for a, r, h in ((0.4, 1.15, 0.3), (2.5, 1.2, 0.34), (4.4, 1.1, 0.3), (5.5, 1.2, 0.5)): m.tube([fire(r, a, h), fire(0.15, a+0.5, h+0.45)], [0.16, 0.11], 'detail_black', 7, True)
    m.light((-150, ground(-150, 62)+2, 62), 20, (1.0, 0.45, 0.15))
    for a in range(0, 360, 90): m.prop('stump' if a % 180 else 'woodbench', -150+5*math.cos(math.radians(a)), 62+5*math.sin(math.radians(a)), 90-a, -0.1, ground=soil_height)
    # Swings
    sx, sz = -182, 8
    g = soil_height(sx, sz)
    for z in (-5, 5):
        for a in (-2.2, 2.2): m.tube([(sx+a, g-1, sz+z), (sx, g+8, sz+z)], 0.16, 'detail_rust', 6)
    m.tube([(sx, g+8, sz-5.3), (sx, g+8, sz+5.3)], 0.16, 'detail_rust', 6)
    for z, a in ((-2.2, 0.5), (2.2, -0.3)):
        for k in (-0.6, 0.6): m.tube([(sx, g+8, sz+z+k), (sx+a, g+1.6, sz+z+k)], 0.04, 'detail_black', 3)
        m.box((sx+a-0.3, g+1.5, sz+z-0.75), (sx+a+0.3, g+1.6, sz+z+0.75), 'detail_wood')
    taken = [(-140, -3, 11), (-176, -45, 13), (-150, 62, 7), (sx, sz, 7)]
    def free(x, z, d, r):
        return path_distance(x, z) > d and all(math.hypot(x-a, z-b) > c+r for a, b, c in taken) and W+4+r < x < -96-r and abs(z) < 79-r
    def scatter(count, d, r, f):
        done = 0
        for _ in range(count*30):
            x, z = W + (-95-W)*m.rnd.random(), 160*(m.rnd.random()-0.5)
            if done < count and free(x, z, d, r):
                f(x, z, soil_height(x, z)); done += 1
                if r > 1: taken.append((x, z, r))
    spin = lambda: m.rnd.random()*360
    scatter(24, 5.5, 2.5, lambda x, z, y: m.tree(x, z, y-0.3, 14+6*m.rnd.random()))
    def rock(x, z, y): m.prop(m.rnd.choice(('rock1', 'rock2', 'rock3', 'rock2')), x, z, spin(), -0.35, 0.7+0.6*m.rnd.random(), 'clip_stone', ground=soil_height)
    scatter(11, 7, 3.5, rock)
    scatter(2, 8, 5, lambda x, z, y: m.prop('trunk', x, z, spin(), 0.6, 1, 'clip_planks', ground=soil_height))
    scatter(4, 5, 1.8, lambda x, z, y: m.prop('stump', x, z, spin(), -0.1, 1, 'clip_planks', ground=soil_height))
    scatter(34, 4.6, 1.9, lambda x, z, y: m.bush(x, z, y-0.2, 1.3+1.3*m.rnd.random(), 1.8+1.8*m.rnd.random(), 150))
    scatter(11, 4.2, 0.8, lambda x, z, y: m.prop(m.rnd.choice(('fern1', 'fern2', 'fern3', 'fern3')), x, z, spin(), y-0.05, 1.3+0.5*m.rnd.random(), False))
    scatter(7, 4.2, 0.5, lambda x, z, y: m.prop(m.rnd.choice(('nettle1', 'nettle3', 'shrub3')), x, z, spin(), y-0.05, 3+1.5*m.rnd.random(), False))
    scatter(10, 4.5, 0.8, lambda x, z, y: m.prop(m.rnd.choice(('branch1', 'branch2')), x, z, spin(), -0.03, 1.5, False, ground=soil_height))
    scatter(430, 3.6, 0.3, lambda x, z, y: m.grass(x, z, y, 0.9, 11, 1.0+0.6*m.rnd.random()))
    for p, u, w, h, c in (((W+3, 1, 40), N, 14, 7.3, 420), ((W+3, 1, -5), N, 9, 7.3, 300), ((-130, 1, -80), R, 11, 17, 520), ((-106, 1, 80), L, 9, 15, 420), ((-95, 1, -40), D, 12, 18, 560), ((-95, 1, 24), D, 10, 14, 420), ((-184, 0.5, -44), D, 5, 6, 150)):
        m.ivy(p, u, w, h, c)
    for x, z in ((-110, 3), (-150, -12), (-176, -45), (-118, -62), (-120, 62), (-178, 40), (-160, 65)):
        m.spawn(x, ground(x, z)+2.6, z)


def add_y(p, h): return (p[0], p[1]+h, p[2])


def ends(m):
    """Something blocks all four streets, but it looks as if they go on"""
    # North: an elevated railway above a barricade
    for z in (-90, -80):
        m.box((-17, 13, z-0.4), (17, 15.5, z+0.4), 'rust', '+x-x')
        for i in range(17):
            m.box((-16.6+i*2.05, 13.1, z-0.6), (-16.3+i*2.05, 15.4, z+0.6), 'detail_rust')
    m.floor(-17, -90, 17, -80, 15.5, 'planks'); m.ceiling(-17, -90, 17, -80, 15.0, 'rust')
    for x in (-13.5, 13.5):
        for z in (-89, -81):
            m.box((x-0.6, S, z-0.6), (x+0.6, 13, z+0.6), 'rust', '+y-y')
            m.box((x-0.9, S, z-0.9), (x+0.9, S+2, z+0.9), 'concrete', '-y')
    m.facade((-17, 0, -94), R, 34, 34, 'cracked', lit=0.12, ground='boards')
    m.floor(-17, -E, 17, -94, 34, 'concrete')
    m.container(-4, -86.5, 4, 'containerred', 0, 15); m.barrier(7.5, -82, -12); m.barrier(6.5, -88, 80)
    m.car(2.5, -74, 24, 'white', 0, True)
    # South: a tunnel with a closed gate
    m.wall((17, 0, 92), L, 34, 26, 'block', [(7, 0, 27, 11, 'skip')])
    m.rect((10, 0, 91.9), (-20, 0, 0), (0, 11, 0), 'black')
    for i in range(23):
        m.box((9.9-i*0.9-0.12, 0, 91.5), (9.9-i*0.9+0.12, 11, 91.75), 'detail_rust', '-y')
    for h in (2, 6, 10):
        m.box((-10, h, 91.4), (10, h+0.35, 91.8), 'detail_rust')
    m.ledge((17, 11.2, 92), L, 34, 1.0, 0.6); m.ledge((17, 25, 92), L, 34, 1.0, 0.8)
    m.floor(-17, 92, 17, E, 26, 'concrete')
    m.rect((17, S+24, E), (0, 0, 92-E), (0, 26-24-S, 0), 'block')
    m.car(-4, 82, 62, 'green'); m.car(4.5, 76, 115, 'blue', 0, True); m.barrier(3, 87, 6)
    # East: houses at the next corner, behind barricades. West: the park
    m.facade((94, 0, -15), D, 30, 32, 'stone', lit=0.15, ground='shutter'); m.floor(94, -15, E, 15, 32, 'concrete')
    m.container(86, 1, 84, 'containerblue', 0, 15); m.barrier(80, -6, 80); m.car(77, 5, 200, 'red', 0, True)
    m.car(-76, -4.5, 12, 'blue')
    m.spawn(0, 2.5, -66); m.spawn(-2, 2.5, 66); m.spawn(70, 2.5, -2); m.spawn(-68, 2.5, 3)


def crossing(m):
    """Lamps, cables, wrecks in the middle"""
    m.streetlamp(12.2, -19, 180, S); m.streetlamp(-12.2, 21, 0, S); m.streetlamp(12.2, 48, 180, S); m.streetlamp(-12.2, -62, 0, S)
    m.streetlamp(36, 11.2, 90, S); m.streetlamp(-47, -11.2, -90, S); m.streetlamp(66, -11.2, -90, S); m.streetlamp(12.2, 78, 180, S, False)
    m.streetlamp(-12.2, 70, 0, S); m.streetlamp(-80, 11.2, 90, S)
    m.car(-4.5, 5.0, 38, 'red'); m.car(5.6, 0.6, -24, 'white', 0, True); m.car(-5.2, 46, 84, 'blue'); m.car(6, -52, -85, 'green')
    m.car(30, 5.0, 4, 'blue'); m.car(-33, -5, 183, 'white'); m.car(52, -5.3, 176, 'green', 0, True)
    m.barrier(-6, -26, 70); m.barrier(3, 27, 12); m.rubble(7, 30, 3, 0, 18); m.rubble(-14, -3+18, 2, S, 10)
    # Dead traffic lights on a cable above the middle
    for x, z in ((14, -12.5), (14, 12.5), (-14, 12.5)):
        m.tube([(x, S, z), (x, S+9, z), (x, 19.4, z)], [0.34, 0.3, 0.24], 'detail_bark', 8, True)
        m.tube([(x, S, z), (x, S+0.7, z)], 0.5, 'detail_concrete', 8, True)
        m.clipbox((x-0.35, S, z-0.35), (x+0.35, 19, z+0.35), 'clip_planks')
    m.cable((-17, 19, -15.5), (14, 18.8, 12.5), 2.5, 0.08); m.cable((14, 18.8, -12.5), (-14, 18.8, 12.5), 2.7, 0.08)
    m.push((0, 13.4, 0), 20)
    for a in range(4):
        m.push((0, 0, 0), a*90)
        m.box((-0.5, 0, 0.1), (0.5, 2.7, 0.8), 'detail_black', '-z')
        for k, s in enumerate(('detail_pane', 'detail_amber' if a % 2 == 0 else 'detail_pane', 'detail_pane')):
            m.rect((-0.33, 0.2+k*0.85, 0.82), (0.66, 0, 0), (0, 0.66, 0), s, True)
        m.pop()
    m.tube([(0, 2.7, 0), (0, 3.6, 0)], 0.1, 'detail_black', 5)
    m.pop()
    # Cables from house to house
    for a, b, s in (((-17, 24, -57.6), (17, 23, -78), 3), ((-17, 27, -22), (17, 11, -26), 2), ((-52, 20, -15), (-76, 19, 15), 2.5), ((77, 22, -15), (70, 20, 32), 3),
                    ((-17, 20, 70), (17, 16, 83), 2.2), ((-17, 22, 80), (27, 18, 60), 3), ((-72, 21, 30), (-54, 15, 33), 1.5)):
        m.cable(a, b, s)
        m.cable((a[0], a[1]-0.8, a[2]+0.4), (b[0], b[1]-0.8, b[2]+0.4), s*1.15)
    # Posters and boxes at the walls
    m.board(15.2, 71.5, 200, 4.2, 4.2, 'detail_posters', S)
    for x, z, a in ((15.5, -30.5-14, 90), (-15.4, 28, 90), (-60, -13.5, 0)):
        m.prop('utility2', x, z, a, S-0.16, 1.2)
    for x, z, a in ((11.6, 24, 0), (-11.6, -30, 180), (24, 10.6, 90)):
        m.prop('hydrant', x, z, a, S, 1.1)
    for x, z, a, y in ((15.9, 62, -90, S), (-15.8, -72, 90, S), (38, 13.2, 0, S), (-20, 13.4, 0, S), (-40, -13.6, 0, S)):
        m.prop('trashcan', x, z, a, y)
        m.prop('trashbag', x+1.5, z+0.5, a+40, y, 1.1, False)
    weeds(m, [(16.5, -45, 16.5, -74), (-16.5, -60, -16.5, -80), (17.5, 14.4, 23, 14.4), (62, -14.2, 92, -14.2), (-44, -14.5, -30, -14.5), (-76, -14.5, -68, -14.5)], S, 50)
    weeds(m, [(-10, 24, -10, 60), (10, -30, 10, -70), (-30, 9, -80, 9), (20, 9, 60, 9), (-30, -9, -86, -9)], 0, 60)
    m.spawn(8, 2.5, 12); m.spawn(-7, 2.5, -14)


def sky(m):
    h, e, w = 75.0, E+1, W-1
    m.ceiling(w, -e, e, e, h, 'sky', 64)
    for p, u in (((w, -4, -e), (e-w, 0, 0)), ((e, -4, -e), (0, 0, 2*e)), ((e, -4, e), (w-e, 0, 0)), ((w, -4, e), (0, 0, -2*e))):
        m.rect(p, u, (0, h+4, 0), 'sky')


def make():
    m = Mesh()
    for part in (streets, northwest, bridge, northeast, southeast, southwest, park, ends, crossing, sky):
        part(m)
    return m


SETTINGS = ['ambient 1.0', 'fog 0.0085 0.040 0.055 0.080', 'groundfog 0.5 0.14']
