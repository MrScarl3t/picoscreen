/*
 * Purpose: standalone SDL2 preview for the m3e component gallery (host-only).
 * Ownership: owns the SDL window/renderer/texture and the LVGL display.
 * Thread/reentrancy: single-threaded main loop; no background work.
 * Allocation/lifetime: static RGB565 framebuffer and SDL resources for process lifetime.
 * Related: m3e_gallery_ui.c, third_party/lvgl (LV_USE_SDL stays disabled).
 */
#include <SDL2/SDL.h>
#include <stdio.h>
#include <string.h>

#include "lvgl.h"

#include "m3e/m3e.h"
#include "m3e_gallery_ui.h"

#define GAL_W 800
#define GAL_H 480
#define SEED 0x3B82F6u

static uint16_t s_fb[GAL_W * GAL_H];
static SDL_Texture *s_texture;
static int s_page;
static m3e_mode_t s_mode = M3E_MODE_DARK;

static void flush_cb(lv_display_t *disp, const lv_area_t *area, uint8_t *px_map) {
    int32_t w = lv_area_get_width(area);
    int32_t h = lv_area_get_height(area);
    const uint16_t *src = (const uint16_t *)px_map;
    for (int32_t y = 0; y < h; y++) {
        memcpy(&s_fb[(size_t)(area->y1 + y) * GAL_W + (size_t)area->x1],
               &src[(size_t)y * (size_t)w], (size_t)w * sizeof(uint16_t));
    }
    if (s_texture)
        SDL_UpdateTexture(s_texture, NULL, s_fb, GAL_W * (int)sizeof(uint16_t));
    lv_display_flush_ready(disp);
}

static void pointer_read(lv_indev_t *indev, lv_indev_data_t *data) {
    (void)indev;
    int x = 0, y = 0;
    Uint32 buttons = SDL_GetMouseState(&x, &y);
    data->point.x = x;
    data->point.y = y;
    data->state = (buttons & SDL_BUTTON_LMASK) ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
}

static void rebuild(lv_obj_t *screen) {
    lv_anim_delete_all();
    m3e_tokens_retheme(SEED, s_mode);
    m3e_gallery_build(screen, s_page, s_mode);
}

int main(void) {
    if (SDL_Init(SDL_INIT_VIDEO) != 0) {
        fprintf(stderr, "SDL_Init: %s\n", SDL_GetError());
        return 1;
    }
    SDL_Window *window = SDL_CreateWindow("m3e gallery", SDL_WINDOWPOS_CENTERED,
                                          SDL_WINDOWPOS_CENTERED, GAL_W, GAL_H, 0);
    if (!window) {
        fprintf(stderr, "SDL_CreateWindow: %s\n", SDL_GetError());
        SDL_Quit();
        return 1;
    }
    SDL_Renderer *renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_SOFTWARE);
    if (!renderer) {
        fprintf(stderr, "SDL_CreateRenderer: %s\n", SDL_GetError());
        SDL_DestroyWindow(window);
        SDL_Quit();
        return 1;
    }
    s_texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGB565, SDL_TEXTUREACCESS_STREAMING,
                                  GAL_W, GAL_H);
    if (!s_texture) {
        fprintf(stderr, "SDL_CreateTexture: %s\n", SDL_GetError());
        SDL_DestroyRenderer(renderer);
        SDL_DestroyWindow(window);
        SDL_Quit();
        return 1;
    }

    lv_init();
    lv_display_t *disp = lv_display_create(GAL_W, GAL_H);
    static uint16_t draw_buf[GAL_W * GAL_H];
    lv_display_set_buffers(disp, draw_buf, NULL, sizeof(draw_buf), LV_DISPLAY_RENDER_MODE_FULL);
    lv_display_set_color_format(disp, LV_COLOR_FORMAT_RGB565);
    lv_display_set_flush_cb(disp, flush_cb);
    lv_indev_t *mouse = lv_indev_create();
    lv_indev_set_type(mouse, LV_INDEV_TYPE_POINTER);
    lv_indev_set_read_cb(mouse, pointer_read);

    lv_obj_t *screen = lv_screen_active();
    m3e_tokens_init(SEED, s_mode);
    m3e_gallery_build(screen, s_page, s_mode);

    bool running = true;
    while (running) {
        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            if (ev.type == SDL_QUIT)
                running = false;
            if (ev.type == SDL_KEYDOWN) {
                if (ev.key.keysym.sym == SDLK_ESCAPE)
                    running = false;
                if (ev.key.keysym.sym == SDLK_RIGHT || ev.key.keysym.sym == SDLK_SPACE) {
                    s_page = (s_page + 1) % m3e_gallery_page_count();
                    rebuild(screen);
                }
                if (ev.key.keysym.sym == SDLK_LEFT) {
                    s_page = (s_page + m3e_gallery_page_count() - 1) % m3e_gallery_page_count();
                    rebuild(screen);
                }
                if (ev.key.keysym.sym == SDLK_t) {
                    s_mode = s_mode == M3E_MODE_DARK ? M3E_MODE_LIGHT : M3E_MODE_DARK;
                    rebuild(screen);
                }
            }
        }
        lv_tick_inc(5);
        lv_timer_handler();
        SDL_RenderClear(renderer);
        SDL_RenderCopy(renderer, s_texture, NULL, NULL);
        SDL_RenderPresent(renderer);
        SDL_Delay(5);
    }

    lv_deinit();
    SDL_DestroyTexture(s_texture);
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 0;
}
