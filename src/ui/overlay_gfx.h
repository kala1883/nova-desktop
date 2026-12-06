#ifndef NOVA_OVERLAY_GFX_H
#define NOVA_OVERLAY_GFX_H
#include <windows.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

/* 32-bit premultiplied BGRA surface helpers for crisp anti-aliased layered popups and Dock rendering. */
typedef struct NovaSurface {
    int w;
    int h;
    HDC dc;
    HBITMAP bmp;
    HGDIOBJ old_bmp;
    uint32_t *bits;
} NovaSurface;

static inline uint32_t nova_argb_premul(BYTE a, COLORREF c) {
    uint32_t r = (uint32_t)GetRValue(c) * a / 255;
    uint32_t g = (uint32_t)GetGValue(c) * a / 255;
    uint32_t b = (uint32_t)GetBValue(c) * a / 255;
    return ((uint32_t)a << 24) | (r << 16) | (g << 8) | b;
}

static inline uint32_t nova_blend_premul(uint32_t dst, uint32_t src_pm) {
    uint32_t sa = src_pm >> 24;
    if (sa == 0) return dst;
    if (sa == 255) return src_pm;
    uint32_t inv = 255 - sa;
    uint32_t da = (dst >> 24) & 0xFF;
    uint32_t dr = (dst >> 16) & 0xFF;
    uint32_t dg = (dst >> 8) & 0xFF;
    uint32_t db = dst & 0xFF;
    uint32_t oa = sa + (da * inv + 127) / 255;
    uint32_t or_ = ((src_pm >> 16) & 0xFF) + (dr * inv + 127) / 255;
    uint32_t og = ((src_pm >> 8) & 0xFF) + (dg * inv + 127) / 255;
    uint32_t ob = (src_pm & 0xFF) + (db * inv + 127) / 255;
    if (oa > 255) oa = 255;
    if (or_ > 255) or_ = 255;
    if (og > 255) og = 255;
    if (ob > 255) ob = 255;
    return (oa << 24) | (or_ << 16) | (og << 8) | ob;
}

static inline BOOL nova_surface_ensure(NovaSurface *s, int w, int h) {
    if (w < 1) w = 1;
    if (h < 1) h = 1;
    if (s->dc && s->bmp && s->w == w && s->h == h) {
        memset(s->bits, 0, (size_t)w * (size_t)h * 4);
        return TRUE;
    }
    if (s->dc) {
        if (s->old_bmp) SelectObject(s->dc, s->old_bmp);
        if (s->bmp) DeleteObject(s->bmp);
        DeleteDC(s->dc);
        ZeroMemory(s, sizeof(*s));
    }
    HDC screen = GetDC(NULL);
    s->dc = CreateCompatibleDC(screen);
    if (screen) ReleaseDC(NULL, screen);
    if (!s->dc) return FALSE;
    BITMAPINFO bi;
    ZeroMemory(&bi, sizeof(bi));
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = w;
    bi.bmiHeader.biHeight = -h; /* top-down */
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    void *bits = NULL;
    s->bmp = CreateDIBSection(s->dc, &bi, DIB_RGB_COLORS, &bits, NULL, 0);
    if (!s->bmp || !bits) {
        if (s->bmp) DeleteObject(s->bmp);
        DeleteDC(s->dc);
        ZeroMemory(s, sizeof(*s));
        return FALSE;
    }
    s->bits = (uint32_t *)bits;
    s->old_bmp = SelectObject(s->dc, s->bmp);
    s->w = w;
    s->h = h;
    memset(s->bits, 0, (size_t)w * (size_t)h * 4);
    return TRUE;
}

static inline void nova_surface_free(NovaSurface *s) {
    if (!s) return;
    if (s->dc) {
        if (s->old_bmp) SelectObject(s->dc, s->old_bmp);
        if (s->bmp) DeleteObject(s->bmp);
        DeleteDC(s->dc);
    }
    ZeroMemory(s, sizeof(*s));
}

static inline float nova_sdf_round_rect(float px, float py, float cx, float cy, float hx, float hy, float r) {
    float dx = fabsf(px - cx) - (hx - r);
    float dy = fabsf(py - cy) - (hy - r);
    float ox = dx > 0.0f ? dx : 0.0f;
    float oy = dy > 0.0f ? dy : 0.0f;
    float mx = dx > dy ? dx : dy;
    return sqrtf(ox * ox + oy * oy) + (mx < 0.0f ? mx : 0.0f) - r;
}

