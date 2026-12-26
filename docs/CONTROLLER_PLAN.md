# Controller plan

Status: **plan only (2026-12-26, user's idea). Nothing is built. Build nothing until the user says so.** The research
phase (section 6, phase 0) comes first and decides how far the later phases can go.

Goal (user, 2026-12-25/26): play Soulbringer with a modern controller alone. Not only buttons mapped to the mouse and keys:
in controller mode the game should **highlight nearby items, people and things of interest**, let the player **walk up to
an NPC and press a button to talk**, and **lock onto targets in combat**. The user: "This is actually a lot bigger than just
mapping keyboard and mouse inputs to a controller."

## 1. What the game has today

- **No controller support at all.** The exe (`SoulbringeVCnoeax.exe`) has no joystick, gamepad or XInput strings and no
  DirectInput joystick data format (searched 2026-12-25: no `c_dfDIJoystick`, no `GUID_Joystick`). It reads only the
  mouse and the keyboard, both through DirectInput.
- **Both devices already pass through the mod.** `src/dinput_mouse.inc` patches `GetDeviceState` (+0x24) and
  `GetDeviceData` (+0x28) in DirectInput's own vtable, shared by the mouse and the keyboard (wrappers at `[0x367361C]`
  and `[0x3673620]`, device at wrapper + 8; never a new vtable pointer: DirectInput checks it). The mouse's movement is
  scaled there (`MouseSpeed`, `CameraSpeed`, `mouse_speed.inc`), the HUD mouse mapped (`ui_hud_mouse`), and the F10 menu
  hides keys from the game (`sm_keyboard_state`, `sm_keyboard_data`). So a controller can be turned into mouse counts,
  mouse buttons and key presses at the point where the game reads them, with no new hook into the game.
- **The game is point-and-click.** One left click walks (pathfinding to the point), talks to an NPC, picks up an item,
  opens a door or attacks an enemy; the right button held turns the camera (`CameraSpeed`). The game's cursor lives at
  `0x3559114` and is filled by DirectInput in place. Keys: the game's own bindings (e.g. F2/F3 brightness at
  `[0x202F568]`, DirectInput codes), the combo/spell slots, the journal, inventory, map, Escape.
- **What the mod knows of the world: very little.** It sees what the game hands the renderer: world triangles
  (`rhw < 0.1`), their textures and screen positions; the names in the cursor's tooltip (fonts `mgrn`/`mred` for
  characters, `hbut` for items; `hover_log.inc`, `Log=1`); which world draw calls lie under the cursor. It does **not**
  know which triangles belong to which character, nor any object's position in the world. Everything in sections 4-5
  needs that first (section 6).

## 2. Design idea: steer the game's own cursor

Rebuilding the game's movement, pathfinding and combat orders would be a research project of its own. Instead, controller
mode **puts the game's cursor where it is needed and clicks**: the game then does what it always does (walks there first,
talks, picks up, attacks), with its own rules for range, what can be talked to and quest triggers. Everything a click can
do keeps working, and a free cursor stays for the menus, the inventory and anything the targeting misses.

| Controller | Gameplay | Menus |
|---|---|---|
| Left stick | walk (section 5.4) or move the cursor | move the cursor (snapping to buttons, 5.5) |
| Right stick | turn the camera (the right-drag, `CameraSpeed`) | scroll lists / the description |
| A | interact with the target (click it) | click |
| B | cancel / Escape | back |
| X | attack the locked target | |
| Y | inventory | |
| LB / RB | previous / next target | previous / next tab or page |
| LT (held) | lock onto the target | |
| RT | right click | right click |
| D-pad | the HUD's combo / spell slots | move between buttons |
| Start / Back | game menu (Escape) / journal, map | |

The table is a first proposal for the user (question U2). Buttons that send keys use the game's own bindings, read from
where the game keeps them (as `[0x202F568]`), not fixed codes.

## 3. Reading the controller

- **XInput** (Xbox controllers and most modern pads, also through Steam): `XInputGetState` from `xinput1_4.dll`
  (Windows 8+), else `xinput9_1_0.dll` (Windows 7), loaded at runtime with `LoadLibrary`/`GetProcAddress`, so the
  import table stays the same (code rule). Polled once a frame on the game's main thread, at `di_get_state` (mouse)
  before `ui_hud_mouse`, so the HUD mapping and `MouseSpeed` see the result like a real mouse.
