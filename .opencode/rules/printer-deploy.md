---
keywords:
  - deploy
  - deployment
  - printer
  - rollback
  - "192.168.178.145"
  - staging
  - install
globs:
  - "deploy/**"
  - "**/deploy*"
---

# Printer deployment rules

Target: `192.168.178.145` (Moonraker host). Deployment is strictly manual, approved by the user at each step.

Device: Elegoo Centauri Carbon 2 (`centauri-carbon-2`), OpenCentauri Cosmos
26.11.0, Kalico firmware, corexy, 532x300 panel. Moonraker listens on **port
80** (`http://192.168.178.145`); **7125 is closed**. SSH is dropbear on port 22
as `root` with key auth. The UI is `grumpyscreen`, started by a BusyBox init
script (`/etc/init.d/grumpyscreen`), not systemd - there is no `systemctl`.

## Hard rules
- Read-only probes are allowed: Moonraker `GET` (`/server/info`, `/printer/info`,
  `/printer/objects/query`) and non-mutating SSH (`uptime`, `free -h`,
  `systemctl status`, `ls`, checksum reads). Sanitize output; never print tokens.
- Every mutation is gated: `POST`/`PUT`/`DELETE`, `scp`, `rsync`, file writes,
  `systemctl start|stop|restart`, reboot/shutdown, or any deploy requires
  explicit user approval for that exact command.
- Tests and CI are offline-only; they must never contact the printer.
- A passing offline suite is required before any deploy is proposed.

## Pre-deploy checklist
1. `/check` passes in WSL (build, test, lint).
2. `git status` clean; deploy commit is tagged or recorded (ask before tagging).
3. Diff since last deploy reviewed (`git diff <last-deploy>..HEAD --stat` then targeted diff).
4. Target and artifacts confirmed by the user: host, binary path, config path.
5. Artifact checksum computed and shown to the user.

## Procedure (each step needs approval)
1. Backup: copy existing binary and config on the printer to `~/picoscreen-backup/<timestamp>/`.
2. Transfer: `scp` the new artifact to a staging path, not the live path.
3. Verify: checksum on the printer matches step 5.
4. Swap: move staged artifact into place.
5. Restart: `sudo systemctl restart <service>` (confirm service name first).
6. Health: check service status and Moonraker `/server/info` returns OK.

## Rollback
- If health fails, restore the backup and restart the service.
- Report the failing step and the exact error. Do not retry automatically.
