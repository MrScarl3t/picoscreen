/*
 * Purpose: Tests layout.toml parsing, hw_guard AST, tile isolation, and breakpoints.
 * Ownership: Test owns transient files and removes them.
 * Threading: Single-threaded.
 * Lifetime: Fixed buffers on the stack only.
 * Related: layout/ps_layout.h, layout/ps_hw_guard.h, layout/ps_breakpoint.h
 */
#include <stdio.h>
#include <string.h>

#include "layout/ps_breakpoint.h"
#include "layout/ps_hw_guard.h"
#include "layout/ps_layout.h"
#include "ps_test_util.h"

static ps_guard_ctx ctx_full(void) {
    ps_guard_ctx ctx = {0};
    ctx.caps = PS_CAP_EXTRUDER | PS_CAP_HEATER_BED | PS_CAP_CHAMBER | PS_CAP_MMU;
    ctx.toolheads = 1;
    ctx.firmware = PS_FIRMWARE_KLIPPER;
    return ctx;
}

static void test_guards(void) {
    ps_guard_ctx ctx = ctx_full();
    PS_CHECK(ps_guard_text_eval("always", &ctx));
    PS_CHECK(ps_guard_text_eval("has(extruder)", &ctx));
    PS_CHECK(!ps_guard_text_eval("has(camera)", &ctx));
    PS_CHECK(ps_guard_text_eval("not(has(camera))", &ctx));
    PS_CHECK(ps_guard_text_eval("all(has(extruder),has(bed))", &ctx));
    PS_CHECK(ps_guard_text_eval("all(all(has(extruder),has(bed)),any(has(mmu)))", &ctx));
    PS_CHECK(
        !ps_guard_text_eval("all(all(all(has(extruder),has(bed)),has(mmu)),has(camera))", &ctx));
    PS_CHECK(!ps_guard_text_eval("all(has(extruder),has(camera))", &ctx));
    PS_CHECK(ps_guard_text_eval("any(has(camera),has(mmu))", &ctx));
    PS_CHECK(ps_guard_text_eval("toolheads>=1", &ctx));
    PS_CHECK(!ps_guard_text_eval("toolheads>=2", &ctx));
    PS_CHECK(ps_guard_text_eval("firmware==klipper", &ctx));
    PS_CHECK(!ps_guard_text_eval("firmware==kalico", &ctx));
    PS_CHECK(!ps_guard_text_eval("has(unknown)", &ctx));
    PS_CHECK(!ps_guard_text_eval("bogus(1)", &ctx));
    PS_CHECK(!ps_guard_text_eval("all(has(extruder)", &ctx));
    PS_CHECK(!ps_guard_text_eval("", &ctx));

    ps_guard bad;
    PS_CHECK(!ps_guard_parse(&bad, "has("));
    PS_CHECK(!ps_guard_eval(&bad, &ctx));

    ctx.toolheads = 2;
    PS_CHECK(ps_guard_text_eval("toolheads>=2", &ctx));
    PS_CHECK(ps_guard_text_eval("has(toolhead)", &ctx));
    ctx.firmware = PS_FIRMWARE_KALICO;
    PS_CHECK(ps_guard_text_eval("firmware==kalico", &ctx));
}

static void test_defaults(void) {
    ps_layout layout;
    ps_layout_default(&layout);
    PS_CHECK(layout.count == 11);
    PS_CHECK(layout.valid);
    for (uint8_t i = 0; i < layout.count; i++)
        for (uint8_t j = i + 1; j < layout.count; j++)
            PS_CHECK(strcmp(layout.tiles[i].id, layout.tiles[j].id) != 0);
    PS_CHECK(strcmp(layout.tiles[0].id, "quick") == 0);
    PS_CHECK(ps_layout_find(&layout, "light") != NULL);
    PS_CHECK(ps_widget_known("chamber"));
    PS_CHECK(!ps_widget_known("not_a_widget"));
}

