/* Browser builds expose Wi-Fi as unavailable and never contact host services. */
#include "platform/ps_net_wifi.h"

void ps_wifi_status_read(ps_wifi_state *out) {
    if (out)
        *out = (ps_wifi_state){.status = PS_WIFI_UNAVAILABLE};
}

bool ps_wifi_job_start(ps_wifi_job_kind kind, const char *ssid, const char *passphrase) {
    (void)kind;
    (void)ssid;
    (void)passphrase;
    return false;
}

bool ps_wifi_job_poll(ps_wifi_job_result *out) {
    (void)out;
    return false;
}

bool ps_wifi_job_busy(void) {
    return false;
}
