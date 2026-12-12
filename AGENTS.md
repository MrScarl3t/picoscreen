# PicoScreen

Stack: pure C11 + LVGL 9.6, CMake/Ninja, `zig cc` static `musl` production
builds, raw non-blocking POSIX Moonraker HTTP/WebSocket, and a host-only SDL2
simulator. Material 3 Expressive UI comes from the standalone `libs/m3e`
library. Lean C++20 is allowed only with `-fno-exceptions -fno-rtti` and a
documented reason. Verify `CMakeLists.txt` and toolchain files before assuming
commands.

## Native WSL execution
- OpenCode runs natively inside WSL2 Ubuntu. Every build, test, format, git,
  and Linux tooling command runs directly in bash.
- Never wrap commands in `wsl -e bash -lc "..."`, `wsl.exe`, PowerShell, or `cmd`.
- Working directory is already the repo root:
  `/mnt/c/Users/Thijs/Documents/Projects/opencode/picoscreen`.
- Linux-native build root: `$HOME/.cache/picoscreen-build` (avoids NTFS `/mnt/c` I/O).
- Details: `.opencode/rules/wsl-build.md`.

## Token discipline
- Discovery, symbol search, repo exploration: delegate to `@explore`. Return paths and line ranges only.
- Read targeted line ranges, not whole files. Never re-read an unchanged file.
- Pipe verbose build/test output through error-only filters (`| tail -n 60`).
- No full rebuild after a trivial edit.
- Start a fresh session at ~65-70% context or when switching to an unrelated task.

## Code organization
- Single-source X-macro registries: `widgets.def`, `screens.def`, `settings.def`.
- Keep `.c` files modular and <= 300 lines where practical.
- Screens/widgets compose `m3e_*` primitives and bind via `lv_subject`. No raw
  `lv_obj_set_style_*` or duplicated colors/layouts in `src/ui/screens/`.
- Every public `.h` starts with a 5-line contract: purpose, ownership,
  thread/reentrancy assumptions, allocation/lifetime rules, related module.
- Keep `docs/ARCHITECTURE.md`, `docs/M3E_CATALOG.md`, and
  `docs/WIDGET_GUIDE.md` current at every milestone.

## Agents and parallelism
- `@explore`: search, read, map. Cheap model. Max 12 steps.
- `@ui-builder`: LVGL 9.6 UI, `m3e` components, layouts, snapshots. Runs UI checks via WSL.
- `@backend-builder`: raw POSIX Moonraker, single-owner `poll()` state, storage. Offline mock tests only.
- `@reviewer`: read-only diff review. Cannot edit or run mutating shell.
- Commands: `/check`, `/ship`, `/deploy-printer`.
- Parallel subagents ONLY for read-only tasks or strictly disjoint directories.
  Never run parallel edits to `CMakeLists.txt`; the parent build agent owns it.

## Git workflow
- Branch per change: `feat/`, `fix/`, `chore/`, `refactor/`, `docs/`. Never commit to `main`/`master` directly.
- Run `/check` (native bash in WSL) before every commit.
- Auto-commit every completed milestone/sub-milestone once `/check` passes.
  Never push automatically; never commit secrets or build caches.
- Review `git diff --staged` before committing. Never stage secrets (`.env*`, `*.pem`, `*.key`) or build output (`build/`, `dist/`, CMake cache dirs).
- Conventional commits: `type(scope): imperative summary`, under 72 chars.
- Push feature branches freely. Ask before pushing `main`/`master` or rebasing, merging, or tagging.
- Details and PR template: `.opencode/rules/git.md`.

## Printer policy (`192.168.178.141`)
- Read-only probes allowed: Moonraker `GET` (`/server/info`, `/printer/info`,
  `/printer/objects/query`) and non-mutating SSH (`uptime`, `free -h`,
  `systemctl status`, `ls`, checksum reads). Minimal, never print secrets.
- All mutations and deploys gated: `POST`/`PUT`/`DELETE`, `scp`/`rsync`, file
  writes, service restarts, and `/deploy-printer` need explicit approval.
- Offline-first: tests and CI never contact the printer; they use mocks.
- Details: `.opencode/rules/printer-deploy.md`.

## Secrets
- Never read or write `.env`, `*.pem`, `*.key`, `*id_rsa*`, `*id_ed25519*`. `.env.example` is allowed.
- Never print credentials, tokens, or printer API keys in output.

## Scoped rules
- `.opencode/rules/*.md` loads by file path or keyword; do not read them all upfront.
- `wsl-build.md`: CMake/Ninja/`zig cc` build, format, and CTest command templates.
- `ui.md`: LVGL 9.6/`m3e`, Material 3, framebuffer, simulator, and snapshot standards.
- `backend.md`: raw POSIX Moonraker, `poll()`, errors, and offline mocks.
- `git.md`: branches, commits, PR template.
- `printer-deploy.md`: deploy checklist and rollback.
