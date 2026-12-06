#ifndef NOVA_THEMED_UI_H
#define NOVA_THEMED_UI_H

#include <windows.h>
#include <windowsx.h>
#include <commctrl.h>
#include <uxtheme.h>
#include <math.h>
#include "../i18n.h"
#include "../theme.h"
#include "overlay_gfx.h"

#if defined(__GNUC__)
#define NOVA_UI_UNUSED __attribute__((unused))
#else
#define NOVA_UI_UNUSED
#endif

static inline int nova_ui_px(int dpi, int v) {
    return MulDiv(v, dpi > 0 ? dpi : 96, 96);
}

static inline int nova_ui_hwnd_dpi(HWND h) {
    HDC dc = GetDC(h);
    int dpi = dc ? GetDeviceCaps(dc, LOGPIXELSX) : 96;
    if (dc) ReleaseDC(h, dc);
    return dpi > 0 ? dpi : 96;
}

static inline COLORREF nova_ui_shift_rgb(COLORREF c, int delta) {
    int r = (int)GetRValue(c) + delta;
    int g = (int)GetGValue(c) + delta;
    int b = (int)GetBValue(c) + delta;
    if (r < 0) r = 0; else if (r > 255) r = 255;
    if (g < 0) g = 0; else if (g > 255) g = 255;
    if (b < 0) b = 0; else if (b > 255) b = 255;
    return RGB(r, g, b);
}

static inline void nova_ui_set_parent_bg(HWND h, COLORREF bg) {
    if (h && IsWindow(h)) SetPropW(h, L"NovaUiParentBg", (HANDLE)(ULONG_PTR)(bg | 0x01000000u));
}

static inline COLORREF nova_ui_get_parent_bg(HWND h, COLORREF fallback) {
    HANDLE prop = h ? GetPropW(h, L"NovaUiParentBg") : NULL;
    if (prop) return (COLORREF)((ULONG_PTR)prop & 0x00FFFFFFu);
    return fallback;
}

static inline void nova_ui_draw_button(HDC dc, RECT rc, int dpi, HFONT font, const wchar_t *label,
                                       COLORREF parent_bg, BOOL primary, BOOL selected,
                                       BOOL hot, BOOL pressed, BOOL disabled, BOOL focused) {
    int w = rc.right - rc.left, h = rc.bottom - rc.top;
    if (!dc || w <= 0 || h <= 0) return;
    NovaTokens tok = nova_tokens();
    NovaSurface surf = {0};
    if (!nova_surface_ensure(&surf, w, h)) return;
    nova_argb_fill_rect(surf.bits, w, h, (RECT){0, 0, w, h}, parent_bg, 255);

    RECT box = { 1, 1, w - 1, h - 1 };
    if (w > 6 && h > 6 && tok.is_apple) {
        box = (RECT){ 1, 1, w - 1, h - 2 };
    }
    float rad = (float)nova_ui_px(dpi, tok.button_radius);
    BOOL accent_fill = (primary || selected) && !disabled;

    if (tok.is_apple) {
        if (!disabled && !pressed && w > 8 && h > 8) {
            nova_argb_shadow(surf.bits, w, h, box, rad, nova_ui_px(dpi, 2),
                             tok.is_light ? (accent_fill ? 34 : 22) : (accent_fill ? 56 : 38));
        }
        COLORREF top_c, bot_c, edge_c;
        BYTE top_spec = 0, side_spec = 0, edge_a = 225;
        if (disabled) {
            top_c = bot_c = tok.button_disabled;
            edge_c = tok.border;
            edge_a = 150;
        } else if (accent_fill) {
            COLORREF base = (hot || pressed) ? tok.accent_hot : tok.accent;
            top_c = pressed ? nova_ui_shift_rgb(base, -10) : nova_ui_shift_rgb(base, 12);
            bot_c = pressed ? nova_ui_shift_rgb(base, -4) : nova_ui_shift_rgb(base, -14);
            edge_c = nova_ui_shift_rgb(base, -22);
            edge_a = 165;
            top_spec = tok.is_light ? 96 : 62;
            side_spec = 20;
        } else {
            if (tok.is_light) {
                top_c = pressed ? RGB(230, 234, 243) : hot ? RGB(248, 250, 254) : RGB(255, 255, 255);
                bot_c = pressed ? RGB(222, 227, 238) : hot ? RGB(238, 241, 248) : RGB(244, 246, 250);
                edge_c = hot ? RGB(184, 190, 204) : RGB(204, 209, 218);
                top_spec = 200;
                side_spec = 75;
            } else {
                top_c = pressed ? RGB(46, 48, 55) : hot ? RGB(78, 80, 90) : RGB(66, 68, 76);
                bot_c = pressed ? RGB(40, 42, 48) : hot ? RGB(64, 66, 74) : RGB(52, 54, 61);
                edge_c = hot ? RGB(102, 105, 116) : RGB(82, 85, 95);
                top_spec = 56;
                side_spec = 16;
            }
        }
        nova_argb_apple_tray(surf.bits, w, h, box, rad, top_c, bot_c, 255, edge_c, edge_a,
                             RGB(255, 255, 255), top_spec, side_spec);
    } else {
        COLORREF fill = disabled ? tok.button_disabled
            : accent_fill ? ((hot || pressed) ? tok.accent_hot : tok.accent)
            : (hot || pressed) ? tok.hover : tok.button;
        nova_argb_round_rect(surf.bits, w, h, box, rad, fill, 255,
                             accent_fill ? fill : tok.border, accent_fill ? 0 : 230);
    }

    if (focused && !disabled) {
        RECT fr = box;
        InflateRect(&fr, -1, -1);
        nova_argb_round_rect(surf.bits, w, h, fr, max(2.0f, rad - 1.0f), tok.focus, 0, tok.focus, 215);
    }

    if (label && *label) {
        COLORREF fg = disabled ? tok.disabled : accent_fill ? tok.primary_text : tok.text;
        RECT tr = box;
        tr.left += nova_ui_px(dpi, 6);
        tr.right -= nova_ui_px(dpi, 6);
        if (pressed && !disabled) OffsetRect(&tr, 0, 1);
        nova_argb_draw_text(&surf, label, tr, font, fg, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS, 255);
    }

    BitBlt(dc, rc.left, rc.top, w, h, surf.dc, 0, 0, SRCCOPY);
    nova_surface_free(&surf);
}

static inline void nova_ui_draw_segmented_button(HDC dc, RECT rc, int dpi, HFONT font, const wchar_t *label,
                                                 COLORREF parent_bg, BOOL selected, BOOL hot,
                                                 BOOL pressed, BOOL disabled, BOOL focused) {
    NovaTokens tok = nova_tokens();
    if (!tok.is_apple) {
        nova_ui_draw_button(dc, rc, dpi, font, label, parent_bg, FALSE, selected, hot, pressed, disabled, focused);
        return;
    }
    int w = rc.right - rc.left, h = rc.bottom - rc.top;
    if (!dc || w <= 0 || h <= 0) return;
    NovaSurface surf = {0};
    if (!nova_surface_ensure(&surf, w, h)) return;
    nova_argb_fill_rect(surf.bits, w, h, (RECT){0, 0, w, h}, parent_bg, 255);

    RECT box = { 1, 1, w - 1, h - 2 };
    float rad = (float)nova_ui_px(dpi, 7);
    if (selected) {
        if (!disabled && w > 8 && h > 8) {
            nova_argb_shadow(surf.bits, w, h, box, rad, nova_ui_px(dpi, 2), tok.is_light ? 26 : 48);
        }
        COLORREF top_c = tok.is_light ? RGB(255, 255, 255) : RGB(78, 80, 89);
        COLORREF bot_c = tok.is_light ? RGB(248, 249, 252) : RGB(66, 68, 76);
        COLORREF edge_c = tok.is_light ? RGB(202, 206, 216) : RGB(96, 99, 110);
        nova_argb_apple_tray(surf.bits, w, h, box, rad, top_c, bot_c, 255, edge_c, 230,
                             RGB(255, 255, 255), (BYTE)(tok.is_light ? 210 : 60), (BYTE)(tok.is_light ? 80 : 18));
    } else {
        COLORREF fill = disabled ? tok.button_disabled : (hot || pressed) ? tok.hover : tok.tab_track;
        nova_argb_round_rect(surf.bits, w, h, box, rad, fill, 235, tok.border, 140);
    }

    if (focused && !disabled) {
        RECT fr = box;
        InflateRect(&fr, -1, -1);
        nova_argb_round_rect(surf.bits, w, h, fr, max(2.0f, rad - 1.0f), tok.focus, 0, tok.focus, 200);
    }

    if (label && *label) {
        COLORREF fg = disabled ? tok.disabled : selected ? tok.text : tok.muted;
        RECT tr = box;
        tr.left += nova_ui_px(dpi, 6);
        tr.right -= nova_ui_px(dpi, 6);
        nova_argb_draw_text(&surf, label, tr, font, fg, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS, 255);
    }
    BitBlt(dc, rc.left, rc.top, w, h, surf.dc, 0, 0, SRCCOPY);
    nova_surface_free(&surf);
}

