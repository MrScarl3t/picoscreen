#!/bin/bash
set -eu
root=$(cd "$(dirname "$0")/.." && pwd -P)
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
mkdir "$tmp/bin" "$tmp/release"
cat > "$tmp/bin/gh" <<'EOF'
#!/bin/sh
echo invoked >> "$GH_TEST_LOG"
if [ "$1" = api ]; then printf '%s\n' aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa; exit 0; fi
if [ "$1 $2" = 'repo view' ]; then echo example/picoscreen; exit 0; fi
if [ "$1 $2" = 'release view' ]; then exit 1; fi
if [ "$1 $2" = 'release create' ]; then printf '%s\n' "$@" > "$GH_TEST_ARGS"; exit 0; fi
exit 2
EOF
chmod +x "$tmp/bin/gh"
export PATH="$tmp/bin:$PATH" GH_TEST_LOG="$tmp/gh.log" GH_TEST_ARGS="$tmp/gh.args"
if bash "$root/scripts/publish-release.sh" upload 1.0.0 stable "$tmp/release" 2>/dev/null; then exit 1; fi
test ! -e "$GH_TEST_LOG"
if bash "$root/scripts/publish-release.sh" build invalid "$tmp/release" 2>/dev/null; then exit 1; fi
if bash "$root/scripts/publish-release.sh" prepare 1.0.0 stable "$tmp/release" http://example.test now "$tmp/missing" 2>/dev/null; then exit 1; fi
for version in 0.0.24 0.1.0; do
rm -f -- "$tmp/release/"*.tar.gz
python3 - "$tmp/release" "$version" <<'PY'
import hashlib, io, json, pathlib, sys, tarfile, zipfile
root = pathlib.Path(sys.argv[1]); version = sys.argv[2]; sums = []
for isa in ('armv7', 'aarch64', 'mipsel', 'x86_64'):
    for tier in ('ultra-eco', 'eco', 'balanced', 'pro', 'full', 'full-custom'):
        stem = f'picoscreen-{version}-{isa}-{tier}'
        binary = b'synthetic binary\n'
        info = f'version={version}\ncommit={"a"*40}\nisa={isa}\ntier={tier}\nbinary_sha256={hashlib.sha256(binary).hexdigest()}\n'.encode()
        tar = root / (stem + '.tar.gz'); zip_path = root / f'picoscreen-{isa}-{tier}.zip'
        with tarfile.open(tar, 'w:gz') as archive:
            member = tarfile.TarInfo(stem + '/BUILD-INFO'); member.size = len(info)
            archive.addfile(member, io.BytesIO(info))
            member = tarfile.TarInfo(stem + '/picoscreen'); member.mode = 0o755; member.size = len(binary)
            archive.addfile(member, io.BytesIO(binary))
        with zipfile.ZipFile(zip_path, 'w') as archive:
            archive.writestr('bin/BUILD-INFO', info)
            member = zipfile.ZipInfo('bin/picoscreen'); member.external_attr = (0o100755 << 16)
            archive.writestr(member, binary)
            archive.writestr('release_info.json', json.dumps({'project_name':'picoscreen', 'project_owner':'MrScarl3t', 'asset_name':zip_path.name, 'version':f'v{version}'}))
        for path in (tar, zip_path): sums.append(f'{hashlib.sha256(path.read_bytes()).hexdigest()}  {path.name}')
(root / 'SHA256SUMS').write_text('\n'.join(sums) + '\n')
PY
printf 'Device Creality K1 Max: passed\nDevice Elegoo Centauri Carbon 2: passed\n' > "$tmp/soak.md"
bash "$root/scripts/publish-release.sh" prepare "$version" stable "$tmp/release" https://github.com/example/picoscreen/releases 2026-01-01T00:00:00Z "$tmp/soak.md"
test -s "$tmp/release/stable.json"
python3 - "$tmp/release/sbom.json" <<'PY'
import json, sys
doc = json.load(open(sys.argv[1]))
assert doc['bomFormat'] == 'CycloneDX' and {'LVGL', 'yyjson', 'musl'} <= {c['name'] for c in doc['components']}
PY
grep -q 'Device Creality K1 Max: passed' "$tmp/release/release-notes.md"
bash "$root/scripts/publish-release.sh" upload "$version" stable "$tmp/release"
if [ "$version" = 0.0.24 ]; then
    grep -qx -- '--prerelease' "$tmp/gh.args"
elif grep -qx -- '--prerelease' "$tmp/gh.args"; then
    exit 1
fi
grep -qx -- '--verify-tag' "$tmp/gh.args"
grep -q '/sbom.json$' "$tmp/gh.args"
test "$(grep -Ec 'picoscreen-.*\.(zip|tar.gz)$' "$tmp/gh.args")" = 48
python3 - "$tmp/release/stable.json" <<'PY'
import json, sys
p = sys.argv[1]; doc = json.load(open(p))
doc['artifacts']['armv7']['balanced']['sha256'] = '0' * 64
open(p, 'w').write(json.dumps(doc))
PY
rm "$tmp/gh.args"
if bash "$root/scripts/publish-release.sh" upload "$version" stable "$tmp/release" 2>/dev/null; then exit 1; fi
test ! -e "$tmp/gh.args"
done
echo 'ok - full matrix prepare and fake upload; invalid inputs rejected'
