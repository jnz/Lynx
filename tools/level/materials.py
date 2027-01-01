"""Calculates the materials of tools/level that are not a scan: glass, car paint, signs, bark...

    python3 materials.py <folder baselynx/material> <Oswald.ttf>
"""
import os
import sys
import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

OUT = sys.argv[1]
FONT = sys.argv[2]   # https://github.com/google/fonts/tree/main/ofl/oswald
rnd = np.random.default_rng(3)


def noise(n, cells, seed):
    """Smooth and seamless, 0..1"""
    g = np.random.default_rng(seed).random((cells, cells))
    x = np.arange(n)*cells/n
    i = x.astype(int); f = x - i; f = f*f*(3-2*f)
    j = (i+1) % cells
    a = g[i][:, i]*(1-f) + g[i][:, j]*f
    b = g[j][:, i]*(1-f) + g[j][:, j]*f
    return a*(1-f[:, None]) + b*f[:, None]


def fbm(n, cells, seed, octaves=5):
    r, w, s = 0, 1, 0
    for o in range(octaves):
        r = r + w*noise(n, min(cells*2**o, n), seed+o); s += w; w *= 0.55
    return r/s


def save(name, color, height=None, ao=1.0, rough=0.6, metal=0.0, strength=2.0):
    color = np.asarray(color, float)
    n = color.shape[0]
    full = lambda v: np.broadcast_to(np.asarray(v, float), (n, n))
    height = full(0.0 if height is None else height)
    dx = (np.roll(height, -1, 1) - np.roll(height, 1, 1))*strength*n/512
    dy = (np.roll(height, -1, 0) - np.roll(height, 1, 0))*strength*n/512
    nrm = np.stack([-dx, dy, np.ones_like(dx)], 2)
    nrm /= np.linalg.norm(nrm, axis=2, keepdims=True)
    os.makedirs(os.path.join(OUT, name), exist_ok=True)
    for file, a in (('color', color), ('normal', nrm*0.5+0.5), ('orm', np.stack([full(ao), full(rough), full(metal)], 2))):
        Image.fromarray((np.clip(a, 0, 1)*255+0.5).astype(np.uint8)).save(os.path.join(OUT, name, file+'.jpg'), quality=90)


def rgb(c, m=1.0): return np.asarray(c, float)[None, None, :]*np.asarray(m, float)[..., None]


n = 512
y, x = np.mgrid[0:n, 0:n]/n
dirt = fbm(n, 4, 10)
fine = fbm(n, 32, 20, 3)

save('city_black', rgb((0.045, 0.045, 0.048), 0.8+0.5*fine), 0.02*fine, 1, 0.75)
# Window without light: dirty at the border
edge = np.minimum(np.minimum(x, 1-x), np.minimum(y, 1-y))
grime = np.clip(1.1-7*edge, 0, 1)*0.5 + 0.35*dirt
save('city_window_pane', rgb((0.035, 0.045, 0.055)) + rgb((0.10, 0.09, 0.075), grime), 0.004*dirt, 1, 0.10+0.4*grime)
# Behind a curtain. Only the bright part of the picture glows
fold = 0.5+0.5*np.sin(2*np.pi*(x*9 + 0.25*np.sin(2*np.pi*x*3)))
bulb = np.exp(-((x-0.45)**2*5 + (y-0.35)**2*4))
warm = (0.62+0.38*fold)*(0.55+0.6*bulb)
save('city_window_curtain', rgb((1.0, 0.72, 0.38), warm), 0.01*fold, 1, 0.3)
tv = 0.45+0.6*np.exp(-((x-0.6)**2*6+(y-0.6)**2*5))
blind = 0.55+0.45*(((y*22) % 1) > 0.25)
save('city_window_tv', rgb((0.55, 0.78, 1.0), tv*blind), 0, 1, 0.3)
# Lamps
tube = np.clip(1.25-abs(y-0.5)*1.6, 0, 1)
save('city_lamp_cold', rgb((0.86, 0.95, 1.0), tube), 0, 1, 0.3)
save('city_lamp_amber', rgb((1.0, 0.62, 0.15), np.clip(1.3-1.4*np.hypot(x-.5, y-.5), 0, 1)), 0, 1, 0.3)
# Road paint, nearly gone
save('city_roadpaint', rgb((0.62, 0.61, 0.57), 1-0.75*(fbm(n, 9, 31) > 0.53)*1.0) * (0.85+0.3*fine[..., None]), 0.02*fine, 1, 0.8)
# Roll-up door
rib = abs(((y*8) % 1)-0.5)*2
rust = np.clip((fbm(n, 5, 41)-0.52)*7, 0, 1)
c = rgb((0.34, 0.36, 0.36), 0.75+0.35*dirt)*(1-rust[..., None]) + rgb((0.23, 0.11, 0.055), 0.7+0.6*fine)*rust[..., None]
save('city_shutter_metal', c, 0.13*rib**0.6, 0.55+0.45*rib, 0.5+0.35*rust, 0.6*(1-rust), 3)
# Containers, the ribs are geometry
for name, col in (('red', (0.36, 0.09, 0.055)), ('blue', (0.07, 0.15, 0.22))):
    rust = np.clip((fbm(n, 6, 51+len(name))-0.55)*8, 0, 1)
    c = rgb(col, 0.75+0.5*dirt)*(1-rust[..., None]) + rgb((0.22, 0.105, 0.05), 0.6+0.7*fine)*rust[..., None]
    save('city_container_metal_'+name, c, 0.01*rust+0.01*fine, 1, 0.5+0.35*rust, 0.3*(1-rust))