static inline void nova_argb_round_rect(uint32_t *bits, int bw, int bh, RECT rc, float radius,
                                        COLORREF fill_rgb, BYTE fill_a,
                                        COLORREF border_rgb, BYTE border_a) {
    if (!bits || bw <= 0 || bh <= 0) return;
    int x0 = rc.left < 0 ? 0 : rc.left;
    int y0 = rc.top < 0 ? 0 : rc.top;
    int x1 = rc.right > bw ? bw : rc.right;
    int y1 = rc.bottom > bh ? bh : rc.bottom;
    float rw = (float)(rc.right - rc.left);
    float rh = (float)(rc.bottom - rc.top);
    if (rw <= 0.0f || rh <= 0.0f || x0 >= x1 || y0 >= y1) return;
    float max_r = (rw < rh ? rw : rh) * 0.5f;
    if (radius > max_r) radius = max_r;
    if (radius < 0.5f) radius = 0.5f;
    float cx = rc.left + rw * 0.5f;
    float cy = rc.top + rh * 0.5f;
    float hx = rw * 0.5f;
    float hy = rh * 0.5f;
    BYTE fr = GetRValue(fill_rgb), fg = GetGValue(fill_rgb), fb = GetBValue(fill_rgb);
    BYTE br = GetRValue(border_rgb), bg = GetGValue(border_rgb), bb = GetBValue(border_rgb);

    for (int y = y0; y < y1; y++) {
        uint32_t *row = bits + y * bw;
        float py = (float)y + 0.5f;
        for (int x = x0; x < x1; x++) {
            float px = (float)x + 0.5f;
            float d = nova_sdf_round_rect(px, py, cx, cy, hx, hy, radius);
            if (d > 0.75f) continue;
            float outer_cov = 0.5f - d;
            if (outer_cov > 1.0f) outer_cov = 1.0f;
            if (outer_cov <= 0.0f) continue;
            if (border_a == 0 || d < -1.25f) {
                BYTE a = (BYTE)(fill_a * outer_cov + 0.5f);
                if (a) {
                    uint32_t pm = ((uint32_t)a << 24) | (((uint32_t)fr * a / 255) << 16) | (((uint32_t)fg * a / 255) << 8) | ((uint32_t)fb * a / 255);
                    row[x] = nova_blend_premul(row[x], pm);
                }
            } else {
                float border_t = d + 1.0f;
                if (border_t < 0.0f) border_t = 0.0f;
                if (border_t > 1.0f) border_t = 1.0f;
                float fill_w = (1.0f - border_t) * outer_cov;
                float border_w = border_t * outer_cov;
                float fa = (float)fill_a * fill_w;
                float ba = (float)border_a * border_w;
                float ta = fa + ba;
                if (ta > 0.5f) {
                    BYTE a = (BYTE)(ta > 255.0f ? 255.0f : ta + 0.5f);
                    BYTE rr = (BYTE)((fr * fa + br * ba) / 255.0f + 0.5f);
                    BYTE gg = (BYTE)((fg * fa + bg * ba) / 255.0f + 0.5f);
                    BYTE bbc = (BYTE)((fb * fa + bb * ba) / 255.0f + 0.5f);
                    uint32_t pm = ((uint32_t)a << 24) | ((uint32_t)rr << 16) | ((uint32_t)gg << 8) | bbc;
                    row[x] = nova_blend_premul(row[x], pm);
                }
            }
        }
    }
}

static inline void nova_argb_glass_capsule(uint32_t *bits, int bw, int bh, RECT rc, float radius,
                                           COLORREF top_rgb, COLORREF bot_rgb, BYTE fill_a,
                                           COLORREF border_rgb, BYTE border_a,
                                           COLORREF highlight_rgb, BYTE highlight_a) {
    if (!bits || bw <= 0 || bh <= 0) return;
    int x0 = rc.left < 0 ? 0 : rc.left;
    int y0 = rc.top < 0 ? 0 : rc.top;
    int x1 = rc.right > bw ? bw : rc.right;
    int y1 = rc.bottom > bh ? bh : rc.bottom;
    float rw = (float)(rc.right - rc.left);
    float rh = (float)(rc.bottom - rc.top);
    if (rw <= 0.0f || rh <= 0.0f || x0 >= x1 || y0 >= y1) return;
    float max_r = (rw < rh ? rw : rh) * 0.5f;
    if (radius > max_r) radius = max_r;
    if (radius < 0.5f) radius = 0.5f;
    float cx = rc.left + rw * 0.5f;
    float cy = rc.top + rh * 0.5f;
    float hx = rw * 0.5f;
    float hy = rh * 0.5f;
    float tr = GetRValue(top_rgb), tg = GetGValue(top_rgb), tb = GetBValue(top_rgb);
    float br_f = GetRValue(bot_rgb), bg_f = GetGValue(bot_rgb), bb_f = GetBValue(bot_rgb);
    BYTE er = GetRValue(border_rgb), eg = GetGValue(border_rgb), eb = GetBValue(border_rgb);
    BYTE hr = GetRValue(highlight_rgb), hg = GetGValue(highlight_rgb), hb = GetBValue(highlight_rgb);

    for (int y = y0; y < y1; y++) {
        uint32_t *row = bits + y * bw;
        float py = (float)y + 0.5f;
        float gy = (py - (float)rc.top) / rh;
        if (gy < 0.0f) gy = 0.0f;
        if (gy > 1.0f) gy = 1.0f;
        float fr = tr + (br_f - tr) * gy;
        float fg = tg + (bg_f - tg) * gy;
        float fb = tb + (bb_f - tb) * gy;
        BOOL in_top_rim = (py < (float)rc.top + radius + 3.0f);
        for (int x = x0; x < x1; x++) {
            float px = (float)x + 0.5f;
            float d = nova_sdf_round_rect(px, py, cx, cy, hx, hy, radius);
            if (d > 0.75f) continue;
            float outer_cov = 0.5f - d;
            if (outer_cov > 1.0f) outer_cov = 1.0f;
            if (outer_cov <= 0.0f) continue;
            if (border_a == 0 || d < -1.25f) {
                BYTE a = (BYTE)(fill_a * outer_cov + 0.5f);
                if (a) {
                    uint32_t pm = ((uint32_t)a << 24) |
                                  (((uint32_t)(fr * a / 255.0f)) << 16) |
                                  (((uint32_t)(fg * a / 255.0f)) << 8) |
                                  ((uint32_t)(fb * a / 255.0f));
                    row[x] = nova_blend_premul(row[x], pm);
                }
                if (highlight_a > 0 && in_top_rim && d > -2.25f && d <= -1.0f) {
                    float rim_t = 1.0f - fabsf(d + 1.6f) / 0.65f;
                    if (rim_t > 0.0f) {
                        BYTE ha = (BYTE)(highlight_a * rim_t * outer_cov + 0.5f);
                        if (ha) {
                            uint32_t hpm = nova_argb_premul(ha, RGB(hr, hg, hb));
                            row[x] = nova_blend_premul(row[x], hpm);
                        }
                    }
                }
            } else {
                float border_t = d + 1.0f;
                if (border_t < 0.0f) border_t = 0.0f;
                if (border_t > 1.0f) border_t = 1.0f;
                float fill_w = (1.0f - border_t) * outer_cov;
                float border_w = border_t * outer_cov;
                float fa = (float)fill_a * fill_w;
                float ba = (float)border_a * border_w;
                float ta = fa + ba;
                if (ta > 0.5f) {
                    BYTE a = (BYTE)(ta > 255.0f ? 255.0f : ta + 0.5f);
                    BYTE rr = (BYTE)((fr * fa + er * ba) / 255.0f + 0.5f);
                    BYTE gg = (BYTE)((fg * fa + eg * ba) / 255.0f + 0.5f);
                    BYTE bbc = (BYTE)((fb * fa + eb * ba) / 255.0f + 0.5f);
                    uint32_t pm = ((uint32_t)a << 24) | ((uint32_t)rr << 16) | ((uint32_t)gg << 8) | bbc;
                    row[x] = nova_blend_premul(row[x], pm);
                }
            }
        }
    }
}

