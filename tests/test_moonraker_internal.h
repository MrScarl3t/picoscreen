/* Internal helpers for Moonraker fixtures. */
#ifndef TEST_MOONRAKER_INTERNAL_H
#define TEST_MOONRAKER_INTERNAL_H
#include "net/ps_session.h"
#include <pthread.h>
typedef struct capture_http_server {
    int listen_fd;
    uint16_t port;
    pthread_t thread;
    const char *response;
    size_t response_length;
    char request[1024];
    bool started;
} capture_http_server;
bool read_json(const char *, char *, size_t, size_t *);
bool merge_status_json(ps_session *, const char *, size_t, int64_t);
bool capture_http_start(capture_http_server *, const char *, size_t);
void capture_http_stop(capture_http_server *);
bool capture_snapshot_request(bool, char *, size_t);
void test_live_telemetry(void);
void test_bed_mesh_validation(void);
void test_subscribe_includes_bed_mesh(void);
void test_m19_capabilities(void);
void test_m19_chamber(void);
void test_configfile_calibration(void);
void test_raw_calibration_cfg(void);
void test_legacy_query_includes_bed_mesh(void);
void test_k1_camera_component(void);
void test_k1_chamber_and_mcu(void);
#endif
