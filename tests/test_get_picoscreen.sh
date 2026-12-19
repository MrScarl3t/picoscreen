#!/bin/sh
# Offline integration tests for the channel installer with the real install.sh.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
SCRIPT=$ROOT/packaging/get-picoscreen.sh
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT
trap 'exit 1' HUP INT TERM
export ROOT
export PS_TEST_RELEASE="$TMP/release"
export TMPDIR="$TMP/stage"
mkdir "$PS_TEST_RELEASE" "$TMPDIR" "$TMP/mock" "$TMP/bundle"

cat >"$TMP/mock/curl" <<'EOF'
#!/bin/sh
set -eu
[ "$1" = -q ]
protocol=
redirect_protocol=
while [ "$#" -gt 1 ]; do
    case $1 in
        --proto) protocol=$2; shift ;;
        --proto-redir) redirect_protocol=$2; shift ;;
    esac
    shift
done
[ "$protocol" = '=https' ] && [ "$redirect_protocol" = '=https' ] || exit 98
case "$1" in
    https://mrscarl3t.github.io/picoscreen/channels/stable.json)
        cat "$PS_TEST_RELEASE/stable.json" ;;
    https://example.com/releases/v0.0.2/*)
        cat "$PS_TEST_RELEASE/${1##*/}" ;;
    *) exit 99 ;;
esac
EOF
cat >"$TMP/mock/uname" <<'EOF'
#!/bin/sh
[ "$1" = -m ] && printf '%s\n' armv7l
EOF
chmod +x "$TMP/mock/curl" "$TMP/mock/uname"
export PATH="$TMP/mock:$PATH"
sh -n "$SCRIPT"
if command -v busybox >/dev/null 2>&1; then
    busybox sh -n "$SCRIPT"
    busybox sh -n "$ROOT/packaging/install.sh"
fi

export PS_TEST_BUNDLE="$TMP/bundle"
stem=picoscreen-0.0.2-armv7-balanced
export PS_TEST_STEM="$stem"
bundle=$PS_TEST_BUNDLE/$stem
mkdir -p "$bundle/config/devices"
printf 'new binary\n' >"$bundle/picoscreen"
chmod 755 "$bundle/picoscreen"
cp "$ROOT/packaging/install.sh" "$bundle/install.sh"
cp "$ROOT/config/picoscreen.cfg.example" "$bundle/config/picoscreen.cfg.example"
cp "$ROOT/config/layout.toml" "$bundle/config/layout.toml"
cp "$ROOT/config/devices/k1-max.cfg" "$bundle/config/devices/k1-max.cfg"

fixture() {
    python3 - "$1" <<'PY'
import hashlib
import json
import os
from pathlib import Path
import sys
import tarfile

mode = sys.argv[1]
release = Path(os.environ["PS_TEST_RELEASE"])
root = Path(os.environ["ROOT"])
stem = os.environ["PS_TEST_STEM"]
bundle = Path(os.environ["PS_TEST_BUNDLE"]) / stem
data = json.loads((root / "tests/fixtures/update_channel.json").read_text())
artifact = data["artifacts"]["armv7"]["balanced"]
identity = "".join(f"{key}={value}\n" for key, value in {
    "version": data["version"], "commit": data["commit"],
    "isa": "armv7", "tier": "balanced",
    **{key: hashlib.sha256((bundle / path).read_bytes()).hexdigest()
       for key, path in (("binary_sha256", "picoscreen"),
                         ("config_sha256", "config/picoscreen.cfg.example"),
                         ("layout_sha256", "config/layout.toml"))},
}.items())
(bundle / "BUILD-INFO").write_text(identity)
archive = release / f"{stem}.tar.gz"
with tarfile.open(archive, "w:gz", format=tarfile.GNU_FORMAT) as tar:
    tar.add(bundle, arcname=stem)
    if mode == "link":
        entry = tarfile.TarInfo(f"{stem}/config/link")
        entry.type = tarfile.SYMTYPE
        entry.linkname = "../../outside"
        tar.addfile(entry)
    if mode == "path":
        tar.addfile(tarfile.TarInfo(f"{stem}/../outside"))
raw = archive.read_bytes()
artifact.update(sha256=hashlib.sha256(raw).hexdigest(), size_bytes=len(raw))
if mode == "versioned_zip":
    artifact["zip_url"] = artifact["zip_url"].rsplit("/", 1)[0] + "/" + stem + ".zip"
line = f"{artifact['sha256']}  {archive.name}\n"
(release / "stable-SHA256SUMS").write_text(line * (2 if mode == "duplicate" else mode != "missing"))
manifest = json.dumps(data)
if mode == "json":
    manifest = manifest.replace('{"channel": "stable"', '{"channel": "stable", "channel": "stable"')
(release / "stable.json").write_text(manifest)
if mode == "tamper":
    archive.write_bytes(bytes([raw[0] ^ 1]) + raw[1:])
if mode == "partial":
    archive.write_bytes(raw[:-1])
PY
}