static inline void nova_ui_draw_card(HDC dc, RECT rc, int dpi, COLORREF parent_bg) {
    int w = rc.right - rc.left, h = rc.bottom - rc.top;
    if (!dc || w <= 4 || h <= 4) return;
    NovaTokens tok = nova_tokens();
    NovaSurface surf = {0};
    if (!nova_surface_ensure(&surf, w, h)) return;
    nova_argb_fill_rect(surf.bits, w, h, (RECT){0, 0, w, h}, parent_bg, 255);

    int pad = tok.is_apple ? nova_ui_px(dpi, 2) : 0;
    RECT card = { pad, pad, w - pad, h - pad };
    float rad = (float)nova_ui_px(dpi, tok.is_apple ? 10 : 8);
    if (tok.is_apple && tok.is_light && pad > 0) {
        nova_argb_shadow(surf.bits, w, h, card, rad, pad, 22);
    }
    COLORREF edge = tok.is_apple
        ? (tok.is_light ? RGB(214, 218, 226) : RGB(56, 58, 66))
        : tok.border;
    nova_argb_round_rect(surf.bits, w, h, card, rad, tok.panel, 255, edge, 235);
    BitBlt(dc, rc.left, rc.top, w, h, surf.dc, 0, 0, SRCCOPY);
    nova_surface_free(&surf);
}

static inline void nova_ui_draw_input_frame(HDC dc, HWND parent, HWND ctrl, int dpi,
                                            COLORREF parent_bg, COLORREF fill_bg) {
    if (!dc || !parent || !ctrl || !IsWindowVisible(ctrl)) return;
    RECT cr;
    GetWindowRect(ctrl, &cr);
    MapWindowPoints(NULL, parent, (POINT *)&cr, 2);
    RECT outer = cr;
    int pad = nova_ui_px(dpi, 3);
    InflateRect(&outer, pad, pad);
    int w = outer.right - outer.left, h = outer.bottom - outer.top;
    if (w <= 2 || h <= 2) return;

    NovaTokens tok = nova_tokens();
    BOOL focused = (GetFocus() == ctrl);
    NovaSurface surf = {0};
    if (!nova_surface_ensure(&surf, w, h)) return;
    nova_argb_fill_rect(surf.bits, w, h, (RECT){0, 0, w, h}, parent_bg, 255);
    float rad = (float)nova_ui_px(dpi, tok.is_apple ? 7 : 6);
    RECT box = { 0, 0, w, h };
    COLORREF edge = focused ? tok.focus : (tok.is_apple
        ? (tok.is_light ? RGB(202, 207, 217) : RGB(68, 70, 79))
        : tok.border);
    nova_argb_round_rect(surf.bits, w, h, box, rad, fill_bg, 255, edge, focused ? 250 : 225);
    if (focused && tok.is_apple) {
        RECT inner = { 1, 1, w - 1, h - 1 };
        nova_argb_round_rect(surf.bits, w, h, inner, max(2.0f, rad - 1.0f), fill_bg, 0, tok.accent, 195);
    }

    int saved = SaveDC(dc);
    ExcludeClipRect(dc, cr.left, cr.top, cr.right, cr.bottom);
    BitBlt(dc, outer.left, outer.top, w, h, surf.dc, 0, 0, SRCCOPY);
    RestoreDC(dc, saved);
    nova_surface_free(&surf);
}

static inline void nova_ui_draw_listbox_item(DRAWITEMSTRUCT *d, int dpi, HFONT font,
                                             const wchar_t *label, COLORREF bg_color) {
    if (!d || !d->hDC) return;
    int w = d->rcItem.right - d->rcItem.left, h = d->rcItem.bottom - d->rcItem.top;
    if (w <= 0 || h <= 0) return;
    NovaTokens tok = nova_tokens();
    BOOL sel = (d->itemState & ODS_SELECTED) != 0;
    BOOL disabled = (d->itemState & ODS_DISABLED) != 0;

    NovaSurface surf = {0};
    if (!nova_surface_ensure(&surf, w, h)) return;
    nova_argb_fill_rect(surf.bits, w, h, (RECT){0, 0, w, h}, bg_color, 255);

    RECT pill = { nova_ui_px(dpi, 4), nova_ui_px(dpi, 2), w - nova_ui_px(dpi, 4), h - nova_ui_px(dpi, 2) };
    if (sel) {
        if (tok.is_apple) {
            nova_argb_round_rect(surf.bits, w, h, pill, (float)nova_ui_px(dpi, 6), tok.accent, 248, tok.accent, 0);
        } else {
            nova_argb_round_rect(surf.bits, w, h, pill, (float)nova_ui_px(dpi, 7), tok.active_row, 255, tok.active_row, 0);
            RECT bar = { pill.left + nova_ui_px(dpi, 2), pill.top + nova_ui_px(dpi, 5),
                         pill.left + nova_ui_px(dpi, 5), pill.bottom - nova_ui_px(dpi, 5) };
            nova_argb_fill_rect(surf.bits, w, h, bar, tok.accent, 255);
        }
    }

    if (label && *label) {
        COLORREF fg = disabled ? tok.disabled : (sel && tok.is_apple) ? tok.primary_text : tok.text;
        RECT tr = { pill.left + nova_ui_px(dpi, 10), pill.top, pill.right - nova_ui_px(dpi, 8), pill.bottom };
        nova_argb_draw_text(&surf, label, tr, font, fg, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS, 255);
    }

    if (d->itemState & ODS_FOCUS) {
        RECT fr = pill;
        InflateRect(&fr, -1, -1);
        nova_argb_round_rect(surf.bits, w, h, fr, (float)nova_ui_px(dpi, 5), tok.focus, 0, tok.focus, 190);
    }

    BitBlt(d->hDC, d->rcItem.left, d->rcItem.top, w, h, surf.dc, 0, 0, SRCCOPY);
    nova_surface_free(&surf);
}

