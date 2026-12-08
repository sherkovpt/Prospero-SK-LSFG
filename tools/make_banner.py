#!/usr/bin/env python3
"""Draw assets/banner.png for the README: the sunset-neon theme of the in-game menu, the title in the menu's own font,
and the status bar as gk/overlay_gk.comp draws it. Needs numpy and Pillow. Run from the repository root."""
import re
import numpy as np
from PIL import Image, ImageFilter

W, H, HOR = 1280, 520, 360          # size, horizon line
font = np.array([int(x) for x in re.search(r'\{([^}]*)\}', open('source/mihawk/font_bin.h').read()).group(1).split(',')],
                np.float32).reshape(-1, 32, 16) / 255.0
PINK, VIOLET, CYAN = np.array([1, .24, .60]), np.array([.70, .45, 1]), np.array([.18, .85, 1])


def glyph(ch):
    c = ord(ch)
    return font[c - 32 if c < 128 else c - 160 + 96]


def text_mask(s, scale, cw=14, P=6):
    """alpha mask of a line in the menu font, cw px per character before scaling (as the menu), with a margin of P px
    so the title's glow is not cut at the mask's edge"""
    m = np.zeros((32 + 2 * P, cw * len(s) + 4 + 2 * P), np.float32)
    for i, ch in enumerate(s):
        m[P:P + 32, P + i * cw:P + i * cw + 16] = np.maximum(m[P:P + 32, P + i * cw:P + i * cw + 16], glyph(ch))
    im = Image.fromarray((m * 255).astype(np.uint8)).resize((int(m.shape[1] * scale), int(m.shape[0] * scale)), Image.BICUBIC)
    return np.asarray(im, np.float32) / 255.0


