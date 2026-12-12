---
description: Fast C11/CMake format/build/test check in native WSL bash, error-only output
---

Run these directly in bash from the repo root. Never wrap them in
`wsl -e bash -lc "..."`. Errors only; do not read full logs.

1. `find src tests -type f \( -name '*.c' -o -name '*.h' \) -print0 | xargs -0 -r clang-format --dry-run --Werror 2>&1 | tail -n 60`
2. `cmake -S . -B "$HOME/.cache/picoscreen-build/eco" -G Ninja -DPS_TIER=eco -DPS_BUILD_TESTS=ON 2>&1 | tail -n 60`
3. `cmake --build "$HOME/.cache/picoscreen-build/eco" --parallel 2>&1 | tail -n 60`
4. `ctest --test-dir "$HOME/.cache/picoscreen-build/eco" --output-on-failure 2>&1 | tail -n 60`

Stop at the first failing step. Report only: failing step, `file:line`, exact
error message. Do not fix unless asked.

If `cmake`, `ninja`, `clang-format`, or a compiler is missing, report the exact
missing tool. Do not install it without approval.
