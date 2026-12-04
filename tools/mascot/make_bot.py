"""Generira slike robot-maskote (TURBO) za LVGL 9.

 - bot_body: puna boja + prozirnost (RGB565A8): sjajna biserna glava, usi, crni vizir
 - bot_rim:  A8 obrub vizira (zaslon ga boja: plavo / crveno / ledeno ...)
 - bot_eye_*: A8 oci s mekim sjajem (zaslon ih boja)
 - bot_tip:  A8 svjetleci vrh antene
 - bot_shadow: A8 meka sjena ispod

Pokretanje: python3 make_bot.py ../../firmware/main/bot_img.c [preview.png]
"""
import math
import sys

import numpy as np
from PIL import Image, ImageDraw, ImageFilter

SS = 4

# ---- geometrija (mora odgovarati ui_ghost.c) ----
BW, BH = 236, 196          # platno tijela
HCX, HCY = 118, 104        # sredina glave
HA, HB = 96, 80            # poluosi glave
HN = 3.0                   # "kvadratnost" glave (superelipsa)
VW, VH = 150, 66           # vizir
VCY = HCY + 4              # sredina vizira
EYE_W, EYE_H = 64, 76      # platno jednog oka
EYE_DX = 33                # razmak oka od sredine
TIP = 34                   # platno vrha antene
SHW, SHH = 190, 40         # sjena


def superellipse_field(w, h, cx, cy, a, b, n):
    y, x = np.mgrid[0:h, 0:w].astype(np.float64)
    u = np.abs((x - cx) / a)
    v = np.abs((y - cy) / b)
    return 1.0 - (u ** n + v ** n), x, y


def smooth_mask(field, px):
    # field > 0 unutra; meki rub ~1 px
    return np.clip(field * px + 0.5, 0, 1)


