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
    readelf -d "$bin" 2>/dev/null | grep 'NEEDED' >/dev/null && fail "$bin has DT_NEEDED"
    readelf -l "$bin" 2>/dev/null | grep 'INTERP' >/dev/null && fail "$bin has INTERP"
    readelf -S "$bin" 2>/dev/null | grep '\.symtab' >/dev/null && fail "$bin is not stripped"
    file "$bin" | grep 'statically linked' >/dev/null || fail "$bin is not static"
    machine=$(machine_of "$bin")
    case $isa in
    armv7) [[ $machine == ARM* ]] || fail "armv7 machine is '$machine'" ;;
    aarch64) [[ $machine == AArch64* ]] || fail "aarch64 machine is '$machine'" ;;
    x86_64) [[ $machine == *X86-64* ]] || fail "x86_64 machine is '$machine'" ;;
    mipsel) [[ $machine == MIPS* ]] || fail "mipsel machine is '$machine'" ;;
    esac
}

check_forbidden_fixture() {
    local section=$1 fakebin=$TMP/fakebin dummy=$TMP/fake.bin
    mkdir -p "$fakebin"
    : >"$dummy"
    cat >"$fakebin/file" <<'SH'
#!/bin/sh
echo "ELF 64-bit LSB executable, statically linked"
SH
    cat >"$fakebin/readelf" <<'SH'
#!/bin/sh
case "$1:${FORBIDDEN_SECTION:-}" in
-d:NEEDED)
    echo " 0x0000000000000001 (NEEDED) Shared library: [libc.so.6]"
    awk 'BEGIN { for (i = 0; i < 5000; i++) print " 0x0000000000000000 padding line for pipe pressure" }'
    exit 0 ;;
-l:INTERP)
    echo "  INTERP 0x0000000000000318"
    awk 'BEGIN { for (i = 0; i < 5000; i++) print "  LOAD padding line for pipe pressure" }'
    exit 0 ;;
-S:SYMTAB)
    echo "  [12] .symtab           SYMTAB"
    awk 'BEGIN { for (i = 0; i < 5000; i++) print "  [13] .padding          PROGBITS" }'
    exit 0 ;;
-h:*)
    echo "  Machine: Advanced Micro Devices X86-64"
    exit 0 ;;
*)
    echo "  harmless readelf output"
    exit 0 ;;
esac
SH
    chmod +x "$fakebin/file" "$fakebin/readelf"
    if (PATH="$fakebin:$PATH" FORBIDDEN_SECTION="$section" verify_binary "$dummy" x86_64) \
        >/dev/null 2>&1; then
        fail "verify_binary accepted forbidden fixture '$section'"
    fi
    pass "verify_binary rejects forbidden fixture '$section'"
}

check_forbidden_fixture NEEDED
check_forbidden_fixture INTERP
check_forbidden_fixture SYMTAB

validate_sbom() {
    local sbom=$1 expected_version=$2
    python3 - "$sbom" "$expected_version" <<'PY'
import json
import sys

path, version = sys.argv[1], sys.argv[2]
with open(path, encoding="utf-8") as handle:
    doc = json.load(handle)

assert doc.get("bomFormat") == "CycloneDX"
assert doc.get("specVersion") == "1.5"
assert doc.get("version") == 1
assert "serialNumber" not in doc
raw = json.dumps(doc)
assert "timestamp" not in raw
metadata = doc.get("metadata", {})
assert "timestamp" not in metadata
application = metadata.get("component", {})
assert application.get("type") == "application"
assert application.get("name") == "PicoScreen"
assert application.get("version") == version
assert any(
    "Source-Available" in item.get("license", {}).get("name", "")
    for item in application.get("licenses", [])
)
components = {item.get("name"): item for item in doc.get("components", [])}
expected = {"LVGL": "9.6.0", "yyjson": "0.12.0", "musl": None}
for name, wanted_version in expected.items():
    assert name in components, f"missing SBOM component {name}"
    component = components[name]
    assert component.get("type") == "library"
    if wanted_version is not None:
        assert component.get("version") == wanted_version
    assert any(
        item.get("license", {}).get("id") == "MIT"
        for item in component.get("licenses", [])
    ), f"{name} missing MIT license"
PY
}

