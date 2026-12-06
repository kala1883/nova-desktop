#define _WIN32_WINNT 0x0601
#define WINVER 0x0601
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <windowsx.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "clover_menu.h"
#include "overlay_gfx.h"
#include "../theme.h"

#define CLOVER_MENU_CLASS L"NovaCloverMenuWnd"
#define CLOVER_SUB_CLASS L"NovaCloverSubmenuWnd"
#define CLOVER_MAX_ITEMS 48
#define CLOVER_SUB_CLOSE_TIMER 8301
#define CLOVER_SUB_GRACE_MS 220

typedef struct CloverSubStore {
    NovaCloverEntry items[CLOVER_MAX_ITEMS];
    wchar_t labels[CLOVER_MAX_ITEMS][96];
    wchar_t shortcuts[CLOVER_MAX_ITEMS][32];
    wchar_t badges[CLOVER_MAX_ITEMS][24];
    int count;
} CloverSubStore;

typedef struct CloverPanel {
    HWND hwnd;
    NovaCloverEntry items[CLOVER_MAX_ITEMS];
    wchar_t labels[CLOVER_MAX_ITEMS][96];
    wchar_t shortcuts[CLOVER_MAX_ITEMS][32];
    wchar_t badges[CLOVER_MAX_ITEMS][24];
    CloverSubStore *sub_stores[CLOVER_MAX_ITEMS];
    int count;
    RECT item_rects[CLOVER_MAX_ITEMS]; /* inside card */
    int hover_index;
    int win_w;
    int win_h;
    int shadow_pad;
    NovaSurface surface;
    NovaSurface scratch;
} CloverPanel;

struct NovaCloverMenu {
    HWND owner;
    NovaCloverCommandFn on_command;
    NovaCloverCloseFn on_close;
    void *ctx;
    int dpi;
    HFONT body_font;
    HFONT small_font;
    BOOL is_open;
    ULONGLONG closed_tick;
    int open_sub_parent_idx;
    BOOL sub_close_pending;
    int sub_pending_hover;
    CloverPanel main_panel;
    CloverPanel sub_panel;
};

static int c_px(const NovaCloverMenu *m, int v) {
    int dpi = (m && m->dpi > 0) ? m->dpi : 96;
    return MulDiv(v, dpi, 96);
}

static BOOL clover_is_selectable(const NovaCloverEntry *e) {
    return e && (e->kind == CLOVER_ITEM || e->kind == CLOVER_SUBMENU) && !e->disabled;
}

static void clover_panel_free_children(CloverPanel *p) {
    if (!p) return;
    for (int i = 0; i < CLOVER_MAX_ITEMS; i++) {
        free(p->sub_stores[i]);
        p->sub_stores[i] = NULL;
    }
}

static void clover_panel_load(CloverPanel *p, const NovaCloverEntry *entries, int count) {
    clover_panel_free_children(p);
    if (count > CLOVER_MAX_ITEMS) count = CLOVER_MAX_ITEMS;
    if (count < 0) count = 0;
    p->count = count;
    p->hover_index = -1;
    for (int i = 0; i < count; i++) {
        p->items[i] = entries[i];
        lstrcpynW(p->labels[i], entries[i].label ? entries[i].label : L"", 96);
        lstrcpynW(p->shortcuts[i], entries[i].shortcut ? entries[i].shortcut : L"", 32);
        lstrcpynW(p->badges[i], entries[i].badge ? entries[i].badge : L"", 24);
        p->items[i].label = p->labels[i];
        p->items[i].shortcut = p->shortcuts[i];
        p->items[i].badge = p->badges[i];
        p->items[i].children = NULL;
        p->items[i].child_count = 0;
        if (entries[i].kind == CLOVER_SUBMENU && entries[i].children && entries[i].child_count > 0) {
            CloverSubStore *ss = (CloverSubStore *)calloc(1, sizeof(*ss));
            if (ss) {
                int cc = min(entries[i].child_count, CLOVER_MAX_ITEMS);
                ss->count = cc;
                for (int j = 0; j < cc; j++) {
                    ss->items[j] = entries[i].children[j];
                    lstrcpynW(ss->labels[j], entries[i].children[j].label ? entries[i].children[j].label : L"", 96);
                    lstrcpynW(ss->shortcuts[j], entries[i].children[j].shortcut ? entries[i].children[j].shortcut : L"", 32);
                    lstrcpynW(ss->badges[j], entries[i].children[j].badge ? entries[i].children[j].badge : L"", 24);
                    ss->items[j].label = ss->labels[j];
                    ss->items[j].shortcut = ss->shortcuts[j];
                    ss->items[j].badge = ss->badges[j];
                    ss->items[j].children = NULL;
                    ss->items[j].child_count = 0;
                }
                p->sub_stores[i] = ss;
                p->items[i].children = ss->items;
                p->items[i].child_count = cc;
            }
        }
    }
}