- **DirectInput joysticks** (older or generic pads) only if the user's controller needs it (question U1): an extra
  device of our own, never the game's.
- **PlayStation and other pads:** through Steam Input or DS4Windows they appear as XInput. Native support (HID) is not
  planned.
- **Steam Input:** if Steam also maps the controller to mouse and keys, both would act at once. Controller mode is a
  setting the player turns on; the README says to turn Steam Input off for the game (question U3). Steam Input stays the
  no-mod alternative.
- Stick to cursor: dead zone, a response curve and acceleration in plain C (`controller.inc`, shared with the replay
  harness), speed in screen heights per second, so it feels the same at 1080p and 4K; the fraction carried as in
  `ms_scale`.

## 4. Highlighting

Needs: the object list and the projection (phase 0, R1 and R2).

- Each frame, the objects of interest within a radius of the player: NPCs (talkable), enemies, items on the ground,
  containers, doors and exits. Each kind its own marker colour; the target larger.
- Drawn by us at EndFrame like the EAX notice and the brightness band (own texture slot, `ui_draw_quad`), over the world
  and under the HUD; markers at the object's projected screen point, hidden behind the HUD bar and column.
- Optional: the object's name above its marker (the game's own tooltip fonts, as `hover_log` decodes them).
- Only in controller mode, and never in menus or conversations.

## 5. Interacting, targeting, walking, menus

### 5.1 Interact (talk to an NPC, pick up, open)
The target is the nearest object of interest in front of the player (or the one the player cycled to). A press of A
moves the game's cursor onto the target's projected point and sends a left click (button down for one frame, up the
next), then gives the cursor back. The game walks there and talks / picks up. Check (R3): the game's own hover pick must
answer with that object at that point (its name tooltip appears), else try the object's centre, its top, its feet.

