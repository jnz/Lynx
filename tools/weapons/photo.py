#!/usr/bin/env python3
"""Makes a seamless PBR material from a clean spot in a photo, for pbrbake.py

    photo.py photo.jpeg left,top,right,bottom pixels_per_mm output_folder [pixels]

The corners are in the upright photo. The light is removed: only details smaller than about
2 mm stay, so the average color comes from SURFACES in models.py. Small pieces of the spot are put
together at random until the picture is full. Prints the size of the tile in meters.
No lettering, edges or grooves should be in the spot. Needs Pillow and numpy.
"""
import os, sys
import numpy as np
from PIL import Image, ImageOps


def blur(a, r):
    x = np.arange(-int(3*r), int(3*r) + 1); k = np.exp(-x*x/(2*r*r)); k /= k.sum()
    for axis in (0, 1): a = np.apply_along_axis(np.convolve, axis, a, k, mode='same')
    return a


def main(photo, box, scale, out, size=1024):
    scale, size = float(scale), int(size)
    a = ImageOps.exif_transpose(Image.open(photo)).crop([int(v) for v in box.split(',')])
    a = (np.asarray(a.convert('L'), np.float32)/255)**2.2
    pad = int(6*scale) # the filter needs something behind the border
    b = np.pad(a, pad, mode='reflect')
    a = (b/np.maximum(blur(b, 2*scale), 1e-4))[pad:-pad, pad:-pad] - 1 # without the light
    a = np.clip(a, -4*a.std(), 6*a.std())
    n = min(int(min(a.shape)*.8), size//3) # size of a piece
    step = size/round(size/(n*.6))
    w = np.hanning(n + 2)[1:-1]; w = np.outer(w, w)
    total, weight, rng = np.zeros((size, size)), np.zeros((size, size)), np.random.default_rng(1)
    for i in range(round(size/step)):
        for j in range(round(size/step)):
            y, x = rng.integers(0, a.shape[0] - n + 1), rng.integers(0, a.shape[1] - n + 1)
            p = a[y:y + n, x:x + n]
            if rng.random() < .5: p = p[:, ::-1]
            rows, cols = (int(i*step) + np.arange(n)) % size, (int(j*step) + np.arange(n)) % size
            total[np.ix_(rows, cols)] += p*w; weight[np.ix_(rows, cols)] += w*w
    a = total/np.sqrt(np.maximum(weight, 1e-6)) # keeps the contrast where two pieces overlap
    a -= a.mean()
    os.makedirs(out, exist_ok=True)
    def save(name, x): Image.fromarray(np.uint8(np.clip(x, 0, 1)*255 + .5)).save(os.path.join(out, name + '.png'))
    save('Color', (.4*(1 + a)).clip(0)**(1/2.2))
    fine = a/max(a.std(), 1e-6)
    save('Roughness', .5 - .035*fine)
    save('Displacement', .5 + .11*fine)
    print('%s: spot %s, contrast %.3f, tile %.4f m' % (out, box, a.std(), size/scale/1000))


if __name__ == '__main__':
    if len(sys.argv) < 5: sys.exit(__doc__)
    main(*sys.argv[1:6])
