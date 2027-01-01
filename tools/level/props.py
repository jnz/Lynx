"""Prepares the free models of polyhaven.com (CC0) for the level: fewer triangles, smaller
textures, and leaves that are cut out, because the level has no transparent textures.

The alpha channel of the plants is a separate download ("Alpha" at polyhaven.com), next to the glTF file.

    blender -b --factory-startup -P props.py -- <folder with the glTF models> <folder baselynx/material> <output folder>
"""
import os
import sys
import bpy
import numpy as np

SRC, MATERIALS, OUT = sys.argv[sys.argv.index('--')+1:][:3]
UNITS = 2.3     # per meter

# name: (model, parts of it (the end of the object names, None: all), number of triangles)
PROPS = {
    'coveredcar': ('covered_car', None, 3000), 'concretebarrier': ('concrete_road_barrier_02', None, 220),
    'hydrant': ('fire_hydrant', ('_aged',), 900), 'trashcan': ('metal_trash_can', ('_rust', '_rust_handle_left', '_rust_handle_right', '_rust_lid'), 750),
    'trashcan2': ('metal_trash_can', ('can', 'can_handle_left', 'can_handle_right'), 650), 'tyre': ('old_tyre', None, 420),
    'utility': ('utility_box_01', None, 800), 'utility2': ('utility_box_02', None, 1000), 'barrel': ('barrel_03', None, 560), 'oldbarrel': ('Barrel_01', None, 560), 'trashbag': ('trashbag', None, 300),
    'carton': ('cardboard_box_01', None, 420), 'woodcrate': ('wooden_crate_02', ('_crate',), 900), 'sofa': ('sofa_02', None, 1100),
    'barchair': ('bar_chair_round_01', None, 700), 'roundtable': ('round_wooden_table_02', None, 700), 'chair': ('painted_wooden_chair_01', None, 724),
    'plasticchair': ('plastic_monobloc_chair_01', None, 900), 'shelves': ('steel_frame_shelves_03', None, 2400), 'planter': ('planter_box_02', None, 900),
    'pottedplant': ('potted_plant_02', None, 1800), 'smallplant': ('potted_plant_04', None, 1100), 'tv': ('Television_01', None, 800),
    'handtruck': ('hand_truck', None, 900), 'parklamp': ('street_lamp_01', None, 1300), 
    'rock1': ('rock_moss_set_01', ('_rock01',), 800), 'rock2': ('rock_moss_set_01', ('_rock02',), 800), 'rock3': ('rock_moss_set_01', ('_rock05',), 900),
    'cementbag': ('cement_bag', None, 400), 'generator': ('portable_generator', ('generator',), 3600), 'bookshelf': ('wooden_bookshelf_worn', None, 1700),
    'propane': ('propane_tank', None, 500), 'gnome': ('garden_gnome', None, 1000), 'firepit': ('stone_fire_pit', None, 1100),
    'branch1': ('dry_branches_medium_01', ('_a',), 260), 'branch2': ('dry_branches_medium_01', ('_b',), 220), 'stump': ('tree_stump_01', None, 700),
    'trunk': ('dead_tree_trunk_02', None, 1100), 'woodbench': ('painted_wooden_bench', None, 630),
    'fern1': ('fern_02', ('_a',), 420), 'fern2': ('fern_02', ('_b',), 620), 'fern3': ('fern_02', ('_d',), 420),
    'shrub1': ('shrub_03', ('_a',), 500), 'shrub2': ('shrub_03', ('_b',), 450), 'shrub3': ('shrub_03', ('_c',), 400),
    'weed1': ('weed_plant_02', ('_a_LOD0',), 350), 'weed2': ('weed_plant_02', ('_b_LOD0',), 300), 'weed3': ('weed_plant_02', ('_d_LOD0',), 250),
    'nettle1': ('nettle_plant', ('_tall_a_LOD0',), 450), 'nettle2': ('nettle_plant', ('_tall_b_LOD0',), 900), 'nettle3': ('nettle_plant', ('_medium_a_LOD0',), 350),
}
BIG = ('covered_car', 'street_lamp')    # 1024 instead of 512 pixels

saved = {}


def pixels(image, size):
    w, h = image.size
    a = np.empty(w*h*4, np.float32)
    image.pixels.foreach_get(a)
    a = a.reshape(h, w, 4)
    while size and a.shape[0] > size:
        a = (a[0::2, 0::2] + a[1::2, 0::2] + a[0::2, 1::2] + a[1::2, 1::2])/4
    return a