VERSION=$(sed -n 's/^project([^ ]* VERSION \([0-9][0-9.]*\).*/\1/p' "$ROOT/CMakeLists.txt" |
    head -n 1)
[[ -n $VERSION ]] || fail "cannot read project version"

TIERS=${PS_PKG_TIERS:-${PS_PKG_TEST_TIERS:-ultra-eco}}
ISAS=${PS_PKG_ISAS:-${PS_PKG_TEST_ISAS:-"armv7 aarch64 mipsel x86_64"}}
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
        zip_archive=$RELEASES/picoscreen-$isa-$tier.zip
        [[ -f $archive ]] || fail "missing archive $archive"
        [[ -f $zip_archive ]] || fail "missing archive $zip_archive"
        tar -tzf "$archive" >"$TMP/list"
        grep -qx "$name/picoscreen" "$TMP/list" ||
            fail "$name archive lacks picoscreen"
        grep -qx "$name/install.sh" "$TMP/list" ||
            fail "$name archive lacks install.sh"
        grep -qx "$name/get-picoscreen.sh" "$TMP/list" ||
            fail "$name archive lacks get-picoscreen.sh"
        grep -qx "$name/picoscreen-self-update.sh" "$TMP/list" ||
            fail "$name archive lacks picoscreen-self-update.sh"
        grep -qx "$name/picoscreen-moonraker-register.py" "$TMP/list" ||
            fail "$name archive lacks picoscreen-moonraker-register.py"
        grep -qx "$name/config/picoscreen.cfg.example" "$TMP/list" ||
            fail "$name archive lacks config example"
        grep -qx "$name/config/layout.toml" "$TMP/list" ||
            fail "$name archive lacks layout.toml"
        grep -qx "$name/config/devices/centauri-carbon-2.cfg" "$TMP/list" ||
            fail "$name archive lacks centauri-carbon-2 profile"
        grep -qx "$name/config/devices/k1-max.cfg" "$TMP/list" ||
            fail "$name archive lacks k1-max profile"
        grep -qx "$name/docs/BENCHMARKS.md" "$TMP/list" ||
            fail "$name archive lacks BENCHMARKS.md"
        grep -qx "$name/docs/DEPLOY.md" "$TMP/list" ||
            fail "$name archive lacks DEPLOY.md"
        grep -qx "$name/docs/SAFETY.md" "$TMP/list" ||
            fail "$name archive lacks docs/SAFETY.md"
        grep -qx "$name/sbom.cdx.json" "$TMP/list" ||
            fail "$name archive lacks sbom.cdx.json"
        grep -qx "$name/picoscreen.initd" "$TMP/list" ||
            fail "$name archive lacks picoscreen.initd"
        grep -qx "$name/picoscreen-switch.sh" "$TMP/list" ||
            fail "$name archive lacks picoscreen-switch.sh"
        grep -qx "$name/BUILD-INFO" "$TMP/list" ||
            fail "$name archive lacks BUILD-INFO"
        grep -qx "$name/release_info.json" "$TMP/list" ||
            fail "$name archive lacks release_info.json"
        grep -qx "$name/LICENSE" "$TMP/list" ||
            fail "$name archive lacks LICENSE"
        grep -qx "$name/THIRD_PARTY_LICENSES.md" "$TMP/list" ||
            fail "$name archive lacks THIRD_PARTY_LICENSES.md"
        unzip -Z1 "$zip_archive" >"$TMP/zip-list"
        grep -qx "picoscreen" "$TMP/zip-list" ||
            fail "$name ZIP lacks picoscreen"
        grep -qx "bin/picoscreen" "$TMP/zip-list" ||
            fail "$name ZIP lacks bin/picoscreen"
        grep -qx "release_info.json" "$TMP/zip-list" ||
            fail "$name ZIP lacks release_info.json"
        unzip -p "$zip_archive" "release_info.json" >"$TMP/release-info.json"
        python3 - "$TMP/release-info.json" "v$VERSION" "picoscreen-$isa-$tier.zip" <<'PY'
