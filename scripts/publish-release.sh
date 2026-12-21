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
    if [[ $version == 0.0.* ]]; then
      extra=(--prerelease)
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
    # Never overwrite an existing release or tag through this command.
    if gh release view "v$version" >/dev/null 2>&1; then echo 'Release already exists' >&2; exit 1; fi
    shopt -s nullglob
    files=("$dir"/*.tar.gz "$dir"/*.zip)
    [[ ${#files[@]} == 48 ]] || { echo 'Expected 48 archives' >&2; exit 1; }
    gh release create "v$version" --verify-tag --title "v$version" --notes-file "$dir/release-notes.md" "${extra[@]}" "${files[@]}" "$dir/SHA256SUMS" "$dir/get-picoscreen.sh" "$dir/$channel.json" "$dir/sbom.json"
    ;;
  *) usage ;;
esac
