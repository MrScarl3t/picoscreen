---
description: Guarded staging deploy to printer 192.168.178.145; every step needs explicit approval
agent: build
subagent: false
---

Guarded deployment to `192.168.178.145` (Moonraker on port 80, not 7125; dropbear
SSH as `root`; BusyBox init, no systemd). Read `.opencode/rules/printer-deploy.md` first.

Do not run any command that contacts the printer until the user approves that exact command.

1. Verify build: run `/check`. Stop if it fails.
2. Confirm target and changes: show host `192.168.178.145`, artifact path, config path, and `git diff <last-deploy>..HEAD --stat`. Ask the user to confirm. Stop if not confirmed.
3. Backup: show the exact `ssh` command that copies the current binary and config to `~/picoscreen-backup/<timestamp>/`. Run only after approval.
4. Transfer: show the exact `scp` command to a staging path. Run only after approval.
5. Verify checksum on the printer against the local artifact.
6. Swap and restart: show the exact commands, including the confirmed service name. Run only after approval.
7. Health: check service status and Moonraker `/server/info`.

On any failure at steps 3–7: stop, report the failing step and exact error, and offer rollback from the backup. Do not retry automatically.
