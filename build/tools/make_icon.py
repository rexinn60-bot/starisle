from PIL import Image, ImageDraw, ImageFilter
import random

S = 512
img = Image.new("RGB", (S, S), (7, 9, 18))
d = ImageDraw.Draw(img)
for y in range(S):
    t = y / S
    d.line([(0, y), (S, y)], fill=(int(6 + 8 * t), int(9 + 9 * t), int(20 + 16 * t)))

random.seed(11)
for _ in range(140):
    x, y = random.random() * S, random.random() * S
    r = random.choice([1, 1, 1, 2])
    b = random.randint(140, 255)
    d.ellipse([x - r, y - r, x + r, y + r], fill=(b, b, min(255, b + 12)))

# planet (top right, partly off frame)
pcx, pcy, pr = S * 0.80, S * 0.17, S * 0.31
ring = [pcx - pr * 1.9, pcy - pr * 0.40, pcx + pr * 1.9, pcy + pr * 0.40]
d.ellipse(ring, outline=(96, 112, 156), width=int(pr * 0.13))
d.ellipse(ring, outline=(58, 70, 104), width=int(pr * 0.05))
for r, c in [(pr, (34, 46, 66)), (pr * 0.97, (44, 60, 84)), (pr * 0.72, (52, 70, 96)),
             (pr * 0.66, (60, 80, 108)), (pr * 0.36, (70, 92, 122))]:
    d.ellipse([pcx - r, pcy - r * 0.99, pcx + r, pcy + r * 0.99], fill=c)
# rim light on planet
d.arc([pcx - pr, pcy - pr * 0.99, pcx + pr, pcy + pr * 0.99], 150, 250, fill=(150, 172, 210), width=int(pr * 0.07))
# ring front arc
d.arc(ring, 12, 168, fill=(150, 172, 214), width=int(pr * 0.13))

# cyan glow under the island
gl = Image.new("RGB", (S, S), (0, 0, 0))
gd = ImageDraw.Draw(gl)
gd.ellipse([S * 0.10, S * 0.70, S * 0.62, S * 0.92], fill=(30, 86, 108))
gl = gl.filter(ImageFilter.GaussianBlur(70))
img = Image.fromarray(__import__("numpy").clip(
    __import__("numpy").asarray(img, dtype="int16") + __import__("numpy").asarray(gl, dtype="int16"), 0, 255).astype("uint8"))
d = ImageDraw.Draw(img)

# floating voxel island
B = 34
cx, cy = S * 0.35, S * 0.52
soil, soil2 = (114, 122, 138), (92, 100, 116)
rock, rock2, deep = (68, 74, 92), (54, 60, 78), (42, 47, 60)

def blk(bx, by, c, wb=1, hb=1):
    x0, y0 = cx + bx * B, cy + by * B
    x1, y1 = x0 + B * wb - 2, y0 + B * hb - 2
    d.rectangle([x0, y0, x1, y1], fill=c)
    d.line([x0, y0, x1, y0], fill=tuple(min(255, v + 40) for v in c))
    d.line([x0, y1, x1, y1], fill=tuple(int(v * 0.5) for v in c))

for i, bx in enumerate([-3, -1, 1, 3]):
    blk(bx, 0, soil if i % 2 == 0 else soil2, 2)
for i, bx in enumerate([-3, -1, 1]):
    blk(bx, 1, soil2 if i % 2 == 0 else soil, 2)
for i, bx in enumerate([-3, -1, 1]):
    blk(bx, 2, rock if i % 2 == 0 else rock2, 2)
for i, bx in enumerate([-3, -1]):
    blk(bx, 3, rock2 if i % 2 == 0 else deep, 2)
for i, bx in enumerate([-3, -1]):
    blk(bx, 4, deep, 2)
blk(-2, 5, deep, 2)
blk(-2, 6, (34, 39, 50), 2)
# crystals + lamp
blk(3, 0, (108, 220, 238))
blk(3, -1, (176, 244, 252))
blk(-3, 0, (96, 208, 232))
blk(1, -1, (244, 214, 150))
blk(1, -2, (255, 236, 190))

img = img.filter(ImageFilter.UnsharpMask(radius=1.5, percent=45))
for name, px in [("mipmap-xxxhdpi", 192), ("mipmap-xxhdpi", 144), ("mipmap-xhdpi", 96),
                 ("mipmap-hdpi", 72), ("mipmap-mdpi", 48)]:
    img.resize((px, px), Image.LANCZOS).save(f"android/res/{name}/ic_launcher.png", optimize=True)
img.resize((256, 256), Image.LANCZOS).save("build/tools/icon_preview.png")
print("icons written")
