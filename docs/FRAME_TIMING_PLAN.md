# Frame timing: how the game steps time, and higher frame rates

Plan (2026-12-08, user's request: how does the game pace frames and time, and can game speed be decoupled from the frame rate so it can run above 60 FPS?). **Static read only; nothing built.** Addresses are for `SoulbringeVCnoeax.exe` (GOG/Steam). Related: ROADMAP 0.3 "Frame rate", `docs/GOG_PATCH_DLL.md` section 6 (`FrameLength`, not active on the test PC).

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

## 2. Can speed be decoupled from the frame rate?

Yes, partly, from inside the game (our renderer proxy or the early `.asi`). It cannot be done by interpolation: the renderer only gets finished screen-space vertices, so there is nothing to interpolate between two game states. The routes, smallest first:

| # | Change | Effect | Effort |
|---|---|---|---|
| T1 | Frame timer on `QueryPerformanceCounter` (or `timeGetTime` with `timeBeginPeriod(1)`) instead of `GetTickCount`: patch the three calls at `0x589E0F`/`0x589E21`/`0x589E70` | exact frame times above 64 FPS; the factor and the AI step become even per frame | S |
| T2 | Ticks with a carried remainder: `ticks = (elapsed + carry) / 30`, 0 allowed, carry kept (replacing the 1..4 clamp in `0x589DE0`) | tick-stepped systems at real speed at any frame rate; they move in 30 ms steps, so they look like 33 FPS while the rest is smoother | S-M (risk: code that assumes ticks >= 1, e.g. divides by it; check the 98 uses) |
| T3 | Per-frame systems found in phase 0: scale each by the real frame time, or run it only every Nth frame | those systems at real speed | M per system |
| T4 | Fractional ticks (a float where the 98 uses read `fildl 0x355912C`) | tick systems smooth too | L |

A whole-game fixed-step loop (simulation at 60, drawing faster) would need the simulation and drawing separated in the exe, which they are not (1.1): not planned.

## 3. Phases (proposed; build only when the user says so)

| Phase | What | Exit check |
|---|---|---|
| 0a | `[Debug] TimingLog` (ships 0): once a second, the frame timer's outputs (elapsed min/avg/max, ticks, factor, FPS, AI dt) and the game's own profiler totals | lines in a 60 FPS session |
| 0b | User's test: DXWrapper `LimitPerFrameFPS` at 30, 60, 120 (and 0 = uncapped, if v-sync allows), same save: walk a known distance, open a door, a conversation, a fight, menus; note what is faster or slower than at 60 | a list of systems that speed up, matched to code |
| 1 | T1 + T2 behind `[Debug]` test switches | phase 0b's list at 120 FPS runs as at 60 |
| 2 | T3 for what is left; a `[Fixes]` setting (Stock off) and DXWrapper's cap raised in the shipped `dxwrapper.ini` only when everything passes | a play test at 120/144 FPS |

**Risks:** the game was played at 30-60 FPS for 25 years; values tuned per frame may be anywhere (scripts, effects, sound timing); the `ai.dll` crash (KNOWN_CRASHES #1) could react to different time steps; higher rates cost CPU on one core (`SingleProcAffinity=1`).

## 4. User's decisions

- 2026-12-04: uncapped frame rate interesting but too big then (ROADMAP 0.3).
- 2026-12-08: look into the game's timing (this document). Next step to be decided.