static inline void nova_draw_vgradient_gdi(HDC dc, RECT rc, COLORREF top_rgb, COLORREF bot_rgb) {
    int h = rc.bottom - rc.top;
    if (!dc || h <= 0 || rc.right <= rc.left) return;
    if (top_rgb == bot_rgb || h == 1) {
        HBRUSH br = CreateSolidBrush(top_rgb);
        if (br) { FillRect(dc, &rc, br); DeleteObject(br); }
        return;
    }
    int tr = GetRValue(top_rgb), tg = GetGValue(top_rgb), tb = GetBValue(top_rgb);
    int br = GetRValue(bot_rgb), bg = GetGValue(bot_rgb), bb = GetBValue(bot_rgb);
    for (int y = 0; y < h; y++) {
        int r = tr + (br - tr) * y / (h - 1);
        int g = tg + (bg - tg) * y / (h - 1);
        int b = tb + (bb - tb) * y / (h - 1);
        RECT strip = { rc.left, rc.top + y, rc.right, rc.top + y + 1 };
        HBRUSH sb = CreateSolidBrush(RGB(r, g, b));
        if (sb) { FillRect(dc, &strip, sb); DeleteObject(sb); }
    }
}

static inline void nova_argb_shadow(uint32_t *bits, int bw, int bh, RECT card, float radius, int spread, BYTE max_alpha) {
    if (!bits || spread <= 0 || max_alpha == 0) return;
    for (int s = spread; s >= 1; s -= 2) {
        RECT r = { card.left - s, card.top - s / 2 + 2, card.right + s, card.bottom + s + 2 };
        float t = 1.0f - (float)s / (float)(spread + 1);
        BYTE a = (BYTE)(max_alpha * t * t * 0.35f + 0.5f);
        if (a > 0) nova_argb_round_rect(bits, bw, bh, r, radius + (float)s * 0.6f, RGB(0, 0, 0), a, RGB(0, 0, 0), 0);
    }
}

static inline void nova_argb_circle(uint32_t *bits, int bw, int bh, float cx, float cy, float r, COLORREF rgb, BYTE alpha) {
    int x0 = (int)floorf(cx - r - 1.0f);
    int y0 = (int)floorf(cy - r - 1.0f);
    int x1 = (int)ceilf(cx + r + 1.0f);
    int y1 = (int)ceilf(cy + r + 1.0f);
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > bw) x1 = bw;
    if (y1 > bh) y1 = bh;
    BYTE cr = GetRValue(rgb), cg = GetGValue(rgb), cb = GetBValue(rgb);
    for (int y = y0; y < y1; y++) {
        uint32_t *row = bits + y * bw;
        float dy = (float)y + 0.5f - cy;
        for (int x = x0; x < x1; x++) {
            float dx = (float)x + 0.5f - cx;
            float d = sqrtf(dx * dx + dy * dy) - r;
            if (d > 0.75f) continue;
            float cov = 0.5f - d;
            if (cov > 1.0f) cov = 1.0f;
            if (cov <= 0.0f) continue;
            BYTE a = (BYTE)(alpha * cov + 0.5f);
            if (a) {
                uint32_t pm = ((uint32_t)a << 24) | (((uint32_t)cr * a / 255) << 16) | (((uint32_t)cg * a / 255) << 8) | ((uint32_t)cb * a / 255);
                row[x] = nova_blend_premul(row[x], pm);
            }
        }
    }
}

static inline void nova_blit_icon_scaled(uint32_t *dst, int dw, int dh, RECT clip,
                                         const uint32_t *src, int sw, int sh,
                                         int dx, int dy, int tw, int th, BYTE global_alpha);