static void test_parse_and_isolation(void) {
    static const char text[] = "version = 1\n"
                               "rotation = 90\n"
                               "\n[[tile]]\n"
                               "id = \"light\"\n"
                               "visible = false\n"
                               "guard = \"always\"\n"
                               "\n[[tile]]\n"
                               "id = \"warp_drive\"\n"
                               "visible = true\n"
                               "guard = \"has(camera)\"\n";
    ps_layout layout;
    PS_CHECK(ps_layout_parse(&layout, text));
    PS_CHECK(layout.count == 2);
    PS_CHECK(layout.rotation == 90);
    PS_CHECK(!layout.tiles[0].visible);
    PS_CHECK(layout.tiles[0].known);
    PS_CHECK(!layout.tiles[1].known);

    ps_guard_ctx ctx = ctx_full();
    PS_CHECK(!ps_layout_tile_active(&layout.tiles[0], &ctx));
    PS_CHECK(!ps_layout_tile_active(&layout.tiles[1], &ctx));

    PS_CHECK(!ps_layout_parse(&layout, "[[tile]]\nvisible = true\n"));
    PS_CHECK(!ps_layout_parse(&layout, "[[tile]]\nid = \"light\"\n= broken\n"));

    static const char duplicate[] = "[[tile]]\n"
                                    "id = \"light\"\n"
                                    "\n[[tile]]\n"
                                    "id = \"light\"\n";
    PS_CHECK(!ps_layout_parse(&layout, duplicate));
    PS_CHECK(!layout.valid);

    PS_CHECK(!ps_layout_parse(&layout, "[[tile]]\nid = \"light\"\nvisible = flase\n"));
    PS_CHECK(!ps_layout_parse(&layout, "bogus = 1\n[[tile]]\nid = \"light\"\n"));
    PS_CHECK(!ps_layout_parse(&layout, "[[tile]]\nid = \"light\"\nbogus = 1\n"));
    PS_CHECK(!ps_layout_parse(&layout, "[[tile]]\nid = \"light\"\nid = \"graph\"\n"));
    PS_CHECK(
        !ps_layout_parse(&layout, "[[tile]]\nid = \"light\"\nvisible = true\nvisible = false\n"));
}

static void test_reorder_persist(void) {
    ps_layout layout;
    ps_layout_default(&layout);
    PS_CHECK(ps_layout_move(&layout, 6, 3));
    PS_CHECK(strcmp(layout.tiles[3].id, "alerts") == 0);
    PS_CHECK(ps_layout_swap(&layout, 0, 1));
    PS_CHECK(strcmp(layout.tiles[0].id, "graph") == 0);
    PS_CHECK(ps_layout_set_visible(&layout, "colors", false));

    const char *path = "test-layout-m2b.toml";
    PS_CHECK(ps_layout_write_atomic(&layout, path));
    ps_layout loaded;
    PS_CHECK(ps_layout_load(&loaded, path));
    remove(path);
    PS_CHECK(loaded.count == layout.count);
    PS_CHECK(strcmp(loaded.tiles[0].id, "graph") == 0);
    PS_CHECK(strcmp(loaded.tiles[3].id, "alerts") == 0);
    const ps_layout_tile *colors = ps_layout_find(&loaded, "colors");
    PS_CHECK(colors && !colors->visible);
    PS_CHECK(loaded.rotation == layout.rotation);

    const char *escaped_path = "test-layout-escaped.toml";
    const char *tricky = "has(\"camera\")\\path";
    strcpy(layout.tiles[0].guard_text, tricky);
    PS_CHECK(ps_layout_write_atomic(&layout, escaped_path));
    ps_layout escaped;
    PS_CHECK(!ps_layout_load(&escaped, escaped_path));
    strcpy(layout.tiles[0].id, "unknown_tile");
    PS_CHECK(ps_layout_write_atomic(&layout, escaped_path));
    PS_CHECK(ps_layout_load(&escaped, escaped_path));
    remove(escaped_path);
    PS_CHECK(strcmp(escaped.tiles[0].guard_text, tricky) == 0);
}

