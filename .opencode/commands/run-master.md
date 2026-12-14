---
description: Run the orchestrator milestone loop from the next unfinished milestone in master.md; standing permission for approved .145 deploy/verify, local commits only
agent: orchestrator
subagent: false
---

Read `master.md` and `docs/STATUS.md` first. Determine the target milestone:
if `$ARGUMENTS` names a milestone (for example `M9`), use that; otherwise pick
the first milestone in `master.md` with an unfinished `- [ ]` item.

This invocation is standing user permission to package, deploy to
`192.168.178.145`, restart `/etc/init.d/picoscreen`, and verify hardware/visual
QA for the current milestone through `@deploy-qa`. Local commits are allowed;
NEVER `git push`. Never edit C source directly as orchestrator except the
allowed exceptions in your system prompt.

Execute the orchestrator Phases A-E strictly, one milestone at a time:

- Phase A: bounded parallel `@explore` recon (max 2 per batch, Hy4 flash) with
  exact `file:line` and HTML/CSS specs.
- Phase B: atomic disjoint-file subtasks (`MXa`, `MXb`, ...) with pre-loaded
  findings sent to at most 3–4 parallel `@ui-builder` / `@backend-builder`
  subagents; extra subtasks run in a second wave.
- Phase C: local format, build, `ctest`, and `scripts/check-ui-refs.py` gates.
- Phase D: `@deploy-qa` packages `armv7/balanced`, deploys with
  `install.sh --upgrade --yes`, verifies `.145` health/metrics, and captures
  `/dev/fb0` PNGs only for screens/modals touched by this milestone.
- Phase E: strict `@reviewer` gate. `PASS (100%)` required; on `FAIL`, push the
  exact numbered `file:line` defects back to the responsible builder, re-test,
  re-deploy, re-review, capped at 3 fix cycles. If still failing, stop and
  report the exact blocker.

On `PASS (100%)`, commit locally as `feat(mX): ...`, update `master.md`
checkboxes and `docs/STATUS.md`, print the concise status (`Completed`,
`Verified on .145`, `Metrics`, `Untestable HW items`, `Next`), then proceed to
the next milestone. Do not claim visual acceptance without inspected PNGs.