import json, sys
doc=json.load(open(sys.argv[1], encoding='utf-8'))
assert doc['project_name'] == 'picoscreen'
assert doc['project_owner'] == 'MrScarl3t'
assert doc['version'] == sys.argv[2]
assert doc['asset_name'] == sys.argv[3]
PY
        python3 "$ROOT/tests/test_moonraker_zip.py" "$zip_archive" "v$VERSION" ||
            fail "$name ZIP failed Moonraker deployment checks"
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
        validate_sbom "$bundle/sbom.cdx.json" "$VERSION"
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
        if [[ $tier == full-custom ]]; then
            grep -qx 'tier=full-custom' "$bundle/BUILD-INFO" ||
                fail "$isa/$tier BUILD-INFO lost full-custom identity"
            [[ -f $bundle/config/policy.cfg && -f $bundle/config/device.cfg ]] ||
                fail "$isa/$tier custom templates missing"
            grep -q '^\[policy\]$' "$bundle/config/policy.cfg" ||
                fail "$isa/$tier policy template is not INI"
            grep -q '^\[device\]$' "$bundle/config/device.cfg" ||
                fail "$isa/$tier device template is not INI"
        fi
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

first=$(cd "$RELEASES" && sha256sum picoscreen-*.tar.gz picoscreen-*.zip | sha256sum | cut -d' ' -f1)
PS_RELEASE_ROOT=$TMP/releases2 bash "$PKG" >"$TMP/package2.log" 2>"$TMP/package2.err" ||
    fail "second packaging run failed"
second=$(cd "$TMP/releases2" && sha256sum picoscreen-*.tar.gz picoscreen-*.zip | sha256sum | cut -d' ' -f1)
[[ $first == "$second" ]] || fail "archives are not reproducible across runs"
pass "re-packaging is byte-identical"

set -- $ISAS
first_isa=$1
set -- $TIERS
first_tier=$1
BUNDLE=$TMP/extract/picoscreen-$VERSION-$first_isa-$first_tier
python3 "$ROOT/scripts/generate-sbom.py" --version "$VERSION" --output "$TMP/sbom-a.json"
python3 "$ROOT/scripts/generate-sbom.py" --version "$VERSION" --output "$TMP/sbom-b.json"
cmp -s "$TMP/sbom-a.json" "$TMP/sbom-b.json" || fail "SBOM generation is not deterministic"
cmp -s "$TMP/sbom-a.json" "$BUNDLE/sbom.cdx.json" ||
    fail "bundle sbom.cdx.json differs from generator output"
pass "SBOM is valid, timestamp-free, deterministic, and bundled"
sh -n "$BUNDLE/install.sh" || fail "install.sh has a syntax error"
sh -n "$BUNDLE/get-picoscreen.sh" || fail "get-picoscreen.sh has a syntax error"
sh -n "$BUNDLE/picoscreen-self-update.sh" || fail "picoscreen-self-update.sh has a syntax error"
sh -n "$BUNDLE/picoscreen.initd" || fail "picoscreen.initd has a syntax error"
if command -v busybox >/dev/null 2>&1; then
    busybox sh -n "$BUNDLE/install.sh" || fail "install.sh is not BusyBox-compatible"
    busybox sh -n "$BUNDLE/picoscreen.initd" || fail "picoscreen.initd is not BusyBox-compatible"
fi
mode_of() { stat -c '%a' "$1" 2>/dev/null || stat -f '%Lp' "$1"; }

PREFIX=$TMP/prefix
if sh "$BUNDLE/install.sh" --prefix "$PREFIX" --upgrade >/dev/null 2>&1; then
    fail "installer wrote without --yes"