static void clover_draw_vector_icon(HDC dc, int cx, int cy, int r, int icon_kind, COLORREF color) {
    if (icon_kind == CLOVER_ICON_NONE) return;
    HPEN pen = CreatePen(PS_SOLID, max(1, MulDiv(1, 1, 1)), color);
    if (!pen) return;
    HGDIOBJ op = SelectObject(dc, pen);
    HGDIOBJ ob = SelectObject(dc, GetStockObject(NULL_BRUSH));
    int u = max(1, r / 5);
    switch (icon_kind) {
    case CLOVER_ICON_CODE:
        MoveToEx(dc, cx - 2 * u, cy - 2 * u, NULL); LineTo(dc, cx - 5 * u, cy); LineTo(dc, cx - 2 * u, cy + 2 * u);
        MoveToEx(dc, cx + 2 * u, cy - 2 * u, NULL); LineTo(dc, cx + 5 * u, cy); LineTo(dc, cx + 2 * u, cy + 2 * u);
        MoveToEx(dc, cx + u, cy - 3 * u, NULL); LineTo(dc, cx - u, cy + 3 * u);
        break;
    case CLOVER_ICON_PALETTE:
        Ellipse(dc, cx - 5 * u, cy - 4 * u, cx + 5 * u, cy + 4 * u);
        Ellipse(dc, cx - 2 * u, cy - 2 * u, cx, cy);
        Ellipse(dc, cx + u, cy - 2 * u, cx + 3 * u, cy);
        break;
    case CLOVER_ICON_TARGET:
        Ellipse(dc, cx - 5 * u, cy - 5 * u, cx + 5 * u, cy + 5 * u);
        Ellipse(dc, cx - 2 * u, cy - 2 * u, cx + 2 * u, cy + 2 * u);
        break;
    case CLOVER_ICON_ADD_FILE: {
        POINT doc[] = {{cx - 4 * u, cy - 5 * u}, {cx + u, cy - 5 * u}, {cx + 4 * u, cy - 2 * u}, {cx + 4 * u, cy + 5 * u}, {cx - 4 * u, cy + 5 * u}, {cx - 4 * u, cy - 5 * u}};
        Polyline(dc, doc, 6);
        MoveToEx(dc, cx - 2 * u, cy + u, NULL); LineTo(dc, cx + 3 * u, cy + u);
        MoveToEx(dc, cx, cy - u, NULL); LineTo(dc, cx, cy + 4 * u);
        break;
    }
    case CLOVER_ICON_ADD_FOLDER: {
        POINT fld[] = {{cx - 5 * u, cy - 4 * u}, {cx - u, cy - 4 * u}, {cx + u, cy - 2 * u}, {cx + 5 * u, cy - 2 * u}, {cx + 5 * u, cy + 4 * u}, {cx - 5 * u, cy + 4 * u}, {cx - 5 * u, cy - 4 * u}};
        Polyline(dc, fld, 7);
        MoveToEx(dc, cx - 2 * u, cy + u, NULL); LineTo(dc, cx + 3 * u, cy + u);
        MoveToEx(dc, cx, cy - u, NULL); LineTo(dc, cx, cy + 4 * u);
        break;
    }
    case CLOVER_ICON_SEARCH:
        Ellipse(dc, cx - 5 * u, cy - 5 * u, cx + 2 * u, cy + 2 * u);
        MoveToEx(dc, cx + u, cy + u, NULL); LineTo(dc, cx + 5 * u, cy + 5 * u);
        break;
    case CLOVER_ICON_LAYOUT:
        Rectangle(dc, cx - 5 * u, cy - 5 * u, cx + 5 * u, cy + 5 * u);
        MoveToEx(dc, cx, cy - 5 * u, NULL); LineTo(dc, cx, cy + 5 * u);
        MoveToEx(dc, cx - 5 * u, cy, NULL); LineTo(dc, cx + 5 * u, cy);
        break;
    case CLOVER_ICON_SERVER:
        Rectangle(dc, cx - 5 * u, cy - 4 * u, cx + 5 * u, cy);
        Rectangle(dc, cx - 5 * u, cy, cx + 5 * u, cy + 4 * u);
        break;
    case CLOVER_ICON_STAR: {
        POINT st[] = {{cx, cy - 5 * u}, {cx + 2 * u, cy - u}, {cx + 5 * u, cy - u}, {cx + 2 * u, cy + 2 * u}, {cx + 3 * u, cy + 5 * u}, {cx, cy + 3 * u}, {cx - 3 * u, cy + 5 * u}, {cx - 2 * u, cy + 2 * u}, {cx - 5 * u, cy - u}, {cx - 2 * u, cy - u}, {cx, cy - 5 * u}};
        Polyline(dc, st, 11);
        break;
    }
    case CLOVER_ICON_PLUS:
        MoveToEx(dc, cx - 4 * u, cy, NULL); LineTo(dc, cx + 5 * u, cy);
        MoveToEx(dc, cx, cy - 4 * u, NULL); LineTo(dc, cx, cy + 5 * u);
        break;
    case CLOVER_ICON_EDIT:
        MoveToEx(dc, cx - 4 * u, cy + 4 * u, NULL); LineTo(dc, cx + 3 * u, cy - 3 * u);
        MoveToEx(dc, cx - 4 * u, cy + 4 * u, NULL); LineTo(dc, cx - u, cy + 4 * u);
        break;
    case CLOVER_ICON_TRASH:
        MoveToEx(dc, cx - 4 * u, cy - 3 * u, NULL); LineTo(dc, cx + 4 * u, cy - 3 * u);
        Rectangle(dc, cx - 3 * u, cy - 3 * u, cx + 3 * u, cy + 5 * u);
        break;
    case CLOVER_ICON_ARROW_L:
        MoveToEx(dc, cx + 2 * u, cy - 3 * u, NULL); LineTo(dc, cx - 2 * u, cy); LineTo(dc, cx + 2 * u, cy + 3 * u);
        break;
    case CLOVER_ICON_ARROW_R:
        MoveToEx(dc, cx - 2 * u, cy - 3 * u, NULL); LineTo(dc, cx + 2 * u, cy); LineTo(dc, cx - 2 * u, cy + 3 * u);
        break;
    default:
        RoundRect(dc, cx - 4 * u, cy - 4 * u, cx + 4 * u, cy + 4 * u, 2 * u, 2 * u);
        break;
    }
    SelectObject(dc, ob);
    SelectObject(dc, op);
    DeleteObject(pen);
}