# Cars that have been outside for a long time
for i, (name, col) in enumerate((('red', (0.30, 0.035, 0.03)), ('blue', (0.045, 0.085, 0.16)), ('white', (0.50, 0.50, 0.47)), ('green', (0.055, 0.12, 0.075)))):
    d = np.clip((fbm(n, 3, 61+i)-0.35)*2, 0, 1)
    rust = np.clip((fbm(n, 8, 71+i)-0.64)*10, 0, 1)
    c = rgb(col)*(1-0.45*d[..., None]) + rgb((0.13, 0.11, 0.085), 0.45*d)
    c = c*(1-rust[..., None]) + rgb((0.20, 0.09, 0.04), 0.6+0.7*fine)*rust[..., None]
    save('city_metal_'+name, c, 0.006*rust, 1, 0.28+0.4*d+0.3*rust, 0.15*(1-rust), 2)
# Bark
ridge = abs(fbm(n, 6, 81)*1.0 + 0.0 - 0.5)*2
strips = abs(((x*7 + 1.2*fbm(n, 3, 91)) % 1)-0.5)*2
h = strips**0.7*(0.6+0.4*fine)
save('city_bark', rgb((0.19, 0.155, 0.125), 0.35+0.8*h), 0.12*h, 0.5+0.5*h, 0.9, 0, 3)


def picture(size, draw, blur=0):
    im = Image.new('RGB', size, (0, 0, 0)); draw(im, ImageDraw.Draw(im))
    return im.filter(ImageFilter.GaussianBlur(blur)) if blur else im


def text(d, pos, s, size, fill, anchor='mm'): d.text(pos, s, font=ImageFont.truetype(FONT, size), fill=fill, anchor=anchor)


def neon(name, words, color):
    def draw(im, d): text(d, (256, 262), words, 230 if len(words) < 5 else 112, (255, 255, 255))
    core = picture((512, 512), draw)
    a = np.asarray(core, float)[..., 0]/255
    glow = np.asarray(core.filter(ImageFilter.GaussianBlur(14)), float)[..., 0]/255
    c = rgb((0.02, 0.02, 0.022), np.ones_like(a)) + rgb(color, 0.30*glow) + rgb(color, a) + 0.25*a[..., None]
    save(name, c, 0.05*a, 1, 0.4)


neon('city_lamp_red', 'LYNX', (1.0, 0.10, 0.09))
neon('city_lamp_teal', 'APOTHEKE', (0.05, 0.95, 0.80))


# Leaves, see Mesh.leaf: a row of grass, two rows for bushes, one with ivy
img = np.zeros((n, n, 3)); hl = np.zeros((n, n))
for k in range(16):
    i, j = k % 4, k // 4            # from the bottom
    yy, xx = np.mgrid[0:128, 0:128]/128.0
    t = 1-yy
    g = [(0.20, 0.235, 0.085), (0.25, 0.235, 0.10), (0.145, 0.20, 0.075), (0.30, 0.25, 0.125),
         (0.085, 0.135, 0.05), (0.10, 0.155, 0.055), (0.13, 0.165, 0.06), (0.075, 0.115, 0.05), (0.15, 0.15, 0.055), (0.20, 0.135, 0.05), (0.09, 0.14, 0.06), (0.11, 0.15, 0.05),
         (0.065, 0.125, 0.05), (0.08, 0.145, 0.055), (0.10, 0.155, 0.06), (0.17, 0.085, 0.04)][k]
    vein = np.exp(-((xx-0.5)/0.03)**2) + 0.5*np.exp(-((((t*6+abs(xx-0.5)*-3) % 1)-0.5)/0.09)**2)*(k > 3)
    a = rgb(g, (0.7+0.5*t)*(0.85+0.3*noise(128, 16, 300+k))) + rgb((0.08, 0.09, 0.04), 0.5*vein)
    r0 = n-128*(j+1)
    img[r0:r0+128, i*128:i*128+128] = a; hl[r0:r0+128, i*128:i*128+128] = 0.03*vein
