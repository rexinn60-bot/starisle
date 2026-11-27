#!/usr/bin/env python3
"""Industrial key-art poster for StarIsle, drawn entirely in code.

The 3D subject is rendered by the game engine itself (EGL headless, transparent
background); everything else - grid, rules, dimension lines, spec table, hazard
strip, type - is drawn here with PIL.
"""
import math, os, random
import numpy as np
from PIL import Image, ImageDraw, ImageFont, ImageFilter

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
HERO = os.environ.get("HERO_PNG", "/tmp/hero_c/frames/hero_000.png")
F_BLACK = ("/usr/share/fonts/opentype/noto/NotoSansCJK-Black.ttc", 2)
F_MED = ("/usr/share/fonts/opentype/noto/NotoSansCJK-Medium.ttc", 2)
F_MONO = ("/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf", 0)
F_MONOB = ("/usr/share/fonts/truetype/dejavu/DejaVuSansMono-Bold.ttf", 0)

BG = (8, 10, 15)
INK = (238, 242, 248)
DIM = (122, 134, 154)
DIM2 = (74, 84, 100)
CYAN = (91, 217, 247)
ORANGE = (255, 107, 44)

def font(spec, size):
    path, idx = spec
    return ImageFont.truetype(path, size, index=idx)

def text(d, xy, s, f, fill, tracking=0.0, anchor="la"):
    """Draw text with optional letter tracking (px)."""
    x, y = xy
    if tracking <= 0:
        d.text((x, y), s, font=f, fill=fill, anchor=anchor)
        return
    # manual tracking
    total = sum(f.getlength(c) for c in s) + tracking * (len(s) - 1)
    if anchor[0] == "m":
        x -= total / 2
    elif anchor[0] == "r":
        x -= total
    for c in s:
        d.text((x, y), c, font=f, fill=fill, anchor="l" + anchor[1])
        x += f.getlength(c) + tracking
    return total

def text_mix(d, xy, s, ascii_f, cjk_f, fill, tracking=0.0, anchor="la", gap=0.0):
    """Draw mixed ASCII/CJK strings: mono for latin, CJK face for hanzi."""
    x, y = xy
    if anchor[0] == "m" or anchor[0] == "r":
        total = 0
        for c in s:
            f = cjk_f if "\u4e00" <= c <= "\u9fff" else ascii_f
            total += f.getlength(c) + (gap if c != " " else 0)
        x -= total / 2 if anchor[0] == "m" else total
    for c in s:
        wide = "\u4e00" <= c <= "\u9fff"
        f = cjk_f if wide else ascii_f
        d.text((x, y), c, font=f, fill=fill, anchor="l" + anchor[1])
        x += f.getlength(c) + (gap if c != " " else 0) + tracking
    return x

def mix_width(s, ascii_f, cjk_f, gap=0.0):
    return sum((cjk_f if "\u4e00" <= c <= "\u9fff" else ascii_f).getlength(c) + (gap if c != " " else 0) for c in s)

def dotted_leader(d, x0, x1, y, fill, step=10, dot=2):
    x = x0
    while x < x1:
        d.rectangle([x, y, x + dot, y + dot], fill=fill)
        x += step

def corner_ticks(d, w, h, m, ln, col):
    for (x, y, sx, sy) in [(m, m, 1, 1), (w - m, m, -1, 1), (m, h - m, 1, -1), (w - m, h - m, -1, -1)]:
        d.line([x, y, x + sx * ln, y], fill=col, width=2)
        d.line([x, y, x, y + sy * ln], fill=col, width=2)

def grid(d, w, h, step, col):
    for x in range(0, w, step):
        d.line([x, 0, x, h], fill=col, width=1)
    for y in range(0, h, step):
        d.line([0, y, w, y], fill=col, width=1)

