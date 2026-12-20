/* Purpose: Shared test module entry points. */
/* Ownership: Test callers own fixture and assertion state. */
/* Threading: Single test process thread unless a mock starts a worker. */
/* Lifetime: No state retained by these declarations. */
/* Related: tests/test_ws.c. */
#ifndef TEST_WS_INTERNAL_H
#define TEST_WS_INTERNAL_H

void test_reconnect_and_resubscribe(void);
void test_auto_reconnect_disabled_and_manual(void);
void test_malformed_frames(void);
void test_invalid_json_survives(void);
void test_stale_snapshot(void);
#endif