static void clover_panel_measure_and_render(NovaCloverMenu *m, CloverPanel *p) {
    int pad = c_px(m, 8);
    p->shadow_pad = pad;
    int card_pad_v = c_px(m, 6);
    int card_pad_h = c_px(m, 6);
    int row_h = c_px(m, 32);
    int hdr_h = c_px(m, 24);
    int sep_h = c_px(m, 9);

    HDC meas_dc = GetDC(NULL);
    HFONT old_b = (meas_dc && m->body_font) ? (HFONT)SelectObject(meas_dc, m->body_font) : NULL;
    int max_label = c_px(m, 120);
    int max_right = 0;
    int y = pad + card_pad_v;
    for (int i = 0; i < p->count; i++) {
        const NovaCloverEntry *e = &p->items[i];
        int h = e->kind == CLOVER_SEPARATOR ? sep_h : e->kind == CLOVER_HEADER ? hdr_h : row_h;
        if (meas_dc && e->label && *e->label) {
            SIZE sz = {0};
            if (e->kind == CLOVER_HEADER && m->small_font) SelectObject(meas_dc, m->small_font);
            else if (m->body_font) SelectObject(meas_dc, m->body_font);
            GetTextExtentPoint32W(meas_dc, e->label, lstrlenW(e->label), &sz);
            if (sz.cx > max_label) max_label = sz.cx;
        }
        if (meas_dc && e->shortcut && *e->shortcut) {
            SIZE sz = {0};
            if (m->small_font) SelectObject(meas_dc, m->small_font);
            GetTextExtentPoint32W(meas_dc, e->shortcut, lstrlenW(e->shortcut), &sz);
            if (sz.cx + c_px(m, 14) > max_right) max_right = sz.cx + c_px(m, 14);
        }
        if (e->kind == CLOVER_SUBMENU || e->checked || (e->badge && *e->badge)) {
            if (c_px(m, 26) > max_right) max_right = c_px(m, 26);
        }
        p->item_rects[i] = (RECT){ pad + card_pad_h, y, 0, y + h };
        y += h;
    }
    if (meas_dc) {
        if (old_b) SelectObject(meas_dc, old_b);
        ReleaseDC(NULL, meas_dc);
    }

    int card_w = min(c_px(m, 340), max(c_px(m, 224), c_px(m, 44) + max_label + max_right + c_px(m, 16)));
    int card_h = (y - pad) + card_pad_v;
    p->win_w = card_w + pad * 2;
    p->win_h = card_h + pad * 2;
    for (int i = 0; i < p->count; i++) {
        p->item_rects[i].right = pad + card_w - card_pad_h;
    }

    if (!nova_surface_ensure(&p->surface, p->win_w, p->win_h)) return;
    NovaTokens tok = nova_tokens();
    RECT card = { pad, pad, pad + card_w, pad + card_h };
    float rad = (float)c_px(m, tok.menu_radius);
    nova_argb_shadow(p->surface.bits, p->win_w, p->win_h, card, rad, c_px(m, tok.is_apple ? 9 : 7),
                     tok.is_light ? (tok.is_apple ? 52 : 36) : (tok.is_apple ? 96 : 78));
    if (tok.is_apple) {
        nova_argb_glass_capsule(p->surface.bits, p->win_w, p->win_h, card, rad,
                                tok.popup, tok.dock_bg, tok.menu_alpha, tok.border, 235,
                                tok.glass_highlight, (BYTE)(tok.is_light ? 190 : 80));
    } else {
        nova_argb_round_rect(p->surface.bits, p->win_w, p->win_h, card, rad, tok.popup, tok.menu_alpha, tok.border, 235);
    }

    for (int i = 0; i < p->count; i++) {
        const NovaCloverEntry *e = &p->items[i];
        RECT rc = p->item_rects[i];
        if (e->kind == CLOVER_SEPARATOR) {
            int sy = (rc.top + rc.bottom) / 2;
            RECT sep = { rc.left + c_px(m, 8), sy, rc.right - c_px(m, 8), sy + 1 };
            nova_argb_fill_rect(p->surface.bits, p->win_w, p->win_h, sep, tok.border, 175);
            continue;
        }
        if (e->kind == CLOVER_HEADER) {
            RECT tr = { rc.left + c_px(m, 10), rc.top, rc.right - c_px(m, 10), rc.bottom };
            nova_argb_draw_text_ex(&p->surface, &p->scratch, e->label, tr, m->small_font, tok.muted,
                                   DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS, 240);
            continue;
        }

        BOOL hovered = (i == p->hover_index) && !e->disabled;
        BOOL active_ws = e->checked && (e->icon == CLOVER_ICON_WORKSPACE || e->icon == CLOVER_ICON_CODE ||
                                        e->icon == CLOVER_ICON_PALETTE || e->icon == CLOVER_ICON_TARGET);
        if (hovered) {
            COLORREF hfill = tok.is_apple ? tok.accent : tok.hover;
            nova_argb_round_rect(p->surface.bits, p->win_w, p->win_h, rc, (float)c_px(m, tok.is_apple ? 6 : 7),
                                 hfill, tok.is_apple ? 245 : 235, tok.border, 0);
        } else if (active_ws) {
            nova_argb_round_rect(p->surface.bits, p->win_w, p->win_h, rc, (float)c_px(m, tok.is_apple ? 6 : 7),
                                 tok.active_row, 215, tok.accent, 60);
        }

        BOOL apple_hot = tok.is_apple && hovered;
        COLORREF fg = e->disabled ? tok.disabled : apple_hot ? tok.primary_text : active_ws ? tok.accent : tok.text;
        COLORREF icon_fg = e->disabled ? tok.disabled : apple_hot ? tok.primary_text : active_ws ? tok.accent : tok.muted;
        COLORREF secondary_fg = apple_hot ? tok.primary_text : tok.muted;

        /* Vector icon via premultiplied scratch mask */
        if (e->icon != CLOVER_ICON_NONE) {
            int isz = c_px(m, 18);
            int ix = rc.left + c_px(m, 18);
            int iy = (rc.top + rc.bottom) / 2;
            if (nova_surface_ensure_scratch(&p->scratch, isz, isz)) {
                for (int sy = 0; sy < isz; sy++) {
                    uint32_t *r = p->scratch.bits + sy * p->scratch.w;
                    for (int sx = 0; sx < isz; sx++) r[sx] = 0xFF000000u;
                }
                clover_draw_vector_icon(p->scratch.dc, isz / 2, isz / 2, c_px(m, 6), e->icon, RGB(255, 255, 255));
                BYTE cr = GetRValue(icon_fg), cg = GetGValue(icon_fg), cb = GetBValue(icon_fg);
                int ox = ix - isz / 2, oy = iy - isz / 2;
                for (int sy = 0; sy < isz; sy++) {
                    int dy = oy + sy;
                    if (dy < 0 || dy >= p->win_h) continue;
                    uint32_t *drow = p->surface.bits + dy * p->win_w;
                    const uint32_t *srow = p->scratch.bits + sy * p->scratch.w;
                    for (int sx = 0; sx < isz; sx++) {
                        int dx = ox + sx;
                        if (dx < 0 || dx >= p->win_w) continue;
                        uint32_t sp = srow[sx];
                        uint32_t cov = (((sp >> 16) & 0xFF) * 77 + ((sp >> 8) & 0xFF) * 150 + (sp & 0xFF) * 29) >> 8;
                        if (!cov) continue;
                        uint32_t pm = (cov << 24) | (((cr * cov) / 255) << 16) | (((cg * cov) / 255) << 8) | ((cb * cov) / 255);
                        drow[dx] = nova_blend_premul(drow[dx], pm);
                    }
                }
            }
        }

        int right_reserved = c_px(m, 12);
        if (e->kind == CLOVER_SUBMENU) {
            RECT chev = { rc.right - c_px(m, 22), rc.top, rc.right - c_px(m, 8), rc.bottom };
            nova_argb_draw_text_ex(&p->surface, &p->scratch, L"\x203A", chev, m->body_font, secondary_fg,
                                   DT_CENTER | DT_VCENTER | DT_SINGLELINE, 235);
            right_reserved = c_px(m, 26);
        } else if (e->checked) {
            if (tok.is_apple) {
                RECT chk = { rc.right - c_px(m, 24), rc.top, rc.right - c_px(m, 8), rc.bottom };
                nova_argb_draw_text_ex(&p->surface, &p->scratch, L"\x2713", chk, m->body_font,
                                       apple_hot ? tok.primary_text : tok.accent,
                                       DT_CENTER | DT_VCENTER | DT_SINGLELINE, 250);
            } else {
                float dx = (float)(rc.right - c_px(m, 16));
                float dy = (float)((rc.top + rc.bottom) * 0.5f);
                nova_argb_circle(p->surface.bits, p->win_w, p->win_h, dx, dy, (float)max(3, c_px(m, 4)), tok.accent, 245);
            }
            right_reserved = c_px(m, 28);
        } else if (e->shortcut && *e->shortcut) {
            RECT sc = { rc.left + c_px(m, 34), rc.top, rc.right - c_px(m, 10), rc.bottom };
            nova_argb_draw_text_ex(&p->surface, &p->scratch, e->shortcut, sc, m->small_font, secondary_fg,
                                   DT_RIGHT | DT_VCENTER | DT_SINGLELINE, 220);
            right_reserved = c_px(m, 64);
        }
        if (e->badge && *e->badge) {
            int bx = rc.right - right_reserved - c_px(m, 22);
            RECT brc = { bx, rc.top + c_px(m, 6), bx + c_px(m, 20), rc.bottom - c_px(m, 6) };
            nova_argb_round_rect(p->surface.bits, p->win_w, p->win_h, brc, (float)c_px(m, 6), tok.button, 200, tok.border, 150);
            nova_argb_draw_text_ex(&p->surface, &p->scratch, e->badge, brc, m->small_font, tok.muted,
                                   DT_CENTER | DT_VCENTER | DT_SINGLELINE, 235);
            right_reserved += c_px(m, 26);
        }

        int text_left = rc.left + (e->icon != CLOVER_ICON_NONE ? c_px(m, 34) : c_px(m, 12));
        RECT tr = { text_left, rc.top, rc.right - right_reserved, rc.bottom };
        nova_argb_draw_text_ex(&p->surface, &p->scratch, e->label, tr, m->body_font, fg,
                               DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS, 255);
    }
}

