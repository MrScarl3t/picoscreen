#!/bin/sh
# Offline install/upgrade/rollback identity and configuration checks.
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
tmp=$(mktemp -d "${TMPDIR:-/tmp}/picoscreen-identity.XXXXXX")
trap 'rm -rf "$tmp"' EXIT HUP INT TERM
make_bundle() {
    dir=$tmp/$1
    mkdir -p "$dir/config"
    cp "$root/packaging/install.sh" "$dir/install.sh"
    mkdir -p "$dir/bin"
    cp "$root/packaging/picoscreen-launch" "$dir/bin/picoscreen-launch"
    printf '%s\n' "$1" > "$dir/picoscreen"
    printf 'original configuration\n' > "$dir/config/picoscreen.cfg.example"
    printf 'layout\n' > "$dir/config/layout.toml"
    {
        printf 'version=%s\n' "$1"
        printf 'binary_sha256=%s\n' "$(sha256sum "$dir/picoscreen" | cut -d ' ' -f 1)"
        printf 'config_sha256=%s\n' "$(sha256sum "$dir/config/picoscreen.cfg.example" | cut -d ' ' -f 1)"
        printf 'layout_sha256=%s\n' "$(sha256sum "$dir/config/layout.toml" | cut -d ' ' -f 1)"
    } > "$dir/BUILD-INFO"
}
make_bundle 1.0.0
make_bundle 1.1.0
prefix=$tmp/install
sh "$tmp/1.0.0/install.sh" --prefix "$prefix" --yes >/dev/null
cmp "$tmp/1.0.0/BUILD-INFO" "$prefix/bin/BUILD-INFO"
printf 'user configuration\n' > "$prefix/etc/picoscreen/picoscreen.cfg"
sh "$tmp/1.1.0/install.sh" --prefix "$prefix" --upgrade --yes >/dev/null
cmp "$tmp/1.1.0/BUILD-INFO" "$prefix/bin/BUILD-INFO"
grep -qx 'user configuration' "$prefix/etc/picoscreen/picoscreen.cfg"
sh "$tmp/1.1.0/install.sh" --prefix "$prefix" --rollback --yes >/dev/null
cmp "$tmp/1.0.0/BUILD-INFO" "$prefix/bin/BUILD-INFO"
grep -qx 'user configuration' "$prefix/etc/picoscreen/picoscreen.cfg"
rm "$prefix/bin/BUILD-INFO"
sh "$tmp/1.1.0/install.sh" --prefix "$prefix" --upgrade --yes >/dev/null
sh "$tmp/1.1.0/install.sh" --prefix "$prefix" --rollback --yes >/dev/null
test ! -e "$prefix/bin/BUILD-INFO"
sh "$tmp/1.1.0/install.sh" --prefix "$prefix" --upgrade --yes >/dev/null
cp "$tmp/1.1.0/BUILD-INFO" "$prefix/bin/BUILD-INFO.bak"
sh "$tmp/1.1.0/install.sh" --prefix "$prefix" --rollback --yes >/dev/null
test ! -e "$prefix/bin/BUILD-INFO"
cmp "$tmp/1.0.0/picoscreen" "$prefix/bin/picoscreen"

# Fail one promotion before the real mv sees it. Recovery moves use a
# different source name, so they still exercise the filesystem normally.
real_mv=$(command -v mv)
mkdir "$tmp/bin"
cat > "$tmp/bin/mv" <<'EOF'
#!/bin/sh
case ${2##*/} in
    "$FAIL_MOVE"*) printf 'injected move failure: %s\n' "$2" >&2; exit 1 ;;
esac
exec "$REAL_MV" "$@"
EOF
chmod +x "$tmp/bin/mv"

fail_move() {
    failure=$1
    shift
    if PATH="$tmp/bin:$PATH" REAL_MV="$real_mv" FAIL_MOVE="$failure" \
        sh "$@" > "$tmp/result" 2>&1; then
        printf 'unexpected success during move failure: %s\n' "$failure" >&2
        exit 1
    fi
    grep -q 'injected move failure' "$tmp/result"
    test ! -e "$prefix/bin/.picoscreen-install.lock"
}

prefix=$tmp/fresh
for failure in picoscreen.new. BUILD-INFO.new.; do
    fail_move "$failure" "$tmp/1.0.0/install.sh" --prefix "$prefix" --yes
    test ! -e "$prefix/bin/picoscreen"
    test ! -e "$prefix/bin/BUILD-INFO"
done
mkdir "$tmp/identity-directory"
ln -s "$tmp/identity-directory" "$prefix/bin/BUILD-INFO"
if sh "$tmp/1.0.0/install.sh" --prefix "$prefix" --yes > "$tmp/result" 2>&1; then
    printf 'unexpected success replacing a directory symlink\n' >&2
    exit 1
fi
grep -q 'cannot replace directory' "$tmp/result"
test -L "$prefix/bin/BUILD-INFO"
test ! -e "$prefix/bin/picoscreen"
rm "$prefix/bin/BUILD-INFO"
rmdir "$tmp/identity-directory"
sh "$tmp/1.0.0/install.sh" --prefix "$prefix" --yes >/dev/null
cmp "$tmp/1.0.0/BUILD-INFO" "$prefix/bin/BUILD-INFO"

