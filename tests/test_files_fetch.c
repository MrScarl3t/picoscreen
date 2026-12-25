#include <arpa/inet.h>
#include <netinet/in.h>
#include <poll.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#include "core/ps_files.h"
#include "net/ps_files_net.h"
#include "net/ps_session_internal.h"
#include "ps_test_util.h"
#include "test_files_network.h"

void test_missing_capability(void) {
    const char *response = "HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\n\r\n";
    ps_mock_server server;
    ps_files_fetcher fetcher;
    ps_job_queue queue;
    ps_history history;
    char base[64];
    memset(&queue, 1, sizeof(queue));
    memset(&history, 1, sizeof(history));
    PS_CHECK(ps_mock_start(&server, response, strlen(response), 0, 0) == PS_OK);
    ps_mock_url(&server, base, sizeof(base));
    ps_files_fetcher_init(&fetcher);
    PS_CHECK(ps_files_fetcher_configure(&fetcher, base, NULL, NULL) == PS_OK);
    PS_CHECK(ps_files_fetch_queue(&fetcher, &queue) == PS_ERR_UNSUPPORTED);
    PS_CHECK(queue.available == false);
    ps_mock_stop(&server);
    PS_CHECK(ps_mock_start(&server, response, strlen(response), 0, 0) == PS_OK);
    ps_mock_url(&server, base, sizeof(base));
    PS_CHECK(ps_files_fetcher_configure(&fetcher, base, NULL, NULL) == PS_OK);
    PS_CHECK(ps_files_fetch_history(&fetcher, 10, &history) == PS_ERR_UNSUPPORTED);
    PS_CHECK(history.available == false);
    ps_mock_stop(&server);
}

void test_fetch_list(void) {
    char json[PS_HTTP_MAX_BODY];
    char response[PS_HTTP_MAX_BODY + 256];
    size_t length = 0;
    int response_length;
    ps_mock_server server;
    ps_files_fetcher fetcher;
    ps_file_list list;
    char base[64];
    PS_CHECK(ps_fixture_read("files_list.json", json, sizeof(json), &length));
    response_length = snprintf(response, sizeof(response),
                               "HTTP/1.1 200 OK\r\nContent-Type: application/json\r\n"
                               "Content-Length: %zu\r\n\r\n%s",
                               length, json);
    PS_CHECK(ps_mock_start(&server, response, (size_t)response_length, 0, 0) == PS_OK);
    ps_mock_url(&server, base, sizeof(base));
    ps_files_fetcher_init(&fetcher);
    PS_CHECK(ps_files_fetcher_configure(&fetcher, base, NULL, NULL) == PS_OK);
    PS_CHECK(ps_files_fetch_list(&fetcher, &list) == PS_OK);
    PS_CHECK(list.count == 4);
    ps_mock_stop(&server);
    {
        char long_path[128];
        char metadata[PS_HTTP_MAX_PATH];
        memset(long_path, ' ', 90);
        memcpy(long_path + 90, ".gcode", 7);
        PS_CHECK(ps_files_metadata_path(long_path, metadata, sizeof(metadata)) == PS_ERR_TOO_LARGE);
    }
}

void test_fetch_queue(void) {
    char json[PS_HTTP_MAX_BODY];
    char response[PS_HTTP_MAX_BODY + 256];
    size_t length = 0;
    int response_length;
    ps_mock_server server;
    ps_files_fetcher fetcher;
    ps_job_queue queue;
    char base[64];
    PS_CHECK(ps_fixture_read("job_queue.json", json, sizeof(json), &length));
    response_length = snprintf(response, sizeof(response),
                               "HTTP/1.1 200 OK\r\nContent-Type: application/json\r\n"
                               "Content-Length: %zu\r\n\r\n%s",
                               length, json);
    PS_CHECK(ps_mock_start(&server, response, (size_t)response_length, 0, 0) == PS_OK);
    ps_mock_url(&server, base, sizeof(base));
    ps_files_fetcher_init(&fetcher);
    PS_CHECK(ps_files_fetcher_configure(&fetcher, base, NULL, NULL) == PS_OK);
    PS_CHECK(ps_files_fetch_queue(&fetcher, &queue) == PS_OK);
    PS_CHECK(queue.available && queue.count == 2);
    PS_CHECK(strcmp(queue.entries[0].name, "second.gcode") == 0);
    ps_mock_stop(&server);
}
