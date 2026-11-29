# DDrawCompat (third-party, unmodified)

[DDrawCompat](https://github.com/narzoul/DDrawCompat) by narzoul: a DirectDraw/Direct3D 7 compatibility layer that keeps Soulbringer running on modern Windows (most systems need it). It is **not** part of Soulbringer Modern's code. The release zip carries it in `SoulbringerModern\ddrawcompat\`; `install.bat` copies `ddraw.dll` into the game folder if there is none (see the README, "Install").

| File | What | Licence |
|---|---|---|
| `ddraw.dll` | DDrawCompat v0.7.2, 32-bit, unmodified | BSD Zero Clause (0BSD): `LICENSE.txt` |
| `DDrawCompat.ini` | DDrawCompat's sample settings file (`Tools/DDrawCompat.ini` at tag `v0.7.2`, unmodified): every setting with its default, all commented out | 0BSD |
| `LICENSE.txt` | the licence, from the repository at tag `v0.7.2` | |

0BSD allows use, copying and distribution for any purpose without conditions; the licence and the credit in the README are kept as a courtesy.

## Version

- DDrawCompat [v0.7.2](https://github.com/narzoul/DDrawCompat/releases/tag/v0.7.2), released 2026-10-14, tag commit [`41439665b9b225ef688abee0c2611e54e26b28bf`](https://github.com/narzoul/DDrawCompat/tree/41439665b9b225ef688abee0c2611e54e26b28bf); the release's download is `DDrawCompat-v0.7.2.zip` (SHA-256 `a932a4dcb2100552b6918fd4a3cc7de138bb97448bbca2a7051954993a397b39`).
- `ddraw.dll`: version resource "DDrawCompat v0.7.2", 32-bit (i386), 3,653,632 bytes, SHA-256 `94895cf6ede8fd0f74ee1447fdc08b7044a9c65a1a25a49a4df893a0370975a3`. Taken from the user's game folder, where it has run the game through all of Soulbringer Modern's development; not compared byte for byte with the release zip.

## Settings

DDrawCompat's release does not include its settings file (it lives in the repository's `Tools` folder), so it is shipped here: `install.bat` copies `DDrawCompat.ini` into the game folder if there is none, and never replaces or removes one. Unmodified: every line is commented out, so DDrawCompat's defaults apply until a setting is uncommented. The one setting the README recommends is a frame limit, `FpsLimiter = flipend(60)` (the game runs too fast above 60 FPS). DDrawCompat reads its settings once, when the game starts, from these files in order, each later one overriding the earlier ones (`Config/Parser.cpp`): `%PROGRAMDATA%\DDrawCompat\DDrawCompat.ini`, `%LOCALAPPDATA%\DDrawCompat\DDrawCompat.ini`, `DDrawCompat.ini` in the game folder, `DDrawCompat-<exe>.ini` in the game folder, and the file its in-game overlay (Shift+F11) saves.

## Updating

1. Download a new release from <https://github.com/narzoul/DDrawCompat/releases> (the plain `.zip`, not the debug builds).
2. Replace `ddraw.dll` (32-bit), `LICENSE.txt` and `DDrawCompat.ini` (from the repository's `Tools` folder at the new tag).
3. Update the version, commit and SHA-256 above (the replay test checks the SHA-256 against the file).
4. Test in game: start, main menu, gameplay, alt-tab.
