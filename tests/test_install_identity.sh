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
printf 'install identity checks passed\n'
