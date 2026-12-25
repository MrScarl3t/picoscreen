#!/bin/bash
set -eu
root=$(cd "$(dirname "$0")/.." && pwd -P)
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
mkdir "$tmp/bin" "$tmp/release"
cat > "$tmp/bin/gh" <<'EOF'
#!/usr/bin/env python3
import json, os, pathlib, re, sys
from urllib.parse import unquote

log = os.environ.get("GH_TEST_LOG")
if log:
    with open(log, "a") as f:
        f.write("invoked\n")

state_path = pathlib.Path(os.environ["GH_TEST_STATE"])
release_root = pathlib.Path(os.environ["GH_TEST_RELEASE"])

def load_state():
    if state_path.exists():
        return json.loads(state_path.read_text())
    return {"next_id": 1, "releases": []}

def save_state(state):
    state_path.write_text(json.dumps(state))

args = sys.argv[1:]

if args[:2] == ["repo", "view"]:
    print("example/picoscreen")
    sys.exit(0)

if args[:1] == ["api"]:
    method = "GET"
    headers = []
    slurp = False
    jq = None
    endpoint = None
    i = 1
    while i < len(args):
        a = args[i]
        if a in ("--method", "-X"):
            method = args[i + 1]; i += 2
        elif a in ("-H", "--header"):
            headers.append(args[i + 1]); i += 2
        elif a == "--paginate":
            i += 1
        elif a == "--slurp":
            slurp = True; i += 1
        elif a in ("--jq", "-q"):
            jq = args[i + 1]; i += 2
        elif a.startswith("-"):
            i += 1
        else:
            endpoint = a; i += 1
    if endpoint is None:
        sys.exit(2)
    accept_octet = any(h.lower().replace(" ", "") == "accept:application/octet-stream" for h in headers)
    if "commits/" in endpoint:
        print("a" * 40)
        sys.exit(0)
    if accept_octet and "/assets/" in endpoint:
        name = unquote(endpoint.split("/assets/", 1)[1].split("?", 1)[0])
        sys.stdout.buffer.write((release_root / name).read_bytes())
        sys.exit(0)
    m = re.search(r"/releases/([^/?#]+)$", endpoint)
    if method == "DELETE" and m:
        rid = m.group(1)
        state = load_state()
        state["releases"] = [r for r in state["releases"] if str(r.get("id")) != rid]
        save_state(state)
        sys.exit(0)
    if "releases?per_page=100" in endpoint:
        releases = load_state()["releases"]
        print(json.dumps([releases] if slurp else releases))
        sys.exit(0)
    sys.exit(2)

if args[:2] == ["release", "create"]:
    with open(os.environ["GH_TEST_ARGS"], "w") as f:
        for a in args:
            f.write(a + "\n")
    tag = args[2]
    prerelease = "--prerelease" in args
    asset_paths = []
    i = 3
    while i < len(args):
        a = args[i]
        if a in ("--title", "--notes-file"):
            i += 2
        elif a.startswith("-"):
            i += 1
        else:
            asset_paths.append(a); i += 1
    state = load_state()
    rid = state.get("next_id", len(state["releases"]) + 1)
    state["next_id"] = rid + 1
    assets = []
    for p in asset_paths:
        path = pathlib.Path(p)
        name = path.name
        assets.append({
            "name": name,
            "size": path.stat().st_size,
            "state": "uploaded",
            "url": f"https://api.github.test/releases/{rid}/assets/{name}",
        })
    state["releases"].append({
        "id": rid,
        "tag_name": tag,
        "draft": True,
        "prerelease": prerelease,
        "assets": assets,
    })
    save_state(state)
    sys.exit(0)

if args[:2] == ["release", "edit"]:
    marker = os.environ.get("GH_TEST_FAIL_PUBLISH_ONCE")
    if marker and not pathlib.Path(marker).exists():
        pathlib.Path(marker).write_text("injected publish failure\n")
        sys.exit(1)
    if "--draft=false" in args:
        tag = args[2]
        state = load_state()
        for release in state["releases"]:
            if release.get("tag_name") == tag:
                release["draft"] = False
        save_state(state)
    sys.exit(0)

sys.exit(2)
EOF
chmod +x "$tmp/bin/gh"
export PATH="$tmp/bin:$PATH" GH_TEST_LOG="$tmp/gh.log" GH_TEST_ARGS="$tmp/gh.args" GH_TEST_STATE="$tmp/gh-state.json" GH_TEST_RELEASE="$tmp/release"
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
fail_marker="$tmp/fail-publish-$version"
if GH_TEST_FAIL_PUBLISH_ONCE="$fail_marker" bash "$root/scripts/publish-release.sh" upload "$version" stable "$tmp/release" 2>/dev/null; then
    exit 1
fi
test -e "$fail_marker"
python3 - "$tmp/gh-state.json" "$version" <<'PY'
import json, pathlib, sys
state = json.loads(pathlib.Path(sys.argv[1]).read_text())
tag = "v" + sys.argv[2]
assert not any(r.get("tag_name") == tag for r in state["releases"]), "failed publish left draft behind"
PY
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
echo 'ok - full matrix prepare, retry after failed publish, and fake upload; invalid inputs rejected'
