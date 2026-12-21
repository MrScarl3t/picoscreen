/* Purpose: Shared test module entry points. */
/* Ownership: Test callers own fixture and assertion state. */
/* Threading: Single test process thread unless a mock starts a worker. */
/* Lifetime: No state retained by these declarations. */
/* Related: tests/test_app_config.c. */
#ifndef TEST_APP_CONFIG_INTERNAL_H
#define TEST_APP_CONFIG_INTERNAL_H

void test_display_ready_full_refresh(void);
void test_update_channel_policy(void);
void test_profile_child_locks(void);
void test_language_config(void);
void test_config_backup(void);
#endif
