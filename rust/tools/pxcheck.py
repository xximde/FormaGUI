#!/usr/bin/env python3
"""Разбор BMP-снимка экрана: доказательство, что SDK рисует содержимое.

Только stdlib. Опции:
  pxcheck.py shot.bmp [crop=x0,y0,x1,y1] [tol=14] [name=RRGGBB ...]

Без crop опорные цвета ищутся на всем экране; с crop печатается сводка по
клиентской области (доля чёрных пикселей, число distinct-цветов, совпадения).
"""
import struct
import sys


def load_bmp(path):
    with open(path, 'rb') as f:
        data = f.read()
    if data[:2] != b'BM':
        sys.exit('not a BMP: %s' % path)
    off = struct.unpack_from('<I', data, 10)[0]
    hsz = struct.unpack_from('<I', data, 14)[0]
    w = struct.unpack_from('<i', data, 18)[0]
    h = struct.unpack_from('<i', data, 22)[0]
    bpp = struct.unpack_from('<H', data, 28)[0]
    comp = struct.unpack_from('<I', data, 30)[0]
    if hsz < 40:
        sys.exit('unsupported header size %d' % hsz)
    if comp != 0:
        sys.exit('compression %d unsupported (BI_RGB only)' % comp)
    if bpp not in (24, 32):
        sys.exit('bpp %d unsupported' % bpp)
    topdown = h < 0
    h = abs(h)
    stride = ((w * bpp + 31) // 32) * 4
    return data, off, w, h, bpp, stride, topdown


def main():
    path = sys.argv[1]
    crop = None
    tol = 14
    refs = []
    for arg in sys.argv[2:]:
        k, v = arg.split('=')
        if k == 'crop':
            crop = tuple(int(t) for t in v.split(','))
        elif k == 'tol':
            tol = int(v)
        else:
            n = int(v, 16)
            refs.append((k, ((n >> 16) & 255, (n >> 8) & 255, n & 255)))
    if not refs:
        refs = [('root', (24, 26, 34)), ('button', (40, 120, 255)), ('fill', (80, 220, 130)),
                ('text', (235, 238, 245))]

    data, off, w, h, bpp, stride, topdown = load_bmp(path)
    x0, y0, x1, y1 = crop if crop else (0, 0, w - 1, h - 1)
    print('image %dx%d bpp=%d  crop=(%d,%d)-(%d,%d) %dx%d  tol=%d' %
          (w, h, bpp, x0, y0, x1, y1, x1 - x0 + 1, y1 - y0 + 1, tol))

    hits = {n: [] for n, _ in refs}
    black = total = 0
    palette = {}
    for y in range(y0, y1 + 1):
        rowbase = off + (y if topdown else h - 1 - y) * stride
        for x in range(x0, x1 + 1):
            i = rowbase + x * (bpp // 8)
            b, g, r = data[i], data[i + 1], data[i + 2]
            total += 1
            palette[(r, g, b)] = palette.get((r, g, b), 0) + 1
            if r < 6 and g < 6 and b < 6:
                black += 1
            for name, (tr, tg, tb) in refs:
                if abs(r - tr) <= tol and abs(g - tg) <= tol and abs(b - tb) <= tol:
                    hits[name].append((x, y))

    for name, pts in hits.items():
        if pts:
            mnx = min(p[0] for p in pts); mxx = max(p[0] for p in pts)
            mny = min(p[1] for p in pts); mxy = max(p[1] for p in pts)
            print('%-7s px=%-7d box=(%d,%d)-(%d,%d) %dx%d' % (name, len(pts), mnx, mny, mxx, mxy,
                                                              mxx - mnx + 1, mxy - mny + 1))
        else:
            print('%-7s px=0' % name)

    top = sorted(palette.items(), key=lambda kv: -kv[1])[:6]
    print('black=%d/%d (%.2f%%)  distinct_colors=%d  top=%s' %
          (black, total, 100.0 * black / total, len(palette),
           ', '.join('#%02x%02x%02x:%d' % (c[0], c[1], c[2], n) for c, n in top)))


if __name__ == '__main__':
    main()
