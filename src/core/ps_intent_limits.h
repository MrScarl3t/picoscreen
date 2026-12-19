/*
 * Purpose: Defines numeric safety bounds and fixed capacities for command intents.
 * Ownership: Compile-time constants; no runtime state is owned.
 * Threading: Immutable constants are safe to use from any thread.
 * Lifetime: No allocation; limits remain constant throughout a build.
 * Related: core/ps_intent.h, core/ps_intent_validate.c.
 */
#ifndef PS_INTENT_LIMITS_H
#define PS_INTENT_LIMITS_H

#define PS_INTENT_MIN_EXTRUDE_C 170.0f
#define PS_INTENT_MAX_TOOLHEAD_C 300.0f
#define PS_INTENT_MAX_BED_C 120.0f
#define PS_INTENT_MAX_CHAMBER_C 70.0f
#define PS_INTENT_MIN_FEEDRATE 1u
#define PS_INTENT_MAX_FEEDRATE 15000u
#define PS_INTENT_MAX_JOG_MM 100.0f
#define PS_INTENT_MAX_EXTRUDE_MM 100.0f
#define PS_INTENT_MIN_EXTRUDE_SPEED 0.1f
#define PS_INTENT_MAX_EXTRUDE_SPEED 3000.0f
#define PS_INTENT_MAX_PERCENT 200u
#define PS_INTENT_MAX_ZOFFSET_MM 5.0f
#define PS_INTENT_MAX_LEVEL_INDEX 2u
#define PS_INTENT_MAX_PRESET 3u
#define PS_INTENT_MAX_SPOOL_ID 0x7FFFFFFFu
#define PS_INTENT_PATH_MAX 128
#define PS_INTENT_MAX_TUNE_JOBS 4
#define PS_GCODE_MAX 96

#endif /* PS_INTENT_LIMITS_H */
