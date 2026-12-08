#!/usr/bin/env python3
"""Draw assets/banner.png for the README at UHD width (3840 px): the sunset-neon theme of the in-game menu, the title in
the menu's typeface (Consolas Bold, as source/menu/mkfont.ps1; DejaVu Sans Mono Bold where Consolas is missing) drawn as
vector text, and the status bar as gk/overlay_gk.comp draws it on a 4K frame. Needs numpy and Pillow.
Run from the repository root: python tools/make_banner.py"""
import os
import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

W, H = 3840, 1560                     # UHD width; the layout below is in units of K (1 at 1280 px)
K = W / 1280
HOR = int(360 * K)                    # horizon line
PINK, VIOLET, CYAN = np.array([1, .24, .60]), np.array([.70, .45, 1]), np.array([.18, .85, 1])
DIM, WHITE, MINT, AMBER = (.72, .70, .80), (.96, .95, .98), (.30, .95, .70), (1, .78, .36)

FONTS = [os.path.join(os.environ.get('WINDIR', 'C:/Windows'), 'Fonts', 'consolab.ttf'),
         '/usr/share/fonts/truetype/dejavu/DejaVuSansMono-Bold.ttf',
         '/mnt/c/Windows/Fonts/consolab.ttf']
FONT = next((f for f in FONTS if os.path.exists(f)), None)
if not FONT:
    raise SystemExit('needs Consolas Bold or DejaVu Sans Mono Bold')


def text_mask(s, size, advance, pad=0):
    """alpha mask of a line: size px font, each character centred in a cell of `advance` px (the menu's spacing)"""
    f = ImageFont.truetype(FONT, size)
    asc, desc = f.getmetrics()
    im = Image.new('L', (int(advance * len(s)) + 2 * pad, asc + desc + 2 * pad))
    d = ImageDraw.Draw(im)
    for i, ch in enumerate(s):
        d.text((pad + i * advance + (advance - f.getlength(ch)) / 2, pad), ch, fill=255, font=f)
    a = np.asarray(im, np.float32) / 255.0
    rows = np.where(a.max(axis=1) > 0)[0]                  # trim to the ink, keeping the padding
    return a[max(rows[0] - pad, 0):rows[-1] + pad + 1]


