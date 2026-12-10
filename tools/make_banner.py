#!/usr/bin/env python3
"""Draw assets/banner.png for the README at UHD width (3840 px) in the in-game menu's "aurora glass" look: an ink sky
with aurora curtains, the app's mark (the sunset squircle with a striped sun, as gk/menu_gk.comp draws it), the name in
the menu's typeface (Consolas Bold; DejaVu Sans Mono Bold where Consolas is missing), chips for what the payload does,
the status bar as gk/overlay_gk.comp draws it on a 4K frame (a 48 px pill), and the real menu drawn by gk/menu_gk.comp.
Needs numpy and Pillow. Run from the repository root, in three steps:
  python tools/make_banner.py                 writes build/banner-menu-bg.png (the sky behind the menu)
  (WSL/Linux, see tools/menu_preview.py)      renders the menu over it to build/banner-menu.png
  python tools/make_banner.py                 writes assets/banner.png with that menu in it"""
import os
import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

W, H = 3840, 1560
BH = 80                                # room for the status bar at the top
MW, MH = 1472, 1088                    # the menu box (gk/menu_gk.comp)
MX, MY = W - MW - 150, BH + (H - BH - MH) // 2
PINK, ORANGE, AMBER = np.array([1, .30, .58]), np.array([1, .55, .30]), np.array([1, .80, .42])
VIOLET, SKY, MINT = np.array([.52, .32, 1]), np.array([.50, .80, 1]), np.array([.34, .93, .72])
INK, MUTED = np.array([.94, .93, .97]), np.array([.62, .61, .70])

FONTS = [os.path.join(os.environ.get('WINDIR', 'C:/Windows'), 'Fonts', 'consolab.ttf'),
         '/usr/share/fonts/truetype/dejavu/DejaVuSansMono-Bold.ttf',
         '/mnt/c/Windows/Fonts/consolab.ttf']
FONT = next((f for f in FONTS if os.path.exists(f)), None)
if not FONT:
    raise SystemExit('needs Consolas Bold or DejaVu Sans Mono Bold')


def sunset(x):
    """pink -> orange -> amber along x in [0, 1], as the menu's sunset()"""
    x = np.clip(np.asarray(x, np.float32), 0, 1)[..., None]
    return np.where(x < .5, PINK + (ORANGE - PINK) * (x * 2), ORANGE + (AMBER - ORANGE) * (x * 2 - 1))


