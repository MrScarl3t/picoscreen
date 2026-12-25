#!/usr/bin/env bash
# Purpose: Fails when tier-gated source objects are registered in the wrong tier.
# Ownership: Read-only check of the CMake build graph; no writes.
# Threading: One-shot test process.
# Lifetime: Reads build.ninja for one configured build directory.
# Related: CMakeLists.txt, tests/test_tiers.c, tests/test_release_workflows.py,
#          docs/PLAN.md.
set -euo pipefail

build_dir=${1:?build directory required}
tier=${2:?tier id required}
graph="$build_dir/build.ninja"

if [[ ! -f "$graph" ]]; then
    echo "tier-strip: missing $graph" >&2
    exit 1
fi

has() { grep -Fq -- "$1" "$graph"; }

status=0
check_absent() {
    if has "$1"; then
        echo "tier-strip: tier $tier unexpectedly compiles $1" >&2
        status=1
    fi
}
check_present() {
    if ! has "$1"; then
        echo "tier-strip: tier $tier is missing $1" >&2
        status=1
    fi
}

gated_core=(
    ps_core.dir/src/core/ps_spools.c.o
    ps_core.dir/src/core/ps_updates.c.o
)
gated_net=(
    ps_net.dir/src/net/ps_spools_net.c.o
    ps_net.dir/src/net/ps_spools_parse.c.o
    ps_net.dir/src/net/ps_updates_net.c.o
    ps_net.dir/src/net/ps_self_update.c.o
)
gated_ui=(
    ps_ui.dir/src/ui/screens/ps_spools.c.o
    ps_ui.dir/src/ui/screens/ps_spools_editor.c.o
    ps_ui.dir/src/ui/screens/ps_spools_editor_layout.c.o
    ps_ui.dir/src/ui/screens/ps_spools_editor_materials.c.o
    ps_ui.dir/src/ui/screens/ps_spools_editor_open.c.o
    ps_ui.dir/src/ui/screens/ps_spools_host.c.o
    ps_ui.dir/src/ui/screens/ps_spools_cards.c.o
    ps_ui.dir/src/ui/screens/ps_spools_item.c.o
    ps_ui.dir/src/ui/screens/ps_spools_pick.c.o
    ps_ui.dir/src/ui/screens/ps_spools_filter.c.o
    ps_ui.dir/src/ui/screens/ps_spools_filter_state.c.o
    ps_ui.dir/src/ui/screens/ps_spools_color_grid.c.o
    ps_ui.dir/src/ui/screens/ps_modal_spool_color.c.o
    ps_ui.dir/src/ui/screens/ps_modal_mmu_path.c.o
    ps_ui.dir/src/ui/screens/ps_spools_dryer.c.o
    ps_ui.dir/src/ui/screens/ps_spools_remaining.c.o
    ps_ui.dir/src/ui/screens/ps_system_updates.c.o
    ps_ui.dir/src/ui/screens/ps_system_updates_pico.c.o
    ps_ui.dir/src/ui/screens/ps_system_updates_rows.c.o
)
gated_app=(
    ps_app.dir/src/app/ps_app_spools.c.o
    ps_app.dir/src/app/ps_app_updates.c.o
    ps_app.dir/src/app/ps_app_updates_check.c.o
    ps_app.dir/src/app/ps_app_self_update.c.o
    ps_app.dir/src/app/ps_app_self_update_manifest.c.o
    ps_app.dir/src/app/ps_app_self_update_identity.c.o
    ps_app.dir/src/app/ps_app_self_update_install.c.o
    ps_app.dir/src/app/ps_app_self_update_launch.c.o
    ps_app.dir/src/app/ps_app_self_update_path.c.o
    ps_app.dir/src/app/ps_app_self_update_flow.c.o
)
gated_objects=("${gated_core[@]}" "${gated_net[@]}" "${gated_ui[@]}" "${gated_app[@]}")
diag_core='ps_core.dir/src/core/ps_diag.c.o'

if ((tier <= 2)); then
    for object in "${gated_objects[@]}"; do
        check_absent "$object"
    done
else
    for object in "${gated_objects[@]}"; do
        check_present "$object"
    done
fi
check_present "$diag_core"

exit "$status"
