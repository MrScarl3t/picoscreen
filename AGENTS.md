# PicoScreen

Stack (per picoscreen skills, not yet verified in repo): Rust + Slint UI, Moonraker HTTP/WebSocket backend, Cargo workspace.
Verify manifests before assuming paths or commands.

## WSL-mandatory execution
- All compile, lint, test, and Linux tooling runs in WSL, never native Windows.
- Template: `wsl -e bash -lc "cd /mnt/c/Users/Thijs/Documents/Projects/opencode/picoscreen && <cmd>"`
- Linux-native target dir: `CARGO_TARGET_DIR=$HOME/.cache/picoscreen-target` (avoids NTFS `/mnt/c` I/O).
- Details: `.opencode/rules/wsl-build.md`.

## Token discipline
- Discovery, symbol search, repo exploration: delegate to `@explore`. Return paths and line ranges only.
- Read targeted line ranges, not whole files. Never re-read an unchanged file.
- Pipe verbose build/test output through error-only filters (`--message-format=short`, `--quiet`, `| tail -n 60`) before reading it.
- No full rebuild after a trivial edit.
- Start a fresh session at ~65-70% context or when switching to an unrelated task.

## Agents
- `@explore`: search, read, map. Cheap model. Max 12 steps.
- `@ui-builder`: Slint/UI work. Runs UI checks via WSL.
- `@backend-builder`: Moonraker, state, storage. Offline mock tests only.
- `@reviewer`: read-only diff review. Cannot edit or run mutating shell.
- Commands: `/check`, `/ship`, `/deploy-printer`.

## Git workflow
- Branch per change: `feat/`, `fix/`, `chore/`, `refactor/`, `docs/`. Never commit to `main`/`master` directly.
- Run `/check` (WSL) before every commit.
- Review `git diff --staged` before committing. Never stage secrets (`.env*`, `*.pem`, `*.key`) or build output (`target/`, `dist/`).
- Conventional commits: `type(scope): imperative summary`, under 72 chars.
- Push feature branches freely. Ask before pushing `main`/`master` or rebasing, merging, or tagging.
- Details and PR template: `.opencode/rules/git.md`.

## Printer policy (`192.168.178.141`)
- Read-only probes allowed during development: Moonraker `GET` (`/server/info`,
  `/printer/info`, `/printer/objects/query`) and non-mutating SSH (`uptime`,
  `free -h`, `systemctl status`, `ls`, checksum reads). Keep them minimal and
  never print tokens or credentials.
- All mutations and deploys remain gated: `POST`/`PUT`/`DELETE`, `scp`/`rsync`,
  file writes, service restarts, and `/deploy-printer` require explicit user
  approval for that exact command.
- Offline-first: tests and CI never contact the printer; they use mocks.
- Details: `.opencode/rules/printer-deploy.md`.

## Secrets
- Never read or write `.env`, `*.pem`, `*.key`, `*id_rsa*`, `*id_ed25519*`. `.env.example` is allowed.
- Never print credentials, tokens, or printer API keys in output.

## Scoped rules
- `.opencode/rules/*.md` loads by file path or keyword; do not read them all upfront.
- `wsl-build.md`: build/test/lint command templates.
- `ui.md`: Slint/Material UI standards.
- `backend.md`: Moonraker, async, error handling, mocks.
- `git.md`: branches, commits, PR template.
- `printer-deploy.md`: deploy checklist and rollback.