make_bundle 1.2.0
cfg=$prefix/etc/picoscreen/picoscreen.cfg
printf 'saved configuration\n' > "$cfg"
sh "$tmp/1.1.0/install.sh" --prefix "$prefix" --upgrade --yes >/dev/null
printf 'active configuration\n' > "$cfg"
cp "$prefix/bin/picoscreen.bak.sha256" "$tmp/saved.sha256"

check_active_and_backup() {
    cmp "$tmp/1.1.0/picoscreen" "$prefix/bin/picoscreen"
    cmp "$tmp/1.1.0/BUILD-INFO" "$prefix/bin/BUILD-INFO"
    grep -qx 'active configuration' "$cfg"
    cmp "$tmp/1.0.0/picoscreen" "$prefix/bin/picoscreen.bak"
    cmp "$tmp/1.0.0/BUILD-INFO" "$prefix/bin/BUILD-INFO.bak"
    cmp "$tmp/saved.sha256" "$prefix/bin/picoscreen.bak.sha256"
    grep -qx 'saved configuration' "$cfg.bak"
}

for failure in picoscreen.bak.sha256. picoscreen.new. BUILD-INFO.new.; do
    fail_move "$failure" "$tmp/1.2.0/install.sh" --prefix "$prefix" --upgrade --yes
    check_active_and_backup
done

guard=$prefix/bin/picoscreen-self-update.sh
cp "$root/packaging/get-picoscreen.sh" "$root/packaging/picoscreen-self-update.sh" "$tmp/1.2.0/"
cat > "$guard" <<'EOF'
#!/bin/sh
printf '%s\n' "$1" >> "$2/guard-calls"
test "$1" = --guard-service
EOF
binary_sha=$(sha256sum "$prefix/bin/picoscreen" | cut -d ' ' -f 1)
info_sha=$(sha256sum "$prefix/bin/BUILD-INFO" | cut -d ' ' -f 1)
for failure in picoscreen.new. BUILD-INFO.new.; do
    : > "$prefix/guard-calls"
    fail_move "$failure" "$tmp/1.2.0/install.sh" --prefix "$prefix" --upgrade --yes \
        --expect-installed "$binary_sha" "$info_sha" \
        --guarded-update "$guard" - 7125 0 stable armv7 full 1.2.0 unused unused
    printf '%s\n' --guard-service --guard-service > "$tmp/expected-guard-calls"
    cmp "$tmp/expected-guard-calls" "$prefix/guard-calls"
    check_active_and_backup
done

for failure in picoscreen.restore. BUILD-INFO.restore. picoscreen.cfg.restore.; do
    fail_move "$failure" "$tmp/1.1.0/install.sh" --prefix "$prefix" --rollback --yes
    check_active_and_backup
done
sh "$tmp/1.1.0/install.sh" --prefix "$prefix" --rollback --yes >/dev/null
cmp "$tmp/1.0.0/picoscreen" "$prefix/bin/picoscreen"
cmp "$tmp/1.0.0/BUILD-INFO" "$prefix/bin/BUILD-INFO"
grep -qx 'saved configuration' "$cfg"
test ! -e "$prefix/bin/picoscreen.bak"
test ! -e "$prefix/bin/BUILD-INFO.bak"
test ! -e "$prefix/bin/picoscreen.bak.sha256"
test ! -e "$cfg.bak"

prefix=$tmp/hidden
sh "$tmp/1.0.0/install.sh" --prefix "$prefix" --yes >/dev/null
visible_cfg=$prefix/etc/picoscreen/picoscreen.cfg
cfg=$prefix/var/.picoscreen.cfg
printf 'saved OEM configuration\n' > "$visible_cfg"
fail_move BUILD-INFO.new. "$tmp/1.1.0/install.sh" --prefix "$prefix" --upgrade --oem-hide-cfg --yes
grep -qx 'saved OEM configuration' "$visible_cfg"
test ! -e "$cfg"
sh "$tmp/1.1.0/install.sh" --prefix "$prefix" --upgrade --oem-hide-cfg --yes >/dev/null
test ! -e "$visible_cfg"
grep -qx 'saved OEM configuration' "$cfg"
printf 'active OEM configuration\n' > "$cfg"
fail_move picoscreen.cfg.restore. "$tmp/1.1.0/install.sh" --prefix "$prefix" --rollback --oem-hide-cfg --yes
cmp "$tmp/1.1.0/BUILD-INFO" "$prefix/bin/BUILD-INFO"
grep -qx 'active OEM configuration' "$cfg"
grep -qx 'saved OEM configuration' "$cfg.bak"
sh "$tmp/1.1.0/install.sh" --prefix "$prefix" --rollback --oem-hide-cfg --yes >/dev/null
cmp "$tmp/1.0.0/BUILD-INFO" "$prefix/bin/BUILD-INFO"
grep -qx 'saved OEM configuration' "$cfg"
test ! -e "$cfg.bak"
printf 'install identity checks passed\n'
