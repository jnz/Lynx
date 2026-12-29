"""Bakes scanned PBR materials (ambientCG, CC0) into the textures of a model.

The scans are projected from three sides, so the UV map has no visible seams.
PBR has to be a directory with <asset>/{Color,Roughness,Displacement}.png
"""
import bpy, os, time
import numpy as np

PBR = os.environ.get('PBR', 'pbr')
FAST = 'FAST' in os.environ # small textures, to check the shape

class Surface:
    """asset: name of the scan, size: of one tile in meters, color: average
    color (linear) of the result, contrast: how much of the scan is visible"""
    def __init__(self, asset, size, color, metal=0.0, rough=.5, contrast=1.0, bump=1.0,
                 wear=None, wearmetal=None, wearrough=.3, worn=1.0, dirt=.35, mapping='box', edge=.0010):
        self.__dict__.update(locals())

def image(asset, name, data):
    path = os.path.abspath('%s/%s/%s.png' % (PBR, asset, name))
    img = bpy.data.images.load(path, check_existing=True)
    img.colorspace_settings.name = 'Non-Color' if data else 'sRGB'
    return img

def average(img):
    if 'average' not in img:
        a = np.empty(img.size[0]*img.size[1]*4, np.float32); img.pixels.foreach_get(a)
        a = a.reshape(-1, 4)[::7, :3]
        if img.colorspace_settings.name == 'sRGB':
            a = np.where(a <= .04045, a/12.92, ((a + .055)/1.055)**2.4)
        img['average'] = [float(x) for x in a.mean(0)]
    return list(img['average'])

class Nodes:
    """Short names to build the node tree"""
    def __init__(self, mat):
        mat.use_nodes = True
        self.t = mat.node_tree; self.t.nodes.clear()
    def new(self, kind, **k):
        n = self.t.nodes.new('ShaderNode' + kind)
        for a, b in k.items(): setattr(n, a, b)
        return n
    def set(self, socket, x):
        if hasattr(x, 'links') or isinstance(x, bpy.types.NodeSocket): self.t.links.new(x, socket)
        else: socket.default_value = x
    def math(self, op, a, b=0.0, clamp=False):
        n = self.new('Math', operation=op, use_clamp=clamp)
        self.set(n.inputs[0], a); self.set(n.inputs[1], b)
        return n.outputs[0]
    def add(self, a, b): return self.math('ADD', a, b)
    def sub(self, a, b): return self.math('SUBTRACT', a, b)
    def mul(self, a, b, clamp=False): return self.math('MULTIPLY', a, b, clamp)
    def step(self, a, b, x):
        """0 below a, 1 above b (or the other way round)"""
        n = self.new('MapRange', interpolation_type='SMOOTHSTEP')
        lo, hi = min(a, b), max(a, b)
        self.set(n.inputs[0], x); n.inputs[1].default_value = lo; n.inputs[2].default_value = hi
        n.inputs[3].default_value, n.inputs[4].default_value = (0, 1) if a < b else (1, 0)
        return n.outputs[0]
    def mix(self, f, a, b, mode='MIX'):
        n = self.new('Mix', data_type='RGBA', blend_type=mode, clamp_result=False)
        s = [i for i in n.inputs if i.type == 'RGBA']
        self.set(n.inputs[0], f)
        for i, x in zip(s, (a, b)): self.set(i, (*x, 1) if isinstance(x, (tuple, list)) else x)
        return [o for o in n.outputs if o.type == 'RGBA'][0]
    def lerp(self, f, a, b): return self.add(self.mul(a, self.sub(1.0, f)), self.mul(b, f))
    def attr(self, name): return self.new('Attribute', attribute_name=name).outputs['Fac']
    def coords(self, scale, uv=False):
        co = self.new('TexCoord').outputs['UV' if uv else 'Object']
        m = self.new('Mapping'); self.t.links.new(co, m.inputs[0])
        m.inputs['Scale'].default_value = (scale,)*3 if np.isscalar(scale) else scale
        return m.outputs[0]
    def tex(self, img, scale, uv=False):
        n = self.new('TexImage', image=img, projection='FLAT' if uv else 'BOX')
        if not uv: n.projection_blend = .35
        self.t.links.new(self.coords(scale, uv), n.inputs[0])
        return n.outputs[0]
    def grey(self, socket):
        n = self.new('SeparateColor'); self.t.links.new(socket, n.inputs[0]); return n.outputs[0]
    def noise(self, scale, detail=5.0, rough=.55):
        n = self.new('TexNoise'); n.inputs['Scale'].default_value = 1.0
        n.inputs['Detail'].default_value = detail; n.inputs['Roughness'].default_value = rough
        self.t.links.new(self.coords(scale), n.inputs['Vector'])
        return n.outputs[0]

