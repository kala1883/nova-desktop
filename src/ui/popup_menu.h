#ifndef NOVA_POPUP_MENU_H
#define NOVA_POPUP_MENU_H

#include <windows.h>
#include <windowsx.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "../theme.h"
#include "overlay_gfx.h"

#define NOVA_POPUP_CLASS L"NovaThemedPopupWnd"
#define NOVA_POPUP_SUB_CLASS L"NovaThemedPopupSubWnd"
#define NOVA_POPUP_MAX_ITEMS 48
#define NOVA_POPUP_SUB_TIMER 8401
#define NOVA_POPUP_SUB_GRACE_MS 210

enum NovaPopupKind {
    NOVA_POPUP_ITEM = 0,
    NOVA_POPUP_SEPARATOR = 1,
    NOVA_POPUP_HEADER = 2,
    NOVA_POPUP_SUBMENU = 3
};

enum NovaPopupAlign {
    NOVA_POPUP_ALIGN_LEFT = 0,
    NOVA_POPUP_ALIGN_RIGHT = 1,
    NOVA_POPUP_ACTIVATE = 2
};

typedef struct NovaPopupItem NovaPopupItem;
struct NovaPopupItem {
    int kind;
    UINT id;
    const wchar_t *label;
    const wchar_t *shortcut;
    BOOL checked;
    BOOL disabled;
    const NovaPopupItem *children;
    int child_count;
};

typedef struct NovaPopupPanel {
    HWND hwnd;
    NovaPopupItem items[NOVA_POPUP_MAX_ITEMS];
    wchar_t labels[NOVA_POPUP_MAX_ITEMS][160];
    wchar_t shortcuts[NOVA_POPUP_MAX_ITEMS][40];
    int count;
    RECT item_rects[NOVA_POPUP_MAX_ITEMS];
    int hover_index;
    int win_w;
    int win_h;
    int shadow_pad;
    NovaSurface surface;
    NovaSurface scratch;
} NovaPopupPanel;

typedef struct NovaPopupState {
    HWND owner;
    int dpi;
    HFONT body_font;
    HFONT small_font;
    BOOL done;
    UINT chosen_id;
    int open_sub_parent_idx;
    BOOL sub_close_pending;
    int sub_pending_hover;
    BOOL activate_mode;
    NovaPopupPanel main_panel;
    NovaPopupPanel sub_panel;
} NovaPopupState;

static inline int nova_pm_px(const NovaPopupState *s, int v) {
    int dpi = (s && s->dpi > 0) ? s->dpi : 96;
    return MulDiv(v, dpi, 96);
}

static inline BOOL nova_pm_selectable(const NovaPopupItem *e) {
    return e && (e->kind == NOVA_POPUP_ITEM || e->kind == NOVA_POPUP_SUBMENU) && !e->disabled;
}

static inline void nova_pm_load_panel(NovaPopupPanel *p, const NovaPopupItem *items, int count) {
    if (count > NOVA_POPUP_MAX_ITEMS) count = NOVA_POPUP_MAX_ITEMS;
    if (count < 0) count = 0;
    p->count = count;
    p->hover_index = -1;
    for (int i = 0; i < count; i++) {
        p->items[i] = items[i];
        lstrcpynW(p->labels[i], items[i].label ? items[i].label : L"", 160);
        lstrcpynW(p->shortcuts[i], items[i].shortcut ? items[i].shortcut : L"", 40);
        p->items[i].label = p->labels[i];
        p->items[i].shortcut = p->shortcuts[i];
    }
}

