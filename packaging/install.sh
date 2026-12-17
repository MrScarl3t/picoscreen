#!/bin/sh
# Purpose: Install, upgrade, or roll back a packaged PicoScreen binary and config.
# Ownership: Writes only below --prefix; never executes the installed binary.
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
TMP_BIN=
TMP_CFG=
TMP_LAYOUT=
TMP_SUM=
TMP_POLICY=
TMP_LAUNCH=
TMP_DEVICE=
OEM_DISABLE_DEV=0
OEM_HIDE_CFG=0
OEM_POLICY_SRC=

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
  --yes               Required before any file is written.
  -h, --help          Show this help.

Layout written below DIR:
  bin/picoscreen              installed binary
  bin/picoscreen.bak          previous binary for rollback
  bin/picoscreen-launch       hidden-config launcher (--oem-hide-cfg only)
  etc/picoscreen/picoscreen.cfg
  etc/picoscreen/layout.toml
  etc/picoscreen/device.cfg   hardware profile seeded once when absent
  etc/picoscreen/policy.cfg   OEM runtime policy (when OEM flags are used)
EOF
}

cleanup() {
    [ -z "$TMP_BIN" ] || rm -f "$TMP_BIN"
    [ -z "$TMP_CFG" ] || rm -f "$TMP_CFG"
    [ -z "$TMP_LAYOUT" ] || rm -f "$TMP_LAYOUT"
    [ -z "$TMP_SUM" ] || rm -f "$TMP_SUM"
    [ -z "$TMP_POLICY" ] || rm -f "$TMP_POLICY"
    [ -z "$TMP_LAUNCH" ] || rm -f "$TMP_LAUNCH"
    [ -z "$TMP_DEVICE" ] || rm -f "$TMP_DEVICE"
}
trap cleanup EXIT HUP INT TERM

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
    -h | --help)
        usage
        exit 0
        ;;
    *)
        die "unknown option: $1"
        ;;
    esac
done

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

if [ -n "$OEM_POLICY_SRC" ]; then
    [ -f "$OEM_POLICY_SRC" ] || die "--oem-policy file not found: $OEM_POLICY_SRC"
    [ -r "$OEM_POLICY_SRC" ] || die "--oem-policy file is not readable: $OEM_POLICY_SRC"
fi

BIN_DIR=$PREFIX/bin
DEST=$BIN_DIR/$NAME
BAK=$DEST.bak
BAK_SUM=$BAK.sha256
ETC_DIR=$PREFIX/etc/picoscreen
POLICY=$ETC_DIR/policy.cfg
CFG_DEFAULT=$ETC_DIR/picoscreen.cfg
HIDDEN_DIR=$PREFIX/var
CFG_HIDDEN=$HIDDEN_DIR/.picoscreen.cfg
if [ "$OEM_HIDE_CFG" -eq 1 ]; then
    CFG=$CFG_HIDDEN
    CFG_DIR=$HIDDEN_DIR
else
    CFG=$CFG_DEFAULT
    CFG_DIR=$ETC_DIR
fi
CFG_BAK=$CFG.bak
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
    require_writable_dir "$BIN_DIR"
    [ -f "$BAK" ] || die "no rollback backup at $BAK"
    if [ -f "$CFG_BAK" ]; then
        require_writable_dir "$ETC_DIR"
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

if [ "$MODE" = rollback ]; then
    if [ -f "$CFG_BAK" ]; then
        mv -f "$CFG_BAK" "$CFG" || die "failed to restore $CFG_BAK"
        say "restored $CFG"
    fi
    mv -f "$BAK" "$DEST" || die "failed to restore $BAK"
    rm -f "$BAK_SUM"
    say "restored $DEST"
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

if [ "$OEM_HIDE_CFG" -eq 1 ] && [ ! -e "$CFG_HIDDEN" ] && [ -f "$CFG_DEFAULT" ]; then
    TMP_CFG=$(mktemp "$HIDDEN_DIR/.picoscreen.cfg.new.XXXXXX") ||
        die "cannot create hidden config temp file"
    cp "$CFG_DEFAULT" "$TMP_CFG" || die "failed to migrate existing config"
    chmod 600 "$TMP_CFG" || die "failed to set hidden config mode"
    sync || die "sync failed"
    mv -f "$TMP_CFG" "$CFG_HIDDEN" || die "failed to migrate config into place"
    TMP_CFG=
    rm -f "$CFG_DEFAULT"
    say "migrated $CFG_DEFAULT -> $CFG_HIDDEN"