def scan(n, s):
    """Color, roughness and height of a scan"""
    uv = s.mapping == 'uv'
    scale = 1/s.size if np.isscalar(s.size) else tuple(1/x for x in s.size)
    img = image(s.asset, 'Color', False); av = average(img)
    rel = n.mix(1.0, n.tex(img, scale, uv), tuple(1/max(a, 1e-3) for a in av), 'MULTIPLY') # average is 1
    col = n.mix(1.0, n.mix(s.contrast, (1, 1, 1), rel), s.color, 'MULTIPLY')
    img = image(s.asset, 'Roughness', True)
    rough = n.add(n.mul(n.sub(n.grey(n.tex(img, scale, uv)), average(img)[0]), 1.3*s.contrast), s.rough)
    img = image(s.asset, 'Displacement', True)
    return col, rough, n.sub(n.grey(n.tex(img, scale, uv)), average(img)[0])

def surface(n, s, extra=None):
    """Returns color, metalness, roughness and height (in meters) of a material.
    extra(n, color, metal, rough, height) can change the result"""
    col, rough, height = scan(n, s)
    height = n.mul(height, .0004*s.bump)
    metal = s.metal
    if s.wear:
        # worn edges: there, the normal of the rounded edge is a different one
        bev = n.new('Bevel', samples=8); bev.inputs['Radius'].default_value = s.edge
        dot = n.new('VectorMath', operation='DOT_PRODUCT')
        n.t.links.new(bev.outputs[0], dot.inputs[0]); n.t.links.new(n.new('NewGeometry').outputs['True Normal'], dot.inputs[1])
        edge = n.step(.015, .13, n.sub(1.0, dot.outputs['Value']))
        wear = n.mul(edge, n.step(.40, .66, n.add(n.mul(n.noise(45), .72), n.mul(n.noise(420, 3), .28))))
        scratch = n.grey(n.tex(image('Scratches003', 'Color', True), 1/.09))
        wear = n.math('MAXIMUM', n.mul(wear, s.worn), n.mul(n.mul(n.step(.35, .9, scratch), n.step(.5, .68, n.noise(14))), .42*s.worn))
        col = n.mix(wear, col, s.wear)
        metal = n.lerp(wear, metal, s.metal if s.wearmetal is None else s.wearmetal)
        rough = n.lerp(wear, rough, s.wearrough)
        height = n.sub(height, n.mul(wear, .00002))
    # oil of the fingers, dust
    smudge = n.noise(28, 6, .65)
    rough = n.add(rough, n.mul(n.sub(smudge, .5), .22))
    col = n.mix(n.mul(n.step(.45, .75, n.noise(11, 6, .6)), .25), col, n.mix(1.0, col, (.72, .69, .64), 'MULTIPLY'))
    if extra: col, metal, rough, height = extra(n, col, metal, rough, height)
    return col, metal, rough, height

