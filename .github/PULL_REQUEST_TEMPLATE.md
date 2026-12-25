## Summary

<!-- What does this change do and why? Keep it focused. -->

## Area

- [ ] UI / `libs/m3e`
- [ ] Backend / Moonraker / config / platform
- [ ] Docs / packaging / release tooling
- [ ] Tests

## Verification

- [ ] Host build and `ctest` pass (Release and ASan/UBSan where applicable)
- [ ] `clang-format --dry-run --Werror` passes
- [ ] Cohesion-based modularity (0 mutual C-file call pairs) and `src/ui/` style/layer checks (`python3 scripts/check-source-policy.py`) pass
- [ ] `python3 scripts/check-ui-refs.py` reports `0 failed` (for UI changes)
- [ ] No secrets, tokens, passwords, or private printer details are logged or committed

## Contributor License Grant (mandatory)

- [ ] I have read [`CONTRIBUTING.md`](../CONTRIBUTING.md) and confirm that I accept its Contributor License Grant, granting MrScarl3t and successors and assigns the perpetual, worldwide, irrevocable, royalty-free, transferable, and sublicensable right to use, reproduce, modify, distribute, and commercially relicense this contribution as part of PicoScreen or derivative works.

PRs without this mandatory checkbox checked cannot be merged.
