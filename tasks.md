# M22 · Execution handoff for GPT-6.1 Terra

**Status at preparation** · Local `main` at `6b88e1e`. All implementation and hardware gates are open. This is a private planning packet. Transfer `tasks.md` **and** the three files under `.local/m22/` together if switching workspaces. Git checkout alone does not carry them. Start execution when the owner requests it.

| Order | Open one work packet | Completion evidence |
|---|---|---|
| 1 | [Typography, media tiles and live QA](.local/m22/01-ui.md) | Local UI commit, targeted Release tests, four inspected framebuffer PNGs, two devices active with measured CPU and VmRSS |
| 2 | [Installer, update channels and install guide](.local/m22/02-updates.md) | Local updater commit, offline install/rollback fixtures, Release and sanitizer suites |
| 3 | [Release infrastructure and Pages](.local/m22/03-release.md) | Local infrastructure commit, tested generator, workflow checks, independent GPT review and owner setup instructions |

## Start or resume after `/clear`

> Read AGENTS.md, tasks.md and the latest private checkpoint. Verify branch, HEAD and working changes. Open only the first pending dependency-ready packet. Resume at the next unchecked ID. Apply the shared gates. Checkpoint before clearing context.

Use `$HOME/.cache/picoscreen-build/m22/checkpoint.md` as the execution ledger. Create it on first execution. Record the starting SHA, active part/step, completed gates, dirty paths, decisions/interfaces needed by the next step, exact commands and exit codes, log/capture paths, blockers and next action. For live QA include each host’s last verified state and pending operation. Recheck live state after resuming. Mark a gate complete only from observed evidence. If moving machines, copy the sanitized checkpoint and make referenced evidence available. Checkpoint at each part boundary or earlier after a large step. Wait for active helpers or builds to finish before `/clear`.

## GPT assignments and budget

The reported remaining allowance was **19%** at preparation. Check the execution session’s allowance independently. Keep one parent and at most one active helper by default. Share a step ID, owned paths, relevant constraints and one completion check. Request paths, changed behavior, command/exit code and blockers in at most eight lines. Reuse that helper for fixes. Use fresh helper context for a new assignment.

| Packet role | Contributor | Work |
|---|---|---|
| orchestrator | Parent session, `gpt-6.1-terra`, low by default | Own decisions, interfaces, CMakeLists.txt, shared builds, integration and Git. Run small shell/doc tasks directly. |
| explore | `explore`, `gpt-6-luna` low | One bounded read-only map or failing-log excerpt, max 12 steps. |
| ui-builder | `ui-builder`, `gpt-reserve` low | Bounded LVGL/M3E changes and visual checks. |
| backend-builder | `backend-builder`, `gpt-reserve` low | Bounded C settings/network/helper integration with offline fixtures. Terra owns shell packaging. |
| deploy-qa | Parent `gpt-6.1-terra` | Owner-authorized two-host QA in series. This is a responsibility of the parent. |
| reviewer | `reviewer`, `gpt-6-luna` low | Independent read-only diff and gate evidence. Give findings by severity with path and line. Use `pico_reviewer` (`gpt-6.2-sol` medium) for material updater/release risks when available. |

Use the installed roles by agent type. The repo pins the builders to `gpt-reserve` internally. Verify role availability on the execution account. If a builder is unavailable, Terra does the scoped work. For a missing reviewer role, start a fresh read-only GPT helper with the review brief and record its actual model. Leave independent review pending if no helper is available. Serialize shared build trees and CMake edits. Use extra workers only for independent reads or disjoint directories.

Keep raw logs locally. Preserve actual command exit status with Bash pipefail or PIPESTATUS when filtering. Follow AGENTS.md for bounded local log triage. Build incrementally, reuse passing evidence for identical inputs and flags, and run required full suites at their gates. Use fixtures to exercise matrix logic. The 3 × 6 production matrix belongs to an explicitly invoked release.

## Shared execution gates

- [ ] **0 · explore → orchestrator.** Confirm repo root, main, HEAD, working changes, local instructions, relevant project rules and checks. Preserve unrelated work. Verify tools, test registration, existing APIs, cross toolchains, init systems, framebuffer capture method and documented device budgets. Use git grep if rg is missing. No device discovery scans.
- Native WSL2 Ubuntu Bash only, from repo root. No PowerShell, cmd or WSL wrappers. Keep builds, captures, logs and caches outside Git under `$HOME/.cache/picoscreen-build`. Never read or expose secrets or credential files. Offline tests and CI use mocks only.
- Pure C11, LVGL 9.6, M3E primitives and lv_subject bindings. Preserve registries and five-line public header contracts. No raw `lv_obj_set_style_*` or hex colors in `src/ui/screens/`. Check all project C files including tests for ≤300 lines. Do not rewrite vendored dependencies to satisfy project style. Track vendor exceptions explicitly.
- [ ] **0L · orchestrator.** Inventory pre-existing length violations before assigning files. Examples at handoff include src/app/ps_app.c (1622), src/ui/ps_ui.c (1353) and src/net/ps_session_merge.c (916). Split overlong owned files by responsibility with behavior tests and build registration. Serialize by module, keep mechanical changes isolated, and record remaining violations as blockers to a clean gate. Do not hide them by only counting the diff. Keep the two-target fast path separate from unrelated refactoring.
- Update docs/ARCHITECTURE.md, docs/M3E_CATALOG.md and docs/WIDGET_GUIDE.md where affected at each milestone. Public identity **MrScarl3t** only. No competitor names in public docs. Use “other options”, “existing alternatives”, “stock UI” or “Moonraker web UI”. Preserve required license notices. Scan public files and generated examples for private identifiers, credentials, AI names and competitor references without echoing sensitive values.
- Local commits on main only. No push, tags, release dispatch, uploads, Pages deployment or repository settings changes during M22. Before each commit run /check, inspect .gitignore and staged diff, stage only intended paths. Never stage private reports, local tasks.md or .local/m22/, caches, binaries or secrets.

Use separate Ninja trees for Release and sanitizer builds. Enable PS_BUILD_TESTS=ON. Build all targets before full CTest. For sanitizer builds use Debug with `-fsanitize=address,undefined -fno-omit-frame-pointer` in C flags and matching linker flags. Confirm instrumentation, halt on sanitizer errors and check that required tests were not skipped. Use `ctest --test-dir <tree> --output-on-failure --no-tests=error`. CMake currently conditionally registers release_pkg based on host tools. Keep /check's eco tree separate.
