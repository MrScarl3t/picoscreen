---
description: Fast C11/CMake format/build/test check in WSL, error-only output
---

Run in WSL, errors only. Do not read full logs.

1. `wsl -e bash -lc "cd /mnt/c/Users/Thijs/Documents/Projects/opencode/picoscreen && find src tests -type f \( -name '*.c' -o -name '*.h' \) -print0 | xargs -0 -r clang-format --dry-run --Werror 2>&1 | tail -n 60"`
2. `wsl -e bash -lc "cd /mnt/c/Users/Thijs/Documents/Projects/opencode/picoscreen && cmake -S . -B ~/.cache/picoscreen-build/eco -G Ninja -DPS_TIER=eco -DPS_BUILD_TESTS=ON 2>&1 | tail -n 60"`
3. `wsl -e bash -lc "cd /mnt/c/Users/Thijs/Documents/Projects/opencode/picoscreen && cmake --build ~/.cache/picoscreen-build/eco --parallel 2>&1 | tail -n 60"`
4. `wsl -e bash -lc "ctest --test-dir ~/.cache/picoscreen-build/eco --output-on-failure 2>&1 | tail -n 60"`

Stop at the first failing step. Report only: failing step, `file:line`, exact
error message. Do not fix unless asked.

If `cmake`, `ninja`, `clang-format`, or a compiler is missing, report the exact
missing tool. Do not install it without approval.
