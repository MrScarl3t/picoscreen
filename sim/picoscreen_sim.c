/*
 * Purpose: SDL2 interactive preview plus headless RGB565 snapshot CLI for PicoScreen.
 * Ownership: Owns the LVGL display, framebuffer, and optional SDL window.
 * Threading: Single-threaded event/render loop.
 * Lifetime: Framebuffer is malloc'd per size and freed on resize/exit.
 * Related: sim/ps_mock.c, ui/ps_ui.h, libs/m3e/gallery/m3e_png.h
 */
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "lvgl.h"

#include "m3e_png.h"

#include "ui/ps_ui.h"
#include "ui/screens/ps_modals.h"

#include "ps_mock.h"

#ifdef PS_SIM_HAVE_SDL
#include <SDL.h>
#endif

#define SIM_DEFAULT_W 800
#define SIM_DEFAULT_H 480

static uint16_t *s_fb;
static int32_t s_w = SIM_DEFAULT_W;
static int32_t s_h = SIM_DEFAULT_H;
static lv_display_t *s_disp;
static ps_ui_model s_model;

static void flush_cb(lv_display_t *disp, const lv_area_t *area, uint8_t *px_map) {
    (void)area;
    (void)px_map;
    lv_display_flush_ready(disp);
}

static bool display_create(int32_t w, int32_t h) {
    if (w <= 0 || h <= 0)
        return false;
    if (s_disp) {
        lv_display_delete(s_disp);
        s_disp = NULL;
    }
    free(s_fb);
    s_fb = malloc((size_t)w * (size_t)h * sizeof(uint16_t));
    if (!s_fb)
        return false;
    s_w = w;
    s_h = h;
    s_disp = lv_display_create(w, h);
    if (!s_disp)
        return false;
    lv_display_set_buffers(s_disp, s_fb, NULL, (uint32_t)((size_t)w * h * 2),
                           LV_DISPLAY_RENDER_MODE_FULL);
    lv_display_set_color_format(s_disp, LV_COLOR_FORMAT_RGB565);
    lv_display_set_flush_cb(s_disp, flush_cb);
    return true;
}

static bool parse_size(const char *text, int32_t *w, int32_t *h) {
    int a = 0, b = 0, used = 0;
    if (!text || sscanf(text, "%dx%d%n", &a, &b, &used) != 2 || text[used] != '\0')
        return false;
    if (a < 240 || b < 240 || a > 1280 || b > 1280)
        return false;
    *w = a;
    *h = b;
    return true;
}

static int view_index(const char *view, bool *printing, bool *temp_modal) {
    *printing = false;
    *temp_modal = false;
    if (!view || strcmp(view, "home") == 0)
        return 0;
    if (strcmp(view, "temp-modal") == 0) {
        *temp_modal = true;
        return 0;
    }
    if (strcmp(view, "print-files") == 0)
        return 1;
    if (strcmp(view, "print-active") == 0) {
        *printing = true;
        return 1;
    }
    if (strcmp(view, "console") == 0)
        return 2;
    if (strcmp(view, "system") == 0)
        return 3;
    return -1;
}

static int run_snapshot(int argc, char **argv) {
    if (argc != 6) {
        fprintf(stderr, "usage: %s --snapshot <view> <WxH> <dark|light> <out.png>\n", argv[0]);
        return 2;
    }
    const char *view = argv[2];
    int32_t w = 0, h = 0;
    if (!parse_size(argv[3], &w, &h)) {
        fprintf(stderr, "invalid size '%s' (expected WxH)\n", argv[3]);
        return 2;
    }
    if (strcmp(argv[4], "dark") != 0 && strcmp(argv[4], "light") != 0) {
        fprintf(stderr, "theme must be 'dark' or 'light'\n");
        return 2;
    }
    bool light = strcmp(argv[4], "light") == 0;
    bool printing = false, temp_modal = false;
    int screen = view_index(view, &printing, &temp_modal);
    if (screen < 0) {
        fprintf(stderr, "unknown view '%s'\n", view);
        return 2;
    }

    lv_init();
    if (!display_create(w, h))
        return 1;
    ps_mock_fill(&s_model, printing, true);
    s_model.theme = light ? M3E_MODE_LIGHT : M3E_MODE_DARK;
    s_model.active_screen = screen;
    ps_ui_init();
    ps_ui_build(lv_screen_active(), &s_model);
    ps_ui_show_screen(screen);
    if (temp_modal)
        ps_modal_temp(ps_ui_layer(), ps_ui_ctx_get(), "Toolhead", 215);
    lv_refr_now(s_disp);

    int rc = m3e_png_write_rgb565(argv[5], s_fb, s_w, s_h);
    if (rc != 0)
        fprintf(stderr, "failed to write %s\n", argv[5]);
    free(s_fb);
    s_fb = NULL;
    return rc == 0 ? 0 : 1;
}

