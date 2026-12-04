"""Generira A8 (samo alfa) slike vlastite GHOST maskote za LVGL 9.
Zaslon ih boja sam (image_recolor), pa ista slika moze biti plava ili crvena.
Pokretanje: python3 make_ghost.py ../../firmware/main/ghost_img.c"""
import math, sys
from PIL import Image, ImageDraw, ImageFilter, ImageChops

SS = 4                      # supersampling
BW, BH = 250, 280           # platno tijela (s mjestom za sjaj)
CX, CY = BW // 2, 128       # sredina glave


def body_mask(frame):
    W, H = BW * SS, BH * SS
    m = Image.new('L', (W, H), 0)
    d = ImageDraw.Draw(m)
    s = lambda v: int(v * SS)
    R = 74
    # glava
    d.ellipse([s(CX - R), s(CY - R), s(CX + R), s(CY + R)], fill=255)
    # tijelo
    d.rectangle([s(CX - R), s(CY), s(CX + R), s(CY + 92)], fill=255)
    # valoviti donji rub: 4 polukruga, kod "lepršanja" pomaknuti gore/dolje
    for i, x in enumerate([-55.5, -18.5, 18.5, 55.5]):
        dy = 0
        if frame == 1:
            dy = 7 if i % 2 == 0 else -5
        r = 18.5
        d.ellipse([s(CX + x - r), s(CY + 92 - r + dy), s(CX + x + r), s(CY + 92 + r + dy)], fill=255)
    def capsule(x0, y0, x1, y1, r):
        d.line([s(x0), s(y0), s(x1), s(y1)], fill=255, width=s(2 * r))
        for (x, y) in ((x0, y0), (x1, y1)):
            d.ellipse([s(x - r), s(y - r), s(x + r), s(y + r)], fill=255)

    # ruke: kratke zaobljene, kod srece podignute
    for sgn in (-1, 1):
        bx = CX + sgn * (R - 14)
        if frame == 2:
            capsule(bx, CY + 24, bx + sgn * 40, CY - 18, 12)
        else:
            capsule(bx, CY + 26, bx + sgn * 34, CY + 46, 12)

    # plamicak na vrhu glave (nas znak): kap nagnuta udesno
    import math as _m
    pts = []
    for i in range(0, 61):
        t = i / 60 * 2 * _m.pi
        x = 15 * _m.sin(t) * (_m.sin(t / 2) ** 1.6)
        y = -30 * _m.cos(t)
        a = _m.radians(24)
        xr = x * _m.cos(a) - y * _m.sin(a)
        yr = x * _m.sin(a) + y * _m.cos(a)
        pts.append((s(CX + 22 + xr), s(CY - R + 2 + yr)))
    d.polygon(pts, fill=255)
    return m


def layers(frame):
    big = body_mask(frame)
    # obrub: prosiri - suzi
    o = int(3.2 * SS)
    dil = big.filter(ImageFilter.MaxFilter(2 * o + 1))
    ero = big.filter(ImageFilter.MinFilter(2 * o + 1))
    line = ImageChops.subtract(dil, ero)
    fill = ero
    small = lambda im: im.resize((BW, BH), Image.LANCZOS)
    line_s, fill_s = small(line), small(fill)
    # sjaj: zamucen obrub, dva sloja (siroki + uski)
    g1 = line_s.filter(ImageFilter.GaussianBlur(11))
    g2 = line_s.filter(ImageFilter.GaussianBlur(4))
    glow = Image.eval(ImageChops.add(Image.eval(g1, lambda v: min(255, v * 2.2)),
                                     Image.eval(g2, lambda v: min(255, v * 1.6))), lambda v: v)
    return fill_s, glow, line_s


FW, FH = 140, 92            # platno lica
FX, FY = FW // 2, 40        # oci na ovoj visini


