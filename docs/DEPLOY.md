# Deploying PicoScreen on OpenCentauri Cosmos (BusyBox init)

Target verified in M8b: Elegoo Centauri Carbon 2, OpenCentauri Cosmos 26.11.0,
Kalico firmware, `/dev/fb0` 532x300 32bpp (stride 2128), Sitronix touch on
`event0`, `platform/backlight` 0-100, Moonraker on port **80**.

## Layout

`packaging/install.sh` writes the application below `--prefix`:

```
/user-resource/picoscreen/bin/picoscreen
/user-resource/picoscreen/bin/picoscreen.bak
/user-resource/picoscreen/etc/picoscreen/picoscreen.cfg
/user-resource/picoscreen/etc/picoscreen/layout.toml
```

`/user-resource` is a writable ext4 partition; `/` is read-only squashfs and
`/etc` is an overlay. Install bundles and the init script under
`/user-resource`, then link the init script into `/etc/init.d`.

## Moonraker Update Manager

Run the following from the verified Stable bundle. Adjust the config path
to match the firmware and enable the base `[update_manager]` section.

```sh
sh install.sh --prefix /user-resource/picoscreen --upgrade --with-moonraker-updater --moonraker-config "$HOME/printer_data/config/moonraker.conf" --yes
```

Use the bundle matching the installed build, or run the ordinary upgrade first.

For manual registration, put the matching Stable bundle's `release_info.json`
in the prefix and add this block once to `moonraker.conf`:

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

Reload Moonraker to pick up the block. When an idle ZIP update completes,
restart PicoScreen with the installed init script, for example
`/etc/init.d/picoscreen restart` if installed under that name. Keep the init
entry outside the ZIP-managed prefix. See [INSTALL.md](INSTALL.md) for the
systemd variant.

## Install / upgrade / rollback

```sh
# On the printer, from the unpacked bundle:
sh install.sh --prefix /user-resource/picoscreen --yes
sh install.sh --prefix /user-resource/picoscreen --upgrade --yes
sh install.sh --prefix /user-resource/picoscreen --rollback --yes
```

`--upgrade` backs up the current binary to `bin/picoscreen.bak` (with
`picoscreen.bak.sha256`) and the current config to `picoscreen.cfg.bak`.
`--rollback` verifies the backup checksum when present, restores both, and
removes the staged backup. The install script never starts the binary.

A guarded in-app update uses the installed helper to verify the restarted
display. After the display is ready, it publishes both updater scripts from
the verified bundle. If activation or script publication fails, the installer
restores the previous binary, build identity, and updater scripts before
recovering the service. A manual binary rollback keeps the newest successfully
installed updater scripts.

Preserve the argument order and meaning of the helper's `--preflight`,
`--verify`, and `--launch` modes for installed and rollback binaries. A
guarded bundle's `install.sh` calls the already-installed helper through
`--guard-service`, `--restart-updated`, and `--restart-restored`. Keep those
modes compatible with the installed helper, including the `restart-state.json`
format and the PID in the `display-ready` marker. Introduce incompatible
changes through a compatibility release before making the new protocol
mandatory.

First install writes the bundle config. Set the on-device URL and hardware
paths, or override them in the init script environment:

```ini
[connection]
moonraker_url: http://127.0.0.1:80
```

When using an explicit OEM policy, set `PICOSCREEN_POLICY` to its absolute path
in the service environment. The shipped init script passes it as `--policy` on
start and restart. In-app updates verify that the restarted service uses the
same policy as the running service. Install an init script that reports support
through `supports-policy` before attempting a guarded update with an explicit
policy.

The shipped `picoscreen.initd` passes `--url http://127.0.0.1:80`,
`--fb /dev/fb0`, and `--touch /dev/input/event0` explicitly, and uses
`--config`/`--layout` from the prefix.

## BusyBox service

There is no systemd. Copy the init script and make it executable:

