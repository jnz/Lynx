"""Things that are lying in the level (the box with ammo and the medkit) or flying
through it (grenade and Molotov cocktail).

usage: PBR=<scans> OUT=<dir> GAME=game/baselynx/model blender -b -P items.py -- ammo_mp5 ammo_shotgun ammo_rocket ammo_sniper ammo_k98 ammo_grenade medkit grenade molotov flare aed sample sample_yellow sample_red rocket casing riflecasing shellcasing
"""
import bpy, math, os, sys
import numpy as np
from PIL import Image
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import models
from models import *

SIZE = 2.28*1.9/.055 # MD5 units per meter. A bit larger than in reality, or nobody would find it

def pictogram(weapon):
    """Silhouettes of the ammo, seen from the side: list of outlines (x, y), about 1.0 high"""
    def moved(shape, dx, dy=0, k=1): return [(x*k + dx, y*k + dy) for x, y in shape]
    def round_nose(w, y0, y1, n=8): # half ellipse
        return [(w*math.cos(a), y0 + (y1 - y0)*math.sin(a)) for a in np.linspace(0, math.pi, n)]
    box = lambda x0, y0, x1, y1: [(x0, y0), (x1, y0), (x1, y1), (x0, y1)]
    circle = lambda r, n=28: [(r*math.cos(a), r*math.sin(a)) for a in np.linspace(0, math.tau, n, endpoint=False)]
    if weapon == 'mp5': # short and round
        return [p for i in range(5) for p in (moved(box(-.15, -.38, .15, .10), .40*(i - 2)), moved(round_nose(.13, .16, .42), .40*(i - 2)))]
    if weapon == 'shotgun': # brass and hull, for both shotguns
        return [p for i in range(4) for p in (moved(box(-.19, -.5, .19, -.22), .52*(i - 1.5)), moved(box(-.17, -.15, .17, .5), .52*(i - 1.5)))]
    if weapon == 'k98': # five in a clip
        cartridge = [(-.11, -.36), (.11, -.36), (.11, .10), (.065, .20), (-.065, .20), (-.11, .10)]
        return [box(-1.02, -.58, 1.02, -.43)] + [p for i in range(5) for p in (moved(cartridge, .40*(i - 2)), moved([(-.065, .25), (.065, .25), (.045, .42), (0, .56), (-.045, .42)], .40*(i - 2)))]
    if weapon == 'sniper': # one long cartridge, and a crosshair
        cartridge = [[(-.75, -.17), (-.68, -.17), (-.68, -.14), (.02, -.14), (.16, -.08), (.28, -.08), (.28, .08), (.16, .08), (.02, .14), (-.68, .14), (-.68, .17), (-.75, .17)],
                     [(.33, -.08), (.52, -.07), (.80, 0), (.52, .07), (.33, .08)]]
        ring = [[(.40*math.cos(a), .40*math.sin(a)), (.40*math.cos(b), .40*math.sin(b)), (.50*math.cos(b), .50*math.sin(b)), (.50*math.cos(a), .50*math.sin(a))]
                for a, b in ((math.tau*i/28, math.tau*(i + 1)/28) for i in range(28))]
        cross = [box(x*r - w, y*r - h, x*r + w, y*r + h) for x, y in ((0, 1), (0, -1), (1, 0), (-1, 0)) for r, k in ((.305, .080), (.565, .055)) for w, h in (((k, .04) if x else (.04, k)),)]
        return [moved(p, -.62) for p in ring + cross + [circle(.06, 12)]] + [moved(p, .68, 0, .9) for p in cartridge]
    if weapon == 'rocket': # with fins
        return [box(-.72, -.19, .42, .19), [(.48, -.19), (.72, -.14), (1.05, 0), (.72, .14), (.48, .19)],
                [(-.98, .23), (-.40, .23), (-.70, .50), (-.98, .50)], [(-.98, -.50), (-.70, -.50), (-.40, -.23), (-.98, -.23)], box(-.95, -.12, -.78, .12)]
    # Grenades: thick and short
    return [p for x in (-.66, 0, .66) for p in (moved(box(-.26, -.5, .26, -.12), x), moved(box(-.23, -.05, .23, .10), x), moved(round_nose(.23, .16, .52, 14), x))]