def body():
    W, H = BW * SS, BH * SS
    col = np.zeros((H, W, 3))
    alpha = np.zeros((H, W))

    def over(c, a):
        nonlocal col, alpha
        a = a[..., None]
        col = c * a + col * (1 - a)
        alpha[:] = np.maximum(alpha, a[..., 0])

    # --- usi (iza glave) ---
    for sgn in (-1, 1):
        ex, ey, er = HCX + sgn * (HA + 2), HCY + 6, 15
        f, x, y = superellipse_field(W, H, ex * SS, ey * SS, er * SS, er * 1.15 * SS, 2.0)
        m = smooth_mask(f, er * SS * 0.5)
        shade = 0.72 + 0.28 * np.clip(1 - ((y / SS - (ey - 6)) / 22), 0, 1)
        c = np.stack([150 * shade, 156 * shade, 168 * shade], -1)
        over(c, m)
        # unutarnji disk
        f2, _, _ = superellipse_field(W, H, (ex + sgn * 3) * SS, ey * SS, 8 * SS, 9 * SS, 2.0)
        m2 = smooth_mask(f2, 8 * SS * 0.5)
        over(np.stack([200 * shade, 205 * shade, 214 * shade], -1), m2)

    # --- glava ---
    f, x, y = superellipse_field(W, H, HCX * SS, HCY * SS, HA * SS, HB * SS, HN)
    m = smooth_mask(f, HA * SS * 0.25)
    d = np.clip(f, 0, 1)
    z = d ** 0.45                                   # kupola
    gy, gx = np.gradient(z)
    nx, ny = -gx * HA * SS * 0.55, -gy * HB * SS * 0.55
    nz = np.ones_like(nx)
    ln = np.sqrt(nx ** 2 + ny ** 2 + nz ** 2)
    nx, ny, nz = nx / ln, ny / ln, nz / ln
    L = np.array([-0.45, -0.70, 0.55])
    L = L / np.linalg.norm(L)
    lam = np.clip(nx * L[0] + ny * L[1] + nz * L[2], 0, 1)
    # odsjaj
    Hh = L + np.array([0, 0, 1.0])
    Hh = Hh / np.linalg.norm(Hh)
    spec = np.clip(nx * Hh[0] + ny * Hh[1] + nz * Hh[2], 0, 1) ** 40
    yy = (y / SS - (HCY - HB)) / (2 * HB)          # 0 vrh .. 1 dno
    ao = 1.0 - 0.22 * np.clip(yy - 0.55, 0, 1) / 0.45
    base = np.array([238, 240, 245], dtype=np.float64)
    shadow = np.array([150, 158, 176], dtype=np.float64)
    k = (0.30 + 0.70 * lam) * ao
    c = shadow * (1 - k[..., None]) + base * k[..., None]
    c = c + spec[..., None] * 60
    # hladni odbljesak plavog vizira/okoline na donjem rubu
    rim = np.clip(1 - d * 14, 0, 1) * np.clip(yy - 0.5, 0, 1) * 2
    c = c * (1 - 0.35 * rim[..., None]) + np.array([120, 160, 235]) * 0.35 * rim[..., None]
    over(np.clip(c, 0, 255), m)

    # --- lezaj antene na vrhu ---
    f, x, y = superellipse_field(W, H, HCX * SS, (HCY - HB + 3) * SS, 13 * SS, 6 * SS, 2.0)
    mm = smooth_mask(f, 6 * SS * 0.5)
    shade = 0.75 + 0.25 * np.clip(1 - (y / SS - (HCY - HB - 3)) / 10, 0, 1)
    over(np.stack([175 * shade, 180 * shade, 192 * shade], -1), mm)

    # --- udubljenje oko vizira (tamni obrub) ---
    def stadium(w, h, cx, cy, grow=0.0):
        r = h / 2 + grow
        y, x = np.mgrid[0:H, 0:W].astype(np.float64)
        dx = np.maximum(np.abs(x - cx * SS) - (w / 2 - h / 2) * SS, 0)
        dy = np.abs(y - cy * SS)
        dist = np.sqrt(dx ** 2 + dy ** 2) - r * SS
        return dist, x, y
    dist, x, y = stadium(VW, VH, HCX, VCY, 5)
    over(np.full((H, W, 3), 178.0) * np.array([0.92, 0.94, 1.0]), np.clip(-dist / SS + 0.5, 0, 1))
    # --- vizir ---
    dist, x, y = stadium(VW, VH, HCX, VCY, 0)
    vm = np.clip(-dist / SS + 0.5, 0, 1)
    t = np.clip((y / SS - (VCY - VH / 2)) / VH, 0, 1)
    vc = np.stack([22 - 14 * t, 25 - 15 * t, 34 - 20 * t], -1)
    # unutarnja sjena uz rub
    inner = np.clip(1 + dist / SS / 8, 0, 1)
    vc = vc * (1 - 0.6 * inner[..., None])
    over(vc, vm)
    # odsjaj na vizirupt: kosa traka gore lijevo
    hl = Image.new('L', (W, H), 0)
    dd = ImageDraw.Draw(hl)
    x0, y0 = (HCX - VW / 2 + 20) * SS, (VCY - VH / 2 + 9) * SS
    dd.rounded_rectangle([x0, y0, x0 + 58 * SS, y0 + 5 * SS], radius=3 * SS, fill=120)
    dd.ellipse([x0 + 64 * SS, y0, x0 + 69 * SS, y0 + 5 * SS], fill=90)
    hl = np.asarray(hl.filter(ImageFilter.GaussianBlur(SS * 0.8)), dtype=np.float64) / 255.0 * vm
    col = col * (1 - hl[..., None]) + np.array([90, 98, 116]) * hl[..., None]

    img = Image.fromarray(np.clip(col, 0, 255).astype(np.uint8), 'RGB').resize((BW, BH), Image.LANCZOS)
    a = Image.fromarray((alpha * 255).astype(np.uint8), 'L').resize((BW, BH), Image.LANCZOS)
    return img, a


def rim():
    W, H = BW * SS, BH * SS
    y, x = np.mgrid[0:H, 0:W].astype(np.float64)
    dx = np.maximum(np.abs(x - HCX * SS) - (VW / 2 - VH / 2) * SS, 0)
    dy = np.abs(y - VCY * SS)
    dist = (np.sqrt(dx ** 2 + dy ** 2) - (VH / 2) * SS) / SS
    line = np.clip(1.6 - np.abs(dist - 1.2), 0, 1)
    glow = np.exp(-((dist + 1.0) / 4.5) ** 2) * (dist < 0) * 0.35
    a = np.clip(line + glow, 0, 1)
    return Image.fromarray((a * 255).astype(np.uint8), 'L').resize((BW, BH), Image.LANCZOS)


