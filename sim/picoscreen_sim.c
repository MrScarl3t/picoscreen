/*
 * Purpose: SDL2 interactive preview plus headless RGB565 snapshot CLI for PicoScreen.
 * Ownership: Owns the LVGL display, framebuffer, and optional SDL window.
 * Threading: Single-threaded event/render loop.
 * Lifetime: Framebuffer is malloc'd per size and freed on resize/exit.
 * Related: sim/ps_mock.c, ui/ps_ui.h, libs/m3e/gallery/m3e_png.h
 */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "lvgl.h"

#include "core/ps_time.h"
#include "net/ps_session.h"

#include "m3e_png.h"

#include "ui/ps_ui.h"
#include "ui/ps_ui_intent.h"
#include "ui/screens/ps_modals.h"

#include "app/ps_app_sync.h"
#include "ps_mock.h"
#include "ps_sim_cli.h"

#ifdef PS_SIM_HAVE_SDL
#include <SDL.h>
#endif

#define SIM_DEFAULT_W 800
#define SIM_DEFAULT_H 480

static bool s_dirty;
static uint16_t *s_fb;
static int32_t s_w = SIM_DEFAULT_W;
static int32_t s_h = SIM_DEFAULT_H;
static lv_display_t *s_disp;
static ps_ui_model s_model;

static void flush_cb(lv_display_t *disp, const lv_area_t *area, uint8_t *px_map) {
    (void)area;
    (void)px_map;
    s_dirty = true;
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

static int run_snapshot(int argc, char **argv) {
    if (argc != 6) {
        fprintf(stderr, "usage: %s --snapshot <view> <WxH> <dark|light> <out.png>\n", argv[0]);
        return 2;
    }
    const char *view = argv[2];
    int32_t w = 0, h = 0;
    if (!ps_sim_parse_size(argv[3], &w, &h)) {
        fprintf(stderr, "invalid size '%s' (expected WxH)\n", argv[3]);
        return 2;
    }
    if (strcmp(argv[4], "dark") != 0 && strcmp(argv[4], "light") != 0) {
        fprintf(stderr, "theme must be 'dark' or 'light'\n");
        return 2;
    }
    bool light = strcmp(argv[4], "light") == 0;
    bool printing = false, temp_modal = false;
    int32_t tab = 0;
    int screen = ps_sim_view_index(view, &printing, &temp_modal, &tab);
    if (screen < 0) {
        fprintf(stderr, "unknown or unavailable view '%s'\n", view);
        return 2;
    }

    lv_init();
    if (!display_create(w, h)) {
        lv_deinit();
        free(s_fb);
        return 1;
    }
    ps_mock_fill(&s_model, printing, true);
    s_model.theme = light ? M3E_MODE_LIGHT : M3E_MODE_DARK;
    s_model.active_screen = screen;
    ps_ui_init();
    ps_console_show_tab(tab);
    ps_ui_build(lv_screen_active(), &s_model);
    ps_ui_show_screen(screen);
    if (temp_modal)
        ps_modal_temp(ps_ui_layer(), ps_ui_ctx_get(), "Toolhead", PS_HEATER_TOOLHEAD, 215);
    lv_refr_now(s_disp);

    int rc = m3e_png_write_rgb565(argv[5], s_fb, s_w, s_h);
    if (rc != 0)
        fprintf(stderr, "failed to write %s\n", argv[5]);
    lv_deinit();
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

static ps_err_t session_sink(const ps_command_intent *intent, void *user_data) {
    return ps_session_submit_intent((ps_session *)user_data, intent, ps_now_ms());
}

static int run_interactive(const char *url, bool allow_control) {
    static ps_session s_session;
    bool live = url != NULL && url[0] != '\0';
    int32_t last_link = -1;
    bool last_stale = false;
    uint64_t last_sequence = UINT64_MAX;
    if (live) {
        ps_session_init(&s_session);
        if (ps_session_configure(&s_session, url, NULL, NULL) != PS_OK) {
            fprintf(stderr, "unsupported Moonraker url '%s'\n", url);
            return 2;
        }
        ps_session_start(&s_session, ps_now_ms());
        ps_session_set_control(&s_session, allow_control);
        if (allow_control) {
            ps_ui_intent_set_sink(session_sink, &s_session);
            ps_ui_intent_set_control(true);
            fprintf(stderr, "live control mode: %s\n", url);
        } else {
            fprintf(stderr, "live read-only mode: %s\n", url);
        }
    }
    int result = 1;
    SDL_Window *window = NULL;
    SDL_Renderer *renderer = NULL;
    SDL_Texture *texture = NULL;
    if (SDL_Init(SDL_INIT_VIDEO) != 0) {
        fprintf(stderr, "SDL_Init: %s\n", SDL_GetError());
        goto cleanup;
    }
    window = SDL_CreateWindow("PicoScreen eco - 800x480", SDL_WINDOWPOS_CENTERED,
                              SDL_WINDOWPOS_CENTERED, s_w, s_h, 0);
    if (!window) {
        fprintf(stderr, "SDL_CreateWindow: %s\n", SDL_GetError());
        goto cleanup;
    }
    renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_SOFTWARE);
    texture = renderer ? SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGB565,
                                           SDL_TEXTUREACCESS_STREAMING, s_w, s_h)
                       : NULL;
    if (!renderer || !texture) {
        fprintf(stderr, "SDL setup failed: %s\n", SDL_GetError());
        goto cleanup;
    }

    lv_init();
    if (!display_create(s_w, s_h))
        goto deinit;
    result = 0;
    if (live) {
        memset(&s_model, 0, sizeof(s_model));
        s_model.theme = M3E_MODE_DARK;
    } else {
        ps_mock_fill(&s_model, false, true);
    }
    ps_ui_init();
    ps_ui_build(lv_screen_active(), &s_model);

    bool running = true;
    bool printing = false;
    bool full_caps = true;
    uint32_t last_tick = SDL_GetTicks();
    while (running) {
        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            if (ev.type == SDL_QUIT)
                running = false;
            if (ev.type == SDL_WINDOWEVENT && ev.window.event == SDL_WINDOWEVENT_EXPOSED)
                s_dirty = true;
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
                ps_modal_temp(ps_ui_layer(), ps_ui_ctx_get(), "Toolhead", PS_HEATER_TOOLHEAD, 215);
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
                if (!sdl_rebuild(800, 480, window, renderer, &texture)) {
                    result = 1;
                    goto deinit;
                }
            } else if (sym == SDLK_F2) {
                if (!sdl_rebuild(532, 300, window, renderer, &texture)) {
                    result = 1;
                    goto deinit;
                }
            } else if (sym == SDLK_F3) {
                if (!sdl_rebuild(480, 320, window, renderer, &texture)) {
                    result = 1;
                    goto deinit;
                }
            } else if (sym == SDLK_F4) {
                if (!sdl_rebuild(480, 800, window, renderer, &texture)) {
                    result = 1;
                    goto deinit;
                }
            } else if (sym == SDLK_F5) {
                if (!sdl_rebuild(720, 720, window, renderer, &texture)) {
                    result = 1;
                    goto deinit;
                }
            }
        }
        uint32_t now = SDL_GetTicks();
        lv_tick_inc(now - last_tick);
        last_tick = now;
        lv_timer_handler();
        if (live && ps_app_model_sync(&s_model, &s_session, ps_now_ms(), &last_sequence, &last_link,
                                      &last_stale)) {
            ps_ui_set_model(&s_model);
        }
        if (s_dirty) {
            s_dirty = false;
            SDL_UpdateTexture(texture, NULL, s_fb, s_w * 2);
            SDL_RenderClear(renderer);
            SDL_RenderCopy(renderer, texture, NULL, NULL);
            SDL_RenderPresent(renderer);
        }
        SDL_Delay(5);
    }

