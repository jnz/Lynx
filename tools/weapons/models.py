"""Models of the weapons, in meters (x: forward, y: left, z: up, the barrel is
at y = 0). Writes <weapon>.npz and the textures. animate.py makes the MD5 files.

usage: PBR=<scans> OUT=<dir> blender -b -P models.py -- pistol ...
"""
import mathutils, bpy, bmesh, math, os, sys
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from pbrbake import *

OUT = os.environ['OUT']

# --- Shapes -----------------------------------------------------------------

def reset():
    bpy.ops.wm.read_factory_settings(use_empty=True)

def material(name, *a, **k):
    """The surface is defined in SURFACES"""
    return bpy.data.materials.get(name) or bpy.data.materials.new(name)

def add(name, verts, faces, mat, bevel, seg, joint, recalc=True):
    me = bpy.data.meshes.new(name)
    me.from_pydata(verts, [], faces)
    b = bmesh.new(); b.from_mesh(me)
    if recalc: bmesh.ops.recalc_face_normals(b, faces=b.faces)
    b.to_mesh(me); b.free()
    o = bpy.data.objects.new(name, me)
    bpy.context.collection.objects.link(o)
    me.materials.append(mat)
    o['joint'] = joint
    if bevel:
        mod = o.modifiers.new('bevel', 'BEVEL')
        mod.width, mod.segments, mod.limit_method = bevel, seg, 'ANGLE'
    return o

def prism(name, pts, width, mat, bevel=.0015, y=0, seg=2, joint='body'):
    """Side view (x, z) with a width"""
    n = len(pts)
    v = [(x, y - width/2, z) for x, z in pts] + [(x, y + width/2, z) for x, z in pts]
    f = [list(range(n)), list(range(2*n - 1, n - 1, -1))] + [[i, i + n, (i + 1) % n + n, (i + 1) % n] for i in range(n)]
    return add(name, v, f, mat, bevel, seg, joint)

def tube(a, b, r, z, mat, y=0, v=24, bev=.001, axis='X', at=0, joint='body'):
    """Cylinder from a to b along the axis. For axis Y: 'at' is the x position"""
    ring = [(r*math.cos(2*math.pi*i/v), r*math.sin(2*math.pi*i/v)) for i in range(v)]
    if axis == 'X':
        p = [(x, y + c, z + s) for x in (a, b) for c, s in ring]
    else:
        p = [(at + c, x, z + s) for x in (a, b) for c, s in ring]
    f = [list(range(v)), list(range(2*v - 1, v - 1, -1))] + [[i, (i + 1) % v, (i + 1) % v + v, i + v] for i in range(v)]
    return add('tube', p, f, mat, bev, 1, joint)

def ring(x, z, R, r, mat, n=28, m=8, joint='body'):
    p = [(x + r*math.cos(b), (R + r*math.sin(b))*math.cos(a), z + (R + r*math.sin(b))*math.sin(a))
         for a in (2*math.pi*i/n for i in range(n)) for b in (2*math.pi*j/m for j in range(m))]
    f = [[i*m + j, i*m + (j + 1) % m, ((i + 1) % n)*m + (j + 1) % m, ((i + 1) % n)*m + j] for i in range(n) for j in range(m)]
    return add('ring', p, f, mat, 0, 1, joint)

def loft(name, sections, mat, axis='X', n=20, power=3.2, joint='body'):
    """Rounded body. Sections: (position, width, low, high), low and high are
    along z (axis X) or along x (axis Z)."""
    p, f = [], []
    for pos, width, low, high in sections:
        for i in range(n):
            a = 2*math.pi*(i + .5)/n
            c, s = math.cos(a), math.sin(a)
            c, s = (math.copysign(abs(k)**(2/power), k) for k in (c, s))
            w, h = c*width/2, (low + high)/2 + s*(high - low)/2
            p.append((pos, w, h) if axis == 'X' else (h, w, pos))
    k = len(sections)
    f = [[j*n + i, j*n + (i + 1) % n, (j + 1)*n + (i + 1) % n, (j + 1)*n + i] for j in range(k - 1) for i in range(n)]
    f += [list(range(n)), list(range((k - 1)*n, k*n))[::-1]]
    return add(name, p, f, mat, 0, 1, joint)

def smooth(sections, n=4):
    """More sections for loft(), on a curve through the given ones"""
    s = [np.array(x, float) for x in sections]; s = [2*s[0] - s[1]] + s + [2*s[-1] - s[-2]]
    out = [.5*(2*b + (c - a)*t + (2*a - 5*b + 4*c - d)*t*t + (3*b - a - 3*c + d)*t**3)
           for a, b, c, d in zip(s, s[1:], s[2:], s[3:]) for t in np.arange(n)/n]
    return [tuple(x) for x in out + [s[-2]]]

def extrude(name, poly, xs, mat, bevel=.001, seg=2, joint='body', zc=0):
    """Cross section (y, z) along x. xs: (x, scale)"""
    n, k = len(poly), len(xs)
    v = [(x, y*f, zc + (z - zc)*f) for x, f in xs for y, z in poly]
    f = [[j*n + i, j*n + (i + 1) % n, (j + 1)*n + (i + 1) % n, (j + 1)*n + i] for j in range(k - 1) for i in range(n)]
    f += [list(range(n)), list(range((k - 1)*n, k*n))[::-1]]
    return add(name, v, f, mat, bevel, seg, joint)

def mirrored(half): return half + [(-y, z) for y, z in half[::-1] if abs(y) > 1e-6]

def cut(o, *cutters):
    """Real holes. The edges are rounded afterwards"""
    bevels = [(m.width, m.segments) for m in o.modifiers]
    o.modifiers.clear()
    for c in cutters:
        c.modifiers.clear()
        m = o.modifiers.new('cut', 'BOOLEAN'); m.operation, m.solver, m.object = 'DIFFERENCE', 'EXACT', c
        o.data = bpy.data.meshes.new_from_object(o.evaluated_get(bpy.context.evaluated_depsgraph_get()))
        o.modifiers.clear()
        bpy.data.objects.remove(c)
    for w, seg in bevels:
        m = o.modifiers.new('bevel', 'BEVEL'); m.width, m.segments, m.limit_method = w, seg, 'ANGLE'
    return o

def engine_normals(me):
    """The normals as Lynx calculates them (weighted by area). The normal map is
    only right for these, and flat sides look flat."""
    me.calc_loop_triangles()
    v = np.array([p.co for p in me.vertices]); t = np.array([t.vertices for t in me.loop_triangles])
    f = np.cross(v[t[:, 1]] - v[t[:, 0]], v[t[:, 2]] - v[t[:, 0]])
    same = np.unique(np.round(v, 6), axis=0, return_inverse=True)[1].reshape(-1)
    n = np.zeros((same.max() + 1, 3))
    for k in range(3): np.add.at(n, same[t[:, k]], f)
    n /= np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-20)
    me.normals_split_custom_set_from_vertices(n[same].tolist())

# --- Surfaces ---------------------------------------------------------------

# The metals are brighter than in reality: there is not much to reflect in a
# dark level, and they would be black.
BARE = (.62, .60, .56) # steel without the finish
def metal(asset, size, color, rough, **k):
    return Surface(asset, size, color, metal=1, rough=rough, **dict(dict(wear=BARE, wearmetal=1, wearrough=.30, bump=.25), **k))
def plastic(color, asset='Plastic012A', size=.05, rough=.60, **k):
    return Surface(asset, size, color, rough=rough, **dict(dict(wear=tuple(.03 + 1.6*c for c in color), wearrough=.45, bump=.9, worn=.7), **k))
SURFACES = {
    'steel': metal('Metal046B', .16, (.205, .210, .225), .42, contrast=.55),
    # black paint on steel, as on the guns of H&K
    'lacquer': Surface('Metal038', .20, (.058, .060, .066), rough=.40, contrast=.35, bump=.12, wear=(.36, .35, .33), wearmetal=1, wearrough=.34, worn=.55, edge=.0008),
    # Not fully metallic: the reflections alone would be black in the dark
    'phosphate': Surface('Metal046B', .18, (.115, .118, .128), metal=.7, rough=.37, contrast=.7, bump=.25, wear=BARE, wearmetal=1, wearrough=.30, worn=.75),
    # The MP5: black and smooth, the shape is only visible because of the reflections
    'satin steel': Surface('Metal038', .20, (.165, .169, .180), metal=1, rough=.28, contrast=.22, bump=.05, wear=(.66, .64, .60), wearmetal=1, wearrough=.27, worn=1.35, edge=.0014),
    'satin drum': Surface('Metal038', .20, (.120, .123, .131), metal=1, rough=.36, contrast=.1, bump=0, edge=.0002, dirt=.1), # knurled, without worn edges
    'satin black': plastic((.0125, .0125, .0135), rough=.42, bump=.25, worn=.75, contrast=.6, wear=(.065, .063, .060)),
    'nitride': metal('Metal038', .20, (.170, .175, .188), .44, contrast=.6),
    'blued': metal('Metal046B', .22, (.145, .158, .198), .33, contrast=.6),
    'case steel': metal('Metal061B', .12, (.48, .45, .41), .38, contrast=.8),
    'bright': metal('Metal061B', .10, (.68, .66, .63), .30, worn=.4),
    'bolt': metal('Metal061B', .10, (.60, .59, .57), .33, worn=.4),
    'brass': metal('Metal048C', .10, (.86, .60, .25), .34, wear=(.75, .58, .30), contrast=.7),
    'rim': metal('Metal048C', .10, (.86, .60, .25), .34, wear=(.75, .58, .30), contrast=.7),
    'copper': metal('Metal048C', .10, (.80, .42, .22), .35, wear=(.7, .4, .25)),
    'wood': Surface('Wood026', (.32, .32, .32), (.135, .058, .024), rough=.40, contrast=1.25, bump=.5, wear=(.24, .125, .06), wearrough=.55, worn=.55, edge=.0018),
    'old wood': Surface('Wood026', (.26, .26, .26), (.115, .058, .027), rough=.50, contrast=1.6, bump=1.6, wear=(.21, .125, .068), wearrough=.62, worn=.9, edge=.0022),
    'polymer': plastic((.021, .021, .022)),
    'olive': Surface('Metal038', .20, (.095, .110, .045), rough=.52, contrast=.6, bump=.25, wear=BARE, wearmetal=1, wearrough=.38, worn=.9, edge=.0014),
    'yellow': Surface('Plastic012A', .05, (.62, .42, .05), rough=.55, bump=.2),
    'white': Surface('Metal038', .20, (.62, .61, .56), rough=.45, contrast=.4, bump=.2, wear=(.30, .29, .27), wearrough=.55, worn=.8, edge=.0014),
    # Paint on the boxes with ammo, a color for every weapon
    'mark red': Surface('Plastic012A', .05, (.62, .035, .02), rough=.55, bump=.2),
    'mark blue': Surface('Plastic012A', .05, (.07, .34, .80), rough=.55, bump=.2),
    'mark purple': Surface('Plastic012A', .05, (.50, .13, .62), rough=.55, bump=.2),
    'mark green': Surface('Plastic012A', .05, (.16, .72, .10), rough=.55, bump=.2),
    'mark white': Surface('Plastic012A', .05, (.75, .75, .72), rough=.55, bump=.2),
    'green': Surface('Plastic012A', .05, (.020, .30, .085), rough=.50, bump=.2),
    'gray polymer': plastic((.036, .036, .038), bump=.7, size=.035),
    # The pistol: surfaces from photos of the replica, see photo.py. The slide is painted, so it doesn't
    # shine like metal
    'frame': plastic((.040, .042, .046), 'PhotoFrame', .0617, .62, worn=.35, bump=.5, contrast=1.5),
    'magazine': plastic((.016, .016, .018), 'PhotoMagazine', .0602, .50, worn=.5, bump=.4, contrast=1.5),
    'slide': Surface('PhotoSlide', .0465, (.026, .028, .030), metal=.15, rough=.50, contrast=1.6, bump=.5, wear=(.30, .29, .28), wearmetal=.9, wearrough=.34, worn=.35, edge=.0007),
    'sand': plastic((.27, .19, .105)),
    'stipple': plastic((.24, .168, .092), 'Rubber004', .02, .78, bump=3.0),
    'pad': plastic((.017, .017, .018), 'Rubber004', .03, .85, bump=2.0),
    'shell': plastic((.40, .022, .012), rough=.48, bump=.4),
    'red hull': plastic((.40, .022, .012), rough=.48, bump=.4),
    'hole': Surface('Plastic012A', .05, (.004, .004, .004), rough=.9),
    'glass': Surface('Plastic012A', .3, (.012, .016, .030), rough=.10, bump=0, contrast=.1),
    'ivory': Surface('Plastic012A', .05, (.75, .72, .60), rough=.4, bump=.2),
    'bottle': Surface('Plastic012A', .3, (.045, .085, .018), rough=.10, bump=0, contrast=.15),
    'cloth': Surface('Fabric030', .06, (.42, .38, .30), rough=.95, bump=2.0),
    # The virus sample. The liquid is bright, the game lets it glow
    'virus': Surface('Plastic012A', .3, (.10, .78, .045), rough=.10, bump=0, contrast=.1),
    'virus yellow': Surface('Plastic012A', .3, (.85, .55, .02), rough=.10, bump=0, contrast=.1),
    'virus red': Surface('Plastic012A', .3, (.85, .025, .015), rough=.10, bump=0, contrast=.1),
    'tissue': Surface('Leather031', .02, (.060, .115, .012), rough=.25, bump=1.5),
    'dull steel': metal('Metal061B', .12, (.13, .13, .135), .33, worn=.2, wear=(.17, .17, .165)),
    'dull yellow': Surface('Plastic012A', .05, (.17, .115, .012), rough=.5, bump=.2),
    'tube glass': Surface('Plastic012A', .3, (.09, .13, .10), rough=.08, bump=0, contrast=.1),
    'red': Surface('Plastic012A', .05, (.40, .02, .015), rough=.5, bump=.2),
    'pill bottle': Surface('Plastic012A', .05, (.46, .085, .003), rough=.3, bump=.1),
    'pill label': Surface('Plastic012A', .05, (.34, .34, .32), rough=.6, bump=.2),
    'label blue': Surface('Plastic012A', .05, (.03, .14, .42), rough=.5, bump=.2),
    'white': Surface('Plastic012A', .05, (.6, .6, .57), rough=.5, bump=.2),
}