AMMO = dict(mp5='yellow', shotgun='mark red', rocket='mark blue', sniper='mark white', k98='mark purple', grenade='mark green') # colors

def painted(shapes, mat, width, height, place):
    """Thin plates. place: (right, up, out) -> position"""
    P = np.array([p for s in shapes for p in s]); lo, hi = P.min(0), P.max(0); k = min(width/(hi[0] - lo[0]), height/(hi[1] - lo[1])); c = (lo + hi)/2
    for s in shapes:
        s = [((x - c[0])*k, (y - c[1])*k) for x, y in s]; n = len(s)
        add('paint', [place(x, y, z) for z in (0, .0008) for x, y in s], [list(range(n)), list(range(2*n - 1, n - 1, -1))] + [[i, i + n, (i + 1) % n + n, (i + 1) % n] for i in range(n)], mat, 0, 1, 'body')

def ammo(weapon):
    """Steel box with a lid, a handle and a latch, for the ammo of one weapon. z = 0 is the floor"""
    olive, yellow, bolt, dark = (material(m) for m in ('olive', AMMO[weapon], 'bolt', 'hole'))
    L, W, H = .30, .155, .165
    prism('box', [(-L/2, .004), (L/2, .004), (L/2, H), (-L/2, H)], W, olive, .008, seg=3)
    prism('foot', [(-L/2 + .012, 0), (L/2 - .012, 0), (L/2 - .012, .008), (-L/2 + .012, .008)], W - .024, olive, .002)
    prism('lid', [(-L/2 - .004, H - .012), (L/2 + .004, H - .012), (L/2 + .004, H + .012), (-L/2 - .004, H + .012)], W + .010, olive, .006, seg=3)
    prism('lid top', [(-L/2 + .02, H + .010), (L/2 - .02, H + .010), (L/2 - .026, H + .0155), (-L/2 + .026, H + .0155)], W - .030, olive, .002)
    for y in (-1, 1): # pressed frame on the sides
        for x in (-1, 1): prism('rib', [(x*.128 - .004, .022), (x*.128 + .004, .022), (x*.128 + .004, .138), (x*.128 - .004, .138)], .005, olive, .0015, y=y*W/2)
        for z in (.026, .134): prism('rib', [(-.128, z - .004), (.128, z - .004), (.128, z + .004), (-.128, z + .004)], .005, olive, .0015, y=y*W/2)
    for x in (-1, 1): # handle
        prism('mount', [(x*.052 - .010, H + .014), (x*.052 + .010, H + .014), (x*.052 + .006, H + .026), (x*.052 - .006, H + .026)], .022, olive, .002)
        tube(-.013, .013, .0035, H + .021, bolt, axis='Y', at=x*.052, v=12)
    tube(-.050, .050, .0065, H + .031, dark, v=16)
    for x in (-1, 1): prism('wire', [(x*.050 - .004, H + .018), (x*.050 + .004, H + .018), (x*.050 + .004, H + .036), (x*.050 - .004, H + .036)], .008, bolt, .001)
    prism('latch', [(L/2 + .001, .070), (L/2 + .010, .074), (L/2 + .011, H - .004), (L/2 + .001, H + .004)], .046, bolt, .002) # front
    prism('latch', [(L/2 + .008, .062), (L/2 + .016, .058), (L/2 + .014, .100), (L/2 + .008, .100)], .030, bolt, .002)
    for x in (-L/2 - .003,): tube(-.05, .05, .005, H - .012, bolt, axis='Y', at=x, v=12) # hinge
    # Marks: stripes and a pictogram on both sides and on the lid
    for y in (-1, 1):
        for x in (-.108, .108): prism('stripe', [(x - .008, .036), (x + .008, .036), (x + .008, .124), (x - .008, .124)], .0012, yellow, 0, y=y*W/2)
        painted(pictogram(weapon), yellow, .180, .080, lambda a, b, c: (-y*a, y*(W/2 + .0004 + c), .080 + b))
    for x in (-.105, .105): prism('stripe', [(x - .010, H + .0145), (x + .010, H + .0145), (x + .010, H + .0163), (x - .010, H + .0163)], W - .040, yellow, 0)
    for y in (-1, 1): painted(pictogram(weapon), yellow, .164, .036, lambda a, b, c: (-y*a, y*.037 - y*b, H + .0155 + c))
    finish('ammo_' + weapon)