fi
[[ ! -e $PREFIX/bin/picoscreen ]] || fail "installer wrote without --yes"
pass "installer requires --yes"

mkdir -p "$PREFIX/bin" "$PREFIX/etc/picoscreen"
printf 'old-binary\n' >"$PREFIX/bin/picoscreen"
printf '[theme]\ntheme_mode: 2\n' >"$PREFIX/etc/picoscreen/picoscreen.cfg"
printf 'board_id: custom-board\n' >"$PREFIX/etc/picoscreen/device.cfg"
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
grep -qx 'board_id: custom-board' "$PREFIX/etc/picoscreen/device.cfg" ||
    fail "upgrade overwrote existing device.cfg"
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
[[ -f $SPACE_PREFIX/etc/picoscreen/device.cfg ]] ||
    fail "fresh install did not seed device.cfg"
grep -q 'board_id: ' "$SPACE_PREFIX/etc/picoscreen/device.cfg" ||
    fail "fresh install device.cfg lacks board_id"
[[ ! -e $SPACE_PREFIX/bin/picoscreen.bak ]] ||
    fail "fresh install created a .bak"
[[ ! -e $SPACE_PREFIX/etc/picoscreen/policy.cfg ]] ||
    fail "default fresh install created a policy file"
[[ ! -e $SPACE_PREFIX/bin/picoscreen-launch ]] ||
    fail "default fresh install created a launcher"
if sh "$BUNDLE/install.sh" --prefix "$SPACE_PREFIX" --yes >/dev/null 2>&1; then
    fail "plain install overwrote an existing install"
fi
pass "fresh install handles spaces and writes config"

# Hardware profile fallbacks: env, framebuffer virtual_size, then uname machine.
DET_PREFIX=$TMP/detect-env
PICOSCREEN_BOARD_ID=k1-max sh "$BUNDLE/install.sh" --prefix "$DET_PREFIX" --yes >/dev/null ||
    fail "install with PICOSCREEN_BOARD_ID=k1-max failed"
grep -qx 'board_id: k1-max' "$DET_PREFIX/etc/picoscreen/device.cfg" ||
    fail "PICOSCREEN_BOARD_ID=k1-max did not seed k1-max profile"
FB_SIZE=$TMP/fb-virtual-size
printf ' 800,480 \n' >"$FB_SIZE"
FB_PREFIX=$TMP/detect-fb
PICOSCREEN_FB_VIRTUAL_SIZE_FILE=$FB_SIZE sh "$BUNDLE/install.sh" --prefix "$FB_PREFIX" --yes >/dev/null ||
    fail "install with fb virtual_size fallback failed"
grep -qx 'board_id: k1-max' "$FB_PREFIX/etc/picoscreen/device.cfg" ||
    fail "fb virtual_size 800,480 did not seed k1-max profile"
mkdir -p "$TMP/fakebin"
printf '#!/bin/sh\nprintf "mipsel\\n"\n' >"$TMP/fakebin/uname"
chmod +x "$TMP/fakebin/uname"
ARCH_PREFIX=$TMP/detect-arch
PATH=$TMP/fakebin:$PATH PICOSCREEN_BOARD_ID= PICOSCREEN_FB_VIRTUAL_SIZE_FILE=$TMP/no-such-fb \
    sh "$BUNDLE/install.sh" --prefix "$ARCH_PREFIX" --yes >/dev/null ||
    fail "install with uname fallback failed"
grep -qx 'board_id: k1-max' "$ARCH_PREFIX/etc/picoscreen/device.cfg" ||
    fail "mipsel uname did not seed k1-max profile"
pass "installer detects board profile from env, fb size, and uname"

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

OEM_DEV_PREFIX=$TMP/oem-dev
sh "$BUNDLE/install.sh" --prefix "$OEM_DEV_PREFIX" --oem-disable-dev --yes >/dev/null ||
    fail "OEM disable-dev install failed"
[[ -f $OEM_DEV_PREFIX/etc/picoscreen/policy.cfg ]] ||
    fail "--oem-disable-dev did not create policy.cfg"