static void clover_panel_present(NovaCloverMenu *m, CloverPanel *p, POINT screen_pos) {
    clover_panel_measure_and_render(m, p);
    if (!p->surface.dc || !IsWindow(p->hwnd)) return;
    POINT src = { 0, 0 };
    SIZE sz = { p->win_w, p->win_h };
    BLENDFUNCTION bf = { AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };
    UpdateLayeredWindow(p->hwnd, NULL, &screen_pos, &sz, p->surface.dc, &src, 0, &bf, ULW_ALPHA);
    HWND prev = GetWindow(m->owner, GW_HWNDPREV);
    UINT flags = SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER | SWP_SHOWWINDOW;
    if (prev == p->hwnd) flags |= SWP_NOZORDER;
    SetWindowPos(p->hwnd, prev ? prev : HWND_TOP, 0, 0, 0, 0, flags);
}

static void clover_panel_redraw(NovaCloverMenu *m, CloverPanel *p) {
    if (!IsWindow(p->hwnd) || !IsWindowVisible(p->hwnd)) return;
    RECT wr;
    GetWindowRect(p->hwnd, &wr);
    clover_panel_present(m, p, (POINT){ wr.left, wr.top });
}

static void clover_cancel_sub_timer(NovaCloverMenu *m) {
    if (!m) return;
    if (m->sub_close_pending && IsWindow(m->main_panel.hwnd)) {
        KillTimer(m->main_panel.hwnd, CLOVER_SUB_CLOSE_TIMER);
    }
    m->sub_close_pending = FALSE;
    m->sub_pending_hover = -1;
}