def glow(size, center, radius, color, power=2.2):
    w, h = size
    yy, xx = np.mgrid[0:h, 0:w]
    dx = (xx - center[0]) / radius
    dy = (yy - center[1]) / radius
    r = np.sqrt(dx * dx + dy * dy)
    a = np.clip(1.0 - r, 0, 1) ** power
    img = np.zeros((h, w, 3), dtype=np.float32)
    for i in range(3):
        img[..., i] = a * color[i]
    return Image.fromarray(np.clip(img, 0, 255).astype(np.uint8))

def vignette(w, h, strength=0.55):
    yy, xx = np.mgrid[0:h, 0:w]
    nx = (xx - w / 2) / (w / 2)
    ny = (yy - h / 2) / (h / 2)
    r = np.sqrt(nx * nx * 0.8 + ny * ny)
    a = np.clip((r - 0.45) * strength, 0, 1)
    img = np.zeros((h, w, 3), dtype=np.float32)
    img[..., :] = 0
    alpha = (a * 255).astype(np.uint8)
    return Image.fromarray(alpha, mode="L")

def noise_layer(w, h, amp=7, seed=3):
    rng = np.random.default_rng(seed)
    n = rng.normal(0, amp, (h, w, 1)).repeat(3, axis=2)
    return Image.fromarray(np.clip(n + 128, 0, 255).astype(np.uint8))

def prep_hero(path, target_w):
    im = Image.open(path).convert("RGBA")
    bbox = im.getbbox()
    im = im.crop(bbox)
    scale = target_w / im.width
    im = im.resize((int(im.width * scale), int(im.height * scale)), Image.LANCZOS)
    # lift the subject a little so it reads on a dark field
    rgb = np.asarray(im.convert("RGB"), dtype=np.float32)
    rgb = np.clip((rgb / 255.0) ** 0.86 * 255 * 1.06, 0, 255)
    a = np.asarray(im.getchannel("A"))
    return Image.fromarray(np.dstack([rgb.astype(np.uint8), a]).astype(np.uint8), "RGBA")

def paste_glow(canvas, hero, xy, color=CYAN, radius=900, strength=0.20):
    w, h = canvas.size
    cx, cy = xy[0] + hero.width // 2, xy[1] + hero.height * 0.55
    g = glow((w, h), (cx, cy), radius, [c * strength for c in color], 2.4)
    canvas = Image.fromarray(np.clip(np.asarray(canvas, dtype=np.float32) + np.asarray(g, dtype=np.float32), 0, 255).astype(np.uint8))
    canvas.paste(hero, xy, hero)
    # rim light: blurred alpha edge tinted cyan
    a = hero.getchannel("A").filter(ImageFilter.GaussianBlur(10))
    edge = Image.new("L", hero.size, 0)
    edge.paste(a, (0, 0))
    ea = np.asarray(edge, dtype=np.float32) - np.asarray(hero.getchannel("A"), dtype=np.float32)
    ea = np.clip(ea, 0, 255)
    tint = Image.new("RGB", hero.size, (90, 210, 240))
    canvas.paste(tint, xy, Image.fromarray(ea.astype(np.uint8), "L").point(lambda v: int(v * 0.55)))
    return canvas

def dimension(d, x0, x1, y, label, f, col, tick=16):
    d.line([x0, y, x1, y], fill=col, width=2)
    for x in (x0, x1):
        d.line([x, y - tick, x, y + tick], fill=col, width=3)
        d.line([x, y - tick, x + (tick if x == x0 else -tick), y - tick + 6], fill=col, width=2)
        d.line([x, y + tick, x + (tick if x == x0 else -tick), y + tick - 6], fill=col, width=2)
    tw = f.getlength(label)
    d.rectangle([(x0 + x1) / 2 - tw / 2 - 12, y - 26, (x0 + x1) / 2 + tw / 2 + 12, y + 26], fill=BG)
    d.text(((x0 + x1) / 2, y), label, font=f, fill=col, anchor="mm")

