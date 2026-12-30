#!/usr/bin/env python3
"""Makes the tiled close-up materials of the zombies: the color and a normal
map from the brightness.

usage (in the main folder): python3 tools/zombie/materials.py <folder>
The folder has skin.png, flesh.png, cloth.png and burnt.png, square and
without a visible border if they are repeated.
Needs numpy and Pillow.
"""
import sys
import numpy as np
from PIL import Image

OUT = 'game/baselynx/model/zombie/'
SIZE = 1024
# How deep the relief is
MATERIALS = {'skin': 2.6, 'flesh': 3.0, 'cloth': 2.6, 'burnt': 3.4}


def blur(image, sigma):
    """Gaussian blur of a tiled image"""
    f = np.fft.fftfreq(SIZE)
    gauss = np.exp(-2*(np.pi*sigma)**2*(f[:, None]**2 + f[None, :]**2))
    return np.fft.ifft2(np.fft.fft2(image)*gauss).real


for name, depth in MATERIALS.items():
    # Enlarge a tiled copy, or the filter would leave a border
    source = Image.open('%s/%s.png' % (sys.argv[1], name)).convert('RGB')
    w, h = source.size
    tiled = Image.new('RGB', (2*w, 2*h))
    for i in range(4):
        tiled.paste(source, (i % 2*w, i//2*h))
    big = tiled.resize((2*SIZE, 2*SIZE), Image.LANCZOS)
    half = SIZE//2
    color = np.asarray(big.crop((half, half, half + SIZE, half + SIZE))).astype(float)

    # Large bright and dark areas would be visible as a pattern
    bright = color @ [0.30, 0.59, 0.11]
    large = blur(bright, 90.0)
    color *= (1 + 0.7*(large.mean()/large - 1))[:, :, None]
    Image.fromarray(np.clip(color, 0, 255).astype(np.uint8)).save(OUT + 'material_%s.jpg' % name, quality=90)

    # The slope is the sum of small details and of larger shapes. The contrast
    # does not depend on the brightness of the material
    height = bright/large
    dx, dy = np.zeros_like(height), np.zeros_like(height)
    for sigma, weight in ((0.7, 1.0), (2.0, 2.0), (6.0, 4.0)):
        smooth = blur(height, sigma)
        dx += weight*(np.roll(smooth, -1, 1) - np.roll(smooth, 1, 1))/2
        dy += weight*(np.roll(smooth, 1, 0) - np.roll(smooth, -1, 0))/2  # up is positive
    n = np.dstack((-depth*dx, -depth*dy, np.ones_like(dx)))
    n /= np.linalg.norm(n, axis=2)[:, :, None]
    Image.fromarray(np.round(n*127 + 128).astype(np.uint8)).save(OUT + 'material_%s_bump.jpg' % name, quality=90, subsampling=0)
