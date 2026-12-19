"""Generate a stylized 2:1 equirectangular volcano sky texture (Pillow required)."""
from math import cos, pi, sin
from pathlib import Path
from random import Random
from PIL import Image, ImageDraw, ImageFilter

W, H = 2048, 1024
w, h = W // 2, H // 2
im = Image.new("RGB", (w, h))
pix = im.load()

def mix(a, b, t):
    t = max(0.0, min(1.0, t))
    return tuple(round(x + (y - x) * t) for x, y in zip(a, b))

# Build the atmosphere with periodic horizontal harmonics so the UV seam closes.
for y in range(h):
    v = y / (h - 1)
    if v < .38:
        base = mix((10, 8, 36), (63, 25, 76), v / .38)
    elif v < .68:
        base = mix((63, 25, 76), (247, 92, 35), (v - .38) / .30)
    else:
        base = mix((247, 92, 35), (36, 12, 24), (v - .68) / .32)
    for x in range(w):
        u = x / w
        n = (0.50 + .20*sin(2*pi*(3*u + .24*v))
             + .14*cos(2*pi*(7*u - .63*v))
             + .09*sin(2*pi*(13*u + .91*v))
             + .06*cos(2*pi*(19*u - .37*v)))
        band = max(0.0, 1.0 - abs(v - (.43 + .07*sin(2*pi*(2*u)))) / .22)
        cloud = max(0.0, min(1.0, (n - .39) * 2.2)) * band
        glow = max(0.0, 1.0 - abs(v - .69) / .16) * .34
        col = tuple(min(255, round(c + cloud * k + glow * g))
                    for c, k, g in zip(base, (74, 34, 35), (46, 15, 3)))
        pix[x, y] = col

im = im.resize((W, H), Image.Resampling.LANCZOS)
d = ImageDraw.Draw(im, "RGBA")
# Sparse stars above the smoke belt.
rng = Random(37)
for _ in range(430):
    x, y = rng.randrange(W), rng.randrange(80, 390)
    if rng.random() < .72:
        r = 1 if rng.random() < .9 else 2
        fill = (255, 220, 190, rng.randrange(65, 190))
        # Drawn again one image-width to each side, so a star on the edge is whole where the edges join.
        for dx in (-W, 0, W):
            d.ellipse((x+dx-r, y-r, x+dx+r, y+r), fill=fill)
# Distant ash clouds; translucent bands across the sky.
for k in range(18):
    y = 320 + k * 18
    x = rng.randrange(-W, W)
    cw, ch = rng.randrange(280, 800), rng.randrange(32, 100)
    fill = (35, 18, 51, rng.randrange(12, 30))
    # A cloud that runs off one edge carries on from the other, or it shows as a hard join in the dome.
    for dx in (-W, 0, W):
        d.ellipse((x + dx, y, x + dx + cw, y + ch), fill=fill)
# Distant ridgeline and foreground volcanic cones. The edges meet for a seamless wrap.
ridge = [(0, 738), (100, 702), (205, 724), (330, 660), (460, 708),
         (610, 678), (760, 726), (930, 674), (1100, 720), (1280, 665),
         (1460, 716), (1640, 672), (1810, 721), (1960, 681), (2048, 738),
         (2048, 1024), (0, 1024)]
d.polygon(ridge, fill=(26, 13, 24, 255))
# Large central volcano silhouette with a glowing crater.
d.polygon([(655, 810), (840, 575), (985, 650), (1120, 520), (1325, 810)],
          fill=(21, 11, 22, 255))
d.polygon([(1070, 564), (1120, 520), (1170, 566), (1144, 558), (1120, 570), (1096, 557)],
          fill=(255, 118, 39, 230))
# Lava channels, drawn as narrow molten lines down the cone.
d.line([(1120, 570), (1140, 626), (1182, 692), (1215, 755)], fill=(255, 105, 27, 225), width=7)
d.line([(1120, 573), (1082, 635), (1040, 699), (1010, 765)], fill=(255, 73, 22, 190), width=5)
d.line([(1120, 575), (1124, 650), (1111, 720), (1126, 788)], fill=(255, 170, 47, 205), width=4)
# Tiny lava glow along the horizon.
d.rectangle((0, 806, W, 819), fill=(255, 78, 22, 45))
# Soft atmospheric bloom without blurring the mountain silhouette.
glow = Image.new("RGBA", (W, H), (0, 0, 0, 0))
gd = ImageDraw.Draw(glow)
gd.ellipse((930, 500, 1310, 860), fill=(255, 75, 22, 52))
glow = glow.filter(ImageFilter.GaussianBlur(52))
im = Image.alpha_composite(im.convert("RGBA"), glow)
# Reapply sharp foreground ridge so the bloom stays behind the volcano.
d = ImageDraw.Draw(im, "RGBA")
d.polygon(ridge, fill=(26, 13, 24, 255))
d.polygon([(655, 810), (840, 575), (985, 650), (1120, 520), (1325, 810)], fill=(21, 11, 22, 255))
d.polygon([(1070, 564), (1120, 520), (1170, 566), (1144, 558), (1120, 570), (1096, 557)], fill=(255, 118, 39, 255))
d.line([(1120, 570), (1140, 626), (1182, 692), (1215, 755)], fill=(255, 105, 27, 245), width=7)
d.line([(1120, 573), (1082, 635), (1040, 699), (1010, 765)], fill=(255, 73, 22, 230), width=5)
d.line([(1120, 575), (1124, 650), (1111, 720), (1126, 788)], fill=(255, 170, 47, 240), width=4)

out = Path(__file__).with_name("volcano_sky_2to1.png")
im.convert("RGB").save(out, optimize=True)
print(f"Wrote {out}")
