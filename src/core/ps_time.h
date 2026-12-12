/*
 * Purpose: Provides a monotonic millisecond clock for deadlines and freshness.
 * Ownership: No state; the caller supplies the output pointer.
 * Threading: clock_gettime is thread-safe and reentrant.
 * Lifetime: Immediate value; no allocation or retained state.
 * Related: core/ps_snapshot.h, net/ps_http.c.
 */
#ifndef PS_TIME_H
#define PS_TIME_H

#include <stdint.h>
#include <time.h>

static inline int64_t ps_now_ms(void) {
    struct timespec now;
    if (clock_gettime(CLOCK_MONOTONIC, &now) != 0) {
        return -1;
    }
    return (int64_t)now.tv_sec * 1000 + (int64_t)(now.tv_nsec / 1000000);
}

#endif