/* Convert an HICON into a premultiplied 32-bit BGRA pixel buffer of size out_sz x out_sz. */
static inline uint32_t *nova_icon_to_argb(HICON icon, int out_sz) {
    if (!icon || out_sz <= 0) return NULL;
    uint32_t *pixels = (uint32_t *)calloc((size_t)out_sz * (size_t)out_sz, sizeof(uint32_t));
    if (!pixels) return NULL;
    NovaSurface tmp = {0};
    if (!nova_surface_ensure(&tmp, out_sz, out_sz)) { free(pixels); return NULL; }
    DrawIconEx(tmp.dc, 0, 0, icon, out_sz, out_sz, 0, NULL, DI_NORMAL);
    /* Verify whether DrawIconEx produced non-zero alpha; legacy 1bpp mask icons may leave alpha=0. */
    BOOL has_alpha = FALSE;
    int total = out_sz * out_sz;
    for (int i = 0; i < total; i++) {
        if ((tmp.bits[i] >> 24) != 0) { has_alpha = TRUE; break; }
    }
    if (!has_alpha) {
        ICONINFO ii;
        ZeroMemory(&ii, sizeof(ii));
        if (GetIconInfo(icon, &ii)) {
            if (ii.hbmMask) {
                NovaSurface mask_s = {0};
                if (nova_surface_ensure(&mask_s, out_sz, out_sz)) {
                    DrawIconEx(mask_s.dc, 0, 0, icon, out_sz, out_sz, 0, NULL, DI_MASK);
                    for (int i = 0; i < total; i++) {
                        uint32_t m = mask_s.bits[i] & 0xFF;
                        BYTE a = (BYTE)(255 - m);
                        uint32_t rgb = tmp.bits[i] & 0x00FFFFFF;
                        if (a == 0) tmp.bits[i] = 0;
                        else tmp.bits[i] = ((uint32_t)a << 24) | rgb;
                    }
                    nova_surface_free(&mask_s);
                }
            }
            if (ii.hbmColor) DeleteObject(ii.hbmColor);
            if (ii.hbmMask) DeleteObject(ii.hbmMask);
        }
    } else {
        /* GDI DrawIconEx outputs straight alpha or premultiplied depending on icon; ensure premultiplied valid channels. */
        for (int i = 0; i < total; i++) {
            uint32_t p = tmp.bits[i];
            uint32_t a = p >> 24;
            uint32_t r = (p >> 16) & 0xFF;
            uint32_t g = (p >> 8) & 0xFF;
            uint32_t b = p & 0xFF;
            if (a == 0 && (r || g || b)) { a = 255; }
            if (r > a) r = a;
            if (g > a) g = a;
            if (b > a) b = a;
            tmp.bits[i] = (a << 24) | (r << 16) | (g << 8) | b;
        }
    }
    /* Legacy Win32 icons extracted via larger image lists may occupy only a top-left quadrant. */
    int min_x = out_sz, min_y = out_sz, max_x = -1, max_y = -1;
    for (int y = 0; y < out_sz; y++) {
        const uint32_t *row = tmp.bits + y * out_sz;
        for (int x = 0; x < out_sz; x++) {
            if ((row[x] >> 24) > 12) {
                if (x < min_x) min_x = x;
                if (x > max_x) max_x = x;
                if (y < min_y) min_y = y;
                if (y > max_y) max_y = y;
            }
        }
    }
    if (max_x >= min_x && min_x < out_sz / 4 && min_y < out_sz / 4 &&
        max_x < out_sz * 72 / 100 && max_y < out_sz * 72 / 100) {
        int src_side = max(16, max(max_x + 1, max_y + 1));
        if (src_side < out_sz) {
            uint32_t *cropped = (uint32_t *)malloc((size_t)src_side * (size_t)src_side * sizeof(uint32_t));
            if (cropped) {
                for (int y = 0; y < src_side; y++) {
                    memcpy(cropped + y * src_side, tmp.bits + y * out_sz, (size_t)src_side * sizeof(uint32_t));
                }
                RECT full_clip = { 0, 0, out_sz, out_sz };
                nova_blit_icon_scaled(pixels, out_sz, out_sz, full_clip, cropped, src_side, src_side, 0, 0, out_sz, out_sz, 255);
                free(cropped);
                nova_surface_free(&tmp);
                return pixels;
            }
        }
    }

    memcpy(pixels, tmp.bits, (size_t)total * sizeof(uint32_t));
    nova_surface_free(&tmp);
    return pixels;
}

/* High-quality bilinear scale & alpha composite of premultiplied BGRA icon into target buffer. */
static inline void nova_blit_icon_scaled(uint32_t *dst, int dw, int dh, RECT clip,
                                         const uint32_t *src, int sw, int sh,
                                         int dx, int dy, int tw, int th, BYTE global_alpha) {
    if (!dst || !src || sw <= 0 || sh <= 0 || tw <= 0 || th <= 0 || global_alpha == 0) return;
    int x0 = dx < clip.left ? clip.left : dx;
    int y0 = dy < clip.top ? clip.top : dy;
    int x1 = dx + tw > clip.right ? clip.right : dx + tw;
    int y1 = dy + th > clip.bottom ? clip.bottom : dy + th;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > dw) x1 = dw;
    if (y1 > dh) y1 = dh;
    if (x0 >= x1 || y0 >= y1) return;

    float sx_scale = (float)sw / (float)tw;
    float sy_scale = (float)sh / (float)th;

    for (int y = y0; y < y1; y++) {
        float fy = ((float)(y - dy) + 0.5f) * sy_scale - 0.5f;
        int iy = (int)floorf(fy);
        float wy = fy - (float)iy;
        int iy0 = iy < 0 ? 0 : (iy >= sh ? sh - 1 : iy);
        int iy1 = iy + 1 < 0 ? 0 : (iy + 1 >= sh ? sh - 1 : iy + 1);
        const uint32_t *srow0 = src + iy0 * sw;
        const uint32_t *srow1 = src + iy1 * sw;
        uint32_t *drow = dst + y * dw;
        uint32_t w_y1 = (uint32_t)(wy * 256.0f + 0.5f);
        uint32_t w_y0 = 256 - w_y1;

        for (int x = x0; x < x1; x++) {
            float fx = ((float)(x - dx) + 0.5f) * sx_scale - 0.5f;
            int ix = (int)floorf(fx);
            float wx = fx - (float)ix;
            int ix0 = ix < 0 ? 0 : (ix >= sw ? sw - 1 : ix);
            int ix1 = ix + 1 < 0 ? 0 : (ix + 1 >= sw ? sw - 1 : ix + 1);
            uint32_t w_x1 = (uint32_t)(wx * 256.0f + 0.5f);
            uint32_t w_x0 = 256 - w_x1;

            uint32_t p00 = srow0[ix0], p10 = srow0[ix1];
            uint32_t p01 = srow1[ix0], p11 = srow1[ix1];
            uint32_t w00 = w_x0 * w_y0, w10 = w_x1 * w_y0, w01 = w_x0 * w_y1, w11 = w_x1 * w_y1;

            uint32_t a = (((p00 >> 24) * w00 + (p10 >> 24) * w10 + (p01 >> 24) * w01 + (p11 >> 24) * w11) + 32768) >> 16;
            if (a == 0) continue;
            uint32_t r = ((((p00 >> 16) & 0xFF) * w00 + ((p10 >> 16) & 0xFF) * w10 + ((p01 >> 16) & 0xFF) * w01 + ((p11 >> 16) & 0xFF) * w11) + 32768) >> 16;
            uint32_t g = ((((p00 >> 8) & 0xFF) * w00 + ((p10 >> 8) & 0xFF) * w10 + ((p01 >> 8) & 0xFF) * w01 + ((p11 >> 8) & 0xFF) * w11) + 32768) >> 16;
            uint32_t b = (((p00 & 0xFF) * w00 + (p10 & 0xFF) * w10 + (p01 & 0xFF) * w01 + (p11 & 0xFF) * w11) + 32768) >> 16;

            if (global_alpha < 255) {
                a = (a * global_alpha + 127) / 255;
                r = (r * global_alpha + 127) / 255;
                g = (g * global_alpha + 127) / 255;
                b = (b * global_alpha + 127) / 255;
            }
            if (a > 255) a = 255;
            if (r > a) r = a;
            if (g > a) g = a;
            if (b > a) b = a;
            uint32_t pm = (a << 24) | (r << 16) | (g << 8) | b;
            drow[x] = nova_blend_premul(drow[x], pm);
        }
    }
}