def bake(obj, out, name, surfaces, size=2048, extra=None, margin=10, aodist=.05, source=None, cage=.012):
    """surfaces: dict material name -> Surface, source: another object with more details"""
    if FAST: size //= 4
    sc = bpy.context.scene
    sc.render.engine = 'CYCLES'; sc.cycles.use_denoising = False
    sc.render.bake.margin = margin
    try: # the graphics card is a lot faster
        pref = bpy.context.preferences.addons['cycles'].preferences
        pref.compute_device_type = os.environ.get('DEVICE', 'OPTIX'); pref.get_devices()
        for d in pref.devices: d.use = d.type == pref.compute_device_type
        if any(d.use for d in pref.devices): sc.cycles.device = 'GPU'
    except (TypeError, KeyError): pass
    if not sc.world: sc.world = bpy.data.worlds.new('w')
    sc.world.light_settings.distance = aodist
    res = {}
    bpy.ops.object.select_all(action='DESELECT')
    if source:
        source.select_set(True)
        target = bpy.data.materials.new('target'); target.use_nodes = True
        obj.data.materials.clear(); obj.data.materials.append(target)
        for p in obj.data.polygons: p.material_index = 0
        node = target.node_tree.nodes.new('ShaderNodeTexImage'); target.node_tree.nodes.active = node
        sc.render.bake.use_selected_to_active = True; sc.render.bake.cage_extrusion = cage
    bpy.context.view_layer.objects.active = obj; obj.select_set(True)
    for what in ('color', 'orm', 'normal', 'ao'):
        sc.cycles.samples = 4 if FAST else dict(color=12, orm=12, normal=20, ao=64)[what]
        img = bpy.data.images.new(what, size, size, float_buffer=True); img.colorspace_settings.name = 'Non-Color'
        if source: node.image = img
        for mat in (source or obj).data.materials:
            s = surfaces[mat.name.split('.')[0]]
            n = Nodes(mat)
            col, metal, rough, height = surface(n, s, (extra or {}).get(mat.name.split('.')[0]))
            o = n.new('OutputMaterial'); link = n.t.links.new
            if what in ('color', 'orm'):
                em = n.new('Emission'); link(em.outputs[0], o.inputs[0])
                if what == 'color': n.set(em.inputs[0], col)
                else:
                    c = n.new('CombineColor'); link(c.outputs[0], em.inputs[0])
                    n.set(c.inputs[0], 1.0); n.set(c.inputs[1], n.math('MINIMUM', n.math('MAXIMUM', rough, .12), 1.0)); n.set(c.inputs[2], metal)
            else:
                d = n.new('BsdfDiffuse'); link(d.outputs[0], o.inputs[0])
                b = n.new('Bump'); b.inputs['Strength'].default_value = 1.0; b.inputs['Distance'].default_value = 1.0
                n.set(b.inputs['Height'], height)
                if what == 'normal' and s.mapping == 'box' and s.edge:
                    bev = n.new('Bevel', samples=8); bev.inputs['Radius'].default_value = s.edge*.7
                    link(bev.outputs[0], b.inputs['Normal'])
                link(b.outputs[0], d.inputs['Normal'])
            t = n.new('TexImage', image=img); n.t.nodes.active = t
        t0 = time.time()
        bpy.ops.object.bake(type=dict(ao='AO', normal='NORMAL').get(what, 'EMIT'), use_selected_to_active=bool(source), cage_extrusion=cage if source else 0)
        a = np.empty(size*size*4, np.float32); img.pixels.foreach_get(a)
        print('   %s: %.1f s' % (what, time.time() - t0), sc.cycles.device, flush=True)
        res[what] = a.reshape(size, size, 4)[::-1, :, :3].copy()
    ao = np.clip(res['ao'][:, :, :1], 0, 1)
    if FAST is False: ao = (ao + np.roll(ao, 1, 0) + np.roll(ao, 1, 1) + np.roll(ao, -1, 0) + np.roll(ao, -1, 1))/5
    color = np.clip(res['color'], 0, 1)*(1 - .45*(1 - ao)) # dirt collects in the corners
    color = np.where(color <= .0031308, color*12.92, 1.055*np.power(np.maximum(color, 1e-6), 1/2.4) - .055)
    orm = np.clip(res['orm'], 0, 1); orm[:, :, 1] = np.clip(orm[:, :, 1] + .2*(1 - ao[:, :, 0]), 0, 1); orm[:, :, 0] = ao[:, :, 0]
    if size > 2048: # roughness and metal are smooth, save some memory
        from PIL import Image
        orm = np.asarray(Image.fromarray(np.uint8(orm*255 + .5)).resize((2048, 2048), Image.LANCZOS), np.float32)/255
    for suffix, a in (('', color), ('_bump', res['normal']), ('_orm', orm)):
        save(a, os.path.join(out, name + suffix + '.jpg'))

def save(a, path):
    from PIL import Image
    Image.fromarray(np.uint8(np.clip(a, 0, 1)*255 + .5)).save(path, quality=92, subsampling=0)