static inline void nova_pm_measure_and_render(NovaPopupState *s, NovaPopupPanel *p) {
    NovaTokens tok = nova_tokens();
    int pad = nova_pm_px(s, 8);
    p->shadow_pad = pad;
    int card_pad_v = nova_pm_px(s, 6);
    int card_pad_h = nova_pm_px(s, 6);
    int row_h = nova_pm_px(s, tok.is_apple ? 30 : 32);
    int hdr_h = nova_pm_px(s, 24);
    int sep_h = nova_pm_px(s, 9);

    BOOL any_checked = FALSE;
    for (int i = 0; i < p->count; i++) {
        if (p->items[i].checked) { any_checked = TRUE; break; }
    }

    HDC meas_dc = GetDC(NULL);
    HFONT old_b = (meas_dc && s->body_font) ? (HFONT)SelectObject(meas_dc, s->body_font) : NULL;
    int max_label = nova_pm_px(s, 110);
    int max_right = 0;
    int y = pad + card_pad_v;
    for (int i = 0; i < p->count; i++) {
        const NovaPopupItem *e = &p->items[i];
        int h = e->kind == NOVA_POPUP_SEPARATOR ? sep_h : e->kind == NOVA_POPUP_HEADER ? hdr_h : row_h;
        if (meas_dc && e->label && *e->label) {
            SIZE sz = {0};
            if (e->kind == NOVA_POPUP_HEADER && s->small_font) SelectObject(meas_dc, s->small_font);
            else if (s->body_font) SelectObject(meas_dc, s->body_font);
            GetTextExtentPoint32W(meas_dc, e->label, lstrlenW(e->label), &sz);
            if (sz.cx > max_label) max_label = sz.cx;
        }
        if (meas_dc && e->shortcut && *e->shortcut) {
            SIZE sz = {0};
            if (s->small_font) SelectObject(meas_dc, s->small_font);
            GetTextExtentPoint32W(meas_dc, e->shortcut, lstrlenW(e->shortcut), &sz);
            if (sz.cx + nova_pm_px(s, 18) > max_right) max_right = sz.cx + nova_pm_px(s, 18);
        }
        if (e->kind == NOVA_POPUP_SUBMENU || e->checked) {
            if (nova_pm_px(s, 26) > max_right) max_right = nova_pm_px(s, 26);
        }
        p->item_rects[i] = (RECT){ pad + card_pad_h, y, 0, y + h };
        y += h;
    }
    if (meas_dc) {
        if (old_b) SelectObject(meas_dc, old_b);
        ReleaseDC(NULL, meas_dc);
    }

    int left_gutter = any_checked ? nova_pm_px(s, 26) : nova_pm_px(s, 12);
    int card_w = min(nova_pm_px(s, 360), max(nova_pm_px(s, 196), left_gutter + max_label + max_right + nova_pm_px(s, 22)));
    int card_h = (y - pad) + card_pad_v;
    p->win_w = card_w + pad * 2;
    p->win_h = card_h + pad * 2;
    for (int i = 0; i < p->count; i++) {
        p->item_rects[i].right = pad + card_w - card_pad_h;
    }

    if (!nova_surface_ensure(&p->surface, p->win_w, p->win_h)) return;
    RECT card = { pad, pad, pad + card_w, pad + card_h };
    float rad = (float)nova_pm_px(s, tok.menu_radius);
    nova_argb_shadow(p->surface.bits, p->win_w, p->win_h, card, rad, nova_pm_px(s, tok.is_apple ? 9 : 7),
                     tok.is_light ? (tok.is_apple ? 52 : 36) : (tok.is_apple ? 96 : 78));
    if (tok.is_apple) {
        nova_argb_glass_capsule(p->surface.bits, p->win_w, p->win_h, card, rad,
                                tok.popup, tok.dock_bg, tok.menu_alpha, tok.border, 235,
                                tok.glass_highlight, (BYTE)(tok.is_light ? 190 : 80));
    } else {
        nova_argb_round_rect(p->surface.bits, p->win_w, p->win_h, card, rad, tok.popup, tok.menu_alpha, tok.border, 235);
    }

    for (int i = 0; i < p->count; i++) {
        const NovaPopupItem *e = &p->items[i];
        RECT rc = p->item_rects[i];
        if (e->kind == NOVA_POPUP_SEPARATOR) {
            int sy = (rc.top + rc.bottom) / 2;
            RECT sep = { rc.left + nova_pm_px(s, 8), sy, rc.right - nova_pm_px(s, 8), sy + 1 };
            nova_argb_fill_rect(p->surface.bits, p->win_w, p->win_h, sep, tok.border, 175);
            continue;
        }
        if (e->kind == NOVA_POPUP_HEADER) {
            RECT tr = { rc.left + nova_pm_px(s, 10), rc.top, rc.right - nova_pm_px(s, 10), rc.bottom };
            nova_argb_draw_text_ex(&p->surface, &p->scratch, e->label, tr, s->small_font, tok.muted,
                                   DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS, 240);
            continue;
        }

        BOOL hovered = (i == p->hover_index) && !e->disabled;
        if (hovered) {
            COLORREF hfill = tok.is_apple ? tok.accent : tok.hover;
            nova_argb_round_rect(p->surface.bits, p->win_w, p->win_h, rc, (float)nova_pm_px(s, tok.is_apple ? 6 : 7),
                                 hfill, tok.is_apple ? 245 : 235, tok.border, 0);
        }

        BOOL apple_hot = tok.is_apple && hovered;
        COLORREF fg = e->disabled ? tok.disabled : apple_hot ? tok.primary_text : tok.text;
        COLORREF secondary_fg = apple_hot ? tok.primary_text : tok.muted;

        if (e->checked) {
            if (tok.is_apple) {
                RECT chk = { rc.left + nova_pm_px(s, 4), rc.top, rc.left + nova_pm_px(s, 22), rc.bottom };
                nova_argb_draw_text_ex(&p->surface, &p->scratch, L"\x2713", chk, s->body_font,
                                       apple_hot ? tok.primary_text : tok.accent,
                                       DT_CENTER | DT_VCENTER | DT_SINGLELINE, 250);
            } else {
                float dx = (float)(rc.left + nova_pm_px(s, 13));
                float dy = (float)((rc.top + rc.bottom) * 0.5f);
                nova_argb_circle(p->surface.bits, p->win_w, p->win_h, dx, dy, (float)max(3, nova_pm_px(s, 3)), tok.accent, 245);
            }
        }

        int right_reserved = nova_pm_px(s, 10);
        if (e->kind == NOVA_POPUP_SUBMENU) {
            RECT chev = { rc.right - nova_pm_px(s, 22), rc.top, rc.right - nova_pm_px(s, 6), rc.bottom };
            nova_argb_draw_text_ex(&p->surface, &p->scratch, L"\x203A", chev, s->body_font, secondary_fg,
                                   DT_CENTER | DT_VCENTER | DT_SINGLELINE, 235);
            right_reserved = nova_pm_px(s, 24);
        } else if (e->shortcut && *e->shortcut) {
            RECT sc = { rc.left + left_gutter, rc.top, rc.right - nova_pm_px(s, 10), rc.bottom };
            nova_argb_draw_text_ex(&p->surface, &p->scratch, e->shortcut, sc, s->small_font, secondary_fg,
                                   DT_RIGHT | DT_VCENTER | DT_SINGLELINE, 220);
            right_reserved = max_right + nova_pm_px(s, 8);
        }

        RECT tr = { rc.left + left_gutter, rc.top, rc.right - right_reserved, rc.bottom };
        nova_argb_draw_text_ex(&p->surface, &p->scratch, e->label, tr, s->body_font, fg,
                               DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS, 255);
    }
}