def medkit():
    """White case with a green cross. (The red one is protected by the Geneva Conventions)"""
    white, green, bolt, dark = (material(m) for m in ('white', 'green', 'bolt', 'hole'))
    L, W, H = .33, .235, .120
    prism('case', [(-L/2, .003), (L/2, .003), (L/2, H*.56), (-L/2, H*.56)], W, white, .016, seg=4)
    prism('gap', [(-L/2 + .004, H*.5), (L/2 - .004, H*.5), (L/2 - .004, H*.65), (-L/2 + .004, H*.65)], W - .008, dark, .010, seg=3)
    prism('lid', [(-L/2, H*.59), (L/2, H*.59), (L/2, H), (-L/2, H)], W, white, .016, seg=4)
    def cross(size, arm): # outline
        a, b = arm/2, size/2
        return [(-a, -b), (a, -b), (a, -a), (b, -a), (b, a), (a, a), (a, b), (-a, b), (-a, a), (-b, a), (-b, -a), (-a, -a)]
    pts = cross(.140, .046); n = len(pts) # on the lid
    add('cross', [(x, y, z) for z in (H - .001, H + .0022) for x, y in pts], [list(range(n)), list(range(2*n - 1, n - 1, -1))] + [[i, i + n, (i + 1) % n + n, (i + 1) % n] for i in range(n)], green, 0, 1, 'body')
    for x in (-1, 1): # latches, feet and corners
        prism('latch', [(x*.095 - .014, H*.40), (x*.095 + .014, H*.40), (x*.095 + .014, H*.80), (x*.095 - .014, H*.80)], .006, bolt, .0015, y=W/2 + .002)
        prism('hinge', [(x*.095 - .020, H*.50), (x*.095 + .020, H*.50), (x*.095 + .020, H*.66), (x*.095 - .020, H*.66)], .006, bolt, .0015, y=-W/2 - .002)
        for y in (-1, 1): prism('foot', [(x*.125 - .012, 0), (x*.125 + .012, 0), (x*.125 + .012, .006), (x*.125 - .012, .006)], .024, dark, .001, y=y*.08)
        prism('mount', [(x*.052 - .008, H*.36), (x*.052 + .008, H*.36), (x*.052 + .008, H*.54), (x*.052 - .008, H*.54)], .020, bolt, .002, y=W/2 + .008)
    prism('handle', [(-.060, H*.38), (.060, H*.38), (.060, H*.52), (-.060, H*.52)], .012, dark, .004, y=W/2 + .022, seg=3)
    for x in (-1, 1): # a green stripe around the ends
        prism('stripe', [(x*.148 - .006, .020), (x*.148 + .006, .020), (x*.148 + .006, H*.53), (x*.148 - .006, H*.53)], W + .0016, green, 0)
    finish('medkit')

def round_body(name, profile, mat, n=28):
    """Profile: (z, radius)"""
    loft(name, [(z, 2*r, -r, r) for z, r in profile], mat, axis='Z', n=n, power=2)

def painkillers():
    """Two bottles of plastic with a white cap: one stands, the other one lies next to it along y"""
    orange, white, label, blue = (material(m) for m in ('pill bottle', 'white', 'pill label', 'label blue'))
    def bottle(k):
        old = set(bpy.context.scene.objects)
        round_body('bottle', [(0, .030), (.002, .0335), (.006, .035), (.082, .035), (.088, .032), (.092, .028)], orange)
        round_body('label', [(.022, .0352), (.0225, .0356), (.0595, .0356), (.060, .0352)], label)
        round_body('band', [(.044, .0355), (.0443, .0359), (.0537, .0359), (.054, .0355)], blue)
        round_body('line', [(.031, .0355), (.0312, .0358), (.0338, .0358), (.034, .0355)], blue)
        round_body('cap', [(.090, .0340), (.0915, .0355), (.112, .0355), (.1145, .0335), (.115, .0300)], white)
        for i in range(24): # grip of the cap
            a = math.tau*i/24
            o = loft('rib', [(.0935, .0026, -.0013, .0013), (.1105, .0026, -.0013, .0013)], white, axis='Z', n=6, power=2)
            for v in o.data.vertices: v.co.x += .0355*math.cos(a); v.co.y += .0355*math.sin(a)
        return [o for o in bpy.context.scene.objects if o not in old]
    for o in bottle(0):
        for v in o.data.vertices: v.co.x -= .038
        o.data.update()
    a = math.radians(24)
    for o in bottle(1):
        for v in o.data.vertices:
            x, y, z = v.co; z -= .055
            v.co = (.046 + x*math.cos(a) - z*math.sin(a), x*math.sin(a) + z*math.cos(a), .0368 - y)
        o.data.update()
    finish('painkillers')

