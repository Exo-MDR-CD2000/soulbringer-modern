# Soulbringer Modern launcher: plan

Plan (2026-12-09, user's request; branch `launcher`; revised 2026-12-11 on branch `launcher-exe`, see section 0b; steps A and B1 done and D2 decided 2026-12-12, sections 0e and 0f). **Nothing built.** Build only when the user says so, one phase at a time; this file is a living plan: update the phase table (section 11) after every step or finding.

---

## 0. Why

- **The original launcher is easy to get wrong.** On 2026-12-09 the new clean test folder would not start: the user had picked a DX7 entry for the 1920x1080 side monitor (`Device=12`, then `11`) instead of the one for the 4K main monitor (`Device=13`). With that entry GOG's `patch.dll` wrapped DirectDraw, opened the window on the side monitor and DXWrapper made an 8320x2160 device; the game crashed in `dxwrapper.dll` within a second (KNOWN_CRASHES #6). On a PC with several monitors the original list shows one entry per monitor and renderer, all named after the same graphics card, with nothing saying which monitor each one is.
- **It is small and clunky** (user): a fixed-size MFC dialog from 2000, not DPI-aware, so tiny on a 4K screen.
- **Soulbringer Modern's own settings** live in `SoulbringerModern.ini` (about 60 keys) and `dxwrapper.ini`; players edit them by hand. ROADMAP 0.4 already names "a settings launcher outside the game" as the fallback for the in-game settings menu.

## 0b. Revisions (2026-12-11, after the in-game menu's work)

The in-game settings menu (section 12, M2 to M2d, released in 0.2.7) now covers much of what sections 6.1 to 6.4 planned. These revisions follow from that (agreed with the user 2026-12-11); the one open point is Q11 in section 9.

- **Phase 0 first, as planned.** Nothing changes in the research: Q2, Q3, Q4 and Q6 are still open and decide the device route.
- **One settings table, taken from the menu.** The menu's page table `sm_pages` in `src/settings_menu.inc` already has the rows (heading, slider, switch, choice), the options and their descriptions (from the ini comments), and the "next start" tags. Phase 2 extracts that table into `src/settings_table.inc` and both the menu and the launcher use it. It is no longer a new table written from scratch (6.4).
- **The launcher's pages match the menu's.** The menu's order is Graphics, Interface, Text, Font fixes, Fixes, Textures, Sound, About. The launcher uses the same pages and order, with Play and Advanced added (6.1).
- **Graphics overlaps.** The menu's Graphics page already writes `dxwrapper.ini` (`AntiAliasing`, `AnisotropicFiltering`, `EnableVSync`, `ShowFPSCounter`) with the same in-place rules. The launcher reuses that code instead of writing its own (6.3).
- **The launcher's main job is the start, not the settings.** The menu covers "try a setting while playing", which was the main reason for the settings pages. The launcher's essentials are the device, the monitor, the resolution, the display mode and Play. Its settings pages come after those and may be less urgent.
- **The look is open (Q11).** Plain Windows controls, as first planned, or the game's panel style that the user approved for the menu. The menu's style would keep the two consistent and lets them share drawing code. *Decided 2026-12-12 (D1): standard Windows controls with our compact launcher banner as the title (`docs/branding/launcher_banner.svg`, 6.1).*

## 0c. Status and remaining steps (2026-12-11)

**Done in phase 0 (no launcher code yet):**
- The renderer's device table (`Detect`, `D3d7Lib_orig.dll`) is decoded: one 0x44E0-byte block per device (`Direct3D HAL`, `Direct3D T&L HAL`), 40 modes each, 0x7C apart from block+0x510, with width, height, pitch and bits per pixel. Mode 39 = 3840x2160 32 bpp = the test folder's `GraphicsMode=39` (DEVLOG 2026-12-11; `tests/data/` does not hold it yet).
- `DeviceLog=1` (shipped 0) dumps each `Detect` call's arguments, the list count before and after it, the device names and block headers, and the renderer's device table (`src/device_log.inc`, latest build `cd853de15e0f`).
- **Decoded 2026-12-11 (DEVLOG):** the list count goes 10 -> 18 across our `Detect`: the renderers before us add 10 entries (`sft8lib` adds 1), `D3d7Lib` adds our 8 (entries 11-18), one 0x44E0-byte block each. Block 0 `Direct3D HAL` (entry 11), block 1 `Direct3D T&L HAL` (entry 12), blocks 2-7 `NVIDIA GeForce RTX 5080` (entries 13-18). The device type is the GUID at block+0xF0: HAL on entries 11, 13, 15, 17; T&L HAL on 12, 14, 16, 18. Modes: 40 per block, 0x7C apart from block+0x510; mode 39 = 3840x2160 32 bpp (`GraphicsMode=39`).
- **Device test 2026-12-11** (DEVLOG): with `Device=13` and `Device=14` the game asked the renderer for the same device index (3) and opened on the same monitor (the primary, 3840x2160 at 150 % scaling). So `Device` did not choose the monitor in these runs. The game gets index 3 from its own code (caller `0x00694C4F`), not from the number in `LauncherConfig.ini` as far as we can see. Open.
- Q3 mostly answered; Q6 partly; Q2 partly; Q4 partly (section 9).

**Still open for the goals** (estimates are working sessions, not calendar time; each step ends with an exit check):
1. **Q4, the `Device=` mapping** (no user time): decode how the launcher's combined list (the DX6 entries, then D3d7's two devices x their modes, `Device` 1-based) turns `Device=13` into a renderer device and mode, and which entries `patch.dll` wraps (its type 1/2 table, GOG_PATCH_DLL section 6). Estimate 2 sessions. Exit: a table from `Device` number to (renderer, device, mode) that matches the user's `Device=13` / `GraphicsMode=39`. **Status 2026-12-11:** the list layout and the device types are decoded (section 0c); the `Device` 13/14 test showed no change of renderer device or monitor, so where the game gets its index is still open (step 1 is not done).
2. **Q2 and the file trace** (user time: about 30 minutes with Process Monitor on one launcher run and one game start): which of `devopt.ini` and `LauncherConfig.ini` the game reads, and what else the launcher touches. Estimate 1 session after the trace. Exit: section 3 of this plan confirmed or corrected.
3. **Q3 `DllMain` and Q6 ini copy** (no user time): what `patch.dll`'s `DllMain` does in an exe that is neither the launcher nor the game (disassembly, as for `Detect`), and which `SoulbringerModern.ini` our DLL reads (the exe-folder path at `soulbringer_modern.c` around line 562). Estimate 1 session. Exit: both answered in section 9.
4. **Q5, a second monitor** (user time, one test): whether the game runs on a non-primary monitor with an unwrapped DX7 entry. Decides whether the monitor field exists in phase 1. Estimate 0.5 session plus the test.
5. **Q11, the look** (user decision, needed before the window is built).
6. **Phase 1, minimal launcher** (estimate 4-6 sessions): window and manifest; `--detect` child process (route A, section 4) with the table reader from step 1; device, monitor and mode choice; the checks of 6.2; `LauncherConfig.ini` writing with a backup; Play. The false-positive rules of 6.7 apply from the first build (import list checked by a test). Exit: on the user's PC it picks `Device=13` and `GraphicsMode=39` for 4K and starts the game in each `[Display] Mode`.
7. **Phase 2, settings pages** (estimate 4-5 sessions): extract `sm_pages` into `src/settings_table.inc` (the menu must still pass its tests unchanged); the pages in the menu's order; in-place ini writing with round-trip tests; Advanced and `dxwrapper.ini` reusing the menu's Graphics code (0b). Exit: every shipped key editable, round trips byte-exact except the changed values.
8. **Phase 3, packaging and docs** (estimate 2 sessions, plus the user's clean-copy test): zip, `install.bat`/`uninstall.bat`, README, SETTINGS, CHANGELOG; release only when the user asks. Exit: a clean game copy installed from the zip starts from the new launcher on the first try.
9. **Phase 4, polish** (optional; user's choice): themed look, remembered window, dark mode, translations (Q8).

**Total to a first release (steps 1-8):** about 14-18 working sessions, with two user tests (the Process Monitor trace and the second-monitor check) and one decision (Q11) on the way. The phase 1 window can be built while step 1 runs, if the user agrees the look first.

## 0d. Reverse-engineering plan for the device mapping (2026-12-12)

Goal: a table from each `[Launcher] Device` value (and `GraphicsMode`) to the renderer device and mode the game opens, and the monitor it opens on. Work runs in order; each step ends with an exit check, and the plan and DEVLOG are updated after each one. Steps 1–5 need no input from the user. Steps 6–7 need the user to click Play and report the window's position.

**Correction (2026-12-12, runs A and B, DEVLOG):** `SelectDevice` = `record[Device].+0x3C`, with `Device` from `LauncherConfig.ini` (0-based index into the Detect list): 13 -> 3, 17 -> 7. `GraphicsMode` goes straight to `OpenMode` (39, 43). `devopt.ini` dword 0 did not change the argument, so the device path below through `devopt` dword 0 is superseded. Monitor: Device 13 -> DISPLAY2 (primary), Device 15 -> DISPLAY2, Device 14 -> DISPLAY2, Device 16 -> DISPLAY2, Device 17 -> DISPLAY3 (DISPLAY1 not reached yet; DEVLOG 2026-12-12). Open: which adapter/monitor each record is on, and `devopt.ini`'s role.

**Known so far (2026-12-11/12, earlier; partly superseded by the correction above)**
- `SelectDevice` takes its index from `[record + 0x3C]`, read at `SoulbringeVCnoeax.exe` `0x00694C4F`.
- The index comes from the globals `0x34FA134` and `0x34FA138`, filled by the routine at `0x00493A00` from a 20-byte file (5 dwords, copied to `0x34FA140`).
- `0x00597110` passes `0x34FA134` to `0x006946C0`, the device-list builder. If `0x34FA138` is -1 it uses 0 or 1 from `0x35767DC` instead.
- The test folder's `data\devopt.ini` holds `1, 27, 0, 1, 1`. This does not match the `SelectDevice` argument of 3 or `GraphicsMode=39`, so the file read at `0x00493A00` may not be `devopt.ini`, or the value is transformed on the way.

**Direction (user, 2026-12-12):** a full map of `Device` numbers is not needed and would not carry over: the numbers depend on each PC's GPUs, monitors and the renderer's device list. The launcher should choose the device at run time: enumerate the renderer's devices and the monitors, let the user pick a monitor, and select the device on that monitor's adapter. Open: how a renderer device record is linked to a monitor (the records store no monitor; candidates: DirectDraw adapter order, device identifiers). Test per setup, not a full table.

**Steps**

1. **Identify the file read at `0x00493A00` — DONE 2026-12-12.** The routine opens `devopt.ini` with mode `rb` (the constants `rb` and `devopt.ini` at `0x367E950` in `.data1` of `SoulbringeVCnoeax.exe`, passed to `0x004551D8`). Its 5 dwords are copied to: dword 0 -> `0x34FA134` (the device index the game uses; 1 in the test folder), dword 1 -> `0x34FA138` (27 in the test folder; `-1` means "not set"), dword 2 -> `0x34FA13C`, dword 4 -> `0x6B8398`. So the `SelectDevice` index comes from `devopt.ini` dword 0, not from `LauncherConfig.ini` `Device`. That explains the 13/14 test: both gave index 3 because `devopt.ini` did not change. Still open: dword 1 (27 vs `GraphicsMode` 39 from the launcher) and what `0x006946C0` makes of dword 0 (step 2).
2. **Trace `0x006946C0` — DONE 2026-12-12 (static; DEVLOG).** `index * 0xB4` into the Detect list records `*(*(obj+8))`; the kind code at record `+0xB0` picks the branch; `0x694D50` binds the exports `Detect`, `Initialise`, `SelectDevice` by name (`GetProcAddress` by the import at `0x6B608C`, not yet checked by name); `SelectDevice` gets the record's `+0x3C`. **Open caveat (run A, 2026-12-12, DEVLOG): the record table is now known (records 10-17 = D3d7's HAL/T&L blocks with device 0-7), and `SelectDevice` got 3 = record 13, not record 1, so the index-to-record step is not yet right. Run B tests it.** Earlier note: by the list counts, record 1 probably sits in an earlier renderer's range (records 0-9 before our 8), not D3d7's. Settling it needs the record bytes at run time: a DeviceLog dump of records 0-17 (`+0xB0`, `+0x3C`), part of step 6. Read what it does with its argument: the table it indexes, and how it gets the record offset used at `0x00694C4F`. *Exit:* a function from index to record offset, with the record's fields named.
3. **Find where `[Launcher] Device` is read — DONE 2026-12-12 (static; DEVLOG).** `patch.dll` `0x10005EC6` reads `Launcher`/`Device` (wide strings) and uses the value as an index into patch.dll's device table; `patch.dll` `0x10001E10` writes the `[Launcher]` block. The launcher (`Soulbringer.exe`) opens `devopt.ini` (`rb` at `0x402400`, `wb+` at `0x402520`) from its own device list, not from `LauncherConfig` `Device`. Open: whether patch.dll's index reaches `devopt.ini` (step 4 checks the launcher's writes). Search `patch.dll` (test folder) for the `Device` key and its `GetPrivateProfileIntA` call, and follow the value to where it is stored in the game. *Exit:* the store is the same as in step 1 or 2, or the separate path is recorded.
4. **Check what the launcher writes — DONE 2026-12-12 (static; DEVLOG).** `Soulbringer.exe` writes `devopt.ini` (five dwords at `+0x144`) from `0x402520` (`wb+`) and reads it at `0x402400` (`rb`, defaults 0,0,0,1,1). Dwords 0 and 1 are the dialog's device and mode selections (`0x402140`); dwords 2-4 from `0x4021D0`. It is saved only from the save handlers (`0x402203`, `0x402240`, `0x4023E3`), not by Play (the Dec 9 file). Open: the `OpenMode` struct shows mode 39 (`LauncherConfig` `GraphicsMode`), not dword 1 (27): step 5 checks which value the window mode uses. Read `Soulbringer.exe` for writes to `LauncherConfig.ini` and `devopt.ini`. The `devopt.ini` timestamp (Dec 9) suggests Play does not rewrite it. *Exit:* the list of writes is complete.
5. **Build the table statically — PARTLY DONE 2026-12-12** (DEVLOG table): the device path is closed (`devopt` dword 0 -> record -> `SelectDevice` argument; `LauncherConfig` `Device` -> patch.dll's own table; this explains the 13/14 test). The mode path is not closed: the game's `OpenMode` mode comes from a search of its own mode list (`obj+0xAC`, 16-bit, >= 640x400, smallest), and `GraphicsMode` is not read by the game or patch.dll. Open: what fills `obj+0xAC`, and whether mode 39 is in it. From steps 1–4, map `Device` to renderer, device and mode; check it against `Device=13`/`GraphicsMode=39` and the `Device=14` run (both gave index 3). *Exit:* the table explains both runs, and any unexplained step is named.
6. **Runtime check (user) — Runs A and B DONE 2026-12-12** (A: Device 13, window on DISPLAY2, SelectDevice 3, mode 39; B: Device 17, window on DISPLAY3, SelectDevice 7, mode 43; DEVLOG). Original text:  `DeviceLog` now dumps the Detect records (kind `+0xB0`, device `+0x3C`, DEVLOG); build `66268d43f591` deployed to the test folder. Run A: Play with the current values, keep the window open. Run B: choose another device in the launcher's list, save, Play. The `device_<pid>.log` gives the table and the `SelectDevice` argument; the window position gives the monitor. One run with a marked `Device` value, to confirm the table: the window's monitor and the `SelectDevice` argument must match the table. *Exit:* both match.
7. **Monitor check (user, = Q5).** Which display the game opens on for each `Device` value. *Exit:* a list of value → display.
8. **Update the docs.** After each step: this section, section 0c, section 4, section 9 (Q4) and `docs/DEVLOG.md`. Commit only when the user asks.

**Working notes:** disassembly dumps go in the scratchpad (`sbvc.asm`, about 784,000 lines from `llvm-objdump -d`). Use `sed -n` line ranges and `grep -n` to keep output small. Never change `LauncherConfig.ini` or `devopt.ini` without a backup and the user's say-so.

## 0e. Action plan (2026-12-12; supersedes the 0d steps 6-8 and the earlier 0e list)

**Status**

- Done (static and runs, DEVLOG 2026-12-11/12): `devopt.ini` is read at `0x00493A00` (`rb`) and written by `Soulbringer.exe` at `0x00402520` (`wb+`, five dwords at launcher `+0x144`; the dialog's device and mode selections are dwords 0 and 1). `patch.dll` writes `LauncherConfig.ini` (`0x10001E10`) and reads `[Launcher] Device` (`0x10005EC6`). The game's device choice: `SelectDevice(record[Device].+0x3C)`, `Device` = 0-based index into the Detect list (13 -> 3, 17 -> 7). `GraphicsMode` is passed to `OpenMode` (39, 43). Devices 10, 11, 12 crash at start (`EIP=0x00000280`, KNOWN_CRASHES #7). Devices 13-16 open on DISPLAY2, 17 on DISPLAY3.
- **Done (step A, 2026-12-12, DEVLOG):** how Play starts the game. Play is the dialog's `&Play` button (id 1000, message map `0x407600` -> `0x402220`). The original routine (registry `Install Dir`, `ShellExecuteA`) never runs: GOG's `patch.dll` writes a `jmp` over it and starts the game itself with `CreateProcessA("..\SoulbringeVCnoeax.exe", "", ..., cwd "..")` from the launcher's `data\` folder, after writing `LauncherConfig.ini`; the EAX flag is ignored. `patch.dll` also redirects the launcher's three `devopt.ini` saves (Quit, Play, close) and its read to `LauncherConfig.ini`, and in the game replaces the `fread` of `devopt.ini` (`0x493A3E`) with a read of `LauncherConfig.ini`: dword 0 `Device`, 1 `GraphicsMode`, 2 `TexelCenter`, 3-4 zero. `devopt.ini` must exist, its contents are ignored. The `Install Dir` key exists nowhere on this PC and GOG's installer writes no registry values.
- Partly done: monitor link. DXWrapper's log lists three adapters: 0 `\\.\DISPLAY2`, 1 `\\.\DISPLAY1`, 2 `\\.\DISPLAY3` (all NVIDIA RTX 5080). The renderer enumerates them with `DirectDrawEnumerateExA`, imported through `patch.dll`.
- Done (B1): the rule from a device record to an adapter (above, step B). Not done: DISPLAY1 is not reachable through `Device` on this PC; the monitor choice route (D2); the launcher itself. (`devopt.ini`'s effect: none while `patch.dll` is loaded, step A; C1 is optional now.)

**Steps (each one: what to do, where, and its exit check)**

A. **Find the game folder Play uses** (static; no user time) — **DONE 2026-12-12** (DEVLOG "Launcher step A done"): the game root = the launcher's parent of `data\`; our launcher starts `<its own folder>\SoulbringeVCnoeax.exe` with that folder as the working directory and an empty command line; no registry.
 A1. Search `Soulbringer.exe` for the dword `0x00402220` (the Play routine's start) (a message table or vtable entry). Read the dispatcher that calls it. *Exit:* the message or menu item that runs Play is named.
 A2. Read the branch at `0x0040228F` (`RegOpenKeyExA` failed) and the code after `0x00402334`. *Exit:* we know what Play does when the key is missing, and which folder it starts.
 A3. Search the other hives (`HKCU`, `WOW6432Node`, GOG's own keys) for `Install Dir`. Read what GOG's installer writes, if the files are in the test folder. *Exit:* the folder Play uses on this PC, and on a GOG install.

B. **Link device records to adapters** (static first; one run if needed)
 **B1 DONE 2026-12-12** (DEVLOG "Launcher step B1 done"): record `r` -> block `r-10` -> DirectDraw entry `(r-10)/2` (NULL, then one per D3D9 adapter, in DXWrapper's order) -> its GUID (block `+0x4AC`) -> DXWrapper's adapter (GUID = the adapter's `DeviceIdentifier`, +1 on a repeat; a shared GUID goes to the last adapter). On this PC: 13 -> DISPLAY2, 14-17 -> DISPLAY3, DISPLAY1 unreachable (its GUID = DISPLAY3's). The earlier "14-16 on DISPLAY2" is contradicted by the display logs (adapter 2). `GraphicsMode` indexes the chosen block's own mode list (39 = 3840x2160 on the `…3E` blocks, 1600x900 on the `…3F` ones). Proposed consequence: the monitor is chosen by our display module at `CreateDevice` (`[Display] Monitor`), not by `Device` (user decision).
 Original text: In `D3d7Lib_orig.dll`, find the code that calls `DirectDrawEnumerateExA` (an indirect call through `patch.dll`'s import at `0x1001C000`, or the thunk at `0x10013758`) and its callback. Read what the callback stores per adapter (GUID, `hMonitor`, description) and where it goes in the Detect list. *Exit:* the record-to-adapter rule for records 10-17, as code.
 B2. If the callback does not keep the adapter: a `DeviceLog` build that logs each enumerated adapter's GUID, description and `hMonitor`, next to the record table. Deploy as in the earlier runs. *Exit:* one run shows the mapping for this PC.
 B3. Test one crash-free device on DISPLAY1 (records 2-9 are an earlier renderer's kind `0x10` and are untested). *Exit:* the rule explains DISPLAY1 too.

C. **Test `devopt.ini`** (user runs; a backup first) — **answered statically by step A**: `patch.dll` replaces the game's `fread` of it, so only its existence matters. C1 stays as an optional confirmation run.
 C1. Back up `data\devopt.ini`. Set dword 0 to 0, run Play with `Device=13`. Compare the `SelectDevice` argument and the window. Then vary dword 1. *Exit:* each dword's effect, or "unused".

D. **Decide the design** (user)
 D2. **The monitor route (new, 2026-12-12, from B1):** (a) `Device` picks the monitor (works only where DXWrapper's GUIDs are distinct; DISPLAY1 unreachable here), or (b, proposed) `Device` stays on the primary's T&L HAL block and our display module creates the device on the chosen monitor (`[Display] Monitor`, written by the launcher), which also works for identical graphics cards. *Exit:* the user's choice, written here. **Decided (user, 2026-12-12): (b), the display module picks the monitor.** Design rules that follow: the launcher's contract is the setting (`[Display] Monitor`), not the module, so a later replacement of the module only has to honour that key; **the module picks the monitor in all three modes, exclusive included (user, 2026-12-12)**: in `exclusive` it changes only the adapter index at `CreateDevice`, nothing else (an exception to "exclusive is DXWrapper's alone", DISPLAY_MODE_PLAN 6.11); the launcher checks that the module is installed (6.2) and, without it, falls back to (a) and offers only the monitors `Device` can reach (the primary at least).
 D1. Q11, the launcher's look (its window, pages, the settings table). *Exit:* the decision is written in section 6.1. **DONE 2026-12-12:** standard Windows controls with our compact launcher banner as the title (`docs/branding/launcher_banner.svg`, 6.1).

E. **Build the phase-1 launcher** (after D1 and B)
 E1. Source: `src/launcher/` (C, no CRT, `build.sh` target `build/Soulbringer-Modern.exe`), imports from `kernel32`/`user32`/`shell32`/`advapi32` only, listed in `src/imports/*.def`.
 E2. Lists the monitors (`EnumDisplayMonitors`), lets the user pick one, chooses the record from B, and shows the mode list from the game's mode list (per monitor, once A3/B show how).
 E3. Writes `LauncherConfig.ini` (`[Launcher]`, the five keys, CRLF) exactly as `patch.dll` does (`0x100020D0`); a round-trip test on the shipped files. `devopt.ini` is not written (ignored by the game under `patch.dll`, step A); if `data\devopt.ini` is missing, a 20-byte one is created (the game's `fopen` needs it).
 E4. Play: `CreateProcessA(<folder>\SoulbringeVCnoeax.exe, "", ..., <folder>)` as `patch.dll` does, `<folder>` = the launcher's own folder (step A); always the no-EAX exe. *Exit:* Play starts the game on the chosen monitor on this PC; the DEVLOG shows the `SelectDevice` argument and the window.

F. **Test on this PC** (user runs)
 F1. Each monitor (DISPLAY1, 2, 3) through the new launcher, three Plays, window and log checked. *Exit:* three monitors, three correct windows.

G. **Test on another setup** (user)
 G1. A second PC, or a different monitor layout. *Exit:* the monitor choice matches there; the crash list stays the same or is recorded.

H. **Phase 2, settings pages**, **phase 3, packaging** (as 0d steps 7-8), **phase 4, polish** (0d step 9).

**Who does what:** A, B1, B3 (static), E1-E4 are mine. B2, C1, F1, G1 need the user (Play runs, another setup). D1 needs the user's decision. Play stays a manual click: the screen tools cannot reach the launcher.

## 0f. Without the display module (plan, 2026-12-12; nothing built)

What happens to the launcher and the in-game menu if `scripts\sbm_display.asi` is removed later (or replaced by another solution for borderless and windowed). Follows from D2 (b): the module picks the monitor in all three modes (DISPLAY_MODE_PLAN 6.11).

**Rule: the contract is the settings, not the module.** The launcher and the menu write `[Display] Mode` and `[Display] Monitor`; only the module reads them (`sbm_display.c` around line 2358; the renderer proxy does not). A replacement must read both and do the same: the device (and, in borderless/windowed, the window) on the chosen monitor, in all three modes. Then neither the launcher nor the menu changes. The monitor part of the module is kept small and separate so it can be copied or dropped.

**Detecting the module.** "Installed" = `scripts\sbm_display.asi` present **and** `LoadPlugins = 1` in the game folder's `dxwrapper.ini` (the same test the launcher's checks of 6.2 use). A replacement would change this test only.

**With no module and no replacement:**
- **Monitor:** the launcher stops writing `[Display] Monitor` and falls back to (a): it picks the monitor through `Device`, as GOG's launcher does, and offers only the monitors `Device` can reach: the primary always; another monitor only if its DirectDraw GUID under DXWrapper is distinct (usually a different graphics card); monitors on identical cards can collide and are not offered (on the test PC DISPLAY1, whose GUID is DISPLAY3's). This applies to exclusive too.
- **Resolution:** `GraphicsMode` from the chosen block's own mode list (B1: index 39 = 3840x2160 on one block, 1600x900 on another).
- **Mode:** only exclusive fullscreen exists (DXWrapper alone). The launcher's Mode control shows Borderless and Windowed dimmed with a short note ("needs the display module"), Exclusive selected; it does not write `[Display] Mode`.
- **Lost with the module:** borderless and windowed; the intro videos' fix (the monitor switches to 640x480 for them again, as with DXWrapper alone); the logo screen fix.
- **Unaffected:** the game folder, starting the game (step A), `LauncherConfig.ini`, the settings pages.

**In-game settings menu (Graphics tab).** Today the `[Display] Mode` row (`src/settings_menu.inc:432`) is a plain choice with no check; without the module, choosing Borderless or Windowed would do nothing at the next start. Planned, the same way the DXWrapper rows are dimmed without `dxwrapper.ini` (M2d D3, `sm_row_off`): with the module missing, the Mode row is drawn dimmed with "display module not installed" and ignores changes. A `[Display] Monitor` row in the menu is not planned yet: the option list would have to come from the PC's monitors at run time (the menu's options are fixed strings today), and the monitor is a next-start setting the launcher covers; to decide later (user).

**Open (to settle with step E2):**
- How the launcher knows which monitors `Device` can reach on a player's PC: list the Direct3D 9 adapters and their identifiers in the `--detect` child process and apply DXWrapper's GUID rule (identifier, +1 on a repeat; a shared GUID goes to the last adapter), checked against the device records' GUIDs (`+0x4AC`).
- Whether the launcher should also warn when `[Display] Mode` in the ini says borderless or windowed but the module is missing (e.g. a player removed it by hand).

## 1. Goal and scope (user, 2026-12-09)

- **A separate executable that lives alongside the original launcher**, for use with Soulbringer Modern only. `Soulbringer.exe` (GOG's launcher) is never replaced, renamed or patched; GOG Galaxy, Steam and the old shortcuts keep starting it.
- It **chooses the right device by itself** (the DX7 renderer on the monitor the game will use, the main monitor by default), offers only the resolutions that monitor has, and starts the game.
- It **shows Soulbringer Modern's settings** in a readable, resizable, DPI-aware window, writing the same ini files players edit today (no new settings file, no new format).
- **Also planned here (user, 2026-12-09): an in-game settings menu opened only by a function key** (section 12), so that text sizes and other settings can be tried while playing instead of restarting the game after each change. It shares the launcher's settings table (6.4) and the ini writer (6.3).
- Not in scope: replacing GOG's `patch.dll` (`compat/`, on hold), changing game files, a launcher for the unmodded game.

## 2. What the original launcher does (facts)

From `Soulbringer.exe`'s strings and imports (2026-12-09), DEVLOG 2026-11-20 and 2026-12-02 ("Device numbers"), GOG_PATCH_DLL, DISPLAY_MODE_PLAN 6.x:

| What | How (evidence) |
|---|---|
| Program | MFC 4.2 dialog (`MFC42.DLL`, `DialogBoxParamA`, `IsDlgButtonChecked`), 200 KB, 2000-04-25 |
| Text | localised strings from `data\lang.dat` / `hwdialog.uni` by id (`winvid`, `winply`, `winqut`, `winadv`, `windrv`, `winmod`, `wintex`, `wineax`, `winscd`, `wintst`, `merr01`-`merr06`, `tilerr`, `tiltst` …); "Fatal error: lang.dat not found." |
| Game folder | the original code reads `HKLM\Software\Infogrames\Soulbringer\1.0` `Install Dir`, but that code never runs with GOG's `patch.dll` (step A, 2026-12-12); the launcher runs in `\data` ("Unable to change to directory data") and `patch.dll` starts `..\SoulbringeVCnoeax.exe` in `..` |
| Device list | its own copy of the engine's `TdLibL` loader: `LoadLibrary` of every renderer present in `data\Stealth\Render\` in a fixed order (`Sft8Lib`, `Sft16Lib`, `D3d5Lib`, `D3d6Lib`, `D3d7Lib`, `D3d8Lib`, `Fx2Lib`, `Fx3Lib`, `Pvr1Lib`, `OglLib`, `Ext1-3Lib`; this game ships `sft8lib.dll`, `D3d6Lib.dll`, `D3d7Lib.dll`), binds the same exports as the game (`Detect`, `Initialise`, `SelectDevice`, `OpenMode` …) and calls `Detect` in each: **`Device=` is the 1-based position in that combined list** (DEVLOG 2026-12-02: DX6 added 4 entries, DX7 8 on the user's PC then). This is the "hardware check" load of our proxy (CLAUDE.md safety rules: the renderer DLL is loaded twice) |
| Test | a renderer test (`wintst`, `tiltst`/`tilerr`: probably the `RenderTest` export) |
| Settings | the engine writes `data\devopt.ini` (20 bytes, **binary**: five 32-bit numbers, e.g. `1, 27, 0, 1, 1`; DISPLAY_MODE_PLAN 6.x); **GOG's `patch.dll` (loaded by the renderers in the launcher too) adds `%APPDATA%\GOG\SoulBringer\LauncherConfig.ini`** `[Launcher] Device`, `GraphicsMode`, `TexelCenter`, `EAX`, `SpinCD` (its format strings `Device=%d` …); in the new test folder `devopt.ini` still has the copied file's values while the game uses `LauncherConfig.ini`'s, so `patch.dll` is what the game's settings come from (to confirm in phase 0) |
| `GraphicsMode` | an index into the chosen renderer's mode list (on the user's PC 24 = 1024x768, 30 = 1680x1050, 39 = 3840x2160; `window_modes.txt`, DISPLAY_MODE_PLAN 6.8) |
| Start | original: `ShellExecuteA("open", "<Install Dir>\SoulbringeVCNoEax.exe")`, or `SoulbringeVC.exe` with EAX; **with GOG's `patch.dll`** (step A): a `jmp` at `0x402220` to `CreateProcessA("..\SoulbringeVCnoeax.exe", "", ..., "..")`, EAX ignored; DXWrapper logs the game's command line as `"..\SoulbringeVCnoeax.exe"` |

What `patch.dll` does with `Device` in the game (GOG_PATCH_DLL section 6): it builds its own table per DirectDraw adapter (entry 0 type 0; per adapter the first hardware Direct3D device type 1, every hardware device type 2) and **wraps DirectDraw when `Device` points at a type 2 entry**. On the user's PC `Device=13` is not wrapped (the working setup), `11`/`12` are (the crash of 2026-12-09).

## 3. What the game needs from a launcher (the interface)

To be confirmed in phase 0; this is what we expect a working start to need:

1. `%APPDATA%\GOG\SoulBringer\LauncherConfig.ini` `[Launcher]` with `Device`, `GraphicsMode`, `TexelCenter`, `EAX=0`, `SpinCD` (read by `patch.dll` in the game; `Device` also decides whether `patch.dll` wraps DirectDraw and caps at 62.5 FPS).
2. `data\devopt.ini` must exist (the game opens it), but `patch.dll` replaces its read, so its contents do not matter (step A, 2026-12-12).
3. `SoulbringeVCnoeax.exe` started with the game root as working directory and an empty command line (as `patch.dll` does).
4. Nothing else: no registry writes, no other files (phase 0 checks with a file/registry trace of one original launch).

## 4. Choosing the device (the core problem)

The number must match the list the **game** builds with the same renderers at start (the game calls `Detect` and `SelectDevice(Device - 1)` itself). Ways to get the list, in order of preference:

- **A. Build it the way the launcher does**: load the renderers in the same order and call `Detect`, reading each entry (renderer, adapter GUID, device name, hardware/T&L flags). Exact by construction. Questions: `Detect`'s argument and entry layout (phase 0 Q1, from the original launcher's calls through our proxy and the renderlog logger); the renderers import `patch.dll`, whose `DllMain` runs in our process (it decides by exe name: launcher, game, anything else; Q3), and loading them costs a few MB for a moment. Our process would load `D3d7Lib.dll` = Soulbringer Modern's proxy: its "hardware check" path must stay quiet there (KNOWN_CRASHES #5: `Log=1` must not follow game pointers outside the game; our launcher must be treated like the original launcher, a `g_gameExe`-style check).
- **B. Record it from the renderers**: our proxy writes the list it saw (`SoulbringerModern\devices.txt`: index, renderer, adapter, monitor rectangle, name) whenever `Detect` runs, in the original launcher or the game. Our launcher reads it. Needs one earlier run, goes stale when monitors change (detect by comparing the adapter set), and only covers `D3d7Lib`'s own entries (the DX6/software entries before them still count: their number is known from the first index our `Detect` gets).
- **C. Rebuild it ourselves** with `DirectDrawEnumerateExA` + `IDirect3D7::EnumDevices`, the renderer's logic re-implemented. No renderer loaded, but it must agree with `Detect` exactly; checked against A or B records before it is trusted.

**Proposed:** A, in a short-lived child process of the launcher (`SoulbringerModern.exe --detect`, or the same exe with a flag) so that `patch.dll` and the renderers never live in the window's process; result written to a small text file and cached with the adapter set (B's format). C only if A proves unsafe.

**Which entry to pick:** the DX7 renderer's (`D3d7Lib`'s entries; DX6 is not supported by the mod) hardware device (HAL or T&L HAL; the decode of 2026-12-11 puts `Device=13` on a HAL device, DEVLOG) on the **chosen monitor** (default: the primary), and of those the one `patch.dll` does **not** wrap (Q4: map `patch.dll`'s type 1/2 table to the renderer's list). On the user's PC `Device=13` is the working choice, but the 2026-12-11 test (DEVLOG) found that `Device` 13 and 14 gave the same renderer device and monitor, so this mapping is still open. If no safe entry exists, say so and do not start.

**Monitor choice:** a "Monitor" field (default: main monitor) for players who want the game on another screen. Whether the game works on a non-primary monitor at all is unknown (#6 was a wrapped entry, not proof that every entry on that monitor fails); until tested it shows only the main monitor (Q5).

## 5. Choosing the resolution

- `GraphicsMode` is an index into the chosen device's mode list (`OpenMode`); the list comes with the `Detect` data (A) or from the renderer's mode table (the display module and `dump_modes` already read it in the game).
- Default: the monitor's own size (what borderless at 4K uses today); the list shows only modes of the chosen monitor, largest first, with the aspect (16:9, 16:10, 4:3) next to each.
- With `[Display] Mode=borderless`/`windowed` the display module already handles sizes below native (DISPLAY_MODE_PLAN 6.8); the launcher can also fill `SoulbringerModern\window_modes.txt` with the size of the chosen index, so the videos get the right size on the first start (it learns them today only after one run).

## 6. Design

### 6.1 Window and look

- One resizable window, **per-monitor DPI aware (v2)** by manifest, default about 900 x 640 at 100 % scaling, scaled with the monitor's DPI; remembers its size and place (`SoulbringerModern\launcher.txt`, a few lines).
- Left: pages (**Play**, then the menu's order: **Graphics**, **Interface**, **Text**, **Font fixes**, **Fixes**, **Textures**, **Sound**, **About**, and **Advanced** last; revised 2026-12-11, 0b). Right: the page's settings, each with its one-line description from the shipped ini (the same words as `SETTINGS.txt`). Bottom: **Play**, **Close**, and a status line ("DX7 on DISPLAY3, 3840x2160, borderless").
- **Look (decided by the user, 2026-12-12, D1): standard Windows controls** (common controls v6 by manifest, the system font at the DPI's size, keyboard and screen-reader support from Windows), with **our own launcher banner as the title** across the top of the window: `docs/branding/launcher_banner.svg` (chosen by the user 2026-12-12 from five drafts, "C2 compact, no line": 900 × 96 at 100 % scaling, the README banner's night sky, snow and pentacle, "Soulbringer" + "MODERN" on one line, no frame, sword or tagline; original art, no game art), rendered to `docs/launcher_banner.png` (1800 × 192) by `tools/render_branding.py`. The game-styled panel (0b) and a layout mirroring GOG's launcher with the game's art strip are dropped (mocked up 2026-12-12, `soulbringer-github\launcher-mockups\`). Consequences: the menu's drawing code is not shared (only the settings table, phase 2); the banner is the one picture, built into the exe as a resource and scaled to the window's DPI (format and size to settle in phase 1: a PNG decoded with Windows' own WIC or a pre-scaled bitmap, keeping the exe small, 6.5). Dark and light follow Windows.
- Language: English first. The original's text comes from `lang.dat` per language; translations of our own text are later (Q8).

### 6.2 Play page

- Monitor (if more than one, section 4), resolution (section 5), display mode (`[Display] Mode`: borderless / windowed / exclusive), HUD layout (`[Interface] Hud`).
- Checks before starting, each with a plain message and a "fix" button where safe: the DX7 renderer and our proxy present in `data\Stealth\Render\` and the root (same file); `D3d7Lib_orig.dll` present; `dxwrapper.ini` has `Dd7to9 = 1`, `SingleProcAffinity = 1`, `LoadPlugins = 1` (only offered for a `dxwrapper.ini` our installer put there, as `install.bat` does); `scripts\sbm_display.asi` present; `EAX=0` (the EAX exe cannot start); the game already running.
- **Play** writes `LauncherConfig.ini` (backup of the player's first one, once), starts the game as the original does, and closes (or minimises: Q9).

### 6.3 Settings pages

- Every `SoulbringerModern.ini` key a player may change, by section, with its control: on/off, a list (`ini_pick` value lists: fonts, `Hud`, `Mode`), a number with its range (text sizes 0 or 50-400, `EaxNotice` 1-60, `DragGrabMargin`), a file (`[Fonts]` custom face, `[Textures] PackDir`).
- `[Debug]` keys only on **Advanced**, behind a "developer settings" switch; `Stock` there with its explanation.
- **Writing the ini:** change only the value of the keys the player changed, in place, keeping comments, order, unknown keys and line endings (the shipped ini mixes CRLF/LF); a key missing from the player's ini is added at the end of its section; a backup before the first write of a session. Never rewrite the file from a template.
- Both copies of `SoulbringerModern.ini` (the root and `data\Stealth\Render\`, when both exist and are the same file today) are written alike; if they differ, the launcher shows which one the DLL reads and writes that one (Q6).
- A "Reset to defaults" per page from the shipped values.
- `dxwrapper.ini`: the keys the menu's Graphics page already writes (`AntiAliasing`, `AnisotropicFiltering`, `EnableVSync`, `ShowFPSCounter`) use the same code and the same in-place rules (revised 2026-12-11, 0b). The other recommended keys (`SingleProcAffinity`, `LimitPerFrameFPS`, `EnableCursorClip`, `LoadPlugins`) are on Advanced, same rules.

### 6.4 One settings table

- The DLL reads its settings in `init()` (`soulbringer_modern.c`), text sizes from `ts_key`; `stock_test` (replay) lists them all. The launcher needs the same list with section, key, type, range or values, default and description.
- Revised 2026-12-11 (0b): the table is **extracted from the menu's `sm_pages`** into `src/settings_table.inc` (section, key, type, values/range, default, page, short description, and the "next start" tag), plain C; the menu and the launcher both read it. The menu's replay checks (rows against the shipped ini and `ls_ints`, `stock_lists`, option descriptions) move to the shared table and stay in the replay test, which also checks it against the keys the DLL reads, the shipped ini and `SETTINGS.txt`. The DLL itself keeps reading its keys as today (no change to `init()` in this work).

### 6.5 Code

- `src/launcher/sbm_launcher.c` (+ small `.inc` files), built by `build.sh` into `build/SoulbringerModern.exe` (name: Q1) with the same toolchain: clang `-target i686-pc-windows-msvc`, lld-link, **no C runtime**, `-mno-stack-arg-probe`, imports from our own `.def` files (kernel32, user32, gdi32, comctl32, shell32 or `CreateProcessA`, advapi32 for the registry, dwmapi for dark title bars if wanted), a resource file (manifest, icon, version) compiled with `llvm-rc`.
- Plain C parts (ini editing, the device choice from a recorded list, mode list sorting) in `.inc` files shared with an offline test harness, like `ui_layout.inc` and the replay.
- Size: well under 300 KB; memory: a few MB while open, nothing kept while the game runs (the launcher closes). Memory rule (user): no large static buffers.
- Unsigned, like the DLL; Smart App Control (Windows 11) may block it like `patch.dll` (README Troubleshooting already explains turning it off).

### 6.6 Packaging

- `make_release.sh`: `SoulbringerModern.exe` in the zip's root (next to `install.bat`).
- `install.bat`: copies it to the game folder; offers a desktop / Start menu shortcut "Soulbringer Modern" (PowerShell `WScript.Shell`, asked, never forced); never touches `Soulbringer.exe` or its shortcuts. `uninstall.bat` removes the exe and our shortcuts only.
- Docs: README (install step "start the game with Soulbringer Modern.exe", troubleshooting), `dist/README.txt`, `SETTINGS.txt` (mentions the launcher), CHANGELOG, ROADMAP, DEVLOG, CLAUDE.md file table.
- GOG Galaxy / Steam start `Soulbringer.exe`; players who start from them can add our exe (GOG Galaxy: "Manage installation > Configure > Add another executable"; Steam: "Add a non-Steam game"); written up in README (Q7, the exact steps checked when written).

### 6.7 Avoiding false positives (requirement, 2026-12-11)

The user asked that the launcher not trigger malware detection. Nothing can guarantee that for an unsigned exe (code signing is not planned, ROADMAP 0.3), so the launcher is built to look and behave as plain as possible, and the release checks for it. Rules for the code and the build:

- **Behaviour:** no code injection, no remote threads, no hooks into other processes, no hidden or background windows, no autostart (no `Run` keys, no scheduled tasks, no services), no network access, no admin rights, no self-update. It starts the game with `ShellExecuteA` or `CreateProcessA`, as the original does, and writes only the three kinds of file the plan lists (`LauncherConfig.ini`, our ini files in `SoulbringerModern\` and the game folder, the desktop or Start menu shortcut, asked first).
- **Child process for detection (section 4)** stays as planned: no `patch.dll` or renderer loaded into the launcher's own process.
- **No packing or obfuscation:** no UPX or other packer, no encrypted or compressed sections, no self-modifying code, no embedded payloads. The exe is only the launcher's own code. Smart App Control and many scanners score packers and unknown code heavily.
- **Imports kept small and ordinary:** `kernel32`, `user32`, `gdi32`, `comctl32`, `shell32`, `advapi32` (registry reads only). No API used only for injection or credential access. The import list is checked on every build (a test lists the imports and fails on a new one).
- **Ordinary PE metadata:** a version resource with product name, file description, version and copyright, a manifest (DPI awareness, common controls, `asInvoker`), an icon, a normal build timestamp. No empty or random section names, no unusual entry point.
- **Reproducible, plain build:** the same toolchain as the DLL (clang, lld-link, no CRT), no build-time downloads, the zip's contents listed in the release notes with SHA-256 hashes.
- **Same name and place as the game's files:** `SoulbringerModern.exe` in the game folder, no copy of game files inside it.
- **Release check before publishing:** the exe is scanned by the user's own Windows Defender and, if the user agrees, by a multi-engine scanner. Uploading the exe to an outside scanner publishes it, so this is only with the user's yes. Any detection is treated as a bug to fix (not whitelisted) and recorded in DEVLOG.
- **Documented either way:** the README troubleshooting notes what to do if a scanner flags the exe (the same notice as for `patch.dll`), with the SHA-256 of the release copy so players can check it.

## 7. Tests

- **Offline (CI):** ini editing (round trips on the shipped ini and on edited copies: comments, mixed line endings, missing keys, unknown keys, duplicate sections), device choice from recorded lists (the user's three-monitor PC, one monitor, DX6 only, no hardware device), mode list sorting and defaults, `LauncherConfig.ini` writing; the settings table against the DLL's keys, the shipped ini and `SETTINGS.txt` (replay).
- **Windows smoke test** (`tests/launcher/smoke.sh`, like the display module's): the exe starts, `--detect` in a scratch copy writes the list, `--write-config` without starting the game writes the expected `LauncherConfig.ini` (to a scratch `APPDATA`).
- **On the user's PC:** the user's three-monitor 4K setup, the main monitor and (if allowed by Q5) the others; compare with the original launcher's `Device`/`GraphicsMode` for the same choices; the game starts in each `[Display] Mode`; changing settings in the launcher shows in game; the original launcher still works afterwards.

## 8. Risks

- **Device numbering differs** between our list and the game's: a wrong number is exactly the 2026-12-09 crash. Mitigation: A (same renderers, same order), a check in the game (our proxy logs which entry `SelectDevice` got and its monitor; a mismatch is shown by the launcher next time).
- **`patch.dll` in our process** (A): unknown behaviour for an unknown exe name; mitigated by the child process; fallback C.
- **Two programs writing `LauncherConfig.ini`**: the original launcher may later write another `Device`; the launcher shows when the saved choice is not the one it would pick.
- **Ini editing bugs** lose a player's settings: backups, in-place edits only, tests.
- **Antivirus / Smart App Control** flag a new unsigned exe: documented; code signing not planned (ROADMAP 0.3).
- **Scope creep** (themes, translations): phases 4-5 only on the user's word.

## 9. Open questions

- **Q1 (answered, user 2026-12-09):** the exe is **`SoulbringerModern.exe`**; the shortcut "Soulbringer Modern".
- **Q2 (phase 0): answered 2026-12-12 (step A):** no; `patch.dll` replaces the game's `fread` of `devopt.ini` with `LauncherConfig.ini`'s `Device`, `GraphicsMode`, `TexelCenter`; the file must exist; the launcher need not write it. Earlier text: does the game read anything from `data\devopt.ini` that `patch.dll` does not replace? Must the launcher write it too? *Partly answered 2026-12-11:* the engine does read `devopt.ini` (an empty one gives "Failed to read option from 'devopt.ini'", DEVLOG 2026-12-02). In the test folder it still reads `1, 27, 0, 1, 1` while `LauncherConfig.ini` says `GraphicsMode=39`, so `devopt.ini`'s mode does not follow the launcher's choice; which of the two the game uses is still open (needs the trace).
- **Q3 (phase 0):** `Detect`'s arguments and entry layout; what `patch.dll`'s `DllMain` does in an exe that is neither the launcher nor the game. *Partly answered 2026-12-11:* the launcher process (`Soulbringer.exe`) calls our proxy's `Detect` once, from `00403D36`, with six arguments (log `SoulbringerModern\logs\2026-12-11_22-39-53_Soulbringer_12584.log`, test folder); the proxy's log shows only that call, so the other renderers' calls and the entry layout are not logged yet. The `DllMain` question is open. *Device log run, 2026-12-11 (23:02, test folder, logs `device_13696.log` = launcher, `device_19720.log` = game):* `Detect` was called once in each process, and returned 0 in both. Argument 0 is a pointer to a small struct (dword +0 an offset, +4 = 18 in both processes); the arguments' first 128 bytes show no device list. Disassembling the renderer (`D3d7Lib_orig.dll`, image base 0x10000000, `Detect` at 0x10002810, llvm-objdump, read only): `Detect` writes its device data into the renderer's own table at 0x10022460 (stride 0x510, counted from its data at +0x352C), not into the arguments. So DeviceLog must read that table after the call, next step, with the table's layout worked out from the same disassembly. *Layout decoded 2026-12-11 (full dump, `device_9976.log`, DEVLOG):* one 0x44E0-byte block per device (`Direct3D HAL` at RVA 0x22460, `Direct3D T&L HAL` at 0x26940), each with 40 modes at stride 0x7C from block+0x510 (width, height, pitch, bits per pixel); mode 39 = 3840x2160 32 bpp, which is the test folder's `GraphicsMode=39`. Still open: how the launcher's `Device=13` maps onto these two devices (Q4).
- **Q4 (phase 0):** the mapping from `patch.dll`'s type 1/2 table to the renderers' list (which entries are wrapped), on this PC and in general. *Partly answered 2026-12-11:* on the user's PC `Device=13` is not wrapped and `11`/`12` are (DEVLOG 2026-12-09, KNOWN_CRASHES #6; GOG_PATCH_DLL section 6 gives the table layout); the general mapping is not derived yet. *2026-12-12 (B1):* the renderer's record -> GUID -> DXWrapper adapter rule is derived (section 0e B1, DEVLOG "Launcher step B1 done"); `patch.dll`'s wrapped entries are a separate question and matter less now that `Device` stays on the primary's T&L HAL block (D2).
- **Q5 (test): answered 2026-12-12 (B1, display logs):** yes: Devices 14-17 ran on DISPLAY3 (adapter 2). Under DXWrapper only the monitors with distinct DirectDraw GUIDs are reachable through `Device` (DISPLAY1 is not here); by D2 (b) the display module picks the monitor instead (section 0e, 0f).
- **Q6 (phase 0):** which `SoulbringerModern.ini` copy the DLL reads when both exist (next to the loaded DLL: the root or `data\Stealth\Render\`). *Partly answered 2026-12-11:* `init()` builds the path from the loaded DLL's own folder first (`src/soulbringer_modern.c` around line 382); a second path from the exe's folder (around lines 562-572) has not been checked against this yet.
- **Q7 (user):** a shortcut by default? GOG Galaxy / Steam instructions in the README?
- **Q8 (user):** other languages for the launcher's text?
- **Q9 (user):** after Play: close or minimise? Show the launcher again when the game ends (e.g. to change settings between sessions)?
- **Q10 (user):** which settings belong on the main pages and which only under Advanced.
- **Q11 (user, 2026-12-11): answered 2026-12-12 (D1):** standard Windows controls, with our own compact launcher banner as the title (`docs/branding/launcher_banner.svg`, chosen 2026-12-12); the game-styled panel and a layout mirroring GOG's launcher (art strip on the left) were mocked up and dropped by the user (mockups in `soulbringer-github\launcher-mockups\`, outside the repo). See 6.1.

## 10. Phases

- **Phase 0, research (read-only, logging):** one original launcher run and one game start with a file and registry trace (Process Monitor by the user, or our proxy's `Detect`/`SelectDevice` logging): `Detect`'s data (Q3), `devopt.ini` and `LauncherConfig.ini` reads and writes (Q2), the working directory and command line, `patch.dll`'s table vs the renderers' list (Q4), the ini copy read (Q6). Small additions behind `[Debug]` switches in the DLL only if needed (shipped 0). Exit: section 3 confirmed, Q2-Q4, Q6 answered, a recorded device list of the user's PC in `tests/data/`.
- **Phase 1, minimal launcher:** the window, detection (A in a child process), monitor + resolution + display mode + Play, the checks of 6.2, `LauncherConfig.ini` writing. Not shipped. Exit: on the user's PC it picks `Device=13` and the right `GraphicsMode` for 4K, the game starts in every `[Display] Mode`, offline tests and smoke test pass.
- **Phase 2, settings pages:** extract the settings table from the menu's `sm_pages` (6.4, 0b) and check the menu still passes its replay tests unchanged, then the pages (menu order, 6.1), in-place ini editing, Advanced/`dxwrapper.ini`. Exit: every shipped key editable, round trips byte-exact except the changed values, replay checks the table.
- **Phase 3, packaging and docs:** zip, `install.bat`/`uninstall.bat`, README, SETTINGS, CHANGELOG; release when the user asks. Exit: a clean game copy installed from the zip starts from the new launcher on first try.
- **Phase 4, polish (user's choice):** remembered window, themed look with the bundled fonts, dark mode, the mismatch check of section 8, translations (Q8).
- **Phase 5, optional fallback for the original launcher:** our proxy labels the original's DX7 entries by monitor in `Detect` ("main monitor", "second monitor") without changing their order, for players who keep using `Soulbringer.exe`.

## 11. Phase table (living)

| Phase | Status | User input | Notes |
|---|---|---|---|
| 0 research | **in progress 2026-12-11; 2026-12-12: steps A and B1 done** (Play is replaced by `patch.dll`, which starts `..\SoulbringeVCnoeax.exe` in `..` and makes the game read `LauncherConfig.ini` instead of `devopt.ini`; record -> GUID -> DXWrapper adapter; D2 decided: the display module picks the monitor in all modes; section 0f: without the module) | D2 answered (user) | findings below in section 9 (Q2, Q3, Q4, Q6, partly answered); `[Debug] DeviceLog=1` (`src/device_log.inc`, shipped 0, recording only; writes `SoulbringerModern\logs\device_<pid>.log`) run on the user's PC 2026-12-11: the list counts, the device types and names, the block layout and the mode records decoded (section 0c); the `Device` 13/14 test showed no change of renderer device or monitor; still needed: where the game gets its device index (step 1), the file/registry trace (Q2), patch.dll's `DllMain` (Q3), and the second-monitor test (Q5) |
| 1 minimal launcher | not started | Q1 answered: `SoulbringerModern.exe`; Q11 (look) | the look is needed before the window is built (0b) |
| 2 settings pages | not started | Q10 | revised 2026-12-11 (0b): start by extracting `sm_pages` into `src/settings_table.inc`; the menu's pages and order |
| 3 packaging and docs | not started | Q7 | |
| 4 polish | not started | Q8, Q9 | |
| 5 original launcher labels | not started | | optional |
| M0 live settings in the DLL | **done 2026-12-09** (`src/live_settings.inc`; replay "live settings" passes; checked in game by the user: `Hud`, `CursorSize`, `HudCompass` changed live) | | section 12.3: 14 switches + `Hud` + `MaxAspect` live; the rest at the next start |
| M1 live text sizes | **done 2026-12-09** (`tx_live`, `tx_unscale_font`, boxes re-sized (`tx_refit`), every loaded font object (messages); replay: 60 size changes match fresh fonts; checked in game by the user: menus, messages, character screen) | | section 12.4 |
| M2 the menu | **done 2026-12-09**, text sizes, game-styled (checked in game by the user: no input reaches the game, nothing draws over the panel, sessions 24404-5316) | M-Q1 F10, M-Q4 text sizes first, M-Q5 game-styled (user); M-Q2/M-Q3 defaults chosen (12.5) | section 12.5 |
| M2b mouse control | **planned 2026-12-09, build only when the user says so** | MQ-1 to MQ-4, MQ-7 answered (user, 2026-12-09); MQ-5 replaced by the info area (12.10); MQ-6, MQ-8 defaults proposed (12.9) | section 12.9 |
| M2c tabbed menu | **design approved by the user 2026-12-10** ("I like how it looks"; mockups in `soulbringer-github\settings-menu-mockups\`); **C0 built 2026-12-10** (page table `sm_pages`, sliding tab strip with Q/E prompts and dots, Interface page with `CursorSize` and `DragGrabMargin`, undo across pages; replay ALL PASSED; checked in game, sessions 14196/10756); **C1 built 2026-12-10** (row kinds heading/slider/switch/choice in `sm_pages`, "next start" from `ls_is_live`; pages Interface, Text, Font fixes, Fixes; MD-3 answered: MenuKey is a `next start` row); checked in game (session 13004); long labels ran under the switches: controls moved to 760-1160 and long labels drawn smaller (`sm_fit_em`), rechecked (session 21796): **C1 done**; **C2 built 2026-12-10** (info area: name, tags, description from the ini comments (MD-4 as proposed), key caps by row kind; to fit the shared texture at 4K: slider numbers from one digits strip, first-fit packing, two shelves beside the art; Text page 664 of 784 rows simulated; in game at most 725), checked in game (sessions 17096, 20160: key prompts fitted into the frame): **C2 done**; **C3 built 2026-12-10** (fixed height `SM_H` 1900, 18 rows in view `SM_VIS`, rows 68 high, title bar `sm_title` with the close button's X drawn from triangles, band gradient mirrored under the info area, rails one stretched piece per half with the left half mirrored (user's choice from a rail mockup, 2026-12-10)), checked in game (sessions 10152, 23092): **C3 done** (the 1080p screenshots with the resolution pass); **C4 built 2026-12-10** (B0-B3 on the new layout: `sm_hit`, the cursor redrawn over the panel through `UI_CURSOR_HOOK`, hover, clicks on tabs/end prompts/choice arrows/switch halves/close button, knob drag snapped to the row's step and applied after a 0.15 s rest and at release, wheel and buttons hidden from the game; the scroll bar and wheel scrolling wait for a page longer than 18 rows (M3)), checked in game (sessions 9304-18404: cursor over the panel, pointer, drag; a slider step drawn at once, written and applied after a 0.2 s rest or on release; letter widths remembered and only the changed strips redrawn and uploaded: a change 59 -> 9 ms, opening 180 -> 43 ms; `settings menu: timing` and `redraw` log lines with `Log=1`): **C4 done**; **C5 done 2026-12-11** (every row in a `Stock` list, a description for every option of a choice, the panel's place at six screen sizes via `sm_place`; replay ALL PASSED): **M2c done**; then page changes (only the page's strips redrawn and uploaded) and faster glyph drawing: a change about 16 ms, a page change about 30 ms, opening about 52 ms (section 12.11 has the numbers and the ideas not built) | MD-1, MD-2, MD-4 (12.10) | section 12.10 |
| M3 more live settings | not started | | section 12.6 |

## 12. In-game settings menu (function key)

User, 2026-12-09: "an in game settings option accessed only by a function key", mainly to adjust font sizes while playing instead of opening and closing the game after each change. This replaces the ROADMAP 0.4 item "In-game settings menu" (2026-11-28) with a concrete design. **Nothing built.**

### 12.1 Feasible? Yes, with the pieces the DLL already has

- **Drawing our own things in the game:** the EAX notice is a picture of our own in texture slot `0xF0`, written with `fpg_write_pixels` and drawn at EndFrame (one quad until 2026-12-11; now a few stretched quads styled as the settings menu's title bar); the wide HUD uses slot `0xF3`; `ui_draw_quad` draws such quads. A menu is the same: one texture with the menu drawn into it, one or a few quads on top of everything.
- **Text in it:** the HD font code already draws letters with GDI into locked surfaces from the bundled TrueType faces (`font_pages.inc`, `font_hd.inc`); the menu's texture can be drawn the same way (GDI text into a bitmap, copied into the slot), in Soulbringer Text, crisp at any resolution.
- **Keys:** `GetAsyncKeyState` already serves `ScreenshotKey` (F11) and the frame capture (F9).
- **Mouse:** the DirectInput mouse patch (`dinput_mouse.inc`) already sees every mouse state and can hide the left button from the game (`sd_button`, the scroll-bar drag); the same can hide clicks from the game while the menu is open.
- **Text sizes live:** the text code tracks every font it scaled (`g_txFont`, `text_scale.inc`) and can already undo its own changes when a font is reloaded; per-place copies are refreshed on every reload (`fp_refresh`). Re-scaling the fonts in memory to a new size, or making the game reload them, is new work, but it builds on that bookkeeping (12.4).
- **Saving:** the launcher's in-place ini writer (6.3) writes the changed keys back to `SoulbringerModern.ini`.

### 12.2 What it looks like

- **A function key opens and closes it** (default **F10**: F9 and F11 are the debug capture and screenshot keys; F1-F8 to be checked against the game's own keys, M-Q1); `[Interface] MenuKey` sets another key. Escape closes it too, and is then hidden from the game so it does not open the game's quit dialog.
- A panel in the middle of the screen over the game (the game keeps drawing; it may be paused: M-Q2), drawn in the 4:3 area's style: a dark see-through background, headings in Soulbringer Uncial, items in Soulbringer Text, sized for the screen (readable at 4K).
- Pages like the launcher's, but **only settings that apply while playing** (12.6); others are listed greyed out with "restart needed" or left to the launcher.
- Mouse: click a value, arrows or a slider to change it; keyboard: up/down to choose, left/right to change, Enter/Escape.
- **Changes apply at once** where possible (a text size is seen on the screen behind the menu: the menu can be moved or made see-through so the text is visible while changing it); **Save** writes them to `SoulbringerModern.ini`, **Undo** returns to the values the session started with; closing without saving keeps the changes for this session only (M-Q3).

### 12.3 Phase M0: live settings in the DLL (the foundation)

- Today `init()` reads the ini once at load. Live settings need each setting's value to be changeable at a frame boundary: one function per setting kind that applies a new value (most `g_cfg*` switches are read per frame already and just change; a few need work done again: fonts, textures, HUD art).
- The settings table (6.4) gains a column "applies: now / next screen / next area / restart".
- **Built 2026-12-09** (`src/live_settings.inc`): `ls_watch` (init, game exe only) remembers the ini's write time and size; `ls_poll` at every EndFrame looks once a second (`FindFirstFileA`) and on a change runs `ls_apply`, which reads the live table again (`ls_ints`: `CursorSize`, `DragScrollBar`, `DragGrabMargin`, `HideSpaceQuads`, `WideTextLines`, `DescriptionSpacing`, `HudOrbTops`, `HudTexels`, `MenuHudOrbs`, `HudCompass`, `LongText`, `DialogBoxes`, `ScrollThumbOnTop`, `HudMouse`, plus `Hud` and `MaxAspect` through `cfg_hud_parse`/`cfg_aspect_parse`, now shared with `init()`), clamps, and changes a value only when its part was set up at start (`ls_need`: the layout `g_uiOn`, the description box hooks `bh_in[0]`/`bh_in[2]`); otherwise "applies at the next start". Nothing live under Stock. Log lines `settings: [Fixes] HudCompass 0 -> 1 (live)` and one summary per reload. Not live on purpose: `EvenLetterHeights` and the other font fixes (font metrics: M1), `EaxNotice` (shown once at start), the widescreen patch, `Layout`, `PathfindingFix`, text sizes, fonts, textures, debug switches. Cost: one file check per second; 0 bytes allocated.
- A **reload of `SoulbringerModern.ini` while the game runs** (on a debug key or when the file's time changes, checked once a second) is the first use: it lets the launcher (or a text editor on another monitor) change settings live even before the menu exists. Exit: changing a "now" setting in the ini shows in the game within a second, logged (`settings: reloaded, n changed`).

### 12.4 Phase M1: text sizes live

- When a `[Text]` size changes: for each scaled font of that item (`g_txFont`, the per-place copies of `font_places.inc`), undo the old scaling and apply the new one (metrics, glyph texel sizes, spacing: `tx_scale_font`, `tx_scaled_hook`), then redraw the HD font pages of the affected fonts (`font_hd.inc`) at the next frame. Text boxes laid out by the game before the change (descriptions, journal pages) keep their old wrapping until the game lays them out again (the next screen or scroll); fonts the game reloads per screen pick up the new size by themselves.
- **Built 2026-12-09:** `ls_text_hook` (live_settings.inc) -> `tx_live` (soulbringer_modern.c): `[Text]` read again, kinds and items worked out as at start (`ts_kinds`, `ts_groups`, `[PlaceTextScale]`), then every font object the game holds (the `tx_globals` fonts and the places' copies) whose size changed is put back to 100 % by `tx_unscale_font` (text_scale.inc: records matched to the font file at the old size, kerning divided back, fields from the kept raw spacing) and scaled again by `tx_do_font_at`; later loads follow `g_txPctFile`/`g_fpPct`; `g_gts` updated. The font pages need no redraw: they hold every cell at 4x whatever the size, so sizes up to 400 stay sharp (above: logged, less sharp until the next start). Waits for the next start: every size 100 at start (text hook not in), an item's own size when no font copies were made at start. Not done: the save-list date limit and the copyright line position keep their start values.
- If re-scaling in place proves unsafe for some fonts (cached widths in the game's text objects, the shared text pool `0x3576878`), fall back to "applies on the next screen" for those and say so in the menu.
- Exit: changing `[Text] Tooltips`, `Names`, `MainMenu`, `Journal` in the menu shows on screen without a restart, no `place: CUT`/`MIXED` lines, replay tests for re-scaling.

### 12.5 Phase M2: the menu

- The panel (12.2), its texture slot (one more of our own, made at `EndTextureCreation` like `0xF0`/`0xF3`, about 1-4 MB depending on size; memory rule: one texture, sized to the panel, freed when not needed if the renderer allows), input handling, the pages from the settings table, Save/Undo.
- Exit: opened and closed in menus, gameplay, conversations and the inventory without the game reacting to the menu's keys and clicks; Stock (`[Debug] Stock=1`) leaves the key doing nothing.
- `Stock` classification: the menu key is "changes nothing on screen until pressed"; listed in `stock_test`.

**Built (2026-12-09; user: F10, plain dark panel, text sizes first).** `src/settings_menu.inc`, `[Interface] MenuKey` (default F10, F1-F12, 0 = off; switched off under Stock, so it is in the replay's "off" list).
- Panel: the `[Text]` items from `ts_key`, indented by the tree, each with its own size or "follows: N %" (what it follows), the selected row highlighted, two lines of keys. GDI Segoe UI into `g_enPix` rows 128 and down, drawn as one quad in the text bucket at EndFrame, centred, 1:1 at 2160 lines. **No new texture:** it shares the EAX message's slot `0xF0` (the message uses rows 0-95), so it costs only the code; the slot is now made when either is on.
- Keys (GetAsyncKeyState, only while the game window is in front): Up/Down select (wrap), Left/Right -10/+10 (Shift: 1; from "follows" it starts at the followed size), Delete = follow again (0), Backspace = undo to the values at opening, Escape or the menu key = close; held arrows repeat after 0.4 s every 60 ms.
- **M-Q3 (default chosen): saved at once.** Each change is one `WritePrivateProfileStringA` (only that line changes; comments kept), then `ls_now()` applies it through the live settings (`tx_live`) at once and takes the file's new time so `ls_poll` does not apply it again. Undo writes the old values back.
- **M-Q2 (default chosen): the game is not paused**; only its input is hidden: while the menu is open, and until the keys that closed it are let go, the DirectInput keyboard's state is zeroed and its buffered events turned into key-ups, and the mouse buttons are cleared (`dinput_mouse.inc`, the shared vtable entries already patched for the mouse; the keyboard is told apart by `cb == 256` / not the mouse device). The menu key itself never reaches the game.
- If the size was 100 at start (text hook not in), the panel says so: sizes apply at the next start.
- **Game-styled look (2026-12-09, user: "style it like the game", after a 4K mockup was approved as the first prototype):** frame from the quit box `data\qu.b16` (texels 0-127 x 0-105: corners, top band, centre ornament, side pipes, clamps; right half mirrored, bottom flipped), sliders from the options screen `data\optblu.b16` (texels 98-255 x 20-57: end caps, rails, ribbed knob), both read from the player's game folder a row at a time into the atlas (rows 128-233 of slot `0xF0`); title and labels in Soulbringer Uncial, numbers and keys in Soulbringer Text, rendered by GDI into text strips at screen size (rows 240-1023, shelf-packed; r < 1 only if they would not fit). The panel is ~200 quads a frame (about 1200 vertices, under the renderer's 2000 per buffer). The renderer doubles vertex colours (measured in the first menu's screenshot: `0x101010` showed as `0x202020`), so colours are halved (`sm_col`). Missing pages: a plain panel with a thin gold frame. Not yet seen in game.
- To check in game: F10 in menus, gameplay, conversations, inventory; the game does not react to the arrows, Escape or clicks; whether the game uses F10 itself (M-Q1 check); alt-tab while open.

### 12.6 Phase M3: more live settings

By the table's "applies" column, likely: **now**: HUD layout and `MaxAspect` (vertex placement per frame), `HudMouse`, the `[FontFixes]` and `[Fixes]` switches read per frame, `EaxNotice`; **next screen / fonts redrawn**: `[Fonts]` faces; **next area**: HD textures (`[Textures]`); **restart**: `[Display] Mode`, the widescreen patch, `PathfindingFix`, DXWrapper's settings. Each one tested on its own before it is offered live.

### 12.7 Open questions (menu)

- **M-Q1:** which key (F10 proposed; check the game's own use of F-keys).
- **M-Q2:** pause the game while the menu is open (stop its input only, or also its time)?
- **M-Q3:** changes kept for the session until Save, or saved at once?
- **M-Q4:** which settings to offer first (proposed: the `[Text]` sizes, then `[Fonts]`, then HUD).
- **M-Q5:** the menu's look (plain dark panel first; a game-styled frame later, original art only).

### 12.8 Risks

- Re-scaling fonts the game is using mid-frame: done only between frames (at EndScene), with the same checks the text hook uses.
- Hiding keys and clicks from the game: the game reads the keyboard through DirectInput too (to check); a key the game sees while the menu is open could act in the world.
- The menu drawn in the wrong pass or bucket (smoothed, or under other sprites; RENDERER_API "Filtering by bucket"): drawn last at EndFrame like the EAX notice.
- Memory: one panel texture; nothing allocated while the menu has never been opened.

### 12.9 Phase M2b: mouse control (plan, 2026-12-09; user: "write the plan first, do not build yet")

**Why.** The menu is keyboard-only. Since the depth fix (12.5, DEVLOG "settings menu drawn on top") the game's cursor is drawn under the panel, so the mouse is no use while the menu is open. The user asked whether the mouse could control the menu too.

**What is already there (no new hooks needed).**
- The cursor position: the game reads the mouse through DirectInput into its cursor block `0x3559114` {x, y, z, buttons} in **screen pixels** (0..W-1, 0..H-1). The DLL's `di_get_state` (dinput_mouse.inc) sees every read. While the menu is open the game's buttons are already cleared there (`g_smBlock`), but the cursor still moves, so the position stays current.
- Where the cursor is drawn: in menus where the game has it; in gameplay with the HUD mouse (`ui_hud_mouse`, `HudMouse=1`, wider than 4:3) at the real mouse, i.e. game position + (`g_hmDX`, `g_hmDY`). So the menu's pointer = `EXE_CURSOR` + (`g_hmDX`, `g_hmDY`), both zero in menus.
- The buttons: `di_get_state` / `di_get_data` read them before clearing them for the game (`g_diDown`, `g_diPress` today only with `Log=1`; to be kept always while the menu is open). The wheel: `lZ` of the same state (`st[2]`), `DIMOFS_Z` (offset 8) in buffered data.
- The cursor sprite: caller `0x4A9195` (`C_SPRITE`), one 6-vertex quad 32 x 32 canvas units (`ui_flush` already recognises it: `cursor = ...w > 31.5f && w < 32.5f...`), placed by our layout. Its material and final vertices are available at the flush.

**Design.**
1. **Cursor on top.** While the menu is open, `ui_flush` keeps a copy of the placed cursor quad (6 vertices as 32-bit words, its bucket, material and draw argument). `sm_end_frame` draws it again after the panel, at depth 0 (the same way as the panel, so it wins the depth test). The game's own copy stays under the panel. If no cursor was seen this frame (some screens hide it), none is drawn. Only one quad: no memory beyond 220 bytes.
2. **Hit testing.** `sm_draw` already computes every piece's place in layout pixels (2160-line design, scale `g_smS`, corner `g_smX0/Y0`). A plain-C helper `sm_hit(px, py)` maps the pointer back to layout pixels and returns what is under it: a row (label area), a slider's left cap, its right cap, its rail (with the value at that x, the inverse of `sm_knob_x`), the knob, the Close or Undo button, inside the panel, or outside.
3. **Actions** (as decided by the user, 2026-12-09, MQ-1 to MQ-4).
   - Hover over a row: only highlights it (the row highlight moves there, as Up/Down would; nothing changes).
   - **Values change only by dragging the knob** (MQ-2): a left press on a row's knob, then drag; the value follows the pointer and **snaps to steps of 10** (MQ-1). Text resizes live while dragging (`ls_now` path without the ini write); the ini is written once at release (one `WritePrivateProfileStringA`, so no file churn). A press anywhere else on a row (label, rail, caps) does nothing to the value. No wheel, no cap clicks, no rail jump, no right-click "follow" with the mouse: those stay on the keyboard (Left/Right, Delete).
   - Dragging the knob of a row that "follows" gives it its own size (as Left/Right does from "follows").
   - Click outside the panel: nothing (MQ-3).
   - ~~Undo and Close buttons~~: mocked up (2026-12-09: the options screen's button plates, `optbmd.b16` 74-184 x 176-216, hover `optbld.b16` 100-210 x 176-216), then **dropped by the user** the same day. Undo and close stay on the keyboard (Backspace, F10/Esc).
   - **Scroll bar and wheel** (user, 2026-12-09, instead of the buttons): the list scrolls inside the panel, with a scroll bar on the panel's right made from the item description's own scroll bar (the inventory page `data\exatru.b16`: the track, a cream line with an orange edge at texels about 170-187 x 104-255, continued on the page below; the thumb, the small brass block at 176-185 x 124-135, the piece `ScrollThumbOnTop` already knows). The thumb's length and place show which part of the list is in view; dragging it scrolls (as `DragScrollBar` does for descriptions); the mouse wheel scrolls up and down (DirectInput `lZ` / `DIMOFS_Z`, hidden from the game while the menu is open); Up/Down keep the selected row in view. The bar is shown only on a page with more rows than fit (12.10: the panel is 88 % of the screen tall, about 18 rows); with today's 18 text sizes it is hidden.
4. **The game.** Unchanged from M2: while the menu is open the game gets no buttons and no wheel (the wheel also cleared, so nothing zooms or scrolls behind the panel); it still gets the movement, so its cursor moves. After closing with a click, the button stays hidden from the game until it is let go (as the keys today), so the closing click never lands in the game.
5. **Key help:** replaced by the info area's key prompts (12.10); mouse hints only once the pointer moves.

**Phases.**
| Step | What | Exit check |
|---|---|---|
| B0 | Logging: with `Log=1` while the menu is open, one `settings menu: pointer` line when the pointer enters a new piece (`sm_hit` result, screen and layout coordinates) | the user moves over rows, caps, knob, buttons in a menu screen and in gameplay with `Hud=extended`; the log names the right piece each time |
| B1 | Cursor on top (design 1) | screenshots in the main menu, options, inventory, gameplay: the cursor drawn over the panel at the same place as the game's (no offset), the game's own hidden under it |
| B2 | Hover highlight (3) | the highlight follows the pointer over rows; clicks elsewhere change nothing; the game never reacts (no clicks or zoom behind the panel) |
| B3 | Drag the knob, steps of 10, one ini write at release | dragging resizes text live; the ini has one change per drag (log counts) |
| B4 | **Mockup first** (scroll bar from `exatru.b16`, mouse help line), then the scrolling list, the bar (thumb drag), the wheel | user approves the mockup; the wheel and the thumb scroll the list, Up/Down keep the selection in view, the game never sees the wheel |
| B5 | Replay test: `sm_hit` in plain C (pieces by coordinates at 1080p and 4K, the knob's value from the pointer as the inverse of `sm_knob_x`, snapped to 10), wiring checks (cursor copy, button/wheel hiding) | ALL PASSED |

**Questions for the user.**
- **MQ-1 (answered, user 2026-12-09):** drag values snap to 10.
- **MQ-2 (answered):** hovering only highlights a row; values change only by clicking the knob and dragging it.
- **MQ-3 (answered):** a click outside the panel does nothing.
- **MQ-4 (answered, then changed):** Undo/Close buttons were mocked up and then dropped (user): a scroll bar and the wheel instead.
- **MQ-7 (answered, 2026-12-09):** the panel is taller (user: "not so truncated"): 88 % of the screen height, one height for every page (no jumping when the category changes); rows in view follow from it.
- **MQ-8 (default proposed):** wheel step one row per notch.
- **MQ-5 (superseded):** the key help became the info area's key prompts (12.10).
- **MQ-6 (user unsure; default proposed):** hide the game's own cursor while the menu is open and draw only ours on top: one cursor on screen, and no second cursor showing through if the panel is later made see-through (the opacity setting below). Checked in B1 screenshots; easy to change back.

**Risks.**
- The cursor's screen place differs by mode (menus, gameplay with the HUD mouse, conversations, the extended HUD): B0 checks each before anything acts on it.
- A cursor quad copied after the layout moved it must be the final one (taken at the last flush before EndFrame); a cursor drawn in a later pass of the same frame would be missed (then: take it at whichever flush sees it last).
- The wheel: whether the game reads `lZ` at all is unknown; clearing it is harmless either way.
- Dragging resizes fonts every frame the value changes: `tx_live` per step was fine in M1 (one change per key press); a fast drag may change 10-20 steps a second. If that stutters, apply at most every 100 ms while dragging and at release.

**Later (user, 2026-12-09):** the panel's opacity (now 93 %) as a setting, in the ini and in the menu, once the menu holds more than text sizes.

### 12.10 Phase M2c: the tabbed menu (design approved 2026-12-10)

**Why.** The user's aim (2026-12-09): one in-game Soulbringer Modern menu holding every setting that can be changed while playing, so the ini need not be edited with the game closed; **as modular as possible, no hard-coded tabs**. Mockups (made from the player's own game pages, never committed: they contain game art): `C:\Users\ExoJag\Documents\soulbringer-github\settings-menu-mockups\` (`settings_menu_interface/text/fixes_4k.png` and `_1080.png`, the drawing script in `script\mock5.py`). The path there: buttons (Undo/Close, mocked up and dropped), a scroll bar, a title bar with a close button, fixed tabs, then the sliding strip and the info area below.

**Layout (top to bottom, 4K design units; everything scales with the screen like today's panel):**
1. **Frame:** the quit box's frame (`qu.b16`) as in M2. The rails each side of the centre ornament are tiled **outwards from the centre** (mirrored), so both halves match (user, 2026-12-09: the bumps met the ornament unevenly when tiled from the left corner).
2. **Title bar** (84 high), starting just below the frame's top rail (so nothing is cut off): "Soulbringer Modern" in Soulbringer Uncial, "settings" small after it; an even orange gradient **from border to border** (one column of the quit box's glow stretched, under the frame); a gold rule under it; a **close button** at the right: a dark square with a gold border and a gold X (click = close, as F10/Esc).
3. **Tab strip** (92 high): a **sliding strip** of categories, as many as fit (about 5 at 4K); the open tab lit (the selected-row glow, pale label, gold outline joining the page). At the ends, **key prompts**: **◀ Q** on the left and **E ▶** on the right, each shown only when more categories lie that way. Under the tabs a row of **dots**, one per category: the open one pale, the ones in view gold, hidden ones dark. Keys Q / E (also PageUp/PageDown, Ctrl+Tab), mouse: click a tab or an end arrow.
4. **Page:** section headings (gold, Uncial, with a thin rule after them) and rows (68 high) of three kinds:
   - **slider** (numbers: sizes, seconds, pixels): the options screen's slider as in M2; value right-aligned; a "follows" note where a value comes from the level above;
   - **choice** (lists: HUD layout, fonts, aspect, menu key): `◀ value ▶` in a dark box with a thin bronze border, Left/Right or a click on an arrow;
   - **switch** (on/off): an `Off | On` pair, the active half lit with the glow and a gold border; Left/Right or a click.
   The scroll bar (12.9) at the right only when the page has more rows than fit.
5. **Info area** (250 high, anchored above the bottom rail; user, 2026-12-09: the title bar's gradient **mirrored at the bottom**, from a gold rule down to the frame): about the highlighted row:
   - its **name** (Uncial) and **tags**: `default: <value>` (pale gold), `changed` (gold, when it differs from the default), `experimental` and `next start` (orange: applies only when the game is started again);
   - its **description**, up to three lines, **read from the comments above its key in the player's `SoulbringerModern.ini`** (the shipped ini already describes every setting; one source of text, and a new setting brings its own help); a choice shows the line for its **current value** (e.g. HUD layout: the `extended = ...` line), so it changes while cycling; fallback when the comments are missing: a short built-in line, or nothing;
   - a thin divider, then **key prompts** drawn as key caps (arrows as drawn arrows), **fitted to the row's kind**: slider `◀▶ -10/+10`, `Shift fine`, `Del follow`; choice `◀▶ change`; switch `◀▶ switch`; always `▲▼ choose`, `Q E category`, `F10 close`. Mouse hints only once the pointer moves (to be mocked up with M2b).
6. **Height:** the panel is **88 % of the screen height** (1900 at 4K), the same on every page; the rows in view follow from it (18 at 4K, so all text sizes fit without scrolling).

**Modular by design (the user's requirement).** The menu is driven by one **page table**: each page a name and a list of rows; each row the ini section and key, its kind (slider: min/max/step/unit; choice: the value list and display names; switch), an optional heading, an optional parent (for "follows"), and flags (`next start`, `experimental`). The tab strip, dots, prompts, scrolling, saving, the info area and Stock handling all work from the table; a new category or setting is a table entry, the drawing code unchanged. The text sizes (`ts_key`) become the first page's rows. `[Debug]` stays out of the menu. The categories in the mockup (Interface, Text, Fonts, Font fixes, Graphics, Textures, Sound, Fixes) are an example; which settings go on which page, and which apply live vs at the next start, is decided per setting when M3 adds them.

**Live vs next start.** A setting the DLL can apply live (M0/M1: the 14 switches, `Hud`, `MaxAspect`, text sizes) changes at once; the rest are written to the ini at once and tagged `next start`. Nothing in the menu restarts the game.

**Memory (memory-efficient fixes).** Still one texture: the frame and control art and the text strips in the shared slot `0xF0`; text strips are rendered only for the open page and the info area (re-rendered when the page or the highlighted row changes), not for every page; the page table is static data. Nothing is allocated while the menu has never been opened. To check at build time: whether one page plus the info area still fits the slot's free rows at 4K (today 895 of 1024 for the text sizes); if not, the info area's text gets its own strip area or the strips are made at a lower scale.

**Phases.**
| Step | What | Exit check |
|---|---|---|
| C0 | Page table + tab strip (keys only), text sizes as the first page, a second small page (e.g. Interface: `Hud`, `MaxAspect`, `CursorSize`) to prove the table | Q/E change pages; the strip slides and shows its prompts and dots; everything else as M2 |
| C1 | Choice and switch rows; live vs `next start` | each kind changes and saves its key; `next start` keys written but not applied |
| C2 | Info area: name, tags, description from the ini comments, key prompts by row kind | the right text for each row and for each value of a choice; fallback when a comment is missing |
| C3 | Title bar, close button, bottom band, 88 % height, mirrored rails | screenshots match the mockups at 4K and 1080p |
| C4 | Mouse (M2b B0-B3 on the new layout): tabs, end arrows, switches, choice arrows, knob drag, scroll bar, wheel, close button | as 12.9 |
| C5 | Replay tests: the page table (every row's key exists in the shipped ini and is in a Stock list), info text read from the ini, layout numbers at 1080p/4K | ALL PASSED |

**Questions (to settle before or while building).**
- **MD-1:** which categories, in which order, and which settings on each (proposed: start with the mockup's eight, fill them in M3).
- **MD-2:** a page with few rows leaves space below: keep one height for all pages (as mocked up, no jumping) or fit each page?
- **MD-3 (answered, user 2026-12-10):** the menu key's own row is `next start` (written at once; the key that closes the menu never changes under the player's fingers).
- **C1 as built (2026-12-10):** rows are `SM_HEAD`/`SM_SL`/`SM_SW`/`SM_CH` entries; a choice's options are one string `value=Shown|value` (an ini text that is none of them is shown as it is, and Left/Right then go to the last/first option); whether a row is live is not in the table but asked from `live_settings.inc` (`ls_is_live` + `ls_need`), so a live setting whose part was off at start shows `next start` too. Switch: Left = Off, Right = On, Enter toggles; choice: Left/Right previous/next (wrapping), Enter next; both take presses only. Pages for now: Interface, Text, Font fixes, Fixes (the other mockup categories come with M3). Undo keeps each key's ini text.
- **MD-4 (built as proposed, C2 2026-12-10):** descriptions from the ini comments; a player's ini without them shows the name and tags only.

### 12.11 Menu speed (measured 2026-12-10; the user: "going in small increments")

The menu's cost is measured with `Log=1`: one `settings menu: timing` line a second while it is open (frames, frame gap, menu work, panel draw, redraws, ini write, apply, upload), and one `settings menu: part redraw` / `page redraw` / `full redraw` line per redraw with its pieces (values, name and tags, ini read, wrap, description, key prompts) and the GDI work (font objects made, glyph metrics, glyph bitmaps). While the menu rests it costs nothing (menu work under 0.1 ms, panel draw about 0.05 ms, 60 frames a second at 4K).

| Step (build) | Value change | Page change | Opening |
|---|---|---|---|
| Start, session 25820 (`d6c94fa2bb7c`, measuring only) | about 68 ms (redraw 59 + upload 9) | about 60 ms | about 200 ms |
| Letter widths remembered (`3427d74a66df`) | about 16 ms (redraw 6-13 + upload 8-9) | about 60 ms | about 62 ms |
| Page strips only (`c398cf7567e0`) | as above | 39-47 ms (redraw 24-32 + upload 13-15) | as above |
| Glyph drawing without divisions, one GDI call a glyph (`e54c1eae6c30`) | about 16 ms (redraw about 7 + upload about 9) | about 30 ms (redraw about 19 + upload 11-15) | about 52 ms (redraw 33 + upload 18.6) |

Also built: a slider step is shown at once and written and applied only once it has rested 0.2 s or the key / button is let go (applying a text size costs 12-14 ms: the game's fonts are scaled again); the faces stay open while the menu is open; a strip's gaps are cleared around it (no stray dots).

**Measured again 2026-12-11** (sessions 4240, 15272, 11656 at 4K, build `2194bff48cca`; 450 part redraws, `Log=1`). While the menu rests it still costs nothing. Every change of a value, and every change of the selected row, costs one frame of about 24 ms of our work: a part redraw (median 10.4 ms, up to 19.5) and its upload in the same frame (median 13 ms, about 620 of 784 rows, up to 15). With v-sync at 60 Hz a frame over 16.7 ms is shown for 33 ms, so each change drops one frame (frame gap max 29-31 ms in those seconds). A slider step then adds the write (0.2 ms) and apply 0.2 s later (1.5 ms; 5-7 ms for a text size, whose fonts are scaled again).

| Piece of a part redraw | median | what it draws | changes on a slider step? |
|---|---|---|---|
| Description | 5.1 ms (up to 13) | up to three lines of the row's text | no |
| Key prompts | 2.3 ms | about 12 fixed words chosen by the row's kind | no |
| Name and tags | 1.6 ms | the row's name, `default: ...`, `changed` / `experimental` / `next start` | only `changed`, when it appears or goes |
| Choice values | 1.1 ms | the value of every choice row on the page | only the changed choice's |
| ini read, wrap | 0.1 ms | | |

About 229 glyph bitmaps per part redraw, so about 40 us a letter: drawing letters is nearly all of the redraw. A slider's number comes from the digits strip, so for a slider step almost nothing on the texture really changes. Moving the pointer over the rows changes the selected row each time it crosses one (up to 13 part redraws a second, sessions 4240/11656): this is the stutter felt while moving the mouse over the panel. The upload looks like about 5 ms fixed plus about 12.5 us a row (1024 rows 17.6-18.6 ms, about 620 rows 13 ms).

Not ours: the game's main menu runs at 50 frames a second (20.0 ms, with or without our panel; 50 mouse reads a second there), gameplay at 60.

**Built 2026-12-11 (ideas 1-3, build `08e69a979f6c`; measured in game, session 24064, 134 menu seconds, vs the 100 before):** worst frame a second (seconds without a full or page redraw) median 30.7 ms -> 16.8 ms, max 36.8 -> 22.9 ms; seconds with a dropped frame (over 25 ms) 78 % -> 0 %; part redraws 4.5 -> 1.5 a menu second (max 27 -> 12 a second, 415 pointer row crossings), median 10.4 -> 6.1 ms; uploads 641 -> 546 rows, 13.2 -> 11.4 ms. **Atlas room:** rows used rose with the four shared tag strips (Text 678 -> 694, Font fixes 707 -> 747; Interface 775, About 782 of 784): two rows from the 90 % fallback; idea 6's reserved band or smaller tags would need room first. the tag words drawn once with the shared strips (`g_smTagS`, `sm_info_tags`) and a slider or switch change of the row on screen only picks tags (`sm_set_ex`); the info area follows a key or click at once and the pointer after `SM_HOVER_MS` (100 ms) on a row (`g_smInfoRow`, `g_smSelNow`; also no second redraw after a click, which the old check did); a part redraw's upload waits for the next frame (`g_smUpWait`) while the set on screen (`g_smI`, the strips as one `SmInfo`) is kept and replaced by the new one (`g_smHeld`, `g_smHeldVal`) at the upload, so the screen never shows new strip places over old pixels; a second part redraw while one waits uploads in its own frame (no starvation). About 1.2 KB more static memory.

**Ideas** (largest expected gain first; each a small step with its own in-game measurement; the memory rule applies):
1. **(built)** **The texture is the cache: nothing redrawn for the same row.** A value change of the selected row draws only what really differs: a slider step nothing (no redraw, no upload: about 24 ms to about 0), a switch or choice only its value strip. For that, the fixed tag words (`changed`, `experimental`, `next start`, `DXWrapper not installed`) are drawn once with the strips every page shares (like `Off`/`On`/`next start` today), so showing or hiding `changed` is only a quad. Replaces the old idea "redraw the info area only when its tag set changes". No new memory.
2. **(built)** **The info area follows the pointer once it rests.** With the mouse, the selected row's highlight moves at once (quads), but the info area is drawn only after the pointer has stayed on a row for about 100 ms, or at a click; keys keep it immediate. Sweeping the mouse over the panel then costs nothing instead of up to 13 redraws a second.
3. **(built)** **Redraw and upload in different frames.** Today both run in one frame (about 24 ms, a dropped frame). Upload in the next frame instead: two frames of about 10-13 ms may both stay within 16.7 ms. A small change in `sm_frame_do`, no memory; it also helps everything still left after 1 and 2 (row changes by key, page changes).
4. **Key prompts from fixed strips.** The prompt words (`fine`, `follow`, `change`, `switch`, `choose`, `category`, `undo`, `close`, `Shift`, `Del`, `Backspace`, the menu key's name) are one small fixed set: draw them once with the shared strips and pick them by the row's kind; `-10 / +10` from the digits strip (add `-`, `/`, `+` to `SM_DIGITS`). Saves about 2.3 ms in every info redraw; the same for the `default:` word, its value then from the digits strip or `On`/`Off`.
5. **Only the changed choice's value.** `sm_render_dyn` draws every choice row's value at every part redraw (about 1.1 ms on pages with choices); keep their strips and draw only the one that changed (or all of a choice's options once with the page, if the atlas has room).
6. **Upload: measure, then shrink.** First split the upload's time into Lock, copy, Unlock and `Load` (`Log=1`). Then: lock only the written rows (a rectangle to `Lock` instead of the whole 1024 x 1024 surface: under DXWrapper's `Dd7to9` a whole-surface lock may copy all 4 MB); after 1-5 a change writes far fewer rows. Separate bands (old idea 2) only if `Load`'s fixed cost is small, else one band reserved for the changing strips (old idea 4: needs a height budget, the Text page uses up to 728 of 784 rows at 4K, and a fallback).
7. **Faster letters for the description.** About 40 us a letter with one GDI glyph call each. Drawing a whole line with one `ExtTextOut` into a small grey DIB (GDI caches its glyphs) and copying its coverage could be several times faster: one line's DIB is about 60 KB at 8 bits, made while the menu is open and freed when it closes. To measure against `fr_glyph` first; the outline-style shadow stays ours.
8. **Apply only the changed setting.** `ls_now` reads every live setting again (about 50 ini reads, 1.5 ms) after each write; the menu knows which key changed and could set just that one (text sizes keep their 5-7 ms: the game's fonts are scaled again).
9. **One font object per size** (old idea 5): 3-4 fonts made per part redraw now; keep a handle per face and size used. Perhaps 1 ms; less after 1, 2 and 4.
10. **Keep the texture between openings** (old idea 6): opening still costs about 57 ms (full redraw 31-38 ms + upload of all 1024 rows 18 ms). With a check that the surface was not lost, an opening would draw only the changing strips.
11. **Apply text sizes when the menu closes** (not proposed): would lose the live preview, which the user wants.
12. **Cache glyph bitmaps** (not proposed): hundreds of KB, against the memory rule; ideas 1, 4 and 7 get most of the gain without it.

Suggested order: 1 and 2 (the stutter on value changes and on mouse movement), then 3, then measure; 4-6 only if a change still drops a frame. **Decided (user, 2026-12-11): menu speed work stops here** after 1-3 (value changes smooth). Left as they are: a page change (redraw about 19 ms + upload about 15 ms in one frame, 36-42 ms; would gain from idea 3 extended to page redraws and idea 6) and the opening (about 57 ms, idea 10). Free atlas room (2 rows left) before M3 adds rows.

### 12.12 Phase M2d: Sound, Textures and Graphics tabs (plan, 2026-12-11; user: "start by adding the other menu tabs such as Sound and Textures; a Graphics tab that taps into DXWrapper, e.g. anti-aliasing")

Three new pages in the same table (`sm_pages`), after Fixes; the tab strip already slides (5 in view), so 7 pages fit. Every new row is "next start" unless `live_settings.inc` applies it; nothing here is made live in this phase (M3).

**Sound** (`[Sound]`, SoulbringerModern.ini): `EaxNotice` slider 0-60 s (0 = never), step 1, unit s. Room for DSOAL / OpenAL Soft options later (their own `alsoft.ini`), not in this phase.

**Textures** (`[Textures]`, SoulbringerModern.ini; read at the game's texture creation, so "next start"): `Interface`, `World`, `Compress`, `DiskCache` switches; `CacheMB` slider; `MaxSize` choice 1024 / 2048 / 4096; `ReserveMB` slider. `PackDir` is a folder path: not editable in the menu (shown nowhere; the ini keeps it).

**Graphics** (two files):
- `[Display] Mode` (ours, the display module): choice Borderless / Windowed / Exclusive.
- DXWrapper (`dxwrapper.ini` in the game folder, `[d3d9]`; DXWrapper reads it only at start, so every row is "next start"; documented on DXWrapper's wiki, Configuration page):
  - `AntiAliasing`: choice Off (0) / Highest (1) / 2x / 4x / 8x / 16x. Wiki: can cause artifacts or missing surfaces in games that do not expect it: experimental.
  - `AnisotropicFiltering`: choice Off / Highest / 2x / 4x / 8x / 16x. Wiki: little visible effect when the game sets its own filtering; costs frame rate on integrated graphics (TEXTURE_LOADER_PLAN 9.10).
  - `EnableVSync`: switch (shipped on).
  - `ShowFPSCounter`: choice Off / Top left (1) / Top right (2) / Bottom right (3) / Bottom left (4) (the wiki's value meanings are unclear: check in game).
  - Not offered: `LimitPerFrameFPS` (60 is required: the game runs too fast above it), `SingleProcAffinity` (required), `Dd7to9`, `LoadPlugins` and the rest of DXWrapper's file (compatibility settings).

**How the menu handles DXWrapper's file:**
- Rows get a file field: values are read from and written to `dxwrapper.ini` (`GetPrivateProfileIntA` / `WritePrivateProfileStringA`, kernel32, already imported); writing replaces only that key's line. If the game folder has no `dxwrapper.ini` (DXWrapper not installed: the player's own `ddraw.dll`), the Graphics page shows the DXWrapper rows dimmed with "DXWrapper not installed" and does nothing.
- Descriptions: `dxwrapper.ini` has no comment above each key, so the menu's descriptions for these rows come from a short table in the code (one or two sentences each, from the wiki); our own rows keep reading SoulbringerModern.ini's comments.
- Undo (Backspace) and "changed" work the same; the default shown is the shipped `dxwrapper.ini`'s.
- `[Debug] Stock`: DXWrapper's settings are not ours and Stock does not touch them; the replay's Stock check lists them as "another program's file" (a fourth list). The menu stays off under Stock as now.

**Decided (user, 2026-12-11):** G1 the menu writes any `dxwrapper.ini` in the game folder, the player's own too (only the changed key's line is rewritten); G2 all four groups: anti-aliasing, anisotropic filtering, v-sync and the FPS counter, and `[Display] Mode` on the Graphics page; G3 tab order Graphics, Interface, Text, Font fixes, Fixes, Textures, Sound. G4 (2026-12-11, after D1): DXWrapper keeps every graphics option (anti-aliasing, anisotropic filtering, v-sync, the FPS counter and the frame cap); our renderer does not set them itself. Weighed: anisotropic filtering and an FPS counter could be done at the Direct3D 7 level (any wrapper, live, filtering chosen per draw, the same mechanism as `docs/OPTIONS_SCREEN_SHARPNESS.md` section 6), anti-aliasing and v-sync only at DXWrapper's Direct3D 9 device. G5 (2026-12-11, after D2): the Graphics rows stay "next start" (the player restarts the game); no live switching: anti-aliasing and v-sync would need a Direct3D 9 device reset (DXWrapper's fragile path, KNOWN_CRASHES #3), the FPS counter and anisotropic filtering a patch of DXWrapper's internal settings for one exact build, a live display-mode change its own display-module project; no extra "restart to apply" line (the row's "next start" tag is enough).

**Questions asked:** G1 whether the menu may write a `dxwrapper.ini` the player had before installing (not ours: `install.bat` left it alone), or only the one we installed (`SoulbringerModern\dxwrapper.installed`); G2 the Graphics rows (above) and whether `[Display] Mode` belongs there; G3 the order of the tabs.

**Steps:** D1 Sound and Textures pages (rows only, SoulbringerModern.ini; **built 2026-12-11**: Textures with headings "HD texture pack" / "Quality" / "Memory and loading", `CacheMB` 0-1024 MB step 16, `ReserveMB` 0-1024 MB step 32, a new slider unit "MB"; Sound `EaxNotice` 0-60 s; all "next start"; replay ALL PASSED; checked in game at 4K, session 5036: atlas at most 716 of 784 rows, the 6-page strip right; `EaxNotice`'s ini comment shortened to fit the info area's three lines); D2 the file field and the Graphics page with `[Display] Mode` and the DXWrapper rows (**built 2026-12-11**, with D3's descriptions table; without a `dxwrapper.ini` the rows show the defaults and write nothing; replay ALL PASSED; first in-game run, sessions 25400/2116: page right; fixed after it: description lines split to fill a texture row (text had dropped to 90 % with 7 tabs) and the game's cursor parked on an empty HUD spot while the menu is open (no interact cursor over objects behind the panel); both checked in game, sessions 17076/11924); D3 descriptions table (done with D2), the dimmed "not installed" state (**built 2026-12-11**: label dim, control veiled, "not installed" tag, keys and clicks ignored; not seen in game: with DXWrapper present and its ini missing the game does not start; accepted by the user); **About tab** (user, 2026-12-11, before D4): the last tab, rows of kind `'a'` (version, made by, home page, bundled tools, fonts, thanks; details in the info area), built and checked in game 2026-12-11; D4 replay tests (rows vs the shipped `dxwrapper.ini`, the Stock list) and docs (ini, SETTINGS.txt, README) (**done 2026-12-11**: the tests came with D2; README "Settings" and dist/README.txt name F10 and the tabs, SETTINGS.txt section 3 lists the four DXWrapper keys the Graphics page writes, the shipped MenuKey comment names every page and dxwrapper.ini): **M2d done**. Each step built, tested in game, then committed when the user says so.