static inline BOOL nova_surface_ensure_scratch(NovaSurface *s, int w, int h) {
    if (w < 1) w = 1;
    if (h < 1) h = 1;
    if (s->dc && s->bmp && s->w >= w && s->h >= h) {
        return TRUE;
    }
    int alloc_w = (s->w > w) ? s->w : w;
    int alloc_h = (s->h > h) ? s->h : h;
    return nova_surface_ensure(s, alloc_w, alloc_h);
}

static inline void nova_argb_fill_rect(uint32_t *bits, int bw, int bh, RECT rc, COLORREF rgb, BYTE alpha) {
    if (!bits || alpha == 0) return;
    int x0 = rc.left < 0 ? 0 : rc.left;
    int y0 = rc.top < 0 ? 0 : rc.top;
    int x1 = rc.right > bw ? bw : rc.right;
    int y1 = rc.bottom > bh ? bh : rc.bottom;
    if (x0 >= x1 || y0 >= y1) return;
    uint32_t pm = nova_argb_premul(alpha, rgb);
    for (int y = y0; y < y1; y++) {
        uint32_t *row = bits + y * bw;
        for (int x = x0; x < x1; x++) row[x] = nova_blend_premul(row[x], pm);
    }
}

/* Draw crisp GDI text onto a 32-bit premultiplied BGRA surface without alpha-zeroing or black fringe.
 * Pass a persistent scratch NovaSurface* to avoid per-frame GDI allocations. */
static inline void nova_argb_draw_text_ex(NovaSurface *dst, NovaSurface *scratch, const wchar_t *str, RECT rc, HFONT font, COLORREF color, UINT flags, BYTE alpha) {
    if (!dst || !dst->bits || !str || !*str || alpha == 0) return;
    int x0 = rc.left < 0 ? 0 : rc.left;
    int y0 = rc.top < 0 ? 0 : rc.top;
    int x1 = rc.right > dst->w ? dst->w : rc.right;
    int y1 = rc.bottom > dst->h ? dst->h : rc.bottom;
    int w = x1 - x0, h = y1 - y0;
    if (w <= 0 || h <= 0) return;

    NovaSurface local_tmp = {0};
    NovaSurface *tmp = scratch ? scratch : &local_tmp;
    if (!nova_surface_ensure_scratch(tmp, w, h)) return;
    for (int y = 0; y < h; y++) {
        uint32_t *r = tmp->bits + y * tmp->w;
        for (int x = 0; x < w; x++) r[x] = 0xFF000000u;
    }
    HFONT old_f = font ? (HFONT)SelectObject(tmp->dc, font) : NULL;
    SetBkMode(tmp->dc, TRANSPARENT);
    SetTextColor(tmp->dc, RGB(255, 255, 255));
    RECT local = { rc.left - x0, rc.top - y0, rc.right - x0, rc.bottom - y0 };
    DrawTextW(tmp->dc, str, -1, &local, flags | DT_NOPREFIX);
    if (old_f) SelectObject(tmp->dc, old_f);

    BYTE cr = GetRValue(color), cg = GetGValue(color), cb = GetBValue(color);
    for (int y = 0; y < h; y++) {
        uint32_t *drow = dst->bits + (y0 + y) * dst->w + x0;
        const uint32_t *srow = tmp->bits + y * tmp->w;
        for (int x = 0; x < w; x++) {
            uint32_t p = srow[x];
            uint32_t r = (p >> 16) & 0xFF;
            uint32_t g = (p >> 8) & 0xFF;
            uint32_t b = p & 0xFF;
            uint32_t cov = (r * 77 + g * 150 + b * 29) >> 8;
            if (cov == 0) continue;
            uint32_t a = (cov * alpha + 127) / 255;
            if (a == 0) continue;
            uint32_t pm = (a << 24) | (((cr * a) / 255) << 16) | (((cg * a) / 255) << 8) | ((cb * a) / 255);
            drow[x] = nova_blend_premul(drow[x], pm);
        }
    }
    if (!scratch) nova_surface_free(&local_tmp);
}

