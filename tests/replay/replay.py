#!/usr/bin/env python3
"""Regression test: replay recorded frames through the real UI layout code.

    python3 tests/replay/replay.py [capture-log ...]   (default: tests/data/*.log)

Builds tests/replay/harness.c with the system C compiler, feeds it every frame
capture found in the logs, and checks the result:
  - menus:   every UI element ends up inside the centered 4:3 area
  - HUD:     right-column tiles touch the right edge, bottom-bar tiles are
             centered at 4:3 width
  - shapes:  stretched elements get 4:3 proportions, rigid ones keep their size;
             menu 3D models are scaled to the 4:3 area (the game sizes them by width)
  - world:   3D world geometry is never moved
  - HUD click mapping (ui_hud_aim): mapping a HUD point to where it is drawn
             and back gives the same point, for every layout, aspect cap and
             screen shape; matches the offsets measured in game; and every
             click recorded in a session is replayed through it (and, for
             logs with "aim:" lines, compared with what the DLL logged)
Writes before/after pictures next to the log when Pillow is installed.
Exit code 0 = all checks passed.
"""
import glob, os, re, subprocess, sys
HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.join(HERE, '..', '..')
sys.path.insert(0, os.path.join(ROOT, 'tools'))
import sbm_log  # noqa: E402

def quad(x0, y0, x1, y1, z, w):
    return [(x0, y0, z, w), (x1, y0, z, w), (x1, y1, z, w), (x0, y0, z, w), (x1, y1, z, w), (x0, y1, z, w)]

def frame_input(cap):
    """Rebuild the frame from a capture. UI depth/rhw use realistic values
    (depth slightly above 0, rhw slightly below 1), as the game sends them."""
    out = ['F']
    order = []
    for it in cap['items']:
        if it.get('flush'):
            out.append('R'); continue
        x0, y0, x1, y1 = it['box']
        if it['world']:
            vs = [(x0, y0, 0.03, 0.0012)] * 3
        elif it['caller'] == '0042B0BC' and it['glyphs']:
            vs = []
            for gx, gy, gw, gh in it['glyphs']:
                vs += quad(gx, gy, gx + gw, gy + gh, 0.0001, 0.99999)
        elif it['rhw'] < 0.99:
            vs = [(x0, y0, 0.0001, it['rhw']), (x1, y1, 0.0001, it['rhw']), (x0, y1, 0.0001, it['rhw'])]
        else:
            vs = quad(x0, y0, x1, y1, 0.0001, 0.99999) * max(1, it['n'] // 6)
        out.append(f"B {it['caller']} {it['mat']} {len(vs)}")
        out += [f'{a} {b} {c} {d}' for a, b, c, d in vs]
        order.append(it)
    out.append('R')
    return '\n'.join(out) + '\n', order

def bbox(pts):
    xs = [p[0] for p in pts]; ys = [p[1] for p in pts]
    return min(xs), min(ys), max(xs), max(ys)

def cursor_tip(it, A):
    """Is this 0x00456ABD box a one-line tooltip at the cursor (scaled by TextScale)?"""
    x0, y0, x1, y1 = it['box']
    if A is None or not 40 < y1 - y0 < 52:
        return False
    corner = -30 < x0 - A[0] < 30 and -50 < y0 - A[1] < 40
    centred = -8 < (x0 + x1) / 2 - A[0] < 12 and 70 < y0 - A[1] < 110      # inventory items: centred, 88 px below
    return 'corner' if corner else 'centred' if centred else False

def check(cap, order, result, hud, aspect=0.0, layout=1, text=100):
    W, H = cap['W'], cap['H']
    s, sx = H / 480, W / 640
    off = (W - 640 * s) / 2
    capL, capR = 0.0, float(W)
    if aspect and W > H * aspect + 1:
        capL = (W - H * aspect) / 2; capR = capL + H * aspect
    errs = []
    is_menu = any(it['caller'] == '004B686A' and abs(it['box'][2] - W / 3) < 2 and it['box'][0] < 1 and it['box'][1] < 1
                  for it in order)
    for it, pts in zip(order, result):
        b = bbox(pts)
        it['after'] = b
        if it['box'][2] < 0 or it['box'][0] < -1:   # helper quads the game draws off-screen
            continue
        if it['world']:
            if abs(b[0] - it['box'][0]) > 0.01:
                errs.append(f"world geometry moved ({it['caller']})")
            continue
        bw, bh = it['box'][2] - it['box'][0], it['box'][3] - it['box'][1]
        if not is_menu and it['caller'] == '004A9195' and 31.5 < bw < 32.5 and 31.5 < bh < 32.5 and abs(b[0] - it['box'][0]) > 0.5:
            errs.append(f"gameplay cursor moved: x {it['box'][0]:.0f} -> {b[0]:.0f} (must follow the real mouse)")
        mL, mR = (off, W - off) if layout else (capL, capR)   # Layout=0: menus stretched over the capped area
        if is_menu and (b[0] < mL - 1 or b[2] > mR + 1) and it['caller'] != '004A9195':
            errs.append(f"menu element outside {'4:3' if layout else 'capped'} area: {it['caller']} m={it['mat']} x {b[0]:.0f}..{b[2]:.0f}")
        if it['rhw'] < 0.99 and is_menu and layout and not aspect and W * 3 > H * 4 + 1:
            # UI 3D models: the game sizes them by the screen width; in the pillarboxed menu
            # each is scaled to the 4:3 area (x 4H/3W), as at 1024x768 (DEVLOG 2026-11-24)
            k = 4 * H / (3 * W)
            if abs((b[2] - b[0]) - bw * k) > 0.6 or abs((b[3] - b[1]) - bh * k) > 0.6:
                errs.append(f"menu model {bw:.0f}x{bh:.0f} -> {b[2]-b[0]:.0f}x{b[3]-b[1]:.0f}, expected x{k:.3f}")
        if it['caller'] == '004B686A' and it['n'] == 6 and not is_menu:
            cx0, cx1 = it['box'][0] / sx, it['box'][2] / sx
            wc = cx1 - cx0           # bar tiles are a third of the width; full-width bands are cinematic
            region = None
            if abs(cx0 - 536.667) < 0.7 and it['box'][3] / s < 421:
                region = 'col'
            elif abs(it['box'][1] / s - 420) < 0.7 and it['box'][3] / s > 479 and 150 < wc < 300:
                region = 'bar'
            if region:
                anchor = {('split', 'col'): 'R', ('split', 'bar'): 'C', ('right', 'col'): 'R', ('right', 'bar'): 'R',
                          ('center', 'col'): 'C', ('center', 'bar'): 'C'}.get((hud, region))
                if not layout or anchor is None:
                    anchor = 'F' if capR - capL < W - 1 else None      # stretched UI squeezed into the cap
                if anchor == 'C':
                    ex0, ex1 = off + cx0 * s, off + cx1 * s
                elif anchor == 'R':
                    ex0, ex1 = capR - (640 - cx0) * s, capR - (640 - cx1) * s
                elif anchor == 'F':
                    ex0, ex1 = capL + it['box'][0] * (capR - capL) / W, capL + it['box'][2] * (capR - capL) / W
                else:
                    ex0, ex1 = it['box'][0], it['box'][2]
                if abs(b[0] - ex0) > 1 or abs(b[2] - ex1) > 1:
                    errs.append(f"{hud}: {region} tile at x {b[0]:.0f}..{b[2]:.0f}, expected {ex0:.0f}..{ex1:.0f}")
    # tooltip/hover boxes (0x00456ABD) and their text: one transform per box. One-line tooltips at
    # the cursor are scaled by TextScale around the cursor tip and kept on screen; the text keeps its
    # place in the box, scaled the same way
    curs = [it for it in order if it['caller'] == '004A9195' and 31.5 < it['box'][2] - it['box'][0] < 32.5
            and 31.5 < it['box'][3] - it['box'][1] < 32.5]
    A = (curs[-1]['box'][0], curs[-1]['box'][1]) if curs else None
    sc = text / 100
    def kind(it):
        k = cursor_tip(it, A)
        x0, y0, x1, y1 = it['box']
        if not k and not is_menu and 40 < y1 - y0 < 52 and abs((x0 + x1) / 2 - W / 2) < 3:
            k = 'message'                       # one line, centred on the screen (chest contents, doors)
        if (not k and not is_menu and 40 < y1 - y0 < 52 and 400 < y1 / s < 414 and 255 < (x0 + x1) / 2 / sx < 285):
            k = 'offmsg'                        # "A new quest has been added...": centred on the view left of the column
        return k
    tips = [(it['box'], it['after'], kind(it)) for it in order
            if it['caller'] == '00456ABD' and it['box'][0] >= 0 and it.get('after')]
    for (b0, b1, at) in tips:
        f = sc if at else 1.0
        if abs((b1[2] - b1[0]) - (b0[2] - b0[0]) * f) > 0.5 or abs((b1[3] - b1[1]) - (b0[3] - b0[1]) * f) > 0.5:
            errs.append(f"tooltip box {b0[2]-b0[0]:.0f}x{b0[3]-b0[1]:.0f} -> {b1[2]-b1[0]:.0f}x{b1[3]-b1[1]:.0f}, expected x{f:g}")
        if at == 'centred' and layout and not aspect and is_menu:
            # item tooltips grow around their own centre, which moves only as the cursor does in menus
            s_ = H / 480; sx_ = W / 640; off_ = (W - 640 * s_) / 2
            c = A[0] + 16; d = off_ + c * s_ / sx_ - c
            cx0, cy0 = (b0[0] + b0[2]) / 2 + d, (b0[1] + b0[3]) / 2
            cx1, cy1 = (b1[0] + b1[2]) / 2, (b1[1] + b1[3]) / 2
            Lm, Rm = off_, off_ + 640 * s_
            shifted = b1[0] <= Lm + 0.5 or b1[2] >= Rm - 0.5 or b1[1] <= 0.5 or b1[3] >= H - 0.5   # pushed back inside
            # moved off the enlarged cursor (2026-11-23): straight down to 6 px below it, or up to 6 px above
            offcur = abs(cx1 - cx0) <= 1 and (abs(b1[1] - (A[1] + 64 + 6)) <= 1 or abs(b1[3] - (A[1] - 6)) <= 1)
            if f != 1 and not shifted and not offcur and (abs(cx1 - cx0) > 1 or abs(cy1 - cy0) > 1):
                errs.append(f"item tooltip moved: centre ({cx1:.0f},{cy1:.0f}), the game's centre ({cx0:.0f},{cy0:.0f})")
        if at in ('message', 'offmsg') and (f != 1 or at == 'offmsg'):
            # messages grow upwards from their bottom centre (they stay just above the HUD); the quest
            # message is also centred on the screen with Layout on (2026-11-27)
            tx = W / 2 if at == 'offmsg' and layout else (b0[0] + b0[2]) / 2
            if abs((b1[0] + b1[2]) / 2 - tx) > 1 or abs(b1[3] - b0[3]) > 1:
                errs.append(f"message box moved: bottom centre ({(b1[0] + b1[2]) / 2:.0f},{b1[3]:.0f}), "
                            f"the game's ({(b0[0] + b0[2]) / 2:.0f},{b0[3]:.0f})")
        if at and f != 1:
            if b1[0] < -0.5 or b1[1] < -0.5 or b1[2] > W + 0.5 or b1[3] > H + 0.5:
                errs.append(f"scaled tooltip off screen: {[round(v) for v in b1]}")
            if not is_menu and at not in ('message', 'offmsg'):  # gameplay: the cursor is not moved (no mouse input here)
                ex0 = A[0] + (b0[0] - A[0]) * f; ey0 = A[1] + (b0[1] - A[1]) * f
                ex1 = A[0] + (b0[2] - A[0]) * f; ey1 = A[1] + (b0[3] - A[1]) * f
                # never over the cursor (2026-11-23): a box overlapping the enlarged cursor sprite
                # (32 px x CursorScale 200% from A) moves to end 6 px above it, or below if no room
                cs1 = 64.0
                if ex0 < A[0] + cs1 and ex1 > A[0] and ey0 < A[1] + cs1 and ey1 > A[1]:
                    up = (A[1] - 6) - ey1; down = (A[1] + cs1 + 6) - ey0
                    d_ = (down if ey1 + down <= H else up) if at == 'centred' else (up if ey0 + up >= 0 else down)
                    ey0 += d_; ey1 += d_
                ex0 += min(0, W - ex1); ey0 += min(0, H - ey1)
                ex0 += max(0, -ex0); ey0 += max(0, -ey0)
                if abs(b1[0] - ex0) > 1 or abs(b1[1] - ey0) > 1:
                    errs.append(f"tooltip not at the scaled cursor offset: at {b1[0]:.0f},{b1[1]:.0f}, expected {ex0:.0f},{ey0:.0f}")
        for it, pts in zip(order, result):
            if it['caller'] != '0042B0BC' or not it['glyphs']:
                continue
            for k, (gx, gy, gw, gh) in enumerate(it['glyphs']):
                cx, cy = gx + gw / 2, gy + gh / 2
                if not (b0[0] - 4 <= cx <= b0[2] + 4 and b0[1] - 4 <= cy <= b0[3] + 4) or len(pts) < 6 * k + 6:
                    continue
                q = pts[6 * k:6 * k + 6]
                ax, ay = min(p[0] for p in q), min(p[1] for p in q)
                aw = max(p[0] for p in q) - ax
                if at and not (b0[1] + 14 <= cy <= b0[1] + 32):
                    # other text under a cursor tooltip (e.g. a HUD slot label) is not the tooltip's text
                    if abs(aw - gw) > 1:
                        errs.append(f"text under a tooltip was scaled with it: glyph at {gx:.0f},{gy:.0f} ({gw:.0f} -> {aw:.0f} px wide)")
                        break
                    continue
                if abs((ax - b1[0]) - (gx - b0[0]) * f) > 1 or abs((ay - b1[1]) - (gy - b0[1]) * f) > 1 or abs(aw - gw * f) > 1:
                    errs.append(f"text not kept in its tooltip box (x{f:g}): glyph x {gx:.0f} -> {ax:.0f}, box x {b0[0]:.0f} -> {b1[0]:.0f}")
                    break
    return errs, is_menu

# ------------------------------------------------------------ HUD click mapping
# (name, HudLayout, MaxAspect, Layout): every HUD layout, plus aspect caps below 16:9
HUDS = {'stretched': 0, 'split': 1, 'right': 2, 'center': 3}
RUNS = [(h, c, 0.0, 1) for h, c in HUDS.items()] + [
    ('split', 1, 1.6, 1), ('right', 2, 1.6, 1), ('split', 1, 4 / 3, 1), ('stretched', 0, 1.6, 0)]

# Clicks recorded with the HUD mouse fix (a "hud mouse: real ..." line) must
# hit the button drawn under the real mouse; older clicks are only reported.
BUTTONS = os.path.join(ROOT, 'tests', 'data', 'hud_buttons.txt')

def run_harness(exe, head, lines):
    res = subprocess.run([exe], input=head + '\n'.join(lines) + '\n', capture_output=True, text=True)
    if res.returncode:
        raise RuntimeError(f'harness error {res.returncode}')
    return [l.split() for l in res.stdout.split('\n') if l[:2] in ('P ', 'U ', 'D ', 'OF', 'OR', 'OP', 'JS', 'JM', 'JL', 'JP', 'IG', 'IK', 'IT', 'IS', 'IL', 'IM', 'FN', 'EF', 'CP')]

def hud_points(W, H):
    """Canvas points on the HUD art: (x, y, part) with part 1 = bar, 2 = column."""
    pts = []
    for x in range(0, 641, 10):
        for y in (422, 450, 479):      # 420-421: ui_how counts a strip that thin as column
            pts.append((min(x, 639.9), y, 1))
        if x < 536:
            pts.append((x, 410, 1))               # bar ornaments above the bar (y 406-420)
    for x in (537, 560, 590, 620, 639.9):
        for y in (5, 100, 200, 300, 404):
            pts.append((x, y, 2))
    return [(x * W / 640, y * H / 480, p) for x, y, p in pts]

def hud_mapping_tests(exe):
    fails = 0
    for W, H in ((3840, 2160), (2560, 1080), (1920, 1200)):        # 16:9, 21:9, 16:10
        for hud, code, aspect, layout in RUNS:
            label = f'{W}x{H} {hud}' + (f' cap {aspect:.2f}' if aspect else '') + ('' if layout else ' Layout=0')
            head = f'S {W} {H}\nH {code}\nA {aspect}\nL {layout}\n'
            errs = []
            pts = hud_points(W, H)
            drawn = [float(r[1]) for r in run_harness(exe, head, [f'P {x} {y}' for x, y, _ in pts])]
            back = run_harness(exe, head, [f'U {d} {y} 1 1' for d, (_, y, _) in zip(drawn, pts)])
            for (x, y, part), d, (_, p, gx) in zip(pts, drawn, back):
                if int(p) != part or abs(float(gx) - x) > 0.02:
                    errs.append(f'round trip: game ({x:.1f},{y:.0f}) part {part} -> drawn {d:.1f} -> part {p}, game x {float(gx):.1f}')
            capped = aspect and W > H * aspect + 1
            if hud == 'stretched' and not capped:                     # nothing moves
                errs += [f'stretched HUD moved: {x:.1f} -> {d:.1f}' for (x, _, _), d in zip(pts, drawn) if abs(d - x) > 0.02]
            if (W, H, hud, aspect) == (3840, 2160, 'split', 0.0):    # offsets measured in game (DEVLOG 2026-11-21)
                for (x, _, part), d in zip(pts, drawn):
                    want = 480 - 0.25 * x if part == 1 else 0.25 * (3840 - x)
                    if abs((d - x) - want) > 0.05:
                        errs.append(f'offset at x {x:.0f} ({"bar" if part == 1 else "column"}): {d - x:.1f}, measured in game {want:.1f}')
            # world: off the drawn HUD (where the stretched HUD used to be), and HUD parts not on screen
            lo = min(d for d, (_, _, p) in zip(drawn, pts) if p == 1)
            probes = [(W / 2, H / 3, 1, 1)] + ([(lo - 5, H - 10, 1, 1)] if lo > 6 else []) + [
                (W / 2, H - 10, 1, 0), (W - 2, H / 3, 0, 1)]
            for (X, Y, c, b), (_, p, gx) in zip(probes, run_harness(exe, head, [f'U {X} {Y} {c} {b}' for X, Y, c, b in probes])):
                if int(p) != 0 or abs(float(gx) - X) > 0.02:
                    errs.append(f'world point ({X:.0f},{Y:.0f}) col={c} bar={b} mapped as HUD part {p}, x {float(gx):.1f}')
            # every named button: clicked at its drawn centre, the mapping must
            # give back that button; also report what the game hits today
            buttons, broken = load_buttons(), []
            if buttons:
                cs = [((x0 + x1) / 2, (y0 + y1) / 2, name) for name, x0, y0, x1, y1 in buttons]
                dr = [float(r[1]) for r in run_harness(exe, head, [f'P {cx * W / 640} {cy * H / 480}' for cx, cy, _ in cs])]
                bk = run_harness(exe, head, [f'U {d} {cy * H / 480} 1 1' for d, (_, cy, _) in zip(dr, cs)])
                for (cx, cy, name), d, (_, p, gx) in zip(cs, dr, bk):
                    back = button_at(buttons, float(gx) * 640 / W, cy)
                    if back != name:
                        errs.append(f'button {name}: drawn at x {d:.0f}, mapped back to {back or "nothing"}')
                    today = button_at(buttons, d * 640 / W, cy)
                    if today != name:
                        broken.append(f'{name}->{today or "-"}')
            fails += bool(errs)
            if broken and (W, H) == (3840, 2160) and not aspect:
                label2 = f'{len(buttons) - len(broken)}/{len(buttons)} buttons hit without the fix'
                print(f'       [{label.strip()}] {label2}: ' + ', '.join(broken))
            print(f"{'ok  ' if not errs else 'FAIL'} hud click mapping [{label:32s}] {len(pts)} points round-tripped"
                  + ('' if not errs else ':\n       ' + '\n       '.join(errs[:8])))
    return fails

def hud_mouse_tests(exe):
    """The HUD mouse fix (ui_hud_mouse), driven the way the game drives it."""
    fails = 0
    buttons = load_buttons()
    for W, H in ((3840, 2160), (2560, 1080), (1920, 1200)):
        for hud, code, aspect, layout in RUNS:
            label = f'{W}x{H} {hud}' + (f' cap {aspect:.2f}' if aspect else '') + ('' if layout else ' Layout=0')
            head = f'S {W} {H}\nH {code}\nA {aspect}\nL {layout}\n'
            errs = []
            # 1. every button: move the real mouse onto its drawn centre; the game's cursor must be on that button
            cs = [((x0 + x1) / 2, (y0 + y1) / 2, name) for name, x0, y0, x1, y1 in buttons]
            drawn = [float(r[1]) for r in run_harness(exe, head, [f'P {cx * W / 640} {cy * H / 480}' for cx, cy, _ in cs])]
            sx, sy = W // 2, H // 3                     # start in the world
            cmds = []
            for d, (cx, cy, name) in zip(drawn, cs):
                tx, ty = int(round(d)), int(cy * H / 480)
                cmds += ['Q 0 1 1', f'C {sx} {sy}', 'D 0 0 0 0', f'D {tx - sx} {ty - sy} 0 0']
            out = run_harness(exe, head, cmds)
            for k, (d, (cx, cy, name)) in enumerate(zip(drawn, cs)):
                gx, gy, rx, ry, ddx, ddy = out[2 * k + 1][1:]
                tx = int(round(d))
                if int(rx) != tx:
                    errs.append(f'{name}: real mouse at x {rx}, expected {tx}')
                got = button_at(buttons, int(gx) * 640 / W, int(gy) * 480 / H)
                if got != name:
                    errs.append(f'{name}: drawn at x {tx}, game cursor at x {gx} is on {got or "nothing"}')
                if abs(float(ddx) - (int(rx) - int(gx))) > 0.01:
                    errs.append(f'{name}: cursor drawn {ddx} px from the game cursor, real is {int(rx) - int(gx)} px away')
            # 2. sweeps: across the bar and over the column, out and back; no drift, no sticking at the ends
            for y in (int(450 * H / 480), int(200 * H / 480)):
                cmds = ['Q 0 1 1', f'C 0 {y}', 'D 0 0 0 0'] + ['D 7 0 0 0'] * (W // 7 + 3) + ['D -7 0 0 0'] * (W // 7 + 3)
                out = run_harness(exe, head, cmds)
                xs = [int(o[3]) for o in out]
                exp, ok = 0, True
                for step, rx in zip([0] + [7] * (W // 7 + 3) + [-7] * (W // 7 + 3), xs):
                    exp = min(max(exp + step, 0), W - 1)
                    if rx != exp:
                        errs.append(f'sweep at y {y}: real mouse at x {rx}, expected {exp}'); ok = False; break
            # 2b. the whole screen: over a drawn HUD part the game must be on the same button (see 1);
            #     over the world the game must be outside its own HUD (no ghost tooltips, world clicks
            #     not blocked): canvas y < 405 with the bar, and not x > 533 above y 420 with the column;
            #     points the game never had as HUD are passed unchanged
            pts2 = [(x, y) for x in range(0, W, max(8, W // 160)) for y in range(0, H, max(8, H // 90))]
            us = run_harness(exe, head, [f'U {x} {y} 1 1' for x, y in pts2])
            cmds = []
            for x, y in pts2:
                cmds += ['Q 0 1 1', f'C {W // 2} {H // 3}', 'D 0 0 0 0', f'D {x - W // 2} {y - H // 3} 0 0']
            out = run_harness(exe, head, cmds)
            bad = 0
            for k, ((x, y), (_, part, _)) in enumerate(zip(pts2, us)):
                gx, gy = int(out[2 * k + 1][1]), int(out[2 * k + 1][2])
                if int(part):
                    continue
                cxg, cyg = gx * 640 / W, gy * 480 / H
                inside_old = y * 480 / H >= 405 or (x * 640 / W >= 533 and y * 480 / H < 420)
                ok = cyg < 405 and not (cxg >= 533 and cyg < 420) and button_at(buttons, cxg, cyg) is None
                if not inside_old and (gx, gy) != (x, y):
                    ok = False
                if not ok:
                    bad += 1
                    if bad <= 3:
                        errs.append(f'world point ({x},{y}): game cursor at ({gx},{gy}) [canvas {cxg:.1f},{cyg:.1f}]'
                                    f' {"on " + button_at(buttons, cxg, cyg) if button_at(buttons, cxg, cyg) else "in its HUD" if inside_old else "moved"}')
            # 3. menus: movement passed through unchanged
            out = run_harness(exe, head, ['Q 1 1 1', f'C {W // 2} {H - 20}', 'D -400 5 0 0'])
            if (int(out[0][1]), int(out[0][2])) != (W // 2 - 400, H - 15):
                errs.append(f'menu: game cursor at {out[0][1]},{out[0][2]}, expected {W // 2 - 400},{H - 15}')
            # 4. right-drag camera: the game holds its cursor; the real mouse stays too
            out = run_harness(exe, head, ['Q 0 1 1', f'C {W // 2} {H // 3}', 'D 0 0 0 0', 'D 50 20 2 1', 'D 50 20 2 1'])
            if any((int(o[1]), int(o[2]), int(o[3]), int(o[4])) != (W // 2, H // 3, W // 2, H // 3) for o in out):
                errs.append(f'right-drag: cursor moved: {out}')
            # 5. drawing: the cursor sprite is drawn at the real mouse (gameplay frame, over the bar)
            tx = int(round(drawn[[n for *_, n in cs].index('inventory')]))
            ty = int(447 * H / 480)
            out = run_harness(exe, head, ['Q 0 1 1', f'C {sx} {sy}', 'D 0 0 0 0', f'D {tx - sx} {ty - sy} 0 0'])
            gx = int(out[1][1])
            res = subprocess.run([exe], input=head + '\n'.join(['Q 0 1 1', f'C {sx} {sy}', 'D 0 0 0 0', f'D {tx - sx} {ty - sy} 0 0',
                                 'F', f'B 004A9195 52 6'] + [f'{a} {b} 0.0001 0.99999' for a, b in
                                 ((gx, ty), (gx + 32, ty), (gx + 32, ty + 32), (gx, ty), (gx + 32, ty + 32), (gx, ty + 32))] + ['R']) + '\n',
                                 capture_output=True, text=True)
            pts = [tuple(map(float, l.split())) for l in res.stdout.split('\n') if l and l[0] in '0123456789-']
            if not pts or abs(min(p[0] for p in pts) - tx) > 0.5:
                errs.append(f'cursor sprite drawn at x {min(p[0] for p in pts) if pts else "?"}, real mouse at {tx}')
            # 5b. same in the world strip below the bar line: the sprite is drawn at the real x and y
            wx, wy = 4, H - 40
            out = run_harness(exe, head, ['Q 0 1 1', f'C {sx} {sy}', 'D 0 0 0 0', f'D {wx - sx} {wy - sy} 0 0'])
            gx, gy = int(out[1][1]), int(out[1][2])
            quadv = ((gx, gy), (gx + 32, gy), (gx + 32, gy + 32), (gx, gy), (gx + 32, gy + 32), (gx, gy + 32))
            res = subprocess.run([exe], input=head + '\n'.join(['Q 0 1 1', f'C {sx} {sy}', 'D 0 0 0 0', f'D {wx - sx} {wy - sy} 0 0',
                                 'F', 'B 004A9195 52 6'] + [f'{a} {b} 0.0001 0.99999' for a, b in quadv] + ['R']) + '\n',
                                 capture_output=True, text=True)
            pts = [tuple(map(float, l.split())) for l in res.stdout.split('\n') if l and l[0] in '0123456789-']
            if not pts or abs(min(p[0] for p in pts) - wx) > 0.5 or abs(min(p[1] for p in pts) - wy) > 0.5:
                errs.append(f'cursor sprite in the world strip drawn at {min(p[0] for p in pts) if pts else "?"},'
                            f'{min(p[1] for p in pts) if pts else "?"}, real mouse at {wx},{wy}')
            # 6. settings menu open (MK 1, settings_menu.inc sets g_hmPark): the game's cursor rests on the empty bar spot (canvas
            #    153, 478: on no button, below the bar line) wherever the real mouse goes, also during a right-drag, the cursor
            #    still drawn at the real mouse; closed again (MK 0), the game's cursor is back at the real point
            px, py = int(153.0 * W / 640), int(478.0 * H / 480)
            out = run_harness(exe, head, ['Q 0 1 1', f'C {sx} {sy}', 'D 0 0 0 0', 'MK 1', 'D 0 0 0 0', 'D 37 -21 0 0', 'D 12 9 2 1', 'MK 0', 'D 5 5 0 0'])
            parked = out[1:4]
            for o, (ex, ey) in zip(parked, ((sx, sy), (sx + 37, sy - 21), (sx + 49, sy - 12))):
                if (int(o[1]), int(o[2])) != (px, py) or (int(o[3]), int(o[4])) != (ex, ey) or abs(float(o[5]) - (ex - px)) > 0.01 or abs(float(o[6]) - (ey - py)) > 0.01:
                    errs.append(f'menu open: game cursor {o[1]},{o[2]} (expected parked {px},{py}), real {o[3]},{o[4]} (expected {ex},{ey}), drawn offset {o[5]},{o[6]}')
            if button_at(buttons, 153.0, 478.0) is not None: errs.append(f'the parked point is on {button_at(buttons, 153.0, 478.0)}')
            if (int(out[4][1]), int(out[4][2])) != (sx + 54, sy - 7): errs.append(f'menu closed: game cursor {out[4][1]},{out[4][2]}, expected the real point {sx + 54},{sy - 7}')
            fails += bool(errs)
            print(f"{'ok  ' if not errs else 'FAIL'} hud mouse        [{label:32s}] {len(cs)} buttons, {len(pts2)} screen points, sweeps, menu, right-drag, cursor drawing, settings menu open"
                  + ('' if not errs else ':\n       ' + '\n       '.join(errs[:8])))
    return fails

def font_dir():
    """Folder with the game's .fnt files: SBM_FONT_DIR, or SBM_GAME_DIR/data. None if not set."""
    d = os.environ.get('SBM_FONT_DIR') or (os.path.join(os.environ['SBM_GAME_DIR'], 'data') if os.environ.get('SBM_GAME_DIR') else None)
    return d if d and os.path.isdir(d) else None

def load_fonts(d):
    """{font name: [(code, material, u, v, a, b), ...]} from the game's .fnt files (u16 count, 32-byte records)."""
    import struct
    out = {}
    for f in sorted(os.listdir(d)):
        if not f.lower().endswith('.fnt'):
            continue
        data = open(os.path.join(d, f), 'rb').read()
        n = struct.unpack_from('<H', data, 0)[0]
        out[f[:-4]] = [struct.unpack_from('<HHiiiii', data, 2 + 32 * i) for i in range(n)]
    return out

def text_decode_tests(exe):
    """Every glyph of every font, stored the way the game's draw code stores it (u spans +0x14,
    v spans +0x10), must decode back to its character (text_decode.inc)."""
    d = font_dir()
    if not d:
        print('skip text decoding: set SBM_GAME_DIR (game folder) or SBM_FONT_DIR to check it against the fonts')
        return 0
    fonts = load_fonts(d)
    cmds, want = [f'K {d}'], []
    for name, recs in fonts.items():
        glyphs = [(code, mat, u, v, a, b) for code, _, mat, u, v, a, b in recs if mat and a > 0 and b > 0]
        for i in range(0, len(glyphs), 10):
            chunk = glyphs[i:i + 10]
            cmds.append(f'X {len(chunk)} {chunk[0][1]}')
            for code, mat, u, v, a, b in chunk:
                cmds.append(f'{u} {v} {u + b} {v} {u + b} {v + a}')       # three corners: u..u+[+0x14], v..v+[+0x10]
            want.append([c[0] for c in chunk])
    res = subprocess.run([exe], input='\n'.join(cmds) + '\n', capture_output=True, text=True)
    got = [list(map(int, l.split()[1:])) for l in res.stdout.split('\n') if l.startswith('X')]
    errs = []
    for w, g in zip(want, got):
        codes = g[0::2]
        if codes != w:
            errs.append(f'decoded {codes} expected {w}')
    # line assembly (hover_log.inc h_lines): one line drawn as two batches (capital in one font
    # texture, the rest in another) must come out as one catalogue line with its space
    f16 = {code: (mat, u, v, a, b) for code, _, mat, u, v, a, b in fonts.get('16xB', []) if mat}
    if all(ord(c) in f16 for c in 'Combscren'):
        x, quads = 1000.0, []
        for c in 'Combo screen':
            if c == ' ':
                x += 6; continue
            mat, u, v, a, b = f16[ord(c)]
            quads.append((c, mat, u, v, a, b, x)); x += b + 1
        lines = [f'K {d}', 'G 1', 'S 3840 2160', 'F']
        for group in ([q for q in quads if q[1] == quads[0][1]], [q for q in quads if q[1] != quads[0][1]]):
            if not group:
                continue
            for i in range(0, len(group), 10):
                g = group[i:i + 10]
                lines.append(f'X {len(g)} {g[0][1]}')
                lines += [f'{u} {v} {u + b} {v} {u + b} {v + a}' for _, _, u, v, a, b, _ in g]
                lines.append(f'B 0042B0BC {g[0][1]:X} {6 * len(g)}')
                for _, _, u, v, a, b, gx in g:
                    for cx, cy in ((0, 0), (1, 0), (1, 1), (0, 0), (1, 1), (0, 1)):
                        lines.append(f'{gx + cx * b} {900 + cy * a} 0.0001 0.99999')
        lines += ['R', 'F']
        hb = {code: (mat, u, v, a, b) for code, _, mat, u, v, a, b in fonts.get('hbut', []) if mat}
        if all(ord(c) in hb for c in 'COMB'):
            x = 1004.0                                   # a label 13 px above the line (the COMBO slot label case)
            for c in 'COMBO':
                mat, u, v, a, b = hb[ord(c)]
                lines[-2:-2] = [f'X 1 {mat}', f'{u} {v} {u + b} {v} {u + b} {v + a}', f'B 0042B0BC {mat:X} 6'] + [
                    f'{x + cx * b} {887 + cy * a} 0.0001 0.99999' for cx, cy in ((0, 0), (1, 0), (1, 1), (0, 0), (1, 1), (0, 1))]
                x += b + 1
        res = subprocess.run([exe], input='\n'.join(lines) + '\n', capture_output=True, text=True)
        if 'text: "COMBO" font hbut' not in res.stderr and all(ord(c) in hb for c in 'COMB'):
            errs.append('a label just above the line was mixed into it: '
                        + ' | '.join(l for l in res.stderr.split('\n') if l.startswith('text:'))[:200])
        if 'text: "Combo screen" font 16xB' not in res.stderr:
            errs.append('catalogue line for "Combo screen" (two batches) not found: '
                        + ' | '.join(l for l in res.stderr.split('\n') if l.startswith('text:'))[:200])
    # clipped glyphs (one texel narrower and shorter at a slot edge) decode by their top-left corner
    clip_cmds, clip_want = [f'K {d}'], []
    for name in ('16xY', 'hbut', '5PxB'):
        g = [(code, mat, u, v, a, b) for code, _, mat, u, v, a, b in fonts.get(name, []) if mat and a > 1 and b > 1][:30]
        for code, mat, u, v, a, b in g:
            clip_cmds += [f'X 1 {mat}', f'{u} {v} {u + b - 1} {v} {u + b - 1} {v + a - 1}']
            clip_want.append(code)
    res = subprocess.run([exe], input='\n'.join(clip_cmds) + '\n', capture_output=True, text=True)
    clip_got = [int(l.split()[1]) for l in res.stdout.split('\n') if l.startswith('X ') and len(l.split()) > 1]
    if clip_got != clip_want:
        bad = [(chr(w), g) for w, g in zip(clip_want, clip_got) if w != g][:5]
        errs.append(f'clipped glyphs: {len(clip_want)} tried, wrong: {bad}')
    n = sum(len(w) for w in want)
    print(f"{'ok  ' if not errs and len(got) == len(want) else 'FAIL'} text decoding: {n} glyphs from {len(fonts)} fonts decoded back to their characters; clipped glyphs; batches joined into lines, labels kept apart"
          + ('' if not errs else ':\n       ' + '\n       '.join(errs[:5])))
    return 1 if errs or len(got) != len(want) else 0

def text_hook_tests(exe):
    """Game-side text scaling (text_scale.inc, [Debug] TextHook): every font is loaded the way the
    game loads it, scaled, and every glyph drawn the way 0x433714 draws it. The quad must be the
    scaled size, the texture rectangle the original one (also when clipped), advances and line
    heights scaled; a second scaling must not happen; 100% must change nothing. Mutation check:
    without the texel rewrite the texture rectangles must come out wrong."""
    import struct
    d = font_dir()
    if not d:
        print('skip text hook: set SBM_GAME_DIR (game folder) or SBM_FONT_DIR to check it against the fonts')
        return 0
    fails = 0
    def run(name, pct, glyphs, nofix=0):
        cmds = [f'N {nofix}', f'Z {d} {name} {pct} {len(glyphs)}'] + [' '.join(map(str, g)) for g in glyphs]
        out = subprocess.run([exe], input='\n'.join(cmds) + '\n', capture_output=True, text=True).stdout.split('\n')
        zf = next(l.split()[1:] for l in out if l.startswith('ZF'))
        return list(map(int, zf)), [l.split()[1:] for l in out if l.startswith('ZG')]
    rnd = lambda x, p: (x * p + 50) // 100 if x >= 0 else -((-x * p + 50) // 100)
    checked = 0
    for f in sorted(os.listdir(d)):
        if not f.lower().endswith('.fnt'):
            continue
        name = f[:-4]
        data = open(os.path.join(d, f), 'rb').read()
        n = struct.unpack_from('<H', data, 0)[0]
        recs = [struct.unpack_from('<HHiiiiiih', data, 2 + 32 * i) for i in range(n)]   # code, -, mat, u, v, w, h, -, yoff
        if name.lower() not in ('5pxb', '5pxg', '5pxr', '5pxx', '5pxy', '16xb', '16xx', '16xy', 'phil', 'hbut', 'magc', 'mgrn', 'mred', 'cred', 'numg', 'numr'):
            continue
        lh = max(r[8] + r[6] for r in recs)
        for pct in (150, 200, 300):
            lhs = max(rnd(r[8], pct) + rnd(r[6], pct) for r in recs)       # line height: max of the scaled glyphs
            glyphs = [(r[0], 1000, 500, -9999, -9999, 9999, 9999) for r in recs]
            # clipped: right half and top third cut off by the clip rect
            clipped = [(r[0], 1000, 500, -9999, 500 + rnd(r[8], pct) + rnd(r[6], pct) // 3, 1000 + rnd(r[5], pct) // 2, 9999)
                       for r in recs if r[2] and r[5] >= 4 and r[6] >= 4]
            zf, out = run(name, pct, glyphs + clipped)
            errs = []
            if zf[0] != 1: errs.append(f'not scaled (result {zf[0]})')
            if zf[4] != 2: errs.append(f'scaled twice (second result {zf[4]})')
            if zf[1] != lhs: errs.append(f'line height {zf[1]}, expected {lhs}')
            if zf[2] != rnd(1, pct): errs.append(f'line gap {zf[2]}, expected {rnd(1, pct)}')
            if zf[5] != rnd(-1, pct): errs.append(f'letter spacing -1 set to {zf[5]}, expected {rnd(-1, pct)}')
            if zf[6:10] != [1, lhs, rnd(1, pct), rnd(-1, pct)]:
                errs.append(f'after a reload into the same object: result {zf[6]}, line height {zf[7]}, gap {zf[8]}, spacing {zf[9]}'
                            f' (expected 1, {lhs}, {rnd(1, pct)}, {rnd(-1, pct)}: scaled once, not twice)')
            for r, o in zip(recs, out[:len(recs)]):
                code, _, mat, u, v, w, h, _, yo = r
                if o[0] == '-':
                    if mat and w > 0 and h > 0: errs.append(f'glyph {code} vanished')
                    continue
                x0, y0, x1, y1, u0, v0, u1, v1, adv = map(int, o)
                if (x1 - x0, y1 - y0, y0 - 500) != (rnd(w, pct), rnd(h, pct), rnd(yo, pct)):
                    errs.append(f'glyph {code}: quad {x1 - x0}x{y1 - y0} at +{y0 - 500}, expected {rnd(w, pct)}x{rnd(h, pct)} at +{rnd(yo, pct)}')
                elif mat and (u0, v0, u1, v1) != (u, v, u + w, v + h):
                    errs.append(f'glyph {code}: texels {u0},{v0}..{u1},{v1}, expected {u},{v}..{u + w},{v + h}')
                if adv != rnd(w, pct) + zf[9] + 1:                # width + spacing (the setter's -1, scaled) + 1
                    errs.append(f'glyph {code}: advance {adv}, expected {rnd(w, pct) + zf[9] + 1}')
                if len(errs) > 3: break
            byc = {r[0]: r for r in recs}
            for g, o in zip(clipped, out[len(recs):]):
                code, _, mat, u, v, w, h, _, yo = byc[g[0]]
                if o[0] in '-?':
                    errs.append(f'clipped glyph {code} vanished'); break
                x0, y0, x1, y1, u0, v0, u1, v1, _ = map(int, o)
                eu = u + round((x1 - 1000) * w / rnd(w, pct)); ev0 = v + round((y0 - 500 - rnd(yo, pct)) * h / rnd(h, pct))
                if not (u0 == u and abs(u1 - eu) <= 1 and abs(v0 - ev0) <= 1 and v1 == v + h and u1 <= u + w):
                    errs.append(f'clipped glyph {code}: texels {u0},{v0}..{u1},{v1}, expected {u},{ev0}..{eu},{v + h}')
                    break
            checked += len(out)
            if errs:
                fails += 1
                print(f"FAIL text hook {name} at {pct}%: " + '; '.join(errs[:4]))
        zf, out = run(name, 100, [(r[0], 1000, 500, -9999, -9999, 9999, 9999) for r in recs if r[2]])
        if zf[0] != 0 or any(list(map(int, o[4:8])) != [r[3], r[4], r[3] + r[5], r[4] + r[6]] for r, o in zip([r for r in recs if r[2]], out)):
            fails += 1; print(f'FAIL text hook {name} at 100%: changed something')
    if not checked:
        print('skip text hook: no fonts found'); return 0
    # live text sizes (LAUNCHER_PLAN 12.4, M1): a scaled font changed to another size while the game runs
    # must end up byte for byte as the font loaded fresh at that size, and back again
    live_n = 0
    for f in sorted(os.listdir(d)):
        if not f.lower().endswith('.fnt') or f[:-4].lower() not in ('16xb', '16xx', '16xy', '5pxy', 'phil', 'hbut', 'magc', 'mgrn', 'mred', 'cred', 'numg', 'numr'):
            continue
        for pa, pb in ((200, 300), (250, 150), (300, 100), (100, 200), (175, 400)):
            out = subprocess.run([exe], input=f'LV {d} {f[:-4]} {pa} {pb}' + '\n', capture_output=True, text=True).stdout.split()
            u, d1, d2 = map(int, out[1:4]) if len(out) >= 4 and out[0] == 'LV' else (-1, -1, -1)
            if u != (1 if pa != 100 else 0) or d1 or d2:
                fails += 1; print(f'FAIL text hook live size {f[:-4]} {pa}% -> {pb}%: unscale {u}, {d1} difference(s) from a fresh {pb}%, {d2} back at {pa}%')
            live_n += 1
    print(f"{'ok  ' if not fails else 'FAIL'} text hook live sizes: {live_n} size changes of loaded fonts match fonts loaded fresh at the new size, and back")
    # mutation: without the texel rewrite, a scaled glyph shows the wrong part of the texture
    name = next(f[:-4] for f in sorted(os.listdir(d)) if f.lower() == '16xb.fnt')
    data = open(os.path.join(d, name + '.fnt'), 'rb').read()
    r = struct.unpack_from('<HHiiiiiih', data, 2 + 32 * next(i for i in range(struct.unpack_from('<H', data)[0])
                                                              if struct.unpack_from('<H', data, 2 + 32 * i)[0] == ord('A')))
    _, out = run(name, 200, [(ord('A'), 1000, 500, -9999, -9999, 9999, 9999)], nofix=1)
    mut_ok = list(map(int, out[0][4:8])) != [r[3], r[4], r[3] + r[5], r[4] + r[6]]
    if not mut_ok:
        fails += 1
    print(f"{'ok  ' if not fails else 'FAIL'} text hook: {checked} glyphs of every font at 150/200/300% "
          f"(scaled quads, original texture rectangles, clipped too; scaled once; 100% unchanged); "
          f"mutation (no texel rewrite) {'caught' if mut_ok else 'NOT caught'}")
    # tooltip rules follow the game's larger text: a one-line tooltip drawn by the game at 200%
    # (box 64 px tall, above the cursor) must still be recognised as the cursor's tooltip
    def quad(x0, y0, x1, y1):
        return [f'{x} {y} 0.0001 0.99999' for x, y in ((x0, y0), (x1, y0), (x1, y1), (x0, y0), (x1, y1), (x0, y1))]
    def width(gts):
        inp = ['S 3840 2160', 'H 1', 'A 0', 'L 1', 'T 200', 'V 1', f'Y {gts}', 'Q 0 1 1', 'C 1500 1500', 'F',
               'B 00456ABD 4D 6'] + quad(1498 - 17, 1498 - 56, 1498 - 17 + 90, 1498 + 8) + ['R']
        out = subprocess.run([exe], input='\n'.join(inp) + '\n', capture_output=True, text=True).stdout.split('\n')
        i = out.index(next(l for l in out if l.startswith('B ')))
        xs = [float(l.split()[0]) for l in out[i + 1:i + 7]]
        return max(xs) - min(xs)
    w2, w1 = width(200), width(100)
    ok = abs(w2 - 180) < 0.5 and abs(w1 - 90) < 0.5
    print(f"{'ok  ' if ok else 'FAIL'} tooltip rules with game-drawn text at 200%: a 64 px tall tooltip is recognised "
          f"({w2:.0f} px with the rule, expected 180; {w1:.0f} px without, expected 90)")
    # tooltip boxes never cover the cursor (2026-11-23): with the text hook at 300% the game's
    # tooltip box (82 px tall, placed for a 46 px box at -17,-38 from the cursor) grew over the
    # 200% cursor (64 px); it goes above the cursor, or below it at the top of the screen
    def box_y(cy, x0, y0, x1, y1):
        inp = ['S 3840 2160', 'H 1', 'A 0', 'L 1', 'T 100', 'V 1', 'Y 300', 'Q 0 1 1', f'C 1500 {cy}', 'F',
               'B 00456ABD 4D 6'] + quad(x0, y0, x1, y1) + ['R']
        out = subprocess.run([exe], input='\n'.join(inp) + '\n', capture_output=True, text=True).stdout.split('\n')
        i = out.index(next(l for l in out if l.startswith('B ')))
        ys = [float(l.split()[1]) for l in out[i + 1:i + 7]]
        return min(ys), max(ys)
    cases = []
    a0, a1 = box_y(1500, 1483, 1462, 1633, 1544)          # corner tooltip mid-screen: above the cursor
    cases.append(('above', a1 <= 1498 - 6 + 0.5 and abs((a1 - a0) - 82) < 0.5, (a0, a1)))
    b0, b1 = box_y(30, 1483, -8, 1633, 74)                # at the top: below the cursor (28 + 64 + 6)
    cases.append(('below at the top', b0 >= 28 + 64 + 6 - 0.5 and abs((b1 - b0) - 82) < 0.5, (b0, b1)))
    c0, c1 = box_y(1500, 1425, 1570, 1575, 1652)          # item tooltip 70 px below: already clear, unchanged
    cases.append(('item unchanged', abs(c0 - 1570) < 0.5 and abs(c1 - 1652) < 0.5, (c0, c1)))
    ok = all(c[1] for c in cases)
    if not ok:
        fails += 1
    print(f"{'ok  ' if ok else 'FAIL'} tooltip box vs cursor at 300% text, 200% cursor: " +
          ', '.join(f"{c[0]} {'ok' if c[1] else 'WRONG'} (y {c[2][0]:.0f}..{c[2][1]:.0f})" for c in cases))
    # text of another font inside a cursor tooltip's box is not the tooltip's text (2026-11-23: the
    # COMBO slot label, font 5px, sat inside the 82 px box at 300% and moved with the box)
    def rec_of(fname, ch):
        data = open(os.path.join(d, fname + '.fnt'), 'rb').read()
        for i2 in range(struct.unpack_from('<H', data)[0]):
            code, _, mat, u, v, w, h = struct.unpack_from('<HHiiiii', data, 2 + 32 * i2)
            if code == ord(ch) and mat:
                return mat, u, v, w, h
    def tquad(x0, y0, x1, y1, u, v, w, h):
        pts = ((x0, y0, u, v), (x1, y0, u + w, v), (x1, y1, u + w, v + h), (x0, y0, u, v), (x1, y1, u + w, v + h), (x0, y1, u, v + h))
        return [f'{x} {y} 0.0001 0.99999 {uu / 256} {vv / 256}' for x, y, uu, vv in pts]
    fnames = {f[:-4].lower(): f[:-4] for f in os.listdir(d) if f.lower().endswith('.fnt')}
    if 'hbut' in fnames and '5pxb' in fnames:
        hm, hu, hv, hw, hh = rec_of(fnames['hbut'], 'C')
        pm, pu, pv, pw, ph = rec_of(fnames['5pxb'], 'C')
        inp = ['S 3840 2160', 'H 1', 'A 0', 'L 1', 'T 100', 'V 1', 'Y 300', f'W {d}', 'Q 0 1 1', 'C 1500 1500', 'F',
               'B 00456ABD 4D 6'] + quad(1483, 1462, 1633, 1544) + \
              [f'b 0042B0BC {hm:X} 6'] + tquad(1502, 1480, 1502 + 3 * hw, 1480 + 3 * hh, hu, hv, hw, hh) + \
              [f'b 0042B0BC {pm:X} 6'] + tquad(1560, 1500, 1560 + 2 * pw, 1500 + 2 * ph, pu, pv, pw, ph) + ['R']
        out = subprocess.run([exe], input='\n'.join(inp) + '\n', capture_output=True, text=True).stdout.split('\n')
        starts = [k for k, l in enumerate(out) if l.startswith('B ')]
        ys = [[float(l.split()[1]) for l in out[k + 1:k + 7]] for k in starts[:3]]
        dy_box = min(ys[0]) - 1462
        tip_ok = abs((min(ys[1]) - 1480) - dy_box) < 0.5 and dy_box < -1
        label_ok = abs(min(ys[2]) - 1500) < 0.5
        ok = tip_ok and label_ok
        if not ok:
            fails += 1
        print(f"{'ok  ' if ok else 'FAIL'} tooltip text by font at 300%: box moved {dy_box:.0f} px, its hbut text "
              f"{'with it' if tip_ok else 'NOT with it'}, a 5px label inside the box {'stays' if label_ok else 'MOVED'}")
    else:
        print('skip tooltip text by font: hbut/5pxb fonts not found')
    # the name of the character under the cursor (font mgrn) is drawn inside a cursor tooltip box and
    # moves with it (session 2026-11-23 18:57: "Shopkeeper" at 300%: box 3081..3303 x 454..536, cursor
    # sprite at 3070,460; the box went above the cursor, the name stayed under it and the glyphs past
    # the HUD column edge were moved right with the column)
    if 'mgrn' in fnames:
        gm, gu, gv, gw, gh = rec_of(fnames['mgrn'], 'e')
        inp = ['S 3840 2160', 'H 1', 'A 0', 'L 1', 'T 100', 'V 1', 'Y 300', f'W {d}', 'Q 0 1 1', 'C 3072 462', 'F',
               'B 00456ABD 4D 6'] + quad(3081, 454, 3303, 536) + \
              [f'b 0042B0BC {gm:X} 6'] + tquad(3100, 486, 3115, 504, gu, gv, gw, gh) + \
              [f'b 0042B0BC {gm:X} 6'] + tquad(3270, 486, 3285, 504, gu, gv, gw, gh) + ['R']
        out = subprocess.run([exe], input='\n'.join(inp) + '\n', capture_output=True, text=True).stdout.split('\n')
        starts = [k for k, l in enumerate(out) if l.startswith('B ')]
        pts = [[tuple(map(float, l.split()[:2])) for l in out[k + 1:k + 7]] for k in starts[:3]]
        bdx, bdy = min(p[0] for p in pts[0]) - 3081, min(p[1] for p in pts[0]) - 454
        moved = [(min(p[0] for p in q) - x, min(p[1] for p in q) - 486) for q, x in ((pts[1], 3100), (pts[2], 3270))]
        ok = bdy < -1 and all(abs(mx - bdx) < 0.5 and abs(my - bdy) < 0.5 for mx, my in moved)
        if not ok:
            fails += 1
        print(f"{'ok  ' if ok else 'FAIL'} name under the cursor (mgrn) at 300%: box moved ({bdx:.0f},{bdy:.0f}), "
              f"name glyphs moved " + ', '.join(f'({mx:.0f},{my:.0f})' for mx, my in moved))
    else:
        print('skip name under the cursor: mgrn font not found')
    return fails + (0 if ok else 1)

def font_places_tests(exe):
    """Per-place fonts (font_places.inc, [Debug] FontPlaces): every place of the 16xy font gets a
    deep copy of the font object when the game loads it. Copies must equal the original with no
    memory shared, scale independently (records, line height, kerning, spacing setter), keep
    their address and scale once when the game reloads the font, and map back to their place.
    Mutation check: a copy that shares the original's kerning must be caught. With the game's
    exes in SBM_GAME_DIR, every site's bytes must be the instruction the DLL redirects."""
    import re, struct
    errs = []
    src = open(os.path.join(ROOT, 'src', 'font_places.inc')).read()
    sites = [(int(a, 16), int(g, 16), int(i), int(h)) for a, g, i, h in re.findall(r'\{ 0x([0-9A-F]+), 0x([0-9A-F]+), (\d), (\d) \}', src)]
    gd = os.environ.get('SBM_GAME_DIR')
    nexe = 0
    for name in ('SoulbringeVCnoeax.exe', 'SoulbringeVC.exe'):
        path = os.path.join(gd, name) if gd else None
        if not path or not os.path.exists(path):
            continue
        nexe += 1
        d = open(path, 'rb').read()
        for a, g, i, h in sites:
            o = a - 0x401000 + 0x400                     # .text: VA 0x401000 at file offset 0x400
            ins = d[o:o + i + 4]
            op_ok = (ins[0] == 0x8b and (ins[1] & 0xc7) == 0x05) if i == 2 else ins[:1] == b'\xa1'
            imm = struct.unpack_from('<I', ins, i)[0]
            if h == 0:   # mov [reg+0x208],reg soon after
                store = re.search(rb'\x89[\x80-\xbf]\x08\x02\x00\x00', d[o + i + 4:o + i + 40])
            elif h == 1: # onto the stack as an argument: mov [esp],r32 or mov [esp+disp8],r32
                store = re.search(rb'\x89[\x04\x0c\x14\x1c\x34\x3c]\x24|\x89[\x44\x4c\x54\x5c\x74\x7c]\x24', d[o + i + 4:o + i + 20])
            else:        # measuring: read into ecx for a font method / its spacing (+0x2C) soon after
                store = re.search(rb'\x8b\x49\x2c|\xe8', d[o + i + 4:o + i + 16])
            if not op_ok or imm != g or not store:
                errs.append(f'{name} {a:06X}: {ins.hex(" ")} (expected the read of {g:08X}, then ' + ('a store to +0x208)' if h == 0 else 'an argument push)' if h == 1 else 'a measuring use)'))
    d = font_dir()
    if not d:
        print('skip font places: set SBM_GAME_DIR (game folder) or SBM_FONT_DIR to check it against the fonts')
        return 1 if errs else 0
    def tm(x, p):
        return (x * p + 50) // 100 if x >= 0 else -((-x * p + 50) // 100)
    po, pa, pb = 200, 150, 300
    out = run_harness(exe, '', [f'O {d} 16xY {po} {pa} {pb} 0', f'O {d} 16xY {po} {pa} {pb} 1'])
    good, mut = out[:3], out[3:]
    def expect(rows, label):
        e = []
        of, orr, op = [list(map(int, r[1:])) for r in rows]
        made, same, k0, w0 = of[:4]
        n16 = sum(1 for s in sites if s[1] == 0x35565DC)
        if made != n16 or not same:
            e.append(f'{label}: {made} of {n16} copies made, deep and unshared: {bool(same)}')
        want = [None, None, None, tm(w0, po), tm(w0, pa), tm(w0, pb), tm(k0, po), tm(k0, pa), tm(k0, pb), tm(-1, po), tm(-1, pa), tm(-1, pb)]
        for name_, row in (('first load', of[4:]), ('reload', orr[3:])):
            got = row[3:12]
            if got != want[3:12]:
                e.append(f'{label} {name_}: widths/kerning/spacing {got}, expected {want[3:12]}')
            if not (row[1] < row[0] < row[2]):
                e.append(f'{label} {name_}: line heights {row[:3]} not ordered by scale')
        if orr[3:6] != of[4:7]:
            e.append(f'{label}: line heights changed on reload {of[4:7]} -> {orr[3:6]} (scaled twice?)')
        if orr[0] != n16 or not orr[1] or orr[2] != 2:
            e.append(f'{label}: reload refreshed {orr[0]}, addresses kept {bool(orr[1])}, refreshes {orr[2]}')
        if op != [0, 1, -1, len(sites)]:
            e.append(f'{label}: places {op}')
        return e
    errs += expect(good, 'copies')
    if not expect(mut, 'shallow kerning'):
        errs.append('mutation not caught: a copy sharing the kerning passed')
    fonts = {0x35565DC: '16xy', 0x213F3D8: 'magc', 0x1E78684: 'magc2', 0x213ACF4: 'hbut', 0x213F3DC: 'hbut2', 0x213ACF0: 'mgrn', 0x213ACF8: 'mred', 0x213F3E0: '16xb', 0x213F3E4: '16xx'}
    unknown = [f'{s[1]:08X}' for s in sites if s[1] not in fonts]
    if unknown:
        errs.append(f'sites of an unknown global: {unknown}')
    print(f"{'ok  ' if not errs else 'FAIL'} font places: {len(sites)} places (" + ', '.join(f'{v} {sum(1 for s in sites if s[1] == k)}' for k, v in fonts.items()) + f"; {sum(1 for s in sites if s[3] == 1)} by argument, {sum(1 for s in sites if s[3] == 2)} measuring), deep copies scaled on their own (150/200/300%), reload refreshes once, "
          f"spacing follows the setter, shallow copy caught; site bytes checked in {nexe} exe(s)"
          + ('' if not errs else ':\n       ' + '\n       '.join(errs[:8])))
    if not nexe:
        print('     (site bytes not checked: put SoulbringeVCnoeax.exe / SoulbringeVC.exe in SBM_GAME_DIR)')
    return 1 if errs else 0

def place_sizes_tests(exe):
    """Per-place sizes (font_places.inc, phase 5b step 2): a place's copy is scaled to its own size
    ([PlaceTextScale] <site>=<pct>), every other place and the original to the font kind's size;
    0 / unset = the kind's; sizes are clamped to 50-600 and only known site addresses are taken;
    the font page scale sees the largest place size and the tooltip box rules the largest size of
    the cursor-tooltip places; a reload scales every copy once again at the same size, and the
    letter spacing setter follows each copy's size. Mutation check: copies at the kind's size
    (the place sizes ignored) must fail."""
    d = font_dir()
    if not d:
        print('skip place sizes: set SBM_GAME_DIR (game folder) or SBM_FONT_DIR to check it against the fonts')
        return 0
    import re
    src = open(os.path.join(ROOT, 'src', 'font_places.inc')).read()
    sites = [int(a, 16) for a, g in re.findall(r'\{ 0x([0-9A-F]+), 0x([0-9A-F]+), \d, \d \}', src)]
    def tm(x, p):
        return (x * p + 50) // 100 if x >= 0 else -((-x * p + 50) // 100)
    kind = 200
    # options menu smaller, character screen larger, HUD label at the kind's size explicitly,
    # one clamped low, one clamped high, one reset to 0, one cursor-tooltip place (hbut), one unknown address
    sizes = [(0x4471BB, 150), (0x66B65E, 300), (0x41E939, 200), (0x68A418, 20), (0x443D38, 900),
             (0x64EF68, 0), (0x5567BE, 350), (0x123456, 250)]
    want = {0x4471BB: 150, 0x66B65E: 300, 0x41E939: 200, 0x68A418: 50, 0x443D38: 600}
    def run(mut):
        lines = [f'J {d} 16xY {kind} {mut} {len(sizes)}'] + [f'{a:X} {p}' for a, p in sizes]
        return run_harness(exe, '', lines)
    def check(out, label):
        e = []
        js = [int(r[1]) for r in out if r[0] == 'JS']
        exp_idx = [sites.index(a) if a in sites else -1 for a, _ in sizes]
        if js != exp_idx:
            e.append(f'{label}: fp_set_pct indexes {js}, expected {exp_idx}')
        jm = [list(map(int, r[1:])) for r in out if r[0] == 'JM'][0]
        if jm != [600, 350]:
            e.append(f'{label}: largest place size {jm[0]} (expected 600), tooltip rules size {jm[1]} (expected 350)')
        jl = [list(map(int, r[1:])) for r in out if r[0] == 'JL']
        jp = [r[1:] for r in out if r[0] == 'JP']
        if len(jl) != 2:
            return e + [f'{label}: font not loaded']
        lh0, w0 = None, None
        for load, olh, ow in jl:
            # the original: always the kind's size, whatever the places are set to (FontPlaces=0 is this font alone)
            if lh0 is None:
                lh0, w0 = olh, ow
            elif (olh, ow) != (lh0, w0):
                e.append(f'{label}: original changed on reload {lh0},{w0} -> {olh},{ow}')
        rows = {}
        for load, site, pct, lh, w, k0, sp in jp:
            rows.setdefault(int(site, 16), []).append(tuple(map(int, (load, pct, lh, w, k0, sp))))
        n16 = sum(1 for r in re.findall(r'\{ 0x[0-9A-F]+, 0x35565DC', src))
        if len(rows) != n16:
            e.append(f'{label}: {len(rows)} 16xy places reported, expected {n16}')
        # widths of the unscaled font, from a place at the kind's size: w(kind) = tm(w_raw, kind)
        ref = {}
        for site, rr in rows.items():
            p = want.get(site, kind)
            for load, pct, lh, w, k0, sp in rr:
                if pct != p:
                    e.append(f'{label}: {site:06X} load {load} sized {pct}%, expected {p}%')
                ref.setdefault(p, set()).add((lh, w, k0, sp))
        for p, vals in ref.items():
            if len(vals) != 1:
                e.append(f'{label}: places at {p}% differ (or changed on reload): {sorted(vals)[:3]}')
        # sizes relate to the kind's copy by the ratio of their scales (widths, kerning, spacing setter -1)
        if kind in ref and len(ref[kind]) == 1:
            lhk, wk, kk, spk = next(iter(ref[kind]))
            if (lhk, wk) != (lh0, w0):
                e.append(f'{label}: a place at the kind size ({lhk},{wk}) differs from the original ({lh0},{w0})')
            raw_w = None
            for cand in range(1, 64):
                if tm(cand, kind) == wk:
                    raw_w = cand; break
            for p, vals in ref.items():
                if len(vals) != 1:
                    continue
                lh, w, k0, sp = next(iter(vals))
                if raw_w is not None and w != tm(raw_w, p):
                    e.append(f'{label}: width at {p}% is {w}, expected {tm(raw_w, p)}')
                if sp != tm(-1, p):
                    e.append(f'{label}: spacing at {p}% is {sp}, expected {tm(-1, p)}')
                if p != kind and (lh - lhk) * (p - kind) <= 0:
                    e.append(f'{label}: line height at {p}% ({lh}) not on the right side of {kind}% ({lhk})')
        return e
    errs = check(run(0), 'place sizes')
    mut = check(run(1), 'mutation')
    if not mut:
        errs.append('mutation not caught: copies at the kind size passed')
    print(f"{'ok  ' if not errs else 'FAIL'} place sizes: 16xY at {kind}%, places at 150/300/200%, clamped to 50/600, 0 = kind, unknown address refused; "
          f"original stays at the kind size; same sizes after a reload; widths, line heights and spacing follow each place's size; "
          f"page scale sees 600%, tooltip rules 350%; mutation (sizes ignored) caught"
          + ('' if not errs else ':\n       ' + '\n       '.join(errs[:8])))
    return 1 if errs else 0

def shipped_ini():
    """The shipped SoulbringerModern.ini as {section: {key: value}} (inline ';' comments dropped)."""
    import configparser
    cp = configparser.ConfigParser(inline_comment_prefixes=(';',), interpolation=None, strict=True)
    cp.optionxform = str
    cp.read(os.path.join(ROOT, 'dist', 'SoulbringerModern.ini'))
    return {sec: dict(cp[sec]) for sec in cp.sections()}

def shipped_font_default(key):
    """[Fonts] in the shipped ini: All=Sharp and this font left empty (it follows All: the sharp face)."""
    f = shipped_ini().get('Fonts', {})
    e = []
    if f.get('All') != 'Sharp':
        e.append(f"shipped ini: [Fonts] All={f.get('All')} (expected Sharp)")
    if f.get(key, None) != '':
        e.append(f"shipped ini: [Fonts] {key}={f.get(key)} (expected empty: follows All)")
    return e

def ts_table():
    """ts_key in font_places.inc: [(section, key, parent, kind, pk, places)]."""
    import re
    src = open(os.path.join(ROOT, 'src', 'font_places.inc')).read()
    txt = src[src.index('ts_key[] = {'):src.index('#define TS_N')]
    rows = re.findall(r'\{ "([\w.]+)", "(\w+)", (-?\d+), (-?\d+), (-?\d+), "(?:[^"\\]|\\.)*",\s+\{([^}]*)\} \}', txt)
    return [(sec, key, int(par), int(kind), int(pk), [int(a, 16) for a in re.findall(r'0x([0-9A-F]+)', pl)]) for sec, key, par, kind, pk, pl in rows]

def place_groups_tests(exe):
    """Text size settings (one [Text] section since 2026-12-06; ts_key in
    font_places.inc, 2026-11-28): the table (parents before items, one setting per font kind,
    every place known and in one item only, keys unique), the shipped ini (every setting, no
    0.2-dev key left), and the sizes: the harness against a separate implementation of the lookup
    order (item -> category -> Size -> 100) on fixed and random settings, an item getting
    its own copies only when it differs from its font kind, a [PlaceTextScale] override winning,
    place names by load site, the tooltip rules following the Names item."""
    import re, random
    errs = []
    src = open(os.path.join(ROOT, 'src', 'font_places.inc')).read()
    sites = [int(a, 16) for a in re.findall(r'\{ 0x([0-9A-F]+), 0x[0-9A-F]+, \d, \d \}', src)]
    loads = [int(a, 16) for a in re.findall(r'^\s+0x([0-9A-F]+),\s*$', src[src.index('fp_load[] = {'):src.index('#define FP_NLOAD')], re.M)]
    site_kind = {}
    gk = {'1E4B06C': 0, '35565DC': 3, '213F3E0': 3, '213F3E4': 3, '213F3D8': 2, '1E78684': 2, '213ACF4': 1, '213F3DC': 1, '213ACF0': 4, '213ACF8': 4}
    for a, g in re.findall(r'\{ 0x([0-9A-F]+), 0x([0-9A-F]+), \d, \d \}', src):
        site_kind[int(a, 16)] = gk.get(g, -1)
    site_kind[0x6721CF] = 1                      # the place-name load site loads hbut
    T = ts_table()
    names = [f'{sec}/{key}' for sec, key, *_ in T]
    if len(T) < 15:
        errs.append(f'only {len(T)} settings parsed from ts_key')
    if len(set(n.lower() for n in names)) != len(names):
        errs.append('duplicate settings')
    kinds = [r[3] for r in T if r[3] >= 0]
    if sorted(kinds) != list(range(7)):
        errs.append(f'font kinds covered: {sorted(kinds)} (each of 0-6 exactly once)')
    seen = {}
    for i, (sec, key, par, kind, pk, pl) in enumerate(T):
        if i == 0 and par != -1 or i > 0 and not 0 <= par < i:
            errs.append(f'{names[i]}: parent {par} (must come before it)')
        if bool(pl) != (pk >= 0):
            errs.append(f'{names[i]}: places {len(pl)} but place kind {pk}')
        for a in pl:
            if a not in sites and a not in loads:
                errs.append(f'{names[i]}: {a:06X} is not a place')
            elif site_kind.get(a) != pk and not (key == 'Character' and a in (0x66EADB, 0x66EC3B, 0x6704BB)):
                errs.append(f'{names[i]}: {a:06X} is font kind {site_kind.get(a)}, not {pk}')   # mixed kinds: only the character screen's menu-font numbers (2026-12-09)
            if a in seen:
                errs.append(f'{a:06X} in two settings: {seen[a]} and {names[i]}')
            seen[a] = names[i]
    ini = shipped_ini()
    for sec, key, *_ in T:
        want = '100' if (sec, key) == ('Text', 'Size') else '0'   # the game's own size (user, 2026-12-05)
        if ini.get(sec, {}).get(key) != want:
            errs.append(f'shipped ini: [{sec}] {key}={ini.get(sec, {}).get(key)} (expected {want})')
    if ini.get('Text', {}).get('Preset') != 'Custom':
        errs.append(f"shipped ini: [Text] Preset={ini.get('Text', {}).get('Preset')} (expected Custom)")
    known = {key.lower() for sec, key, *_ in T if sec == 'Text'} | {'preset'}   # text_presets.inc (2026-12-16)
    extra = [k for k in ini.get('Text', {}) if k.lower() not in known]
    if extra:
        errs.append(f'shipped ini: [Text] keys the DLL does not read: {extra} (Labels was removed 2026-12-07)')
    raw = open(os.path.join(ROOT, 'dist', 'SoulbringerModern.ini')).read()
    old = re.findall(r'^(\w*TextScale|InterfaceFont|NumberFont|CreditsFont|MenuFont|NameFont|TooltipFont|JournalFont|FontPages|FontRedraw|FontFace|FontFile|FontWeight|FontOwnMetrics|CursorScale|HudLayout|\w+FontFace|\w+FontFile|\w+FontWeight)\s*=', raw, re.M)
    if old or re.search(r'^\[(UI|PlaceTextScale)\]', raw, re.M):
        errs.append(f'shipped ini still has 0.2-dev keys: {sorted(set(old))[:8]}')
    for sec, keys in ini.items():
        for k in ('TextHook', 'HudMouse', 'FontPlaces'):
            if k in keys and sec != 'Debug':
                errs.append(f'{k} in [{sec}]: troubleshooting switches belong in [Debug]')
    if ini.get('Debug', {}).get('TextHook') != '1':
        errs.append('shipped ini: [Debug] TextHook is not 1 (the text hook is on for good)')

    def resolve(vals):
        """separate implementation: kinds, every setting's size, the place sizes ts_groups gives"""
        def pct(i):
            own = i
            while i >= 0 and vals.get(names[i], 0) <= 0:
                i = T[i][2]
            v = max(50, min(600, vals[names[i]])) if i >= 0 else 100   # nothing set: the game's own size (ts_pct)
            return min(600, v * 3 // 2) if names[own] == 'Text/JournalTitles' and i != own else v   # headings: 1.5 times the text they follow
        kp = [pct(0)] * 7
        for i, r in enumerate(T):
            if r[3] >= 0:
                kp[r[3]] = pct(i)
        size = {a: 0 for a in sites + loads}
        nset = {}
        for i, r in enumerate(T):
            nset[names[i]] = 0
            if r[4] >= 0 and r[5]:
                for a in r[5]:                           # each place against its own font's kind (fp_site_kind)
                    k = site_kind.get(a, -1)
                    if pct(i) != kp[k if k >= 0 else r[4]]:
                        size[a] = pct(i)
                        nset[names[i]] += 1
        return kp, {n: pct(i) for i, n in enumerate(names)}, size, nset

    def run(vals, over=()):
        inp = [f'I {len(vals)}'] + [f'{k} {v}' for k, v in vals.items()] + [f'IP {a:X} {p}' for a, p in over] + ['IP 0 0']
        out = run_harness(exe, '', inp)
        ig = {r[1]: int(r[2]) for r in out if r[0] == 'IG'}
        ik = [int(r[2]) for r in out if r[0] == 'IK']
        it = {r[1]: (int(r[2]), int(r[3])) for r in out if r[0] == 'IT'}
        size = {int(r[1], 16): int(r[2]) for r in out if r[0] in ('IS', 'IL')}
        im = [list(map(int, r[1:])) for r in out if r[0] == 'IM'][0]
        return ig, ik, it, size, im

    def compare(vals, tag):
        ig, ik, it, size, im = run(vals)
        kp, pc, sz, ns = resolve(vals)
        e = []
        if ik != kp:
            e.append(f'{tag}: kinds {ik}, expected {kp}')
        for n in names:
            if it.get(n) != (pc[n], ns[n]):
                e.append(f'{tag}: {n} {it.get(n)}, expected {(pc[n], ns[n])}')
        bad = [f'{a:06X} {size.get(a)}/{w}' for a, w in sz.items() if size.get(a) != w]
        if bad:
            e.append(f'{tag}: place sizes ' + ', '.join(bad[:5]))
        if im[2] != len(T):
            e.append(f'{tag}: {im[2]} settings in the DLL, {len(T)} parsed')
        return e, ig, ik, it, size, im

    # nothing set: every kind at 100 (the game's own size); only the journal's headings (150) need their own copy
    e, _, ik, _, size, im = compare({}, 'empty')
    errs += e
    if ik != [100] * 7 or {a: v for a, v in size.items() if v} != {0x64E292: 150} or im[0] != 150:
        errs.append(f'empty ini: kinds {ik}, max place size {im[0]} (expected all 100, only the journal headings 150)')
    # a worked case, also checked by hand
    case = {'Text/Size': 150, 'Text/Menus': 250, 'Text/Options': 120, 'Text/Screens': 175,
            'Text/HudLabels': 300, 'Text/PlaceNames': 300, 'Text/Tooltips': 0, 'Text.Foo/Bar': 200}
    e, ig, ik, it, size, im = compare(case, 'case')
    errs += e
    hand = [175, 150, 250, 175, 150, 150, 175]       # journal, tooltip, menu, interface, name(messages), number, credits
    if ik != hand:
        errs.append(f'case: kinds {ik}, by hand {hand}')
    if ig.get('Text.Foo/Bar') != -1:
        errs.append('an unknown setting was taken')
    hand_sets = {'Text/MainMenu': (250, 0), 'Text/Options': (120, 7),
                 'Text/Character': (175, 3),   # its 3 menu-font numbers: 175 vs menus 250 'Text/Conversations': (150, 2), 'Text/HudLabels': (300, 6),
                 'Text/PlaceNames': (300, 1), 'Text/Names': (150, 0)}
    for n, w in hand_sets.items():
        if it.get(n) != w:
            errs.append(f'case: {n} {it.get(n)}, by hand {w}')
    if size.get(0x6721CF) != 300 or im[0] != 300:
        errs.append(f'case: place names by load site {size.get(0x6721CF)}, max {im[0]} (expected 300, 300)')
    # the trade window's texts and the item description's: one size (the game leaves the description's font on
    # Exit, gold and encumbrance when it goes back to the trade window)
    _, _, _, size5, _ = run({'Text/Map': 300, 'Text/Character': 270})
    trade = {a: size5.get(a) for a in (0x443D38, 0x67B4E9, 0x43580B, 0x424765, 0x42478B, 0x4247B1, 0x648250, 0x63F1E2)}
    if set(trade.values()) != {300}:
        errs.append(f'trade window and item description: {[(hex(a), v) for a, v in trade.items()]}, expected all 300')
    # the save name being typed (the entry box's font, place 660017) has the save list's size, not the Menus kind's
    # (2026-12-24: it was small while typing and the right size only in the list afterwards)
    _, _, _, size6, _ = run({'Text/SaveList': 300})
    sl = {a: size6.get(a) for a in (0x64575F, 0x6459B6, 0x645C73, 0x645EEC, 0x660017)}
    if set(sl.values()) != {300}:
        errs.append(f'save list and the save name entry: {[(hex(a), v) for a, v in sl.items()]}, expected all 300')
    # the menu screens' tooltips (42C23E, 42F01E, 43BB1F: "Back", "Compass", "Ring") follow Tooltips, not
    # Screens (until 2026-12-07 an item "Labels" under Screens drew them smaller than the gameplay tooltips)
    _, ik4, it4, size4, _ = run({'Text/Screens': 250, 'Text/Tooltips': 300})
    if any(size4.get(a) for a in (0x42C23E, 0x42F01E, 0x43BB1F)) or ik4[1] != 300 or 'Text/Labels' in it4:
        errs.append(f'menu tooltips: sizes {[size4.get(a) for a in (0x42C23E, 0x42F01E, 0x43BB1F)]} (expected none: the tooltip kind, {ik4[1]}), Labels item {"Text/Labels" in it4}')
    # [PlaceTextScale] override after the items
    _, _, it2, size2, _ = run(case, [(0x4471BB, 175)])
    if size2.get(0x4471BB) != 175 or size2.get(0x64EF68) != 120:
        errs.append(f'override: 4471BB {size2.get(0x4471BB)} (expected 175), 64EF68 {size2.get(0x64EF68)} (expected 120)')
    # the tooltip rules follow the Names item when it is larger than the tooltip kind
    _, _, _, _, im3 = run({"Text/Names": 320})
    if im3[1] != 320:
        errs.append(f'Names=320: tooltip rules size {im3[1]} (expected 320)')
    # random settings against the separate implementation
    rng = random.Random(28)
    for k in range(40):
        vals = {n: rng.choice([0, 0, 0, 80, 100, 150, 200, 250, 300, 700]) for n in rng.sample(names, rng.randint(1, len(names)))}
        e, *_ = compare(vals, f'random {k}')
        errs += e[:2]
    # mutation: the case sets places; the same case without values does not
    if not any(size.values()):
        errs.append('mutation: the worked case set no place')
    # custom font files: face and weight as GDI knows them (the values the DLL used before)
    want = {'SoulbringerText-Regular.ttf': (300, 'Soulbringer Text'), 'SoulbringerUncial-Regular.ttf': (400, 'Soulbringer Uncial'),
            'MedievalSharp-Regular.ttf': (500, 'MedievalSharp'), 'Montserrat-ExtraBold.ttf': (800, 'Montserrat ExtraBold'),
            'Cardo-Bold.ttf': (700, 'Cardo'), 'SoulbringerCredits-Regular.ttf': (400, 'Soulbringer Credits')}
    for f, (w, face) in want.items():
        out = run_harness(exe, '', [f'f {os.path.join(ROOT, "dist", "fonts", f)}'])
        got = [(int(r[1]), ' '.join(r[2:])) for r in out if r[0] == 'FN']
        if got != [(w, face)]:
            errs.append(f'font file {f}: {got} (expected {(w, face)})')
    out = run_harness(exe, '', [f'f {os.path.join(ROOT, "dist", "fonts", "Cardo-OFL.txt")}'])
    if [r for r in out if r[0] == 'FN'] != [['FN', '0', '-']]:
        errs.append('a text file was read as a font')
    print(f"{'ok  ' if not errs else 'FAIL'} text settings: {len(T)} settings in 4 sections over {len(seen)} places (table, shipped ini, no old keys); "
          f"item -> category -> Size, copies only where an item differs from its kind, override, load site, tooltip rules, 40 random settings; font file names"
          + ('' if not errs else ':\n       ' + '\n       '.join(errs[:12])))
    return 1 if errs else 0

def autofit_tests(exe):
    """Auto-fit fix (text_scale.inc tx_autofit_choice, hooked after the game's 0x411634): an enlarged
    label in sizing mode 2 (keep the trial width closest to the target +0x5C) that the game broke onto
    two lines although one line fits is given the one-line box from the game's own layout; nothing
    else changes: fonts at 100%, other modes, a narrow target, text that cannot be one line in the clip,
    a box already one line. Numbers from the options menu at 200% (session 23992: "Tool Tips" box
    75 x 64, line step 32, space 10). Mutation: without the one-line guard a long text is changed."""
    # (label, mode, target, clipW, boxW, boxH, pct, step, space, words, expected (changed, w, h))
    cases = [
        ('Tool Tips at 200%',            2, 3840, 3840, 75, 64, 200, 32, 10, [37, 37], (1, 84, 32)),
        ('Sound FX at 200%',             2, 3840, 3840, 91, 64, 200, 32, 10, [91, 30], (1, 131, 32)),
        ('font at 100% (the game as is)', 2, 3840, 3840, 38, 32, 100, 16, 5, [19, 19], (0, 0, 0)),
        ('sizing mode 1',                1, 3840, 3840, 75, 64, 200, 32, 10, [37, 37], (0, 0, 0)),
        ('narrow target 60',             2, 60, 3840, 75, 64, 200, 32, 10, [37, 37], (0, 0, 0)),
        ('description wider than clip',  2, 3840, 600, 410, 96, 200, 32, 10, [200, 200, 200, 200], (0, 0, 0)),
        ('already one line',             2, 3840, 3840, 83, 32, 200, 32, 10, [83], (0, 0, 0)),
        # one line tall but narrower than the layout's line: the last letter wrapped and was cut (options at 300%, session 6180)
        ('Blood at 300%, box too narrow', 2, 3840, 3840, 124, 48, 300, 48, 15, [129], (1, 129, 48)),
        ('On at 300%, box too narrow',   2, 3840, 3840, 49, 48, 300, 48, 15, [52], (1, 52, 48)),
        ('one line, box wide enough',    2, 3840, 3840, 130, 48, 300, 48, 15, [129], (0, 0, 0)),
    ]
    errs = []
    def run(c, step=None):
        _, m, t, cw, bw, bh, p, st, sp, ws, _ = c
        out = run_harness(exe, '', [f'E {m} {t} {cw} {bw} {bh} {p} {st} {step or st} {sp} {len(ws)} ' + ' '.join(map(str, ws))])
        return tuple(map(int, out[0][1:]))
    for c in cases:
        got = run(c)
        if got != c[-1]:
            errs.append(f'{c[0]}: {got}, expected {c[-1]}')
    # mutation: with the one-line guard off (any height counts as one line), the description (3 lines in its
    # box, 2 at the clip width) would be re-laid out: the guard must be what keeps it
    if run(cases[5], step=10000)[0] != 1:
        errs.append('mutation not caught: the one-line guard made no difference')
    print(f"{'ok  ' if not errs else 'FAIL'} auto-fit fix: enlarged mode-2 labels broken onto two lines get the one-line box (Tool Tips 75x64 -> 84x32, Sound FX); "
          f"one-line boxes narrower than their line widened (Blood 124 -> 129, On 49 -> 52 at 300%); "
          f"unchanged at 100%, in mode 1, with a narrow target, for text wider than its clip, for a box already holding its line; mutation caught"
          + ('' if not errs else ':\n       ' + '\n       '.join(errs)))
    return 1 if errs else 0

def menu_place_tests(exe):
    """Main-menu copyright and save-list date (text_scale.inc, 2026-11-26).
    Copyright: the game puts it at x = W - w*W/768, which at 4K with enlarged text is past the
    left edge (session 24680: w 774 -> x -30); the fix keeps the 1024x768 place: right edge at
    897/1024 of W, bottom at 756/768 of H. At 1024x768 with the original width (365 x 15) it
    lands where the game puts it (x 532 vs the reference ink 536, y 741 vs 739).
    Date: the 200 px "..." limit grows with the largest text size (200% -> 400, 100% stays 200).
    Quest list titles (2026-12-27): the 280 px limit likewise (300% -> 840; session 21984 cut
    "Drive Off Brigand" to "Drive Off Br..." at 280)."""
    cases = [  # (label, W, H, w, h, maxPct, expected x, y, date limit, quest limit)
        ('4K, Eagle Lake at 200% (session 24680)', 3840, 2160, 774, 40, 200, 2589, 2086, 400, 560),
        ('4K, original letters at 200% (session 16048)', 3840, 2160, 720, 40, 200, 2643, 2086, 400, 560),
        ('1024x768, the game as is', 1024, 768, 365, 15, 100, 532, 741, 200, 280),
        ('wider than the screen', 1024, 768, 2000, 15, 300, 0, 741, 600, 840),
        ('below 100% keeps the game\'s limits', 1024, 768, 365, 15, 50, 532, 741, 200, 280),
    ]
    errs = []
    for c in cases:
        got = tuple(map(int, run_harness(exe, '', [f'M {c[1]} {c[2]} {c[3]} {c[4]} {c[5]}'])[0][1:]))
        if got != c[6:]:
            errs.append(f'{c[0]}: {got}, expected {c[6:]}')
    # the 4K results put the line's right edge where the reference has it (897/1024 = 0.876 of the width)
    x, _, _, _ = map(int, run_harness(exe, '', ['M 3840 2160 774 40 200'])[0][1:])
    if abs((x + 774) / 3840 - 897 / 1024) > 0.002:
        errs.append(f'right edge at {(x + 774) / 3840:.3f} of the width, reference 0.876')
    print(f"{'ok  ' if not errs else 'FAIL'} menu places: copyright back at the bottom right (4K: x -30 -> 2589, right edge 0.876 W as at 1024x768); "
          f"save-list date limit 200 px -> 400 at 200%; quest list title limit 280 px -> 840 at 300%"
          + ('' if not errs else ':\n       ' + '\n       '.join(errs)))
    return 1 if errs else 0

def conversation_tests(exe):
    """Conversation screen (ui_layout.inc, 2026-11-26), numbers from session 20048 capture 12 (4K):
    the letterbox bands (0x4B686A, 0-640 x 0-60 and 420-480), the dialogue box (0x456ABD,
    2118-2803 x 296-524) with its text, the portrait (0x4A9195, 2823-3687 x 86-734, i.e. 144 x 144
    canvas units stretched to 864 x 648). Layout on, HudLayout=right: the portrait is square again
    (648 x 648) with its right edge where the HUD's would be (3725.25), the box and its text move
    by the same amount (+259.25), so the 15 px gap stays; glyph and box sizes do not change.
    A frame with the letterbox but no portrait (the game's skipped frames when the dialogue turns
    to its next line) gets nothing drawn by us (the portrait hold was removed 2026-12-06);
    with Layout=0 nothing changes."""
    def quad(x0, y0, x1, y1, uv=False):
        pts = ((x0, y0), (x1, y0), (x1, y1), (x0, y0), (x1, y1), (x0, y1))
        return [f'{x} {y} 0.0001 0.99999' + (' 0.1 0.1' if uv else '') for x, y in pts]
    def frame(portrait=True, bands=True):
        f = ['F']
        if bands:
            f += ['B 004B686A 4D 6'] + quad(0, 0, 3840, 270) + ['B 004B686A 4D 6'] + quad(0, 1890, 3840, 2160)
        f += ['R', 'B 00456ABD 4D 6'] + quad(2118, 296, 2803, 524)
        if portrait:
            f += ['B 004A9195 6F 6'] + quad(2823, 86, 3687, 734)
        f += ['b 0042B0BC 4F 6'] + quad(2700, 470, 2783, 498, True) + ['R', 'e']
        return f
    def run(layout, frames):
        inp = ['S 3840 2160', 'H 2', 'A 0', f'L {layout}', 'T 100', 'Q 0 0 0'] + sum(frames, [])
        out = subprocess.run([exe], input='\n'.join(inp) + '\n', capture_output=True, text=True).stdout.split('\n')
        blocks, held, i = [], [], 0
        while i < len(out):
            if out[i].startswith('B '):
                n = int(out[i].split()[1]); blocks.append([tuple(map(float, l.split())) for l in out[i + 1:i + 1 + n]]); i += n + 1
            else:
                if out[i].startswith('HQ '):
                    held.append(tuple(out[i].split()[1:]))
                i += 1
        return blocks, held
    def xr(b):
        return (round(min(p[0] for p in b), 2), round(max(p[0] for p in b), 2))
    errs = []
    blocks, held = run(1, [frame(), frame(portrait=False), frame(portrait=False, bands=False)])
    # frame 1: bands 0,1; box 2; portrait 3; glyph 4
    if xr(blocks[3]) != (3077.25, 3725.25):
        errs.append(f'portrait at {xr(blocks[3])}, expected (3077.25, 3725.25)')
    if xr(blocks[2]) != (2377.25, 3062.25):
        errs.append(f'dialogue box at {xr(blocks[2])}, expected (2377.25, 3062.25)')
    if xr(blocks[4]) != (2959.25, 3042.25):
        errs.append(f'text at {xr(blocks[4])}, expected (2959.25, 3042.25)')
    if xr(blocks[0]) != (0.0, 3840.0):
        errs.append(f'letterbox at {xr(blocks[0])}, expected the full width')
    if held:
        errs.append(f'quads drawn by us {held}, expected none (no portrait hold)')
    blocks0, held0 = run(0, [frame(), frame(portrait=False)])
    if xr(blocks0[3]) != (2823.0, 3687.0) or xr(blocks0[2]) != (2118.0, 2803.0) or held0:
        errs.append(f'Layout=0: portrait {xr(blocks0[3])}, box {xr(blocks0[2])}, held {held0}: expected the game\'s, none held')
    print(f"{'ok  ' if not errs else 'FAIL'} conversation: portrait square at the top right (864x648 -> 648x648, right edge 3725), dialogue box and text "
          f"moved with it (+259, sizes kept), nothing drawn in a skipped portrait frame; Layout=0 untouched"
          + ('' if not errs else ':\n       ' + '\n       '.join(errs)))
    return 1 if errs else 0

def wide_bar_tests(exe):
    """Widescreen bar ([Interface] Hud=extended = Hud=right + the native 16:9 bar; docs/WIDESCREEN_HUD_PLAN.md, wide_hud.inc). A frame
    as in session 3368 capture 19 (4K): column tiles, the three bar tiles (tpage74 rows 192-255 / 96-159 / 16-79),
    the two orb-top sprites, the compass, health at 118 of 147 texels, mana full, the enemy's health, the
    enemy's name. With the bar on: the tiles and fills are taken out (zero width) and drawn again from slot F3
    (bar 0-3840 x 1890-2160, texture rows 16-80 of 1024; fills where the longer gauges are, 265 texels when
    full); the left orb top and the compass move 960 px left, the right orb top stays, the name moves with the
    enemy gauge; HudMouse maps every drawn bar point back to the game's. Off (16:10, Hud=split, Layout=0,
    Hud=right): nothing drawn, nothing moved. With SBM_GAME_DIR: the texture rebuilt from the game's pages
    matches the prototype (and a changed texel is caught)."""
    W, H = 3840, 2160
    def q(x0, y0, x1, y1, u0=0.0, v0=0.0, u1=0.0, v1=0.0):
        pts = ((x0, y0, u0, v0), (x1, y0, u1, v0), (x1, y1, u1, v1), (x0, y0, u0, v0), (x1, y1, u1, v1), (x0, y1, u0, v1))
        return [f'{x} {y} 0.0001 0.99999 {u} {v}' for x, y, u, v in pts]
    def frame(sw, sh):
        sx, sy = sw / 640, sh / 480
        def c(x0, y0, x1, y1, *uv):
            return q(x0 * sx, y0 * sy, x1 * sx, y1 * sy, *uv)
        f = ['F', 'b 004B686A 49 6'] + c(536.667, 0, 640, 240, 132/256, 0, 1, 1)
        f += ['b 004B686A 49 6'] + c(536.667, 240, 640, 420, 0, 0, 123/256, 191/256)
        f += ['b 004B686A 4A 6'] + c(0, 420, 213.333, 480, 0, 192/256, 1, 1)
        f += ['b 004B686A 4A 6'] + c(213.333, 420, 426.667, 480, 0, 96/256, 1, 160/256)
        f += ['b 004B686A 4A 6'] + c(426.667, 420, 640, 480, 0, 16/256, 1, 80/256)
        f += ['b 004A9195 4A 6'] + c(27.5, 405.938, 78.333, 420, 33/256, 177/256, 93/256, 191/256)       # orb top, left
        f += ['b 004A9195 4A 6'] + c(560.833, 405.938, 611.667, 420, 161/256, 1/256, 221/256, 15/256)    # orb top, right
        f += ['b 004A9195 59 6'] + q(182.64, 1853.33, 458.75, 2129.44, 12/256, 12/256, 51/256, 51/256)  # compass (square)
        f += ['b 004B686A 4D 6'] + c(162.667, 431.333, 261.667, 446.889, 0, 0, 118/256, 13.06/256)        # health 118/147
        f += ['b 004B686A 4D 6'] + c(162.667, 455.778, 286.5, 471.333, 0, 16.9/256, 146.9/256, 30/256)    # mana full
        f += ['b 004B686A 4D 6'] + c(355.167, 455.778, 387.667, 471.333, 0, 0, 38.9/256, 13.06/256)       # enemy health
        f += ['b 0042B0BC 50 6'] + q(2436 * sw / W, 1968 * sh / H, 2452 * sw / W, 1990 * sh / H, 0.1, 0.1, 0.12, 0.12)  # name glyph
        return f + ['R', 'e']
    def run(sw, sh, hud=2, aspect=0.0, layout=1, wide=1, extra=(), orb=0):
        inp = [f'S {sw} {sh}', f'H {hud}', f'A {aspect}', f'L {layout}', 'T 100', 'Q 0 1 1', f'w {wide}', f'OT {orb}'] + frame(sw, sh) + list(extra)
        out = subprocess.run([exe], input='\n'.join(inp) + '\n', capture_output=True, text=True).stdout.split('\n')
        blocks, hq, other, i = [], [], [], 0
        while i < len(out):
            if out[i].startswith('B '):
                n = int(out[i].split()[1]); blocks.append([tuple(map(float, l.split())) for l in out[i + 1:i + 1 + n]]); i += n + 1
            else:
                if out[i].startswith('HQ '): hq.append([float(x) if k else x for k, x in enumerate(out[i].split()[1:])])
                elif out[i][:2] in ('U ', 'P '): other.append(out[i].split())
                i += 1
        return blocks, hq, other
    def xr(b):
        return (round(min(p[0] for p in b), 2), round(max(p[0] for p in b), 2))
    def near(a, b, tol=0.05):
        return all(abs(x - y) <= tol for x, y in zip(a, b))
    errs = []
    blocks, hq, _ = run(W, H)
    # blocks: 0,1 column; 2-4 bar tiles; 5,6 orb tops; 7 compass; 8-10 fills; 11 glyph
    for k in (2, 3, 4, 8, 9, 10):
        if xr(blocks[k])[0] != xr(blocks[k])[1]:
            errs.append(f'game quad {k} not taken out: x {xr(blocks[k])}')
    if [h[0] for h in hq] != ['F3'] * 4:
        errs.append(f'drawn by us: {[h[0] for h in hq]}, expected the bar and three fills from slot F3')
    else:
        if not near(hq[0][1:], (0, 3840, 1890, 2160, 0, 1, 16 / 1024, 80 / 1024), 0.01):
            errs.append(f'bar quad {hq[0][1:]}, expected x 0-3840, y 1890-2160, u 0-1, v 16/1024-80/1024')
        n0 = 206 + 0.2 * 265 / 147                      # the health fill starts at texel 195.2 of the game's bar
        want = (n0 * 3.75, (n0 + 265 * 118 / 147) * 3.75, 1941, 2011, 0, 265 * 118 / 147 / 1024, 96 / 1024, (96 + 13.06) / 1024)
        if not near(hq[1][1:], want, 0.02):
            errs.append(f'health fill {hq[1][1:]}, expected {tuple(round(x, 4) for x in want)}')
        if not near(hq[2][1:3], (n0 * 3.75, (n0 + 265 * 146.9 / 147) * 3.75), 0.05) or not near(hq[2][7:9], ((96 + 16.9) / 1024, (96 + 30) / 1024), 0.0005):
            errs.append(f'mana fill {hq[2][1:]}, expected full length from {n0 * 3.75:.2f}, tpage77 rows 16.9-30')
        e0 = 553 + 0.2 * 265 / 147
        if not near(hq[3][1:3], (e0 * 3.75, (e0 + 265 * 38.9 / 147) * 3.75), 0.05):
            errs.append(f'enemy fill {hq[3][1:3]}, expected from {e0 * 3.75:.2f}')
    if not near(xr(blocks[5]), (123.75, 352.5)) or not near(xr(blocks[6]), (3483.75, 3712.5)):
        errs.append(f'orb tops at {xr(blocks[5])} and {xr(blocks[6])}, expected (123.75, 352.5) and (3483.75, 3712.5)')
    cc, cw = (1062.47 + 1338.57) / 2 - 960, (1338.57 - 1062.47) * 0.75   # the compass at its 4:3 size (x 4.5 / 6 about its centre, 2026-12-25)
    if not near(xr(blocks[7]), (cc - cw / 2 - 0.02, cc + cw / 2 + 0.02), 0.1):
        errs.append(f'compass at {xr(blocks[7])}, expected 960 px left of Hud=right, at its 4:3 size ({cc - cw / 2:.2f}-{cc + cw / 2:.2f})')
    gx = (xr(blocks[11])[0] + xr(blocks[11])[1]) / 2
    o = (3840 - (640 - 2444 / 6) * 4.5 - 960) / 3.75
    want = (553 + (o - 426) * 265 / 147) * 3.75
    if abs(gx - want) > 0.1:
        errs.append(f'enemy name glyph centre {gx:.2f}, expected {want:.2f} (moved with the enemy gauge)')
    # HudMouse: every point of the drawn bar maps back to the game's; the centre orb is at the screen centre
    pts = [(x * 6, y * 4.5) for x in range(0, 641, 8) for y in (410, 422, 450, 479)]
    _, _, fw = run(W, H, extra=[f'P {x} {y}' for x, y in pts])
    _, _, bk = run(W, H, extra=[f'U {float(d[1])} {y} 1 1' for d, (x, y) in zip(fw, pts)])
    bad = [f'({x / 6:.0f},{y / 4.5:.0f}) -> {float(d[1]):.1f} -> {b[1]} {float(b[2]) / 6:.2f}' for (x, y), d, b in zip(pts, fw, bk)
           if b[1] != ('2' if x / 6 >= 536.667 and y / 4.5 < 420 else '1') or abs(float(b[2]) - x) > 0.05]
    if bad: errs.append('round trip: ' + ', '.join(bad[:6]))
    _, _, c = run(W, H, extra=['P 1920 2025', 'U 1 2100 1 1', 'U 3839 2100 1 1'])
    if abs(float(c[0][1]) - 1920) > 0.05: errs.append(f'centre orb drawn at {c[0][1]}, expected the screen centre 1920')
    if c[1][1] != '1' or abs(float(c[1][2]) / 6 - 0.0) > 0.5: errs.append(f'left screen edge maps to {c[1]}, expected the bar\'s left end (canvas ~0)')
    # aspect cap 16:9 on 21:9: the bar fills the capped area
    _, hqc, _ = run(2560, 1080, aspect=16 / 9)
    if not hqc or not near(hqc[0][1:3], (320, 2240), 0.05): errs.append(f'21:9 capped to 16:9: bar {hqc[:1]}, expected x 320-2240')
    # off: nothing drawn, nothing moved
    for label, kw in (('16:10', dict(sw=1920, sh=1200)), ('Hud=split', dict(hud=1)), ('Layout=0', dict(layout=0)), ('Hud=right', dict(wide=0))):
        sw, sh = kw.pop('sw', W), kw.pop('sh', H)
        b2, h2, _ = run(sw, sh, **kw)
        ref, _, _ = run(sw, sh, **{**kw, 'wide': 0})
        if h2 or [xr(b) for b in b2] != [xr(b) for b in ref]:
            errs.append(f'{label}: drew {len(h2)} quads or moved things')
    # [Fixes] HudOrbTops (orb_tops.inc, experimental): the two orb-top sprites taken out and drawn again from
    # slot F3 after the bar and fills, on the bar's texel grid (columns 33-94 and 929-990, rows 1-16 of 1024);
    # the compass untouched; off (OT 0) or without the wide bar: the game's sprites as before
    ob, ohq, _ = run(W, H, orb=1)
    ref, _, _ = run(W, H)
    oerrs = []
    if xr(ob[5])[0] != xr(ob[5])[1] or xr(ob[6])[0] != xr(ob[6])[1]:
        oerrs.append(f'orb-top sprites not taken out: x {xr(ob[5])}, {xr(ob[6])}')
    if [h[0] for h in ohq] != ['F3'] * 6:
        oerrs.append(f'drawn by us: {[h[0] for h in ohq]}, expected the bar, three fills and two orb tops from slot F3')
    else:
        for h, c0, c1, x0, x1 in ((ohq[4], 33, 94, 123.75, 352.5), (ohq[5], 929, 990, 3483.75, 3712.5)):
            want = (x0, x1, 1826.72, 1890, c0 / 1024, c1 / 1024, 1 / 1024, 16 / 1024)
            if not near(h[1:], want, 0.02):
                oerrs.append(f'orb top {h[1:]}, expected {tuple(round(x, 5) for x in want)}')
    if xr(ob[7]) != xr(ref[7]): oerrs.append(f'compass moved by the orb-top fix: {xr(ob[7])} vs {xr(ref[7])}')
    if [xr(b) for k, b in enumerate(ob) if k not in (5, 6)] != [xr(b) for k, b in enumerate(ref) if k not in (5, 6)]:
        oerrs.append('the orb-top fix changed other quads')
    print(f"{'ok  ' if not oerrs else 'FAIL'} orb tops (HudOrbTops=1, Hud=extended): both sprites drawn again from slot F3 on the bar's texel grid "
          f"(columns 33-94 / 929-990, rows 1-16), compass and other quads unchanged"
          + ('' if not oerrs else ':\n       ' + '\n       '.join(oerrs[:10])))
    errs += oerrs
    # every layout (HudOrbTops=1 without the wide bar): the orb-top sprites taken out and drawn again from
    # slot 4A (in the bar's bucket: unsmoothed like the bar) where the game placed them, with the texture
    # coordinates widened by one texel (60 x 14 -> 61 x 15, 1:1 on the bar); every other quad unchanged;
    # OT 0: as drawn
    uerrs = []
    def uvr(b):
        return (round(min(p[2] for p in b), 2), round(max(p[2] for p in b), 2), round(min(p[3] for p in b), 2), round(max(p[3] for p in b), 2))
    def yr(b):
        return (round(min(p[1] for p in b), 2), round(max(p[1] for p in b), 2))
    for hud, name in ((1, 'split'), (2, 'right'), (3, 'center'), (0, 'stretched')):
        fb, fq, _ = run(W, H, hud=hud, wide=0, orb=1, extra=['UV 1'])
        gb, gq, _ = run(W, H, hud=hud, wide=0, orb=0, extra=['UV 1'])
        if uvr(gb[5]) != (33, 93, 177, 191) or uvr(gb[6]) != (161, 221, 1, 15) or gq:
            uerrs.append(f'{name}, HudOrbTops=0: orb-top texels {uvr(gb[5])}, {uvr(gb[6])}, {len(gq)} quads of ours; expected the game\'s, none')
        if xr(fb[5])[0] != xr(fb[5])[1] or xr(fb[6])[0] != xr(fb[6])[1]:
            uerrs.append(f'{name}: orb-top sprites not taken out: x {xr(fb[5])}, {xr(fb[6])}')
        if [h[0] for h in fq] != ['4A', '4A']:
            uerrs.append(f'{name}: drawn by us {[h[0] for h in fq]}, expected the two orb tops from slot 4A')
        else:
            for h, g, t in ((fq[0], gb[5], (33, 94, 177, 192)), (fq[1], gb[6], (161, 222, 1, 16))):
                want = xr(g) + yr(g) + tuple(x / 256 for x in t)
                if not near(h[1:], want, 0.02):
                    uerrs.append(f'{name}: orb top {h[1:]}, expected {tuple(round(x, 5) for x in want)} (where the game placed it, 61 x 15 texels)')
        if [xr(b) for k, b in enumerate(fb) if k not in (5, 6)] != [xr(b) for k, b in enumerate(gb) if k not in (5, 6)] or \
           [uvr(b) for k, b in enumerate(fb) if k not in (5, 6)] != [uvr(b) for k, b in enumerate(gb) if k not in (5, 6)]:
            uerrs.append(f'{name}: other quads changed')
    print(f"{'ok  ' if not uerrs else 'FAIL'} orb tops, every layout (HudOrbTops=1): drawn again from slot 4A in the bar's bucket where the game placed them, "
          f"61 x 15 texels instead of 60 x 14 (split, right, center, stretched), other quads unchanged; 0 = the game's"
          + ('' if not uerrs else ':\n       ' + '\n       '.join(uerrs[:10])))
    errs += uerrs
    # the shipped art (dist/hud, user 2026-12-06): exactly the bar the copy runs rebuild (same checksums)
    hdir = os.path.join(ROOT, 'dist', 'hud')
    a = subprocess.run([exe], input=f'a {hdir}\n', capture_output=True, text=True).stdout.split()
    am = subprocess.run([exe], input=f'N 1\na {hdir}\n', capture_output=True, text=True).stdout.split()
    mp = open(os.path.join(ROOT, 'src', 'wide_hud_map.inc')).read()
    want = [re.search(rf'#define {n}\s+0x([0-9A-F]+)u', mp).group(1) for n in ('WH_BAR_FNV', 'WH_FILL_FNV')]
    if a[1:3] != want: errs.append(f'shipped art dist/hud: checksums {a[1:3]}, expected {want} (the bar the copy runs make)')
    if am[1:3] == want: errs.append('mutation not caught: a changed texel of the shipped art gave the same checksums')
    for f in ('tpage_wide_A.b16', 'tpage_wide_B.b16', 'tpage77_wide.b16', 'README.txt'):
        if f'dist/hud/{f}' not in open(os.path.join(ROOT, 'make_release.sh')).read():
            errs.append(f'make_release.sh does not pack dist/hud/{f}')
    note = ', shipped art = the rebuilt bar'
    # the HD extended bar ([Textures] Hud, 2026-12-26): the split layout, from HD art and from HD pages
    for kk in (2, 4, 8):
        kr = subprocess.run([exe], input=f'HK {kk}\n', capture_output=True, text=True).stdout.split()
        if kr != ['HK', str(kk), '0', '0', '0']: errs.append(f'HD extended bar at {kk}x: {kr}, expected HK {kk} 0 0 0 (every texel read back through wh_uv)')
    km = subprocess.run([exe], input='N 1\nHK 4\n', capture_output=True, text=True).stdout.split()
    if km[:3] == ['HK', '4', '0']: errs.append('mutation not caught: a changed HD art texel was not found through wh_uv')
    if 'dist/textures_hud.txt' not in open(os.path.join(ROOT, 'make_release.sh')).read():
        errs.append('make_release.sh does not pack dist/textures_hud.txt')
    hl = [l.split('#')[1].strip() for l in open(os.path.join(ROOT, 'dist', 'textures_hud.txt'), encoding='utf-8') if re.match(r'[0-9a-f]{16}\s', l)]
    if sorted(hl) != sorted(f'tpage{n}.{e}' for n in range(73, 78) for e in ('b16', 'bin')):
        errs.append(f'dist/textures_hud.txt: {hl}, expected tpage73-77 .b16 and .bin')
    th = open(os.path.join(ROOT, 'src', 'texture_hd.inc'), encoding='utf-8').read()
    hh = dict((l.split('#')[1].strip(), l[:16]) for l in open(os.path.join(ROOT, 'dist', 'textures_hud.txt'), encoding='utf-8') if re.match(r'[0-9a-f]{16}\s', l))
    wd = open(os.path.join(ROOT, 'src', 'wide_hud_hd.inc'), encoding='utf-8').read()
    for n, d in (('tpage74.b16', 'WH_HD_T74'), ('tpage77.b16', 'WH_HD_T77')):
        if not re.search(rf'#define {d} 0x{hh.get(n, "?")}ull', wd): errs.append(f'wide_hud_hd.inc: {d} is not the hash of {n} in textures_hud.txt')
    if subprocess.run([sys.executable, '-B', os.path.join(ROOT, 'tools', 'hud_art.py'), 'selftest'], capture_output=True, text=True).returncode:
        errs.append('tools/hud_art.py selftest failed')
    note += ', HD bar layout at 2x/4x/8x (art and pages)'
    # the texture from the game's own pages (the fallback)
    gdir = os.environ.get('SBM_GAME_DIR')
    if gdir:
        d = os.path.join(gdir, 'data')
        r = subprocess.run([exe], input=f'k {d}\n', capture_output=True, text=True).stdout.split()
        m = subprocess.run([exe], input=f'N 1\nk {d}\n', capture_output=True, text=True).stdout.split()
        if r[:2] != ['k', '0']: errs.append(f'texture from the game\'s pages: {r}, expected result 0 (checksums match)')
        if m[:2] != ['k', '1']: errs.append(f'mutation not caught: a changed tpage74 texel gave {m[:2]}')
        if r[4:] != a[3:]: errs.append(f'probe texels: game pages {r[4:]}, shipped art {a[3:]}')
        note += ', fallback rebuilt from the game\'s pages (checksums match; a changed texel caught)'
    else:
        note += ' (fallback check skipped: set SBM_GAME_DIR)'
    print(f"{'ok  ' if not errs else 'FAIL'} widescreen bar: tiles and fills taken out and drawn again from slot F3 (bar 0-3840, fills on the longer gauges), "
          f"orb top/compass -960 px, enemy name with its gauge, HudMouse round trip, centre orb at 1920, capped 21:9; off at 16:10, split, Layout=0" + note
          + ('' if not errs else ':\n       ' + '\n       '.join(errs[:10])))
    return 1 if errs else 0

def char_columns_test(exe):
    """The character screen's stat columns (text_spacing.inc ts_char; user, 2026-12-25: "centre them"): with WideTextLines=1
    a top label ("Strength"), a bottom label ("Hit Points") and a value ("9/9") of the first column, as the game places them
    (session 4896 at 2880x2160: rects x 201..376, 194..383, 260..316), go onto the column's centre (canvas 65.111 = 293.0 px
    at 2880x2160); the labels' glyph cells' middle onto their boxes' (canvas 25.78 / 395.22), the value stays at its height.
    At 2880x2160 (native 4:3) and at 3840x2160 (the 4:3 menu pillarboxed, game x stretched by 4/3). "Advancement Points"
    (not in a column), another menu screen and WideTextLines=0: the game's place."""
    U = [('Strength', 201, 87, 376, 131, 8, 95.069, 1), ('Hit Points', 194, 1754, 383, 1798, 9, 1762.069, 2),
         ('9/9', 260, 167, 316, 211, 3, 177.769, 3), ('Advancement Points', 178, 1349, 557, 1393, 17, 1357.069, 0)]
    errs = []
    def run(W, screen=6, ts=1):
        k = W / 2880; H = 2160
        f = ['F']
        for i, m in enumerate(('66', '67', '68', '69', '6A', '6B')):
            x0 = (i % 3) * W / 3; y0 = (i // 3) * H / 2
            pts = ((x0, y0), (x0 + W / 3, y0), (x0 + W / 3, y0 + H / 2), (x0, y0), (x0 + W / 3, y0 + H / 2), (x0, y0 + H / 2))
            f += [f'b 004B686A {m} 6'] + [f'{x} {y} 0.0001 0.99999 0 0' for x, y in pts]
        for j, (name, l, t, r, b, n, gy, _) in enumerate(U):
            L, R = l * k, r * k; w = (R - L) / n
            gl = [(round(L + w * g) - 0.031, gy, w, 29.763) for g in range(n)]   # on whole pixels less 0.031, as the game's
            f += [f'TG 45{j}0B120 {round(L)} {t} {round(R)} {b} 0 {round(x + 0.031)} {round(y + 0.031)} {round(h)} {name.replace(" ", "_")}' for x, y, w2, h in gl]
            f += [f'b 0042B0BC 50 {6 * n}']
            for x, y, w2, h in gl:
                f += [f'{a} {c} 0 1 0.5 0.5' for a, c in ((x, y), (x + w2, y), (x + w2, y + h), (x, y), (x + w2, y + h), (x, y + h))]
            f += ['R']
        inp = [f'S {W} {H}', 'H 2', 'A 0', 'L 1', 'T 100', 'Q 0 1 1', 'w 0', 'WM 0 1 66', f'WA {screen} 0', f'TS {ts}'] + f + ['e']
        out = subprocess.run([exe], input='\n'.join(inp) + '\n', capture_output=True, text=True).stdout.split('\n')
        blocks, i = [], 0
        while i < len(out):
            if out[i].startswith('B '):
                n = int(out[i].split()[1]); blocks.append([tuple(map(float, l.split()[:2])) for l in out[i + 1:i + 1 + n]]); i += n + 1
            else: i += 1
        res = {}
        for name, *_, n, gy, kind in [(u[0], u[5], u[6], u[7]) for u in U]:
            bl = [bb for bb in blocks if len(bb) == 6 * n][-1]
            res[name] = ((min(p[0] for p in bl) + max(p[0] for p in bl)) / 2, min(p[1] for p in bl))
        return res
    for W in (2880, 3840):
        m = (lambda X: X) if W == 2880 else (lambda X: 480 + 0.75 * X)     # game x -> screen: native 4:3, or the pillarboxed menu
        k = W / 2880
        got, off = run(W), run(W, ts=0)
        for name, l, t, r, b, n, gy, kind in U:
            cx, top = got[name]; cx0, top0 = off[name]
            ax = m(65.111 * W / 640) if kind else cx0          # the column's centre, or the game's place
            ay = top0 + ((25.78 if kind == 1 else 395.22) * 4.5 - (gy + 29.763 / 2) if kind in (1, 2) else 0)
            if abs(cx - ax) > 0.6 or abs(top - ay) > 0.6: errs.append(f'{W}x2160 {name}: centre x {cx:.2f}, top {top:.2f}; expected {ax:.2f}, {ay:.2f}')
        other = run(W, screen=2)
        for name, *_ in U:
            if abs(other[name][0] - off[name][0]) > 0.6 or abs(other[name][1] - off[name][1]) > 0.6: errs.append(f'{W}x2160 another screen: {name} moved to {other[name]}, game {off[name]}')
    print(f"{'ok  ' if not errs else 'FAIL'} character screen columns: labels and values centred on their column's box (labels also up and down), "
          f"at 2880x2160 and 3840x2160; other texts, other screens and WideTextLines=0 as the game puts them" + ('' if not errs else ':\n       ' + '\n       '.join(errs[:10])))
    return 1 if errs else 0

def enemy_name_test(exe):
    """The enemy's name on the bottom bar (text_spacing.inc ts_enemy, ui_layout.inc wh_line; 2026-12-24): "Brigand" as in
    session 28528 capture 1 (4K, 16xY at HudLabels 300 %, seven glyphs on one font page, in one batch with nothing else
    here). With WideTextLines=1 it is moved as one line, the game's letter pitch kept, its centre on the name box's centre
    (bar texel 499.5 = canvas 416.25) and its glyph cells' middle at canvas 438.78, with Hud=right and with Hud=extended
    (where it moved each letter by its own centre along the 1.8 times longer enemy gauge: "B R I G A N D"). With
    WideTextLines=0 nothing of this applies (each glyph by its centre, as before)."""
    W, H = 3840, 2160
    sx, sy = W / 640, H / 480
    def tile(x0, y0, x1, y1, u0=0.0, v0=0.0, u1=0.0, v1=0.0):
        pts = ((x0, y0, u0, v0), (x1, y0, u1, v0), (x1, y1, u1, v1), (x0, y0, u0, v0), (x1, y1, u1, v1), (x0, y1, u0, v1))
        return [f'{x * sx} {y * sy} 0.0001 0.99999 {u} {v}' for x, y, u, v in pts]
    def quad(x, y, w, h):
        pts = ((x, y), (x + w, y), (x + w, y + h), (x, y), (x + w, y + h), (x, y + h))
        return [f'{a} {b} 0 1 0.5 0.5' for a, b in pts]
    rect = (2409, 1954, 2571, 2002)
    glyphs = [(2408.969, 1962.969, 24.063, 33.063), (2432.969, 1965.969, 24.063, 30.063), (2456.969, 1965.969, 12.063, 27.063),
              (2468.969, 1962.969, 27.063, 33.063), (2495.969, 1962.969, 27.063, 30.063), (2522.969, 1965.969, 24.063, 30.063),
              (2546.969, 1962.969, 23.063, 33.063)]
    f = ['F', 'b 004B686A 49 6'] + tile(536.667, 0, 640, 240, 132/256, 0, 1, 1)
    f += ['b 004B686A 4A 6'] + tile(0, 420, 213.333, 480, 0, 192/256, 1, 1)
    f += ['b 004B686A 4A 6'] + tile(213.333, 420, 426.667, 480, 0, 96/256, 1, 160/256)
    f += ['b 004B686A 4A 6'] + tile(426.667, 420, 640, 480, 0, 16/256, 1, 80/256)
    f += [f'TG 4553CDE0 {rect[0]} {rect[1]} {rect[2]} {rect[3]} 0 {round(x + 0.031)} {round(y + 0.031)} {round(h)} Brigand' for x, y, w, h in glyphs]
    f += [f'b 0042B0BC 50 {6 * len(glyphs)}'] + sum((quad(*g) for g in glyphs), []) + ['R', 'e']
    def run(wide, ts):
        inp = [f'S {W} {H}', 'H 2', 'A 0', 'L 1', 'T 100', 'Q 0 1 1', f'w {wide}', 'OT 0', f'TS {ts}'] + f
        out = subprocess.run([exe], input='\n'.join(inp) + '\n', capture_output=True, text=True).stdout.split('\n')
        blocks, i = [], 0
        while i < len(out):
            if out[i].startswith('B '):
                n = int(out[i].split()[1]); blocks.append([tuple(map(float, l.split()[:2])) for l in out[i + 1:i + 1 + n]]); i += n + 1
            else:
                i += 1
        text = [b for b in blocks if len(b) == 6 * len(glyphs)]
        if not text: return None
        b = text[-1]
        return [(min(p[0] for p in b[6 * k:6 * k + 6]), min(p[1] for p in b[6 * k:6 * k + 6])) for k in range(len(glyphs))]
    def wh_fwd(X):                                  # wide_hud.inc's bar map at 4K (Hud=right's bar starts at 960, 3.75 px per texel)
        ko = (0, 173, 195, 342, 426, 573, 594, 768); kn = (0, 173, 206, 471, 553, 818, 850, 1024)
        o = (X - 960) / 3.75
        for i in range(1, 8):
            if o <= ko[i]: return (kn[i - 1] + (o - ko[i - 1]) * (kn[i] - kn[i - 1]) / (ko[i] - ko[i - 1])) * 3.75
        return (kn[7] + o - ko[7]) * 3.75
    errs = []
    right = lambda x: 960 + 0.75 * x                # map_right at 4K
    centre = (rect[0] + rect[2]) / 2
    box = right(416.25 * sx)                        # the name box's centre with Hud=right: 2833.125
    mid = (min(round(y + 0.031) for x, y, w, h in glyphs) + max(round(y + 0.031) for x, y, w, h in glyphs) + 33) / 2   # ts_mid: 1981
    dy = 438.78 * sy - mid
    for wide in (0, 1):
        name = 'extended' if wide else 'right'
        got = run(wide, 1)
        to = wh_fwd(box) if wide else box
        want = [(x + to - centre, y + dy) for x, y, w, h in glyphs]
        if got is None: errs.append(f'{name}: the name not drawn'); continue
        bad = [(k, tuple(round(v, 2) for v in a), tuple(round(v, 2) for v in b)) for k, (a, b) in enumerate(zip(got, want))
               if abs(a[0] - b[0]) > 0.02 or abs(a[1] - b[1]) > 0.02]
        if bad: errs.append(f'{name}: glyphs (k, got, expected) {bad[:3]}')
        pitch = [round(got[k + 1][0] - got[k][0], 2) for k in range(len(got) - 1)]
        gp = [round(glyphs[k + 1][0] - glyphs[k][0], 2) for k in range(len(glyphs) - 1)]
        if pitch != gp: errs.append(f'{name}: letter pitch {pitch}, expected the game\'s {gp}')
        c = (got[0][0] + got[-1][0] + glyphs[-1][2]) / 2 - (glyphs[0][0] + glyphs[-1][0] + glyphs[-1][2]) / 2 + centre   # its rect's centre, drawn
        if abs(c - to) > 0.02: errs.append(f'{name}: centre {c:.2f}, expected the box\'s {to:.2f}')
        # WideTextLines=0: each glyph by its own centre, nothing centred or raised
        off = run(wide, 0)
        if off is None: errs.append(f'{name}, WideTextLines=0: the name not drawn'); continue
        def own(x, w):
            X = right(x + w / 2)
            return (wh_fwd(X) if wide else X) - w / 2
        want0 = [(own(x, w), y) for x, y, w, h in glyphs]
        if any(abs(a[0] - b[0]) > 0.05 or abs(a[1] - b[1]) > 0.02 for a, b in zip(off, want0)):
            errs.append(f'{name}, WideTextLines=0: {[tuple(round(v, 2) for v in a) for a in off[:3]]}, expected {[tuple(round(v, 2) for v in b) for b in want0[:3]]}')
    print(f"{'ok  ' if not errs else 'FAIL'} enemy name: \"Brigand\" (session 28528) moved as one line, the game's pitch kept, centred on its box "
          f"and its middle at canvas 438.78, with Hud=right and Hud=extended; WideTextLines=0 as before"
          + ('' if not errs else ':\n       ' + '\n       '.join(errs[:10])))
    return 1 if errs else 0

def hud_texels_test(exe):
    """[Fixes] HudTexels (hud_texels.inc, experimental): a gameplay frame at 4K, Hud=right, with the HUD tiles'
    texture coordinates as the game sets them (session 8816 capture 4: each tile samples one texel less than
    the space it fills, e.g. the column's lower tile 123 x 191 texels in 124 x 192). With HT 1 every such tile
    samples its full texels (the far edge one texel on), positions unchanged; the gauge fill and the orb-top
    sprite are left alone; HT 0 keeps the game's coordinates."""
    W, H = 3840, 2160
    sx, sy = W / 640, H / 480
    def c(x0, y0, x1, y1, u0, v0, u1, v1):
        pts = ((x0, y0, u0, v0), (x1, y0, u1, v0), (x1, y1, u1, v1), (x0, y0, u0, v0), (x1, y1, u1, v1), (x0, y1, u0, v1))
        return [f'{x * sx} {y * sy} 0.0001 0.99999 {u / 256} {v / 256}' for x, y, u, v in pts]
    f = ['F', 'b 004B686A 49 6'] + c(536.667, 0, 640, 240, 132, 0, 255, 255)            # column, upper
    f += ['b 004B686A 49 6'] + c(536.667, 240, 640, 420, 0, 0, 123, 191)               # column, lower
    f += ['b 004B686A 4A 6'] + c(0, 420, 213.333, 480, 0, 192, 255, 255)               # bar tiles
    f += ['b 004B686A 4A 6'] + c(213.333, 420, 426.667, 480, 0, 96, 255, 159)
    f += ['b 004B686A 4A 6'] + c(426.667, 420, 640, 480, 0, 16, 255, 79)
    f += ['b 004B686A 4B 6'] + c(543.333, 73.125, 570.833, 93.75, 140, 78, 172, 99)    # selector
    f += ['b 004B686A 4D 6'] + c(162.667, 431.333, 261.667, 446.889, 0, 0, 118, 13.06)  # health fill
    f += ['b 004A9195 4A 6'] + c(27.5, 405.938, 78.333, 420, 33, 177, 93, 191)         # orb top (a sprite)
    f += ['R', 'e']
    def run(ht):
        inp = [f'S {W} {H}', 'H 2', 'A 0', 'L 1', 'T 100', 'Q 0 1 1', 'w 0', 'OT 0', f'HT {ht}', 'UV 1'] + f
        out = subprocess.run([exe], input='\n'.join(inp) + '\n', capture_output=True, text=True).stdout.split('\n')
        blocks, i = [], 0
        while i < len(out):
            if out[i].startswith('B '):
                n = int(out[i].split()[1]); blocks.append([tuple(map(float, l.split())) for l in out[i + 1:i + 1 + n]]); i += n + 1
            else:
                i += 1
        return blocks
    def uvr(b):
        return (round(min(p[2] for p in b), 2), round(max(p[2] for p in b), 2), round(min(p[3] for p in b), 2), round(max(p[3] for p in b), 2))
    on, off = run(1), run(0)
    want_on = [(132, 256, 0, 256), (0, 124, 0, 192), (0, 256, 192, 256), (0, 256, 96, 160), (0, 256, 16, 80), (140, 173, 78, 100), (0, 118, 0, 13.06), (33, 93, 177, 191)]
    want_off = [(132, 255, 0, 255), (0, 123, 0, 191), (0, 255, 192, 255), (0, 255, 96, 159), (0, 255, 16, 79), (140, 172, 78, 99), (0, 118, 0, 13.06), (33, 93, 177, 191)]
    names = ['column upper', 'column lower', 'bar left', 'bar middle', 'bar right', 'selector', 'health fill', 'orb-top sprite']
    errs = []
    if len(on) != 8 or len(off) != 8:
        errs.append(f'{len(on)} / {len(off)} buffers, expected 8')
    else:
        for k in range(8):
            if uvr(on[k]) != want_on[k]: errs.append(f'HT 1, {names[k]}: texels {uvr(on[k])}, expected {want_on[k]}')
            if uvr(off[k]) != want_off[k]: errs.append(f'HT 0, {names[k]}: texels {uvr(off[k])}, expected the game\'s {want_off[k]}')
            if [p[:2] for p in on[k]] != [p[:2] for p in off[k]]: errs.append(f'{names[k]}: moved by HudTexels')
    print(f"{'ok  ' if not errs else 'FAIL'} HUD texels (HudTexels=1): column, bar and selector tiles sample their full texels "
          f"(123 x 191 -> 124 x 192 etc.), positions unchanged, gauge fill and orb-top sprite left alone; 0 = the game's"
          + ('' if not errs else ':\n       ' + '\n       '.join(errs[:10])))
    return 1 if errs else 0


def menu_texels_test(exe):
    """[Fixes] MenuTexels (hud_texels.inc, experimental): a menu frame at 4K (inventory, session 5100) with the six
    background tiles as the game sets them (255 x 255 texels in 256 x 256 of space) and the red gauge fill. MT 1:
    the tiles sample 256 x 256, so a texel of the bar is as large as one of the orbs and fills drawn over it, and
    neighbouring tiles join without a gap; positions, the fill and the orb sprites unchanged. MT 0, or a gameplay
    frame with HT 0: the game's coordinates."""
    W, H = 3840, 2160
    sx, sy = W / 640, H / 480
    def c(x0, y0, x1, y1, u0, v0, u1, v1):
        pts = ((x0, y0, u0, v0), (x1, y0, u1, v0), (x1, y1, u1, v1), (x0, y0, u0, v0), (x1, y1, u1, v1), (x0, y1, u0, v1))
        return [f'{x * sx} {y * sy} 0.0001 0.99999 {u / 256} {v / 256}' for x, y, u, v in pts]
    f = ['F']
    for k, m in enumerate(('66', '67', '68', '69', '6A', '6B')):
        x0 = (k % 3) * 213.333; y0 = (k // 3) * 240
        f += [f'b 004B686A {m} 6'] + c(x0, y0, x0 + 213.333, y0 + 240, 0, 0, 255, 255)
    f += ['b 004B686A 4D 6'] + c(162.667, 431.333, 286.5, 446.889, 0, 0, 146.9, 13.06)  # health fill
    f += ['b 004A9195 6A 6'] + c(293.333, 420, 346.667, 480, 96, 192, 159, 255)         # centre orb
    f += ['R', 'e']
    game = ['F', 'b 004B686A 4A 6'] + c(0, 420, 213.333, 480, 0, 192, 255, 255) + ['R', 'e']
    def run(mt, ht, frame, layout=1):
        inp = [f'S {W} {H}', f'H {layout}', 'A 0', 'L 1', 'T 100', 'Q 0 1 1', 'w 0', 'MO 0', f'HT {ht}', f'MT {mt}', 'UV 1'] + frame
        out = subprocess.run([exe], input='\n'.join(inp) + '\n', capture_output=True, text=True).stdout.split('\n')
        blocks, i = [], 0
        while i < len(out):
            if out[i].startswith('B '):
                n = int(out[i].split()[1]); blocks.append([tuple(map(float, l.split())) for l in out[i + 1:i + 1 + n]]); i += n + 1
            else:
                i += 1
        return blocks
    def r(b, j): return (round(min(p[j] for p in b), 2), round(max(p[j] for p in b), 2))
    errs = []
    for layout in (1, 2):
        on, off = run(1, 1, f, layout), run(0, 1, f, layout)
        if len(on) != 8 or len(off) != 8:
            errs.append(f'{len(on)} / {len(off)} buffers, expected 8'); continue
        for k in range(6):
            if r(on[k], 2) + r(on[k], 3) != (0, 256, 0, 256): errs.append(f'MT 1, tile {k + 1}: texels {r(on[k], 2) + r(on[k], 3)}')
            if r(off[k], 2) + r(off[k], 3) != (0, 255, 0, 255): errs.append(f'MT 0, tile {k + 1}: texels {r(off[k], 2) + r(off[k], 3)}')
        for k in (6, 7):
            if on[k] != off[k]: errs.append(f'{("health fill", "centre orb")[k - 6]}: changed by MenuTexels')
        if [[p[:2] for p in b] for b in on] != [[p[:2] for p in b] for b in off]: errs.append('something moved')
        # one texel of the bar (tile 5) against one of the orb's space (53.333 units = 64 texels), in pixels
        t = r(on[4], 0); o = r(on[7], 0)
        if abs((t[1] - t[0]) / 256 - (o[1] - o[0]) / 64) > 0.001: errs.append('bar and orb texels differ in size')
    # the loading screen's lights (caller 4240DD, quads as in session 5988): centred in their sockets with MT 1, the game's places with MT 0.
    # sockets: middle in picture texels; the visible disc sits (2.75, 2.28) px right of and below its quad's middle at 4K
    f2 = f[:1 + 6 * 7] + [l for x, y in ((445, 392.344), (3330, 392.344), (250, 1038.5), (3525, 1038.5), (445, 1687.5), (3330, 1687.5))
                        for l in ['b 004240DD 4D 6'] + c(x / sx, y / sy, (x + 100) / sx, y / sy + 18.75, 0, 0, 255, 255)] + ['R', 'e']
    on, off, socket = run(1, 1, f2), run(0, 1, f2), ((99, 103.5), (676, 103.5), (60, 255.5), (715, 255.5), (99, 410.5), (676, 410.5))
    if len(on) != 12 or len(off) != 12: errs.append(f'lights: {len(on)} / {len(off)} buffers, expected 12')
    else:
        for k, (u, v) in enumerate(socket):
            (x0, x1), (y0, y1) = r(on[6 + k], 0), r(on[6 + k], 1); (a0, a1), (b0, b1) = r(off[6 + k], 0), r(off[6 + k], 1)
            dx, dy = (x0 + x1) / 2 + 2.75 - 480 - u * 3.75, (y0 + y1) / 2 + 2.28 - v * 2160 / 512
            if abs(dx) > 0.6 or abs(dy) > 0.6: errs.append(f'light {k + 1}: {dx:+.2f}, {dy:+.2f} px off its socket')
            if abs(a0 - x0 - 2.625) > 0.03 or abs(b0 - y0 - (4.85 if k in (2, 3) else 0)) > 0.03: errs.append(f'light {k + 1}: moved by {x0 - a0:.2f}, {y0 - b0:.2f}')
            if abs((x1 - x0) - (a1 - a0)) > 0.02 or abs((y1 - y0) - (b1 - b0)) > 0.02: errs.append(f'light {k + 1}: size changed')
    if r(run(1, 0, game)[0], 2) != (0, 255): errs.append('gameplay tile changed by MenuTexels')
    if r(run(0, 1, game)[0], 2) != (0, 256): errs.append('gameplay tile not left to HudTexels')
    print(f"{'ok  ' if not errs else 'FAIL'} menu texels (MenuTexels=1): the six background tiles sample 256 x 256 (the game: 255 x 255), positions, "
          f"gauge fill and orb sprite unchanged, the loading screen's lights in the middle of their sockets; gameplay tiles follow HudTexels only; 0 = the game's"
          + ('' if not errs else ':\n       ' + '\n       '.join(errs[:10])))
    return 1 if errs else 0


def wide_menus_test(exe):
    """[Interface] WideMenus (wide_menus.inc, experimental): the main menu's six tiles as the game draws them, the
    top left one (slot 66) recognised as the main menu's. Two strips of 128 texels and the two patches over the
    handle bar's old ends are drawn from slot F4, on the picture's own texel grid; nothing of the game's moves.
    16:10: the strips are cut at the screen edge; 21:9: they end at 16:9, also inside a 16:9 MaxAspect. Nothing
    with WM 0, the texture not written, another menu, MenuTexels 0, Layout 0, at 4:3, or in gameplay."""
    def c(W, H, x0, y0, x1, y1, u1=255, v1=255, v0=0):
        pts = ((x0, y0, 0, v0), (x1, y0, u1, v0), (x1, y1, u1, v1), (x0, y0, 0, v0), (x1, y1, u1, v1), (x0, y1, 0, v1))
        return [f'{x * W / 640} {y * H / 480} 0.0001 0.99999 {u / 256} {v / 256}' for x, y, u, v in pts]
    def menu(W, H):
        f = ['F']
        for k, m in enumerate(('66', '67', '68', '69', '6A', '6B')):
            x0 = (k % 3) * 213.3333; y0 = (k // 3) * 240
            f += [f'b 004B686A {m} 6'] + c(W, H, x0, y0, x0 + 213.3333, y0 + 240)
        return f + ['R', 'e']
    def run(W, H, wm='1 1 66', mt=1, layout=1, cap=0, frame=None, hud=1):
        inp = [f'S {W} {H}', f'H {hud}', f'A {cap}', f'L {layout}', 'T 100', 'Q 0 1 1', 'w 0', f'MT {mt}', f'WM {wm}'] + (frame or menu(W, H))
        out = subprocess.run([exe], input='\n'.join(inp) + '\n', capture_output=True, text=True).stdout.split('\n')
        game = [l for l in out if not l.startswith('HQ ')]
        return [(l.split()[1], [float(x) for x in l.split()[2:]]) for l in out if l.startswith('HQ ')], game
    def near(a, b, t): return len(a) == len(b) and all(abs(x - y) <= t for x, y in zip(a, b))
    errs = []
    def check(what, got, W, H, strip):
        """strip: how many texels of each strip are visible"""
        t, ty = H / 576, H / 512; L = W / 2 - 384 * t
        want = [((-strip, 0), (0, 512), (128 - strip, 128), (0, 512)), ((768, 768 + strip), (0, 512), (128, 128 + strip), (0, 512)),
                ((0, 32), (234, 279), (256, 288), (0, 45)), ((736, 768), (234, 279), (288, 320), (0, 45))]
        if [g[0] for g in got] != ['F4'] * 4: errs.append(f'{what}: drew {[g[0] for g in got]}, expected two strips and two patches (F4)'); return
        for n, g, (x, y, u, v) in zip(('left strip', 'right strip', 'left patch', 'right patch'), got, want):
            if not near(g[1][:4], (L + x[0] * t, L + x[1] * t, y[0] * ty, y[1] * ty), 0.1): errs.append(f'{what}, {n}: at {g[1][:4]}')
            if not near(g[1][4:], [k / 512 for k in u + v], 0.0002): errs.append(f'{what}, {n}: texels {[k * 512 for k in g[1][4:]]}')
            # the first column and row must not start on a texel border (it rounds to the neighbour: a thin line)
            if not (0.01 < g[1][4] * 512 - u[0] < 0.06 and 0.01 < g[1][6] * 512 - v[0] < 0.06): errs.append(f'{what}, {n}: samples from texel {g[1][4] * 512:.4f}, {g[1][6] * 512:.4f}, on a border')
            # ... and every pixel column still shows its own texel
            px0, px1, u0, u1 = g[1][0], g[1][1], g[1][4] * 512, g[1][5] * 512
            for px in range(int(px0 + 0.999), int(px1 - 0.001) + 1):
                tx = u0 + (px - px0) * (u1 - u0) / (px1 - px0); art = u[0] + (px - px0) / t
                if int(tx) != int(art + 0.002): errs.append(f'{what}, {n}: pixel column {px} shows texel {int(tx)}, expected {int(art + 0.002)}'); break
    on, game = run(3840, 2160); check('4K', on, 3840, 2160, 128)
    for hud in (0, 2, 3): check(f'4K, HUD layout {hud}', run(3840, 2160, hud=hud)[0], 3840, 2160, 128)
    check('slot 69 (tiles in other slots)', run(3840, 2160, frame=['F'] + [l.replace('A 66 ', 'A 6X ').replace('A 69 ', 'A 66 ').replace('A 6X ', 'A 69 ') for l in menu(3840, 2160)[1:]], wm='1 1 69')[0], 3840, 2160, 128)
    check('16:10', run(1920, 1200)[0], 1920, 1200, (1920 - 1600) / 2 / (1200 / 576))
    check('21:9', run(3440, 1440)[0], 3440, 1440, 128)
    check('21:9, MaxAspect 16:9', run(3440, 1440, cap=16 / 9)[0], 3440, 1440, 128)
    two, _ = run(3840, 2160, frame=menu(3840, 2160) * 2)
    if len(two) != 8: errs.append(f'two frames: {len(two)} quads, expected 8')
    # the options screen: the same strips, no patches; another screen's art is never drawn beside it
    opt = run(3840, 2160, wm='1 1 66\nWA 2 2')[0]
    if len(opt) != 2 or opt != on[:2]: errs.append(f'options: {opt}, expected the two strips where the main menu has them')
    # the load/save list: the strips and two 90-texel patches over the old frame's sides; 4:3 where the strips do not fit whole
    def ls(W, H, cap=0): return run(W, H, wm='1 1 66\nWA 3 3', cap=cap)[0]
    for W, H, cap in ((3840, 2160, 0), (1920, 1080, 0), (3440, 1440, 0), (3440, 1440, 16 / 9), (1366, 768, 0)):
        g = ls(W, H, cap); t, L = H / 576, W / 2 - 384 * H / 576; ty = H / 512
        want = [(-128, 0, 0, 128), (768, 896, 128, 256), (0, 90, 256, 346), (678, 768, 346, 436)]
        if len(g) != 4: errs.append(f'load/save {W}x{H} cap {cap}: {len(g)} quads, expected 4'); continue
        for q, (a, b, u0, u1) in zip(g, want):
            lo, hi = max(L + a * t, 0), min(L + b * t, W)
            if not near(q[1], (lo, hi, 0, 512 * ty, u0 / 512 + (lo - L - a * t) / t / 512, u1 / 512 - (L + b * t - hi) / t / 512, 0, 1), 0.1) or not near(q[1][4:6], (u0 / 512 + (lo - L - a * t) / t / 512, u1 / 512 - (L + b * t - hi) / t / 512), 0.0003):
                errs.append(f'load/save {W}x{H}: {q}, expected texels {a}-{b}')
    # the loading screen: the strips and four patches of 4 texels over the picture's bright edge columns, meeting at row 256
    for W, H in ((3840, 2160), (1920, 1080), (3440, 1440), (1920, 1200)):
        g = run(W, H, wm='1 1 66\nWA 4 4')[0]; t, ty, L = H / 576, H / 512, W / 2 - 384 * H / 576
        if len(g) != 6 or [q[0] for q in g] != ['F4'] * 6: errs.append(f'loading {W}x{H}: {len(g)} quads, expected 6'); continue
        if g[:2] != run(W, H)[0][:2]: errs.append(f'loading {W}x{H}: strips not where the main menu has them')
        for q, (u, x, y, v) in zip(g[2:], ((256, 0, 106, 150), (260, 764, 106, 150), (264, 0, 256, 136), (268, 764, 256, 136))):
            if not near(q[1][:4], (L + x * t, L + (x + 4) * t, y * ty, (y + v) * ty), 0.1) or not near(q[1][4:], (u / 512, (u + 4) / 512, 0, v / 512), 0.0002): errs.append(f'loading {W}x{H}: patch {q}, expected texels {x}, {y}')
    for W, H, cap in ((1920, 1200, 0), (3440, 1440, 1.6), (1600, 1200, 0)):
        if ls(W, H, cap): errs.append(f'load/save {W}x{H} cap {cap}: drawn, the frame would be cut off')
    for wa in ('2 1', '1 2', '2 0', '0 1', '3 1', '2 3', '4 3', '1 4'):
        if run(3840, 2160, wm=f'1 1 66\nWA {wa}')[0]: errs.append(f'screen and art {wa}: drawn, expected the 4:3 menu')
    off, ogame = run(3840, 2160, wm='0 1 66')
    if game != ogame: errs.append("the game's own quads changed")
    for what, got in (('WM 0', off), ('texture not written', run(3840, 2160, wm='1 0 66')[0]), ('another menu', run(3840, 2160, wm='1 1 0')[0]),
                      ('MenuTexels 0', run(3840, 2160, mt=0)[0]), ('Layout 0', run(3840, 2160, layout=0)[0]), ('4:3', run(1600, 1200)[0]),
                      ('gameplay', run(3840, 2160, frame=['F', 'b 004B686A 4A 6'] + c(3840, 2160, 0, 420, 213.333, 480, v0=192) + ['R', 'e'])[0])):
        if any(g[0] == 'F4' for g in got): errs.append(f'{what}: drawn, expected the 4:3 menu')
    # the game's fade quad (caller 428253) covers the strips too; on another menu it stays in the 4:3 picture
    def xr(out, n):
        blocks, i = [], 0
        while i < len(out):
            if out[i].startswith('B '):
                k = int(out[i].split()[1]); xs = [float(l.split()[0]) for l in out[i + 1:i + 1 + k]]; blocks.append((min(xs), max(xs))); i += k
            i += 1
        return blocks[n] if len(blocks) > n else None
    W, H = 3840, 2160
    fade = menu(W, H)[:-2] + ['R', 'b 00428253 4D 6'] + c(W, H, 0, 0, 640, 480) + ['R', 'e']
    for wm, want in (('1 1 66', (0, 3840)), ('1 1 0', (480, 3360)), ('0 1 66', (480, 3360)), ('1 1 66\nWA 2 2', (0, 3840))):
        g = xr(run(W, H, wm=wm, frame=fade)[1], 6)
        if not g or not near(g, want, 0.1): errs.append(f'fade quad with WM {wm}: x {g}, expected {want}')
    # the mouse: from the middle into both strips and back; the game's cursor follows the picture and waits at its edges,
    # the sprite (2 px left of the game's point) is drawn at the real mouse
    def mouse(moves, wm='1 1 66', cur=100):
        fr = []
        for dx in moves: fr += menu(W, H)[:-1] + ['e', f'D {dx} 0 0 0']
        inp = [f'S {W} {H}', 'H 2', 'A 0', 'L 1', 'T 100', 'Q 0 1 1', 'w 0', 'MT 1', f'WM {wm}', 'C 1920 900'] + fr
        out = subprocess.run([exe], input='\n'.join(inp) + '\n', capture_output=True, text=True).stdout.split('\n')
        x = int([l for l in out if l.startswith('D ')][-1].split()[1])
        s = [f'b 004A9195 52 6'] + c(W, H, (x - 2) / 6, 100, (x + 30) / 6, 100 + 32 / 4.5)
        out = subprocess.run([exe], input='\n'.join(inp + menu(W, H)[:-2] + s + ['R', 'e']) + '\n', capture_output=True, text=True).stdout.split('\n')
        return x, xr(out, -1)[0] + 2
    for moves, gx, real in (([0], 1920, 1920), ([-600], 1120, 1320), ([-1440], 0, 480), ([-1700], 0, 220), ([-3000], 0, 0), ([-3000, 100], 0, 100),
                            ([-3000, 780], 400, 780), ([1440], 3839, 3360), ([5000], 3839, 3839), ([5000, -779], 3440, 3060)):
        x, at = mouse(moves)
        if abs(x - gx) > 1 or abs(at - real) > 1.5: errs.append(f'mouse {moves}: game cursor {x}, drawn at {at:.1f}; expected {gx} and {real}')
    x, at = mouse([-1700], wm='1 1 0')
    if x != 220: errs.append(f'mouse on another menu: game cursor {x}, expected 220 (untouched)')
    # the art that ships (dist/menus): every page the DLL asks for is there, whole, opaque where it is drawn, and packed
    import re
    want = set(re.findall(r'"(\w+\.b16)"', open(os.path.join(ROOT, 'src', 'wide_menus.inc'), encoding='utf-8').read()))
    d = os.path.join(ROOT, 'dist', 'menus')
    have = {f for f in os.listdir(d) if f.endswith('.b16')} if os.path.isdir(d) else set()
    if want != have: errs.append(f'dist/menus has {sorted(have)}, the DLL loads {sorted(want)}')
    for f in sorted(want & have):
        b = open(os.path.join(d, f), 'rb').read()
        if len(b) != 131072: errs.append(f'dist/menus/{f}: {len(b)} bytes, not one page'); continue
        cols, rows = (64, 45) if f == 'fe_wide_rod.b16' else (180, 256) if f.startswith('ls_patch') else (256, 256)
        if any(not b[(y * 256 + x) * 2 + 1] & 0x80 for y in range(rows) for x in range(cols)): errs.append(f'dist/menus/{f}: see-through texels')
    if 'cp dist/menus/*.b16' not in open(os.path.join(ROOT, 'make_release.sh'), encoding='utf-8').read(): errs.append('make_release.sh does not pack dist/menus')
    main_c = open(os.path.join(ROOT, 'src', 'soulbringer_modern.c'), encoding='utf-8').read()
    if not 0 < main_c.find('    wm_hook(idx, a);') < main_c.find('    tl_hook(idx, frame);'): errs.append('wm_hook must see the upload before HD textures change it')
    print(f"{'ok  ' if not errs else 'FAIL'} wide menus (WideMenus=1): main menu with two 128-texel strips and the two handle-bar patches, options screen with the strips, load/save list with its frame moved out (16:9 and wider only), loading screen with strips and edge patches, from slot F4 on the picture's texel grid "
          f"(4K, every HUD layout, 21:9, cut at 16:10), the game's quads unchanged; the fade and the mouse reach over the strips; the art in dist/menus whole and packed; 4:3 as before with 0, no art, another menu, MenuTexels=0, Layout=0, at 4:3"
          + ('' if not errs else ':\n       ' + '\n       '.join(errs[:10])))
    return 1 if errs else 0


def wm_cover(q, L, t, ty, P, A):
    """a 16:9 menu drawn in pieces (wide_menus.inc): every texel of the wide picture (1024 x 512) drawn exactly once,
    from the right place: rows 0-431 from the last drawing piece holding it (the game's tile slot 66-6B there, the
    piece's picture column) unless one of our art quads holds it (slot F4 at its texel), rows 432-511 the bar (F4).
    q: the harness's HQ quads; P: (wide, width, picture, picture width, y0, y1, flags), A: (x0, x1, y0, y1, u, v)."""
    def want(x, r):
        if r >= 432: return ('F4', x, r) if x < 256 else ('F4', 256 + x % 256, 80 * (x // 256 - 1) + r - 432)
        for a in A:
            if a[0] <= x < a[1] and a[2] <= r < a[3]: return ('F4', a[4] + x - a[0], a[5] + r - a[2])
        for w, n, pc, pn, y0, y1, fl in reversed(P):
            if fl & 1 and w <= x < w + n and y0 <= r < y1:
                c = pc + x - w
                return ('%X' % (0x66 + (r // 256) * 3 + c // 256), c % 256, r % 256)
        return None
    got, errs = {}, []
    for m, v in q:
        side = 512 if m == 'F4' else 256
        x0, x1 = round((v[0] - L) / t + 128), round((v[1] - L) / t + 128); y0, y1 = round(v[2] / ty), round(v[3] / ty)
        u0, w0 = v[4] * side, v[6] * side
        for x in range(x0, x1):
            for r in range(y0, y1):
                s = (m, int(u0 + x - x0 + 0.5), int(w0 + r - y0 + 0.5))
                if (x, r) in got:
                    if len(errs) < 6: errs.append(f'wide texel {x}, row {r} drawn twice: {got[(x, r)]} and {s}')
                got[(x, r)] = s
    bad = 0
    for x in range(1024):
        for r in range(512):
            w = want(x, r); g = got.get((x, r))
            if g != w or w is None:
                bad += 1
                if bad <= 6: errs.append(f'wide texel {x}, row {r}: drawn {g}, expected {w}')
    if bad > 6: errs.append(f'... {bad} texels wrong in all')
    return errs

def wide_journal_test(exe):
    """[Interface] WideMenus, the quest journal (wide_menus.inc, Prototype V3 chosen 2026-12-17): the book's edges 128
    texels out, the page's frame 82 texels out each side. The game's own tiles are drawn again in four moved pieces
    (cut at the tiles' edges, from the slots it drew them from), our four stretches and the bar from slot F4. A sprite on
    the page moves with its piece, text and the background stay; the entry's text is wrapped 164 texels wider and moved
    with its piece by its left edge; the mouse gives the game the point where its own picture has that part.
    4:3, WideMenus=0, Layout=0, MenuTexels=0 and another screen: none of this."""
    W, H = 3840, 2160
    def c(x0, y0, x1, y1, u0=0, v0=0, u1=255, v1=255):
        pts = ((x0, y0, u0, v0), (x1, y0, u1, v0), (x1, y1, u1, v1), (x0, y0, u0, v0), (x1, y1, u1, v1), (x0, y1, u0, v1))
        return [f'{x * W / 640} {y * H / 480} 0.0001 0.99999 {u / 256} {v / 256}' for x, y, u, v in pts]
    def tiles():
        f = ['F']
        for k, m in enumerate(('66', '67', '68', '69', '6A', '6B')):
            x0 = (k % 3) * 213.3333; y0 = (k // 3) * 240
            f += [f'b 004B686A {m} 6'] + c(x0, y0, x0 + 213.3333, y0 + 240)
        return f
    def run(f, wm='1 1 66\nWA 9 9', S=(W, H), mt=1, layout=1, pre=()):
        inp = [f'S {S[0]} {S[1]}', 'H 2', 'A 0', f'L {layout}', 'T 100', 'Q 0 1 1', 'w 1', 'MT ' + str(mt), f'WM {wm}'] + list(pre) + f + ['R', 'e']
        out = subprocess.run([exe], input='\n'.join(inp) + '\n', capture_output=True, text=True).stdout.split('\n')
        blocks, i = [], 0
        while i < len(out):
            if out[i].startswith('B '):
                k = int(out[i].split()[1]); xs = [float(l.split()[0]) for l in out[i + 1:i + 1 + k]]; blocks.append((min(xs), max(xs))); i += k
            i += 1
        return [(l.split()[1], [float(x) for x in l.split()[2:]]) for l in out if l.startswith('HQ ')], blocks, out
    def near(a, b, t): return len(a) == len(b) and all(abs(x - y) <= t for x, y in zip(a, b))
    errs = []
    t, ty = H / 576, H / 512; L = W / 2 - 384 * t
    JP = ((0, 96, 0, 96, 0, 432, 7), (142, 153, 96, 153, 0, 432, 7), (377, 300, 249, 300, 0, 432, 7), (759, 117, 549, 117, 0, 432, 7), (922, 102, 666, 102, 0, 432, 7))
    JA = ((96, 142, 0, 432, 0, 0), (295, 377, 0, 432, 46, 0), (677, 759, 0, 432, 128, 0), (876, 922, 0, 432, 210, 0))
    sprite = ['b 004A9195 52 6'] + c(600 * 640 / 768, 200, 610 * 640 / 768, 220)        # a mark on the page, picture column 600
    q, b, _ = run(tiles() + sprite)
    errs += ['4K: ' + e for e in wm_cover(q, L, t, ty, JP, JA)]
    if len(b) < 7 or not near(b[6], (L + (600 + 82) * t, L + (610 + 82) * t), 0.2): errs.append(f'the page sprite at {b[6] if len(b) > 6 else None}, expected 82 texels right of picture column 600')
    if len(b) < 6 or any(x[0] != x[1] for x in b[:6]): errs.append(f'the game\'s tiles not hidden: {b[:6]}')
    # the art that ships for it
    for f in ('qst_wide_top.b16', 'qst_wide_bottom.b16', 'qst_wide_bar.b16'):
        p = os.path.join(ROOT, 'dist', 'menus', f)
        if not os.path.isfile(p) or os.path.getsize(p) != 131072: errs.append(f'dist/menus/{f} missing or not one page')
    # not with 4:3, WideMenus 0, another screen, MenuTexels 0, Layout 0
    for what, kw in (('4:3', dict(S=(1600, 1200))), ('WM 0', dict(wm='0 1 66\nWA 9 9')), ('another screen', dict(wm='1 1 66\nWA 5 5')),
                     ('MenuTexels 0', dict(mt=0)), ('Layout 0', dict(layout=0)), ('art not written', dict(wm='1 1 66\nWA 9 0'))):
        q2, b2, _ = run(tiles() + sprite, **kw)
        if any(x[0] in ('66', '67', '68', '69', '6A', '6B') for x in q2): errs.append(f'{what}: the game\'s tiles drawn again')
        sw = kw.get('S', (W, H)); tt = sw[1] / 576; LL = sw[0] / 2 - 384 * tt
        if len(b2) > 6 and 'S' not in kw and kw.get('layout', 1) and abs(b2[6][0] - (LL + 600 * tt)) > 0.2: errs.append(f'{what}: the page sprite moved to {b2[6]}')
    # the entry wrapped wider: 460 + 164 texels at the page's slope 0.75 (the 4:3 journal: 1725)
    for wm, w in (('1 1 66\nWA 9 9', 2340), ('0 1 66\nWA 9 9', 1725), ('1 1 66\nWA 5 5', 1725)):
        got = run([f'JW 3 2565 1'], wm=wm, pre=['JS 1'])[2]
        got = [l for l in got if l.startswith('JW ')]
        if not got or got[0].split()[1] != str(w): errs.append(f'entry wrap with WM {wm!r}: {got[:1]}, expected {w}')
    # the mouse: the real point -> the game's (canvas x 0..640 = the screen)
    def mouse(moves, wm='1 1 66\nWA 9 9'):
        fr = []
        for dx in moves: fr += tiles() + ['e', f'D {dx} 0 0 0']
        inp = [f'S {W} {H}', 'H 2', 'A 0', 'L 1', 'T 100', 'Q 0 1 1', 'w 0', 'MT 1', f'WM {wm}', 'C 1920 900'] + fr
        out = subprocess.run([exe], input='\n'.join(inp) + '\n', capture_output=True, text=True).stdout.split('\n')
        return int([l for l in out if l.startswith('D ')][-1].split()[1])
    for real, pic in ((L + 400 * t, 400), (L + 682 * t, 600), (L + 100 * t, 182), (L + 200 * t, 249), (L + 590 * t, 549), (L - 100 * t, 28), (L + 828 * t, 700)):
        gx = mouse([round(real - 1920)]); g = gx / W * 768
        if abs(g - pic) > 0.6: errs.append(f'mouse at picture {(real - L) / t:.0f}: the game got picture {g:.1f}, expected {pic}')
    gx = mouse([round(L + 682 * t - 1920)], wm='1 1 66\nWA 5 5')
    if abs(gx / W * 768 - 682) > 0.6: errs.append(f'mouse on another screen: {gx}')
    print(f"{'ok  ' if not errs else 'FAIL'} wide journal (WideMenus=1): the game's tiles again in four moved pieces from their own slots, four stretches and the bar from F4, a page sprite moved with its piece, "
          f"the entry wrapped 164 texels wider, the mouse mapped back piece by piece; none of it at 4:3, with WM 0, another screen, MenuTexels 0, Layout 0, no art"
          + ('' if not errs else ':\n       ' + '\n       '.join(errs[:12])))
    return 1 if errs else 0


def wide_spell_test(exe):
    """[Interface] WideMenus, the spell book (wide_menus.inc, Prototype V16 chosen 2026-12-16, pages from V17): the orb
    band stays; the right panel's top, the list's title box (its old place: plain plate from 128 texels left) and
    everything below the band from the grid on move 128 texels right, drawn again from the game's own slots (cut at the
    tiles' edges); our band ends, left art, black patches and bar from slot F4. Sprites and text move with the part of
    the picture they are on (the band's and the margin's stay); the mouse gives the game the point where its own picture
    has that part (the left art: the picture's margin); the sharp move slots (MenuHudOrbs) follow the list.
    4:3, WideMenus=0, another screen: none of this."""
    W, H = 3840, 2160
    def c(x0, y0, x1, y1, u0=0, v0=0, u1=255, v1=255):
        pts = ((x0, y0, u0, v0), (x1, y0, u1, v0), (x1, y1, u1, v1), (x0, y0, u0, v0), (x1, y1, u1, v1), (x0, y1, u0, v1))
        return [f'{x * W / 640} {y * H / 480} 0.0001 0.99999 {u / 256} {v / 256}' for x, y, u, v in pts]
    def pc(p0, r0, p1, r1, **k): return c(p0 * 640 / 768, r0 * 480 / 512, p1 * 640 / 768, r1 * 480 / 512, **k)   # picture texels
    def tiles():
        f = ['F']
        for k, m in enumerate(('66', '67', '68', '69', '6A', '6B')):
            x0 = (k % 3) * 213.3333; y0 = (k // 3) * 240
            f += [f'b 004B686A {m} 6'] + c(x0, y0, x0 + 213.3333, y0 + 240)
        return f
    def run(f, wm='1 1 66\nWA 10 10', S=(W, H), pre=()):
        inp = [f'S {S[0]} {S[1]}', 'H 2', 'A 0', 'L 1', 'T 100', 'Q 0 1 1', 'w 1', 'MT 1', f'WM {wm}'] + list(pre) + f + ['R', 'e']
        out = subprocess.run([exe], input='\n'.join(inp) + '\n', capture_output=True, text=True).stdout.split('\n')
        blocks, i = [], 0
        while i < len(out):
            if out[i].startswith('B '):
                k = int(out[i].split()[1]); xs = [float(l.split()[0]) for l in out[i + 1:i + 1 + k]]; blocks.append((min(xs), max(xs))); i += k
            i += 1
        return [(l.split()[1], [float(x) for x in l.split()[2:]]) for l in out if l.startswith('HQ ')], blocks, out
    def near(a, b, t): return len(a) == len(b) and all(abs(x - y) <= t for x, y in zip(a, b))
    errs = []
    t, ty = H / 576, H / 512; L = W / 2 - 384 * t
    MP = ((128, 642, 0, 642, 0, 100, 7), (898, 126, 642, 126, 0, 100, 7), (397, 120, 141, 120, 80, 100, 5), (525, 120, 269, 120, 80, 100, 7),
          (278, 746, 22, 746, 100, 432, 7), (0, 278, 0, 22, 100, 432, 4), (0, 128, 0, 1, 0, 100, 4), (770, 128, 641, 1, 0, 100, 4))
    MA = ((0, 128, 0, 100, 0, 0), (770, 898, 0, 100, 128, 0), (0, 256, 100, 432, 0, 100), (256, 278, 100, 432, 230, 100),
          (278, 308, 427, 432, 224, 300), (308, 338, 427, 432, 224, 300), (338, 368, 427, 432, 224, 300))
    # sprites (picture texels) and how far they should move; then text quads the text code does not place
    things = [((300, 20, 310, 30), 0, 'a sprite on the orb band'), ((300, 85, 310, 95), 128, 'on the title box'), ((700, 30, 710, 40), 128, 'on the panel\'s top'),
              ((500, 200, 510, 210), 128, 'below the band'), ((60, 131, 80, 148), 128, 'a grid icon'), ((5, 200, 15, 210), 0, 'on the picture\'s left margin'),
              ((160, 85, 170, 95), 0, 'on the plate left of the box'), ((244, 428, 268, 442), 128, 'the list\'s orange bead (over the bar\'s top edge)')]
    texts = [((520, 120, 530, 130), 128, 'text beside the list'), ((300, 86, 308, 94), 128, 'text in the title box'), ((100, 30, 108, 38), 0, 'text on the band')]
    f = tiles()
    for r, _, _ in things: f += ['b 004A9195 52 6'] + pc(*r)
    for r, _, _ in texts: f += ['b 0042B0BC 50 6'] + pc(*r)
    q, b, _ = run(f)
    errs += ['4K: ' + e for e in wm_cover(q, L, t, ty, MP, MA)]
    for k, (r, d, what) in enumerate(things + texts):     # (a text quad keeps its pixel width: by its centre)
        mid = lambda x: (x[0] + x[1]) / 2
        if len(b) <= 6 + k or abs(mid(b[6 + k]) - (L + ((r[0] + r[2]) / 2 + d) * t)) > 0.3: errs.append(f'{what} at {b[6 + k] if len(b) > 6 + k else None}, expected {d} texels right of picture columns {r[0]}-{r[2]}')
    if len(b) < 6 or any(x[0] != x[1] for x in b[:6]): errs.append(f'the game\'s tiles not hidden: {b[:6]}')
    for fn in ('mac_wide_top.b16', 'mac_wide_bottom.b16', 'mac_wide_bar.b16'):
        p = os.path.join(ROOT, 'dist', 'menus', fn)
        if not os.path.isfile(p) or os.path.getsize(p) != 131072: errs.append(f'dist/menus/{fn} missing or not one page')
    for what, kw in (('4:3', dict(S=(1600, 1200))), ('WM 0', dict(wm='0 1 66\nWA 10 10')), ('another screen', dict(wm='1 1 66\nWA 5 5')), ('art not written', dict(wm='1 1 66\nWA 10 0'))):
        q2, b2, _ = run(f, **kw)
        if any(x[0] in ('66', '67', '68', '69', '6A', '6B') for x in q2): errs.append(f'{what}: the game\'s tiles drawn again')
        if 'S' not in kw and len(b2) > 9 and abs(b2[9][0] - (L + 500 * t)) > 0.3: errs.append(f'{what}: a sprite moved to {b2[9]}')
        if len(b2) < 6 or any(x[0] == x[1] for x in b2[:6]): errs.append(f'{what}: the game\'s tiles hidden')
    q5, b5, _ = run(tiles()[:-7] + f[len(tiles()):])        # only five tiles: the game's picture as it drew it
    if any(x[0] in ('66', '67', '68', '69', '6A', '6B') for x in q5) or any(x[0] == x[1] for x in b5[:5]): errs.append('five tiles: changed')
    # the sharp move slot (MenuHudOrbs): drawn at the background's slot, with the list
    sl = ['b 004A9195 67 6'] + c(224, 100.222, 320, 118.889, 13, 107, 127, 126)
    q3, _, _ = run(tiles() + sl, pre=['MO 1'])
    if not q3 or q3[-1][0] != '67' or not near(q3[-1][1][:2], (L + 397 * t, L + 511 * t), 0.1): errs.append(f'move slot: {q3[-1] if q3 else None}, expected 67 at picture 397-511')
    # the mouse: the real point -> the game's (y in picture rows)
    def mouse(real, row, wm='1 1 66\nWA 10 10'):
        fr = tiles() + ['e', f'D {round(real - 1920)} 0 0 0']
        inp = [f'S {W} {H}', 'H 2', 'A 0', 'L 1', 'T 100', 'Q 0 1 1', 'w 0', 'MT 1', f'WM {wm}', f'C 1920 {round(row * ty)}'] + fr
        out = subprocess.run([exe], input='\n'.join(inp) + '\n', capture_output=True, text=True).stdout.split('\n')
        return int([l for l in out if l.startswith('D ')][-1].split()[1]) / W * 768
    for real, row, pic in ((400, 213, 272), (200, 213, 72), (850, 213, 722), (100, 213, 22), (-100, 213, 22),
                           (300, 47, 300), (800, 47, 672), (700, 47, 642), (-50, 47, 1), (420, 90, 292), (300, 90, 172)):
        g = mouse(L + real * t, row)
        if abs(g - pic) > 0.6: errs.append(f'mouse at picture {real}, row {row}: the game got picture {g:.1f}, expected {pic}')
    if abs(mouse(L + 400 * t, 213, wm='1 1 66\nWA 5 5') - 400) > 0.6: errs.append('mouse on another screen: moved')
    print(f"{'ok  ' if not errs else 'FAIL'} wide spell book (WideMenus=1): the panel's top, the title box and everything below the band from the grid on drawn again 128 texels right from their own slots, "
          f"plate in the box's old place, drum ends, left art, black patches and the bar from F4; sprites and text with their part (band and margin stay), the sharp move slot with the list, the mouse mapped back; "
          f"none of it at 4:3, with WM 0, another screen, no art" + ('' if not errs else ':\n       ' + '\n       '.join(errs[:14])))
    return 1 if errs else 0

def choice_highlight_test(exe):
    """[Interface] ChoiceHighlight (choice_highlight.inc, experimental, 2026-12-19): session 11664 (4K): three replies,
    the game's table (CS) naming the second ("Buy Food and Drink") as chosen; its letters (bottoms 113.03 at the
    baseline, tops from 70.97). Drawn: a line under its letters (the menu font's hyphen, its top 0.12 x their height
    below the baseline); the game's pointing hand (slot 54, texels 9..28 x 38..59) turned 45 degrees, its fingertip
    corner 0.45 x the letters' height right of their ink, in the tiles' bucket; the other replies' letters dimmed to
    45 %. Nothing with ChoiceHighlight=0, outside a conversation, with no reply chosen or no replies; without the
    hyphen only the hand."""
    import math
    W, H = 3840, 2160
    def quad(x0, y0, x1, y1, uv=None):
        pts = ((x0, y0, 0, 0), (x1, y0, 1, 0), (x1, y1, 1, 1), (x0, y0, 0, 0), (x1, y1, 1, 1), (x0, y1, 0, 1))
        if uv is None: return [f'{x} {y} 0.0001 0.99999' for x, y, _, _ in pts]
        u0, v0, u1, v1 = uv
        return [f'{x} {y} 0.0001 0.99999 {(u0 + a * (u1 - u0)) / 256} {(v0 + b * (v1 - v0)) / 256}' for x, y, a, b in pts]
    line2 = [(36, 79.97, 24, 33), (60, 88.97, 27, 24), (89, 88.97, 24, 35.03), (130, 70.97, 27, 42.06), (160, 88.97, 27, 24), (440, 70.97, 27, 42.06)]
    other = [(10, 18.97, 24, 33), (40, 27.97, 27, 24), (20, 149.97, 24, 24)]
    rects = '10 10 256 70 30 71 474 131 10 132 153 192'
    def frame(band=True):
        f = ['F']
        if band: f += ['B 004B686A 4D 6'] + quad(0, 0, 3840, 270) + ['B 004B686A 4D 6'] + quad(0, 1890, 3840, 2160)
        g = line2 + other
        f += ['BC 80808080', f'b 0042B0BC 4F {6 * len(g)}'] + sum((quad(x, y, x + w, y + h, (50, 60, 50 + w / 4, 60 + h / 4)) for x, y, w, h in g), []) + ['BC 0']
        return f + ['R', 'e']
    def run(f, pre=()):
        inp = [f'S {W} {H}', 'H 2', 'A 0', 'L 1', 'T 100', 'Q 0 1 1', 'HV 1', 'UV 3', f'CS 3 1 {rects}'] + list(pre) + f
        out = subprocess.run([exe], input='\n'.join(inp) + '\n', capture_output=True, text=True).stdout.split('\n')
        hv = [l.split() for l in out if l.startswith('HV ')]
        hv = [(int(p[1]), p[2], [float(x) for x in p[3:]]) for p in hv]
        cols, i = [], 0                            # the glyph buffer's colours: the block of 54 vertices
        while i < len(out):
            if out[i].startswith('B ') and out[i].split()[1] == '54':
                cols = [out[i + 1 + k].split()[2] for k in range(54)]
            i += 1
        return hv, cols
    errs = []
    base, top = 88.97 + 24, 70.97
    asc = base - top
    y = base + 0.12 * asc
    ul = [36, 467, y, y + 16]                     # x0 x1 y0 y1 (the hyphen 4 texels tall at 4 px per texel)
    kp = 1.5 * asc / (40 * math.sqrt(0.5)); half = 20 * math.sqrt(0.5) * kp
    cx, cy = 467 + 0.45 * asc + half, base - 0.35 * asc
    def hand_ok(q):
        if q[0] != 0 or q[1] != '54': return f'bucket {q[0]} slot {q[1]}, expected 0 and 54'
        for k in range(6):
            x, yy, u, v = q[2][k*4:k*4+4]
            tx, ty = u - 9 - 9.5, v - 38 - 10.5
            if abs(tx) != 9.5 or abs(ty) != 10.5: return f'corner {k} texel {u},{v} not a corner of 9..28 x 38..59'
            ex, ey = cx + (tx + ty) * math.sqrt(0.5) * kp, cy + (ty - tx) * math.sqrt(0.5) * kp
            if abs(x - ex) > 0.02 or abs(yy - ey) > 0.02: return f'corner {k} at {x},{yy}, expected {ex:.3f},{ey:.3f}'
        return ''
    def ul_ok(q):
        if q[1] != '4F': return f'slot {q[1]}'
        xs, ys = q[2][0::4], q[2][1::4]
        got = [min(xs), max(xs), min(ys), max(ys)]
        return '' if all(abs(a - b) < 0.02 for a, b in zip(got, ul)) else f'at {got}, expected {ul}'
    hv, cols = run(frame())
    if len(hv) != 2: errs.append(f'chosen reply: {len(hv)} quads drawn, expected underline and hand')
    else:
        for what, e in (('underline', ul_ok(hv[0])), ('hand', hand_ok(hv[1]))):
            if e: errs.append(f'{what}: {e}')
    want = ['80808080'] * 36 + ['80393939'] * 18
    if cols != want: errs.append(f'letter colours {sorted(set(zip(range(54), cols)) - set(zip(range(54), want)))[:4]}..., expected the chosen reply as drawn, the others at 45 %')
    for what, f, pre, n in (('ChoiceHighlight=0', frame(), ['CL 0'], 0), ('no letterbox', frame(band=False), [], 0),
                            ('no reply chosen', frame(), ['CS 3 -1 ' + rects], 0), ('no replies', frame(), ['CS 0 -1'], 0),
                            ('no hyphen in the font', frame(), ['CU 0 0 0 0 0'], 1)):
        hv, cols = run(f, pre)
        if len(hv) != n or (n and hand_ok(hv[0])): errs.append(f'{what}: {len(hv)} quads {[(q[0], q[1]) for q in hv]}, expected {"only the hand" if n else "none"}')
        if n == 0 and cols != ['80808080'] * 54: errs.append(f'{what}: letters dimmed')
    # the hyphen's record is scaled to the drawn size by the text hook (w, h x pct), its texels stay: cu_rule takes its
    # size back in texels (tx_unmul), else at 300 % the line took 3x the hyphen's rows (session 7956: a white bar under it)
    for x, p, want in ((15, 300, 5), (6, 300, 2), (5, 300, 2), (1, 300, 1), (8, 100, 8), (9, 330, 3), (4, 0, 4)):
        got = subprocess.run([exe], input=f'UM {x} {p}\n', capture_output=True, text=True).stdout.split()
        if got[:2] != ['UM', str(want)]: errs.append(f'tx_unmul({x}, {p}): {got[:2]}, expected {want}')
    print(f"{'ok  ' if not errs else 'FAIL'} choice highlight (ChoiceHighlight=1): the reply the game's table names underlined (the menu font's hyphen), the game's pointing "
          f"hand (slot 54) turned to point left beside it in the tiles' bucket, the other replies dimmed to 45 %; nothing with 0, outside a conversation, with none chosen or no "
          f"replies; without the hyphen only the hand" + ('' if not errs else ':\n       ' + '\n       '.join(errs)))
    return 1 if errs else 0

def wide_inventory_test(exe):
    """[Interface] WideMenus, the inventory, the character screen, the item description and trade (wide_menus.inc, WM_BAR; the same rules, their own patches): its picture holds the 4:3 HUD bar, ours the extended
    one. The strips, seven patches and the gauge fills are drawn from slot F4, the fills last; the compass and an item on
    the bar move along it, the orbs (the same art as our bar's) are left out, everything above the bar stays. The mouse
    over each button of our bar gives the game the place of its own button (tests/data/hud_buttons.txt), and the cursor
    stays where it is when the screen opens from gameplay and closes. Narrower than 16:9, or without the art: 4:3."""
    KO = (0, 173, 195, 342, 426, 573, 594, 768); KN = (0, 173, 206, 471, 553, 818, 850, 1024)
    def o2n(o):
        for i in range(1, 8):
            if o <= KO[i]: return KN[i - 1] + (o - KO[i - 1]) * (KN[i] - KN[i - 1]) / (KO[i] - KO[i - 1])
        return o + 256
    errs = []
    def near(a, b, t): return len(a) == len(b) and all(abs(x - y) <= t for x, y in zip(a, b))
    def screen(W, H, hp=147, mana=147):
        def c(x0, y0, x1, y1, u0, v0, u1, v1):
            pts = ((x0, y0, u0, v0), (x1, y0, u1, v0), (x1, y1, u1, v1), (x0, y0, u0, v0), (x1, y1, u1, v1), (x0, y1, u0, v1))
            return [f'{x * W / 640} {y * H / 480} 0.0001 0.99999 {u / 256} {v / 256}' for x, y, u, v in pts]
        f = ['F']
        for k, m in enumerate(('66', '67', '68', '69', '6A', '6B')):
            x0 = (k % 3) * 213.3333; y0 = (k // 3) * 240
            f += [f'b 004B686A {m} 6'] + c(x0, y0, x0 + 213.3333, y0 + 240, 0, 0, 255, 255)
        for y, w, v in ((431.333, hp, 0), (455.778, mana, 17)): f += ['b 004B686A 4D 6'] + c(162.667, y, 162.667 + w * 0.842, y + 15.556, 0, v, w, v + 13.06)
        f += ['b 004A9195 69 6'] + c(93.167, 420, 143.167, 480, 112, 192, 171, 255)       # inventory orb
        f += ['b 004A9195 6A 6'] + c(293.333, 420, 346.667, 480, 96, 192, 159, 255)       # centre orb
        f += ['b 004A9195 65 6'] + c(496.667, 420, 550, 480, 84, 192, 147, 255)           # portrait orb, pressed (another page)
        f += ['b 004A9195 59 6'] + c(36.833, 420.5, 70, 464.722, 12, 12, 51, 51)          # compass
        f += ['b 004A9195 52 6'] + c(570, 430, 600, 460, 0, 0, 40, 40)                    # an item on the right orb
        f += ['b 004A9195 52 6'] + c(150, 340, 230, 400, 0, 0, 40, 40)                    # something above the bar
        return f
    def run(W, H, f, pre=(), wm='1 1 66\nWA 5 5', cap=0, hud=2, mo=1):
        inp = [f'S {W} {H}', f'H {hud}', f'A {cap}', 'L 1', 'T 100', 'Q 0 1 1', 'w 1', f'MO {mo}', 'HC 1', 'MT 1', f'WM {wm}'] + list(pre) + f + ['R', 'e']
        out = subprocess.run([exe], input='\n'.join(inp) + '\n', capture_output=True, text=True).stdout.split('\n')
        blocks, i = [], 0
        while i < len(out):
            if out[i].startswith('B '):
                k = int(out[i].split()[1]); xs = [float(l.split()[0]) for l in out[i + 1:i + 1 + k]]; blocks.append((min(xs), max(xs))); i += k
            i += 1
        return [(l.split()[1], [float(x) for x in l.split()[2:]]) for l in out if l.startswith('HQ ')], blocks, out
    PATCH = ((256, 0, 256, 80, 0, 432), (256, 80, 256, 80, 256, 432), (256, 160, 256, 80, 512, 432), (256, 240, 74, 5, 27, 427),
             (330, 240, 74, 5, 667, 427), (404, 240, 6, 11, 0, 243), (410, 240, 6, 10, 0, 254))
    CHAR = PATCH[:3] + ((256, 240, 210, 7, 0, 425), (256, 248, 210, 7, 558, 425), (128, 0, 1, 432, 0, 0), (128, 0, 1, 432, 767, 0))
    ITEM = PATCH[:3] + ((256, 240, 74, 5, 27, 427), (256, 328, 180, 96, 588, 336), (256, 424, 53, 80, 715, 256), (440, 328, 53, 138, 715, 118))
    TRADE = PATCH[:3] + ((256, 240, 70, 3, 31, 429), (326, 240, 1, 8, 0, 199),
        (256, 328, 22, 140, 58, 80), (278, 328, 22, 140, 58, 220), (300, 328, 22, 140, 302, 80), (322, 328, 22, 140, 302, 220))
    PATCHES = (PATCH, CHAR, ITEM, TRADE)
    for wa, PATCH, W, H, cap, hud in [(wa, p) + x for wa, p in ((5, PATCH), (6, CHAR), (7, ITEM), (8, TRADE)) for x in ((3840, 2160, 0, 2), (3840, 2160, 0, 0), (1920, 1080, 0, 2), (3440, 1440, 0, 2), (3440, 1440, 16 / 9, 2))]:
        what = f'screen {wa}, {W}x{H} cap {cap:.2f} HUD {hud}'; t, ty, L = H / 576, H / 512, W / 2 - 384 * H / 576
        q, b, _ = run(W, H, screen(W, H), cap=cap, hud=hud, wm=f'1 1 66\nWA {wa} {wa}')
        if [x[0] for x in q] != ['F4'] * (6 + len(PATCH)) + ['59']: errs.append(f'{what}: drawn by us {[x[0] for x in q]}, expected 2 strips, {len(PATCH)} patches and 2 x 2 fill pieces (F4)'); continue
        for g, (u, v, w, h, x, y) in zip(q[2:], PATCH):
            if not near(g[1][:4], (L + x * t, L + (x + w) * t, y * ty, (y + h) * ty), 0.1) or not near(g[1][4:], (u / 512, (u + w) / 512, v / 512, (v + h) / 512), 0.0002): errs.append(f'{what}: patch {g}, expected texels {x}, {y}')
        for k, (y, v) in enumerate(((431.333, 0), (455.778, 17))):
            for g, (a, z, r) in zip(q[2 + len(PATCH) + 2 * k:], ((0, 256, 0), (256, 265, 34))):
                x = L + (206.2 - 128) * t
                if not near(g[1][:4], (x + a * t, x + z * t, y * H / 480, (y + 15.556) * H / 480), 0.8 * t) or not near(g[1][4:], (0.5, (256 + z - a) / 512, (256 + v + r) / 512, (269.06 + v + r) / 512), 0.001): errs.append(f'{what}: fill {g}')
        for k, nm in ((6, 'health fill'), (7, 'mana fill'), (8, 'inventory orb'), (9, 'centre orb'), (10, 'portrait orb')):
            if b[k][1] - b[k][0] > 0.01: errs.append(f'{what}: the {nm} is still drawn by the game at {b[k]}')
        if b[11][1]-b[11][0] > 0.01 or not near(q[-1][1][4:], (12/256,52/256,12/256,52/256),0.0002):
            errs.append(f'{what}: compass not replaced with full texels')
        b[11] = q[-1][1][:2]
        for k, x0, x1, nm in ((11, 36.833, 70, 'compass'), (12, 570, 600, 'item on the right orb')):
            m = L + (o2n((x0 + x1) * 0.6) - 128) * t; w = (b[k][1] - b[k][0])
            if abs((b[k][0] + b[k][1]) / 2 - m) > 0.6 or w < 20 * t: errs.append(f'{what}: {nm} at {b[k]}, expected centre {m:.1f}')
        if not near(b[13], (L + 180 * t, L + 276 * t), 13 * t) or abs(sum(b[13]) / 2 - (L + 228 * t)) > 0.6: errs.append(f'{what}: moved above the bar: {b[13]}')
    # the fills' rows: whole in the first WM_FILL_ROWS of their page, and no patch there in any bar screen's texture
    inc = open(os.path.join(ROOT, 'src', 'wide_menus.inc'), encoding='utf-8').read(); rows = int(inc.split('#define WM_FILL_ROWS ')[1].split()[0])
    if any(open(os.path.join(ROOT, 'dist', 'hud', 'tpage77_wide.b16'), 'rb').read()[rows * 512:]): errs.append(f'tpage77_wide.b16 has pixels below row {rows}')
    for p in PATCHES:
        for u, v, w, h, x, y in p:
            if u + w > 256 and v + h > 256 and v < 256 + rows: errs.append(f'patch {(u, v, w, h)} lies under the fills')
            if y + h > 432 and y < 432 or u + w > 512 or v + h > 512: errs.append(f'patch {(u, v, w, h, x, y)}: outside')
    q = run(3840, 2160, screen(3840, 2160, 60, 0.0))[0]                  # 60 of 147: one piece, 108 texels; empty: none
    if len(q) != 11 or q[-1][0] != '59' or abs((q[9][1][1] - q[9][1][0]) / 3.75 - 265 * 60 / 147) > 0.1: errs.append(f'short fill: {q[9:]}')
    for what, kw in (('16:10', dict(W=1920, H=1200)), ('4:3', dict(W=1600, H=1200)), ('21:9 capped at 16:10', dict(W=3440, H=1440, cap=1.6)), ('WM 0', dict(W=3840, H=2160, wm='0 1 66\nWA 5 5')),
                     ('no art', dict(W=3840, H=2160, wm='1 1 66\nWA 5 0')), ('character screen, 16:10', dict(W=1920, H=1200, wm='1 1 66\nWA 6 6')), ('character screen, the inventory\'s art', dict(W=3840, H=2160, wm='1 1 66\nWA 6 5'))):
        q, b, _ = run(f=screen(kw['W'], kw['H']), **kw)
        t, L = kw['H'] / 576, kw['W'] / 2 - 384 * kw['H'] / 576
        if any(x[0] == 'F4' for x in q): errs.append(f'{what}: drawn, expected the 4:3 menu')
        if b[6][1] - b[6][0] < 140 * t or abs(b[6][0] - L - 195.2 * t) > 1: errs.append(f'{what}: health fill at {b[6]}, expected as in the 4:3 menu')
    # the mouse: over each bar button, half way between its ends
    W, H = 3840, 2160
    def mouse(start, steps, frames=None):
        fr = []
        for dx, dy in steps: fr += screen(W, H) + ['R', 'e', f'D {dx} {dy} 0 0']
        return [l for l in run(W, H, screen(W, H), pre=[f'C {start[0]} {start[1]}'] + fr)[2] if l.startswith('D ')]
    for l in open(os.path.join(ROOT, 'tests', 'data', 'hud_buttons.txt'), encoding='utf-8'):
        p = l.split('#')[0].split()
        if len(p) != 5 or float(p[2]) < 405: continue
        x0, y0, x1, y1 = map(float, p[1:])
        for f in (0.1, 0.5, 0.9):
            cx, cy = x0 + (x1 - x0) * f, min((y0 + y1) / 2, 470); real = round(o2n(cx * 1.2) * 3.75)
            g = mouse((1920, 900), [(0, 0), (real - 1920, round(cy * 4.5) - 900)])[-1].split()
            if abs(int(g[1]) - cx * 6) > 4 or abs(int(g[2]) - cy * 4.5) > 1: errs.append(f'mouse over {p[0]} ({f}): the game gets {g[1]}, {g[2]}, expected {cx * 6:.0f}, {cy * 4.5:.0f}')
    g = mouse((1920, 900), [(0, 0), (-400, 900 * 0)])[-1].split()
    if abs(int(g[1]) - (1520 - 480) / 0.75) > 1: errs.append(f'mouse above the bar: the game gets {g[1]}')
    # a tooltip over the bar: beside the real mouse, as far from it as the game put it, and never off the screen
    def tip(real, cy, wide):
        d = run(W, H, screen(W, H), pre=['C 1920 900'] + screen(W, H) + ['R', 'e', 'D 0 0 0 0'] + screen(W, H) + ['R', 'e', f'D {real - 1920} {cy - 900} 0 0'])[2]
        x = int([l for l in d if l.startswith('D ')][-1].split()[1])
        def r(x0, y0, w, h): return [f'{a} {b} 0.0001 0.99999 0 0' for a, b in ((x0, y0), (x0 + w, y0), (x0 + w, y0 + h), (x0, y0), (x0 + w, y0 + h), (x0, y0 + h))]
        f = screen(W, H) + ['b 004A9195 52 6'] + r(x - 2, cy - 2, 32, 32) + ['b 00456ABD 4D 6'] + r(x - 17, cy - 38, wide, 46)
        b = run(W, H, f, pre=['C 1920 900'] + screen(W, H) + ['R', 'e', 'D 0 0 0 0'] + screen(W, H) + ['R', 'e', f'D {real - 1920} {cy - 900} 0 0'])[1]
        return b[-2], b[-1]
    for real, want in ((525, 525 - 17), (1300, 1300 - 17), (3300, 3300 - 17), (3700, 3840 - 300)):
        cur, box = tip(real, 2020, 300)
        if abs(cur[0] - real + 2) > 1.5 or abs(box[0] - want) > 2.5 or abs(box[1] - box[0] - 300) > 0.6: errs.append(f'tooltip with the mouse at {real}: cursor {cur}, box {box}, expected from {want}')
    # ... at the far left above the bar (2026-12-17, the journal): the game lets the box run past the screen's left edge; it stays beside the mouse
    for real in (40, 10):
        cur, box = tip(real, 1000, 300)
        if abs(box[0] - max(real - 17, 0)) > 2.5 or abs(box[1] - box[0] - 300) > 0.6: errs.append(f'tooltip with the mouse at {real}, above the bar: box {box}, expected from {max(real - 17, 0)}')
    # opening and closing with the mouse on the inventory orb (our bar is where gameplay's extended one is)
    game = ['F', 'b 004B686A 4A 6'] + [f'{x * 6} {y * 4.5} 0.0001 0.99999 {u} {v}' for x, y, u, v in ((0, 420, 0, .6875), (213.333, 420, 1, .6875), (213.333, 480, 1, .9375), (0, 420, 0, .6875), (213.333, 480, 1, .9375), (0, 480, 0, .9375))] + ['R', 'e']
    seq = game + ['D 0 0 0 0'] + game + ['D 0 0 0 0'] + screen(W, H) + ['R', 'e', 'D 0 0 0 0'] + screen(W, H) + ['R', 'e', 'D 30 0 0 0'] + screen(W, H) + ['R', 'e', 'D 0 0 0 0'] + game + ['D 0 0 0 0'] + game + ['D 0 0 0 0']
    d = [l.split() for l in run(W, H, screen(W, H), pre=['C 525 2000'] + seq)[2] if l.startswith('D ')]
    if len(d) == 7:
        if abs(int(d[3][1]) - 555 / 3.75 / 1.2 * 6) > 6: errs.append(f'opened with the mouse at 525, moved by 30: the game gets {d[3][1]}, expected {555 / 3.75 / 1.2 * 6:.0f}')
        if abs(int(d[6][3]) - 555) > 2: errs.append(f'closed with the mouse at 555: gameplay has it at {d[6][3]}')
    else: errs.append(f'{len(d)} mouse lines, expected 7')
    print(f"{'ok  ' if not errs else 'FAIL'} wide inventory, character screen, item description and trade (WideMenus=1): strips, the extended bar with its gauge fills, compass and item moved along it, the game's orbs left out (same art), nothing moved above it; "
          f"the mouse over every bar button reaches the game's own, tooltips beside it, the cursor stays put when the screen opens and closes; 4:3 at 16:10 and below, with 0 and without the art"
          + ('' if not errs else ':\n       ' + '\n       '.join(errs[:14])))
    return 1 if errs else 0


def menu_orbs_test(exe):
    """[Fixes] MenuHudOrbs (menu_orbs.inc, experimental): the inventory screen as in session 18644 capture 17
    (4K): the six background tiles (the bottom three hold the bar), the three orb sprites drawn from the bottom
    tiles' pages (59 x 63 / 63 x 63 texels in 60 x 64 / 64 x 64 of space), the compass sprite, the two gauge
    fills. With MO 1 the three orbs are taken out and drawn again with their own material (in the
    background's bucket) where the game placed them, sampling their full texels; the compass, the fills and
    the tiles are unchanged. MO 0: as the game drew them. A gameplay frame with a sprite at the same place is
    not touched."""
    W, H = 3840, 2160
    sx, sy = W / 640, H / 480
    def c(x0, y0, x1, y1, u0, v0, u1, v1, s=(sx, sy)):
        pts = ((x0, y0, u0, v0), (x1, y0, u1, v0), (x1, y1, u1, v1), (x0, y0, u0, v0), (x1, y1, u1, v1), (x0, y1, u0, v1))
        return [f'{x * s[0]} {y * s[1]} 0.0001 0.99999 {u / 256} {v / 256}' for x, y, u, v in pts]
    f = ['F']
    for k, m in enumerate(('66', '67', '68', '69', '6A', '6B')):
        x0 = (k % 3) * 213.333; y0 = (k // 3) * 240
        f += [f'b 004B686A {m} 6'] + c(x0, y0, x0 + 213.333, y0 + 240, 0, 0, 255, 255)
    f += ['b 004A9195 69 6'] + c(93.167, 420, 143.167, 480, 112, 192, 171, 255)       # inventory orb
    f += ['b 004A9195 6A 6'] + c(293.333, 420, 346.667, 480, 96, 192, 159, 255)       # centre orb
    f += ['b 004A9195 6B 6'] + c(496.667, 420, 550, 480, 84, 192, 147, 255)           # portrait orb
    f += ['b 004B686A 4D 6'] + c(162.667, 455.778, 286.5, 471.333, 0, 16.9, 146.9, 30)  # mana fill
    f += ['b 004A9195 59 6'] + c(36.833, 420.5, 70, 464.722, 12, 12, 51, 51)          # compass
    f += ['R', 'e']
    def run(mo, frame):
        inp = [f'S {W} {H}', 'H 1', 'A 0', 'L 1', 'T 100', 'Q 0 1 1', 'w 0', f'MO {mo}', 'UV 1'] + frame
        out = subprocess.run([exe], input='\n'.join(inp) + '\n', capture_output=True, text=True).stdout.split('\n')
        blocks, hq, i = [], [], 0
        while i < len(out):
            if out[i].startswith('B '):
                n = int(out[i].split()[1]); blocks.append([tuple(map(float, l.split())) for l in out[i + 1:i + 1 + n]]); i += n + 1
            else:
                if out[i].startswith('HQ '): hq.append([float(x) if k else x for k, x in enumerate(out[i].split()[1:])])
                i += 1
        return blocks, hq
    def xr(b): return (round(min(p[0] for p in b), 2), round(max(p[0] for p in b), 2))
    def yr(b): return (round(min(p[1] for p in b), 2), round(max(p[1] for p in b), 2))
    def uvr(b): return (round(min(p[2] for p in b), 2), round(max(p[2] for p in b), 2), round(min(p[3] for p in b), 2), round(max(p[3] for p in b), 2))
    errs = []
    on, onq = run(1, f)
    off, offq = run(0, f)
    if offq: errs.append(f'MO 0: {len(offq)} quads drawn by us')
    for k in (6, 7, 8):
        if xr(on[k])[0] != xr(on[k])[1]: errs.append(f'orb {k - 5} not taken out: x {xr(on[k])}')
    want = [('69', (112, 172, 192, 256)), ('6A', (96, 160, 192, 256)), ('6B', (84, 148, 192, 256))]
    if [h[0] for h in onq] != [m for m, _ in want]:
        errs.append(f'drawn by us: {[h[0] for h in onq]}, expected the three orbs (69, 6A, 6B)')
    else:
        for h, (m, t), g in zip(onq, want, (off[6], off[7], off[8])):
            exp = xr(g) + yr(g) + tuple(x / 256 for x in t)
            if not all(abs(a - b) <= 0.02 for a, b in zip(h[1:], exp)):
                errs.append(f'orb {m}: {h[1:]}, expected {tuple(round(x, 5) for x in exp)} (where the game placed it, full texels)')
    if [(xr(b), yr(b), uvr(b)) for k, b in enumerate(on) if k not in (6, 7, 8)] != [(xr(b), yr(b), uvr(b)) for k, b in enumerate(off) if k not in (6, 7, 8)]:
        errs.append('tiles, fill or compass changed')
    # mouse button held on the inventory orb (session 14076): its pressed picture comes from page 63, same place and rectangle
    pf = [('b 004A9195 63 6' if l == 'b 004A9195 69 6' else l) for l in f]
    pb, pq = run(1, pf)
    if xr(pb[6])[0] != xr(pb[6])[1]: errs.append(f'pressed orb (63) not taken out: x {xr(pb[6])}')
    if [h[0] for h in pq] != ['63', '6A', '6B']: errs.append(f'pressed: drawn by us {[h[0] for h in pq]}, expected 63, 6A, 6B')
    elif not all(abs(a - b) <= 0.02 for a, b in zip(pq[0][1:], onq[0][1:])): errs.append(f'pressed orb drawn at {pq[0][1:]}, expected as released {onq[0][1:]}')
    if xr(pb[10]) != xr(off[10]) or uvr(pb[10]) != uvr(off[10]): errs.append('pressed frame: the compass changed')
    # gameplay (no menu background): a sprite of the same page at the same place is left alone
    g =['F', 'b 004B686A 4A 6'] + c(0, 420, 213.333, 480, 0, 192, 255, 255) + ['b 004A9195 69 6'] + c(93.167, 420, 143.167, 480, 112, 192, 171, 255) + ['R', 'e']
    gb, gq = run(1, g)
    gb0, _ = run(0, g)
    if any(h[0] == '69' for h in gq) or uvr(gb[1]) != uvr(gb0[1]): errs.append('gameplay frame: the sprite was changed')
    print(f"{'ok  ' if not errs else 'FAIL'} menu orbs (MenuHudOrbs=1): inventory screen's three bar orbs drawn again in the background's bucket "
          f"where the game placed them, full texels (59 x 63 -> 60 x 64, 63 x 63 -> 64 x 64), also pressed (button held, page 63); tiles, fill, compass unchanged; gameplay untouched; 0 = the game's"
          + ('' if not errs else ':\n       ' + '\n       '.join(errs[:10])))
    return 1 if errs else 0


def menu_bar_test(exe):
    """[Fixes] MenuHudOrbs, menu_orbs.inc mo_bar_draw (user, 2026-12-25: the inventory orb looked slightly different
    between a menu and the game at 2880x2160): on a screen with the bar (the inventory, WM_BAR) not drawn wide, the
    gameplay bar from slot 4A is drawn over the menu picture's bar: three tiles (canvas y 420-480, full 256 x 64
    texels of tpage74 rows 192 / 96 / 16) and the two big orbs' tops (61 x 15 texels), once a pass, and the game's
    orb sprites hidden. It is added at the gauge fill's AddTri (hook_pre), so slot 4A is first used in the bucket
    before the fills' 4D; also without a fill (at the flush's end). At 16:9 with the menus pillarboxed it follows
    them (WideMenus 0); not on a wide menu, on another screen (options), in gameplay or with MO 0."""
    def frame(W, H, fill=True):
        sx, sy = W / 640, H / 480
        def c(x0, y0, x1, y1, u0, v0, u1, v1):
            pts = ((x0, y0, u0, v0), (x1, y0, u1, v0), (x1, y1, u1, v1), (x0, y0, u0, v0), (x1, y1, u1, v1), (x0, y1, u0, v1))
            return [f'{x * sx} {y * sy} 0.0001 0.99999 {u / 256} {v / 256}' for x, y, u, v in pts]
        f = ['F']
        for k, m in enumerate(('66', '67', '68', '69', '6A', '6B')):
            x0 = (k % 3) * 213.333; y0 = (k // 3) * 240
            f += [f'b 004B686A {m} 6'] + c(x0, y0, x0 + 213.333, y0 + 240, 0, 0, 255, 255)
        f += ['b 004A9195 69 6'] + c(93.167, 420, 143.167, 480, 112, 192, 171, 255)
        f += ['b 004A9195 6A 6'] + c(293.333, 420, 346.667, 480, 96, 192, 159, 255)
        f += ['b 004A9195 6B 6'] + c(496.667, 420, 550, 480, 84, 192, 147, 255)
        if fill: f += ['b 004B686A 4D 6'] + c(162.667, 455.778, 286.5, 471.333, 0, 16.9, 146.9, 30)
        return f + ['R', 'e']
    def run(W, H, wm, screen=5, mo=1, fill=True, f=None):
        inp = [f'S {W} {H}', 'H 1', 'A 0', 'L 1', 'T 100', 'Q 0 1 1', 'w 0', f'MO {mo}', 'UV 1', wm, f'WA {screen} {screen if wm.split()[2] == "1" else 0}'] + (f or frame(W, H, fill))
        out = subprocess.run([exe], input='\n'.join(inp) + '\n', capture_output=True, text=True).stdout.split('\n')
        blocks, hq, i = [], [], 0
        while i < len(out):
            if out[i].startswith('B '):
                n = int(out[i].split()[1]); blocks.append([tuple(map(float, l.split())) for l in out[i + 1:i + 1 + n]]); i += n + 1
            else:
                if out[i].startswith('HQ '): hq.append([float(x) if k else x for k, x in enumerate(out[i].split()[1:])])
                i += 1
        return blocks, [h for h in hq if h[0] == '4A'], hq
    def want(W, H, off=0.0, s=None):
        s = s or H / 480
        q = [(off + k * 640 / 3 * s, off + (k + 1) * 640 / 3 * s, 420 * s, 480 * s, 0, 1, r / 256, (r + 64) / 256) for k, r in enumerate((192, 96, 16))]
        q.append((off + 27.5 * s, off + 78.333 * s, 405.9375 * s, 420 * s, 33 / 256, 94 / 256, 177 / 256, 192 / 256))
        q.append((off + 560.833 * s, off + 611.667 * s, 405.9375 * s, 420 * s, 161 / 256, 222 / 256, 1 / 256, 16 / 256))
        return q
    def same(got, exp):
        return len(got) == len(exp) and all(all(abs(a - b) <= 0.05 for a, b in zip(g[1:], e)) for g, e in zip(got, exp))
    errs = []
    for W, H, fill in ((2880, 2160, True), (2880, 2160, False), (1600, 1200, True)):
        b, bar, hq = run(W, H, 'WM 1 0 66', fill=fill)
        if not same(bar, want(W, H)): errs.append(f'{W}x{H}{"" if fill else " (no fill)"}: gameplay bar {[[round(x, 2) for x in h[1:]] for h in bar]}, expected {[[round(x, 3) for x in e] for e in want(W, H)]}')
        if any(min(p[0] for p in b[k]) != max(p[0] for p in b[k]) for k in (6, 7, 8)): errs.append(f'{W}x{H}: the menu orbs not hidden')
        if any(h[0] in ('69', '6A', '6B') for h in hq): errs.append(f'{W}x{H}: the menu orbs drawn again')
    b, bar, _ = run(3840, 2160, 'WM 0 0 66')            # 16:9, menus pillarboxed: the bar follows them
    if not same(bar, want(3840, 2160, off=480.0)): errs.append(f'3840x2160 pillarboxed: {[[round(x, 2) for x in h[1:]] for h in bar]}, expected {[[round(x, 3) for x in e] for e in want(3840, 2160, off=480.0)]}')
    for what, args in (('MO 0', dict(W=2880, H=2160, wm='WM 1 0 66', mo=0)), ('options screen', dict(W=2880, H=2160, wm='WM 1 0 66', screen=2)),
                       ('no screen recognised', dict(W=2880, H=2160, wm='WM 1 0 70'))):
        _, bar, _ = run(**args)
        if bar: errs.append(f'{what}: {len(bar)} gameplay bar quads drawn')
    g = ['F', 'b 004B686A 4A 6'] + [f'{x} {y} 0.0001 0.99999 {u} {v}' for x, y, u, v in ((0, 1890, 0, 0.75), (960, 1890, 1, 0.75), (960, 2160, 1, 1), (0, 1890, 0, 0.75), (960, 2160, 1, 1), (0, 2160, 0, 1))] + ['b 004B686A 4D 6'] + ['800 2000 0 1 0 0'] * 6 + ['R', 'e']
    _, bar, _ = run(2880, 2160, 'WM 1 0 66', f=g)
    if bar: errs.append(f'gameplay: {len(bar)} quads drawn')
    print(f"{'ok  ' if not errs else 'FAIL'} menu bar (MenuHudOrbs=1): on a 4:3 menu with the bar (2880x2160, 1600x1200, also without a fill; pillarboxed at 16:9) the gameplay bar's tiles and orb tops from slot 4A over the picture's, menu orbs hidden; "
          f"not on a wide menu, another screen, in gameplay or with MO 0" + ('' if not errs else ':\n       ' + '\n       '.join(errs[:10])))
    return 1 if errs else 0

def spell_orb_test(exe):
    """[Fixes] MenuHudOrbs, spell_orbs.inc: the spell book as in session 16852's captures (4K): the six blue
    tiles (66-6B), the selected orb as the game draws it (a bucket 2 sprite from the red top-left tile 60,
    texels u 3..63 v 0..60, at canvas x 2.5 + 53.333 i, 51.667 x 57.188 units). With MO 1 the sprite is
    taken out and the same placed rectangle drawn from the red tiles (60/61/62) with the texture
    coordinates the blue tile has there (cut at a tile edge: orb 3 crosses the first one), in both MT 1
    and MT 0; MO 0, another material or another rectangle: as the game drew it."""
    W, H = 3840, 2160
    sx, sy = W / 640, H / 480
    def c(x0, y0, x1, y1, u0, v0, u1, v1):
        pts = ((x0, y0, u0, v0), (x1, y0, u1, v0), (x1, y1, u1, v1), (x0, y0, u0, v0), (x1, y1, u1, v1), (x0, y1, u0, v1))
        return [f'{x * sx} {y * sy} 0.0001 0.99999 {u / 256} {v / 256}' for x, y, u, v in pts]
    def frame(i, mat='60', uv=(3, 0, 63, 60)):
        f = ['F']
        for k, m in enumerate(('66', '67', '68', '69', '6A', '6B')):
            x0 = (k % 3) * 213.333; y0 = (k // 3) * 240
            f += [f'b 004B686A {m} 6'] + c(x0, y0, x0 + 213.333, y0 + 240, 0, 0, 255, 255)
        x = 2.5 + 53.333 * i
        f += [f'b 004A9195 {mat} 6'] + c(x, 0, x + 51.667, 57.188, *uv)
        return f + ['R', 'e']
    def run(mo, f, mt=1):
        inp = [f'S {W} {H}', 'H 1', 'A 0', 'L 1', 'T 100', 'Q 0 1 1', 'w 0', f'MO {mo}', f'MT {mt}', 'UV 1'] + f
        out = subprocess.run([exe], input='\n'.join(inp) + '\n', capture_output=True, text=True).stdout.split('\n')
        blocks, hq, i = [], [], 0
        while i < len(out):
            if out[i].startswith('B '):
                n = int(out[i].split()[1]); blocks.append([tuple(map(float, l.split())) for l in out[i + 1:i + 1 + n]]); i += n + 1
            else:
                if out[i].startswith('HQ '): hq.append([float(x) if k else x for k, x in enumerate(out[i].split()[1:])])
                i += 1
        return blocks, hq
    def box(b): return [min(p[0] for p in b), max(p[0] for p in b), min(p[1] for p in b), max(p[1] for p in b),
                        min(p[2] for p in b), max(p[2] for p in b), min(p[3] for p in b), max(p[3] for p in b)]
    def expect(tiles, sprite):
        """the sprite's placed rectangle on each tile it meets, with that tile's texture mapping"""
        o, parts = box(sprite), []
        for t in range(3):
            T = box(tiles[t])
            x0, x1, y0, y1 = max(o[0], T[0]), min(o[1], T[1]), max(o[2], T[2]), min(o[3], T[3])
            if x1 - x0 < 0.01: continue
            u = lambda x: T[4] + (x - T[0]) / (T[1] - T[0]) * (T[5] - T[4])
            v = lambda y: T[6] + (y - T[2]) / (T[3] - T[2]) * (T[7] - T[6])
            parts.append([f'{0x60 + t:X}', x0, x1, y0, y1, u(x0) / 256, u(x1) / 256, v(y0) / 256, v(y1) / 256])   # the blocks give texels, HQ 0-1
        return parts
    errs = []
    for mt in (1, 0):
        for i, mats in ((0, ['60']), (3, ['60', '61']), (5, ['61']), (9, ['62'])):
            on, onq = run(1, frame(i), mt)
            off, offq = run(0, frame(i), mt)
            if offq: errs.append(f'MT {mt} orb {i}, MO 0: {len(offq)} quads drawn by us')
            if box(on[6])[0] != box(on[6])[1]: errs.append(f'MT {mt} orb {i}: the game\'s sprite not taken out')
            exp = expect(off[:3], off[6])
            if [h[0] for h in onq] != mats or [e[0] for e in exp] != mats:
                errs.append(f'MT {mt} orb {i}: drawn by us {[h[0] for h in onq]}, expected {mats} (from the boxes {[e[0] for e in exp]})')
            else:
                for h, e in zip(onq, exp):
                    if not all(abs(a - b) <= (0.02 if k < 4 else 0.00002) for k, (a, b) in enumerate(zip(h[1:], e[1:]))):
                        errs.append(f'MT {mt} orb {i} part {h[0]}: {h[1:]}, expected {[round(x, 5) for x in e[1:]]}')
            if [box(b) for b in on[:6]] != [box(b) for b in off[:6]]: errs.append(f'MT {mt} orb {i}: the tiles changed')
    for what, f in (('material 5F', frame(2, '5F')), ('another rectangle', frame(2, '60', (3, 0, 64, 60)))):
        on, onq = run(1, f)
        off, _ = run(0, f)
        if onq or box(on[6]) != box(off[6]): errs.append(f'{what}: changed')
    # the combo's name box: the game draws a smoothed copy of the middle tile's box squeezed over it; taken out
    def boxframe(m='67', x1=320, uv=(12, 80, 137, 99)):
        f = frame(4)
        return f[:-2] + [f'b 004A9195 {m} 6'] + c(224, 74.889, x1, 93.556, *uv) + f[-2:]
    on, onq = run(1, boxframe())
    off, offq = run(0, boxframe())
    if box(on[7])[0] != box(on[7])[1]: errs.append('name box: the copy not taken out')
    if box(off[7])[0] == box(off[7])[1] or offq: errs.append('name box, MO 0: changed')
    if [h[0] for h in onq] != ['61']: errs.append(f'name box frame: drawn by us {[h[0] for h in onq]}, expected only the orb (61)')
    if [box(b) for b in on[:6]] != [box(b) for b in off[:6]]: errs.append('name box frame: the tiles changed')
    on, onq = run(1, boxframe('61'))           # while the name is edited the copy comes from the red middle tile
    if box(on[7])[0] != box(on[7])[1]: errs.append('name box being edited (61): the copy not taken out')
    for what, f in (('name box from the left tile', boxframe('66')), ('name box elsewhere', boxframe(x1=330)), ('name box, another rectangle', boxframe(uv=(12, 80, 136, 99))), ('name box, other rows', boxframe(uv=(12, 81, 137, 99)))):
        on, _ = run(1, f)
        off, _ = run(0, f)
        if box(on[7]) != box(off[7]): errs.append(f'{what}: changed')
    # the combo's filled move slots: sprites from the red middle tile's first slot (u 13..127, v 107..126) at canvas
    # x 224-320, 18.667 high (session 16872: y 100.222, 120, 139.556); each drawn from its own tile's slot rows
    # 107+21k..126+21k where the background has them, texel for texel; the sprite taken out
    def slotframe(ys, m='61', x1=320, uv=(13, 107, 127, 126), first=False):
        f = frame(4)
        sl = []
        for y in ys: sl += [f'b 004A9195 {m} 6'] + c(224, y, x1, y + 18.667, *uv)
        return (f[:-9] + sl + f[-9:]) if first else (f[:-2] + sl + f[-2:])
    def slot_expect(tiles, ks, m='61'):
        T = box(tiles[1])
        x = lambda u: T[0] + (u / 256 - T[4] / 256) / (T[5] - T[4]) * 256 * (T[1] - T[0])
        y = lambda v: T[2] + (v / 256 - T[6] / 256) / (T[7] - T[6]) * 256 * (T[3] - T[2])
        return [[m, x(13), x(127), y(107 + 21 * k), y(126 + 21 * k), 13 / 256, 127 / 256, (107 + 21 * k) / 256, (126 + 21 * k) / 256] for k in ks]
    def slot_check(what, ys, ks, mt=1, m='61', first=False):
        f = slotframe(ys, m, first=first)
        on, onq = run(1, f, mt)
        off, offq = run(0, f, mt)
        n0 = 6 if first else 7                  # the first slot sprite's block
        if offq: errs.append(f'{what}, MO 0: {len(offq)} quads drawn by us')
        for j in range(len(ys)):
            if box(on[n0 + j])[0] != box(on[n0 + j])[1]: errs.append(f'{what}: slot {j} not taken out')
        exp = slot_expect(off[:3], ks, m)
        exp = (exp + [['61']]) if first else ([['61']] + exp)   # the orb (orb 4, one part from 61) where the game drew it
        if [h[0] for h in onq] != [e[0] for e in exp]: errs.append(f'{what}: drawn by us {[h[0] for h in onq]}, expected {[e[0] for e in exp]}'); return
        for h, e in zip(onq, exp):
            if len(e) == 1: continue                # the orb: checked above
            if not all(abs(a - b) <= (0.02 if k < 4 else 0.00002) for k, (a, b) in enumerate(zip(h[1:], e[1:]))):
                errs.append(f'{what}: {[round(x, 5) for x in h[1:]]}, expected {[round(x, 5) for x in e[1:]]}')
        if [box(b) for b in on[:6]] != [box(b) for b in off[:6]]: errs.append(f'{what}: the tiles changed')
    for mt in (1, 0):
        slot_check(f'move slots MT {mt}', (100.222, 120, 139.556), (0, 1, 2), mt)
    slot_check('move slots 4 and 5', (159.333, 179.111), (3, 4))
    slot_check('move slot from the blue middle tile', (100.222,), (0,), m='67')
    slot_check('move slots before the orb', (100.222, 120), (0, 1), first=True)
    for what, f in (('move slot from the left tile', slotframe((100.222,), '60')), ('move slot elsewhere', slotframe((100.222,), x1=330)),
                    ('move slot, other rows', slotframe((100.222,), uv=(13, 108, 127, 127))), ('move slot, other columns', slotframe((100.222,), uv=(12, 107, 127, 126))),
                    ('move slot past the tile', slotframe((230,)))):
        on, onq = run(1, f)
        off, _ = run(0, f)
        if box(on[7]) != box(off[7]) or len(onq) != 1: errs.append(f'{what}: changed')
    print(f"{'ok  ' if not errs else 'FAIL'} spell orb (MenuHudOrbs=1): the spell book's selected orb drawn from the red tiles 60-62 where the game placed it, "
          f"sampled as the blue tiles there (orbs 0, 3 across a tile edge, 5, 9; MenuTexels 1 and 0); tiles unchanged; another material or rectangle untouched; the name box's squeezed copy taken out, also while edited (red tile; not from another tile or place); "
          f"the filled move slots drawn from their tile's own slot rows (slots 1-5, MT 1 and 0, blue tile, before the orb; not another tile, place, rectangle, or past the tile); 0 = the game's"
          + ('' if not errs else ':\n       ' + '\n       '.join(errs[:10])))
    return 1 if errs else 0


def menu_buttons_test(exe):
    """[Fixes] MenuButtons (menu_buttons.inc, experimental): the character screen's ten buttons as the game places them
    (whole pixels, one texel short: rows 37-51 over canvas y 34.67-48.67), white and gold (pressed). With BT 1 each is
    taken out and drawn again over its whole 18 x 16 socket, one texel to one, also on a native 4:3 screen (2026-12-25, user's screenshots at 2880x2160); BT 0, MenuTexels 0, another height, other
    texels, another place and gameplay: untouched."""
    SOCK = (31, 107, 184, 260, 337, 413, 490, 566, 643, 719)
    errs = []
    def run(W, H, mb=1, mt=1, wm='0 1 66', dy=0, du=0, dx=0, tiles=True, gold=-1, swap=False):
        def c(x0, y0, x1, y1, u0, v0, u1, v1):
            pts = ((x0, y0, u0, v0), (x1, y0, u1, v0), (x1, y1, u1, v1), (x0, y0, u0, v0), (x1, y1, u1, v1), (x0, y1, u0, v1))
            return [f'{x} {y} 0.0001 0.99999 {u / 256} {v / 256}' for x, y, u, v in pts]
        f = ['F']
        if tiles:
            for k, m in enumerate(('66', '67', '68', '69', '6A', '6B')):
                x0 = (k % 3) * W / 3; y0 = (k // 3) * H / 2
                f += [f'b 004B686A {m} 6'] + c(x0, y0, x0 + W / 3, y0 + H / 2, 0, 0, 255, 255)
        for i, s in enumerate(SOCK):
            u = ((130, 206) if i == gold else (31, 107))[(i & 1) ^ swap] + du   # as logged in session 9292
            x0 = int((s - (1 if i & 1 else 0) + dx) * W / 768); y0 = int((37 + dy) * H / 512)
            f += ['b 004A9195 63 6'] + c(x0, y0, int(x0 + 17.4 * W / 768), int((52 + dy) * H / 512), u, 37, u + 17, 51)
        inp = [f'S {W} {H}', 'H 2', 'A 0', 'L 1', 'T 100', 'Q 0 1 1', 'w 0', f'BT {mb}', f'MT {mt}', f'WM {wm}', 'UV 1'] + f + ['R', 'e']
        out = subprocess.run([exe], input='\n'.join(inp) + '\n', capture_output=True, text=True).stdout.split('\n')
        w, i = [], 0
        while i < len(out):
            if out[i].startswith('B '):
                n = int(out[i].split()[1]); xs = [float(l.split()[0]) for l in out[i + 1:i + 1 + n]]; w.append(max(xs) - min(xs)); i += n
            i += 1
        return [(l.split()[1], [float(x) for x in l.split()[2:]]) for l in out if l.startswith('HQ ') and l.split()[1] == '63'], w[-10:]
    for W, H, wm in ((3840, 2160, '0 1 66'), (3840, 2160, '1 1 66\nWA 6 6'), (1920, 1080, '0 1 66'), (3440, 1440, '0 1 66'), (1920, 1200, '0 1 66'), (1600, 1200, '0 1 66'), (2880, 2160, '0 1 66')):
        q, w = run(W, H, wm=wm, gold=3); t, ty = H / 576, H / 512; L = W / 2 - 384 * t
        if len(q) != 10 or max(w) > 0.01: errs.append(f'{W}x{H}: {len(q)} drawn by us, the game still draws widths {w}'); continue
        for i, (_, g) in enumerate(q):
            u = ((132, 208) if i == 3 else (31, 107))[i & 1]
            want = (L + SOCK[i] * t, L + (SOCK[i] + 18) * t, 37 * ty, 53 * ty)
            if any(abs(a - b) > 0.1 for a, b in zip(g[:4], want)): errs.append(f'{W}x{H} button {i}: at {g[:4]}, expected {want}')
            if any(not 0.01 < a * 256 - b < 0.06 for a, b in zip(g[4:], (u, u + 18, 37, 53))): errs.append(f'{W}x{H} button {i}: texels {[a * 256 for a in g[4:]]}')
    for what, kw in (('BT 0', dict(mb=0)), ('MenuTexels 0', dict(mt=0)), ('another height', dict(dy=6)), ('other texels', dict(du=40)), ('another place', dict(dx=30)), ('no menu', dict(tiles=False)), ('- in the place of +', dict(swap=True))):
        q, w = run(3840, 2160, **kw)
        if q or min(w) < 40: errs.append(f'{what}: {len(q)} drawn by us, widths {w}; expected the game\'s')
    print(f"{'ok  ' if not errs else 'FAIL'} menu buttons (MenuButtons=1): the character screen's ten - and + (white and gold) drawn over their whole sockets, texel for texel, with the 4:3 and the 16:9 menu, 1080p to 4K, 4:3 to 21:9; "
          f"0, MenuTexels=0, other sprites and gameplay untouched" + ('' if not errs else ':\n       ' + '\n       '.join(errs[:10])))
    return 1 if errs else 0


def item_numbers_test(exe):
    """[Fixes] ItemNumbers (item_numbers.inc, experimental): a text quad that meets a 3D item on a menu screen goes to
    depth 2.5 units, in front of the items (3) and behind tooltips (from 2); a text beside the item, a text nearer
    already, gameplay and IN 0: the game's depth. Also when the texts come before the items (the last frame's count)
    ; a native 4:3 screen too (since 2026-12-25, user: counts behind the items in shops at 2880x2160). The place never changes."""
    U = 1.526e-5; errs = []
    def run(W, H, fix=1, tiles=True, textfirst=False, z=9.9):
        sx, sy = W / 640, H / 480
        def quad(x0, y0, x1, y1, z):
            return [f'{x * sx} {y * sy} {z * U:.9f} 0.9998 0.1 0.1' for x, y in ((x0, y0), (x1, y0), (x1, y1), (x0, y0), (x1, y1), (x0, y1))]
        til = []
        if tiles:
            for k, m in enumerate(('66', '67', '68', '69', '6A', '6B')):
                x0 = (k % 3) * 640 / 3; y0 = (k // 3) * 240
                til += [f'b 004B686A {m} 6'] + quad(x0, y0, x0 + 640 / 3, y0 + 240, 9.9)
        # an item around (400,100) canvas, two triangles of one model; a text over its top, one 60 units right of it
        it = []
        for tri in (((385, 85), (415, 85), (415, 115)), ((385, 85), (415, 115), (385, 115))):
            it += ['b 0048EA4B 3F 3'] + [f'{x * sx} {y * sy} {3 * U:.9f} 0.3333 0.1 0.1' for x, y in tri]
        tx = ['b 0042B0BC 50 12'] + quad(396, 88, 400, 96, z) + quad(460, 88, 464, 96, z)
        f = ['F'] + til + (tx + ['R'] + it if textfirst else it + ['R'] + tx) + ['R', 'e']
        inp = [f'S {W} {H}', 'H 2', 'A 0', 'L 1', 'T 100', 'Q 0 1 1', 'w 0', f'IN {fix}', 'UV 2'] + f * 2
        out = subprocess.run([exe], input='\n'.join(inp) + '\n', capture_output=True, text=True).stdout.split('\n')
        b, i = [], 0
        while i < len(out):
            if out[i].startswith('B '):
                n = int(out[i].split()[1]); b.append([tuple(map(float, l.split())) for l in out[i + 1:i + 1 + n]]); i += n
            i += 1
        t = [x for x in b if len(x) == 12][-1]
        return [{round(p[2] / U, 2) for p in t[:6]}, {round(p[2] / U, 2) for p in t[6:]}], [p[:2] for p in t]
    for what, kw, want in (('3840x2160', {}, [{2.5}, {9.9}]), ('texts before the items', dict(textfirst=True), [{2.5}, {9.9}]),
                           ('a nearer text', dict(z=2.0), [{2.0}, {2.0}]), ('IN 0', dict(fix=0), [{9.9}, {9.9}]), ('gameplay', dict(tiles=False), [{9.9}, {9.9}])):
        got, at = run(3840, 2160, **kw)
        if got != want: errs.append(f'{what}: depths {got}, expected {want}')
        if at != run(3840, 2160, **dict(kw, fix=0))[1]: errs.append(f'{what}: the text moved')
    for W, H in ((1600, 1200), (2880, 2160), (1920, 1080), (1920, 1200), (3440, 1440)):   # 4:3 as well (2026-12-25)
        got, _ = run(W, H)
        if got != [{2.5}, {9.9}]: errs.append(f'{W}x{H}: depths {got}')
    print(f"{'ok  ' if not errs else 'FAIL'} item numbers (ItemNumbers=1): a text that meets a 3D item on a menu screen drawn in front of it and behind tooltips, in any order, 4:3 to 21:9; "
          f"other texts, gameplay and 0 untouched" + ('' if not errs else ':\n       ' + '\n       '.join(errs[:10])))
    return 1 if errs else 0


def thumb_cover_test(exe):
    """[Fixes] ScrollThumbOnTop (thumb_cover.inc, experimental, 2026-12-08): the original game hides the scroll
    thumb painted into the inventory background (exatru.b16) with its black brush (slot 4D, one texel u 250
    v 1, canvas 574.167-581.667 x 114.375-127.5), queued after the live thumb in the same bucket, so the thumb
    is hidden behind it where they meet. With TO 1 the cover is taken out and drawn again where the game
    placed it in the background tiles' bucket (HQ 4D), its bottom at canvas 128.25 instead of 127.5 (past the
    painted thumb's orange last row, 127.06-128.0); the brush elsewhere, a gameplay frame and TO 0:
    untouched."""
    W, H = 1920, 1080
    sx, sy = W / 640, H / 480
    def c(x0, y0, x1, y1, u0, v0, u1, v1):
        pts = ((x0, y0, u0, v0), (x1, y0, u1, v0), (x1, y1, u1, v1), (x0, y0, u0, v0), (x1, y1, u1, v1), (x0, y1, u0, v1))
        return [f'{x * sx} {y * sy} 0.0001 0.99999 {u / 256} {v / 256}' for x, y, u, v in pts]
    def run(sets, frame):
        inp = [f'S {W} {H}', 'H 1', 'A 0', 'L 1', 'T 100', 'Q 0 1 1', 'w 0', 'UV 1'] + sets + frame
        out = subprocess.run([exe], input='\n'.join(inp) + '\n', capture_output=True, text=True).stdout.split('\n')
        blocks, hq, i = [], [], 0
        while i < len(out):
            if out[i].startswith('B '):
                n = int(out[i].split()[1]); blocks.append([tuple(map(float, l.split())) for l in out[i + 1:i + 1 + n]]); i += n + 1
            else:
                if out[i].startswith('HQ '): hq.append([float(x) if k else x for k, x in enumerate(out[i].split()[1:])])
                i += 1
        return blocks, hq
    def xr(b): return (round(min(p[0] for p in b), 2), round(max(p[0] for p in b), 2))
    def yr(b): return (round(min(p[1] for p in b), 2), round(max(p[1] for p in b), 2))
    def flat(b): return xr(b)[0] == xr(b)[1]
    errs = []
    tiles = ['F']
    for k, mat in enumerate(('66', '67', '68', '69', '6A', '6B')):
        x0 = (k % 3) * 213.333; y0 = (k // 3) * 240
        tiles += [f'b 004B686A {mat} 6'] + c(x0, y0, x0 + 213.333, y0 + 240, 0, 0, 255, 255)
    thumb = ['b 004A9195 62 6'] + c(572.5, 101.25, 583.333, 113.438, 176, 124, 185, 135)
    cover = ['b 004A9195 4D 6'] + c(574.167, 114.375, 581.667, 127.5, 250, 1, 250, 1)
    other = ['b 004A9195 4D 6'] + c(100, 200, 140, 230, 250, 1, 250, 1)     # the brush elsewhere
    f = tiles + thumb + cover + other + ['R', 'e']
    on, onq = run(['TO 1'], f)
    off, offq = run(['TO 0'], f)
    if offq: errs.append(f'ScrollThumbOnTop=0: {len(offq)} quads drawn by us')
    if not flat(on[7]): errs.append(f'cover not taken out: x {xr(on[7])}')
    if [h[0] for h in onq] != ['4D']: errs.append(f'drawn by us {[h[0] for h in onq]}, expected the cover (4D) once')
    elif any(abs(a - b) > 0.02 for a, b in zip(onq[0][1:5], xr(off[7]) + (yr(off[7])[0], 128.25 * sy))): errs.append(f'cover drawn at {onq[0][1:5]}, expected where the game placed it {xr(off[7]) + yr(off[7])}, bottom at canvas 128.25 ({128.25 * sy:.2f})')
    if flat(on[6]) or xr(on[6]) != xr(off[6]) or yr(on[6]) != yr(off[6]): errs.append('the thumb changed')
    if flat(on[8]) or xr(on[8]) != xr(off[8]): errs.append('the brush elsewhere was taken')
    g = ['F', 'b 004B686A 4A 6'] + c(0, 420, 213.333, 480, 0, 192, 255, 255) + cover + ['R', 'e']
    gb, gq = run(['TO 1'], g)
    if gq or flat(gb[1]): errs.append('gameplay frame: the cover was taken')
    print(f"{'ok  ' if not errs else 'FAIL'} scroll thumb on top (ScrollThumbOnTop=1): the game's black cover in the scroll track drawn again in the background's bucket "
          f"where the game placed it (under the thumb); the brush elsewhere, gameplay and 0: the game's" + ('' if not errs else ':\n       ' + '\n       '.join(errs[:10])))
    return 1 if errs else 0


def hud_fade_test(exe):
    """[Debug] HudFadeTest (hud_fade.inc; HUD fade phase 1H, docs/HUD_FADE_PLAN.md, 2026-12-24): 0 hides the HUD
    in gameplay: every quad of the column and the bar (tiles, orb tops, compass, gauge fills, a column label,
    a column 3D model) collapsed, our own HUD quads (extended bar and fills, orb tops, sharp compass) not drawn.
    Kept: the cursor (also over the column), the quest message box and text, a glyph in the world, menus.
    100 changes nothing; 1-99 see-through (phase 1F, below); Hud=right and Hud=extended."""
    W, H = 3840, 2160
    sx, sy = W / 640, H / 480
    def q(x0, y0, x1, y1, u0=0.0, v0=0.0, u1=0.1, v1=0.1, rhw='0.99999'):
        pts = ((x0, y0, u0, v0), (x1, y0, u1, v0), (x1, y1, u1, v1), (x0, y0, u0, v0), (x1, y1, u1, v1), (x0, y1, u0, v1))
        return [f'{x} {y} 0.0001 {rhw} {u} {v}' for x, y, u, v in pts]
    def c(x0, y0, x1, y1, *uv): return q(x0 * sx, y0 * sy, x1 * sx, y1 * sy, *uv)
    hud = ['b 004B686A 49 6'] + c(536.667, 0, 640, 240, 132/256, 0, 1, 1)                      # 0 column tiles
    hud += ['b 004B686A 49 6'] + c(536.667, 240, 640, 420, 0, 0, 123/256, 191/256)              # 1
    hud += ['b 004B686A 4A 6'] + c(0, 420, 213.333, 480, 0, 192/256, 1, 1)                      # 2-4 bar tiles
    hud += ['b 004B686A 4A 6'] + c(213.333, 420, 426.667, 480, 0, 96/256, 1, 160/256)
    hud += ['b 004B686A 4A 6'] + c(426.667, 420, 640, 480, 0, 16/256, 1, 80/256)
    hud += ['b 004A9195 4A 6'] + c(27.5, 405.938, 78.333, 420, 33/256, 177/256, 93/256, 191/256)   # 5 orb top
    hud += ['b 0042B0BC 50 6'] + c(560, 100, 566, 108)                                          # 6 column label glyph
    hud += ['b 0048EA4B 3D 3'] + [f'{x * sx} {y * sy} 0.0001 0.3333 0.1 0.1' for x, y in ((583, 23), (600, 29), (585, 25))]   # 7 column model
    keep = ['b 004A9195 54 6'] + q(1000, 800, 1032, 832)                                         # 8 cursor in the world
    keep += ['B 00456ABD 4D 6'] + [l.rsplit(' ', 2)[0] for l in q(1722, 1755, 2119, 1837)]       # 9 quest message box
    keep += ['b 0042B0BC 4F 6'] + q(1741, 1775, 1800, 1814)                                      # 10 its text
    keep += ['b 0042B0BC 50 6'] + q(1500, 900, 1520, 930)                                        # 11 a glyph in the world
    pass2 = ['b 004A9195 59 6'] + c(36.833, 420.5, 70, 464.722, 12/256, 12/256, 51/256, 51/256)  # 12 compass
    pass2 += ['b 004B686A 4D 6'] + c(162.667, 431.333, 261.667, 446.889, 0, 0, 118/256, 13.06/256)   # 13 health fill
    frame = ['F'] + hud + keep + ['R'] + pass2 + ['R', 'e']
    def run(hf, wide, hc=1, f=frame):
        inp = [f'S {W} {H}', 'H 2', 'A 0', 'L 1', 'T 100', 'Q 0 1 1', f'w {wide}', 'OT 1', f'HC {hc}', f'HF {hf}'] + f
        out = subprocess.run([exe], input='\n'.join(inp) + '\n', capture_output=True, text=True).stdout.split('\n')
        blocks, hq, i = [], [], 0
        while i < len(out):
            if out[i].startswith('B '):
                n = int(out[i].split()[1]); blocks.append([tuple(map(float, l.split()[:2])) for l in out[i + 1:i + 1 + n]]); i += n + 1
            else:
                if out[i].startswith('HQ '): hq.append(out[i].split()[1])
                i += 1
        return blocks, hq
    def flat(b): return len(set(b)) == 1
    errs = []
    for wide in (0, 1):
        name = 'extended' if wide else 'right'
        on, onq = run(100, wide)
        hid, hidq = run(0, wide)
        if len(hid) != 14: errs.append(f'{name}: {len(hid)} buffers'); continue
        for k in (0, 1, 2, 3, 4, 5, 6, 7, 12, 13):
            if not flat(hid[k]): errs.append(f'{name}, HudFadeTest=0: HUD buffer {k} still drawn')
        for k in (8, 9, 10, 11):
            if hid[k] != on[k]: errs.append(f'{name}, HudFadeTest=0: buffer {k} (cursor, quest message, world glyph) changed')
        if hidq: errs.append(f'{name}, HudFadeTest=0: our HUD quads still drawn: {hidq}')
        if not onq: errs.append(f'{name}, HudFadeTest=100: our HUD quads (orb top, compass{", bar" if wide else ""}) missing: the test frame is wrong')
        if any(flat(b) for k, b in enumerate(on) if k in (0, 1, 6, 7, 8, 11)): errs.append(f'{name}, HudFadeTest=100: a quad was collapsed')
    # the cursor over the column stays
    over = ['F'] + hud + ['b 004A9195 54 6'] + q(3500, 300, 3532, 332) + ['R', 'e']
    b, _ = run(0, 1, 0, over)
    if flat(b[8]): errs.append('HudFadeTest=0: the cursor over the column was hidden')
    # menus: the six background tiles and a sprite on them stay
    m = ['F']
    for k, mat in enumerate(('66', '67', '68', '69', '6A', '6B')):
        x0 = (k % 3) * 213.333; y0 = (k // 3) * 240
        m += [f'b 004B686A {mat} 6'] + c(x0, y0, x0 + 213.333, y0 + 240, 0, 0, 1, 1)
    m += ['b 004A9195 4A 6'] + c(27.5, 405.938, 78.333, 420, 33/256, 177/256, 93/256, 191/256) + ['R', 'e']
    a, _ = run(0, 0, 0, m); b2, _ = run(100, 0, 0, m)
    if a != b2: errs.append('HudFadeTest=0: a menu frame changed')
    # --- [Interface] HudOpacity (phases 2H, 2F): solid at once over the HUD; 300 ms after the mouse leaves it fades over 400 ms to HudOpacity (0 = hidden)
    small = ['BC FF808080', 'b 004B686A 4A 6'] + c(0, 420, 213.333, 480, 0, 192/256, 1, 1) + ['b 004B686A 49 6'] + c(536.667, 0, 640, 240, 132/256, 0, 1, 1)
    def seq(hfd, steps, extra=()):
        """steps: (ms, ('C', x, y) | ('D', dx, dy) | None, 'g' gameplay | 'm' menu); one frame each (one late pass);
        returns per gameplay frame ('H' hidden | 'S' solid | alpha byte as int, for bar, column)"""
        inp = [f'S {W} {H}', 'H 2', 'A 0', 'L 1', 'T 100', 'Q 0 1 1', 'w 0', 'OT 1', 'HC 1', 'UV 3', f'HFD {hfd}'] + list(extra)
        kinds = []
        for ms, mouse, kind in steps:
            inp.append(f'HFT {ms}')
            if mouse and mouse[0] == 'C': inp.append(f'C {mouse[1]} {mouse[2]}')
            if mouse and mouse[0] == 'D': inp.append(f'D {mouse[1]} {mouse[2]} 0 0')
            if kind == 'm':
                fr = ['F']
                for k, mat in enumerate(('66', '67', '68', '69', '6A', '6B')):
                    x0 = (k % 3) * 213.333; y0 = (k // 3) * 240
                    fr += [f'b 004B686A {mat} 6'] + c(x0, y0, x0 + 213.333, y0 + 240, 0, 0, 1, 1)
                inp += fr + ['R']
            else: inp += ['F'] + small + ['RL']
            kinds.append(kind)
        out = subprocess.run([exe], input='\n'.join(inp + ['e']) + '\n', capture_output=True, text=True).stdout.split('\n')
        blocks, i = [], 0
        while i < len(out):
            if out[i].startswith('B '):
                n = int(out[i].split()[1]); blocks.append([l.split() for l in out[i + 1:i + 1 + n]]); i += n + 1
            else: i += 1
        def state(b):
            if len({(p[0], p[1]) for p in b}) == 1: return 'H'
            a = int(b[0][2], 16) >> 24
            return 'S' if a == 0xFF else a
        res, at = [], 0
        for kind in kinds:
            if kind == 'm': res.append(None); at += 6
            else: res.append((state(blocks[at]), state(blocks[at + 1]))); at += 2
        return res
    world, column, near_bar = ('C', 1000, 800), ('C', 3700, 500), ('C', 2000, 1805)
    steps = [(1000, world, 'g'), (1010, column, 'g'), (1200, world, 'g'), (1320, None, 'g'), (1500, None, 'g'), (1720, None, 'g'),
             (1800, near_bar, 'g'), (2000, None, 'm'), (2100, world, 'g'), (2800, None, 'g')]
    cur = lambda t, target: 100 - (100 - target) * (t - 300) // 400   # the DLL's opacity t ms after the mouse left (300 < t < 700)
    want = ['H', 'S', 'S', 255 * cur(310, 0) // 100, 255 * cur(490, 0) // 100, 'H', 'S', None, 'S', 'H']
    r = seq(0, steps)
    got = [None if x is None else x[0] for x in r]
    if got != want: errs.append(f'HudFade=0: per frame {got}, expected {want} (away, over the column, 190 ms after, 310 / 490 / 710 ms after, near the bar, menu, after the menu, 800 ms after)')
    if any(x is not None and x[0] != x[1] for x in r): errs.append(f'HudFade=0: bar and column differ: {r}')
    r = seq(50, steps)
    got = [None if x is None else x[0] for x in r]
    want50 = [127, 'S', 'S', 255 * cur(310, 50) // 100, 255 * cur(490, 50) // 100, 127, 'S', None, 'S', 127]
    if got != want50: errs.append(f'HudFade=50: per frame {got}, expected {want50} (half alpha away, solid over the HUD, never hidden)')
    if any(x and x != ('S', 'S') for x in seq(100, steps)): errs.append('HudFade=100: the HUD was not solid')
    # [Interface] HudFadeTime scales the delay and the fade: 50 % = 150 ms + 200 ms, 200 % = 600 ms + 800 ms
    for pct, d, f in ((50, 150, 200), (200, 600, 800)):
        ts = [(1000, world, 'g'), (1010, column, 'g'), (1010 + d - 10, world, 'g'), (1010 + d + f // 2, None, 'g'), (1010 + d + f + 10, None, 'g')]
        got = [x[0] for x in seq(0, ts, [f'HTM {pct}'])][1:]   # the first frame only starts the clock
        wt = ['S', 'S', 255 * (100 - 100 * (f // 2) // f) // 100, 'H']
        if got != wt: errs.append(f'HudFadeTime={pct}: per frame {got}, expected {wt}')
    # the real mouse of HudMouse: over the drawn column while the game's cursor is elsewhere
    r = seq(0, [(1000, ('C', 1000, 800), 'g'), (1500, ('D', 2700, -300), 'g')])
    if [x[0] for x in r] != ['H', 'S']: errs.append(f'HudFade=0 with HudMouse: {r} (expected hidden, then shown when the real mouse is over the column)')
    # native 4:3 (2880x2160, 2026-12-25, user: the HUD stayed see-through with the mouse over it): hidden over the world,
    # solid over the column and near the bar, where the game draws them (nothing is moved at 4:3)
    W0, H0, sx0, sy0, small0 = W, H, sx, sy, small
    W, H = 2880, 2160; sx, sy = W / 640, H / 480
    small = ['BC FF808080', 'b 004B686A 4A 6'] + c(0, 420, 213.333, 480, 0, 192/256, 1, 1) + ['b 004B686A 49 6'] + c(536.667, 0, 640, 240, 132/256, 0, 1, 1)
    r = seq(0, [(1000, ('C', 1000, 800), 'g'), (1010, ('C', 2780, 500), 'g'), (1500, ('C', 1500, 1805), 'g')])
    if [x[0] for x in r] != ['H', 'S', 'S']: errs.append(f'HudFade=0 at 2880x2160: {r} (expected hidden over the world, solid over the column and near the bar)')
    W, H, sx, sy, small = W0, H0, sx0, sy0, small0
    # Stock-like: Layout=0 never hides
    r = seq(0, [(1000, world, 'g')], ['L 0'])
    if r[0][0] != 'S': errs.append(f'HudFade=0 with Layout=0: {r[0][0]} (expected solid)')
    # --- HudFadeTest=1-99 (phase 1F): the HUD's quads of the early passes copied, collapsed there and drawn again, their alpha scaled,
    # in the late pass (after the world); the HUD's text of the late pass scaled where it is; cursor, tooltips, world text untouched
    late = ['b 0042B0BC 50 6'] + c(560, 100, 566, 108) + ['b 0042B0BC 50 6'] + q(1500, 900, 1520, 930) + ['b 004A9195 54 6'] + q(1000, 800, 1032, 832)
    ff = ['BC FF808080', 'F'] + hud + ['R'] + pass2 + ['R'] + late + ['RL', 'e']
    def runf(hf, wide):
        inp = [f'S {W} {H}', 'H 2', 'A 0', 'L 1', 'T 100', 'Q 0 1 1', f'w {wide}', 'OT 1', 'HC 1', f'HF {hf}', 'HA 1', 'UV 3'] + ff
        out = subprocess.run([exe], input='\n'.join(inp) + '\n', capture_output=True, text=True).stdout.split('\n')
        blocks, ha, i = [], [], 0
        while i < len(out):
            if out[i].startswith('B '):
                n = int(out[i].split()[1]); blocks.append([l.split() for l in out[i + 1:i + 1 + n]]); i += n + 1
            else:
                if out[i].startswith('HA '): ha.append(out[i].split()[1:])
                i += 1
        return blocks, ha
    for wide in (0, 1):
        name = 'extended' if wide else 'right'
        b100, h100 = runf(100, wide)
        b50, h50 = runf(50, wide)
        if len(b50) != 13: errs.append(f'see-through {name}: {len(b50)} buffers'); continue
        pos = lambda blk: sorted({(p[0], p[1]) for p in blk})
        for k in (0, 1, 2, 3, 4, 5, 6, 7, 8, 9):   # pass 1: 0-7 (tiles, orb top, label, model); pass 2: 8 compass, 9 fill
            if len(pos(b50[k])) != 1: errs.append(f'see-through {name}: early HUD buffer {k} still drawn where it is')
        copies = [h for h in h50 if h[1] == '7F808080']
        others = [h for h in h50 if h[1] != '7F808080']
        if others: errs.append(f'see-through {name}: our quads not at half alpha: {others}')
        if len(copies) < 8: errs.append(f'see-through {name}: {len(copies)} copies drawn in the late pass, expected the column, bar, orb top, label, model, compass and fill')
        if b50[10][0][2] != '7F808080': errs.append(f'see-through {name}: the late pass\'s column label not scaled in place: {b50[10][0][2]}')
        if b50[11] != b100[11] or b50[12] != b100[12]: errs.append(f'see-through {name}: world text or cursor changed')
        # the copies are where the game's quads are drawn at 100
        def rng(blk): xs = [float(p[0]) for p in blk]; ys = [float(p[1]) for p in blk]; return (round(min(xs), 1), round(max(xs), 1), round(min(ys), 1), round(max(ys), 1))
        got = {(round(float(h[2]), 1), round(float(h[3]), 1), round(float(h[4]), 1), round(float(h[5]), 1)) for h in copies}
        for k in (0, 1, 6):
            if rng(b100[k]) not in got: errs.append(f'see-through {name}: buffer {k} copied to another place ({rng(b100[k])} not in {sorted(got)[:4]}...)')
        if any(h[1] != 'FF808080' for h in h100): errs.append(f'see-through {name}: HudFadeTest=100 changed our quads\' alpha')
    # --- overlapping layers (plan U4, section 4c (a)): the depth pre-pass in the pass before the late one ('RP' = after RenderAllBuffers
    # from 005EF44C): every copy once at alpha 4 at its layer's depth (ranked by the game's depth, nearer = higher, equal = later higher),
    # the late copies at that depth - G/2; none with HudFadeLayers=0, a device without the depth test, the HUD solid or hidden
    Z0, G = 2.4e-4, 4.8e-7
    near = hud[:1] + [l.replace(' 0.0001 ', ' 0.00005 ') for l in hud[1:7]] + hud[7:]   # the first column tile nearer than every other layer
    def runp(hf, wide, extra=(), body=hud, passes=('RP',)):
        fr = ['BC FF808080', 'F'] + body + ['R'] + pass2 + ['R'] + list(passes) + late + ['RL', 'e']
        inp = [f'S {W} {H}', 'H 2', 'A 0', 'L 1', 'T 100', 'Q 0 1 1', f'w {wide}', 'OT 1', 'HC 1', f'HF {hf}', 'HA 1', 'UV 3'] + list(extra) + fr
        out = subprocess.run([exe], input='\n'.join(inp) + '\n', capture_output=True, text=True).stdout.split('\n')
        return [l.split()[1:] for l in out if l.startswith('HA ')]
    for wide in (0, 1):
        name = 'extended' if wide else 'right'
        ha = runp(50, wide)
        pre = [h for h in ha if h[1] == '04808080']
        fin = [h for h in ha if h[1] == '7F808080']
        if len(pre) < 8 or len(pre) != len(fin): errs.append(f'layers {name}: {len(pre)} pre-pass quads, {len(fin)} late copies (expected one each per copy, at least 8)'); continue
        zs = sorted(float(h[6]) for h in pre)
        if abs(zs[-1] - Z0) > 1e-9 or any(abs((b - a) - G) > 1e-10 for a, b in zip(zs, zs[1:])): errs.append(f'layers {name}: pre-pass depths not Z0 - r*G: {zs[:3]}...{zs[-2:]}')
        key = lambda h: (h[0], h[2], h[3], h[4], h[5])
        zpre = {key(h): float(h[6]) for h in pre}
        for h in fin:
            if key(h) not in zpre: errs.append(f'layers {name}: a late copy without its pre-pass quad: {h}'); break
            if abs(float(h[6]) - (zpre[key(h)] - G / 2)) > 1e-10: errs.append(f'layers {name}: late copy {h[0]} at z {h[6]}, expected its pre-pass depth - G/2'); break
        # equal game depth: the later copy is the higher layer (the compass, material 59, over the bar and column)
        comp = [zpre[k] for k in zpre if k[0] == '59']
        tiles = [zpre[k] for k in zpre if k[0] in ('49', '4A', 'F3')]
        if not comp or not tiles or min(comp) >= min(tiles): errs.append(f'layers {name}: the compass is not above the tiles (compass {comp}, tiles {tiles[:3]})')
        # the nearer game depth wins over the order: the first column tile drawn nearer than every other layer becomes the top layer
        ha2 = runp(50, wide, body=near)
        pre2 = {key(h): float(h[6]) for h in ha2 if h[1] == '04808080'}
        col = [z for k, z in pre2.items() if k[0] == '49' and float(k[3]) < 1100]   # key = (material, x0, x1, y0, y1): the upper column tile
        if not col or min(col) != min(pre2.values()): errs.append(f'layers {name}: the nearest game layer (the column tile at z 0.00005) is not the top layer')
        for extra, why in ((['HL 0'], 'HudFadeLayers=0'), (['HZ 0'], 'no depth test on the device')):
            ha3 = runp(50, wide, extra)
            if any(h[1] == '04808080' for h in ha3): errs.append(f'layers {name}, {why}: a pre-pass was drawn')
            if any(h[1] == '7F808080' and abs(float(h[6]) - 0.0001) > 1e-9 for h in ha3): errs.append(f'layers {name}, {why}: late copies not at their own depth')
        if any(h[1] == '04808080' for h in runp(100, wide) + runp(0, wide)): errs.append(f'layers {name}: a pre-pass with the HUD solid or hidden')
        ha4 = runp(50, wide, passes=())
        if any(h[1] == '04808080' for h in ha4) or any(h[1] == '7F808080' and abs(float(h[6]) - 0.0001) > 1e-9 for h in ha4): errs.append(f'layers {name}: without the pre-pass the late copies changed')
    # --- solid in combat (plan section 4d (C)): while the enemy's gauge is drawn and 3 s after it, and 3 s after the player's
    # health or mana fill gets shorter, the HUD counts as "mouse over it"; then the usual 300 ms delay and 400 ms fade
    def fills(hp, mp, enemy):
        f = []
        if hp: f += ['b 004B686A 4D 6'] + c(162.667, 431.333, 162.667 + hp, 446.889, 0, 0, hp / 256, 13.06 / 256)
        if mp: f += ['b 004B686A 4D 6'] + c(162.667, 455.778, 162.667 + mp, 471.333, 0, 17 / 256, mp / 256, 30 / 256)
        if enemy: f += ['b 004B686A 4D 6'] + c(355.167, 455.778, 355.167 + enemy, 471.333, 0, 0, enemy / 256, 13.06 / 256)
        return f
    def seqc(hfd, steps, wide=0):
        inp = [f'S {W} {H}', 'H 2', 'A 0', 'L 1', 'T 100', 'Q 0 1 1', f'w {wide}', 'OT 1', 'HC 1', 'UV 3', f'HFD {hfd}', 'C 1000 800']
        for ms, hp, mp, en in steps:
            inp += [f'HFT {ms}', 'F'] + small + fills(hp, mp, en) + ['RL']
        out = subprocess.run([exe], input='\n'.join(inp + ['e']) + '\n', capture_output=True, text=True).stdout.split('\n')
        blocks, i = [], 0
        while i < len(out):
            if out[i].startswith('B '):
                n = int(out[i].split()[1]); blocks.append([l.split() for l in out[i + 1:i + 1 + n]]); i += n + 1
            else: i += 1
        res, at = [], 0
        for ms, hp, mp, en in steps:
            b = blocks[at + 1]   # the column tile (the bar tile is taken by the extended bar)
            a = int(b[0][2], 16) >> 24
            res.append('H' if len({(p[0], p[1]) for p in b}) == 1 else 'S' if a == 0xFF else a)
            at += 2 + sum(1 for x in (hp, mp, en) if x)
        return res
    fade = lambda t: 255 * (100 - 50 * (t - 300) // 400) // 100
    # the fills come after the HUD in a frame (pass 2), so a sign shows from the next frame on
    steps = [(1000, 118, 140, 0), (1100, 118, 140, 0), (1200, 100, 140, 0), (1250, 100, 140, 0), (3000, 100, 140, 0), (4150, 100, 140, 0), (4300, 100, 140, 0), (4700, 100, 140, 0), (5200, 100, 140, 0),
             (6000, 100, 140, 147), (6050, 100, 140, 147), (8000, 100, 140, 90), (8500, 100, 140, 0), (11400, 100, 140, 0), (12000, 100, 140, 0), (12100, 100, 120, 0), (12150, 100, 120, 0),
             (16000, 130, 120, 0), (16100, 140, 147, 0)]
    want = [127, 127, 127, 'S', 'S', 'S', 'S', fade(4700 - 4150), 127, 127, 'S', 'S', 'S', 127, 127, 127, 'S', 127, 127]
    for wide in (0, 1):
        got = seqc(50, steps, wide)
        if got != want: errs.append(f'combat ({"extended" if wide else "right"}): per frame {got}, expected {want} (first fills, health down, held 3 s, delay, fade, enemy gauge, held 3 s, mana down, health and mana up)')
    got = seqc(0, steps[:4])
    if got != ['H', 'H', 'H', 'S']: errs.append(f'combat, HudFade=0: {got} (expected hidden, then shown when health goes down)')
    if any(x != 'S' for x in seqc(100, steps)): errs.append('combat, HudFade=100: the HUD was not solid')
    # low health (phase 3): solid while the health fill is below 30 % of a full one (122.5 canvas units); one frame late, then the delay and fade
    low = [(1000, 30, 140, 0), (1100, 30, 140, 0), (5000, 30, 140, 0), (5100, 60, 140, 0), (5150, 60, 140, 0), (5600, 60, 140, 0), (6200, 60, 140, 0), (7000, 36, 140, 0), (7050, 37, 140, 0), (8000, 37, 140, 0)]
    # 7000: 36 < 36.75 is low and also a drop from 60 (the 3 s combat hold runs to 10000); 37 is not low
    wantl = [127, 'S', 'S', 'S', 'S', fade(500), 127, 127, 'S', 'S']
    for wide in (0, 1):
        got = seqc(50, low, wide)
        if got != wantl: errs.append(f'low health ({"extended" if wide else "right"}): per frame {got}, expected {wantl}')
    got = seqc(50, [(1000, 40, 140, 0), (1100, 40, 140, 0), (2000, 40, 140, 0)])
    if got != [127, 127, 127]: errs.append(f'low health: 40 of 122.5 (33 %) made the HUD solid: {got}')
    print(f"{'ok  ' if not errs else 'FAIL'} hud fade: HudFadeTest=0 hides column, bar, orb tops, compass, fills, labels and models, and our own HUD quads (right and extended); cursor, quest message, world text and menus kept; 100 changes nothing; HudFade: solid at once over or near the HUD (game cursor and HudMouse) and after a menu, 300 ms after leaving it fades over 400 ms to HudFade (0 hidden, 50 half); 100 and Layout=0 always solid; HudFadeTest=50: early HUD quads copied, collapsed and drawn at half alpha in the late pass at their places (right and extended), the late pass's HUD text scaled in place, cursor and world text kept; overlapping layers: a depth pre-pass at alpha 4 in the pass before the late one, one depth per layer ranked by the game's depth (later on ties), late copies half a step nearer; none with HudFadeLayers=0, without the depth test, solid or hidden, or without that pass; combat: solid while the enemy's gauge is drawn and 3 s after it or after health or mana goes down, then the delay and fade (right and extended); low health: solid while the health fill is below 30 % of full")
    for e in errs: print('       ' + e)
    return 1 if errs else 0

def compass_dialog_tests(exe):
    """[Fixes] HudCompass (hud_compass.inc) and [Fixes] DialogBoxes (dialog_boxes.inc), experimental (user,
    2026-12-07): the game draws both as smoothed sprites. Compass (texture slot 59, texels 12-51, canvas
    36.833-70 x 420.5-464.722 at rest): in gameplay (with HudOrbTops on) and on the inventory screen it is
    taken out and drawn again with its own material in the bottom tiles' bucket, where the game placed it,
    in gameplay in a pass of its own after the HUD's (session 6180 capture 11), so the bucket is kept from
    that pass and the orb tops are already under it (HudOrbTops on or off); grown (its animation) or HC 0:
    as the game drew it. Dialog box (sessions 872 / 16796): the save list's six tiles in one flush,
    then the box in a flush of its own: frame (B, 255 x 191 texels in 256 x 192) and two halves (C, 126 x 71
    in 127 x 72); with DB 1 all three taken out and drawn again where the game placed them, frame first,
    full texels. Options controls behind the box move first (session 27424). Unknown and incomplete
    groups, gameplay and DB 0 stay untouched."""
    W, H = 3840, 2160
    sx, sy = W / 640, H / 480
    def c(x0, y0, x1, y1, u0, v0, u1, v1):
        pts = ((x0, y0, u0, v0), (x1, y0, u1, v0), (x1, y1, u1, v1), (x0, y0, u0, v0), (x1, y1, u1, v1), (x0, y1, u0, v1))
        return [f'{x * sx} {y * sy} 0.0001 0.99999 {u / 256} {v / 256}' for x, y, u, v in pts]
    def run(sets, frame):
        inp = [f'S {W} {H}', 'H 2', 'A 0', 'L 1', 'T 100', 'Q 0 1 1', 'w 0', 'UV 1'] + sets + frame
        out = subprocess.run([exe], input='\n'.join(inp) + '\n', capture_output=True, text=True).stdout.split('\n')
        blocks, hq, i = [], [], 0
        while i < len(out):
            if out[i].startswith('B '):
                n = int(out[i].split()[1]); blocks.append([tuple(map(float, l.split())) for l in out[i + 1:i + 1 + n]]); i += n + 1
            else:
                if out[i].startswith('HQ '): hq.append([float(x) if k else x for k, x in enumerate(out[i].split()[1:])])
                i += 1
        return blocks, hq
    def xr(b): return (round(min(p[0] for p in b), 2), round(max(p[0] for p in b), 2))
    def yr(b): return (round(min(p[1] for p in b), 2), round(max(p[1] for p in b), 2))
    def uvr(b): return (round(min(p[2] for p in b), 2), round(max(p[2] for p in b), 2), round(min(p[3] for p in b), 2), round(max(p[3] for p in b), 2))
    def flat(b): return xr(b)[0] == xr(b)[1]
    def same(a, b, skip=()): return [(xr(x), yr(x), uvr(x)) for k, x in enumerate(a) if k not in skip] == [(xr(x), yr(x), uvr(x)) for k, x in enumerate(b) if k not in skip]
    def at(h, g, t): return all(abs(a - b) <= 0.02 for a, b in zip(h[1:], xr(g) + yr(g) + tuple(x / 256 for x in t)))
    errs = []
    # --- compass, gameplay (Hud=right): the HUD pass (bar tiles, left orb top), then the compass in a pass of its own
    compass = ['b 004A9195 59 6'] + c(36.833, 420.5, 70, 464.722, 12, 12, 51, 51)
    g = ['F', 'b 004B686A 4A 6'] + c(0, 420, 213.333, 480, 0, 192, 255, 255) + ['b 004B686A 4A 6'] + c(213.333, 420, 426.667, 480, 0, 96, 255, 159) \
        + ['b 004A9195 4A 6'] + c(27.5, 405.938, 78.333, 420, 33, 177, 93, 191) + ['R'] + compass + ['R', 'e']
    on, onq = run(['OT 1', 'HC 1'], g)
    off, offq = run(['OT 1', 'HC 0'], g)
    if not flat(on[3]): errs.append(f'gameplay: compass not taken out: x {xr(on[3])}')
    if [h[0] for h in onq] != ['4A', '59']: errs.append(f'gameplay: drawn by us {[h[0] for h in onq]}, expected the orb top, then the compass (over it)')
    elif not at(onq[1], off[3], (12, 52, 12, 52)): errs.append(f'gameplay: compass drawn at {onq[1][1:]}, expected where the game placed it, texels 12-51')
    if not same(on, off, (2, 3)): errs.append('gameplay: other quads changed')
    nb, nq = run(['OT 0', 'HC 1'], g)
    if not flat(nb[3]) or [h[0] for h in nq] != ['59']: errs.append(f'gameplay with HudOrbTops=0: compass {xr(nb[3])}, drawn by us {[h[0] for h in nq]} (expected taken: the orb top is in the earlier pass)')
    import math
    for angle in (0, 37, 45, 90, 162, 225, 309):
        sn, cs = math.sin(math.radians(angle)), math.cos(math.radians(angle))
        rotated = compass[:1]
        for line in compass[1:]:
            x,y,tail = line.split(' ',2)
            dx,dy = float(x)-320, float(y)-1992
            rotated.append(f'{320+cs*dx-sn*dy} {1992+sn*dx+cs*dy} {tail}')
        frame = g[:-9] + rotated + ['R','e']
        gb,gq = run(['OT 0','HC 1'],frame)
        orig,_ = run(['OT 0','HC 0'],frame)
        if not flat(gb[3]) or len(gq)!=1 or not at(gq[0],orig[3],(12,52,12,52)):
            errs.append(f'compass at {angle} degrees: {gq}')
    for wrong in [c(290,420,323,464,12,12,51,51), c(36,420,70,464,12,12,50,51)]:
        gb,gq = run(['OT 0','HC 1'],g[:-8]+wrong+['R','e'])
        if flat(gb[3]) or gq: errs.append('unrelated sprite taken as compass')
    # --- compass, inventory screen (six background tiles)
    m = ['F']
    for k, mat in enumerate(('66', '67', '68', '69', '6A', '6B')):
        x0 = (k % 3) * 213.333; y0 = (k // 3) * 240
        m += [f'b 004B686A {mat} 6'] + c(x0, y0, x0 + 213.333, y0 + 240, 0, 0, 255, 255)
    m += compass + ['R', 'e']
    mb, mq = run(['MO 1', 'HC 1'], m)
    mb0, _ = run(['MO 1', 'HC 0'], m)
    if not flat(mb[6]) or [h[0] for h in mq] != ['59'] or (mq and not at(mq[0], mb0[6], (12, 52, 12, 52))):
        errs.append(f'inventory screen: compass {xr(mb[6])}, drawn by us {mq}')
    # --- dialog box: the save list, then the box in its own flush
    bg = ['F']
    for k, mat in enumerate(('66', '67', '68', '69', '6A', '6B')):
        x0 = (k % 3) * 213.333; y0 = (k // 3) * 240
        bg += [f'b 004B686A {mat} 6'] + c(x0, y0, x0 + 213.333, y0 + 240, 0, 0, 255, 255)
    box = ['b 004A9195 B 6'] + c(213.333, 120, 426.667, 300, 0, 0, 255, 191) \
        + ['b 004A9195 C 6'] + c(213.333, 232.444, 319.167, 300, 0, 120, 126, 191) \
        + ['b 004A9195 C 6'] + c(320.833, 232.444, 426.667, 300, 129, 120, 255, 191)
    d = bg + ['R'] + box + ['R', 'e']
    don, donq = run(['DB 1'], d)
    doff, doffq = run(['DB 0'], d)
    if doffq: errs.append(f'DialogBoxes=0: {len(doffq)} quads drawn by us')
    if not all(flat(don[k]) for k in (6, 7, 8)): errs.append(f'dialog: box pieces not taken out: {[xr(don[k]) for k in (6, 7, 8)]}')
    want = [('B', (0, 256, 0, 192)), ('C', (0, 127, 120, 192)), ('C', (129, 256, 120, 192))]
    if [h[0] for h in donq] != [w for w, _ in want]: errs.append(f'dialog: drawn by us {[h[0] for h in donq]}, expected B, C, C')
    else:
        for h, (_, t), k in zip(donq, want, (6, 7, 8)):
            expected = doff[k]
            if k != 6:
                top, bottom = yr(doff[6])
                expected = [(x, top + (bottom-top)*120/192 if y < bottom-1 else y, u, v) for x,y,u,v in expected]
            if not at(h, expected, t): errs.append(f'dialog {h[0]}: {h[1:]}, expected frame grid with texels {t}')
    if not same(don, doff, (6, 7, 8)): errs.append('dialog: the background changed')
    # a sprite inside the box's place without the frame, and a gameplay frame: untouched
    lone = bg + ['R'] + box[7:] + ['R', 'e']
    lb, lq = run(['DB 1'], lone)
    if lq or flat(lb[6]): errs.append('a half of the box without its frame was taken')
    # the in-game options: the screen's own sprites (a row) before the box in the same pass, the cursor after
    opt = bg + ['b 004A9195 67 6'] + c(213.333, 150, 295.833, 181.778, 0, 0, 98, 37) + box + ['b 004A9195 52 6'] + c(331.5, 303.333, 336.833, 310.444, 0, 0, 31, 31) + ['R', 'e']
    ob, oq = run(['DB 1'], opt)
    if oq or any(flat(ob[k]) for k in (7, 8, 9)): errs.append('unknown overlapping sprite changed')
    controls = []
    for y, end, x in [(31.778,65.556,295.833),(110.444,142.444,295.833),(150,181.778,295.833),(191.111,220.222,296.5)]:
        controls += ['b 004A9195 67 6'] + c(213.333,y,x,end,0,34,99,71)
    controls += ['b 004A9195 63 6'] + c(237.833,260.444,254.5,296.222,73,22,92,59)
    cursor = ['b 004A9195 52 6'] + c(331.5,250,336.833,257.111,0,0,31,31)
    # SharpCursor: preserve placement and frame selection over a dialog and in play.
    for mat,u,v in [('52',0,128),('52',224,32),('53',96,64),('54',32,0),('54',224,96),('59',0,0),('52',1,0)]:
        ptr = [f'b 004A9195 {mat} 6'] + c(331.5,250,336.833,257.111,u,v,u+31,v+31)
        for prefix in (['F'],bg+box):
            frame = prefix+ptr+['R','e']
            for size in (100,300):
                cfg = ['DB 1',f'CSZ {size}']
                orig,prior = run(cfg+['SC 0'],frame)
                got,out = run(cfg+['SC 1'],frame)
                if mat=='59' or u==1:
                    if out!=prior or got!=orig: errs.append('SharpCursor changed unrelated sprite')
                elif (not flat(got[-1]) or len(out)!=len(prior)+1 or out[:-1]!=prior or
                      out[-1][0]!=mat or not at(out[-1],orig[-1],(u,u+32,v,v+32)) or
                      max(abs(a-b)>0.0001 for a,b in zip(out[-1][5:],(u/256,(u+32)/256,v/256,(v+32)/256)))):
                    errs.append(f'SharpCursor {mat} {u},{v} at {size}%: {out[-1:]}')
    scene = bg + controls + box + cursor + ['R','e']
    base, _ = run(['DB 0'], scene)
    moved, draws = run(['DB 1'], scene)
    if [h[0] for h in draws] != ['67','67','67','63','B','C','C'] or draws[4:] != donq:
        errs.append(f'options draw order or dialog grid: {draws}')
    if not same(moved, base, range(7,14)) or not all(flat(moved[k]) for k in range(7,14)):
        errs.append('options overlap selection or cursor changed')
    for h,k in zip(draws[:4],range(7,11)):
        if not at(h,base[k],(73,92,22,59) if k==10 else (0,99,34,71)): errs.append('options control moved')
    # Options (10452, 27424). Source widths/heights include the missing final texel.
    def options_test(game, down, row, overlay):
        controls, expected = [], []
        def control(mat,x,y,w,h,u,v,uw,vh):
            controls.extend([f'b 004A9195 {mat} 6'] + c(x,y,x+w,y+h,u,v,u+uw-1,v+vh-1))
            expected.append((mat,(u,u+uw,v,v+vh)))
        def button(x,y,num):
            control('64',x,y,91.667,35.625,74,178,110,38)
            control('64' if down==num else '63',x+16.5,y+9.375,66.5 if num==3 else 56.667,16.875,
                    94 if down==num else 120,188,68,18)
        button(275,440.625,0)
        for y in [31.778,71.111,110.444,150,191.111]:
            control('67',213.333,y,82.5,32,0,34,100,38)
        for j,x in enumerate([237.833,175,440]):
            control('63',x,260.444+39.4*j,16.667,35.78,73,22,20,38)
            control('69',161.5,270+39.4*j,9.333,16.83,194,32,12,18)
            control('6B',468.167,270+39.4*j,9.333,16.83,50,32,12,18)
        if game:
            for j,x in enumerate([83.333,275,465]): button(x,384.375,j+1)
        points = [(319,456),(125,404),(319,404),(510,404),(375,48),(255,48),(375,90),(375,126),(375,166),(375,207)]
        text = [f'b 0042B0BC 50 {6*len(points)}']
        for x,y in points: text += c(x,y,x+4,y+5,1,1,5,7)
        seq = bg + controls + (box if overlay else []) + text + cursor + ['R','e']
        sets = ['WM 0 0 66','WA 2 0','DB 1','OV 2075 152 475 134' if row else 'OV 0 0 0 0']
        base, old = run(sets+['OS 0'],seq)
        moved, out = run(sets+['OS 1'],seq)
        n = len(expected)
        if len(out) != n + (3 if overlay else 0) or (overlay and out[n:] != donq):
            errs.append(f'options redraw count/order {len(out)} vs {n}, overlay {overlay}')
        if not overlay and old: errs.append('options off still drew sprites')
        for j,(mat,uv) in enumerate(expected):
            if j>=len(out) or out[j][0]!=mat or not flat(moved[j+6]) or not at(out[j],base[6+j],uv):
                errs.append(f'options sprite {j} expected {mat} {uv}')
        if moved[-1]!=base[-1]: errs.append('options moved cursor')
        for k,(a,b) in enumerate(zip(base[-2],moved[-2])):
            target = (k//6==down or (row and k//6==4))
            centre = (0,0,0,0,4.5,0,1.5,1.5,0.5,1.5)[k//6]
            delta = centre + (3.5 if target else 0)
            if abs(b[1]-a[1]-delta)>0.01 or a[0]!=b[0]:
                errs.append(f'options label {k//6}, expected extra {delta}, got {b[1]-a[1]}')
                break
        if not game:
            for wrong,group in [(1,controls),(2,controls[:-7])]:
                _,z=run(['WM 0 0 66',f'WA {wrong} 0','OS 1'],bg+group+['R','e'])
                if z: errs.append('options took wrong screen or partial group')
    options_test(False,-1,True,False)
    options_test(False,0,False,False)
    for button_index in range(4): options_test(True,button_index,False,False)
    options_test(True,-1,False,True)
    # Original sprite records from saved EBX. The game's draw material is C in both states.
    for left,right,mats in [('1E4CD48','1E4CD90','BBB'), ('1E4CD6C','1E4CD90','BCB'),
                            ('1E4CD48','1E4CDB4','BBC'), ('1E4CD90','1E4CD48','BCC')]:
        tagged = box[:7] + ['DBS '+left] + box[7:14] + ['DBS '+right] + box[14:]
        for earlier in ([],controls):
            scene = bg + earlier + tagged + cursor + ['R','e']
            before, offdraws = run(['DB 0'],scene)
            after, ondraws = run(['DB 1'],scene)
            if offdraws or not same(before, base if earlier else run(['DB 0'],bg+box+cursor+['R','e'])[0]):
                errs.append('disabled dialog changed')
            if ondraws[-3:] != [[m]+q[1:] for m,q in zip(mats,donq)]:
                errs.append(f'dialog button states {left}/{right}: {ondraws}')
    # Same call order as the captures. Mix both labels, prompt and unrelated text in a
    # single glyph batch. The pressed glyph arrives with the game's one pixel included.
    def dialog_labels(width, height):
        nonlocal W, H, sx, sy
        W, H, sx, sy = width, height, width/640, height/480
        tiles = ['F']
        for k in range(6):
            x, y = (k%3)*640/3, (k//3)*240
            tiles += [f'b 004B686A {0x66+k:X} 6'] + c(x,y,x+640/3,y+240,0,0,255,255)
        frame = ['b 004A9195 B 6'] + c(640/3,120,1280/3,300,0,0,255,191)
        def sample(pressed, enabled, complete=True):
            left = '1E4CD6C' if pressed == 1 else '1E4CD48'
            right = '1E4CDB4' if pressed == 2 else '1E4CD90'
            group = frame + ['DBS '+left, 'b 004A9195 C 6'] + c(640/3,232.5,319.167,300,0,120,126,191)
            if complete:
                group += ['DBS '+right, 'b 004A9195 C 6'] + c(320.833,232.5,1280/3,300,129,120,255,191)
            glyphs = ['b 0042B0BC 51 24']
            for part,x,y in [(1,260,260),(2,380,260),(0,320,170),(0,150,260)]:
                y += (part != 0 and part == pressed)/sy
                glyphs += c(x,y,x+5,y+8,1,1,5,7)
            blocks, _ = run([f'DB {enabled}'], tiles+glyphs+group+glyphs+['R','e'])
            return blocks[6], blocks[-1]
        for enabled,complete in [(1,True),(0,True),(1,False)]:
            resting = sample(0,enabled,complete)
            for pressed in (1,2):
                samples = sample(pressed,enabled,complete)
                for batch in (0,1):
                    for k,(a,b) in enumerate(zip(resting[batch],samples[batch])):
                        dy = (sy if enabled and complete and batch else 1) if k//6+1 == pressed else 0
                        if abs(b[1]-a[1]-dy) > 0.01 or b[0] != a[0] or b[2:] != a[2:]:
                            errs.append(f'dialog {height}p DB {enabled} complete {complete} batch {batch} button {pressed} vertex {k}: {a} -> {b}, expected dy {dy}')
                            break
    for width,height in [(854,480),(1280,720),(1920,1080),(2560,1440),(3840,2160)]:
        dialog_labels(width,height)
    for partial in ([],box[:7],box[:14]):
        scene = bg + controls + partial + ['R','e']
        untouched, draws = run(['DB 1'], scene)
        if draws or not same(untouched,run(['DB 0'],scene)[0]): errs.append('partial dialog changed')
    gd = ['F', 'b 004B686A 4A 6'] + c(0, 420, 213.333, 480, 0, 192, 255, 255) + box + ['R', 'e']
    gdb, gdq = run(['DB 1'], gd)
    if gdq or flat(gdb[1]): errs.append('gameplay: the box was taken')
    print(f"{'ok  ' if not errs else 'FAIL'} compass and dialog box (HudCompass=1, DialogBoxes=1, OptionsScreen both layouts and label presses): compass drawn again in the bottom tiles' bucket "
          f"(gameplay, in its own pass, and inventory; rotated: full texels); quit/load box drawn again in the background's bucket after overlapping options controls, "
          f"frame 256 x 192 and halves 127 x 72 on the frame grid, label presses scaled at 480-2160p; 0 = the game's"
          + ('' if not errs else ':\n       ' + '\n       '.join(errs[:10])))
    return 1 if errs else 0


def long_text_test(exe):
    """[Fixes] LongText (text_buffer.inc, experimental, 2026-12-07; docs/TEXT_BUFFER_OVERFLOW_PLAN.md): the
    renderer keeps one vertex buffer per material (2000 vertices); an AddTri that does not fit makes it draw
    that buffer at once and start it again (session 26492 capture 19, the letter from Andrus at 4K: 2184
    vertices of page 0x50). The harness simulates that (RB) and prints what is drawn (DR blocks). Frame: the
    six menu tiles, then 40 text batches of 10 glyph quads (2400 vertices) in one pass. LT 1: every glyph
    drawn exactly once, where the layout places it without the simulation. LT 0: some glyphs drawn at the
    game's place or moved twice (the bug). Guard alone (the fix told a wrong size, so it never flushes
    early): nothing moved twice. Mutation: guard off too: glyphs moved twice, the check must see it."""
    W, H = 3840, 2160
    frame = ['F']
    for k, mat in enumerate(('66', '67', '68', '69', '6A', '6B')):
        x0 = (k % 3) * W / 3; y0 = (k // 3) * H / 2; x1 = x0 + W / 3; y1 = y0 + H / 2
        frame += [f'B 004B686A {mat} 6'] + [f'{x} {y} 0.0001 1' for x, y in ((x0, y0), (x1, y0), (x1, y1), (x0, y0), (x1, y1), (x0, y1))]
    game = []                                     # each glyph's top-left corner as the game draws it
    for b in range(40):
        frame.append('B 0042B0BC 50 60')
        for g in range(10):
            x0 = 2300 + g * 100 + (b % 4) * 7; y0 = 400 + b * 41; x1 = x0 + 20; y1 = y0 + 28
            game.append((round(x0, 3), round(y0, 3)))
            frame += [f'{x} {y} 0.0001 1' for x, y in ((x0, y0), (x1, y0), (x1, y1), (x0, y0), (x1, y1), (x0, y1))]
    frame += ['R', 'e']
    def run(sets):
        inp = [f'S {W} {H}', 'H 2', 'A 0', 'L 1', 'T 100', 'Q 1 0 0', 'w 0'] + sets + frame
        return subprocess.run([exe], input='\n'.join(inp) + '\n', capture_output=True, text=True).stdout.split('\n')
    def corners(vs): return [(round(min(x for x, _ in vs[q:q + 6]), 3), round(min(y for _, y in vs[q:q + 6]), 3)) for q in range(0, len(vs), 6)]
    def drawn(out, mat='50'):
        got, i = [], 0
        while i < len(out):
            if out[i].startswith('DR '):
                _, m, n = out[i].split(); n = int(n)
                if m == mat: got += corners([tuple(map(float, l.split())) for l in out[i + 1:i + 1 + n]])
                i += n + 1
            else: i += 1
        return got
    ref, i = [], 0                                # the layout's places without the simulation (no early draw)
    out = run(['LT 1'])
    while i < len(out):
        if out[i].startswith('B '):
            n = int(out[i].split()[1]); blk = [tuple(map(float, l.split())) for l in out[i + 1:i + 1 + n]]; i += n + 1
            if n == 60: ref += corners(blk)
        else: i += 1
    errs = []
    if len(ref) != 400: errs.append(f'reference: {len(ref)} glyphs, expected 400')
    moved = {g: r for g, r in zip(game, ref)}
    if ref and all(g == r for g, r in zip(game, ref)): errs.append('reference: the layout did not move the text (menu pillarbox expected)')
    fix = drawn(run(['RB 2000', 'LT 1']))
    if sorted(fix) != sorted(ref): errs.append(f'LT 1: {len(fix)} glyphs drawn, {len(set(fix) & set(ref))} where the layout places them (expected all 400, once each)')
    bug = drawn(run(['RB 2000', 'LT 0']))
    if sorted(bug) == sorted(ref): errs.append('LT 0: drawn as with the fix (the simulation shows no overflow?)')
    ok_places = set(game) | set(ref)
    guard = drawn(run(['RB 2000', 'RF 4000', 'LT 1']))
    twice = [g for g in guard if g not in ok_places]
    if twice or len(guard) != 400: errs.append(f'guard alone: {len(twice)} glyph(s) moved twice, {len(guard)} drawn')
    mut = drawn(run(['RB 2000', 'RF 4000', 'LT 1', 'TN 1']))
    if not [g for g in mut if g not in ok_places]: errs.append('mutation (guard off, fix told a wrong size): no glyph moved twice, so the check cannot see the bug')
    print(f"{'ok  ' if not errs else 'FAIL'} long text (LongText=1): 2400 text vertices in one pass with a 2000-vertex renderer buffer: every glyph drawn once where the layout places it; "
          f"0 = drawn unmoved or moved twice; the guard alone moves nothing twice (mutation checked)"
          + ('' if not errs else ':\n       ' + '\n       '.join(errs[:10])))
    return 1 if errs else 0


def description_spacing_test(exe):
    """[FontFixes] DescriptionSpacing (text_box.inc, experimental, 2026-12-07; docs/DESCRIPTION_SPACING_PLAN.md):
    the scrolling item description box (session phase 0 at 4K: box 1050 x 843 game px). BW: the width the
    patched line breakers wrap at, (right - left) x slope - margin: 767 at 4K 16:9 (slope 0.75), the game's
    1030 with DescriptionSpacing=0, at 4:3 and with the layout and the cap off. Frame: the six menu tiles, a
    box noted by the per-line hook (BX), two lines of glyphs inside it and one glyph outside. DS 1: the
    glyphs inside moved by the box's left edge (the game's pitch kept), the one outside by its own centre.
    DS 0 (and the mutation: no box noted): every glyph by its own centre (pitch x0.75)."""
    W, H = 3840, 2160
    L, T, R, B = 1500, 400, 2550, 1243
    def tile(x0, y0, x1, y1):
        return [f'{x} {y} 0.0001 0.99999 0 0' for x, y in ((x0, y0), (x1, y0), (x1, y1), (x0, y0), (x1, y1), (x0, y1))]
    def quad(x, y, w=20, h=28):
        return [f'{a} {b} 0 1 0.5 0.5' for a, b in ((x, y), (x + w, y), (x + w, y + h), (x, y), (x + w, y + h), (x, y + h))]
    inside = [(1520 + k * 40, 420 + ln * 50) for ln in range(2) for k in range(10)]
    outside = [(600, 300)]
    def frame(box=True):
        f = ['F']
        for k, m in enumerate(('66', '67', '68', '69', '6A', '6B')):
            x0 = (k % 3) * W / 3; y0 = (k // 3) * H / 2
            f += [f'b 004B686A {m} 6'] + tile(x0, y0, x0 + W / 3, y0 + H / 2)
        if box: f.append(f'BX {L} {T} {R} {B}')
        g = inside + outside
        f += [f'b 0042B0BC 50 {6 * len(g)}'] + sum((quad(x, y) for x, y in g), []) + ['R', 'e']
        return f
    def run(ds, body, sw=W, sh=H, layout=1):
        inp = [f'S {sw} {sh}', 'H 1', 'A 0', f'L {layout}', 'T 100', 'Q 0 1 1', 'w 0', 'G 0', 'TS 0', f'DS {ds}'] + body
        return subprocess.run([exe], input='\n'.join(inp) + '\n', capture_output=True, text=True).stdout
    def lefts(out):
        out, res, i = out.split('\n'), [], 0
        while i < len(out):
            if out[i].startswith('B '):
                n = int(out[i].split()[1]); vs = [tuple(map(float, l.split()[:2])) for l in out[i + 1:i + 1 + n]]; i += n + 1
                if n == 6 * (len(inside) + len(outside)):
                    res = [round(min(x for x, _ in vs[q:q + 6]), 3) for q in range(0, n, 6)]
            else:
                i += 1
        return res
    errs = []
    m = lambda x: 480 + 0.75 * x            # map_center at 4K
    for ds, sw, sh, layout, want in ((1, W, H, 1, 767), (0, W, H, 1, 1030), (1, 1440, 1080, 1, 1030), (1, W, H, 0, 1030)):
        got = run(ds, [f'BW {L} {R} 20 1030'], sw, sh, layout).split()
        if got[:2] != ['BW', str(want)]: errs.append(f'wrap width DS={ds} {sw}x{sh} layout={layout}: {got[:2]}, expected {want}')
    own = [round(m(x + 10) - 10, 3) for x, _ in inside + outside]
    fix = [round(m(L) + x - L, 3) for x, _ in inside] + own[len(inside):]
    for ds, box, want, what in ((1, True, fix, "moved by the box's left edge"), (0, True, own, 'each by its own centre (DS 0)')):
        got = lefts(run(ds, frame(box)))
        if len(got) != len(want) or any(abs(a - b) > 0.02 for a, b in zip(got, want)): errs.append(f'DS {ds}: expected {what}: {got[:4]} .. vs {want[:4]} ..')
    mut = lefts(run(1, frame(False)))                # mutation: the box never noted
    if mut == fix: errs.append('mutation (no box noted) not seen by the check')
    if mut and any(abs(a - b) > 0.02 for a, b in zip(mut, own)): errs.append(f'no box noted: not each by its own centre: {mut[:4]}')
    print(f"{'ok  ' if not errs else 'FAIL'} description spacing (DescriptionSpacing=1): wrap 767 instead of 1030 at 4K 16:9, the game's width otherwise; "
          f"letters in a noted box keep the game's pitch (x {fix[0]}..{fix[9]}), outside it and with DS 0 each by its centre")
    for e in errs: print('     ' + e)
    return 1 if errs else 0

def scroll_drag_test(exe):
    """[Interface] DragScrollBar (scroll_drag.inc, experimental, 2026-12-07; DESCRIPTION_SPACING_PLAN section 7).
    Session 21984 at 1080p: the description box at x 1149..1674, y 242..664, the Andrus letter 25 lines,
    +0x24 = 8 (max scroll 16); the thumb a 32 x 27.4 px sprite of slot 0x62 (0x4A9195). Its track: top
    227.81 (canvas 101.25 x 2.25), 431.02 px long (canvas 191.56), so 26.94 px per line here (53.88 with
    17 lines). The game keeps drawing its thumb where it was until its next track click. A press on the
    thumb hides the button from the game (MB 1) until the real release (also hidden); while held, the
    thumb follows the cursor (kept where it was grabbed, on the track) and the scroll is the nearest
    line; after the release the thumb stays at its line's place until the game draws it there itself.
    A press beside the thumb, DragScrollBar=0 and no box drawn (mutation) leave the click to the game."""
    W, H = 1920, 1080
    L, T, R, B = 1149, 242, 1674, 664
    top, track = 101.25 * 2.25, 191.5625 * 2.25
    def tile(x0, y0, x1, y1):
        return [f'{x} {y} 0.0001 0.99999 0 0' for x, y in ((x0, y0), (x1, y0), (x1, y1), (x0, y0), (x1, y1), (x0, y1))]
    def frame(game_y, box=True, lines=25):
        """one menu frame: the box (its scroll is kept: SB with -1 leaves it), the thumb where the game draws it"""
        f = ['F']
        for k, m in enumerate(('66', '67', '68', '69', '6A', '6B')):
            x0 = (k % 3) * W / 3; y0 = (k // 3) * H / 2
            f += [f'b 004B686A {m} 6'] + tile(x0, y0, x0 + W / 3, y0 + H / 2)
        if box: f.append(f'SB -1 {lines} 8 {L} {T} {R} {B}')
        y = game_y
        f += ['b 004A9195 62 6'] + [f'{x} {yy} 0 1 0.7 0.5' for x, yy in ((1717.5, y), (1750, y), (1750, y + 27.42), (1717.5, y), (1750, y + 27.42), (1717.5, y + 27.42))]
        return f + ['R', 'e']
    def run(cmds, dg=1):
        inp = [f'S {W} {H}', 'H 1', 'A 0', 'L 1', 'T 100', 'Q 0 1 1', 'w 0', 'G 0', f'DG {dg}'] + cmds
        return subprocess.run([exe], input='\n'.join(inp) + '\n', capture_output=True, text=True).stdout
    def thumbs(out):
        out, res, i = out.split('\n'), [], 0
        while i < len(out):
            if out[i].startswith('B '):
                n = int(out[i].split()[1]); vs = [tuple(map(float, l.split()[:2])) for l in out[i + 1:i + 1 + n]]; i += n + 1
                if n == 6 and min(x for x, _ in vs) > 1400 and max(y for _, y in vs) - min(y for _, y in vs) < 30: res.append(round(min(y for _, y in vs), 2))
            else:
                i += 1
        return res
    def vals(out, key): return [int(l.split()[1]) for l in out.split('\n') if l.startswith(key + ' ')]
    errs = []
    g0 = round(top, 4)
    # 25 lines: press on the thumb (12.19 px below its top), drag to y 400, then past the bottom, release;
    # the game keeps drawing its thumb at the top all along; then its next click puts it at line 16 (658)
    cmds = ['SB 0 25 8 0 0 0 0'] + frame(g0) + ['C 1730 240'] + frame(g0) + ['MB 1', 'C 1730 400'] + frame(g0) + ['SS'] + frame(g0) + ['SS', 'C 1730 2000'] + frame(g0) + ['SS'] + frame(g0) + ['MB 0', 'MB 0', 'SS'] + frame(g0) + frame(658) + frame(g0)
    out = run(cmds)
    mb, ss, th = vals(out, 'MB'), vals(out, 'SS'), thumbs(out)
    end = round(top + track, 2)
    if mb != [1, 1, 0]: errs.append(f'buttons hidden {mb}, expected [1, 1, 0] (press and release hidden, the next report not)')
    if ss != [6, 6, 16, 16]: errs.append(f'scroll {ss}, expected [6, 6, 16, 16] (nearest line at 26.94 px a line, clamped to 16)')
    want = [round(top, 2), round(top, 2), 387.81, 387.81, end, end, end, 658.0, round(top, 2)]   # game's, cursor's, track's end, its line's after release, the game's again (stale cleared)
    if len(th) != len(want) or any(abs(a - b) > 0.05 for a, b in zip(th, want)): errs.append(f'thumb tops {th}, expected {want}')
    # after a drag the game's thumb is out of date: a track click above our thumb is taken over (hidden), one line up
    o = run(['SB 0 25 8 0 0 0 0'] + frame(g0) + ['C 1730 240'] + frame(g0) + ['MB 1', 'C 1730 2000'] + frame(g0) + ['MB 0'] + frame(g0) + ['C 1730 400'] + frame(g0) + ['MB 1', 'MB 0', 'SS'] + frame(g0))
    if vals(o, 'MB') != [1, 1, 1, 1] or vals(o, 'SS') != [15]: errs.append(f'track click after a drag: buttons {vals(o, "MB")}, scroll {vals(o, "SS")}, expected [1, 1, 1, 1] and [15]')
    if not thumbs(o) or abs(thumbs(o)[-1] - round(top + 15 * track / 16, 2)) > 0.05: errs.append(f'track click after a drag: thumb {thumbs(o)[-1:]}, expected {round(top + 15 * track / 16, 2)}')
    # 17 lines (max 8, 53.88 px a line): the cursor at 400 is line 3
    o = run(['SB 0 17 8 0 0 0 0'] + frame(g0, lines=17) + ['C 1730 240'] + frame(g0, lines=17) + ['MB 1', 'C 1730 400'] + frame(g0, lines=17) + ['SS', 'MB 0'], 1)
    if vals(o, 'SS') != [3]: errs.append(f'17 lines: scroll {vals(o, "SS")}, expected [3] (53.88 px a line)')
    # DragGrabMargin: a press 6 px above the thumb (y 221.8) grabs it with 8 (the default), not with 2; 16 px above never
    for name, mg, y, want_mb in (('6 px above, margin 8', 8, 221.8, [1, 1]), ('6 px above, margin 2', 2, 221.8, [0, 0]), ('16 px above, margin 8', 8, 211.8, [0, 0])):
        o = run([f'DM {mg}', 'SB 0 25 8 0 0 0 0'] + frame(g0) + [f'C 1730 {y}'] + frame(g0) + ['MB 1', 'C 1730 400'] + frame(g0) + ['SS', 'MB 0'])
        if vals(o, 'MB') != want_mb: errs.append(f'{name}: buttons hidden {vals(o, "MB")}, expected {want_mb}')
    # a press beside the thumb, DragScrollBar=0, no box drawn (mutation): the game keeps its button
    for name, c, dg in (('beside the thumb', ['SB 0 25 8 0 0 0 0'] + frame(g0) + ['C 1730 600'] + frame(g0) + ['MB 1', 'C 1730 400'] + frame(g0) + ['SS', 'MB 0'], 1),
                        ('DragScrollBar=0', ['SB 0 25 8 0 0 0 0'] + frame(g0) + ['C 1730 240'] + frame(g0) + ['MB 1', 'C 1730 400'] + frame(g0) + ['SS', 'MB 0'], 0),
                        ('no box drawn (mutation)', frame(g0, False) + ['C 1730 240'] + frame(g0, False) + ['MB 1', 'C 1730 400'] + frame(g0, False) + ['MB 0'], 1)):
        o = run(c, dg)
        if vals(o, 'MB') != [0, 0]: errs.append(f'{name}: buttons hidden {vals(o, "MB")}, expected [0, 0]')
        if vals(o, 'SS') not in ([], [0]): errs.append(f'{name}: scroll {vals(o, "SS")}, expected 0')
        if any(abs(a - round(top, 2)) > 0.05 for a in thumbs(o)): errs.append(f'{name}: thumb moved {thumbs(o)}')
    print(f"{'ok  ' if not errs else 'FAIL'} scroll drag (DragScrollBar=1): a press on the thumb hides the button from the game until release; the thumb follows the cursor on the "
          f"game's track (431 px at 1080p), the text the nearest line (6, then 16; 3 with 17 lines); after the release the thumb stays at its line until the game puts it there; "
          f"beside the thumb, with DragScrollBar=0 and without a box the game keeps its click; DragGrabMargin 8 grabs a press 6 px above the thumb, 2 does not")
    for e in errs: print('     ' + e)
    return 1 if errs else 0

def text_spacing_log_test(exe):
    """[FontFixes] WideTextLines (text_spacing.inc, experimental, phase 1): the character screen's "Strength" as in
    session 14076 capture 18 (4K, 16xY at 250 %, menu, map_center) and the HUD column's "Bash" as in session
    17788 capture 15 (16xB, Hud=right, map_right, two font pages). The add-glyph hook's notes (TG: text
    object, rectangle, alignment, the glyph's corner and height) are linked to the quads. WideTextLines=1:
    one-line text is moved as one line by its anchor (the game's letter pitch kept): the rect's centre,
    or, for a list of texts sharing their left edge (two save names at x 964, session 12208), that edge.
    A line with a low full stop is still one line (session 12208's copyright line); kept as before (each
    glyph by its own centre, pitch x0.75): WideTextLines=0, a two-line object ("Strength" with its second
    half one line lower), and one line wider than a third of the screen (a one-line journal entry). The
    log line gives the game's extent and both placements; the log never changes the drawing."""
    W, H = 3840, 2160
    sx, sy = W / 640, H / 480
    def tile(x0, y0, x1, y1):
        pts = ((x0, y0), (x1, y0), (x1, y1), (x0, y0), (x1, y1), (x0, y1))
        return [f'{x * sx} {y * sy} 0.0001 0.99999 0 0' for x, y in pts]
    def quad(x, y, w, h):
        pts = ((x, y), (x + w, y), (x + w, y + h), (x, y), (x + w, y + h), (x, y + h))
        return [f'{a} {b} 0 1 0.5 0.5' for a, b in pts]
    def tg(obj, rect, word, glyphs):
        return [f'TG {obj} {rect[0]} {rect[1]} {rect[2]} {rect[3]} 2 {round(x + 0.031)} {round(y + 0.031)} {round(h)} {word}' for x, y, w, h in glyphs]
    def run_of(x0, y0, n, pitch=20, w=18.063, h=25.063):
        return [(x0 + k * pitch + 0.969, y0 + 0.969, w, h) for k in range(n)]
    strength = [(301.969, 96.969, 23.063, 28.063), (324.969, 96.969, 20.063, 25.063), (344.969, 98.969, 20.063, 25.063),
                (364.969, 96.969, 18.063, 28.063), (382.969, 98.969, 20.063, 25.063), (402.969, 96.969, 23.063, 28.063),
                (425.969, 96.969, 20.063, 25.063), (445.969, 98.969, 19.063, 23.063)]
    wrapped = [(x + 500, y + 300 + (40 if k >= 4 else 0), w, h) for k, (x, y, w, h) in enumerate(strength)]   # two lines
    stop = run_of(1500, 200, 4) + [(1581.969, 220.969, 6.063, 6.063), (1590.969, 200.969, 8.063, 8.063)]   # "Copy.(c)": a low full stop, a small high sign
    long_ = run_of(700, 548, 100)                                             # 2000 px: a one-line paragraph
    save1, save2 = run_of(964, 800, 25), run_of(964, 850, 19)                 # a list lined up on x 964
    entry = run_of(1389, 358, 6) + [(1513.969, 352.969, 12.063, 39.063)]      # a text entry ("Combo1" being renamed): letters, the taller cursor
    savename = run_of(964, 950, 10)                                           # the save name being typed: its box 1911 px wide (session 20908)
    copyr = run_of(1873, 1100, 70)                                            # the Spanish copyright line: 1400 px, wider than a third, still one line
    ENTRIES = ('Combo1', 'savename')
    # (word, object, rect, glyphs, anchor or None = kept, verdict with WideTextLines=1)
    mobjs = [('Strength', '1E4B100', (300, 97, 467, 126), strength, 383.5, 'moved as one line'),
             ('Strength2', '1E4B300', (800, 397, 967, 466), wrapped, None, 'kept: wrapped text'),
             ('Copy.', '1E4B400', (1500, 201, 1600, 227), stop, 1550.0, 'moved as one line'),
             ('Ferryman', '1E4B500', (700, 548, 2700, 574), long_, None, 'kept: one long line'),
             ('firstsave', '1E4B600', (964, 801, 1464, 827), save1, 964.0, 'moved as one line'),
             ('gotmessed', '1E4B700', (964, 851, 1344, 877), save2, 964.0, 'moved as one line'),
             ('Combo1', '1E4B800', (1389, 358, 1900, 400), entry, 1389.0, 'moved as one line'),   # its box's rect: by its left edge
             ('savename', '1E4B900', (964, 950, 2875, 1035), savename, 964.0, 'moved as one line'),   # wider than a third of the screen, still no paragraph
             ('Copyright', '1E4BA00', (1873, 1101, 3273, 1127), copyr, 3273.0, 'moved as one line')]   # by its right edge (TC)
    menu = ['TC 1873 1101 3273 1127', 'F']
    for k, m in enumerate(('66', '67', '68', '69', '6A', '6B')):
        x0 = (k % 3) * 213.333; y0 = (k // 3) * 240
        menu += [f'b 004B686A {m} 6'] + tile(x0, y0, x0 + 213.333, y0 + 240)
    mglyphs = sum((g for w, o, r, g, A, v in mobjs), [])
    menu += sum(((['TE 1'] if w in ENTRIES else []) + tg(o, r, w, g) + (['TE 0'] if w in ENTRIES else []) for w, o, r, g, A, v in mobjs), [])
    menu += [f'b 0042B0BC 50 {6 * len(mglyphs)}'] + sum((quad(*g) for g in mglyphs), []) + ['R', 'e']
    bash = {'4F': [(3473.969, 473.969, 20.063, 28.063), (3522.969, 473.969, 23.063, 28.063)],
            '50': [(3496.969, 473.969, 23.063, 25.063), (3548.969, 475.969, 20.063, 23.063)]}
    game = ['F', 'b 004B686A 49 6'] + tile(536.667, 0, 640, 240)
    game += tg('2130000', (3400, 474, 3640, 502), 'Bash', bash['4F'] + bash['50'])
    for m, g in bash.items():
        game += [f'b 0042B0BC {m} {6 * len(g)}'] + sum((quad(*q) for q in g), [])
    game += ['R', 'e']
    def run(frame, hud, log, ts):
        inp = [f'S {W} {H}', f'H {hud}', 'A 0', 'L 1', 'T 100', 'Q 0 1 1', 'w 0', f'G {log}', f'TS {ts}'] + frame
        res = subprocess.run([exe], input='\n'.join(inp) + '\n', capture_output=True, text=True)
        lines = [l for l in res.stderr.split('\n') if l.startswith('text spacing: "')]
        return res.stdout, lines
    def blocks(out):
        out, res, i = out.split('\n'), [], 0
        while i < len(out):
            if out[i].startswith('B '):
                n = int(out[i].split()[1]); res.append([tuple(map(float, l.split()[:2])) for l in out[i + 1:i + 1 + n]]); i += n + 1
            else:
                i += 1
        return res
    def nums(line, key):
        m = re.search(key + r' x ([-0-9.]+)\.\.([-0-9.]+)', line)
        return (float(m.group(1)), float(m.group(2))) if m else None
    errs = []
    m = lambda x: 480 + 0.75 * x            # map_center at 4K
    r = lambda x: 960 + 0.75 * x            # map_right at 4K
    gobjs = [('Bash', '2130000', None, sorted(bash['4F'] + bash['50']), 3520.0, 'moved as one line')]
    for name, frame, hud, objs, order, f, ntext in (
            ('menu', menu, 1, mobjs, [(g, A, -7 if w in ENTRIES else 0) for w, o, rr, gg, A, v in mobjs for g in gg], m, 1),   # an entry starts 7 px left
            ('HUD', game, 2, gobjs, [(g, 3520.0, 0) for g in bash['4F'] + bash['50']], r, 2)):
        for ts in (1, 0):
            out1, lines = run(frame, hud, 1, ts)
            out0, none = run(frame, hud, 0, ts)
            if out1 != out0: errs.append(f'{name}, WideTextLines={ts}: the log changed the drawing')
            if none: errs.append(f'{name}: logged without Log=1')
            for word, o, rect, g, A, verdict in objs:
                g = sorted(g)
                hit = [l for l in lines if f'"{word}"' in l]
                if len(hit) != 1: errs.append(f'{word}: {len(hit)} log lines, expected 1: {lines}'); continue
                today = (min(f(x + w / 2) - w / 2 for x, y, w, h in g), max(f(x + w / 2) + w / 2 for x, y, w, h in g))
                nd = -7 if word in ENTRIES else 0
                fix = (f(A) + nd + g[0][0] - A, f(A) + nd + g[-1][0] + g[-1][2] - A) if A is not None else today
                for key, want in (('each glyph by its centre', today), ('the line by its anchor', fix), ('game', (g[0][0], g[-1][0] + g[-1][2]))):
                    got = nums(hit[0], key)
                    if not got or abs(got[0] - want[0]) > 0.02 or abs(got[1] - want[1]) > 0.02:
                        errs.append(f'{word}: {key} x {got}, expected {tuple(round(v, 3) for v in want)}')
                if f'{len(g)} glyph(s)' not in hit[0]: errs.append(f'{word}: not every glyph linked: {hit[0]}')
                want_v = verdict if ts or A is None else 'kept: WideTextLines=0'
                if want_v not in hit[0]: errs.append(f'{word}, WideTextLines={ts}: expected "{want_v}": {hit[0][-60:]}')
                kind = 'left edge' if A is not None and rect and A == rect[0] else 'right edge' if A is not None and rect and A == rect[2] else 'centre'
                if A is not None and f'anchor {kind}' not in hit[0]: errs.append(f'{word}: expected anchor {kind}: {hit[0][-120:]}')
            # the drawing: each glyph quad's left edge
            text = sum(blocks(out0)[-ntext:], [])
            got = [round(min(p[0] for p in text[6 * k:6 * k + 6]), 2) for k in range(len(text) // 6)]
            want = [round(x + f(A) - A + nd if ts and A is not None else f(x + w / 2) - w / 2, 2) for (x, y, w, h), A, nd in order]
            if len(got) != len(want) or any(abs(a - b) > 0.02 for a, b in zip(got, want)):
                bad = [(k, a, b) for k, (a, b) in enumerate(zip(got, want)) if abs(a - b) > 0.02][:6]
                errs.append(f'{name}, WideTextLines={ts}: {len(got)} glyphs drawn, {len(want)} expected; first differences (glyph, got, expected) {bad}')
    print(f"{'ok  ' if not errs else 'FAIL'} text spacing (WideTextLines): one-line text moved as one line by its rect's centre (\"Strength\" menu, \"Bash\" HUD "
          f"column on two font pages, a line with a low full stop) or by the left edge it shares with another text (a save list) or a text entry box's left edge (a combo being renamed, a save name in its wide box) or, the main menu's copyright line however wide, its right edge; kept as before: "
          f"WideTextLines=0, two-line text, one line wider than a third of the screen; log lines; drawing unchanged by the log"
          + ('' if not errs else ':\n       ' + '\n       '.join(errs[:10])))
    return 1 if errs else 0


def entry_box_test(exe):
    """The combo's name centred in the sharp name box (text_spacing.inc ts_in_box/ts_dx, spell_orbs.inc; user, 2026-12-18:
    "properly center the text"): the spell book's tiles with their texture coordinates and the game's squeezed copy of
    the box (taken out by MenuHudOrbs); its dark inside, texels 19-122 of the middle tile, is x 1511.25..1901.25 at 4K
    (centre 1706.25). A name that fits keeps its size, its letters (first quad's left to last letter's right, the cursor
    not counted) centred there; a 16-letter name fitted to the inside less 6 px each side. MO 0 (the game's copy shows):
    as before, from the box's left edge 7 px further left. An entry elsewhere on the screen: as before."""
    W, H = 3840, 2160
    m = lambda x: 480 + 0.75 * x
    def c(x0, y0, x1, y1, u0, v0, u1, v1):
        pts = ((x0, y0, u0, v0), (x1, y0, u1, v0), (x1, y1, u1, v1), (x0, y0, u0, v0), (x1, y1, u1, v1), (x0, y1, u0, v1))
        return [f'{x * W / 640} {y * H / 480} 0.0001 0.99999 {u / 256} {v / 256}' for x, y, u, v in pts]
    def quad(x, y, w, h, pen=None, uv=(0.5, 0.5)):
        pts = ((x, y, 0), (x + w, y, 1), (x + w, y + h, 1), (x, y, 0), (x + w, y + h, 1), (x, y + h, 0))
        return [f'{a} {b} 0 1 {uv[r]} 0.5' for a, b, r in pts]
    def run(glyphs, rect, mo=1, copy=True, before=False):
        f = run(glyphs, rect, mo, True, None) if before else []   # a frame of the spell book first
        f += ['F']
        for k, mm in enumerate(('66', '67', '68', '69', '6A', '6B')):
            x0 = (k % 3) * 213.333; y0 = (k // 3) * 240
            f += [f'b 004B686A {mm} 6'] + c(x0, y0, x0 + 213.333, y0 + 240, 0, 0, 255, 255)
        if copy: f += ['b 004A9195 67 6'] + c(224, 74.889, 320, 93.556, 12, 80, 137, 99)
        f += ['TE 1']
        for k, (x, y, w, h, *pen) in enumerate(glyphs):   # pen: the game's pen x when it is not the quad's corner (an empty name's cursor)
            f += [f'TR {0 if k == len(glyphs) - 1 else round(x + w)}',
                  f'TG 1E4B800 {rect[0]} {rect[1]} {rect[2]} {rect[3]} 0 {pen[0] if pen else round(x + 0.031)} {round(y + 0.031)} {round(h)} Name']
        f += ['TE 0', 'TR 0', f'b 0042B0BC 50 {6 * len(glyphs)}'] + sum((quad(*g) for g in glyphs), []) + ['R', 'e']
        if before is None: return f
        inp = [f'S {W} {H}', 'H 1', 'A 0', 'L 1', 'T 100', 'Q 0 1 1', 'w 0', 'G 0', 'TS 1', f'MO {mo}', 'UV 1'] + f
        out = subprocess.run([exe], input='\n'.join(inp) + '\n', capture_output=True, text=True).stdout.split('\n')
        res, i = [], 0
        while i < len(out):
            if out[i].startswith('B '):
                n = int(out[i].split()[1]); res.append([tuple(map(float, l.split()[:3])) for l in out[i + 1:i + 1 + n]]); i += n + 1
            else:
                i += 1
        q = res[-1] if res else []
        return [(min(p[0] for p in q[6 * k:6 * k + 6]), max(p[0] for p in q[6 * k:6 * k + 6]), min(p[2] for p in q[6 * k:6 * k + 6]), max(p[2] for p in q[6 * k:6 * k + 6]))
                for k in range(len(q) // 6)]   # x and u (texels) extents
    def run_of(x0, n):
        g = [(x0 - 0.031 + k * 29.6, 366.969, 27.063, 33.063) for k in range(n)]
        return g + [(g[-1][0] + 29.6, 360.969, 12.063, 39.063)]   # the cursor
    errs = []
    box = (1389, 358, 1875, 417)
    L, R = 1440 + 19 * 3.75, 1440 + 123 * 3.75
    for n in (6, 10):
        g = run_of(1389, n)
        got = run(g, box)
        if len(got) != n + 1: errs.append(f'{n} letters: {len(got)} quads'); continue
        mid = (got[0][0] + got[n - 1][1]) / 2
        if abs(mid - (L + R) / 2) > 0.3: errs.append(f'{n} letters centred on {mid:.2f}, expected {(L + R) / 2:.2f}')
        if any(abs((q[1] - q[0]) - w) > 0.05 for q, (x, y, w, h) in zip(got, g)): errs.append(f'{n} letters: resized')
        if abs((got[1][0] - got[0][0]) - 29.6) > 0.05: errs.append(f'{n} letters: pitch {got[1][0] - got[0][0]:.2f}, expected 29.6')
    g = run_of(1389, 16)
    got = run(g, box)
    if len(got) != 17 or abs(got[0][0] - (L + 6)) > 1.0 or abs(got[15][1] - (R - 6)) > 0.5:   # the first letter shrinks about its centre: its edge 0.6 px in
        errs.append(f'16 letters: {got[0][0]:.2f}..{got[15][1]:.2f}, expected {L + 6:.2f}..{R - 6:.2f}' if len(got) == 17 else f'16 letters: {len(got)} quads')
    g = run_of(1389, 6)
    for what, got in (('MO 0', run(g, box, mo=0)), ('no copy of the box', run(g, box, copy=False)), ('no copy, after a frame with it', run(g, box, copy=False, before=True))):
        if not got or abs(got[0][0] - (m(1389) - 7 - 0.031)) > 0.1: errs.append(f'{what}: starts at {got[0][0] if got else None}, expected {m(1389) - 7:.2f} (as before)')
    g = run_of(400, 6)
    got = run(g, (400, 358, 900, 417))
    if not got or abs(got[0][0] - (m(400) - 7 - 0.031)) > 0.1: errs.append(f'entry elsewhere: starts at {got[0][0] if got else None}, expected {m(400) - 7:.2f}')
    # an empty name: only the cursor, which the game starts half its width left of the rect (pen 1384) and cuts there (session
    # 15308: a 7 of 12 px quad from 1388.969, texels 133..140 of 128..140); in the sharp box drawn whole and centred on its inside
    cur = lambda l: [(l - 0.031, 360.969, 7.063, 39.063, l - 5, (133 / 256, 140 / 256))]
    got = run(cur(1389), box)
    if len(got) != 1 or abs((got[0][0] + got[0][1]) / 2 - (L + R) / 2) > 0.3 or abs(got[0][1] - got[0][0] - 12.063) > 0.05 or abs(got[0][2] - 128.0) > 0.1 or abs(got[0][3] - 140.0) > 0.01:
        errs.append(f'empty name: the cursor {got}, expected 12.06 wide centred on {(L + R) / 2:.2f}, texels 128..140')
    for what, got, l in (('empty name, MO 0', run(cur(1389), box, mo=0), 1389), ('empty entry elsewhere', run(cur(400), (400, 358, 900, 417)), 400)):
        if len(got) != 1 or abs(got[0][0] - (m(l) - 7 - 0.031)) > 0.1 or abs(got[0][1] - got[0][0] - 7.063) > 0.05 or abs(got[0][2] - 133.0) > 0.01:
            errs.append(f'{what}: the cursor {got}, expected 7.06 wide (as the game cut it) at {m(l) - 7:.2f}, where its first letter starts')
    print(f"{'ok  ' if not errs else 'FAIL'} name box centring: a combo name centred in the sharp name box's inside (x {L}..{R} at 4K), at its size and pitch; "
          f"16 letters fitted to it less 6 px each side; an empty name's cursor whole and centred; MO 0, no box, an entry elsewhere: from the left edge as before (an empty one's cursor there too)"
          + ('' if not errs else ':\n       ' + '\n       '.join(errs[:10])))
    return 1 if errs else 0


def entry_fit_test(exe):
    """Player-made combo names wider than their box fit it (text_spacing.inc ts_fit; user, 2026-12-17/18, sessions 22348,
    25988, 18944 at 4K): the letters' places scale by s from the anchor, each letter by s^0.75 about its own centre (the
    gaps close the rest). The name box (a text entry, rect 1389..1875 game x = 1521.75..1886.25 on screen, map_center):
    16 letters (game 1389..1865, the cursor after them, not measured) from the left edge to 12 px before the right edge;
    10 letters at full size. A HUD column label (TM 80: a slot 80 canvas units wide, 360 px at 4K on map_center), 16
    letters centred on 2000: fitted to 1820..2180 about its centre; "COMBO1" at full size. Other text (not an entry,
    not in a slot) is never fitted."""
    W, H = 3840, 2160
    m = lambda x: 480 + 0.75 * x
    def tile(x0, y0, x1, y1):
        pts = ((x0, y0), (x1, y0), (x1, y1), (x0, y0), (x1, y1), (x0, y1))
        return [f'{x * W / 640} {y * H / 480} 0.0001 0.99999 0 0' for x, y in pts]
    def quad(x, y, w, h):
        pts = ((x, y), (x + w, y), (x + w, y + h), (x, y), (x + w, y + h), (x, y + h))
        return [f'{a} {b} 0 1 0.5 0.5' for a, b in pts]
    def frame(glyphs, rect, pre, cursor):
        f = ['F']
        for k, mm in enumerate(('66', '67', '68', '69', '6A', '6B')):
            x0 = (k % 3) * 213.333; y0 = (k // 3) * 240
            f += [f'b 004B686A {mm} 6'] + tile(x0, y0, x0 + 213.333, y0 + 240)
        f += pre
        for k, (x, y, w, h) in enumerate(glyphs):
            f += [f'TR {0 if cursor and k == len(glyphs) - 1 else round(x + w)}',
                  f'TG 1E4B800 {rect[0]} {rect[1]} {rect[2]} {rect[3]} 0 {round(x + 0.031)} {round(y + 0.031)} {round(h)} Name']
        f += ['TE 0', 'TM 0', 'TR 0', f'b 0042B0BC 50 {6 * len(glyphs)}'] + sum((quad(*g) for g in glyphs), []) + ['R', 'e']
        inp = [f'S {W} {H}', 'H 1', 'A 0', 'L 1', 'T 100', 'Q 0 1 1', 'w 0', 'G 0', 'TS 1'] + f
        out = subprocess.run([exe], input='\n'.join(inp) + '\n', capture_output=True, text=True).stdout.split('\n')
        res, i = [], 0
        while i < len(out):
            if out[i].startswith('B '):
                n = int(out[i].split()[1]); res.append([tuple(map(float, l.split()[:2])) for l in out[i + 1:i + 1 + n]]); i += n + 1
            else:
                i += 1
        q = res[-1] if res else []
        return [(min(p[0] for p in q[6 * k:6 * k + 6]), max(p[0] for p in q[6 * k:6 * k + 6]), min(p[1] for p in q[6 * k:6 * k + 6]), max(p[1] for p in q[6 * k:6 * k + 6])) for k in range(len(q) // 6)]
    def expect(glyphs, A, room, mid, measured, nudge):
        last = glyphs[measured - 1]
        xr = round(last[0] + last[2]); hw = (xr - round(last[0] + 0.031)) / 2
        s = room / (xr - A)
        for _ in range(30): s = (room - hw * s ** 0.75) / (xr - hw - A)
        gs = s ** 0.75
        ny = 2 if nudge == 8 else 0                              # a combo's name: 2 px down too
        return s, gs, [(m(A) + nudge + (x + w / 2 - A) * s - w / 2 * gs, m(A) + nudge + (x + w / 2 - A) * s + w / 2 * gs,
                        mid + (y - mid) * gs + ny, mid + (y + h - mid) * gs + ny) for x, y, w, h in glyphs]
    def same(got, want):
        return len(got) == len(want) and all(abs(a - b) < 0.05 for gq, wq in zip(got, want) for a, b in zip(gq, wq))
    def inkgap(got):     # by their ink: an M's ink is 76 % of its quad (session 25988: 15.5 of 20.3 px)
        return min((b[0] + b[1]) / 2 - (a[0] + a[1]) / 2 - 0.76 * (a[1] - a[0]) for a, b in zip(got, got[1:]))
    errs = []
    def run_of(x0, n, cursor=True):
        g = [(x0 - 0.031 + k * 29.6, 366.969, 27.063, 33.063) for k in range(n)]
        return g + ([(g[-1][0] + 29.6, 360.969, 12.063, 39.063)] if cursor else [])   # the cursor, taller
    box = (1389, 358, 1875, 417)
    long_, short = run_of(1389, 16), run_of(1389, 10)
    got = frame(long_, box, ['TE 1'], True)
    s, gs, want = expect(long_, 1389, m(1875) - m(1389) - 12 + 7, (367 + 367 + 33) / 2, 16, -7)   # 7 px further left; the middle of the letters (not the cursor)
    if not same(got, want): errs.append(f'entry, 16 letters: {len(got)} quads; first {got[:2]}, expected {want[:2]}')
    elif abs(got[-2][1] - (m(1875) - 12)) > 0.5: errs.append(f'entry, 16 letters end at {got[-2][1]}, expected {m(1875) - 12}')
    elif inkgap(got[:-1]) < 4: errs.append(f'entry, 16 letters: ink gaps {inkgap(got[:-1]):.1f} px')
    got = frame(short, box, ['TE 1'], True)
    if not same(got, [(x + m(1389) - 1389 - 7, x + w + m(1389) - 1389 - 7, y, y + h) for x, y, w, h in short]): errs.append(f'entry, 10 letters (fit): {got[:2]}')
    got = frame(long_, box, [], True)
    if not got or any(abs((q[1] - q[0]) - w) > 0.05 for q, (x, y, w, h) in zip(got, long_)): errs.append(f'not an entry: fitted {got[:2]}')
    # a HUD column label: 16 letters centred on 2000 (rect = the letters, as the game sets it)
    lab = run_of(2000 - 16 * 29.6 / 2, 16, False); rect = (round(lab[0][0]), 358, round(lab[-1][0] + lab[-1][2]), 417)
    A = (rect[0] + rect[2]) / 2
    got = frame(lab, rect, ['TM 80', 'TK 2'], False)
    s2, gs2, want = expect(lab, A, (m(A + 240) - m(A - 240)) / 2, (367 + 367 + 33) / 2, 16, 8)   # 8 px right: the slot's centre
    if not same(got, want): errs.append(f'label, 16 letters: first {got[:2]}, expected {want[:2]}')
    elif abs(got[-1][1] - (m(A) + 188)) > 0.5: errs.append(f'label ends at {got[-1][1]}, expected {m(A) + 188}')
    combo1 = run_of(2000 - 6 * 29.6 / 2, 6, False); rect1 = (round(combo1[0][0]), 358, round(combo1[-1][0] + combo1[-1][2]), 417)
    got = frame(combo1, rect1, ['TM 80', 'TK 2'], False); A1 = (rect1[0] + rect1[2]) / 2
    if not same(got, [(x + m(A1) - A1 + 8, x + w + m(A1) - A1 + 8, y + 2, y + h + 2) for x, y, w, h in combo1]): errs.append(f'label COMBO1 (fits): {got[:2]}')
    cut = run_of(2000 - 3 * 29.6 / 2, 3, False); rect3 = (round(cut[0][0]), 358, round(cut[-1][0] + cut[-1][2]), 417)   # a move ("Cut"): 8 px right, 7 down
    got = frame(cut, rect3, ['TM 80', 'TK 1'], False); A3 = (rect3[0] + rect3[2]) / 2
    if not same(got, [(x + m(A3) - A3 + 8, x + w + m(A3) - A3 + 8, y + 7, y + h + 7) for x, y, w, h in cut]): errs.append(f'move label Cut: {got[:2]}')
    # under the name's tooltip (session 20792): a slot label's glyph (its font a copy, unknown) inside a cursor tooltip's
    # box is not the tooltip's text; any other glyph of unknown font there still is (moves with the box)
    def under_tip(pre):
        inp = ['S 3840 2160', 'H 1', 'A 0', 'L 1', 'T 100', 'V 1', 'Y 300', 'Q 0 1 1', 'C 1500 1500', 'TS 1', 'F'] + pre + \
              ['TR 1580', 'TG 1E4B900 1560 1500 1580 1520 0 1560 1500 20 Name', 'TM 0', 'TR 0',
               'B 00456ABD 4D 6'] + [f'{x} {y} 0.0001 0.99999' for x, y in ((1483, 1462), (1633, 1462), (1633, 1544), (1483, 1462), (1633, 1544), (1483, 1544))] + \
              ['b 0042B0BC 50 6'] + quad(1560, 1500, 20, 20) + ['R']
        out = subprocess.run([exe], input='\n'.join(inp) + '\n', capture_output=True, text=True).stdout.split('\n')
        starts = [k for k, l in enumerate(out) if l.startswith('B ')]
        ys = [[float(l.split()[1]) for l in out[k + 1:k + 7]] for k in starts[:2]]
        return min(ys[0]) - 1462, min(ys[1]) - 1500
    bdy, ldy = under_tip(['TM 80', 'TK 2'])
    if bdy > -1 or abs(ldy) > 0.5: errs.append(f'slot label under a tooltip: box moved {bdy:.0f}, label {ldy:.0f} (expected 0)')
    bdy, ldy = under_tip([])
    if bdy > -1 or abs(ldy - bdy) > 0.5: errs.append(f'other text under a tooltip: box moved {bdy:.0f}, text {ldy:.0f} (expected with the box)')
    print(f"{'ok  ' if not errs else 'FAIL'} text entry fit: a combo name in its box (16 letters: places x{s:.3f}, letters x{gs:.3f}, "
          f"7 px left of the game's start to 12 px before the right edge, ink gaps over 4 px, the letters' middle kept while the cursor blinks) and in a HUD column slot (x{s2:.3f}/x{gs2:.3f} about its centre, 8 px right, 2 down; a move label 8 right, 7 down); "
          f"names that fit and other text unchanged; a slot label under the name's tooltip stays a label"
          + ('' if not errs else ':\n       ' + '\n       '.join(errs)))
    return 1 if errs else 0


def journal_text_test(exe):
    """[FontFixes] JournalSpacing (journal_text.inc, 2026-12-16; session 12352 at 4K, journal at 300 %).
    JW: the entry's 2565 px box and a long title are laid out again at the page's width (2300 x 0.75 = 1725),
    a row, a narrow title and JournalSpacing=0 are not; at 4:3 an entry wider than the game's 460/768 of the screen
    (its auto-fit made 1901 px at 2880x2160, past the page's frame; user, session 9748) is laid out at that width. Frame: an entry of two lines (rect 700, moved by
    its left edge 700 -> 1005), a title and a row wider than a third of the screen (by their centre), a row
    wider than the page and ordinary wrapped text (as before: each glyph by its centre)."""
    W, H = 3840, 2160
    def tile(x0, y0, x1, y1):
        return [f'{x} {y} 0.0001 0.99999 0 0' for x, y in ((x0, y0), (x1, y0), (x1, y1), (x0, y0), (x1, y1), (x0, y1))]
    def quad(x, y, w=18, h=25):
        return [f'{a} {b} 0 1 0.5 0.5' for a, b in ((x, y), (x + w, y), (x + w, y + h), (x, y), (x + w, y + h), (x, y + h))]
    def line(x, y, n): return [(x + 20 * k, y) for k in range(n)]
    m = lambda x: 480 + 0.75 * x
    # (kind, rect l..r, glyphs, anchor or None = as before, align: 0 left, 2 centre). The quest list's rows are centred
    # (0x64E6B2): by their centre. The spell page's rows are left-aligned: its labels and values, lined up on a shared
    # left edge, and its description (wrapped) by their left edge; a lone left-aligned line (the spell's name) by its centre
    objs = [(3, 700, 2420, line(700, 548, 86) + line(700, 602, 30), 700, 0),
            (2, 1099, 2699, line(1099, 316, 80), 1899, 0),
            (1, 1212, 2612, line(1212, 396, 70), 1912, 2),
            (1, 912, 2912, line(912, 481, 100), None, 2),
            (0, 900, 1300, line(900, 800, 20) + line(900, 850, 9), None, 0),
            (1, 750, 850, line(750, 1000, 5), 750, 0),
            (1, 750, 980, line(750, 1060, 11), 750, 0),
            (1, 700, 2300, line(700, 1120, 80) + line(700, 1170, 20), 700, 0),
            (1, 1800, 2040, line(1800, 1250, 12), 1920, 0)]
    # without JournalSpacing, WideTextLines alone moves short one-line text (the labels by their shared edge, the name by its centre)
    ts_only = {5: 750, 6: 750, 8: 1920}
    def run(js, ts, body):
        inp = [f'S {W} {H}', 'H 1', 'A 0', 'L 1', 'T 100', 'Q 0 1 1', 'w 0', 'G 0', f'TS {ts}', f'JS {js}'] + body
        return subprocess.run([exe], input='\n'.join(inp) + '\n', capture_output=True, text=True).stdout
    frame = ['F']
    for k, mat in enumerate(('66', '67', '68', '69', '6A', '6B')):
        x0 = (k % 3) * W / 3; y0 = (k // 3) * H / 2
        frame += [f'b 004B686A {mat} 6'] + tile(x0, y0, x0 + W / 3, y0 + H / 2)
    allg = []
    for i, (kind, l, r, g, a, al) in enumerate(objs):
        t, b = min(y for _, y in g), max(y for _, y in g) + 25
        frame += [f'JK {kind}'] + [f'TG {0x2000000 + i * 0x1000:X} {l} {t} {r} {b} {al} {x} {y} 25 word{i}' for x, y in g]
        allg += [(x, y, a, kind, i) for x, y in g]
    frame += [f'b 0042B0BC 50 {6 * len(allg)}'] + sum((quad(x, y) for x, y, *_ in allg), []) + ['R', 'e']
    def lefts(out):
        out, res, i = out.split('\n'), [], 0
        while i < len(out):
            if out[i].startswith('B '):
                n = int(out[i].split()[1]); vs = [float(l.split()[0]) for l in out[i + 1:i + 1 + n]]; i += n + 1
                if n == 6 * len(allg): res = [min(vs[q:q + 6]) for q in range(0, n, 6)]
            else: i += 1
        return res
    errs = []
    # a row the game wrapped (two lines or more: a spell's description, drawn on the journal's page) is laid out again
    # too; a one-line row (the quest list's) never (session 19212: "Minor Heal" 2524 px, "Flare" 2563 px)
    for js, w, h, kind, box, n, want in ((1, W, H, 3, 2565, 1, 1725), (1, W, H, 2, 2385, 1, 1725), (1, W, H, 2, 800, 1, 0), (1, W, H, 1, 2565, 1, 0),
                                         (1, W, H, 0, 2565, 1, 0), (0, W, H, 3, 2565, 1, 0), (1, 1440, 1080, 3, 1200, 1, 862), (1, 2880, 2160, 3, 1901, 1, 1725), (1, 2880, 2160, 3, 1700, 1, 0), (0, 2880, 2160, 3, 1901, 1, 0),
                                         (1, 1920, 1080, 3, 1282, 1, 862), (1, W, H, 1, 2563, 2, 1725), (1, W, H, 1, 2524, 3, 1725), (1, W, H, 1, 1700, 2, 0),
                                         (0, W, H, 1, 2563, 2, 0), (1, W, H, 0, 2563, 2, 0)):
        got = run(js, 1, [f'S {w} {h}', f'JW {kind} {box} {n}']).split()
        if got[:2] != ['JW', str(want)]: errs.append(f'JournalSpacing={js} {w}x{h} kind {kind}, box {box}, {n} line(s): {got[:2]}, expected {want}')
    for js, ts in ((1, 1), (1, 0), (0, 1), (0, 0)):
        got = lefts(run(js, ts, frame))
        want = [x + m(a) - a if js and a is not None else x + m(ts_only[i]) - ts_only[i] if not js and ts and i in ts_only else m(x + 9) - 9
                for x, y, a, kind, i in allg]
        if len(got) != len(want) or any(abs(p - q) > 0.02 for p, q in zip(got, want)):
            errs.append(f'JournalSpacing={js}, WideTextLines={ts}: first differences {[(k, round(p, 2), round(q, 2)) for k, (p, q) in enumerate(zip(got, want)) if abs(p - q) > 0.02][:4]} ({len(got)} glyphs)')
    # the heading drawn larger than the list (JournalTitles): raised by what it grew, its height x (1 - Journal /
    # JournalTitles): 39 px at 100/150 -> 13, at once; the rows stay; same sizes or JournalSpacing=0: not
    def hframe(align):
        f = ['F']
        for k, mat in enumerate(('66', '67', '68', '69', '6A', '6B')):
            x0 = (k % 3) * W / 3; y0 = (k // 3) * H / 2
            f += [f'b 004B686A {mat} 6'] + tile(x0, y0, x0 + W / 3, y0 + H / 2)
        tg = line(1700, 300, 7); rg = line(1650, 380, 17)
        f += ['JK 2'] + [f'TG 2100000 1600 300 2240 338 {align} {x} {y} 39 head' for x, y in tg]
        f += ['JK 1'] + [f'TG 2101000 1500 380 2340 405 0 {x} {y} 25 row' for x, y in rg]
        f += [f'b 0042B0BC 50 {6 * (len(tg) + len(rg))}'] + sum((quad(x, y, 18, 39) for x, y in tg), []) + sum((quad(x, y) for x, y in rg), []) + ['R', 'e']
        return f, len(tg), len(rg)
    def tops(out, n):
        out, res, i = out.split('\n'), [], 0
        while i < len(out):
            if out[i].startswith('B '):
                k = int(out[i].split()[1]); vs = [float(l.split()[1]) for l in out[i + 1:i + 1 + k]]; i += k + 1
                if k == 6 * n: res = [min(vs[q:q + 6]) for q in range(0, k, 6)]
            else: i += 1
        return res
    # the game's two places for "Journal": left-aligned when the journal opens (50 px higher at 4K: moved down to the
    # other), centred (an entry's title's) after coming back from an entry
    for js, jt, al, dy in ((1, '100 150', 2, -13.0), (1, '200 300', 2, -13.0), (1, '200 200', 2, 0.0), (0, '100 150', 2, 0.0),
                           (1, '100 150', 0, 37.0), (1, '200 200', 0, 50.0), (0, '100 150', 0, 0.0)):
        hf, nt, nr = hframe(al)
        got = tops(run(js, 1, [f'JT {jt}'] + hf), nt + nr)
        if len(got) != nt + nr or any(abs(y - (300 + dy)) > 0.02 for y in got[:nt]) or any(abs(y - 380) > 0.02 for y in got[nt:]):
            errs.append(f'JournalSpacing={js}, sizes {jt}, align {al}: heading tops {sorted(set(round(y, 2) for y in got[:nt]))}, rows {sorted(set(round(y, 2) for y in got[nt:]))}; expected {300 + dy}, 380')
    print(f"{'ok  ' if not errs else 'FAIL'} journal text (JournalSpacing): entry and long title laid out at the page's 1725 px at 4K 16:9; entry moved by its left edge, "
          f"titles and centred rows by their centre, left-aligned rows lined up on an edge or wrapped by their left edge, at the game's letter pitch; a wrapped row (a spell's description) laid out at the page too; a one-line row wider than the page, other wrapped text and JournalSpacing=0 as before; "
          f"the larger heading raised by what it grew over the list's letters")
    for e in errs: print('     ' + e)
    return 1 if errs else 0

def player_portrait_tests(exe):
    """The player's own portrait (user, 2026-11-30: still stretched in the opening cutscene), numbers
    from session 7332 capture 9 (4K): letterbox bands, the portrait on the LEFT (0x4A9195 m=6E,
    76-940 x 86-734 = canvas 12.7-156.7 x 19.1-163.1), the dialogue box to its right (0x456ABD,
    959-1859 x 306-514) with its text. Layout on, HudLayout=right: the portrait square (648 x 648) with
    its left edge mirrored from the NPC's right edge (map_left: 12.667 x 4.5 = 57), the box and text
    moved by the same amount (map_left(959) - 959 = -239.75), sizes kept. Speakers alternate (NPC,
    player, NPC): each frame's box follows its own portrait. Layout=0: nothing moves."""
    def quad(x0, y0, x1, y1, uv=False):
        pts = ((x0, y0), (x1, y0), (x1, y1), (x0, y0), (x1, y1), (x0, y1))
        return [f'{x} {y} 0.0001 0.99999' + (' 0.1 0.1' if uv else '') for x, y in pts]
    def frame(player=True):
        f = ['F', 'B 004B686A 4D 6'] + quad(0, 0, 3840, 270) + ['B 004B686A 4D 6'] + quad(0, 1890, 3840, 2160)
        if player:
            f += ['R', 'B 00456ABD 4D 6'] + quad(959, 306, 1859, 514) + ['B 004A9195 6E 6'] + quad(76, 86, 940, 734)
            f += ['b 0042B0BC 4F 6'] + quad(980, 330, 1060, 360, True)
        else:      # the NPC speaking (session 20048 capture 12)
            f += ['R', 'B 00456ABD 4D 6'] + quad(2118, 296, 2803, 524) + ['B 004A9195 6F 6'] + quad(2823, 86, 3687, 734)
            f += ['b 0042B0BC 4F 6'] + quad(2700, 470, 2783, 498, True)
        return f + ['R', 'e']
    def run(layout, frames):
        inp = ['S 3840 2160', 'H 2', 'A 0', f'L {layout}', 'T 100', 'Q 0 0 0'] + sum(frames, [])
        out = subprocess.run([exe], input='\n'.join(inp) + '\n', capture_output=True, text=True).stdout.split('\n')
        blocks, i = [], 0
        while i < len(out):
            if out[i].startswith('B '):
                n = int(out[i].split()[1]); blocks.append([tuple(map(float, l.split())) for l in out[i + 1:i + 1 + n]]); i += n + 1
            else:
                i += 1
        return blocks
    def xr(b):
        return (round(min(p[0] for p in b), 2), round(max(p[0] for p in b), 2))
    def yr(b):
        return (round(min(p[1] for p in b), 2), round(max(p[1] for p in b), 2))
    errs = []
    b = run(1, [frame(False), frame(True), frame(False)])      # 5 blocks per frame: bands 0,1; box 2; portrait 3; glyph 4
    npc1, ply, npc2 = b[0:5], b[5:10], b[10:15]
    if xr(ply[3]) != (57.0, 705.0) or yr(ply[3]) != (86.0, 734.0):
        errs.append(f'player portrait at {xr(ply[3])} x {yr(ply[3])}, expected (57.0, 705.0) x (86.0, 734.0): square, top left')
    if xr(ply[2]) != (719.25, 1619.25):
        errs.append(f'player dialogue box at {xr(ply[2])}, expected (719.25, 1619.25) (moved with the portrait)')
    if xr(ply[4]) != (740.25, 820.25):
        errs.append(f'player text at {xr(ply[4])}, expected (740.25, 820.25)')
    for name, f in (('first', npc1), ('last', npc2)):
        if xr(f[3]) != (3077.25, 3725.25) or xr(f[2]) != (2377.25, 3062.25):
            errs.append(f'{name} NPC frame: portrait {xr(f[3])}, box {xr(f[2])}, expected (3077.25, 3725.25), (2377.25, 3062.25)')
    b0 = run(0, [frame(True)])
    if xr(b0[3]) != (76.0, 940.0) or xr(b0[2]) != (959.0, 1859.0):
        errs.append(f'Layout=0: portrait {xr(b0[3])}, box {xr(b0[2])}: expected the original positions')
    print(f"{'ok  ' if not errs else 'FAIL'} player portrait: square at the top left (864x648 -> 648x648 at 57-705), dialogue box and text "
          f"moved with it (-239.75, sizes kept); NPC and player frames alternating each placed on their own side; Layout=0 untouched"
          + ('' if not errs else ':\n       ' + '\n       '.join(errs)))
    return 1 if errs else 0

def space_quad_tests(exe):
    """The game's space characters (docs/TEXT_SPACE_LINES.md): in wrapped text it adds a glyph for each
    space with material 0 (no texture) and zero height; the flush's -1/32 / +1/32 corners make it 1/16 px
    tall and Direct3D 7 draws a 1 px line. Session 14812 capture 24, batch 32: six 8.063 x 0.063 quads
    above the lines of the map description. With [FontFixes] HideSpaceQuads=1 (default) every material-0
    text triangle has zero area; a real letter (material 0x50) beside them keeps its corners and
    texels; with HideSpaceQuads=0 the space quads are drawn as the game wrote them."""
    spaces = [(2812.969, 548.969), (2860.969, 548.969), (3040.969, 548.969), (2299.969, 580.969), (2401.969, 612.969), (2408.969, 612.969)]
    def quad(x0, y0, x1, y1, tu=0.1, tv=0.1):
        pts = ((x0, y0), (x1, y0), (x1, y1), (x0, y0), (x1, y1), (x0, y1))
        return [f'{x} {y} 0.0001 0.99999 {tu} {tv}' for x, y in pts]
    def run(hide):
        f = ['S 3840 2160', 'H 2', 'A 0', 'L 1', 'T 100', 'Q 0 0 0', f'SQ {hide}', 'F']
        f += ['b 0042B0BC 0 36'] + sum((quad(x, y, x + 8.063, y + 0.063) for x, y in spaces), [])
        f += ['b 0042B0BC 50 6'] + quad(2316.969, 556.969, 2333.031, 577.031, 0.5, 0.25)
        f += ['R', 'e']
        out = subprocess.run([exe], input='\n'.join(f) + '\n', capture_output=True, text=True).stdout.split('\n')
        blocks, i = [], 0
        while i < len(out):
            if out[i].startswith('B '):
                n = int(out[i].split()[1]); blocks.append([tuple(map(float, l.split())) for l in out[i + 1:i + 1 + n]]); i += n + 1
            else:
                i += 1
        return blocks
    def area(q):
        (x0, y0), (x1, y1), (x2, y2) = [(p[0], p[1]) for p in q]
        return abs((x1 - x0) * (y2 - y0) - (x2 - x0) * (y1 - y0)) / 2
    errs = []
    b = run(1)
    if len(b) < 2 or len(b[0]) != 36:
        errs.append(f'expected the 36 space vertices and the letter back, got {[len(x) for x in b]}')
    else:
        tris = [b[0][k:k + 3] for k in range(0, 36, 3)]
        if any(area(t) > 0 for t in tris):
            errs.append(f'HideSpaceQuads=1: {sum(area(t) > 0 for t in tris)} of 12 space triangles still have an area')
        if [(p[0], p[1]) for p in b[1]] != [(x, y) for x, y in ((2316.969, 556.969), (2333.031, 556.969), (2333.031, 577.031), (2316.969, 556.969), (2333.031, 577.031), (2316.969, 577.031))]:
            errs.append('the letter beside the spaces was changed')
    b0 = run(0)
    if len(b0) < 1 or len(b0[0]) != 36 or not all(area(b0[0][k:k + 3]) > 0 for k in range(0, 36, 3)):
        errs.append('HideSpaceQuads=0: the space quads should be drawn as the game wrote them (1/16 px tall)')
    print(f"{'ok  ' if not errs else 'FAIL'} space quads: the 6 space quads of session 14812 capture 24 (8.063 x 0.063, material 0) collapsed to zero area, "
          f"the letter beside them unchanged; HideSpaceQuads=0 leaves them as the game drew them"
          + ('' if not errs else ':' + '\n' + '       ' + ('\n' + '       ').join(errs)))
    return 1 if errs else 0

def street_talk_tests(exe):
    """Street talk (guards, passers-by: no letterbox; ui_layout.inc 2026-11-27), numbers from session
    28448 capture 11 (4K): the dialogue box (0x456ABD, 1200-2163 x 334-602) is drawn before the
    portrait (0x4A9195, 2183-3047 x 144-792 = canvas 363.8-507.8 x 32-176, 864 x 648 stretched).
    Layout on: the portrait is square (648 x 648) around its centre's 4:3 position (map_center:
    480 + 435.833 x 4.5 = 2441.25 -> 2117.25-2765.25), the box and its text move by the same amount
    as its left edge (-65.75), so the 20 px gap stays. A frame where the game skips the portrait
    (a new line) still moves the box. Layout=0: untouched."""
    def quad(x0, y0, x1, y1, uv=False):
        pts = ((x0, y0), (x1, y0), (x1, y1), (x0, y0), (x1, y1), (x0, y1))
        return [f'{x} {y} 0.0001 0.99999' + (' 0.1 0.1' if uv else '') for x, y in pts]
    def frame(portrait=True):
        f = ['F', 'B 00456ABD 4D 6'] + quad(1200, 334, 2163, 602)
        if portrait:
            f += ['B 004A9195 6D 6'] + quad(2183, 144, 3047, 792)
        f += ['b 0042B0BC 4F 6'] + quad(2050, 540, 2140, 570, True) + ['R', 'e']
        return f
    def run(layout, frames):
        inp = ['S 3840 2160', 'H 2', 'A 0', f'L {layout}', 'T 100', 'Q 0 0 0'] + sum(frames, [])
        out = subprocess.run([exe], input='\n'.join(inp) + '\n', capture_output=True, text=True).stdout.split('\n')
        blocks, i = [], 0
        while i < len(out):
            if out[i].startswith('B '):
                n = int(out[i].split()[1]); blocks.append([tuple(map(float, l.split())) for l in out[i + 1:i + 1 + n]]); i += n + 1
            else:
                i += 1
        return blocks
    def xr(b):
        return (round(min(p[0] for p in b), 2), round(max(p[0] for p in b), 2))
    errs = []
    b = run(1, [frame(), frame(portrait=False)])
    # frame 1: box 0, portrait 1, glyph 2; frame 2: box 3, glyph 4
    if xr(b[1]) != (2117.25, 2765.25):
        errs.append(f'portrait at {xr(b[1])}, expected (2117.25, 2765.25)')
    if xr(b[0]) != (1134.25, 2097.25):
        errs.append(f'dialogue box at {xr(b[0])}, expected (1134.25, 2097.25)')
    if xr(b[2]) != (1984.25, 2074.25):
        errs.append(f'text at {xr(b[2])}, expected (1984.25, 2074.25)')
    if len(b) < 5 or xr(b[3]) != (1134.25, 2097.25):
        errs.append(f'frame without the portrait: box at {xr(b[3]) if len(b) > 3 else None}, expected (1134.25, 2097.25)')
    b0 = run(0, [frame()])
    if xr(b0[1]) != (2183.0, 3047.0) or xr(b0[0]) != (1200.0, 2163.0):
        errs.append(f'Layout=0: portrait {xr(b0[1])}, box {xr(b0[0])}: expected the game\'s')
    print(f"{'ok  ' if not errs else 'FAIL'} street talk: guard portrait square around its 4:3 centre (864x648 -> 648x648 at 2117-2765), box and text moved with it (-65.75, gap kept, also without the portrait); Layout=0 untouched"
          + ('' if not errs else ':\n       ' + '\n       '.join(errs)))
    return 1 if errs else 0

def quest_message_test(exe):
    """"A new quest has been added to your journal." (session 2184 capture 12, 4K, TooltipTextScale
    300 so one-line boxes up to 92 px): the game draws its box at 1249-1981 x 1755-1837, centred on the
    view left of the HUD column (canvas ~269) instead of the screen. Layout on: box and text are
    centred on the screen (1554-2286, text +305); Layout=0: the game's place; a message the game
    already centres (1722-2119) stays."""
    def quad(x0, y0, x1, y1, uv=False):
        pts = ((x0, y0), (x1, y0), (x1, y1), (x0, y0), (x1, y1), (x0, y1))
        return [f'{x} {y} 0.0001 0.99999' + (' 0.1 0.1' if uv else '') for x, y in pts]
    def run(layout, box, txt):
        inp = ['S 3840 2160', 'H 2', 'A 0', f'L {layout}', 'T 100', 'Y 300', 'Q 0 0 0', 'F', 'B 00456ABD 4D 6'] + quad(box[0], 1755, box[1], 1837)
        inp += ['b 0042B0BC 4F 6'] + quad(txt[0], 1775, txt[1], 1814, True) + ['R', 'e']
        out = subprocess.run([exe], input='\n'.join(inp) + '\n', capture_output=True, text=True).stdout.split('\n')
        res, i = [], 0
        while i < len(out):
            if out[i].startswith('B '):
                n = int(out[i].split()[1]); xs = [float(l.split()[0]) for l in out[i + 1:i + 1 + n]]; res.append((min(xs), max(xs))); i += n + 1
            else:
                i += 1
        return res
    errs = []
    r = run(1, (1249, 1981), (1268, 1350))
    if r != [(1554.0, 2286.0), (1573.0, 1655.0)]:
        errs.append(f'Layout=1: {r}, expected box (1554, 2286), text (1573, 1655)')
    r = run(0, (1249, 1981), (1268, 1350))
    if r != [(1249.0, 1981.0), (1268.0, 1350.0)]:
        errs.append(f'Layout=0: {r}, expected the game\'s place')
    r = run(1, (1722, 2119), (1741, 1800))
    if r != [(1722.0, 2119.0), (1741.0, 1800.0)]:
        errs.append(f'centred message: {r}, expected unchanged')
    print(f"{'ok  ' if not errs else 'FAIL'} quest message: centred on the screen over the HUD bar (game: on the view left of the column, -305 px at 4K); Layout=0 and centred messages untouched"
          + ('' if not errs else ':\n       ' + '\n       '.join(errs)))
    return 1 if errs else 0

def compass_size_test(exe):
    """The compass (ui_layout.inc ui_compass_size; user, 2026-12-25: smaller at 2880x2160 than at 16:9): the game sizes it
    square from the width's scale, 46.5 canvas units across; on a screen wider than 4:3 it is scaled about its centre by
    the height's scale over the width's, so it is as large as at 4:3 (209.25 px at 2160 lines, 4.5 px a unit), also turned.
    At 2880x2160 unchanged; [Interface] CompassSize sizes it in percent of that at every shape; a tpage89 sprite elsewhere
    (the centre orb's) unchanged."""
    import math
    errs = []
    def run(W, H, deg=0.0, cx=53.3, cy=442.5, pct=100):
        sx = W / 640; half = 46.5 / 2 * sx                     # the game: square, from the width's scale
        X, Y = cx * sx, cy * H / 480
        a = math.radians(deg)
        corner = lambda dx, dy: (X + dx * math.cos(a) - dy * math.sin(a), Y + dx * math.sin(a) + dy * math.cos(a))
        p = [corner(-half, -half), corner(half, -half), corner(half, half), corner(-half, -half), corner(half, half), corner(-half, half)]
        inp = [f'S {W} {H}', 'H 1', 'A 0', 'L 1', 'T 100', 'Q 0 1 1', f'CMP {pct}', 'F', 'b 004A9195 59 6'] + [f'{x} {y} 0.0001 0.99999 0.1 0.1' for x, y in p] + ['R', 'e']
        out = subprocess.run([exe], input='\n'.join(inp) + '\n', capture_output=True, text=True).stdout.split('\n')
        i = [j for j, l in enumerate(out) if l.startswith('B 6')][-1]
        q = [tuple(map(float, l.split()[:2])) for l in out[i + 1:i + 7]]
        return math.dist(q[0], q[1]), math.dist(q[1], q[2])     # its two sides
    for W, H, deg, want in ((2880, 2160, 0, 209.25), (3840, 2160, 0, 209.25), (3840, 2160, 30, 209.25), (2560, 1440, 0, 139.5), (3440, 1440, 0, 139.5)):
        a, b = run(W, H, deg)
        if abs(a - want) > 0.05 or abs(b - want) > 0.05: errs.append(f'{W}x{H} at {deg} degrees: sides {a:.2f} x {b:.2f}, expected {want}')
    for W, H, pct in ((3840, 2160, 135), (2880, 2160, 150), (3840, 2160, 50)):   # [Interface] CompassSize: percent of the 4:3 size, every shape
        a, b = run(W, H, pct=pct)
        if abs(a - 209.25 * pct / 100) > 0.05 or abs(b - 209.25 * pct / 100) > 0.05: errs.append(f'CompassSize={pct} at {W}x{H}: sides {a:.2f} x {b:.2f}, expected {209.25 * pct / 100:.2f}')
    a, b = run(3840, 2160, cx=320.0, cy=442.5, pct=150)
    if abs(a - 279.0) > 0.05: errs.append(f'a tpage89 sprite at the centre orb: side {a:.2f}, expected the game\'s 279.0')
    print(f"{'ok  ' if not errs else 'FAIL'} compass size: as large as at 4:3 on wider screens (square, also turned), 2880x2160 unchanged; CompassSize 50-150 % of that at every shape; other tpage89 sprites unchanged"
          + ('' if not errs else ':\n       ' + '\n       '.join(errs[:10])))
    return 1 if errs else 0

def native_43_test(exe):
    """A native 4:3 screen (2880x2160) runs the same flush as 16:9: the cursor is enlarged
    (CursorSize), not left at the game's size (user, 2026-12-25: until then the flush returned
    at 4:3, so the cursor size, the HUD fade and the space-quad fix did nothing there)."""
    def width(w, h):
        q = [f'{x} {y} 0.0001 0.99999' for x, y in ((998, 998), (1030, 998), (1030, 1030), (998, 998), (1030, 1030), (998, 1030))]
        inp = [f'S {w} {h}', 'H 1', 'A 0', 'L 1', 'T 300', 'V 1', 'Q 0 1 1', 'C 1000 1000', 'F', 'B 004A9195 52 6'] + q + ['R']
        out = subprocess.run([exe], input='\n'.join(inp) + '\n', capture_output=True, text=True).stdout.split('\n')
        xs = [float(l.split()[0]) for l in out[1:7] if l.strip()]
        return max(xs) - min(xs)
    w43, w169 = width(2880, 2160), width(3840, 2160)
    ok = w43 > 33 and abs(w43 - w169) < 0.5
    print(f"{'ok  ' if ok else 'FAIL'} native 4:3: cursor at 2880x2160 {w43:.0f} px wide, at 3840x2160 {w169:.0f} px (the game's 32)")
    return 0 if ok else 1

def live_cursor_test(exe):
    """Tooltips are anchored to the game's cursor of this frame, not last frame's sprite (the
    sprite is often drawn after the tooltip). Two frames: the cursor jumps 500 px, the tooltip
    of frame 2 is drawn before its cursor sprite; it must still be recognised and scaled."""
    def quad(x0, y0, x1, y1):
        return [f'{x} {y} 0.0001 0.99999' for x, y in ((x0, y0), (x1, y0), (x1, y1), (x0, y0), (x1, y1), (x0, y1))]
    def run(live):
        inp = ['S 3840 2160', 'H 1', 'A 0', 'L 1', 'T 200', f'V {live}', 'Q 0 1 1']
        inp += ['C 1000 1000', 'F', 'B 004A9195 52 6'] + quad(998, 998, 1030, 1030) + ['R']      # frame 1: cursor
        sx, sy = 1498, 1498                                                                       # frame 2: moved
        inp += ['C 1500 1500', 'F', 'B 00456ABD 4D 6'] + quad(sx - 17, sy - 38, sx - 17 + 90, sy + 8) + ['R']
        inp += ['B 004A9195 52 6'] + quad(sx, sy, sx + 32, sy + 32) + ['R']
        out = subprocess.run([exe], input='\n'.join(inp) + '\n', capture_output=True, text=True).stdout.split('\n')
        blocks, i = [], 0
        while i < len(out):
            if out[i].startswith('B '):
                n = int(out[i].split()[1]); blocks.append([tuple(map(float, l.split())) for l in out[i + 1:i + 1 + n]]); i += n + 1
            else:
                i += 1
        box = blocks[1]
        return max(p[0] for p in box) - min(p[0] for p in box)
    w_live, w_old = run(1), run(0)
    ok = abs(w_live - 180) < 0.5
    print(f"{'ok  ' if ok else 'FAIL'} tooltip anchor: cursor moved 500 px, tooltip drawn before the cursor: "
          f"{w_live:.0f} px wide with the live cursor (expected 180), {w_old:.0f} px with last frame's sprite")
    return 0 if ok else 1

CLICK = re.compile(r'event: click (\w) \((\S+)\)\s+cursor \(([\d.\-]+),([\d.\-]+)\) \[canvas ([\d.\-]+),([\d.\-]+)\] (\S+)'
                   r'.*?screen \w+ (menu|game) frame (\d+)')
AIM = re.compile(r'aim: drawn (\S+)\s+-> game point \(([\d.\-]+),')
HM = re.compile(r'hud mouse: real \((-?\d+),(-?\d+)\), game cursor \((-?\d+),(-?\d+)\)')
HDRUI = re.compile(r'ui layout: (on|off).*?HUD (?!mouse)(\w+)\)')
HDRCAP = re.compile(r'aspect cap: ([\d.]+)')

def load_buttons():
    """tests/data/hud_buttons.txt: '<name> x0 y0 x1 y1' per line, canvas units (640x480), # comments."""
    if not os.path.exists(BUTTONS):
        return []
    out = []
    for l in open(BUTTONS, encoding='utf-8'):
        l = l.split('#')[0].split()
        if len(l) == 5:
            out.append((l[0], *map(float, l[1:])))
    return out

def button_at(buttons, cx, cy):
    for name, x0, y0, x1, y1 in buttons:
        if x0 <= cx <= x1 and y0 <= cy <= y1:
            return name
    return None

def click_replay(exe, log):
    """Replay the gameplay clicks recorded in a session through ui_hud_aim."""
    lines = open(log, encoding='latin1').read().split('\n')
    hud, aspect, layout = 'split', 0.0, 1
    for l in lines[:40]:
        m = HDRUI.search(l)
        if m: layout, hud = (1 if m.group(1) == 'on' else 0), m.group(2)
        m = HDRCAP.search(l)
        if m: aspect = float(m.group(1))
    W = H = None
    for l in lines:
        m = re.search(r'screen (\d+) x (\d+)', l)
        if 'FRAME CAPTURE' in l and m: W, H = int(m.group(1)), int(m.group(2)); break
    clicks = []
    for i, l in enumerate(lines):
        m = CLICK.search(l)
        if not m or m.group(8) != 'game':
            continue
        aim = real = None
        for k in range(i + 1, min(i + 12, len(lines))):
            if not lines[k].startswith('        '): break
            a = AIM.search(lines[k])
            if a: aim = (a.group(1), float(a.group(2)))
            h = HM.search(lines[k])
            if h: real = (int(h.group(1)), int(h.group(2)))
        clicks.append({'btn': m.group(1), 'x': float(m.group(3)), 'y': float(m.group(4)), 'region': m.group(7),
                       'frame': int(m.group(9)), 'aim': aim, 'real': real})
    if not clicks or not W or hud not in HUDS:
        return 0
    head = f'S {W} {H}\nH {HUDS[hud]}\nA {aspect}\nL {layout}\n'
    # the point that was clicked on screen: the real mouse (with the fix), else the game cursor
    res = run_harness(exe, head, [f"U {(c['real'] or (c['x'], 0))[0]} {c['y']} 1 1" for c in clicks])
    buttons = load_buttons()
    # clicks recorded with the HUD mouse fix: replay the real mouse through the current ui_hud_mouse()
    # to get the point the game would see now (the log's game cursor is what the build of that day did)
    now = {}
    reals = [c for c in clicks if c['real']]
    if reals:
        cmds = []
        for c in reals:
            cmds += ['Q 0 1 1', f'C {W // 2} {H // 3}', 'D 0 0 0 0', f"D {c['real'][0] - W // 2} {c['real'][1] - H // 3} 0 0"]
        out = run_harness(exe, head, cmds)
        for k, c in enumerate(reals):
            now[id(c)] = (int(out[2 * k + 1][1]), int(out[2 * k + 1][2]))
    errs, rows, misses = [], [], 0
    names = {0: 'world', 1: 'hud-bar', 2: 'hud-column'}
    for c, (_, p, gx) in zip(clicks, res):
        p, gx = int(p), float(gx)
        if c['aim'] and (c['aim'][0] != names[p] or abs(c['aim'][1] - gx) > 0.5):
            errs.append(f"frame {c['frame']}: DLL logged aim {c['aim'][0]} x {c['aim'][1]:.1f}, harness says {names[p]} x {gx:.1f}")
        if p == 0 and c['region'] == 'world':
            continue
        miss = c['x'] - gx
        cx, cy = c['x'] * 640 / W, c['y'] * 480 / H
        line = (f"frame {c['frame']:5d} {c['btn']}: drawn {names[p]:10s} at x {c['x']:7.1f} -> game has it at x {gx:7.1f}"
                f" [canvas {gx * 640 / W:5.1f},{cy:5.1f}]; game hit-tests canvas {cx:5.1f} ({c['region']}), miss {miss:+.0f} px")
        if buttons:
            want = button_at(buttons, gx * 640 / W, cy) if p else None   # drawn world: nothing was aimed at
            if id(c) in now:                                              # with the fix: what the game sees now
                got = button_at(buttons, now[id(c)][0] * 640 / W, now[id(c)][1] * 480 / H)
                if c['region'] != 'world' and not p:
                    line += f"; game cursor now ({now[id(c)][0]},{now[id(c)][1]})"
            else:
                got = button_at(buttons, cx, cy)
            line += f"; aimed {want or '-'}, game hit {got or '-'}"
            if want != got:
                misses += 1
                if c['real']:
                    errs.append(f"frame {c['frame']}: clicked {want or 'nothing'}, game hit {got or 'nothing'} (with the HUD mouse fix)")
        rows.append(line)
    print(f"{'ok  ' if not errs else 'FAIL'} {os.path.basename(log)} [clicks, {hud}{' cap %.2f' % aspect if aspect else ''}"
          f"{'' if layout else ' Layout=0'}] {len(clicks)} gameplay clicks replayed, {len(rows)} on or near the HUD"
          + (f", {sum(1 for c in clicks if c['aim'])} compared with the DLL's aim lines" if any(c['aim'] for c in clicks) else '')
          + (f", {misses} hit a different button" if buttons else ', no tests/data/hud_buttons.txt yet'))
    for r in rows:
        print('       ' + r)
    for e in errs[:8]:
        print('       ' + e)
    return 1 if errs else 0

def number_font_tests():
    """Combat numbers ([UI] NumberFont, 2026-11-27): numr/numg redrawn from Montserrat ExtraBold into
    their original rectangles (tools/number_font_preview.py -> test_font_pages numbers: em from the
    '8', baseline row 12, colours yellow/red and green/dark green from the pages, all 26 glyphs drawn,
    nothing outside the two fonts' rectangles changed). Shipped ini: [Fonts] All=Sharp, Numbers empty (= Montserrat)."""
    game = os.environ.get('SBM_GAME_DIR')
    errs = []
    errs += shipped_font_default('Numbers')
    if not game or not os.path.exists(os.path.join(game, 'data', 'numr.fnt')):
        print('skip number font: SBM_GAME_DIR with data/numr.fnt not set')
    else:
        import tempfile
        out = tempfile.mkdtemp(prefix='sbm_num_')
        r = subprocess.run([sys.executable, os.path.join(ROOT, 'tools', 'number_font_preview.py'), '--game', game, '--out', out], capture_output=True, text=True)
        if 'NUMBERS PASSED' not in r.stdout:
            errs.append('test_font_pages numbers: ' + (r.stdout + r.stderr).strip().replace('\n', ' | ')[-400:])
    print(f"{'ok  ' if not errs else 'FAIL'} number font: numr/numg from Montserrat ExtraBold in their rectangles (26 glyphs, colours from the pages, nothing else touched); shipped ini [Fonts] All=Sharp, Numbers follows it"
          + ('' if not errs else ':\n       ' + '\n       '.join(errs)))
    return 1 if errs else 0

def credits_font_tests():
    """Credits font ([UI] CreditsFont, 2026-11-27): cred redrawn from the bundled Soulbringer Credits in its
    original rectangles (tools/credits_font_preview.py -> test_font_pages credits: em from 'H' = 19 texels,
    white fill from the page, no outline, codes the face lacks left to the game, nothing outside cred's
    rectangles changed). Shipped ini [Fonts] All=Sharp, Credits empty (= Soulbringer Credits); the font and its licence in the release list."""
    game = os.environ.get('SBM_GAME_DIR')
    errs = []
    errs += shipped_font_default('Credits')
    rel = open(os.path.join(ROOT, 'make_release.sh')).read()
    for fn in ('SoulbringerCredits-Regular.ttf', 'SoulbringerCredits-OFL.txt'):
        if not os.path.exists(os.path.join(ROOT, 'dist', 'fonts', fn)) or 'dist/fonts/' + fn not in rel:
            errs.append(f'{fn}: missing in dist/fonts or the release list')
    if not game or not os.path.exists(os.path.join(game, 'data', 'cred.fnt')):
        print('skip credits font: SBM_GAME_DIR with data/cred.fnt not set')
    else:
        import tempfile
        out = tempfile.mkdtemp(prefix='sbm_cred_')
        r = subprocess.run([sys.executable, os.path.join(ROOT, 'tools', 'credits_font_preview.py'), '--game', game, '--out', out], capture_output=True, text=True)
        if 'CREDITS PASSED' not in r.stdout:
            errs.append('test_font_pages credits: ' + (r.stdout + r.stderr).strip().replace('\n', ' | ')[-400:])
    print(f"{'ok  ' if not errs else 'FAIL'} credits font: cred from Soulbringer Credits in its rectangles (156 glyphs, 'H' 19 texels, white, the rest left to the game); shipped ini and release list"
          + ('' if not errs else ':\n       ' + '\n       '.join(errs)))
    return 1 if errs else 0

def menu_font_tests():
    """Menu font ([UI] MenuFont, 2026-11-26): the menu font magc gets its own cells from Eagle Lake
    and from MedievalSharp, together with phil/hbut (Cardo) as FontRedraw=phil,hbut adds them; every
    cell is packed into free page space, touching no other font, the line height kept
    (tools/menu_font_preview.py -> test_font_pages layout). The shipped ini sets [Fonts] All=Sharp (Menu, Names, Tooltips, Journal empty: Soulbringer Uncial / Text)
    and both faces ship in dist/fonts with their OFL texts. Needs the game data (SBM_GAME_DIR)."""
    game = os.environ.get('SBM_GAME_DIR')
    errs = []
    if not game or not os.path.exists(os.path.join(game, 'data', 'magc.fnt')):
        print('skip menu font: SBM_GAME_DIR with data/magc.fnt not set')
        return 0
    import tempfile
    fonts = os.path.join(ROOT, 'dist', 'fonts')
    faces = [os.path.join(fonts, f) for f in ('SoulbringerUncial-Regular.ttf', 'MedievalSharp-Regular.ttf')]
    for f in faces + [os.path.join(fonts, 'SoulbringerUncial-OFL.txt'), os.path.join(fonts, 'MedievalSharp-OFL.txt'),
                      os.path.join(fonts, 'SoulbringerText-Regular.ttf'), os.path.join(fonts, 'SoulbringerText-OFL.txt')]:
        if not os.path.exists(f):
            errs.append(f'missing {os.path.relpath(f, ROOT)}')
    for k in ('Menu', 'Names', 'Tooltips', 'Journal'):
        errs += shipped_font_default(k)
    rel = open(os.path.join(ROOT, 'make_release.sh')).read()
    for f in ('SoulbringerUncial-Regular.ttf', 'SoulbringerUncial-OFL.txt', 'MedievalSharp-Regular.ttf', 'MedievalSharp-OFL.txt', 'SoulbringerText-Regular.ttf', 'SoulbringerText-OFL.txt'):
        if f not in rel:
            errs.append(f'make_release.sh does not ship {f}')
    if not errs:   # Soulbringer Uncial = Eagle Lake with lining figures: every digit on the baseline, one height
        from fontTools.ttLib import TTFont
        tf = TTFont(faces[0]); g = tf['glyf']; cm = tf.getBestCmap()
        fam = tf['name'].getDebugName(1)
        lo = [g[cm[ord(d)]].yMin for d in '0123456789']; hi = [g[cm[ord(d)]].yMax for d in '0123456789']
        if fam != 'Soulbringer Uncial':
            errs.append(f'menu face family is {fam!r}, not "Soulbringer Uncial"')
        if min(lo) < -40 or max(hi) - min(hi) > 60:
            errs.append(f'digits not lining: bottoms {lo}, tops {hi}')
    out = ''
    if not errs:
        # all five own-cells fonts at once: magc (each menu face); phil, hbut, mgrn, mred from Soulbringer Text
        # ([UI] JournalFont/TooltipFont/NameFont=Text; its few missing glyphs keep their rectangles)
        args = [sys.executable, os.path.join(ROOT, 'tools', 'menu_font_preview.py'), '--game', game, '--with-journal',
                '--name-face', os.path.join(fonts, 'SoulbringerText-Regular.ttf'), '--tip-face', os.path.join(fonts, 'SoulbringerText-Regular.ttf'),
                '--journal-face', os.path.join(fonts, 'SoulbringerText-Regular.ttf'),
                '--out', os.path.join(tempfile.gettempdir(), 'sbm_menu_font')]
        for f in faces:
            args += ['--face', f]
        r = subprocess.run(args, capture_output=True, text=True)
        out = r.stdout
        if r.returncode != 0 or 'MENU LAYOUT PASSED' not in out:
            errs.append('layout failed: ' + ' | '.join(l.strip() for l in out.splitlines() if 'FAIL' in l or 'touches' in l or 'packed' in l)[:300])
    packed = [l.strip() for l in out.splitlines() if l.strip().startswith('packed')]
    print(f"{'ok  ' if not errs else 'FAIL'} menu font: magc cells from Soulbringer Uncial (Eagle Lake) and MedievalSharp with phil, hbut and mgrn/mred (Soulbringer Text) ({'; '.join(packed)}), lining figures, shipped ini ([Fonts] All=Sharp, Menu/Names/Tooltips/Journal follow it) and release list")
    for e in errs:
        print('       ' + e)
    return 1 if errs else 0

def font_overhang_test(cc):
    """[FontFixes] MenuSpacing (src/font_overhang.inc, 2026-12-07): test_font_pages selftest (own cells, Q tail, and
    f/j cells that hang over / under their neighbours with their advance kept); the DLL wires it (call in
    fpg_own_layout, kerning adjust per second letter in fpg_convert); the shipped ini has the key at 1."""
    import tempfile
    exe = os.path.join(tempfile.gettempdir(), 'sbm_test_font_pages' + ('.exe' if os.name == 'nt' else ''))
    subprocess.check_call([cc, '-O1', '-w', '-o', exe, os.path.join(ROOT, 'tests', 'fonts', 'test_font_pages.c'), '-I' + os.path.join(ROOT, 'src')])
    r = subprocess.run([exe, 'selftest'], capture_output=True, text=True)
    errs = []
    if r.returncode != 0 or 'SELFTEST PASSED' not in r.stdout: errs.append('test_font_pages selftest: ' + (r.stdout + r.stderr).strip().replace('\n', ' | ')[-400:])
    hd = open(os.path.join(ROOT, 'src', 'font_hd.inc'), encoding='utf-8').read()
    main = open(os.path.join(ROOT, 'src', 'soulbringer_modern.c'), encoding='utf-8').read()
    if 'fo_overhang(g_fpgK' not in hd or 'g_cfgMenuOverhang' not in hd: errs.append('font_hd.inc does not call fo_overhang for the menu font')
    if 'fo_table(all + start[f]' not in hd or 'g_foAdj[code - 33][second - 33]' not in hd: errs.append('font_hd.inc does not space the overhang pairs by their ink (fo_table, the pair table in fpg_convert)')
    if 'und[second]' not in hd: errs.append("font_hd.inc does not give the letters' under back through the kerning")
    if '#include "font_overhang.inc"' not in main or '"FontFixes", "MenuSpacing", 1' not in main: errs.append('soulbringer_modern.c: include or setting missing')
    if not re.search(r'^MenuSpacing=1\s*$', open(os.path.join(ROOT, 'dist', 'SoulbringerModern.ini'), encoding='utf-8').read(), re.M): errs.append('shipped ini: MenuSpacing=1 missing')
    print(('ok   ' if not errs else 'FAIL ') + 'menu font overhang: f/j cells over/under their neighbours, advance kept, Q tail and plain letters untouched; pairs spaced by their ink (f-i, f-f room, f-o overlap); DLL wiring; shipped ini'
          + ('' if not errs else ':\n       ' + '\n       '.join(errs)))
    return 1 if errs else 0

def ui_font_spacing_test():
    """[FontFixes] InterfaceSpacing (src/ui_font_spacing.inc, 2026-12-07): its plain-C part runs in the font
    selftest (menu font overhang test); here: the DLL wiring (us_install after fpg_own_install in tx_install,
    the narrower cell in fpg_redraw_ui, spacing and kerning in us_convert) and the shipped ini."""
    errs = []
    main = open(os.path.join(ROOT, 'src', 'soulbringer_modern.c'), encoding='utf-8').read()
    hd = open(os.path.join(ROOT, 'src', 'font_hd.inc'), encoding='utf-8').read()
    us = open(os.path.join(ROOT, 'src', 'ui_font_spacing.inc'), encoding='utf-8').read()
    if '#include "ui_font_spacing.inc"' not in main or '"FontFixes", "InterfaceSpacing", 1' not in main: errs.append('soulbringer_modern.c: include or setting missing')
    a, b = main.find('    fpg_own_install();'), main.find('    us_install();')
    if a < 0 or b < a: errs.append('tx_install: us_install() must follow fpg_own_install()')
    if 'us_cell(f, r->code, r->slot, &cell);' not in hd or 'fpg_glyph_layers(g_fpgPage, g_fpgK, &cell, &g, &L)' not in hd: errs.append('fpg_redraw_ui does not draw into the narrower cell')
    if '1 + us_adjust(' not in us or '*(int*)(font + 0x2C) = US_SPACING;' not in us: errs.append('us_convert: kerning or letter spacing missing')
    if not re.search(r'^InterfaceSpacing=1\s*$', open(os.path.join(ROOT, 'dist', 'SoulbringerModern.ini'), encoding='utf-8').read(), re.M): errs.append('shipped ini: InterfaceSpacing=1 missing')
    print(('ok   ' if not errs else 'FAIL ') + 'interface font spacing: DLL wiring (install order, narrower cells in the redraw, spacing -1 and kerned letter pairs); shipped ini (widths and adjusts: font selftest)'
          + ('' if not errs else ':' + chr(10) + '       ' + (chr(10) + '       ').join(errs)))
    return 1 if errs else 0

def text_baseline_test():
    """[FontFixes] EvenLetterHeights (src/text_baseline.inc, 2026-12-07): its plain-C part (tb_exact) runs in the font
    selftest (menu font overhang test); here: the DLL wiring (tb_glyph right after the texel rewrite in
    tx_glyph, the setting, Stock) and the shipped ini."""
    errs = []
    main = open(os.path.join(ROOT, 'src', 'soulbringer_modern.c'), encoding='utf-8').read()
    if '#include "text_baseline.inc"' not in main or '"FontFixes", "EvenLetterHeights", 1' not in main: errs.append('soulbringer_modern.c: include or setting missing')
    a, b = main.find('g_txFixed += tx_fix_block('), main.find('g_cfgTextBaseline ? tb_glyph(blk, mat, ebp) : 0;')
    if a < 0 or b < a: errs.append('tx_glyph: tb_glyph() must follow the texel rewrite')
    c = main.find('ts_glyph(ebp, dy);')
    if c < b or '*(int*)(ebp - 0x3C) + dy,' not in main: errs.append('tx_glyph: WideTextLines must note the glyph where tb_glyph moved it (session 7388: ENCUMBRANCE jumbled)')
    if not re.search(r'^EvenLetterHeights=1\s*$', open(os.path.join(ROOT, 'dist', 'SoulbringerModern.ini'), encoding='utf-8').read(), re.M): errs.append('shipped ini: EvenLetterHeights=1 missing')
    print(('ok   ' if not errs else 'FAIL ') + 'text baseline: DLL wiring (exact glyph heights after the texel rewrite); shipped ini (positions: font selftest)'
          + ('' if not errs else ':' + chr(10) + '       ' + (chr(10) + '       ').join(errs)))
    return 1 if errs else 0

def text_font_spacing_test():
    """[FontFixes] NamesTooltipsSpacing (src/text_font_spacing.inc, 2026-12-07): its plain-C part (tfs_pair, tfs_adjust) runs in
    the font selftest (menu font overhang test); here: the DLL wiring (tfs_build in fpg_own_layout after the cells,
    tx_scaled_hook called after scaling in all three paths of tx_scale_font, the absolute adjust in tfs_scaled) and
    the shipped ini."""
    errs = []
    main = open(os.path.join(ROOT, 'src', 'soulbringer_modern.c'), encoding='utf-8').read()
    hd = open(os.path.join(ROOT, 'src', 'font_hd.inc'), encoding='utf-8').read()
    ts = open(os.path.join(ROOT, 'src', 'text_scale.inc'), encoding='utf-8').read()
    tf = open(os.path.join(ROOT, 'src', 'text_font_spacing.inc'), encoding='utf-8').read()
    if '#include "text_font_spacing.inc"' not in main or '"FontFixes", "NamesTooltipsSpacing", 1' not in main: errs.append('soulbringer_modern.c: include or setting missing')
    if main.find('#include "text_font_spacing.inc"') < main.find('#include "font_hd.inc"'): errs.append('soulbringer_modern.c: text_font_spacing.inc must follow font_hd.inc')
    a, b = hd.find('nc += fpg_new_cells('), hd.find('tfs_build(f, &c, g_fpgOwnEm[f], all + start[f], nc - start[f]);')
    if a < 0 or b < a: errs.append('fpg_own_layout: tfs_build must follow the cells (fpg_new_cells)')
    body = ts[ts.find('static int tx_scale_font('):ts.find('static int tx_spacing(')]
    if body.count('tx_scaled_hook(') != 3: errs.append('tx_scale_font: tx_scaled_hook must be called at 100 %%, found scaled and scaled (%d calls)' % body.count('tx_scaled_hook('))
    if body.find('tx_scaled_hook(font, f, pct);' + chr(10) + '    return 1;') < 0 and body.find('tx_scaled_hook(font, f, pct);' + chr(13) + chr(10) + '    return 1;') < 0: errs.append('tx_scale_font: the hook must run after the kerning was scaled')
    if '= tfs_adjust(dist, w[a - 33], pct, g_fpgK);' not in tf: errs.append('tfs_scaled: absolute adjust missing')
    if 'tx_scaled_hook = tfs_scaled;' not in tf: errs.append('tfs_build: hook not installed')
    if not re.search(r'^NamesTooltipsSpacing=1\s*$', open(os.path.join(ROOT, 'dist', 'SoulbringerModern.ini'), encoding='utf-8').read(), re.M): errs.append('shipped ini: NamesTooltipsSpacing=1 missing')
    print(('ok   ' if not errs else 'FAIL ') + 'text font spacing: DLL wiring (pair distances from the own cells, kerning rewritten after scaling in every path); shipped ini (distances and adjusts: font selftest)'
          + ('' if not errs else ':' + chr(10) + '       ' + (chr(10) + '       ').join(errs)))
    return 1 if errs else 0

def live_settings_test(cc):
    """src/live_settings.inc, plain-C part: the ini read again while the game runs; per-frame settings change at once, clamped;
    a setting whose part was not set up at start (layout, description box hooks) waits for the next start; nothing under Stock;
    and the DLL watches the ini only in the game and checks it at EndFrame."""
    import tempfile
    exe = os.path.join(tempfile.gettempdir(), 'sbm_test_live_settings' + ('.exe' if os.name == 'nt' else ''))
    subprocess.check_call([cc, '-O1', '-w', '-o', exe, os.path.join(ROOT, 'tests', 'live', 'test_live_settings.c'), '-I' + os.path.join(ROOT, 'src')])
    r = subprocess.run([exe], capture_output=True, text=True)
    ok = r.returncode == 0 and 'LIVE SETTINGS PASSED' in r.stdout
    main = open(os.path.join(ROOT, 'src', 'soulbringer_modern.c'), encoding='utf-8').read()
    wiring = 'ls_watch(tmp);' in main and 'ls_poll(); }' in main and '#include "live_settings.inc"' in main
    print(('ok   ' if ok and wiring else 'FAIL ') + 'live settings: SoulbringerModern.ini read again while the game runs (once a second); per-frame settings change at once, clamped; settings whose part was off at start wait; nothing under Stock')
    if not ok: print(r.stdout)
    if not wiring: print('       the DLL does not watch the ini (ls_watch / ls_poll / include missing)')
    return 0 if ok and wiring else 1

def default_descriptions_ok():
    """2026-12-24: a player's ini from an older version lacks newer keys' descriptions; the menu and the launcher then
    read them from SoulbringerModern\\default_settings.ini, the shipped ini packed by make_release.sh."""
    rel = open(os.path.join(ROOT, 'make_release.sh'), encoding='utf-8').read()
    sm = open(os.path.join(ROOT, 'src', 'settings_menu.inc'), encoding='utf-8').read()
    lp = open(os.path.join(ROOT, 'src', 'launcher', 'launcher_pages.inc'), encoding='utf-8').read()
    return ('cp dist/SoulbringerModern.ini "$OUT/SoulbringerModern/default_settings.ini"' in rel
            and 'SoulbringerModern\\\\default_settings.ini' in sm and 'if (!sm_desc_file(g_lsIni, &d' in sm
            and 'SoulbringerModern\\\\default_settings.ini' in lp and 'f ? g_descD : g_descT' in lp)

def settings_menu_test(cc):
    """src/settings_menu.inc, plain-C part: the size a row shows (its own, else what it follows), steps clamped 50-600,
    held keys repeating; and the DLL draws it at EndFrame, hides the game's input while open, and turns it off under Stock."""
    import tempfile
    exe = os.path.join(tempfile.gettempdir(), 'sbm_test_settings_menu' + ('.exe' if os.name == 'nt' else ''))
    subprocess.check_call([cc, '-O1', '-w', '-o', exe, os.path.join(ROOT, 'tests', 'menu', 'test_settings_menu.c'), '-I' + os.path.join(ROOT, 'src')])
    r = subprocess.run([exe, os.path.join(ROOT, 'dist', 'SoulbringerModern.ini')], capture_output=True, text=True)   # the shipped ini: every row has a description (C2)
    ok = r.returncode == 0 and 'SETTINGS MENU PASSED' in r.stdout and len(ts_table()) <= 32   # SM_ROWS: more than the 18 in view scroll (the scroll bar, 2026-12-16)
    if not default_descriptions_ok():
        ok = False; print('       descriptions: no fallback to SoulbringerModern\\default_settings.ini (make_release.sh, sm_info_desc, lp_describe)')
    main = open(os.path.join(ROOT, 'src', 'soulbringer_modern.c'), encoding='utf-8').read()
    di = open(os.path.join(ROOT, 'src', 'dinput_mouse.inc'), encoding='utf-8').read()
    wiring = ('#include "settings_menu.inc"' in main and 'sm_frame();' in main and '"MenuKey"' in main and 'g_cfgMenuKey = 0;' in main
              and 'sm_keyboard_state(d, cb, data)' in di and 'sm_keyboard_data(d, cbo, rg, n)' in di
              # C4 mouse: the placed cursor handed to the menu, the wheel hidden from the game in both DirectInput paths
              and '#define UI_CURSOR_HOOK sm_cursor' in main and 'UI_CURSOR_HOOK(sharp ? g_scV : e, sharp ? 0 :' in open(os.path.join(ROOT, 'src', 'ui_layout.inc'), encoding='utf-8').read()
              and 'g_smWheel += ((int*)data)[2]; ((int*)data)[2] = 0;' in di and 'o[0] == 8) g_smWheel' in di
              # the scroll bar: drawn, the wheel used, the keys keep the selected row in view
              and '    sm_bar();' in open(os.path.join(ROOT, 'src', 'settings_menu.inc'), encoding='utf-8').read() and 'sm_scroll(g_smTop - 3 * k)' in open(os.path.join(ROOT, 'src', 'settings_menu.inc'), encoding='utf-8').read())
    # the page table (M2c): every row is a key of the shipped ini, with its default there (a choice: its default
    # option's value); a row the DLL applies live (live_settings.inc) has its range and default; the others are
    # "next start" rows (C1: ls_is_live decides, nothing in the table); every live setting outside [Debug] has a row
    sm = open(os.path.join(ROOT, 'src', 'settings_menu.inc'), encoding='utf-8').read() + open(os.path.join(ROOT, 'src', 'settings_table.inc'), encoding='utf-8').read()   # the table moved to settings_table.inc (LAUNCHER_PLAN phase 2)
    # st_text (settings_table.inc, the launcher's Text page) = ts_key's keys and parents (font_places.inc)
    stt = re.findall(r'\{ "(\w+)", (-?\d+)(?:, "[^"]*")? \}', sm[sm.index('st_text[] = {'):sm.index('#define ST_NTEXT')])
    if [(k, int(p)) for k, p in stt] != [(k, p) for _, k, p, _, _, _ in ts_table()]:
        print('FAIL settings table: st_text (settings_table.inc) differs from ts_key (font_places.inc)'); return 1
    ls = open(os.path.join(ROOT, 'src', 'live_settings.inc'), encoding='utf-8').read()
    ini = open(os.path.join(ROOT, 'dist', 'SoulbringerModern.ini'), encoding='utf-8').read()
    sect, keys = None, {}
    for line in ini.splitlines():
        m = re.match(r'\[(\w+)\]', line)
        if m: sect = m.group(1); continue
        m = re.match(r'(\w+)=(.*)', line)
        if m and sect: keys[(sect, m.group(1))] = m.group(2).strip()
    live = {(m.group(1), m.group(2)): (int(m.group(3)), int(m.group(4)), int(m.group(5)))
            for m in re.finditer(r'\{\s*"(\w+)",\s*"(\w+)",\s*(-?\d+),\s*(-?\d+),\s*(-?\d+),', ls)}
    rows = []   # (kind, sec, key, lo, hi, default as the ini writes it)
    for m in re.finditer(r'SM_SL\("(\w+)",\s*"(\w+)",\s*"[^"]*",\s*(-?\d+),\s*(-?\d+),\s*(-?\d+),', sm):
        rows.append(('slider', m.group(1), m.group(2), int(m.group(3)), int(m.group(4)), m.group(5)))
    for m in re.finditer(r'SM_SW\("(\w+)",\s*"(\w+)",\s*"[^"]*",\s*(\d),\s*(?:0|SM_EXP)\)', sm):
        rows.append(('switch', m.group(1), m.group(2), 0, 1, m.group(3)))
    for m in re.finditer(r'SM_CH\("(\w+)",\s*"(\w+)",\s*"[^"]*",\s*(\d+),\s*(?:0|SM_EXP),\s*"([^"]*)"\)', sm):
        opts = [o.split('=')[0] for o in m.group(4).split('|')]
        de = int(m.group(3))
        rows.append(('choice', m.group(1), m.group(2), 0, len(opts) - 1, opts[de] if de < len(opts) else '?'))
    bad, nlive = [], 0
    # the presets (2026-12-16): read at the start and live, everything in under one (the text hook, the font copies) so the
    # next applies live too; drawn, and used by the keys and the mouse
    smi = open(os.path.join(ROOT, 'src', 'settings_menu.inc'), encoding='utf-8').read()
    for part, where in (('g_tsVal[g] = tp_size(g_tsPreset, g, (int)GetPrivateProfileIntA(', main), ('g_tsVal[g] = tp_size(p, g, ri(', main),
                        ('if (g_tsPreset != TP_CUSTOM && !fp_max_pct()) return 100;', main), ('if (!any && g_tsPreset == TP_CUSTOM) {', main),
                        ('if (g_dateIn) tx_date_apply(&i);', main), ('ls_text_hook(ri, rs)', ls),
                        ('if (g_smText) sm_draw_text();', smi), ('if (g_smText && i < TS_N) sm_unpreset();', smi), ('if (i == ST_PRESET) sm_preset_vals();', smi),
                        ('sm_set(ST_PRESET, idx);', smi), ('sm_tnext(g_smSel, dir, sm_custom())', smi), ('hit = sm_text_hit(', smi)):
        if part not in where: bad.append(f'text presets: "{part}" is missing')
    for kind, sec, key, lo, hi, de in rows:
        if (sec, key) not in keys: bad.append(f'[{sec}] {key} not in the shipped ini')
        elif keys[(sec, key)].lower() != de.lower(): bad.append(f'[{sec}] {key} default {de}, shipped {keys[(sec, key)]}')
        if (sec, key) in live:
            nlive += 1
            if kind != 'choice' and live[(sec, key)] != (int(de), lo, hi): bad.append(f'[{sec}] {key}: range {lo}-{hi} default {de}, live_settings.inc {live[(sec, key)]}')
    named = {(s, k) for _, s, k, *_ in rows}
    for sec, key in live:
        if sec != 'Debug' and (sec, key) not in named: bad.append(f'[{sec}] {key} is live but has no row in the settings menu')
    for sec, key in (('Interface', 'Hud'),):   # live through its own code in ls_apply ([Display] MaxAspect too, but hidden since 2026-12-26: only with -DSBM_MAXASPECT)
        if (sec, key) not in named: bad.append(f'[{sec}] {key} is live but has no row in the settings menu')
        elif 'ls_eq(key, "%s")' % key not in ls: bad.append(f'[{sec}] {key}: ls_is_live does not name it')
        else: nlive += 1
    if len(rows) != len(re.findall(r'SM_(?:SL|SW|CH)\(\s*"', sm)): bad.append('a row the test could not read (SM_SL / SM_SW / SM_CH)')
    # C5: every row is classified for [Debug] Stock (stock_test's lists), so the menu can never offer a setting Stock forgot
    so, sa, sf, sr = stock_lists()
    for _, sec, key, *_ in rows:
        if (sec, key) not in so and (sec, key) not in sa and (sec, key) not in sf and (sec, key) not in sr: bad.append(f'[{sec}] {key} has a menu row but is in no Stock list')
    # M2d D2: DXWrapper's rows (SM_XSW / SM_XCH) are keys of the shipped dxwrapper.ini with its value as their default; another
    # program's file, so Stock leaves them alone (the fourth list) and none is live (DXWrapper reads its file only at start)
    dxw, dsect = {}, None
    for line in open(os.path.join(ROOT, 'third_party', 'dxwrapper', 'dxwrapper.ini'), encoding='utf-8', errors='replace').read().splitlines():
        m = re.match(r'\s*\[(\w+)\]', line)
        if m: dsect = m.group(1); continue
        m = re.match(r'\s*(\w+)\s*=\s*(.*?)\s*$', line)
        if m and dsect and not line.lstrip().startswith(';'): dxw[(dsect, m.group(1))] = m.group(2)
    xrows = []
    for m in re.finditer(r'SM_XSW\("(\w+)",\s*"(\w+)",\s*"[^"]*",\s*(\d),', sm): xrows.append((m.group(1), m.group(2), m.group(3)))
    for m in re.finditer(r'SM_XCH\("(\w+)",\s*"(\w+)",\s*"[^"]*",\s*(\d+),\s*(?:0|SM_EXP),\s*"([^"]*)"', sm):
        opts = [o.split('=')[0] for o in m.group(4).split('|')]
        de = int(m.group(3))
        xrows.append((m.group(1), m.group(2), opts[de] if de < len(opts) else '?'))
    if len(xrows) != len(re.findall(r'SM_X(?:SW|CH)\(\s*"', sm)): bad.append('a DXWrapper row the test could not read (SM_XSW / SM_XCH)')
    for sec, key, de in xrows:
        if (sec, key) not in dxw: bad.append(f'[{sec}] {key} not in the shipped dxwrapper.ini')
        elif dxw[(sec, key)].lower() != de.lower(): bad.append(f'[{sec}] {key} default {de}, shipped dxwrapper.ini {dxw[(sec, key)]}')
        if (sec, key) in live or (sec, key) in keys: bad.append(f'[{sec}] {key}: a DXWrapper row named like one of ours')
        for lst in (so, sa, sf, sr):
            if (sec, key) in lst: bad.append(f'[{sec}] {key}: DXWrapper\'s setting in a Stock list (Stock never touches it)')
    # D3: without a dxwrapper.ini its rows change nothing (no value set, nothing written, the file never created) and are drawn dimmed
    if 'if (v == g_smVal[i] || sm_row_off(i)) return;' not in sm or 'if (!ini[0])' not in sm or '"not installed"' not in sm: bad.append('DXWrapper rows without a dxwrapper.ini: not guarded (sm_row_off in sm_set_ex, sm_write refusing an empty file name, the "not installed" tag)')
    for key in ('LimitPerFrameFPS', 'SingleProcAffinity', 'Dd7to9', 'LoadPlugins'):
        if f'"{key}"' in sm: bad.append(f'{key} offered in the menu (required by the game or the mod: never)')
    pages = re.findall(r'SM_PAGE\("([^"]+)"|\{\s*"(Text)",\s*0,\s*0\s*\}', sm)
    order = [a or b for a, b in pages]
    if order != ['Graphics', 'Interface', 'Text', 'Font fixes', 'Fixes', 'HUD fixes', 'Textures', 'Sound', 'About']: bad.append(f'tab order {order} (user, 2026-12-11: Graphics, Interface, Text, Font fixes, Fixes, Textures, Sound, About; 2026-12-24: Fixes split, HUD fixes after it)')
    table = bool(rows) and not bad
    print(('ok   ' if ok and wiring and table else 'FAIL ') + f'settings menu: [Interface] MenuKey (F10) panel; pages from one table ({len(rows)} rows, {nlive} live, {len(rows) - nlive} next start, {len(xrows)} in dxwrapper.ini, + the [Text] sizes; sliders, switches, choices, headings), sliding tab strip, steps per row, key repeat; drawn at EndFrame, game input hidden while open, off under Stock')
    if not ok: print(r.stdout, r.stderr)
    if not wiring: print('       the DLL does not wire the settings menu (include, sm_frame, MenuKey, Stock, DirectInput keyboard)')
    for x in bad: print('       ' + x)
    if not rows: print('       no page rows found in settings_table.inc')
    return 0 if ok and wiring and table else 1

def eax_notice_test(cc):
    """src/eax_notice.inc, plain-C part: message per EAX state, EaxNotice seconds with a fade, box and text pixels, quad."""
    import tempfile
    exe = os.path.join(tempfile.gettempdir(), 'sbm_test_eax_notice' + ('.exe' if os.name == 'nt' else ''))
    subprocess.check_call([cc, '-O1', '-w', '-o', exe, os.path.join(ROOT, 'tests', 'eax', 'test_eax_notice.c'), '-I' + os.path.join(ROOT, 'src')])
    r = subprocess.run([exe], capture_output=True, text=True)
    ok = r.returncode == 0 and 'EAX NOTICE PASSED' in r.stdout
    print(('ok   ' if ok else 'FAIL ') + 'eax notice: "EAX 2.0 on (DSOAL)" / "DSOAL found, but EAX is off" / nothing without DSOAL; EaxNotice seconds (1-60), fading over the last 0.6 s; the banner texts and quads (band as wide as the title and DSOAL tag, soft ends and rules) centred at the top, scaled with the screen height')
    if not ok: print(r.stdout)
    return 0 if ok else 1

def brightness_test(cc):
    """src/brightness.inc, plain-C part: F2/F3 steps of 5 % within 10-300, a press at once and held every 80 ms after 0.4 s,
    the band's fade, the level's text, the band (the EAX notice's place, as wide as its content, the knob moving, 1080p)."""
    import tempfile
    exe = os.path.join(tempfile.gettempdir(), 'sbm_test_brightness' + ('.exe' if os.name == 'nt' else ''))
    subprocess.check_call([cc, '-O1', '-w', '-o', exe, os.path.join(ROOT, 'tests', 'eax', 'test_brightness.c'), '-I' + os.path.join(ROOT, 'src')])
    r = subprocess.run([exe], capture_output=True, text=True)
    ok = r.returncode == 0 and 'BRIGHTNESS PASSED' in r.stdout
    print(('ok   ' if ok else 'FAIL ') + 'brightness: F2/F3 in 5 % steps kept to 10-300 % (a press at once; held, every 80 ms after 0.4 s: 10 -> 300 % in about 4.6 s); the band at the EAX notice\'s place, as wide as its content, the same at every level, half the size at 1080p')
    if not ok: print(r.stdout)
    return 0 if ok else 1

def release_version_test():
    """The About tab's version and the release files follow SBM_VERSION (user, 2026-12-11: the About tab must show each new release's
    number): the About row takes SBM_VERSION itself (no number written in settings_menu.inc), CHANGELOG has a section for it,
    docs/release-notes/<SBM_VERSION>.md exists and README names it as the latest release."""
    root = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
    rd = lambda p: open(os.path.join(root, p), encoding='utf-8', errors='replace').read()
    m = re.search(r'^#define SBM_VERSION "([^"]+)"', rd('src/soulbringer_modern.c'), re.M)
    ver = m.group(1) if m else '?'
    menu = rd('src/settings_menu.inc') + rd('src/settings_table.inc')   # the About rows live in settings_table.inc
    probs = []
    if 'SM_ABV("Version", SBM_VERSION' not in menu: probs.append('the About row does not take SBM_VERSION')
    if re.search(r'"\d+\.\d+\.\d+"', menu): probs.append('a version number written in settings_menu.inc or settings_table.inc')
    if not re.search(r'^## ' + re.escape(ver) + r'\b', rd('CHANGELOG.md'), re.M): probs.append('no CHANGELOG section ## ' + ver)
    if not os.path.exists(os.path.join(root, 'docs', 'release-notes', ver + '.md')): probs.append('no docs/release-notes/' + ver + '.md')
    if ('**Latest release:** ' + ver + ' ') not in rd('README.md'): probs.append('README latest release is not ' + ver)
    print(('ok   ' if not probs else 'FAIL ') + 'release version ' + ver + ': the About tab shows SBM_VERSION; CHANGELOG, release notes and README follow it' + ('' if not probs else ' (' + '; '.join(probs) + ')'))
    return 1 if probs else 0

def subtitles_test(cc):
    """src/subtitles.inc ([Interface] Subtitles, LAUNCHER_PLAN 13): the names mapped; on Windows with clang also the DLL
    part built 32-bit (the import slot taken, files opened through it, put back); the DLL's wiring."""
    import tempfile
    exe = os.path.join(tempfile.gettempdir(), 'sbm_test_subtitles' + ('.exe' if os.name == 'nt' else ''))
    src = os.path.join(ROOT, 'tests', 'subtitles', 'test_subtitles.c')
    subprocess.check_call([cc, '-O1', '-w', '-o', exe, src, '-I' + os.path.join(ROOT, 'src')])
    r = subprocess.run([exe], capture_output=True, text=True)
    ok = r.returncode == 0 and 'SUBTITLES PASSED' in r.stdout
    iat = 'not on this system'
    if os.name == 'nt' and 'clang' in os.path.basename(cc):
        exe32 = os.path.join(tempfile.gettempdir(), 'sbm_test_subtitles32.exe')
        if subprocess.run([cc, '-target', 'i686-pc-windows-msvc', '-O1', '-w', '-o', exe32, src, '-I' + os.path.join(ROOT, 'src')]).returncode == 0:
            r2 = subprocess.run([exe32], capture_output=True, text=True)
            ok = ok and r2.returncode == 0 and 'SUBTITLES PASSED' in r2.stdout and 'DLL part checked' in r2.stdout
            iat = 'checked 32-bit'
            if not ok: print(r2.stdout)
    dll = open(os.path.join(ROOT, 'src', 'soulbringer_modern.c'), encoding='utf-8').read()
    disp = open(os.path.join(ROOT, 'src', 'display', 'sbm_display.c'), encoding='utf-8').read()
    wiring = ('#include "subtitles.inc"' in dll and 'sub_install(dir);' in dll and 'af_restore(); vo_uninstall(); sub_uninstall();' in dll
              and '#include "voices.inc"' in dll and 'vo_install(dir);' in dll and 'g_cfgVoices = 0;' in dll
              and 'g_cfgSubtitles = 0;' in dll and '"Subtitles"' not in disp)
    if not ok: print(r.stdout)
    print(('ok   ' if ok and wiring else 'FAIL ') + f'subtitles: [Interface] Subtitles: the game\'s language letter changed, lang\\english\\<letter>_* -> lang\\<folder>\\<letter>_*, english_* -> <folder>_*, never remap.dat, rebuilt indexes in SoulbringerModern\\lang; [Sound] Voices: vo\\english\\<name> from vo\\<language> when there, else English, else another take; the exe\'s CreateFileA/FindFirstFileA/GetFileAttributesA (DLL part {iat}), put back on unload, off under Stock; the display module only logs')
    return 0 if ok and wiring else 1

def mouse_speed_test(cc):
    """src/mouse_speed.inc ([Interface] MouseSpeed): factors, the carried fraction (no counts lost or jumps),
    reversal, camera at the game's speed, follows the screen; and the DLL's wiring (before HudMouse)."""
    import tempfile
    exe = os.path.join(tempfile.gettempdir(), 'sbm_test_mouse_speed' + ('.exe' if os.name == 'nt' else ''))
    subprocess.check_call([cc, '-O1', '-w', '-o', exe, os.path.join(ROOT, 'tests', 'mouse', 'test_mouse_speed.c'), '-I' + os.path.join(ROOT, 'src')])
    r = subprocess.run([exe], capture_output=True, text=True)
    ok = r.returncode == 0 and 'MOUSE SPEED PASSED' in r.stdout
    di = open(os.path.join(ROOT, 'src', 'dinput_mouse.inc'), encoding='utf-8').read()
    dll = open(os.path.join(ROOT, 'src', 'soulbringer_modern.c'), encoding='utf-8').read()
    a, b = di.find('ms_apply((int*)data'), di.find('ui_hud_mouse((int*)data, ox, oy)')
    wiring = 0 <= a < b and '#include "mouse_speed.inc"' in dll and 'g_cfgMouseSpeed = 100; g_cfgMouseFollow = 0;' in dll and 'ms_wanted() && !g_diDev' in dll
    print(('ok   ' if ok and wiring else 'FAIL ') + 'mouse speed: [Interface] MouseSpeed 10-800 % and MouseSpeedFollowsScreen; fraction carried (1000 single counts at 10-800 %, 50 % = 0 1 0 1), reversal, factor change, camera at the game speed, large moves; applied in di_get_state before the HUD mapping, hook also without the layout, off under Stock')
    if not ok: print(r.stdout)
    if not wiring: print('       the DLL does not wire mouse_speed.inc (include, ms_apply before ui_hud_mouse, Stock, hook without the layout)')
    return 0 if ok and wiring else 1

def sysinfo_test(cc):
    """src/sysinfo.inc, plain-C part: user and computer names hidden in every log line (user, 2026-12-03:
    no personal information besides PC specs), Windows names, graphics vendors, sizes; and the DLL
    sends every log line through it."""
    import tempfile
    exe = os.path.join(tempfile.gettempdir(), 'sbm_test_sysinfo' + ('.exe' if os.name == 'nt' else ''))
    subprocess.check_call([cc, '-O1', '-w', '-o', exe, os.path.join(ROOT, 'tests', 'log', 'test_sysinfo.c'), '-I' + os.path.join(ROOT, 'src')])
    r = subprocess.run([exe], capture_output=True, text=True)
    ok = r.returncode == 0 and 'SYSINFO PASSED' in r.stdout
    src = open(os.path.join(ROOT, 'src', 'soulbringer_modern.c'), encoding='utf-8').read()
    wired = 'si_mask(s, g_mline' in src and '#include "sysinfo.inc"' in src and 'si_log_specs();' in src and 'si_init_names();' in src
    print(('ok   ' if ok and wired else 'FAIL ') + 'log privacy and PC specs: \\Users\\<name>, the user and computer names hidden in every log line; Windows names, vendors, sizes; put() masks every line')
    if not ok: print(r.stdout)
    if not wired: print('       soulbringer_modern.c does not mask every log line or log the specs')
    return 0 if ok and wired else 1

def ai_fix_test(cc):
    """src/ai_fix.inc, plain-C part ([Fixes] PathfindingFix): each of GOG's six hook sites in ai.dll is
    recognised as GOG's jump to its handler, ai.dll's own bytes, or unknown (then nothing is changed);
    the bytes put back are ai.dll's (checked against the game's ai.dll when SBM_GAME_DIR is set); and the
    DLL reads the setting, applies it only for the game exes and puts GOG's jumps back on FreeLibrary."""
    import tempfile
    exe = os.path.join(tempfile.gettempdir(), 'sbm_test_ai_fix' + ('.exe' if os.name == 'nt' else ''))
    subprocess.check_call([cc, '-O1', '-w', '-o', exe, os.path.join(ROOT, 'tests', 'ai', 'test_ai_fix.c'), '-I' + os.path.join(ROOT, 'src')])
    env = dict(os.environ)
    r = subprocess.run([exe], capture_output=True, text=True, env=env)
    ok = r.returncode == 0 and 'AI FIX PASSED' in r.stdout
    src = open(os.path.join(ROOT, 'src', 'soulbringer_modern.c'), encoding='utf-8').read()
    wired = '#include "ai_fix.inc"' in src and 'af_apply();' in src and 'af_restore();' in src
    game = "checked against the game's ai.dll" if 'checked against ai.dll' in r.stdout else 'game ai.dll not checked (SBM_GAME_DIR unset)'
    print(('ok   ' if ok and wired else 'FAIL ') + "pathfinding fix: GOG's six ai.dll hooks recognised (jump to their handler / original bytes / unknown = nothing changed), original bytes put back, put back on unload; " + game)
    if not ok: print(r.stdout)
    if not wired: print('       soulbringer_modern.c does not include, apply or undo ai_fix.inc')
    return 0 if ok and wired else 1

def display_core_test(cc):
    """src/display/display_core.inc, the display module's plain-C part (DISPLAY_MODE_PLAN 6.1): which
    function starts are hooked and how (hot-patch, chained onto a hook already there, trampoline, or left
    alone), DirectDraw interface ids, call counts, DEVMODE fields; and the module is built by build.sh.
    The module itself is tested on Windows by tests/display/smoke.sh."""
    import tempfile
    exe = os.path.join(tempfile.gettempdir(), 'sbm_test_display_core' + ('.exe' if os.name == 'nt' else ''))
    subprocess.check_call([cc, '-O1', '-w', '-o', exe, os.path.join(ROOT, 'tests', 'display', 'test_display_core.c'), '-I' + os.path.join(ROOT, 'src')])
    r = subprocess.run([exe], capture_output=True, text=True)
    ok = r.returncode == 0 and 'DISPLAY CORE PASSED' in r.stdout
    build = open(os.path.join(ROOT, 'build.sh'), encoding='utf-8').read()
    wired = 'src/display/sbm_display.c' in build and 'build/sbm_display.asi' in build
    print(('ok   ' if ok and wired else 'FAIL ') + 'display module core: hook decisions (hot-patch / chain / trampoline / leave alone), DirectDraw interface ids, call counts, DEVMODE; phase 1a: the 4:3 rectangle, emulate or pass through, descriptions at the emulated size; phase 1b: fullscreen present parameters made windowed, border removal; phase 2b: the picture rectangle by aspect (black bars), display changes held or passed; phase 2c: windowed style, window place and client size (too big: scaled into the work area), remembered size, the video rectangle mapped by the window, the game cursor mapped into the window; built by build.sh')
    if not ok: print(r.stdout)
    if not wired: print('       build.sh does not build build/sbm_display.asi')
    return 0 if ok and wired else 1

def texture_log_test(cc):
    """src/texture_log.inc, plain-C part (HD textures phase 0): FNV-1a 64 (the pack's file names, checked
    against Python's own hash), names, bytes per pixel, the pack index, the table of textures seen, draw
    classes, memory sums, which slots are followed (never the font pages or 0xF0); the imports it needs."""
    import tempfile
    exe = os.path.join(tempfile.gettempdir(), 'sbm_test_texture_log' + ('.exe' if os.name == 'nt' else ''))
    subprocess.check_call([cc, '-O1', '-w', '-o', exe, os.path.join(ROOT, 'tests', 'textures', 'test_texture_log.c'), '-I' + os.path.join(ROOT, 'src')])
    r = subprocess.run([exe], capture_output=True, text=True)
    errs = [] if r.returncode == 0 and 'TEXTURE LOG PASSED' in r.stdout else [l for l in r.stdout.splitlines() if l.startswith('FAIL')] or ['test program failed']
    h = 0xcbf29ce484222325
    for i in range(65536):
        h = ((h ^ ((i * 31 + 7) & 0xFF)) * 0x100000001b3) & 0xFFFFFFFFFFFFFFFF
    if f'HASH64K {h:016x}' not in r.stdout: errs.append(f'hash of the 64 KB buffer differs from Python\'s ({h:016x})')
    defs = open(os.path.join(ROOT, 'src', 'imports', 'kernel32.def'), encoding='utf-8').read()
    for imp in ('FindFirstFileA@8', 'FindNextFileA@8', 'FindClose@4', 'CreateDirectoryA@8', 'VirtualQuery@12'):
        if imp not in defs: errs.append('kernel32.def lacks ' + imp)
    ini = open(os.path.join(ROOT, 'dist', 'SoulbringerModern.ini'), encoding='utf-8').read()
    for key in ('TextureLog=0', 'TextureDump=0'):
        if key not in ini: errs.append('dist/SoulbringerModern.ini lacks [Debug] ' + key)
    tex = shipped_ini().get('Textures', {})
    if tex.get('PackDir') != '' or tex.get('ReserveMB') != '384':
        errs.append(f'dist/SoulbringerModern.ini [Textures] lacks PackDir= or ReserveMB=384 (in [Textures] since 2026-12-07): {tex}')
    sec = shipped_ini().get('Textures', {})
    if sec.get('Interface') != '1' or sec.get('World') != '1' or sec.get('CacheMB') != '64' or sec.get('Compress') != '1' or sec.get('DiskCache') != '1' or sec.get('MaxSize') != '2048':
        errs.append(f'dist/SoulbringerModern.ini [Textures] not Interface=1, World=1, CacheMB=64, Compress=1, DiskCache=1, MaxSize=2048 (defaults since 2026-12-03): {sec}')
    if sec.get('FullColor') != '0': errs.append(f'dist/SoulbringerModern.ini [Textures] FullColor is not 0 (experimental, off): {sec}')
    main = open(os.path.join(ROOT, 'src', 'soulbringer_modern.c'), encoding='utf-8').read()
    at = [main.find(x) for x in ('    fc_hook(idx, frame);', ') fpg_hook(idx, frame);', '    wm_hook(idx, a);', '    tl_hook(idx, frame);', '    en_hook(idx, a, caller);', '    wh_hook(idx, a);')]
    if min(at) < 0 or at != sorted(at): errs.append('FullColor: fc_hook must run before every hook that copies a CreateTexture description')
    dbg = shipped_ini().get('Debug', {})
    for key in ('Log', 'FrameCapture', 'AutoCapture', 'FontDump', 'TextureLog', 'TextureDump', 'DisplayLog', 'DeviceLog'):   # user, 2026-12-03: shipped builds write no debug logs
        if dbg.get(key) != '0': errs.append(f'dist/SoulbringerModern.ini [Debug] {key} is not 0 (shipped builds write no debug logs): {dbg.get(key)}')
    for imp in ('QueryPerformanceCounter@4', 'QueryPerformanceFrequency@4'):
        if imp not in defs: errs.append('kernel32.def lacks ' + imp)
    if 'VirtualFree@12' not in defs: errs.append('kernel32.def lacks VirtualFree@12')
    # the interface list: every line a comment or a hash (16 hex digits) with an optional comment; no hash twice
    lst = os.path.join(ROOT, 'dist', 'textures_interface.txt')
    if not os.path.exists(lst): errs.append('dist/textures_interface.txt missing')
    else:
        import re as _re
        hs = []
        for i, l in enumerate(open(lst, encoding='utf-8').read().splitlines(), 1):
            if not l.strip() or l.startswith('#'): continue
            m = _re.fullmatch(r'([0-9a-f]{16})(\s+#.*)?', l)
            if not m: errs.append(f'textures_interface.txt line {i} is not a hash: {l[:40]!r}'); continue
            hs.append(m.group(1))
        if len(hs) != len(set(hs)): errs.append('textures_interface.txt has a hash twice')
        if len(hs) < 100: errs.append(f'textures_interface.txt has only {len(hs)} hashes')
    if 'dist/textures_interface.txt' not in open(os.path.join(ROOT, 'make_release.sh'), encoding='utf-8').read():
        errs.append('make_release.sh does not pack dist/textures_interface.txt')
    # the portrait list ([Textures] Portraits, 2026-12-26): hashes of data\ports\ only, each one a portrait of the interface list's names
    pl = os.path.join(ROOT, 'dist', 'textures_portraits.txt')
    if not os.path.exists(pl): errs.append('dist/textures_portraits.txt missing')
    else:
        import re as _re
        ph = []
        for i, l in enumerate(open(pl, encoding='utf-8').read().splitlines(), 1):
            if not l.strip() or l.startswith('#'): continue
            m = _re.fullmatch(r'([0-9a-f]{16})\s+#\s+(\S+)', l)
            if not m: errs.append(f'textures_portraits.txt line {i} is not "<hash>  # <file>": {l[:40]!r}'); continue
            if not m.group(2).startswith('ports/'): errs.append(f'textures_portraits.txt line {i}: {m.group(2)} is not in data\\ports\\')
            ph.append(m.group(1))
        if len(ph) != len(set(ph)): errs.append('textures_portraits.txt has a hash twice')
        if len(ph) < 100: errs.append(f'textures_portraits.txt has only {len(ph)} hashes')
        il = open(lst, encoding='utf-8').read() if os.path.exists(lst) else ''
        miss = [h for h in ph if h not in il]
        if miss: errs.append(f'textures_portraits.txt: {len(miss)} hash(es) not named in textures_interface.txt, e.g. {miss[0]}')
    if 'dist/textures_portraits.txt' not in open(os.path.join(ROOT, 'make_release.sh'), encoding='utf-8').read():
        errs.append('make_release.sh does not pack dist/textures_portraits.txt')
    # the HDTextures folder (2026-12-01): the default place for a pack, shipped with its README
    mk = open(os.path.join(ROOT, 'make_release.sh'), encoding='utf-8').read()
    if not os.path.exists(os.path.join(ROOT, 'dist', 'HDTextures', 'README.txt')): errs.append('dist/HDTextures/README.txt missing')
    elif 'nexusmods.com/soulbringer/mods/2' not in open(os.path.join(ROOT, 'dist', 'HDTextures', 'README.txt'), encoding='utf-8').read(): errs.append('dist/HDTextures/README.txt does not link the pack')
    if 'HDTextures/README.txt' not in mk or 'mkdir -p "$OUT/HDTextures"' not in mk: errs.append('make_release.sh does not pack the HDTextures folder')
    tl = open(os.path.join(ROOT, 'src', 'texture_log.inc'), encoding='utf-8').read()
    if '#define TL_PACK_FOLDER "HDTextures"' not in tl or 'if (!g_tlPackDir[0]) tl_find_pack();' not in tl or '"%s" TL_PACK_FOLDER' not in tl:
        errs.append('texture_log.inc: HDTextures is not the default pack folder')
    rd = open(os.path.join(ROOT, 'dist', 'HDTextures', 'README.txt'), encoding='utf-8').read() if os.path.exists(os.path.join(ROOT, 'dist', 'HDTextures', 'README.txt')) else ''
    if r'HDTextures\hd' + '\\' not in rd or r'HDTextures\hd_b16' + '\\' not in rd: errs.append('dist/HDTextures/README.txt does not show the pack layout (HDTextures/hd, HDTextures/hd_b16)')
    print(('ok   ' if not errs else 'FAIL ') + 'texture log and HD loader: FNV-1a 64 as the pack names it (test vectors, and the same as Python), names, bpp, pack index, textures seen, draw classes, memory sums, font pages and 0xF0 never followed; nearest 4x, interface list, file pool (least recently used), memory budget; DXT1 encoder (solid, transparent, mixed, two-colour, gradients; solid blocks exact, enlarged originals pixel-exact, 8-bit through the palette); imports, settings, the shipped list, the HDTextures folder')
    for e in errs: print('       ' + e)
    return 1 if errs else 0

def stock_sources():
    """The source files whose settings Stock must cover: src/*.c|inc and the display module (src/display/, as 'display/name')."""
    texts = {}
    for sub in ('', 'display'):
        d = os.path.join(ROOT, 'src', sub)
        for f in sorted(os.listdir(d)):
            if f.endswith(('.c', '.inc')): texts[(sub + '/' if sub else '') + f] = open(os.path.join(d, f), encoding='utf-8').read()
    return texts

def stock_lists():
    """The Stock classification (stock_test): off in init(), off where read, follows a feature, recording only."""
    # switched off in the Stock block of init() (soulbringer_modern.c): setting -> the variable assigned there
    OFF = {('Display', 'Widescreen'): 'g_cfgWide', ('Display', 'Brightness'): 'g_cfgBrightness', ('Display', 'MaxAspect'): 'g_cfgMaxAspect', ('Interface', 'Layout'): 'g_cfgLayout',
           ('Textures', 'FullColor'): 'g_cfgFullColor', ('Interface', 'WideMenus'): 'g_cfgWideMenus', ('Interface', 'CursorSize'): 'g_cfgCursor', ('Interface', 'CompassSize'): 'g_cfgCompassSize', ('Interface', 'MouseSpeed'): 'g_cfgMouseSpeed', ('Interface', 'MouseSpeedFollowsScreen'): 'g_cfgMouseFollow', ('Interface', 'CameraSpeed'): 'g_cfgCameraSpeed', ('Debug', 'HudMouse'): 'g_cfgHudMouse', ('Debug', 'TextHook'): 'g_cfgTextHook',
           ('Debug', 'FontPlaces'): 'g_cfgFontPlaces', ('FontFixes', 'HideSpaceQuads'): 'g_cfgHideSpaceQuads', ('FontFixes', 'JournalSpacing'): 'g_cfgJournalSpacing', ('Fixes', 'HudOrbTops'): 'g_cfgHudOrbTops', ('Fixes', 'HudTexels'): 'g_cfgHudTexels', ('Fixes', 'MenuTexels'): 'g_cfgMenuTexels', ('Fixes', 'MenuButtons'): 'g_cfgMenuButtons', ('Interface', 'ChoiceHighlight'): 'g_cfgChoiceHighlight', ('Fixes', 'ItemNumbers'): 'g_cfgItemNumbers', ('Fixes', 'HudCompass'): 'g_cfgHudCompass', ('Debug', 'HudFadeTest'): 'g_cfgHudFadeTest', ('Interface', 'HudOpacity'): 'g_cfgHudOpacity', ('Fixes', 'LongText'): 'g_cfgTextBufferFlush', ('Fixes', 'DialogBoxes'): 'g_cfgDialogBoxes', ('Fixes', 'SharpCursor'): 'g_cfgSharpCursor', ('Fixes', 'SharpMovementTrail'): 'g_cfgSharpMovementTrail', ('Fixes', 'SharpPlayer'): 'g_cfgSharpPlayer', ('Fixes', 'SharpNPCs'): 'g_cfgSharpNPCs', ('Fixes', 'TextureEdges'): 'g_cfgTextureEdges', ('Fixes', 'OptionsScreen'): 'g_cfgOptionsScreen', ('FontFixes', 'WideTextLines'): 'g_cfgTextSpacing', ('FontFixes', 'DescriptionSpacing'): 'g_cfgDescSpacing', ('Interface', 'DragScrollBar'): 'g_cfgDragScroll', ('Fixes', 'ScrollThumbOnTop'): 'g_cfgThumbOnTop', ('FontFixes', 'MenuSpacing'): 'g_cfgMenuOverhang', ('FontFixes', 'InterfaceSpacing'): 'g_cfgUiSpacing', ('FontFixes', 'EvenLetterHeights'): 'g_cfgTextBaseline', ('FontFixes', 'NamesTooltipsSpacing'): 'g_cfgTextFontSpacing', ('Fixes', 'MenuHudOrbs'): 'g_cfgMenuHudOrbs', ('Sound', 'EaxNotice'): 'g_cfgEaxNotice', ('Interface', 'MenuKey'): 'g_cfgMenuKey', ('Interface', 'Subtitles'): 'g_cfgSubtitles', ('Interface', 'Voices'): 'g_cfgVoices',
           ('Fixes', 'PathfindingFix'): 'g_cfgPathFix', ('Fonts', 'Interface'): 'g_cfgUiFont', ('Fonts', 'Numbers'): 'g_cfgNumFont',
           ('Fonts', 'Credits'): 'g_cfgCredFont', ('Fonts', 'Menu'): 'g_cfgMenuFont', ('Fonts', 'Names'): 'g_cfgNameFont',
           ('Fonts', 'Tooltips'): 'g_cfgTipFont', ('Fonts', 'Journal'): 'g_cfgJournalFont'}
    # switched off where they are read: setting -> (file, the text that does it)
    OFF_AT_READ = {('Textures', 'Interface'): ('texture_hd.inc', '&& !stock'), ('Textures', 'World'): ('texture_hd.inc', '&& !stock'), ('Textures', 'Portraits'): ('texture_hd.inc', '&& !stock'), ('Textures', 'Hud'): ('texture_hd.inc', '&& !stock'),
                   ('Debug', 'TextureDxtTest'): ('texture_dxt.inc', 'g_cfgStock ? 0'),
                   ('Display', 'Mode'): ('display/sbm_display.c', '"Stock", 0, ini) == 1) return;'),   # the display module does nothing under Stock
                   ('Display', 'Monitor'): ('display/sbm_display.c', '"Stock", 0, ini) == 1) return;')}   # read after that return (LAUNCHER_PLAN E5)
    # only matter while a feature Stock switches off is on
    FOLLOW = {('Interface', 'Hud'), ('Debug', 'HudFadeLayers'), ('Interface', 'HudFadeTime'), ('Interface', 'DragGrabMargin'), ('Text', 'Preset'), ('Fonts', 'All'), ('FontFixes', 'MenuQTail'), ('Debug', 'FontPageScale'), ('Textures', 'CacheMB'), ('Textures', 'Compress'), ('Textures', 'DiskCache'), ('Textures', 'MaxSize'),
              ('Textures', 'ReserveMB'), ('Textures', 'PackDir'),
              ('Launcher', 'Device'), ('Launcher', 'GraphicsMode')}   # [Launcher]: GOG's LauncherConfig.ini, read only in windowed mode (2c)
    # record or measure only: nothing on screen changes
    RECORD = {('Debug', 'Log'), ('Debug', 'AutoCapture'), ('Debug', 'FrameCapture'), ('Debug', 'FontDump'), ('Debug', 'ScreenshotKey'), ('Debug', 'Stock'), ('Debug', 'TextureLog'), ('Debug', 'TextureDump'), ('Debug', 'DisplayLog'), ('Debug', 'DeviceLog')}
    return OFF, OFF_AT_READ, FOLLOW, RECORD

def stock_test(src_override=None):
    """[Debug] Stock=1 must switch off everything that changes what the game shows. Every setting the
    DLL reads must be listed below as switched off by Stock, as only mattering while a switched-off
    feature is on, or as recording/measuring only; a new setting that is in none of the lists fails
    this test (so Stock cannot be forgotten again). src_override: source text (for the mutation check)."""
    import re
    texts = src_override or stock_sources()
    OFF, OFF_AT_READ, FOLLOW, RECORD = stock_lists()
    errs = []
    read = set()
    for f, t in texts.items():
        for m in re.finditer(r'GetPrivateProfile(?:Int|String)A\("([A-Za-z.]+)",\s*"([A-Za-z]+)"', t):
            read.add((m.group(1), m.group(2)))
    for k in sorted(read):
        if k not in OFF and k not in OFF_AT_READ and k not in FOLLOW and k not in RECORD:
            errs.append(f'[{k[0]}] {k[1]} is read but not classified for Stock (switch it off in the Stock block, or list it in tests/replay/replay.py stock_test)')
    main = texts.get('soulbringer_modern.c', '')
    m = re.search(r'if \(g_cfgStock\) \{(.*?)\n        \}', main, re.S)
    block = m.group(1) if m else ''
    if not block: errs.append('the Stock block in init() was not found')
    for k, var in OFF.items():
        if k in read and not re.search(r'\b' + re.escape(var) + r'\s*=', block):
            errs.append(f'Stock does not switch off [{k[0]}] {k[1]} ({var})')
    for k, (f, needle) in OFF_AT_READ.items():
        if k in read and needle not in texts.get(f, ''):
            errs.append(f'Stock does not switch off [{k[0]}] {k[1]} ({f}: "{needle}" missing)')
    if 'th_config(ini, g_cfgStock)' not in texts.get('texture_log.inc', ''): errs.append('texture_log.inc does not pass Stock to th_config')
    if not re.search(r'if \(g_cfgStock\) for \(i = 0; i < TEXT_KINDS; i\+\+\) g_cfgTextKind\[i\] = 100;', main): errs.append('Stock does not set every text size to 100 %')
    return errs, len(read)

def stock_tests():
    errs, n = stock_test()
    # mutation: the EAX message left on under Stock must be caught
    texts = stock_sources()
    texts['soulbringer_modern.c'] = texts['soulbringer_modern.c'].replace('g_cfgEaxNotice = 0;', '')
    mut, _ = stock_test(texts)
    if not any('EaxNotice' in e for e in mut): errs.append('mutation not caught: EaxNotice left on under Stock')
    texts['soulbringer_modern.c'] += ' static int x = GetPrivateProfileIntA("Debug", "SomethingNew", 1, ini); '
    mut, _ = stock_test(texts)
    if not any('SomethingNew' in e for e in mut): errs.append('mutation not caught: a new setting not classified for Stock')
    texts = stock_sources()
    texts['display/sbm_display.c'] = texts['display/sbm_display.c'].replace('"Stock", 0, ini) == 1) return;', '"Stock", 0, ini) == 1) {}')
    mut, _ = stock_test(texts)
    if not any('Mode' in e and 'sbm_display' in e for e in mut): errs.append('mutation not caught: the display module ignoring Stock')
    print(('ok   ' if not errs else 'FAIL ') + f'stock: [Debug] Stock=1 switches off every setting that changes the picture ({n} settings read, display module included, each classified: off, follows a feature, or recording only); mutations (EAX message left on; a new unclassified setting; the display module ignoring Stock) caught')
    for e in errs: print('       ' + e)
    return 1 if errs else 0

def dsoal_bundle_test():
    """third_party/dsoal: the bundled DSOAL files are the ones its README names (SHA-256), 32-bit, with every
    licence and the version files (commit ids for the source on the release); packed and installed."""
    import hashlib, re, struct
    d = os.path.join(ROOT, 'third_party', 'dsoal'); errs = []
    readme = open(os.path.join(d, 'README.md'), encoding='utf-8').read()
    for name in ('dsound.dll', 'dsoal-aldrv.dll'):
        p = os.path.join(d, name)
        if not os.path.exists(p): errs.append(name + ' missing'); continue
        b = open(p, 'rb').read()
        if hashlib.sha256(b).hexdigest() not in readme: errs.append(name + ': SHA-256 not the one in README.md')
        pe = struct.unpack_from('<I', b, 0x3c)[0]
        if struct.unpack_from('<H', b, pe + 4)[0] != 0x14c: errs.append(name + ' is not 32-bit')
    for lic in ('DSOAL-License.txt', 'DSOAL-License_fmt.txt', 'OpenALSoft-License.txt', 'OpenALSoft-License_Apache-2.0.txt',
                'OpenALSoft-License_BSD-3-Clause.txt', 'OpenALSoft-License_PFFFT.txt'):
        if not os.path.exists(os.path.join(d, 'Documentation', lic)): errs.append(lic + ' missing')
    for v in ('DSOAL-Version.txt', 'OpenALSoft-Version.txt'):
        lines = open(os.path.join(d, 'Documentation', v), encoding='utf-8').read().splitlines()
        if len(lines) < 3 or not re.fullmatch(r'[0-9a-f]{40}', lines[2].strip()) or lines[2].strip() not in readme:
            errs.append(v + ': no commit id on line 3, or not in README.md')
    mk = open(os.path.join(ROOT, 'make_release.sh'), encoding='utf-8').read()
    if 'third_party/dsoal/dsound.dll' not in mk or 'third_party/dsoal/Documentation' not in mk: errs.append('make_release.sh does not pack DSOAL with its licences')
    ins = open(os.path.join(ROOT, 'dist', 'install.bat'), encoding='utf-8').read()
    un = open(os.path.join(ROOT, 'dist', 'uninstall.bat'), encoding='utf-8').read()
    if 'dsoal.installed' not in ins or 'fc /b' not in ins or 'noeax' not in ins: errs.append('install.bat: DSOAL install without the marker, the foreign-dsound check or noeax')
    if 'dsoal.installed' not in un: errs.append('uninstall.bat removes DSOAL without checking the marker')
    # no path through %...% inside a ( ) block: a ")" in it, as in "C:\Program Files (x86)\..." (GOG and Steam
    # defaults), ends the block at parse time and cmd stops before line 1 (0.2.3: install.bat "did nothing");
    # inside blocks paths are read as !...! (DEVLOG 2026-12-07, "install.bat did nothing")
    def bat_block_paths(text):
        bad, depth = [], 0
        pathvar = re.compile(r'%(CD|__CD__|TEMP|TMP|USERPROFILE|APPDATA|LOCALAPPDATA|ProgramFiles[^%]*|WINDIR|SystemRoot|'
                             r'SBM_RUNTIME_DIR|RTDIR|SBM_SELF)%|%~[a-z$:]*[0-9*]', re.I)
        for n, line in enumerate(text.replace('\r', '').split('\n'), 1):
            s = line.strip()
            if s.lower().startswith(('rem ', '::')) or s.lower() == 'rem': continue
            inq, esc, inblock = False, False, depth > 0
            for ch in s:
                if esc: esc = False; continue
                if ch == '^' and not inq: esc = True; continue
                if ch == '"': inq = not inq
                elif not inq and ch == '(': depth += 1; inblock = True
                elif not inq and ch == ')' and depth > 0: depth -= 1
            if inblock and pathvar.search(s): bad.append(n)
        return bad
    for name, text in (('install.bat', ins), ('uninstall.bat', un)):
        b = bat_block_paths(text)
        if b: errs.append(name + ': a path through %...% inside a ( ) block, line(s) ' + ', '.join(map(str, b)) + ' (use !...!)')
    if bat_block_paths('if not exist "x" (\r\n    echo   %CD%\r\n)\r\n') != [2] or bat_block_paths('pushd "%~dp0" || goto :x\r\n') != []:
        errs.append('the block-path check of the .bat files no longer finds the 0.2.3 mistake (mutation)')
    # DXWrapper (third_party/dxwrapper): the same rules
    dd = os.path.join(ROOT, 'third_party', 'dxwrapper')
    ddr = open(os.path.join(dd, 'README.md'), encoding='utf-8').read()
    for name in ('ddraw.dll', 'dxwrapper.dll'):
        p = os.path.join(dd, name)
        if not os.path.exists(p): errs.append('dxwrapper/' + name + ' missing'); continue
        b = open(p, 'rb').read()
        if hashlib.sha256(b).hexdigest() not in ddr: errs.append(name + ': SHA-256 not the one in third_party/dxwrapper/README.md')
        if struct.unpack_from('<H', b, struct.unpack_from('<I', b, 0x3c)[0] + 4)[0] != 0x14c: errs.append(name + ' is not 32-bit')
    lic = open(os.path.join(dd, 'License.txt'), encoding='utf-8').read()
    if 'Elisha Riedlinger' not in lic or 'redistribute it' not in lic: errs.append('dxwrapper/License.txt is not the DXWrapper licence notice')
    if 'third_party/dxwrapper/ddraw.dll' not in mk or 'third_party/dxwrapper/dxwrapper.dll' not in mk or 'third_party/dxwrapper/License.txt' not in mk:
        errs.append('make_release.sh does not pack DXWrapper with its licence')
    ini = {}
    for l in open(os.path.join(dd, 'dxwrapper.ini'), encoding='utf-8').read().splitlines():
        m = re.match(r'\s*(\w+)\s*=\s*(\S*)', l)
        if m and not l.lstrip().startswith(';'): ini[m.group(1)] = m.group(2)
    for k, v in (('Dd7to9', '1'), ('SingleProcAffinity', '1'), ('EnableVSync', '1'), ('FullscreenWindowMode', '0'), ('LimitPerFrameFPS', '60'), ('ConfigureDpiAwareness', '5'), ('EnableCursorClip', '1'), ('LoadPlugins', '1'),
                 ('EnableDsoundWrapper', '0'), ('HandleExceptions', '0'), ('DDrawCompat', '0')):
        if ini.get(k) != v: errs.append(f'dxwrapper.ini: {k} must be {v} (is {ini.get(k)})')
    if 'third_party/dxwrapper/dxwrapper.ini' not in mk: errs.append('make_release.sh does not pack dxwrapper.ini')
    # the display module (docs/DISPLAY_MODE_PLAN.md, phase 3b): in the zip, copied into scripts by install.bat, removed by uninstall.bat;
    # LoadPlugins switched on only in a dxwrapper.ini an earlier install.bat put there (marker)
    if 'dist/SETTINGS.txt' not in mk or not os.path.exists(os.path.join(ROOT, 'dist', 'SETTINGS.txt')): errs.append('make_release.sh does not pack dist/SETTINGS.txt (the settings reference)')
    else:   # the sheet's defaults (part 2) must be the shipped ini's
        sheet = open(os.path.join(ROOT, 'dist', 'SETTINGS.txt'), encoding='utf-8').read()
        part2 = sheet.split('2. SoulbringerModern.ini', 1)[-1].split('3. dxwrapper.ini', 1)[0]
        shipped = shipped_ini()
        for m in re.finditer(r'^  (\w+) = (\S+?),?(?:\s|$)', part2, re.M):
            secs = [s for s, kv in shipped.items() if m.group(1) in kv]
            if len(secs) == 1 and shipped[secs[0]][m.group(1)] != ('' if m.group(2) == '(empty)' else m.group(2)):   # '(empty)' = an empty value (PackDir)
                errs.append(f'dist/SETTINGS.txt: {m.group(1)} = {m.group(2)}, but the shipped ini has [{secs[0]}] {m.group(1)}={shipped[secs[0]][m.group(1)]}')
        for k, v in re.findall(r'^  (\w+) = (\S+)', sheet.split('3. dxwrapper.ini', 1)[-1].split('4. IF SOMETHING', 1)[0], re.M):
            if ini.get(k) != v: errs.append(f'dist/SETTINGS.txt: dxwrapper {k} = {v}, but the shipped dxwrapper.ini has {ini.get(k)}')
    if 'build/sbm_display.asi' not in mk: errs.append('make_release.sh does not pack the display module (build/sbm_display.asi)')
    bs = chr(92)
    if 'scripts' + bs + 'sbm_display.asi' not in ins or ':install_display' not in ins or ':loadplugins_on' not in ins: errs.append('install.bat does not install the display module into scripts or switch LoadPlugins on')
    if 'if exist "SoulbringerModern' + bs + 'dxwrapper.installed" (' + chr(10) + '    call :loadplugins_on' not in ins.replace(chr(13), ''): errs.append('install.bat must switch LoadPlugins on only in a dxwrapper.ini it installed (marker)')
    if 'del "scripts' + bs + 'sbm_display.asi"' not in un: errs.append('uninstall.bat does not remove the display module')
    if shipped_ini().get('Display', {}).get('Mode') != 'borderless': errs.append('dist/SoulbringerModern.ini [Display] Mode is not borderless (the default, user 2026-12-04)')
    if 'if not exist "dxwrapper.ini"' not in ins or 'dxwrapper.ini' in un: errs.append('install.bat must copy dxwrapper.ini only where there is none, uninstall.bat must never remove it')
    if 'dxwrapper.installed' not in ins or 'noddraw' not in ins or 'dxwrapper.installed' not in un: errs.append('install/uninstall.bat: DXWrapper without the marker or noddraw')
    if 'ddrawcompat.installed' not in ins or 'ddrawcompat.installed' not in un: errs.append('install/uninstall.bat: a DDrawCompat from an earlier install.bat (marker) is not handled')
    for need in ('msvcp140.dll', 'vcruntime140.dll', 'msvcp140_atomic_wait.dll', 'ucrtbase.dll', 'SysWOW64', 'https://aka.ms/vs/17/release/vc_redist.x86.exe'):
        if need not in ins: errs.append(f'install.bat: the Visual C++ runtime check lacks {need}')
    if ins.find('RTMISSING') > ins.find('copy /y "SoulbringerModern\dsoal\dsound.dll"'):
        errs.append('install.bat: the runtime check must come before DSOAL is copied')
    if ins.count('kept as yours') < 2: errs.append('install.bat: a file the player already had (identical) must be kept as theirs, not adopted')
    print(('ok   ' if not errs else 'FAIL ') + 'third-party bundle: DSOAL (dsound.dll, dsoal-aldrv.dll, 6 licences, commit ids) and DXWrapper (ddraw.dll stub, dxwrapper.dll, licence notice, Soulbringer settings) as named in their READMEs (SHA-256, 32-bit); packed by make_release.sh; install.bat/uninstall.bat with markers, files the player already had kept, noeax/noddraw')
    for e in errs: print('       ' + e)
    return 1 if errs else 0

def main():
    logs = sys.argv[1:] or sorted(glob.glob(os.path.join(ROOT, 'tests', 'data', '*.log')))
    import tempfile
    exe = os.path.join(tempfile.gettempdir(), 'sbm_harness' + ('.exe' if os.name == 'nt' else ''))
    cc = os.environ.get('CC', 'cc')
    subprocess.check_call([cc, '-O1', '-w', '-o', exe, os.path.join(HERE, 'harness.c')])
    total_fail = hud_mapping_tests(exe) + hud_mouse_tests(exe) + text_decode_tests(exe) + text_hook_tests(exe) + font_places_tests(exe) + place_sizes_tests(exe) + place_groups_tests(exe) + autofit_tests(exe) + menu_place_tests(exe) + conversation_tests(exe) + player_portrait_tests(exe) + space_quad_tests(exe) + street_talk_tests(exe) + quest_message_test(exe) + wide_bar_tests(exe) + enemy_name_test(exe) + char_columns_test(exe) + hud_texels_test(exe) + menu_texels_test(exe) + wide_menus_test(exe) + wide_journal_test(exe) + wide_spell_test(exe) + choice_highlight_test(exe) + wide_inventory_test(exe) + menu_orbs_test(exe) + menu_bar_test(exe) + spell_orb_test(exe) + menu_buttons_test(exe) + item_numbers_test(exe) + compass_dialog_tests(exe) + hud_fade_test(exe) + long_text_test(exe) + description_spacing_test(exe) + journal_text_test(exe) + scroll_drag_test(exe) + thumb_cover_test(exe) + text_spacing_log_test(exe) + entry_fit_test(exe) + entry_box_test(exe) + menu_font_tests() + number_font_tests() + credits_font_tests() + live_cursor_test(exe) + native_43_test(exe) + compass_size_test(exe) + font_overhang_test(cc) + ui_font_spacing_test() + text_baseline_test() + text_font_spacing_test() + eax_notice_test(cc) + brightness_test(cc) + mouse_speed_test(cc) + subtitles_test(cc) + release_version_test() + settings_menu_test(cc) + live_settings_test(cc) + sysinfo_test(cc) + ai_fix_test(cc) + display_core_test(cc) + texture_log_test(cc) + stock_tests() + dsoal_bundle_test()
    for log in logs:
        total_fail += click_replay(exe, log)
        _, caps = sbm_log.parse(log)
        outdir = os.path.splitext(log)[0] + '_replay'
        # Replay the whole session in order through ONE harness run, so state
        # carried between frames (menu -> gameplay etc.) is tested as in game.
        inputs, orders = [], []
        for cap in caps:
            inp, order = frame_input(cap)
            # Each screen is fed three times and the third frame is checked: in game a
            # screen stays the same for many frames (captures are taken after 8
            # steady frames), and some state (e.g. tooltip boxes) carries over.
            inputs.append(inp + inp + inp); orders.append(order)
        if not caps:
            continue
        # every layout at TextScale 100, plus scaled text in the main layouts and with a cap
        TEXT_RUNS = [r + (100,) for r in RUNS] + [('split', 1, 0.0, 1, 250), ('right', 2, 0.0, 1, 250),
                                                  ('split', 1, 1.6, 1, 300), ('stretched', 0, 1.6, 0, 250)]
        for hud, code, aspect, layout, text in TEXT_RUNS:
            label = hud + (f' cap {aspect:.2f}' if aspect else '') + ('' if layout else ' Layout=0') + (f' text {text}%' if text != 100 else '')
            head = f"S {caps[0]['W']} {caps[0]['H']}\nH {code}\nA {aspect}\nL {layout}\nT {text}\n"
            res = subprocess.run([exe], input=head + ''.join(inputs), capture_output=True, text=True)
            if res.returncode:
                print(f'FAIL {os.path.basename(log)} [{hud}]: harness error {res.returncode}'); total_fail += 1; continue
            blocks, cur, bars = [], None, []
            for l in res.stdout.split('\n'):
                if l.startswith('BARS '): bars.append(tuple(map(float, l.split()[1:])))
                elif l.startswith('HQ '): pass   # quads drawn by us (orb tops, menu orbs): not part of the game's buffers
                elif l.startswith('B '): cur = []; blocks.append(cur)
                elif l.strip(): a, b = l.split(); cur.append((float(a), float(b)))
            pos, fails = 0, 0
            W, H = caps[0]['W'], caps[0]['H']
            capped = aspect and W > H * aspect + 1
            games = sum(1 for c in caps if c['mode'] == 'game' or any(not i.get('flush') and i['world'] for i in c['items']))
            if capped and games:
                exL = (W - H * aspect) / 2
                bad = [b for b in bars if abs(b[0]) > 0.5 or abs(b[1] - exL) > 1 or abs(b[2] - (W - exL)) > 1 or abs(b[3] - W) > 0.5]
                if not bars or bad:
                    fails += 1
                    print(f"FAIL {os.path.basename(log)} [{label}]: black bars {'missing' if not bars else 'wrong: ' + str(bad[0])}"
                          f" (expected 0..{exL:.0f} and {W - exL:.0f}..{W})")
            elif bars:
                fails += 1
                print(f"FAIL {os.path.basename(log)} [{label}]: black bars drawn without a cap")
            for cap, order in zip(caps, orders):
                pos += 2 * len(order)                          # first two copies: warm-up frames
                mine = blocks[pos:pos + len(order)]; pos += len(order)
                errs, is_menu = check(cap, order, mine, hud, aspect, layout, text)
                if errs:
                    fails += 1
                    print(f"FAIL {os.path.basename(log)} [{label}] capture {cap['id']:2d} ({'menu' if is_menu else 'game'}):\n       "
                          + '\n       '.join(errs[:8]))
                if hud in ('split', 'right') and not aspect and text == 100:
                    try:
                        d = outdir + ('' if hud == 'split' else '_' + hud)
                        os.makedirs(d, exist_ok=True)
                        sbm_log.render(cap, os.path.join(d, f"capture_{cap['id']:02d}.png"))
                    except ImportError:
                        pass
            total_fail += fails
            print(f"{'ok  ' if not fails else 'FAIL'} {os.path.basename(log)} [{label:28s}] {len(caps)} screens replayed in order"
                  + ('' if not fails else f', {fails} failed'))
    print('ALL PASSED' if not total_fail else f'{total_fail} capture(s) FAILED')
    sys.exit(1 if total_fail else 0)

if __name__ == '__main__':
    main()
