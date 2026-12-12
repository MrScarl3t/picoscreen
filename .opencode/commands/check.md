---
description: Fast lint/check/test in WSL, error-only output
---

Run in WSL, errors only. Do not read full logs:

1. `wsl -e bash -lc 'cd /mnt/c/Users/Thijs/Documents/Projects/opencode/picoscreen && source $HOME/.cargo/env && export CARGO_TARGET_DIR=$HOME/.cache/picoscreen-target && cargo check --workspace --message-format=short 2>&1 | tail -n 60'`
2. `wsl -e bash -lc 'cd /mnt/c/Users/Thijs/Documents/Projects/opencode/picoscreen && source $HOME/.cargo/env && export CARGO_TARGET_DIR=$HOME/.cache/picoscreen-target && cargo clippy --workspace --all-targets --message-format=short -- -D warnings 2>&1 | tail -n 60'`
3. `wsl -e bash -lc 'cd /mnt/c/Users/Thijs/Documents/Projects/opencode/picoscreen && source $HOME/.cargo/env && export CARGO_TARGET_DIR=$HOME/.cache/picoscreen-target && cargo test --workspace --quiet 2>&1 | tail -n 60'`

Stop at the first failing step. Report only: failing step, `file:line`, exact error message. Do not fix unless asked.

If `cargo` is not found, report that WSL needs rustup. Do not install it without approval.