static inline void nova_ui_draw_combobox_item(DRAWITEMSTRUCT *d, int dpi, HFONT font) {
    if (!d || !d->hDC) return;
    int w = d->rcItem.right - d->rcItem.left, h = d->rcItem.bottom - d->rcItem.top;
    if (w <= 0 || h <= 0) return;
    NovaTokens tok = nova_tokens();
    BOOL sel = (d->itemState & ODS_SELECTED) != 0;
    BOOL disabled = (d->itemState & ODS_DISABLED) != 0;
    BOOL in_edit = (d->itemState & ODS_COMBOBOXEDIT) != 0;

    wchar_t label[160] = L"";
    if (d->itemID != (UINT)-1) {
        SendMessageW(d->hwndItem, CB_GETLBTEXT, d->itemID, (LPARAM)label);
    }

    NovaSurface surf = {0};
    if (!nova_surface_ensure(&surf, w, h)) return;
    COLORREF bg = in_edit ? tok.panel : tok.popup;
    nova_argb_fill_rect(surf.bits, w, h, (RECT){0, 0, w, h}, bg, 255);

    if (sel && !in_edit && !disabled) {
        RECT pill = { nova_ui_px(dpi, 4), nova_ui_px(dpi, 1), w - nova_ui_px(dpi, 4), h - nova_ui_px(dpi, 1) };
        COLORREF hfill = tok.is_apple ? tok.accent : tok.hover;
        nova_argb_round_rect(surf.bits, w, h, pill, (float)nova_ui_px(dpi, 5), hfill, 245, hfill, 0);
    }

    if (label[0]) {
        COLORREF fg = disabled ? tok.disabled : (sel && !in_edit && tok.is_apple) ? tok.primary_text : tok.text;
        RECT tr = { nova_ui_px(dpi, 10), 0, w - nova_ui_px(dpi, 8), h };
        nova_argb_draw_text(&surf, label, tr, font, fg, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS, 255);
    }

    BitBlt(d->hDC, d->rcItem.left, d->rcItem.top, w, h, surf.dc, 0, 0, SRCCOPY);
    nova_surface_free(&surf);
}

static inline void nova_ui_paint_combobox_face(HWND h, HDC dc) {
    RECT rc;
    GetClientRect(h, &rc);
    int w = rc.right - rc.left, hgt = rc.bottom - rc.top;
    if (w <= 0 || hgt <= 0) return;

    NovaTokens tok = nova_tokens();
    int dpi = nova_ui_hwnd_dpi(h);
    COLORREF parent_bg = nova_ui_get_parent_bg(h, tok.bg);
    BOOL disabled = !IsWindowEnabled(h);
    BOOL focused = (GetFocus() == h);
    BOOL hot = GetPropW(h, L"NovaUiHot") != NULL && !disabled;
    BOOL dropped = SendMessageW(h, CB_GETDROPPEDSTATE, 0, 0) != 0;

    int sel = (int)SendMessageW(h, CB_GETCURSEL, 0, 0);
    wchar_t label[160] = L"";
    if (sel >= 0) SendMessageW(h, CB_GETLBTEXT, (WPARAM)sel, (LPARAM)label);
    HFONT font = (HFONT)SendMessageW(h, WM_GETFONT, 0, 0);

    NovaSurface surf = {0};
    if (!nova_surface_ensure(&surf, w, hgt)) return;
    nova_argb_fill_rect(surf.bits, w, hgt, (RECT){0, 0, w, hgt}, parent_bg, 255);

    RECT box = { 0, 0, w, hgt };
    float rad = (float)nova_ui_px(dpi, tok.is_apple ? 7 : 6);
    float u = (float)nova_ui_px(dpi, 1);

    if (tok.is_apple) {
        COLORREF top_c, bot_c, edge_c;
        if (disabled) {
            top_c = bot_c = tok.button_disabled;
            edge_c = tok.border;
        } else if (tok.is_light) {
            top_c = (hot || dropped) ? RGB(248, 250, 254) : RGB(255, 255, 255);
            bot_c = (hot || dropped) ? RGB(238, 242, 249) : RGB(245, 246, 250);
            edge_c = (focused || dropped) ? tok.accent : (hot ? RGB(182, 189, 202) : RGB(204, 209, 218));
        } else {
            top_c = (hot || dropped) ? RGB(68, 70, 79) : RGB(58, 60, 68);
            bot_c = (hot || dropped) ? RGB(56, 58, 66) : RGB(46, 48, 55);
            edge_c = (focused || dropped) ? tok.accent : (hot ? RGB(98, 101, 112) : RGB(76, 79, 88));
        }
        nova_argb_apple_tray(surf.bits, w, hgt, box, rad, top_c, bot_c, 255, edge_c, 235,
                             RGB(255, 255, 255), (BYTE)(tok.is_light ? 195 : 52), (BYTE)(tok.is_light ? 70 : 14));

        /* Signature macOS popup-button accent pill with double chevron */
        int badge_sz = min(hgt - nova_ui_px(dpi, 8), nova_ui_px(dpi, 18));
        if (badge_sz < nova_ui_px(dpi, 12)) badge_sz = max(8, hgt - 6);
        RECT badge = { w - badge_sz - nova_ui_px(dpi, 5), (hgt - badge_sz) / 2,
                       w - nova_ui_px(dpi, 5), (hgt + badge_sz) / 2 };
        COLORREF bfill = disabled ? tok.button_disabled : tok.accent;
        nova_argb_round_rect(surf.bits, w, hgt, badge, (float)nova_ui_px(dpi, 5), bfill, disabled ? 140 : 245, bfill, 0);
        float cx = (float)(badge.left + badge.right) * 0.5f;
        float cy = (float)(badge.top + badge.bottom) * 0.5f;
        COLORREF arrow_c = disabled ? tok.disabled : tok.primary_text;
        float sw = max(0.65f, u * 0.7f);
        /* Up chevron */
        nova_argb_line_aa(surf.bits, w, hgt, cx - 2.6f * u, cy - 1.2f * u, cx, cy - 3.6f * u, sw, arrow_c, 245);
        nova_argb_line_aa(surf.bits, w, hgt, cx, cy - 3.6f * u, cx + 2.6f * u, cy - 1.2f * u, sw, arrow_c, 245);
        /* Down chevron */
        nova_argb_line_aa(surf.bits, w, hgt, cx - 2.6f * u, cy + 1.2f * u, cx, cy + 3.6f * u, sw, arrow_c, 245);
        nova_argb_line_aa(surf.bits, w, hgt, cx, cy + 3.6f * u, cx + 2.6f * u, cy + 1.2f * u, sw, arrow_c, 245);

        RECT tr = { nova_ui_px(dpi, 10), 0, badge.left - nova_ui_px(dpi, 6), hgt };
        if (label[0]) {
            nova_argb_draw_text(&surf, label, tr, font, disabled ? tok.disabled : tok.text,
                                DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS, 255);
        }
    } else {
        COLORREF fill = disabled ? tok.button_disabled : (hot || dropped) ? tok.hover : tok.panel;
        COLORREF edge = (focused || dropped) ? tok.focus : tok.border;
        nova_argb_round_rect(surf.bits, w, hgt, box, rad, fill, 255, edge, 235);
        float cx = (float)(w - nova_ui_px(dpi, 13));
        float cy = (float)hgt * 0.5f;
        COLORREF arrow_c = disabled ? tok.disabled : tok.muted;
        float sw = max(0.7f, u * 0.72f);
        nova_argb_line_aa(surf.bits, w, hgt, cx - 3.2f * u, cy - 1.4f * u, cx, cy + 1.8f * u, sw, arrow_c, 235);
        nova_argb_line_aa(surf.bits, w, hgt, cx, cy + 1.8f * u, cx + 3.2f * u, cy - 1.4f * u, sw, arrow_c, 235);

        RECT tr = { nova_ui_px(dpi, 9), 0, w - nova_ui_px(dpi, 24), hgt };
        if (label[0]) {
            nova_argb_draw_text(&surf, label, tr, font, disabled ? tok.disabled : tok.text,
                                DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS, 255);
        }
    }

    BitBlt(dc, 0, 0, w, hgt, surf.dc, 0, 0, SRCCOPY);
    nova_surface_free(&surf);
}

