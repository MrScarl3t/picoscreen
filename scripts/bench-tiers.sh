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
    printf '%s\n' "$@" | sort -n | sed -n "$((( $# + 1 ) / 2))p"
}

field() {
    printf '%s\n' "$1" | tr ' ' '\n' | sed -n "s/^$2=//p"
}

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
    for _ in $(seq 1 "$RUNS"); do
        line=$("$dir/picoscreen" --headless-bench "$RUN_SECONDS" --size "$SIZE" | grep '^bench ')
        rss+=("$(field "$line" rss_kib)")
        hwm+=("$(field "$line" hwm_kib)")
        pss+=("$(field "$line" pss_kib)")
        dirty+=("$(field "$line" private_dirty_kib)")
        cpu+=("$(field "$line" cpu_pct_x10)")
        frames+=("$(field "$line" frames)")
    done
    case "$tier" in
    ultra-eco) budget=3584 ;;
    eco) budget=5120 ;;
    balanced) budget=10239 ;;
    *) budget=0 ;;
    esac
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
