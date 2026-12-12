---
globs:
  - "CMakeLists.txt"
  - "**/CMakeLists.txt"
  - "**/*.cmake"
  - "**/*.c"
  - "**/*.h"
  - "**/*.cpp"
  - "Makefile"
keywords:
  - build
  - test
  - cmake
  - ninja
  - ctest
  - zig
  - musl
  - sdl2
  - clang-format
  - wsl
---

# WSL build rules

Status: M1 implemented. `CMakeLists.txt`, `cmake/toolchains/*.cmake`, core,
config, net, probe, and host tests are present. Verify targets and options
before changing commands.

## Execution environment
- OpenCode and this shell run natively inside WSL2 Ubuntu, so commands run
  directly in bash.
- Never prefix with `wsl -e bash -lc "..."`, `wsl.exe`, PowerShell, or `cmd`.
- The shell's working directory is already the repo root:
  `/mnt/c/Users/Thijs/Documents/Projects/opencode/picoscreen`.
  Windows path for reference: `C:\Users\Thijs\Documents\Projects\opencode\picoscreen`.

## Command template
```
<cmd> 2>&1 | tail -n 60
```

Use Linux-native build directories under `$HOME/.cache/picoscreen-build`.
Never place CMake build trees or compiler caches on `/mnt/c`.

## Host eco build (Option 2, first target)
- Configure: `cmake -S . -B "$HOME/.cache/picoscreen-build/eco" -G Ninja -DPS_TIER=eco -DPS_BUILD_TESTS=ON`
- Build: `cmake --build "$HOME/.cache/picoscreen-build/eco" --parallel`
- Test: `ctest --test-dir "$HOME/.cache/picoscreen-build/eco" --output-on-failure`
- Format check: `find src tests -type f \( -name '*.c' -o -name '*.h' \) -print0 | xargs -0 -r clang-format --dry-run --Werror`
  (untracked files count; vendored `third_party/yyjson` is excluded).
- Simulator: add `-DPS_SIMULATOR=ON`; source
  `$HOME/.local/bin/picoscreen-sdl2-env` first so CMake finds SDL2.
- Host SDL2 comes from split Ubuntu packages, so link simulator targets with
  `-Wl,--allow-shlib-undefined` (or an equivalent CMake link option). This
  avoids resolving optional PulseAudio/codec symbols that are not needed for
  video/touch simulation.
- Compiler warnings are errors: `-Wall -Wextra -Werror`.

## Cross production build
- Select a verified toolchain: `-DCMAKE_TOOLCHAIN_FILE="$PWD/cmake/toolchains/<isa>-musl.cmake"`.
- Verified triples with `zig cc 0.17.1`:
  - `arm-linux-musleabihf -mcpu=generic+v7a` (ARMv7 hard-float)
  - `aarch64-linux-musl`
  - `mipsel-linux-musleabi`
- Production: static `musl`, `-Oz` for `ultra-eco`/`eco`, `-Os` for
  `balanced`/`pro`/`full`, LTO, stripped, zero `DT_NEEDED`.
- Inspect artifacts with `file`, `readelf -d`, `readelf -h`, `size`, and
  `sha256sum` before claiming static linkage or recording a checksum.

## Output rules
- Always pipe verbose output to `tail -n 60`; use CTest failure-only output.
- On failure, read only the first failing error with its file:line. Do not dump full logs.
- Never re-run a full build after a comment or string-only edit.

## Toolchain status (verified 2026-12-12)
- System: `cmake 4.2.3`, `ninja 1.13.2`, `gcc 15.2.0`, `pkg-config 2.5.1`.
- `zig 0.17.1`: installed user-locally at `~/.local/zig`, symlinked as
  `~/.local/bin/zig`; `~/.profile` adds `~/.local/bin` to `PATH`.
- `clang-format 23.1.5`: installed in a Python venv at
  `~/.local/venvs/clang-format`, symlinked as `~/.local/bin/clang-format`.
- SDL2 2.32.10: extracted user-locally to `~/.local/sdl2` (headers, static and
  shared libs, `sdl2.pc`). Use `$HOME/.local/bin/picoscreen-sdl2-env` for
  `PKG_CONFIG_PATH` and `LD_LIBRARY_PATH`; the simulator requires this env.
- System-wide `sudo apt install libsdl2-dev clang-format` was not used because
  WSL sudo requires an interactive password. Local installs are functional; a
  future system package install is optional.
- Host static/cross probes with `zig cc` succeeded and produced stripped
  static ELF files for x86_64, ARMv7 hard-float, and aarch64.
- `git`, `python3`, `ssh`, `scp`, and `rsync` were previously verified present.