[[ $(mode_of "$OEM_DEV_PREFIX/etc/picoscreen/policy.cfg") == 644 ]] ||
    fail "policy.cfg is not mode 0644"
grep -Eq '^allow_dev_mode[[:space:]]*[=:][[:space:]]*false$' \
    "$OEM_DEV_PREFIX/etc/picoscreen/policy.cfg" ||
    fail "policy.cfg lacks allow_dev_mode false"
[[ -f $OEM_DEV_PREFIX/etc/picoscreen/picoscreen.cfg ]] ||
    fail "--oem-disable-dev changed default config placement"
# Idempotent upgrade preserves unrelated policy keys while locking dev mode.
printf '[policy]\nallow_wizard = false\n' >"$OEM_DEV_PREFIX/etc/picoscreen/policy.cfg"
sh "$BUNDLE/install.sh" --prefix "$OEM_DEV_PREFIX" --upgrade --oem-disable-dev --yes >/dev/null ||
    fail "OEM disable-dev upgrade failed"
grep -Eq '^allow_dev_mode[[:space:]]*[=:][[:space:]]*false$' \
    "$OEM_DEV_PREFIX/etc/picoscreen/policy.cfg" ||
    fail "updated policy.cfg lacks allow_dev_mode false"
grep -Eq '^allow_wizard[[:space:]]*[=:][[:space:]]*false$' \
    "$OEM_DEV_PREFIX/etc/picoscreen/policy.cfg" ||
    fail "policy update clobbered existing allow_wizard key"
[[ $(grep -c '^allow_dev_mode' "$OEM_DEV_PREFIX/etc/picoscreen/policy.cfg") -eq 1 ]] ||
    fail "policy update duplicated allow_dev_mode"
pass "OEM disable-dev writes mode-0644 policy and merges keys"

OEM_HIDE_PREFIX=$TMP/oem-hide
sh "$BUNDLE/install.sh" --prefix "$OEM_HIDE_PREFIX" --oem-hide-cfg --yes >/dev/null ||
    fail "OEM hide-cfg install failed"
[[ -f $OEM_HIDE_PREFIX/etc/picoscreen/policy.cfg ]] ||
    fail "--oem-hide-cfg did not create policy.cfg"
[[ $(mode_of "$OEM_HIDE_PREFIX/etc/picoscreen/policy.cfg") == 644 ]] ||
    fail "hidden-config policy.cfg is not mode 0644"
grep -Eq '^allow_config_ui[[:space:]]*[=:][[:space:]]*false$' \
    "$OEM_HIDE_PREFIX/etc/picoscreen/policy.cfg" ||
    fail "policy.cfg lacks allow_config_ui false"
[[ -f $OEM_HIDE_PREFIX/var/.picoscreen.cfg ]] ||
    fail "--oem-hide-cfg did not create hidden config"
[[ $(mode_of "$OEM_HIDE_PREFIX/var/.picoscreen.cfg") == 600 ]] ||
    fail "hidden config is not mode 0600"
[[ ! -e $OEM_HIDE_PREFIX/etc/picoscreen/picoscreen.cfg ]] ||
    fail "--oem-hide-cfg left a visible default config"
[[ -x $OEM_HIDE_PREFIX/bin/picoscreen-launch ]] ||
    fail "--oem-hide-cfg did not install executable launcher"
grep -q -- '--config' "$OEM_HIDE_PREFIX/bin/picoscreen-launch" ||
    fail "launcher lacks --config"
grep -q 'var/.picoscreen.cfg' "$OEM_HIDE_PREFIX/bin/picoscreen-launch" ||
    fail "launcher lacks hidden config path"
sh -n "$OEM_HIDE_PREFIX/bin/picoscreen-launch" ||
    fail "generated launcher has a syntax error"
grep -q 'var/.picoscreen.cfg' "$BUNDLE/picoscreen.initd" ||
    fail "picoscreen.initd lacks hidden config wiring"
