/* Purpose: Shared test module entry points. */
/* Ownership: Test callers own fixture and assertion state. */
/* Threading: Single test process thread unless a mock starts a worker. */
/* Lifetime: No state retained by these declarations. */
/* Related: tests/test_ws_cmd.c. */
#ifndef TEST_WS_CMD_INTERNAL_H
#define TEST_WS_CMD_INTERNAL_H

void test_command_result_variants(void);
void test_command_backpressure(void);
void test_blocked_pong_deadlines(void);
#endif
