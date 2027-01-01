#!/usr/bin/env python3
"""Makes some small pictures of the game: python3 tools/fxtex.py (needs numpy, Pillow)

fx/blood.tga, fx/grime.png and fx/coals.png are calculated, and the
relief of the box behind the menu (from menu/cube.jpg). The others are made of our CC0 materials
(game/baselynx/material/README.txt): the structure for surfaces without a normal
map and the textures of the level testlvl.
"""
import os
import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageOps

GAME = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'game', 'baselynx'))


def material(name, picture, size):
    image = Image.open(os.path.join(GAME, 'material', name, picture + '.jpg')).convert('RGB')
    return image.resize((size, size), Image.LANCZOS)


def save(image, *path):
    image.save(os.path.join(GAME, *path), **({'quality': 90} if path[-1].endswith('.jpg') else {}))


def noise(rng, size, blur):
    picture = Image.fromarray((rng.random((size*2, size*2))*255).astype('uint8'))
    a = np.asarray(picture.filter(ImageFilter.GaussianBlur(blur)), float)[size//2:size//2 + size, size//2:size//2 + size]
    return (a - a.mean())/a.std()


def blood(size=256):
    """A cloud of drops with an uneven border"""
    rng = np.random.default_rng(7)
    y, x = np.mgrid[-1:1:size*1j, -1:1:size*1j]
    border = 0.84 + 0.05*noise(rng, size, 22) + 0.025*noise(rng, size, 7)
    alpha = np.clip((border - np.hypot(x, y))*9 + 0.5, 0, 1)
    alpha *= np.clip((0.97 - np.maximum(abs(x), abs(y)))*20, 0, 1) # nothing at the edge of the picture
    light = 1 + 0.10*noise(rng, size, 5) + 0.06*noise(rng, size, 1.5)
    rgb = np.array([126, 32, 38])*light[..., None]
    save(Image.fromarray(np.dstack([np.clip(rgb, 0, 255), alpha*255]).astype('uint8'), 'RGBA'), 'fx', 'blood.tga')


# fx/grime.png: 4x4 pictures, see src/Grime.cpp. The game multiplies the wall by
# 2*color, so 128 is no change
CELL = 256


def clouds(rng, size):
    """Smooth noise, size: of a spot in pixels"""
    n = int(CELL/size) + 4
    a = np.asarray(Image.fromarray(rng.normal(0, 1, (n, n)).astype('float32')).resize((int(n*size), int(n*size)), Image.BICUBIC))
    a = a[int(size):int(size) + CELL, int(size):int(size) + CELL]
    return (a - a.mean())/a.std()


def cell(color, alpha):
    """Nothing at the border, or the neighbours would be visible"""
    y, x = np.mgrid[0:CELL, 0:CELL]
    border = np.clip((np.minimum(np.minimum(x, y), np.minimum(CELL - 1 - x, CELL - 1 - y)) - 3)/6, 0, 1)
    rgb = np.broadcast_to(np.asarray(color, float), (CELL, CELL, 3))
    return np.dstack([np.clip(rgb, 0, 255), np.clip(alpha, 0, 1)*border*255]).astype('uint8')


def crack(rng):
    """Some branches that start in the middle and get thinner"""
    scale = 3
    image = Image.new('L', (CELL*scale, CELL*scale))
    draw = ImageDraw.Draw(image)
    todo = [(CELL*.5, CELL*.5, a + rng.normal(0, .3), 3.6, 105) for a in rng.uniform(0, 6.28) + np.array([0, 2.4, 3.9])]
    while todo:
        x, y, angle, width, length = todo.pop()
        main = angle
        while length > 0 and width > .5:
            angle = main + rng.normal(0, .55)
            step = rng.uniform(3, 9)
            nx, ny = x + np.cos(angle)*step, y + np.sin(angle)*step
            draw.line([x*scale, y*scale, nx*scale, ny*scale], fill=255, width=max(1, round(width*scale*rng.uniform(.6, 1.1))))
            x, y = nx, ny
            length -= step
            width *= .965
            if rng.random() < .13 and width > 1:
                todo.append((x, y, main + rng.choice([-1, 1])*rng.uniform(.5, 1.2), width*.65, length*.6))
    line = np.asarray(image.resize((CELL, CELL), Image.LANCZOS), float)/255
    dirt = np.asarray(image.resize((CELL, CELL), Image.LANCZOS).filter(ImageFilter.GaussianBlur(5)), float)/255
    return cell((26, 23, 20), np.maximum(line*.95, dirt*.9))


def streaks(rng):
    """Water that ran down the wall and left its dirt"""
    y, x = np.mgrid[0:1:CELL*1j, 0:1:CELL*1j]
    alpha = np.zeros((CELL, CELL))
    for _ in range(26):
        center, width, length = rng.normal(.5, .16), rng.uniform(.008, .05), rng.uniform(.3, .95)
        way = center + .012*np.sin(y*rng.uniform(4, 14) + rng.uniform(0, 6))
        profile = np.exp(-((x - way)/width)**2)*np.clip((length - y)/length, 0, 1)**.8
        alpha = np.maximum(alpha, profile*rng.uniform(.35, .85))
    alpha *= np.clip(y/.06, 0, 1)*np.clip(1 + .22*clouds(rng, 9), .3, 1.4)*np.clip((.5 - abs(x - .5))*8, 0, 1)
    return cell((46, 40, 30), alpha)


def stain(rng, color, strength):
    """A dried puddle with a dark border"""
    y, x = np.mgrid[-1:1:CELL*1j, -1:1:CELL*1j]
    d = np.hypot(x, y) + .13*clouds(rng, 72) + .045*clouds(rng, 21)
    inside = np.clip((.68 - d)*9, 0, 1)
    ring = np.exp(-((d - .60)/.055)**2)
    alpha = (inside*.55 + ring*.35)*np.clip(1 + .25*clouds(rng, 12), .4, 1.5)*strength
    return cell(color, alpha*np.clip((.97 - np.maximum(abs(x), abs(y)))*8, 0, 1))


def poster(rng, paper, draw):
    """Old paper on the wall: torn border, folds and dirt"""
    size = 1024
    image = Image.new('RGB', (size, size), paper)
    draw(ImageDraw.Draw(image), size)
    rgb = np.asarray(image.resize((CELL, CELL), Image.LANCZOS), float)
    light = 1 + .05*clouds(rng, 6) - .13*np.clip(clouds(rng, 54), 0, 2)
    y, x = np.mgrid[0:CELL, 0:CELL]
    for fold in (x - CELL*.5, y - CELL*.34, y - CELL*.67):
        light = light - .16*np.exp(-(fold/1.6)**2)
    border = np.minimum(np.minimum(x, y), np.minimum(CELL - 1 - x, CELL - 1 - y)) + 2.5*clouds(rng, 12)
    corner = rng.choice([0, CELL], 2) # torn off
    border = np.minimum(border, np.hypot(x - corner[0], y - corner[1]) - rng.uniform(25, 60) + 5*clouds(rng, 15))
    result = cell(rgb*light[..., None], np.clip((border - 9)/2.5, 0, 1)*.97)
    return result


def write(draw, y, text, size, color):
    """Centered, with the font of the game (texture/font.png, see tools/font.py)"""
    font = Image.open(os.path.join(GAME, 'texture', 'font.png')).getchannel('A')
    widths = [float(w) for w in open(os.path.join(GAME, 'texture', 'font.txt'))]
    x = 512 - sum(widths[ord(c) - 32] for c in text)*size/2
    for c in text:
        i = ord(c) - 32
        glyph = font.crop((i % 16*64, i//16*64, i % 16*64 + 64, i//16*64 + 64)).resize((round(size), round(size)), Image.LANCZOS)
        draw.bitmap((round(x - size*6/64), round(y - size/2)), glyph, fill=color)
        x += widths[i]*size


def curfew(draw, size):
    draw.rectangle([90, 90, 934, 330], fill=(150, 30, 25))
    write(draw, 210, 'CURFEW', 330, (235, 225, 200))
    write(draw, 460, '8 PM - 6 AM', 250, (30, 28, 26))
    write(draw, 660, 'STAY INSIDE', 230, (30, 28, 26))
    write(draw, 840, 'LOCK YOUR DOORS', 160, (30, 28, 26))


def photo(draw, box, aspect, paper, ink):
    """tools/missing.jpg, printed with ink. aspect: of the whole paper in the game, the picture is wider here"""
    image = ImageOps.autocontrast(Image.open(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'missing.jpg')), 1)
    width, height = box[2] - box[0], box[3] - box[1]
    image = ImageOps.fit(image, (round(width*aspect), height), Image.LANCZOS, centering=(.5, 0)) # not without the hair
    draw.rectangle([box[0], box[1], box[2] - 1, box[3] - 1], fill=paper)
    draw.bitmap(box[:2], ImageOps.invert(image.resize((width, height), Image.LANCZOS)), fill=ink)


def missing(draw, size):
    write(draw, 170, 'MISSING', 330, (30, 28, 26))
    photo(draw, (202, 285, 822, 765), 1.7/2.3, (214, 206, 184), (24, 22, 20))
    write(draw, 850, 'HAVE YOU SEEN HIM?', 170, (30, 28, 26))


def evacuation(draw, size):
    write(draw, 190, 'EVACUATION', 260, (235, 225, 200))
    draw.polygon([(180, 440), (590, 440), (590, 330), (850, 530), (590, 730), (590, 620), (180, 620)], fill=(235, 225, 200))
    write(draw, 850, 'SECTOR 7', 280, (235, 225, 200))


def cinema(draw, size):
    draw.ellipse([300, 120, 724, 544], fill=(190, 160, 90))
    draw.polygon([(330, 620), (380, 330), (460, 440), (564, 440), (644, 330), (694, 620), (512, 760)], fill=(22, 18, 20))
    for x in (445, 579):
        draw.ellipse([x - 32, 520, x + 32, 556], fill=(230, 170, 40))
    write(draw, 850, 'NIGHT OF THE LYNX', 170, (215, 190, 130))
    write(draw, 940, 'NOW SHOWING', 90, (190, 160, 110))


def grime():
    rng = np.random.default_rng(11)
    cells = [crack(rng) for _ in range(4)] + [streaks(rng) for _ in range(4)]
    cells += [stain(rng, (38, 34, 28), .9), stain(rng, (30, 29, 30), 1.1), stain(rng, (48, 13, 9), 1.35), stain(rng, (50, 15, 10), 1.35)]
    cells += [poster(rng, (205, 196, 170), curfew), poster(rng, (205, 196, 170), missing),
              poster(rng, (52, 78, 92), evacuation), poster(rng, (70, 28, 26), cinema)]
    picture = np.concatenate([np.concatenate(cells[i:i + 4], 1) for i in range(0, 16, 4)], 0)
    save(Image.fromarray(picture, 'RGBA'), 'fx', 'grime.png')


def coals():
    """Glowing spots on the floor, 2x2 pictures, see src/Coals.cpp"""
    rng = np.random.default_rng(23)
    y, x = np.mgrid[-1:1:CELL*1j, -1:1:CELL*1j]
    cells = []
    for _ in range(4):
        middle = np.clip(1.15 - 1.25*np.hypot(x, y) + 0.22*clouds(rng, 40), 0, 1)
        lumps = np.clip(0.9 - 3.2*abs(clouds(rng, 11) + 0.35*clouds(rng, 5)), 0, 1) # bright cracks between dark coal
        groups = np.clip(0.35 + 0.75*clouds(rng, 26), 0, 1)
        light = middle*groups*(lumps + 0.10)
        cells.append(cell(np.dstack([np.full_like(light, 255), 150 + 105*light, 110 + 145*light]), light))
    picture = np.concatenate([np.concatenate(cells[i:i + 2], 1) for i in (0, 2)], 0)
    save(Image.fromarray(picture, 'RGBA'), 'fx', 'coals.png')


def newspaper(draw, size):
    ink = (52, 50, 48)
    write(draw, 90, 'THE DAILY LYNX', 190, ink)
    draw.rectangle([50, 165, 974, 171], fill=ink)
    write(draw, 270, 'DEAD RISE', 300, ink)
    photo(draw, (370, 390, 974, 730), .42/.60, (172, 167, 152), (44, 42, 40))
    for x in (50, 370, 690):
        for y in range(410 if x == 50 else 750, 980, 24): # too small to read
            draw.rectangle([x, y, x + 284 - 97*(y*x % 3 == 1), y + 9], fill=(120, 117, 110))


def note(draw, size):
    for y in range(120, 1000, 62):
        draw.rectangle([0, y, 1024, y + 4], fill=(150, 165, 185))
    draw.rectangle([130, 0, 135, 1024], fill=(190, 120, 110))
    for y in range(160, 720, 62):
        draw.line([(170 + 26*i, y + (17*i*i + y) % 23) for i in range(18 + y % 11)], fill=(50, 55, 90), width=7)


def leaf(rng, color, second):
    y, x = np.mgrid[-1:1:CELL*1j, -1:1:CELL*1j]
    spots = np.clip(.5 + .45*clouds(rng, 34), 0, 1)[..., None]
    rgb = np.array(color)*(1 - spots) + np.array(second)*spots
    veins = np.exp(-(x/.022)**2) + .6*np.exp(-(np.mod(y + .9*abs(x), .26) - .13)**2/.00022)*(abs(x) < .8)
    light = 1 + .10*clouds(rng, 7) + .28*np.clip(veins, 0, 1)
    dry = np.clip(1.25*clouds(rng, 14) - 1.6, 0, .7) # dark holes
    return np.clip(1.35*rgb*(light*(1 - dry))[..., None], 0, 255).astype('uint8')


def litter():
    """Paper and leaves in the wind, 4x2 pictures without a border, see src/Litter.cpp"""
    rng = np.random.default_rng(31)
    cells = []
    for paper, draw in ((( 176, 170, 152), newspaper), ((205, 196, 170), curfew), ((200, 194, 176), missing), ((196, 194, 184), note)):
        image = Image.new('RGB', (1024, 1024), paper)
        draw(ImageDraw.Draw(image), 1024)
        rgb = np.asarray(image.resize((CELL, CELL), Image.LANCZOS), float)
        light = 1 + .05*clouds(rng, 6) - .14*np.clip(clouds(rng, 50), 0, 2) - .10*np.clip(1 - abs(clouds(rng, 60))*9, 0, 1)
        cells.append(np.clip(rgb*light[..., None], 0, 255).astype('uint8'))
    cells += [leaf(rng, (128, 74, 30), (92, 54, 28)), leaf(rng, (160, 104, 34), (122, 62, 26)),
              leaf(rng, (112, 90, 44), (84, 60, 34)), leaf(rng, (134, 50, 26), (90, 44, 26))]
    picture = np.concatenate([np.concatenate(cells[i:i + 4], 1) for i in (0, 4)], 0)
    save(Image.fromarray(picture, 'RGB'), 'fx', 'litter.png')


def crate():
    """Relief, roughness and shadows in the gaps for the picture of the box"""
    image = Image.open(os.path.join(GAME, 'menu', 'cube.jpg')).convert('L')

    def blur(radius):
        return np.asarray(image.filter(ImageFilter.GaussianBlur(radius)), float)/255
    gray, wide = blur(0.7), blur(12)
    paint = np.clip((0.33 - blur(5))*8, 0, 1)
    gap = np.clip((0.16 - blur(1.2))*12, 0, 1)*np.clip((wide - 0.2)*6, 0, 1)
    height = np.maximum(gray - wide, -0.35)*(1 - 0.5*paint) - 0.5*gap # the grain and the gaps, not the big paint
    dy, dx = np.gradient(height)
    normal = np.dstack([-dx*3.5, dy*3.5, np.ones_like(dx)])
    normal /= np.linalg.norm(normal, axis=2, keepdims=True)
    save(Image.fromarray(((normal*0.5 + 0.5)*255).astype('uint8')), 'menu', 'cube_normal.jpg')
    occlusion = np.clip(1 + 1.6*np.minimum(blur(3) - wide, 0), 0.25, 1)
    roughness = np.clip(0.72 - 0.35*(gray - wide) - 0.22*paint, 0.3, 1)
    save(Image.fromarray((np.dstack([occlusion, roughness, 0*gray])*255).astype('uint8')), 'menu', 'cube_orm.jpg')


if __name__ == '__main__':
    blood()
    grime()
    coals()
    # litter() is only the first version: fx/litter.png was replaced by a better picture, don't overwrite it
    save(material('dirty_concrete', 'normal', 512), 'texture', 'normal.jpg')
    crate()
    save(material('damaged_plaster', 'color', 512), 'level', 'testlvl', 'paint.jpg')
    save(material('red_brick_03', 'color', 512), 'level', 'testlvl', 'wall.jpg')
    save(material('red_brick_03', 'normal', 512), 'level', 'testlvl', 'wall_bump.jpg')