static inline void nova_argb_draw_text(NovaSurface *dst, const wchar_t *str, RECT rc, HFONT font, COLORREF color, UINT flags, BYTE alpha) {
    nova_argb_draw_text_ex(dst, NULL, str, rc, font, color, flags, alpha);
}

/* Anti-aliased rounded-cap line segment (radius = half stroke thickness). */
static inline void nova_argb_line_aa(uint32_t *bits, int bw, int bh,
                                     float x0, float y0, float x1, float y1,
                                     float radius, COLORREF rgb, BYTE alpha) {
    if (!bits || bw <= 0 || bh <= 0 || alpha == 0 || radius <= 0.0f) return;
    float pad = radius + 1.5f;
    int ix0 = (int)floorf((x0 < x1 ? x0 : x1) - pad);
    int iy0 = (int)floorf((y0 < y1 ? y0 : y1) - pad);
    int ix1 = (int)ceilf((x0 > x1 ? x0 : x1) + pad);
    int iy1 = (int)ceilf((y0 > y1 ? y0 : y1) + pad);
    if (ix0 < 0) ix0 = 0;
    if (iy0 < 0) iy0 = 0;
    if (ix1 > bw) ix1 = bw;
    if (iy1 > bh) iy1 = bh;
    float vx = x1 - x0, vy = y1 - y0;
    float len2 = vx * vx + vy * vy;
    BYTE cr = GetRValue(rgb), cg = GetGValue(rgb), cb = GetBValue(rgb);
    for (int y = iy0; y < iy1; y++) {
        uint32_t *row = bits + y * bw;
        float py = (float)y + 0.5f;
        for (int x = ix0; x < ix1; x++) {
            float px = (float)x + 0.5f;
            float t = len2 > 1e-6f ? ((px - x0) * vx + (py - y0) * vy) / len2 : 0.0f;
            if (t < 0.0f) t = 0.0f;
            else if (t > 1.0f) t = 1.0f;
            float dx = px - (x0 + vx * t);
            float dy = py - (y0 + vy * t);
            float d = sqrtf(dx * dx + dy * dy) - radius;
            if (d > 0.75f) continue;
            float cov = 0.5f - d;
            if (cov > 1.0f) cov = 1.0f;
            if (cov <= 0.0f) continue;
            BYTE a = (BYTE)(alpha * cov + 0.5f);
            if (a) {
                uint32_t pm = ((uint32_t)a << 24) | (((uint32_t)cr * a / 255) << 16) | (((uint32_t)cg * a / 255) << 8) | ((uint32_t)cb * a / 255);
                row[x] = nova_blend_premul(row[x], pm);
            }
        }
    }
}

/* Anti-aliased circle stroke (ring). */
static inline void nova_argb_ring_aa(uint32_t *bits, int bw, int bh,
                                     float cx, float cy, float r, float half_thick,
                                     COLORREF rgb, BYTE alpha) {
    if (!bits || bw <= 0 || bh <= 0 || alpha == 0 || r <= 0.0f) return;
    float pad = r + half_thick + 1.5f;
    int ix0 = (int)floorf(cx - pad), iy0 = (int)floorf(cy - pad);
    int ix1 = (int)ceilf(cx + pad), iy1 = (int)ceilf(cy + pad);
    if (ix0 < 0) ix0 = 0;
    if (iy0 < 0) iy0 = 0;
    if (ix1 > bw) ix1 = bw;
    if (iy1 > bh) iy1 = bh;
    BYTE cr = GetRValue(rgb), cg = GetGValue(rgb), cb = GetBValue(rgb);
    for (int y = iy0; y < iy1; y++) {
        uint32_t *row = bits + y * bw;
        float dy = (float)y + 0.5f - cy;
        for (int x = ix0; x < ix1; x++) {
            float dx = (float)x + 0.5f - cx;
            float d = fabsf(sqrtf(dx * dx + dy * dy) - r) - half_thick;
            if (d > 0.75f) continue;
            float cov = 0.5f - d;
            if (cov > 1.0f) cov = 1.0f;
            if (cov <= 0.0f) continue;
            BYTE a = (BYTE)(alpha * cov + 0.5f);
            if (a) {
                uint32_t pm = ((uint32_t)a << 24) | (((uint32_t)cr * a / 255) << 16) | (((uint32_t)cg * a / 255) << 8) | ((uint32_t)cb * a / 255);
                row[x] = nova_blend_premul(row[x], pm);
            }
        }
    }
}

/* Anti-aliased circular arc with rounded caps (angles in radians, 0 = +X, CCW/CW in screen coords). */
static inline void nova_argb_arc_aa(uint32_t *bits, int bw, int bh,
                                    float cx, float cy, float r, float half_thick,
                                    float a0, float a1, COLORREF rgb, BYTE alpha) {
    if (!bits || bw <= 0 || bh <= 0 || alpha == 0 || r <= 0.0f) return;
    int segs = 20;
    float da = (a1 - a0) / (float)segs;
    for (int i = 0; i < segs; i++) {
        float t0 = a0 + da * (float)i;
        float t1 = t0 + da;
        nova_argb_line_aa(bits, bw, bh,
                          cx + cosf(t0) * r, cy + sinf(t0) * r,
                          cx + cosf(t1) * r, cy + sinf(t1) * r,
                          half_thick, rgb, alpha);
    }
}