static void test_physical_metrics(void) {
    float ppi = 0.0f;
    int32_t scale = 0;
    int32_t scaled;
    PS_CHECK(ps_layout_screen_diagonal_tenths(0, 532, 300) == 35);
    PS_CHECK(ps_layout_screen_diagonal_tenths(0, 300, 532) == 35);
    PS_CHECK(ps_layout_screen_diagonal_tenths(0, 800, 480) == 43);
    PS_CHECK(ps_layout_screen_diagonal_tenths(0, 480, 800) == 43);
    PS_CHECK(ps_layout_screen_diagonal_tenths(0, 1024, 600) == 70);
    PS_CHECK(ps_layout_screen_diagonal_tenths(0, 1280, 720) == 70);
    PS_CHECK(ps_layout_screen_diagonal_tenths(50, 532, 300) == 50);
    PS_CHECK(ps_layout_screen_diagonal_tenths(0, 0, 0) == 35);

    PS_CHECK(ps_layout_scale_pct(532, 300, 35) == 78);
    PS_CHECK(ps_layout_scale_pct(532, 300, 63) == 78);
    PS_CHECK(ps_layout_scale_pct(300, 532, 63) == 78);
    scaled = ps_layout_scale_pct(800, 480, 43);
    PS_CHECK(scaled == 124);
    PS_CHECK(ps_layout_scale_pct(800, 480, 0) == scaled);
    PS_CHECK(ps_layout_scale_pct(480, 800, 43) == scaled);
    PS_CHECK(ps_layout_scale_pct(1024, 600, 70) >= 95 && ps_layout_scale_pct(1024, 600, 70) <= 100);
    PS_CHECK(ps_layout_scale_pct(200, 150, 70) == 78);
    PS_CHECK(ps_layout_scale_pct(3840, 2160, 35) == 130);
    PS_CHECK(ps_layout_scale_pct(0, 0, 35) == 100);

    ps_layout_physical_metrics(532, 300, 35, &ppi, &scale);
    PS_CHECK(ppi > 174.0f && ppi < 175.0f);
    PS_CHECK(scale == 78);
    ps_layout_physical_metrics(800, 480, 43, &ppi, &scale);
    PS_CHECK(ppi > 216.0f && ppi < 218.0f);
    PS_CHECK(scale == 124);
    ps_layout_physical_metrics(0, 0, 35, &ppi, &scale);
    PS_CHECK(ppi == 0.0f && scale == 100);
    ps_layout_physical_metrics(532, 300, 35, NULL, NULL);
}

static void test_breakpoints(void) {
    PS_CHECK(ps_breakpoint_resolve(532, 300) == PS_BP_COMPACT);
    PS_CHECK(ps_breakpoint_resolve(480, 320) == PS_BP_COMPACT);
    PS_CHECK(ps_breakpoint_resolve(800, 480) == PS_BP_LANDSCAPE);
    PS_CHECK(ps_breakpoint_resolve(480, 800) == PS_BP_PORTRAIT);
    PS_CHECK(ps_breakpoint_resolve(720, 720) == PS_BP_SQUARE);
    PS_CHECK(ps_breakpoint_resolve(1024, 600) == PS_BP_LARGE);
    PS_CHECK(ps_breakpoint_resolve(360, 640) == PS_BP_TINY);
    PS_CHECK(ps_breakpoint_resolve(320, 240) == PS_BP_TINY);
    PS_CHECK(!ps_breakpoint_bottom_nav(PS_BP_LANDSCAPE));
    PS_CHECK(ps_breakpoint_bottom_nav(PS_BP_PORTRAIT));
    PS_CHECK(!ps_breakpoint_bottom_nav(PS_BP_SQUARE));
    PS_CHECK(ps_breakpoint_compact(PS_BP_COMPACT));
    PS_CHECK(!ps_breakpoint_compact(PS_BP_LANDSCAPE));
    PS_CHECK(strcmp(ps_breakpoint_name(PS_BP_SQUARE), "square") == 0);
}

int main(void) {
    test_guards();
    test_defaults();
    test_parse_and_isolation();
    test_reorder_persist();
    test_physical_metrics();
    test_breakpoints();
    return ps_test_report("layout");
}