static LRESULT CALLBACK NOVA_UI_UNUSED nova_ui_combobox_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp,
                                                             UINT_PTR id, DWORD_PTR data) {
    (void)id; (void)data;
    switch (msg) {
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(h, &ps);
        nova_ui_paint_combobox_face(h, dc);
        EndPaint(h, &ps);
        return 0;
    }
    case WM_PRINTCLIENT:
        if (wp) { nova_ui_paint_combobox_face(h, (HDC)wp); return 0; }
        break;
    case WM_MOUSEMOVE:
        if (!GetPropW(h, L"NovaUiHot")) {
            SetPropW(h, L"NovaUiHot", (HANDLE)1);
            TRACKMOUSEEVENT t = { sizeof(t), TME_LEAVE, h, 0 };
            TrackMouseEvent(&t);
            InvalidateRect(h, NULL, FALSE);
        }
        break;
    case WM_MOUSELEAVE:
        if (GetPropW(h, L"NovaUiHot")) {
            RemovePropW(h, L"NovaUiHot");
            InvalidateRect(h, NULL, FALSE);
        }
        break;
    case WM_LBUTTONDOWN:
    case WM_LBUTTONUP:
    case WM_SETFOCUS:
    case WM_KILLFOCUS:
    case WM_ENABLE:
    case CB_SETCURSEL: {
        LRESULT res = DefSubclassProc(h, msg, wp, lp);
        HDC dc = GetDC(h);
        if (dc) { nova_ui_paint_combobox_face(h, dc); ReleaseDC(h, dc); }
        return res;
    }
    case WM_NCDESTROY:
        RemovePropW(h, L"NovaUiHot");
        RemovePropW(h, L"NovaUiParentBg");
        RemoveWindowSubclass(h, nova_ui_combobox_proc, id);
        break;
    }
    return DefSubclassProc(h, msg, wp, lp);
}

static inline void nova_ui_subclass_combobox(HWND cb, COLORREF parent_bg) {
    if (!cb || !IsWindow(cb)) return;
    nova_ui_set_parent_bg(cb, parent_bg);
    SetWindowSubclass(cb, nova_ui_combobox_proc, 7101, 0);
}

static inline void nova_ui_paint_checkbox(HWND h, HDC dc) {
    RECT rc;
    GetClientRect(h, &rc);
    int w = rc.right - rc.left, hgt = rc.bottom - rc.top;
    if (w <= 0 || hgt <= 0) return;

    NovaTokens tok = nova_tokens();
    int dpi = nova_ui_hwnd_dpi(h);
    COLORREF parent_bg = nova_ui_get_parent_bg(h, tok.bg);
    BOOL checked = SendMessageW(h, BM_GETCHECK, 0, 0) == BST_CHECKED;
    BOOL disabled = !IsWindowEnabled(h);
    BOOL focused = (GetFocus() == h);
    BOOL hot = GetPropW(h, L"NovaUiHot") != NULL && !disabled;

    wchar_t label[160] = L"";
    GetWindowTextW(h, label, 160);
    HFONT font = (HFONT)SendMessageW(h, WM_GETFONT, 0, 0);

    NovaSurface surf = {0};
    if (!nova_surface_ensure(&surf, w, hgt)) return;
    nova_argb_fill_rect(surf.bits, w, hgt, (RECT){0, 0, w, hgt}, parent_bg, 255);

    int box_sz = nova_ui_px(dpi, tok.is_apple ? 16 : 15);
    if (box_sz > hgt - 2) box_sz = max(10, hgt - 2);
    RECT box = { nova_ui_px(dpi, 1), (hgt - box_sz) / 2, nova_ui_px(dpi, 1) + box_sz, (hgt + box_sz) / 2 };
    float rad = (float)nova_ui_px(dpi, tok.is_apple ? 5 : 4);
    float u = (float)nova_ui_px(dpi, 1);

    if (checked) {
        COLORREF base = disabled ? tok.button_disabled : (hot ? tok.accent_hot : tok.accent);
        if (tok.is_apple && !disabled) {
            nova_argb_apple_tray(surf.bits, w, hgt, box, rad, nova_ui_shift_rgb(base, 10),
                                 nova_ui_shift_rgb(base, -12), 255, nova_ui_shift_rgb(base, -20), 170,
                                 RGB(255, 255, 255), 85, 16);
        } else {
            nova_argb_round_rect(surf.bits, w, hgt, box, rad, base, 255, base, 0);
        }
        /* Crisp anti-aliased checkmark */
        float bx = (float)box.left, by = (float)box.top, bs = (float)box_sz;
        float sw = max(0.85f, u * 0.9f);
        COLORREF chk_c = disabled ? tok.disabled : tok.primary_text;
        nova_argb_line_aa(surf.bits, w, hgt, bx + bs * 0.24f, by + bs * 0.52f,
                          bx + bs * 0.44f, by + bs * 0.72f, sw, chk_c, 250);
        nova_argb_line_aa(surf.bits, w, hgt, bx + bs * 0.44f, by + bs * 0.72f,
                          bx + bs * 0.77f, by + bs * 0.31f, sw, chk_c, 250);
    } else {
        COLORREF fill = disabled ? tok.button_disabled : (hot ? tok.hover : (tok.is_apple ? (tok.is_light ? RGB(255, 255, 255) : RGB(44, 46, 52)) : tok.input));
        COLORREF edge = focused ? tok.focus : (hot ? tok.accent : tok.border);
        nova_argb_round_rect(surf.bits, w, hgt, box, rad, fill, 255, edge, 235);
    }

    if (focused && !disabled) {
        RECT fr = box;
        InflateRect(&fr, 1, 1);
        if (fr.left < 0) fr.left = 0;
        if (fr.top < 0) fr.top = 0;
        nova_argb_round_rect(surf.bits, w, hgt, fr, rad + 1.0f, tok.focus, 0, tok.focus, 185);
    }

    if (label[0]) {
        RECT tr = { box.right + nova_ui_px(dpi, 8), 0, w - nova_ui_px(dpi, 2), hgt };
        nova_argb_draw_text(&surf, label, tr, font, disabled ? tok.disabled : tok.text,
                            DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS, 255);
    }

    BitBlt(dc, 0, 0, w, hgt, surf.dc, 0, 0, SRCCOPY);
    nova_surface_free(&surf);
}

static LRESULT CALLBACK NOVA_UI_UNUSED nova_ui_checkbox_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp,
                                                             UINT_PTR id, DWORD_PTR data) {
    (void)id; (void)data;
    switch (msg) {
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(h, &ps);
        nova_ui_paint_checkbox(h, dc);
        EndPaint(h, &ps);
        return 0;
    }
    case WM_PRINTCLIENT:
        if (wp) { nova_ui_paint_checkbox(h, (HDC)wp); return 0; }
        break;
    case WM_MOUSEMOVE:
        if (!GetPropW(h, L"NovaUiHot")) {
            SetPropW(h, L"NovaUiHot", (HANDLE)1);
            TRACKMOUSEEVENT t = { sizeof(t), TME_LEAVE, h, 0 };
            TrackMouseEvent(&t);
            HDC dc = GetDC(h);
            if (dc) { nova_ui_paint_checkbox(h, dc); ReleaseDC(h, dc); }
        }
        break;
    case WM_MOUSELEAVE:
        if (GetPropW(h, L"NovaUiHot")) {
            RemovePropW(h, L"NovaUiHot");
            HDC dc = GetDC(h);
            if (dc) { nova_ui_paint_checkbox(h, dc); ReleaseDC(h, dc); }
        }
        break;
    case WM_LBUTTONDOWN:
    case WM_LBUTTONUP:
    case WM_LBUTTONDBLCLK:
    case WM_KEYDOWN:
    case WM_KEYUP:
    case WM_SETFOCUS:
    case WM_KILLFOCUS:
    case WM_ENABLE:
    case WM_CAPTURECHANGED:
    case BM_SETCHECK:
    case BM_SETSTATE: {
        LRESULT res = DefSubclassProc(h, msg, wp, lp);
        HDC dc = GetDC(h);
        if (dc) { nova_ui_paint_checkbox(h, dc); ReleaseDC(h, dc); }
        return res;
    }
    case WM_NCDESTROY:
        RemovePropW(h, L"NovaUiHot");
        RemovePropW(h, L"NovaUiParentBg");
        RemoveWindowSubclass(h, nova_ui_checkbox_proc, id);
        break;
    }
    return DefSubclassProc(h, msg, wp, lp);
}

