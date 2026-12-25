#!/bin/sh
# Purpose: Install, upgrade, or roll back a packaged PicoScreen binary and config.
# Ownership: Updates --prefix and explicitly selected Moonraker integrations.
# Threading: Single-shot script; not reentrant, relies on unique temp suffixes.
# Lifetime: Creates temp files beside their targets and removes them on exit.
# Related: scripts/package-releases.sh, config/picoscreen.cfg.example.
#
# POSIX sh only (dash, BusyBox ash). Every write requires an explicit --yes.
# Verifies the bundle binary, config, and layout SHA-256 from BUILD-INFO.

set -eu
umask 022

NAME=picoscreen
PREFIX=
MODE=install
ASSUME_YES=0
MOONRAKER_UPDATER=0
EXPOSE_MOONRAKER_CONFIG=0
MOONRAKER_CONFIG=
MOONRAKER_CHANNEL=stable
MOONRAKER_RESTART=manual
SWITCH_MOONRAKER_CHANNEL=0
LOCK_DIR=
CFG_TXN_DIR=
CFG_BAK_TXN_DIR=
REPLACING=0
EXPECT_BINARY=
EXPECT_INFO=
TMP_BIN=
TMP_CFG=
TMP_LAYOUT=
TMP_SUM=
TMP_POLICY=
TMP_LAUNCH=
TMP_DEVICE=
TMP_INFO=
TMP_GET=
TMP_HELPER=
TMP_RELEASE_INFO=
TMP_CHANNEL=
TMP_MIGRATE=
GUARD=
GUARD_ACTIVATING=0
OEM_DISABLE_DEV=0
OEM_HIDE_CFG=0
OEM_POLICY_SRC=
MOONRAKER_PORT=${PICOSCREEN_MOONRAKER_PORT:-}

die() {
    printf 'install.sh: %s\n' "$*" >&2
    exit 1
}

say() {
    printf 'install.sh: %s\n' "$*"
}

usage() {
    cat <<'EOF'
Usage: install.sh [--prefix DIR] [--upgrade | --rollback] [OEM FLAGS] --yes

  --prefix DIR        Install root (default: $HOME/.local). Must be absolute.
  --upgrade           Back up the current binary and config, then install this bundle.
                      Existing picoscreen.cfg is preserved, never overwritten.
  --rollback          Restore picoscreen.bak (verified when its .sha256 exists).
  --oem-disable-dev   Write allow_dev_mode = false into policy.cfg (merged, 0644).
  --oem-hide-cfg      Write allow_config_ui = false into policy.cfg, store user config
                      at DIR/var/.picoscreen.cfg (0600), and install a hidden-config
                      launcher.
  --oem-policy FILE   Install FILE as DIR/etc/picoscreen/policy.cfg (0644).
  --with-moonraker-updater --moonraker-config FILE
                      Register GitHub ZIP updates for a dedicated --prefix.
  --expose-moonraker-config --moonraker-config FILE
                      Show the user config in Moonraker File Manager.
                      Requires explicit --prefix. OEM hidden configs stay private.
  --moonraker-channel stable
  --switch-moonraker-channel  Set PicoScreen [updates] channel to stable (0).
  --moonraker-restart manual|systemd (default: manual)
  --yes               Required before any file is written.
  -h, --help          Show this help.

Layout written below DIR:
  bin/picoscreen              installed binary
  bin/picoscreen.bak          previous binary for rollback
  bin/BUILD-INFO              verified build identity
  bin/get-picoscreen.sh      channel installer, when present in the bundle
  bin/picoscreen-self-update.sh  service update helper, when bundled
  bin/picoscreen-launch       hidden-config launcher (--oem-hide-cfg only)
  etc/picoscreen/picoscreen.cfg
  etc/picoscreen/layout.toml
  etc/picoscreen/device.cfg   hardware profile seeded once when absent
  etc/picoscreen/policy.cfg   OEM runtime policy (when OEM flags are used)
EOF
}

cleanup() {
    if [ "$REPLACING" -eq 1 ]; then
        if ! restore_replacements; then
            printf 'install.sh: recovery incomplete; kept snapshots in %s%s\n' \
                "$LOCK_DIR" "${CFG_TXN_DIR:+ and $CFG_TXN_DIR}" >&2
            return 1
        fi
        if [ "$GUARD_ACTIVATING" -eq 1 ]; then
            guard_update --restart-restored ||
                printf 'install.sh: previous build restored on disk; PicoScreen service recovery requires attention\n' >&2
        fi
    fi
    [ -z "$TMP_BIN" ] || rm -f "$TMP_BIN"
    [ -z "$TMP_CFG" ] || rm -f "$TMP_CFG"
    [ -z "$TMP_LAYOUT" ] || rm -f "$TMP_LAYOUT"
    [ -z "$TMP_SUM" ] || rm -f "$TMP_SUM"
    [ -z "$TMP_POLICY" ] || rm -f "$TMP_POLICY"
    [ -z "$TMP_LAUNCH" ] || rm -f "$TMP_LAUNCH"
    [ -z "$TMP_DEVICE" ] || rm -f "$TMP_DEVICE"
    [ -z "$TMP_INFO" ] || rm -f "$TMP_INFO"
    [ -z "$TMP_GET" ] || rm -f "$TMP_GET"
    [ -z "$TMP_HELPER" ] || rm -f "$TMP_HELPER"
    [ -z "$TMP_RELEASE_INFO" ] || rm -f "$TMP_RELEASE_INFO"
    [ -z "$TMP_CHANNEL" ] || rm -f "$TMP_CHANNEL"
    [ -z "$TMP_MIGRATE" ] || rm -f "$TMP_MIGRATE"
    if [ -n "$LOCK_DIR" ]; then
        clear_replacements
        [ -z "$GUARD" ] || rm -f "$LOCK_DIR/restart-state.json" "$LOCK_DIR/display-ready"
        rmdir "$LOCK_DIR"
    fi
}
trap cleanup EXIT
trap 'exit 1' HUP INT TERM

BUNDLE_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd) ||
    die "cannot locate bundle directory"

