#!/usr/bin/env python3
"""Adds the copyright sign (U+00A9) to dist/fonts/SoulbringerCredits-Regular.ttf.

Soulbringer Credits (the user's upscale of the game's credits font cred.fnt) had no (c), so the
two copyright lines at the end of the credits roll ("(c) 2000 Infogrames, All rights reserved",
"(c) 1997-2000 by RAD Game Tools, Inc.", e_credit.uni) kept the game's small pixel sign.
The game's own sign (cred.fnt, 19 x 18 texels) is about as large as its O (20 x 19), a thin ring
(about 2 texels) around a large C. Built the same way (user, 2026-12-18: "rough ring"):
  ring  one even ring of the O's outer size (29..793 x -20..734), 84 units thick, its edges given
        a light wobble (three sine harmonics, 1.2 % outside, 1.7 % inside) like the font's rough letters;
  C     the font's own C at 0.58, centred in the ring;
  advance and side bearing the O's. Nothing else in the font is touched; run again to rebuild the sign.

  python3 tools/make_credits_copyright.py dist/fonts/SoulbringerCredits-Regular.ttf [out.ttf]
"""
import math, sys
from fontTools.ttLib import TTFont
from fontTools.pens.ttGlyphPen import TTGlyphPen
from fontTools.pens.transformPen import TransformPen
from fontTools.pens.boundsPen import BoundsPen

ROUGH, THICK, C_SCALE = 0.012, 84, 0.58


def ring_pts(cx, cy, rx, ry, rough, phase, n=72, rev=False):
    pts = []
    for i in range(n):
        t = 2 * math.pi * i / n * (-1 if rev else 1)
        k = 1 + rough * (0.55 * math.sin(7 * t + phase) + 0.3 * math.sin(13 * t + 2 * phase) + 0.15 * math.sin(23 * t + 3 * phase))
        pts.append((round(cx + rx * k * math.cos(t)), round(cy + ry * k * math.sin(t))))
    return pts


def main(src, out):
    f = TTFont(src)
    cm = f.getBestCmap(); gs = f.getGlyphSet()
    O, C = cm[ord('O')], cm[ord('C')]
    bp = BoundsPen(gs); gs[O].draw(bp); x0, y0, x1, y1 = bp.bounds
    cx, cy, rx, ry = (x0 + x1) / 2, (y0 + y1) / 2, (x1 - x0) / 2, (y1 - y0) / 2
    pen = TTGlyphPen(gs)
    # TrueType: the outer contour clockwise, the hole counter-clockwise; only off-curve points = one smooth closed curve
    pen.qCurveTo(*ring_pts(cx, cy, rx, ry, ROUGH, 0.0, rev=True), None); pen.closePath()
    pen.qCurveTo(*ring_pts(cx, cy, rx - THICK, ry - THICK, ROUGH * 1.4, 1.3), None); pen.closePath()
    bp = BoundsPen(gs); gs[C].draw(bp); a0, b0, a1, b1 = bp.bounds
    gs[C].draw(TransformPen(pen, (C_SCALE, 0, 0, C_SCALE, cx - (a0 + a1) / 2 * C_SCALE, cy - (b0 + b1) / 2 * C_SCALE)))
    name = cm.get(0xA9, 'copyright')
    f['glyf'][name] = pen.glyph()
    order = f.getGlyphOrder()
    if name not in order: f.setGlyphOrder(order + [name])
    f['hmtx'][name] = f['hmtx'][O]
    for t in f['cmap'].tables:
        if t.isUnicode() or t.platformID == 3: t.cmap[0xA9] = name
    f['maxp'].numGlyphs = len(f.getGlyphOrder())
    f.save(out)
    print(f'{out}: (c) added as "{name}" (ring {x0}..{x1} x {y0}..{y1}, {THICK} thick, C at {C_SCALE}), {len(f.getGlyphOrder())} glyphs')


if __name__ == '__main__':
    if len(sys.argv) not in (2, 3): sys.exit(__doc__)
    main(sys.argv[1], sys.argv[-1])
