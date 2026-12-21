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

## Moonraker-managed Stable updates

From a verified Stable release bundle, run this command for an existing
installation of that same build. If the install is still native and runs an
older build, run the ordinary upgrade first. For a fresh install, omit
`--upgrade`. Set the prefix and
`moonraker.conf` path to match the host. Enable Moonraker's base
`[update_manager]` section. Moonraker needs write access to the prefix and
its parent directory because it replaces the prefix during a ZIP update.

```sh
sh install.sh --prefix /user-resource/picoscreen --upgrade --with-moonraker-updater --moonraker-config "$HOME/printer_data/config/moonraker.conf" --yes
```

The installer adds the following section to the root config, including when
the root config uses includes. For manual configuration, copy
`release_info.json` from the verified bundle matching the installed
`bin/BUILD-INFO` into the prefix. Add the section once and set `path` to
that prefix.

```ini
[update_manager picoscreen]
type: zip
channel: stable
repo: MrScarl3t/picoscreen
path: /user-resource/picoscreen
persistent_files:
    etc
    var
is_system_service: False
```

Reload Moonraker after registration. Its update status, Mainsail, Fluidd, and
PicoScreen's **System → Software Updates** show the Stable component when they
connect to that Moonraker instance. ZIP updates preserve `etc` and `var`
and replace the rest of the prefix. Keep any native rollback copies or logs
you need outside the prefix.
Registration keeps the previous configuration as
`moonraker.conf.picoscreen.bak` next to the root config.
On Balanced and higher tiers, **System > Software Updates** shows
**Restart required to finish update** when the installed build differs from the
running executable. After an update on BusyBox/init.d, restart PicoScreen using
its installed init script when safe. Keep `is_system_service: False` on these
hosts. A host-specific `supervisord_cli` or `sysvinit` setup could manage restarts
only if it actually controls PicoScreen and Moonraker is authorized to restart
that service. The installer configures manual restart on those providers.

On systemd, pass `--moonraker-restart systemd` to the installer, or
replace `is_system_service: False` with `managed_services: picoscreen` in a
manual block. Allow Moonraker to manage the service on that host.

## Edit PicoScreen settings in Moonraker

Pass `--expose-moonraker-config` with the explicit install prefix and the real
path to `moonraker.conf` in Moonraker's config root:

```sh
sh install.sh --prefix /user-resource/picoscreen --upgrade --expose-moonraker-config --moonraker-config "$HOME/printer_data/config/moonraker.conf" --yes
```

For a registered installation, add `--with-moonraker-updater` and use the
bundle matching the installed build. The installer puts the real
`picoscreen.cfg` in Moonraker's config directory and links the path in the
PicoScreen prefix to it. Moonraker treats file symlinks as read-only, so the
File Manager entry must be the real file. PicoScreen saves settings to that
same file. The installer refuses to overwrite an existing File Manager
entry that belongs to another installation. Restart PicoScreen to load an
edit made in File Manager.

Hardware (`device.cfg`), layout (`layout.toml`), and OEM policy
(`policy.cfg`) stay in the install prefix. `--oem-hide-cfg` keeps the
hidden user config outside File Manager. When hiding a previously exposed
config, pass the same exposure options so the installer can remove the
public file after preserving its settings.

## Channel downloads

Moonraker registration is Stable-only. If PicoScreen was set to Beta or Nightly,
the installer warns and preserves the existing setting. Add
`--switch-moonraker-channel` to the registration command to set PicoScreen's
`[updates] channel` to `0` (Stable). Moonraker's prerelease selection
combines Beta and Nightly. Use the native updater for Beta or Nightly after
removing the PicoScreen section and reloading Moonraker. Then move
`release_info.json` out of the installation prefix to clear the native
installer guard. Restore a Stable release before registering again.

GitHub excludes releases below `0.1.0` from its latest stable release
endpoint. Moonraker's Stable ZIP updater uses that endpoint, so use the
verified Stable channel bundle for manual updates during the prerelease period.

The universal installer requires `curl` and Python 3.8 or later. Upgrades
from an unknown or mismatched installed build require the explicit
`--allow-unknown-installed` flag. See [UPDATE_MANIFEST.md](UPDATE_MANIFEST.md)
for channel manifest details.
