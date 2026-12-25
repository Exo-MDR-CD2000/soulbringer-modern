# Brightness slider plan (F2 / F3)

Written 2026-12-24 (user's request). Status: **built and working in game (user, 2026-12-25), band design L; not committed.** Section 4 is the first proposal; what was built is in "Built" below (the level is taken over, not read back from the game).

## 1. What the user asked

The game has brightness keys (F2 darker, F3 brighter) but shows nothing when they are pressed, and there is no way back to the stock level except restarting the game. Some places in the game are pitch black, which is what the keys are for. Wanted: a slider on screen when the level changes. The keys work with the mod as it is (user: "as long as you don't turn the pathfinding fix off"; GOG's `patch.dll` hooks, see GOG_PATCH_DLL).

## 2. How the game does it (static analysis, 2026-12-24)

- **Renderer** (`D3d7Lib_orig.dll`): at device set-up it asks the primary surface for `IDirectDrawGammaControl` (GUID at `0x1001C280`, kept at device `+0x44`). `StealthExtension(1)` makes a 0xC04-byte gamma object (vtable `0x1001C140`) that keeps the ramp as it found it and returns the object. Its method 2 (`0x10007650`, thiscall, one float) sets ramp = original x level x 0.01 (each entry capped at 0xFFFF; a level below 0 is taken as 0, a black screen).
- **Game** (`SoulbringeVCnoeax.exe`): `0x5974F8` calls `StealthExtension(1)` through the renderer table (`[0x35767D4]+0x140`) and keeps the object at **`[0x2090CD0]`** (0 when `[0x35767DC]` is set). The key routine `0x58D900` reads two keys from the key table (`[0x202F568]` darker, `[0x202F569]` brighter; DirectInput state at `0x3673B28`) and moves the level **`[0x6B8574]`** (an int, 100 at start) by -10 / +10, then calls method 2 with it.
- **No limits**: the level goes below 0 (black) and up without end (colours wash out).
- **Fast**: the keys are tested for being held, not for a new press, so the level moves 10 on every pass of that routine while a key is held (user: "fast acting").

## 3. Decisions (user, 2026-12-24)

| Question | Answer |
|---|---|
| Range | **10-300 %**: presses past the ends do nothing (never a black screen) |
| Remember the level between starts | **yes**: a setting in SoulbringerModern.ini, put back at the start; a row in the launcher / F10 menu |
| Look | **mockups first** (test folder `Brightness_Mockups\`): V1 A-C (a band, a plate, a panel; 2026-12-24); then (user: "take inspiration from when you created the modern menu") **V2 D-F in the F10 menu's style**: the quit box's brass frame and amber title glow, the options screen's slider, the game's own moon and sun at its ends (TPAGE94.BIN, an unused editor icon page: the only sun in the game's texture pages, 8-bit with RPG.PAL). V2 not taken: the user prefers **the EAX notice's look, keeping the options sliders** -> V3 G-I: the EAX band (src/eax_notice.inc) with the optblu.b16 slider; G one line with moon and sun, H one line plain, I two lines. **Chosen: G**, with the band's margins just big enough for its content (G3_tight_margins: the letters 24 px inside the 60 px soft ends at 4K) |

## 4. Design (first proposal, 2026-12-24; superseded where "Built" differs)

- Read `[0x6B8574]` every frame (after checking the key routine's bytes at `0x58D962`, like `eax_notice.inc` checks its places); when it changes, show the slider for about 2 s after the last change, then fade.
- Range: when the level leaves 10-300, write it back to the end and call method 2 of `[0x2090CD0]` with it (the game's own way).
- Remember: on a change, keep the level for the ini; at the first frame with the object set, apply the saved level the same way.
- Drawn like the EAX notice (own texture slot, GDI text, quads in the text bucket at EndFrame); the gamma ramp brightens it too, like everything on screen.
- Every new setting classified for `[Debug] Stock` (Stock: no slider, no range, no saved level).
- Held keys (user: "Holding down the gamma keys should still change it but not as ludicrously fast as the original game does. perhaps a more gradual change?"): a press moves one step at once; held, the first repeat after 0.4 s, then a step every 80 ms (like the F10 menu's arrow keys). Proposed step 5 % (the game's is 10): 10 -> 300 % held takes about 4.6 s, 100 -> 300 % about 3.6 s. Confirmed: "Build it" (2026-12-24).

## Built (2026-12-24)

`src/brightness.inc`, `[Display] Brightness` (10-300, default 100, live; slider on the Interface page under Screens in the F10 menu and the launcher (both from `settings_table.inc`); Stock off). Working in game (user, 2026-12-25: keys gradual, F10 slider live, band L shown).
- The game's gamma object keeps its own ramp code; only its method 2 slot is swapped (a copied vtable) so the game's fast key routine no longer reaches the ramp. The level is applied by calling the original method 2 with our level.
- F2/F3 read at EndFrame from the game's own key binding; not while the F10 menu is open; both keys at once do nothing.
- Saved to the ini when the keys are let go (not on every step); the live-settings watcher is told it was our own write.
- The band: first mockup G3 (moon, sun, small orange tag), now L (below); the level keeps the room of "300 %" so the band never moves as the level changes. It ends the EAX message if that is still showing (same place).
- First game test: no band (the digits did not fit from x 512); strips moved to x 16, the EAX message's place.
- 2026-12-25: band seen in game; user: "another mockup without the sun symbols and an enlarged percentage value" -> V4 J (larger tag), K (pale Uncial level), L (large orange level, no box); **chose L**, built (`d6a2383bc2b0`); user: "that works now".
- With PathfindingFix off the game's own routine may not run at all; ours does not depend on it (not yet tried in game with it off). User, 2026-12-25: "the pathfinding fix is required to restore the gamma control settings" (the game's own keys); every game log so far ran with it on.
