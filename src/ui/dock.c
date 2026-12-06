#define _WIN32_WINNT 0x0601
#define WINVER 0x0601
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <windowsx.h>
#include <shellapi.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <math.h>
#include "dock.h"
#include "overlay_gfx.h"
#include "../platform/shell_icons.h"
#include "../platform/app_log.h"
#include "../theme.h"
#include "../i18n.h"

#define DOCK_BAR_CLASS L"NovaDockBar"
#define DOCK_OVERLAY_CLASS L"NovaDockOverlay"
#define DOCK_ANIM_TIMER 8101
#define DOCK_HOLD_TIMER 8102
#define DOCK_HOLD_MS 320
#define DOCK_ICON_TEX_SZ 96
#define IDI_NOVA_RES 101

typedef struct DockSlot {
    NovaDockItem item;
    uint32_t *argb;
    int argb_sz;
    double scale;
    double target_scale;
    double cx;
    double cy;
    double size_px;
    RECT hit_rc; /* in bar_hwnd client coords */
} DockSlot;

struct NovaDock {
    HWND main_window;
    HWND bar_hwnd;
    HWND overlay_hwnd;
    NovaDockCallbacks cb;
    NovaDockConfig cfg;
    int dpi;
    HFONT body_font;
    HFONT small_font;
    wchar_t empty_hint[160];

    DockSlot slots[MAX_APPS];
    int count;

    int bar_x, bar_y, bar_w, bar_h;
    int overlay_pad_x, overlay_pad_top, overlay_extra_bot;
    int overlay_w, overlay_h;

    BOOL hovered;
    BOOL tracking_bar;
    BOOL tracking_overlay;
    BOOL cursor_verified_inside;
    BOOL paused_for_menu;
    BOOL window_active;
    BOOL timer_running;
    BOOL classes_registered;

    double mouse_x;
    double mouse_y;
    double expand_t;
    double scroll_offset;
    double max_scroll;
    double scroll_vel;
    int hover_index;
    int focused_index;

    /* Drag reorder state */
    BOOL left_down;
    BOOL drag_armed;
    BOOL dragging;
    int drag_from;
    int drag_insert;
    POINT drag_down_pt;
    POINT drag_pt;

    NovaSurface bar_surface;
    NovaSurface overlay_surface;
    NovaSurface text_scratch;

    LARGE_INTEGER qpc_freq;
    LARGE_INTEGER last_tick;
    BOOL has_last_tick;
    double last_frame_ms;
    double max_frame_ms;
    int frame_count;
};

static int d_px(const NovaDock *d, int v) {
    int dpi = (d && d->dpi > 0) ? d->dpi : 96;
    return MulDiv(v, dpi, 96);
}

