/* Purpose: Expose the generated shell screen count. */
#include "ui/ps_shell.h"
#include "ui/screens_ids.h"

int32_t ps_shell_screen_count(void) {
    return PS_SCREEN_ID_COUNT;
}