#ifdef PS_SIM_HAVE_SDL
static void reapply(bool printing, bool full_caps) {
    m3e_mode_t theme = s_model.theme;
    uint32_t seed = s_model.seed;
    ps_mock_fill(&s_model, printing, full_caps);
    s_model.theme = theme;
    s_model.seed = seed;
    ps_ui_set_model(&s_model);
    ps_ui_rebuild();
}
#endif

#ifdef PS_SIM_HAVE_SDL
static bool sdl_rebuild(int32_t w, int32_t h, SDL_Window *window, SDL_Renderer *renderer,
                        SDL_Texture **texture) {
    if (!display_create(w, h))
        return false;
    SDL_SetWindowSize(window, w, h);
    if (*texture)
        SDL_DestroyTexture(*texture);
    *texture =
        SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGB565, SDL_TEXTUREACCESS_STREAMING, w, h);
    if (!*texture)
        return false;
    ps_ui_build(lv_screen_active(), &s_model);
    return true;
}

static bool s_key(int32_t sym, char key) {
    return sym == (int32_t)key || sym == (int32_t)(key - 'a' + 'A');
}

static int run_interactive(void) {
    if (SDL_Init(SDL_INIT_VIDEO) != 0) {
        fprintf(stderr, "SDL_Init: %s\n", SDL_GetError());
        return 1;
    }
    SDL_Window *window = SDL_CreateWindow("PicoScreen eco - 800x480", SDL_WINDOWPOS_CENTERED,
                                          SDL_WINDOWPOS_CENTERED, s_w, s_h, 0);
    if (!window) {
        fprintf(stderr, "SDL_CreateWindow: %s\n", SDL_GetError());
        SDL_Quit();
        return 1;
    }
    SDL_Renderer *renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_SOFTWARE);
    SDL_Texture *texture =
        SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGB565, SDL_TEXTUREACCESS_STREAMING, s_w, s_h);
    if (!renderer || !texture) {
        fprintf(stderr, "SDL setup failed: %s\n", SDL_GetError());
        SDL_DestroyWindow(window);
        SDL_Quit();
        return 1;
    }

    lv_init();
    if (!display_create(s_w, s_h))
        return 1;
    ps_mock_fill(&s_model, false, true);
    ps_ui_init();
    ps_ui_build(lv_screen_active(), &s_model);

    bool running = true;
    bool printing = false;
    bool full_caps = true;
    while (running) {
        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            if (ev.type == SDL_QUIT)
                running = false;
            if (ev.type != SDL_KEYDOWN)
                continue;
            int32_t sym = ev.key.keysym.sym;
            if (sym == SDLK_ESCAPE || s_key(sym, 'q'))
                running = false;
            else if (sym == SDLK_1)
                ps_ui_show_screen(0);
            else if (sym == SDLK_2)
                ps_ui_show_screen(1);
            else if (sym == SDLK_3)
                ps_ui_show_screen(2);
            else if (sym == SDLK_4)
                ps_ui_show_screen(3);
            else if (sym == SDLK_5)
                ps_modal_temp(ps_ui_layer(), ps_ui_ctx_get(), "Toolhead", 215);
            else if (s_key(sym, 't')) {
                s_model.theme = s_model.theme == M3E_MODE_DARK ? M3E_MODE_LIGHT : M3E_MODE_DARK;
                ps_ui_set_model(&s_model);
            } else if (s_key(sym, 'i') || s_key(sym, 'p')) {
                printing = s_key(sym, 'p');
                reapply(printing, full_caps);
            } else if (s_key(sym, 'c')) {
                full_caps = !full_caps;
                reapply(printing, full_caps);
            } else if (sym == SDLK_F1) {
                sdl_rebuild(800, 480, window, renderer, &texture);
            } else if (sym == SDLK_F2) {
                sdl_rebuild(532, 300, window, renderer, &texture);
            } else if (sym == SDLK_F3) {
                sdl_rebuild(480, 320, window, renderer, &texture);
            } else if (sym == SDLK_F4) {
                sdl_rebuild(480, 800, window, renderer, &texture);
            } else if (sym == SDLK_F5) {
                sdl_rebuild(720, 720, window, renderer, &texture);
            }
        }
        lv_tick_inc(5);
        lv_timer_handler();
        SDL_UpdateTexture(texture, NULL, s_fb, s_w * 2);
        SDL_RenderClear(renderer);
        SDL_RenderCopy(renderer, texture, NULL, NULL);
        SDL_RenderPresent(renderer);
        SDL_Delay(5);
    }

    lv_deinit();
    SDL_DestroyTexture(texture);
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    free(s_fb);
    return 0;
}
#endif

int main(int argc, char **argv) {
    if (argc > 1 && strcmp(argv[1], "--snapshot") == 0)
        return run_snapshot(argc, argv);
#ifdef PS_SIM_HAVE_SDL
    return run_interactive();
#else
    fprintf(stderr, "built without SDL2; use --snapshot <view> <WxH> <dark|light> <out.png>\n");
    return 2;
#endif
}
