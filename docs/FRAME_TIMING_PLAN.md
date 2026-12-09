# Frame timing: how the game steps time, and higher frame rates

Plan (2026-12-08, user's request: how does the game pace frames and time, and can game speed be decoupled from the frame rate so it can run above 60 FPS?). Addresses are for `SoulbringeVCnoeax.exe` (GOG/Steam). Related: ROADMAP 0.3 "Frame rate", `docs/GOG_PATCH_DLL.md` section 6 (`FrameLength`, not active on the test PC).

## 0. Status (paused 2026-12-09, user)

Work paused on branch `frame-timing`, committed and pushed (`3ed7d83`, 2026-12-09), not merged into `main`. Where it stands:

- **Built:** phase 0a/0b logging (`[Debug] TimingLog`, `TimingWatch`; glow-sprite and particle lines; sections 3a, 3b) and phase 1 as the test switch **`[Debug] TickCap`** (`src/tick_cap.inc`; default 0, not in the shipped ini, Stock off): N game ticks a second at any frame rate (whole 1/N s slots of real time per frame, 0..4, remainder kept).
- **Works:** `TickCap=60` at 120 FPS gives the tick-stepped systems the 60 FPS pace (cursor animation, light pulsing, timers; session 26124); movement, the AI and frame pacing were already on real time. **`TickCap=33`** (the timer's 30 ms design rate) **rejected**: the game felt slow and sluggish (session 18100). 60 ticks a second is the reference.
- **Not fixed (phase 2):** (1) **in-game cutscenes** run a bit faster than intended and break at 120 FPS (Raal outside Andrus' house, `MeetNFRaal` in `data\script\nforest.s`), with `TickCap` at 60 and at 33: not the tick rate; something in them steps per frame (suspects: the motion-capture animations behind `Capture`/`UUComplete`); open questions to the user: what exactly breaks, and does the scene look right at 60 FPS? (2) the glowing orbs re-steer every frame (particle update `0x4755A0`, velocity changes 2.1x at 120); (3) the wave `0x6B83D0` and the per-frame random chances (`0x4769E9`, `0x476CCE`); (4) the mouse camera's speed source is unknown.
- **Test folder** (left as at the pause): `D3d7Lib.dll` SHA-1 `d02b278d51db` (all three places), `SoulbringerModern.ini` `TimingLog=1`, `TimingWatch=` (empty), `TickCap=60`; `dxwrapper.ini` `LimitPerFrameFPS = 120`, `EnableVSync = 0` (the shipped values are 60 and 1: set them back for normal play).
- **Also fixed on this branch:** a launcher crash at start with `Log=1` (KNOWN_CRASHES #5; build `b2750d2f1d28` on).
- **Next when resumed:** the user's answers to the two cutscene questions; then find the per-frame stepping in cutscenes (a 60 vs 120 run of the scene with the log, then the animation playback code), then the orbs and the wave (T3).

## 1. Findings (static read, 2026-12-08)

### 1.1 The main loop: one pass per frame, no fixed-step loop

The frame function around `0x5EDC00`-`0x5F00C3` runs every system **once per frame**, each timed with `rdtsc` under a name (the game's own profiler: names at `0x3697xxx`, totals at `0x708BE8 + 8 x n`). Order: `Script`, `Input`, `Sfx`, `Junk0`, `Mouse`, `Lights`, `Camera`, `View`, `Doors`, **frame timer** (`call 0x589DE0` at `0x5EE4EB`), `AI`, `Sfx`, `Clearing`, `IObjs`, `Effects`, `Say`, `StartFrame`, `DrawEffects`, `Junk1`, `Sort`, `AdPannel`, `fontnmouse`, `profile`, `EndScene`, `Polys`.

There is **no inner loop of fixed simulation steps**: the game is a variable-timestep engine. Each system scales its step by one of the time values below, or by nothing (a fixed amount per frame).

### 1.2 The frame timer `0x589DE0`

- Clock: **`GetTickCount`** (`0x589E21`; last value `0x203FEF0`). Its resolution is about 15.6 ms, so above ~64 FPS a frame measures 0 or 15-16 ms.
- `elapsed` = now - last (ms). Outputs, every frame:
  1. **`0x355912C`, integer ticks** = `elapsed / 30`, clamped to **1..4**. **At least 1 per frame**, so anything stepped by it advances once per frame above 33 FPS: 30 ticks/s at 30 FPS, 60 at 60, 120 at 120. **98 uses**, many in the `0x42xxxx`-`0x44xxxx` range (menu/UI code, which also sets it temporarily, e.g. `0x4C62A7`: saved, set to 10, restored), some in game code (`0x478520`, `0x53EFA4`, `0x5EFB87`: `0x213CB30 += ticks`, a counter).
  2. **`0x6B80D0`, a smoothed frame factor** (double, in units of 30 ms): `0.9375 x old + 0.0625 x elapsed/30`; 1.0 at 33 FPS, ~0.53 at 60. **378 uses**, the usual pattern `pos += speed x factor` (`0x4DFE74`, `0x572E55`, `0x43A9C7`): **time-based**, so these already follow real time at any rate (smoothed over ~16 frames).
  3. **`0x6B83C8` FPS** = 1000 / elapsed, at least 10; **AI time step** `0x708BC0` = 1/FPS s (at most 0.1 s), passed as `1.5 x dt` to the AI update (`ai->vtable[0x10]` at `0x589FF2`, the call GOG's `SkipAiFix2` wraps); game clock `0x709BF0 += 1.5 x dt`. **Time-based.**
  4. **`0x21F9BEC`**, a frame counter 0, 1, 2, 0 ... (something every third frame: per-frame).
- A second mode when `[0x34FA720] & 4` (set at `0x49B577`, `0x4DD3F3`, `0x58C587`): ticks fixed at 3 (`0x6B85F8`) and a busy-wait until 70 ms (`0x6B85F4`) have passed: a fixed 14 FPS mode, presumably for recording or a demo; not normal play.
- The game does **not** cap the frame rate itself in normal play (no wait in this function; the 60 FPS cap is DXWrapper's, `LimitPerFrameFPS=60`).

### 1.3 Other clocks

`GetTickCount` is called at 82 places and `timeGetTime` at 57 (clusters at `0x424C6B`-`0x45FDDE`, menu/UI; `0x58AE83`-`0x5987E0`; `0x617xxx`-`0x62Cxxx`; `0x69xxxx`). Code using its own clock difference is time-based like the factor; not yet sorted one by one.

### 1.4 What this means

- Most motion (378 factor uses) and the AI are **already time-based**. They should keep the right speed above 60 FPS, apart from the clock's 15.6 ms steps (uneven per frame, right on average).
- The likely causes of "too fast above 60 FPS" are:
  - **(a)** everything stepped by the integer ticks (at least one per frame);
  - **(b)** everything stepped by a fixed amount per frame (no time value at all, e.g. the every-third-frame counter);
  - **(c)** the 15.6 ms clock resolution (frames measuring 0 ms get ticks = 1 anyway, which feeds (a)).
- The ticks already run "too fast" between 30 and 60 FPS (twice as many at 60 as at 30). So either the tick users are things nobody notices (menus, small effects), or the game was tuned at 60. **Which systems actually speed up is not known yet; that needs a measured run (phase 0).**

### 1.5 Who uses the ticks and the FPS (read 2026-12-08, after the 30/60 runs)

Method: a call graph of the exe (4637 functions found from `call` targets and function starts; calls through pointers are missing) walked upwards from each of the 41 functions with tick uses to the main loop's sections (1.1).

- **Menus (about half the uses):** 15 functions at `0x424CA0`-`0x4493D0` (4 uses each, the same pattern: a menu screen's animation step) are reached only through the loop's last section (menu handling). Several screens save the ticks and the factor, set ticks to a fixed value (e.g. 10 at `0x4C62A7`, also `0x497EF8`, `0x590605`) and restore them after.
- **Gameplay, all of the form `value += rate x ticks` or a loop `for i < ticks`:**
  - light pulsing: one table `0x213CB6E` (30 lights, `+ 2 x ticks x rate`, capped at 100), the same code four times (`0x4DABC0` from the `Lights` section, `0x4AE8B0`, `0x4AF463`, `0x4BDD60`);
  - per-object timers and effects: `0x53FC58` (`Clearing`, object `+0xB8`), `0x53EF7C` (`Say`/`Sort`), `0x423F50` (`AI` section, `0x200D3F8`), `0x5D8DEC` (`View`, `+0xA2C`), `0x454C48` (`Script`), a 0x54-byte table at `0x3540578` (`0x478ED8`, `0x479BFA`, `0x47A0E0`), loops over ticks at `0x46781B` and `0x47A0EC`;
  - a counter `0x213CB30 += ticks` (`0x5EFB87`, the main loop).
- **No division by the ticks** anywhere (a 0 would be safe: the multiplications give 0 and the loops run 0 times).
- **The FPS value `0x6B83C8`:** quality decisions (`0x52E95C`, `0x533727`: only when FPS >= 20; `0x55FED4`: >= 10), a smoothed FPS (`0x5EDCED`, `0x34EA0E4`), the FPS text (`0x589681`), the AI step (1.2); set to 20 at a load (`0x67C8A4`, with the timer's reset flag `0x203FEF4`). Higher FPS passes these tests; harmless.
- **The mod-3 counter `0x21F9BEC`:** one reader, `0x515D88` (copied into `0x2A9888C` for a draw).

**What the user saw (30 vs 60 FPS, 2026-12-08):** nothing different apart from smoothness; animations looked like half of 60 FPS, not slower. So the visible motion is time-based, and the tick-stepped things (light pulsing, small timers, menu animations) are subtle enough not to stand out between 30 and 60, though they run 2x faster at 60.

**Unscaled per-frame steps** (no time value at all) cannot be found by searching for a variable; they show only by comparing frame rates. None was seen between 30 and 60 FPS.

## 2. Can speed be decoupled from the frame rate?

Yes, partly, from inside the game (our renderer proxy or the early `.asi`). It cannot be done by interpolation: the renderer only gets finished screen-space vertices, so there is nothing to interpolate between two game states. The routes, smallest first:

| # | Change | Effect | Effort |
|---|---|---|---|
| T1 | Frame timer on `QueryPerformanceCounter` (or `timeGetTime` with `timeBeginPeriod(1)`) instead of `GetTickCount`: patch the three calls at `0x589E0F`/`0x589E21`/`0x589E70` | exact frame times above 64 FPS; the factor and the AI step become even per frame | S |
| T2 | Ticks with a carried remainder: `ticks = (elapsed + carry) / 30`, 0 allowed, carry kept (replacing the 1..4 clamp in `0x589DE0`) | tick-stepped systems at their 30 ms design speed at any frame rate; they move in 30 ms steps, so they look like 33 FPS while the rest is smoother; **changes 60 FPS too** (those systems 1.8x slower than players know) | S-M (no division by ticks, 1.5); **tried 2026-12-09 as `TickCap=33`: rejected, sluggish** |
| **T2b** (built 2026-12-09 as `[Debug] TickCap`, section 3b) | **Ticks at 60 a second:** a frame gets as many ticks as whole 16.7 ms slots of real time it has (0..4, remainder kept); at 60 FPS the same as the game | every frame rate looks like 60 FPS does today for the tick-stepped systems; nothing changes at 60 or below | S |
| T3 | Per-frame systems found in phase 0: scale each by the real frame time, or run it only every Nth frame | those systems at real speed | M per system |
| T4 | Fractional ticks (a float where the 98 uses read `fildl 0x355912C`) | tick systems smooth too | L |

A whole-game fixed-step loop (simulation at 60, drawing faster) would need the simulation and drawing separated in the exe, which they are not (1.1): not planned.

## 3. Phases (proposed; build only when the user says so)

| Phase | What | Exit check |
|---|---|---|
| 0a | `[Debug] TimingLog` (ships 0): once a second, the frame timer's outputs (elapsed min/avg/max, ticks, factor, FPS, AI dt) | **built 2026-12-08** (`src/timing_log.inc`, section 3a); lines in a 60 FPS session: to come |
| 0b | User's test: DXWrapper `LimitPerFrameFPS` at 30, 60, 120 (and 0 = uncapped, if v-sync allows), same save: walk a known distance, open a door, a conversation, a fight, menus; note what is faster or slower than at 60 | a list of systems that speed up, matched to code |
| 1 | T1 + T2 behind `[Debug]` test switches | phase 0b's list at 120 FPS runs as at 60; **T2b built and checked (`TickCap=60`); T1 not built (QueryPerformanceCounter is used by the cap itself); T2 rejected** |
| 2 | **(next)** T3 for what is left (cutscenes, orbs, wave, random chances; section 0); a `[Fixes]` setting (Stock off) and DXWrapper's cap raised in the shipped `dxwrapper.ini` only when everything passes | a play test at 120/144 FPS |

**Risks:** the game was played at 30-60 FPS for 25 years; values tuned per frame may be anywhere (scripts, effects, sound timing); the `ai.dll` crash (KNOWN_CRASHES #1) could react to different time steps; higher rates cost CPU on one core (`SingleProcAffinity=1`).

**Proposed next (2026-12-08):** (1) a 120 FPS run with the timing log and no fix (`LimitPerFrameFPS = 120`, v-sync off): the log shows ticks at about 3.6 s per second, and the user notes what looks too fast compared with 60 (tick-stepped or unscaled); (2) phase 1 as T1 + T2b behind a `[Debug]` test switch, the same run again.

## 3a. Phase 0a: the timing log (built 2026-12-08)

`[Debug] TimingLog=1` with `Log=1` (`src/timing_log.inc`, called at EndFrame; read only). At the first frame it checks the timer's code (`0x589E21` call `[GetTickCount]`, `0x589EBD` the tick store, `0x589F1E` the factor store, `0x58A007` the AI clock store); anything else gives one `timing log: ... not as expected` line and nothing more. Then once a second of real time (`QueryPerformanceCounter`):

```
timing: <real s> s real, <n> frames (<fps> fps), frame ms min/avg/max a/b/c; timer ran <r>; game clock ms min/max x/y, 0 ms <z>;
        ticks <sum> (<min>..<max>) = <sum x 0.03> s; factor time <sum of factor x 0.03> s; AI clock <gain / 1.5> s; game fps <f>
```

- `timer ran`: frames in which the timer's mod-3 counter `0x21F9BEC` moved (fewer than `frames` = screens where the timer does not run, e.g. menus);
- `game clock`: the game's `GetTickCount` steps between frames, and how many were 0 ms;
- `ticks ... = s`: game time for tick-stepped systems (1.000 s = right; 1.8 s at 60 FPS would mean twice too fast);
- `factor time` and `AI clock`: game time for factor-scaled motion and for the AI (both should be about the real seconds);
- a `timing: the game's fixed 70 ms mode ... on/off` line when `[0x34FA720] & 4` changes.

The game's own profiler (`rdtsc` sections, 1.1) is not logged yet: its table's reset is not read.

**First run, 60 FPS cap, v-sync off (session 26848, 2026-12-08 23:35-23:39, 261 lines):** the check passed (`timing log: on`). In the 199 seconds of play where the timer ran every frame: **ticks 1.82 s of game time per real second** (61 ticks a second, always 1 per frame), **factor time 1.01 s, AI clock 1.01 s**. So at 60 FPS everything stepped by the integer ticks runs **1.8 times** its 30 ms design, while factor-scaled motion and the AI follow real time, as read in section 1. The game's clock stepped 16-18 ms, never 0 ms. In menus (inventory and character screens, 38 seconds) the timer ran in only part of the frames, and not at all in 24 seconds (main menu, loading); game time stands still there, as expected. One line after a load showed the AI clock jumping (963 s): the clock is set at load.

**Second run, 30 FPS cap, v-sync off (session 3588, 2026-12-08 23:42-23:51, 591 lines):** in the 563 play seconds 30.5 frames a second (33.3 ms average), **ticks 0.92 s per real second** (30-31 ticks, 1-2 per frame), **factor time 1.02 s, AI clock 1.03 s**; game clock 3-64 ms, never 0. So between 30 and 60 FPS the tick-stepped systems run **2.0 times faster** (0.92 -> 1.82 s per second) while factor-scaled motion and the AI stay on real time. 30 FPS is close to the ticks' 30 ms design.

**Third run, 120 FPS cap, v-sync off, no fix (session 2648, 2026-12-08 23:58 - 12-09 00:09, 641 lines):** in the 586 play seconds 120.6 frames a second (8.34 ms average, 116-121), **ticks 3.62 s per real second** (1 a frame), **factor time 1.005 s (0.994-1.028), AI clock 1.008 s (0.999-1.010)**. The game's clock stepped **1-31 ms and never 0** (so `GetTickCount` ran at 1 ms resolution in this setup, not 15.6 ms; T1 matters less than expected). So at 120 FPS the tick-stepped systems run 2x their 60 FPS speed (4x their 30 ms design), and everything on the factor and the AI clock stays on real time.

| Cap | Frames/s | Ticks: game s per real s | Factor time | AI clock |
|---|---|---|---|---|
| 30 | 30.5 | 0.92 | 1.02 | 1.03 |
| 60 | 60.0 | 1.82 | 1.01 | 1.01 |
| 120 | 120.6 | 3.62 | 1.005 | 1.008 |

**What the user saw at 120 FPS (2026-12-09):** camera movement faster and more responsive; **the mouse cursor's animation far too fast**; character movement in the world about the same, smoother; loading much faster.

- **Cursor animation: tick-stepped (found 2026-12-09).** The cursor is drawn by `0x631720` (called through pointers from `0x6306FE`/`0x6352DE`): a 32 x 32 sprite at the cursor (`0x3559114` + offset `0x6B84F4`) with its frame from the table `0x213AF08` (36 bytes an entry) at index `0x213CB30`. That index grows **by the tick count** every frame (`0x6317C6`, `0x631829`) and wraps in 16 frames from the animation's start `0x213CB38`; with no mouse button held it stops at its rest frame (index a multiple of 16, unless `0x213CB34`). One animation frame a tick: about 33 a second by design, 60 at 60 FPS, 120 at 120 FPS. **T2b fixes it** (at most 60 ticks a second). (`0x6B8144`, lowered by 1/32 per sprite, is only the sprites' depth.)
- **Another tick-stepped effect:** `0x53EF7C` (14 callers): three phases `0x2182798..A0 += ticks x rate`, their sines into `0x218278C..94`: a sway/wobble, reset when its object changes.
- **Mouse movement:** `0x6307F0` (main loop) reads DirectInput into `0x3559114` and keeps each frame's movement in `0x3575F34`/`0x3575F38`; only menu code (`0x424E3F`-`0x4531BB`) reads that movement. `0x4A94D0` (main loop) is a panel/button system with per-element countdowns lowered by 1 each frame (`0x4A974B`, unscaled).
- **Camera:** the `Camera` section only calls `0x510110` (view rectangle from the screen size, no time value). The `View` section's code (`0x48C4C0`, `0x482EC4`) steps its values by the factor (`+= rate x factor`), i.e. on real time, and so does the `Mouse` section's `0x5438D0`. "Faster and more responsive" may be lower input delay (twice the frames), or a camera step not found yet. The user moved the camera **with the mouse**; the gameplay camera's mouse code is not found statically (no gameplay reader of the per-frame mouse movement; none of the cursor readers in gameplay uses the factor). Test: with T2b on at 120 FPS, a camera that still turns faster than at 60 is stepped per frame (then trace it at run time), one that feels the same was tick-stepped, one that only feels more responsive is the lower delay.
- **Character movement:** time-based, as read (factor).
- **Loading:** the game loads a little per frame, so more frames load faster; a benefit, nothing to fix.

**Unscaled per-frame steps (static scan, 2026-12-09):** every function with no time value at all (none of ticks, factor, FPS, AI step, clocks, `GetTickCount`, `timeGetTime`) was searched for a global stepped by a constant (`fld const; fadd global; fst global`, or `inc`/`add $c` on a global). Floats: only **`0x6B83D0`**: `+= 0.0981644` rad a call, wrapped at 6.2825196, at `0x50AB97` in `0x50AA5E` (called through a pointer), the phase of a sine over a grid of tiles (`0x35376EC..F8` the grid's bounds, `0x2BB3F74` a signed byte per 0x38-byte cell, clamped to -100): a moving light/shade or water pattern, **its speed tied to the frame rate** (0.94 cycles/s at 60, 1.9 at 120); the tick cap would not change it. (`0x3575F64/68` from the same scan are screen scales set at `0x4A98D8`/`0x58CAA0`, not steps.) Integers: 47 globals, mostly counters (allocations, lists, pools); they cannot be sorted by reading. Also per frame and unscaled: the panel countdowns at `0x4A974B` (`0x4A94D0`, the main loop). **Reading cannot list them all**, so the timing log measures (3b).

### 3b. Timing log extended (built 2026-12-09)

Same switch (`[Debug] TimingLog`, with `Log=1`), `src/timing_log.inc`:
- the `timing:` line adds `frames by ticks 1:a 2:b 3:c 4:d other:e, clamped n; jitter ms j`: how many frames got 1-4 ticks, how many frames the 1..4 clamp cut short (game clock >= 150 ms: game time lost), and the average change of the real frame time from one frame to the next (smoothness; stutter shows here, not in the average);
- a `timing watch:` line each second: `mouse in X/Y` (the movement DirectInput reported to the game, summed as absolute values; relative or absolute axes as `0x213CB3C` says), `cursor moved` (the game cursor's on-screen movement), `menu frames m of n` (our menu/gameplay decision), then each watch: its summed change in the second and the frames it changed in:
  - `cursor` `0x213CB30` (animation steps, wraps at 16),
  - `wave` `0x6B83D0` (radians, wraps at 6.2825196),
  - `sway` `0x2182798` (phase units; a reset to 0 is not counted),
  - **`[Debug] TimingWatch`** (developer, shipped empty): up to 8 more, `<hex address>:<f|d|i|w|b>[:<wrap>]`, comma separated, e.g. `TimingWatch=6B83D0:f:6.2825196, 3537644:f`; each checked readable once and named by its address. A value found later (the camera's angle) is measured without a new build.
- At the start, one `timing watch: <name> = <address> <type>` line per watch (or "not readable: left out").

**First run with it, 120 FPS (session 24752, 2026-12-09 00:27, v-sync off):** 444 full gameplay seconds: 120.5 frames/s, ticks 3.62 s per second, factor 1.005, **frames by ticks all 1, clamped 0, jitter 0.07 ms median (0.11 mean, 1.26 max)**; cursor animation 98.5 steps a second while it animated (173 s; up to 121 = one a frame); wave and sway never ran in that area. The cursor's sum dips below 0 in some seconds (down to -64): the animation's start `0x213CB38` changes with the cursor's kind, so its jumps are not 16-wraps; read the cursor by its changed frames, not its sum.

**The user's glowing orbs (screenshot `SBM_24752_001.bmp`, capture 23):** the small floating lights (a purple and a green one) are 20-26 px sprites in bucket 1, material `0x47`, drawn by the AddTri at `0x42C76B` in **`0x42C730`**, a shared glow-sprite draw with 12 callers (`0x42C460`, `0x4DF69C`, `0x561AA4`, `0x56216C`, `0x56290C`, `0x4DD42E`, `0x52C88E`, `0x455570`, `0x56A3EE`, `0x56C5CE`, `0x5D84CC`, `0x4DEB5C`); the draw takes no time value, the motion comes from its caller (through pointers, not reachable by the call graph). Logged since build `d6ed22b58f82`: `timing sprites:` (per second: frames with glow sprites, sprites drawn and matched frame to frame, on-screen movement px, size change px, texture-frame changes) and `timing sprite callers:` (once per distinct chain: material and the call sites found on the game's stack above the draw).

**Second run with it, 120 FPS (session 2332, 2026-12-09 00:40):** 184 gameplay seconds, 120.2 frames/s, jitter 0.069 ms median. **Who draws the orbs** (`timing sprite callers:`): material `0x47` always `0x42C76B < 0x5D8619 < 0x47C6D9` (the next addresses vary: stale stack values), i.e. `0x5D84CC` (glow sprite with its halo; `0x2B90CD8` in it is a scale set once at `0x67CDF5`, not a clock) called from `0x47C4F8` (an effect object's draw), which is called from the View step's `0x483034` and from `0x471E93`/`0x476A6B`/`0x476D4C`, inside the code of the effect table at `0x3540578` (0x54 bytes an entry, 22 functions `0x476DA4`-`0x47BDBC`), whose updates are **tick-stepped** (`0x478ED8`: `+0x08 += ticks x rate`, `0x479BFA`: `+0x14 += ticks x rate`, `0x47A0D4`: a loop over the ticks). So the orbs are most likely tick-stepped, and the tick cap would fix them; the 60 FPS run checks it. Materials `0x59` and `0x44` come through the same `0x5D8619` from other callers (`0x56D8C0`, `0x469064`). Measured while standing still (76 s with glow sprites in every frame and no mouse input): 48 sprites a frame, but that was the log's limit, and all materials summed: per sprite 217 px/s of movement, 10.9 px/s of size change, 12.1 texture changes/s. **Build `ef98947526a5`:** limit 128 a frame (noted when reached), the line split by material (`mat 47: drawn, matched, moved, size, uv changes`).

**Third pair, build `ef98947526a5`, standing still near the orbs (sessions 25204 at 120 FPS, 12520 at 60 FPS, 2026-12-09 00:46/00:49):**

| | 120 FPS | 60 FPS | ratio |
|---|---|---|---|
| ticks, game s per real s | 3.62 | 1.82 | 1.99 |
| factor time / jitter median ms | 1.006 / 0.067 | 1.012 / 0.048 | |
| cursor animation, frames it changed per s | 81 | 39.5 | **2.05** |
| orbs (mat 47, 8 sprites a frame): movement px/s per sprite | 261 | 346 | 0.75 |
| orbs: size change px/s / texture changes per s | 13.4 / 13.8 | 10.8 / 8.5 | 1.24 / 1.62 |
| mat 44 (about 120 a frame, the 128 limit hit) movement / texture changes | 148 / 10.4 | 133 / 10.0 | |

The cursor is confirmed tick-stepped (2x). **The on-screen orb numbers are not conclusive:** movement did not double. Matching a sprite with the nearest one of the last frame confuses an orb's glow with its halo (`0x5D84CC` draws both at one centre) and swaps neighbours when they move more per frame (at 60 FPS), and mat 44 fills the 128 limit. **Read directly instead:** the effect table's entries start at `0x3540560` (0x54 bytes; `+0x00` an int position, `+0x18` an angle turned by `ticks x rate` at `0x478ED8`/`0x47A0D4` and fed through sine and cosine: the orbs circle). Test folder `TimingWatch` = the angles of entries 0-7 (`0x3540578 + 0x54 x i`, floats; backup `SoulbringerModern.ini.bak-2026-12-09-orbwatch`): a tick-stepped angle turns twice as far per second at 120.

**Fourth pair, the effect table's angles watched (sessions 14068 at 60 FPS, 23684 at 120 FPS, 2026-12-09 00:52/00:54):** none of the eight angles changed: the orbs are not in that table. **The orbs are particles (read again, 2026-12-09):** the chain's next return address `0x4DF054` is the main loop's particle pass `0x4DEF90` (called directly by the loop), which walks the **particle pool `0x2A988BC`** (0x64 bytes an entry, count `0x21F8188`) and calls each particle's draw function at `+0x4C` (`call [ebx+0x2A98908]` at `0x4DF04E`, the particle passed as its argument); for the orbs that draw is `0x47C4F8` (glow and halo through `0x5D84CC`). The particles' update functions (`+0x50`/`+0x54`/`+0x5C`) are called once a frame from `0x4DFC10` (reached from `0x4DD42E`, the `IObjs` step); their movement, `0x47D8C4`, subtracts velocity (`+0x0C..+0x14`) x the frame factor from the position (`+0x00..+0x08`): **real time**. Emitters (`0x475EB4`, `0x47167C`) start particles with a chance scaled by the factor (`0x476B60`, real time) but also draw a glow when `rand() x 1000 / 32768` is 0 (`0x4769E9`, `0x476CCE`: **a fixed chance per frame**), and `0x47167C` rewrites `+0x24/+0x28/+0x2C` from `rand()` on each call (jitter at the frame rate). Which of these is what looks fast is measured directly: build **`8ee15e41e49d`** follows up to 16 drawn particles a second through the pool (the particle is the argument right above `0x4DF054` on the stack) and logs `timing particle:` once per kind (material and its four functions) and `timing particles:` per material each second (for each of the 25 dwords: changes per particle and the summed |change| read as a float). A field that changes twice as much at 120 FPS is stepped per frame. Test folder `TimingWatch` emptied again.

**Fifth pair, the particles followed (sessions 14928 at 120 FPS, 26460 at 60 FPS, 2026-12-09 01:01/01:04), build `8ee15e41e49d`:** three kinds: material `0x47` (the orbs: draw `0x47C5F0`, updates `+0x50 0x468F50`, `+0x54 0x4755A0`, `+0x5C 0x468F40`), `0x44` (`0x5678F0`, `0x4F8610`, `0x5686E0`), `0x59`. Per orb per second (median, 60 -> 120 FPS): position `+0x00/+0x04` 1095/1113 -> 1199/1191 (about the same: **real time**), height `+0x08` 159 -> 108, **velocity `+0x0C/+0x10` 3038/3120 -> 6476/6689 (2.1x: re-steered every frame, unscaled)**, `+0x38` 8.6 -> 13.6 (1.6x), changes of the position 28 -> 43 a second. So the orbs travel at the same speed but turn twice as often and twice as hard at 120 FPS: the frantic look. The steering is in their update `0x4755A0` (a long function reading the tile grid `0x3559124/28`; it integrates the height by the factor at `0x4755D2`, but the velocity changes it makes are per call). **Not fixed by the tick cap** (phase 2: the update called at 60 Hz, or its velocity changes scaled). Mat `0x44`: position 133/99/164 -> 77/95/165 (real time).

**Phase 1 built (2026-12-09): `[Debug] TickCap`** (`src/tick_cap.inc`, test switch, default 0, Stock off): the timer's last store of the ticks, `0x589F08 A3 2C 91 55 03 mov [0x355912C], eax`, becomes a call to `tcap_thunk` (registers and flags kept; `tcap_ticks` uses integers only, the x87 stack holds two values there), which gives the game's own ticks only when our QueryPerformanceCounter credit holds one tick's time (1 s / TickCap; credit capped at two ticks), else 0. At 60 FPS or below with `TickCap=60` every frame keeps its ticks; at 120 every other frame gets 0. Byte-checked, our own copy re-pointed, put back at unload; `tick cap:` lines at start and unload (frames, frames given 0). Build `4f88721ceb5e`, replay ALL PASSED; test folder `TickCap=60` (backup `SoulbringerModern.ini.bak-2026-12-09-tickcap`), `LimitPerFrameFPS = 120`. Check: the `timing:` line's ticks about 1.8 s a second and "frames by ticks 1:60 other:60" at 120 FPS; the cursor's changed frames about 40 a second.

**Tick cap checked in game (session 26124, 2026-12-09 01:17, 120 FPS, `TickCap=60`, build `b2750d2f1d28`):** ticks 1.80-1.83 s a second (uncapped 120: 3.63; 60 FPS: 1.83), every second "frames by ticks 1:60 other:60", none clamped; factor and AI clock 1.00 s a second as before; frame pacing even (jitter 0.04-0.15 ms). The cursor animation, in seconds it runs throughout, advances 60/61 steps a second (60 FPS: 61; uncapped 120: 120/121): **the same as at 60 FPS**. Left for phase 2: the per-frame steps (orb steering `0x4755A0`, the wave `0x50AB97`, the per-frame random chances).

**The cutscene (user, session 22972, 120 FPS, `TickCap=60`): the hooded man outside Andrus' house runs faster than intended and breaks.** It is Raal's vignette `MeetNFRaal` (`data\script\nforest.s`): `Wait <ms>`, motion-capture animations (`Capture`, `UUComplete`), speech (`Say`, `UUSay`), `campan` at `setcammoveconstant 10`. During it every clock was as at 60 FPS (60 ticks, factor and AI 1.00). Read: `Wait` (`0x5EC389`) runs frames until the AI clock `0x709BF0` passes start + ms (real time); the constant camera move (`0x454480`) is velocity x factor x `0x6B811C` (real time); the normal camera easing (`0x454380`, `0x454690`, `0x454750`) is **ticks x the fraction `0x6B812C`** (default 0.1): tick-stepped. **The design rate:** the timer divides by 30 ms, so the game is built for one tick per 30 ms, about 33 a second; it only gives that at about 33 FPS, because every frame gets at least one tick. At 60 FPS (and with `TickCap=60`) the tick-stepped parts run 1.8x their design speed against the real-time ones (waits, speech, walking): the cutscene's parts drift apart. **`TickCap` changed (build `d02b278d51db`):** a frame now gets as many ticks as whole slots of real time it has (0..4, the rest kept), so the rate is exact at any frame rate; `TickCap=33` = the design's 30 ms slot (special-cased; other values 1 s / N); the fixed-step mode is left to the game. Test folder `TickCap=33` (backup `.bak-2026-12-09-tickcap33`). Check: the Raal cutscene at 120 FPS, tick seconds about 1.0 a second in the `timing:` lines.

**`TickCap=33` rejected (user, session 18100, 120 FPS):** the cap gave 33-34 ticks a second as designed, but the game felt slow and sluggish and Raal's cutscene was still broken. So 60 ticks a second (the 60 FPS pace players know, also GOG's 62.5 FPS cap) is the reference, and the cutscene's problem is not the tick rate: something in it steps per frame. Test folder back to `TickCap=60`.

**How the runs are read:** per real second, at 60 and 120 FPS with the same play: a watch whose change per second doubles at 120 is stepped per frame or per tick (the tick sum tells which); one that stays the same is time-based. With the tick cap on, tick-stepped watches must match 60 FPS; per-frame ones (the wave) will not. The mouse numbers give camera tests a measure of input: camera change / mouse input should be the same at both rates.

**Phase 0b (the user's test):** the same save at DXWrapper `LimitPerFrameFPS` 30, 60 and 120 (`EnableVSync = 0` for more than the monitor's refresh rate), a minute each of walking a known stretch, a door, a conversation, a fight and a menu; note what looks faster or slower than at 60. The log lines show which time values run ahead of real time.

## 4. User's decisions

- 2026-12-04: uncapped frame rate interesting but too big then (ROADMAP 0.3).
- 2026-12-08: look into the game's timing (this document); branch `frame-timing`; build phase 0a (done the same day).
- 2026-12-09: v-sync off for the 120 FPS runs; the log extended to be more accurate ("be extra thorough"); phase 1 built after the runs; cursor animations at 120 with `TickCap=60` "felt fine"; `TickCap=33` rejected (slow, sluggish); the cutscenes matter most; work paused, docs updated.