def sharpen(me, eyes, body, ref=.30):
    """More pixels for everything that is near to the eyes: scales the islands of the UV map. eyes: positions
    of the camera in the coordinates of the weapon, from the hip and over the sights (animate.py, g_sights)"""
    n = len(me.polygons); uv = np.empty(len(me.loops)*2); me.uv_layers.active.data.foreach_get('uv', uv); uv = uv.reshape(-1, 2)
    parent = list(range(n))
    def find(i):
        while parent[i] != i: parent[i] = parent[parent[i]]; i = parent[i]
        return i
    seen = {}
    for p in me.polygons: # an island: the corners have the same vertex and the same place in the map
        for l in p.loop_indices:
            key = (me.loops[l].vertex_index, round(uv[l][0]*1e5), round(uv[l][1]*1e5))
            if key in seen: parent[find(p.index)] = find(seen[key])
            else: seen[key] = p.index
    c, no, area = (np.array([getattr(p, a) for p in me.polygons]) for a in ('center', 'normal', 'area'))
    w = np.zeros(n)
    for eye in eyes:
        d = np.array(eye) - c; r = np.linalg.norm(d, axis=1)
        w = np.maximum(w, ref/np.maximum(r, .10)*np.where((d*no).sum(1) > -.05*r, 1, .5))
    # Faces inside of other parts are never visible. Only the body, everything else can move
    from mathutils.bvhtree import BVHTree
    joint = [a.value for a in me.attributes['joint'].data]
    still = [p for p in me.polygons if joint[p.vertices[0]] == body]
    tree = BVHTree.FromPolygons([v.co for v in me.vertices], [tuple(p.vertices) for p in still])
    rays = [a for a in np.random.default_rng(1).normal(size=(24, 3))]
    for p in still:
        n = p.normal; start = p.center + n*.0003
        def free(r):
            r = mathutils.Vector(r).normalized(); r = r if r.dot(n) > 0 else -r
            return tree.ray_cast(start, r, .12)[0] is None
        if not any(free(r) for r in rays): w[p.index] *= .3
    islands = {}
    for p in me.polygons: islands.setdefault(find(p.index), []).append(p.index)
    for polys in islands.values():
        f = np.clip(np.average(w[polys], weights=area[polys] + 1e-12), .15, 2.4)
        loops = np.array([l for i in polys for l in me.polygons[i].loop_indices]); uv[loops] *= f
    me.uv_layers.active.data.foreach_set('uv', uv.ravel())
    return w

def finish(name, eyes=None, size=2048, **k):
    deps = bpy.context.evaluated_depsgraph_get()
    objs = [o for o in bpy.context.scene.objects if o.type == 'MESH']
    joints = sorted({o['joint'] for o in objs})
    for o in objs:
        me = bpy.data.meshes.new_from_object(o.evaluated_get(deps))
        o.modifiers.clear(); o.data = me
        me.attributes.new('joint', 'INT', 'POINT').data.foreach_set('value', [joints.index(o['joint'])]*len(me.vertices))
        o.select_set(True)
    bpy.context.view_layer.objects.active = objs[0]
    bpy.ops.object.join()
    obj = bpy.context.object; obj.name = name
    for p in obj.data.polygons: p.use_smooth = True
    bpy.ops.object.mode_set(mode='EDIT'); bpy.ops.mesh.select_all(action='SELECT')
    bpy.ops.uv.smart_project(angle_limit=math.radians(55), island_margin=.0025)
    bpy.ops.object.mode_set(mode='OBJECT')
    if eyes:
        w = sharpen(obj.data, eyes, joints.index('body'))
        bpy.ops.object.mode_set(mode='EDIT'); bpy.ops.mesh.select_all(action='SELECT'); bpy.ops.uv.select_all(action='SELECT')
        bpy.ops.uv.pack_islands(rotate=True, scale=True, margin_method='FRACTION', margin=.0015)
        bpy.ops.object.mode_set(mode='OBJECT')
    me = obj.data; me.calc_loop_triangles(); uv = me.uv_layers.active.data
    tris = [[me.loops[l].vertex_index for l in t.loops] for t in me.loop_triangles]
    uvs = [[tuple(uv[l].uv) for l in t.loops] for t in me.loop_triangles]
    np.savez('%s/%s.npz' % (OUT, name), v=np.array([v.co for v in me.vertices]), tris=np.array(tris), uv=np.array(uvs),
             joint=np.array([a.value for a in me.attributes['joint'].data]), joints=np.array(joints))
    print('%s: %i triangles, %i vertices, joints %s' % (name, len(tris), len(me.vertices), joints))
    if eyes: # pixels per mm
        T, U = np.array(uvs), np.array([[me.vertices[i].co for i in t] for t in tris])
        p, q = T[:, 1] - T[:, 0], T[:, 2] - T[:, 0]; a = np.abs(p[:, 0]*q[:, 1] - p[:, 1]*q[:, 0])/2; b = np.linalg.norm(np.cross(U[:, 1] - U[:, 0], U[:, 2] - U[:, 0]), axis=1)/2
        d = np.sqrt(a/np.maximum(b, 1e-12))*size/1000; near = np.array([w[t.polygon_index] for t in me.loop_triangles])
        for lo, hi in ((0, .5), (.5, 1), (1, 1.5), (1.5, 9)):
            m = (near >= lo) & (near < hi)
            if m.any(): print('   nearness %.1f to %.1f: %.1f pixels/mm, %.0f cm2' % (lo, hi, np.average(d[m], weights=b[m]), b[m].sum()*1e4))
        print('   %.0f%% of the map is used' % (a.sum()*100))
    engine_normals(me)
    bake(obj, OUT, name, SURFACES, size, aodist=.04, **k)
    bpy.ops.wm.save_as_mainfile(filepath='%s/%s.blend' % (OUT, name))

# --- Weapons ----------------------------------------------------------------

def materials():
    global steel, bright, wood, poly, dark, glass
    steel = material('steel', (.077, .085, .102), .8, .38, wear=(.26, .27, .29), grain=.15)
    bright = material('bright', (.26, .25, .237), 1, .28, wear=(.65, .65, .65), grain=.2)
    wood = material('wood', (.20, .085, .035), 0, .5, wear=(.36, .19, .09), grain=1.0)
    poly = material('polymer', (.045, .046, .05), 0, .55, wear=(.11, .11, .115), grain=1.0)
    dark = material('hole', (.004, .004, .004), 0, .9)
    glass = material('glass', (.02, .03, .07), .3, .08)

def guard(z=-.034, back=-.050, front=.022, mat=None):
    prism('tg', [(back, z-.030), (front-.012, z-.030), (front, z-.018), (front, z), (front-.005, z), (front-.005, z-.016), (front-.014, z-.026), (back, z-.026)], .012, mat or steel, .001, seg=1)
    prism('trigger', [(-.024, z), (-.013, z), (-.010, z-.018), (-.016, z-.020)], .007, bright, .001, seg=1)

def stock(mat, comb=-.012, power=2.5, pad=True):
    """A real stock, up to the shoulder: wrist, comb and butt"""
    loft('stock wrist', [(-.385,.041,-.150,-.030),(-.370,.043,-.152,-.026),(-.330,.043,-.142,-.022),(-.270,.043,-.124,-.018),
        (-.215,.042,-.105,comb-.004),(-.185,.040,-.092,comb-.004),(-.155,.037,-.078,comb-.012),(-.125,.035,-.068,comb-.012),
        (-.095,.036,-.058,-.012),(-.065,.038,-.048,-.004),(-.030,.040,-.040,.000),(-.015,.038,-.036,-.002)], mat, n=36, power=power)
    if pad: loft('pad', [(-.402,.038,-.150,-.032),(-.400,.041,-.152,-.030),(-.386,.042,-.152,-.029)], material('pad'), n=30, power=2.6)

