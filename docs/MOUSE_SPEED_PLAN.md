# Mouse speed plan

Status: **phase 2 (`CameraSpeed`) built 2026-12-11** (user: "we can do a camera speed setting when right clicking"; 10-800 %, default 100, its own carried fraction, not tied to the screen size; no "0 = follows MouseSpeed": the cursor's factor can include the screen height, which means nothing for the camera's angle). **Phase 1 built 2026-12-11** (user: "Start building the mouse speed option"; branch `launcher`): `src/mouse_speed.inc`, `[Interface] MouseSpeed` and `MouseSpeedFollowsScreen` (U1 offered, default off), camera at the game's speed (U3), 10-800 % (U4); the polling check's `mouse:` log lines (`Log=1`) in the same build, no polling fix (P1-P3 wait for the log). As built: fixed point 1/1000 (not 1/256 as sketched in 4.2: whole percents exact), input clamped to +-100000 counts. **Checked in game 2026-12-11** with an 8000 Hz mouse (sessions 4240, 15272, 11656; MouseSpeed changed live 100-290 %): the game reads the mouse only with `GetDeviceState` (event buffer 0, no `GetDeviceData` calls), so no events can be lost; reads at 60 a second, up to 17,218 counts a second arrived whole; every read gap over 40 ms matched a screen change, upload or settings-menu redraw, except one 473 ms gameplay stall with no logged cause (not the mouse; DEVLOG). **P1-P3 not needed** (phase 1b dropped unless a later log shows a problem). Not compared at 1000 Hz.

Goals, both our own, in the mod, not DXWrapper's:
1. a mouse sensitivity setting, because at high resolutions the game's cursor crawls;
2. mice with high polling rates (1000-8000 Hz) handled well (user, 2026-12-11: "high polling rates, not DPI"): no stutter, no lost clicks.

**Priority (user, 2026-12-11):** the mouse speed setting is the feature. High polling rates are only a check that the game copes with them: the logging goes into the phase 1 build (no separate phase 0 run), the user plays at a high polling rate, and P1-P3 are built only if the log or play shows a problem.

## 1. The problem

The game moves its cursor by the mouse's raw movement in **screen pixels**: one mouse count = one pixel, at any resolution (DEVLOG "Cursor", 2026-11-21). Windows' pointer speed and "Enhance pointer precision" do not apply, because the game reads the mouse through DirectInput.

So the same hand movement crosses less of the screen the higher the resolution:

| Screen height | Share of the screen for the same movement (vs 1080p) |
|---|---|
| 480 (the game's original 640x480) | 2.25x |
| 1080 | 1x |
| 1440 | 0.75x |
| 2160 (4K) | 0.5x |

The game was made for 640x480, where an 800-DPI mouse crossed the screen with less than an inch of hand movement. At 4K the same mouse needs about 4.8 inches (3840 counts / 800 per inch) to cross the screen.

## 2. How the game reads the mouse (known facts)

- The cursor is a block at `0x3559114`: `int x, y, z, buttons[4]` (`EXE_CURSOR`).
- Every screen loop (main menu `0x424DDC`, `0x42600A`, gameplay `0x6307F0`, ...) calls `0x69DBD0` -> `0x69DEF4`, which calls the mouse device's `GetDeviceState(16, 0x3559114)` (DirectInput 7, vtable `+0x24`) **straight into the cursor block**. Then it adds the movement to the old x, y and clamps to the screen. Movement is kept at `0x3575F34`/`0x3575F38`.
- If DirectInput is not in use (`[0x213CB3C]` = 0), `0x69DB20` fills the cursor from `GetCursorPos` instead. Windows' pointer speed would apply on that path, and our scaling would not. It has never been seen in a log; phase 0 checks it.
- **Camera drag:** with the right button held and `[0x6B840C]` set (`EXE_RDRAG`), the game uses the movement to turn the camera and puts its cursor back.
- The mod already sits in this path: `src/dinput_mouse.inc` patches `GetDeviceState`/`GetDeviceData` in DirectInput's own vtable (never the object's vtable pointer). `di_get_state` notes the old x, y, lets the call run, and `ui_hud_mouse` (`ui_layout.inc`) rewrites the movement for `HudMouse`, the cursor park and the settings menu. The scroll-bar drag and the settings menu read the same cursor.
- Movement only arrives through `GetDeviceState`, as totals since the last call. The game does not use buffered reports for movement, only for buttons (DXWrapper research, 2026-12-03: its `FixHighFrequencyMouse` made no difference for that reason).

## 3. High polling rates