static inline void nova_ui_subclass_checkbox(HWND chk, COLORREF parent_bg) {
    if (!chk || !IsWindow(chk)) return;
    nova_ui_set_parent_bg(chk, parent_bg);
    SetWindowSubclass(chk, nova_ui_checkbox_proc, 7102, 0);
}

static inline void nova_ui_draw_header_item(NMCUSTOMDRAW *d, int dpi, HFONT font, const wchar_t *label) {
    if (!d || !d->hdc) return;
    NovaTokens tok = nova_tokens();
    RECT rc = d->rc;
    if (tok.is_apple) {
        nova_draw_vgradient_gdi(d->hdc, rc, tok.pane_header, tok.pane_header_bottom);
        HBRUSH sep = CreateSolidBrush(tok.border);
        if (sep) {
            RECT bot = { rc.left, rc.bottom - 1, rc.right, rc.bottom };
            FillRect(d->hdc, &bot, sep);
            RECT rsep = { rc.right - 1, rc.top + nova_ui_px(dpi, 4), rc.right, rc.bottom - nova_ui_px(dpi, 4) };
            FillRect(d->hdc, &rsep, sep);
            DeleteObject(sep);
        }
    } else {
        HBRUSH bg = CreateSolidBrush(tok.panel);
        if (bg) { FillRect(d->hdc, &rc, bg); DeleteObject(bg); }
        HBRUSH sep = CreateSolidBrush(tok.border);
        if (sep) {
            RECT bot = { rc.left, rc.bottom - 1, rc.right, rc.bottom };
            FillRect(d->hdc, &bot, sep);
            DeleteObject(sep);
        }
    }
    RECT area = rc;
    area.left += nova_ui_px(dpi, 8);
    area.right -= nova_ui_px(dpi, 6);
    SetBkMode(d->hdc, TRANSPARENT);
    SetTextColor(d->hdc, tok.is_apple ? tok.muted : tok.text);
    HFONT old = font ? (HFONT)SelectObject(d->hdc, font) : NULL;
    DrawTextW(d->hdc, label ? label : L"", -1, &area, DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS | DT_NOPREFIX);
    if (old) SelectObject(d->hdc, old);
}

static inline void nova_ui_paint_progress(HWND h, HDC dc) {
    RECT rc;
    GetClientRect(h, &rc);
    int w = rc.right - rc.left, hgt = rc.bottom - rc.top;
    if (w <= 0 || hgt <= 0) return;

    NovaTokens tok = nova_tokens();
    COLORREF parent_bg = nova_ui_get_parent_bg(h, tok.bg);
    PBRANGE range = { 0, 100 };
    SendMessageW(h, PBM_GETRANGE, FALSE, (LPARAM)&range);
    int pos = (int)SendMessageW(h, PBM_GETPOS, 0, 0);
    int span = range.iHigh - range.iLow;
    double frac = (span > 0) ? (double)(pos - range.iLow) / (double)span : 0.0;
    if (frac < 0.0) frac = 0.0;
    if (frac > 1.0) frac = 1.0;

    NovaSurface surf = {0};
    if (!nova_surface_ensure(&surf, w, hgt)) return;
    nova_argb_fill_rect(surf.bits, w, hgt, (RECT){0, 0, w, hgt}, parent_bg, 255);

    int bar_h = tok.is_apple ? min(hgt, max(6, hgt - 4)) : hgt;
    int top_y = (hgt - bar_h) / 2;
    RECT track = { 0, top_y, w, top_y + bar_h };
    float rad = tok.is_apple ? ((float)bar_h * 0.5f) : (float)min(4, bar_h / 2);
    nova_argb_round_rect(surf.bits, w, hgt, track, rad, tok.gauge_track, 255, tok.border, tok.is_apple ? 110 : 180);

    int fill_w = (int)(w * frac + 0.5);
    if (fill_w > 0) {
        if (tok.is_apple && fill_w < bar_h) fill_w = min(w, bar_h);
        RECT fill = { 0, top_y, fill_w, top_y + bar_h };
        if (tok.is_apple) {
            nova_argb_apple_tray(surf.bits, w, hgt, fill, rad, nova_ui_shift_rgb(tok.accent, 14),
                                 nova_ui_shift_rgb(tok.accent, -10), 255, tok.accent, 0,
                                 RGB(255, 255, 255), 80, 0);
        } else {
            nova_argb_round_rect(surf.bits, w, hgt, fill, rad, tok.accent, 255, tok.accent, 0);
        }
    }

    BitBlt(dc, 0, 0, w, hgt, surf.dc, 0, 0, SRCCOPY);
    nova_surface_free(&surf);
}

static LRESULT CALLBACK NOVA_UI_UNUSED nova_ui_progress_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp,
                                                             UINT_PTR id, DWORD_PTR data) {
    (void)id; (void)data;
    switch (msg) {
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(h, &ps);
        nova_ui_paint_progress(h, dc);
        EndPaint(h, &ps);
        return 0;
    }
    case PBM_SETPOS:
    case PBM_SETRANGE:
    case PBM_SETRANGE32: {
        LRESULT res = DefSubclassProc(h, msg, wp, lp);
        InvalidateRect(h, NULL, FALSE);
        return res;
    }
    case WM_NCDESTROY:
        RemovePropW(h, L"NovaUiParentBg");
        RemoveWindowSubclass(h, nova_ui_progress_proc, id);
        break;
    }
    return DefSubclassProc(h, msg, wp, lp);
}

static inline void nova_ui_subclass_progress(HWND pb, COLORREF parent_bg) {
    if (!pb || !IsWindow(pb)) return;
    nova_ui_set_parent_bg(pb, parent_bg);
    SetWindowSubclass(pb, nova_ui_progress_proc, 7103, 0);
}

