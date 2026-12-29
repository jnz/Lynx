#!/usr/bin/env python3
"""Writes the font of the game: texture/font.png and font.txt (width of the characters).

usage (in the main folder): python3 tools/font.py font.ttf
The current one is Oswald (SIL Open Font License, see font_license.txt):
https://github.com/google/fonts/tree/main/ofl/oswald
Needs Pillow (python-pillow).
"""
import sys
from PIL import Image, ImageDraw, ImageFont

OUT = 'game/baselynx/texture/'
CELL, COLUMNS, FIRST, LAST = 64, 16, 32, 255 # has to match Font.cpp
LEFT = 6 # px of space next to every character

font = ImageFont.truetype(sys.argv[1], 42)
try:
    font.set_variation_by_axes([500]) # weight
except OSError:
    pass
ascent, descent = font.getmetrics()
top = (CELL - ascent - descent)//2
mask = Image.new('L', (COLUMNS*CELL, (LAST - FIRST + 1)//COLUMNS*CELL))
widths = []
for i, code in enumerate(range(FIRST, LAST + 1)):
    c = chr(code) if code < 127 or code > 160 else ' '
    cell = Image.new('L', (CELL, CELL))
    ImageDraw.Draw(cell).text((LEFT, top), c, font=font, fill=255)
    mask.paste(cell, (i % COLUMNS*CELL, i//COLUMNS*CELL))
    widths.append(font.getlength(c)/CELL)
image = Image.new('RGBA', mask.size, (255, 255, 255, 0))
image.putalpha(mask)
image.save(OUT + 'font.png', optimize=True)
with open(OUT + 'font.txt', 'w') as f:
    f.write('\n'.join('%.4f' % w for w in widths) + '\n')