reject() {
    fixture "$1"
    if sh -s -- --tier balanced --prefix "$TMP/rejected" --yes <"$SCRIPT" >"$TMP/log" 2>&1; then
        printf 'unexpected successful install: %s\n' "$1" >&2
        exit 1
    fi
    grep -F "$2" "$TMP/log"
    [ ! -e "$TMP/rejected" ]
    [ -z "$(ls -A "$TMPDIR")" ]
}

reject tamper 'archive digest mismatch'
reject partial 'archive size mismatch'
reject duplicate 'checksum entry missing or duplicated'
reject missing 'checksum entry missing or duplicated'
reject json 'duplicate JSON key'
reject versioned_zip 'invalid artifact filename'
reject path 'unsafe archive path'
reject link 'archive special member'

fixture valid
prefix=$TMP/installed
mkdir -p "$prefix/bin" "$prefix/etc/picoscreen"
printf 'old binary\n' >"$prefix/bin/picoscreen"
printf 'local configuration\n' >"$prefix/etc/picoscreen/picoscreen.cfg"
printf '[policy]\nallow_terminal = false\n' >"$TMP/policy.cfg"
if sh -s -- --tier balanced --prefix "$prefix" --yes <"$SCRIPT" >"$TMP/log" 2>&1; then
    printf '%s\n' 'unexpected install over unknown identity' >&2
    exit 1
fi
grep -F 'unknown installed identity' "$TMP/log"
sh -s -- --channel stable --tier balanced --board k1-max --prefix "$prefix" --yes \
    --allow-unknown-installed \
    --oem-disable-dev --oem-policy "$TMP/policy.cfg" <"$SCRIPT"
cmp "$bundle/picoscreen" "$prefix/bin/picoscreen"
grep -qx 'old binary' "$prefix/bin/picoscreen.bak"
grep -qx 'local configuration' "$prefix/etc/picoscreen/picoscreen.cfg"
grep -Eq '^allow_dev_mode *= *false$' "$prefix/etc/picoscreen/policy.cfg"
grep -Eq '^allow_terminal *= *false$' "$prefix/etc/picoscreen/policy.cfg"
cmp "$bundle/config/devices/k1-max.cfg" "$prefix/etc/picoscreen/device.cfg"
sed 's/^version=.*/version=0.0.3/' "$bundle/BUILD-INFO" >"$prefix/bin/BUILD-INFO"
if sh -s -- --tier balanced --prefix "$prefix" --yes <"$SCRIPT" >"$TMP/log" 2>&1; then
    printf '%s\n' 'unexpected successful downgrade' >&2
    exit 1
fi
grep -F 'downgrade refused' "$TMP/log"
grep -qx 'old binary' "$prefix/bin/picoscreen.bak"

sed 's/^binary_sha256=.*/binary_sha256=invalid/' "$bundle/BUILD-INFO" >"$prefix/bin/BUILD-INFO"
if sh -s -- --tier balanced --prefix "$prefix" --yes <"$SCRIPT" >"$TMP/log" 2>&1; then
    printf '%s\n' 'unexpected install over stale identity' >&2
    exit 1
fi
grep -F 'unknown installed identity' "$TMP/log"

# Install a newer build between channel selection and the lock acquisition.
export PS_TEST_RACE_BUNDLE="$TMP/newer"
cp -R "$bundle" "$PS_TEST_RACE_BUNDLE"
printf 'newer binary\n' >"$PS_TEST_RACE_BUNDLE/picoscreen"
new_sha=$(sha256sum "$PS_TEST_RACE_BUNDLE/picoscreen")
sed -e 's/^version=.*/version=0.0.3/' -e "s/^binary_sha256=.*/binary_sha256=${new_sha%% *}/" \
    "$bundle/BUILD-INFO" >"$PS_TEST_RACE_BUNDLE/BUILD-INFO"