def glowify(m, r=5, k=0.55):
    g = m.filter(ImageFilter.GaussianBlur(r * SS))
    a = np.asarray(m, dtype=np.float64) / 255
    b = np.asarray(g, dtype=np.float64) / 255 * k
    return Image.fromarray((np.clip(a + b * (1 - a), 0, 1) * 255).astype(np.uint8), 'L')


def eye(kind, side=0):
    W, H = EYE_W * SS, EYE_H * SS
    m = Image.new('L', (W, H), 0)
    d = ImageDraw.Draw(m)
    cx, cy = W / 2, H / 2
    s = lambda v: v * SS

    def pill(w, h, dy=0):
        d.rounded_rectangle([cx - s(w / 2), cy - s(h / 2) + s(dy), cx + s(w / 2), cy + s(h / 2) + s(dy)],
                            radius=s(min(w, h) / 2), fill=255)

    def arc(w, h, up=True, width=6, dy=0):
        bb = [cx - s(w / 2), cy - s(h / 2) + s(dy), cx + s(w / 2), cy + s(h / 2) + s(dy)]
        d.arc(bb, 200 if up else 20, 340 if up else 160, fill=255, width=int(s(width)))
        # zaobljeni krajevi
        for ang in ((200, 340) if up else (20, 160)):
            a = math.radians(ang)
            px = cx + s(w / 2) * math.cos(a) - 0
            py = cy + s(dy) + s(h / 2) * math.sin(a)
            # tocka na elipsi umanjena za pola debljine
            px = cx + (s(w / 2) - s(width / 2)) * math.cos(a)
            py = cy + s(dy) + (s(h / 2) - s(width / 2)) * math.sin(a)
            d.ellipse([px - s(width / 2), py - s(width / 2), px + s(width / 2), py + s(width / 2)], fill=255)

    if kind == 'pill':
        pill(20, 34)
    elif kind == 'small':
        pill(14, 22)
    elif kind == 'blink':
        pill(24, 6)
    elif kind == 'happy':
        arc(28, 26, up=True, width=7, dy=6)
    elif kind == 'sleep':
        arc(26, 16, up=False, width=5, dy=-4)
    elif kind == 'half':      # umorno/vruce: gornja polovica odrezana
        pill(20, 30, dy=4)
        d.rectangle([0, 0, W, cy - s(1)], fill=0)
    elif kind == 'angry':     # kosa ljutita oka: pill + rez gore koso
        pill(20, 30, dy=3)
        sg = 1 if side == 0 else -1
        pts = [(cx - s(18), cy - s(4) - s(8) * sg), (cx + s(18), cy - s(4) + s(8) * sg), (cx + s(18), 0), (cx - s(18), 0)]
        d.polygon(pts, fill=0)
    elif kind == 'heart':
        r = 7.5
        d.ellipse([cx - s(2 * r), cy - s(r + 3), cx, cy + s(r - 3)], fill=255)
        d.ellipse([cx, cy - s(r + 3), cx + s(2 * r), cy + s(r - 3)], fill=255)
        d.polygon([(cx - s(2 * r) + s(0.6), cy + s(1)), (cx + s(2 * r) - s(0.6), cy + s(1)), (cx, cy + s(17))], fill=255)
    elif kind == 'star':
        pts = []
        for i in range(10):
            rr = 16 if i % 2 == 0 else 6.5
            a = -math.pi / 2 + i * math.pi / 5
            pts.append((cx + s(rr) * math.cos(a), cy + s(rr) * math.sin(a) + s(2)))
        d.polygon(pts, fill=255)
    m = glowify(m, 4.5, 0.6)
    return m.resize((EYE_W, EYE_H), Image.LANCZOS)


def tip():
    W = TIP * SS
    m = Image.new('L', (W, W), 0)
    d = ImageDraw.Draw(m)
    c = W / 2
    d.ellipse([c - 8 * SS, c - 8 * SS, c + 8 * SS, c + 8 * SS], fill=255)
    m = glowify(m, 4, 0.75)
    return m.resize((TIP, TIP), Image.LANCZOS)


def tip_hl():
    W = TIP * SS
    m = Image.new('L', (W, W), 0)
    d = ImageDraw.Draw(m)
    c = W / 2
    d.ellipse([c - 5 * SS, c - 6 * SS, c - 1 * SS, c - 2 * SS], fill=200)
    return m.filter(ImageFilter.GaussianBlur(SS)).resize((TIP, TIP), Image.LANCZOS)