```sh
cp picoscreen.initd /etc/init.d/picoscreen
chmod 755 /etc/init.d/picoscreen
/etc/init.d/picoscreen start|stop|restart|status
```

The script uses BusyBox `start-stop-daemon`, writes `/var/run/picoscreen.pid`,
and stops the stock printer UI before starting so PicoScreen owns `/dev/fb0` and
`event0`. `PICOSCREEN_RESTORE_GUI=1 /etc/init.d/picoscreen stop` starts the
stock printer UI again for a clean rollback. The GUI process is identified by
`/var/run/gui.pid`, the same pidfile `gui-switcher` uses.

### Creality K1 Max boot handoff

With `/etc/init.d/picoscreen` installed, copy the K1 Max handoff from a
checkout to the printer. The boot sequence runs it after the existing screen
service. From the checkout on the printer, enable it with:

```sh
cp packaging/picoscreen-k1m.initd /etc/init.d/S99picoscreen
chmod 755 /etc/init.d/S99picoscreen
/etc/init.d/S99picoscreen start
```

To stop PicoScreen, restore the previous screen service, and disable the
handoff on subsequent boots:

```sh
/etc/init.d/S99picoscreen disable && rm /etc/init.d/S99picoscreen
```

The handoff does not delete the previous service. Verify automatic startup
after a separately authorized reboot.

### Reboot persistence hook (verified on Elegoo Centauri Carbon 2)

Cosmos boots into runlevel 5 (`/etc/inittab` -> `/etc/init.d/rc 5`). The vendor
GUI launcher is `/etc/rc5.d/S96gui-switcher`. Add one later symlink in the
persistent `/etc` overlay so PicoScreen's init script stops the vendor UI and
takes the framebuffer/touch after it starts:

```sh
ln -s ../init.d/picoscreen /etc/rc5.d/S97picoscreen
```

This does not change `config-manager ui screen_ui`; the vendor UI still starts
first and PicoScreen's stock-UI handoff cleans it up. It requires the init
script to be installed at `/etc/init.d/picoscreen`. Verify with
`ls -l /etc/rc5.d/S9*` and `/etc/init.d/picoscreen status` after a power cycle.
Note: the symlink was installed on Elegoo Centauri Carbon 2 and service health verified, but an
actual reboot was not exercised during release validation.

## gui-switcher coordination

`gui-switcher` starts whichever UI is configured in
`config-manager ui screen_ui`. Use the helper to switch atomically. Moonraker ZIPs ship
it at `bin/picoscreen-switch.sh`. With a tarball install, copy the bundled
helper to `$PREFIX/bin/picoscreen-switch.sh` if you use it. The init.d service and
its boot symlink have no dependency on the helper.

```sh
"$PREFIX/bin/picoscreen-switch.sh" enable
"$PREFIX/bin/picoscreen-switch.sh" disable
"$PREFIX/bin/picoscreen-switch.sh" status
```

`enable` records the previous value in `/etc/picoscreen/previous-ui`, sets
`screen_ui` to `picoscreen`, and restarts the service. `disable` restores the
previous value (default vendor touch UI) before stopping PicoScreen, so a reboot
or rollback lands back on the vendor UI. Setting `screen_ui` is a persistent
mutation; do it only with deploy authorization.

## Deploy checklist

1. `/check` passes in WSL; bundle checksums verified.
2. Back up the live binary and config (install.sh does this on `--upgrade`).
3. Stage the bundle under `/user-resource`, verify SHA-256, then install.
4. Install/refresh `/etc/init.d/picoscreen`, start it, and confirm the display
   paints at 532x300 with no stride artifacts.
5. Confirm the WebSocket to Moonraker is live and Kalico/Cosmos are
   detected.
6. Record `VmRSS`, `Pss`, and CPU from `/proc/<pid>/status` and
   `/proc/<pid>/smaps_rollup`.
7. Rollback test: `install.sh --rollback --yes`, stop PicoScreen with
   `PICOSCREEN_RESTORE_GUI=1`, confirm the stock printer UI returns, then reinstall.
