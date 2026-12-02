# Draws the GLIS app icon: Resources/icon/GLIS-icon-1024.png, GLIS-icon-256.png and Resources/icon/GLIS.ico.
# Tape Teal: the GLIS word over a record spinning back, on a near-black tile.
# Usage: python3 tools/make_icon.py   (run from the project folder)
import math
from PIL import Image, ImageDraw, ImageFont, ImageFilter, ImageChops
S = 1024
FONT = "Resources/fonts/InterDisplay-Black.otf"
TEAL, TEAL_LO, TEAL_HI = (40, 220, 200), (20, 140, 180), (140, 255, 220)
img = Image.new("RGBA", (S, S), (0, 0, 0, 0))

# rounded-square tile (macOS icon grid: 824 px tile, centred), near-black with a teal glow
tile = 824; off = (S - tile) // 2; rad = 185
mask = Image.new("L", (S, S), 0)
ImageDraw.Draw(mask).rounded_rectangle([off, off, off + tile, off + tile], rad, fill=255)
bg = Image.new("RGBA", (S, S))
d = ImageDraw.Draw(bg)
for y in range(S):
    t = y / S
    d.line([(0, y), (S, y)], fill=(int(16 - 6 * t), int(22 - 10 * t), int(26 - 12 * t), 255))
glow = Image.new("RGBA", (S, S), (0, 0, 0, 0))
ImageDraw.Draw(glow).ellipse([140, 110, 890, 600], fill=TEAL_LO + (80,))
glow = glow.filter(ImageFilter.GaussianBlur(120))
bg.alpha_composite(glow)
sh = Image.new("RGBA", (S, S), (0, 0, 0, 0))
ImageDraw.Draw(sh).rounded_rectangle([off, off + 14, off + tile, off + tile + 14], rad, fill=(0, 0, 0, 150))
sh = sh.filter(ImageFilter.GaussianBlur(18))
img.alpha_composite(sh)
img.paste(bg, (0, 0), mask)
rim = Image.new("RGBA", (S, S), (0, 0, 0, 0))
ImageDraw.Draw(rim).rounded_rectangle([off + 3, off + 3, off + tile - 3, off + tile - 3], rad - 3, outline=TEAL + (90,), width=5)
img.alpha_composite(rim)

# the wordmark, teal gradient
font = ImageFont.truetype(FONT, 270)
txt = "GLIS"
word = Image.new("L", (S, S), 0)
wd = ImageDraw.Draw(word)
bb = wd.textbbox((0, 0), txt, font=font)
tw = bb[2] - bb[0]
wx, wy = (S - tw) // 2 - bb[0], 170 - bb[1]
wd.text((wx, wy), txt, font=font, fill=255)
box = word.getbbox()
grad = Image.new("RGBA", (S, S))
gd = ImageDraw.Draw(grad)
for x in range(S):
    t = min(1, max(0, (x - box[0]) / max(1, box[2] - box[0])))
    a, m, b = TEAL_LO, TEAL, TEAL_HI
    c = tuple(int(a[i] + (m[i] - a[i]) * t * 2) for i in range(3)) if t < 0.5 else tuple(int(m[i] + (b[i] - m[i]) * (t - 0.5) * 2) for i in range(3))
    gd.line([(x, 0), (x, S)], fill=c + (255,))
wglow = Image.new("RGBA", (S, S), TEAL + (0,)); wglow.putalpha(word.point(lambda v: int(v * 0.45)).filter(ImageFilter.GaussianBlur(28)))
img.alpha_composite(wglow)
layer = grad.copy(); layer.putalpha(ImageChops.multiply(word, mask))
img.alpha_composite(layer)

# a record under it, spinning back: grooves, a teal label, and an arrow curving round
cx, cy, r = 512, 660, 165
rec = Image.new("RGBA", (S, S), (0, 0, 0, 0))
rd = ImageDraw.Draw(rec)
rd.ellipse([cx - r, cy - r, cx + r, cy + r], fill=(22, 26, 32, 255))
for i in range(5):
    rr = r * (0.93 - 0.11 * i)
    rd.ellipse([cx - rr, cy - rr, cx + rr, cy + rr], outline=(70, 78, 92, 230), width=5)
lr = r * 0.3
rd.ellipse([cx - lr, cy - lr, cx + lr, cy + lr], fill=TEAL + (255,))
hr = lr * 0.3
rd.ellipse([cx - hr, cy - hr, cx + hr, cy + hr], fill=(22, 26, 32, 255))
img.alpha_composite(rec)

arc = Image.new("RGBA", (S, S), (0, 0, 0, 0))
ad = ImageDraw.Draw(arc)
ar = r * 1.2
start, end = -200, 40   # degrees, PIL measures clockwise from 3 o'clock
ad.arc([cx - ar, cy - ar, cx + ar, cy + ar], start, end, fill=TEAL + (255,), width=26)
# the arrow head at the start of the arc, pointing back (anticlockwise)
a = math.radians(start)
tip = (cx + ar * math.cos(a), cy + ar * math.sin(a))
tang = (math.sin(a), -math.cos(a))      # anticlockwise direction
norm = (math.cos(a), math.sin(a))
L, Wd = 62, 46
p1 = (tip[0] + tang[0] * L * 0.6, tip[1] + tang[1] * L * 0.6)
base = (tip[0] - tang[0] * L * 0.4, tip[1] - tang[1] * L * 0.4)
p2 = (base[0] + norm[0] * Wd, base[1] + norm[1] * Wd)
p3 = (base[0] - norm[0] * Wd, base[1] - norm[1] * Wd)
ad.polygon([p1, p2, p3], fill=TEAL + (255,))
img.alpha_composite(arc.filter(ImageFilter.GaussianBlur(12)))
img.alpha_composite(arc)

img.save("Resources/icon/GLIS-icon-1024.png")
img.resize((256, 256), Image.LANCZOS).save("Resources/icon/GLIS-icon-256.png")
img.save("Resources/icon/GLIS.ico", sizes=[(16, 16), (24, 24), (32, 32), (48, 48), (64, 64), (128, 128), (256, 256)])
print("saved the GLIS icons")
