#!/usr/bin/env bash
# Purpose: Builds reproducible static musl release bundles for every ISA and tier.
# Ownership: Writes only below PS_RELEASE_ROOT (default under $HOME/.cache) and
#            the CMake build root; never touches the repository or a printer.
# Threading: Runs one configure/build at a time; parallel compile is internal.
# Lifetime: Recreates stage dirs and archives on each run; SHA256SUMS is final.
# Related: packaging/install.sh, tests/test_release_pkg.sh, docs/BENCHMARKS.md.
set -euo pipefail
umask 022

ROOT=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd -P)
cd "$ROOT"

VERSION=${PS_PKG_VERSION:-$(sed -n 's/^project([^ ]* VERSION \([0-9][0-9.]*\).*/\1/p' \
    "$ROOT/CMakeLists.txt" | head -n 1)}
if [[ -z $VERSION ]]; then
    echo "package-releases: cannot determine project version" >&2
    exit 1
fi

BUILD_ROOT=${PS_PKG_BUILD_ROOT:-$HOME/.cache/picoscreen-build}
RELEASE_ROOT=${PS_RELEASE_ROOT:-$HOME/.cache/picoscreen-releases/$VERSION}
TIERS=${PS_PKG_TIERS:-"ultra-eco eco balanced pro full"}
ISAS=${PS_PKG_ISAS:-"armv7 aarch64 mipsel x86_64"}
JOBS=${PS_PKG_JOBS:-}
if [[ -n ${PS_PKG_COMMIT:-} ]]; then
    COMMIT=$PS_PKG_COMMIT
else
    COMMIT=$(git -C "$ROOT" rev-parse HEAD) || {
        echo "package-releases: no git commit; set PS_PKG_COMMIT" >&2
        exit 1
    }
fi

case $RELEASE_ROOT in
/*) ;;
*)
    echo "package-releases: PS_RELEASE_ROOT must be absolute: $RELEASE_ROOT" >&2
    exit 1
    ;;
esac
mkdir -p "$RELEASE_ROOT"
RELEASE_ROOT=$(cd "$RELEASE_ROOT" && pwd -P)
case $ROOT/ in
"$RELEASE_ROOT"/*)
    echo "package-releases: PS_RELEASE_ROOT must stay outside the repository" >&2
    exit 1
    ;;
esac

if [[ -z $BUILD_ROOT ]]; then
    echo "package-releases: PS_PKG_BUILD_ROOT must not be empty" >&2
    exit 1
fi
if [[ $BUILD_ROOT != /* ]]; then
    BUILD_ROOT=$PWD/$BUILD_ROOT
fi
while [[ $BUILD_ROOT == */ && $BUILD_ROOT != / ]]; do
    BUILD_ROOT=${BUILD_ROOT%/}
done
if [[ $BUILD_ROOT == / ]]; then
    echo "package-releases: PS_PKG_BUILD_ROOT must not be /" >&2
    exit 1