deinit:
    lv_deinit();
cleanup:
    if (live) {
        ps_session_shutdown(&s_session);
    }
    if (texture)
        SDL_DestroyTexture(texture);
    if (renderer)
        SDL_DestroyRenderer(renderer);
    if (window)
        SDL_DestroyWindow(window);
    SDL_Quit();
    free(s_fb);
    return result;
}
#endif

int main(int argc, char **argv) {
    const char *url = NULL;
    bool allow_control = false;
    int index;
    if (argc > 1 && strcmp(argv[1], "--snapshot") == 0)
        return run_snapshot(argc, argv);
    for (index = 1; index < argc; index++) {
        if (strcmp(argv[index], "--url") == 0 && index + 1 < argc) {
            url = argv[++index];
        } else if (strcmp(argv[index], "--allow-control") == 0) {
            allow_control = true;
        } else {
            fprintf(stderr, "usage: %s [--url http://host:port] [--allow-control]\n", argv[0]);
            return 2;
        }
    }
    if (allow_control && (url == NULL || url[0] == '\0')) {
        fprintf(stderr, "--allow-control requires --url\n");
        return 2;
    }
#ifdef PS_SIM_HAVE_SDL
    return run_interactive(url, allow_control);
#else
    (void)url;
    (void)allow_control;
    fprintf(stderr, "built without SDL2; use --snapshot <view> <WxH> <dark|light> <out.png>\n");
    return 2;
#endif
}