def hazard(d, x0, y0, x1, y1, col, bg, period=46):
    d.rectangle([x0, y0, x1, y1], fill=bg)
    x = x0 - (y1 - y0)
    while x < x1:
        d.polygon([(x, y1), (x + period, y1), (x + period + (y1 - y0), y0), (x + (y1 - y0), y0)], fill=col)
        x += period * 2
    d.rectangle([x0, y0, x1, y1], outline=bg, width=0)

def fake_qr(d, xy, size, col, seed=7):
    rng = random.Random(seed)
    n = 13
    cell = size // n
    for i in range(n):
        for j in range(n):
            if rng.random() < 0.45:
                d.rectangle([xy[0] + i * cell, xy[1] + j * cell,
                             xy[0] + i * cell + cell - 2, xy[1] + j * cell + cell - 2], fill=col)


def make(w, h, wide=False):
    img = Image.new("RGB", (w, h), BG)
    grid(ImageDraw.Draw(img), w, h, max(28, int(w * 0.017)), (14, 18, 26))
    d = ImageDraw.Draw(img)

    m = int(w * 0.062)
    hero_w = int(h * 0.560) if wide else int(w * 0.66)
    hero = prep_hero(HERO, hero_w)

    if wide:
        hx = w - m - int(w * 0.055) - hero.width
        hy = int(h * 0.170)
        tx = m
    else:
        hx = (w - hero.width) // 2 + int(w * 0.005)
        hy = int(h * 0.045)
        tx = m
    hbot = hy + hero.height

    img = paste_glow(img, hero, (hx, hy), CYAN, radius=int(w * 0.42), strength=0.16)
    d = ImageDraw.Draw(img)

    # ---------------- header
    f_lab = font(F_MONO, int(w * 0.0105))
    f_word = font(F_MONO, int(w * 0.0122))
    text(d, (m, int(h * 0.026)), "STARISLE", f_word, INK, tracking=int(w * 0.0075))
    text_mix(d, (m + int(w * 0.128), int(h * 0.0265)), "星屿", f_lab, font(F_MED, int(w * 0.0135)), DIM, gap=int(w * 0.002))
    rule_y = int(h * 0.026) + int(int(w * 0.0135) * 1.85)
    text(d, (w - m, int(h * 0.026)), "KEY ART 01   —   BUILD 0.2   —   2026", f_lab, DIM,
         tracking=int(w * 0.0032), anchor="ra")
    d.line([m, rule_y, w - m, rule_y], fill=(38, 46, 60), width=2)
    d.line([m, rule_y, m + int(w * 0.155), rule_y], fill=CYAN, width=2)

    # ---------------- dimension annotations
    f_dim = font(F_MONO, int(w * 0.0102))
    dx0, dx1 = hx + int(hero.width * 0.11), hx + int(hero.width * 0.90)
    dy = hbot + int(h * 0.009)
    dimension(d, dx0, dx1, dy, "64 × 48 × 64   VOXELS", f_dim, (58, 148, 172))

    vy0, vy1 = hy + int(hero.height * 0.24), hy + int(hero.height * 0.86)
    vx = min(w - m - int(w * 0.030), hx + hero.width + int(w * 0.012))
    d.line([vx, vy0, vx, vy1], fill=(58, 148, 172), width=2)
    for y in (vy0, vy1):
        d.line([vx - int(w * 0.006), y, vx + int(w * 0.006), y], fill=(58, 148, 172), width=3)
    d.text((vx + int(w * 0.009), (vy0 + vy1) / 2), "30 VOX\nDRIFT", font=f_dim, fill=(58, 148, 172), anchor="lm")

    # ---------------- camp callout
    ccx, ccy = hx + int(hero.width * 0.53), hy + int(hero.height * 0.19)
    bx, by = min(w - m - int(w * 0.19), ccx + int(w * 0.10)), ccy - int(h * 0.045)
    d.line([ccx, ccy, bx, by + int(w * 0.004)], fill=(64, 84, 104), width=2)
    d.ellipse([ccx - 5, ccy - 5, ccx + 5, ccy + 5], outline=CYAN, width=2)
    f_call = font(F_MONO, int(w * 0.0092))
    f_callc = font(F_MED, int(w * 0.0118))
    label, sub = "营地 / CAMP", "O2 GENERATOR   R 8"
    bw = max(f_call.getlength(sub), mix_width(label, f_call, f_callc)) + int(w * 0.028)
    bh = int(w * 0.056)
    d.rectangle([bx, by - bh / 2, bx + bw, by + bh / 2], outline=(56, 74, 94), width=2)
    d.rectangle([bx, by - bh / 2, bx + int(w * 0.0032), by + bh / 2], fill=ORANGE)
    text_mix(d, (bx + int(w * 0.012), by - bh * 0.30), label, f_call, f_callc, INK, gap=int(w * 0.0015))
    d.text((bx + int(w * 0.012), by + bh * 0.06), sub, font=f_call, fill=CYAN)

    # ---------------- title block
    if wide:
        ty = int(h * 0.258)
        f_title = font(F_BLACK, int(w * 0.0600))
        f_en = font(F_MONO, int(w * 0.0112))
    else:
        ty = dy + int(h * 0.042)
        f_title = font(F_BLACK, int(w * 0.0980))
        f_en = font(F_MONO, int(w * 0.0185))

    tw_char = f_title.getlength("星")
    gap_char = int(w * (0.010 if wide else 0.018))
    d.text((tx, ty), "星", font=f_title, fill=INK)
    d.text((tx + tw_char + gap_char, ty), "屿", font=f_title, fill=INK)
    ink = f_title.getbbox("星")
    ey = ty + ink[3] + int(w * (0.008 if wide else 0.019))
    text(d, (tx + int(w * 0.002), ey), "S T A R I S L E", f_en, (150, 160, 176),
         tracking=int(w * (0.0034 if wide else 0.0055)), anchor="lt")

    f_tag = font(F_MED, int(w * (0.0120 if wide else 0.0172)))
    gy = ey + int(w * (0.028 if wide else 0.048))
    text_mix(d, (tx, gy), "在真空里，把一座漂浮的岛活下来。", f_tag, f_tag, (206, 214, 228))

    f_gen = font(F_MONO, int(w * (0.0068 if wide else 0.0096)))
    text(d, (tx, gy + int(w * (0.024 if wide else 0.040))), "VOXEL SURVIVAL   ·   SINGLE PLAYER   ·   TOUCH + C++",
         f_gen, (108, 122, 142), tracking=int(w * 0.0030), anchor="lt")

    # ---------------- spec sheet
    rows = [("ENGINE / 引擎", "自研 C++11 · GLES 3.0"),
            ("WORLD / 世界", "64×48×64 体素"),
            ("GRAVITY / 重力", "0.63 G"),
            ("TEMP / 温度", "-141 °C VACUUM"),
            ("O2 FIELD / 补氧", "8 格补氧半径"),
            ("SAVE / 存档", "160 KB 二进制")]
    if wide:
        sy = int(h * 0.556)
        tbl_w = int(w * 0.335)
        row_h = int(h * 0.0305)
        f_k = font(F_MONO, int(w * 0.0068))
        f_v = font(F_MONO, int(w * 0.0076))
        f_vc = font(F_MED, int(w * 0.0080))
        lead0 = int(w * 0.070)
    else:
        sy = gy + int(w * 0.082)
        tbl_w = int(w * 0.60)
        row_h = int(w * 0.0182)
        f_k = font(F_MONO, int(w * 0.0102))
        f_v = font(F_MONO, int(w * 0.0115))
        f_vc = font(F_MED, int(w * 0.0122))
        lead0 = int(w * 0.112)

    d.line([tx, sy - int(row_h * 0.45), tx + tbl_w, sy - int(row_h * 0.45)], fill=(44, 54, 68), width=2)
    for i, (k, v) in enumerate(rows):
        yy = sy + i * row_h
        d.text((tx, yy), k.split("/")[0].strip(), font=f_k, fill=DIM)
        kw = f_k.getlength(k.split("/")[0].strip())
        text_mix(d, (tx + kw + int(w * 0.006), yy), k.split("/")[1].strip(), f_k,
                 font(F_MED, int(w * (0.0072 if wide else 0.0105))), DIM2, gap=0)
        vw = mix_width(v, f_v, f_vc)
        text_mix(d, (tx + tbl_w - vw, yy), v, f_v, f_vc, INK, gap=int(w * 0.0012))
        dotted_leader(d, tx + lead0, tx + tbl_w - vw - int(w * 0.012), yy + int(row_h * 0.52), DIM2)

    # ---------------- wide: bottom spec band
    if wide:
        band_y = int(h * 0.752)
        band_h = int(h * 0.068)
        bw4 = int(w * 0.610)
        d.rectangle([tx, band_y, tx + bw4, band_y + band_h], outline=(44, 54, 68), width=2)
        cells = [("WORLD", "64 × 48 × 64"), ("DEPS", "ZERO"), ("SIZE", "950 KB"), ("ABI", "ARM64 / X86_64")]
        cw = bw4 // len(cells)
        f_ck = font(F_MONO, int(w * 0.0058))
        f_cv = font(F_MONO, int(w * 0.0084))
        for i, (k, v) in enumerate(cells):
            cx = tx + i * cw
            if i:
                d.line([cx, band_y, cx, band_y + band_h], fill=(44, 54, 68), width=2)
            d.text((cx + int(w * 0.012), band_y + int(band_h * 0.24)), k, font=f_ck, fill=(88, 140, 160))
            d.text((cx + int(w * 0.012), band_y + int(band_h * 0.48)), v, font=f_cv, fill=INK)

    # ---------------- hazard + footer
    fy = h - m - int(h * 0.030)
    strip_h = int(h * 0.0115)
    hazard(d, m, fy, w - m, fy + strip_h, ORANGE, BG)
    f_foot = font(F_MONO, int(w * 0.0092))
    if not wide:
        qs = int(w * 0.052)
        qx, qy = w - m - qs, fy - qs - int(h * 0.020)
        d.rectangle([qx - 10, qy - 10, qx + qs + 10, qy + qs + 10], outline=(46, 58, 74), width=2)
        fake_qr(d, (qx, qy), qs, (94, 112, 134))

    text_mix(d, (m, fy + int(h * 0.021)), "全 C++ 手写   ·   零第三方依赖   ·   ARM64 / X86_64   ·   950 KB",
             f_foot, font(F_MED, int(w * 0.0105)), DIM, gap=int(w * 0.0008))
    d.text((w - m, fy + int(h * 0.021)), "SIDELOAD / NO STORE", font=f_foot, fill=DIM, anchor="ra")

    # ---------------- finishing
    img = Image.fromarray(np.clip(np.asarray(img, dtype=np.float32) +
                                  (np.asarray(noise_layer(*img.size), dtype=np.float32) - 128) * 0.32, 0, 255).astype(np.uint8))
    img = Image.composite(Image.new("RGB", img.size, (2, 3, 5)), img, vignette(*img.size).point(lambda v: int(v * 0.8)))
    d = ImageDraw.Draw(img)
    corner_ticks(d, w, h, int(m * 0.55), int(w * 0.026), (92, 108, 130))
    return img

if __name__ == "__main__":
    out = os.path.join(ROOT, "poster")
    os.makedirs(out, exist_ok=True)
    make(2400, 3000, wide=False).save(os.path.join(out, "starisle_poster_4x5.png"))
    make(3200, 1800, wide=True).save(os.path.join(out, "starisle_poster_16x9.png"))
    print("posters written")
