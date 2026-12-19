# Voice language plan (dubs)

**Status (2026-12-18): plan only, the user's request. Build nothing until the user says so.**

Goal (user, 2026-12-18): proper support for Soulbringer's other official dubs (French, German, Italian, Spanish,
Dutch: the retail releases) and for unofficial (fan-made) dubs. The digital release (GOG/Steam) has only the English
voices. The player imports the dub from their own region's retail copy into the digital release's game folder; the
mod never ships voice files. Until then, the subtitle language (`[Interface] Subtitles`, LAUNCHER_PLAN 13.6/13.7) is
the best the mod can offer.

## 1. What is known

- **The digital copy:** `data\wavs\vo\` has a folder per language: `english` (1,265 files, 429 MB) and `french`,
  `german`, `italian`, `spanish`, `dutch`, all **empty** (left by the retail installer). The English files are
  plain PCM WAV, mono, 22,050 Hz, 16-bit, named by line: `Hx0001a.wav`, `ad0001a.wav`.
- **Players' own method** (Steam discussion 558753803603444243): with `lang.dat` set to another language the voices
  are silent (the folder is empty); copying the English voices into it brings them back; a player with a retail
  Italian copy was told to put its voices into `data\wavs\vo\italian`. That suggests the retail dubs use the same
  folder layout and file names (not proven).
- **How the game builds the voice path** (`SoulbringeVCnoeax.exe`; DEVLOG 2026-12-18 "the game's language letter"):
  once at start-up, before the renderer DLL (so before the mod) loads: `0x6871A0` calls `0x686C00` (reads
  `lang.dat`; folder kept at `[0x2B91D90]`), then writes `<drive>:\data\wavs\vo\<folder>` into the buffer
  `0x3559230`. It tries drives A: to Z: (`GetDriveTypeA`, `[0x6B6080]`), so the retail game could play its voices
  from the CD; the file `\ah0001a.wav` is checked there. Users of the buffer: `0x4513C4`, `0x54AEDC`, `0x5F9090`.
- **How files are opened:** the exe imports only `timeGetTime` from `WINMM` (no `mmioOpen`) and `DirectSoundCreate`
  from `DSOUND`: the game reads the WAV files itself, through its C runtime, i.e. its own import of `CreateFileA`,
  the same import the subtitle language already answers (`src/subtitles.inc`). So each voice file can be answered
  from another folder, one by one.
- **Subtitles of spoken lines** are keyed by the same file names (`english_wavs_stage1.uni`:
  `(ad0001a.wav) "..."`), so a dub with the same names lines up with any subtitle language.
- **Other sound:** `data\wavs\` holds effects (`BOW1.WAV`, ...), `music\` and `screams\`; a few may hold speech
  (`voice1.wav`, `voice2.wav`, combat shouts). One video: `data\intro.bik`. Whether the retail releases changed
  any of these (a localised intro video, for instance) is unknown.

## 2. Design

- **Setting `[Sound] Voices`**, next start, default `english` (nothing changed):
  - the five official languages, and **any other folder name** under `data\wavs\vo\` for an unofficial dub (for
    example `Voices=czech` with the files in `data\wavs\vo\czech\`); separate from `[Interface] Subtitles`, so any
    mix works (Spanish voices with English subtitles, and the other way round);
  - launcher and F10 menu: a choice row on the Sound page; languages whose folder is empty shown as "not
    installed" and greyed (as the DXWrapper rows, `sm_row_off`); unofficial folders found by the launcher listed
    by their folder name (the F10 menu lists what the launcher found, or the ini value as typed).
- **How (the same hooks as the subtitles):** the exe's `CreateFileA` (and `FindFirstFileA`/`GetFileAttributesA`)
  answers `...\data\wavs\vo\english\<name>.wav` with `...\data\wavs\vo\<voices>\<name>.wav` **when that file
  exists**, else the English file: a dub missing some lines still plays every line (English where it has none).
  `lang.dat`, the voice buffer, the text and the keys stay as they are. Nothing in the game's files is written.
- **Not chosen:** rewriting the game's voice buffer `0x3559230` (simpler, but a missing line would be silent and
  the per-file fallback lost); changing `lang.dat` (changes keys, the German blood option, and the text).
- **Where players put the files:** `data\wavs\vo\<language>\` (the game's own layout, the folders exist already,
  matches what players already do). Possible later: `SoulbringerModern\voices\<name>\` as a second place, so the game
  folder stays as installed; to decide (question V3).
- **Code:** the voice part beside the text part, sharing the import hooks (subtitles.inc becomes the language
  file for both, or a `voices.inc` calling a shared resolver); `voices:` log lines with `Log=1`: the folder, how
  many of the English file names it has (for example "1,203 of 1,265: 62 lines stay English"), files not found.
- **Stock:** `Voices` off (English) under `[Debug] Stock`; classified in the replay's Stock lists.

## 3. Phases

- **V0, facts (needs the user's retail copy):** a file list (names, sizes) of the retail dub's `data\wavs\vo\<language>`
  and its other data (videos, `wavs\`, `lang`), and two or three of its voice files: same names as the English
  ones? same format (PCM 22,050 Hz mono 16-bit, or other)? which lines are missing or extra? Also from the mod: a
  `voices trace` log (like `subtitles trace`) of the voice files the game opens and when, to confirm they go
  through `CreateFileA` every time (and are not kept open or packed).
- **V1, the redirect:** `[Sound] Voices`, the per-file answer with English fallback, logs; tests: the name
  mapping in plain C, the 32-bit import test with made-up WAV files (dub file used, missing file falls back,
  English untouched, put back at unload), replay wiring and Stock.
- **V2, settings rows:** the Sound page row (launcher and F10), "not installed" detection, unofficial folders.
- **V3, in game:** the user plays with the Spanish dub: conversations, street talk, combat shouts, the subtitles'
  timing against longer or shorter lines, a save from English loaded with Spanish voices.
- **V4, docs:** README (how to import a dub from your own retail copy; the mod includes no voices),
  `dist/SETTINGS.txt`, the ini comment, CHANGELOG.
- **Later, if wanted (question V4):** an "Import dub" button in the launcher that copies the voice folder from a
  retail CD or a folder the player picks into `data\wavs\vo\<language>` (copies only the player's own files).

## 4. Risks and limits

- **The files are the publishers' recordings:** never in the repo, the zip or a download; the player brings their
  own. The README must say so plainly.
- **Different names or format** in a retail dub: the redirect then needs a name table, or the files a conversion
  (a tool the player runs on their own files); V0 decides.
- **Retail versions read from the CD:** a retail dub may only exist on the CD (if its install left the voices
  there); the player copies them from the CD.
- **Lines the dub lacks** play in English (by design); a log line says how many.
- **Subtitle timing:** if the game shows a spoken line's subtitle for its WAV's length, a longer Spanish line
  simply shows longer: nothing to do; to check in V3.
- **Untested languages:** only the dubs the user can get can be checked in game.

## 5. Questions for the user

- **V1:** the Spanish retail copy (the user offered to look for one, 2026-12-18): when found, a file list of its
  `data` folder and a few voice files are enough to start V0.
- **V2:** should an unofficial dub be named freely (any folder name) or picked from a fixed list?
- **V3:** dub files only in `data\wavs\vo\<language>\`, or also `SoulbringerModern\voices\<name>\`?
- **V4:** an "Import dub" helper in the launcher, or README instructions only?
