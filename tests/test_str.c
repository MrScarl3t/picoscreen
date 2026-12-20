#include "core/ps_str.h"
#include "ps_test_util.h"

#include <string.h>

static void test_copy(void) {
    char text[5] = "old";
    PS_CHECK(!ps_copy_text(NULL, sizeof(text), "a"));
    PS_CHECK(!ps_copy_text(text, 0, "a"));
    PS_CHECK(strcmp(text, "old") == 0);
    PS_CHECK(ps_copy_text(text, sizeof(text), NULL));
    PS_CHECK(text[0] == '\0');
    PS_CHECK(ps_copy_text(text, sizeof(text), "abcd"));
    PS_CHECK(strcmp(text, "abcd") == 0);
    PS_CHECK(!ps_copy_text(text, sizeof(text), "abcde"));
    PS_CHECK(strcmp(text, "abcd") == 0);
    PS_CHECK(ps_copy_text(text, sizeof(text), text + 1));
    PS_CHECK(strcmp(text, "bcd") == 0);
    PS_CHECK(!ps_copy_text(text, 1, "a"));
    PS_CHECK(text[0] == '\0');
}

static void test_ascii(void) {
    PS_CHECK(ps_lower_ascii('A') == 'a');
    PS_CHECK(ps_lower_ascii('Z') == 'z');
    PS_CHECK(ps_lower_ascii('0') == '0');
    PS_CHECK(ps_contains_ci("NoZZle MCU", "mcu"));
    PS_CHECK(!ps_contains_ci("abc", "abcd"));
    PS_CHECK(!ps_contains_ci(NULL, "abc"));
    PS_CHECK(ps_contains_ci("abc", ""));
    PS_CHECK(ps_contains_ci("abc", NULL));
    char text[] = " \t words here\r\n";
    PS_CHECK(strcmp(ps_trim(text), "words here") == 0);
    char empty[] = "\t \r\n";
    PS_CHECK(*ps_trim(empty) == '\0');
    PS_CHECK(ps_trim(NULL) == NULL);
    PS_CHECK(ps_clamp_percent(INT32_MIN) == 0);
    PS_CHECK(ps_clamp_percent(INT32_MAX) == 100);
    PS_CHECK(ps_clamp_percent(57) == 57);
}

static void test_append(void) {
    char text[8] = "abc";
    PS_CHECK(!ps_str_append(NULL, sizeof(text), "x"));
    PS_CHECK(!ps_str_append(text, sizeof(text), NULL));
    PS_CHECK(!ps_str_append(text, 0, "x"));
    PS_CHECK(!ps_str_append(text, 3, "x"));
    PS_CHECK(!ps_str_append(text, sizeof(text), "12345"));
    PS_CHECK(strcmp(text, "abc") == 0);
    PS_CHECK(ps_str_append(text, sizeof(text), "1234"));
    PS_CHECK(strcmp(text, "abc1234") == 0);
    PS_CHECK(ps_str_append(text, sizeof(text), ""));
    PS_CHECK(!ps_str_append(text, sizeof(text), "x"));
    PS_CHECK(strcmp(text, "abc1234") == 0);
    char overlap[8] = "abc";
    PS_CHECK(ps_str_append(overlap, sizeof(overlap), overlap + 1));
    PS_CHECK(strcmp(overlap, "abcbc") == 0);
}

int main(void) {
    test_copy();
    test_ascii();
    test_append();
    return ps_test_report("str");
}
