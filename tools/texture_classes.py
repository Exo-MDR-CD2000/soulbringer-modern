#!/usr/bin/env python3
"""Which game textures are menus/HUD ("interface") and which are the world, by their hash.

HD textures, phase 0 (docs/TEXTURE_LOADER_PLAN.md section 4.3a). Two steps:

1. From the game's file names (no session needed):
     python tools/texture_classes.py --game "C:\\...\\Soulbringer" --write dist/textures_interface.txt
   hashes every 256x256 texture file in data\\ (FNV-1a 64 over the file: the name the HD pack uses)
   and sorts it by name: six-tile screens (menus), the HUD pages (tpage73-77), item pictures -> interface;
   world texture pages -> world; the rest "unsure" (listed as comments, settled by step 2).

2. Against a session (the measuring build, [Debug] TextureLog=1, Log=1):
     python tools/texture_classes.py --game ... --log SoulbringerModern\\logs\\<date>_<time>_SoulbringeVCnoeax_1234.log [--write ...]
   reads the "texture class:" lines (how each texture was drawn: flat 2D UI, UI 3D model, world;
   where a texture was drawn, the drawing decides: ever drawn flat = interface)
   and reports where the names and the drawing disagree. With --write, a texture the names call
   "unsure" follows the drawing (flat = interface), and textures that come from no file (built by
   the game at load time) are added when they were drawn flat.

The list holds hashes and file names only, no pixels: it can be committed. Read only: nothing in
the game folder is changed.
"""
import argparse, os, re, sys

POS = ('tl', 'tm', 'tr', 'bl', 'bm', 'br')
HUD_PAGES = set(range(73, 78))            # tpage73-77: the HUD bar's gold piping and orbs; 65-72 are effects drawn in the world (session 2026-12-01)


def fnv64(b):
    h = 0xcbf29ce484222325
    for x in b:
        h = ((h ^ x) * 0x100000001b3) & 0xFFFFFFFFFFFFFFFF
    return '%016x' % h


def textures(game):
    """{file name (lower case, relative to data\\): (hash, bytes per pixel)} for every 256x256 texture file
    in data\\ and its subfolders."""
    d = os.path.join(game, 'data')
    out = {}
    for root, _, files in os.walk(d):
        for f in sorted(files):
            n = os.path.relpath(os.path.join(root, f), d).replace('\\', '/').lower()
            p = os.path.join(root, f); sz = os.path.getsize(p)
            if (n.endswith('.b16') and sz == 131072) or (n.endswith('.bin') and sz == 65536):
                out[n] = (fnv64(open(p, 'rb').read()), 2 if n.endswith('.b16') else 1)
    return out


def by_name(names):
    """file name -> ('interface' | 'world' | 'unsure', why)"""
    bases = {n.rsplit('.', 1)[0].rsplit('/', 1)[-1] for n in names}
    groups = {}
    for b in bases:
        m = re.fullmatch(r'(.+?)(tl|tm|tr|bl|bm|br)([a-z]?)', b)
        if m: groups.setdefault((m.group(1), m.group(3)), set()).add(m.group(2))
    full = {k for k, v in groups.items() if len(v) == 6}
    out = {}
    for n in names:
        b, ext = n.rsplit('.', 1)
        b = b.rsplit('/', 1)[-1]
        m = re.fullmatch(r'(.+?)(tl|tm|tr|bl|bm|br)([a-z]?)', b)
        t = re.fullmatch(r'tpage(\d+)', b)
        if m and (m.group(1), m.group(3)) in full:
            out[n] = ('interface', 'six-tile screen ' + m.group(1) + ('_' + m.group(3) if m.group(3) else ''))
        elif t and int(t.group(1)) in HUD_PAGES:
            out[n] = ('interface', 'HUD page')
        elif t and int(t.group(1)) < 73:
            out[n] = ('world', 'world texture page')
        elif t:
            out[n] = ('unsure', 'sprite page')
        elif ext == 'b16':
            out[n] = ('interface', 'picture (item, portrait)')
        else:
            out[n] = ('unsure', '8-bit picture')
    return out