static void clover_close_submenu(NovaCloverMenu *m) {
    clover_cancel_sub_timer(m);
    m->open_sub_parent_idx = -1;
    m->sub_panel.hover_index = -1;
    if (IsWindow(m->sub_panel.hwnd)) ShowWindow(m->sub_panel.hwnd, SW_HIDE);
}

static void clover_open_submenu_for(NovaCloverMenu *m, int parent_idx) {
    if (parent_idx < 0 || parent_idx >= m->main_panel.count) { clover_close_submenu(m); return; }
    const NovaCloverEntry *e = &m->main_panel.items[parent_idx];
    if (e->kind != CLOVER_SUBMENU || e->disabled || !e->children || e->child_count <= 0) {
        clover_close_submenu(m);
        return;
    }
    if (m->open_sub_parent_idx == parent_idx && IsWindowVisible(m->sub_panel.hwnd)) return;
    m->open_sub_parent_idx = parent_idx;
    clover_panel_load(&m->sub_panel, e->children, e->child_count);
    clover_panel_measure_and_render(m, &m->sub_panel);

    RECT main_wr;
    GetWindowRect(m->main_panel.hwnd, &main_wr);
    RECT item_rc = m->main_panel.item_rects[parent_idx];
    MONITORINFO mi = {0}; mi.cbSize = sizeof(mi);
    RECT work = {0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)};
    if (GetMonitorInfoW(MonitorFromWindow(m->owner, MONITOR_DEFAULTTONEAREST), &mi)) work = mi.rcWork;

    int pad = m->sub_panel.shadow_pad;
    int main_card_left = main_wr.left + m->main_panel.shadow_pad;
    int main_card_right = main_wr.right - m->main_panel.shadow_pad;
    RECT owner_wr = work;
    if (IsWindow(m->owner)) GetWindowRect(m->owner, &owner_wr);
    /* Slight 2px overlap between main card and submenu card eliminates any dead gap during cursor transit. */
    int sx = main_card_right - pad - c_px(m, 2);
    int left_sx = main_card_left - m->sub_panel.win_w + pad + c_px(m, 2);
    if ((sx + m->sub_panel.win_w > work.right || sx + m->sub_panel.win_w > owner_wr.right) &&
        left_sx >= work.left) {
        sx = left_sx;
    } else if (sx + m->sub_panel.win_w > work.right) {
        sx = work.right - m->sub_panel.win_w;
    }
    if (sx < work.left) sx = work.left;
    int sy = main_wr.top + item_rc.top - pad - c_px(m, 6);
    if (sy + m->sub_panel.win_h > work.bottom) sy = work.bottom - m->sub_panel.win_h;
    if (sy < work.top) sy = work.top;

    clover_panel_present(m, &m->sub_panel, (POINT){ sx, sy });
}