def put(img, mask, x, y, col, glow=None, shadow=3):
    h, w = mask.shape
    if glow is not None:
        g = np.asarray(Image.fromarray((mask * 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(10 * K)),
                       np.float32) / 255.0
        a = np.clip(g * 1.6, 0, 1)[..., None]
        img[y:y + h, x:x + w] = img[y:y + h, x:x + w] * (1 - a) + glow * a
    s = int(shadow * K)
    img[y + s:y + h + s, x + s:x + w + s] *= 1 - mask[..., None] * .6
    a = mask[..., None]
    img[y:y + h, x:x + w] = img[y:y + h, x:x + w] * (1 - a) + np.array(col) * a


def neon(x):
    """pink -> violet -> cyan along x in [0, 1]"""
    x = np.asarray(x, np.float32)[..., None]
    return np.where(x < .5, PINK + (VIOLET - PINK) * (x * 2), VIOLET + (CYAN - VIOLET) * (x * 2 - 1))


yy, xx = np.mgrid[0:H, 0:W].astype(np.float32)
img = np.zeros((H, W, 3), np.float32)
# sky: night violet -> magenta -> orange at the horizon
t = np.clip(yy / HOR, 0, 1)[..., None]
c0, c1, c2 = np.array([.06, .03, .14]), np.array([.55, .08, .38]), np.array([1, .52, .24])
img[:] = np.where(t < .55, c0 + (c1 - c0) * (t / .55), c1 + (c2 - c1) * ((t - .55) / .45))
# stars: small soft dots
rng = np.random.default_rng(7)
stars = np.zeros((H, W), np.float32)
for _ in range(160):
    sx, sy = rng.integers(0, W), rng.integers(int(70 * K), int(HOR * .5))
    stars[sy, sx] = rng.uniform(.5, 1)
stars = np.asarray(Image.fromarray((stars * 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(1.1 * K)),
                   np.float32) / 255.0 * 6
img = np.maximum(img, np.clip(stars, 0, .9)[..., None])
# sun with stripes cut into its lower half
cx, cy, r = W / 2, HOR - 6 * K, 150 * K
d = np.hypot(xx - cx, yy - cy)
top = cy - r * .72
st = np.clip((yy - top) / (cy - top), 0, 1)
cut = (yy > top) & (((yy - top) % (20 * K)) < (2 + st * 9) * K)
edge = np.clip(r - d + .5, 0, 1) * (yy < HOR) * (~cut)        # antialiased rim
sc = np.array([1, .86, .35]) + (np.array([1, .25, .55]) - np.array([1, .86, .35])) * np.clip((yy - (cy - r)) / (r * 1.1), 0, 1)[..., None]
img = img * (1 - edge[..., None]) + sc * edge[..., None]
halo = np.clip(1 - (d - r) / (120 * K), 0, 1) * (d >= r) * (yy < HOR)
img += np.array([1, .35, .5]) * .35 * (halo ** 2)[..., None]
# ground: dark with a neon perspective grid, drawn at 2x and averaged so the lines are smooth
img[yy >= HOR] = np.array([.05, .02, .10])
SS = 2
gh = H - HOR
sy, sx = np.mgrid[0:gh * SS, 0:W * SS].astype(np.float32) / SS
sd = (sy + 1) / gh
z = 1 / sd                                    # distance: a line every half unit, about 1.2 px (x K) thick
hl = np.abs(((z * 2) % 1) - .5) > .5 - 1.2 * K * 2 * z * z / gh
wx = (sx - cx) / sd                           # world x: straight lines meeting at the sun
vl = np.abs((wx / (110 * K)) % 1 - .5) > .5 - 1.0 * K / (sd * 110 * K)
cov = (hl | vl).astype(np.float32).reshape(gh, SS, W, SS).mean(axis=(1, 3))
del sy, sx, sd, z, hl, wx, vl
fade = np.clip(((np.arange(gh) + 1) / gh) * 1.6, 0, 1)[:, None, None]
cg = cov[..., None] * .85 * fade
img[HOR:] = img[HOR:] * (1 - cg) + neon(xx[HOR:] / W) * cg
hl2 = int(round(K))
img[HOR - hl2:HOR + hl2] = img[HOR - hl2:HOR + hl2] * .3 + np.array([1, .45, .7]) * .7

# title and subtitle in the menu's typeface
title = text_mask('PROSPERO-SK-LSFG', int(88 * K), 58.8 * K, pad=int(24 * K))
put(img, title, (W - title.shape[1]) // 2, int(140 * K) - int(24 * K), (1, .97, .99), glow=PINK)
sub = text_mask('2x LSFG FRAME GENERATION  \xb7  GTA VI  \xb7  PS5', int(22 * K), 14.7 * K)
put(img, sub, (W - sub.shape[1]) // 2, int(268 * K), (.75, .95, 1), shadow=2)

# the status bar across the top, at its real 4K size: 80 px tall, 28 px per character, 64 px glyph cells
BH, CW = int(80 * W / 3840), 28 * W / 3840
segs = [('GAME ', PINK), ('40.1', MINT), (' FPS', DIM), ('  |  ', DIM), ('LSFG ', CYAN), ('80.2', WHITE), (' FPS', DIM),
        ('  |  ', DIM), ('TARGET ', AMBER), ('40', WHITE), (' +', DIM), ('  |  ', DIM), ('RES ', VIOLET), ('50%', WHITE),
        ('  |  ', DIM), ('CPU ', PINK), ('62', WHITE), ('\xb0C', DIM), ('  |  ', DIM), ('GPU ', CYAN), ('58', WHITE),
        ('\xb0C', DIM)]
txt = ''.join(s for s, _ in segs)
cols = np.array([c for s, c in segs for _ in s], np.float32)
bar = np.tile(np.array([.03, .02, .05], np.float32), (BH, W, 1))
a = (.45 * np.sin(np.pi * np.arange(W) / W))[:, None]
bar[BH - 1] = bar[BH - 1] * (1 - a) + neon(np.arange(W) / W) * a
m = text_mask(txt, int(42 * W / 3840), CW)
x0, y0 = int((W - m.shape[1]) // 2), (BH - m.shape[0]) // 2
colmap = cols[np.minimum((np.arange(m.shape[1]) / CW).astype(int), len(cols) - 1)]
reg = bar[y0:y0 + m.shape[0], x0:x0 + m.shape[1]]
reg *= 1 - np.roll(np.roll(m, 2, 0), 2, 1)[..., None] * .7
al = m[..., None]
bar[y0:y0 + m.shape[0], x0:x0 + m.shape[1]] = reg * (1 - al) + colmap[None] * al
img[:BH] = bar

os.makedirs('assets', exist_ok=True)
Image.fromarray((np.clip(img, 0, 1) * 255 + .5).astype(np.uint8)).save('assets/banner.png', optimize=True)
print('assets/banner.png', W, H, 'font', os.path.basename(FONT))