def pistolgrip(mat):
    """Stock of the modern rifles with a separate grip"""
    loft('grip', [(-.030,.030,-.082,-.040),(-.045,.032,-.086,-.044),(-.065,.034,-.093,-.050),(-.090,.034,-.103,-.058),(-.112,.034,-.111,-.066),(-.122,.036,-.116,-.066),(-.126,.032,-.114,-.070)], mat, axis='Z', n=28, power=2.5)
    prism('grip top', [(-.120,-.026),(-.022,-.026),(-.022,-.034),(-.040,-.044),(-.092,-.050),(-.120,-.040)], .032, mat, .005, seg=3)
    loft('stock', [(-.385,.040,-.135,.004),(-.365,.042,-.136,.008),(-.300,.042,-.120,.010),(-.250,.041,-.092,.008),(-.215,.039,-.066,.006),
        (-.180,.036,-.050,.004),(-.140,.035,-.042,.008),(-.110,.036,-.036,.012)], mat, n=32, power=3.2)
    loft('pad', [(-.404,.037,-.134,.002),(-.402,.040,-.136,.004),(-.386,.041,-.136,.005)], material('pad'), n=30, power=3.0)

# Side views of the pistol
GLOCK_OUTLINE = [(117.4, -0.3), (117.2, -7.1), (115.5, -12.9), (111.5, -16.0), (105.8, -17.2), (64.7, -18.4), (51.4, -19.2), (49.4, -21.8), (48.9, -26.9), (49.7, -35.9), (51.4, -43.6), (51.4, -45.1), (47.3, -45.3), (28.1, -46.0), (14.0, -46.6), (8.8, -45.6), (3.6, -43.7), (-0.2, -43.1), (-3.7, -44.3), (-5.7, -47.2), (-7.7, -52.4), (-10.8, -61.4), (-13.8, -70.4), (-17.5, -80.8), (-21.1, -91.1), (-24.0, -100.1), (-26.3, -107.2), (-27.9, -111.2), (-41.2, -112.5), (-57.9, -113.3), (-74.8, -113.8), (-78.5, -109.5), (-81.4, -105.0), (-82.3, -97.3), (-80.5, -85.8), (-75.9, -74.1), (-69.1, -61.2), (-62.3, -48.2), (-57.0, -36.6), (-54.6, -26.3), (-55.8, -18.0), (-59.8, -13.6), (-65.9, -11.6), (-69.3, -9.3), (-70.2, -5.8), (-68.9, -2.2), (-68.0, -0.1)]
GLOCK_HOLE = [(39.8, -38.0), (34.4, -40.9), (21.6, -41.8), (11.9, -41.1), (6.3, -37.3), (3.4, -31.6), (3.3, -26.8), (5.6, -23.3), (10.9, -20.7), (21.1, -19.5), (34.0, -19.8), (39.6, -23.3), (41.4, -30.9)]
GLOCK_TRIGGER = [(25.9, -38.8), (19.6, -37.5), (15.0, -34.6), (11.7, -30.4), (7.2, -28.2), (5.4, -25.2), (7.0, -19.4), (19.6, -18.5), (19.2, -24.9), (19.8, -31.3), (23.0, -35.8)]
GLOCK_CATCH = [(-5.8, -41.3), (-10.8, -40.4), (-11.4, -41.0), (-17.9, -39.1), (-15.6, -29.9), (-3.2, -33.9)]
GLOCK_PLATE = [(-26.5, -110.4), (-26.1, -113.6), (-28.1, -116.9), (-32.1, -119.2), (-41.1, -120.6), (-73.1, -121.2), (-74.7, -120.0), (-72.2, -114.7), (-41.2, -113.8), (-32.3, -112.8)]

def solid2d(name, outline, holes, half, mat, top=-1.2, step=4.5, joint='body'):
    """Molded part: side view with a smooth width. half(x, z) gives half of the width and the
    radius of the edges. Edges above top (where the slide is) stay sharp. Unit: mm"""
    from mathutils.geometry import delaunay_2d_cdt
    from mathutils import Vector
    def fine(poly, d=2.6):
        out = []
        for a, b in zip(poly, poly[1:] + poly[:1]):
            a, b = np.array(a, float), np.array(b, float); n = max(1, round(np.linalg.norm(b - a)/d)); out += [a + (b - a)*i/n for i in range(n)]
        return np.array(out)
    def rounded(poly): # cut the corners twice
        poly = np.array(poly, float)
        for _ in range(2):
            q = []
            for a, b in zip(poly, np.roll(poly, -1, 0)):
                q += [a, b] if min(a[1], b[1]) > top - 1.5 and abs(a[1] - b[1]) < 1 else [a*.75 + b*.25, a*.25 + b*.75]
            poly = np.array(q)
        return [tuple(p) for p in poly]
    loops = [fine(rounded(p)) for p in [outline] + holes]
    seg = [(a, b) for l in loops for a, b in zip(l, np.roll(l, -1, 0))]; A, B = (np.array(x) for x in zip(*seg))
    soft = ~((A[:, 1] > top) & (B[:, 1] > top))
    def dist(p, use):
        a, d = A[use], (B - A)[use]; t = np.clip(((p - a)*d).sum(1)/np.maximum((d*d).sum(1), 1e-9), 0, 1)
        return np.linalg.norm(a + t[:, None]*d - p, axis=1).min()
    def inside(p):
        c = (A[:, 1] > p[1]) != (B[:, 1] > p[1])
        return (c & (p[0] < (B - A)[:, 0]*(p[1] - A[:, 1])/np.where(c, (B - A)[:, 1], 1) + A[:, 0])).sum() % 2 == 1
    allseg = np.ones(len(A), bool); pts = [p for l in loops for p in l]; nb = len(pts)
    for a, b in seg:
        n = np.array([-(b - a)[1], (b - a)[0]]); n /= max(np.linalg.norm(n), 1e-9); m = (a + b)/2; r = half(*m)[1]
        for f in (.10, .32, .65, 1.):
            for s in (-1, 1):
                p = m + n*s*r*f
                if inside(p) and abs(dist(p, allseg) - r*f) < .06*r: pts.append(p); break
    lo, hi = loops[0].min(0), loops[0].max(0)
    for i, z in enumerate(np.arange(lo[1], hi[1], step*.87)):
        for x in np.arange(lo[0], hi[0], step):
            p = np.array([x + (i % 2)*step/2, z])
            if inside(p) and dist(p, allseg) > min(half(*p)[1]*1.1, 9): pts.append(p)
    edges, k = [], 0
    for l in loops: edges += [(k + i, k + (i + 1) % len(l)) for i in range(len(l))]; k += len(l)
    v, _, tri, *_ = delaunay_2d_cdt([Vector(p) for p in pts], edges, [], 1, 1e-4)
    v = np.array(v); w = []
    if len(v) > len(pts): print('   warning: %s has got %i new points' % (name, len(v) - len(pts)))
    first = len(loops[0]) # there are no points inside of the holes
    tri = [t for t in tri if not (all(first <= i < nb for i in t) and not inside(v[list(t)].mean(0)))]
    for p in v:
        W, r = half(*p); d = min(dist(p, soft), r); w.append(W - r + math.sqrt(max(0, r*r - (r - d)**2)))
    n = len(v); p3 = [(x/1000, s*h/1000, z/1000) for s in (-1, 1) for (x, z), h in zip(v, w)]
    count = {}
    for t in tri:
        for a, b in zip(t, t[1:] + t[:1]): count[(a, b)] = 1
    wall = [e for e in count if (e[1], e[0]) not in count]
    faces = [list(t) for t in tri] + [[i + n for i in t][::-1] for t in tri] + [[b, a, a + n, b + n] for a, b in wall]
    return add(name, p3, faces, mat, 0, 1, joint)

def dots(n, col, metal, rough, height):
    """Molded pattern on the grip of the pistol: small raised squares"""
    co = n.new('SeparateXYZ'); n.t.links.new(n.coords(1000.), co.inputs[0]); x, y, z = co.outputs
    no = n.new('SeparateXYZ'); n.t.links.new(n.new('NewGeometry').outputs['True Normal'], no.inputs[0]); nx, ny, nz = no.outputs
    def grid(u, v, pitch, size): # rows are shifted by one half
        row = n.math('FLOOR', n.mul(v, 1/pitch)); u = n.add(n.mul(u, 1/pitch), n.mul(row, .5))
        f = lambda a: n.step(size/pitch/2 + .07, size/pitch/2 - .03, n.math('ABSOLUTE', n.sub(n.math('FRACT', a), .5)))
        return n.mul(f(u), f(n.mul(v, 1/pitch)))
    along = n.add(x, n.mul(z, -.36)) # the grip is inclined
    side = n.mul(n.mul(n.step(-37, -36, along), n.step(-4.5, -5.5, along)), n.mul(n.step(-94, -93, z), n.step(-36, -37, z)))
    side = n.mul(n.mul(side, grid(along, z, 2.3, 1.25)), n.step(.75, .85, n.math('ABSOLUTE', ny)))
    strap = n.mul(n.mul(n.step(-92, -91, z), n.step(-46, -47, z)), n.mul(n.step(.75, .85, n.math('ABSOLUTE', nx)), n.step(10, 9, n.math('ABSOLUTE', y))))
    strap = n.mul(strap, grid(y, z, 2.3, 1.25))
    d = n.math('MAXIMUM', side, strap)
    return n.mix(n.mul(d, .30), col, (.072, .074, .079)), metal, n.sub(rough, n.mul(d, .06)), n.add(height, n.mul(d, .00030))

