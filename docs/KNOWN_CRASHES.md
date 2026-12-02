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
4. **The mod's log** (`[Debug] Log=1`): its last lines show what the game was doing (screens, text, texture loads).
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

- **Status:** open, documented, **reproducible** (a new playthrough, and a backed-up save right before it); no workaround built. Details and session logs: DEVLOG 2026-12-01 ("ai.dll crash", "HD textures off", "the ai.dll crash analysed", "the ai.dll crash again in a new playthrough").