static inline void nova_pm_present(NovaPopupState *s, NovaPopupPanel *p, POINT screen_pos) {
    nova_pm_measure_and_render(s, p);
    if (!p->surface.dc || !IsWindow(p->hwnd)) return;
    POINT src = { 0, 0 };
    SIZE sz = { p->win_w, p->win_h };
    BLENDFUNCTION bf = { AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };
    UpdateLayeredWindow(p->hwnd, NULL, &screen_pos, &sz, p->surface.dc, &src, 0, &bf, ULW_ALPHA);
    SetWindowPos(p->hwnd, HWND_TOPMOST, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | (s->activate_mode ? 0 : SWP_NOACTIVATE) | SWP_SHOWWINDOW);
}

static inline void nova_pm_redraw(NovaPopupState *s, NovaPopupPanel *p) {
    if (!IsWindow(p->hwnd) || !IsWindowVisible(p->hwnd)) return;
    RECT wr;
    GetWindowRect(p->hwnd, &wr);
    nova_pm_present(s, p, (POINT){ wr.left, wr.top });
}

static inline void nova_pm_cancel_sub_timer(NovaPopupState *s) {
    if (!s) return;
    if (s->sub_close_pending && IsWindow(s->main_panel.hwnd)) {
        KillTimer(s->main_panel.hwnd, NOVA_POPUP_SUB_TIMER);
    }
    s->sub_close_pending = FALSE;
    s->sub_pending_hover = -1;
}

static inline void nova_pm_close_sub(NovaPopupState *s) {
    nova_pm_cancel_sub_timer(s);
    s->open_sub_parent_idx = -1;
    s->sub_panel.hover_index = -1;
    if (IsWindow(s->sub_panel.hwnd)) ShowWindow(s->sub_panel.hwnd, SW_HIDE);
}