def pistol():
    """Glock 17 of the fifth generation. Outlines traced from photos of a replica, in mm"""
    gray, black, slide_, silver = material('frame'), material('polymer'), material('slide'), material('bolt')
    m = lambda pts: [(x/1000, z/1000) for x, z in pts]
    def box(name, x, X, z, Z, w, mat, y=0, b=0, j='body', seg=1): return prism(name, m([(x, z), (X, z), (X, Z), (x, Z)]), w/1000, mat, b/1000, y/1000, seg, j)
    ease = lambda a, b, t: (lambda u: u*u*(3 - 2*u))(min(1, max(0, (t - a)/(b - a))))
    def half(x, z):
        strap = -2.0 + .36*(z + 45) if z < -45 else -2.0 + .30*(z + 45) # front of the grip
        g = ease(-15, -22, z)*ease(strap - 4, strap + 6, x) # trigger guard
        grip = ease(-14, -46, z)
        W = 13.1 + 1.9*grip - .9*ease(-60, -85, z)*(1 - ease(-95, -108, z)); r = 3.2 + 5.8*grip
        dent = math.exp(-((x + 25)/12)**2 - ((z + 24)/6)**2) # rest for the thumb
        W -= 1.5*dent + .5*ease(-4, 0, z)
        return W*(1 - g) + 5.6*g, r*(1 - g) + 3.*g
    frame = solid2d('frame', GLOCK_OUTLINE, [GLOCK_HOLE], half, gray)
    slant = lambda x, z: x + .36*z
    well = prism('well', m([(slant(-25, -70), -70), (slant(5.5, -70), -70), (slant(5.5, -125), -125), (slant(-25, -125), -125)]), .0228, gray, 0)
    slots = [box('slot', 69, 119, -11.5, -9.3, 8, gray, y) for y in (-15.6, 15.6)] + [box('notch', 91.5, 97, -20, -14.8, 40, gray)]
    recess = [prism('recess', m([(29, -16), (41, -16), (44, -2.5), (32, -2.5)]), .004, gray, 0, y) for y in (-.0142, .0142)]
    cut(frame, well, *slots, *recess)
    prism('trigger', m(GLOCK_TRIGGER), .0085, black, .0012); prism('safety', m([(x + .9, z - .2) for x, z in GLOCK_TRIGGER[:4]] + [GLOCK_TRIGGER[-1]]), .003, black, .0004)
    prism('catch', m(GLOCK_CATCH), .0315, black, .0006)
    for x, z in ((17.3, -9.2), (-49, -27)): tube(-.0136 if x > 0 else -.0142, .0136 if x > 0 else .0142, .0021, z/1000, material('steel'), axis='Y', at=x/1000, v=14, bev=.0003)
    for y in (-13, 13): box('takedown', 34, 36.4, -12.5, -4.5, 1.6, black, y, .3)
    for y in (-13.1, 13.1): box('slide stop', -17, -6.4, -3.6, 2.6, 2.2, silver, y, .6, seg=2)
    for y in (-14.2, 14.2):
        for i in range(3): box('line', -16, -7.4, -1.9 + i*1.5, -1.4 + i*1.5, .1, black, y)
    # Slide: hollow, the barrel stays when it moves
    s = extrude('slide', mirrored([(.0127, .0002), (.0127, .0186), (.0104, .0222)]), [(-.068, 1), (.1145, 1), (.118, .92)], slide_, .0006, 2, 'thingy', .011)
    J = dict(j='thingy')
    cutters = [box('c', -30, 95, -2, 12, 14, slide_), box('c', 2, 95, -2, 19.3, 19, slide_), box('c', 9.5, 40.7, 9, 30, 20.5, slide_, -5.6),
               tube(.06, .13, .0072, .0125, slide_, v=28, bev=0)]
    grooves = [-26.2 - 4.35*i for i in range(8)] + [107.6 - 4.35*i for i in range(7)]
    cutters += [prism('c', m([(x - .55, 1.8), (x + .55, 1.8), (x + .55, 19.5), (x - .55, 19.5)]), .002, slide_, 0, y) for x in grooves for y in (-.0133, .0133)]
    cutters += [box('c', -7.5, 9.6, 10.2, 14.2, 2, slide_, -13.2)]
    cut(s, *cutters)
    box('extractor', -5, 9.3, 10.7, 13.7, 1.6, material('steel'), -12.2, .3, **J)
    tube(-.0129, -.0110, .0011, .0045, black, axis='Y', at=-.0232, v=12, bev=0, joint='thingy')
    prism('plate', [(-.0702 + .0022, .0032), (-.0672, .0032), (-.0672, .0190), (-.0684, .0190)], .0165, black, .0004, joint='thingy')
    for i in range(5): box('ridge', -68.7, -68.0, 8.2 + i*1.9, 9.2 + i*1.9, 14.5, black, **J)
    for y in (-5.4, 5.4): box('tail', -68.6, -67, -2.4, 3.4, 4.2, gray, y, .4)
    # The barrel with the chamber, it closes the port
    box('chamber', 10.2, 40.3, 2, 21.6, 17.6, material('steel'), 0, 1.6, seg=2); tube(.040, .1186, .0066, .0125, material('steel'), v=28)
    tube(.1183, .1188, .0046, .0125, dark, v=20, bev=0)
    # Sights: white frame around the notch, white dot
    paint = material('ivory')
    n = prism('rear', [(-.0622, .0218), (-.0525, .0218), (-.0538, .0268), (-.0606, .0268)], .0158, black, .0005, joint='thingy')
    cut(n, box('c', -70, -40, 24.2, 30, 3.7, black))
    for y in (-2.75, 2.75): box('mark', -62.0, -60.9, 23.4, 26.3, 1.1, paint, y, **J)
    box('mark', -62.15, -61.5, 23.0, 23.8, 6.6, paint, **J)
    prism('front', [(.1022, .0218), (.1088, .0218), (.1070, .0266), (.1030, .0266)], .0040, black, .0004, joint='thingy')
    tube(.1023, .10285, .0013, .0252, paint, v=16, bev=0, joint='thingy')
    # Magazine
    top = -1.5
    prism('mag', m([(slant(-23.5, -112), -112), (slant(-23.5, top), top), (slant(4.5, top) - 2, top + 1.5), (slant(4.5, -8), -8), (slant(4.5, -112), -112)]), .0215, material('magazine'), .0022, seg=2, joint='toob')
    prism('base', m(GLOCK_PLATE), .0290, material('magazine'), .0024, seg=3, joint='toob')
    for i in range(7):
        for y in (-.0042, .0042): tube(slant(-23.9, -30 - i*9.5)/1000, slant(-23.4, -30 - i*9.5)/1000 + .001, .0013, (-30 - i*9.5)/1000, material('brass'), y=y, v=10, bev=0, joint='toob')
    tube(-.0205, -.0015, .0047, .0036, material('brass'), v=18, bev=.0004, joint='toob')
    loft('bullet', [(-.0018, .0090, -.0009, .0081), (.0030, .0084, -.0006, .0078), (.0060, .0060, .0006, .0066), (.0076, .0020, .0026, .0046)], material('copper'), n=16, power=2, joint='toob')
    finish('pistol', size=3072, eyes=[(-.35, .06, .10), (-.40, 0, .027)], extra=dict(frame=dots))

def shotgun(): # pump action
    prism('receiver', [(-.125, -.030), (.075, -.030), (.075, .020), (.066, .026), (-.090, .026), (-.125, .006)], .036, steel, .006, seg=3)
    prism('port', [(-.010, .000), (.060, .000), (.060, .018), (-.010, .018)], .0335, dark, 0, y=-.0025)
    prism('bolt', [(-.004, .003), (.050, .003), (.050, .016), (-.004, .016)], .0335, bright, .001, seg=1, y=-.0030, joint='thingy')
    tube(.070, .440, .0115, .010, steel); tube(.4385, .4408, .0088, .010, dark, bev=0)
    tube(.070, .400, .0125, -.018, steel); tube(.395, .408, .0140, -.018, steel)
    prism('band', [(.372, -.032), (.384, -.032), (.384, .022), (.372, .022)], .020, steel, .003)
    prism('bead', [(.428, .020), (.433, .020), (.433, .028), (.428, .028)], .004, bright, .0005, seg=1)
    loft('pump', [(.115, .034, -.038, -.003), (.125, .042, -.043, .002), (.255, .042, -.043, .002), (.265, .034, -.038, -.003)], poly, joint='toob')
    for i in range(9): prism('groove', [(.137+i*.0125, -.034), (.141+i*.0125, -.034), (.141+i*.0125, -.006), (.137+i*.0125, -.006)], .0428, dark, 0, joint='toob')
    for x in [.005+i*.009 for i in range(9)]:
        prism('rail',[(x,.025),(x+.006,.025),(x+.006,.030),(x,.030)],.019,poly,.0006,seg=1)
    for y in [-.008,.008]:
        prism('rear',[(-.06,.020),(-.038,.023),(-.042,.035),(-.053,.035)],.005,poly,.001,y=y)
    tube(.427,.434,.002,.027,bright,v=12)
    pistolgrip(poly); guard()
    hull=material('shell',(.52,.026,.008),0,.46)
    brass=material('rim',(.52,.29,.066),.8,.29)
    tube(.006,.060,.009,-.018,hull,joint='barrel')
    tube(.001,.012,.0095,-.018,brass,joint='barrel')
    finish('shotgun')