def grenade():
    """40 mm grenade of the grenade launcher, it flies along x"""
    olive, yellow, bolt, dark, brass = (material(m) for m in ('olive', 'yellow', 'bolt', 'hole', 'brass'))
    turned = lambda name, profile, mat: loft(name, [(x, 2*r, -r, r) for x, r in profile], mat, n=28, power=2)
    turned('body', [(-.036, .0150), (-.034, .0186), (.012, .0186), (.022, .0165), (.030, .0120), (.0335, .0060), (.0342, .0010)], olive)
    turned('band', [(-.026, .0187), (-.0255, .0196), (-.0205, .0196), (-.020, .0187)], brass)
    turned('stripe', [(-.004, .0187), (-.0037, .0192), (.0045, .0192), (.0048, .0187)], yellow)
    turned('base', [(-.0375, .0100), (-.0365, .0118), (-.0350, .0118)], bolt); turned('fuse', [(-.0380, .0045), (-.0370, .0050)], dark)
    finish('grenade')

def molotov():
    """Bottle with fuel and a burning rag"""
    bottle, cloth, white, dark = (material(m) for m in ('bottle', 'cloth', 'ivory', 'hole'))
    round_body('bottle', [(0, .030), (.003, .034), (.010, .035), (.130, .035), (.145, .033), (.160, .026), (.175, .018), (.190, .0145), (.230, .0135), (.232, .0165), (.242, .0165), (.244, .0150)], bottle, n=32)
    round_body('label', [(.045, .0353), (.046, .0356), (.104, .0356), (.105, .0353)], white, n=32)
    round_body('rag', [(.236, .0185), (.243, .0200), (.250, .0165), (.262, .0150), (.274, .0175), (.284, .0120), (.292, .0050)], cloth, n=14)
    prism('rag end', [(.010, .252), (.017, .250), (.030, .226), (.031, .196), (.026, .188), (.022, .198), (.020, .224)], .022, cloth, .003, seg=2)
    prism('rag end', [(-.010, .252), (-.018, .249), (-.026, .230), (-.024, .212), (-.018, .214), (-.017, .232)], .018, cloth, .003, seg=2)
    finish('molotov')

def flare():
    """Red signal flare, the burning end is at x = 0. It lies on the floor"""
    red, white, dark, bolt = (material(m) for m in ('red', 'white', 'hole', 'bolt'))
    r0 = .017
    turned = lambda name, profile, mat: loft(name, [(x, 2*r, r0 - r, r0 + r) for x, r in profile], mat, n=20, power=2)
    turned('body', [(-.250, .0140), (-.247, .0160), (-.030, .0160), (-.027, .0140)], red)
    turned('label', [(-.190, .0160), (-.1895, .0165), (-.100, .0165), (-.0995, .0160)], white)
    turned('stripe', [(-.160, .0164), (-.1597, .0168), (-.146, .0168), (-.1457, .0164)], red)
    turned('cap', [(-.262, .0150), (-.260, .0172), (-.236, .0172), (-.234, .0160)], dark)
    turned('collar', [(-.034, .0160), (-.033, .0170), (-.026, .0170), (-.025, .0130)], bolt)
    turned('tip', [(-.026, .0120), (-.006, .0110), (.0, .0060)], dark)
    finish('flare')

