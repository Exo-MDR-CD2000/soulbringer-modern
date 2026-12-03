# renderlog: a logging proxy for the DX6 and DX7 renderers

A developer tool for finding what differs between Soulbringer's DX6 renderer (`D3d6Lib.dll`) and its DX7 renderer (`D3d7Lib.dll`). DX7 mode crashes in `ai.dll` (docs/KNOWN_CRASHES.md #1); DX6 mode does not. This proxy only records; every call is forwarded unchanged, and nothing on screen changes.

The same source is built twice, with the original's exports and ordinals each time: `build/renderlog/D3d6Lib.dll` (54 exports) and `build/renderlog/D3d7Lib.dll` (76). Both write the same log format, so a DX6 session and a DX7 session on the same save can be compared line by line.

## Build

```sh
PYTHON=python sh tools/renderlog/build.sh
```

This also builds `build/renderlog/test_renderlog.exe`, a smoke test (no game needed): run it in a folder with the logger as `D3d6Lib.dll`, the original renderer as `D3d6Lib_orig.dll` and GOG's `patch.dll`. It calls `GetDllDescription` twice, faults once on purpose and unloads; the log must show both calls with the description string, the access violation with registers, and the totals.

## Install and remove (game closed)

```powershell
tools\renderlog\renderlog.ps1 install dx6 <game folder>             # the DX6 renderer
tools\renderlog\renderlog.ps1 install dx7 <game folder>             # the DX7 renderer, Soulbringer Modern off
tools\renderlog\renderlog.ps1 install dx7 <game folder> -WithMod    # the DX7 renderer with Soulbringer Modern in between
tools\renderlog\renderlog.ps1 remove <game folder>                  # everything back as it was
```

Both renderer places are handled (the game folder and `data\Stealth\Render`). The original is kept as `D3d6Lib_orig.dll`; Soulbringer Modern's proxy is moved aside as `D3d7Lib_sbm.dll`; `RenderLog.ini` names what each logger forwards to, one section per renderer (`[D3d6Lib]` / `[D3d7Lib]`: `Target=`, `Interval=` seconds; default `<name>_orig.dll`). Then pick the matching renderer in the launcher (it writes `Device=` into `%APPDATA%\GOG\SoulBringer\LauncherConfig.ini`, shared by every install).

## The log

`<game folder>\RenderLog_<renderer>_<exe>_<pid>.log` (appended; the game loads the renderer more than once per run; the launcher gets its own file):

- **header**: the exe and its PE time stamp, the target, free memory;
- **`call` lines**: every call of a setup function (`Detect`, `Initialise`, `SelectDevice`, `OpenMode`, `GetStatusData`, `GetDllDescription`, `StealthExtension`, ...; up to 200 each) and the first 4 calls of every other function, with arguments, return value, time, and 64-byte dumps of pointer arguments before and after the call (what the renderer reports to the game);
- **`new caller` lines**: the first time a game code address calls a renderer function (which code paths the game takes per renderer);
- **`state` lines**: each new (function, argument, argument, result) of the render-state and setup functions;
- **`frames` lines** every 10 s: frames (counted at `StartScene`), FPS, frame time min/avg/max and a histogram, time presenting (inside `EndScene`, where the DX7 renderer presents; plus `FlipScene` if the game calls it), time building the scene (`StartScene` to `EndScene`), the `FlipScene` argument, calls per function, free memory;
- **`CHECK` lines** (2026-12-02): every drawing call (`Add`/`Commit` of `Tri`, `TriStrip`, `Line`, `Dot`, with or without `ToOrderTable`) is checked the way the DX6 renderer checks it, and more: count outside 0..20000, material outside -1..0xFF, bucket outside 0..15, a call outside `StartScene`..`EndScene`, a material never created with `CreateTexture`, a `Commit` for more than its `Add` asked for, and an `Add` whose returned vertex pointer is not writable for the vertices the game will write. Each new (problem, function, game address) and the first 20 of each problem are logged; every `frames` line says how many there were; the totals and callers come at unload. `build.sh test` runs `test_checks.exe` against a fake renderer and must print `argument checks: ALL PASSED`;
- **AI node-table watch** (2026-12-02, KNOWN_CRASHES #1; `[<renderer>] Watch=1` by default, `WatchIndex=586`): once `ai.dll` is loaded (build checked by the bytes at `ai+0x333B0`), every frame reads the path-finding object `[ai+0xB8460]`, checks every entry of its node table (`AI TABLE:` lines for an entry that is not a node: not 0 and below `0x10000` or not readable), and points the CPU's debug registers at four slots (last used, next, the search snapshot's last, and `WatchIndex`). Every write to them stops for a moment in the logger's exception handler: each writing code address is listed once (`WATCH: new writer`), and a bad value gets a full `WATCH: BAD VALUE` block (the writing instruction, registers, the stack top, `ai.dll`'s extra node `[ai+0xB854C]`, the code addresses on the stack, the last renderer calls). The registers are set from the handler (an `int3` in `rl_arm_site`) and cleared before unload. `build.sh test` runs `test_watch.exe` (it plays `ai.dll` through the `AiModule`/`AiObjectRva`/`AiSignature` test settings) and must print `ai watch: ALL PASSED`;
- **`ACCESS VIOLATION`** blocks: any access violation outside Windows itself (also ones GOG's catcher later swallows): address and module, the address read, registers, the memory state of `edi` and `ebp`, 128 bytes at `esi`/`ebx`/`ecx`/`eax`/`ebp`/`esp`, for `ai.dll` the path-finding object (node count, node table, the looked-up entry), code addresses on the stack, and the last 48 renderer calls. Written before the game dies, so a crash is recorded even without an unload;
- **totals and callers** at unload.