def face(kind):
    W, H = FW * SS, FH * SS
    m = Image.new('L', (W, H), 0)
    d = ImageDraw.Draw(m)
    s = lambda v: int(round(v * SS))
    ex = 27
    lw = s(5)

    def oval(cx, cy, w, h):
        d.ellipse([s(cx - w), s(cy - h), s(cx + w), s(cy + h)], fill=255)

    def arc(cx, cy, w, h, a0, a1, width=5):
        d.arc([s(cx - w), s(cy - h), s(cx + w), s(cy + h)], a0, a1, fill=255, width=s(width))

    def star(cx, cy, r):
        pts = []
        for i in range(10):
            a = -math.pi / 2 + i * math.pi / 5
            rr = r if i % 2 == 0 else r * 0.45
            pts.append((s(cx + rr * math.cos(a)), s(cy + rr * math.sin(a))))
        d.polygon(pts, fill=255)

    mouth_y = 74
    if kind in ('normal', 'wink', 'blink'):
        if kind == 'blink':
            for sx in (-1, 1):
                d.line([s(FX + sx * ex - 10), s(FY), s(FX + sx * ex + 10), s(FY)], fill=255, width=lw)
        else:
            oval(FX - ex, FY, 9, 13)
            if kind == 'wink':
                arc(FX + ex, FY + 6, 11, 9, 200, 340)
            else:
                oval(FX + ex, FY, 9, 13)
        arc(FX, mouth_y - 12, 13, 10, 20, 160)
    elif kind == 'happy':
        for sx in (-1, 1):
            arc(FX + sx * ex, FY + 6, 11, 10, 200, 340)
        d.chord([s(FX - 14), s(mouth_y - 16), s(FX + 14), s(mouth_y + 8)], 0, 180, fill=255)
    elif kind == 'star':
        star(FX - ex, FY, 15)
        star(FX + ex, FY, 15)
        d.chord([s(FX - 16), s(mouth_y - 18), s(FX + 16), s(mouth_y + 10)], 0, 180, fill=255)
    elif kind == 'angry':
        oval(FX - ex, FY + 4, 9, 11)
        oval(FX + ex, FY + 4, 9, 11)
        # obrve: kose prema sredini, rezu vrh oka
        for sx in (-1, 1):
            x0, x1 = FX + sx * (ex + 16), FX + sx * (ex - 14)
            d.polygon([(s(x0), s(FY - 16)), (s(x1), s(FY - 4)), (s(x1), s(FY - 18)), (s(x0), s(FY - 26))], fill=0)
            d.line([s(x0), s(FY - 18), s(x1), s(FY - 6)], fill=255, width=s(6))
        arc(FX, mouth_y + 4, 13, 9, 200, 340)
    elif kind in ('cold', 'hot'):
        oval(FX - ex, FY + 2, 9, 12)
        oval(FX + ex, FY + 2, 9, 12)
        for sx in (-1, 1):   # zabrinute obrve
            x0, x1 = FX + sx * (ex - 12), FX + sx * (ex + 12)
            d.line([s(x0), s(FY - 18), s(x1), s(FY - 12)], fill=255, width=s(4))
        if kind == 'cold':   # cvokotanje: valovita usta
            pts = [(s(FX - 16 + i * 4), s(mouth_y - 4 + (3 if i % 2 else -3))) for i in range(9)]
            d.line(pts, fill=255, width=s(4), joint='curve')
        else:
            oval(FX, mouth_y - 4, 8, 9)
    elif kind == 'sleep':
        for sx in (-1, 1):
            arc(FX + sx * ex, FY - 4, 11, 9, 20, 160)
        d.line([s(FX - 8), s(mouth_y - 6), s(FX + 8), s(mouth_y - 6)], fill=255, width=s(4))
    return m.resize((FW, FH), Image.LANCZOS)


def blush():
    W, H = FW * SS, 24 * SS
    m = Image.new('L', (W, H), 0)
    d = ImageDraw.Draw(m)
    s = lambda v: int(round(v * SS))
    for sx in (-1, 1):
        cx = FX + sx * 44
        for k in range(3):
            x = cx - 8 + k * 7
            d.line([s(x + 3), s(6), s(x - 3), s(18)], fill=255, width=s(3))
    return m.resize((FW, 24), Image.LANCZOS)


def c_array(name, im):
    w, h = im.size
    data = im.tobytes()
    out = [f'static const uint8_t {name}_map[] = {{']
    for i in range(0, len(data), 24):
        out.append('  ' + ','.join(str(b) for b in data[i:i + 24]) + ',')
    out.append('};')
    out.append(f'''const lv_image_dsc_t {name} = {{
  .header = {{ .magic = LV_IMAGE_HEADER_MAGIC, .cf = LV_COLOR_FORMAT_A8, .flags = 0,
              .w = {w}, .h = {h}, .stride = {w}, .reserved_2 = 0 }},
  .data_size = sizeof({name}_map),
  .data = {name}_map,
}};''')
    return '\n'.join(out)


FACES = ['normal', 'blink', 'wink', 'happy', 'star', 'angry', 'cold', 'hot', 'sleep']

if __name__ == '__main__':
    parts = ['/* Generirano s tools/ghost/make_ghost.py - ne mijenjati rucno. */',
             '#include "lvgl.h"', '']
    previews = []
    for f in range(3):
        fill, glow, line = layers(f)
        parts += [c_array(f'ghost_fill{f}', fill), c_array(f'ghost_glow{f}', glow), c_array(f'ghost_line{f}', line)]
        previews.append((fill, glow, line))
    for k in FACES:
        parts.append(c_array(f'ghost_face_{k}', face(k)))
    parts.append(c_array('ghost_blush', blush()))
    open(sys.argv[1], 'w').write('\n\n'.join(parts) + '\n')

    # pregled (PNG) za provjeru
    if len(sys.argv) > 2:
        prev = Image.new('RGB', (BW * 3 + FW * 3, max(BH, FH * 3)), (0, 0, 0))
        for i, (fill, glow, line) in enumerate(previews):
            base = Image.new('RGB', (BW, BH), (0, 0, 0))
            base.paste((46, 123, 255), (0, 0), glow)
            base.paste((0, 0, 0), (0, 0), fill)
            base.paste((150, 195, 255), (0, 0), line)
            fc = face(FACES[i * 3])
            base.paste((255, 255, 255), (CX - FX, CY - 22 - FY + 30), fc)
            prev.paste(base, (i * BW, 0))
        for j, k in enumerate(FACES):
            prev.paste((255, 255, 255), (BW * 3 + (j % 3) * FW, (j // 3) * FH), face(k))
        prev.save(sys.argv[2])