static double d_clamp(double v, double lo, double hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

NovaDockConfig nova_dock_default_config(void) {
    NovaDockConfig c;
    c.floating = TRUE;
    c.fisheye = TRUE;
    c.edge_fade = TRUE;
    c.icon_size = NOVA_WORKSPACE_ICON_DEFAULT;
    c.max_scale_pct = 160;
    c.icon_gap = 10;
    c.edge_zone = 64;
    c.scroll_speed = 480;
    c.anim_speed_pct = 100;
    c.label_mode = NOVA_DOCK_LABEL_HOVER;
    c.anim_enabled = TRUE;
    return c;
}

static void dock_free_slots(NovaDock *d) {
    for (int i = 0; i < MAX_APPS; i++) {
        free(d->slots[i].argb);
        d->slots[i].argb = NULL;
        d->slots[i].argb_sz = 0;
    }
}

static uint32_t *dock_load_item_argb(const NovaDockItem *item, int tex_sz) {
    HICON owned = NULL;
    HICON icon = NULL;
    if (item->is_batch) {
        owned = (HICON)LoadImageW(GetModuleHandleW(NULL), MAKEINTRESOURCEW(IDI_NOVA_RES), IMAGE_ICON, tex_sz, tex_sz, 0);
        icon = owned;
    } else {
        wchar_t resolved[MAX_PATH];
        const wchar_t *target = item->target;
        if (!wcschr(target, L'\\') && SearchPathW(NULL, target, NULL, MAX_PATH, resolved, NULL)) {
            target = resolved;
        }
        owned = shell_icon_sized(target, tex_sz);
        icon = owned;
    }
    if (!icon) icon = LoadIconW(NULL, IDI_APPLICATION);
    uint32_t *pixels = nova_icon_to_argb(icon, tex_sz);
    if (owned) DestroyIcon(owned);
    return pixels;
}

static void dock_recompute_scroll_bounds(NovaDock *d) {
    if (!d) return;
    int base_px = d_px(d, d->cfg.icon_size);
    int gap_px = d_px(d, d->cfg.icon_gap);
    int pad_x = d_px(d, 14);
    double content_w = (double)pad_x * 2.0;
    if (d->count > 0) {
        content_w += (double)d->count * (double)base_px + (double)(d->count - 1) * (double)gap_px;
    }
    double vw = (double)(d->bar_w > 0 ? d->bar_w : 1);
    d->max_scroll = (content_w > vw) ? (content_w - vw) : 0.0;
    d->scroll_offset = d_clamp(d->scroll_offset, 0.0, d->max_scroll);
}

static double dock_start_x(const NovaDock *d) {
    if (!d) return 14.0;
    double pad_x = (double)d_px(d, 14);
    NovaTokens tok = nova_tokens();
    if (tok.is_apple && d->count > 0 && d->max_scroll <= 0.5) {
        double base_px = (double)d_px(d, d->cfg.icon_size);
        double gap_px = (double)d_px(d, d->cfg.icon_gap);
        double items_w = (double)d->count * base_px + (double)(d->count - 1) * gap_px;
        double centered = ((double)d->bar_w - items_w) * 0.5;
        return centered > pad_x ? centered : pad_x;
    }
    return pad_x;
}

static void dock_apple_tray_x_bounds(const NovaDock *d, int *out_l, int *out_r) {
    int l = 0, r = d ? d->bar_w : 0;
    NovaTokens tok = nova_tokens();
    if (d && tok.is_apple && d->count > 0 && d->max_scroll <= 0.5) {
        int pad = d_px(d, 13);
        int left_edge = (int)floor(d->slots[0].cx - d->slots[0].size_px * 0.5) - pad;
        int right_edge = (int)ceil(d->slots[d->count - 1].cx + d->slots[d->count - 1].size_px * 0.5) + pad;
        int min_w = d_px(d, 64);
        if (right_edge - left_edge < min_w) {
            int mid = (left_edge + right_edge) / 2;
            left_edge = mid - min_w / 2;
            right_edge = left_edge + min_w;
        }
        if (left_edge < 0) left_edge = 0;
        if (right_edge > d->bar_w) right_edge = d->bar_w;
        if (right_edge > left_edge + d_px(d, 36)) {
            l = left_edge;
            r = right_edge;
        }
    }
    if (out_l) *out_l = l;
    if (out_r) *out_r = r;
}

static void dock_layout_slots(NovaDock *d) {
    if (!d) return;
    dock_recompute_scroll_bounds(d);
    int n = d->count;
    if (n <= 0) {
        d->hover_index = -1;
        return;
    }
    NovaTokens tok = nova_tokens();
    double base_px = (double)d_px(d, d->cfg.icon_size);
    double gap_px = (double)d_px(d, d->cfg.icon_gap);
    double stride = base_px + gap_px;
    double pad_x = dock_start_x(d);
    double label_reserve = (d->cfg.label_mode == NOVA_DOCK_LABEL_ALWAYS) ? (double)d_px(d, 14) : 0.0;
    double top_y = (double)d_px(d, 6);
    if (d->cfg.label_mode == NOVA_DOCK_LABEL_ALWAYS) top_y = (double)d_px(d, 4);
    else if (tok.is_apple) top_y = max((double)d_px(d, 5), ((double)d->bar_h - base_px) * 0.5);
    else if (top_y + base_px + label_reserve > d->bar_h - d_px(d, 4)) {
        top_y = max((double)d_px(d, 4), (d->bar_h - base_px - label_reserve) * 0.5);
    }

    double sz[MAX_APPS], cx[MAX_APPS];
    BOOL any_zoom = FALSE;
    for (int i = 0; i < n; i++) {
        sz[i] = base_px * d->slots[i].scale;
        if (d->slots[i].scale > 1.002) any_zoom = TRUE;
    }

    if (!any_zoom) {
        for (int i = 0; i < n; i++) {
            cx[i] = pad_x + i * stride + base_px * 0.5 - d->scroll_offset;
        }
    } else {
        double u = (d->mouse_x - (pad_x + base_px * 0.5 - d->scroll_offset)) / stride;
        u = d_clamp(u, 0.0, (double)(n - 1));
        int k0 = (int)floor(u);
        if (k0 < 0) k0 = 0;
        if (k0 >= n) k0 = n - 1;
        int k1 = (k0 + 1 < n) ? (k0 + 1) : k0;
        double frac = u - (double)k0;
        double bu = pad_x + u * stride + base_px * 0.5 - d->scroll_offset;
        double w_pair = (k1 != k0) ? ((sz[k0] + sz[k1]) * 0.5 + gap_px) : 0.0;
        cx[k0] = bu - frac * w_pair;
        for (int i = k0 + 1; i < n; i++) {
            cx[i] = cx[i - 1] + (sz[i - 1] + sz[i]) * 0.5 + gap_px;
        }
        for (int i = k0 - 1; i >= 0; i--) {
            cx[i] = cx[i + 1] - (sz[i + 1] + sz[i]) * 0.5 - gap_px;
        }
        /* Keep centered Apple Dock softly inside viewport if magnification pushes an edge past 0..bar_w. */
        if (tok.is_apple && d->max_scroll <= 0.5) {
            double margin = (double)d_px(d, 14);
            double left_over = margin - (cx[0] - sz[0] * 0.5);
            double right_over = (cx[n - 1] + sz[n - 1] * 0.5) - ((double)d->bar_w - margin);
            double shift = 0.0;
            if (left_over > 0.0 && right_over <= 0.0) shift = left_over;
            else if (right_over > 0.0 && left_over <= 0.0) shift = -right_over;
            if (fabs(shift) > 0.01) {
                for (int i = 0; i < n; i++) cx[i] += shift;
            }
        }
    }

    int hover = -1;
    for (int i = 0; i < n; i++) {
        d->slots[i].cx = cx[i];
        d->slots[i].size_px = sz[i];
        /* In Apple mode, slight gentle lift on top edge as icon blooms downward past the sleek glass tray. */
        double lift = tok.is_apple ? min((double)d_px(d, 2), (d->slots[i].scale - 1.0) * (double)d_px(d, 3)) : 0.0;
        double y0 = max(1.0, top_y - lift);
        d->slots[i].cy = y0 + sz[i] * 0.5;
        d->slots[i].hit_rc.left = (LONG)floor(cx[i] - sz[i] * 0.5);
        d->slots[i].hit_rc.right = (LONG)ceil(cx[i] + sz[i] * 0.5);
        d->slots[i].hit_rc.top = (LONG)floor(y0);
        d->slots[i].hit_rc.bottom = (LONG)ceil(y0 + sz[i]);
        if (d->hovered && d->mouse_x >= cx[i] - (sz[i] + gap_px) * 0.5 && d->mouse_x <= cx[i] + (sz[i] + gap_px) * 0.5) {
            if (d->mouse_y >= -d_px(d, 6) && d->mouse_y <= y0 + sz[i] + d_px(d, 28)) {
                hover = i;
            }
        }
    }
    d->hover_index = hover;
}

static BOOL dock_needs_animation(const NovaDock *d) {
    if (!d) return FALSE;
    if (d->hovered || d->dragging) return TRUE;
    if (d->expand_t > 0.004) return TRUE;
    if (fabs(d->scroll_vel) > 0.5) return TRUE;
    for (int i = 0; i < d->count; i++) {
        if (fabs(d->slots[i].scale - d->slots[i].target_scale) > 0.003 || d->slots[i].scale > 1.003) {
            return TRUE;
        }
    }
    return FALSE;
}

static void dock_apply_edge_fade(uint32_t *bits, int w, int h, int x_start, int x_end, int fade_w) {
    if (!bits || fade_w <= 2 || x_end - x_start <= fade_w * 2) return;
    for (int y = 0; y < h; y++) {
        uint32_t *row = bits + y * w;
        for (int x = x_start; x < x_end; x++) {
            int dl = x - x_start;
            int dr = x_end - 1 - x;
            int m = dl < dr ? dl : dr;
            if (m >= fade_w) continue;
            uint32_t p = row[x];
            if ((p >> 24) == 0) continue;
            uint32_t f = (uint32_t)((m * 255) / fade_w);
            uint32_t a = (((p >> 24) * f) + 127) / 255;
            uint32_t r = ((((p >> 16) & 0xFF) * f) + 127) / 255;
            uint32_t g = ((((p >> 8) & 0xFF) * f) + 127) / 255;
            uint32_t b = (((p & 0xFF) * f) + 127) / 255;
            row[x] = (a << 24) | (r << 16) | (g << 8) | b;
        }
    }
}

static void dock_render_contents(NovaDock *d, NovaSurface *surf, int ox, int oy, int capsule_w, int capsule_h, BOOL is_overlay) {
    NovaTokens tok = nova_tokens();
    int tl = 0, tr = capsule_w;
    dock_apple_tray_x_bounds(d, &tl, &tr);
    /* In Apple mode, keep the frosted glass shelf sleek & compact while magnified icons bloom cleanly beyond it. */
    int tray_h = capsule_h;
    if (tok.is_apple && is_overlay) {
        tray_h = d->bar_h + (int)lround((double)d_px(d, 3) * d->expand_t);
        if (tray_h > capsule_h) tray_h = capsule_h;
    }
    RECT capsule = { ox + tl, oy, ox + tr, oy + tray_h };
    float radius = (float)d_px(d, tok.dock_radius);
    if (is_overlay) {
        BYTE shadow_a = (BYTE)((tok.is_light ? (tok.is_apple ? 52 : 38) : (tok.is_apple ? 115 : 80)) * d->expand_t + 0.5);
        nova_argb_shadow(surf->bits, surf->w, surf->h, capsule, radius, d_px(d, tok.is_apple ? 10 : 8), shadow_a);
        if (tok.is_apple) {
            COLORREF top_c = tok.is_light ? RGB(252, 253, 255) : RGB(62, 64, 72);
            COLORREF bot_c = tok.is_light ? RGB(236, 239, 245) : RGB(40, 42, 48);
            COLORREF edge_c = tok.is_light ? RGB(196, 201, 212) : RGB(24, 25, 30);
            BYTE fill_a = tok.translucent ? (BYTE)(tok.is_light ? 228 : 224) : 255;
            nova_argb_apple_tray(surf->bits, surf->w, surf->h, capsule, radius,
                                 top_c, bot_c, fill_a, edge_c, 225,
                                 RGB(255, 255, 255),
                                 (BYTE)(tok.is_light ? 215 : 68),
                                 (BYTE)(tok.is_light ? 130 : 28));
        } else {
            COLORREF bg_c = tok.dock_hover_bg;
            BYTE fill_a = tok.translucent ? (BYTE)(236 + (int)(12 * d->expand_t)) : 255;
            nova_argb_round_rect(surf->bits, surf->w, surf->h, capsule, radius, bg_c, fill_a, tok.border, 220);
        }
    } else {
        nova_argb_fill_rect(surf->bits, surf->w, surf->h, (RECT){0, 0, surf->w, surf->h}, tok.bg, 255);
        if (tok.is_apple) {
            /* Subtle grounding shadow behind resting macOS Dock shelf */
            RECT sh_rc = { capsule.left, capsule.top, capsule.right, min(surf->h - 1, capsule.bottom) };
            nova_argb_shadow(surf->bits, surf->w, surf->h, sh_rc, radius, d_px(d, 4), tok.is_light ? 34 : 68);
            COLORREF top_c = tok.is_light ? RGB(251, 252, 255) : RGB(56, 58, 65);
            COLORREF bot_c = tok.is_light ? RGB(238, 241, 247) : RGB(38, 40, 46);
            COLORREF edge_c = tok.is_light ? RGB(204, 209, 218) : RGB(28, 29, 34);
            nova_argb_apple_tray(surf->bits, surf->w, surf->h, capsule, radius,
                                 top_c, bot_c, tok.dock_alpha, edge_c, 220,
                                 RGB(255, 255, 255),
                                 (BYTE)(tok.is_light ? 210 : 58),
                                 (BYTE)(tok.is_light ? 120 : 22));
        } else {
            nova_argb_round_rect(surf->bits, surf->w, surf->h, capsule, radius, tok.dock_bg, 255, tok.border, 220);
        }
    }

    if (d->count == 0) {
        RECT txt = { capsule.left + d_px(d, 16), capsule.top, capsule.right - d_px(d, 16), capsule.bottom };
        nova_argb_draw_text_ex(surf, &d->text_scratch, d->empty_hint, txt, d->small_font, tok.muted,
                               DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS, 240);
        return;
    }

    RECT icon_clip = { capsule.left + d_px(d, 4), capsule.top + 1, capsule.right - d_px(d, 4), capsule.bottom - 1 };
    if (tok.is_apple && is_overlay) {
        icon_clip.top = 0;
        icon_clip.bottom = surf->h - 1;
        if (d->max_scroll <= 0.5) {
            icon_clip.left = 0;
            icon_clip.right = surf->w - 1;
        }
    }

    for (int i = 0; i < d->count; i++) {
        DockSlot *s = &d->slots[i];
        if (d->dragging && i == d->drag_from) continue;
        int sz = (int)lround(s->size_px);
        int dx = ox + (int)lround(s->cx - sz * 0.5);
        int dy = oy + (int)lround(s->hit_rc.top);
        if (dx + sz < icon_clip.left || dx > icon_clip.right) continue;

        /* Classic mode shows a hover pill; Apple mode stays pure macOS (only focus ring for keyboard navigation). */
        BOOL kbd_focused = (i == d->focused_index && GetFocus() == d->bar_hwnd);
        if (kbd_focused || (!tok.is_apple && i == d->hover_index)) {
            RECT hrc = { dx - d_px(d, 4), dy - d_px(d, 3), dx + sz + d_px(d, 4), dy + sz + d_px(d, 3) };
            nova_argb_round_rect(surf->bits, surf->w, surf->h, hrc, (float)d_px(d, 8),
                                 tok.hover, (BYTE)(tok.is_apple ? 70 : (is_overlay ? 150 : 180)),
                                 kbd_focused ? tok.focus : tok.border,
                                 kbd_focused ? 200 : 0);
        }

        /* Soft macOS floating contact drop shadow beneath each Dock icon (deepens as icon magnifies) */
        if (tok.is_apple) {
            float zoom_f = (float)d_clamp((s->scale - 1.0) / 0.65, 0.0, 1.0);
            float sh_cx = (float)dx + (float)sz * 0.5f;
            float sh_cy = (float)dy + (float)sz * 0.90f + zoom_f * (float)d_px(d, 3);
            float sh_rx = (float)sz * (0.42f + 0.08f * zoom_f);
            float sh_ry = (float)max(3, d_px(d, 4)) + zoom_f * (float)d_px(d, 4);
            BYTE sh_a = (BYTE)((tok.is_light ? 30.0f : 52.0f) + zoom_f * (tok.is_light ? 36.0f : 56.0f));
            nova_argb_ellipse_shadow(surf->bits, surf->w, surf->h, icon_clip, sh_cx, sh_cy, sh_rx, sh_ry, sh_a);
        }

        if (s->argb) {
            nova_blit_icon_scaled(surf->bits, surf->w, surf->h, icon_clip,
                                  s->argb, s->argb_sz, s->argb_sz, dx, dy, sz, sz, 255);
        }

        if (s->item.is_running) {
            float dot_y = (float)(dy + sz + d_px(d, 3));
            if (dot_y < icon_clip.bottom - 2) {
                COLORREF dot_c = tok.is_apple ? (tok.is_light ? RGB(72, 75, 84) : RGB(240, 242, 248)) : tok.accent;
                nova_argb_circle(surf->bits, surf->w, surf->h, (float)(dx + sz * 0.5f), dot_y,
                                 (float)max(2, d_px(d, 2)), dot_c, 235);
            }
        }

        if (d->cfg.label_mode == NOVA_DOCK_LABEL_ALWAYS && !(is_overlay && i == d->hover_index)) {
            int lw = max(sz + d_px(d, 10), d_px(d, 56));
            RECT lrc = { dx + sz / 2 - lw / 2, dy + sz + d_px(d, 2), dx + sz / 2 + lw / 2, dy + sz + d_px(d, 16) };
            if (lrc.bottom <= icon_clip.bottom - 1) {
                nova_argb_draw_text_ex(surf, &d->text_scratch, s->item.name, lrc, d->small_font, tok.muted,
                                       DT_CENTER | DT_TOP | DT_SINGLELINE | DT_END_ELLIPSIS, 235);
            }
        }
    }

    /* Edge fade cue when overflowing */
    if (d->cfg.edge_fade && d->max_scroll > 1.0) {
        int fade = d_px(d, 18);
        /* Only fade edges that actually have hidden content */
        if (d->scroll_offset > 2.0) {
            for (int y = capsule.top + 2; y < capsule.bottom - 2; y++) {
                uint32_t *row = surf->bits + y * surf->w;
                for (int x = capsule.left + 2; x < min(capsule.right - 2, capsule.left + 2 + fade); x++) {
                    int dist = x - (capsule.left + 2);
                    float t = 1.0f - (float)dist / (float)fade;
                    BYTE a = (BYTE)(t * t * (is_overlay ? 190 : 210));
                    uint32_t pm = nova_argb_premul(a, is_overlay ? tok.dock_hover_bg : tok.dock_bg);
                    row[x] = nova_blend_premul(row[x], pm);
                }
            }
        }
        if (d->scroll_offset < d->max_scroll - 2.0) {
            for (int y = capsule.top + 2; y < capsule.bottom - 2; y++) {
                uint32_t *row = surf->bits + y * surf->w;
                for (int x = max(capsule.left + 2, capsule.right - 2 - fade); x < capsule.right - 2; x++) {
                    int dist = (capsule.right - 2) - x;
                    float t = 1.0f - (float)dist / (float)fade;
                    BYTE a = (BYTE)(t * t * (is_overlay ? 190 : 210));
                    uint32_t pm = nova_argb_premul(a, is_overlay ? tok.dock_hover_bg : tok.dock_bg);
                    row[x] = nova_blend_premul(row[x], pm);
                }
            }
        }
        (void)dock_apply_edge_fade;
    }

    /* Insertion line & ghost icon during drag reorder */
    if (d->dragging && d->drag_from >= 0 && d->drag_from < d->count) {
        int ins = d->drag_insert;
        int ix = ox + (int)lround(dock_start_x(d));
        if (ins > 0 && ins <= d->count) {
            DockSlot *prev = &d->slots[ins - 1];
            ix = ox + (int)lround(prev->cx + prev->size_px * 0.5 + d_px(d, d->cfg.icon_gap) * 0.5);
        } else if (d->count > 0) {
            DockSlot *first = &d->slots[0];
            ix = ox + (int)lround(first->cx - first->size_px * 0.5 - d_px(d, d->cfg.icon_gap) * 0.5);
        }
        if (ix < capsule.left + d_px(d, 4)) ix = capsule.left + d_px(d, 4);
        if (ix > capsule.right - d_px(d, 4)) ix = capsule.right - d_px(d, 4);
        RECT line = { ix - d_px(d, 1), capsule.top + d_px(d, 6), ix + d_px(d, 2), capsule.bottom - d_px(d, 6) };
        nova_argb_round_rect(surf->bits, surf->w, surf->h, line, 1.5f, tok.accent, 245, tok.accent, 0);

        DockSlot *gs = &d->slots[d->drag_from];
        int gsz = d_px(d, d->cfg.icon_size);
        int gx = ox + d->drag_pt.x - gsz / 2;
        int gy = oy + d->drag_pt.y - gsz / 2;
        if (gs->argb) {
            nova_blit_icon_scaled(surf->bits, surf->w, surf->h, (RECT){0, 0, surf->w, surf->h},
                                  gs->argb, gs->argb_sz, gs->argb_sz, gx, gy, gsz, gsz, 200);
        }
    }

    /* Hover name pill floating cleanly below hovered icon (when label_mode != NEVER) */
    if (is_overlay && d->hovered && !d->dragging && d->hover_index >= 0 && d->hover_index < d->count &&
        d->cfg.label_mode != NOVA_DOCK_LABEL_NEVER) {
        DockSlot *hs = &d->slots[d->hover_index];
        SIZE tsz = {0};
        HDC hdc = surf->dc;
        HFONT old_f = d->small_font ? (HFONT)SelectObject(hdc, d->small_font) : NULL;
        GetTextExtentPoint32W(hdc, hs->item.name, lstrlenW(hs->item.name), &tsz);
        if (old_f) SelectObject(hdc, old_f);
        int pw = min(d_px(d, 176), max(d_px(d, 48), (int)tsz.cx + d_px(d, 20)));
        int ph = d_px(d, 22);
        int px_c = ox + (int)lround(hs->cx);
        int pl = px_c - pw / 2;
        int min_l = tok.is_apple ? d_px(d, 6) : (capsule.left + d_px(d, 6));
        int max_r = tok.is_apple ? (surf->w - d_px(d, 6)) : (capsule.right - d_px(d, 6));
        if (pl < min_l) pl = min_l;
        if (pl + pw > max_r) pl = max_r - pw;
        int tri_h = tok.is_apple ? d_px(d, 5) : 0;
        int pt_y = oy + hs->hit_rc.bottom + d_px(d, hs->item.is_running ? 9 : 6) + tri_h;
        int max_bot = tok.is_apple ? (surf->h - d_px(d, 6)) : (capsule.bottom - d_px(d, 3));
        if (pt_y + ph > max_bot) pt_y = max_bot - ph;
        RECT pill = { pl, pt_y, pl + pw, pt_y + ph };
        BYTE la = (BYTE)(245 * d_clamp(d->expand_t * 1.4, 0.0, 1.0));
        if (tok.is_apple) {
            /* Authentic macOS floating tooltip bubble with soft drop shadow & upward pointer triangle */
            COLORREF tip_top = tok.is_light ? RGB(252, 253, 255) : RGB(54, 56, 63);
            COLORREF tip_bot = tok.is_light ? RGB(242, 244, 249) : RGB(42, 44, 50);
            COLORREF tip_edge = tok.is_light ? RGB(194, 199, 210) : RGB(78, 81, 90);
            nova_argb_shadow(surf->bits, surf->w, surf->h, pill, (float)d_px(d, 8), d_px(d, 5),
                             (BYTE)((tok.is_light ? 44 : 96) * la / 255));
            nova_argb_apple_tray(surf->bits, surf->w, surf->h, pill, (float)d_px(d, 8),
                                 tip_top, tip_bot, la, tip_edge, (BYTE)(la * 220 / 255),
                                 RGB(255, 255, 255), (BYTE)(tok.is_light ? 190 : 50), (BYTE)(tok.is_light ? 90 : 20));
            float tip_cx = (float)px_c;
            if (tip_cx < (float)(pill.left + d_px(d, 10))) tip_cx = (float)(pill.left + d_px(d, 10));
            if (tip_cx > (float)(pill.right - d_px(d, 10))) tip_cx = (float)(pill.right - d_px(d, 10));
            float half_tw = (float)d_px(d, 5);
            nova_argb_triangle_aa(surf->bits, surf->w, surf->h,
                                  tip_cx, (float)(pill.top - tri_h),
                                  tip_cx - half_tw - 0.8f, (float)(pill.top + 1),
                                  tip_cx + half_tw + 0.8f, (float)(pill.top + 1),
                                  tip_edge, (BYTE)(la * 190 / 255));
            nova_argb_triangle_aa(surf->bits, surf->w, surf->h,
                                  tip_cx, (float)(pill.top - tri_h + 1),
                                  tip_cx - half_tw, (float)(pill.top + 1.5f),
                                  tip_cx + half_tw, (float)(pill.top + 1.5f),
                                  tip_top, la);
        } else {
            nova_argb_round_rect(surf->bits, surf->w, surf->h, pill, (float)d_px(d, 7), tok.popup, la, tok.border, la);
        }
        nova_argb_draw_text_ex(surf, &d->text_scratch, hs->item.name, pill, d->small_font, tok.text,
                               DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS, la);
    }
}

static void dock_present(NovaDock *d) {
    if (!d || !IsWindow(d->bar_hwnd)) return;
    LARGE_INTEGER t0 = {0}, t1 = {0};
    if (d->qpc_freq.QuadPart > 0) QueryPerformanceCounter(&t0);

    dock_layout_slots(d);
    BOOL show_overlay = d->cfg.floating && (d->expand_t > 0.004 || d->dragging);

    if (show_overlay && IsWindow(d->overlay_hwnd)) {
        int base_px = d_px(d, d->cfg.icon_size);
        double max_scale = d->cfg.fisheye ? (double)d->cfg.max_scale_pct / 100.0 : 1.0;
        int max_icon = (int)ceil(base_px * max_scale);
        int label_h = (d->cfg.label_mode != NOVA_DOCK_LABEL_NEVER) ? d_px(d, 38) : d_px(d, 12);
        int needed_h = d_px(d, 8) + max_icon + label_h + d_px(d, 6);
        int capsule_h = d->bar_h + (int)lround((double)max(0, needed_h - d->bar_h) * d->expand_t);
        int pad_x = d_px(d, 12), pad_top = d_px(d, 4), pad_bot = d_px(d, 12);
        int ow = d->bar_w + pad_x * 2;
        int oh = capsule_h + pad_top + pad_bot;
        d->overlay_pad_x = pad_x;
        d->overlay_pad_top = pad_top;
        d->overlay_w = ow;
        d->overlay_h = oh;

        if (nova_surface_ensure(&d->overlay_surface, ow, oh)) {
            dock_render_contents(d, &d->overlay_surface, pad_x, pad_top, d->bar_w, capsule_h, TRUE);
            POINT bar_scr = { 0, 0 };
            ClientToScreen(d->bar_hwnd, &bar_scr);
            POINT pos = { bar_scr.x - pad_x, bar_scr.y - pad_top };
            SIZE sz = { ow, oh };
            POINT src = { 0, 0 };
            BLENDFUNCTION bf = { AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };
            UpdateLayeredWindow(d->overlay_hwnd, NULL, &pos, &sz, d->overlay_surface.dc, &src, 0, &bf, ULW_ALPHA);

            HWND prev = GetWindow(d->main_window, GW_HWNDPREV);
            UINT flags = SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER | SWP_SHOWWINDOW;
            if (prev == d->overlay_hwnd) flags |= SWP_NOZORDER;
            SetWindowPos(d->overlay_hwnd, prev ? prev : HWND_TOP, 0, 0, 0, 0, flags);
        }
    } else if (IsWindow(d->overlay_hwnd) && IsWindowVisible(d->overlay_hwnd)) {
        ShowWindow(d->overlay_hwnd, SW_HIDE);
    }

    InvalidateRect(d->bar_hwnd, NULL, FALSE);
    UpdateWindow(d->bar_hwnd);

    if (d->qpc_freq.QuadPart > 0) {
        QueryPerformanceCounter(&t1);
        double ms = (double)(t1.QuadPart - t0.QuadPart) * 1000.0 / (double)d->qpc_freq.QuadPart;
        d->last_frame_ms = ms;
        if (ms > d->max_frame_ms) d->max_frame_ms = ms;
        d->frame_count++;
    }
}

static void dock_step_physics(NovaDock *d, double dt) {
    if (!d) return;
    dt = d_clamp(dt, 0.001, 0.05);
    double speed_mul = d_clamp((double)d->cfg.anim_speed_pct / 100.0, 0.4, 2.5);
    BOOL instant = !d->cfg.anim_enabled;

    /* 1. Expand state */
    double target_exp = (d->cfg.floating && (d->hovered || d->dragging) && d->count > 0) ? 1.0 : 0.0;
    if (instant) {
        d->expand_t = target_exp;
    } else {
        double tau = target_exp > d->expand_t ? (0.050 / speed_mul) : (0.060 / speed_mul);
        double alpha = 1.0 - exp(-dt / tau);
        d->expand_t += (target_exp - d->expand_t) * alpha;
        if (fabs(target_exp - d->expand_t) < 0.004) d->expand_t = target_exp;
    }

    /* 2. Edge-triggered auto-scroll */
    dock_recompute_scroll_bounds(d);
    if (d->max_scroll > 0.5 && (d->hovered || d->dragging) && !d->paused_for_menu && d->bar_w > 0) {
        double vw = (double)d->bar_w;
        double ez = min((double)d_px(d, d->cfg.edge_zone), vw * 0.28);
        double max_vel = (double)d_px(d, d->cfg.scroll_speed);
        if (d->dragging) max_vel *= 0.65;
        double target_vel = 0.0;
        if (ez > 1.0) {
            if (d->mouse_x < ez) {
                double u = 1.0 - d_clamp(d->mouse_x, 0.0, ez) / ez;
                target_vel = -max_vel * u * u;
            } else if (d->mouse_x > vw - ez) {
                double u = 1.0 - d_clamp(vw - d->mouse_x, 0.0, ez) / ez;
                target_vel = max_vel * u * u;
            }
        }
        if (instant) {
            d->scroll_vel = target_vel;
        } else {
            double tau_v = (fabs(target_vel) < 0.1) ? 0.085 : 0.065;
            double alpha_v = 1.0 - exp(-dt / tau_v);
            d->scroll_vel += (target_vel - d->scroll_vel) * alpha_v;
            if (fabs(target_vel) < 0.1 && fabs(d->scroll_vel) < 1.0) d->scroll_vel = 0.0;
        }
        d->scroll_offset += d->scroll_vel * dt;
        if (d->scroll_offset <= 0.0) {
            d->scroll_offset = 0.0;
            if (d->scroll_vel < 0.0) d->scroll_vel = 0.0;
        } else if (d->scroll_offset >= d->max_scroll) {
            d->scroll_offset = d->max_scroll;
            if (d->scroll_vel > 0.0) d->scroll_vel = 0.0;
        }
    } else {
        if (instant) {
            d->scroll_vel = 0.0;
        } else {
            double alpha_v = 1.0 - exp(-dt / 0.085);
            d->scroll_vel += (0.0 - d->scroll_vel) * alpha_v;
            if (fabs(d->scroll_vel) < 1.0) d->scroll_vel = 0.0;
            d->scroll_offset = d_clamp(d->scroll_offset + d->scroll_vel * dt, 0.0, d->max_scroll);
        }
    }

    /* 3. Fisheye magnification target & smoothing (authentic macOS cosine-bell wave) */
    int n = d->count;
    double base_px = (double)d_px(d, d->cfg.icon_size);
    double gap_px = (double)d_px(d, d->cfg.icon_gap);
    double stride = base_px + gap_px;
    double pad_x = dock_start_x(d);
    double max_scale = d->cfg.fisheye ? (double)d->cfg.max_scale_pct / 100.0 : 1.0;
    double radius = stride * 2.65;

    for (int i = 0; i < n; i++) {
        double target = 1.0;
        if (d->hovered && d->cfg.fisheye && !d->dragging && !d->paused_for_menu && max_scale > 1.001) {
            double bx = pad_x + i * stride + base_px * 0.5 - d->scroll_offset;
            double dist = fabs(d->mouse_x - bx) / radius;
            if (dist < 1.0) {
                double c = cos(dist * 1.5707963267948966);
                target = 1.0 + (max_scale - 1.0) * c * c;
            }
        }
        d->slots[i].target_scale = target;
        if (instant) {
            d->slots[i].scale = target;
        } else {
            double tau = (target > d->slots[i].scale) ? (0.042 / speed_mul) : (0.056 / speed_mul);
            double alpha = 1.0 - exp(-dt / tau);
            d->slots[i].scale += (target - d->slots[i].scale) * alpha;
            if (fabs(target - d->slots[i].scale) < 0.002) d->slots[i].scale = target;
        }
    }

    /* 4. Update drag insertion index if dragging */
    if (d->dragging && n > 0) {
        int ins = n;
        for (int i = 0; i < n; i++) {
            double mid = pad_x + i * stride + base_px * 0.5 - d->scroll_offset;
            if (d->mouse_x < mid) { ins = i; break; }
        }
        d->drag_insert = ins;
    }
}

static void dock_ensure_timer(NovaDock *d) {
    if (!d || !IsWindow(d->bar_hwnd)) return;
    if (dock_needs_animation(d) && IsWindowVisible(d->main_window) && !IsIconic(d->main_window)) {
        if (!d->timer_running) {
            QueryPerformanceCounter(&d->last_tick);
            d->has_last_tick = TRUE;
            SetTimer(d->bar_hwnd, DOCK_ANIM_TIMER, 16, NULL);
            d->timer_running = TRUE;
        }
    } else if (d->timer_running) {
        KillTimer(d->bar_hwnd, DOCK_ANIM_TIMER);
        d->timer_running = FALSE;
        d->has_last_tick = FALSE;
    }
}

static BOOL dock_cursor_in_active_zone(const NovaDock *d);

static void dock_on_enter_or_move(NovaDock *d, HWND src_hwnd, WPARAM wp, LPARAM lp) {
    POINT pt = { GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
    if (src_hwnd != d->bar_hwnd) MapWindowPoints(src_hwnd, d->bar_hwnd, &pt, 1);
    d->mouse_x = (double)pt.x;
    d->mouse_y = (double)pt.y;
    NovaTokens tok = nova_tokens();
    if (tok.is_apple && d->count > 0 && d->max_scroll <= 0.5 && !d->dragging && !d->drag_armed) {
        int tl = 0, tr = d->bar_w;
        dock_apple_tray_x_bounds(d, &tl, &tr);
        int margin = d_px(d, 16);
        if (pt.x < tl - margin || pt.x > tr + margin) {
            if (d->hovered) {
                d->hovered = FALSE;
                d->hover_index = -1;
                dock_step_physics(d, 0.016);
                dock_present(d);
                dock_ensure_timer(d);
            }
            return;
        }
    }
    d->hovered = TRUE;
    d->cursor_verified_inside = dock_cursor_in_active_zone(d);
    if (d->dragging) {
        d->drag_pt = pt;
    } else if (d->drag_armed && ((wp & MK_LBUTTON) || (GetKeyState(VK_LBUTTON) & 0x8000))) {
        if (abs(pt.x - d->drag_down_pt.x) >= GetSystemMetrics(SM_CXDRAG) ||
            abs(pt.y - d->drag_down_pt.y) >= GetSystemMetrics(SM_CYDRAG)) {
            KillTimer(d->bar_hwnd, DOCK_HOLD_TIMER);
            d->dragging = TRUE;
            d->drag_pt = pt;
            if (GetCapture() != d->bar_hwnd) SetCapture(d->bar_hwnd);
        }
    }
    dock_step_physics(d, 0.016);
    dock_present(d);
    dock_ensure_timer(d);
}

static BOOL dock_cursor_in_active_zone(const NovaDock *d) {
    if (!d || !IsWindow(d->bar_hwnd) || !IsWindowVisible(d->bar_hwnd)) return FALSE;
    POINT cur;
    if (!GetCursorPos(&cur)) return FALSE;
    RECT bar_rc;
    GetWindowRect(d->bar_hwnd, &bar_rc);
    int tl = 0, tr = d->bar_w;
    dock_apple_tray_x_bounds(d, &tl, &tr);
    int x_margin = (nova_tokens().is_apple && d->count > 0 && d->max_scroll <= 0.5) ? d_px(d, 16) : 0;
    RECT active_bar = { bar_rc.left + max(0, tl - x_margin), bar_rc.top,
                        bar_rc.left + min(d->bar_w, tr + x_margin), bar_rc.bottom };
    if (PtInRect(&active_bar, cur)) return TRUE;
    if (IsWindow(d->overlay_hwnd) && IsWindowVisible(d->overlay_hwnd)) {
        RECT ov_rc;
        GetWindowRect(d->overlay_hwnd, &ov_rc);
        /* Only treat the active tray/magnified-icon region as active zone. */
        RECT cap_scr = {
            ov_rc.left + d->overlay_pad_x + max(0, tl - x_margin),
            ov_rc.top + d->overlay_pad_top,
            ov_rc.left + d->overlay_pad_x + min(d->bar_w, tr + x_margin),
            ov_rc.bottom - d_px(d, 10)
        };
        if (PtInRect(&cap_scr, cur)) return TRUE;
    }
    return FALSE;
}

static int dock_hit_index(const NovaDock *d, POINT pt_bar) {
    for (int i = 0; i < d->count; i++) {
        RECT rc = d->slots[i].hit_rc;
        InflateRect(&rc, d_px(d, 3), d_px(d, 4));
        if (PtInRect(&rc, pt_bar)) return i;
    }
    return -1;
}

static void dock_cancel_drag(NovaDock *d) {
    if (!d) return;
    KillTimer(d->bar_hwnd, DOCK_HOLD_TIMER);
    d->left_down = FALSE;
    d->drag_armed = FALSE;
    d->dragging = FALSE;
    d->drag_from = -1;
    d->drag_insert = -1;
    if (GetCapture() == d->bar_hwnd) ReleaseCapture();
    dock_present(d);
    dock_ensure_timer(d);
}

static LRESULT CALLBACK dock_common_proc(NovaDock *d, HWND hwnd, UINT msg, WPARAM wp, LPARAM lp, BOOL is_overlay) {
    switch (msg) {
    case WM_MOUSEACTIVATE:
        if (is_overlay) return MA_NOACTIVATE;
        break;
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(hwnd, &ps);
        if (!is_overlay && d) {
            RECT rc;
            GetClientRect(hwnd, &rc);
            int w = rc.right - rc.left, h = rc.bottom - rc.top;
            if (w > 0 && h > 0 && nova_surface_ensure(&d->bar_surface, w, h)) {
                if (d->cfg.floating && (d->expand_t > 0.004 || d->dragging) && IsWindowVisible(d->overlay_hwnd)) {
                    nova_argb_fill_rect(d->bar_surface.bits, w, h, (RECT){0, 0, w, h}, nova_theme_bg(), 255);
                } else {
                    dock_render_contents(d, &d->bar_surface, 0, 0, w, h, FALSE);
                }
                BitBlt(dc, 0, 0, w, h, d->bar_surface.dc, 0, 0, SRCCOPY);
            }
        }
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_PRINTCLIENT:
        if (is_overlay && d && d->overlay_surface.dc && wp) {
            BitBlt((HDC)wp, 0, 0, d->overlay_surface.w, d->overlay_surface.h, d->overlay_surface.dc, 0, 0, SRCCOPY);
            return 0;
        }
        break;
    case WM_MOUSEMOVE:
        if (!d) break;
        dock_on_enter_or_move(d, hwnd, wp, lp);
        if (d->cursor_verified_inside) {
            if (!is_overlay && !d->tracking_bar) {
                TRACKMOUSEEVENT t = { sizeof(t), TME_LEAVE, hwnd, 0 };
                d->tracking_bar = TrackMouseEvent(&t);
            } else if (is_overlay && !d->tracking_overlay) {
                TRACKMOUSEEVENT t = { sizeof(t), TME_LEAVE, hwnd, 0 };
                d->tracking_overlay = TrackMouseEvent(&t);
            }
        }
        return 0;
    case WM_MOUSELEAVE:
        if (!d) break;
        if (is_overlay) d->tracking_overlay = FALSE;
        else d->tracking_bar = FALSE;
        if (!d->dragging && !d->paused_for_menu && !dock_cursor_in_active_zone(d)) {
            d->hovered = FALSE;
            d->hover_index = -1;
            dock_present(d);
            dock_ensure_timer(d);
        }
        return 0;
    case WM_LBUTTONDOWN: {
        if (!d) break;
        POINT pt = { GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
        if (is_overlay) MapWindowPoints(hwnd, d->bar_hwnd, &pt, 1);
        int idx = dock_hit_index(d, pt);
        if (!is_overlay) SetFocus(d->bar_hwnd);
        if (idx >= 0) {
            d->focused_index = idx;
            d->left_down = TRUE;
            d->drag_armed = TRUE;
            d->dragging = FALSE;
            d->drag_from = idx;
            d->drag_insert = idx;
            d->drag_down_pt = pt;
            d->drag_pt = pt;
            SetCapture(d->bar_hwnd);
            SetTimer(d->bar_hwnd, DOCK_HOLD_TIMER, DOCK_HOLD_MS, NULL);
        }
        return 0;
    }
    case WM_LBUTTONUP: {
        if (!d || !d->left_down) break;
        POINT pt = { GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
        if (is_overlay) MapWindowPoints(hwnd, d->bar_hwnd, &pt, 1);
        BOOL was_dragging = d->dragging;
        int from = d->drag_from;
        int ins = d->drag_insert;
        dock_cancel_drag(d);
        if (was_dragging) {
            if (from >= 0 && ins >= 0 && d->cb.on_reorder) {
                d->cb.on_reorder(from, ins, d->cb.ctx);
            }
        } else {
            int hit = dock_hit_index(d, pt);
            if (hit >= 0 && hit == from && d->cb.on_launch) {
                d->cb.on_launch(hit, d->cb.ctx);
            }
        }
        return 0;
    }
    case WM_RBUTTONUP: {
        if (!d) break;
        POINT pt = { GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
        POINT scr = pt;
        ClientToScreen(hwnd, &scr);
        if (is_overlay) MapWindowPoints(hwnd, d->bar_hwnd, &pt, 1);
        int hit = dock_hit_index(d, pt);
        if (hit >= 0 && d->cb.on_context_menu) {
            d->focused_index = hit;
            d->cb.on_context_menu(hit, scr, d->cb.ctx);
        }
        return 0;
    }
    case WM_MOUSEWHEEL: {
        if (!d || d->max_scroll <= 0.5) break;
        int delta = GET_WHEEL_DELTA_WPARAM(wp);
        d->scroll_offset = d_clamp(d->scroll_offset - MulDiv(delta, d_px(d, 56), WHEEL_DELTA), 0.0, d->max_scroll);
        dock_present(d);
        return 0;
    }
    case WM_MOUSEHWHEEL: {
        if (!d || d->max_scroll <= 0.5) break;
        int delta = GET_WHEEL_DELTA_WPARAM(wp);
        d->scroll_offset = d_clamp(d->scroll_offset + MulDiv(delta, d_px(d, 56), WHEEL_DELTA), 0.0, d->max_scroll);
        dock_present(d);
        return 0;
    }
    case WM_DROPFILES:
        if (d && d->cb.on_drop_files) {
            d->cb.on_drop_files((HDROP)wp, d->cb.ctx);
            return 0;
        }
        break;
    case WM_TIMER:
        if (!d) break;
        if (wp == DOCK_HOLD_TIMER && hwnd == d->bar_hwnd) {
            KillTimer(d->bar_hwnd, DOCK_HOLD_TIMER);
            if (d->left_down && d->drag_armed && d->drag_from >= 0 && GetCapture() == d->bar_hwnd) {
                d->dragging = TRUE;
                dock_present(d);
                dock_ensure_timer(d);
            }
            return 0;
        }
        if (wp == DOCK_ANIM_TIMER && hwnd == d->bar_hwnd) {
            if (!IsWindowVisible(d->main_window) || IsIconic(d->main_window)) {
                dock_ensure_timer(d);
                return 0;
            }
            if (d->hovered && !d->dragging && !d->paused_for_menu && d->cursor_verified_inside && !dock_cursor_in_active_zone(d)) {
                /* Verify whether cursor is still inside in real desktop usage; keep test_hover safe if no real hover */
                POINT cur;
                if (GetCursorPos(&cur)) {
                    RECT mr;
                    GetWindowRect(d->main_window, &mr);
                    /* Only clear on cursor exit if cursor was moved outside main bar/overlay in real usage. */
                    if (!PtInRect(&mr, cur) || d->tracking_bar || d->tracking_overlay) {
                        d->hovered = FALSE;
                        d->hover_index = -1;
                    }
                }
            }
            double dt = 0.016;
            if (d->has_last_tick && d->qpc_freq.QuadPart > 0) {
                LARGE_INTEGER now;
                QueryPerformanceCounter(&now);
                dt = (double)(now.QuadPart - d->last_tick.QuadPart) / (double)d->qpc_freq.QuadPart;
                d->last_tick = now;
            }
            dock_step_physics(d, dt);
            dock_present(d);
            dock_ensure_timer(d);
            return 0;
        }
        break;
    case WM_KEYDOWN:
        if (!d || is_overlay) break;
        if (wp == VK_ESCAPE && (d->dragging || d->drag_armed)) {
            dock_cancel_drag(d);
            return 0;
        }
        if (d->count > 0) {
            if (wp == VK_LEFT || wp == VK_RIGHT || wp == VK_HOME || wp == VK_END) {
                if (wp == VK_HOME) d->focused_index = 0;
                else if (wp == VK_END) d->focused_index = d->count - 1;
                else if (wp == VK_LEFT) d->focused_index = (d->focused_index > 0) ? d->focused_index - 1 : 0;
                else d->focused_index = (d->focused_index + 1 < d->count) ? d->focused_index + 1 : d->count - 1;
                RECT irc = {0};
                if (nova_dock_item_rect(d, d->focused_index, &irc)) {
                    if (irc.left < d_px(d, 14)) d->scroll_offset = d_clamp(d->scroll_offset + irc.left - d_px(d, 14), 0.0, d->max_scroll);
                    else if (irc.right > d->bar_w - d_px(d, 14)) d->scroll_offset = d_clamp(d->scroll_offset + irc.right - (d->bar_w - d_px(d, 14)), 0.0, d->max_scroll);
                }
                dock_present(d);
                return 0;
            }
            if (wp == VK_RETURN && d->focused_index >= 0 && d->focused_index < d->count && d->cb.on_launch) {
                d->cb.on_launch(d->focused_index, d->cb.ctx);
                return 0;
            }
        }
        break;
    case WM_CONTEXTMENU:
        if (!d || is_overlay) break;
        if (GET_X_LPARAM(lp) == -1 && GET_Y_LPARAM(lp) == -1 && d->focused_index >= 0 && d->focused_index < d->count && d->cb.on_context_menu) {
            RECT irc = {0};
            if (nova_dock_item_rect(d, d->focused_index, &irc)) {
                POINT scr = { (irc.left + irc.right) / 2, irc.bottom };
                ClientToScreen(d->bar_hwnd, &scr);
                d->cb.on_context_menu(d->focused_index, scr, d->cb.ctx);
            }
            return 0;
        }
        break;
    case WM_CAPTURECHANGED:
        if (!d || is_overlay) break;
        if ((HWND)lp != d->bar_hwnd && (d->left_down || d->dragging)) {
            dock_cancel_drag(d);
        }
        break;
    case WM_CANCELMODE:
        if (d && !is_overlay) dock_cancel_drag(d);
        break;
    case WM_SETFOCUS:
    case WM_KILLFOCUS:
        if (d && !is_overlay) dock_present(d);
        break;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static LRESULT CALLBACK dock_bar_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    NovaDock *d = (NovaDock *)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
    if (msg == WM_NCCREATE) {
        d = (NovaDock *)((CREATESTRUCTW *)lp)->lpCreateParams;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)d);
    }
    return dock_common_proc(d, hwnd, msg, wp, lp, FALSE);
}

static LRESULT CALLBACK dock_overlay_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    NovaDock *d = (NovaDock *)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
    if (msg == WM_NCCREATE) {
        d = (NovaDock *)((CREATESTRUCTW *)lp)->lpCreateParams;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)d);
    }
    return dock_common_proc(d, hwnd, msg, wp, lp, TRUE);
}

NovaDock *nova_dock_create(HWND main_window, const NovaDockCallbacks *callbacks) {
    if (!IsWindow(main_window)) return NULL;
    NovaDock *d = (NovaDock *)calloc(1, sizeof(*d));
    if (!d) return NULL;
    d->main_window = main_window;
    if (callbacks) d->cb = *callbacks;
    d->cfg = nova_dock_default_config();
    d->dpi = 96;
    d->window_active = TRUE;
    d->hover_index = -1;
    d->focused_index = 0;
    d->drag_from = -1;
    d->drag_insert = -1;
    QueryPerformanceFrequency(&d->qpc_freq);

    HINSTANCE inst = GetModuleHandleW(NULL);
    WNDCLASSW wc = {0};
    wc.hInstance = inst;
    wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
    wc.lpfnWndProc = dock_bar_proc;
    wc.lpszClassName = DOCK_BAR_CLASS;
    RegisterClassW(&wc);
    wc.lpfnWndProc = dock_overlay_proc;
    wc.lpszClassName = DOCK_OVERLAY_CLASS;
    RegisterClassW(&wc);

    d->bar_hwnd = CreateWindowExW(0, DOCK_BAR_CLASS, nova_text(L"应用 Dock", L"App Dock"),
                                  WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS | WS_TABSTOP,
                                  0, 0, 100, 48, main_window, NULL, inst, d);
    d->overlay_hwnd = CreateWindowExW(WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW | WS_EX_LAYERED,
                                      DOCK_OVERLAY_CLASS, L"", WS_POPUP,
                                      0, 0, 10, 10, main_window, NULL, inst, d);
    if (!d->bar_hwnd || !d->overlay_hwnd) {
        nova_dock_destroy(d);
        return NULL;
    }
    DragAcceptFiles(d->bar_hwnd, TRUE);
    DragAcceptFiles(d->overlay_hwnd, TRUE);
    return d;
}

void nova_dock_destroy(NovaDock *d) {
    if (!d) return;
    if (IsWindow(d->bar_hwnd)) {
        KillTimer(d->bar_hwnd, DOCK_ANIM_TIMER);
        KillTimer(d->bar_hwnd, DOCK_HOLD_TIMER);
        DestroyWindow(d->bar_hwnd);
    }
    if (IsWindow(d->overlay_hwnd)) {
        DestroyWindow(d->overlay_hwnd);
    }
    dock_free_slots(d);
    nova_surface_free(&d->bar_surface);
    nova_surface_free(&d->overlay_surface);
    nova_surface_free(&d->text_scratch);
    free(d);
}

HWND nova_dock_hwnd(const NovaDock *d) { return d ? d->bar_hwnd : NULL; }
HWND nova_dock_overlay_hwnd(const NovaDock *d) { return d ? d->overlay_hwnd : NULL; }

void nova_dock_set_bounds(NovaDock *d, int x, int y, int w, int h, int dpi, HFONT body_font, HFONT small_font) {
    if (!d) return;
    d->bar_x = x;
    d->bar_y = y;
    d->bar_w = max(1, w);
    d->bar_h = max(1, h);
    d->dpi = dpi > 0 ? dpi : 96;
    d->body_font = body_font;
    d->small_font = small_font;
    if (IsWindow(d->bar_hwnd)) {
        MoveWindow(d->bar_hwnd, x, y, d->bar_w, d->bar_h, TRUE);
    }
    dock_present(d);
}

void nova_dock_set_config(NovaDock *d, const NovaDockConfig *cfg) {
    if (!d || !cfg) return;
    d->cfg = *cfg;
    if (!d->cfg.floating) {
        d->expand_t = 0.0;
        if (IsWindow(d->overlay_hwnd)) ShowWindow(d->overlay_hwnd, SW_HIDE);
    }
    if (!d->cfg.fisheye) {
        for (int i = 0; i < d->count; i++) d->slots[i].scale = d->slots[i].target_scale = 1.0;
    }
    dock_present(d);
    dock_ensure_timer(d);
}

void nova_dock_set_items(NovaDock *d, const NovaDockItem *items, int count, const wchar_t *empty_hint) {
    if (!d) return;
    dock_cancel_drag(d);
    dock_free_slots(d);
    if (count < 0) count = 0;
    if (count > MAX_APPS) count = MAX_APPS;
    d->count = count;
    lstrcpynW(d->empty_hint, empty_hint ? empty_hint : L"", 160);
    for (int i = 0; i < count; i++) {
        d->slots[i].item = items[i];
        d->slots[i].scale = 1.0;
        d->slots[i].target_scale = 1.0;
        d->slots[i].argb_sz = DOCK_ICON_TEX_SZ;
        d->slots[i].argb = dock_load_item_argb(&items[i], DOCK_ICON_TEX_SZ);
    }
    if (d->focused_index >= d->count) d->focused_index = d->count > 0 ? d->count - 1 : 0;
    d->scroll_offset = 0.0;
    d->scroll_vel = 0.0;
    dock_present(d);
}

void nova_dock_set_running_mask(NovaDock *d, const BOOL *running_flags, int count) {
    if (!d || !running_flags) return;
    BOOL changed = FALSE;
    int n = min(count, d->count);
    for (int i = 0; i < n; i++) {
        BOOL r = running_flags[i] != FALSE;
        if (d->slots[i].item.is_running != r) {
            d->slots[i].item.is_running = r;
            changed = TRUE;
        }
    }
    if (changed) dock_present(d);
}

void nova_dock_set_paused(NovaDock *d, BOOL paused_for_menu) {
    if (!d) return;
    d->paused_for_menu = paused_for_menu != FALSE;
    if (d->paused_for_menu) {
        d->scroll_vel = 0.0;
    }
    dock_ensure_timer(d);
}

void nova_dock_set_window_active(NovaDock *d, BOOL active) {
    if (!d) return;
    d->window_active = active != FALSE;
    if (!d->window_active) {
        d->hovered = FALSE;
        d->hover_index = -1;
        d->scroll_vel = 0.0;
        if (!d->cfg.anim_enabled) d->expand_t = 0.0;
        if (IsWindow(d->overlay_hwnd)) ShowWindow(d->overlay_hwnd, SW_HIDE);
        dock_cancel_drag(d);
    }
    dock_ensure_timer(d);
    if (d->window_active) dock_present(d);
}

void nova_dock_appearance_changed(NovaDock *d) {
    if (!d) return;
    dock_present(d);
}

void nova_dock_redraw(NovaDock *d) {
    dock_present(d);
}

void nova_dock_test_hover(NovaDock *d, int client_x, int client_y) {
    if (!d) return;
    d->hovered = TRUE;
    d->mouse_x = (double)client_x;
    d->mouse_y = (double)client_y;
    dock_step_physics(d, 0.016);
    dock_present(d);
}

void nova_dock_test_leave(NovaDock *d) {
    if (!d) return;
    d->hovered = FALSE;
    d->hover_index = -1;
    dock_step_physics(d, 0.016);
    dock_present(d);
}

void nova_dock_test_step(NovaDock *d, double dt_sec) {
    if (!d) return;
    dock_step_physics(d, dt_sec);
    dock_present(d);
}

BOOL nova_dock_item_rect(const NovaDock *d, int index, RECT *client_rc) {
    if (!d || index < 0 || index >= d->count || !client_rc) return FALSE;
    *client_rc = d->slots[index].hit_rc;
    return TRUE;
}

double nova_dock_item_scale(const NovaDock *d, int index) {
    if (!d || index < 0 || index >= d->count) return 1.0;
    return d->slots[index].scale;
}

void nova_dock_get_stats(const NovaDock *d, NovaDockStats *out) {
    if (!d || !out) return;
    ZeroMemory(out, sizeof(*out));
    out->item_count = d->count;
    out->hovered = d->hovered;
    out->overlay_visible = IsWindow(d->overlay_hwnd) && IsWindowVisible(d->overlay_hwnd);
    out->dragging = d->dragging;
    out->animating = d->timer_running;
    out->expand_t = d->expand_t;
    out->scroll_offset = d->scroll_offset;
    out->max_scroll = d->max_scroll;
    out->scroll_velocity = d->scroll_vel;
    out->hover_index = d->hover_index;
    out->focused_index = d->focused_index;
    out->last_frame_ms = d->last_frame_ms;
    out->max_frame_ms = d->max_frame_ms;
    out->frame_count = d->frame_count;
}