while [ $# -gt 0 ]; do
    case $1 in
    --prefix)
        [ $# -ge 2 ] || die "--prefix requires a directory"
        PREFIX=$2
        shift 2
        ;;
    --prefix=*)
        PREFIX=${1#*=}
        shift
        ;;
    --upgrade)
        MODE=upgrade
        shift
        ;;
    --rollback)
        MODE=rollback
        shift
        ;;
    --expect-installed)
        [ $# -ge 3 ] || die "--expect-installed requires binary and identity checksums"
        EXPECT_BINARY=$2
        EXPECT_INFO=$3
        shift 3
        ;;
    --guarded-update)
        [ "$#" -ge 11 ] || die "invalid guarded update arguments"
        GUARD=$2
        GUARD_POLICY=$3
        GUARD_PORT=$4
        GUARD_TIME=$5
        GUARD_CHANNEL=$6
        GUARD_ISA=$7
        GUARD_TIER=$8
        GUARD_VERSION=$9
        GUARD_COMMIT=${10}
        GUARD_DIGEST=${11}
        shift 11
        ;;
    --oem-disable-dev)
        OEM_DISABLE_DEV=1
        shift
        ;;
    --oem-hide-cfg)
        OEM_HIDE_CFG=1
        shift
        ;;
    --oem-policy)
        [ $# -ge 2 ] || die "--oem-policy requires a file"
        OEM_POLICY_SRC=$2
        shift 2
        ;;
    --oem-policy=*)
        OEM_POLICY_SRC=${1#*=}
        shift
        ;;
    --yes | -y)
        ASSUME_YES=1
        shift
        ;;
    --with-moonraker-updater)
        MOONRAKER_UPDATER=1
        shift
        ;;
    --expose-moonraker-config)
        EXPOSE_MOONRAKER_CONFIG=1
        shift
        ;;
    --moonraker-config)
        [ "$#" -ge 2 ] || die "--moonraker-config requires a path"
        MOONRAKER_CONFIG=$2
        shift 2
        ;;
    --moonraker-channel)
        [ "$#" -ge 2 ] || die "--moonraker-channel requires stable"
        MOONRAKER_CHANNEL=$2
        shift 2
        ;;
    --switch-moonraker-channel)
        SWITCH_MOONRAKER_CHANNEL=1
        shift
        ;;
    --moonraker-restart)
        [ "$#" -ge 2 ] || die "--moonraker-restart requires manual or systemd"
        MOONRAKER_RESTART=$2
        shift 2
        ;;
    -h | --help)
        usage
        exit 0
        ;;
    *)
        die "unknown option: $1"
        ;;
    esac
done

register_moonraker() {
    python3 -I "$BUNDLE_DIR/picoscreen-moonraker-register.py" "$@" \
        --release-info "$BUNDLE_DIR/release_info.json" --build-info "$BUNDLE_DIR/BUILD-INFO" \
        "$MOONRAKER_CONFIG" "$PREFIX" "$MOONRAKER_CHANNEL" "$MOONRAKER_RESTART"
}
expose_moonraker_config() {
    if [ "$OEM_HIDE_CFG" -eq 1 ]; then
        set -- "$@" --oem-hide-cfg
    fi
    python3 -I "$BUNDLE_DIR/picoscreen-moonraker-register.py" --expose-config "$@" \
        "$MOONRAKER_CONFIG" "$PREFIX" "$MOONRAKER_CHANNEL" "$MOONRAKER_RESTART"
}
publish_moonraker_registration() {
    fresh_release_info=0
    if [ -e "$PREFIX/release_info.json" ]; then
        cmp -s "$BUNDLE_DIR/release_info.json" "$PREFIX/release_info.json" ||
            die "existing Moonraker release metadata differs; update through Moonraker"
    else
        mv -f "$TMP_RELEASE_INFO" "$PREFIX/release_info.json" ||
            die "failed to install release metadata"
        TMP_RELEASE_INFO=
        fresh_release_info=1
    fi
    if ! register_moonraker --install-lock-fd 9 9<"$LOCK_DIR"; then
        if [ "$fresh_release_info" -eq 1 ]; then
            rm -f "$PREFIX/release_info.json" || die "failed to clear incomplete Moonraker metadata"
        fi
        die "Moonraker ZIP registration failed; PicoScreen remains available"
    fi
    if [ -n "$TMP_CHANNEL" ]; then
        mv -f "$TMP_CHANNEL" "$channel_config" ||
            die "Moonraker ZIP updater registered, but PicoScreen channel could not be changed"
        TMP_CHANNEL=
        say "set PicoScreen [updates] channel = 0 (stable)"
    fi
    say "Moonraker ZIP updater registered; reload Moonraker when safe"
}
stage_moonraker_release_info() {
    TMP_RELEASE_INFO=$(mktemp "$PREFIX/.release_info.json.new.XXXXXX") ||
        die "cannot stage Moonraker release metadata"
    cp "$BUNDLE_DIR/release_info.json" "$TMP_RELEASE_INFO" || die "failed to stage release metadata"
    chmod 644 "$TMP_RELEASE_INFO" || die "failed to set release metadata mode"
}
if [ "$MOONRAKER_UPDATER" -eq 1 ]; then
    [ -n "$PREFIX" ] && [ -n "$MOONRAKER_CONFIG" ] && [ "$MODE" != rollback ] &&
        [ -z "$GUARD" ] || die "Moonraker ZIP setup requires explicit --prefix and --moonraker-config"
elif { [ -n "$MOONRAKER_CONFIG" ] && [ "$EXPOSE_MOONRAKER_CONFIG" -ne 1 ]; } ||
    [ "$MOONRAKER_CHANNEL" != stable ] || [ "$MOONRAKER_RESTART" != manual ] || [ "$SWITCH_MOONRAKER_CHANNEL" -ne 0 ]; then
    die "Moonraker configuration options require --with-moonraker-updater"
fi
if [ "$EXPOSE_MOONRAKER_CONFIG" -eq 1 ]; then
    [ -n "$PREFIX" ] && [ -n "$MOONRAKER_CONFIG" ] && [ "$MODE" != rollback ] &&
        [ -z "$GUARD" ] || die "Moonraker config exposure requires explicit --prefix and --moonraker-config"
fi

