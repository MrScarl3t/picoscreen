---
description: Check, inspect staged diff, commit, push current branch, optionally open PR
agent: build
---

Ship the current work. Stop at any failed step.

1. Run `/check` steps. Stop if any fail.
2. Confirm the branch: `git branch --show-current`. If `main` or `master`, stop and ask for a feature branch.
3. Stage intended files only. Never stage `.env*` (except `.env.example`), `*.pem`, `*.key`, `dist/`, `build/`, CMake cache dirs, `node_modules/`.
4. `git diff --staged --stat`, then targeted `git diff --staged` for review. Stop if secrets or build output appear.
5. Commit with conventional message `type(scope): imperative summary` (≤ 72 chars). Use $ARGUMENTS as the summary hint if given.
6. `git push -u origin <branch>`.
7. Ask whether to open a PR. If yes, run `gh pr create` using the template in `.opencode/rules/git.md`.

Never push to `main`/`master`, rebase, merge, or tag without asking.
Report: branch, commit hash, pushed remote, PR URL (if created).