def aed():
    """Case of the defibrillator: yellow, with a heart and a lightning bolt on the lid"""
    yellow, white, red, bolt, dark = (material(m) for m in ('yellow', 'white', 'red', 'bolt', 'hole'))
    L, W, H = .30, .25, .105
    prism('case', [(-L/2, .003), (L/2, .003), (L/2, H*.56), (-L/2, H*.56)], W, yellow, .022, seg=4)
    prism('gap', [(-L/2 + .005, H*.5), (L/2 - .005, H*.5), (L/2 - .005, H*.65), (-L/2 + .005, H*.65)], W - .010, dark, .014, seg=3)
    prism('lid', [(-L/2, H*.59), (L/2, H*.59), (L/2, H), (-L/2, H)], W, yellow, .022, seg=4)
    def plate(name, pts, mat, low, high): # flat shape on the lid
        n = len(pts)
        add(name, [(x, y, H + z) for z in (low, high) for x, y in pts], [list(range(n)), list(range(2*n - 1, n - 1, -1))] + [[i, i + n, (i + 1) % n + n, (i + 1) % n] for i in range(n)], mat, 0, 1, 'body')
    plate('field', [(.088*math.cos(a), .088*math.sin(a)) for a in np.linspace(0, math.tau, 40, endpoint=False)], white, -.001, .0016)
    heart = [(16*math.sin(a)**3, 13*math.cos(a) - 5*math.cos(2*a) - 2*math.cos(3*a) - math.cos(4*a)) for a in np.linspace(0, math.tau, 48, endpoint=False)]
    plate('heart', [(.0041*y + .008, -.0041*x) for x, y in heart], red, .0010, .0030)
    zigzag = [(.055, -.006), (.004, .024), (.006, .004), (-.040, .012), (.006, -.022), (.004, -.004)]
    plate('bolt', zigzag, yellow, .0024, .0044)
    for x in (-1, 1): # latches, corners and handle
        prism('latch', [(x*.090 - .014, H*.36), (x*.090 + .014, H*.36), (x*.090 + .014, H*.80), (x*.090 - .014, H*.80)], .006, dark, .0015, y=W/2 + .002)
        prism('mount', [(x*.055 - .009, H*.34), (x*.055 + .009, H*.34), (x*.055 + .009, H*.56), (x*.055 - .009, H*.56)], .026, dark, .002, y=W/2 + .010)
        prism('corner', [(x*.128 - .014, .001), (x*.128 + .014, .001), (x*.128 + .014, H*.5), (x*.128 - .014, H*.5)], W + .003, dark, .004)
    prism('handle', [(-.064, H*.36), (.064, H*.36), (.064, H*.54), (-.064, H*.54)], .014, dark, .005, y=W/2 + .028, seg=3)
    finish('aed')