fi
case $BUILD_ROOT/ in
"$ROOT"/*)
    echo "package-releases: PS_PKG_BUILD_ROOT must stay outside the repository" >&2
    exit 1
    ;;
esac
mkdir -p -- "$BUILD_ROOT"
BUILD_ROOT=$(cd -- "$BUILD_ROOT" && pwd -P)
if [[ $BUILD_ROOT == / ]]; then
    echo "package-releases: PS_PKG_BUILD_ROOT must not be /" >&2
    exit 1
fi
case $BUILD_ROOT/ in
"$ROOT"/*)
    echo "package-releases: PS_PKG_BUILD_ROOT must stay outside the repository" >&2
    exit 1
    ;;
esac

if [[ -n ${SOURCE_DATE_EPOCH:-} ]]; then
    EPOCH=$SOURCE_DATE_EPOCH
else
    EPOCH=$(git -C "$ROOT" log -1 --format=%ct) || {
        echo "package-releases: cannot derive commit epoch; set SOURCE_DATE_EPOCH" >&2
        exit 1
    }
fi
[[ $EPOCH =~ ^[0-9]+$ ]] ||
    {
        echo "package-releases: SOURCE_DATE_EPOCH must be seconds: $EPOCH" >&2
        exit 1
    }
BUILT_UTC=$(date -u -d "@$EPOCH" +%Y-%m-%dT%H:%M:%SZ)
export TZ=UTC LC_ALL=C SOURCE_DATE_EPOCH=$EPOCH

read -r -a tier_list <<<"$TIERS"
read -r -a isa_list <<<"$ISAS"
if ((${#tier_list[@]} == 0 || ${#isa_list[@]} == 0)); then
    echo "package-releases: PS_PKG_TIERS and PS_PKG_ISAS must not be empty" >&2
    exit 1
fi

fail() {
    echo "package-releases: $*" >&2
    exit 1
}

for required in LICENSE THIRD_PARTY_LICENSES.md docs/SAFETY.md scripts/generate-sbom.py; do
    [[ -f $ROOT/$required ]] || fail "missing required file: $required"
done
command -v python3 >/dev/null 2>&1 ||
    fail "python3 is required to generate sbom.cdx.json"

toolchain_for() {
    case $1 in
    armv7 | aarch64 | mipsel | x86_64) printf '%s\n' "$ROOT/cmake/toolchains/$1-musl.cmake" ;;
    *) fail "unsupported ISA: $1" ;;
    esac
}

target_for() {
    case $1 in
    armv7) printf 'arm-linux-musleabihf\n' ;;
    aarch64) printf 'aarch64-linux-musl\n' ;;
    x86_64) printf 'x86_64-linux-musl\n' ;;
    mipsel) printf 'mipsel-linux-musleabi\n' ;;
    esac
}

sha256_of() {
    sha256sum "$1" | cut -d' ' -f1
}

verify_binary() {
    local bin=$1 isa=$2 machine
    [[ -f $bin ]] || fail "missing binary: $bin"
    if readelf -d "$bin" 2>/dev/null | grep 'NEEDED' >/dev/null; then
        fail "$isa binary has DT_NEEDED entries"
    fi
    if readelf -l "$bin" 2>/dev/null | grep 'INTERP' >/dev/null; then
        fail "$isa binary has a dynamic interpreter"
    fi
    if readelf -S "$bin" 2>/dev/null | grep '\.symtab' >/dev/null; then
        fail "$isa binary is not stripped"
    fi
    file "$bin" | grep 'statically linked' >/dev/null ||
        fail "$isa binary is not statically linked"
    machine=$(readelf -h "$bin" | sed -n 's/^ *Machine: *//p' | head -n 1)
    case $isa in
    armv7) [[ $machine == ARM* ]] || fail "armv7 binary reports machine '$machine'" ;;
    aarch64) [[ $machine == AArch64* ]] || fail "aarch64 binary reports machine '$machine'" ;;
    x86_64) [[ $machine == *X86-64* ]] || fail "x86_64 binary reports machine '$machine'" ;;
    mipsel) [[ $machine == MIPS* ]] || fail "mipsel binary reports machine '$machine'" ;;
    esac
}

