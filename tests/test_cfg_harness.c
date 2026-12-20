#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "config/ps_cfg.h"
#include "config/ps_printers.h"
#include "config/ps_settings.h"
#include "ps_test_util.h"
#include "test_cfg_internal.h"

void expect_invalid(const char *text, const char *key) {
    ps_settings settings;
    ps_cfg_error error;
    PS_CHECK(ps_cfg_parse(text, strlen(text), &settings, &error) == PS_ERR_INVALID);
    if (key != NULL) {
        PS_CHECK(strcmp(error.key, key) == 0);
    }
}
