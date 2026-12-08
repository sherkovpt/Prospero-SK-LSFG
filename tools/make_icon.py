#!/usr/bin/env python3
"""Draw the payload icon in the banner's sunset-neon theme: assets/icon.png (512 px), assets/notify-icon.png (256 px,
embedded in the ELF for PS5 notifications) and icons.json, the icon catalog
Payload Manager reads (payloads.json "icons_url"; a base64 PNG of at most 12,288 characters, about 128 x 128).
Needs numpy and Pillow. Run from the repository root: python tools/make_icon.py"""
import base64
import io
import json
import os
import numpy as np
from PIL import Image, ImageDraw, ImageFont

S = 1024                                      # drawn at 1024 px, then scaled down
PINK, VIOLET, CYAN = np.array([1, .24, .60]), np.array([.70, .45, 1]), np.array([.18, .85, 1])
FONTS = [os.path.join(os.environ.get('WINDIR', 'C:/Windows'), 'Fonts', 'consolab.ttf'),
         '/usr/share/fonts/truetype/dejavu/DejaVuSansMono-Bold.ttf']
FONT = next((f for f in FONTS if os.path.exists(f)), None)

yy, xx = np.mgrid[0:S, 0:S].astype(np.float32)
HOR = int(S * .64)
img = np.zeros((S, S, 3), np.float32)
t = np.clip(yy / HOR, 0, 1)[..., None]
c0, c1, c2 = np.array([.07, .03, .16]), np.array([.55, .08, .38]), np.array([1, .52, .24])
img[:] = np.where(t < .5, c0 + (c1 - c0) * (t / .5), c1 + (c2 - c1) * ((t - .5) / .5))
# sun with stripes
cx, cy, r = S / 2, HOR, S * .30
d = np.hypot(xx - cx, yy - cy)
top = cy - r * .62
st = np.clip((yy - top) / (cy - top), 0, 1)
cut = (yy > top) & (((yy - top) % (S * .055)) < S * (.008 + st * .026))
edge = np.clip(r - d + .5, 0, 1) * (yy < HOR) * (~cut)
sc = np.array([1, .88, .38]) + (np.array([1, .25, .55]) - np.array([1, .88, .38])) * np.clip((yy - (cy - r)) / r, 0, 1)[..., None]
img = img * (1 - edge[..., None]) + sc * edge[..., None]
halo = np.clip(1 - (d - r) / (S * .18), 0, 1) * (d >= r) * (yy < HOR)
img += np.array([1, .35, .5]) * .35 * (halo ** 2)[..., None]
# ground and grid
g = yy >= HOR
img[g] = np.array([.05, .02, .10])
gh = S - HOR
sd = np.maximum((yy - HOR + 1) / gh, 1e-3)
z = 1 / sd
hl = np.abs(((z * 1.5) % 1) - .5) > .5 - 4.0 * 1.5 * z * z / gh
vl = np.abs((((xx - cx) / sd) / (S * .16)) % 1 - .5) > .5 - 4.0 / (sd * S * .16)
x = xx / S
neon = np.where((x < .5)[..., None], PINK + (VIOLET - PINK) * (x * 2)[..., None], VIOLET + (CYAN - VIOLET) * (x * 2 - 1)[..., None])
cg = ((hl | vl) & g)[..., None] * .9 * np.clip(sd * 1.5, 0, 1)[..., None]
img = img * (1 - cg) + neon * cg
img[HOR - 4:HOR + 4] = img[HOR - 4:HOR + 4] * .3 + np.array([1, .45, .7]) * .7
# "SK" in the menu's typeface, with a pink glow
if FONT:
    f = ImageFont.truetype(FONT, int(S * .36))
    m = Image.new('L', (S, S)); dr = ImageDraw.Draw(m)
    w = dr.textlength('SK', font=f)
    dr.text(((S - w) / 2, S * .08), 'SK', fill=255, font=f)
    a = np.asarray(m, np.float32) / 255
    from PIL import ImageFilter
    gl = np.clip(np.asarray(m.filter(ImageFilter.GaussianBlur(S * .02)), np.float32) / 255 * 1.6, 0, 1)[..., None]
    img = img * (1 - gl) + PINK * gl
    sh = np.roll(np.roll(a, int(S * .01), 0), int(S * .01), 1)[..., None]
    img *= 1 - sh * .6
    img = img * (1 - a[..., None]) + np.array([1, .97, .99]) * a[..., None]
# rounded square with a neon border
R = S * .18
qx, qy = np.abs(xx - S / 2 + .5) - (S / 2 - R), np.abs(yy - S / 2 + .5) - (S / 2 - R)
dist = np.hypot(np.maximum(qx, 0), np.maximum(qy, 0)) + np.minimum(np.maximum(qx, qy), 0) - R
border = np.clip(1 - np.abs(dist + S * .012) / (S * .008), 0, 1)[..., None]
img = img * (1 - border * .9) + neon * border * .9
alpha = np.clip(.5 - dist, 0, 1)
rgba = np.dstack([np.clip(img, 0, 1), alpha])
big = Image.fromarray((rgba * 255 + .5).astype(np.uint8), 'RGBA')

os.makedirs('assets', exist_ok=True)
big.resize((512, 512), Image.LANCZOS).save('assets/icon.png', optimize=True)
small = big.resize((128, 128), Image.LANCZOS)
for colours in (256, 128, 64):                 # smallest palette that still fits the 12,288-character limit
    buf = io.BytesIO()
    small.quantize(colours, method=Image.Quantize.FASTOCTREE, dither=Image.Dither.NONE).save(buf, 'PNG', optimize=True)
    uri = 'data:image/png;base64,' + base64.b64encode(buf.getvalue()).decode()
    if len(uri) <= 12288:
        break
else:
    raise SystemExit('icon too large for Payload Manager (%d characters)' % len(uri))
with open('icons.json', 'w', newline='\n') as fh:
    json.dump({'icons': {'prospero-sk-lsfg': uri}}, fh, indent=2)
    fh.write('\n')
small.save('assets/icon-128.png', optimize=True)
big.resize((256, 256), Image.LANCZOS).save('assets/notify-icon.png', optimize=True)   # embedded in the ELF, for notifications
print('assets/icon.png, icons.json: %d colours, %d characters' % (colours, len(uri)))
