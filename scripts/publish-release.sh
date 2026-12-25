#!/usr/bin/env bash
# Build, validate, and explicitly publish a locally prepared release.
set -euo pipefail
root=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd -P)
usage() { echo "Usage: $0 build VERSION RELEASE_DIR | prepare VERSION CHANNEL RELEASE_DIR BASE_URL PUBLISHED_UTC SOAK_REPORT | upload VERSION CHANNEL RELEASE_DIR" >&2; exit 2; }
[[ $# -ge 1 ]] || usage
action=$1; shift
case "$action" in
  build)
    [[ $# == 2 ]] || usage
    version=$1; dir=$2
    [[ $version =~ ^(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)$ && $dir == /* ]] || usage
    PS_PKG_VERSION=$version PS_RELEASE_ROOT=$dir PS_PKG_ISAS='armv7 aarch64 mipsel x86_64' PS_PKG_TIERS='ultra-eco eco balanced pro full full-custom' bash "$root/scripts/package-releases.sh"
    ;;
  prepare)
    [[ $# == 6 ]] || usage
    version=$1; channel=$2; dir=$3; base=$4; published=$5; report=$6
    [[ $version =~ ^(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)$ && $dir == /* && -f $report ]] || usage
    case $channel in stable|beta|nightly) ;; *) usage ;; esac
    [[ $base == https://* ]] || usage
    python3 "$root/scripts/check-source-policy.py" --public-text "$report"
    python3 "$root/scripts/generate-release-manifest.py" --release-root "$dir" --channel "$channel" --output "$dir/$channel.json" --published-utc "$published" --release-notes-url "$base/tag/v$version" --installer-url "$base/download/v$version/get-picoscreen.sh" --asset-base-url "$base/download/v$version" --sha256sums-url "$base/download/v$version/SHA256SUMS"
    python3 -c 'import json,sys; assert json.load(open(sys.argv[1]))["version"] == sys.argv[2], "version mismatch"' "$dir/$channel.json" "$version"
    cp "$root/packaging/get-picoscreen.sh" "$dir/get-picoscreen.sh"
    python3 "$root/scripts/generate-sbom.py" --version "$version" --output "$dir/sbom.json"
    { sed -n '/^## Latest verified build/,/^## /p' "$root/docs/BENCHMARKS.md" | sed '$d'; printf '\n## Supplied sanitized two-device soak report\n\n'; cat "$report"; } > "$dir/release-notes.md"
    echo "Prepared $dir/$channel.json; the supplied report must already be sanitized. Inspect release-notes.md before upload."
    ;;
  upload)
    [[ $# == 3 ]] || usage
    version=$1; channel=$2; dir=$3
    [[ $version =~ ^(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)$ && $dir == /* && -f $dir/$channel.json && -f $dir/release-notes.md ]] || usage
    case $channel in stable|beta|nightly) ;; *) usage ;; esac
    python3 "$root/scripts/check-source-policy.py" --public-text "$dir/release-notes.md"
    extra=()
    expected_prerelease=false
    if [[ $version == 0.0.* ]]; then
      extra=(--prerelease)
      expected_prerelease=true
    fi
    python3 -c 'import json,sys; d=json.load(open(sys.argv[1])); assert d["version"] == sys.argv[2] and d["channel"] == sys.argv[3]' "$dir/$channel.json" "$version" "$channel"
    (cd "$dir" && sha256sum -c SHA256SUMS >/dev/null)
    python3 "$root/scripts/generate-sbom.py" --version "$version" | cmp - "$dir/sbom.json" || { echo 'SBOM mismatch' >&2; exit 1; }
    # Rebuild the manifest from the current archive bytes; do not trust a stale preparation.
    python3 - "$root" "$dir" "$channel" <<'PY'
import json, pathlib, subprocess, sys, tempfile
root, directory, channel = sys.argv[1:]
path = pathlib.Path(directory) / (channel + '.json')
prepared = json.loads(path.read_text())
sample = prepared['artifacts']['armv7']['balanced']['tar_url']
base = sample.rsplit('/', 1)[0]
with tempfile.TemporaryDirectory() as temp:
    output = pathlib.Path(temp) / 'manifest.json'
    subprocess.run(['python3', str(pathlib.Path(root) / 'scripts/generate-release-manifest.py'),
                    '--release-root', directory, '--channel', channel, '--output', str(output),
                    '--published-utc', prepared['published_utc'],
                    '--release-notes-url', prepared['release_notes_url'],
                    '--installer-url', prepared['installer_url'], '--asset-base-url', base,
                    '--sha256sums-url', prepared['sha256sums_url']], check=True)
    if json.loads(output.read_text()) != prepared:
        raise SystemExit('prepared manifest differs from current artifacts')
PY
    commit=$(python3 -c 'import json,sys; print(json.load(open(sys.argv[1]))["commit"])' "$dir/$channel.json")
    repo=$(gh repo view --json nameWithOwner --jq .nameWithOwner)
    python3 - "$dir/$channel.json" "$repo" "$version" <<'PY'
import json, sys
doc = json.load(open(sys.argv[1])); base = f'https://github.com/{sys.argv[2]}/releases'
expected = {'release_notes_url': f'{base}/tag/v{sys.argv[3]}',
            'installer_url': f'{base}/download/v{sys.argv[3]}/get-picoscreen.sh',
            'sha256sums_url': f'{base}/download/v{sys.argv[3]}/SHA256SUMS'}
if any(doc[k] != v for k, v in expected.items()): raise SystemExit('manifest URLs do not match target repository')
for tiers in doc['artifacts'].values():
    for artifact in tiers.values():
        for key in ('tar_url', 'zip_url'):
            if not artifact[key].startswith(f'{base}/download/v{sys.argv[3]}/'):
                raise SystemExit('artifact URL does not match target repository')
PY
    remote_commit=$(gh api "repos/{owner}/{repo}/commits/v$version" --jq .sha)
    [[ $remote_commit == "$commit" ]] || { echo 'Remote tag does not match manifest commit' >&2; exit 1; }
    echo 'Local upload creates a GitHub Release only; it does not update Pages channels.' >&2
    shopt -s nullglob
    files=("$dir"/*.tar.gz "$dir"/*.zip)
    [[ ${#files[@]} == 48 ]] || { echo 'Expected 48 archives' >&2; exit 1; }
    for required in "$dir/SHA256SUMS" "$dir/get-picoscreen.sh" "$dir/$channel.json" "$dir/sbom.json"; do
      [[ -f $required && ! -L $required ]] || { echo "Missing required release asset: $required" >&2; exit 1; }
    done
    work=$(mktemp -d)
    trap 'rm -rf -- "$work"' EXIT
    gh api --paginate "repos/$repo/releases?per_page=100" --slurp >"$work/releases.json"
    python3 - "$work/releases.json" "$version" >"$work/stale-drafts" <<'PY'
import json, sys
pages = json.load(open(sys.argv[1]))
tag = "v" + sys.argv[2]
matches = [r for page in pages for r in page if r.get("tag_name") == tag]
if any(not r.get("draft") for r in matches):
    raise SystemExit("Release already exists")
for release in matches:
    print(release["id"])
PY
    while read -r id; do
      [[ -z $id ]] || gh api --method DELETE "repos/$repo/releases/$id" >/dev/null
    done <"$work/stale-drafts"
    published=0
    cleanup() {
      rc=$?
      trap - EXIT
      if [[ $published != 1 ]]; then
        gh api --paginate "repos/$repo/releases?per_page=100" --slurp >"$work/cleanup.json" 2>/dev/null || true
        if [[ -s $work/cleanup.json ]]; then
          ids=$(python3 -c 'import json,sys; pages=json.load(open(sys.argv[1])); tag="v"+sys.argv[2]; [print(r["id"]) for page in pages for r in page if r.get("tag_name")==tag and r.get("draft")]' "$work/cleanup.json" "$version" 2>/dev/null || true)
          for id in $ids; do
            [[ -z $id ]] || gh api --method DELETE "repos/$repo/releases/$id" >/dev/null 2>&1 || true
          done
        fi
      fi
      rm -rf -- "$work"
      exit "$rc"
    }
    trap cleanup EXIT
    # Create a draft first, verify every uploaded asset, then publish.
    gh release create "v$version" --verify-tag --draft --title "v$version" --notes-file "$dir/release-notes.md" "${extra[@]}" "${files[@]}" "$dir/SHA256SUMS" "$dir/get-picoscreen.sh" "$dir/$channel.json" "$dir/sbom.json"
    gh api --paginate "repos/$repo/releases?per_page=100" --slurp >"$work/created-releases.json"
    python3 - "$work/created-releases.json" "$work/created-release.json" "$version" "$expected_prerelease" <<'PY'
import json, sys
pages = json.load(open(sys.argv[1]))
tag = "v" + sys.argv[3]
expected_pre = sys.argv[4] == "true"
matches = [r for page in pages for r in page if r.get("tag_name") == tag and r.get("draft") is True]
if len(matches) != 1 or bool(matches[0].get("prerelease")) != expected_pre:
    raise SystemExit("expected one draft release with version-based prerelease status")
with open(sys.argv[2], "w") as out:
    json.dump(matches[0], out)
PY
    mkdir "$work/remote-assets"
    python3 - "$dir" "$work/created-release.json" "$work/remote-assets" "$channel" <<'PY'
import hashlib, json, pathlib, subprocess, sys
local = pathlib.Path(sys.argv[1])
release = json.load(open(sys.argv[2]))
remote = pathlib.Path(sys.argv[3])
channel = sys.argv[4]
expected = ({p.name for p in local.glob("*.tar.gz")} | {p.name for p in local.glob("*.zip")} |
            {"SHA256SUMS", "get-picoscreen.sh", channel + ".json", "sbom.json"})
assets = release.get("assets", [])
names = [a.get("name") for a in assets]
if release.get("draft") is not True or len(names) != len(set(names)) or set(names) != expected:
    raise SystemExit("draft asset list mismatch")
if not all(a.get("state") == "uploaded" and
           isinstance(a.get("size"), int) and
           a["size"] == (local / a["name"]).stat().st_size for a in assets):
    raise SystemExit("draft asset upload is incomplete")
for asset in assets:
    with (remote / asset["name"]).open("wb") as out:
        subprocess.run(["gh", "api", "-H", "Accept: application/octet-stream", asset["url"]],
                       stdout=out, check=True)
digest = lambda p: hashlib.file_digest(p.open("rb"), "sha256").hexdigest()
if any(digest(local / a["name"]) != digest(remote / a["name"]) for a in assets):
    raise SystemExit("uploaded asset checksum mismatch")
PY
    gh release edit "v$version" --draft=false
    published=1
    ;;
  *) usage ;;
esac
