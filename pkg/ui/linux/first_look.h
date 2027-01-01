// fm: what an X11 window shows until the GPU draws its first frame, which takes up to a second. The X
// server paints it by itself, as the window's background.
#pragma once

#define FIRST_LOOK_MOST 512u

typedef struct { float x, y, w, h; uint32_t rgb; } LookRect;

static LookRect g_look[FIRST_LOOK_MOST];
static uint32_t g_look_n;  // 0 is the black of any other window.

// Lines of `X Y W H RRGGBB` in points. The first one is the ground, and its size doesn't matter.
uint64_t blood_ui_first_look(const uint8_t *text, uint64_t len) {
    g_look_n = 0u;
    char line[96];
    for (uint64_t i = 0u; i < len && g_look_n < FIRST_LOOK_MOST;) {
        uint32_t n = 0u;
        for (; i < len && text[i] != '\n'; i++) if (n + 1u < sizeof(line)) line[n++] = (char)text[i];
        i++;
        line[n] = '\0';
        LookRect r;
        // Whole numbers only: a fraction's point or comma would depend on the system's language.
        int x, y, w, h;
        if (sscanf(line, "%d %d %d %d %x", &x, &y, &w, &h, &r.rgb) != 5) continue;
        r.x = (float)x; r.y = (float)y; r.w = (float)w; r.h = (float)h;
        g_look[g_look_n++] = r;
    }
    return g_look_n;
}

static void first_look_show(xcb_connection_t *c, xcb_window_t win, uint8_t depth, uint16_t pw, uint16_t ph, float scale) {
    if (g_look_n < 2u || depth < 24u) return;
    xcb_pixmap_t pic = xcb_generate_id(c);
    xcb_gcontext_t gc = xcb_generate_id(c);
    xcb_create_pixmap(c, depth, pic, win, pw, ph);
    xcb_create_gc(c, gc, pic, 0u, NULL);
    for (uint32_t i = 0u; i < g_look_n; i++) {
        const LookRect *r = &g_look[i];
        xcb_change_gc(c, gc, XCB_GC_FOREGROUND, &r->rgb);
        xcb_rectangle_t at = i == 0u ? (xcb_rectangle_t){ 0, 0, pw, ph }
            : (xcb_rectangle_t){ (int16_t)(r->x * scale), (int16_t)(r->y * scale), (uint16_t)(r->w * scale), (uint16_t)(r->h * scale) };
        xcb_poly_fill_rectangle(c, pic, gc, 1u, &at);
    }
    xcb_change_window_attributes(c, win, XCB_CW_BACK_PIXMAP, &pic);
    xcb_free_gc(c, gc);
    xcb_free_pixmap(c, pic);
}

// Once there are frames, only a growing window shows its background, and there a picture would be wrong.
static void first_look_end(xcb_connection_t *c, xcb_window_t win) {
    if (g_look_n == 0u) return;
    xcb_change_window_attributes(c, win, XCB_CW_BACK_PIXEL, &g_look[0].rgb);
    xcb_flush(c);
    g_look_n = 0u;
}