def shadow():
    W, H = SHW * SS, SHH * SS
    m = Image.new('L', (W, H), 0)
    d = ImageDraw.Draw(m)
    d.ellipse([W * 0.18, H * 0.32, W * 0.82, H * 0.68], fill=255)
    m = m.filter(ImageFilter.GaussianBlur(5 * SS))
    return m.resize((SHW, SHH), Image.LANCZOS)


def c_a8(name, im):
    w, h = im.size
    data = im.tobytes()
    rows = []
    for i in range(0, len(data), 24):
        rows.append('  ' + ','.join(str(b) for b in data[i:i + 24]) + ',')
    return (f'static const uint8_t {name}_map[] = {{\n' + '\n'.join(rows) + '\n};\n'
            f'const lv_image_dsc_t {name} = {{\n'
            f'  .header = {{ .magic = LV_IMAGE_HEADER_MAGIC, .cf = LV_COLOR_FORMAT_A8, .flags = 0,\n'
            f'              .w = {w}, .h = {h}, .stride = {w} }},\n'
            f'  .data_size = sizeof({name}_map),\n  .data = {name}_map,\n}};\n\n')


def c_rgb565a8(name, rgb, a):
    w, h = rgb.size
    px = np.asarray(rgb, dtype=np.uint16)
    v = ((px[..., 0] >> 3) << 11) | ((px[..., 1] >> 2) << 5) | (px[..., 2] >> 3)
    b = v.astype('<u2').tobytes() + a.tobytes()
    rows = []
    for i in range(0, len(b), 24):
        rows.append('  ' + ','.join(str(x) for x in b[i:i + 24]) + ',')
    return (f'static const uint8_t {name}_map[] = {{\n' + '\n'.join(rows) + '\n};\n'
            f'const lv_image_dsc_t {name} = {{\n'
            f'  .header = {{ .magic = LV_IMAGE_HEADER_MAGIC, .cf = LV_COLOR_FORMAT_RGB565A8, .flags = 0,\n'
            f'              .w = {w}, .h = {h}, .stride = {w * 2} }},\n'
            f'  .data_size = sizeof({name}_map),\n  .data = {name}_map,\n}};\n\n')


EYES = ['pill', 'small', 'blink', 'happy', 'sleep', 'half', 'heart', 'star']


def main():
    out = sys.argv[1]
    rgb, a = body()
    parts = ['/* Generirano s tools/mascot/make_bot.py - ne mijenjati rucno. */\n\n#include "lvgl.h"\n\n']
    parts.append(c_rgb565a8('bot_body', rgb, a))
    parts.append(c_a8('bot_rim', rim()))
    for k in EYES:
        parts.append(c_a8(f'bot_eye_{k}', eye(k)))
    parts.append(c_a8('bot_eye_angry_l', eye('angry', 0)))
    parts.append(c_a8('bot_eye_angry_r', eye('angry', 1)))
    parts.append(c_a8('bot_tip', tip()))
    parts.append(c_a8('bot_tip_hl', tip_hl()))
    parts.append(c_a8('bot_shadow', shadow()))
    open(out, 'w').write(''.join(parts))

    if len(sys.argv) > 2:      # brzi pregled (bez zaslona)
        S = 466
        can = Image.new('RGB', (S, S), (0, 0, 0))
        ox, oy = S // 2 - HCX, S // 2 - HCY + 10

        def paste_a8(im, x, y, color):
            can.paste(Image.new('RGB', im.size, color), (x, y), im)
        paste_a8(shadow(), S // 2 - SHW // 2, oy + HCY + HB + 14, (40, 46, 60))
        can.paste(rgb, (ox, oy), a)
        paste_a8(rim(), ox, oy, (46, 123, 255))
        for i, sx in enumerate((-EYE_DX, EYE_DX)):
            paste_a8(eye('pill'), ox + HCX + sx - EYE_W // 2, oy + VCY - EYE_H // 2, (140, 200, 255))
        d = ImageDraw.Draw(can)
        top = (ox + HCX, oy + HCY - HB - 2)
        d.line([top, (top[0] + 6, top[1] - 40)], fill=(170, 176, 190), width=4)
        paste_a8(tip(), top[0] + 6 - TIP // 2, top[1] - 40 - TIP // 2, (255, 45, 45))
        can.save(sys.argv[2])


if __name__ == '__main__':
    main()