def double():
    # A rounded, hammerless action. All surfaces are built in the rest pose.
    nickel=material('case steel',(.156,.148,.142),.83,.41,wear=(.42,.39,.33),grain=.19)
    blue=material('blued',(.048,.052,.065),.74,.34,wear=(.21,.21,.23),grain=.15)
    walnut=material('wood',(.169,.053,.019),0,.41,wear=(.29,.115,.046),grain=.85)
    brass=material('brass',(.53,.28,.066),.78,.31,wear=(.7,.45,.17),grain=.15)
    hull=material('red hull',(.49,.018,.009),.07,.42,grain=.3)
    # Rounded wrist and comb sweep up to the narrow end of the action.
    stock(walnut, -.006, 2.25)
    loft('action',[(-.066,.016,-.023,-.003),(-.060,.027,-.03,.001),
        (-.051,.036,-.033,.006),(-.042,.042,-.034,.009),(-.032,.045,-.035,.011),
        (-.015,.048,-.035,.012),(.007,.05,-.034,.013),(.021,.052,-.032,.014),
        (.032,.053,-.03,.014),(.038,.054,-.029,.014),(.0394,.054,-.028,.014)],
        nickel,n=40,power=2.45)
    # Twin rounded fences at the chamber ends.
    for y in (-.01375,.01375):
        fence=loft('fence',[(.004,.007,-.002,.006),(.010,.015,-.006,.010),
            (.017,.022,-.009,.014),(.025,.027,-.010,.017),
            (.032,.029,-.011,.0185),(.038,.029,-.011,.0185),(.0395,.028,-.010,.018)],
            nickel,n=32,power=2.)
        for vertex in fence.data.vertices: vertex.co.y+=y
    # Lower action extends under the chambers to the hinge.
    loft('knuckle',[(.018,.043,-.032,-.011),(.044,.045,-.032,-.011),
        (.077,.041,-.031,-.013),(.094,.04,-.028,-.012),(.101,.038,-.024,-.016)],
        nickel,n=24,power=2.7)
    tube(-.022,.022,.008,-.021,blue,axis='Y',at=.093)
    tube(-.0225,.0225,.0067,-.021,nickel,axis='Y',at=.093)
    # Lower, swept top lever and slim tang along the stock.
    loft('tang',[(-.106,.004,-.009,-.005),(-.102,.010,-.009,-.003),
        (-.094,.012,-.007,-.001),(-.074,.013,-.006,.003),
        (-.049,.016,-.004,.008),(-.026,.018,.002,.012),(-.011,.019,.005,.013)],nickel,n=20)
    loft('top lever',[(-.073,.006,.003,.006),(-.070,.013,.003,.009),
        (-.063,.016,.005,.011),(-.053,.014,.007,.012),(-.042,.009,.009,.014),
        (-.024,.008,.010,.016),(-.009,.014,.011,.018),(-.001,.018,.011,.019),
        (.006,.014,.011,.018),(.009,.005,.012,.016)],steel,n=24,power=2.35,joint='thingy')
    for i in range(5):
        x=-.067+.0027*i
        z=.010+.00047*i
        prism('checkering',[(x,z-.001),(x+.001,z-.001),(x+.001,z+.00075),(x,z+.00075)],.010,blue,.00024,joint='thingy')
    loft('pivot',[(.017,.009,-.005,.005),(.0192,.009,-.005,.005),
                   (.0197,.008,-.004,.004)],nickel,axis='Z',power=2.,joint='thingy')
    prism('slot',[(-.003,.01955),(.003,.01955),(.003,.0199),(-.003,.0199)],.0008,dark,0,joint='thingy')
    # Hollow barrels with a bright chamfer and a recessed, dark bore. The profile goes
    # along the outside and back through the bore, so that every face has the right
    # side: Blender can't know it, because these surfaces are open.
    def surface(y,profile,mat,n=36):
        pts=[(x,y+r*math.cos(math.tau*j/n),.004+r*math.sin(math.tau*j/n))
             for x,r in profile for j in range(n)]
        faces=[[i*n+j,i*n+(j+1)%n,(i+1)*n+(j+1)%n,(i+1)*n+j]
               for i in range(len(profile)-1) for j in range(n)]
        add('barrel',pts,faces,mat,0,1,'barrel',recalc=False)
    for y in (-.01375,.01375):
        surface(y,[(.0406,.0137),(.044,.01374),(.097,.01372),(.147,.0128),
                   (.275,.0121),(.393,.0119),(.394,.0114),(.394,.0099),(.393,.0095)],blue)
        surface(y,[(.393,.0095),(.134,.0095),(.099,.0106),(.062,.01065)],dark)
        surface(y,[(.062,.01065),(.041,.01065),(.0399,.0112),(.0399,.0132),(.0406,.0137)],nickel)
        tube(.099,.101,.0105,.004,dark,y=y,joint='barrel')
        tube(.042,.098,.00995,.004,hull,y=y,joint='toob')
        tube(.0397,.052,.01025,.004,brass,y=y,bev=.0004,joint='toob')
        tube(.0386,.041,.011,.004,brass,y=y,bev=.00035,joint='toob')
        tube(.0383,.0388,.0038,.004,blue,y=y,bev=0,joint='toob')
        tube(.038,.0386,.0032,.004,bright,y=y,bev=.00018,joint='toob')
    loft('rib',[(.040,.007,-.008,.016),(.046,.008,-.008,.017),
        (.151,.008,-.007,.016),(.393,.007,-.005,.015)],blue,n=12,power=4,joint='barrel')
    loft('bead',[(.013,.003,.379,.384),(.017,.004,.379,.384),(.019,.002,.38,.383)],
         brass,axis='Z',n=12,power=2,joint='barrel')
    loft('fore',[(.103,.039,-.026,-.008),(.111,.046,-.031,-.005),
        (.128,.049,-.033,.001),(.19,.049,-.033,.001),(.235,.046,-.030,.000),
        (.264,.041,-.026,-.003),(.28,.031,-.018,-.007)],walnut,n=26,power=2.5,joint='barrel')
    guard()
    finish('double')

def scope(x0, x1, z, r, bases):
    tube(x0+.050, x1-.060, .0110, z, poly)
    tube(x0, x0+.055, r*.92, z, poly, bev=.002); tube(x1-.075, x1, r, z, poly, bev=.002)
    tube(x0-.0008, x0+.002, r*.78, z, glass, bev=0); tube(x1-.002, x1+.0008, r*.86, z, glass, bev=0)
    for x in [x0+.006,x0+.013,x0+.020,x1-.015,x1-.008]:
        tube(x,x+.004,r*(.99 if x<0 else 1.07),z,steel,bev=.0005)
    ring(x0-.001,z,r*.825,.0014,steel)
    tube(x0-.0015,x0+.001,.005,z+.004,glass,y=.005,bev=0)
    m = .5*(x0+x1) - .01
    tube(m-.009, m+.009, .0085, z+.016, steel)
    tube(-.028, -.010, .0085, z, steel, axis='Y', at=m)
    for b in bases:
        prism('ring', [(b-.009, .012), (b+.009, .012), (b+.009, z+.014), (b-.009, z+.014)], .022, steel, .003)

def sniper(): # black, with a big scope and a muzzle brake
    # The rear half is open at the top and on the right side: the handle of the bolt needs the way back
    prism('receiver', [(-.120, -.026), (.120, -.026), (.120, -.008), (-.120, -.008)], .036, steel, .003, seg=2)
    prism('receiver', [(-.036, -.012), (.120, -.012), (.120, .016), (.112, .022), (-.030, .022), (-.036, .016)], .036, steel, .005, seg=3)
    prism('receiver', [(-.120, -.012), (-.034, -.012), (-.034, .013), (-.112, .013), (-.120, .006)], .0055, steel, .002, seg=2, y=.0152)
    tube(.115, .520, .0115, .002, steel)
    for i in range(6): prism('flute', [(.300, .0005), (.470, .0005), (.470, .0035), (.300, .0035)], .0236, dark, 0) if i == 0 else None
    tube(.510, .570, .0165, .002, steel, bev=.002); tube(.5685, .5708, .0075, .002, dark, bev=0)
    for x in (.522, .538, .554): prism('vent', [(x, -.006), (x+.007, -.006), (x+.007, .010), (x, .010)], .0334, dark, 0)
    loft('fore', [(.100, .044, -.046, -.004), (.115, .050, -.050, .000), (.330, .044, -.040, .000), (.352, .032, -.030, -.004)], poly)
    scope(-.075, .175, .050, .0185, (-.005, .066))
    prism('mag', [(.030, -.024), (.098, -.024), (.094, -.078), (.030, -.074)], .026, steel, .003, joint='toob')
    tube(-.098, .05, .0112, .003, bright, joint='thingy', v=32)
    tube(-.114, -.096, .0122, .003, steel, joint='thingy', v=32, bev=.002); tube(-.117, -.113, .0050, .003, bright, joint='thingy')
    tube(-.052, -.003, .0052, .004, bright, joint='thingy', axis='Y', at=-.052); tube(-.062, -.046, .0095, .004, bright, joint='thingy', axis='Y', at=-.052, bev=.003)
    pistolgrip(poly); guard()
    finish('sniper')

def k98(): # long wooden stock, bolt handle, iron sights
    old = material('old wood')
    # Round receiver, open on top between the bridge and the ring in front: the bolt is visible
    prism('receiver', [(-.112, -.014), (.112, -.014), (.112, .003), (-.100, .003), (-.112, -.004)], .031, steel, .004, seg=3)
    tube(.066, .114, .0168, .0020, steel, v=36, bev=.0015)
    tube(-.078, -.036, .0166, .0015, steel, v=36, bev=.0015)
    for y in (-1, 1): prism('clip guide', [(-.046, .0140), (-.036, .0140), (-.036, .0215), (-.042, .0215), (-.046, .0190)], .0035, steel, .0008, y=y*.0100)
    tube(-.098, .070, .0098, .0050, bright, joint='thingy', v=32)
    prism('extractor', [(-.030, .0025), (.068, .0025), (.068, .0085), (-.030, .0085)], .0030, steel, .0010, y=-.0098, joint='thingy')
    # Sleeve with the safety lever, and the end of the firing pin
    loft('sleeve', [(-.122, .016, -.003, .012), (-.118, .021, -.006, .015), (-.102, .024, -.007, .0165), (-.096, .023, -.006, .0155)], steel, n=28, power=2.3, joint='thingy')
    prism('safety', [(-.120, .0140), (-.112, .0140), (-.111, .0235), (-.115, .0255), (-.120, .0235)], .0075, steel, .0015, joint='thingy')
    tube(-.052, -.003, .0052, .004, bright, joint='thingy', axis='Y', at=-.062); tube(-.066, -.046, .0100, .000, bright, joint='thingy', axis='Y', at=-.062, bev=.004)
    tube(.105, .545, .0085, .004, steel); tube(.5435, .5458, .0045, .004, dark, bev=0)
    loft('stock', [(-.060, .040, -.040, -.002), (.030, .044, -.044, .000), (.110, .046, -.042, .004), (.300, .042, -.032, .004), (.430, .036, -.026, .002), (.440, .030, -.022, -.002)], old)
    loft('handguard', [(.184, .030, -.004, .016), (.194, .034, -.004, .019), (.330, .030, -.004, .016), (.338, .026, -.004, .013)], old)
    # The bands follow the round wood
    for x, w, lo, hi in ((.337, .0435, -.0330, .0175), (.424, .0395, -.0288, .0125)):
        loft('band', [(x, w - .0015, lo + .0007, hi - .0007), (x + .0012, w, lo, hi), (x + .0128, w, lo, hi), (x + .014, w - .0015, lo + .0007, hi - .0007)], steel, n=40, power=2.5)
        tube(-w/2 - .0015, -w/2 + .002, .0032, lo + .012, steel, axis='Y', at=x + .007, v=14)
    # Tangent sight: curved base, leaf with the slider, open notch
    tube(.110, .186, .0135, .0050, steel, v=32)
    prism('sightbase', [(.114, .010), (.182, .010), (.182, .0190), (.166, .0245), (.140, .0290), (.114, .0300)], .0130, dark, .0010)
    prism('leaf', [(.112, .0305), (.180, .0205), (.180, .0230), (.112, .0335)], .0095, dark, .0006)
    prism('slider', [(.138, .0262), (.150, .0245), (.150, .0305), (.138, .0322)], .0170, steel, .0010)
    for y in (-1, 1): prism('notch', [(.112, .0325), (.1165, .0325), (.1165, .0405), (.112, .0405)], .0048, dark, .0004, seg=1, y=y*.0038)
    tube(.514, .540, .0110, .0040, steel, v=28)
    prism('front base', [(.516, .012), (.538, .012), (.535, .0225), (.519, .0225)], .0080, steel, .0008)
    prism('front', [(.5250, .020), (.5300, .020), (.5290, .0385), (.5265, .0385)], .0022, dark, 0)
    prism('plate', [(-.010, -.046), (.075, -.046), (.075, -.040), (-.010, -.040)], .026, steel, .001, seg=1, joint='bottomhatch')
    ring(.5275, .0345, .0118, .0011, steel, n=40)
    tube(-.137, -.119, .0050, .0050, bright, joint='thingy')
    stock(old, -.016, pad=False); guard(-.042)
    loft('butt plate', [(-.390,.039,-.150,-.031),(-.388,.043,-.153,-.027),(-.382,.0435,-.153,-.027)], steel, n=36, power=2.5)
    brass=material('brass',(.55,.28,.05),.78,.34)
    # five rounds in a stripper clip, the clip is hidden in the receiver at rest
    copper = material('copper')
    for i in range(5):
        z = .008 - i*.0118
        loft('round', [(-.013,.0112,z-.0056,z+.0056),(-.0118,.0118,z-.0059,z+.0059),(-.0105,.0118,z-.0059,z+.0059),(-.0100,.0100,z-.005,z+.005),(-.0085,.0118,z-.0059,z+.0059),
            (.029,.0110,z-.0055,z+.0055),(.034,.0084,z-.0042,z+.0042),(.0405,.0084,z-.0042,z+.0042)], brass, n=14, power=2, joint='toob')
        loft('bullet', [(.040,.0080,z-.0040,z+.0040),(.050,.0076,z-.0038,z+.0038),(.059,.0050,z-.0025,z+.0025),(.066,.0012,z-.0006,z+.0006)], copper, n=12, power=2, joint='toob')
    prism('clip', [(-.0150,-.046),(-.0130,-.046),(-.0130,.016),(-.0150,.016)], .0140, steel, .0006, seg=1, joint='toob')
    for y in (-.0066,.0066): prism('clip side', [(-.0145,-.046),(-.0095,-.046),(-.0095,.016),(-.0145,.016)], .0010, steel, 0, y=y, joint='toob')
    finish('k98', size=3072, eyes=[(-.13, .10, .12), (-.066, 0, .040)])