A mouse's polling rate is how often it reports to the PC: 125 Hz for old mice, 1000 Hz for most gaming mice, up to 4000-8000 Hz for new ones. Each report is a small movement. Old games often stutter, slow down or miss input with such mice. Reported causes in general (not yet measured for Soulbringer):

- **Windows mouse messages:** every report can become a `WM_MOUSEMOVE` (and `WM_INPUT` for raw input) in the game's message queue. A game that handles each one costs CPU time per report, thousands per second at 8000 Hz. Godot fixed its own slowdown with these mice by dispatching mouse-move messages at most once per frame ([Godot](https://godotengine.org/article/fixing-high-polling-rate-mice-on-windows/)). Windows 11's update KB5028185 (2023) reduced the stutter for such mice; **Windows 10, the user's system, did not get it** ([TechPowerUp](https://www.techpowerup.com/311178/windows-11-update-fixes-in-game-stuttering-problems-for-high-polling-rate-mice)).
- **DirectInput's low-level hook:** DirectInput 7 can implement an exclusive mouse with a low-level mouse hook, which Windows calls for every report. Wine found such hooks heavy with high-polling mice and moved its DirectInput mouse off them ([Wine](https://list.winehq.org/archives/list/wine-commits@list.winehq.org/thread/N7PO7ZRHUBT7KNTDGTYI6FNKTWQVWK2O)). Whether Windows 10's DirectInput uses a hook or raw input here is not known yet (phase 0).
- **DirectInput's event buffer:** a game that reads buffered events (`GetDeviceData`) sets a buffer size (`DIPROP_BUFFERSIZE`). Movement reports fill it too. A small buffer overflows at high rates (`DI_BUFFEROVERFLOW`), and the events that do not fit are lost, **including button presses and releases**: a missed click, or a button that seems stuck. Wine notes Windows' own default is around 1024 and smaller buffers lose input with these mice ([Wine](https://list.winehq.org/mailman3/hyperkitty/list/wine-bugs@winehq.org/thread/WQMLJENB4XWJXP6GDSJJYFXNTUMDMY5N)). This is what DXWrapper's `FixHighFrequencyMouse` targets (it combines buffered movement reports).
- **Movement totals are safe:** `GetDeviceState`, which the game uses for movement, returns the sum since the last call however many reports came in. Nothing is lost or doubled there, so mouse speed (section 4) is not affected by the polling rate.

**What is known for Soulbringer:** movement comes through `GetDeviceState` only. `dinput_mouse.inc` also watches `GetDeviceData` button events, but whether the game reads buffered events in every screen, its buffer size and whether it ever overflows have not been logged. The game's window procedure is wrapped by our display module only in windowed mode; DXWrapper wraps it in every mode.

**What the mod can do** (each only if phase 0 shows the problem):

| | Fix | Where | Cost |
|---|---|---|---|
| P1 | **Larger DirectInput buffer:** when the game sets `DIPROP_BUFFERSIZE` on the mouse (`SetProperty`, vtable `+0x18`, patched like `GetDeviceState`), ask for at least 1024 events. No events lost at 8000 Hz between two frames (133 at 60 FPS) | `dinput_mouse.inc` | 16 bytes per event inside DirectInput (16 KB), no memory of ours |
| P2 | **Fewer mouse messages:** at most one `WM_MOUSEMOVE` per frame reaches the game while DirectInput owns the mouse (the game takes the cursor from DirectInput, so the messages carry nothing it uses); the rest are removed from the queue, the newest kept, as Godot does | display module (`sbm_display.asi`, it already hooks `user32` calls of every module), the game's `PeekMessageA` | nothing |
| P3 | **Buffered movement merged:** if the game does read movement events, consecutive movement events in one `GetDeviceData` result merged into one (DXWrapper's idea), buttons kept in order | `dinput_mouse.inc` (`di_get_data`) | nothing |
| P4 | If the hook itself is the cost (P2 does not help): nothing in the mod can change how Windows' DirectInput 7 gets its reports short of replacing it with raw input (large, not proposed). Then the README tells players to set the mouse to 1000 Hz for this game | README | none |

The mod should **not** have a polling-rate setting: the rate is set in the mouse's own software. The fixes above work at any rate and are off under `Stock`, so they need no setting of their own (on whenever the mouse hook is in); a `[Debug]` switch to turn them off for troubleshooting.

## 4. Design

### 4.1 Settings

| Setting | Values | Default | Live | Stock |
|---|---|---|---|---|
| `[Interface] MouseSpeed` | 10-800 %, step 10 (Shift: 1) | 100 (as now) | yes | 100 |
| `[Interface] MouseSpeedFollowsScreen` (proposal, U1) | 0 / 1 | 0 | yes | 0 |
| `[Interface] CameraSpeed` (proposal, U3) | 10-800 %, or 0 = follows `MouseSpeed` | 100 | yes | 100 |

The factor is:

```
cursor factor = MouseSpeed / 100
              x (MouseSpeedFollowsScreen ? screen height / 1080 : 1)
camera factor = the same with CameraSpeed instead of MouseSpeed (or the cursor's when it follows)
```

With `MouseSpeedFollowsScreen=1` the cursor at 4K moves twice as far, so a hand movement covers the same share of the screen as at 1080p, and at 1080p nothing changes. That is the "desperately needed" case without the player working out a percentage. Reference 1080p rather than the game's 480: at 480 the 4K factor would be 4.5, too twitchy for most mice.

In the settings menu, Interface page, after `CursorSize`: a "Mouse speed" slider (`SM_SL`, `'%'`), and the others as switch / slider rows if they are kept. All are live (`ls_ints` in `live_settings.inc`, `ls_is_live`), so the slider can be tried with the menu open. The menu's own pointer reads the same cursor, so it speeds up at once too.

### 4.2 Where and how (code)

- **Where:** a small plain-C file `src/mouse_speed.inc` (shared with the harness, like the other features: self-contained and removable). It is called from `di_get_state` in `dinput_mouse.inc` when the call is the game's own read into `EXE_CURSOR` (`hm`), **before** `ui_hud_mouse`, so the HUD mapping, the cursor park, the scroll-bar drag and the settings menu all see the already scaled movement and need no change.
- **Scaling with a carried fraction** (per axis, 1/256 px fixed point; integers only, so the x87 caveat does not apply):

  ```c
  /* ms_scale: movement d counts with factor f (x256), fraction acc (x256) carried */
  static int ms_scale(int d, int f256, int* acc) {
      int t = d * f256 + *acc;          /* in 1/256 px */
      int q = t >= 0 ? t >> 8 : -((-t) >> 8);   /* towards zero */
      *acc = t - q * 256;               /* the rest stays for the next frame */
      return q;
  }
  ```
  For example, at 50 %: 1, 1, 1, 1 counts give 0, 1, 0, 1 px, and nothing is lost over time. The carried fraction is cleared when the direction of movement reverses (so a tiny backwards movement is not swallowed), when the game moves its cursor itself (the same resync test as `ui_hud_mouse`), and when the factor changes.
- **Camera:** with the right button held and `EXE_RDRAG` set, the camera factor is used instead of the cursor's. The game puts its cursor back, so the cursor's fraction is cleared when the drag ends.
- **Edges:** the game clamps to the screen after adding the movement, as today. No change.
- **Off:** factor 1 (all defaults), Stock, or the hook not in (no DirectInput mouse): the call passes through unchanged. Cost: a few dozen bytes of state and a few integer operations per frame. No new memory, no new patch (memory rule).

### 4.3 Ours vs DXWrapper's

DXWrapper has `[dinput8] MouseMovementFactor` (and `...X`/`...Y`, `MouseMovementPadding`). Why we would not use it:

- It needs `[Compatibility] Dinputto8 = 1`: the game's DirectInput 7 redirected to DirectInput 8. That is a large change for one setting, and it is untested in play (crash #4 at quit was seen with DXWrapper's DirectInput 8 wrapper on; KNOWN_CRASHES).
- It turns on `FixHighFrequencyMouse`, which works on **buffered** reports, and the game reads movement with `GetDeviceState`. So it may not affect this game's speed at all, and it does nothing about message floods or the buffer size (P1, P2). `FixHighFrequencyMouse` alone made no felt difference when tried on 2026-12-03 (DXWrapper README), though that was with a mouse whose polling rate was not noted.
- It cannot tell the cursor from the camera, has no fraction carry that we know of, is not live, cannot be a slider in the settings menu (it would be "next start" in `dxwrapper.ini`), is not covered by `Stock`, and would sit outside the `HudMouse` mapping (the order matters: scale, then map).
- It is DXWrapper only: a player without the bundled DXWrapper would have no mouse speed.

GOG's `patch.dll` also has `[Input] MouseMulti` (with `WrapInput`, `MouseCamera` and others; GOG_PATCH_DLL section 2, unexplored; `patch.dll` imports `DirectInputCreateA`). It is probably a multiplier through its own DirectInput wrapper, off unless `%APPDATA%\GOG\SoulBringer\Config.ini` sets it. We would not rely on it (a hidden file, not live, unknown rounding), but phase 0 notes whether it is on, because two multipliers would stack.

## 5. Phases

| Phase | What | Exit check |
|---|---|---|
| 0 | `Log=1` lines (`mouse:`), once a second while the mouse moves: counts read and the largest per frame; which path fills the cursor (DirectInput or `GetCursorPos`); camera drags; other `GetDeviceState` callers on the mouse device; **polling:** `GetDeviceData` calls, events per call, the buffer size the game set (`GetProperty DIPROP_BUFFERSIZE`), overflow returns (`DI_BUFFEROVERFLOW`); `WM_MOUSEMOVE`/`WM_INPUT` messages the game's thread takes per second (display module); the frame time while moving vs still; GOG's `Config.ini` `[Input]` values if the file exists | one session each with the mouse at 1000 Hz and at its highest rate (the user's mouse), main menu and gameplay: which of the problems in section 3 happen |
| 1 | `MouseSpeed` (+ `MouseSpeedFollowsScreen` if U1 yes): `mouse_speed.inc`, the call in `di_get_state`, ini, live, settings-menu row, Stock | in game at 4K: the cursor at 200 % moves twice as far in the main menu, the game and the settings menu; slow movements smooth at 50 % and 200 %; HUD buttons, tooltips, scroll-bar drag and the menu pointer still line up |
| 1b | The polling fixes phase 0 calls for (P1-P3), each with its log line (**not needed**, 8000 Hz runs 2026-12-11) | at the highest polling rate: no overflow lines, clicks never missed, frame time while moving as while still |
| 2 | `CameraSpeed` (U3; **built 2026-12-11**) | camera turns at its own speed |
| 3 | Docs: ini comments, `SETTINGS.txt`, README settings table and troubleshooting ("cursor slow at 4K", "stutter with a 4000-8000 Hz mouse"), CHANGELOG, DEVLOG | replay checks the shipped ini and the settings sheet |

**Tests:**
- **Unit tests** (`tests/mouse/test_mouse_speed.c`, in the replay): `ms_scale` at 50/100/150/200/800 %; no counts lost over 1000 frames of 1 count; sign symmetry; the fraction cleared on reversal and resync; the factor from each setting combination; 100 % exactly unchanged; P3 merging (movement summed, button events kept in order, peeks untouched).
- **Replay:** the harness feeds `GetDeviceState` movements (a new command) and checks `HudMouse` still lands on the HUD buttons at 200 %, the settings menu's knob drag, the scroll-bar drag, and that the camera drag uses the camera factor.
- **Display smoke test** (P2): a flood of `WM_MOUSEMOVE` posted to the test window leaves one per `PeekMessage` round, other messages untouched.
- **Stock:** "stock" lists the new keys as switched off.

## 6. Risks

- **Double scaling** with GOG's `MouseMulti` or DXWrapper's `MouseMovementFactor`, if a player has set either. Phase 0 logs GOG's; README troubleshooting names both.
- **The `GetCursorPos` path** (DirectInput not in use) would ignore the setting. It has never been seen; phase 0 confirms. If it ever happens, the line in the log says so.
- **Camera feel:** if the cursor setting also sped up the camera, turning could become twitchy. Hence the camera factor stays at 100 % unless the player sets it (U3).
- **Large factors** turn every count into a multi-pixel jump. That is the player's choice, noted in the description.
- **P2 dropping a message the game needs:** only `WM_MOUSEMOVE`, only while DirectInput owns the mouse (exclusive gameplay and menus), the newest always kept; never in the launcher or the videos. Phase 0 shows whether the game reads anything from them.
- **P1 refused:** a driver may refuse a large buffer; then the game's own size is set again and logged.

## 7. Decisions for the user

- **U1:** offer `MouseSpeedFollowsScreen` (the speed scaled by screen height / 1080), or only the plain percentage? If offered, should it be on by default? Proposed: offered, default off (Stock-like behaviour until the player chooses), and the README tells 4K players to switch it on or use 200 %.
- **U2:** the polling fixes on by default once phase 0 shows they are needed, with only a `[Debug]` switch (no player setting)? Proposed: yes.
- **U3:** a separate `CameraSpeed`, or the camera following `MouseSpeed`? Proposed: separate, default 100 (unchanged).
- **U4:** the slider's range: 10-800 %, or narrower (25-400 %)? Proposed 10-800.
- **U5:** phase 0 needs one run with the mouse at its highest polling rate and one at 1000 Hz. Which mouse and rates can you test?
