# DSOAL (third-party, unmodified)

These files make the game's own EAX 2.0 work on modern Windows. They are **not** part of Soulbringer Modern's code and keep their own licences. The release zip carries them in `SoulbringerModern\dsoal\`; `install.bat` copies the two DLLs into the game folder (see the README, "Install").

| File | What | Licence |
|---|---|---|
| `dsound.dll` | [DSOAL](https://github.com/kcat/dsoal): a DirectSound replacement that adds DirectSound3D and EAX through OpenAL | GNU LGPL 2.1 (`Documentation/DSOAL-License.txt`), {fmt}: MIT (`DSOAL-License_fmt.txt`) |
| `dsoal-aldrv.dll` | [OpenAL Soft](https://github.com/kcat/openal-soft), the OpenAL driver DSOAL loads | GNU LGPL 2 (`Documentation/OpenALSoft-License.txt`), parts under Apache 2.0, BSD 3-Clause and the PFFFT licence (the other `OpenALSoft-License_*.txt`) |
| `Documentation/` | licences, read-me files and version files exactly as shipped by DSOAL | |

## Requirements

- **Windows 7 SP1 or later** in practice (no official minimum; the DLLs use Vista-only functions and the Visual C++ runtime below).
- **The Microsoft Visual C++ 2015-2022 Redistributable, 32-bit (x86)**: `MSVCP140.dll`, `VCRUNTIME140.dll`, `MSVCP140_ATOMIC_WAIT.dll`. **Not shipped** (user's decision, 2026-12-01). Without it `dsound.dll` cannot load, and since the game links DirectSound directly, the game does not start. So `install.bat` checks for the four runtime files (`msvcp140.dll`, `vcruntime140.dll`, `msvcp140_atomic_wait.dll`, `ucrtbase.dll`) in `SysWOW64` (64-bit Windows) or `System32` (32-bit) and installs DSOAL only when they are there; otherwise it prints an error with <https://aka.ms/vs/17/release/vc_redist.x86.exe> and removes a DSOAL it had installed before.

## Version

32-bit (`Win32`) files from DSOAL's own Windows build, release `latest-master` of 2026-11-28 (the same build is archived as `DSOAL_r699.zip`, SHA-256 `e9bd5ad50369584af93ffdcdae5aabf7e5c52b55335f06f54bf887efb6d505d2`, in the release `archive` of kcat/dsoal):

- DSOAL r699, commit [`7ce0fbd4a2f40a8417af0a1e418b44e0c29c7bdf`](https://github.com/kcat/dsoal/tree/7ce0fbd4a2f40a8417af0a1e418b44e0c29c7bdf) (`Documentation/DSOAL-Version.txt`)
- OpenAL Soft r11050, commit [`650d5b81d3bdab029b583db066b0deda2adf2eef`](https://github.com/kcat/openal-soft/tree/650d5b81d3bdab029b583db066b0deda2adf2eef) (`Documentation/OpenALSoft-Version.txt`)

| File | SHA-256 |
|---|---|
| `dsound.dll` | `3e85a9a404a96a86b5c15f5fa1c3309accd46b1c58fab81d7f1eb6a0157e2df8` |
| `dsoal-aldrv.dll` | `5e49c1de5bc2fb96aa5d457629f4c953eee2038c2d50a3103dfebbab28eb1fb2` |

## Source code

The source of exactly these builds: the commits above. Every Soulbringer Modern release also carries it as release files (`DSOAL-source-<commit>.zip`, `OpenALSoft-source-<commit>.zip`, attached by `.github/workflows/build.yml` from the commits named in the two version files), so it is available from the same place as the binaries, as the LGPL asks.

## Updating

1. Download a new DSOAL Windows build from <https://github.com/kcat/dsoal/releases> (the `archive` release keeps numbered builds).
2. Replace `dsound.dll`, `dsoal-aldrv.dll` (from `Win32`, never `Win64`: the game is 32-bit) and everything in `Documentation/`.
3. Update the version, commits and SHA-256 values above (the replay test checks the SHA-256 values against the files).
4. Test in game: the EAX message ("EAX 2.0 on (DSOAL)") and the `eax:` log lines.
