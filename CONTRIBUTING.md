# Contributing to PicoScreen

Thanks for your interest in PicoScreen. The project is source-available under
the [PicoScreen Source-Available License](LICENSE). Contributions are welcome
through small, focused Pull Requests.

## Contributor License Grant (CLA)

By opening, submitting, or contributing to a Pull Request or any other
contribution to PicoScreen, you agree that:

- You retain copyright ownership of your contribution.
- You grant MrScarl3t and successors and assigns a perpetual, worldwide,
  irrevocable, royalty-free, transferable, and sublicensable license to use,
  reproduce, modify, prepare derivative works of, publicly display, perform,
  distribute, relicense (including under proprietary or commercial licenses),
  and commercially distribute your contribution as part of PicoScreen or
  derivative works of PicoScreen. This includes full commercial relicensing
  ownership of accepted contributions.
- You represent that you have the legal authority to grant this license and
  that your contribution does not knowingly infringe third-party rights.

This grant ensures the project remains 100% author-owned and commercially
licensable. Do not submit code you cannot license under these terms.

## Pull Request Rules

- Keep PRs small, focused, and scoped to one change; avoid unrelated formatting
  or refactoring.
- Follow these project rules:
  - Pure C11 + LVGL 9.6; no new runtime dependencies in production builds.
  - Keep `.c` files cohesive and modular; keep 0 mutual C-file call pairs.
  - Run `clang-format` on touched C/H files.
  - In `src/ui/` (including `src/ui/widgets/` and `src/ui/screens/`): zero raw
    `lv_obj_set_style_*` calls and zero hardcoded hex colors; shrink-only legacy
    caps live in `scripts/check-source-policy.py`. Compose shared UI templates and
    bind through `lv_subject`.
  - Keep public header 5-line contracts current (purpose, ownership,
    threading/reentrancy, allocation/lifetime, related module).
  - Register list-driven widgets, screens, and settings in `widgets.def`,
    `screens.def`, and `settings.def`; do not copy registry boilerplate.
  - Minimum 48 px touch targets, 4 px spacing grid, proportional layouts.
- Treat `third_party/m3_factory/` as read-only (locked by
  `third_party/m3_factory.sha256`); send bugs or Material 3 1.5.0 parity fixes as
  PRs to the standalone `m3_factory` upstream, and keep app widgets in
  `src/ui/widgets/`.
- Keep app-specific widgets in `src/ui/widgets/`; never modify the vendored
  `third_party/m3_factory/` tree or its SHA-256 manifest.
- Update affected docs when behavior or public interfaces change.
- Do not edit `CMakeLists.txt` in unrelated PRs; call out needed build changes
  in the PR description.
- Do not commit build directories, archives, binaries, or generated screenshots
  unless the PR specifically updates reference assets.
- No secrets or credentials (`.env*`, keys, tokens, printer API keys). Never
  print or log credentials.

## Testing and Verification

All tests are offline-first. Use fixtures, mocks, or POSIX loopback servers;
never contact a real printer from a test or CI job, and never hardcode a private
printer address in source or tests.

The [Offline host tests workflow](.github/workflows/host-tests.yml) builds
the Eco tier on pushes to `main` and pull requests. It runs CTest with
`--exclude-regex '^release_pkg$'`. Release checks run full CTest including
`release_pkg` separately.

Host build, test, and syntax checks (run in WSL/Linux from the repository root):

```sh
# Configure and build the default host development tier
cmake -S . -B "$HOME/.cache/picoscreen-build/eco" -G Ninja \
  -DPS_TIER=eco -DPS_BUILD_TESTS=ON
cmake --build "$HOME/.cache/picoscreen-build/eco" --parallel

# Run the routine host test suite (release checks run full CTest including release_pkg)
ctest --test-dir "$HOME/.cache/picoscreen-build/eco" --output-on-failure -E '^release_pkg$'

# Optional host SDL2 simulator target (needs SDL2 via pkg-config)
cmake --build "$HOME/.cache/picoscreen-build/eco" --target picoscreen-sim --parallel
```

Formatting and static checks:

```sh
clang-format -i path/to/touched.c path/to/touched.h
# third_party/m3_factory is upstream-clean and excluded, matching ci.yml
find src tests sim -type f \( -name '*.c' -o -name '*.h' \) -print0 \
  | xargs -0 -r clang-format --dry-run --Werror
python3 scripts/check-source-policy.py
python3 scripts/check-ui-refs.py
scripts/ps-syntax.sh path/to/touched.c
```

Cross-builds use the CMake toolchains in `cmake/toolchains/` with `zig cc`
static musl targets (`armv7`, `aarch64`, `mipsel`, `x86_64`). Local builds are
for development and Pull Request testing only. Official binaries are distributed
exclusively through GitHub Releases.

## Fork and Pull Request Workflow

1. Fork the repository on GitHub and create a topic branch:
   `feat/short-topic`, `fix/short-topic`, `refactor/short-topic`, or
   `docs/short-topic`.
2. Make your focused change and add or update offline tests where relevant.
3. Run the host build, `ctest`, formatting, and UI checks above; include the
   commands you ran in the PR description.
4. Commit with a concise conventional message, for example
   `fix(ui): clamp backlight slider value`.
5. Open a Pull Request against `main` with a summary, test evidence, and any
   known risks. Confirm in the PR that you accept the Contributor License Grant
   above.
6. Address review feedback with follow-up commits; do not force-push over an
   active review unless asked.

## Reporting Bugs and Requesting Features

Open a GitHub issue with the PicoScreen version, target hardware/architecture,
display resolution, firmware/Moonraker version, and reproduction steps. Redact
hostnames, IP addresses, tokens, and other secrets. For commercial, OEM, or
redistribution permission questions, see [LICENSE](LICENSE).
