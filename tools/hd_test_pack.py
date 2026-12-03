#!/usr/bin/env python3
"""Make a test HD pack with 2048 x 2048 and 4096 x 4096 files from a 1024 pack (developer tool, 2026-12-03).

For testing the loader's larger-pack support (TEXTURE_LOADER_PLAN 9.14) before the Nexus pack's 4096
update exists. The textures a session used (its log's `texture: new ... pack hd|hd_b16` lines) are
enlarged by nearest sampling (each pixel repeated 2x2 or 4x4): alternately to 2048 and 4096, so a mixed
pack is tested too. Every other file is hard-linked (no extra disk space; copied if linking fails).

Because the enlargement only repeats pixels, averaging it back down gives the original file exactly:
in the game the test pack must look the same as the real one at any MaxSize.

The files are the pack's art: write them outside the repository (e.g. next to the game) and never
commit them.

    python tools/hd_test_pack.py <pack dir with hd\\ and hd_b16\\> <new pack dir> <session log> [--only 2048|4096]
then in SoulbringerModern.ini: [Debug] TexturePackDir=<new pack dir>.
"""
import array
import os
import re
import sys

SIDE = 1024


def enlarge(data, bpp, f):
    """a SIDE x SIDE picture of bpp bytes per pixel, each pixel repeated f x f"""
    out = bytearray()
    code = 'B' if bpp == 1 else 'H'
    for y in range(SIDE):
        row = array.array(code, data[y * SIDE * bpp:(y + 1) * SIDE * bpp])
        big = array.array(code, bytes(SIDE * f * bpp))
        for k in range(f):
            big[k::f] = row
        out += big.tobytes() * f
    return bytes(out)


def main(argv):
    if len(argv) < 4:
        print(__doc__)
        return 2
    src, dst, log = argv[1], argv[2], argv[3]
    only = int(argv[5]) if len(argv) > 5 and argv[4] == '--only' else 0
    if os.path.abspath(dst).lower().startswith(os.path.abspath(os.path.dirname(os.path.dirname(__file__))).lower()):
        print('refusing to write the pack inside the repository')
        return 2
    used = []
    with open(log, encoding='latin-1') as f:
        for line in f:
            m = re.match(r'texture: new ([0-9a-f]{16}) .* pack (hd_b16|hd) ', line)
            if m and (m.group(1), m.group(2)) not in used:
                used.append((m.group(1), m.group(2)))
    plan = {}
    for i, (h, sub) in enumerate(used):
        plan[(h, sub)] = only or (4096 if i % 2 == 0 else 2048)
    made = {2048: 0, 4096: 0}
    linked = 0
    for sub, bpp in (('hd', 1), ('hd_b16', 2)):
        os.makedirs(os.path.join(dst, sub), exist_ok=True)
        for name in sorted(os.listdir(os.path.join(src, sub))):
            if not name.lower().endswith('.raw'):
                continue
            a, b = os.path.join(src, sub, name), os.path.join(dst, sub, name)
            side = plan.get((name[:16].lower(), sub))
            if os.path.exists(b):
                os.remove(b)
            if side:
                data = open(a, 'rb').read()
                if len(data) != SIDE * SIDE * bpp:
                    print('skipped (not 1024):', a)
                    continue
                open(b, 'wb').write(enlarge(data, bpp, side // SIDE))
                made[side] += 1
            else:
                try:
                    os.link(a, b)
                except OSError:
                    open(b, 'wb').write(open(a, 'rb').read())
                linked += 1
    print(f'{len(used)} textures from the log: {made[4096]} at 4096, {made[2048]} at 2048; {linked} others linked')
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv))
