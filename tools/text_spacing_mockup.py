"""Mockup of three letter-spacing options for the text font (Soulbringer Text, hbut/mgrn/mred),
as drawn at 350 % on a 4K screen (docs/TEXT_FONT_SPACING.md, section 3).

    python tools/text_spacing_mockup.py <SoulbringerText-Regular.ttf> <outdir>

Writes now.png, exact.png, ink.png, compare.png (stacked) and compare_zoom.png (side by side, 2x):
  A now    each letter's cell rounded to whole original texels (fpg_new_cells), pens on whole pixels
  B exact  the face's own advances, unrounded
  C ink    each pair placed so its nearest ink is 3 screen px apart (rows +-3 px), at most 4 px from
           the face's advance: the option the user chose (2026-12-07), built as [FontFixes] NamesTooltipsSpacing
FreeType (Pillow), not GDI, and without the game's 2 px outline: the in-game result differs (section 5).
Page scale k = 4 and the em of 51 px are the values the DLL logged ("own metrics: hbut: 51 px em").
"""
import sys
from PIL import Image, ImageDraw, ImageFont

FP, OUT = sys.argv[1], sys.argv[2]
k = 4; s = 3.5; EM = 51; R = s / k          # page px -> screen px
SS = 4                                      # supersampling
PF = ImageFont.truetype(FP, EM)             # page metrics
SF = ImageFont.truetype(FP, round(EM * R * SS))


def met(c):
    l, t, r, b = PF.getbbox(c)
    return l, r - l, PF.getlength(c)


def glyph(c):
    m = SF.getmask(c, 'L')
    im = Image.frombytes('L', m.size, bytes(m)) if m.size[0] else None
    l, t, r, b = SF.getbbox(c)
    return im, l, t


def profile(c):
    im, l, t = glyph(c)
    if im is None:
        return None
    w, h = im.size; px = im.load(); L = {}; Rr = {}
    for y in range(h):
        xs = [x for x in range(w) if px[x, y] > 100]
        if xs:
            L[y + t] = (xs[0] + l) / SS; Rr[y + t] = (xs[-1] + 1 + l) / SS
    return L, Rr


P = {}


def pens(txt, mode, G=3.0):
    xs = []; pen = 0.0; prev = None; adv_prev = 0
    for c in txt:
        ox, bbx, adv = met(c)
        if c == ' ':
            step = round(round((adv + 2) // 4) * s) if mode == 'now' else adv * R
            xs.append(None); pen += step; prev = None; continue
        w = int((adv + k // 2) // k); left = ox + (w * k - adv) // 2
        x = pen + (left - ox) * R if mode == 'now' else pen
        if mode == 'ink' and prev:
            pc, px0 = prev
            a = P.setdefault(pc, profile(pc)); b = P.setdefault(c, profile(c))
            if a and b:
                d = min((b[0][y] - a[1][yy]) for y in b[0] for yy in range(y - SS * 3, y + SS * 3 + 1) if yy in a[1])
                want = px0 + G - d
                x = max(px0 + adv_prev * R - 4, min(px0 + adv_prev * R + 4, want))
        xs.append(x)
        pen = pen + round(w * s) if mode == 'now' else x + adv * R
        prev = (c, x); adv_prev = adv
    return xs


def draw(txt, mode, img, ox, oy):
    for c, x in zip(txt, pens(txt, mode)):
        if x is None:
            continue
        im, l, t = glyph(c)
        if im is None:
            continue
        img.paste(Image.new('RGB', im.size, (226, 222, 176)), (round((ox + x) * SS) + l, oy * SS + t), im)


lines = ["North Forest Shack", "The Eastern River", "Madrigal Inn", "Inventory screen", "Character screen", "Place in Backpack"]
modes = [('now', 'A: now (cells rounded to whole texels)'), ('exact', "B: the face's own advances"), ('ink', 'C: even gaps by ink (3 px)')]
W, H = 1500, 90 + len(lines) * 70
for mode, title in modes:
    big = Image.new('RGB', (W * SS, H * SS), (12, 10, 8))
    for i, t in enumerate(lines):
        draw(t, mode, big, 40, 70 + i * 70)
    im = big.resize((W, H), Image.LANCZOS)
    ImageDraw.Draw(im).text((40, 15), title, fill=(255, 120, 120))
    im.save(f'{OUT}/{mode}.png')
ims = [Image.open(f'{OUT}/{m}.png') for m, _ in modes]
allim = Image.new('RGB', (W, H * 3))
for i, im in enumerate(ims):
    allim.paste(im, (0, i * H))
allim.save(f'{OUT}/compare.png')
crops = [im.crop((30, 55, 420, 470)) for im in ims]
cw, ch = crops[0].size
z = Image.new('RGB', (cw * 3 + 20, ch), (60, 0, 60))
for i, c in enumerate(crops):
    z.paste(c, (i * (cw + 10), 0))
z.resize((z.width * 2, z.height * 2), Image.LANCZOS).save(f'{OUT}/compare_zoom.png')
print('written to', OUT)
