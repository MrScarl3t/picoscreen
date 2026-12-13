#!/usr/bin/env bash
# Purpose: Offline verification of release packaging, checksums, and install rollback.
# Ownership: Writes inside a temporary directory and reuses the cross-build cache
#            under PS_PKG_BUILD_ROOT (default $HOME/.cache/picoscreen-build).
#            Never contacts a printer; do not run concurrently with itself.
# Threading: Sequential; concurrent runs would share cached cross-build dirs.
# Lifetime: Removes its temporary tree on exit.
# Related: scripts/package-releases.sh, packaging/install.sh, CMakeLists.txt.
set -euo pipefail

ROOT=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
PKG=$ROOT/scripts/package-releases.sh
TMP=$(mktemp -d "${TMPDIR:-/tmp}/picoscreen-pkg.XXXXXX")
cleanup() { rm -rf "$TMP"; }
trap cleanup EXIT HUP INT TERM

fail() {
    echo "test_release_pkg: $*" >&2
    exit 1
}

pass() { echo "ok - $*"; }

machine_of() {
    readelf -h "$1" | sed -n 's/^ *Machine: *//p' | head -n 1
}

verify_binary() {
    local bin=$1 isa=$2 machine
    [[ -f $bin ]] || fail "missing binary $bin"
    readelf -d "$bin" 2>/dev/null | grep -q 'NEEDED' && fail "$bin has DT_NEEDED"
    readelf -l "$bin" 2>/dev/null | grep -q 'INTERP' && fail "$bin has INTERP"
    readelf -S "$bin" 2>/dev/null | grep -q '\.symtab' && fail "$bin is not stripped"
    file "$bin" | grep -q 'statically linked' || fail "$bin is not static"
    machine=$(machine_of "$bin")
    case $isa in
    armv7) [[ $machine == ARM* ]] || fail "armv7 machine is '$machine'" ;;
    aarch64) [[ $machine == AArch64* ]] || fail "aarch64 machine is '$machine'" ;;
    mipsel) [[ $machine == MIPS* ]] || fail "mipsel machine is '$machine'" ;;
    esac
}

VERSION=$(sed -n 's/^project([^ ]* VERSION \([0-9][0-9.]*\).*/\1/p' "$ROOT/CMakeLists.txt" |
    head -n 1)
[[ -n $VERSION ]] || fail "cannot read project version"

TIERS=${PS_PKG_TEST_TIERS:-ultra-eco}
ISAS="armv7 aarch64 mipsel"
RELEASES=$TMP/releases
export PS_PKG_TIERS=$TIERS
export PS_PKG_ISAS=$ISAS
export PS_RELEASE_ROOT=$RELEASES
export SOURCE_DATE_EPOCH=1700000000
export PS_PKG_COMMIT=testcommit

echo "building $ISAS x [$TIERS]" >&2
bash "$PKG" >"$TMP/package.log" 2>"$TMP/package.err" ||
    {
        cat "$TMP/package.err" >&2
        cat "$TMP/package.log" >&2
        fail "package-releases.sh failed"
    }
pass "packaging completed"

for isa in $ISAS; do
    for tier in $TIERS; do
        name=picoscreen-$VERSION-$isa-$tier
        archive=$RELEASES/$name.tar.gz
        [[ -f $archive ]] || fail "missing archive $archive"
        tar -tzf "$archive" >"$TMP/list"
        grep -qx "$name/picoscreen" "$TMP/list" ||
            fail "$name archive lacks picoscreen"
        grep -qx "$name/install.sh" "$TMP/list" ||
            fail "$name archive lacks install.sh"
        grep -qx "$name/config/picoscreen.cfg.example" "$TMP/list" ||
            fail "$name archive lacks config example"
        grep -qx "$name/config/layout.toml" "$TMP/list" ||
            fail "$name archive lacks layout.toml"
        grep -qx "$name/docs/BENCHMARKS.md" "$TMP/list" ||
            fail "$name archive lacks BENCHMARKS.md"
        grep -qx "$name/docs/DEPLOY.md" "$TMP/list" ||
            fail "$name archive lacks DEPLOY.md"
        grep -qx "$name/picoscreen.initd" "$TMP/list" ||
            fail "$name archive lacks picoscreen.initd"
        grep -qx "$name/picoscreen-switch.sh" "$TMP/list" ||
            fail "$name archive lacks picoscreen-switch.sh"
        grep -qx "$name/BUILD-INFO" "$TMP/list" ||
            fail "$name archive lacks BUILD-INFO"
    done
done
pass "archive contents complete"

mkdir -p "$TMP/extract"
for archive in "$RELEASES"/picoscreen-*.tar.gz; do
    tar -xzf "$archive" -C "$TMP/extract"
