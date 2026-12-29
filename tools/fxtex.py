#!/usr/bin/env python3
"""Makes some small pictures of the game: python3 tools/fxtex.py (needs numpy, Pillow)

fx/blood.tga is calculated. The others are made of our CC0 materials
(game/baselynx/material/README.txt): the structure for surfaces without a normal
map, the cube behind the menu and the textures of the level testlvl.
"""
import os
import numpy as np
from PIL import Image, ImageFilter, ImageOps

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


if __name__ == '__main__':
    blood()
    save(material('dirty_concrete', 'normal', 512), 'texture', 'normal.jpg')
    save(ImageOps.autocontrast(material('city_crate', 'color', 512).convert('L'), 1).convert('RGB'), 'menu', 'cube.jpg')
    save(material('damaged_plaster', 'color', 512), 'level', 'testlvl', 'paint.jpg')
    save(material('red_brick_03', 'color', 512), 'level', 'testlvl', 'wall.jpg')
    save(material('red_brick_03', 'normal', 512), 'level', 'testlvl', 'wall_bump.jpg')
