---
keywords:
  - commit
  - branch
  - push
  - pull request
  - PR
  - merge
  - rebase
  - git
---

# Git rules

## Branches
- Format: `<type>/<short-kebab-topic>`, e.g. `feat/moonraker-reconnect`, `fix/brightness-clamp`.
- Types: `feat`, `fix`, `chore`, `refactor`, `docs`, `test`.
- Never commit directly to `main` or `master`.

## Commits
- Conventional: `type(scope): imperative summary`, subject ≤ 72 chars.
- Body only when the why is not obvious. Wrap at 72.
- Before committing: run `/check`, then `git diff --staged`.
- Never stage: `.env*` (except `.env.example`), `*.pem`, `*.key`, `*id_rsa*`, `*id_ed25519*`, `dist/`, `build/`, CMake cache dirs, `node_modules/`.

## Pushing
- Feature branches: push freely (`git push -u origin <branch>`).
- `main`/`master`, rebase, merge, or tag: ask first.
- Never force-push. Never `git reset --hard` or `git clean -fd` (denied).

## Pull requests (`gh`)
```
gh pr create --base main --head <branch> --title "<type>(scope): summary" --body "$(cat <<'EOF'
## Summary
- <what changed and why, 1-3 bullets>

## Verification
- [ ] `/check` passed in WSL
- [ ] Offline tests cover new behavior
- [ ] No printer contact (`192.168.178.145`)

## Risk
- <breaking changes, config, or deploy impact, or "none">
EOF
)"
```
