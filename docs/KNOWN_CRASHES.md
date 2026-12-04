# Known crashes

Every game crash seen while play-testing, one entry each: where it happened, what Windows recorded, what the analysis found, and its status. Started 2026-12-01; the user is play-testing through the game and records every crash here (user, 2026-12-01). Fixes are decided per crash; nothing listed here is worked around yet unless its entry says so.

---

## How to record a crash

1. **Right after the crash, before starting the game again:** note the time, where you were (area, NPC, what you just did: a conversation, an area change, a fight, a menu), and whether it can be repeated.
2. **Keep the save** you played from (copy `data\save\` somewhere safe: a crash that comes from the saved state can only be repeated from it). The autosave `data\save\save-1` is written when you enter an area. **Never delete the slot folders** (`data\save\save-2`, `save-1`, `save0` … `save6`): the game writes a save to `data\s_ai.sav`, `s_main.sav`, `s_script.sav` and then into its slot folder, and cannot create the folder; without it the save is listed in the load menu but its files never reach the slot (seen 2026-12-01: the folders were deleted, the 22:52 save stayed only in `data\s_*.sav`).
3. **Windows' crash record**: in PowerShell,
   ```powershell
   Get-WinEvent -FilterHashtable @{LogName='Application'; ProviderName='Application Error'} -MaxEvents 20 | Where-Object { $_.Message -match 'Soulbringe' } | ForEach-Object { $m = $_.Message; [pscustomobject]@{ Time = $_.TimeCreated; Module = ([regex]::Match($m,'Faulting module name: ([^,]+)').Groups[1].Value); Code = ([regex]::Match($m,'Exception code: (\S+)').Groups[1].Value); Offset = ([regex]::Match($m,'Fault offset: (\S+)').Groups[1].Value); Pid = ([regex]::Match($m,'Faulting process id: (\S+)').Groups[1].Value) } } | Format-Table -AutoSize
   ```
   gives the faulting module (the game exe, `ai.dll`, our `D3d7Lib.dll`, DDrawCompat's `ddraw.dll`, DSOAL's `dsound.dll` …), the exception code and the offset inside that module. The process id (hex) names the session's log: `SoulbringerModern_SoulbringeVCnoeax_<pid in decimal>.log`.
4. **The mod's log** (`[Debug] Log=1`, in `SoulbringerModern\logs\`): its last lines show what the game was doing (screens, text, texture loads).
5. A crash in **our DLL** (`D3d7Lib.dll`) is ours to fix first; one in the game's own modules may still be made more likely by the mod, so the deciding test is the same spot with the feature in question off, then with `[Debug] Stock=1`, then without the mod.

Entry template:

```
## <short name> (<module> + <offset>)
- First seen / last seen / times:
- Where: <area, NPC, action>; repeatable: yes/no/unknown
- Windows: <module>, <exception code>, offset <offset>, fault bucket <n>
- Settings: <HD textures on/off, Compress, Stock, ...>; logs: <pids>
- Analysis:
- Status: open / worked around (<how>) / fixed
```

---

## 1. `ai.dll` + `0x32B54`: pathfinding reads a freed node (the Guard Captain; the area after his quest)

> **Attributed to DDrawCompat; work paused (user, 2026-12-02).** Every one of these crashes was under DDrawCompat (narzoul). Without a wrapper (Windows 7 compatibility mode) and with DXWrapper the game did not crash in the same places, so the user attributes the crash to DDrawCompat. DXWrapper is bundled instead (from 0.2.0-beta.4), the crash is no longer a known issue in the README, and **all work on fixing it in `ai.dll` is paused**: no guard, no writer hunt, no DX6 move for it. The analysis below is kept for reference; if the crash comes back under DXWrapper, record it here and pick it up again.

- **Seen:** 2026-11-20 17:02 (before HD textures existed), 2026-12-01 17:35 (pid 19836, HD textures uncompressed, 29 minutes in), 17:56 (pid 28236, HD textures compressed, 2.5 minutes in), 18:41 (pid 21892, **HD textures off**), 22:53 (pid 14932, **a new playthrough**, HD textures compressed from `HDTextures\`, 12 minutes in). Same fault bucket (244567984) each time.
- **Where:** at the **Guard Captain's conversation** in one area, right after that area is loaded (the log shows the same area load, the same gameplay screen, the "Guard Captain" label, the conversation screen, then the crash). Repeated every time it was reached from the saves of that playthrough, and **again in a new playthrough** (pid 14932, 2026-12-01 22:53): the "Guard Captain" label, later an area load (65 new textures, slots `30`-`36`, `6E`-`6F`), the same gameplay screen `1D5EAE24`, a few left/right clicks in the world (walking: a path search) and the crash about 5 seconds after arriving. So it is reproducible: **entering that area after getting the guard's quest and moving there.** **Saved state just before it:** the game's save of 22:52:37 ("second test. got quest frm guard") is backed up in `soulbringer-testfiles\crash-saves\2026-12-01_ai32B54_pid14932\` (`s_ai.sav`, `s_main.sav`, `s_script.sav`, `save.dat`) and copied into slot `save1` (see "How to record a crash", point 2, for why it was not in a slot).
- **Windows:** `SoulbringeVCnoeax.exe`, faulting module `data\ai.dll`, exception `c0000005` (access violation), offset `0x32B54`.
- **Not caused by:** HD textures (crashes with them off), memory (900 MB free at the crash in session 28236; free memory flat in every session), the frame rate (capped at 60 by DDrawCompat in every session). Whether Soulbringer Modern plays any part at all is untested (`Stock=1` / without the mod at the same spot).

### What happens

`ai.dll` is the game's AI module (`data\ai.dll`, 581,632 bytes, SHA-256 `39ca26b8275f37a9c4a37bf3f483bff992a304c3d02ecca989404d829211c37f`, one export `exchangeinterfaces`). The crash is in a pathfinding function (`0x10032A40`, a method with five arguments) that answers whether a character can get from one navigation point to another:
- the object holds a node count, the nodes' positions and a table of pointers to the nodes;
- for two ordinary nodes it compares their positions; for special ones (index 0 or 1, or past the end of the list) it takes the nodes' pointers from the table **without checking them**, tests the link, and then reads a flag byte of the node: `mov al, [edi+0x18]` at `ai.dll` + `0x32B54`;
- when that node has been freed by the game (most likely by the area change just before), its memory is gone and the read is an access violation;
- the function's answer: 0 = the points connect, anything else = not usable; its three callers drop unusable links and go on.

### GOG's fix for it is incomplete

GOG's compatibility patch (`patch.dll`, shipped with the GOG and Steam versions) already hooks this function, unless `SkipAiFix` is set to 2 or more in `%APPDATA%\GOG\SoulBringer\Config.ini` `[Misc]` (absent = the fix is on). It returns "not usable" for a node pointer that is **null** or the debug heap's **`0xBAADF00D`**, and a helper calls a pointer valid when it lies above the stack and is not `0xBAADF00D` or -1. A pointer to **freed** memory passes both checks and reaches `0x32B54`; when the helper rejects the other node, GOG's hook even jumps straight to `0x32B54`. GOG's hooks are at `ai.dll` + `0x32B09`, `0x32B0F`, `0x32B14`, `0x332EB`, `0x33332`, `0x3333B`, `0x37F80`, `0x37F87`, `0x173D7` (handlers in `patch.dll` at `0x10001070`, `0x100010A0`, `0x100010C0`, `0x100010F0`, `0x10001110`).

### Possible workaround (not built; the user's decision, 2026-12-01, repeated after the crash came back in a new playthrough: document only, keep play-testing)

A guard in Soulbringer Modern's DLL at `ai.dll` + `0x32B54` (8 bytes `8A 47 18 25 C0 00 00 00`, checked before patching; GOG's hooks are around it, not on it): a jump to a check of the node pointer (`IsBadReadPtr(edi, 0x1C)`); readable -> the two original instructions and back to `+0x32B5C`; unreadable -> `+0x32B48` (`pop edi; pop esi; pop ebp; mov eax, 1; pop ebx; ret 0x14`: "not usable", what GOG's own check returns for a null node). It would change nothing except in the moment that would crash; an NPC would then skip one broken path link. `ai.dll`'s address found at run time, the patch restored on unload, a log line per catch, `[Debug] AiGuard=0` to turn it off. Testing it would now be direct: load the backed-up save, enter the area, walk, and look for the guard's log line.

### A later game build (lead, 2026-12-01)

UCyborg's "Better DirectX Compatibility Patch" (with dgVoodoo2 on the user's laptop, where the intro's Ellis walks the right path) turned out to ship **a later build of the game's exes** (2000-04-27, retail) than GOG's (2000-04-20, with GOG's `patch.dll`). The patch itself changes nothing in the AI and ships no `ai.dll`. The laptop is the **same Steam install** as this PC (user), so the same `ai.dll`. **The two exe builds turned out to have the same game logic** (only the Interplay logo video differs), so the difference is GOG's `patch.dll`, which the laptop never loads (and the wrapper). Two findings in `patch.dll`: its default-on AI hooks (`SkipAiFix`) judge a node pointer by whether it lies above the stack, which can both reject good nodes (changing paths) and let freed ones through; and it contains a **crash catcher around the per-frame AI update that is off by default** (`SkipAiFix2`: default 2 = off, 0 = on, 1 = on with a beep per catch). Next tests (no build needed): `SkipAiFix2=1` with the crash save; `SkipAiFix=2` for the Ellis path. Details: DEVLOG 2026-12-01, "The two builds narrowed down".

### Test: GOG's crash catcher on (2026-12-01 23:51, session 15940)

`%APPDATA%\GOG\SoulBringer\Config.ini` `[Misc] SkipAiFix2=1` (GOG's catcher around the per-frame AI update, with a beep per catch), everything else as in the crashing sessions (HD textures compressed, `Log=1`). The user loaded the Guard Captain save, entered the area after his quest and walked (132 clicks, the 65-texture area load seen in crash session 14932): **beeps, and no crash** (no Application Error record for the session). So the fault happens inside the AI update, and GOG's own catcher stops it. Not yet known: how often it beeped, and whether NPCs behave oddly while it catches (the AI update is cut short in each caught frame). **Ellis test** (session 20704, 23:55, new game, `SkipAiFix=2` + `SkipAiFix2=1`): **Ellis walks the correct path** (user). So GOG's default-on pathfinding hooks (`SkipAiFix`) cause the wrong path on this PC, as their "above the stack" pointer check suggested. Since the laptop (no `patch.dll`, so no hooks) does not crash either, the same hooks are now the main suspect for this crash too. **Deciding test:** the Guard Captain save with `SkipAiFix=2` alone (catcher off): no crash = GOG's hooks cause the crash, and turning them off fixes both problems. Config.ini removed afterwards.

### Test: GOG's pathfinding hooks off (2026-12-02 00:08, session 23892)

`Config.ini` `[Misc] SkipAiFix=2` only (hooks off, catcher off), continuing the new game from the Ellis test: **crash on entering Madrigal** (the "Madrigal Town Square" place name, a conversation screen `B1899B05`, then the crash), Windows: `ai.dll` `c0000005` at **`0x32B54`** again, pid 23892. So with GOG's hooks off the original code reaches the same read and faults: **GOG's hooks are not the cause of the crash** (they cause the Ellis path), and there is a real bad node pointer. With the hooks off it came sooner (entering Madrigal, the first visit) than with them on (the area after the guard's quest).

**On the laptop's `patch.dll`** (user: the laptop's folder has `patch.dll` too): present but most likely never loaded. Neither UCyborg's three exes nor his three renderers nor `ai.dll` name `patch.dll` anywhere (checked: no `patch.dll` string, ANSI or UTF-16; his exe and renderers import `DDRAW.dll`). Check on the laptop while the game runs: `(Get-Process SoulbringeVCnoeax).Modules | Where-Object ModuleName -like 'patch*'` (nothing listed = not loaded).

**Next (user, 2026-12-02): a clean-slate test** in the Steam install (`D:\SteamLibrary\steamapps\common\Soulbringer`: Steam's exe, `ai.dll` and renderers, DDrawCompat's `ddraw.dll` only; checked by hash), with no `Config.ini`, to see whether the crash happens without Soulbringer Modern, DSOAL and HD textures.

### Lead: the DX7 renderer and the widescreen patch (user, 2026-12-02)

The user's preliminary tests point at **DX7 mode, possibly together with the widescreen patch**; players on GOG's forums advise DX6 (and Windows compatibility modes) for stability, and UCyborg's ReadMe also recommends a DX6 option. Facts so far: every crash so far was in DX7 mode with Soulbringer Modern (whose proxy exists only for `D3d7Lib.dll`); in DX6 mode the game loads `D3d6Lib.dll` and the mod is not active at all. The two renderers are different interfaces: `D3d7Lib` exports 76 functions (hardware transform and lighting: vertex/index buffers, lights, world/view transforms, `AddPrim`/`CommitPrim`), `D3d6Lib` 54 (no lights, buffers or transforms; its own `AddTriStripToOrderTable`, `BufferLock`, `SetBackGroundColour`), so the game takes partly different paths per renderer. How a renderer could reach the AI: (a) timing (frame pacing, v-sync); (b) memory layout: a pointer to freed memory faults only when its page is no longer mapped, and DX7's driver allocations move the heap, so DX6 might hide the bug rather than not have it; (c) the widescreen patch widens the horizontal view (projection only, `0x4DC5CD`; whether the game's culling or NPC activation follows the view is unconfirmed, DEVLOG 2026-11-20), which may wake NPCs or areas the 4:3 view never showed. **Laptop (user, 2026-12-02):** it runs in **DX6** mode (the correct Ellis path and no crashes were seen there in DX6), and **DX7 mode also crashed occasionally on the laptop**, i.e. without Soulbringer Modern, without GOG's `patch.dll` (UCyborg's exes) and with dgVoodoo2: so DX7 can crash the game with none of our changes. The user now believes DX7 mode is the root problem and is testing further. Tests to separate them: the clean Steam install in DX6 and in DX7; the test folder in DX7 with `[Display] Widescreen=0` only, and with `[Debug] Stock=1`.

### More crashes, 2026-12-02: without Soulbringer Modern, and with widescreen off

- **00:17:40, the clean Steam install** (`D:\SteamLibrary\steamapps\common\Soulbringer`: no Soulbringer Modern, no DSOAL, no HD textures, DDrawCompat only, no `Config.ini`): `ai.dll` + `0x32B54`, Windows record with the path `D:\SteamLibrary\...`. **The crash happens in the game as shipped.** (Renderer per the user: DX7; the next Steam session at 00:18 ran on Direct3D's DX6-era interface `IDirect3DDevice3` per DDrawCompat's log and did not crash.)
- **00:41:54, the test folder in DX7 with `[Display] Widescreen=0`** (session 14564; the log says "widescreen: disabled"): `ai.dll` + `0x32B54` in Madrigal. **The widescreen patch is not needed for the crash.**
- User (2026-12-02): the crashes happen even with GOG's AI settings changed; conclusion: DX7 mode is not usable for a stable playthrough, and the work should move to DX6. (The one `SkipAiFix2=1` session did not crash; how the later sessions were set up was not recorded.)
- Afterwards `LauncherConfig.ini` (shared by every install, `%APPDATA%\GOG\SoulBringer\`) has `Device=6`.

### The crash recorded by renderlog (2026-12-02 13:57, session 21880, DX7, Soulbringer Modern off)

First crash caught at the moment it happened (tools/renderlog, vectored exception handler). The session ran the **DX7 renderer without Soulbringer Modern** (the launcher said `Device=6`, but a renderlog bug sent the DX6 logger to the DX7 renderer, so the game took a DX7 device; fixed the same day). 5.6 minutes, 19,971 frames (about 59 FPS), then `ai.dll` + `0x32B54` (Windows record pid 21880):
- **`edi` = `0x0000AAB9`**: the "node pointer" is not a pointer to freed memory but a **small number** (43,705), i.e. not a node at all. The read at `edi+0x18` = `0xAAD1` hits the unmapped first 64 KB.
- **`edx` = `0x24A` (586)**: the index that was looked up in the node pointer table (`edi = table[edx]`); **`ecx` = -1**: the argument that sends the original code straight to `+0x32B54` (`cmp ecx, -1; je`), skipping the link test.
- So the table entry for index 586 holds garbage: either 586 is past the node count (the function does no range check for this case) or the table itself is stale. GOG's check rejects `0xAAB9` (below the stack) but its hook then jumps to `+0x32B54`, so it crashes anyway; GOG's catcher (`SkipAiFix2`) swallows it.
- The call chain is entirely inside `ai.dll` (return addresses `+0x32C0B`, `+0x17486`, `+0x5F671`, `+0x5F1F1`, `+0x5F73F`, `+0x20C4A`, `+0x2640`, `+0x540FA`, `+0x20D47`, `+0x6F483`, ...): the AI's own update, during an ordinary frame (the last renderer calls are a normal world/HUD/text frame).
- The logger now also records the path-finding object at a crash (node count, table, the looked-up entry) to settle "past the count" vs "stale table".

### DX6 compared (2026-12-02, session 27124)

18 minutes in DX6 (65,231 frames) with the logger: no crash and no access violation of any kind. The two renderers receive the same calls from the same game code, at the same frame rate (60 FPS, v-sync in `EndScene`) and with the same free memory; the only differing results (`Initialise` field `+0xC`, `SetGlobalPalette`'s return) are not used by the game. Since the crash reads a garbage table entry, memory corruption while the DX7 renderer runs is now the leading explanation. DEVLOG 2026-12-02, "DX6 session (27124) vs DX7 session (21880)".

### Attempt to fix DX7: argument checks (2026-12-02, user: "at least attempt fixing the DX7 renderer")

- **The DX7 renderer that ships with the game is a beta**: it describes itself as "Stealth II: Type: Direct3D 7 Render Dll ... Version:0.9(Be[ta])", the DX6 renderer as "Version 1.0 (Final)" (Apr 13 2000).
- Both renderers write failed internal checks ("assertions") to `STAssert.Txt` (DX7 then shows a message box and goes on; DX6 stops at `int3`); among DX7's few checks is "Vertex Buffer OverFlow!" in `CommitTri`. **No `STAssert.Txt` exists** in the test folder or the Steam install: neither renderer's own checks ever failed, so a vertex-buffer overflow inside DX7 is unlikely.
- The renderlog loggers now check every drawing call the way DX6 does and more (count, material, bucket, frame state, uncreated material, commit vs add, writable vertex pointer; `CHECK` lines). Tested offline (a fake renderer, every check hit exactly once, the good call silent). Installed in the test folder. **Next:** a DX7 session until it crashes: any `CHECK` line before the crash names a bad call the DX7 proxy could block or correct.

### DX7 session with the argument checks (2026-12-02 14:35-14:39, session 19072)

- **No argument problem at all**: 0 `CHECK` lines over the whole session (counts, materials, buckets, frame state, created materials, commit vs add, writable vertex pointers). The game's drawing calls to the DX7 renderer are clean, so blocking bad calls cannot fix DX7.
- Steady 60 FPS, then the crash 4.7 minutes in: `ai.dll` + `0x32B54`, **the same index again**: `edx` = 586 into the path-finding object's node table, `ecx` = -1. The crash record now shows the object: **node count 587, table capacity 3,000** (allocated once, `0x10003DCB`: `0xBB8`), entries 0 and 1 are the static start/goal nodes inside `ai.dll` (`ai+0xB8560`, `ai+0xB8650`), entries 2.. are 0x30-byte nodes in one array (`0x1F198D84`, `0x1F198DB4`, ...), and **only the last entry (586) is bad: `0x00000080`** (last time `0x0000AAB9`). So the table is not overflowing; one slot holds a small number instead of a node address.
- In `ai.dll`: nodes are appended by `0x100333B0` (`table[used++] = node`, no capacity check) and removed from the end by `0x100333E0`; the search snapshots `used` into `+0x74` (`0x10033691`) and restores it (`0x100330D0`). Besides the level's node array (`0x10003E49`) and two `add(0)` calls, nodes come from a global "extra node" (`[ai+0xB854C]`), a fresh 0x30-byte allocation of which **only the first field is initialised** (`0x10060750`: `malloc(0x30)`, `[node] = -1`); the path-finding object itself is in `[ai+0xB8460]`. Where `0x80`/`0xAAB9` comes from is not settled: an overwrite of the slot, or a stale/uninitialised value that depends on what the heap or stack held before (which would differ between the renderers).
- **User (2026-12-02): find the writer.** The renderlog loggers now watch the node table (per-frame check of every entry, hardware watchpoints on the last slots and slot 586, the writing code logged); tested offline, installed in the test folder. Next: a DX7 session until it crashes.
- **Options recorded before that:** (1) a guard in our DX7 proxy at `ai+0x32B54`: treat a table entry below `0x10000` or not readable as "not usable" (what GOG's catcher achieves more crudely), which should stop the crash with an NPC skipping one broken link; (2) find the writer: the logger reads `[ai+0xB8460]` each frame, checks the table, and puts a hardware watchpoint on the last slot to log the code that writes the bad value.

### The writer found (2026-12-02 14:47-14:54, session 6008, DX7, the table watch)

- Crash at 14:54:28 (`ai.dll` + `0x32B54`, pid 6008), this time index **585** of 587 (`table[585]` = `0x43`, `table[586]` = `0x1668`).
- **The bad values are written by `ai.dll` itself**, through the hardware watchpoints: at frame 26790 `ai.dll+0x36496` wrote `0x1668` into slot 586 and `ai.dll+0x364A2` wrote `0xC9D0` into slot 587 of the **live** table (object `[ai+0xB8460]` = `0x2E0795D4`, table `0x1EF9D894`, 587 nodes). The writer is `0x10036480`, which reads a node's position (`word [node+0x1A]`, `word [node+0x1C]`, unless flag `0x10` of `[node+0x18]`) into two output pointers; the caller passed `&node->x` / `&node->y` of a "node" at **`0x1EF9E1B8` = `&table[585]`**, and wrote the node's first field (`[node] = [obj+0x88]` = `0x43`, `0x1003348E`/`0x10033438`) into `table[585]`. Call chain: `ai+0x32B41` (the link test inside the crashing function `0x10032A40`), `+0x381AB`, `+0x38644`, `+0x36496`. So **a node pointer that points into the node table itself** is in use; writing that "node" overwrites slots 585-587, and the next path query crashes on them.
- Earlier the same session (frame 10255, an area change) `ai.dll+0x3D15` (the code that builds the new area's path-finding object, near `0x10003DCB`) wrote `0x80` into slots 586/530/531 of the **old** object's table, whose node array was already freed (frame 10229: entries 2.. no longer readable): the old object is torn down while `[ai+0xB8460]` still points to it, and its memory is reused.
- **Reading:** a node address inside the live table can only come from memory the heap considers free: the table (or memory around it) is freed or overlapped while still in use, and a later small allocation (e.g. a 0x30-byte node) lands inside it. Which allocations land where depends on everything else in the process (the DX7 renderer and driver allocate differently from DX6), which would explain why only DX7 crashes. **Next:** find which table entry holds the pointer into the table and where it came from (the appending code), and track `ai.dll`'s own allocations and frees (`malloc` `0x1000DFB0`, `free` `0x1000E0C0`) for the table's address range.

### No wrapper, Windows 7 compatibility mode: no crash (user, 2026-12-02 late)

- **Setup** (from a Steam forum post): no `ddraw.dll` wrapper, `SoulbringeVCnoeax.exe` set to Windows 7 compatibility, the launcher's DX7 option. The user played well past the points where the DDrawCompat sessions crashed: **no crash.**
- **Limits of that setup:** about 1080p at most (4K crashes, the cause not looked into), frame pacing feels choppy.
- Other players on the Steam forums also report problems with DDrawCompat in Soulbringer; the same post found dgVoodoo2 and UCyborg's patch (with its DX6 advice) not working on its machine.
- **User's decision:** treat **DDrawCompat as the cause for now** and try other wrappers; the crashes come early, so each wrapper is quickly judged. UCyborg's patch work (`compat/`, branch `compat-patch`) and the DX6 move are **on hold**, only documented.
- **DXWrapper (2026-12-02, later):** DXWrapper 1.9.8700.25 (`Dd7to9`, `SingleProcAffinity=1`, v-sync, borderless fullscreen, 60 FPS cap) on the Steam install with Soulbringer Modern: the screen flickered until `SingleProcAffinity=1`; then a play test with **no crash in the places where it came early under DDrawCompat**. The user's decision: DXWrapper becomes the bundled wrapper.
- **Lead: maybe only newer DDrawCompat versions crash** (user, 2026-12-03 17:19, test folder): DXWrapper's built-in DDrawCompat v0.3.2 (`[DDrawCompat] DDrawCompat32 = 1`) together with `Dd7to9 = 1`, `SingleProcAffinity = 1`, v-sync, 60 FPS cap: **no crash so far**. The crashing sessions used narzoul's standalone **v0.7.2** (bundled in beta.2/beta.3). The user's idea: older DDrawCompat releases may run Soulbringer fine; **needs testing**. Caveats: that session was short (17:19:51-17:21:58, not to the Guard Captain area), and DXWrapper's log shows the `Dd7to9` path drawing (`m_IDirectDrawX::CreateD9Device`) with no DDrawCompat line, so it is not yet shown that v0.3.2 was active alongside `Dd7to9`. Test plan: a run with `DDrawCompat32 = 1` and `Dd7to9 = 0`, then narzoul's standalone releases from older to newer (v0.3.2 ... v0.7.2, each alone, no DXWrapper), each played from the crash save in `soulbringer-testfiles\crash-saves\` into the area after the guard's quest; record the first version that crashes. **Later the same day** the user turned `DDrawCompat32` off again: they think it was not actually active (matches the log), so the no-crash run says nothing about v0.3.2; the older-version test plan stays open.
- Caveat kept for later: the analysis above (a use-after-free inside `ai.dll` whose effect depends on heap layout) would also fit a wrapper that only changes where memory lands. If a "good" wrapper crashes later, or after the mod's memory use changes (HD textures), come back to the `ai.dll` fix.

- **Status:** **attributed to DDrawCompat, fixing paused** (user, 2026-12-02; see the note at the top of this entry). Earlier: worked around by GOG's `SkipAiFix2` in `%APPDATA%\GOG\SoulBringer\Config.ini` (2026-12-01). Details and session logs: DEVLOG 2026-12-01 and 2026-12-02.

---

## 2. `Soulbringer.exe` (the launcher) + `0x0`: a call to address 0

- **Seen:** 2026-12-01 23:22:51, pid `0x12BC` (4796), once. Found in Windows' log while checking the SkipAiFix2 test; the user did not report it (possibly unnoticed).
- **Where:** the launcher `Soulbringer.exe` (2000-04-25, `3905C98A`), not the game. Game sessions around it: two short probe loads of our DLL (23:18, 23:22: pids 5168, 30872), then a game session from 23:23:11 (pid 29428). Repeatable: unknown.
- **Windows:** faulting module "unknown", exception `c0000005`, offset `0x00000000` (a call or jump to address 0), Windows Error Reporting signature `StackHash_2beb`, `PCH_DA_FROM_ntdll+0x0007384C`; report archived as `AppCrash_Soulbringer.exe_a47c9930...`.
- **Analysis:** none yet. The launcher only loads the renderer DLLs briefly (the probe loads), so our DLL being loaded and unloaded is one candidate (a dangling call after unload, cf. the 0.1.0 crash); the launcher itself is another.
- **Status:** open, recorded only.