### 5.2 Target cycling and lock-on
LB / RB step through the objects of interest by angle from the player (left to right on screen). LT held locks the
current enemy: the target stays the same while it moves, its marker turns red, and X attacks it (a click on its current
screen point every press; held = repeated at the game's attack pace). The lock ends when the target dies, leaves the
radius or LT is let go.

### 5.3 Free cursor
A stick click (L3) switches the left stick to a plain cursor for anything the targeting does not cover (a lever, a spot
on the ground); the cursor snaps back to targeting after the next click or after a few seconds of rest.

### 5.4 Walking with the stick
Two ways, decided by R4:
- **(a) click ahead:** while the stick is held, a click on the ground a short distance ahead of the player in the stick's
  direction, a few times a second. Works with the game's own pathfinding; may feel stepwise, and clicks on an object
  ahead would interact with it (aim at free ground: R3's pick tells).
- **(b) direct:** write the player's walk target or direction where the game keeps it after a click (found in R4). Smooth,
  but needs the game's movement state understood.

### 5.5 Menus
- The cursor jumps between the screen's buttons with the D-pad (the button rectangles are known per screen from the
  menu tiles and the frame captures: `wm_screen`, the options, the dialog boxes); A clicks.
- Inventory: the cursor jumps from slot to slot; A picks up and drops (the game's drag as button down, move, up).
- Text entry (save names): an on-screen keyboard drawn by us, or a default name ("Save 3, 26 Dec") with A to accept
  (question U4).
- Conversations: up/down picks the reply (the game picks by y only: DEVLOG 2026-12-19), A chooses; `ChoiceHighlight`
  already marks it.

## 6. Phases

| Phase | What | Needs | Exit check |
|---|---|---|---|
| **0** research | R1-R6 below, logging builds behind `[Debug]` switches (shipped 0), the user plays and takes F11 screenshots | nothing | each R answered in DEVLOG with addresses and a log that shows it |
| **1** virtual mouse | XInput read, stick to cursor, buttons to clicks and the game's keys, right stick to the camera, `[Controller]` settings and an F10 / launcher page | R5, R6 | the user plays a stretch with the controller only, point-and-click style |
| **2** highlighting | markers for nearby objects | R1, R2 | markers on every NPC, enemy and item nearby in a captured scene; none in menus |
| **3** interact and targets | A to interact, LB/RB cycling, LT lock-on, X attack | R1-R3 | talk to an NPC, pick up an item, fight a brigand with no free cursor |
| **4** walking | stick walking, (a) or (b) | R4 | walk through Madrigal without clicks |
| **5** menus | button snapping, inventory slots, text entry, prompts | phase 1 | every screen used without the free cursor |

Phase 1 is useful on its own (a better Steam Input, tuned to the game) and does not wait for R1-R4.

### Research (phase 0)
- **R1, the object list.** Where the game keeps the area's objects (characters, items, doors, containers) and, for each,
  its world position, its kind and whether it can be talked to / picked up / attacked. Leads: the hover pick (R3) must
  walk such a list; the NPC name tooltip's text object (`556C6D`, mgrn) is filled from an object; the AI (`ai.dll`, its
  pathfinding nodes: KNOWN_CRASHES #1, `docs/GOG_PATCH_DLL.md`) holds characters. Method: static analysis of the exe
  (capstone, as before) from the tooltip's caller back to the object, then a log of the list each second (`Log=1`).
- **R2, the camera.** The view and projection the game uses for world triangles (it hands the renderer screen
  coordinates with `rhw`, so it projects itself): find its matrix or its project function; check by projecting the
  player's position and comparing with where the player's triangles are drawn.
- **R3, the hover pick.** How the game decides what is under the cursor (screen point to object), so a snapped cursor
  reliably hits: which point of an object counts (its triangles, a box?).
- **R4, click to move.** What a ground click writes (the walk target, the path request) and whether it can be called or
  written directly for 5.4 (b).
- **R5, the game's keys.** Where every binding is kept (as F2/F3 at `[0x202F568]`) and which action reads the keyboard
  state and which the buffered data (`GetDeviceData`), so injected keys reach the action.
- **R6, game state.** Gameplay, menu, conversation, loading, the F10 menu, the game paused: the mod already tells menu,
  gameplay and conversation frames apart (`g_mode`, `g_fConv`); controller mode needs them each frame before the game
  reads input.

## 7. Settings (proposal)

`[Controller]` section, its own F10 / launcher page:
- `Enabled` (0/1, default 0; Stock off), `CursorSpeed` (percent), `DeadZone` (percent), `CameraSpeed` (percent; or the
  existing `[Interface] CameraSpeed`), `Highlight` (0/1), `HighlightRadius`, `AutoTarget` (0/1), `InvertY`;
  bindings fixed at first, remappable later.
- Every new setting classified for `[Debug] Stock` (all off); debug logging behind `[Debug]` switches shipped at 0.

## 8. Tests

- Plain C in `controller.inc`: dead zone, curve, speed at 1080p / 1440p / 4K, the carried fraction, button edges (one
  click per press), target order by angle, lock-on keeping the same target as it moves. Replay harness commands for a
  controller state per frame, like `CSZ` / `HTM`.
- The smoke test: XInput missing (no DLL) must leave the game as it is.
- In game: the user's controller; Steam Input on and off.

## 9. Risks

- R1/R2 may be hard to find: then only phases 1 and 5 (a virtual mouse with menu snapping) are possible.
- Steam Input and the mod both acting (U3).
- Clicks the game ignores while it animates or is busy: interact and attack need a retry or a wait.
- Lock-on must never click a friendly NPC by accident (attack on a talkable character): attack only enemies (R1's kind).
- The game reads DirectInput exclusively: injected input must go where the game reads it, never through Windows
  messages (`SendInput` would not reach it).

## 10. Questions for the user

- **U1** Which controller(s)? (Xbox / XInput, PlayStation, Switch, other.)
- **U2** The button layout in section 2: changes?
- **U3** Steam Input: tell players to turn it off for the game, or detect it?
- **U4** Save names: on-screen keyboard or an automatic name?
- **U5** Button prompts on screen (Xbox glyphs) in menus and over targets?
- **U6** Vibration (on hits, low health)?
- **U7** Order: phase 1 first (works without research), or phase 0 first?
