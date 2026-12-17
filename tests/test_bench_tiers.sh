#!/usr/bin/env bash
# Exercises the benchmark gate with deterministic RSS samples and no cross-build.
set -euo pipefail

root=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
tmp=$(mktemp -d)
trap 'rm -rf -- "$tmp"' EXIT
export PS_BENCH_BUILD_ROOT="$tmp" PS_BENCH_RUNS=1 PATH="$tmp:$PATH"

printf '#!/bin/sh\nexit 0\n' > "$tmp/cmake"
chmod +x "$tmp/cmake"
for tier in ultra-eco eco balanced pro full; do
    dir="$tmp/bench-$tier"
    mkdir "$dir"
    touch "$dir/build.ninja"
    cat > "$dir/picoscreen" <<'STUB'
#!/bin/sh
rss=1800
budget=0
case "$0" in
    */bench-ultra-eco/*) budget=3584 ;;
    */bench-eco/*) budget=5120 ;;
    */bench-balanced/*) rss=$BALANCED_RSS; budget=$BALANCED_BUDGET ;;
esac
echo "bench rss_kib=$rss budget_kib=$budget hwm_kib=NA pss_kib=NA private_dirty_kib=NA cpu_pct_x10=0 frames=1"
STUB
    chmod +x "$dir/picoscreen"
done

export BALANCED_BUDGET=10239
BALANCED_RSS=10239 bash "$root/scripts/bench-tiers.sh" > "$tmp/pass"
grep -Fx 'balanced 10239 NA NA NA 0 1 10239 pass' "$tmp/pass"

status=0
BALANCED_RSS=10240 bash "$root/scripts/bench-tiers.sh" > "$tmp/fail" || status=$?
[[ "$status" == 1 ]]
grep -Fx 'balanced 10240 NA NA NA 0 1 10239 fail' "$tmp/fail"

status=0
BALANCED_RSS=10239 BALANCED_BUDGET= bash "$root/scripts/bench-tiers.sh" > "$tmp/invalid" 2>&1 || status=$?
[[ "$status" == 1 ]]
grep -Fx "balanced: invalid or inconsistent budget_kib ''" "$tmp/invalid"
