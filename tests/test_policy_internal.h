/* Purpose: Shared test module entry points. */
/* Ownership: Test callers own fixture and assertion state. */
/* Threading: Single test process thread unless a mock starts a worker. */
/* Lifetime: No state retained by these declarations. */
/* Related: tests/test_policy.c. */
#ifndef TEST_POLICY_INTERNAL_H
#define TEST_POLICY_INTERNAL_H

void test_file_precedence_and_readonly(void);
#endif