def put(img, mask, x, y, col, glow=None):
    h, w = mask.shape
    if glow is not None:
        g = np.asarray(Image.fromarray((mask * 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(10)), np.float32) / 255.0
        a = np.clip(g * 1.6, 0, 1)[..., None]
        img[y:y + h, x:x + w] = img[y:y + h, x:x + w] * (1 - a) + glow * a
    sh = mask[..., None] * .6
    img[y + 3:y + h + 3, x + 3:x + w + 3] *= 1 - sh
    a = mask[..., None]
    img[y:y + h, x:x + w] = img[y:y + h, x:x + w] * (1 - a) + np.array(col) * a


yy, xx = np.mgrid[0:H, 0:W].astype(np.float32)
img = np.zeros((H, W, 3), np.float32)
# sky: night violet -> magenta -> orange at the horizon
t = np.clip(yy / HOR, 0, 1)[..., None]
sky = np.where(t < .55, np.array([.06, .03, .14]) + (np.array([.55, .08, .38]) - np.array([.06, .03, .14])) * (t / .55),
               np.array([.55, .08, .38]) + (np.array([1, .52, .24]) - np.array([.55, .08, .38])) * ((t - .55) / .45))
img[:] = sky
# stars
rng = np.random.default_rng(7)
for _ in range(140):
    sx, sy = rng.integers(0, W), rng.integers(70, int(HOR * .5))
    img[sy, sx] = np.maximum(img[sy, sx], rng.uniform(.4, .9))
# sun with stripes cut into its lower half
cx, cy, r = W / 2, HOR - 6, 150
d = np.hypot(xx - cx, yy - cy)
sun = (d < r) & (yy < HOR)
top = cy - r * .72
st = np.clip((yy - top) / (cy - top), 0, 1)
cut = (yy > top) & (((yy - top) % 20) < 2 + st * 9)
sun &= ~cut
sc = np.array([1, .86, .35]) + (np.array([1, .25, .55]) - np.array([1, .86, .35])) * np.clip((yy - (cy - r)) / (r * 1.1), 0, 1)[..., None]
img = np.where(sun[..., None], sc, img)
halo = np.clip(1 - (d - r) / 120, 0, 1) * (d >= r) * (yy < HOR)
img += (np.array([1, .35, .5]) * .35 * halo[..., None] ** 2)
# ground: dark with a neon perspective grid
g = yy >= HOR
img[g] = np.array([.05, .02, .10])
depth = (yy - HOR + 1) / (H - HOR)
SS = 3                                         # grid drawn at 3x and averaged: smooth lines
sy, sx = np.mgrid[0:H * SS, 0:W * SS].astype(np.float32) / SS
sd = np.maximum((sy - HOR + 1) / (H - HOR), 1e-3)
z = 1 / sd                                     # distance: lines every half unit, about 1.2 px thick on screen
hl = np.abs(((z * 2) % 1) - .5) > .5 - 1.2 * 2 * z * z / (H - HOR)
wx = (sx - cx) / sd                            # world x: straight lines that meet at the sun
vl = np.abs((wx / 110) % 1 - .5) > .5 - 1.0 / (sd * 110)
cov = ((hl | vl) & (sy >= HOR)).astype(np.float32).reshape(H, SS, W, SS).mean(axis=(1, 3))
grid = cov * g
gc = np.where((xx / W < .5)[..., None], PINK + (VIOLET - PINK) * (xx / W * 2)[..., None],
              VIOLET + (CYAN - VIOLET) * (xx / W * 2 - 1)[..., None])
fade = np.clip(depth * 1.6, 0, 1)[..., None]
cg = (grid[..., None] * .85 * fade)
img = img * (1 - cg) + gc * cg
img[HOR - 1:HOR + 1] = img[HOR - 1:HOR + 1] * .3 + np.array([1, .45, .7]) * .7

# title and subtitle in the menu font
title = text_mask('PROSPERO-SK-LSFG', 4.2)
put(img, title, (W - title.shape[1]) // 2, 83, (1, .97, .99), glow=PINK)
sub = text_mask('2x LSFG FRAME GENERATION  \xb7  GTA VI  \xb7  PS5', 1.05)
put(img, sub, (W - sub.shape[1]) // 2, 256, (.75, .95, 1))

# the status bar across the top, drawn at 4K as the shader does and scaled down
BW, BH, CW, S = 3840, 80, 28, 2.0
segs = [('GAME ', PINK), ('40.1', (.30, .95, .70)), (' FPS', (.72, .70, .80)), ('  |  ', (.72, .70, .80)),
        ('LSFG ', CYAN), ('80.2', (.96, .95, .98)), (' FPS', (.72, .70, .80)), ('  |  ', (.72, .70, .80)),
        ('TARGET ', (1, .78, .36)), ('40', (.96, .95, .98)), (' +', (.72, .70, .80)), ('  |  ', (.72, .70, .80)),
        ('RES ', VIOLET), ('50%', (.96, .95, .98)), ('  |  ', (.72, .70, .80)),
        ('CPU ', PINK), ('62', (.96, .95, .98)), ('\xb0C', (.72, .70, .80)), ('  |  ', (.72, .70, .80)),
        ('GPU ', CYAN), ('58', (.96, .95, .98)), ('\xb0C', (.72, .70, .80))]
bar = np.tile(np.array([.03, .02, .05]), (BH, BW, 1))
x = np.arange(BW) / BW
line = np.where((x < .5)[:, None], PINK + (VIOLET - PINK) * (x * 2)[:, None], VIOLET + (CYAN - VIOLET) * (x * 2 - 1)[:, None])
a = (.45 * np.sin(np.pi * x))[:, None]
bar[BH - 1] = bar[BH - 1] * (1 - a) + line * a
txt = ''.join(s for s, _ in segs)
cols = [c for s, c in segs for _ in s]
big = np.asarray(Image.fromarray((text_mask(txt, S, CW // 2, P=0) * 255).astype(np.uint8)), np.float32) / 255.0
x0, y0 = (BW - big.shape[1]) // 2, (BH - big.shape[0]) // 2
colmap = np.zeros((big.shape[1], 3), np.float32)
for i, c in enumerate(cols):
    colmap[i * CW:(i + 1) * CW] = c
colmap[len(cols) * CW:] = cols[-1]
al = np.clip(big * 1.15, 0, 1)[..., None]
reg = bar[y0:y0 + big.shape[0], x0:x0 + big.shape[1]]
bar[y0:y0 + big.shape[0], x0:x0 + big.shape[1]] = reg * (1 - al) + colmap[None] * al
small = np.asarray(Image.fromarray((np.clip(bar, 0, 1) * 255).astype(np.uint8)).resize((W, BH * W // BW), Image.LANCZOS),
                   np.float32) / 255.0
img[:small.shape[0]] = small

Image.fromarray((np.clip(img, 0, 1) * 255).astype(np.uint8)).save('assets/banner.png', optimize=True)
print('assets/banner.png', W, H)