static int clover_hit_panel(const CloverPanel *p, POINT pt) {
    for (int i = 0; i < p->count; i++) {
        if (PtInRect(&p->item_rects[i], pt) && clover_is_selectable(&p->items[i])) return i;
    }
    return -1;
}

static LRESULT CALLBACK clover_wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    NovaCloverMenu *m = (NovaCloverMenu *)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
    if (msg == WM_NCCREATE) {
        m = (NovaCloverMenu *)((CREATESTRUCTW *)lp)->lpCreateParams;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)m);
    }
    if (!m) return DefWindowProcW(hwnd, msg, wp, lp);
    BOOL is_sub = (hwnd == m->sub_panel.hwnd);
    CloverPanel *p = is_sub ? &m->sub_panel : &m->main_panel;

    switch (msg) {
    case WM_MOUSEACTIVATE:
        return MA_NOACTIVATE;
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps; BeginPaint(hwnd, &ps); EndPaint(hwnd, &ps); return 0;
    }
    case WM_PRINTCLIENT:
        if (p->surface.dc && wp) {
            BitBlt((HDC)wp, 0, 0, p->win_w, p->win_h, p->surface.dc, 0, 0, SRCCOPY);
            return 0;
        }
        break;
    case WM_MOUSEMOVE: {
        TRACKMOUSEEVENT t = { sizeof(t), TME_LEAVE, hwnd, 0 };
        TrackMouseEvent(&t);
        POINT pt = { GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
        int hit = clover_hit_panel(p, pt);
        if (is_sub) {
            /* Entering or moving inside the open submenu immediately cancels any grace close timer
               and keeps the parent submenu item highlighted in main_panel. */
            clover_cancel_sub_timer(m);
            if (m->open_sub_parent_idx >= 0 && m->main_panel.hover_index != m->open_sub_parent_idx) {
                m->main_panel.hover_index = m->open_sub_parent_idx;
                clover_panel_redraw(m, &m->main_panel);
            }
            if (hit != p->hover_index) {
                p->hover_index = hit;
                clover_panel_redraw(m, p);
            }
            return 0;
        }
        /* Main panel hover handling: never close an open submenu when crossing the card margin/shadow (hit < 0). */
        if (hit < 0) {
            if (m->open_sub_parent_idx >= 0 && IsWindowVisible(m->sub_panel.hwnd)) {
                if (p->hover_index != m->open_sub_parent_idx) {
                    p->hover_index = m->open_sub_parent_idx;
                    clover_panel_redraw(m, p);
                }
            } else if (p->hover_index != -1) {
                p->hover_index = -1;
                clover_panel_redraw(m, p);
            }
            return 0;
        }
        if (hit != p->hover_index) {
            p->hover_index = hit;
            clover_panel_redraw(m, p);
        }
        BOOL sub_visible = (m->open_sub_parent_idx >= 0 && IsWindowVisible(m->sub_panel.hwnd));
        if (!sub_visible) {
            clover_cancel_sub_timer(m);
            if (m->main_panel.items[hit].kind == CLOVER_SUBMENU) {
                clover_open_submenu_for(m, hit);
            }
        } else if (hit == m->open_sub_parent_idx) {
            clover_cancel_sub_timer(m);
        } else {
            /* Grace timer allows diagonal mouse travel toward the open submenu without premature dismissal. */
            if (!m->sub_close_pending || m->sub_pending_hover != hit) {
                m->sub_pending_hover = hit;
                m->sub_close_pending = TRUE;
                SetTimer(m->main_panel.hwnd, CLOVER_SUB_CLOSE_TIMER, CLOVER_SUB_GRACE_MS, NULL);
            }
        }
        return 0;
    }
    case WM_TIMER:
        if (!is_sub && wp == CLOVER_SUB_CLOSE_TIMER) {
            int next_hit = m->sub_pending_hover;
            clover_cancel_sub_timer(m);
            /* If cursor is already inside the submenu, keep it open. */
            POINT cur;
            if (GetCursorPos(&cur) && IsWindowVisible(m->sub_panel.hwnd)) {
                RECT sr;
                GetWindowRect(m->sub_panel.hwnd, &sr);
                if (PtInRect(&sr, cur)) {
                    if (m->open_sub_parent_idx >= 0 && m->main_panel.hover_index != m->open_sub_parent_idx) {
                        m->main_panel.hover_index = m->open_sub_parent_idx;
                        clover_panel_redraw(m, &m->main_panel);
                    }
                    return 0;
                }
            }
            if (next_hit >= 0 && next_hit < m->main_panel.count && next_hit == m->main_panel.hover_index) {
                if (m->main_panel.items[next_hit].kind == CLOVER_SUBMENU) {
                    clover_open_submenu_for(m, next_hit);
                } else {
                    clover_close_submenu(m);
                }
            }
            return 0;
        }
        break;
    case WM_MOUSELEAVE:
        if (is_sub) {
            if (p->hover_index >= 0) {
                p->hover_index = -1;
                clover_panel_redraw(m, p);
            }
        } else if (m->open_sub_parent_idx >= 0 && IsWindowVisible(m->sub_panel.hwnd)) {
            /* Keep parent submenu row highlighted when mouse transitions into the submenu. */
            if (p->hover_index != m->open_sub_parent_idx) {
                p->hover_index = m->open_sub_parent_idx;
                clover_panel_redraw(m, p);
            }
        } else if (p->hover_index >= 0) {
            p->hover_index = -1;
            clover_panel_redraw(m, p);
        }
        return 0;
    case WM_LBUTTONUP: {
        POINT pt = { GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
        int hit = clover_hit_panel(p, pt);
        if (hit >= 0) {
            const NovaCloverEntry *e = &p->items[hit];
            if (e->kind == CLOVER_SUBMENU && !is_sub) {
                clover_open_submenu_for(m, hit);
            } else if (e->kind == CLOVER_ITEM && e->command_id) {
                UINT cmd = e->command_id;
                nova_clover_menu_close(m);
                if (m->on_command) m->on_command(cmd, m->ctx);
            }
        }
        return 0;
    }
    case WM_KEYDOWN: {
        CloverPanel *active_p = (m->open_sub_parent_idx >= 0 && IsWindowVisible(m->sub_panel.hwnd)) ? &m->sub_panel : &m->main_panel;
        if (wp == VK_ESCAPE) {
            if (active_p == &m->sub_panel) { clover_close_submenu(m); return 0; }
            nova_clover_menu_close(m);
            return 0;
        }
        if (wp == VK_LEFT && active_p == &m->sub_panel) {
            clover_close_submenu(m);
            return 0;
        }
        if (wp == VK_RIGHT && active_p == &m->main_panel && m->main_panel.hover_index >= 0) {
            if (m->main_panel.items[m->main_panel.hover_index].kind == CLOVER_SUBMENU) {
                clover_open_submenu_for(m, m->main_panel.hover_index);
                for (int i = 0; i < m->sub_panel.count; i++) {
                    if (clover_is_selectable(&m->sub_panel.items[i])) {
                        m->sub_panel.hover_index = i;
                        clover_panel_redraw(m, &m->sub_panel);
                        break;
                    }
                }
            }
            return 0;
        }
        if (wp == VK_DOWN || wp == VK_UP) {
            int dir = (wp == VK_DOWN) ? 1 : -1;
            int idx = active_p->hover_index;
            for (int step = 0; step < active_p->count; step++) {
                idx = (idx + dir + active_p->count) % active_p->count;
                if (clover_is_selectable(&active_p->items[idx])) {
                    active_p->hover_index = idx;
                    clover_panel_redraw(m, active_p);
                    if (active_p == &m->main_panel) {
                        if (active_p->items[idx].kind == CLOVER_SUBMENU) clover_open_submenu_for(m, idx);
                        else clover_close_submenu(m);
                    }
                    break;
                }
            }
            return 0;
        }
        if (wp == VK_RETURN && active_p->hover_index >= 0 && active_p->hover_index < active_p->count) {
            const NovaCloverEntry *e = &active_p->items[active_p->hover_index];
            if (e->kind == CLOVER_SUBMENU && active_p == &m->main_panel) {
                clover_open_submenu_for(m, active_p->hover_index);
            } else if (e->kind == CLOVER_ITEM && !e->disabled && e->command_id) {
                UINT cmd = e->command_id;
                nova_clover_menu_close(m);
                if (m->on_command) m->on_command(cmd, m->ctx);
            }
            return 0;
        }
        break;
    }
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

NovaCloverMenu *nova_clover_menu_create(HWND owner, NovaCloverCommandFn on_command, NovaCloverCloseFn on_close, void *ctx) {
    if (!IsWindow(owner)) return NULL;
    NovaCloverMenu *m = (NovaCloverMenu *)calloc(1, sizeof(*m));
    if (!m) return NULL;
    m->owner = owner;
    m->on_command = on_command;
    m->on_close = on_close;
    m->ctx = ctx;
    m->dpi = 96;
    m->open_sub_parent_idx = -1;
    m->main_panel.hover_index = -1;
    m->sub_panel.hover_index = -1;

    HINSTANCE inst = GetModuleHandleW(NULL);
    WNDCLASSW wc = {0};
    wc.hInstance = inst;
    wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
    wc.lpfnWndProc = clover_wnd_proc;
    wc.lpszClassName = CLOVER_MENU_CLASS;
    RegisterClassW(&wc);
    wc.lpszClassName = CLOVER_SUB_CLASS;
    RegisterClassW(&wc);

    m->main_panel.hwnd = CreateWindowExW(WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW | WS_EX_LAYERED,
                                         CLOVER_MENU_CLASS, L"", WS_POPUP,
                                         0, 0, 10, 10, owner, NULL, inst, m);
    m->sub_panel.hwnd = CreateWindowExW(WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW | WS_EX_LAYERED,
                                        CLOVER_SUB_CLASS, L"", WS_POPUP,
                                        0, 0, 10, 10, owner, NULL, inst, m);
    if (!m->main_panel.hwnd || !m->sub_panel.hwnd) {
        nova_clover_menu_destroy(m);
        return NULL;
    }
    return m;
}

void nova_clover_menu_destroy(NovaCloverMenu *m) {
    if (!m) return;
    clover_cancel_sub_timer(m);
    if (IsWindow(m->sub_panel.hwnd)) DestroyWindow(m->sub_panel.hwnd);
    if (IsWindow(m->main_panel.hwnd)) DestroyWindow(m->main_panel.hwnd);
    clover_panel_free_children(&m->main_panel);
    clover_panel_free_children(&m->sub_panel);
    nova_surface_free(&m->main_panel.surface);
    nova_surface_free(&m->main_panel.scratch);
    nova_surface_free(&m->sub_panel.surface);
    nova_surface_free(&m->sub_panel.scratch);
    free(m);
}

BOOL nova_clover_menu_open(NovaCloverMenu *m, RECT anchor_screen, int dpi, HFONT body_font, HFONT small_font,
                           const NovaCloverEntry *entries, int count) {
    if (!m || !entries || count <= 0 || !IsWindow(m->main_panel.hwnd)) return FALSE;
    m->dpi = dpi > 0 ? dpi : 96;
    m->body_font = body_font;
    m->small_font = small_font;
    clover_close_submenu(m);
    clover_panel_load(&m->main_panel, entries, count);
    clover_panel_measure_and_render(m, &m->main_panel);

    MONITORINFO mi = {0}; mi.cbSize = sizeof(mi);
    RECT work = {0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)};
    if (GetMonitorInfoW(MonitorFromRect(&anchor_screen, MONITOR_DEFAULTTONEAREST), &mi)) work = mi.rcWork;

    int pad = m->main_panel.shadow_pad;
    int x = anchor_screen.right - (m->main_panel.win_w - pad);
    if (x + m->main_panel.win_w > work.right) x = work.right - m->main_panel.win_w;
    if (x < work.left) x = work.left;
    int y = anchor_screen.bottom + c_px(m, 4) - pad;
    if (y + m->main_panel.win_h > work.bottom) {
        y = anchor_screen.top - m->main_panel.win_h + pad - c_px(m, 4);
    }
    if (y < work.top) y = work.top;

    m->is_open = TRUE;
    clover_panel_present(m, &m->main_panel, (POINT){ x, y });
    return TRUE;
}

void nova_clover_menu_close(NovaCloverMenu *m) {
    if (!m) return;
    BOOL was_open = m->is_open;
    m->is_open = FALSE;
    m->closed_tick = GetTickCount64();
    clover_close_submenu(m);
    if (IsWindow(m->main_panel.hwnd)) ShowWindow(m->main_panel.hwnd, SW_HIDE);
    if (was_open && m->on_close) m->on_close(m->ctx);
}

BOOL nova_clover_menu_is_open(const NovaCloverMenu *m) {
    return m && m->is_open && IsWindow(m->main_panel.hwnd) && IsWindowVisible(m->main_panel.hwnd);
}

BOOL nova_clover_menu_was_just_closed(const NovaCloverMenu *m) {
    return m && !m->is_open && (GetTickCount64() - m->closed_tick) < 180;
}

HWND nova_clover_menu_hwnd(const NovaCloverMenu *m) { return m ? m->main_panel.hwnd : NULL; }
HWND nova_clover_menu_sub_hwnd(const NovaCloverMenu *m) { return m ? m->sub_panel.hwnd : NULL; }

void nova_clover_menu_test_hover(NovaCloverMenu *m, int index) {
    if (!m || !m->is_open) return;
    if (index >= 0 && index < m->main_panel.count && clover_is_selectable(&m->main_panel.items[index])) {
        m->main_panel.hover_index = index;
        clover_panel_redraw(m, &m->main_panel);
        if (m->main_panel.items[index].kind == CLOVER_SUBMENU) clover_open_submenu_for(m, index);
        else clover_close_submenu(m);
    }
}
