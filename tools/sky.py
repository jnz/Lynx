#!/usr/bin/env python3
"""Makes the night sky of the city levels (game/baselynx/material/city_sky/sky.jpg)
from a free panorama, with a skyline at the horizon.

usage: python3 tools/sky.py panorama.jpg sky.jpg

panorama.jpg: "Kloppenheim 07 (Pure Sky)" by Greg Zaal and Jarod Guest, CC0,
https://polyhaven.com/a/kloppenheim_07_puresky (tonemapped JPG)

The result is a 360 x 180 degree panorama, the horizon is in the middle. From a
roof you can look below the horizon: the buildings go on there and disappear in
the haze. Needs numpy and Pillow.
"""
import sys
import numpy as np
from PIL import Image

W, H = 4096, 1024  # H: rows above the horizon, and the same below
DEEP = 380  # rows below the horizon until there is only haze
rng = np.random.default_rng(3)


def sky(path):
    Image.MAX_IMAGE_PIXELS = None
    img = Image.open(path).convert('RGB').resize((W, 2*H), Image.LANCZOS)
    c = np.asarray(img, float)[:H]/255
    gray = c @ [.3, .6, .1]
    c = .35*c + .65*gray[..., None]                      # less color
    c = np.clip((c - .10)/.90, 0, 1)**2.1                # night, more contrast
    c = c*[.50, .62, .85]                                # blue
    glow = np.exp(-((H - 1 - np.arange(H))/110.0))       # light of the city
    c = c + glow[:, None, None]*np.array([.20, .125, .065])
    return np.concatenate((c, np.zeros((H, W, 3))))


def skyline(c):
    """Three rows of buildings. The rows in the back are brighter (haze)."""
    for depth, (low, high, width, haze) in enumerate(((50, 125, 60, .55), (35, 100, 75, .30), (18, 62, 90, .12))):
        x = 0
        while x < W:
            w = min(int(rng.integers(width//3, width)), W - x)
            h = int(rng.integers(low, high)*(1 if rng.random() < .85 else 1.35))
            top = H - h
            shade = np.array([.070, .058, .055])*haze + np.array([.006, .007, .010])
            c[top:, x:x + w] = shade
            if w > 26 and rng.random() < .3:             # something on the roof
                a = x + int(rng.integers(4, w - 12))
                c[top - int(rng.integers(4, 14)):top, a:a + int(rng.integers(3, 9))] = shade
            if rng.random() < .12:                       # antenna with a red light
                a = x + w//2; n = int(rng.integers(12, 30))
                c[top - n:top, a:a + 1] = shade
                c[top - n - 1:top - n + 1, a:a + 2] = [.9, .08, .05]
            # windows
            lit = rng.uniform(.04, .28)
            for wy in range(top + 4, H + DEEP, 6):
                floor = rng.random() < .04
                for wx in range(x + 3, x + w - 4, 5):
                    if floor or rng.random() < lit:
                        color = np.array([1, .72, .38] if rng.random() < .8 else [.65, .8, 1])
                        c[wy:wy + 3, wx:wx + 2] = color*rng.uniform(.15, .65)*(1 - .35*haze)
            x += w
    # haze between the buildings, with the light of the streets
    t = np.clip((np.arange(2*H) - H + 40)/(DEEP + 40.0), 0, 1)
    t = (t*t*(3 - 2*t))[:, None, None]
    return c*(1 - t) + np.array([.052, .043, .040])*t


def main():
    c = np.clip(skyline(sky(sys.argv[1])), 0, 1)
    Image.fromarray((c*255 + .5).astype(np.uint8)).save(sys.argv[2], quality=93, subsampling=0)


main()