done
for isa in $ISAS; do
    for tier in $TIERS; do
        bundle=$TMP/extract/picoscreen-$VERSION-$isa-$tier
        verify_binary "$bundle/picoscreen" "$isa"
        expected=$(sed -n 's/^binary_sha256=//p' "$bundle/BUILD-INFO")
        actual=$(sha256sum "$bundle/picoscreen" | cut -d' ' -f1)
        [[ $expected == "$actual" ]] || fail "$isa/$tier BUILD-INFO checksum mismatch"
        cfg_expected=$(sed -n 's/^config_sha256=//p' "$bundle/BUILD-INFO")
        cfg_actual=$(sha256sum "$bundle/config/picoscreen.cfg.example" | cut -d' ' -f1)
        [[ $cfg_expected == "$cfg_actual" ]] ||
            fail "$isa/$tier BUILD-INFO config checksum mismatch"
        layout_expected=$(sed -n 's/^layout_sha256=//p' "$bundle/BUILD-INFO")
        layout_actual=$(sha256sum "$bundle/config/layout.toml" | cut -d' ' -f1)
        [[ $layout_expected == "$layout_actual" ]] ||
            fail "$isa/$tier BUILD-INFO layout checksum mismatch"
        grep -qx "commit=testcommit" "$bundle/BUILD-INFO" ||
            fail "$isa/$tier BUILD-INFO lacks commit"
        grep -qx "linkage=static-musl" "$bundle/BUILD-INFO" ||
            fail "$isa/$tier BUILD-INFO lacks linkage"
    done
done
pass "binaries are stripped, static, and match BUILD-INFO"

(cd "$RELEASES" && sha256sum -c SHA256SUMS >/dev/null) ||
    fail "SHA256SUMS verification failed"
pass "SHA256SUMS verifies"

cp -a "$RELEASES" "$TMP/tampered"
first_archive=$(ls "$TMP/tampered"/picoscreen-*.tar.gz | head -n 1)
printf 'x' >>"$first_archive"
if (cd "$TMP/tampered" && sha256sum -c SHA256SUMS >/dev/null 2>&1); then
    fail "tampered archive passed SHA256SUMS verification"
fi
pass "tampered archive is rejected"

first=$(cd "$RELEASES" && sha256sum picoscreen-*.tar.gz | sha256sum | cut -d' ' -f1)
PS_RELEASE_ROOT=$TMP/releases2 bash "$PKG" >"$TMP/package2.log" 2>"$TMP/package2.err" ||
    fail "second packaging run failed"
second=$(cd "$TMP/releases2" && sha256sum picoscreen-*.tar.gz | sha256sum | cut -d' ' -f1)
[[ $first == "$second" ]] || fail "archives are not reproducible across runs"
pass "re-packaging is byte-identical"

BUNDLE=$TMP/extract/picoscreen-$VERSION-armv7-ultra-eco
sh -n "$BUNDLE/install.sh" || fail "install.sh has a syntax error"
if command -v busybox >/dev/null 2>&1; then
    busybox sh -n "$BUNDLE/install.sh" || fail "install.sh is not BusyBox-compatible"
fi

PREFIX=$TMP/prefix
if sh "$BUNDLE/install.sh" --prefix "$PREFIX" --upgrade >/dev/null 2>&1; then
    fail "installer wrote without --yes"
fi
[[ ! -e $PREFIX/bin/picoscreen ]] || fail "installer wrote without --yes"
pass "installer requires --yes"

mkdir -p "$PREFIX/bin" "$PREFIX/etc/picoscreen"
printf 'old-binary\n' >"$PREFIX/bin/picoscreen"
printf '[theme]\ntheme_mode: 2\n' >"$PREFIX/etc/picoscreen/picoscreen.cfg"
sh "$BUNDLE/install.sh" --prefix "$PREFIX" --upgrade --yes >/dev/null ||
    fail "upgrade install failed"
[[ -f $PREFIX/bin/picoscreen.bak ]] || fail "upgrade did not create .bak"
grep -qx 'old-binary' "$PREFIX/bin/picoscreen.bak" || fail ".bak is not the old binary"
cmp -s "$BUNDLE/picoscreen" "$PREFIX/bin/picoscreen" || fail "upgrade did not install binary"
grep -qx 'theme_mode: 2' "$PREFIX/etc/picoscreen/picoscreen.cfg" ||
    fail "upgrade overwrote the existing config"
[[ -f $PREFIX/etc/picoscreen/picoscreen.cfg.bak ]] ||
    fail "upgrade did not back up the config"
grep -qx 'theme_mode: 2' "$PREFIX/etc/picoscreen/picoscreen.cfg.bak" ||
    fail "config backup has the wrong content"
[[ -f $PREFIX/bin/picoscreen.bak.sha256 ]] ||
    fail "upgrade did not record the backup checksum"
sidecar=$(cat "$PREFIX/bin/picoscreen.bak.sha256")
done_sha=$(sha256sum "$PREFIX/bin/picoscreen.bak" | cut -d' ' -f1)
[[ $sidecar == "$done_sha" ]] || fail "backup checksum sidecar is wrong"
[[ -f $PREFIX/etc/picoscreen/layout.toml ]] || fail "upgrade did not install layout"
pass "upgrade backs up binary/config and preserves config"