def blur(a, r):
    return np.asarray(Image.fromarray((np.clip(a, 0, 1) * 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(r)),
                      np.float32) / 255.0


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


def put(img, mask, x, y, col, glow=None, glow_r=18, shadow=4):
    """col: a colour, or an (h, w, 3) array (a gradient)"""
    h, w = mask.shape
    reg = img[y:y + h, x:x + w]
    if glow is not None:
        a = np.clip(blur(mask, glow_r) * 1.2, 0, 1)[..., None] * .55
        reg[:] = reg * (1 - a) + glow * a
    if shadow:
        sm = np.zeros_like(mask); sm[shadow:, shadow:] = mask[:-shadow, :-shadow]
        reg *= 1 - blur(sm, 3)[..., None] * .55
    a = mask[..., None]
    reg[:] = reg * (1 - a) + np.asarray(col) * a


def rbox(px, py, cx, cy, hw, hh, r):
    """signed distance to a rounded box (negative inside)"""
    qx, qy = np.abs(px - cx) - hw + r, np.abs(py - cy) - hh + r
    return np.hypot(np.maximum(qx, 0), np.maximum(qy, 0)) + np.minimum(np.maximum(qx, qy), 0) - r


def fill(d):
    return np.clip(.5 - d, 0, 1)


# ---- the sky: ink, aurora curtains, a few stars and a fine grain ----
yy, xx = np.mgrid[0:H, 0:W].astype(np.float32)
img = np.zeros((H, W, 3), np.float32)
t = (yy / H)[..., None]
img[:] = np.array([.045, .032, .085]) * (1 - t) + np.array([.075, .040, .110]) * t
rng = np.random.default_rng(11)
xn = xx / W
for base, amp, freq, ph, width, col, k in [
        (.30, .07, 2.1, .4, .060, PINK, .55), (.42, .09, 1.6, 2.2, .075, VIOLET, .50),
        (.62, .06, 2.7, 4.1, .050, ORANGE, .38), (.22, .05, 3.3, 1.3, .040, SKY, .25),
        (.78, .05, 1.9, 5.0, .070, PINK, .22)]:
    c = (base + amp * np.sin(xn * freq * 6.283 + ph) + .02 * np.sin(xn * 17 + ph * 3)) * H
    dy = (yy - c) / (width * H)
    curtain = np.exp(-dy * dy) * np.where(dy < 0, 1, np.exp(-dy * 1.5))           # long rays above, soft below
    rays = .65 + .35 * np.sin(xx * .021 + ph * 7) * np.sin(xx * .0067 + ph)        # vertical streaks
    img += col * (k * curtain * rays)[..., None]
img += PINK * .10 * np.exp(-(((xx - W * .30) / (W * .35)) ** 2 + ((yy - H * .95) / (H * .35)) ** 2))[..., None]
img += SKY * .05 * np.exp(-(((xx - W * .95) / (W * .25)) ** 2 + ((yy - H * .10) / (H * .30)) ** 2))[..., None]
stars = np.zeros((H, W), np.float32)
for _ in range(220):
    stars[rng.integers(BH + 10, H - 10), rng.integers(0, W)] = rng.uniform(.4, 1)
img = np.maximum(img, np.clip(blur(stars, 1.3) * 7, 0, .85)[..., None] * np.array([1, .96, 1]))
img += (rng.standard_normal((H, W, 1)).astype(np.float32)) * .010

# ---- the menu: the sky behind it goes out first; the menu, rendered over it, comes back in ----
os.makedirs('build', exist_ok=True)
Image.fromarray((np.clip(img[MY:MY + MH, MX:MX + MW], 0, 1) * 255 + .5).astype(np.uint8)).save('build/banner-menu-bg.png')
if not os.path.exists('build/banner-menu.png'):
    raise SystemExit('wrote build/banner-menu-bg.png: render the menu over it to build/banner-menu.png '
                     '(tools/menu_preview.py ... build/banner-menu-bg.png main build/banner-menu.png) and run me again')
menu = np.asarray(Image.open('build/banner-menu.png').convert('RGB'), np.float32) / 255.0
assert menu.shape == (MH, MW, 3), menu.shape
img[MY:MY + MH, MX:MX + MW] = menu

# ---- the app's mark ----
S, mx, my = 3.4, 300, 470                     # the menu's 42 px half-extent, scaled
y0, y1, x0, x1 = int(my - 70 * S), int(my + 70 * S), int(mx - 70 * S), int(mx + 70 * S)
u, v = (xx[y0:y1, x0:x1] - mx) / S, (yy[y0:y1, x0:x1] - my) / S
md = rbox(u, v, 0, 0, 42, 42, 24)
reg = img[y0:y1, x0:x1]
reg += PINK * (.45 * np.exp(-np.maximum(md, 0) / 9) * (md > 0))[..., None]    # its glow
g = np.clip((u + v + 84) * .5 / 84, 0, 1)[..., None]
sq = (PINK + (ORANGE - PINK) * g) * (1 - g) + (ORANGE + (AMBER - ORANGE) * g) * g
sq = sq + .18 * np.clip(1 - (v + 42) / 40, 0, 1)[..., None]
sx, sy = u, v - 6
sun = np.hypot(sx, sy) - 22
h = -sy / 22
cut = np.clip((.42 - h) * 1.4, 0, .55)
on = (sy < 0) & ((sy / 6) % 1 >= cut)
sq = sq * (1 - (fill(sun * S) * .95 * on)[..., None]) + np.array([1, .98, .94]) * (fill(sun * S) * .95 * on)[..., None]
for ly, lw, la, th in [(3, 30, .85, 1.6), (10, 20, .55, 1.3), (16, 11, .35, 1.1)]:
    a = (fill((np.abs(sy - ly) - th) * S) * fill((np.abs(sx) - lw) * S) * la)[..., None]
    sq = sq * (1 - a) + a
a = fill(md * S)[..., None]
reg[:] = reg * (1 - a) + sq * a
reg[:] = reg * (1 - (fill(md * S) * (md > -1.5) * .25)[..., None]) + (fill(md * S) * (md > -1.5) * .25)[..., None]

# ---- name and line ----
LX = 600
title = text_mask('PROSPERO-SK-LSFG', 158, 92, pad=90)
put(img, title, LX - 90, 330 - 66, (1, .97, .99), glow=PINK, glow_r=26)
sub = text_mask('2X LSFG FRAME GENERATION  \xb7  GTA VI  \xb7  PS5', 50, 31, pad=6)
grad = sunset(np.arange(sub.shape[1]) / sub.shape[1])[None].repeat(sub.shape[0], 0)
put(img, sub, LX - 6, 545, grad, shadow=3)

# ---- chips: what it does ----
chips = [('FRAME GENERATION 2X', PINK), ('CHARACTER FIX', ORANGE), ('HUD FROM THE REAL FRAME', SKY),
         ('CAMERA CUTS', VIOLET), ('AMD RCAS SHARPENING', AMBER), ('COLOUR GRADES', PINK),
         ('HDR 10-BIT', SKY), ('GAME AND XML PATCHES', MINT), ('IN-GAME MENU', ORANGE)]
CX0, CXMAX, CY, CH_, ADV = 200, MX - 110, 740, 92, 25
cx, cy = CX0, CY
for label, col in chips:
    m = text_mask(label, 41, ADV, pad=4)
    w = m.shape[1] + 104
    if cx + w > CXMAX:
        cx, cy = CX0, cy + CH_ + 34
    ys, ye, xs, xe = cy - 6, cy + CH_ + 6, cx - 6, cx + w + 6
    px, py = xx[ys:ye, xs:xe], yy[ys:ye, xs:xe]
    d = rbox(px, py, cx + w / 2, cy + CH_ / 2, w / 2, CH_ / 2, CH_ / 2)
    reg = img[ys:ye, xs:xe]
    a = fill(d)[..., None]
    reg[:] = reg * (1 - a * .35) + (np.array([1, 1, 1]) * .06 + col * .10) * a                 # the glass
    rim = (fill(np.abs(d + 1.2) - 1.3))[..., None] * .55
    reg[:] = reg * (1 - rim) + (col * .8 + .2) * rim
    dot = fill(np.hypot(px - (cx + 40), py - (cy + CH_ / 2)) - 9)[..., None]
    reg[:] = reg * (1 - dot) + col * dot
    put(img, m, cx + 66, cy + (CH_ - m.shape[0]) // 2 + 1, INK, shadow=2)
    cx += w + 28
hint = text_mask('OPEN THE MENU IN GAME:  L1 + R1 + TOUCHPAD', 36, 22, pad=4)
put(img, hint, CX0 + 4, cy + CH_ + 110, MUTED, shadow=2)

# ---- the status bar: a 48 px see-through pill at the top centre of the 4K frame, rounded at the bottom ----
DIM, WHITE = (.72, .70, .80), (.96, .95, .98)
BPINK, BVIOLET, BCYAN = (1, .24, .60), (.70, .45, 1), (.18, .85, 1)
segs = [('GAME ', BPINK), ('40.1', tuple(MINT)), (' FPS', DIM), ('  |  ', DIM), ('LSFG ', BCYAN), ('80.2', WHITE),
        (' FPS', DIM), ('  |  ', DIM), ('TARGET ', tuple(AMBER)), ('40', WHITE), (' +', DIM), ('  |  ', DIM),
        ('RES ', BVIOLET), ('50%', WHITE), ('  |  ', DIM), ('CPU ', tuple(MINT)), ('62°C 35%', WHITE),
        ('  |  ', DIM), ('GPU ', BVIOLET), ('58°C', WHITE), ('  |  ', DIM), ('RAM ', tuple(AMBER)), ('4.1', WHITE),
        (' GB', DIM)]
txt = ''.join(s for s, _ in segs)
cols = np.array([c for s, c in segs for _ in s], np.float32)
PH, CWB = 48, 19
m = text_mask(txt, 29, CWB)
pw = m.shape[1] + 72
px0 = (W - pw) // 2
py, pxx = yy[:PH + 4], xx[:PH + 4]
d = rbox(pxx, py, W / 2, (PH - 40) / 2, pw / 2, (PH + 40) / 2, 22)          # its top corners are off the screen
reg = img[:PH + 4]
a = fill(d)[..., None]
reg[:] = reg * (1 - a) + np.minimum(reg, .06) * a                          # caps the game's brightness
rim = (fill(np.abs(d + .8) - .9) * (py > 4))[..., None] * .7
reg[:] = reg * (1 - rim) + sunset((pxx - px0) / pw) * rim
bx, by = px0 + 36, (PH - m.shape[0]) // 2
colmap = cols[np.minimum((np.arange(m.shape[1]) / CWB).astype(int), len(cols) - 1)]
reg = img[by:by + m.shape[0], bx:bx + m.shape[1]]
al = m[..., None]
reg[:] = np.maximum(reg * (1 - al), colmap[None] * al)

os.makedirs('assets', exist_ok=True)
Image.fromarray((np.clip(img, 0, 1) * 255 + .5).astype(np.uint8)).save('assets/banner.png', optimize=True)
print('assets/banner.png', W, H, 'font', os.path.basename(FONT))
