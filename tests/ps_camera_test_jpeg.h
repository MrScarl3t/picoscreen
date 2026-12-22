/* Purpose: Tiny grayscale JPEG for deterministic loopback camera tests.
 * Ownership: Translation units own a static copy.
 * Threading: Immutable.
 * Lifetime: Static storage.
 * Related: test_ui_camera.c, test_ui_camera_fetch.c.
 */
#ifndef PS_CAMERA_TEST_JPEG_H
#define PS_CAMERA_TEST_JPEG_H

/* Baseline grayscale 8x8 JPEG with one zero DC coefficient and EOB. */
static const unsigned char camera_test_jpeg[] = {
    0xff, 0xd8, 0xff, 0xdb, 0x00, 0x43, 0x00, 1,  1, 1, 1, 1,    1,    1, 1,    1,    1,   1, 1, 1,
    1,    1,    1,    1,    1,    1,    1,    1,  1, 1, 1, 1,    1,    1, 1,    1,    1,   1, 1, 1,
    1,    1,    1,    1,    1,    1,    1,    1,  1, 1, 1, 1,    1,    1, 1,    1,    1,   1, 1, 1,
    1,    1,    1,    1,    1,    1,    1,    1,  1, 1, 1, 0xff, 0xc0, 0, 11,   8,    0,   8, 0, 8,
    1,    1,    0x11, 0,    0xff, 0xc4, 0,    38, 0, 1, 0, 0,    0,    0, 0,    0,    0,   0, 0, 0,
    0,    0,    0,    0,    0,    0,    0x10, 1,  0, 0, 0, 0,    0,    0, 0,    0,    0,   0, 0, 0,
    0,    0,    0,    0,    0xff, 0xda, 0,    8,  1, 1, 0, 0,    63,   0, 0x3f, 0xff, 0xd9};
#endif
