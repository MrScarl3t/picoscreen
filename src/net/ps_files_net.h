/*
 * Purpose: Declares bounded Moonraker file, queue, and history fetchers/parsers.
 * Ownership: Caller owns fetcher context and all model/result storage.
 * Threading: One fetcher per thread; each call uses blocking poll deadlines only.
 * Lifetime: Models are copied values; no heap and no retained JSON pointers.
 * Related: core/ps_files.h, net/ps_http.h, net/ps_json.h.
 */
#ifndef PS_FILES_NET_H
#define PS_FILES_NET_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "core/ps_err.h"
#include "core/ps_files.h"
#include "net/ps_http.h"
#include "net/ps_url.h"

#define PS_FILES_THUMB_BYTES 32768u

typedef struct ps_files_fetcher {
    ps_url url;
    char token[PS_HTTP_MAX_TOKEN];
    ps_http_timeouts timeouts;
} ps_files_fetcher;

void ps_files_fetcher_init(ps_files_fetcher *fetcher);
ps_err_t ps_files_fetcher_configure(ps_files_fetcher *fetcher, const char *url, const char *token,
                                    const ps_http_timeouts *timeouts);
ps_err_t ps_files_fetch_list(ps_files_fetcher *fetcher, ps_file_list *list);
ps_err_t ps_files_fetch_metadata(ps_files_fetcher *fetcher, const char *path, ps_file_entry *entry);
ps_err_t ps_files_fetch_queue(ps_files_fetcher *fetcher, ps_job_queue *queue);
ps_err_t ps_files_fetch_history(ps_files_fetcher *fetcher, uint32_t limit, ps_history *history);
ps_err_t ps_files_fetch_thumbnail(ps_files_fetcher *fetcher, const char *relative_path,
                                  uint8_t *buffer, size_t capacity, size_t *length);

bool ps_files_encode(const char *input, char *output, size_t capacity);
ps_err_t ps_files_metadata_path(const char *path, char *output, size_t capacity);
ps_err_t ps_files_thumbnail_path(const char *relative_path, char *output, size_t capacity);

ps_err_t ps_parse_file_list(char *json, size_t length, ps_file_list *list);
ps_err_t ps_parse_file_metadata(char *json, size_t length, ps_file_entry *entry);
ps_err_t ps_parse_job_queue(char *json, size_t length, ps_job_queue *queue);
ps_err_t ps_parse_history(char *json, size_t length, ps_history *history);

#endif /* PS_FILES_NET_H */