build_one() {
    local isa=$1 tier=$2 build_tier=$2 build_dir bin toolchain log
    [[ $build_tier == full-custom ]] && build_tier=full
    toolchain=$(toolchain_for "$isa")
    case $tier in
    '' | . | .. | *[!A-Za-z0-9._-]*) fail "invalid tier: $tier" ;;
    esac
    build_dir=$BUILD_ROOT/pkg-$isa-$tier
    log=$BUILD_ROOT/package-$isa-$tier.log
    case $build_dir in
    "$BUILD_ROOT"/pkg-*) ;;
    *) fail "unsafe build directory: $build_dir" ;;
    esac
    rm -rf -- "$build_dir"
    mkdir -p -- "$build_dir"
    bin=$build_dir/picoscreen
    : >"$log"
    if ! cmake -S "$ROOT" -B "$build_dir" -G Ninja -DPS_TIER="$build_tier" \
        -DPS_BUILD_TESTS=OFF -DCMAKE_BUILD_TYPE=Release -DPS_RELEASE_VERSION="$VERSION" \
        -DPS_BUILD_COMMIT="$COMMIT" \
        -DCMAKE_TOOLCHAIN_FILE="$toolchain" >>"$log" 2>&1 \
        ; then
        fail "cmake configure failed for $isa/$tier; see $log"
    fi
    if [[ -n $JOBS ]]; then
        if ! cmake --build "$build_dir" --target picoscreen --parallel "$JOBS" >>"$log" 2>&1; then
            fail "cmake build failed for $isa/$tier; see $log"
        fi
    else
        if ! cmake --build "$build_dir" --target picoscreen --parallel >>"$log" 2>&1; then
            fail "cmake build failed for $isa/$tier; see $log"
        fi
    fi
    verify_binary "$bin" "$isa"
    printf '%s\n' "$bin"
}

