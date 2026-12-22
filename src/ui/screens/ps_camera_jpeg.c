/* Walk JPEG markers so an embedded thumbnail or comment cannot end the frame. */
#include "ui/screens/ps_camera_jpeg.h"

#include <strings.h>

#define JPEG_START 216
#define JPEG_END 217
#define JPEG_SCAN 218
#define JPEG_ESCAPE 255

static bool media_type(const char *text, const char *type, size_t length) {
    return strncasecmp(text, type, length) == 0 &&
           (text[length] == '\0' || text[length] == ';' || text[length] == ' ');
}

ps_err_t ps_camera_jpeg_prefix(const ps_http_response *response, const char *buffer, size_t length,
                               void *ctx) {
    ps_camera_jpeg *jpeg = ctx;
    const unsigned char *data = (const unsigned char *)buffer;
    if (!jpeg->started) {
        bool multipart = media_type(response->content_type, "multipart/x-mixed-replace", 25);
        bool raw = !response->content_type[0] ||
                   media_type(response->content_type, "image/jpeg", 10) ||
                   media_type(response->content_type, "application/octet-stream", 24);
        if (!multipart && !raw)
            return PS_ERR_UNSUPPORTED;
        while (jpeg->cursor + 1 < length) {
            size_t pos = jpeg->cursor;
            if (data[pos] == JPEG_ESCAPE && data[pos + 1] == JPEG_START) {
                jpeg->start = pos;
                jpeg->cursor += 2;
                jpeg->started = true;
                break;
            }
            if (!multipart || pos >= PS_HTTP_MAX_HEADER)
                return PS_ERR_PROTOCOL;
            jpeg->cursor++;
        }
    }
    while (jpeg->started && jpeg->cursor < length) {
        size_t pos = jpeg->cursor;
        if (data[pos] != JPEG_ESCAPE) {
            if (!jpeg->scan)
                return PS_ERR_PROTOCOL;
            jpeg->cursor++;
            continue;
        }
        if (++pos == length)
            break;
        unsigned char marker = data[pos++];
        if (marker == JPEG_ESCAPE) {
            jpeg->cursor++;
            continue;
        }
        if (jpeg->scan && (marker == 0 || (marker >= 208 && marker <= 215))) {
            jpeg->cursor = pos;
            continue;
        }
        if (marker == JPEG_END) {
            jpeg->length = pos - jpeg->start;
            return PS_OK;
        }
        if (marker == 0 || marker == JPEG_START)
            return PS_ERR_PROTOCOL;
        if (length - pos < 2)
            break;
        size_t segment = (size_t)data[pos] * 256u + data[pos + 1];
        if (segment < 2)
            return PS_ERR_PROTOCOL;
        if (segment > length - pos)
            break;
        jpeg->scan = marker == JPEG_SCAN;
        jpeg->cursor = pos + segment;
    }
    return PS_ERR_INCOMPLETE;
}
