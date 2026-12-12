---
globs:
  - "Cargo.toml"
  - "**/Cargo.toml"
  - "**/*.rs"
  - "Makefile"
keywords:
  - build
  - test
  - lint
  - clippy
  - cargo
  - wsl
---

# WSL build rules

Status: no `Cargo.toml` in repo yet. Verify `cargo metadata`, package names, and features before using any command below.

## Path translation
- Windows: `C:\Users\Thijs\Documents\Projects\opencode\picoscreen`
- WSL: `/mnt/c/Users/Thijs/Documents/Projects/opencode/picoscreen`

## Command template
```
wsl -e bash -lc 'cd /mnt/c/Users/Thijs/Documents/Projects/opencode/picoscreen && source $HOME/.cargo/env && export CARGO_TARGET_DIR=$HOME/.cache/picoscreen-target && <cmd> 2>&1 | tail -n 60'
```

Rustup installs to `$HOME/.cargo/bin`, which is not on `PATH` for non-interactive `bash -lc`. Every command must `source $HOME/.cargo/env` first, or `cargo: command not found` is raised.

## Commands (after toolchain is installed)
- Check: `cargo check --workspace --message-format=short`
- Test: `cargo test --workspace --quiet`
- Lint: `cargo clippy --workspace --all-targets --message-format=short -- -D warnings`
- Format check: `cargo fmt --all -- --check`

## Output rules
- Always pipe to `tail -n 60` or use `--quiet`/`--message-format=short`.
- On failure, read only the first failing error with its file:line. Do not dump full logs.
- Never re-run a full build after a comment or string-only edit.

## Toolchain status (2026-12-12)
- WSL Ubuntu: installed. `gcc`, `git`, `python3`, `ssh`, `scp`, `rsync` present.
- Rust: installed via rustup into `$HOME/.cargo/bin` (verify with `source $HOME/.cargo/env && rustc --version`).
- `node` still missing. Install before any frontend tooling work.
- Linux-native cache dir: `$HOME/.cache/picoscreen-target`. Never point `CARGO_TARGET_DIR` at `/mnt/c`.