/* Anti-aliased filled triangle using exact signed distance. */
static inline void nova_argb_triangle_aa(uint32_t *bits, int bw, int bh,
                                         float x0, float y0, float x1, float y1, float x2, float y2,
                                         COLORREF rgb, BYTE alpha) {
    if (!bits || bw <= 0 || bh <= 0 || alpha == 0) return;
    float minx = x0 < x1 ? (x0 < x2 ? x0 : x2) : (x1 < x2 ? x1 : x2);
    float maxx = x0 > x1 ? (x0 > x2 ? x0 : x2) : (x1 > x2 ? x1 : x2);
    float miny = y0 < y1 ? (y0 < y2 ? y0 : y2) : (y1 < y2 ? y1 : y2);
    float maxy = y0 > y1 ? (y0 > y2 ? y0 : y2) : (y1 > y2 ? y1 : y2);
    int ix0 = (int)floorf(minx - 1.5f), iy0 = (int)floorf(miny - 1.5f);
    int ix1 = (int)ceilf(maxx + 1.5f), iy1 = (int)ceilf(maxy + 1.5f);
    if (ix0 < 0) ix0 = 0;
    if (iy0 < 0) iy0 = 0;
    if (ix1 > bw) ix1 = bw;
    if (iy1 > bh) iy1 = bh;
    float ex[3] = { x1 - x0, x2 - x1, x0 - x2 };
    float ey[3] = { y1 - y0, y2 - y1, y0 - y2 };
    float vx[3] = { x0, x1, x2 };
    float vy[3] = { y0, y1, y2 };
    float area = (x1 - x0) * (y2 - y0) - (y1 - y0) * (x2 - x0);
    if (fabsf(area) < 1e-4f) return;
    float sign = area > 0.0f ? 1.0f : -1.0f;
    BYTE cr = GetRValue(rgb), cg = GetGValue(rgb), cb = GetBValue(rgb);
    for (int y = iy0; y < iy1; y++) {
        uint32_t *row = bits + y * bw;
        float py = (float)y + 0.5f;
        for (int x = ix0; x < ix1; x++) {
            float px = (float)x + 0.5f;
            float min_d2 = 1e30f;
            BOOL inside = TRUE;
            for (int e = 0; e < 3; e++) {
                float wx = px - vx[e], wy = py - vy[e];
                if ((ex[e] * wy - ey[e] * wx) * sign < 0.0f) inside = FALSE;
                float el2 = ex[e] * ex[e] + ey[e] * ey[e];
                float t = el2 > 1e-6f ? (wx * ex[e] + wy * ey[e]) / el2 : 0.0f;
                if (t < 0.0f) t = 0.0f;
                else if (t > 1.0f) t = 1.0f;
                float dx = wx - ex[e] * t, dy = wy - ey[e] * t;
                float d2 = dx * dx + dy * dy;
                if (d2 < min_d2) min_d2 = d2;
            }
            float d = (inside ? -1.0f : 1.0f) * sqrtf(min_d2);
            if (d > 0.75f) continue;
            float cov = 0.5f - d;
            if (cov > 1.0f) cov = 1.0f;
            if (cov <= 0.0f) continue;
            BYTE a = (BYTE)(alpha * cov + 0.5f);
            if (a) {
                uint32_t pm = ((uint32_t)a << 24) | (((uint32_t)cr * a / 255) << 16) | (((uint32_t)cg * a / 255) << 8) | ((uint32_t)cb * a / 255);
                row[x] = nova_blend_premul(row[x], pm);
            }
        }
    }
}

/* Soft elliptical ambient drop shadow beneath elevated Dock icons. */
static inline void nova_argb_ellipse_shadow(uint32_t *bits, int bw, int bh, RECT clip,
                                            float cx, float cy, float rx, float ry, BYTE max_alpha) {
    if (!bits || max_alpha == 0 || rx <= 1.0f || ry <= 1.0f) return;
    int x0 = (int)floorf(cx - rx), y0 = (int)floorf(cy - ry);
    int x1 = (int)ceilf(cx + rx), y1 = (int)ceilf(cy + ry);
    if (x0 < clip.left) x0 = clip.left;
    if (y0 < clip.top) y0 = clip.top;
    if (x1 > clip.right) x1 = clip.right;
    if (y1 > clip.bottom) y1 = clip.bottom;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > bw) x1 = bw;
    if (y1 > bh) y1 = bh;
    float inv_rx = 1.0f / rx, inv_ry = 1.0f / ry;
    for (int y = y0; y < y1; y++) {
        uint32_t *row = bits + y * bw;
        float ny = ((float)y + 0.5f - cy) * inv_ry;
        float ny2 = ny * ny;
        if (ny2 >= 1.0f) continue;
        for (int x = x0; x < x1; x++) {
            float nx = ((float)x + 0.5f - cx) * inv_rx;
            float r2 = nx * nx + ny2;
            if (r2 >= 1.0f) continue;
            float w = 1.0f - r2;
            BYTE a = (BYTE)(max_alpha * w * w + 0.5f);
            if (a) row[x] = nova_blend_premul(row[x], ((uint32_t)a << 24));
        }
    }
}

