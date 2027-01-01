// fm: the name that follows the pointer while files are dragged over other programs. It is a small
// window of its own, because nothing drawn in the program's window shows past its edge.
#include <fontconfig/fontconfig.h>
#include <ft2build.h>
#include FT_FREETYPE_H

typedef struct DragLabel {
    xcb_window_t   win;
    xcb_colormap_t cmap;
    xcb_gcontext_t gc;
    int            w, h;
    uint8_t        depth;
    uint8_t       *ink;     // text coverage, w * h
    bool           shown, ready;
} DragLabel;

static DragLabel g_drag_label;

static void drag_label_drop(LinuxShell *s) {
    DragLabel *l = &g_drag_label;
    if (l->win) {
        xcb_free_gc(s->xcb, l->gc);
        xcb_destroy_window(s->xcb, l->win);
        if (l->cmap) xcb_free_colormap(s->xcb, l->cmap);
        xcb_flush(s->xcb);
    }
    free(l->ink);
    *l = (DragLabel){0};
}

// The first file's name out of "copy\nfile:///a/b\n...", as code points, and " +N" for the others.
static size_t drag_label_text(const uint8_t *list, size_t len, uint32_t *out, size_t cap) {
    const uint8_t *nl = memchr(list, '\n', len);
    if (!nl) return 0u;
    const uint8_t *p = nl + 1, *end = list + len, *stop = memchr(p, '\n', (size_t)(end - p));
    if (!stop) stop = end;
    size_t others = 0u;
    for (const uint8_t *q = stop; q + 1 < end; q++) if (*q == '\n') others++;
    for (const uint8_t *q = p; q + 1 < stop; q++) if (*q == '/') p = q + 1;
    char name[1024];
    size_t n = 0u;
    while (p < stop && n + 1u < sizeof(name)) {
        unsigned byte = 0u;
        char hex[3] = { 0 };
        if (*p == '%' && stop - p > 2) { hex[0] = (char)p[1]; hex[1] = (char)p[2]; }
        if (hex[0] && sscanf(hex, "%2x", &byte) == 1) { name[n++] = (char)byte; p += 3; }
        else name[n++] = (char)*p++;
    }
    size_t k = 0u, limit = 28u;
    for (size_t i = 0u; i < n && k < cap;) {
        FcChar32 ch = 0u;
        int used = FcUtf8ToUcs4((const FcChar8 *)name + i, &ch, (int)(n - i));
        if (used <= 0) { used = 1; ch = 0xFFFDu; }
        i += (size_t)used;
        if (k == limit) { out[k - 1u] = 0x2026u; break; }
        out[k++] = ch;
    }
    if (others > 0u) {
        char more[24];
        int m = snprintf(more, sizeof(more), "  +%zu", others);
        for (int i = 0; i < m && k < cap; i++) out[k++] = (uint32_t)more[i];
    }
    return k;
}

// Lays the text out and keeps its coverage. False when there is no font to draw with.
static bool drag_label_render(DragLabel *l, const uint32_t *text, size_t n, float scale) {
    FT_Library ft = NULL;
    if (FT_Init_FreeType(&ft) != 0) return false;
    // A font for exactly these letters, so names in any script show.
    FcCharSet *set = FcCharSetCreate();
    for (size_t i = 0u; i < n; i++) FcCharSetAddChar(set, text[i]);
    FcPattern *want = FcNameParse((const FcChar8 *)"sans:semibold");
    FcPatternAddCharSet(want, FC_CHARSET, set);
    FcConfigSubstitute(NULL, want, FcMatchPattern);
    FcDefaultSubstitute(want);
    FcResult res = FcResultNoMatch;
    FcPattern *got = FcFontMatch(NULL, want, &res);
    FcChar8 *path = NULL;
    int index = 0;
    FT_Face face = NULL;
    if (got) {
        (void)FcPatternGetInteger(got, FC_INDEX, 0, &index);
        if (FcPatternGetString(got, FC_FILE, 0, &path) == FcResultMatch) (void)FT_New_Face(ft, (const char *)path, index, &face);
    }
    bool ok = false;
    if (face && FT_Set_Pixel_Sizes(face, 0u, (FT_UInt)lroundf(13.0f * scale)) == 0) {
        int pad = (int)lroundf(10.0f * scale), width = 0;
        for (size_t i = 0u; i < n; i++) if (FT_Load_Char(face, text[i], FT_LOAD_DEFAULT) == 0) width += (int)(face->glyph->advance.x >> 6);
        l->w = width + 2 * pad;
        l->h = (int)lroundf(28.0f * scale);
        l->ink = calloc((size_t)l->w * (size_t)l->h, 1u);
        int base = l->h / 2 + (int)lroundf(4.6f * scale), x = pad;
        for (size_t i = 0u; l->ink && i < n; i++) {
            if (FT_Load_Char(face, text[i], FT_LOAD_RENDER) != 0) continue;
            const FT_Bitmap *b = &face->glyph->bitmap;
            for (int r = 0; b->pixel_mode == FT_PIXEL_MODE_GRAY && r < (int)b->rows; r++) {
                for (int c = 0; c < (int)b->width; c++) {
                    int px = x + face->glyph->bitmap_left + c, py = base - face->glyph->bitmap_top + r;
                    if (px < 0 || py < 0 || px >= l->w || py >= l->h) continue;
                    uint8_t v = b->buffer[r * b->pitch + c], *at = &l->ink[py * l->w + px];
                    if (v > *at) *at = v;
                }
            }
            x += (int)(face->glyph->advance.x >> 6);
        }
        ok = l->ink != NULL;
    }
    if (face) FT_Done_Face(face);
    if (got) FcPatternDestroy(got);
    FcPatternDestroy(want);
    FcCharSetDestroy(set);
    FT_Done_FreeType(ft);
    return ok;
}

