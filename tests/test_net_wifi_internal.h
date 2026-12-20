/* Purpose: Shared test module entry points. */
/* Ownership: Test callers own fixture and assertion state. */
/* Threading: Single test process thread unless a mock starts a worker. */
/* Lifetime: No state retained by these declarations. */
/* Related: tests/test_net_wifi.c. */
#ifndef TEST_NET_WIFI_INTERNAL_H
#define TEST_NET_WIFI_INTERNAL_H

void test_connect_and_unavailable_cache(void);
void test_command_environment(void);
void test_connect_psk_arguments(void);
#endif
