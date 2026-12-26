/* Purpose: m3_motion Material 3 foundation API.
 * Ownership: Caller owns values and LVGL parent objects.
 * Threading: LVGL operations run on the display thread.
 * Lifetime: Value types need no release. Objects follow parent lifetime.
 * Related: m3_core.h and the corresponding foundation implementation.
 */
#ifndef M3_MOTION_H
#define M3_MOTION_H
#include <lvgl/lvgl.h>
typedef enum { M3_EXPRESSIVE, M3_STANDARD, M3_REDUCED } m3_motion_t;
typedef enum {
    M3_FAST_SPATIAL,
    M3_DEFAULT_SPATIAL,
    M3_SLOW_SPATIAL,
    M3_FAST_EFFECTS,
    M3_DEFAULT_EFFECTS,
    M3_SLOW_EFFECTS
} m3_motion_token_t;
typedef struct {
    float position, velocity, target, stiffness, damping;
} m3_spring_t;
/* Globally suspend spring integration and ripple progress (default false).
 * While suspended, m3_spring_step() leaves state unchanged and reports whether
 * motion is still pending; m3_ripple_tick() leaves ripples unchanged and
 * reports whether they remain active. Resuming continues from the same state
 * without integrating suspended time. */
void m3_motion_set_suspended(bool suspended);
bool m3_motion_is_suspended(void);
/* Pause-adjusted clock for ripple timestamps; equals tick when never suspended. */
uint32_t m3_motion_clock(uint32_t tick);
void m3_spring_target(m3_spring_t *spring, float target, m3_motion_t mode, m3_motion_token_t token);
bool m3_spring_step(m3_spring_t *spring, float seconds);
#endif