build_bundle() {
    local isa=$1 tier=$2 bin=$3 name stage archive zip_archive sha
    name=picoscreen-$VERSION-$isa-$tier
    stage=$RELEASE_ROOT/$name
    archive=$RELEASE_ROOT/$name.tar.gz
    zip_archive=$RELEASE_ROOT/picoscreen-$isa-$tier.zip
    sha=$(sha256_of "$bin")

    rm -rf "$stage" "$archive" "$zip_archive"
    mkdir -p "$stage/config/devices" "$stage/docs" "$stage/bin"
    install -m 0755 "$bin" "$stage/picoscreen"
    install -m 0755 "$bin" "$stage/bin/picoscreen"
    install -m 0755 "$ROOT/packaging/install.sh" "$stage/install.sh"
    install -m 0755 "$ROOT/packaging/get-picoscreen.sh" "$stage/get-picoscreen.sh"
    python3 "$ROOT/scripts/generate-update-helper.py" >"$stage/picoscreen-self-update.sh" ||
        fail "cannot generate the self-update helper"
    chmod 0755 "$stage/picoscreen-self-update.sh"
    install -m 0755 "$ROOT/packaging/picoscreen-moonraker-register.py" "$stage/picoscreen-moonraker-register.py"
    install -m 0755 "$ROOT/packaging/picoscreen.initd" "$stage/picoscreen.initd"
    install -m 0755 "$ROOT/packaging/picoscreen-switch.sh" "$stage/picoscreen-switch.sh"
    for helper in get-picoscreen.sh picoscreen-self-update.sh picoscreen-switch.sh; do
        install -m 0755 "$stage/$helper" "$stage/bin/$helper"
    done
    install -m 0755 "$ROOT/packaging/picoscreen-launch" "$stage/bin/picoscreen-launch"
    install -m 0644 "$ROOT/config/picoscreen.cfg.example" "$stage/config/picoscreen.cfg.example"
    install -m 0644 "$ROOT/config/layout.toml" "$stage/config/layout.toml"
    for profile in "$ROOT"/config/devices/*.cfg; do
        [[ -f $profile ]] || fail "missing hardware profile: $profile"
        install -m 0644 "$profile" "$stage/config/devices/"
    done
    install -m 0644 "$ROOT/docs/BENCHMARKS.md" "$stage/docs/BENCHMARKS.md"
    install -m 0644 "$ROOT/docs/SAFETY.md" "$stage/docs/SAFETY.md"
    if [[ -f $ROOT/docs/DEPLOY.md ]]; then
        install -m 0644 "$ROOT/docs/DEPLOY.md" "$stage/docs/DEPLOY.md"
    fi
    python3 "$ROOT/scripts/generate-sbom.py" --version "$VERSION" \
        --output "$stage/sbom.cdx.json"
    chmod 0644 "$stage/sbom.cdx.json"
    install -m 0644 "$ROOT/LICENSE" "$stage/LICENSE"
    install -m 0644 "$ROOT/THIRD_PARTY_LICENSES.md" "$stage/THIRD_PARTY_LICENSES.md"
    if [[ $tier == full-custom ]]; then
        cat >"$stage/config/policy.cfg" <<'EOF'
[policy]
# Copy to picoscreen policy storage and customize for an OEM build.
allow_updates_ui = true
EOF
        cat >"$stage/config/device.cfg" <<'EOF'
# OEM device identity overrides. Flat key: value format parsed by PicoScreen.
board_id: generic
# Optional overrides from the target image:
# fb_path: /dev/fb0
# native_width: 800
# native_height: 480
# display_rotate: 0
# screen_diagonal_in: 4.3
# present_mode: pwrite
# evdev_path: /dev/input/event0
# backlight_path: /sys/class/backlight/backlight/brightness
EOF
        chmod 0644 "$stage/config/policy.cfg" "$stage/config/device.cfg"
    fi
    cfg_sha=$(sha256_of "$stage/config/picoscreen.cfg.example")
    layout_sha=$(sha256_of "$stage/config/layout.toml")

    cat >"$stage/BUILD-INFO" <<EOF
version=$VERSION
isa=$isa
tier=$tier
target=$(target_for "$isa")
commit=$COMMIT
built_utc=$BUILT_UTC
linkage=static-musl
binary_sha256=$sha
config_sha256=$cfg_sha
layout_sha256=$layout_sha
EOF
    chmod 0644 "$stage/BUILD-INFO"
    install -m 0644 "$stage/BUILD-INFO" "$stage/bin/BUILD-INFO"
    cat >"$stage/release_info.json" <<EOF
{
  "project_name": "picoscreen",
  "project_owner": "MrScarl3t",
  "version": "v$VERSION",
  "asset_name": "picoscreen-$isa-$tier.zip"
}
EOF
    chmod 0644 "$stage/release_info.json"
    find "$stage" -exec touch -d "@$EPOCH" {} +

    tar --sort=name --mtime="@$EPOCH" --owner=0 --group=0 --numeric-owner \
        --format=gnu -C "$RELEASE_ROOT" -cf - "$name" | gzip -n -9 >"$archive.tmp"
    mv -f "$archive.tmp" "$archive"
    (cd "$stage" && zip -X -q -r "$zip_archive.tmp" .)
    mv -f "$zip_archive.tmp" "$zip_archive"
    printf '%s\n' "$archive"
}

mkdir -p -- "$RELEASE_ROOT" "$BUILD_ROOT"
total=$((${#isa_list[@]} * ${#tier_list[@]}))
index=0
archives=()
zip_archives=()
printf 'isa tier stripped_bytes sha256\n'
for isa in "${isa_list[@]}"; do
    for tier in "${tier_list[@]}"; do
        index=$((index + 1))
        printf '[%d/%d] %s %s\n' "$index" "$total" "$isa" "$tier" >&2
        bin=$(build_one "$isa" "$tier")
        archive=$(build_bundle "$isa" "$tier" "$bin")
        archives+=("$archive")
        zip_archives+=("$RELEASE_ROOT/picoscreen-$isa-$tier.zip")
        printf '%s %s %s %s\n' "$isa" "$tier" "$(stat -c '%s' "$bin")" \
            "$(sha256_of "$bin")"
    done
done

(
    cd "$RELEASE_ROOT"
    sha256sum "${archives[@]##*/}" "${zip_archives[@]##*/}" | sort -k2
) >"$RELEASE_ROOT/SHA256SUMS.tmp"
mv -f "$RELEASE_ROOT/SHA256SUMS.tmp" "$RELEASE_ROOT/SHA256SUMS"

echo "verifying SHA256SUMS" >&2
(
    cd "$RELEASE_ROOT"
    sha256sum -c SHA256SUMS
)

echo "release root: $RELEASE_ROOT"
echo "archives: ${#archives[@]}"