save('city_leaf', img*1.25, hl, 0.9, 0.55)


def posters(im, d):
    d.rectangle((0, 0, 1024, 1024), fill=(96, 92, 84))
    def sheet(x, y, w, h, bg, lines, tilt):
        p = Image.new('RGB', (w, h), bg); q = ImageDraw.Draw(p)
        q.rectangle((8, 8, w-9, h-9), outline=tuple(int(c*0.6) for c in bg), width=3)
        for s, size, yy, col in lines: text(q, (w//2, yy), s, size, col)
        m = Image.new('L', (w, h), 255)
        t = p.rotate(tilt, expand=True); im.paste(t, (x, y), m.rotate(tilt, expand=True))
    sheet(30, 40, 430, 560, (168, 48, 34), [('AUSGANGS-', 92, 120, (235, 225, 205)), ('SPERRE', 120, 240, (235, 225, 205)), ('20 - 6 UHR', 76, 380, (20, 18, 16)), ('BLEIBEN SIE IM HAUS', 42, 490, (235, 225, 205))], 1.5)
    sheet(500, 30, 470, 400, (196, 186, 160), [('VERMISST', 104, 80, (30, 28, 26)), ('LEFTOVERS', 72, 215, (150, 30, 24)), ('LUCHS, HÖRT AUF FUTTER', 36, 300, (30, 28, 26)), ('BELOHNUNG', 40, 356, (30, 28, 26))], -2)
    sheet(520, 470, 440, 520, (38, 62, 70), [('NEBEL', 130, 110, (222, 214, 190)), ('DAS STADTFEST', 62, 240, (214, 160, 60)), ('ABGESAGT', 84, 390, (190, 44, 34))], 2)
    sheet(40, 640, 420, 340, (206, 176, 62), [('NOTARZT', 92, 90, (26, 24, 20)), ('KEINE ANNAHME', 56, 200, (26, 24, 20)), ('!', 90, 280, (160, 30, 24))], -1.5)


p = np.asarray(picture((1024, 1024), posters), float)/255
n2 = 1024
wear = fbm(n2, 7, 101)
torn = np.clip((wear-0.60)*18, 0, 1)
p = p*(0.55+0.55*fbm(n2, 5, 111))[..., None]
p = p*(1-torn[..., None]) + np.array([0.40, 0.38, 0.34])*torn[..., None]
save('city_posters', p*0.85, 0.02*(1-torn), 1, 0.85)


# The cars, see cars.py for the layout. (x, y) in units: the side of the car, or from above
def car(name, col, burnt=False):
    n = 1024
    v, u = np.mgrid[0:n, 0:n]/n
    v = 1-v
    X = u*10.4-5.2
    Y, Z = (v-0.02)/0.40*2.35+0.35, (v-0.5)/0.48*4.2-2.1
    side, top, mid = v < 0.43, v >= 0.49, (v >= 0.43) & (v < 0.49)
    big, small, grain = fbm(n, 4, 401), fbm(n, 14, 411), fbm(n, 90, 421, 3)
    line = lambda d, w=0.022: np.clip(1.4-abs(d)/w, 0, 1)
    within = lambda a, lo, hi: (a > lo) & (a < hi)
    # Gaps between the panels
    gap = np.zeros((n, n))
    for x in (1.50, -0.72, -2.55): gap = np.maximum(gap, line(X-x-0.10*np.clip(Y-1.5, 0, 1)*(x < -2))*within(Y, 0.66, 2.2)*side)
    gap = np.maximum(gap, line(Y-0.66)*within(X, -2.5, 1.5)*side)
    gap = np.maximum(gap, line(np.maximum(abs(X+4.1)-0.20, abs(Y-1.85)-0.16))*(X < -3)*side)
    for lo, hi, w in ((2.05, 4.90, 1.52), (-5.0, -3.42, 1.50)):
        gap = np.maximum(gap, line(np.maximum(abs(X-(lo+hi)/2)-(hi-lo)/2, abs(Z)-w))*top)
    strip = within(Y, 1.17, 1.29)*side*(abs(abs(X)-3.05) > 0.95) if not burnt else np.zeros((n, n), bool)   # rubber at the doors
    press = np.clip((Y-1.72)/0.05, 0, 1)*side + np.clip((abs(Z)-0.95)/0.08, 0, 1)*top*(X > 2)   # edges in the sheet metal
    # Dirt: from the road, in the gaps, and dust from above
    splash = np.clip((1.35-Y)/0.9 + 0.9*(big-0.5), 0, 1)*side
    arch = np.clip(1.5-np.minimum(np.hypot(X-3.05, Y-0.72), np.hypot(X+3.05, Y-0.72))/0.85+0.8*(small-0.5), 0, 1)*side
    run = np.clip((fbm(n, 3, 431)[0][None, :]*0.5+noise(n, 64, 441)[3][None, :]*0.5-0.45)*3, 0, 1)*side*np.clip((2.3-Y)/1.2, 0, 1)
    dust = np.clip(0.25+0.8*(big-0.35), 0, 1)*top
    dirty = np.clip(0.75*splash + 0.6*arch + 0.22*run + 0.55*dust + 0.5*np.maximum(gap-0.3, 0), 0, 0.92)
    edge = np.maximum(np.clip((0.72-Y)/0.2, 0, 1), np.clip(1-abs(np.minimum(np.hypot(X-3.05, Y-0.72), np.hypot(X+3.05, Y-0.72))-0.96)/0.14, 0, 1))*side
    limit = 0.40 if burnt else 0.70
    rust = np.clip((small + 0.20*edge + 0.07*gap - limit)*(5 if burnt else 14), 0, 1)
    c = rgb(col, 0.9+0.2*big)
    c = c*(1-dirty[..., None]) + rgb((0.17, 0.145, 0.115), 0.7+0.6*grain)*dirty[..., None]
    c = c*(1-rust[..., None]) + rgb((0.23, 0.105, 0.05), 0.45+1.1*grain)*rust[..., None]
    c = np.where(strip[..., None], rgb((0.035, 0.035, 0.037), 0.8+0.6*dirty), c)
    c = c*(1-0.85*gap[..., None])
    rough = np.where(strip, 0.7, 0.24 + 0.5*dirty + 0.45*rust)
    metal = np.where(strip, 0, 0.10*(1-dirty)*(1-rust))
    h = -0.05*gap + 0.02*strip + 0.018*press + 0.006*rust*grain
    # Lamps, number plate and grille
    def draw(im, d):
        y = lambda t: n-1-int((0.43+0.06*t)*n)
        at = lambda a, b, lo=0.0, hi=1.0: (int(a*n), y(hi), int(b*n), y(lo))
        d.rectangle(at(0, 1), fill=(14, 14, 15))
        d.rectangle(at(0.01, 0.19, 0.08, 0.92), fill=(120, 122, 120)); d.rectangle(at(0.018, 0.145, 0.14, 0.86), fill=(168, 172, 172)); d.rectangle(at(0.15, 0.185, 0.14, 0.86), fill=(150, 78, 20))
        for i in range(14): d.line((int((0.02+0.009*i)*n), y(0.86), int((0.02+0.009*i)*n), y(0.14)), fill=(128, 132, 134))
        d.rectangle(at(0.21, 0.39, 0.08, 0.92), fill=(96, 12, 10)); d.rectangle(at(0.33, 0.385, 0.14, 0.5), fill=(150, 78, 20)); d.rectangle(at(0.33, 0.385, 0.54, 0.86), fill=(140, 138, 130))
        for i in range(7): d.line((int(0.61*n), y(0.12+0.125*i), int(0.99*n), y(0.12+0.125*i)), fill=(92, 94, 96), width=3)
    parts = np.asarray(picture((n, n), draw), float)/255
    shade = 0.12 if burnt else 1.0
    c = np.where(mid[..., None], parts*shade*(1-0.35*big[..., None]), c)
    rough = np.where(mid, 0.3+0.3*big, rough); metal = np.where(mid, 0, metal); h = np.where(mid, 0, h)
    save('city_carmetal_'+name, c, h, 1-0.6*gap, rough, metal, 6)


for name, col in (('red', (0.27, 0.030, 0.026)), ('blue', (0.050, 0.095, 0.17)), ('white', (0.48, 0.47, 0.43)), ('green', (0.060, 0.115, 0.080))): car(name, col)
car('burnt', (0.075, 0.068, 0.062), True)
glassdirt = np.clip(0.9-6*edge, 0, 1)*0.45 + 0.30*dirt**1.5
save('city_car_glass', rgb((0.016, 0.020, 0.022)) + rgb((0.085, 0.078, 0.065), glassdirt), 0, 1, 0.07+0.45*glassdirt)
r, turn = np.hypot(x-0.5, y-0.5)/0.4, np.arctan2(y-0.5, x-0.5)
holes = ((abs(r-0.335) < 0.055) & (np.cos(turn*8) > 0.1))*1.0
save('city_hubcap_metal', rgb((0.36, 0.36, 0.35), (1-0.45*dirt)*(1-0.9*holes)), -0.03*holes, 1-0.7*holes, 0.38+0.35*dirt, 0.7*(1-holes), 4)


def plates(im, d):
    for k in range(16):
        a, b = k % 2*512, 1024-128*(k//2+1)
        d.rectangle((a, b, a+511, b+127), fill=(178, 176, 164)); d.rectangle((a+4, b+4, a+507, b+123), outline=(22, 22, 22), width=5)
        d.rectangle((a+9, b+9, a+58, b+118), fill=(24, 44, 110))
        text(d, (a+284, b+62), 'LX %s%s %i' % ('NKBRTAMWSHDPEGUV'[k], 'XAZTEMKLRBCUNDSP'[k], (37*k*k+211*k+42) % 890+10), 92, (20, 20, 22))


p = np.asarray(picture((1024, 1024), plates, 1), float)/255
mud = np.clip(fbm(1024, 7, 501)*2.2-0.9, 0, 1)
save('city_numberplate_metal', p*(1-0.7*mud[..., None]) + rgb((0.16, 0.135, 0.11), 0.7*mud), 0, 1, 0.35+0.5*mud, 0.1)
# Air conditioner: the front with the hole of the fan, next to it a side with slots
n = 1024
y, x = np.mgrid[0:n, 0:n]/n
v = 1-y
fan = np.hypot((x-0.252)*2.2/0.655, (v-0.5)*1.6)/1.6   # in heights of the box
hole = np.clip((0.43-fan)*90, 0, 1)*(x < 0.665)
angle = np.arctan2((v-0.5)*1.6, (x-0.252)*2.2/0.655)
blade = np.clip(np.sin(angle*5+fan*9)*2, 0, 1)*np.clip((0.40-fan)*40, 0, 1)*np.clip((fan-0.09)*40, 0, 1)
slot = ((v*22) % 1 < 0.45)*(v > 0.14)*(v < 0.90)*(((x > 0.70) & (x < 0.965)) | ((x > 0.555) & (x < 0.635)))*1.0
big, grain = fbm(n, 5, 511), fbm(n, 70, 521, 3)
rust = np.clip((fbm(n, 9, 531)+0.25*np.clip(1-v*5, 0, 1)-0.60)*9, 0, 1)
c = rgb((0.47, 0.46, 0.42), 0.72+0.42*big)*(1-rust[..., None]) + rgb((0.25, 0.115, 0.055), 0.5+grain)*rust[..., None]
c = c*(1-0.93*hole[..., None]) + rgb((0.10, 0.10, 0.10), hole*blade*(0.5+0.7*big))
save('city_aircon_metal', c*(1-0.85*slot[..., None]), -0.05*slot-0.02*hole, 1-0.7*np.maximum(slot, hole*(1-blade)), 0.45+0.4*rust, 0.15*(1-rust), 5)
# Embers: the cracks between the coals glow
n = 512
y, x = np.mgrid[0:n, 0:n]/n
points = np.random.default_rng(9).random((210, 2))
x0, y0 = x, y
x, y = x+0.07*(fbm(n, 9, 551)-0.5)+0.03*(fbm(n, 40, 552, 3)-0.5), y+0.07*(fbm(n, 9, 553)-0.5)+0.03*(fbm(n, 40, 554, 3)-0.5)   # no straight cracks
near = np.sort(np.stack([np.hypot(x-a, y-b) for a, b in points]), 0)[:2]
crack = np.clip(1-(near[1]-near[0])*38, 0, 1)**1.5
ash = fbm(n, 30, 555, 3)*np.clip(near[0]*-14+1.1, 0, 1)
mid = np.clip(1.15-2.2*np.hypot(x0-0.5, y0-0.5), 0, 1)
heat = np.clip((0.55*crack + 1.5*fbm(n, 7, 541)-0.72)*1.5*mid, 0, 1)
save('city_lamp_embers', np.clip(np.stack([0.03+0.16*ash+1.15*heat, 0.028+0.15*ash+0.50*heat**1.7, 0.027+0.145*ash+0.14*heat**3], 2), 0, 1), 0.06*(1-crack), 1, 0.9, 0, 4)
print('ok')
