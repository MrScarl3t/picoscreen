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

die() {
    printf 'install.sh: %s\n' "$*" >&2
    exit 1
}

say() {
    printf 'install.sh: %s\n' "$*"
}

usage() {
    cat <<'EOF'
Usage: install.sh [--prefix DIR] [--upgrade | --rollback] --yes

  --prefix DIR   Install root (default: $HOME/.local). Must be absolute.
  --upgrade      Back up the current binary and config, then install this bundle.
                 Existing picoscreen.cfg is preserved, never overwritten.
  --rollback     Restore picoscreen.bak (verified when its .sha256 exists).
  --yes          Required before any file is written.
  -h, --help     Show this help.

Layout written below DIR:
  bin/picoscreen              installed binary
  bin/picoscreen.bak          previous binary for rollback
  etc/picoscreen/picoscreen.cfg
  etc/picoscreen/layout.toml
EOF
}

cleanup() {
    [ -z "$TMP_BIN" ] || rm -f "$TMP_BIN"
    [ -z "$TMP_CFG" ] || rm -f "$TMP_CFG"
    [ -z "$TMP_LAYOUT" ] || rm -f "$TMP_LAYOUT"
    [ -z "$TMP_SUM" ] || rm -f "$TMP_SUM"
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

BIN_DIR=$PREFIX/bin
DEST=$BIN_DIR/$NAME
BAK=$DEST.bak
BAK_SUM=$BAK.sha256
ETC_DIR=$PREFIX/etc/picoscreen
CFG=$ETC_DIR/picoscreen.cfg
CFG_BAK=$CFG.bak
LAYOUT=$ETC_DIR/layout.toml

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
        say "would install config under $ETC_DIR (existing files preserved)"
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

if [ "$MODE" = install ] && [ -e "$DEST" ]; then
    die "existing install at $DEST; use --upgrade"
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
    TMP_CFG=$(mktemp "$ETC_DIR/picoscreen.cfg.new.XXXXXX") ||
        die "cannot create config temp file"
    cp "$BUNDLE_DIR/config/picoscreen.cfg.example" "$TMP_CFG" ||
        die "failed to stage config"
    chmod 644 "$TMP_CFG"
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

exit 0
