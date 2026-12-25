/*
 * Purpose: SDL2 interactive preview plus headless RGB565 snapshot CLI for PicoScreen.
 * Ownership: Owns the LVGL display, framebuffer, and optional SDL window.
 * Threading: Single-threaded event/render loop.
 * Lifetime: Framebuffer is malloc'd per size and freed on resize/exit.
 * Related: sim/ps_mock.c, ui/ps_ui.h, ui/ps_ui_png.h
 */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "lvgl.h"

#include "core/ps_budget.h"
#include "core/ps_time.h"
#include "net/ps_session.h"

#include "ui/ps_ui_png.h"

#include "ui/ps_ui.h"
#include "ui/ps_ui_intent.h"
#include "ui/screens/ps_modals.h"

#include "app/ps_app_sync.h"
#include "ps_mock.h"
#include "ps_sim_cli.h"
#include "ps_sim_display.h"

#ifdef PS_SIM_HAVE_SDL
#include <SDL.h>
#endif

#ifdef PS_SIM_HAVE_SDL
static void reapply(bool printing, bool full_caps) {
    ps_ui_m3_mode_t theme = ps_sim_model.theme;
    uint32_t seed = ps_sim_model.seed;
    ps_mock_fill(&ps_sim_model, printing, full_caps);
    ps_sim_model.theme = theme;
    ps_sim_model.seed = seed;
    ps_ui_set_model(&ps_sim_model);
    ps_ui_rebuild();
}

static bool sdl_rebuild(int32_t w, int32_t h, SDL_Window *window, SDL_Renderer *renderer,
                        SDL_Texture **texture) {
    if (!ps_sim_display_create(w, h))
        return false;
    SDL_SetWindowSize(window, w, h);
    if (*texture)
        SDL_DestroyTexture(*texture);
    *texture =
        SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGB565, SDL_TEXTUREACCESS_STREAMING, w, h);
    if (!*texture)
        return false;
    ps_ui_build(lv_screen_active(), &ps_sim_model);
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
            s_session.command_completed = ps_ui_intent_command_completed;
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
                              SDL_WINDOWPOS_CENTERED, ps_sim_width, ps_sim_height, 0);
    if (!window) {
        fprintf(stderr, "SDL_CreateWindow: %s\n", SDL_GetError());
        goto cleanup;
    }
    renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_SOFTWARE);
    texture = renderer ? SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGB565,
                                           SDL_TEXTUREACCESS_STREAMING, ps_sim_width, ps_sim_height)
                       : NULL;
    if (!renderer || !texture) {
        fprintf(stderr, "SDL setup failed: %s\n", SDL_GetError());
        goto cleanup;
    }

    lv_init();
    if (!ps_sim_display_create(ps_sim_width, ps_sim_height))
        goto deinit;
    result = 0;
    if (live) {
        memset(&ps_sim_model, 0, sizeof(ps_sim_model));
        ps_sim_model.theme = PS_UI_M3_MODE_DARK;
        ps_sim_model.motion_level = ps_tier_current()->motion;
        ps_sim_model.animations = ps_sim_model.motion_level != PS_MOTION_OFF;
    } else {
        ps_mock_fill(&ps_sim_model, false, true);
    }
    ps_ui_init();
    ps_ui_build(lv_screen_active(), &ps_sim_model);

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
                ps_sim_dirty = true;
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
                ps_sim_model.theme = ps_sim_model.theme == PS_UI_M3_MODE_DARK ? PS_UI_M3_MODE_LIGHT
                                                                              : PS_UI_M3_MODE_DARK;
                ps_ui_set_model(&ps_sim_model);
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
        if (live && ps_app_model_sync(&ps_sim_model, &s_session, ps_now_ms(), &last_sequence,
                                      &last_link, &last_stale)) {
            ps_ui_set_model(&ps_sim_model);
        }
        if (ps_sim_dirty) {
            ps_sim_dirty = false;
            SDL_UpdateTexture(texture, NULL, ps_sim_fb, ps_sim_width * 2);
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
    free(ps_sim_fb);
    return result;
}
#endif

int main(int argc, char **argv) {
    const char *url = NULL;
    bool allow_control = false;
    int index;
    if (argc > 1 && strcmp(argv[1], "--snapshot") == 0)
        return ps_sim_run_snapshot(argc, argv);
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
