#!/usr/bin/env bash
# Purpose: Fails when tier-gated source objects are registered in the wrong tier.
# Ownership: Read-only check of the CMake build graph; no writes.
# Threading: One-shot test process.
# Lifetime: Reads build.ninja for one configured build directory.
# Related: CMakeLists.txt, tests/test_tiers.c, docs/PLAN.md.
set -euo pipefail

build_dir=${1:?build directory required}
tier=${2:?tier id required}
graph="$build_dir/build.ninja"

if [[ ! -f "$graph" ]]; then
    echo "tier-strip: missing $graph" >&2
    exit 1
fi

has() { grep -q "$1" "$graph"; }

status=0
check_absent() {
    if has "$1"; then
        echo "tier-strip: tier $tier unexpectedly compiles $2" >&2
        status=1
    fi
}
check_present() {
    if ! has "$1"; then
        echo "tier-strip: tier $tier is missing $2" >&2
        status=1
    fi
}

check_group() {
    local mode=$1 name=$2
    local core=$3 net=$4 ui=$5 app=$6
    if [[ $mode == present ]]; then
        check_present "$core" "$name core"
        check_present "$net" "$name net"
        [[ -n $ui ]] && check_present "$ui" "$name ui"
        [[ -n $app ]] && check_present "$app" "$name app"
    else
        check_absent "$core" "$name core"
        check_absent "$net" "$name net"
        [[ -n $ui ]] && check_absent "$ui" "$name ui"
        [[ -n $app ]] && check_absent "$app" "$name app"
    fi
}

spools_core='ps_core.dir/src/core/ps_spools.c.o'
spools_net='ps_net.dir/src/net/ps_spools_net.c.o'
spools_ui='ps_ui.dir/src/ui/screens/ps_spools.c.o'
spools_app='ps_app.dir/src/app/ps_app_spools.c.o'
updates_core='ps_core.dir/src/core/ps_updates.c.o'
updates_net='ps_net.dir/src/net/ps_updates_net.c.o'
updates_app='ps_app.dir/src/app/ps_app_updates.c.o'
diag_core='ps_core.dir/src/core/ps_diag.c.o'

if ((tier <= 2)); then
    check_group absent spools "$spools_core" "$spools_net" "$spools_ui" "$spools_app"
    check_group absent updates "$updates_core" "$updates_net" '' "$updates_app"
    check_absent "$diag_core" 'diagnostics core'
elif ((tier == 3)); then
    check_group present spools "$spools_core" "$spools_net" "$spools_ui" "$spools_app"
    check_group absent updates "$updates_core" "$updates_net" '' "$updates_app"
    check_absent "$diag_core" 'diagnostics core'
elif ((tier == 4)); then
    check_group present spools "$spools_core" "$spools_net" "$spools_ui" "$spools_app"
    check_group present updates "$updates_core" "$updates_net" '' "$updates_app"
    check_absent "$diag_core" 'diagnostics core'
else
    check_group present spools "$spools_core" "$spools_net" "$spools_ui" "$spools_app"
    check_group present updates "$updates_core" "$updates_net" '' "$updates_app"
    check_present "$diag_core" 'diagnostics core'
fi

exit "$status"
