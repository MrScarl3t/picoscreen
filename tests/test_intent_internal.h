/* Shared intent test state and entry points. */
#ifndef TEST_INTENT_INTERNAL_H
#define TEST_INTENT_INTERNAL_H
#include "core/ps_intent.h"
#include "net/ps_cmd.h"
extern ps_snapshot snap;
extern ps_capabilities caps;
extern ps_intent_context context;
extern ps_intent_gate gate;
void setup(void);
ps_err_t check_intent(ps_command_intent intent);
void expect_text(ps_command_intent intent, ps_cmd_method method, const char *params);
void test_tier_intents(void);
void test_tier_encoding(void);
void test_extended_intents(void);
void test_select_tool_capabilities(void);
void test_extended_encoding(void);
void test_phase2_intents(void);
void test_phase2_encoding(void);
#endif