def linked(material, socket):
    """Picture of an input of the material"""
    todo = [l.from_node for l in material.node_tree.links if l.to_node.type == 'BSDF_PRINCIPLED' and l.to_socket.name == socket]
    while todo:
        n = todo.pop()
        if n.type == 'TEX_IMAGE': return n.image
        todo += [l.from_node for l in material.node_tree.links if l.to_node == n]
    return None


def write(path, a):
    image = bpy.data.images.new('out', a.shape[1], a.shape[0])
    image.colorspace_settings.name = 'Non-Color'
    b = np.ones(a.shape[:2] + (4,), np.float32); b[..., :3] = a[..., :3]
    image.pixels.foreach_set(b.ravel())
    image.file_format = 'JPEG'
    image.filepath_raw = path
    image.save(quality=88)
    bpy.data.images.remove(image)


def material(m, model):
    """Writes it to the game, returns its name and the alpha channel"""
    name = m.name.split('.')[0].lower().replace(' ', '_').replace('bar_chair', 'bar_chair_round_01')
    if 'glass' in name:
        return None, None
    if name in saved:
        return name, saved[name]
    size = 2048 if name.startswith('rock_moss') else 1024 if name.startswith(BIG) else 512     # the rocks need the 4k pictures
    color = linked(m, 'Base Color')
    color.colorspace_settings.name = 'Non-Color' # the pixels as they are in the file
    c = pixels(color, size)
    alpha = None
    files = [f for f in os.listdir(os.path.join(SRC, model)) if f.split('.')[0].lower().endswith(('alpha', 'opacity'))]
    if len(files) > 1: files = [f for f in files if name.endswith(f.split('_opacity')[0])]
    if files and (len(os.listdir(os.path.join(SRC, model, 'textures'))) == 3 or 'leaves' in name):
        alpha = pixels(bpy.data.images.load(os.path.join(SRC, model, files[0])), 1024)[..., 0]
        inside = pixels(bpy.data.images.load(os.path.join(SRC, model, files[0])), size)[..., :1] > 0.6
        if inside.any(): c[..., :3] = np.where(inside, c[..., :3], c[..., :3][inside[..., 0]].mean(0)) # no bright edges
    os.makedirs(os.path.join(MATERIALS, name), exist_ok=True)
    write(os.path.join(MATERIALS, name, 'color.jpg'), c)
    for file, socket in (('normal', 'Normal'), ('orm', 'Roughness')):
        im = linked(m, socket)
        im.colorspace_settings.name = 'Non-Color'
        write(os.path.join(MATERIALS, name, file+'.jpg'), pixels(im, size))
    saved[name] = alpha
    return name, alpha


def cut(tris, uvs, alpha):
    """Cuts the visible part out of the triangles"""
    h, w = alpha.shape
    a = alpha.copy()
    for _ in range(3): # smooth
        a = (a*2 + np.roll(a, 1, 0) + np.roll(a, -1, 0) + np.roll(a, 1, 1) + np.roll(a, -1, 1))/6
    at = lambda uv: a[int(uv[1]*h) % h, int(uv[0]*w) % w]
    out = []
    def go(p, t, depth):
        v = [at(x) for x in t]
        mid = [at((t[0]+t[1]+t[2])/3), at((t[0]+t[1])/2), at((t[1]+t[2])/2), at((t[2]+t[0])/2)]
        s = [x > 0.4 for x in v+mid]
        if all(s): out.append((p, t)); return
        edge = [np.linalg.norm(t[(i+1) % 3]-t[i]) for i in range(3)]
        if max(edge) > 0.02 and depth < 1 and any(s):
            i = int(np.argmax(edge)); j, k = (i+1) % 3, (i+2) % 3
            pm, tm = (p[i]+p[j])/2, (t[i]+t[j])/2
            go([p[i], pm, p[k]], [t[i], tm, t[k]], depth+1)
            go([pm, p[j], p[k]], [tm, t[j], t[k]], depth+1)
            return
        poly = []
        for i in range(3):
            j = (i+1) % 3
            if v[i] > 0.4: poly.append((p[i], t[i]))
            if (v[i] > 0.4) != (v[j] > 0.4):
                f = (0.4-v[i])/(v[j]-v[i])
                poly.append((p[i]+(p[j]-p[i])*f, t[i]+(t[j]-t[i])*f))
        for i in range(2, len(poly)):
            out.append(([poly[0][0], poly[i-1][0], poly[i][0]], [poly[0][1], poly[i-1][1], poly[i][1]]))
    for p, t in zip(tris, uvs): go(list(p), list(t), 0)
    return out