static inline void nova_pm_open_sub(NovaPopupState *s, int parent_idx) {
    if (parent_idx < 0 || parent_idx >= s->main_panel.count) { nova_pm_close_sub(s); return; }
    const NovaPopupItem *e = &s->main_panel.items[parent_idx];
    if (e->kind != NOVA_POPUP_SUBMENU || e->disabled || !e->children || e->child_count <= 0) {
        nova_pm_close_sub(s);
        return;
    }
    if (s->open_sub_parent_idx == parent_idx && IsWindowVisible(s->sub_panel.hwnd)) return;
    s->open_sub_parent_idx = parent_idx;
    nova_pm_load_panel(&s->sub_panel, e->children, e->child_count);
    nova_pm_measure_and_render(s, &s->sub_panel);

    RECT main_wr;
    GetWindowRect(s->main_panel.hwnd, &main_wr);
    RECT item_rc = s->main_panel.item_rects[parent_idx];
    MONITORINFO mi = {0}; mi.cbSize = sizeof(mi);
    RECT work = {0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)};
    HMONITOR mon = MonitorFromRect(&main_wr, MONITOR_DEFAULTTONEAREST);
    if (GetMonitorInfoW(mon, &mi)) work = mi.rcWork;

    int pad = s->sub_panel.shadow_pad;
    int main_card_left = main_wr.left + s->main_panel.shadow_pad;
    int main_card_right = main_wr.right - s->main_panel.shadow_pad;
    int sx = main_card_right - pad - nova_pm_px(s, 2);
    int left_sx = main_card_left - s->sub_panel.win_w + pad + nova_pm_px(s, 2);
    if (sx + s->sub_panel.win_w > work.right && left_sx >= work.left) sx = left_sx;
    else if (sx + s->sub_panel.win_w > work.right) sx = work.right - s->sub_panel.win_w;
    if (sx < work.left) sx = work.left;
    int sy = main_wr.top + item_rc.top - pad - nova_pm_px(s, 6);
    if (sy + s->sub_panel.win_h > work.bottom) sy = work.bottom - s->sub_panel.win_h;
    if (sy < work.top) sy = work.top;

    nova_pm_present(s, &s->sub_panel, (POINT){ sx, sy });
}

static inline int nova_pm_hit(const NovaPopupPanel *p, POINT pt) {
    for (int i = 0; i < p->count; i++) {
        if (PtInRect(&p->item_rects[i], pt) && nova_pm_selectable(&p->items[i])) return i;
    }
    return -1;
}

