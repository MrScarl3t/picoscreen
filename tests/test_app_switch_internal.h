/* Internal app-switch test entry points. */
#ifndef TEST_APP_SWITCH_INTERNAL_H
#define TEST_APP_SWITCH_INTERNAL_H
#include "app/ps_app_internal.h"
void init_app(ps_app *app);
int listen_loopback(char *url, size_t capacity);
unsigned descriptor_count(void);
void test_loopback_switch(void);
#if PS_TIER_ID >= 3
void test_power_poll_404(void);
#endif
#endif
