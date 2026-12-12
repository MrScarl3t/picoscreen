/*
 * Purpose: Validates immutable printer snapshots and enforces 2 s freshness.
 * Ownership: Callers own snapshots; helpers never allocate or retain pointers.
 * Threading: Pure value functions; safe to call concurrently on separate values.
 * Lifetime: No state beyond the passed snapshot.
 * Related: core/ps_types.h, net/ps_moonraker.c.
 */
#ifndef PS_SNAPSHOT_H
#define PS_SNAPSHOT_H

#include <stdbool.h>
#include <stdint.h>

#include "core/ps_types.h"

#define PS_SNAPSHOT_FRESH_MS 2000

void ps_snapshot_init(ps_snapshot *snapshot);
void ps_snapshot_touch(ps_snapshot *snapshot, int64_t now_monotonic_ms);
bool ps_snapshot_is_fresh(const ps_snapshot *snapshot, int64_t now_monotonic_ms);
bool ps_snapshot_validate(const ps_snapshot *snapshot, char *why, size_t why_cap);

#endif
