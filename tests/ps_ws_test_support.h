/*
 * Purpose: Shares loopback session fixtures and helpers across WebSocket tests.
 * Ownership: Each test process owns one static fixture set.
 * Threading: Single test thread; fixture initialization occurs before tests.
 * Lifetime: Static buffers valid for the test process lifetime.
 * Related: tests/test_ws.c, tests/test_ws_cmd.c, tests/ps_ws_mock.h.
 */
#ifndef PS_WS_TEST_SUPPORT_H
#define PS_WS_TEST_SUPPORT_H

#include <stdbool.h>
#include <string.h>
#include <time.h>

#include "core/ps_time.h"
#include "net/ps_session.h"
#include "ps_test_util.h"
#include "ps_ws_mock.h"

void sleep_us(long microseconds);
void load_fixtures(void);
ps_ws_mock_config base_config(void);
void session_setup(ps_session *session, const ps_ws_mock *mock);
bool wait_live(ps_session *session, int timeout_ms);

#endif /* PS_WS_TEST_SUPPORT_H */