def sample(name='sample', color='virus'):
    """Sample of the virus: a tube with a green liquid in a holder of steel, about 13 cm long. It lies on the floor along y, the sign looks up and to the front (x)"""
    liquid, tissue, glass, bolt, dark, yellow, rubber = (material(m) for m in (color, 'tissue', 'tube glass', 'dull steel', 'hole', 'dull yellow', 'polymer'))
    turned = lambda name, profile, mat, n=28: loft(name, [(z, 2*r, -r, r) for z, r in profile], mat, axis='Z', n=n, power=2)
    turned('base', [(0, .0235), (.0015, .0250), (.0100, .0250), (.0120, .0235), (.0125, .0170)], rubber)
    turned('ring', [(.0120, .0200), (.0130, .0210), (.0170, .0210), (.0180, .0200)], bolt)
    turned('bottom', [(.0170, .0080), (.0190, .0125), (.0230, .0145), (.0260, .0148)], glass)
    turned('liquid', [(.0255, .0143), (.0265, .0147), (.0780, .0147), (.0790, .0140)], liquid)
    turned('level', [(.0785, .0140), (.0795, .0149), (.0810, .0149), (.0815, .0140)], glass) # edge of the liquid
    turned('empty', [(.0810, .0143), (.0820, .0147), (.0950, .0147), (.0955, .0140)], glass)
    for z, a, r in ((.040, .5, .0060), (.047, .9, .0045), (.056, 2.9, .0062), (.064, 3.4, .0040), (.037, 4.6, .0050), (.069, 5.3, .0042)): # pieces of something
        o = loft('tissue', [(math.sin(b)*r*1.3, 2*r*math.cos(b), -r*math.cos(b), r*math.cos(b)) for b in np.linspace(-1.45, 1.45, 7)], tissue, axis='Z', n=10, power=2)
        for v in o.data.vertices: x, y, h = v.co; x = x*.35 + .0138; v.co = (x*math.cos(a) - y*math.sin(a), x*math.sin(a) + y*math.cos(a), z + h)
    turned('collar', [(.0940, .0200), (.0950, .0210), (.0990, .0210), (.1000, .0200)], bolt)
    turned('cap', [(.0990, .0170), (.1000, .0180), (.1180, .0180), (.1200, .0165)], rubber); turned('valve', [(.1190, .0070), (.1200, .0078), (.1270, .0078), (.1285, .0065)], bolt, 16)
    for k in range(4): # rods
        a = math.tau*(k + .5)/4; x, y = .0188*math.cos(a), .0188*math.sin(a)
        o = turned('rod', [(.0150, .0018), (.0970, .0018)], bolt, 10)
        for v in o.data.vertices: v.co.x += x; v.co.y += y
    # The sign: three open rings around a smaller one
    sign = prism('sign', [(.0195, .0320), (.0212, .0320), (.0212, .0600), (.0195, .0600)], .0250, yellow, .0006)
    for a in (90, 210, 330):
        o = ring(.0213, 0, .0042, .0009, dark, 20, 6)
        for v in o.data.vertices: v.co.y += .0042*math.cos(math.radians(a)); v.co.z += .0462 + .0042*math.sin(math.radians(a))
    o = ring(.0213, 0, .0036, .0006, dark, 20, 6)
    for v in o.data.vertices: v.co.z += .0462
    # Somebody has lost it: it lies on the edge of the base and on the collar
    up, tilt = math.radians(50), math.asin((.0250 - .0210)/.088)
    for o in [o for o in bpy.context.scene.objects if o.type == 'MESH']:
        for v in o.data.vertices:
            x, y, z = v.co
            x, h = x*math.cos(up) + y*math.sin(up), x*math.sin(up) - y*math.cos(up)
            z -= .0100
            v.co = (x, z*math.cos(tilt) + h*math.sin(tilt) - .054, h*math.cos(tilt) - z*math.sin(tilt) + .0250*math.cos(tilt))
        o.data.update()
    finish(name)

def casing():
    """Empty 9 mm case, it lies along x"""
    brass, dark = material('brass'), material('hole')
    turned = lambda name, profile, mat: loft(name, [(x, 2*r, -r, r) for x, r in profile], mat, n=14, power=2)
    turned('case', [(-.0096, .0040), (-.0095, .0048), (-.0084, .0048), (-.0082, .0041), (-.0074, .0041), (-.0070, .0049), (.0095, .0048), (.0096, .0044)], brass)
    turned('mouth', [(.0094, .0043), (.0097, .0043)], dark); turned('primer', [(-.0098, .0022), (-.0094, .0022)], material('copper'))
    finish('casing')

def riflecasing():
    """Empty case of the sniper rifle and the K98, 57 mm with a shoulder"""
    brass, dark = material('brass'), material('hole')
    turned = lambda name, profile, mat: loft(name, [(x, 2*r, -r, r) for x, r in profile], mat, n=16, power=2)
    turned('case', [(-.0285, .0050), (-.0283, .0060), (-.0268, .0060), (-.0265, .0052), (-.0255, .0052), (-.0245, .0060), (.0170, .0055), (.0200, .0045), (.0283, .0045), (.0285, .0041)], brass)
    turned('mouth', [(.0283, .0040), (.0286, .0040)], dark); turned('primer', [(-.0287, .0027), (-.0283, .0027)], material('copper'))
    finish('riflecasing')

def shellcasing():
    """Empty 12 gauge shell of the shotgun: red hull, open at the front"""
    hull, rim, dark = material('shell'), material('brass'), material('hole')
    turned = lambda name, profile, mat: loft(name, [(x, 2*r, -r, r) for x, r in profile], mat, n=20, power=2)
    turned('hull', [(-.0230, .0098), (-.0225, .0101), (.0330, .0101), (.0345, .0104), (.0350, .0098)], hull)
    turned('head', [(-.0350, .0100), (-.0347, .0111), (-.0330, .0111), (-.0327, .0104), (-.0185, .0104), (-.0182, .0101)], rim)
    turned('mouth', [(.0345, .0088), (.0352, .0088)], dark); turned('primer', [(-.0352, .0030), (-.0348, .0030)], material('copper'))
    finish('shellcasing')