static LRESULT CALLBACK nova_pm_wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    NovaPopupState *s = (NovaPopupState *)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
    if (msg == WM_NCCREATE) {
        s = (NovaPopupState *)((CREATESTRUCTW *)lp)->lpCreateParams;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)s);
    }
    if (!s) return DefWindowProcW(hwnd, msg, wp, lp);
    BOOL is_sub = (hwnd == s->sub_panel.hwnd);
    NovaPopupPanel *p = is_sub ? &s->sub_panel : &s->main_panel;

    switch (msg) {
    case WM_MOUSEACTIVATE:
        return s->activate_mode ? MA_ACTIVATE : MA_NOACTIVATE;
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps; BeginPaint(hwnd, &ps); EndPaint(hwnd, &ps); return 0;
    }
    case WM_ACTIVATE:
        if (s->activate_mode && LOWORD(wp) == WA_INACTIVE) {
            HWND other = (HWND)lp;
            if (other != s->main_panel.hwnd && other != s->sub_panel.hwnd) {
                s->done = TRUE;
            }
        }
        return 0;
    case WM_MOUSEMOVE: {
        TRACKMOUSEEVENT t = { sizeof(t), TME_LEAVE, hwnd, 0 };
        TrackMouseEvent(&t);
        POINT pt = { GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
        int hit = nova_pm_hit(p, pt);
        if (is_sub) {
            nova_pm_cancel_sub_timer(s);
            if (s->open_sub_parent_idx >= 0 && s->main_panel.hover_index != s->open_sub_parent_idx) {
                s->main_panel.hover_index = s->open_sub_parent_idx;
                nova_pm_redraw(s, &s->main_panel);
            }
            if (hit != p->hover_index) {
                p->hover_index = hit;
                nova_pm_redraw(s, p);
            }
            return 0;
        }
        if (hit < 0) {
            if (s->open_sub_parent_idx >= 0 && IsWindowVisible(s->sub_panel.hwnd)) {
                if (p->hover_index != s->open_sub_parent_idx) {
                    p->hover_index = s->open_sub_parent_idx;
                    nova_pm_redraw(s, p);
                }
            } else if (p->hover_index != -1) {
                p->hover_index = -1;
                nova_pm_redraw(s, p);
            }
            return 0;
        }
        if (hit != p->hover_index) {
            p->hover_index = hit;
            nova_pm_redraw(s, p);
        }
        BOOL sub_vis = (s->open_sub_parent_idx >= 0 && IsWindowVisible(s->sub_panel.hwnd));
        if (!sub_vis) {
            nova_pm_cancel_sub_timer(s);
            if (s->main_panel.items[hit].kind == NOVA_POPUP_SUBMENU) nova_pm_open_sub(s, hit);
        } else if (hit == s->open_sub_parent_idx) {
            nova_pm_cancel_sub_timer(s);
        } else {
            if (!s->sub_close_pending || s->sub_pending_hover != hit) {
                s->sub_pending_hover = hit;
                s->sub_close_pending = TRUE;
                SetTimer(s->main_panel.hwnd, NOVA_POPUP_SUB_TIMER, NOVA_POPUP_SUB_GRACE_MS, NULL);
            }
        }
        return 0;
    }
    case WM_TIMER:
        if (!is_sub && wp == NOVA_POPUP_SUB_TIMER) {
            int next_hit = s->sub_pending_hover;
            nova_pm_cancel_sub_timer(s);
            POINT cur;
            if (GetCursorPos(&cur) && IsWindowVisible(s->sub_panel.hwnd)) {
                RECT sr;
                GetWindowRect(s->sub_panel.hwnd, &sr);
                if (PtInRect(&sr, cur)) {
                    if (s->open_sub_parent_idx >= 0 && s->main_panel.hover_index != s->open_sub_parent_idx) {
                        s->main_panel.hover_index = s->open_sub_parent_idx;
                        nova_pm_redraw(s, &s->main_panel);
                    }
                    return 0;
                }
            }
            if (next_hit >= 0 && next_hit < s->main_panel.count && next_hit == s->main_panel.hover_index) {
                if (s->main_panel.items[next_hit].kind == NOVA_POPUP_SUBMENU) nova_pm_open_sub(s, next_hit);
                else nova_pm_close_sub(s);
            }
            return 0;
        }
        break;
    case WM_MOUSELEAVE:
        if (is_sub) {
            if (p->hover_index >= 0) { p->hover_index = -1; nova_pm_redraw(s, p); }
        } else if (s->open_sub_parent_idx >= 0 && IsWindowVisible(s->sub_panel.hwnd)) {
            if (p->hover_index != s->open_sub_parent_idx) {
                p->hover_index = s->open_sub_parent_idx;
                nova_pm_redraw(s, p);
            }
        } else if (p->hover_index >= 0) {
            p->hover_index = -1;
            nova_pm_redraw(s, p);
        }
        return 0;
    case WM_LBUTTONUP:
    case WM_RBUTTONUP: {
        POINT pt = { GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
        int hit = nova_pm_hit(p, pt);
        if (hit >= 0) {
            const NovaPopupItem *e = &p->items[hit];
            if (e->kind == NOVA_POPUP_SUBMENU && !is_sub) {
                nova_pm_open_sub(s, hit);
            } else if (e->kind == NOVA_POPUP_ITEM && !e->disabled && e->id) {
                s->chosen_id = e->id;
                s->done = TRUE;
            }
        }
        return 0;
    }
    case WM_KEYDOWN: {
        NovaPopupPanel *ap = (s->open_sub_parent_idx >= 0 && IsWindowVisible(s->sub_panel.hwnd)) ? &s->sub_panel : &s->main_panel;
        if (wp == VK_ESCAPE) {
            if (ap == &s->sub_panel) { nova_pm_close_sub(s); return 0; }
            s->done = TRUE;
            return 0;
        }
        if (wp == VK_LEFT && ap == &s->sub_panel) { nova_pm_close_sub(s); return 0; }
        if (wp == VK_RIGHT && ap == &s->main_panel && s->main_panel.hover_index >= 0) {
            if (s->main_panel.items[s->main_panel.hover_index].kind == NOVA_POPUP_SUBMENU) {
                nova_pm_open_sub(s, s->main_panel.hover_index);
                for (int i = 0; i < s->sub_panel.count; i++) {
                    if (nova_pm_selectable(&s->sub_panel.items[i])) {
                        s->sub_panel.hover_index = i;
                        nova_pm_redraw(s, &s->sub_panel);
                        break;
                    }
                }
            }
            return 0;
        }
        if (wp == VK_DOWN || wp == VK_UP) {
            int dir = (wp == VK_DOWN) ? 1 : -1;
            int idx = ap->hover_index;
            for (int step = 0; step < ap->count; step++) {
                idx = (idx + dir + ap->count) % ap->count;
                if (nova_pm_selectable(&ap->items[idx])) {
                    ap->hover_index = idx;
                    nova_pm_redraw(s, ap);
                    if (ap == &s->main_panel) {
                        if (ap->items[idx].kind == NOVA_POPUP_SUBMENU) nova_pm_open_sub(s, idx);
                        else nova_pm_close_sub(s);
                    }
                    break;
                }
            }
            return 0;
        }
        if (wp == VK_RETURN && ap->hover_index >= 0 && ap->hover_index < ap->count) {
            const NovaPopupItem *e = &ap->items[ap->hover_index];
            if (e->kind == NOVA_POPUP_SUBMENU && ap == &s->main_panel) {
                nova_pm_open_sub(s, ap->hover_index);
            } else if (e->kind == NOVA_POPUP_ITEM && !e->disabled && e->id) {
                s->chosen_id = e->id;
                s->done = TRUE;
            }
            return 0;
        }
        break;
    }
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static inline UINT nova_popup_menu_track(HWND owner, RECT anchor_screen, UINT flags,
                                         const NovaPopupItem *items, int count) {
    if (!items || count <= 0) return 0;
    NovaPopupState *s = (NovaPopupState *)calloc(1, sizeof(*s));
    if (!s) return 0;
    s->owner = owner;
    s->open_sub_parent_idx = -1;
    s->main_panel.hover_index = -1;
    s->sub_panel.hover_index = -1;
    s->activate_mode = (flags & NOVA_POPUP_ACTIVATE) != 0;

    HDC sdc = GetDC(owner);
    s->dpi = sdc ? GetDeviceCaps(sdc, LOGPIXELSX) : 96;
    if (sdc) ReleaseDC(owner, sdc);
    s->body_font = nova_create_ui_font(s->dpi, 14, FW_NORMAL);
    s->small_font = nova_create_ui_font(s->dpi, 12, FW_NORMAL);

    HINSTANCE inst = GetModuleHandleW(NULL);
    WNDCLASSW wc = {0};
    wc.hInstance = inst;
    wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
    wc.lpfnWndProc = nova_pm_wnd_proc;
    wc.lpszClassName = NOVA_POPUP_CLASS;
    RegisterClassW(&wc);
    wc.lpszClassName = NOVA_POPUP_SUB_CLASS;
    RegisterClassW(&wc);

    DWORD ex = WS_EX_TOOLWINDOW | WS_EX_LAYERED | WS_EX_TOPMOST | (s->activate_mode ? 0 : WS_EX_NOACTIVATE);
    s->main_panel.hwnd = CreateWindowExW(ex, NOVA_POPUP_CLASS, L"", WS_POPUP, 0, 0, 10, 10, owner, NULL, inst, s);
    s->sub_panel.hwnd = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_NOACTIVATE,
                                        NOVA_POPUP_SUB_CLASS, L"", WS_POPUP, 0, 0, 10, 10, owner, NULL, inst, s);
    if (!s->main_panel.hwnd || !s->sub_panel.hwnd) {
        if (s->sub_panel.hwnd) DestroyWindow(s->sub_panel.hwnd);
        if (s->main_panel.hwnd) DestroyWindow(s->main_panel.hwnd);
        if (s->body_font) DeleteObject(s->body_font);
        if (s->small_font) DeleteObject(s->small_font);
        free(s);
        return 0;
    }

    nova_pm_load_panel(&s->main_panel, items, count);
    nova_pm_measure_and_render(s, &s->main_panel);

    MONITORINFO mi = {0}; mi.cbSize = sizeof(mi);
    RECT work = {0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)};
    HMONITOR mon = MonitorFromRect(&anchor_screen, MONITOR_DEFAULTTONEAREST);
    if (GetMonitorInfoW(mon, &mi)) work = mi.rcWork;

    int pad = s->main_panel.shadow_pad;
    int x = (flags & NOVA_POPUP_ALIGN_RIGHT)
        ? (anchor_screen.right - (s->main_panel.win_w - pad))
        : (anchor_screen.left - pad);
    if (x + s->main_panel.win_w > work.right) x = work.right - s->main_panel.win_w;
    if (x < work.left) x = work.left;

    int y = anchor_screen.bottom + nova_pm_px(s, 3) - pad;
    if (y + s->main_panel.win_h > work.bottom) {
        int above = anchor_screen.top - s->main_panel.win_h + pad - nova_pm_px(s, 3);
        y = (above >= work.top) ? above : (work.bottom - s->main_panel.win_h);
    }
    if (y < work.top) y = work.top;

    nova_pm_present(s, &s->main_panel, (POINT){ x, y });
    if (s->activate_mode) SetForegroundWindow(s->main_panel.hwnd);

    HWND root_owner = owner ? GetAncestor(owner, GA_ROOT) : NULL;
    MSG msg = {0};
    BOOL got_quit = FALSE;
    while (!s->done) {
        BOOL gm = GetMessageW(&msg, NULL, 0, 0);
        if (gm == 0) { got_quit = TRUE; break; }
        if (gm < 0) break;
        if (msg.message == WM_LBUTTONDOWN || msg.message == WM_RBUTTONDOWN || msg.message == WM_MBUTTONDOWN ||
            msg.message == WM_NCLBUTTONDOWN || msg.message == WM_NCRBUTTONDOWN) {
            if (msg.hwnd != s->main_panel.hwnd && msg.hwnd != s->sub_panel.hwnd) {
                s->done = TRUE;
                POINT pt;
                BOOL on_anchor = (anchor_screen.right > anchor_screen.left) && GetCursorPos(&pt) && PtInRect(&anchor_screen, pt);
                if (!on_anchor) {
                    TranslateMessage(&msg);
                    DispatchMessageW(&msg);
                }
                break;
            }
        }
        if (msg.message == WM_KEYDOWN &&
            (msg.wParam == VK_ESCAPE || msg.wParam == VK_UP || msg.wParam == VK_DOWN ||
             msg.wParam == VK_LEFT || msg.wParam == VK_RIGHT || msg.wParam == VK_RETURN)) {
            SendMessageW(s->main_panel.hwnd, WM_KEYDOWN, msg.wParam, msg.lParam);
            continue;
        }
        if (msg.message == WM_ACTIVATEAPP && msg.wParam == FALSE) {
            s->done = TRUE;
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
            break;
        }
        if (msg.message == WM_CANCELMODE) {
            s->done = TRUE;
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
            break;
        }
        if (!s->activate_mode && root_owner && IsWindow(root_owner)) {
            HWND fg = GetForegroundWindow();
            if (fg && fg != root_owner && fg != s->main_panel.hwnd && fg != s->sub_panel.hwnd) {
                s->done = TRUE;
                TranslateMessage(&msg);
                DispatchMessageW(&msg);
                break;
            }
        }
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    if (got_quit) {
        PostQuitMessage((int)msg.wParam);
    }

    UINT result = s->chosen_id;
    nova_pm_cancel_sub_timer(s);
    if (IsWindow(s->sub_panel.hwnd)) DestroyWindow(s->sub_panel.hwnd);
    if (IsWindow(s->main_panel.hwnd)) DestroyWindow(s->main_panel.hwnd);
    nova_surface_free(&s->main_panel.surface);
    nova_surface_free(&s->main_panel.scratch);
    nova_surface_free(&s->sub_panel.surface);
    nova_surface_free(&s->sub_panel.scratch);
    if (s->body_font) DeleteObject(s->body_font);
    if (s->small_font) DeleteObject(s->small_font);
    free(s);
    return result;
}

static inline UINT nova_popup_menu_track_point(HWND owner, POINT pt, UINT flags,
                                               const NovaPopupItem *items, int count) {
    RECT r = { pt.x, pt.y, pt.x, pt.y };
    return nova_popup_menu_track(owner, r, flags, items, count);
}

#endif
