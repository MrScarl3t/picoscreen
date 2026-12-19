/* Offline checks for update identity and safety helpers. */
#include <assert.h>
#include <string.h>

#include "net/ps_self_update.h"

int main(void) {
    char url[128];
    ps_update_channel channel;
    assert(ps_update_channel_parse("stable", &channel) && channel == PS_UPDATE_CHANNEL_STABLE);
    assert(!ps_update_channel_parse("bogus", &channel));
    assert(ps_update_channel_name((ps_update_channel)-1) == NULL);
    assert(ps_update_manifest_url("https://example/channels/", PS_UPDATE_CHANNEL_BETA, url,
                                  sizeof(url)));
    assert(strcmp(url, "https://example/channels/beta.json") == 0);
    assert(ps_update_version_compare("1.2.3", "1.2.4") < 0);
    assert(ps_update_version_compare("1.02.3", "1.2.3") == 2);
    assert(ps_update_version_compare("1.2", "1.2.3") == 2);
    assert(ps_update_version_compare("1.2.3-beta", "1.2.3") == 2);
    assert(ps_update_identity_changed("1.2.3", "0123456789abcdef0123456789abcdef01234567", "1.2.4",
                                      "0123456789abcdef0123456789abcdef01234567"));
    assert(!ps_update_identity_changed("1.2.4", "0123456789abcdef0123456789abcdef01234567", "1.2.3",
                                       "fedcba9876543210fedcba9876543210fedcba98"));
    assert(!ps_update_identity_changed("1.2.3", "0123456789abcdef0123456789abcdef01234567", "1.2.4",
                                       "0123456789ABCDEF0123456789abcdef01234567"));
    assert(!ps_update_identity_changed("1.2.3", "bad", "1.2.3", "bad2"));
    assert(ps_update_install_allowed(true, false, false, true, true, false));
    assert(!ps_update_install_allowed(true, true, false, true, true, false));
    assert(!ps_update_install_allowed(true, false, false, false, true, false));
    return 0;
}
