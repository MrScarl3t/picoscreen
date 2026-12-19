# Installing PicoScreen

PicoScreen release bundles are available for `armv7`, `aarch64`, `mipsel`, and `x86_64`.
Choose a bundle for the host architecture and the desired feature tier. See
[BENCHMARKS.md](BENCHMARKS.md) for measured resource use and
[DEPLOY.md](DEPLOY.md) for the documented BusyBox deployment example.

## Install a downloaded bundle

Obtain the release archive and its `SHA256SUMS` from a trusted release source.
Verify the archive against the corresponding checksum before extracting it.
From the extracted bundle, install to an absolute, writable prefix:

```sh
sh install.sh --prefix /path/to/picoscreen --yes
```

To upgrade an existing installation, use the new bundle's installer:

```sh
sh install.sh --prefix /path/to/picoscreen --upgrade --yes
```

The upgrade preserves the existing configuration and keeps a backup of the
previous binary and configuration. To restore that backup, run the installer
with `--rollback --yes` and the same prefix. The installer does not start the
service; use the host's service manager after installation or rollback.

Install and rollback share `<prefix>/bin/.picoscreen-install.lock`. If an
installer is killed before cleanup, this directory may remain. First verify
that no installer, updater, rollback, or service restart is running for that
prefix. Preserve any `restart-state.json` and `display-ready` inside the lock
for diagnosis, then remove those stale markers and use `rmdir` on the empty
lock. Do not remove an active lock or unknown files.

For a detached update, inspect `bin/picoscreen-self-update.log` for the final
result. If publishing that log fails, the updater attempts to preserve it as
`bin/picoscreen-self-update.failed.log`. A storage failure can prevent both
files from being written; an older log is not proof of the current attempt's
result. A hard interruption can also leave `bin/.picoscreen-self-update.lock`;
check that no updater is running before removing any stale lock or state.
After rollback to an older build without display readiness support, process
liveness can be verified but the display still requires manual inspection.

## ROM and OEM integration

ROM packagers can include an official unmodified bundle, its license notices,
and checksums for offline installation. Verify the archive before unpacking;
configure the device profile and local Moonraker connection for the target.
See [OEM_GUIDE.md](OEM_GUIDE.md) for policy and attribution requirements.

OEM restrictions can be set using `--oem-disable-dev`, `--oem-hide-cfg`, or
`--oem-policy FILE`. Builds can also disable developer mode at compile time with
`-DPS_OEM_LOCK_DEV=ON`. Commercial distribution and pre-installation require a
paid written commercial license from MrScarl3t; see [LICENSE](../LICENSE).

## Channel downloads

Optional Moonraker ZIP registration supports only the stable channel. Moonraker
selects the latest prerelease for its beta channel and cannot distinguish PicoScreen
beta releases from nightly releases. Registration remains disabled until the
release pipeline guarantees the required fixed ZIP aliases.

Channel manifests and the universal installer are under development. The
planned Pages addresses in [UPDATE_MANIFEST.md](UPDATE_MANIFEST.md) are not a
claim that those files are published or available for installation.
The installer currently requires `curl` and Python 3.8 or later. Upgrades
from an unknown or mismatched installed build require the explicit
`--allow-unknown-installed` flag. Moonraker-managed ZIP updates are not yet
available.
