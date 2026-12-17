#!/usr/bin/env bash
# Builds each tier as a static x86_64-musl binary and records median RSS/CPU.
set -euo pipefail

ROOT=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
BUILD_ROOT=${PS_BENCH_BUILD_ROOT:-$HOME/.cache/picoscreen-build}
SIZE=${PS_BENCH_SIZE:-800x480}
RUN_SECONDS=${PS_BENCH_SECONDS:-5}
RUNS=${PS_BENCH_RUNS:-3}
TIERS=(ultra-eco eco balanced pro full)
TOOLCHAIN="$ROOT/cmake/toolchains/x86_64-musl.cmake"

median() {
    local sample
    for sample in "$@"; do
        if [[ "$sample" == NA ]]; then
            echo NA
            return
        fi
    done
    printf '%s\n' "$@" | sort -n | sed -n "$((( $# + 1 ) / 2))p"
}

field() {
    printf '%s\n' "$1" | tr ' ' '\n' | sed -n "s/^$2=//p"
}

[[ "$RUNS" =~ ^[1-9][0-9]*$ ]] || { echo "Invalid run count: $RUNS" >&2; exit 1; }
status=0
printf 'tier rss_kib hwm_kib pss_kib private_dirty_kib cpu_pct_x10 frames budget_kib result\n'
for tier in "${TIERS[@]}"; do
    dir="$BUILD_ROOT/bench-$tier"
    if [[ ! -f "$dir/build.ninja" ]]; then
        cmake -S "$ROOT" -B "$dir" -G Ninja -DPS_TIER="$tier" -DPS_BUILD_TESTS=OFF \
            -DCMAKE_TOOLCHAIN_FILE="$TOOLCHAIN" >/dev/null
    fi
    cmake --build "$dir" --target picoscreen --parallel >/dev/null
    rss=()
    hwm=()
    pss=()
    dirty=()
    cpu=()
    frames=()
    budget=
    for _ in $(seq 1 "$RUNS"); do
        line=$("$dir/picoscreen" --headless-bench "$RUN_SECONDS" --size "$SIZE" | grep '^bench ')
        sample_budget=$(field "$line" budget_kib)
        if [[ ! "$sample_budget" =~ ^(0|[1-9][0-9]{0,9})$ ||
              "$sample_budget" -gt 4294967295 ||
              ( -n "$budget" && "$sample_budget" != "$budget" ) ]]; then
            echo "$tier: invalid or inconsistent budget_kib '$sample_budget'" >&2
            exit 1
        fi
        budget=$sample_budget
        for metric in rss_kib hwm_kib pss_kib private_dirty_kib cpu_pct_x10 frames; do
            sample=$(field "$line" "$metric")
            case "$metric:$sample" in
                hwm_kib:NA|pss_kib:NA|private_dirty_kib:NA) ;;
                *)
                    if [[ ! "$sample" =~ ^(0|[1-9][0-9]{0,17})$ ||
                          ( "$metric" == rss_kib && "$sample" == 0 ) ]]; then
                        echo "$tier: invalid $metric sample '$sample'" >&2
                        exit 1
                    fi ;;
            esac
            case "$metric" in
                rss_kib) rss+=("$sample") ;;
                hwm_kib) hwm+=("$sample") ;;
                pss_kib) pss+=("$sample") ;;
                private_dirty_kib) dirty+=("$sample") ;;
                cpu_pct_x10) cpu+=("$sample") ;;
                frames) frames+=("$sample") ;;
            esac
        done
    done
    rss_med=$(median "${rss[@]}")
    result=pass
    if [[ "$budget" -gt 0 && "$rss_med" -gt "$budget" ]]; then
        result=fail
        status=1
    fi
    printf '%s %s %s %s %s %s %s %s %s\n' "$tier" "$rss_med" "$(median "${hwm[@]}")" \
        "$(median "${pss[@]}")" "$(median "${dirty[@]}")" "$(median "${cpu[@]}")" \
        "$(median "${frames[@]}")" "$budget" "$result"
done
exit "$status"
