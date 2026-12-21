# PicoScreen OEM and Custom ROM Integration Guide

This guide covers locked-down deployment, runtime policy, installer flags, and
verification for OEMs, commercial integrators, Custom ROMs, and community
firmware packagers. PicoScreen is source-available under the
[PicoScreen Source-Available License](../LICENSE), not OSI-approved open
source. Commercial use, OEM pre-installation, and commercial distribution
require a separate paid written commercial license from MrScarl3t via
[github.com/MrScarl3t/picoscreen](https://github.com/MrScarl3t/picoscreen);
see [Licensing and Contact](#licensing-and-contact).

## Why PicoScreen for Appliances and Firmware Images

- **Single static musl ELF.** Production binaries have zero `DT_NEEDED` entries
  and no dynamic interpreter. No Python, Node, browser, X11, Wayland, or shared
  library dependency is required on the device.
- **Small footprint.** Production binaries have **0 runtime dependencies**
  (static `musl`, zero `DT_NEEDED` entries). Cross-built v0.0.1 bundles span
  `armv7`, `aarch64`, and `mipsel` across all five tiers; measured `balanced`
  binaries are about 1.26 MB (`armv7`) and 1.70 MB (`mipsel`). On-device idle
  telemetry measured **1040 kB VmRSS (~1.02 MiB) / 1020 kB PSS / 0.70% idle
  CPU** on the Elegoo Centauri Carbon 2 (`armv7`, 532×300, 3.5", 100% `dp`)
  and **2256 kB VmRSS (~2.20 MiB) / 2252 kB PSS / 0.60% idle CPU / 736 kB
  Private_Dirty** on the Creality K1 Max (`mipsel`, 800×480 rotated, 4.3",
  124% `dp`), one thread each with 0 runtime dependencies.
- **Runtime discovery.** Display size/format, touch device, backlight, and
  Klipper/Kalico/Moonraker capabilities are discovered at runtime rather than
  compiled per printer model.
- **No OS integration beyond process supervision.** PicoScreen runs as one
  foreground process with a `poll()` loop. Use the provided BusyBox init script
  or wrap the executable in your platform's service manager. On-device safety
  controls (hold-to-unlock overlay, E-STOP rail, and fault-attention states)
  are described in [SAFETY.md](SAFETY.md).

## Runtime Policy (`policy.cfg`)

Runtime restrictions live in a separate read-only policy file:

- `/etc/picoscreen/policy.cfg`, or
- `<prefix>/etc/picoscreen/policy.cfg` when installed under a custom prefix.

PicoScreen reads the policy at runtime. Keep it owned by the firmware/OEM layer
(for example root-owned and not writable by the UI user or `picoscreen.cfg`
editor). The policy file is intentionally separate from the user configuration
(`picoscreen.cfg`) so that **Factory Reset preserves OEM locks**: Factory Reset
resets user preferences, not the policy file.

If `policy.cfg` is absent, all policy keys are unlocked: every boolean defaults
to `true` and `lock_settings` defaults to empty. When present, the file uses an
INI `[policy]` section with `key = value` entries.

### `[policy]` Keys and Defaults

| Key | Default | Effect when absent/unlocked | Restrictive setting |
| --- | --- | --- | --- |
| `allow_dev_mode` | `true` | Hidden developer mode can be unlocked (5-tap About) and used. | `false` hides/blocks Dev mode and its tools. |
| `allow_config_ui` | `true` | In-UI configuration/settings editing is allowed. | `false` disables configuration UI editing. |
| `allow_theme_edit` | `true` | Theme, seed color, light/dark, font, and motion controls are editable. | `false` locks theme editing to the shipped configuration. |
| `allow_network_edit` | `true` | WiFi/DHCP/static IP/gateway/DNS editing is allowed. | `false` blocks network editing in the UI. |
| `allow_printers_edit` | `true` | Printer profiles can be added, edited, deleted, or switched. | `false` blocks printer profile editing. |
| `allow_updates_ui` | `true` | Updates UI/actions are available. | `false` hides or disables the Updates UI. |
| `allow_update_channel_edit` | `true` | The update channel can be changed in Dev. Stable is the default. | `false` preserves the configured channel through UI edits, config import, and factory reset. |
| `allow_wizard` | `true` | First-boot setup wizard and manual relaunch are allowed. | `false` disables the setup wizard. |
| `allow_terminal` | `true` | Console/terminal access is allowed. | `false` blocks terminal access. |
| `allow_calibration` | `true` | Calibration actions (touch and printer calibration UIs) are allowed. | `false` blocks calibration actions. |
| `lock_settings` | empty | No individual settings are locked. | Comma-separated list of `settings.def` keys to lock against UI edits (for example `seed_color, moonraker_url, display_rotate`). |

`lock_settings` uses the raw setting keys defined in `src/config/settings.def`.
Use the exact key spelling (`moonraker_url`, `seed_color`, `display_rotate`,
`backlight`, and so on), separated by commas. Broader `allow_*` keys gate entire
surfaces; `lock_settings` locks individual settings even when the surrounding
surface is otherwise available. All keys default to unlocked when
`policy.cfg` or `[policy]` is absent.

To lock the channel while keeping update checks and installs available, set
`allow_update_channel_edit = false` and leave `allow_updates_ui = true`.
Set `[updates] channel = 0` in the shipped user configuration to select Stable
(`1` selects Beta and `2` selects Nightly). The existing
`lock_settings = update_channel` policy entry also locks channel edits.

### Example `policy.cfg`

```ini
[policy]
allow_dev_mode = false
allow_config_ui = false
allow_theme_edit = false
allow_network_edit = false
allow_printers_edit = true
allow_updates_ui = false
allow_wizard = false
allow_terminal = false
allow_calibration = false
lock_settings = seed_color, moonraker_url, display_rotate, backlight
```

Place the file at `/etc/picoscreen/policy.cfg` for a system-wide image, or
under `<prefix>/etc/picoscreen/policy.cfg` for a prefix-local install.

## Compile-Time Developer Mode Lock

For factory images that must never expose developer tooling, configure CMake
with:

```sh
-DPS_OEM_LOCK_DEV=ON
```

This compiles developer mode out of the binary (the hidden 5-tap unlock, Dev
nav entry/screen, and associated developer tools/export paths are omitted from
the build), so it cannot be re-enabled by runtime configuration or by
`policy.cfg`. It does not replace runtime policy for the rest of the UI. Use
both layers for defense in depth:

- Compile with `-DPS_OEM_LOCK_DEV=ON` to remove dev code from the image.
- Ship `allow_dev_mode = false` in `policy.cfg` for consistency and future
  builds that do not set the compile-time flag.

## Installer Flags

The release bundle `install.sh` supports the standard `--prefix`, `--upgrade`,
`--rollback`, and `--yes` options plus OEM deployment flags:

| Flag | Behavior |
| --- | --- |
| `--oem-disable-dev` | Installs an OEM policy that sets `allow_dev_mode = false`. |
| `--oem-hide-cfg` | Sets `allow_config_ui = false` in the OEM policy, stores the user configuration at hidden `$PREFIX/var/.picoscreen.cfg` with mode `0600`, and wires `--config "$PREFIX/var/.picoscreen.cfg"` into the init script/launcher. |
| `--oem-policy <file>` | Installs the supplied policy file as the bundled policy (`<prefix>/etc/picoscreen/policy.cfg`). |
| `--prefix <dir>` | Absolute install root (for example `/user-resource/picoscreen` or `/opt/picoscreen`). |
| `--upgrade` | Backs up the current binary and config, then installs the bundle; existing user config is preserved. |
| `--rollback` | Restores the backed-up binary and config (with checksum verification when available). |
| `--yes` | Required before any file write. |

Examples:

```sh
# Locked-down OEM install with dev mode disabled and hidden config
sh install.sh --prefix /user-resource/picoscreen \
  --oem-disable-dev --oem-hide-cfg --yes

# Install with a prepared policy file
sh install.sh --prefix /opt/picoscreen \
  --oem-policy ./policy.cfg --yes
```

`--oem-hide-cfg` moves the editable user preferences to
`$PREFIX/var/.picoscreen.cfg` (mode `0600`) and ensures the launcher passes
`--config "$PREFIX/var/.picoscreen.cfg"`. The policy remains separate at
`$PREFIX/etc/picoscreen/policy.cfg` (or `/etc/picoscreen/policy.cfg`), so a
user config reset does not restore OEM restrictions.

## Moonraker Update Manager

Use a verified Stable bundle and point `--moonraker-config` at the firmware's
actual configuration. Enable the base `[update_manager]` section first.

```sh
sh install.sh --prefix /user-resource/picoscreen --upgrade --with-moonraker-updater --moonraker-config "$HOME/printer_data/config/moonraker.conf" --yes
```

Use the bundle matching the installed build, or run the ordinary upgrade first.

For manual registration, put the matching Stable bundle's `release_info.json`
in the prefix and add this block once:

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

The ZIP updater preserves OEM policy at `etc/picoscreen/policy.cfg` and
hidden user configuration under `var`. Moonraker's update access is governed
by its own authorization settings. On BusyBox/init.d, restart the display
service after the ZIP update. See [INSTALL.md](INSTALL.md) for systemd.

`--expose-moonraker-config` shares the visible user config with File
Manager. With `--oem-hide-cfg`, the installer skips exposure and removes a
previously exposed PicoScreen user config from the supplied Moonraker
config root after migrating it to the hidden path.

## Init and Service Hooks

### BusyBox init

The shipped `packaging/picoscreen.initd` uses `start-stop-daemon`, a pidfile,
and explicit device/URL arguments. With `--oem-hide-cfg`, the launcher uses the
hidden config path:

```sh
PREFIX=/user-resource/picoscreen
CONFIG=$PREFIX/var/.picoscreen.cfg
LAYOUT=$PREFIX/etc/picoscreen/layout.toml
DAEMON=$PREFIX/bin/picoscreen

start-stop-daemon -S -b -m -p /var/run/picoscreen.pid -x "$DAEMON" -- \
  --config "$CONFIG" \
  --layout "$LAYOUT" \
  --url http://127.0.0.1:80 \
  --fb /dev/fb0 \
  --touch /dev/input/event0
```

Install the init script as executable under `/etc/init.d/picoscreen` and add
the platform's boot hook (for example an OpenCentauri Cosmos runlevel hook
ordered after the vendor GUI launcher). See [DEPLOY.md](DEPLOY.md) for the
verified Centauri Carbon 2 layout and rollback procedure.

### systemd integration

Wrap the same invocation in a unit appropriate for your firmware image:

```ini
[Unit]
Description=PicoScreen Klipper touch UI
After=network-online.target moonraker.service
Wants=network-online.target

[Service]
Type=simple
ExecStart=/opt/picoscreen/bin/picoscreen \
  --config /opt/picoscreen/var/.picoscreen.cfg \
  --layout /opt/picoscreen/etc/picoscreen/layout.toml \
  --url http://127.0.0.1:80
Restart=on-failure
RestartSec=2

[Install]
WantedBy=multi-user.target
```

Pass `--fb` and `--touch` explicitly if runtime discovery is ambiguous on your
hardware. PicoScreen ships the BusyBox script in the bundle; the systemd unit
above is an example integration for images that use systemd.

## Upgrade and Rollback

Verify the release archive before extracting, then use the installer with an
explicit prefix:

```sh
sha256sum -c SHA256SUMS
tar -xzf picoscreen-<version>-<isa>-<tier>.tar.gz
cd picoscreen-<version>-<isa>-<tier>

# First install
sh install.sh --prefix /user-resource/picoscreen --yes

# Upgrade (backs up binary and config; preserves existing config)
sh install.sh --prefix /user-resource/picoscreen --upgrade --yes

# Roll back to the previous installed binary/config
sh install.sh --prefix /user-resource/picoscreen --rollback --yes
```

Keep `policy.cfg` in a read-only firmware location or outside the user config
path so it survives Factory Reset and user-initiated upgrades. Back up the
policy file with your firmware image; `install.sh --rollback` restores the
installed binary and user config backup.

## Verification Checklist

Run these checks on the downloaded archive and on the installed binary:

```sh
# Verify all release archive hashes
sha256sum -c SHA256SUMS

# Verify per-bundle hashes and metadata
extract_dir=picoscreen-<version>-<isa>-<tier>
cat "$extract_dir/BUILD-INFO"
sha256sum "$extract_dir/picoscreen"

# Confirm static, stripped ELF with no shared dependencies
file "$extract_dir/picoscreen"
readelf -d "$extract_dir/picoscreen"   # must show no NEEDED entries
readelf -l "$extract_dir/picoscreen"   # must show no INTERP segment
readelf -S "$extract_dir/picoscreen"   # must show no .symtab section
```

Also confirm `LICENSE` and `THIRD_PARTY_LICENSES.md` from the bundle remain
included in any non-commercial Custom ROM/community firmware distribution, that
the binary is the unmodified Official Release binary, and that `SHA256SUMS` is
retained intact.

## Licensing and Contact

- **OEMs, hardware manufacturers, and commercial distributors** must obtain a
  **paid written commercial license** from MrScarl3t before
  pre-installing or commercially distributing PicoScreen, including commercial
  use, paid deployment, and OEM pre-installation. Contact the repository owner
  through their GitHub profile (`MrScarl3t`) or open an issue on the PicoScreen
  GitHub repository.
- **Non-commercial Custom ROM and community firmware packages** may bundle
  Official Release binaries unmodified with attribution, this license,
  `THIRD_PARTY_LICENSES.md`, and intact `SHA256SUMS`. They may not publish,
  host, or distribute modified, third-party-compiled, or competing binaries.
- **Self-installers** may install Official Release binaries for personal or
  end-user use. Local source builds are for development and Pull Request
  testing only.

See [LICENSE](../LICENSE) and [CONTRIBUTING.md](../CONTRIBUTING.md) for the full
terms and contributor license grant.