stage_moonraker_channel() {
    channel_config=$CFG
    if [ -f "$CFG_HIDDEN" ]; then
        channel_config=$CFG_HIDDEN
    fi
    [ -f "$channel_config" ] || return 0
    existing=$(awk '
        /^[[:space:]]*\[/ { updates = ($0 ~ /^[[:space:]]*\[updates\][[:space:]]*([#;].*)?$/) }
        updates && /^[[:space:]]*channel[[:space:]]*[:=]/ {
            value = $0
            sub(/^[^:=]*[:=][[:space:]]*/, "", value)
            sub(/[[:space:]]*([#;].*)?$/, "", value)
            if (value ~ /^[+-]?0*[012]$/ && value + 0 >= 0) channel = value + 0
        }
        END { print channel }
    ' "$channel_config") || die "cannot read PicoScreen update channel"
    case $existing in
        1|2) ;;
        *) return 0 ;;
    esac
    if [ "$SWITCH_MOONRAKER_CHANNEL" -eq 0 ]; then
        printf '%s\n' "install.sh: warning: Moonraker ZIP updater manages stable (channel = 0); keeping PicoScreen channel = $existing. Use --switch-moonraker-channel to switch." >&2
        return 0
    fi
    [ ! -L "$channel_config" ] || die "cannot switch channel in a symbolic link"
    TMP_CHANNEL=$(mktemp "$channel_config.channel.XXXXXX") || die "cannot stage PicoScreen channel"
    cp -p "$channel_config" "$TMP_CHANNEL" || die "cannot preserve PicoScreen config mode"
    awk '
        /^[[:space:]]*\[/ { updates = ($0 ~ /^[[:space:]]*\[updates\][[:space:]]*([#;].*)?$/) }
        updates && /^[[:space:]]*channel[[:space:]]*[:=][[:space:]]*[+-]?0*[012][[:space:]]*([#;].*)?$/ {
            match($0, /^[^:=]*[:=][[:space:]]*/)
            key = substr($0, 1, RLENGTH)
            value = substr($0, RLENGTH + 1)
            sub(/^[+-]?0*[012]/, "0", value)
            $0 = key value
        }
        { print }
    ' "$channel_config" >"$TMP_CHANNEL" || die "cannot stage stable PicoScreen channel"
    sync || die "sync failed"
}

if [ -z "$PREFIX" ]; then
    [ -n "${HOME:-}" ] || die "--prefix is required when HOME is unset"
    PREFIX=$HOME/.local
fi
case $PREFIX in
/*) ;;
*) die "--prefix must be an absolute path: $PREFIX" ;;
esac
while [ "$PREFIX" != / ] && [ "${PREFIX%/}" != "$PREFIX" ]; do
    PREFIX=${PREFIX%/}
done
[ "$PREFIX" != / ] || PREFIX=
if [ "$MOONRAKER_UPDATER" -ne 1 ] && [ -f "$PREFIX/release_info.json" ]; then
    die "this prefix is Moonraker-managed; use Moonraker or register explicitly again"
fi

if [ -n "$OEM_POLICY_SRC" ]; then
    [ -f "$OEM_POLICY_SRC" ] || die "--oem-policy file not found: $OEM_POLICY_SRC"
    [ -r "$OEM_POLICY_SRC" ] || die "--oem-policy file is not readable: $OEM_POLICY_SRC"
fi
if [ -n "$MOONRAKER_PORT" ]; then
    case $MOONRAKER_PORT in
        *[!0-9]* | ??????*) die "invalid Moonraker port" ;;
    esac
    [ "$MOONRAKER_PORT" -ge 1 ] && [ "$MOONRAKER_PORT" -le 65535 ] ||
        die "invalid Moonraker port"
fi

BIN_DIR=$PREFIX/bin
DEST=$BIN_DIR/$NAME
BAK=$DEST.bak
BAK_SUM=$BAK.sha256
INFO=$BIN_DIR/BUILD-INFO
INFO_BAK=$INFO.bak
ETC_DIR=$PREFIX/etc/picoscreen
POLICY=$ETC_DIR/policy.cfg
CFG_DEFAULT=$ETC_DIR/picoscreen.cfg
HIDDEN_DIR=$PREFIX/var
CFG_HIDDEN=$HIDDEN_DIR/.picoscreen.cfg
CFG_EXPOSED=0
if [ -L "$CFG_DEFAULT" ]; then
    CFG_EXPOSED=1
fi
if [ "$OEM_HIDE_CFG" -eq 1 ]; then
    if [ "$CFG_EXPOSED" -eq 1 ] && [ "$EXPOSE_MOONRAKER_CONFIG" -ne 1 ]; then
        die "hiding an exposed config requires --expose-moonraker-config and --moonraker-config"
    fi
    CFG=$CFG_HIDDEN
    CFG_DIR=$HIDDEN_DIR
    CFG_BAK_DIR=$HIDDEN_DIR
    CFG_BAK=$CFG_HIDDEN.bak
else
    CFG=$CFG_DEFAULT
    CFG_DIR=$ETC_DIR
    CFG_BAK_DIR=$ETC_DIR
    CFG_BAK=$CFG_DEFAULT.bak
    if [ "$CFG_EXPOSED" -eq 1 ]; then
        CFG=$(readlink -f "$CFG_DEFAULT") || die "cannot resolve the linked user config"
        [ "${CFG##*/}" = picoscreen.cfg ] && [ -f "$CFG" ] && [ ! -L "$CFG" ] ||
            die "linked user config must point to a regular picoscreen.cfg"
        CFG_DIR=${CFG%/*}
    fi
fi
LAYOUT=$ETC_DIR/layout.toml
DEVICE_CFG=$ETC_DIR/device.cfg
LAUNCHER=$BIN_DIR/picoscreen-launch

if command -v sha256sum >/dev/null 2>&1; then
    SHA_TOOL=sha256sum
elif command -v shasum >/dev/null 2>&1; then
    SHA_TOOL=shasum
elif command -v openssl >/dev/null 2>&1; then
    SHA_TOOL=openssl
else
    die "no sha256 tool found (need sha256sum, shasum, or openssl)"
fi

# Prints the lowercase SHA-256 of $1; returns nonzero on read/hash failure.
sha256_of() {
    case $SHA_TOOL in
    sha256sum)
        _out=$(sha256sum "$1" 2>/dev/null) || return 1
        ;;
    shasum)
        _out=$(shasum -a 256 "$1" 2>/dev/null) || return 1
        ;;
    openssl)
        _out=$(openssl dgst -sha256 "$1" 2>/dev/null) || return 1
        set -- $_out
        [ $# -ge 1 ] || return 1
        for _last do :; done
        printf '%s\n' "$_last"
        return 0
        ;;
    esac
    set -- $_out
    [ $# -ge 1 ] || return 1
    printf '%s\n' "$1"
}

require_writable_dir() {
    [ -d "$1" ] || die "missing directory: $1"
    [ -w "$1" ] || die "directory is not writable: $1"
}

acquire_install_lock() {
    mkdir -p "$BIN_DIR" || die "failed to create binary directory"
    _lock=$BIN_DIR/.picoscreen-install.lock
    mkdir "$_lock" 2>/dev/null || die "cannot lock installation (another install or rollback may be running)"
    LOCK_DIR=$_lock
}

# The replacement and its snapshot both live on the destination filesystem.
# An empty replacement removes the file. The lock covers publication and undo.
replace_file() {
    _snapshot=$3/${2##*/}.previous
    [ ! -d "$2" ] || die "cannot replace directory $2"
    if [ -e "$2" ] || [ -L "$2" ]; then
        [ -f "$2" ] || [ -L "$2" ] || die "cannot replace non-file $2"
        if [ -L "$2" ] || ! ln "$2" "$_snapshot" 2>/dev/null; then
            cp -pP "$2" "$_snapshot" || die "failed to snapshot $2"
        fi
    fi
    : > "$_snapshot.pending" || die "failed to record replacement of $2"
    if [ -n "$1" ]; then
        if mv -f "$1" "$2"; then
            return 0
        fi
    elif rm -f "$2"; then
        return 0
    fi
    rm -f "$_snapshot.pending" || die "failed to clear replacement record for $2"
    die "failed to replace $2"
}

restore_file() {
    _snapshot=$2/${1##*/}.previous
    [ -f "$_snapshot.pending" ] || return 0
    if [ -e "$_snapshot" ] || [ -L "$_snapshot" ]; then
        if [ -L "$_snapshot" ] || [ -L "$1" ] || ! [ "$_snapshot" -ef "$1" ]; then
            mv -f "$_snapshot" "$1" || return 1
        fi
    else
        rm -f "$1" || return 1
    fi
    rm -f "$_snapshot.pending"
}

restore_replacements() {
    _recovered=0
    if [ -n "$CFG_TXN_DIR" ]; then
        restore_file "$CFG" "$CFG_TXN_DIR" || _recovered=1
    fi
    if [ -n "$CFG_BAK_TXN_DIR" ]; then
        restore_file "$CFG_BAK" "$CFG_BAK_TXN_DIR" || _recovered=1
    fi
    restore_file "$INFO" "$LOCK_DIR" || _recovered=1
    restore_file "$DEST" "$LOCK_DIR" || _recovered=1
    restore_file "$BIN_DIR/picoscreen-self-update.sh" "$LOCK_DIR" || _recovered=1
    restore_file "$BIN_DIR/get-picoscreen.sh" "$LOCK_DIR" || _recovered=1
    restore_file "$INFO_BAK" "$LOCK_DIR" || _recovered=1
    restore_file "$BAK_SUM" "$LOCK_DIR" || _recovered=1
    restore_file "$BAK" "$LOCK_DIR" || _recovered=1
    restore_file "$POLICY" "$LOCK_DIR" || _recovered=1
    restore_file "$LAUNCHER" "$LOCK_DIR" || _recovered=1
    return "$_recovered"
}

clear_replacements() {
    rm -f "$LOCK_DIR/"*.previous "$LOCK_DIR/"*.previous.pending
    if [ -n "$CFG_TXN_DIR" ]; then
        _cfg_snapshot=$CFG_TXN_DIR/${CFG##*/}.previous
        rm -f "$_cfg_snapshot" "$_cfg_snapshot.pending"
    fi
    if [ -n "$CFG_BAK_TXN_DIR" ]; then
        _bak_snapshot=$CFG_BAK_TXN_DIR/${CFG_BAK##*/}.previous
        rm -f "$_bak_snapshot" "$_bak_snapshot.pending"
        [ "$CFG_BAK_TXN_DIR" = "$CFG_TXN_DIR" ] || rmdir "$CFG_BAK_TXN_DIR"
        CFG_BAK_TXN_DIR=
    fi
    if [ -n "$CFG_TXN_DIR" ]; then
        rmdir "$CFG_TXN_DIR"
        CFG_TXN_DIR=
    fi
}

begin_config_replacements() {
    CFG_TXN_DIR=$(mktemp -d "$CFG_DIR/.picoscreen-install.XXXXXX") ||
        die "cannot create configuration recovery directory"
    CFG_BAK_TXN_DIR=$CFG_TXN_DIR
    if [ "$CFG_DIR" != "$CFG_BAK_DIR" ]; then
        CFG_BAK_TXN_DIR=$(mktemp -d "$CFG_BAK_DIR/.picoscreen-install.XXXXXX") ||
            die "cannot create configuration backup recovery directory"
    fi
}

commit_replacements() {
    REPLACING=0
    clear_replacements
}

verify_installed_snapshot() {
    if [ "$2" = absent ]; then
        [ ! -e "$1" ] && [ ! -L "$1" ] ||
            die "installed build changed; run the channel installer again"
    else
        case $2 in
            '' | *[!0-9a-f]*) die "invalid expected installed checksum" ;;
        esac
        [ "${#2}" -eq 64 ] || die "invalid expected installed checksum"
        [ -f "$1" ] && [ ! -L "$1" ] ||
            die "installed build changed; run the channel installer again"
        _current=$(sha256_of "$1") || die "cannot hash installed build"
        [ "$_current" = "$2" ] || die "installed build changed; run the channel installer again"
    fi
}

# Rewrites one key under the [policy] section without clobbering other keys.
policy_rewrite() {
    _new=$(mktemp "$ETC_DIR/policy.cfg.new.XXXXXX") ||
        die "cannot create policy temp file"
    awk -v k="$1" -v v="$2" '
        function flush_pending() {
            if (!done && in_policy) {
                print k " = " v
                done = 1
            }
        }
        BEGIN { done = 0; in_policy = 0; has_section = 0 }
        /^[[:space:]]*\[policy\][[:space:]]*$/ {
            flush_pending()
            in_policy = 1
            has_section = 1
            print
            next
        }
        /^[[:space:]]*\[/ {
            flush_pending()
            in_policy = 0
            print
            next
        }
        in_policy {
            line = $0
            sub(/^[[:space:]]*/, "", line)
            if (line ~ ("^" k "[[:space:]]*[=:]")) {
                if (!done) {
                    print k " = " v
                    done = 1
                }
                next
            }
        }
        { print }
        END {
            if (!done) {
                if (!has_section)
                    print "[policy]"
                print k " = " v
            }
        }
    ' "$TMP_POLICY" >"$_new" || {
        rm -f "$_new"
        die "failed to update policy"
    }
    rm -f "$TMP_POLICY"
    TMP_POLICY=$_new
}

# Picks a bundled hardware profile from PICOSCREEN_BOARD_ID, device-tree model,
# framebuffer virtual size, or uname machine, then falls back to the Centauri
# Carbon 2 profile or first bundled profile.
seed_device_cfg() {
    if [ -f "$BUNDLE_DIR/config/device.cfg" ]; then
        TMP_DEVICE=$(mktemp "$ETC_DIR/device.cfg.new.XXXXXX") ||
            die "cannot create device profile temp file"
        cp "$BUNDLE_DIR/config/device.cfg" "$TMP_DEVICE" ||
            die "failed to stage device profile"
        chmod 644 "$TMP_DEVICE" || die "failed to set device profile mode"
        sync || die "sync failed"
        mv -f "$TMP_DEVICE" "$DEVICE_CFG" || die "failed to move device profile into place"
        TMP_DEVICE=
        say "seeded $DEVICE_CFG"
        return 0
    fi
    if [ "${PICOSCREEN_BOARD_ID:-}" = generic ]; then
        say "generic target; leaving hardware detection to PicoScreen"
        return 0
    fi
    _devices=$BUNDLE_DIR/config/devices
    _profile=
    _want=
    _model=
    _lower=
    _fb_file=
    _fb_size=
    _machine=
    if [ -n "${PICOSCREEN_BOARD_ID:-}" ]; then
        _want=$(printf '%s' "$PICOSCREEN_BOARD_ID" | tr 'A-Z' 'a-z' | tr -cd 'a-z0-9._-')
        case $_want in
        *centauri* | *carbon* | *elegoo*) _want=centauri-carbon-2 ;;
        *k1* | *creality* | *ender*) _want=k1-max ;;
        esac
    fi
    if [ -n "$_want" ] && [ -f "$_devices/$_want.cfg" ]; then
        _profile=$_devices/$_want.cfg
    fi
    if [ -z "$_profile" ]; then
        for _f in /proc/device-tree/model /sys/firmware/devicetree/base/model; do
            if [ -r "$_f" ]; then
                _model=$(tr -d '\000' <"$_f" 2>/dev/null || true)
                break
            fi
        done
        _lower=$(printf '%s' "$_model" | tr 'A-Z' 'a-z')
        case $_lower in
        *centauri* | *carbon* | *elegoo*) _want=centauri-carbon-2 ;;
        *k1* | *creality* | *ender*) _want=k1-max ;;
        *) _want= ;;
        esac
        if [ -n "$_want" ] && [ -f "$_devices/$_want.cfg" ]; then
            _profile=$_devices/$_want.cfg
        fi
    fi
    if [ -z "$_profile" ]; then
        # Test override: PICOSCREEN_FB_VIRTUAL_SIZE_FILE points at a fixture.
        _fb_file=${PICOSCREEN_FB_VIRTUAL_SIZE_FILE:-/sys/class/graphics/fb0/virtual_size}
        if [ -r "$_fb_file" ]; then
            _fb_size=$(tr -d '[:space:]' <"$_fb_file" 2>/dev/null || true)
        fi
        case $_fb_size in
        480,800 | 800,480) _want=k1-max ;;
        532,300 | 300,532) _want=centauri-carbon-2 ;;
        *) _want= ;;
        esac
        if [ -n "$_want" ] && [ -f "$_devices/$_want.cfg" ]; then
            _profile=$_devices/$_want.cfg
        fi
    fi
    if [ -z "$_profile" ]; then
        _machine=$(uname -m 2>/dev/null || true)
        case $_machine in
        mips* | mipsel*) _want=k1-max ;;
        armv7* | armv8* | aarch64*) _want=centauri-carbon-2 ;;
        *) _want= ;;
        esac
        if [ -n "$_want" ] && [ -f "$_devices/$_want.cfg" ]; then
            _profile=$_devices/$_want.cfg
        fi
    fi
    if [ -z "$_profile" ] && [ -f "$_devices/centauri-carbon-2.cfg" ]; then
        _profile=$_devices/centauri-carbon-2.cfg
    fi
    if [ -z "$_profile" ]; then
        for _f in "$_devices"/*.cfg; do
            [ -f "$_f" ] || continue
            _profile=$_f
            break
        done
    fi
    if [ -z "$_profile" ]; then
        say "no hardware profile in bundle; skipping $DEVICE_CFG"
        return 0
    fi
    TMP_DEVICE=$(mktemp "$ETC_DIR/device.cfg.new.XXXXXX") ||
        die "cannot create device profile temp file"
    cp "$_profile" "$TMP_DEVICE" || die "failed to stage device profile"
    chmod 644 "$TMP_DEVICE" || die "failed to set device profile mode"
    sync || die "sync failed"
    mv -f "$TMP_DEVICE" "$DEVICE_CFG" || die "failed to move device profile into place"
    TMP_DEVICE=
    say "seeded $DEVICE_CFG"
}

if [ "$MODE" = rollback ]; then
    [ "$ASSUME_YES" -ne 1 ] || acquire_install_lock
    require_writable_dir "$BIN_DIR"
    [ -f "$BAK" ] || die "no rollback backup at $BAK"
    if [ -f "$CFG_BAK" ]; then
        require_writable_dir "$CFG_DIR"
    fi
    if [ -f "$BAK_SUM" ]; then
        want=$(cat "$BAK_SUM") || die "cannot read $BAK_SUM"
        [ -n "$want" ] || die "empty checksum file: $BAK_SUM"
        got=$(sha256_of "$BAK") || die "cannot hash backup $BAK"
        [ "$want" = "$got" ] ||
            die "backup checksum mismatch (expected $want, got $got)"
    fi
else
    [ -f "$BUNDLE_DIR/$NAME" ] || die "bundle binary missing: $BUNDLE_DIR/$NAME"
    [ -f "$BUNDLE_DIR/BUILD-INFO" ] || die "bundle metadata missing: BUILD-INFO"
    [ -f "$BUNDLE_DIR/config/picoscreen.cfg.example" ] ||
        die "bundle config example missing"
    [ -f "$BUNDLE_DIR/config/layout.toml" ] || die "bundle layout missing"

    bin_expected=$(sed -n 's/^binary_sha256=//p' "$BUNDLE_DIR/BUILD-INFO" |
        head -n 1) || die "cannot read BUILD-INFO"
    cfg_expected=$(sed -n 's/^config_sha256=//p' "$BUNDLE_DIR/BUILD-INFO" |
        head -n 1) || die "cannot read BUILD-INFO"
    layout_expected=$(sed -n 's/^layout_sha256=//p' "$BUNDLE_DIR/BUILD-INFO" |
        head -n 1) || die "cannot read BUILD-INFO"
    [ -n "$bin_expected" ] || die "BUILD-INFO has no binary_sha256"
    [ -n "$cfg_expected" ] || die "BUILD-INFO has no config_sha256"
    [ -n "$layout_expected" ] || die "BUILD-INFO has no layout_sha256"

    bin_actual=$(sha256_of "$BUNDLE_DIR/$NAME") ||
        die "cannot hash bundle binary"
    cfg_actual=$(sha256_of "$BUNDLE_DIR/config/picoscreen.cfg.example") ||
        die "cannot hash bundle config"
    layout_actual=$(sha256_of "$BUNDLE_DIR/config/layout.toml") ||
        die "cannot hash bundle layout"
    [ "$bin_actual" = "$bin_expected" ] ||
        die "bundle binary checksum mismatch (expected $bin_expected, got $bin_actual)"
    [ "$cfg_actual" = "$cfg_expected" ] ||
        die "bundle config checksum mismatch (expected $cfg_expected, got $cfg_actual)"
    [ "$layout_actual" = "$layout_expected" ] ||
        die "bundle layout checksum mismatch (expected $layout_expected, got $layout_actual)"
fi

if [ "$ASSUME_YES" -ne 1 ]; then
    if [ "$MODE" = rollback ]; then
        say "would restore $BAK -> $DEST"
        [ ! -f "$CFG_BAK" ] || say "would restore $CFG_BAK -> $CFG"
    else
        say "would install $BUNDLE_DIR/$NAME -> $DEST"
        if [ "$OEM_HIDE_CFG" -eq 1 ]; then
            say "would store user config at $CFG and wire $LAUNCHER"
        else
            say "would install config under $ETC_DIR (existing files preserved)"
        fi
        [ "$OEM_DISABLE_DEV" -eq 0 ] || say "would disable developer mode in $POLICY"
        [ -z "$OEM_POLICY_SRC" ] || say "would install policy $OEM_POLICY_SRC -> $POLICY"
        [ "$MODE" != upgrade ] || say "would back up current binary and config first"
    fi
    die "refusing to write without --yes"
fi

stage_rollback_file() {
    if [ -L "$1" ] || ! ln "$1" "$2" 2>/dev/null; then
        cp -p "$1" "$2" || die "failed to stage rollback file $1"
    fi
}

restore_backup() {
    # Stage beside each target so a failed move never consumes the backup.
    TMP_BIN=$LOCK_DIR/picoscreen.restore.stage
    stage_rollback_file "$BAK" "$TMP_BIN"
    if [ -f "$INFO_BAK" ]; then
        info_sha=$(sed -n 's/^binary_sha256=//p' "$INFO_BAK" | head -n 1)
        restored_sha=$(sha256_of "$TMP_BIN") || die "cannot hash rollback binary"
        if [ -n "$info_sha" ] && [ "$info_sha" = "$restored_sha" ]; then
            TMP_INFO=$LOCK_DIR/BUILD-INFO.restore.stage
            stage_rollback_file "$INFO_BAK" "$TMP_INFO"
        fi
    fi
    if [ -f "$CFG_BAK" ]; then
        begin_config_replacements
        if [ "$MODE" = rollback ]; then
            TMP_CFG=$CFG_TXN_DIR/picoscreen.cfg.restore.stage
            stage_rollback_file "$CFG_BAK" "$TMP_CFG"
        fi
    fi
    sync || die "sync failed"
    REPLACING=1
    replace_file "$TMP_BIN" "$DEST" "$LOCK_DIR"
    TMP_BIN=
    replace_file "$TMP_INFO" "$INFO" "$LOCK_DIR"
    [ -n "$TMP_INFO" ] || say "restored binary has unknown build identity"
    TMP_INFO=
    if [ -n "$TMP_CFG" ]; then
        replace_file "$TMP_CFG" "$CFG" "$CFG_TXN_DIR"
        TMP_CFG=
        say "restored $CFG"
    fi
    if [ -n "$CFG_TXN_DIR" ]; then
        replace_file "" "$CFG_BAK" "$CFG_BAK_TXN_DIR"
    fi
    replace_file "" "$INFO_BAK" "$LOCK_DIR"
    replace_file "" "$BAK_SUM" "$LOCK_DIR"
    replace_file "" "$BAK" "$LOCK_DIR"
    commit_replacements
    say "restored $DEST"
}

if [ "$MODE" = rollback ]; then
    restore_backup
    exit 0
fi

guard_update() {
    sh "$GUARD" "$1" "$PREFIX" "$GUARD_POLICY" "$GUARD_PORT" "$GUARD_TIME" \
        "$GUARD_CHANNEL" "$GUARD_ISA" "$GUARD_TIER" "$GUARD_VERSION" "$GUARD_COMMIT" \
        "$GUARD_DIGEST" "$EXPECT_BINARY" "$bin_expected"
}

publish_updaters() {
    [ -n "$TMP_GET" ] || return 0
    replace_file "$TMP_GET" "$BIN_DIR/get-picoscreen.sh" "$LOCK_DIR"
    replace_file "$TMP_HELPER" "$BIN_DIR/picoscreen-self-update.sh" "$LOCK_DIR"
}

if [ "$MOONRAKER_UPDATER" -eq 1 ]; then
    register_moonraker --check || die "Moonraker ZIP registration preflight failed"
fi
acquire_install_lock
if [ "$EXPOSE_MOONRAKER_CONFIG" -eq 1 ]; then
    expose_moonraker_config --check || die "Moonraker config exposure preflight failed"
fi
if [ "$MOONRAKER_UPDATER" -eq 1 ]; then
    stage_moonraker_channel
fi
if [ -n "$EXPECT_BINARY" ] || [ -n "$EXPECT_INFO" ]; then
    verify_installed_snapshot "$DEST" "$EXPECT_BINARY"
    verify_installed_snapshot "$INFO" "$EXPECT_INFO"
fi
if [ "$MOONRAKER_UPDATER" -eq 1 ] && [ -f "$DEST" ]; then
    [ "$OEM_DISABLE_DEV" -eq 0 ] && [ "$OEM_HIDE_CFG" -eq 0 ] && [ -z "$OEM_POLICY_SRC" ] ||
        die "existing-build registration cannot change OEM settings"
    installed_sha=$(sha256_of "$DEST") || die "failed to hash installed executable"
    [ "$bin_expected" = "$installed_sha" ] && cmp -s "$INFO" "$BUNDLE_DIR/BUILD-INFO" ||
        die "use a dedicated empty prefix or update the registered build through Moonraker"
    stage_moonraker_release_info
    if [ -f "$PREFIX/release_info.json" ]; then
        rm -f "$TMP_RELEASE_INFO" || die "failed to remove redundant staged metadata"
        TMP_RELEASE_INFO=
    fi
    publish_moonraker_registration
    if [ "$EXPOSE_MOONRAKER_CONFIG" -eq 1 ]; then
        expose_moonraker_config || die "Moonraker config exposure failed"
    fi
    exit 0
fi

mkdir -p "$BIN_DIR" "$ETC_DIR" || die "failed to create install directories"
require_writable_dir "$BIN_DIR"
require_writable_dir "$ETC_DIR"
if [ "$OEM_HIDE_CFG" -eq 1 ]; then
    mkdir -p "$HIDDEN_DIR" || die "failed to create hidden config directory"
    chmod 700 "$HIDDEN_DIR" || die "failed to secure hidden config directory"
    require_writable_dir "$HIDDEN_DIR"
fi

if [ "$MODE" = install ] && [ -e "$DEST" ]; then
    die "existing install at $DEST; use --upgrade"
fi

if [ -n "$GUARD" ]; then
    [ "$MODE" = upgrade ] && [ "$EXPECT_BINARY" != absent ] && [ -n "$EXPECT_BINARY" ] &&
        [ "$OEM_DISABLE_DEV" -eq 0 ] && [ "$OEM_HIDE_CFG" -eq 0 ] && [ -z "$OEM_POLICY_SRC" ] &&
        [ "$GUARD" = "$BIN_DIR/picoscreen-self-update.sh" ] && [ -f "$GUARD" ] &&
        [ ! -L "$GUARD" ] || die "invalid guarded update configuration"
    guard_update --guard-service || die "service or print safety check refused the update"
fi

cfg_backup_source=$CFG
if [ "$OEM_HIDE_CFG" -eq 1 ] && [ ! -e "$CFG_HIDDEN" ] && [ -f "$CFG_DEFAULT" ]; then
    TMP_MIGRATE=$(mktemp "$HIDDEN_DIR/.picoscreen.cfg.new.XXXXXX") ||
        die "cannot create hidden config temp file"
    cp "$CFG_DEFAULT" "$TMP_MIGRATE" || die "failed to stage existing config migration"
    chmod 600 "$TMP_MIGRATE" || die "failed to set hidden config mode"
    cfg_backup_source=$TMP_MIGRATE
fi
backup_current=0
if [ "$MODE" = upgrade ] && [ -f "$DEST" ]; then
    backup_current=1
fi
if [ "$backup_current" -eq 1 ] || [ -n "$TMP_MIGRATE" ]; then
    begin_config_replacements
fi

REPLACING=1
if [ "$backup_current" -eq 1 ]; then
    if [ -f "$INFO" ]; then
        TMP_INFO=$(mktemp "$BIN_DIR/BUILD-INFO.bak.XXXXXX") ||
            die "cannot create build identity backup temp file"
        cp -p "$INFO" "$TMP_INFO" || die "failed to stage build identity backup"
    fi
    TMP_BIN=$(mktemp "$BIN_DIR/picoscreen.bak.XXXXXX") ||
        die "cannot create backup temp file"
    cp -p "$DEST" "$TMP_BIN" || die "failed to copy current binary for backup"
    bak_sha=$(sha256_of "$TMP_BIN") || die "cannot hash backup binary"
    TMP_SUM=$(mktemp "$BIN_DIR/picoscreen.bak.sha256.XXXXXX") ||
        die "cannot create checksum temp file"
    printf '%s\n' "$bak_sha" >"$TMP_SUM" || die "cannot write backup checksum"
    sync || die "sync failed"
    replace_file "$TMP_BIN" "$BAK" "$LOCK_DIR"
    TMP_BIN=
    replace_file "$TMP_SUM" "$BAK_SUM" "$LOCK_DIR"
    TMP_SUM=
    replace_file "$TMP_INFO" "$INFO_BAK" "$LOCK_DIR"
    TMP_INFO=
    say "backed up $DEST -> $BAK"
fi

if [ "$backup_current" -eq 1 ]; then
    if [ -f "$cfg_backup_source" ]; then
        TMP_CFG=$(mktemp "$CFG_BAK_DIR/picoscreen.cfg.bak.XXXXXX") ||
            die "cannot create config backup temp file"
        cp -p "$cfg_backup_source" "$TMP_CFG" || die "failed to copy current config for backup"
        sync || die "sync failed"
    fi
    if [ -f "$cfg_backup_source" ] && [ -n "$TMP_CFG" ]; then
        replace_file "$TMP_CFG" "$CFG_BAK" "$CFG_BAK_TXN_DIR"
        say "backed up $CFG -> $CFG_BAK"
        TMP_CFG=
    fi
fi

TMP_BIN=$(mktemp "$BIN_DIR/picoscreen.new.XXXXXX") ||
    die "cannot create staging temp file"
cp "$BUNDLE_DIR/$NAME" "$TMP_BIN" || die "failed to stage binary"
chmod 755 "$TMP_BIN" || die "failed to set binary mode"
staged=$(sha256_of "$TMP_BIN") || die "cannot hash staged binary"
[ "$staged" = "$bin_expected" ] ||
    die "staged binary checksum mismatch (expected $bin_expected, got $staged)"
TMP_INFO=$(mktemp "$BIN_DIR/BUILD-INFO.new.XXXXXX") || die "cannot stage build identity"
cp "$BUNDLE_DIR/BUILD-INFO" "$TMP_INFO" || die "failed to stage build identity"
chmod 644 "$TMP_INFO" || die "failed to set build identity mode"
if [ "$MOONRAKER_UPDATER" -eq 1 ]; then
    stage_moonraker_release_info
fi
if [ -f "$BUNDLE_DIR/get-picoscreen.sh" ] && [ ! -L "$BUNDLE_DIR/get-picoscreen.sh" ] &&
    [ -f "$BUNDLE_DIR/picoscreen-self-update.sh" ] && [ ! -L "$BUNDLE_DIR/picoscreen-self-update.sh" ]; then
    TMP_GET=$(mktemp "$BIN_DIR/get-picoscreen.sh.new.XXXXXX") || die "cannot stage channel installer"
    TMP_HELPER=$(mktemp "$BIN_DIR/picoscreen-self-update.sh.new.XXXXXX") || die "cannot stage update helper"
    cp "$BUNDLE_DIR/get-picoscreen.sh" "$TMP_GET" || die "failed to stage channel installer"
    cp "$BUNDLE_DIR/picoscreen-self-update.sh" "$TMP_HELPER" || die "failed to stage update helper"
    chmod 755 "$TMP_GET" "$TMP_HELPER" || die "failed to set updater mode"
elif [ -n "$GUARD" ]; then
    die "guarded update requires both bundled updater scripts"
fi
sync || die "sync failed"
if [ -n "$GUARD" ]; then
    guard_update --guard-service || die "service or print state changed before activation"
fi
replace_file "$TMP_BIN" "$DEST" "$LOCK_DIR"
TMP_BIN=
replace_file "$TMP_INFO" "$INFO" "$LOCK_DIR"
TMP_INFO=
if [ -n "$GUARD" ]; then
    # Keep the installed helper in charge until it accepts the new display.
    # The verified bundle supplies the pair used by the next update.
    GUARD_ACTIVATING=1
    if guard_update --restart-updated && (publish_updaters && sync); then
        commit_replacements
        say "installed $DEST"
        exit 0
    fi
    restore_replacements || die "cannot restore previous installation"
    REPLACING=0
    guard_update --restart-restored ||
        die "previous build restored on disk; PicoScreen service recovery requires attention"
    die "update failed; restored previous build and service"
fi

if [ -n "$TMP_MIGRATE" ]; then
    replace_file "$TMP_MIGRATE" "$CFG_HIDDEN" "$CFG_TXN_DIR"
fi
publish_updaters
if [ "$OEM_HIDE_CFG" -eq 1 ] && [ "$CFG_EXPOSED" -eq 1 ]; then
    expose_moonraker_config || die "failed to remove the exposed config during OEM migration"
fi
say "installed $DEST"

if [ ! -e "$CFG" ]; then
    if [ "$OEM_HIDE_CFG" -eq 1 ]; then
        TMP_CFG=$(mktemp "$HIDDEN_DIR/.picoscreen.cfg.new.XXXXXX") ||
            die "cannot create config temp file"
    else
        TMP_CFG=$(mktemp "$ETC_DIR/picoscreen.cfg.new.XXXXXX") ||
            die "cannot create config temp file"
    fi
    if [ -n "$MOONRAKER_PORT" ]; then
        awk -v port="$MOONRAKER_PORT" '
            /^[[:space:]]*\[/ { connection = ($0 == "[connection]") }
            connection && /^[[:space:]]*moonraker_url[[:space:]]*[:=]/ {
                print "moonraker_url: http://127.0.0.1:" port
                changed++
                next
            }
            { print }
            END { if (changed != 1) exit 1 }
        ' "$BUNDLE_DIR/config/picoscreen.cfg.example" >"$TMP_CFG" ||
            die "failed to seed Moonraker URL"
    else
        cp "$BUNDLE_DIR/config/picoscreen.cfg.example" "$TMP_CFG" ||
            die "failed to stage config"
    fi
    if [ "$OEM_HIDE_CFG" -eq 1 ]; then
        chmod 600 "$TMP_CFG"
    else
        chmod 644 "$TMP_CFG"
    fi
    sync || die "sync failed"
    mv -f "$TMP_CFG" "$CFG" || die "failed to move config into place"
    TMP_CFG=
    say "installed $CFG"
else
    say "preserved existing $CFG"
fi

if [ ! -e "$LAYOUT" ]; then
    TMP_LAYOUT=$(mktemp "$ETC_DIR/layout.toml.new.XXXXXX") ||
        die "cannot create layout temp file"
    cp "$BUNDLE_DIR/config/layout.toml" "$TMP_LAYOUT" ||
        die "failed to stage layout"
    chmod 644 "$TMP_LAYOUT"
    sync || die "sync failed"
    mv -f "$TMP_LAYOUT" "$LAYOUT" || die "failed to move layout into place"
    TMP_LAYOUT=
    say "installed $LAYOUT"
else
    say "preserved existing $LAYOUT"
fi

if [ ! -e "$DEVICE_CFG" ]; then
    seed_device_cfg
else
    say "preserved existing $DEVICE_CFG"
fi

if [ -n "$OEM_POLICY_SRC" ] || [ "$OEM_DISABLE_DEV" -eq 1 ] || [ "$OEM_HIDE_CFG" -eq 1 ]; then
    TMP_POLICY=$(mktemp "$ETC_DIR/policy.cfg.new.XXXXXX") ||
        die "cannot create policy temp file"
    if [ -n "$OEM_POLICY_SRC" ]; then
        cp "$OEM_POLICY_SRC" "$TMP_POLICY" || die "failed to stage OEM policy"
    elif [ -f "$POLICY" ]; then
        cp "$POLICY" "$TMP_POLICY" || die "failed to read existing policy"
    else
        printf '[policy]\n' >"$TMP_POLICY" || die "failed to stage policy"
    fi
    if [ "$OEM_DISABLE_DEV" -eq 1 ]; then
        policy_rewrite allow_dev_mode false
    fi
    if [ "$OEM_HIDE_CFG" -eq 1 ]; then
        policy_rewrite allow_config_ui false
    fi
    chmod 644 "$TMP_POLICY" || die "failed to set policy mode"
    sync || die "sync failed"
    replace_file "$TMP_POLICY" "$POLICY" "$LOCK_DIR"
    TMP_POLICY=
    say "installed $POLICY"
fi

if [ "$OEM_HIDE_CFG" -eq 1 ]; then
    TMP_LAUNCH=$(mktemp "$BIN_DIR/picoscreen-launch.new.XXXXXX") ||
        die "cannot create launcher temp file"
    cp "$BUNDLE_DIR/bin/picoscreen-launch" "$TMP_LAUNCH" ||
        die "failed to stage hidden-config launcher"
    chmod 755 "$TMP_LAUNCH" || die "failed to set launcher mode"
    sync || die "sync failed"
    replace_file "$TMP_LAUNCH" "$LAUNCHER" "$LOCK_DIR"
    TMP_LAUNCH=
    say "installed $LAUNCHER"
fi

if [ "$MOONRAKER_UPDATER" -eq 1 ]; then
    publish_moonraker_registration
fi
if [ "$EXPOSE_MOONRAKER_CONFIG" -eq 1 ]; then
    expose_moonraker_config || die "Moonraker config exposure failed"
fi
if [ -n "$TMP_MIGRATE" ]; then
    TMP_MIGRATE=
    rm -f "$CFG_DEFAULT"
    say "migrated $CFG_DEFAULT -> $CFG_HIDDEN"
fi
commit_replacements

exit 0