def groups(pos, normals):
    """A different number for every smooth part, the edges between them are sharp"""
    parent = list(range(len(pos)))
    def find(i):
        while parent[i] != i: parent[i] = parent[parent[i]]; i = parent[i]
        return i
    edges = {}
    key = np.round(pos*2000).astype(int)
    for t in range(len(pos)):
        for k in range(3):
            a, b = (tuple(key[t, k]), normals[t, k]), (tuple(key[t, (k+1) % 3]), normals[t, (k+1) % 3])
            if b[0] < a[0]: a, b = b, a
            e = edges.setdefault((a[0], b[0]), [])
            for o, na, nb in e:
                if na @ a[1] > 0.95 and nb @ b[1] > 0.95: parent[find(t)] = find(o)
            e.append((t, a[1], b[1]))
    roots = {}
    return [roots.setdefault(find(i), len(roots)) % 7 for i in range(len(pos))]


def convert(name, model, parts, count):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.gltf(filepath=os.path.join(SRC, model, model+'.gltf'))
    objects = [o for o in bpy.data.objects if o.type == 'MESH' and (not parts or o.name.endswith(parts))]
    total = 0
    for o in objects:
        o.data.calc_loop_triangles(); total += len(o.data.loop_triangles)
    for o in objects:
        if total > count:
            w = o.modifiers.new('w', 'WELD'); w.merge_threshold = 0.0005
            d = o.modifiers.new('d', 'DECIMATE'); d.ratio = count/total; d.use_collapse_triangulate = True
    graph = bpy.context.evaluated_depsgraph_get()
    pos, uvs, mats, names = [], [], [], []
    for o in objects:
        mesh = o.evaluated_get(graph).to_mesh()
        mesh.calc_loop_triangles()
        world = np.array(o.matrix_world)
        co = np.array([v.co[:] + (1,) for v in mesh.vertices]) @ world.T
        co = np.stack([co[:, 0], co[:, 2], -co[:, 1]], 1)*UNITS
        uv = np.array([d.uv[:] for d in mesh.uv_layers[0].data])
        nr = np.array([c.vector[:] for c in mesh.corner_normals]) @ np.linalg.inv(world[:3, :3])
        loops = [t for t in mesh.loop_triangles]
        for mi, m in enumerate(o.data.materials):
            l = [t for t in loops if t.material_index == mi]
            if not l: continue
            mname, alpha = material(m, model)
            if mname is None: continue
            p = np.array([[co[v] for v in t.vertices] for t in l]); t = np.array([[uv[v] for v in t.loops] for t in l]); n = np.array([[nr[v] for v in t.loops] for t in l])
            n /= np.maximum(np.linalg.norm(n, axis=2, keepdims=True), 1e-9)
            if alpha is not None:
                c = cut(p, t, alpha)
                if not c: continue
                p, t = np.array([x[0] for x in c]), np.array([x[1] for x in c])
                p = np.concatenate([p, p[:, ::-1]]); t = np.concatenate([t, t[:, ::-1] + 1.0]) # both sides
            else:
                t = t + np.array(groups(p, n))[:, None, None]
            if mname not in names: names.append(mname)
            pos.append(p); uvs.append(t); mats += [names.index(mname)]*len(p)
    pos, uvs = np.concatenate(pos), np.concatenate(uvs)
    lo, hi = pos.reshape(-1, 3).min(0), pos.reshape(-1, 3).max(0)
    pos -= [(lo[0]+hi[0])/2, lo[1], (lo[2]+hi[2])/2] # stands at 0,0,0
    np.savez_compressed(os.path.join(OUT, name+'.npz'), pos=pos.astype(np.float32), uv=uvs.astype(np.float32), mat=np.array(mats), names=np.array(names))
    print('## %-16s %5d triangles  %s  %s' % (name, len(pos), 'x'.join('%.1f' % x for x in hi-lo), ' '.join(names)))


os.makedirs(OUT, exist_ok=True)
for name, (model, parts, count) in PROPS.items():
    convert(name, model, parts, count)
