#include "m3_motion.h"
#include <math.h>

void m3_spring_target(m3_spring_t *s, float target, m3_motion_t mode, m3_motion_token_t token) {
    static const float stiffness[][3] = {{800, 380, 200}, {1400, 700, 300}, {3800, 1600, 800}};
    static const float damping[][3] = {{0.6F, 0.8F, 0.8F}, {0.9F, 0.9F, 0.9F}, {1, 1, 1}};
    unsigned index = (unsigned)token < 6U ? (unsigned)token : M3_DEFAULT_SPATIAL;
    unsigned family = index >= 3U ? 2U : (unsigned)(mode == M3_STANDARD);
    s->target = target;
    s->stiffness = stiffness[family][index % 3U];
    s->damping = damping[family][index % 3U];
    if (mode == M3_REDUCED) {
        s->position = target;
        s->velocity = 0;
    }
}

bool m3_spring_step(m3_spring_t *s, float seconds) {
    if (seconds <= 0)
        return s->position != s->target || s->velocity != 0;
    float w = sqrtf(s->stiffness);
    float decay = s->damping * w;
    float x = s->position - s->target;
    float y;
    float dy;
    if (s->damping < 1.0F) {
        float wd = sqrtf(s->stiffness - decay * decay);
        float b = (s->velocity + decay * x) / wd;
        float c = cosf(wd * seconds);
        float sn = sinf(wd * seconds);
        y = x * c + b * sn;
        dy = wd * (b * c - x * sn);
    } else {
        float b = s->velocity + decay * x;
        y = x + b * seconds;
        dy = b;
    }
    float e = expf(-decay * seconds);
    s->position = s->target + e * y;
    s->velocity = e * (dy - decay * y);
    if (fabsf(s->position - s->target) >= 0.01F || fabsf(s->velocity) >= 0.05F)
        return true;
    s->position = s->target;
    s->velocity = 0;
    return false;
}
