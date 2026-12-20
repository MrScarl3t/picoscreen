#include "ps_ws_test_support.h"

static char SERVER_INFO[4096];
static char PRINTER_INFO[4096];
static char OBJECTS_LIST[4096];

static const char *INITIAL_STATUS =
    "{\"print_stats\":{\"state\":\"printing\",\"filename\":\"benchy.gcode\","
    "\"print_duration\":100.0,\"total_duration\":200.0,\"message\":\"\"},"
    "\"heater_bed\":{\"temperature\":60.2,\"target\":60.0},"
    "\"extruder\":{\"temperature\":210.5,\"target\":210.0},"
    "\"chamber\":{\"temperature\":35.0,\"target\":0.0},"
    "\"display_status\":{\"progress\":0.25,\"message\":\"Printing\"},"
    "\"virtual_sdcard\":{\"progress\":0.25,\"file_position\":123},"
    "\"gcode_move\":{\"speed_factor\":1.0,\"flow_factor\":1.0},"
    "\"webhooks\":{\"state\":\"ready\"}}";

static const char *PARTIAL_STATUS =
    "{\"extruder\":{\"temperature\":215.5},\"print_stats\":{\"state\":\"printing\"}}";

void sleep_us(long microseconds) {
    struct timespec request;
    request.tv_sec = microseconds / 1000000L;
    request.tv_nsec = (microseconds % 1000000L) * 1000L;
    nanosleep(&request, NULL);
}

void load_fixtures(void) {
    size_t length;
    (void)ps_fixture_read("server_info.json", SERVER_INFO, sizeof(SERVER_INFO), &length);
    (void)ps_fixture_read("printer_info.json", PRINTER_INFO, sizeof(PRINTER_INFO), &length);
    (void)ps_fixture_read("objects_list.json", OBJECTS_LIST, sizeof(OBJECTS_LIST), &length);
}

ps_ws_mock_config base_config(void) {
    ps_ws_mock_config config;
    memset(&config, 0, sizeof(config));
    config.server_info = SERVER_INFO;
    config.printer_info = PRINTER_INFO;
    config.objects_list = OBJECTS_LIST;
    config.initial_status = INITIAL_STATUS;
    config.partial_status = PARTIAL_STATUS;
    return config;
}

static ps_http_timeouts fast_timeouts(void) {
    ps_http_timeouts timeouts;
    timeouts.connect_ms = 500;
    timeouts.write_ms = 500;
    timeouts.read_ms = 1000;
    timeouts.total_ms = 2000;
    return timeouts;
}

void session_setup(ps_session *session, const ps_ws_mock *mock) {
    char url[128];
    ps_http_timeouts timeouts = fast_timeouts();
    ps_ws_mock_url(mock, url, sizeof(url));
    ps_session_init(session);
    PS_CHECK(ps_session_configure(session, url, NULL, &timeouts) == PS_OK);
    ps_session_start(session, ps_now_ms());
}

bool wait_live(ps_session *session, int timeout_ms) {
    int64_t start = ps_now_ms();
    while (ps_now_ms() - start < timeout_ms) {
        ps_session_step(session, ps_now_ms());
        if (session->state == PS_SESSION_LIVE) {
            return true;
        }
        sleep_us(2000);
    }
    return false;
}