if sh "$BUNDLE/install.sh" --prefix "$PREFIX" --rollback >/dev/null 2>&1; then
    fail "rollback wrote without --yes"
fi
sh "$BUNDLE/install.sh" --prefix "$PREFIX" --rollback --yes >/dev/null ||
    fail "rollback failed"
grep -qx 'old-binary' "$PREFIX/bin/picoscreen" || fail "rollback did not restore binary"
[[ ! -e $PREFIX/bin/picoscreen.bak ]] || fail "rollback left .bak behind"
[[ ! -e $PREFIX/bin/picoscreen.bak.sha256 ]] ||
    fail "rollback left the checksum sidecar behind"
grep -qx 'theme_mode: 2' "$PREFIX/etc/picoscreen/picoscreen.cfg" ||
    fail "rollback lost the config"
[[ ! -e $PREFIX/etc/picoscreen/picoscreen.cfg.bak ]] ||
    fail "rollback left the config backup behind"
pass "rollback restores the previous binary and config"

if sh "$BUNDLE/install.sh" --prefix "$PREFIX" --rollback --yes >/dev/null 2>&1; then
    fail "rollback without a backup succeeded"
fi
pass "rollback fails closed without a backup"

if sh "$BUNDLE/install.sh" --prefix relative/path --yes >/dev/null 2>&1; then
    fail "installer accepted a relative prefix"
fi

SPACE_PREFIX="$TMP/prefix with space"
sh "$BUNDLE/install.sh" --prefix "$SPACE_PREFIX" --yes >/dev/null ||
    fail "fresh install with spaces in prefix failed"
cmp -s "$BUNDLE/picoscreen" "$SPACE_PREFIX/bin/picoscreen" ||
    fail "fresh install binary mismatch"
[[ -f $SPACE_PREFIX/etc/picoscreen/picoscreen.cfg ]] ||
    fail "fresh install did not write config"
[[ ! -e $SPACE_PREFIX/bin/picoscreen.bak ]] ||
    fail "fresh install created a .bak"
if sh "$BUNDLE/install.sh" --prefix "$SPACE_PREFIX" --yes >/dev/null 2>&1; then
    fail "plain install overwrote an existing install"
fi
pass "fresh install handles spaces and writes config"

BAD=$TMP/badbundle
cp -a "$BUNDLE" "$BAD"
printf 'x' >>"$BAD/picoscreen"
if sh "$BAD/install.sh" --prefix "$TMP/badprefix" --yes >/dev/null 2>&1; then
    fail "installer accepted a corrupted bundle"
fi
[[ ! -e $TMP/badprefix/bin/picoscreen ]] || fail "corrupted bundle wrote a binary"
pass "installer rejects corrupted bundles"

BADCFG=$TMP/badcfgbundle
cp -a "$BUNDLE" "$BADCFG"
printf '\n# tampered\n' >>"$BADCFG/config/picoscreen.cfg.example"
if sh "$BADCFG/install.sh" --prefix "$TMP/badcfgprefix" --yes >/dev/null 2>&1; then
    fail "installer accepted a corrupted config"
fi
[[ ! -e $TMP/badcfgprefix/bin/picoscreen ]] || fail "corrupted config wrote a binary"
pass "installer rejects a corrupted config"

VERIFY_PREFIX=$TMP/verifyprefix
mkdir -p "$VERIFY_PREFIX/bin" "$VERIFY_PREFIX/etc/picoscreen"
printf 'old-binary\n' >"$VERIFY_PREFIX/bin/picoscreen"
printf '[theme]\ntheme_mode: 2\n' >"$VERIFY_PREFIX/etc/picoscreen/picoscreen.cfg"
sh "$BUNDLE/install.sh" --prefix "$VERIFY_PREFIX" --upgrade --yes >/dev/null ||
    fail "second upgrade install failed"
printf '0000000000000000000000000000000000000000000000000000000000000000\n' \
    >"$VERIFY_PREFIX/bin/picoscreen.bak.sha256"
if sh "$BUNDLE/install.sh" --prefix "$VERIFY_PREFIX" --rollback --yes >/dev/null 2>&1; then
    fail "rollback accepted a corrupted backup checksum"
fi
cmp -s "$BUNDLE/picoscreen" "$VERIFY_PREFIX/bin/picoscreen" ||
    fail "rejected rollback damaged the live binary"
rm -f "$VERIFY_PREFIX/bin/picoscreen.bak.sha256"
sh "$BUNDLE/install.sh" --prefix "$VERIFY_PREFIX" --rollback --yes >/dev/null ||
    fail "rollback failed after removing the bad checksum"
grep -qx 'old-binary' "$VERIFY_PREFIX/bin/picoscreen" ||
    fail "rollback after checksum failure did not restore the binary"
pass "rollback verifies the backup checksum before restoring"

echo "test_release_pkg: all checks passed"
