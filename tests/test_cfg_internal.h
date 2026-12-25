/* Internal configuration test entry points. */
#ifndef TEST_CFG_INTERNAL_H
#define TEST_CFG_INTERNAL_H
void expect_invalid(const char *text, const char *key);
void test_new_settings_defaults(void);
void test_new_setting_aliases(void);
void test_text_value_mapping(void);
void test_maintenance_roundtrip(void);
void test_first_run_complete(void);
void test_dev_mode(void);
void test_touch_calibration_roundtrip(void);
void test_screen_diagonal_setting(void);
void test_printer_caps(void);
void test_printers_store(void);
void test_setting_registry_classification(void);
#endif
