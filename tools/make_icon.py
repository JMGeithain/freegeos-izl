#!/usr/bin/env python3
"""Programmsymbol fuer IZL unter FreeGEOS: kleines Programmfenster (blaue
Titelleiste) mit "IZL" und einem Knopf - so sieht ein IZL-Programm aus.
Erzeugt freegeos/izlicon.goh (64x40, 48x30, 32x20, 15x15; 4 Bit mit Maske)
und icon/vorschau.png.
Johannes Moeller 2026, Apache 2.0"""
import os

here = os.path.dirname(os.path.abspath(__file__))
root = os.path.dirname(here)
T = -1
BLACK, BLUE, DGRAY, LGRAY, RED, WHITE, YELLOW, LBLUE = 0, 1, 8, 7, 4, 15, 14, 9
GEOS = [(0,0,0),(0,0,170),(0,170,0),(0,170,170),(170,0,0),(170,0,170),(170,85,0),
        (170,170,170),(85,85,85),(85,85,255),(85,255,85),(85,255,255),(255,85,85),
        (255,85,255),(255,255,85),(255,255,255)]

FONT = {  # 3x5
    'I': ['###', '.#.', '.#.', '.#.', '###'],
    'Z': ['###', '..#', '.#.', '#..', '###'],
    'L': ['#..', '#..', '#..', '#..', '###'],
}


def rect(img, x0, y0, w, h, c):
    for y in range(y0, y0 + h):
        for x in range(x0, x0 + w):
            if 0 <= y < len(img) and 0 <= x < len(img[0]):
                img[y][x] = c


def text(img, x0, y0, s, sc, c):
    for i, ch in enumerate(s):
        for y, row in enumerate(FONT[ch]):
            for x, p in enumerate(row):
                if p == '#':
                    rect(img, x0 + i * 4 * sc + x * sc, y0 + y * sc, sc, sc, c)


def icon(W, H, ww, wh, title, sc, btn):
    img = [[T] * W for _ in range(H)]
    x0, y0 = (W - ww) // 2, (H - wh) // 2
    rect(img, x0 + 1, y0 + 1, ww, wh, DGRAY)          # Schatten
    rect(img, x0, y0, ww, wh, BLACK)
    rect(img, x0 + 1, y0 + 1, ww - 2, wh - 2, WHITE)
    rect(img, x0 + 1, y0 + 1, ww - 2, title, BLUE)    # Titelleiste
    tw = 11 * sc
    th = 5 * sc
    inner_h = wh - 2 - title - (btn[1] + 2 if btn else 0)
    ty = y0 + 1 + title + max(1, (inner_h - th) // 2)
    text(img, x0 + (ww - tw) // 2, ty, 'IZL', sc, RED)
    if btn:
        bw, bh = btn
        bx, by = x0 + (ww - bw) // 2, y0 + wh - bh - 3
        rect(img, bx, by, bw, bh, BLACK)
        rect(img, bx + 1, by + 1, bw - 2, bh - 2, LGRAY)
    return img


def bitmap(img):
    W = len(img[0])
    out = []
    for row in img:
        for x in range(0, W, 8):
            b = 0
            for k in range(8):
                if x + k < W and row[x + k] != T:
                    b |= 0x80 >> k
            out.append(b)
        for x in range(0, W, 2):
            a = max(row[x], 0)
            b = max(row[x + 1], 0) if x + 1 < W else 0
            out.append((a << 4) | b)
    return out


def fmt(d):
    return ',\n'.join('\t\t' + ', '.join('0x%02x' % v for v in d[i:i + 16])
                      for i in range(0, len(d), 16))


def moniker(name, size, style, img):
    W, H = len(img[0]), len(img)
    d = bitmap(img)
    return ('@visMoniker %s = {\n    size = %s;\n    style = %s;\n    aspectRatio = normal;\n'
            '    color = color4;\n    cachedSize = %d, %d;\n    gstring {\n'
            '\tGSDrawBitmapAtCP(%d),\n\tBitmap(%d, %d, BMC_UNCOMPACTED, (BMF_4BIT | BMT_MASK)),\n%s,\n'
            '\tGSEndString()\n    }\n}\n\n') % (name, size, style, W, H, len(d) + 6, W, H, fmt(d))


icons = [
    ('IzlLargeIconMoniker', 'large', 'icon', icon(64, 40, 44, 36, 5, 3, (16, 5))),
    ('IzlSmallIconMoniker', 'standard', 'icon', icon(48, 30, 34, 28, 4, 2, (12, 4))),
    ('IzlTinyIconMoniker', 'tiny', 'icon', icon(32, 20, 26, 19, 3, 2, None)),
    ('IzlMiniIconMoniker', 'tiny', 'tool', icon(15, 15, 15, 14, 2, 1, None)),
]
with open(os.path.join(root, 'freegeos', 'izlicon.goh'), 'w') as f:
    f.write('/* Erzeugt von tools/make_icon.py - Programmsymbol IZL */\n\n')
    for n, s, st, img in icons:
        f.write(moniker(n, s, st, img))
try:
    from PIL import Image
    big = icons[0][3]
    im = Image.new('RGB', (64 * 4, 40 * 4), (255, 255, 255))
    for y, row in enumerate(big):
        for x, c in enumerate(row):
            if c != T:
                for dy in range(4):
                    for dx in range(4):
                        im.putpixel((x * 4 + dx, y * 4 + dy), GEOS[c])
    os.makedirs(os.path.join(root, 'icon'), exist_ok=True)
    im.save(os.path.join(root, 'icon', 'vorschau.png'))
except ImportError:
    pass