static inline void nova_ui_paint_tabctrl(HWND h, HDC dc) {
    RECT rc;
    GetClientRect(h, &rc);
    int w = rc.right - rc.left, hgt = rc.bottom - rc.top;
    if (w <= 0 || hgt <= 0) return;

    NovaTokens tok = nova_tokens();
    int dpi = nova_ui_hwnd_dpi(h);
    COLORREF parent_bg = nova_ui_get_parent_bg(h, tok.bg);
    int count = TabCtrl_GetItemCount(h);
    int sel = TabCtrl_GetCurSel(h);
    int hot_idx = (int)(INT_PTR)GetPropW(h, L"NovaUiTabHot") - 1;
    HFONT font = (HFONT)SendMessageW(h, WM_GETFONT, 0, 0);

    NovaSurface surf = {0};
    if (!nova_surface_ensure(&surf, w, hgt)) return;
    nova_argb_fill_rect(surf.bits, w, hgt, (RECT){0, 0, w, hgt}, parent_bg, 255);

    if (tok.is_apple && count > 0) {
        /* Compute bounding track around all tabs for authentic macOS Segmented Control */
        RECT first_r = {0}, last_r = {0};
        if (TabCtrl_GetItemRect(h, 0, &first_r) && TabCtrl_GetItemRect(h, count - 1, &last_r)) {
            RECT track = { max(0, first_r.left - nova_ui_px(dpi, 2)),
                           max(0, first_r.top - nova_ui_px(dpi, 2)),
                           min(w, last_r.right + nova_ui_px(dpi, 2)),
                           min(hgt, last_r.bottom + nova_ui_px(dpi, 2)) };
            COLORREF track_edge = tok.is_light ? RGB(208, 212, 220) : RGB(56, 58, 66);
            nova_argb_round_rect(surf.bits, w, hgt, track, (float)nova_ui_px(dpi, 9), tok.tab_track, 255, track_edge, 175);
        }
        for (int i = 0; i < count; i++) {
            RECT ir = {0};
            if (!TabCtrl_GetItemRect(h, i, &ir)) continue;
            wchar_t label[160] = L"";
            TCITEMW item = {0};
            item.mask = TCIF_TEXT;
            item.pszText = label;
            item.cchTextMax = 160;
            TabCtrl_GetItem(h, i, &item);

            BOOL is_sel = (i == sel);
            BOOL is_hot = (i == hot_idx && !is_sel);
            RECT pill = { ir.left + nova_ui_px(dpi, 2), ir.top + nova_ui_px(dpi, 1),
                          ir.right - nova_ui_px(dpi, 2), ir.bottom - nova_ui_px(dpi, 1) };
            if (is_sel) {
                nova_argb_shadow(surf.bits, w, hgt, pill, (float)nova_ui_px(dpi, 7), nova_ui_px(dpi, 2),
                                 tok.is_light ? 30 : 54);
                COLORREF top_c = tok.is_light ? RGB(255, 255, 255) : RGB(78, 80, 90);
                COLORREF bot_c = tok.is_light ? RGB(248, 249, 252) : RGB(66, 68, 76);
                COLORREF edge_c = tok.is_light ? RGB(204, 208, 218) : RGB(98, 101, 112);
                nova_argb_apple_tray(surf.bits, w, hgt, pill, (float)nova_ui_px(dpi, 7), top_c, bot_c, 255, edge_c, 225,
                                     RGB(255, 255, 255), (BYTE)(tok.is_light ? 215 : 64), (BYTE)(tok.is_light ? 80 : 18));
            } else if (is_hot) {
                nova_argb_round_rect(surf.bits, w, hgt, pill, (float)nova_ui_px(dpi, 7), tok.hover, 150, tok.border, 0);
            } else if (i + 1 < count && i + 1 != sel) {
                RECT sep = { ir.right - 1, ir.top + nova_ui_px(dpi, 6), ir.right, ir.bottom - nova_ui_px(dpi, 6) };
                nova_argb_fill_rect(surf.bits, w, hgt, sep, tok.border, 150);
            }
            COLORREF fg = is_sel ? tok.text : is_hot ? tok.text : tok.muted;
            nova_argb_draw_text(&surf, label, pill, font, fg, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS, 255);
        }
    } else {
        for (int i = 0; i < count; i++) {
            RECT ir = {0};
            if (!TabCtrl_GetItemRect(h, i, &ir)) continue;
            wchar_t label[160] = L"";
            TCITEMW item = {0};
            item.mask = TCIF_TEXT;
            item.pszText = label;
            item.cchTextMax = 160;
            TabCtrl_GetItem(h, i, &item);

            BOOL is_sel = (i == sel);
            BOOL is_hot = (i == hot_idx && !is_sel);
            RECT pill = { ir.left + nova_ui_px(dpi, 2), ir.top + nova_ui_px(dpi, 1),
                          ir.right - nova_ui_px(dpi, 2), ir.bottom - nova_ui_px(dpi, 1) };
            COLORREF fill = is_sel ? tok.accent : is_hot ? tok.hover : tok.button;
            nova_argb_round_rect(surf.bits, w, hgt, pill, (float)nova_ui_px(dpi, 6), fill, 255,
                                 is_sel ? fill : tok.border, is_sel ? 0 : 220);
            COLORREF fg = is_sel ? tok.primary_text : tok.text;
            nova_argb_draw_text(&surf, label, pill, font, fg, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS, 255);
        }
    }

    BitBlt(dc, 0, 0, w, hgt, surf.dc, 0, 0, SRCCOPY);
    nova_surface_free(&surf);
}

static LRESULT CALLBACK NOVA_UI_UNUSED nova_ui_tabctrl_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp,
                                                            UINT_PTR id, DWORD_PTR data) {
    (void)id; (void)data;
    switch (msg) {
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(h, &ps);
        nova_ui_paint_tabctrl(h, dc);
        EndPaint(h, &ps);
        return 0;
    }
    case WM_MOUSEMOVE: {
        TRACKMOUSEEVENT t = { sizeof(t), TME_LEAVE, h, 0 };
        TrackMouseEvent(&t);
        TCHITTESTINFO hi = {0};
        hi.pt = (POINT){ GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
        int hit = TabCtrl_HitTest(h, &hi);
        int prev = (int)(INT_PTR)GetPropW(h, L"NovaUiTabHot") - 1;
        if (hit != prev) {
            SetPropW(h, L"NovaUiTabHot", (HANDLE)(INT_PTR)(hit + 1));
            InvalidateRect(h, NULL, FALSE);
        }
        break;
    }
    case WM_MOUSELEAVE:
        if (GetPropW(h, L"NovaUiTabHot")) {
            RemovePropW(h, L"NovaUiTabHot");
            InvalidateRect(h, NULL, FALSE);
        }
        break;
    case WM_NCDESTROY:
        RemovePropW(h, L"NovaUiTabHot");
        RemovePropW(h, L"NovaUiParentBg");
        RemoveWindowSubclass(h, nova_ui_tabctrl_proc, id);
        break;
    }
    return DefSubclassProc(h, msg, wp, lp);
}

static inline void nova_ui_subclass_tabctrl(HWND tab, COLORREF parent_bg) {
    if (!tab || !IsWindow(tab)) return;
    nova_ui_set_parent_bg(tab, parent_bg);
    SetWindowSubclass(tab, nova_ui_tabctrl_proc, 7104, 0);
}

static LRESULT CALLBACK NOVA_UI_UNUSED nova_ui_edit_focus_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp,
                                                               UINT_PTR id, DWORD_PTR data) {
    (void)data;
    if (msg == WM_SETFOCUS || msg == WM_KILLFOCUS) {
        HWND parent = GetParent(h);
        if (parent) {
            RECT cr;
            GetWindowRect(h, &cr);
            MapWindowPoints(NULL, parent, (POINT *)&cr, 2);
            InflateRect(&cr, 8, 8);
            InvalidateRect(parent, &cr, FALSE);
        }
    }
    if (msg == WM_NCDESTROY) RemoveWindowSubclass(h, nova_ui_edit_focus_proc, id);
    return DefSubclassProc(h, msg, wp, lp);
}

static inline void nova_ui_subclass_edit_focus(HWND edit) {
    if (edit && IsWindow(edit)) SetWindowSubclass(edit, nova_ui_edit_focus_proc, 7105, 0);
}

typedef struct NovaMsgBoxData {
    const wchar_t *text;
    const wchar_t *title;
    UINT flags;
    int dpi;
    int client_w;
    int client_h;
    int card_bottom;
    BOOL scrollable;
    HFONT font;
    HBRUSH bg_brush;
    HBRUSH panel_brush;
    HBRUSH input_brush;
    HWND hot_btn;
} NovaMsgBoxData;

static LRESULT CALLBACK NOVA_UI_UNUSED nova_msgbox_btn_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp,
                                                            UINT_PTR id, DWORD_PTR data) {
    NovaMsgBoxData *d = (NovaMsgBoxData *)data;
    if (d && msg == WM_MOUSEMOVE && d->hot_btn != h) {
        if (d->hot_btn) InvalidateRect(d->hot_btn, NULL, FALSE);
        d->hot_btn = h;
        TRACKMOUSEEVENT t = { sizeof(t), TME_LEAVE, h, 0 };
        TrackMouseEvent(&t);
        InvalidateRect(h, NULL, FALSE);
    }
    if (d && (msg == WM_MOUSELEAVE || msg == WM_NCDESTROY)) {
        if (d->hot_btn == h) d->hot_btn = NULL;
        InvalidateRect(h, NULL, FALSE);
    }
    if (msg == WM_NCDESTROY) RemoveWindowSubclass(h, nova_msgbox_btn_proc, id);
    return DefSubclassProc(h, msg, wp, lp);
}

