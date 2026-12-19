/* Shared helpers for HTTP async loopback tests. */
#ifndef TEST_HTTP_ASYNC_INTERNAL_H
#define TEST_HTTP_ASYNC_INTERNAL_H
#include "net/ps_http_async.h"
ps_err_t test_http_run_job(ps_http_async *job, ps_http_response *response, uint32_t max_ms);
ps_err_t test_http_execute(const char *raw, size_t raw_length, uint32_t delay_ms, size_t chunk_size,
                           const ps_http_timeouts *timeouts, ps_http_response *response);
void test_oversized_and_status_errors(void);
void test_post_request_format(void);
void test_header_safety(void);
void test_begin_validation(void);
#endif