def rocket():
    """Projectile of the rocket launcher, it flies along x"""
    olive, yellow, blue, dark, bolt = (material(m) for m in ('olive', 'yellow', 'blued', 'hole', 'bolt'))
    turned = lambda name, profile, mat: loft(name, [(x, 2*r, -r, r) for x, r in profile], mat, n=24, power=2)
    turned('head', [(.180, .003), (.178, .006), (.168, .011), (.145, .019), (.110, .027), (.070, .032), (.040, .033), (.030, .030)], olive)
    turned('fuze', [(.196, .003), (.194, .005), (.176, .0065), (.170, .0065)], bolt)
    turned('stripe', [(.046, .0332), (.047, .0338), (.058, .0338), (.059, .0332)], yellow)
    turned('body', [(.034, .026), (.032, .028), (-.110, .028), (-.112, .026)], blue)
    turned('nozzle', [(-.108, .022), (-.120, .018), (-.140, .024), (-.142, .022)], bolt); turned('fire', [(-.1425, .020), (-.139, .020)], dark)
    for i in range(4): # fins
        a = math.tau*(i + .5)/4; o = prism('fin', [(-.050, .024), (-.092, .060), (-.136, .062), (-.128, .024)], .0035, olive, .0008, seg=1)
        for v in o.data.vertices: x, y, z = v.co; v.co = (x, y*math.cos(a) - z*math.sin(a), y*math.sin(a) + z*math.cos(a))
    finish('rocket')

def export(name, size=1024):
    d = np.load('%s/%s.npz' % (OUT, name)); path = '%s/%s' % (os.environ['GAME'], name); os.makedirs(path, exist_ok=True)
    verts, look, tris = [], {}, []
    for T, U in zip(d['tris'], d['uv']):
        t = []
        for v, uv in zip(T, U):
            k = (int(v), round(float(uv[0]), 5), round(float(uv[1]), 5))
            if k not in look: look[k] = len(verts); verts.append(k)
            t.append(look[k])
        tris.append(t[::-1]) # clockwise
    out = ['MD5Version 10', 'commandline ""', '', 'numJoints 1', 'numMeshes 1', '', 'joints {', '\t"origin"\t-1 ( 0 0 0 ) ( 0 0 0 )', '}', '',
           'mesh {', '\tshader "%s"' % name, '', '\tnumverts %i' % len(verts)]
    out += ['\tvert %i ( %.5f %.5f ) %i 1' % (i, a, 1 - b, i) for i, (_, a, b) in enumerate(verts)]
    out += ['', '\tnumtris %i' % len(tris)] + ['\ttri %i %i %i %i' % (i, *t) for i, t in enumerate(tris)]
    out += ['', '\tnumweights %i' % len(verts)] + ['\tweight %i 0 1 ( %.5f %.5f %.5f )' % (i, *(d['v'][v]*SIZE)) for i, (v, _, _) in enumerate(verts)] + ['}', '']
    open('%s/%s.md5mesh' % (path, name), 'w').write('\n'.join(out))
    for s in ('', '_bump', '_orm'):
        Image.open('%s/%s%s.jpg' % (OUT, name, s)).resize((size, size), Image.LANCZOS).save('%s/%s%s.jpg' % (path, name, s), quality=92, subsampling=0)

ITEMS = dict({'ammo_' + w: (lambda w=w: ammo(w)) for w in AMMO}, medkit=medkit, painkillers=painkillers, grenade=grenade, molotov=molotov, flare=flare, aed=aed, sample=sample,
             sample_yellow=lambda: sample('sample_yellow', 'virus yellow'), sample_red=lambda: sample('sample_red', 'virus red'), rocket=rocket, casing=casing, riflecasing=riflecasing, shellcasing=shellcasing)
for n in sys.argv[sys.argv.index('--') + 1:] if '--' in sys.argv else ITEMS:
    reset(); models.materials(); ITEMS[n](); export(n, 1024 if n in ('medkit', 'aed') else 128 if n.endswith('casing') else 512)