static inline void nova_msgbox_draw_badge(HDC dc, int x, int y, int sz, int dpi, UINT icon_type) {
    NovaTokens tok = nova_tokens();
    NovaSurface surf = {0};
    if (!nova_surface_ensure(&surf, sz, sz)) return;
    COLORREF pbg = tok.is_apple ? tok.panel : tok.bg;
    nova_argb_fill_rect(surf.bits, sz, sz, (RECT){0, 0, sz, sz}, pbg, 255);
    COLORREF badge_c = tok.accent;
    if (icon_type == MB_ICONERROR) badge_c = tok.danger_fill;
    else if (icon_type == MB_ICONWARNING) badge_c = RGB(234, 154, 28);
    float cx = sz * 0.5f, cy = sz * 0.5f, r = sz * 0.44f;
    nova_argb_circle(surf.bits, sz, sz, cx, cy, r, badge_c, 245);
    float u = (float)nova_ui_px(dpi, 1);
    float sw = max(1.0f, u * 1.15f);
    COLORREF fg = RGB(255, 255, 255);
    if (icon_type == MB_ICONERROR) {
        float d = r * 0.40f;
        nova_argb_line_aa(surf.bits, sz, sz, cx - d, cy - d, cx + d, cy + d, sw, fg, 250);
        nova_argb_line_aa(surf.bits, sz, sz, cx + d, cy - d, cx - d, cy + d, sw, fg, 250);
    } else if (icon_type == MB_ICONWARNING) {
        nova_argb_line_aa(surf.bits, sz, sz, cx, cy - r * 0.46f, cx, cy + r * 0.14f, sw, fg, 250);
        nova_argb_circle(surf.bits, sz, sz, cx, cy + r * 0.46f, max(1.3f, u * 1.35f), fg, 250);
    } else if (icon_type == MB_ICONQUESTION) {
        HFONT bf = nova_create_ui_font(dpi, 18, FW_BOLD);
        RECT tr = { 0, 0, sz, sz };
        nova_argb_draw_text(&surf, L"?", tr, bf, fg, DT_CENTER | DT_VCENTER | DT_SINGLELINE, 255);
        if (bf) DeleteObject(bf);
    } else {
        nova_argb_circle(surf.bits, sz, sz, cx, cy - r * 0.42f, max(1.3f, u * 1.35f), fg, 250);
        nova_argb_line_aa(surf.bits, sz, sz, cx, cy - r * 0.08f, cx, cy + r * 0.48f, sw, fg, 250);
    }
    BitBlt(dc, x, y, sz, sz, surf.dc, 0, 0, SRCCOPY);
    nova_surface_free(&surf);
}

static INT_PTR CALLBACK NOVA_UI_UNUSED nova_msgbox_proc(HWND dialog, UINT msg, WPARAM wp, LPARAM lp) {
    NovaMsgBoxData *d = (NovaMsgBoxData *)GetWindowLongPtrW(dialog, DWLP_USER);
    if (msg == WM_INITDIALOG) {
        d = (NovaMsgBoxData *)lp;
        SetWindowLongPtrW(dialog, DWLP_USER, (LONG_PTR)d);
        SetWindowTextW(dialog, (d->title && d->title[0]) ? d->title : L"NOVA Desktop");
        nova_apply_window_chrome(dialog);

        RECT wr = { 0, 0, d->client_w, d->client_h };
        DWORD style = (DWORD)GetWindowLongPtrW(dialog, GWL_STYLE);
        DWORD ex = (DWORD)GetWindowLongPtrW(dialog, GWL_EXSTYLE);
        AdjustWindowRectEx(&wr, style, FALSE, ex);
        int ww = wr.right - wr.left, wh = wr.bottom - wr.top;
        HWND owner = GetWindow(dialog, GW_OWNER);
        MONITORINFO mi = {0}; mi.cbSize = sizeof(mi);
        RECT area = {0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)};
        if (GetMonitorInfoW(MonitorFromWindow(owner ? owner : dialog, MONITOR_DEFAULTTONEAREST), &mi)) area = mi.rcWork;
        int x = area.left + (area.right - area.left - ww) / 2;
        int y = area.top + (area.bottom - area.top - wh) / 2;
        RECT or_rc;
        if (owner && IsWindowVisible(owner) && GetWindowRect(owner, &or_rc)) {
            x = or_rc.left + (or_rc.right - or_rc.left - ww) / 2;
            y = or_rc.top + (or_rc.bottom - or_rc.top - wh) / 2;
        }
        if (x < area.left) x = area.left;
        if (y < area.top) y = area.top;
        if (x + ww > area.right) x = area.right - ww;
        if (y + wh > area.bottom) y = area.bottom - wh;
        SetWindowPos(dialog, NULL, x, y, ww, wh, SWP_NOZORDER | SWP_NOACTIVATE);

        int pad = nova_ui_px(d->dpi, 16);
        int badge_sz = nova_ui_px(d->dpi, 34);
        int text_left = pad + badge_sz + nova_ui_px(d->dpi, 14);
        if (d->scrollable) {
            HWND ed = CreateWindowExW(0, L"EDIT", d->text ? d->text : L"",
                                      WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL,
                                      text_left, pad + nova_ui_px(d->dpi, 4),
                                      d->client_w - text_left - pad - nova_ui_px(d->dpi, 4),
                                      d->card_bottom - pad - nova_ui_px(d->dpi, 14),
                                      dialog, (HMENU)7401, GetModuleHandleW(NULL), NULL);
            if (ed) {
                SendMessageW(ed, WM_SETFONT, (WPARAM)d->font, TRUE);
                SetWindowTheme(ed, nova_light_theme ? L"Explorer" : L"DarkMode_Explorer", NULL);
                SendMessageW(ed, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN, MAKELPARAM(nova_ui_px(d->dpi, 6), nova_ui_px(d->dpi, 6)));
            }
        }

        int btn_w = nova_ui_px(d->dpi, 88), btn_h = nova_ui_px(d->dpi, 32), gap = nova_ui_px(d->dpi, 8);
        int btn_y = d->client_h - btn_h - nova_ui_px(d->dpi, 14);
        BOOL yesno = ((d->flags & MB_TYPEMASK) == MB_YESNO);
        BOOL def2 = ((d->flags & MB_DEFMASK) == MB_DEFBUTTON2);
        HWND focus_btn = NULL;
        if (yesno) {
            HWND b_yes = CreateWindowExW(0, L"BUTTON", nova_text(L"是", L"Yes"),
                                         WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW | (def2 ? 0 : BS_DEFPUSHBUTTON),
                                         d->client_w - pad - btn_w * 2 - gap, btn_y, btn_w, btn_h,
                                         dialog, (HMENU)IDYES, GetModuleHandleW(NULL), NULL);
            HWND b_no = CreateWindowExW(0, L"BUTTON", nova_text(L"否", L"No"),
                                        WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW | (def2 ? BS_DEFPUSHBUTTON : 0),
                                        d->client_w - pad - btn_w, btn_y, btn_w, btn_h,
                                        dialog, (HMENU)IDNO, GetModuleHandleW(NULL), NULL);
            if (b_yes) { SendMessageW(b_yes, WM_SETFONT, (WPARAM)d->font, TRUE); SetWindowSubclass(b_yes, nova_msgbox_btn_proc, 7201, (DWORD_PTR)d); }
            if (b_no) { SendMessageW(b_no, WM_SETFONT, (WPARAM)d->font, TRUE); SetWindowSubclass(b_no, nova_msgbox_btn_proc, 7201, (DWORD_PTR)d); }
            focus_btn = def2 ? b_no : b_yes;
        } else {
            HWND b_ok = CreateWindowExW(0, L"BUTTON", nova_text(L"确定", L"OK"),
                                        WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW | BS_DEFPUSHBUTTON,
                                        d->client_w - pad - btn_w, btn_y, btn_w, btn_h,
                                        dialog, (HMENU)IDOK, GetModuleHandleW(NULL), NULL);
            if (b_ok) { SendMessageW(b_ok, WM_SETFONT, (WPARAM)d->font, TRUE); SetWindowSubclass(b_ok, nova_msgbox_btn_proc, 7201, (DWORD_PTR)d); }
            focus_btn = b_ok;
        }
        if (focus_btn) { SetFocus(focus_btn); return FALSE; }
        return TRUE;
    }
    if (!d) return FALSE;
    switch (msg) {
    case WM_ERASEBKGND: {
        RECT r; GetClientRect(dialog, &r);
        FillRect((HDC)wp, &r, d->bg_brush);
        return TRUE;
    }
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(dialog, &ps);
        NovaTokens tok = nova_tokens();
        int pad = nova_ui_px(d->dpi, 12);
        if (tok.is_apple) {
            RECT card = { pad, nova_ui_px(d->dpi, 10), d->client_w - pad, d->card_bottom };
            nova_ui_draw_card(dc, card, d->dpi, tok.bg);
        }
        int badge_sz = nova_ui_px(d->dpi, 34);
        int bx = nova_ui_px(d->dpi, 18), by = nova_ui_px(d->dpi, 20);
        nova_msgbox_draw_badge(dc, bx, by, badge_sz, d->dpi, d->flags & MB_ICONMASK);
        if (d->scrollable) {
            nova_ui_draw_input_frame(dc, dialog, GetDlgItem(dialog, 7401), d->dpi, tok.is_apple ? tok.panel : tok.bg, tok.input);
        } else if (d->text && d->text[0]) {
            RECT tr = { bx + badge_sz + nova_ui_px(d->dpi, 14), nova_ui_px(d->dpi, 20),
                        d->client_w - nova_ui_px(d->dpi, 20), d->card_bottom - nova_ui_px(d->dpi, 10) };
            HFONT old = d->font ? (HFONT)SelectObject(dc, d->font) : NULL;
            SetBkMode(dc, TRANSPARENT);
            SetTextColor(dc, tok.text);
            DrawTextW(dc, d->text, -1, &tr, DT_LEFT | DT_TOP | DT_WORDBREAK | DT_NOPREFIX);
            if (old) SelectObject(dc, old);
        }
        EndPaint(dialog, &ps);
        return TRUE;
    }
    case WM_DRAWITEM: {
        DRAWITEMSTRUCT *di = (DRAWITEMSTRUCT *)lp;
        BOOL yesno = ((d->flags & MB_TYPEMASK) == MB_YESNO);
        BOOL def2 = ((d->flags & MB_DEFMASK) == MB_DEFBUTTON2);
        BOOL primary = yesno ? (def2 ? (di->CtlID == IDNO) : (di->CtlID == IDYES)) : (di->CtlID == IDOK);
        BOOL hot = (d->hot_btn == di->hwndItem);
        BOOL pressed = (di->itemState & ODS_SELECTED) != 0;
        BOOL disabled = (di->itemState & ODS_DISABLED) != 0;
        wchar_t cap[64] = L""; GetWindowTextW(di->hwndItem, cap, 64);
        nova_ui_draw_button(di->hDC, di->rcItem, d->dpi, d->font, cap, nova_theme_bg(),
                            primary, FALSE, hot, pressed, disabled, (di->itemState & ODS_FOCUS) != 0);
        return TRUE;
    }
    case WM_CTLCOLOREDIT:
    case WM_CTLCOLORSTATIC:
        SetTextColor((HDC)wp, nova_theme_text());
        SetBkColor((HDC)wp, nova_theme_input());
        return (INT_PTR)d->input_brush;
    case DM_GETDEFID: {
        BOOL yesno = ((d->flags & MB_TYPEMASK) == MB_YESNO);
        BOOL def2 = ((d->flags & MB_DEFMASK) == MB_DEFBUTTON2);
        WORD def_id = yesno ? (def2 ? IDNO : IDYES) : IDOK;
        SetWindowLongPtrW(dialog, DWLP_MSGRESULT, MAKELRESULT(def_id, DC_HASDEFID));
        return TRUE;
    }
    case WM_COMMAND: {
        int id = LOWORD(wp);
        if (id == IDOK || id == IDYES || id == IDNO) { EndDialog(dialog, id); return TRUE; }
        if (id == IDCANCEL) {
            EndDialog(dialog, ((d->flags & MB_TYPEMASK) == MB_YESNO) ? IDNO : IDOK);
            return TRUE;
        }
        break;
    }
    case WM_CLOSE:
        EndDialog(dialog, ((d->flags & MB_TYPEMASK) == MB_YESNO) ? IDNO : IDOK);
        return TRUE;
    }
    return FALSE;
}