def used(n, col, metal, rough, height):
    """Years in a holster: the finish is rubbed thin at some places, long scratches, and a bit of rust"""
    thin = n.mul(n.step(.52, .67, n.noise((9, 26, 26), 4)), n.step(.36, .58, n.noise(260, 3)))
    col = n.mix(n.mul(thin, .45), col, (.42, .41, .39)); rough = n.add(rough, n.mul(thin, .05))
    lines = n.mul(n.step(.60, .66, n.noise((14, 700, 700), 2)), n.step(.45, .57, n.noise(22, 3)))
    col = n.mix(n.mul(lines, .75), col, (.62, .60, .57)); height = n.sub(height, n.mul(lines, .00002))
    rust = n.mul(n.step(.57, .68, n.noise(19, 5)), n.step(.49, .62, n.noise(330, 5, .7)))
    col = n.mix(n.mul(rust, .65), col, (.115, .050, .022))
    return col, n.lerp(n.mul(rust, .8), metal, .1), n.lerp(rust, rough, .75), height

def mp5():
    """With the retractable stock"""
    bolt, red, white, paint, grip = (material(m) for m in ('bolt', 'red', 'white', 'satin steel', 'pad'))
    hull = material('satin black')
    arc = lambda r, z, a, b, n: [(r*math.cos(math.radians(a + (b - a)*i/n)), z + r*math.sin(math.radians(a + (b - a)*i/n))) for i in range(n + 1)]
    # Receiver of pressed steel: round on top, wider below
    half = [(0, .0235)] + arc(.0145, .009, 80, 0, 8) + [(.0145, .0050), (.0168, .0010), (.0168, -.0170), (.0150, -.0190), (0, -.0190)]
    body = extrude('receiver', mirrored(half), [(-.135, 1), (.104, 1), (.112, .93)], paint, .0018, seg=3)
    cut(body, prism('port', [(.010, .0040), (.066, .0040), (.066, .0170), (.010, .0170)], .020, dark, 0, y=-.0160))
    tube(.004, .078, .0108, .0090, bolt, joint='thingy', v=28) # visible in the port
    for y in (-1, 1): # pressed ribs and the mounts of the scope
        prism('rib', [(-.120, -.0062), (-.116, -.0030), (.092, -.0030), (.096, -.0062), (.092, -.0094), (-.116, -.0094)], .0022, paint, .0009, y=y*.0166)
        prism('rib', [(-.060, .0085), (-.057, .0110), (-.004, .0110), (-.001, .0085), (-.004, .0060), (-.057, .0060)], .0020, paint, .0008, y=y*.0142)
        for x in (-.052, .080): prism('mount', [(x, .0165), (x + .012, .0165), (x + .010, .0205), (x + .002, .0205)], .0040, paint, .0007, y=y*.0112)
    prism('weld', [(.0975, -.0186), (.1010, -.0186), (.1010, .0050), (.0975, .0050)], .0350, paint, .0008, seg=1)
    # Tube of the cocking handle with its slot, on the left side
    o = tube(.106, .272, .0125, .0110, paint, v=32)
    cut(o, prism('slot', [(.150, .0105), (.262, .0105), (.262, .0150), (.150, .0150)], .012, dark, 0, y=.0135),
           prism('notch', [(.146, .0105), (.154, .0105), (.154, .0205), (.146, .0205)], .012, dark, 0, y=.0135))
    tube(.145, .266, .0088, .0110, dark)
    tube(.0100, .0270, .0034, .0128, paint, axis='Y', at=.2480, v=14, joint='barrel')
    loft('handle', [(.0180, .010, .2435, .2525), (.0200, .013, .2415, .2540), (.0330, .014, .2400, .2560), (.0365, .012, .2415, .2550), (.0375, .008, .2440, .2520)], hull, axis='Z', n=16, joint='barrel')
    h = bpy.context.scene.objects[-1].data # made along z, turned to the left
    for p in h.vertices: x, y, z = p.co; p.co = (x, z, .0128 + y)
    h.flip_normals()
    # Barrel with the three lugs
    o = tube(.110, .325, .0080, -.0100, paint, v=28)
    cut(o, tube(.300, .340, .0046, -.0100, dark, bev=0, v=20))
    tube(.302, .304, .0045, -.0100, dark, bev=0)
    tube(.270, .290, .0095, -.0100, paint); tube(.2965, .3005, .0098, -.0100, paint, v=28)
    for a in (90, 210, 330):
        c, d = math.cos(math.radians(a)), math.sin(math.radians(a))
        tube(.3085, .3135, .0036, -.0100 + .0072*d, paint, y=.0072*c, v=10, bev=.0006)
    # Front sight: a hood with a post, on a tower around tube and barrel
    o = extrude('tower', mirrored([(0, .0310), (.0040, .0310), (.0062, .0260), (.0138, .0160), (.0140, .0060), (.0105, -.0050), (.0105, -.0170), (.0060, -.0205), (0, -.0205)]), [(.262, .96), (.266, 1), (.284, 1), (.288, .94)], paint, .0010)
    o = tube(.2670, .2830, .0135, .0420, paint, v=36, bev=.0007)
    cut(o, tube(.25, .30, .0112, .0420, dark, bev=0, v=32))
    prism('post', [(.2735, .0295), (.2770, .0295), (.2762, .0420), (.2743, .0420)], .0020, paint, 0)
    # Rear sight: a hollow drum that leans forward. The eye looks through the hole in its rear wall and over
    # the lower front, see g_sights in Weapon.cpp
    lean, c = math.radians(35), (-.0980, .0300)
    def turned(h, r, a): # height on the axis of the drum, radius, angle (0 = front)
        f = r*math.cos(a); return (c[0] + h*math.sin(lean) + f*math.cos(lean), r*math.sin(a), c[1] + h*math.cos(lean) - f*math.sin(lean))
    n, rows = 72, [(0, .0088, 0), (.0006, .0096, 0), (.0050, .0096, 0), (.0054, .0100, 0)]
    rows += [(.0058 + .0011*k, .0100, 1 + k % 2) for k in range(8)] # knurled
    rows += [(.0140, .0100, 0), (.0150, .0095, 0), (.0150, .0084, 0), (.0144, .0080, 0), (.0030, .0080, 0)]
    v = [turned(h, r + (.0008 if k and (min(m, n - m)//2 + k) % 2 else 0), 2*math.pi*m/n) for h, r, k in rows for m in range(n)]
    f = [[k*n + m, k*n + (m + 1) % n, (k + 1)*n + (m + 1) % n, (k + 1)*n + m] for k in range(len(rows) - 1) for m in range(n)]
    drum = add('drum', v, f + [list(range(n)), list(range((len(rows) - 1)*n, len(rows)*n))[::-1]], material('satin drum'), 0, 1, 'body')
    cut(drum, tube(-.1250, -.0940, .0034, .0422, dark, bev=0, v=28), *[tube(y - .004, y + .004, .0016, .0365, dark, axis='Y', at=-.0940, bev=0, v=14) for y in (-.010, .010)])
    prism('rsbase', [(-.1180, .0175), (-.0700, .0175), (-.0730, .0225), (-.0790, .0245), (-.1130, .0245), (-.1160, .0225)], .0270, paint, .0014)
    prism('wedge', [(-.1100, .0200), (-.0830, .0200), (-.0860, .0228), (-.0898, .0247), (-.1066, .0363), (-.1100, .0345)], .0190, hull, .0008) # dark, it is in front of the eyes
    for y in (-1, 1): prism('ear', [(-.1130, .0200), (-.0830, .0200), (-.0850, .0290), (-.0930, .0385), (-.0985, .0410), (-.1070, .0410), (-.1115, .0385), (-.1130, .0340)], .0027, paint, .0010, y=y*.0123)
    o = tube(-.1118, -.1090, .0032, .0290, paint, v=18, bev=.0005)
    cut(o, prism('screw', [(-.1200, .0285), (-.1111, .0285), (-.1111, .0295), (-.1200, .0295)], .010, dark, 0))
    # Slim handguard: smooth, with a flat side and a step along the upper edge
    side = [(.0118, .0045), (.0186, .0032), (.0206, -.0010), (.0206, -.0050), (.0218, -.0066), (.0218, -.0230), (.0190, -.0315), (.0128, -.0372), (.0060, -.0388)]
    extrude('guard', mirrored(side), [(.1085, .90), (.1130, .985), (.1200, 1), (.2180, 1), (.2420, .965), (.2580, .90), (.2620, .84)], hull, .0010, seg=3, zc=-.008)
    tube(-.0206, .0206, .0026, -.0125, paint, axis='Y', at=.2490, v=16) # the pin that holds it
    prism('lip', [(.1130, -.0385), (.1180, -.0425), (.1240, -.0425), (.1300, -.0385)], .024, hull, .0012)
    # Trigger housing and grip in one piece
    prism('lower', [(-.1350, -.0170), (.0300, -.0170), (.0300, -.0330), (.0160, -.0375), (-.0350, -.0400), (-.0960, -.0410), (-.1200, -.0370), (-.1350, -.0300)], .0310, paint, .0030, seg=3)
    loft('grip', [(-.036,.0285,-.0990,-.0440),(-.044,.0290,-.0965,-.0480),(-.052,.0295,-.0945,-.0500),(-.062,.0305,-.0955,-.0520),(-.074,.0320,-.0995,-.0550),(-.088,.0325,-.1035,-.0590),(-.102,.0318,-.1070,-.0635),(-.114,.0315,-.1110,-.0670),(-.121,.0325,-.1145,-.0670),(-.1245,.0295,-.1130,-.0690)], hull, axis='Z', n=28, power=2.7)
    prism('tg', [(-.0560, -.0655), (.0040, -.0655), (.0120, -.0600), (.0180, -.0340), (.0135, -.0340), (.0080, -.0570), (.0025, -.0618), (-.0560, -.0618)], .0125, hull, .0012)
    prism('trigger', [(-.026, -.036), (-.014, -.036), (-.013, -.046), (-.008, -.057), (-.012, -.0585), (-.020, -.049)], .0075, paint, .0015, joint='trigger')
    # Selector at automatic fire: the white line points up, the handle is on the other side and hangs down.
    # The marks from the bottom to the top: safe, one shot, two shots, automatic
    px, pz, hx, hz = -.0620, -.0300, .26, -.966 # pivot, direction of the handle
    at = lambda u, w: (px + u*hx - w*hz, pz + u*hz + w*hx)
    tube(-.0174, .0174, .0055, pz, paint, axis='Y', at=px, v=28)
    for y in (-1, 1):
        prism('lever', [at(.0054*math.cos(math.radians(a)), .0054*math.sin(math.radians(a))) for a in range(75, 286, 15)] + [at(.0060, -.0040), at(.0105, -.0022), at(.0150, -.0016), at(.0168, .0002), at(.0165, .0022), at(.0145, .0036), at(.0070, .0047)], .0034, paint, .0010, y=y*.0182)
        prism('line', [(px - .0005, pz + .0014), (px + .0005, pz + .0014), (px + .0005, pz + .0050), (px - .0005, pz + .0050)], .0006, white, 0, y=y*.0199)
    def bullets(x, z, count, m, step=.0036): # in a frame
        w = count*step/2
        for k in range(count):
            b = x - w + (k + .5)*step
            prism('bullet', [(b - .0013, z - .0005), (b + .0004, z - .0005), (b + .0013, z), (b + .0004, z + .0005), (b - .0013, z + .0005)], .0315, m, 0)
        for d in (-1, 1):
            prism('frame', [(x - w, z + d*.0011 - .00014), (x + w, z + d*.0011 - .00014), (x + w, z + d*.0011 + .00014), (x - w, z + d*.0011 + .00014)], .0315, m, 0)
            prism('frame', [(x + d*w - .00014, z - .0012), (x + d*w + .00014, z - .0012), (x + d*w + .00014, z + .0012), (x + d*w - .00014, z + .0012)], .0315, m, 0)
    bullets(px, pz + .0076, 7, red); bullets(px + .0125, pz + .0022, 2, red); bullets(px + .0105, pz - .0042, 1, red); bullets(px + .0098, pz - .0078, 1, white)
    for x, z in ((-.1230, -.0245), (.0225, -.0245)): tube(-.0166, .0166, .0036, z, bolt, axis='Y', at=x, v=16)
    # Magazine, it is taken out in the reload animation
    prism('well', [(.0270, -.0150), (.0770, -.0150), (.0775, -.0480), (.0740, -.0530), (.0280, -.0460)], .0300, paint, .0026)
    prism('well edge', [(.0265, -.0405), (.0785, -.0470), (.0750, -.0535), (.0270, -.0465)], .0320, paint, .0012)
    prism('release', [(.0170, -.0370), (.0275, -.0370), (.0275, -.0580), (.0215, -.0560)], .0130, paint, .0010)
    front, back = [], []
    for i in range(17):
        t = i/16; a = t*.36; R = .42
        front.append((.069 + R*(1 - math.cos(a)), -.046 - R*math.sin(a)))
        back.append((.035 + R*(1 - math.cos(a)) + .003*t, -.040 - R*math.sin(a) - .001*t))
    prism('mag', front + back[::-1], .0215, paint, .0030, seg=3, joint='toob')
    at = lambda f, i: tuple(front[i][k]*f + back[i][k]*(1 - f) for k in (0, 1))
    for f in (.22, .50, .78): prism('magrib', [at(f + .055, i) for i in range(3, 15)] + [at(f - .055, i) for i in range(14, 2, -1)], .0236, paint, .0009, joint='toob')
    prism('magfloor', [front[-1], back[-1], (back[-1][0] + .0015, back[-1][1] - .0055), (front[-1][0] + .0015, front[-1][1] - .0055)], .0250, paint, .0014, joint='toob')
    # Stock: a steel cap on the receiver, two rods and a thin butt plate
    extrude('cap', mirrored([(y*1.05, z*1.05) for y, z in half[:-3]] + [(.0177, -.0290), (.0130, -.0345), (0, -.0345)]), [(-.1590, .95), (-.1550, 1), (-.1330, 1), (-.1315, .975)], paint, .0012, zc=-.006)
    for y in (-1, 1):
        prism('rod', [(-.3450, -.0060), (-.1400, -.0060), (-.1400, .0040), (-.3450, .0040)], .0052, paint, .0016, y=y*.0155, seg=3)
        prism('groove', [(-.3300, -.0022), (-.1620, -.0022), (-.1620, .0002), (-.3300, .0002)], .0008, hull, .0002, y=y*.0181, seg=1)
    prism('catch', [(-.1700, -.0330), (-.1560, -.0330), (-.1560, -.0180), (-.1640, -.0180), (-.1700, -.0240)], .0200, paint, .0014)
    loft('butt', smooth([(.0200,.0200,-.3520,-.3430),(.0140,.0380,-.3560,-.3390),(-.0010,.0410,-.3540,-.3380),(-.0250,.0380,-.3500,-.3400),(-.0550,.0350,-.3500,-.3400),(-.0850,.0330,-.3540,-.3430),(-.0960,.0220,-.3560,-.3480)]), grip, axis='Z', n=28, power=3.0)
    tube(-.0170, .0170, .0042, -.0230, bolt, axis='Y', at=-.1450, v=18)

    finish('mp5', size=3072, eyes=[(-.32, .10, .12), (-.217, 0, .042)], extra={'satin steel': used})

def launcher():
    """Rocket launcher: a short tube with a box magazine for four rockets"""
    olive, bolt, yellow, blue = (material(m) for m in ('olive', 'bolt', 'yellow', 'blued'))
    hull, pad = material('gray polymer'), material('pad')
    Z, R = .022, .0430 # axis and radius of the tube
    def turned(name, profile, mat, n=44, joint='body'): # (x, radius)
        return loft(name, [(x, 2*r, Z - r, Z + r) for x, r in profile], mat, n=n, power=2, joint=joint)
    # The barrel is open, one can look inside
    pts, prof = [], [(-.300, R), (.366, R), (.370, R + .004), (.400, R + .006), (.408, R + .004), (.408, R - .003), (.400, R - .0045)]
    n = 44; circle = [(math.cos(math.tau*i/n), math.sin(math.tau*i/n)) for i in range(n)]
    faces = lambda k: [[j*n + i, j*n + (i + 1) % n, (j + 1)*n + (i + 1) % n, (j + 1)*n + i] for j in range(k - 1) for i in range(n)]
    o = add('barrel', [(x, r*c, Z + r*s) for x, r in prof for c, s in circle], faces(len(prof)), olive, 0, 1, 'body')
    bore = [(.400, R - .0045), (.150, R - .0045), (.149, .001)]
    o = add('bore', [(x, r*c, Z + r*s) for x, r in bore for c, s in circle], faces(3), dark, 0, 1, 'body')
    if o.data.polygons[0].normal.z*(o.data.polygons[0].center.z - Z) > 0: o.data.flip_normals() # it is seen from the inside
    for x in (.352, .120, -.120, -.285): turned('ring', [(x - .009, R), (x - .008, R + .0035), (x + .008, R + .0035), (x + .009, R)], blue)
    turned('stripe', [(.316, R), (.3165, R + .0008), (.3335, R + .0008), (.334, R)], yellow)
    # Back end: a cone with slots for the hot gas
    turned('vent', [(-.372, .030), (-.370, .034), (-.340, R + .002), (-.300, R + .003), (-.294, R)], blue)
    turned('vent hole', [(-.3728, .026), (-.371, .027)], dark)
    for i in range(8):
        a = math.tau*(i + .5)/8
        o = prism('slot', [(-.350, -.004), (-.312, -.004), (-.312, .004), (-.350, .004)], .004, dark, 0)
        for v in o.data.vertices: # around the tube
            x, y, z = v.co; r = (R + .0018 if x > -.33 else R - .0005) + y; v.co = (x, r*math.cos(a) - z*math.sin(a), Z + r*math.sin(a) + z*math.cos(a))
    # Heat shield in front, with a rough lower half for the hand
    turned('shield', [(.190, R + .001), (.194, R + .007), (.300, R + .007), (.304, R + .001)], hull)
    for i in range(8): turned('groove', [(.203 + i*.012, R + .0074), (.2035 + i*.012, R + .0086), (.2085 + i*.012, R + .0086), (.209 + i*.012, R + .0074)], pad)
    # Housing with the magazine
    prism('housing', [(-.135, .010), (.112, .010), (.112, -.040), (.100, -.048), (-.120, -.048), (-.135, -.036)], .064, olive, .007, seg=3)
    for y in (-1, 1):
        prism('plate', [(-.118, -.004), (.094, -.004), (.094, -.036), (-.118, -.036)], .004, blue, .0015, y=y*.0325)
        for x in (-.108, -.012, .084): tube(-.0365, .0365, .0042, -.020, bolt, axis='Y', at=x, v=14)
    prism('well', [(.012, -.044), (.106, -.044), (.106, -.066), (.012, -.062)], .074, blue, .004, seg=3)
    prism('mag', [(.018, -.030), (.100, -.030), (.104, -.170), (.022, -.170)], .066, olive, .006, seg=3, joint='toob')
    for x in (.040, .061, .082): prism('rib', [(x - .004, -.070), (x + .004, -.070), (x + .0065, -.160), (x - .0015, -.160)], .070, olive, .0016, joint='toob')
    prism('mag floor', [(.017, -.166), (.108, -.166), (.108, -.178), (.017, -.178)], .072, hull, .003, joint='toob')
    prism('mag mark', [(.030, -.076), (.036, -.076), (.036, -.086), (.030, -.086)], .0672, yellow, 0, joint='toob')
    prism('release', [(.000, -.046), (.012, -.046), (.012, -.072), (.004, -.068)], .020, blue, .0015)
    # Grip, trigger and shoulder rest
    loft('grip', [(-.036,.032,-.092,-.040),(-.050,.033,-.094,-.046),(-.065,.034,-.097,-.051),(-.090,.035,-.106,-.059),(-.112,.035,-.114,-.067),(-.122,.037,-.118,-.067),(-.126,.033,-.116,-.071)], hull, axis='Z', n=28, power=2.5)
    guard(-.044, -.050, .012, hull)
    loft('shoulder', [(-.262,.052,-.128,-.012),(-.258,.058,-.132,-.008),(-.236,.058,-.128,-.004),(-.222,.054,-.108,-.002),(-.206,.046,-.070,-.004),(-.196,.040,-.044,-.006)], hull, n=30, power=3.2)
    loft('shoulder pad', [(-.276,.050,-.126,-.014),(-.273,.057,-.131,-.009),(-.260,.058,-.132,-.008)], pad, n=30, power=3.0)
    # Sight on the left side
    prism('rail', [(-.060, Z + R - .003), (.080, Z + R - .003), (.080, Z + R + .007), (-.060, Z + R + .007)], .020, blue, .0015)
    prism('sight', [(-.040, Z + R + .006), (.050, Z + R + .006), (.050, Z + R + .034), (.040, Z + R + .040), (-.030, Z + R + .040), (-.040, Z + R + .032)], .034, hull, .005, seg=3)
    tube(-.0415, -.0385, .0120, Z + R + .023, glass, v=24, bev=0); tube(.0485, .0515, .0130, Z + R + .023, glass, v=24, bev=0)
    ring(-.041, Z + R + .023, .0128, .0014, blue)
    finish('launcher')

def grenadelauncher():
    """Break action with a long, wide barrel and a drum for three grenades. The axis of the
    drum is z = -.004, the upper chamber is behind the barrel"""
    walnut, blue, frame, olive, yellow, brass = (material(m) for m in ('wood', 'blued', 'case steel', 'olive', 'yellow', 'brass'))
    C, OFF, B = -.004, .0240, .0205 # axis, distance of the chambers, bore
    Z = C + OFF
    def turned(name, profile, mat, z=Z, y=0, n=40, joint='body'): # (x, radius)
        o = loft(name, [(x, 2*r, z - r, z + r) for x, r in profile], mat, n=n, power=2, joint=joint)
        for v in o.data.vertices: v.co.y += y
        return o
    # Stock and action: the slim wrist grows to the round plate behind the drum
    stock(walnut, -.006, 2.25)
    loft('action', smooth([(-.066,.016,-.023,-.003),(-.052,.036,-.033,.006),(-.034,.045,-.036,.013),(-.012,.053,-.040,.022),(.008,.068,-.046,.034),(.020,.086,-.050,.041)]), frame, n=44, power=2.3)
    turned('plate', [(.018, .043), (.020, .0470), (.0225, .0480), (.0320, .0480), (.0338, .0470)], frame, z=C, n=56)
    loft('lever', [(-.052,.010,.006,.012),(-.046,.014,.007,.016),(-.034,.012,.012,.020),(-.012,.010,.021,.029),(.004,.012,.031,.038),(.014,.008,.037,.043)], blue, n=22, power=2.4)
    for y in (-1, 1): # rivets
        for x, z in ((-.030, -.018), (-.008, -.024)): tube(-.0275, .0275, .0036, z, blue, axis='Y', at=x, v=14)
    # The frame goes below the drum to the hinge
    prism('frame', [(.004, -.044), (.030, -.053), (.135, -.053), (.142, -.043), (.158, -.043), (.166, -.052), (.160, -.061), (.020, -.061), (.000, -.052)], .030, frame, .003, seg=3)
    for x in (.050, .080, .110): prism('hollow', [(x - .010, -.0565), (x + .010, -.0565), (x + .010, -.0615), (x - .010, -.0615)], .016, dark, .001)
    tube(-.020, .020, .0088, -.050, blue, axis='Y', at=.152, v=24); tube(-.0212, .0212, .0046, -.050, frame, axis='Y', at=.152, v=16)
    guard(-.044, -.050, .012, blue)
    # Barrel
    pts = [(math.cos(math.tau*i/44), math.sin(math.tau*i/44)) for i in range(44)]
    def surface(profile, mat): # outside and back through the bore, see double()
        n = len(pts)
        add('barrel', [(x, r*c, Z + r*s) for x, r in profile for c, s in pts],
            [[i*n + j, i*n + (j + 1) % n, (i + 1)*n + (j + 1) % n, (i + 1)*n + j] for i in range(len(profile) - 1) for j in range(n)], mat, 0, 1, 'barrel', recalc=False)
    R = .0248
    surface([(.1370, B), (.1375, .0290), (.1385, .0300), (.1560, .0300), (.1580, .0285), (.1600, R + .0008), (.3600, R), (.5800, R - .0008), (.5810, R + .0022), (.5830, R + .0034), (.6010, R + .0034), (.6030, R + .0022), (.6030, B + .0012), (.6015, B)], blue)
    surface([(.6015, B), (.2600, B), (.2590, .001)], dark)
    for x in (.3900, .3980): turned('ring', [(x - .0022, R - .001), (x - .0018, R + .0014), (x + .0018, R + .0014), (x + .0022, R - .001)], brass, joint='barrel')
    prism('lug', [(.138, -.004), (.170, -.004), (.166, -.040), (.158, -.052), (.146, -.052), (.140, -.040)], .024, blue, .003, seg=3, joint='barrel')
    loft('fore', smooth([(.172,.050,-.030,.012),(.180,.060,-.036,.018),(.205,.064,-.038,.022),(.255,.062,-.036,.022),(.300,.058,-.031,.021),(.330,.052,-.024,.018),(.340,.044,-.016,.014)]), walnut, n=36, power=2.5, joint='barrel')
    # Sights: a leaf with a notch, and a bead
    prism('leaf base', [(.142, Z + .027), (.176, Z + .024), (.176, Z + .028), (.166, Z + .033), (.142, Z + .033)], .016, blue, .001, joint='barrel')
    cut(prism('leaf', [(.146, Z + .032), (.150, Z + .032), (.150, Z + .043), (.146, Z + .043)], .022, blue, .0006, joint='barrel'),
        prism('notch', [(.14, Z + .0385), (.16, Z + .0385), (.16, Z + .05), (.14, Z + .05)], .0044, dark, 0))
    prism('bead base', [(.584, Z + R + .002), (.600, Z + R + .002), (.596, Z + R + .011), (.590, Z + R + .011)], .0040, blue, .0006, joint='barrel')
    loft('bead', [(Z + R + .0100, .0024, .5905, .5955), (Z + R + .0118, .0046, .5902, .5958), (Z + R + .0136, .0024, .5905, .5955)], brass, axis='Z', n=12, power=2, joint='barrel')
    # Drum with real chambers and flutes between them
    at = [(OFF*math.cos(a), C + OFF*math.sin(a)) for a in (math.pi/2 + math.tau*i/3 for i in range(3))]
    drum = turned('drum', [(.0350, .0440), (.0365, .0462), (.0400, .0468), (.1270, .0468), (.1330, .0452), (.1355, .0420)], olive, z=C, n=72, joint='thingy')
    cut(drum, *[tube(.02, .15, B + .0004, z, dark, y=y, v=36, bev=0) for y, z in at],
        *[tube(.052, .15, .0120, C - 2.13*(z - C), dark, y=-2.13*y, v=24, bev=0) for y, z in at])
    for y, z in at: turned('chamber', [(.0720, .0100), (.0725, B + .0002), (.1300, B + .0002), (.1302, .0100)], dark, z=z, y=y, n=30, joint='thingy')
    tube(.0342, .1366, .0052, C, blue, joint='thingy', v=18)
    # Three grenades, a star holds them together until they are in the drum
    for y, z in at:
        turned('case', [(.0336, .0205), (.0340, .0214), (.0352, .0214), (.0354, .0198), (.0640, .0197), (.0642, .0185)], brass, z=z, y=y, n=32, joint='toob')
        turned('primer', [(.0334, .0052), (.0337, .0056), (.0345, .0056)], blue, z=z, y=y, n=16, joint='toob')
        turned('grenade', [(.0630, .0186), (.0860, .0186), (.0875, .0192), (.0920, .0192), (.0930, .0184), (.1010, .0165), (.1080, .0120), (.1115, .0060), (.1122, .0010)], olive, z=z, y=y, n=32, joint='toob')
        turned('stripe', [(.0760, .0187), (.0762, .0190), (.0815, .0190), (.0817, .0187)], yellow, z=z, y=y, n=32, joint='toob')
    finish('grenadelauncher')

def defib():
    """Two paddles of a defibrillator, body: right hand, toob: left hand. The metal plate is in
    front (x), the handle behind it is upright"""
    grey, dark, red, plate, yellow = (material(m) for m in ('ivory', 'gray polymer', 'red', 'bright', 'yellow'))
    for joint in ('body', 'toob'):
        y0 = 0 if joint == 'body' else .20
        def moved(o):
            for v in o.data.vertices: v.co.y += y0
            return o
        side = 1 if joint == 'body' else -1 # the cable leaves on the outside
        moved(loft('grip', [(-.060,.026,-.014,.014),(-.045,.030,-.016,.015),(-.015,.032,-.018,.016),(.020,.032,-.018,.016),(.045,.030,-.016,.015),(.060,.026,-.014,.014)], dark, axis='Z', n=26, power=2.4, joint=joint))
        for z in (-1, 1): # the frame between handle and plate
            pts = [(-.016, .050), (-.012, .068), (.050, .066), (.062, .050), (.050, .044), (.014, .050)]
            moved(prism('arm', [(x, z*h) for x, h in pts], .032, grey, .005, seg=3, joint=joint))
        moved(loft('housing', [(.046,.070,-.052,.052),(.050,.092,-.066,.066),(.066,.100,-.072,.072),(.072,.098,-.071,.071)], grey, n=48, power=5, joint=joint))
        moved(loft('rim', [(.071,.104,-.075,.075),(.073,.108,-.077,.077),(.079,.108,-.077,.077),(.081,.104,-.075,.075)], dark, n=48, power=5, joint=joint))
        moved(loft('plate', [(.080,.092,-.066,.066),(.0835,.090,-.065,.065),(.0840,.086,-.063,.063)], plate, n=48, power=5, joint=joint))
        moved(loft('button', [(.064,.020,-.006,.014),(.072,.020,-.006,.014),(.0745,.016,-.004,.012)], red, axis='Z', n=20, power=2, joint=joint))
        moved(prism('stripe', [(.0520, -.058), (.0600, -.063), (.0600, .063), (.0520, .058)], .0985, yellow, .001, joint=joint))
        # Spiral cable from the lower end down out of the view
        r, R, turns, n, m = .0032, .0090, 13, 13*14, 7; path = []
        for i in range(n + 1):
            t = i/n; a = math.tau*turns*t; f = min(1, 6*t); z = -.066 - .26*t
            c = np.array([-.004 - .10*t*t, -side*.05*t*t, z]); path.append(c + R*f*np.array([math.cos(a), math.sin(a), 0]))
        v, faces = [], []
        for i, p in enumerate(path):
            d = path[min(i + 1, n)] - path[max(i - 1, 0)]; d /= np.linalg.norm(d); u = np.cross(d, (.1, .2, 1)); u /= np.linalg.norm(u); w = np.cross(d, u)
            v += [tuple(p + r*(math.cos(math.tau*k/m)*u + math.sin(math.tau*k/m)*w)) for k in range(m)]
        faces = [[i*m + k, i*m + (k + 1) % m, (i + 1)*m + (k + 1) % m, (i + 1)*m + k] for i in range(n) for k in range(m)] + [list(range(m)), list(range(n*m, n*m + m))[::-1]]
        moved(add('cable', v, faces, dark, 0, 1, joint))
    finish('defib')

WEAPONS = dict(defib=defib, grenadelauncher=grenadelauncher, mp5=mp5, pistol=pistol, shotgun=shotgun, double=double, sniper=sniper, k98=k98, launcher=launcher)
if __name__ == '__main__':
    names = sys.argv[sys.argv.index('--') + 1:] if '--' in sys.argv else list(WEAPONS)
    for name in names:
        reset(); materials(); WEAPONS[name]()