fi

if [ "$MODE" = upgrade ] && [ -f "$DEST" ]; then
    TMP_BIN=$(mktemp "$BIN_DIR/picoscreen.bak.XXXXXX") ||
        die "cannot create backup temp file"
    cp -p "$DEST" "$TMP_BIN" || die "failed to copy current binary for backup"
    bak_sha=$(sha256_of "$TMP_BIN") || die "cannot hash backup binary"
    TMP_SUM=$(mktemp "$BIN_DIR/picoscreen.bak.sha256.XXXXXX") ||
        die "cannot create checksum temp file"
    printf '%s\n' "$bak_sha" >"$TMP_SUM" || die "cannot write backup checksum"
    sync || die "sync failed"
    mv -f "$TMP_BIN" "$BAK" || die "failed to move binary backup into place"
    TMP_BIN=
    mv -f "$TMP_SUM" "$BAK_SUM" || die "failed to move checksum into place"
    TMP_SUM=
    say "backed up $DEST -> $BAK"
fi

if [ "$MODE" = upgrade ] && [ -f "$CFG" ]; then
    TMP_CFG=$(mktemp "$ETC_DIR/picoscreen.cfg.bak.XXXXXX") ||
        die "cannot create config backup temp file"
    cp -p "$CFG" "$TMP_CFG" || die "failed to copy current config for backup"
    sync || die "sync failed"
    mv -f "$TMP_CFG" "$CFG_BAK" || die "failed to move config backup into place"
    TMP_CFG=
    say "backed up $CFG -> $CFG_BAK"
fi

TMP_BIN=$(mktemp "$BIN_DIR/picoscreen.new.XXXXXX") ||
    die "cannot create staging temp file"
cp "$BUNDLE_DIR/$NAME" "$TMP_BIN" || die "failed to stage binary"
chmod 755 "$TMP_BIN" || die "failed to set binary mode"
staged=$(sha256_of "$TMP_BIN") || die "cannot hash staged binary"
[ "$staged" = "$bin_expected" ] ||
    die "staged binary checksum mismatch (expected $bin_expected, got $staged)"
sync || die "sync failed"
mv -f "$TMP_BIN" "$DEST" || die "failed to move staged binary into place"
TMP_BIN=
say "installed $DEST"

if [ ! -e "$CFG" ]; then
    if [ "$OEM_HIDE_CFG" -eq 1 ]; then
        TMP_CFG=$(mktemp "$HIDDEN_DIR/.picoscreen.cfg.new.XXXXXX") ||
            die "cannot create config temp file"
    else
        TMP_CFG=$(mktemp "$ETC_DIR/picoscreen.cfg.new.XXXXXX") ||
            die "cannot create config temp file"
    fi
    cp "$BUNDLE_DIR/config/picoscreen.cfg.example" "$TMP_CFG" ||
        die "failed to stage config"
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
    mv -f "$TMP_POLICY" "$POLICY" || die "failed to move policy into place"
    TMP_POLICY=
    say "installed $POLICY"
fi

if [ "$OEM_HIDE_CFG" -eq 1 ]; then
    TMP_LAUNCH=$(mktemp "$BIN_DIR/picoscreen-launch.new.XXXXXX") ||
        die "cannot create launcher temp file"
    cat >"$TMP_LAUNCH" <<'EOF'
#!/bin/sh
SELF_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd) || exit 1
PREFIX=$(CDPATH= cd -- "$SELF_DIR/.." && pwd) || exit 1
exec "$PREFIX/bin/picoscreen" --config "$PREFIX/var/.picoscreen.cfg" "$@"
EOF
    chmod 755 "$TMP_LAUNCH" || die "failed to set launcher mode"
    sync || die "sync failed"
    mv -f "$TMP_LAUNCH" "$LAUNCHER" || die "failed to move launcher into place"
    TMP_LAUNCH=
    say "installed $LAUNCHER"
fi

exit 0