def read_log(path):
    """{hash: class} from the "texture class:" lines of a log (the last line for a hash wins: it has every class seen)."""
    cls = {}
    for line in open(path, encoding='latin-1'):
        m = re.match(r'texture class: ([0-9a-f]{16}) (\S+)', line)
        if m: cls[m.group(1)] = m.group(2)
    return cls


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[1])
    ap.add_argument('--game', required=True, help='the game folder (the one with SoulbringeVCnoeax.exe)')
    ap.add_argument('--log', action='append', default=[], help='a session log with "texture class:" lines (any number)')
    ap.add_argument('--write', help='write the interface list here (e.g. dist/textures_interface.txt)')
    ap.add_argument('--pack', help='an HD pack folder (with hd\\ and hd_b16\\) anywhere: how many of the logged textures it has')
    a = ap.parse_args()

    if a.pack and a.log:
        have = {}
        for sub in ('hd', 'hd_b16'):
            p = os.path.join(a.pack, sub)
            if os.path.isdir(p):
                for f in os.listdir(p):
                    if re.fullmatch(r'[0-9a-fA-F]{16}\.raw', f): have[f[:16].lower()] = sub
        seen = {}
        for l in a.log:
            for line in open(l, encoding='latin-1'):
                m = re.match(r'texture: new ([0-9a-f]{16}) slot \S+ (\d+)-bit', line)
                if m: seen[m.group(1)] = int(m.group(2))
        for bits in (8, 16):
            hs = [h for h, b in seen.items() if b == bits]
            hit = sum(1 for h in hs if h in have)
            wrong = sum(1 for h in hs if h in have and have[h] != ('hd' if bits == 8 else 'hd_b16'))
            print(f'pack {a.pack}: {bits}-bit textures uploaded {len(hs)}, in the pack {hit}' + (f' ({wrong} in the other folder)' if wrong else ''))

    tex = textures(a.game)
    names = by_name(tex)
    drawn = {}
    for l in a.log: drawn.update(read_log(l))
    file_of = {h: n for n, (h, _) in tex.items()}

    final = {}                                   # hash -> (class, comment)
    for n, (h, bpp) in tex.items():
        c, why = names[n]
        d = drawn.get(h)
        if d and d != 'unseen':                     # how the game drew it wins over the name (rule: ever drawn flat = interface)
            c = 'interface' if 'flat' in d else 'world'; why += ', drawn ' + d
        final.setdefault(h, (c, f'{n} ({why})'))
    runtime = {h: d for h, d in drawn.items() if h not in file_of}
    for h, d in runtime.items():
        if 'flat' in d: final[h] = ('interface', f'built at load time, drawn {d}')

    counts = {}
    for c, _ in final.values(): counts[c] = counts.get(c, 0) + 1
    print(f'{len(tex)} texture files in data\\ ({len(final)} distinct pictures): ' + ', '.join(f'{k} {v}' for k, v in sorted(counts.items())))
    if drawn:
        print(f'{len(drawn)} textures in the log(s), {len(runtime)} of them from no file in data\\ '
              f'({sum(1 for d in runtime.values() if "flat" in d)} drawn flat)')
        disagree = []
        for n, (h, _) in sorted(tex.items()):
            d = drawn.get(h)
            if not d or d == 'unseen': continue
            c = names[n][0]
            if c == 'interface' and 'flat' not in d: disagree.append(f'  {n} {h}: names say interface, drawn {d}')
            if c == 'world' and 'flat' in d: disagree.append(f'  {n} {h}: names say world, drawn {d}')
        print(f'{len(disagree)} disagreement(s) between the names and the drawing' + (':' if disagree else ''))
        for l in disagree: print(l)
    unsure = sorted((final[h][1], h) for h in final if final[h][0] == 'unsure')
    if unsure:
        print(f'{len(unsure)} unsure (not drawn in the log(s)): ' + ', '.join(w.split(' ')[0] for w, _ in unsure[:30]) + (' ...' if len(unsure) > 30 else ''))

    if a.write:
        lines = ['# Soulbringer Modern: textures that belong to [Textures] Interface (menus, HUD, item pictures).',
                 '# One FNV-1a 64 hash of the texture as the game uploads it per line (the HD pack\'s file name);',
                 '# any other texture is World. Made by tools/texture_classes.py; hashes and game file names only.',
                 '# Lines starting with # are comments; "# unsure" lines are not in the list (decided by a session).']
        for h, (c, why) in sorted(final.items(), key=lambda kv: kv[1][1]):
            if c == 'interface': lines.append(f'{h}  # {why}')
        for h, (c, why) in sorted(final.items(), key=lambda kv: kv[1][1]):
            if c == 'unsure': lines.append(f'# unsure {h}  {why}')
        with open(a.write, 'w', encoding='utf-8', newline='\n') as f:
            f.write('\n'.join(lines) + '\n')
        print(f'written {a.write}: {sum(1 for c, _ in final.values() if c == "interface")} interface textures')


if __name__ == '__main__':
    sys.exit(main())
