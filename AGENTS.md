# Soulbringer Modern

## Start each session

Read [CLAUDE.md](CLAUDE.md) first. It is the shared project guide for Claude Code and Codex.
Follow its code, safety, testing, documentation and release rules. Read the latest handoffs
at the end (item 38 supersedes the world capture instructions in item 37), the newest entries in [DEVLOG](docs/DEVLOG.md) and the plan for the task.
Use [ROADMAP](docs/ROADMAP.md) for open work. Dated entries can supersede earlier instructions.

Check the repository root, branch, HEAD and working tree before editing. Preserve existing
changes, including work from the other assistant. Recheck files before writing if another
session may be active. Keep shared decisions in the project docs so either assistant can
resume without access to private chat history. Keep explanations short and plain.

## User preferences and safety

- Build only on explicit request. Replay and smoke tests can compile helpers. Respect
  the build restriction and report any required checks still pending.
- Commit and push only when requested. Tag or publish only on a release request.
- On the maintainer's PC, the current test folder is
  `%USERPROFILE%\Documents\Soulbringer-new-test-files`. Work from this repo only.
- Ask before accessing files outside this repo and the current test folder, including
  the Desktop, other worktrees and private session notes.
- Ask before each ComfyUI run because it costs credits. Preserve existing prototype
  versions and create a new version for changes.
- Edit CRLF files with Python using `newline=''` and explicit CRLF for inserted lines.
  Avoid sed and preserve the existing encoding.
- Never force Windows compatibility layers or repeatedly retry a startup crash.
  Stop and investigate [known crash #8](docs/KNOWN_CRASHES.md) before retrying.
- For authorized deployments, close the game with the user's cooperation. Stage unique
  copies and verify hashes. The current test install has D3d7Lib.dll in the game root,
  `data\Stealth\Render` and `SoulbringerModern`, plus sbm_display.asi in both
  `scripts` and `SoulbringerModern`. Preserve user settings and saves.

## Local tooling

For an authorized full build use `build.sh` in Git Bash. The current `build.cmd` only
builds the renderer. If Bash is missing from PowerShell's PATH, Git Bash is available
at `%ProgramFiles%\Git\bin\bash.exe`. If WindowsApps shadows Python, use this
session-only Git Bash setting and verify the interpreter before continuing.

```sh
export PATH="$HOME/AppData/Local/Python/bin:$PATH"
python3 -B --version
```
