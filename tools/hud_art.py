#!/usr/bin/env python3
"""Soulbringer Modern: the extended HUD's art as PNGs, for making an HD (upscaled) version.

  python tools/hud_art.py export <hud folder> <out folder>
      Reads the shipped art (tpage_wide_A.b16, tpage_wide_B.b16, tpage77_wide.b16 from
      dist/hud/ or the game's SoulbringerModern\\hud\\) and writes
        wide_bar.png    1024 x 80   the whole bar (transparent where the game shows the world)
        wide_fills.png   265 x 30   the gauge fills: rows 0-14 health (red), 15-29 mana (blue)

  python tools/hud_art.py import <bar png> <fills png> <out folder>
      Takes the upscaled PNGs (k times larger: 2, 4, 8 or 16; both the same k) and writes
        wide_bar.raw, wide_fills.raw   32-bit A8R8G8B8, what the mod reads from <HD pack>\\hud\\
      Alpha is cut at half (the HUD is opaque or clear).

  python tools/hud_art.py selftest   round trip on made-up pages (no game files needed)

Needs Pillow (pip install pillow). The bar's layout is the mod's wh_build_art (src/wide_hud.inc);
how the mod uses the files: src/wide_hud_hd.inc. Instructions for players: dist/HDTextures/README.txt.
"""
import os
import struct
import sys

PAGE = 256
BAR_W, BAR_H = 1024, 80
FILL_W, FILL_H = 265, 30
ROW0 = (176, 80, 0, 0)        # the bar's quarters: page rows in tpage_wide_A (0-2) and tpage_wide_B (3)


def read_page(path):
    data = open(path, 'rb').read()
    if len(data) != PAGE * PAGE * 2:
        sys.exit(f'{path}: {len(data)} bytes, expected {PAGE * PAGE * 2} (one 256 x 256 A1R5G5B5 page)')
    return struct.unpack(f'<{PAGE * PAGE}H', data)


def argb(t):
    """A1R5G5B5 -> (r, g, b, a), as the mod spreads it (wh_argb)"""
    r, g, b = (t >> 10) & 31, (t >> 5) & 31, t & 31
    return ((r << 3) | (r >> 2), (g << 3) | (g >> 2), (b << 3) | (b >> 2), 255 if t & 0x8000 else 0)


def fill_texel(p77, row, col):
    """fills.png row (0-29) -> tpage77 row; the first 256 texels in that row, the tail in row 34+r / 51+r-17"""
    r = row if row < 15 else row + 2
    if col < 256:
        return p77[r * PAGE + col]
    tail = 34 + r if r < 15 else 51 + (r - 17)
    return p77[tail * PAGE + col - 256]


def art_pixels(pa, pb, p77):
    bar = [argb((pa if (c >> 8) < 3 else pb)[(ROW0[c >> 8] + r) * PAGE + (c & 255)]) for r in range(BAR_H) for c in range(BAR_W)]
    fills = [argb(fill_texel(p77, r, c)) for r in range(FILL_H) for c in range(FILL_W)]
    return bar, fills


def raw_bytes(pixels):
    out = bytearray()
    for r, g, b, a in pixels:
        if a >= 128:
            out += bytes((b, g, r, 255))
        else:
            out += b'\0\0\0\0'
    return bytes(out)


def k_of(size, base):
    w, h = size
    if w % base[0] or w // base[0] not in (2, 4, 8, 16) or h * base[0] != w * base[1]:
        return 0
    return w // base[0]


def cmd_export(folder, out):
    from PIL import Image
    pa = read_page(os.path.join(folder, 'tpage_wide_A.b16'))
    pb = read_page(os.path.join(folder, 'tpage_wide_B.b16'))
    p77 = read_page(os.path.join(folder, 'tpage77_wide.b16'))
    bar, fills = art_pixels(pa, pb, p77)
    os.makedirs(out, exist_ok=True)
    for name, px, w, h in (('wide_bar.png', bar, BAR_W, BAR_H), ('wide_fills.png', fills, FILL_W, FILL_H)):
        im = Image.new('RGBA', (w, h))
        im.putdata(px)
        im.save(os.path.join(out, name))
        print(f'written {os.path.join(out, name)} ({w} x {h})')


def cmd_import(bar_png, fills_png, out):
    from PIL import Image
    bar = Image.open(bar_png).convert('RGBA')
    fills = Image.open(fills_png).convert('RGBA')
    kb, kf = k_of(bar.size, (BAR_W, BAR_H)), k_of(fills.size, (FILL_W, FILL_H))
    if not kb:
        sys.exit(f'{bar_png}: {bar.size[0]} x {bar.size[1]}, expected 1024k x 80k with k = 2, 4, 8 or 16 (4x = 4096 x 320)')
    if kf != kb:
        sys.exit(f'{fills_png}: {fills.size[0]} x {fills.size[1]}, expected {FILL_W * kb} x {FILL_H * kb} (the bar\'s k = {kb})')
    os.makedirs(out, exist_ok=True)
    for name, im in (('wide_bar.raw', bar), ('wide_fills.raw', fills)):
        with open(os.path.join(out, name), 'wb') as f:
            b = im.tobytes()
            f.write(raw_bytes(tuple(b[i:i + 4]) for i in range(0, len(b), 4)))
        print(f'written {os.path.join(out, name)} ({im.size[0]} x {im.size[1]}, {kb}x)')
    print(f'copy both into <HD pack folder>\\hud\\ (by default HDTextures\\hud\\ in the game folder)')


def selftest():
    import random
    rnd = random.Random(7)
    pages = [tuple(rnd.randrange(65536) for _ in range(PAGE * PAGE)) for _ in range(3)]
    bar, fills = art_pixels(*pages)
    assert len(bar) == BAR_W * BAR_H and len(fills) == FILL_W * FILL_H
    # spot checks against the layout in wh_build_art
    assert bar[5 * BAR_W + 300] == argb(pages[0][(80 + 5) * PAGE + 44])
    assert bar[79 * BAR_W + 1023] == argb(pages[1][79 * PAGE + 255])
    assert fills[0 * FILL_W + 260] == argb(pages[2][34 * PAGE + 4])
    assert fills[15 * FILL_W + 3] == argb(pages[2][17 * PAGE + 3])
    assert fills[29 * FILL_W + 264] == argb(pages[2][(51 + 14) * PAGE + 8])
    raw = raw_bytes([(1, 2, 3, 255), (9, 9, 9, 100)])
    assert raw == bytes((3, 2, 1, 255, 0, 0, 0, 0))
    assert k_of((4096, 320), (BAR_W, BAR_H)) == 4 and k_of((1060, 120), (FILL_W, FILL_H)) == 4
    assert k_of((3000, 240), (BAR_W, BAR_H)) == 0 and k_of((4096, 300), (BAR_W, BAR_H)) == 0
    print('hud_art selftest: passed')


def main(a):
    if a[:1] == ['export'] and len(a) == 3:
        cmd_export(a[1], a[2])
    elif a[:1] == ['import'] and len(a) == 4:
        cmd_import(a[1], a[2], a[3])
    elif a == ['selftest']:
        selftest()
    else:
        sys.exit(__doc__)


if __name__ == '__main__':
    main(sys.argv[1:])