/* Authentic macOS frosted-glass Dock tray with smooth gradient, all-around inner glass rim, and hairline border. */
static inline void nova_argb_apple_tray(uint32_t *bits, int bw, int bh, RECT rc, float radius,
                                        COLORREF top_rgb, COLORREF bot_rgb, BYTE fill_a,
                                        COLORREF border_rgb, BYTE border_a,
                                        COLORREF spec_rgb, BYTE top_spec_a, BYTE side_spec_a) {
    if (!bits || bw <= 0 || bh <= 0) return;
    int x0 = rc.left < 0 ? 0 : rc.left;
    int y0 = rc.top < 0 ? 0 : rc.top;
    int x1 = rc.right > bw ? bw : rc.right;
    int y1 = rc.bottom > bh ? bh : rc.bottom;
    float rw = (float)(rc.right - rc.left);
    float rh = (float)(rc.bottom - rc.top);
    if (rw <= 0.0f || rh <= 0.0f || x0 >= x1 || y0 >= y1) return;
    float max_r = (rw < rh ? rw : rh) * 0.5f;
    if (radius > max_r) radius = max_r;
    if (radius < 0.5f) radius = 0.5f;
    float cx = rc.left + rw * 0.5f, cy = rc.top + rh * 0.5f;
    float hx = rw * 0.5f, hy = rh * 0.5f;
    float tr = GetRValue(top_rgb), tg = GetGValue(top_rgb), tb = GetBValue(top_rgb);
    float br_f = GetRValue(bot_rgb), bg_f = GetGValue(bot_rgb), bb_f = GetBValue(bot_rgb);
    BYTE er = GetRValue(border_rgb), eg = GetGValue(border_rgb), eb = GetBValue(border_rgb);
    BYTE sr = GetRValue(spec_rgb), sg = GetGValue(spec_rgb), sb = GetBValue(spec_rgb);

    for (int y = y0; y < y1; y++) {
        uint32_t *row = bits + y * bw;
        float py = (float)y + 0.5f;
        float gy = (py - (float)rc.top) / rh;
        if (gy < 0.0f) gy = 0.0f;
        if (gy > 1.0f) gy = 1.0f;
        float fr = tr + (br_f - tr) * gy;
        float fg = tg + (bg_f - tg) * gy;
        float fb = tb + (bb_f - tb) * gy;
        /* Top specular boost tapers gently down the glass rim */
        float top_w = 1.0f - gy * 1.4f;
        if (top_w < 0.0f) top_w = 0.0f;
        float rim_alpha = (float)side_spec_a + ((float)top_spec_a - (float)side_spec_a) * top_w;
        for (int x = x0; x < x1; x++) {
            float px = (float)x + 0.5f;
            float d = nova_sdf_round_rect(px, py, cx, cy, hx, hy, radius);
            if (d > 0.75f) continue;
            float outer_cov = 0.5f - d;
            if (outer_cov > 1.0f) outer_cov = 1.0f;
            if (outer_cov <= 0.0f) continue;
            if (border_a == 0 || d < -1.15f) {
                BYTE a = (BYTE)(fill_a * outer_cov + 0.5f);
                if (a) {
                    uint32_t pm = ((uint32_t)a << 24) |
                                  (((uint32_t)(fr * a / 255.0f)) << 16) |
                                  (((uint32_t)(fg * a / 255.0f)) << 8) |
                                  ((uint32_t)(fb * a / 255.0f));
                    row[x] = nova_blend_premul(row[x], pm);
                }
                if (rim_alpha > 0.5f && d > -2.35f && d <= -0.95f) {
                    float rim_t = 1.0f - fabsf(d + 1.65f) / 0.72f;
                    if (rim_t > 0.0f) {
                        BYTE ha = (BYTE)(rim_alpha * rim_t * outer_cov + 0.5f);
                        if (ha) row[x] = nova_blend_premul(row[x], nova_argb_premul(ha, RGB(sr, sg, sb)));
                    }
                }
            } else {
                float border_t = d + 1.0f;
                if (border_t < 0.0f) border_t = 0.0f;
                if (border_t > 1.0f) border_t = 1.0f;
                float fill_w = (1.0f - border_t) * outer_cov;
                float border_w = border_t * outer_cov;
                float fa = (float)fill_a * fill_w;
                float ba = (float)border_a * border_w;
                float ta = fa + ba;
                if (ta > 0.5f) {
                    BYTE a = (BYTE)(ta > 255.0f ? 255.0f : ta + 0.5f);
                    BYTE rr = (BYTE)((fr * fa + er * ba) / 255.0f + 0.5f);
                    BYTE gg = (BYTE)((fg * fa + eg * ba) / 255.0f + 0.5f);
                    BYTE bbc = (BYTE)((fb * fa + eb * ba) / 255.0f + 0.5f);
                    uint32_t pm = ((uint32_t)a << 24) | ((uint32_t)rr << 16) | ((uint32_t)gg << 8) | bbc;
                    row[x] = nova_blend_premul(row[x], pm);
                }
            }
        }
    }
}

/* Render a crisp anti-aliased rounded box (with optional vertical gradient and top specular sheen) onto a GDI HDC. */
static inline void nova_gdi_aa_round_rect(HDC dc, RECT rect, float radius,
                                          COLORREF parent_bg, COLORREF top_rgb, COLORREF bot_rgb,
                                          COLORREF border_rgb, BOOL has_border,
                                          COLORREF highlight_rgb, BYTE highlight_a) {
    int w = rect.right - rect.left, h = rect.bottom - rect.top;
    if (!dc || w <= 0 || h <= 0) return;
    NovaSurface s = {0};
    if (!nova_surface_ensure(&s, w, h)) return;
    nova_argb_fill_rect(s.bits, w, h, (RECT){0, 0, w, h}, parent_bg, 255);
    RECT local = { 0, 0, w, h };
    if (top_rgb != bot_rgb || highlight_a > 0) {
        nova_argb_glass_capsule(s.bits, w, h, local, radius, top_rgb, bot_rgb, 255,
                                border_rgb, has_border ? 255 : 0, highlight_rgb, highlight_a);
    } else {
        nova_argb_round_rect(s.bits, w, h, local, radius, top_rgb, 255,
                             border_rgb, has_border ? 255 : 0);
    }
    BitBlt(dc, rect.left, rect.top, w, h, s.dc, 0, 0, SRCCOPY);
    nova_surface_free(&s);
}

#endif