grep -Fq -- '--config "$CONFIG"' "$BUNDLE/picoscreen.initd" ||
    fail "picoscreen.initd lacks --config argument"
pass "OEM hide-cfg hides config, writes policy, and wires launcher/initd"

OEM_MIG_PREFIX=$TMP/oem-migrate
mkdir -p "$OEM_MIG_PREFIX/bin" "$OEM_MIG_PREFIX/etc/picoscreen"
printf 'old-binary\n' >"$OEM_MIG_PREFIX/bin/picoscreen"
printf '[theme]\ntheme_mode: 1\n' >"$OEM_MIG_PREFIX/etc/picoscreen/picoscreen.cfg"
sh "$BUNDLE/install.sh" --prefix "$OEM_MIG_PREFIX" --upgrade --oem-hide-cfg --yes >/dev/null ||
    fail "OEM hide-cfg upgrade migration failed"
[[ -f $OEM_MIG_PREFIX/var/.picoscreen.cfg ]] ||
    fail "hide-cfg upgrade did not migrate config"
[[ $(mode_of "$OEM_MIG_PREFIX/var/.picoscreen.cfg") == 600 ]] ||
    fail "migrated hidden config is not mode 0600"
grep -qx 'theme_mode: 1' "$OEM_MIG_PREFIX/var/.picoscreen.cfg" ||
    fail "migrated hidden config lost existing settings"
[[ ! -e $OEM_MIG_PREFIX/etc/picoscreen/picoscreen.cfg ]] ||
    fail "hide-cfg migration left the visible config behind"
[[ -f $OEM_MIG_PREFIX/var/.picoscreen.cfg.bak ]] ||
    fail "hide-cfg upgrade did not back up hidden config"
pass "OEM hide-cfg upgrade migrates existing user config"

CUSTOM_POLICY=$TMP/custom-policy.cfg
printf '[policy]\nallow_terminal = false\nlock_settings = backlight\n' >"$CUSTOM_POLICY"
OEM_POLICY_PREFIX=$TMP/oem-policy
sh "$BUNDLE/install.sh" --prefix "$OEM_POLICY_PREFIX" --oem-policy "$CUSTOM_POLICY" --yes >/dev/null ||
    fail "OEM custom policy install failed"
cmp -s "$CUSTOM_POLICY" "$OEM_POLICY_PREFIX/etc/picoscreen/policy.cfg" ||
    fail "--oem-policy did not copy the supplied policy verbatim"
[[ $(mode_of "$OEM_POLICY_PREFIX/etc/picoscreen/policy.cfg") == 644 ]] ||
    fail "custom policy.cfg is not mode 0644"
OEM_BAD_POLICY_PREFIX=$TMP/oem-policy-missing
if sh "$BUNDLE/install.sh" --prefix "$OEM_BAD_POLICY_PREFIX" \
    --oem-policy "$TMP/does-not-exist.cfg" --yes >/dev/null 2>&1; then
    fail "--oem-policy accepted a missing file"
fi
[[ ! -e $OEM_BAD_POLICY_PREFIX/bin/picoscreen ]] ||
    fail "--oem-policy missing-file failure wrote a binary"
[[ ! -e $OEM_BAD_POLICY_PREFIX/etc/picoscreen/policy.cfg ]] ||
    fail "--oem-policy missing-file failure wrote a policy"
UNREADABLE_POLICY=$TMP/unreadable-policy.cfg
printf '[policy]\n' >"$UNREADABLE_POLICY"
chmod 000 "$UNREADABLE_POLICY"
if [ ! -r "$UNREADABLE_POLICY" ]; then
    if sh "$BUNDLE/install.sh" --prefix "$TMP/oem-policy-unreadable" \
        --oem-policy "$UNREADABLE_POLICY" --yes >/dev/null 2>&1; then
        fail "--oem-policy accepted an unreadable file"
    fi
fi
chmod 644 "$UNREADABLE_POLICY"
pass "OEM custom policy install copies file and rejects missing/unreadable input"

echo "test_release_pkg: all checks passed"