static inline int nova_message_box(HWND owner, const wchar_t *text, const wchar_t *title, UINT flags) {
    NovaMsgBoxData d;
    ZeroMemory(&d, sizeof(d));
    d.text = text ? text : L"";
    d.title = title ? title : L"NOVA Desktop";
    d.flags = flags;
    d.dpi = nova_ui_hwnd_dpi(owner);
    d.font = nova_create_ui_font(d.dpi, 14, FW_NORMAL);
    NovaTokens tok = nova_tokens();
    d.bg_brush = CreateSolidBrush(tok.bg);
    d.panel_brush = CreateSolidBrush(tok.panel);
    d.input_brush = CreateSolidBrush(tok.input);

    int text_len = lstrlenW(d.text);
    int content_w = nova_ui_px(d.dpi, text_len > 220 ? 440 : 340);
    RECT meas = { 0, 0, content_w, 0 };
    HDC dc = GetDC(NULL);
    if (dc) {
        HFONT old = d.font ? (HFONT)SelectObject(dc, d.font) : NULL;
        DrawTextW(dc, d.text, -1, &meas, DT_CALCRECT | DT_WORDBREAK | DT_NOPREFIX);
        if (old) SelectObject(dc, old);
        ReleaseDC(NULL, dc);
    }
    int max_text_h = nova_ui_px(d.dpi, 320);
    int min_text_h = nova_ui_px(d.dpi, 42);
    int text_h = meas.bottom - meas.top;
    if (text_h > max_text_h) { d.scrollable = TRUE; text_h = max_text_h; }
    if (text_h < min_text_h) text_h = min_text_h;

    int pad = nova_ui_px(d.dpi, 18);
    int badge_sz = nova_ui_px(d.dpi, 34);
    d.client_w = pad + badge_sz + nova_ui_px(d.dpi, 14) + max(content_w, meas.right - meas.left) + pad;
    int max_cw = nova_ui_px(d.dpi, 600), min_cw = nova_ui_px(d.dpi, 360);
    if (d.client_w > max_cw) d.client_w = max_cw;
    if (d.client_w < min_cw) d.client_w = min_cw;
    d.card_bottom = nova_ui_px(d.dpi, 22) + text_h + nova_ui_px(d.dpi, 18);
    d.client_h = d.card_bottom + nova_ui_px(d.dpi, 58);

    struct { DLGTEMPLATE dialog; WORD menu, window_class, title; } def;
    ZeroMemory(&def, sizeof(def));
    def.dialog.style = WS_POPUP | WS_CAPTION | WS_SYSMENU | DS_MODALFRAME | DS_CENTER;
    def.dialog.cx = 220;
    def.dialog.cy = 100;
    INT_PTR res = DialogBoxIndirectParamW(GetModuleHandleW(NULL), &def.dialog,
                                          owner ? GetAncestor(owner, GA_ROOT) : NULL,
                                          nova_msgbox_proc, (LPARAM)&d);
    if (d.font) DeleteObject(d.font);
    if (d.bg_brush) DeleteObject(d.bg_brush);
    if (d.panel_brush) DeleteObject(d.panel_brush);
    if (d.input_brush) DeleteObject(d.input_brush);
    if (res <= 0) return MessageBoxW(owner, text, title, flags);
    return (int)res;
}

#endif