// Blue when the program under the pointer takes the files, grey when it doesn't.
static void drag_label_paint(LinuxShell *s, float scale) {
    DragLabel *l = &g_drag_label;
    uint32_t *px = malloc((size_t)l->w * (size_t)l->h * 4u);
    if (!px) return;
    const uint8_t back[3] = { l->ready ? 0x4cu : 0x5au, l->ready ? 0x8du : 0x5fu, l->ready ? 0xffu : 0x68u };
    float r = 7.0f * scale;
    for (int y = 0; y < l->h; y++) {
        for (int x = 0; x < l->w; x++) {
            float dx = fmaxf(fmaxf(r - ((float)x + 0.5f), ((float)x + 0.5f) - ((float)l->w - r)), 0.0f);
            float dy = fmaxf(fmaxf(r - ((float)y + 0.5f), ((float)y + 0.5f) - ((float)l->h - r)), 0.0f);
            float a = l->depth == 32u ? fminf(fmaxf(r - sqrtf(dx * dx + dy * dy) + 0.5f, 0.0f), 1.0f) : 1.0f;
            float t = (float)l->ink[y * l->w + x] / 255.0f;
            uint32_t v = (uint32_t)lroundf(a * 255.0f) << 24;
            for (int c = 0; c < 3; c++) v |= (uint32_t)lroundf(a * ((float)back[c] * (1.0f - t) + 255.0f * t)) << (16 - 8 * c);
            px[y * l->w + x] = v;
        }
    }
    xcb_put_image(s->xcb, XCB_IMAGE_FORMAT_Z_PIXMAP, l->win, l->gc, (uint16_t)l->w, (uint16_t)l->h, 0, 0, 0u, l->depth,
                  (uint32_t)(l->w * l->h * 4), (const uint8_t *)px);
    free(px);
}

static void drag_label_make(LinuxShell *s, const uint8_t *list, size_t len, float scale) {
    DragLabel *l = &g_drag_label;
    drag_label_drop(s);
    uint32_t text[64];
    size_t n = drag_label_text(list, len, text, 64u);
    if (n == 0u || !drag_label_render(l, text, n, scale)) { drag_label_drop(s); return; }
    xcb_screen_t *scr = NULL;
    for (xcb_screen_iterator_t it = xcb_setup_roots_iterator(xcb_get_setup(s->xcb)); it.rem; xcb_screen_next(&it)) {
        if (it.data->root == s->xroot) scr = it.data;
    }
    if (!scr) { drag_label_drop(s); return; }
    xcb_visualid_t visual = scr->root_visual;
    l->depth = scr->root_depth;
    for (xcb_depth_iterator_t d = xcb_screen_allowed_depths_iterator(scr); d.rem; xcb_depth_next(&d)) {
        if (d.data->depth != 32u) continue;
        for (xcb_visualtype_iterator_t v = xcb_depth_visuals_iterator(d.data); v.rem; xcb_visualtype_next(&v)) {
            if (v.data->_class == XCB_VISUAL_CLASS_TRUE_COLOR && v.data->red_mask == 0xFF0000u) { visual = v.data->visual_id; l->depth = 32u; break; }
        }
    }
    if (l->depth != 24u && l->depth != 32u) { drag_label_drop(s); return; }
    l->cmap = xcb_generate_id(s->xcb);
    xcb_create_colormap(s->xcb, XCB_COLORMAP_ALLOC_NONE, l->cmap, s->xroot, visual);
    l->win = xcb_generate_id(s->xcb);
    uint32_t vals[4] = { 0u, 0u, 1u, l->cmap };
    xcb_create_window(s->xcb, l->depth, l->win, s->xroot, -4000, -4000, (uint16_t)l->w, (uint16_t)l->h, 0u, XCB_WINDOW_CLASS_INPUT_OUTPUT,
                      visual, XCB_CW_BACK_PIXEL | XCB_CW_BORDER_PIXEL | XCB_CW_OVERRIDE_REDIRECT | XCB_CW_COLORMAP, vals);
    xcb_atom_t type = intern(s->xcb, "_NET_WM_WINDOW_TYPE"), dnd = intern(s->xcb, "_NET_WM_WINDOW_TYPE_DND");
    xcb_change_property(s->xcb, XCB_PROP_MODE_REPLACE, l->win, type, XCB_ATOM_ATOM, 32u, 1u, &dnd);
    l->gc = xcb_generate_id(s->xcb);
    xcb_create_gc(s->xcb, l->gc, l->win, 0u, NULL);
}

// Goes beside the pointer, never under it: the search for the drop target must not find it.
static void drag_label_move(LinuxShell *s, bool show, int16_t x, int16_t y, float scale) {
    DragLabel *l = &g_drag_label;
    if (!l->win) return;
    if (!show) {
        if (l->shown) xcb_unmap_window(s->xcb, l->win);
        l->shown = false;
        return;
    }
    uint32_t at[3] = { (uint32_t)(x + (int)lroundf(14.0f * scale)), (uint32_t)(y + (int)lroundf(10.0f * scale)), XCB_STACK_MODE_ABOVE };
    xcb_configure_window(s->xcb, l->win, XCB_CONFIG_WINDOW_X | XCB_CONFIG_WINDOW_Y | XCB_CONFIG_WINDOW_STACK_MODE, at);
    if (!l->shown) {
        xcb_map_window(s->xcb, l->win);
        l->shown = true;
        drag_label_paint(s, scale);
    }
}

static void drag_label_ready(LinuxShell *s, bool ready, float scale) {
    DragLabel *l = &g_drag_label;
    if (l->ready == ready) return;
    l->ready = ready;
    if (l->win && l->shown) { drag_label_paint(s, scale); xcb_flush(s->xcb); }
}
