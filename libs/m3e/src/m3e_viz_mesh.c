/*
 * Purpose: isometric up-to-9x9 bed-mesh visualisation with per-cell height colouring.
 * Ownership: mesh state is allocated by the widget and freed on LV_EVENT_DELETE.
 * Thread/reentrancy: single UI thread only; point updates invalidate the widget.
 * Allocation/lifetime: one fixed state block per mesh, no per-frame allocation.
 * Related: m3e_tokens, m3e_color, m3e_viz.h.
 */
#include "m3e/m3e_viz.h"

#include "m3e/m3e_tokens.h"
#include "m3e_color.h"

#include <math.h>

#define M3E_MESH_MAX 9

typedef struct {
    int32_t cols;
    int32_t rows;
    float z[M3E_MESH_MAX][M3E_MESH_MAX];
    float zmin;
    float zmax;
    bool has_data;
} mesh_state_t;

static void mesh_delete(lv_event_t *e) {
    mesh_state_t *st = lv_event_get_user_data(e);
    if (st)
        lv_free(st);
}

static float mesh_norm(const mesh_state_t *st, float z) {
    double span = (double)st->zmax - (double)st->zmin;
    if (!(span > 1e-6) || !isfinite(span))
        return 0.5f;
    double t = ((double)z - (double)st->zmin) / span;
    if (!isfinite(t))
        return 0.5f;
    if (t < 0.0)
        t = 0.0;
    if (t > 1.0)
        t = 1.0;
    return (float)t;
}

static void mesh_point(const mesh_state_t *st, int32_t c, int32_t r, int32_t ox, int32_t oy,
                       int32_t cw, int32_t ch, int32_t zh, lv_point_precise_t *p) {
    float t = mesh_norm(st, st->z[r][c]);
    p->x = ox + (c - r) * cw;
    p->y = oy + (c + r) * ch - (int32_t)(t * zh);
}

static int32_t mesh_height_scale(const mesh_state_t *st, int32_t rise, int32_t max_height) {
    float steepest = 0.0f;
    for (int32_t r = 0; r < st->rows; r++) {
        for (int32_t c = 0; c < st->cols; c++) {
            float z = mesh_norm(st, st->z[r][c]);
            if (c + 1 < st->cols)
                steepest = fmaxf(steepest, mesh_norm(st, st->z[r][c + 1]) - z);
            if (r + 1 < st->rows)
                steepest = fmaxf(steepest, mesh_norm(st, st->z[r + 1][c]) - z);
        }
    }
    /* Leave a visible projected gap between neighboring rows even at steep peaks. */
    int32_t max_step = rise - (rise + 2) / 3;
    if (steepest * (float)max_height > (float)max_step)
        return (int32_t)((float)max_step / steepest);
    return max_height;
}