cp "$bundle/BUILD-INFO" "$prefix/bin/BUILD-INFO"
export PS_TEST_RACE_PREFIX="$prefix"
cat >"$TMP/mock/sh" <<'EOF'
#!/bin/sh
set -eu
case "$1" in
    */picoscreen-install.*/*/install.sh)
        /bin/sh "$PS_TEST_RACE_BUNDLE/install.sh" --upgrade --yes --prefix "$PS_TEST_RACE_PREFIX"
        ;;
esac
exec /bin/sh "$@"
EOF
chmod +x "$TMP/mock/sh"
if /bin/sh -s -- --tier balanced --prefix "$prefix" --yes <"$SCRIPT" >"$TMP/log" 2>&1; then
    printf '%s\n' 'unexpected install from stale selection' >&2
    exit 1
fi
grep -F 'installed build changed' "$TMP/log"
cmp "$PS_TEST_RACE_BUNDLE/picoscreen" "$prefix/bin/picoscreen"
mv "$TMP/mock/sh" "$TMP/race-shell"

mkdir "$prefix/bin/.picoscreen-install.lock"
if sh "$bundle/install.sh" --rollback --prefix "$prefix" --yes >"$TMP/log" 2>&1; then
    printf '%s\n' 'unexpected rollback during concurrent install' >&2
    exit 1
fi
grep -F 'cannot lock installation' "$TMP/log"
rmdir "$prefix/bin/.picoscreen-install.lock"
cmp "$PS_TEST_RACE_BUNDLE/picoscreen" "$prefix/bin/picoscreen"

generic=$TMP/generic
sh -s -- --tier balanced --board generic --moonraker-port 8888 --prefix "$generic" --yes <"$SCRIPT"
grep -qx 'moonraker_url: http://127.0.0.1:8888' "$generic/etc/picoscreen/picoscreen.cfg"
[ ! -e "$generic/etc/picoscreen/device.cfg" ]
[ -z "$(ls -A "$TMPDIR")" ]
fixture valid
python3 - <<'PY'
import hashlib, io, json, os, tarfile, zipfile
from pathlib import Path
root = Path(os.environ['PS_TEST_RELEASE'])
commit = json.loads((root / 'stable.json').read_text())['commit']
binary = (Path(os.environ['PS_TEST_BUNDLE']) / os.environ['PS_TEST_STEM'] / 'picoscreen').read_bytes()
for isa in ('armv7', 'aarch64', 'mipsel', 'x86_64'):
    for tier in ('ultra-eco', 'eco', 'balanced', 'pro', 'full', 'full-custom'):
        stem = f'picoscreen-0.0.2-{isa}-{tier}'
        tar = root / f'{stem}.tar.gz'
        zip_path = root / f'picoscreen-{isa}-{tier}.zip'
        info = f'version=0.0.2\ncommit={commit}\nisa={isa}\ntier={tier}\nbinary_sha256={hashlib.sha256(binary).hexdigest()}\n'.encode()
        if not tar.exists():
            with tarfile.open(tar, 'w:gz') as archive:
                member = tarfile.TarInfo(f'{stem}/BUILD-INFO'); member.size = len(info)
                archive.addfile(member, io.BytesIO(info))
                member = tarfile.TarInfo(f'{stem}/picoscreen'); member.size = len(binary); member.mode = 0o755
                archive.addfile(member, io.BytesIO(binary))
        with zipfile.ZipFile(zip_path, 'w') as archive:
            archive.writestr('bin/BUILD-INFO', info)
            member = zipfile.ZipInfo('bin/picoscreen'); member.external_attr = 0o100755 << 16
            archive.writestr(member, binary)
            archive.writestr('release_info.json', json.dumps({'project_name': 'picoscreen', 'project_owner': 'MrScarl3t', 'asset_name': zip_path.name, 'version': 'v0.0.2'}))
paths = sorted(root.glob('*.tar.gz')) + sorted(root.glob('*.zip'))
(root / 'SHA256SUMS').write_text(''.join(f'{hashlib.sha256(p.read_bytes()).hexdigest()}  {p.name}\n' for p in paths))
(root / 'stable-SHA256SUMS').write_text((root / 'SHA256SUMS').read_text())
PY
python3 "$ROOT/scripts/generate-release-manifest.py" --release-root "$PS_TEST_RELEASE" \
    --channel stable --output "$PS_TEST_RELEASE/stable.json" \
    --published-utc 2026-01-01T00:00:00Z \
    --release-notes-url https://example.com/releases/v0.0.2/notes \
    --installer-url https://example.com/releases/v0.0.2/install \
    --asset-base-url https://example.com/releases/v0.0.2 \
    --sha256sums-url https://example.com/releases/v0.0.2/stable-SHA256SUMS
sh -s -- --tier balanced --prefix "$TMP/generated" --yes <"$SCRIPT" >"$TMP/log" 2>&1
cmp "$bundle/picoscreen" "$TMP/generated/bin/picoscreen"
printf '%s\n' 'ok - generated full matrix manifest consumed by channel installer'
printf '%s\n' 'ok - verified channel install preserved config and rollback'
