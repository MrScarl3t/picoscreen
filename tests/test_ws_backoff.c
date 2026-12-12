/*
 * Purpose: Verifies capped exponential reconnect backoff for ps_session.
 * Ownership: Test owns its session and temporary loopback socket.
 * Threading: Single-threaded; no server thread or printer contact.
 * Lifetime: Stack values only; no allocation.
 * Related: net/ps_session.c, tests/test_ws.c.
 */
#include <arpa/inet.h>
#include <netinet/in.h>
#include <stdint.h>
#include <string.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

#include "net/ps_session.h"
#include "ps_test_util.h"

static ps_http_timeouts fast_timeouts(void) {
    ps_http_timeouts timeouts;
    timeouts.connect_ms = 500;
    timeouts.write_ms = 500;
    timeouts.read_ms = 1000;
    timeouts.total_ms = 2000;
    return timeouts;
}

static void sleep_us(long microseconds) {
    struct timespec request;
    request.tv_sec = microseconds / 1000000L;
    request.tv_nsec = (microseconds % 1000000L) * 1000L;
    nanosleep(&request, NULL);
}

static void test_backoff_cap(void) {
    static const uint32_t EXPECTED[] = {500, 1000, 2000, 4000, 8000, 10000, 10000};
    struct sockaddr_in address;
    socklen_t length = sizeof(address);
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    uint16_t port;
    char url[64];
    ps_session session;
    int64_t now = 1000;
    size_t index;
    PS_CHECK(fd >= 0);
    memset(&address, 0, sizeof(address));
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    address.sin_port = 0;
    PS_CHECK(bind(fd, (struct sockaddr *)&address, sizeof(address)) == 0);
    PS_CHECK(getsockname(fd, (struct sockaddr *)&address, &length) == 0);
    port = ntohs(address.sin_port);
    close(fd);
    snprintf(url, sizeof(url), "http://127.0.0.1:%u", (unsigned)port);
    ps_session_init(&session);
    {
        ps_http_timeouts timeouts = fast_timeouts();
        PS_CHECK(ps_session_configure(&session, url, NULL, &timeouts) == PS_OK);
    }
    ps_session_start(&session, now);
    for (index = 0; index < sizeof(EXPECTED) / sizeof(EXPECTED[0]); index++) {
        unsigned guard = 0;
        do {
            ps_session_step(&session, now);
            if (session.state == PS_SESSION_CONNECTING) {
                sleep_us(1000);
            }
        } while (session.state != PS_SESSION_BACKOFF && guard++ < 1000);
        PS_CHECK(session.state == PS_SESSION_BACKOFF);
        PS_CHECK(session.status.backoff_ms == EXPECTED[index]);
        now += session.status.backoff_ms;
    }
    ps_session_shutdown(&session);
}

int main(void) {
    test_backoff_cap();
    return ps_test_report("ws_backoff");
}