static void mesh_draw(lv_event_t *e) {
    lv_obj_t *obj = lv_event_get_target(e);
    mesh_state_t *st = lv_obj_get_user_data(obj);
    lv_layer_t *layer = lv_event_get_layer(e);
    if (!st || !layer)
        return;

    int32_t w = lv_obj_get_content_width(obj);
    int32_t h = lv_obj_get_content_height(obj);
    if (w <= 0 || h <= 0)
        return;

    int32_t cw = (w - 12) / (st->cols + st->rows);
    if (cw < 6)
        cw = 6;
    if (cw > 18)
        cw = 18;
    int32_t ch = cw / 2;
    if (ch < 3)
        ch = 3;
    int32_t zh = mesh_height_scale(st, ch, h / 3);
    lv_area_t coords;
    lv_obj_get_content_coords(obj, &coords);
    int32_t ox = coords.x1 + w / 2;
    int32_t oy = coords.y1 + (h - (st->cols + st->rows) * ch) / 2 + zh / 2;

    uint32_t low = m3e_color_hex(M3E_ROLE_PRIMARY);
    uint32_t high = m3e_color_hex(M3E_ROLE_ERROR);

    for (int32_t r = 0; r < st->rows - 1; r++) {
        for (int32_t c = 0; c < st->cols - 1; c++) {
            lv_point_precise_t p00, p10, p11, p01;
            mesh_point(st, c, r, ox, oy, cw, ch, zh, &p00);
            mesh_point(st, c + 1, r, ox, oy, cw, ch, zh, &p10);
            mesh_point(st, c + 1, r + 1, ox, oy, cw, ch, zh, &p11);
            mesh_point(st, c, r + 1, ox, oy, cw, ch, zh, &p01);
            float avg =
                (st->z[r][c] + st->z[r][c + 1] + st->z[r + 1][c + 1] + st->z[r + 1][c]) / 4.0f;
            uint32_t rgb = m3e__blend(low, high, mesh_norm(st, avg));
            lv_color_t color = lv_color_hex(rgb);

            lv_draw_triangle_dsc_t tri;
            lv_draw_triangle_dsc_init(&tri);
            tri.base.obj = obj;
            tri.color = color;
            tri.opa = LV_OPA_COVER;
            tri.p[0] = p00;
            tri.p[1] = p10;
            tri.p[2] = p11;
            lv_draw_triangle(layer, &tri);
            tri.p[0] = p00;
            tri.p[1] = p11;
            tri.p[2] = p01;
            lv_draw_triangle(layer, &tri);
        }
    }

    lv_draw_line_dsc_t line;
    lv_draw_line_dsc_init(&line);
    line.color = m3e_color(M3E_ROLE_OUTLINE_VARIANT);
    line.width = 1;
    line.opa = LV_OPA_70;
    for (int32_t r = 0; r < st->rows; r++) {
        for (int32_t c = 0; c < st->cols; c++) {
            lv_point_precise_t a, b;
            mesh_point(st, c, r, ox, oy, cw, ch, zh, &a);
            if (c + 1 < st->cols) {
                mesh_point(st, c + 1, r, ox, oy, cw, ch, zh, &b);
                line.p1 = a;
                line.p2 = b;
                lv_draw_line(layer, &line);
            }
            if (r + 1 < st->rows) {
                mesh_point(st, c, r + 1, ox, oy, cw, ch, zh, &b);
                line.p1 = a;
                line.p2 = b;
                lv_draw_line(layer, &line);
            }
        }
    }
}

lv_obj_t *m3e_mesh_create(lv_obj_t *parent, int32_t cols, int32_t rows) {
    if (cols < 2)
        cols = 2;
    if (rows < 2)
        rows = 2;
    if (cols > M3E_MESH_MAX)
        cols = M3E_MESH_MAX;
    if (rows > M3E_MESH_MAX)
        rows = M3E_MESH_MAX;

    lv_obj_t *mesh = lv_obj_create(parent);
    lv_obj_set_scrollable(mesh, false);
    lv_obj_set_size(mesh, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_bg_opa(mesh, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(mesh, 0, 0);
    lv_obj_set_style_pad_all(mesh, 0, 0);

    mesh_state_t *st = lv_malloc(sizeof(*st));
    if (!st)
        return mesh;
    lv_memset(st, 0, sizeof(*st));
    st->cols = cols;
    st->rows = rows;
    st->zmin = 0.0f;
    st->zmax = 0.0f;
    lv_obj_set_user_data(mesh, st);
    lv_obj_add_event_cb(mesh, mesh_delete, LV_EVENT_DELETE, st);
    lv_obj_add_event_cb(mesh, mesh_draw, LV_EVENT_DRAW_MAIN, NULL);
    return mesh;
}

void m3e_mesh_set_point(lv_obj_t *mesh, int32_t col, int32_t row, float z) {
    mesh_state_t *st = mesh ? lv_obj_get_user_data(mesh) : NULL;
    if (!st || !isfinite(z) || col < 0 || row < 0 || col >= st->cols || row >= st->rows)
        return;
    st->z[row][col] = z;
    if (!st->has_data || z < st->zmin)
        st->zmin = z;
    if (!st->has_data || z > st->zmax)
        st->zmax = z;
    st->has_data = true;
    lv_obj_invalidate(mesh);
}

void m3e_mesh_clear(lv_obj_t *mesh) {
    mesh_state_t *st = mesh ? lv_obj_get_user_data(mesh) : NULL;
    if (!st)
        return;
    lv_memset(st->z, 0, sizeof(st->z));
    st->zmin = 0.0f;
    st->zmax = 0.0f;
    st->has_data = false;
    lv_obj_invalidate(mesh);
}
