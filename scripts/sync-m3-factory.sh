#!/bin/sh
set -eu

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
DEST="$ROOT/third_party/m3_factory"
LOCK_FILE="$ROOT/third_party/m3_factory.sha256"
SOURCE="$ROOT/../m3_factory"
REF=""
DRY_RUN=0

usage() {
    cat <<'EOF'
Usage: sync-m3-factory.sh [--ref <tag|sha>] [--source <path>] [--dry-run]
  --ref <tag|sha>   Upstream ref to export (default: latest v*_* tag in --source)
  --source <path>   Path to m3_factory git repo (default: ../m3_factory)
  --dry-run         Show what would be exported without modifying files
EOF
}

while [ $# -gt 0 ]; do
    case "$1" in
        --ref)
            [ $# -ge 2 ] || { echo "error: --ref requires a tag or commit" >&2; exit 2; }
            REF="$2"
            shift 2
            ;;
        --source)
            [ $# -ge 2 ] || { echo "error: --source requires a path" >&2; exit 2; }
            SOURCE="$2"
            shift 2
            ;;
        --dry-run)
            DRY_RUN=1
            shift
            ;;
        -h|--help)
            usage
            exit 0
            ;;
        *)
            echo "error: unknown option: $1" >&2
            usage >&2
            exit 2
            ;;
    esac
done

[ -d "$SOURCE/.git" ] || [ -f "$SOURCE/.git" ] || {
    echo "error: source is not a git repository: $SOURCE" >&2
    exit 1
}

if [ -z "$REF" ]; then
    REF=$(git -C "$SOURCE" tag -l 'v*_*' | sort -V | tail -n 1 || true)
    if [ -z "$REF" ]; then
        echo "error: no v*_* tag found in $SOURCE (pass --ref <tag|sha>)" >&2
        exit 1
    fi
fi

COMMIT=$(git -C "$SOURCE" rev-parse --short "$REF^{commit}")
BRANCH=$(git -C "$SOURCE" rev-parse --abbrev-ref HEAD 2>/dev/null || printf '%s' "detached")

# Subset matching the vendored layout in picoscreen/third_party/m3_factory/
SUBSET="CMakeLists.txt LICENSE NOTICE core docs templates"

echo "source: $SOURCE"
echo "ref:    $REF ($COMMIT)"
echo "subset: $SUBSET"

if [ "$DRY_RUN" -eq 1 ]; then
    # shellcheck disable=SC2086
    git -C "$SOURCE" ls-tree -r --name-only "$REF" -- $SUBSET | sort
    echo "[dry-run] no files modified"
    exit 0
fi

TMP_DIR=$(mktemp -d)
trap 'rm -rf "$TMP_DIR"' EXIT

# shellcheck disable=SC2086
git -C "$SOURCE" archive --format=tar "$REF" -- $SUBSET | tar -xf - -C "$TMP_DIR"

rm -rf "$DEST"
mkdir -p "$DEST"
cp -R "$TMP_DIR"/. "$DEST"/

# Preserve header metadata layout and update Branch/Tag/Commit lines.
cat > "$LOCK_FILE" <<EOF
# m3_factory vendored snapshot lockfile (read-only; do not edit directly)
# Upstream repo: m3_factory
# Branch: $BRANCH
# Tag: $REF
# Commit: $COMMIT
# Zero local patches (clean upstream re-vendor).
#
# Re-vendor only: python3 scripts/check-source-policy.py --update-m3-lock
EOF

python3 "$ROOT/scripts/check-source-policy.py" --update-m3-lock
python3 "$ROOT/scripts/check-source-policy.py"

echo "=== git diff --stat ==="
git -C "$ROOT" diff --stat -- third_party/m3_factory third_party/m3_factory.sha256 || true
echo ""
echo "Reminder: build and ctest all 3 tiers before committing:"
echo "  - ultra-eco (/tmp/ps-build-ultra-eco)"
echo "  - balanced  (/tmp/ps-build-balanced)"
echo "  - full      (\$HOME/.cache/picoscreen-build/full)"
