#ifndef NOVA_THEME_H
#define NOVA_THEME_H
#include <windows.h>

#define NOVA_UI_FONT_MIN 12
#define NOVA_UI_FONT_MAX 22
#define NOVA_UI_FONT_DEFAULT 15
#define NOVA_TERM_FONT_MIN 10
#define NOVA_TERM_FONT_MAX 24
#define NOVA_TERM_FONT_DEFAULT 14
#define NOVA_WORKSPACE_ICON_MIN 24
#define NOVA_WORKSPACE_ICON_MAX 96
#define NOVA_WORKSPACE_ICON_DEFAULT 40
#define NOVA_WORKSPACE_ICON_STEP 4
#define NOVA_FILES_ICON_MIN 16
#define NOVA_FILES_ICON_MAX 128
#define NOVA_FILES_ICON_DEFAULT 16
#define NOVA_FONT_FAMILY_DEFAULT L"Microsoft YaHei UI"
#define NOVA_TERM_FONT_FAMILY_DEFAULT L"Consolas"

/* 0 = Dark (Obsidian Instrument), 1 = Light (Kyoto Paper Studio). Stored in app/Nova/LightTheme. */
extern BOOL nova_light_theme;
extern wchar_t nova_font_family[32];
extern int nova_font_size;
extern BOOL nova_font_medium;
extern wchar_t nova_terminal_font_family[32];
extern int nova_terminal_font_size;
extern int nova_workspace_icon_size;
extern int nova_files_icon_size;

static inline COLORREF nova_theme_bg_for(BOOL light) {
    return light ? RGB(237, 233, 224) : RGB(11, 13, 17);
}
static inline COLORREF nova_theme_panel_for(BOOL light) {
    return light ? RGB(250, 248, 244) : RGB(19, 22, 30);
}
static inline COLORREF nova_theme_titlebar_for(BOOL light) {
    return light ? RGB(229, 224, 213) : RGB(14, 17, 23);
}
static inline COLORREF nova_theme_input_for(BOOL light) {
    return light ? RGB(255, 255, 255) : RGB(10, 12, 16);
}
static inline COLORREF nova_theme_text_for(BOOL light) {
    return light ? RGB(28, 27, 24) : RGB(243, 245, 248);
}
static inline COLORREF nova_theme_muted_for(BOOL light) {
    return light ? RGB(110, 106, 97) : RGB(126, 135, 153);
}
static inline COLORREF nova_theme_hover_for(BOOL light) {
    return light ? RGB(236, 231, 221) : RGB(29, 34, 46);
}
static inline COLORREF nova_theme_active_row_for(BOOL light) {
    return light ? RGB(227, 239, 234) : RGB(33, 26, 24);
}
static inline COLORREF nova_theme_button_for(BOOL light) {
    return light ? RGB(243, 240, 233) : RGB(25, 29, 39);
}
static inline COLORREF nova_theme_button_disabled_for(BOOL light) {
    return light ? RGB(239, 235, 227) : RGB(19, 22, 30);
}
static inline COLORREF nova_theme_accent_for(BOOL light) {
    return light ? RGB(31, 110, 92) : RGB(255, 90, 31);
}
static inline COLORREF nova_theme_accent_hot_for(BOOL light) {
    return light ? RGB(23, 89, 74) : RGB(255, 120, 71);
}
static inline COLORREF nova_theme_border_for(BOOL light) {
    return light ? RGB(220, 214, 202) : RGB(34, 39, 51);
}
static inline COLORREF nova_theme_focus_for(BOOL light) {
    return light ? RGB(31, 110, 92) : RGB(255, 120, 71);
}
static inline COLORREF nova_theme_gauge_track_for(BOOL light) {
    return light ? RGB(225, 220, 209) : RGB(32, 37, 49);
}
static inline COLORREF nova_theme_disabled_for(BOOL light) {
    return light ? RGB(165, 160, 150) : RGB(95, 103, 120);
}
static inline COLORREF nova_theme_popup_for(BOOL light) {
    return light ? RGB(252, 250, 246) : RGB(22, 26, 35);
}
static inline COLORREF nova_theme_primary_text_for(BOOL light) {
    return light ? RGB(250, 249, 246) : RGB(255, 255, 255);
}

static inline COLORREF nova_theme_bg(void) { return nova_theme_bg_for(nova_light_theme); }
static inline COLORREF nova_theme_panel(void) { return nova_theme_panel_for(nova_light_theme); }
static inline COLORREF nova_theme_titlebar(void) { return nova_theme_titlebar_for(nova_light_theme); }
static inline COLORREF nova_theme_input(void) { return nova_theme_input_for(nova_light_theme); }
static inline COLORREF nova_theme_text(void) { return nova_theme_text_for(nova_light_theme); }
static inline COLORREF nova_theme_muted(void) { return nova_theme_muted_for(nova_light_theme); }
static inline COLORREF nova_theme_hover(void) { return nova_theme_hover_for(nova_light_theme); }
static inline COLORREF nova_theme_active_row(void) { return nova_theme_active_row_for(nova_light_theme); }
static inline COLORREF nova_theme_button(void) { return nova_theme_button_for(nova_light_theme); }
static inline COLORREF nova_theme_button_disabled(void) { return nova_theme_button_disabled_for(nova_light_theme); }
static inline COLORREF nova_theme_accent(void) { return nova_theme_accent_for(nova_light_theme); }
static inline COLORREF nova_theme_accent_hot(void) { return nova_theme_accent_hot_for(nova_light_theme); }
static inline COLORREF nova_theme_border(void) { return nova_theme_border_for(nova_light_theme); }
static inline COLORREF nova_theme_focus(void) { return nova_theme_focus_for(nova_light_theme); }
static inline COLORREF nova_theme_gauge_track(void) { return nova_theme_gauge_track_for(nova_light_theme); }
static inline COLORREF nova_theme_disabled(void) { return nova_theme_disabled_for(nova_light_theme); }
static inline COLORREF nova_theme_popup(void) { return nova_theme_popup_for(nova_light_theme); }
static inline COLORREF nova_theme_primary_text(void) { return nova_theme_primary_text_for(nova_light_theme); }
static inline COLORREF nova_theme_tab_inactive_text(void) {
    return nova_light_theme ? RGB(58, 66, 63) : nova_theme_muted();
}
static inline COLORREF nova_theme_drag_ghost(void) {
    return nova_light_theme ? RGB(214, 220, 214) : RGB(30, 45, 60);
}
static inline COLORREF nova_theme_drag_marker(void) {
    return nova_light_theme ? RGB(31, 110, 92) : RGB(255, 90, 31);
}
static inline COLORREF nova_theme_danger_fill(void) {
    return nova_light_theme ? RGB(180, 62, 56) : RGB(196, 54, 48);
}
static inline COLORREF nova_theme_danger_edge(void) {
    return nova_light_theme ? RGB(214, 112, 106) : RGB(232, 102, 96);
}
static inline COLORREF nova_theme_close_hot(void) {
    return RGB(196, 43, 28);
}
static inline COLORREF nova_theme_terminal_bg(void) {
    return nova_light_theme ? RGB(25, 28, 26) : RGB(9, 11, 15);
}
static inline COLORREF nova_theme_terminal_fg(void) {
    return nova_light_theme ? RGB(238, 240, 236) : RGB(238, 241, 246);
}
static inline void nova_draw_rounded_box(HDC dc, RECT rect, int radius, COLORREF parent_bg, COLORREF fill, COLORREF border, BOOL has_border) {
    HBRUSH parent_brush = CreateSolidBrush(parent_bg);
    if (parent_brush) { FillRect(dc, &rect, parent_brush); DeleteObject(parent_brush); }
    int w = rect.right - rect.left, h = rect.bottom - rect.top;
    if (w <= 0 || h <= 0) return;
    if (radius < 1 || w < 6 || h < 6) {
        HBRUSH fb = CreateSolidBrush(fill);
        if (fb) { FillRect(dc, &rect, fb); DeleteObject(fb); }
        if (has_border) { HBRUSH bb = CreateSolidBrush(border); if (bb) { FrameRect(dc, &rect, bb); DeleteObject(bb); } }
        return;
    }
    int diam = radius * 2;
    if (diam > w) diam = w;
    if (diam > h) diam = h;
    HBRUSH fb = CreateSolidBrush(fill);
    HPEN pen = CreatePen(PS_SOLID, 1, has_border ? border : fill);
    if (fb && pen) {
        HGDIOBJ old_b = SelectObject(dc, fb), old_p = SelectObject(dc, pen);
        RoundRect(dc, rect.left, rect.top, rect.right, rect.bottom, diam, diam);
        SelectObject(dc, old_p); SelectObject(dc, old_b);
    }
    if (pen) DeleteObject(pen);
    if (fb) DeleteObject(fb);
}
static inline void nova_frame_rounded(HDC dc, RECT rect, int radius, COLORREF border) {
    int w = rect.right - rect.left, h = rect.bottom - rect.top;
    if (w <= 0 || h <= 0) return;
    int diam = radius * 2;
    if (diam > w) diam = w;
    if (diam > h) diam = h;
    HPEN pen = CreatePen(PS_SOLID, 1, border);
    if (pen) {
        HGDIOBJ old_p = SelectObject(dc, pen), old_b = SelectObject(dc, GetStockObject(NULL_BRUSH));
        RoundRect(dc, rect.left, rect.top, rect.right, rect.bottom, diam, diam);
        SelectObject(dc, old_b); SelectObject(dc, old_p);
        DeleteObject(pen);
    }
}
static inline void nova_draw_accent_bar(HDC dc, RECT rect, COLORREF color) {
    if (rect.right <= rect.left || rect.bottom <= rect.top) return;
    HBRUSH b = CreateSolidBrush(color);
    if (b) { FillRect(dc, &rect, b); DeleteObject(b); }
}
static inline COLORREF nova_theme_monitor_color(int kind) {
    static const COLORREF dark_colors[5] = {
        RGB(255, 90, 31), RGB(56, 189, 248), RGB(245, 158, 11), RGB(52, 211, 153), RGB(167, 139, 250)
    };
    static const COLORREF light_colors[5] = {
        RGB(31, 110, 92), RGB(184, 93, 59), RGB(166, 124, 55), RGB(59, 91, 126), RGB(79, 122, 77)
    };
    int idx = (kind >= 0 && kind < 5) ? kind : 4;
    return nova_light_theme ? light_colors[idx] : dark_colors[idx];
}

static inline const wchar_t *nova_ui_font_name(void) {
    return nova_font_family[0] ? nova_font_family : NOVA_FONT_FAMILY_DEFAULT;
}
static inline int nova_ui_font_size(void) {
    return (nova_font_size >= NOVA_UI_FONT_MIN && nova_font_size <= NOVA_UI_FONT_MAX) ? nova_font_size : NOVA_UI_FONT_DEFAULT;
}
static inline int nova_ui_scaled_size_for(int base_at_15, int ui_size) {
    int clamped = (ui_size >= NOVA_UI_FONT_MIN && ui_size <= NOVA_UI_FONT_MAX) ? ui_size : NOVA_UI_FONT_DEFAULT;
    int scaled = MulDiv(base_at_15, clamped, NOVA_UI_FONT_DEFAULT);
    return scaled < 10 ? 10 : scaled;
}
static inline int nova_ui_scaled_size(int base_at_15) {
    return nova_ui_scaled_size_for(base_at_15, nova_ui_font_size());
}
static inline int nova_ui_font_weight_for(int base_weight, BOOL medium) {
    if (!medium) return base_weight;
    if (base_weight <= FW_NORMAL) return FW_MEDIUM;
    if (base_weight < FW_BOLD) return FW_BOLD;
    return base_weight;
}
static inline HFONT nova_create_ui_font_spec(int dpi, int base_at_15, int base_weight, const wchar_t *family, int ui_size, BOOL medium) {
    int logical = nova_ui_scaled_size_for(base_at_15, ui_size);
    const wchar_t *face = (family && family[0]) ? family : NOVA_FONT_FAMILY_DEFAULT;
    return CreateFontW(-MulDiv(logical, dpi ? dpi : 96, 96), 0, 0, 0,
        nova_ui_font_weight_for(base_weight, medium), 0, 0, 0, DEFAULT_CHARSET,
        OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, face);
}
static inline HFONT nova_create_ui_font(int dpi, int base_at_15, int base_weight) {
    return nova_create_ui_font_spec(dpi, base_at_15, base_weight, nova_ui_font_name(), nova_ui_font_size(), nova_font_medium);
}
static inline const wchar_t *nova_terminal_font_name(void) {
    return nova_terminal_font_family[0] ? nova_terminal_font_family : NOVA_TERM_FONT_FAMILY_DEFAULT;
}
static inline int nova_terminal_font_size_value(void) {
    return (nova_terminal_font_size >= NOVA_TERM_FONT_MIN && nova_terminal_font_size <= NOVA_TERM_FONT_MAX) ? nova_terminal_font_size : NOVA_TERM_FONT_DEFAULT;
}
static inline HFONT nova_create_terminal_font_spec(int dpi, BOOL bold, const wchar_t *family, int size) {
    int clamped = (size >= NOVA_TERM_FONT_MIN && size <= NOVA_TERM_FONT_MAX) ? size : NOVA_TERM_FONT_DEFAULT;
    const wchar_t *face = (family && family[0]) ? family : NOVA_TERM_FONT_FAMILY_DEFAULT;
    LOGFONTW font = {0};
    font.lfHeight = -MulDiv(clamped, dpi ? dpi : 96, 96);
    font.lfWeight = bold ? FW_BOLD : FW_NORMAL;
    font.lfCharSet = DEFAULT_CHARSET;
    font.lfQuality = CLEARTYPE_QUALITY;
    font.lfPitchAndFamily = FIXED_PITCH | FF_MODERN;
    lstrcpynW(font.lfFaceName, face, LF_FACESIZE);
    return CreateFontIndirectW(&font);
}
static inline HFONT nova_create_terminal_font(int dpi, BOOL bold) {
    return nova_create_terminal_font_spec(dpi, bold, nova_terminal_font_name(), nova_terminal_font_size_value());
}
static inline int nova_workspace_icon_size_value(void) {
    return (nova_workspace_icon_size >= NOVA_WORKSPACE_ICON_MIN && nova_workspace_icon_size <= NOVA_WORKSPACE_ICON_MAX)
        ? nova_workspace_icon_size : NOVA_WORKSPACE_ICON_DEFAULT;
}
static inline int nova_files_icon_size_value(void) {
    return (nova_files_icon_size >= NOVA_FILES_ICON_MIN && nova_files_icon_size <= NOVA_FILES_ICON_MAX)
        ? nova_files_icon_size : NOVA_FILES_ICON_DEFAULT;
}
static inline int nova_files_icon_step(int current, int direction) {
    static const int stops[] = {16, 24, 32, 40, 48, 64, 80, 96, 112, 128};
    const int count = (int)(sizeof(stops) / sizeof(stops[0]));
    int index = 0;
    while (index < count - 1 && stops[index] < current) index++;
    if (direction > 0 && stops[index] <= current && index < count - 1) index++;
    else if (direction < 0 && index > 0) {
        if (stops[index] >= current) index--;
    }
    return stops[index];
}

static inline void nova_apply_uxtheme_mode(BOOL light) {
    HMODULE uxtheme = GetModuleHandleW(L"uxtheme.dll");
    if (!uxtheme) uxtheme = LoadLibraryW(L"uxtheme.dll");
    if (!uxtheme) return;
    typedef int (WINAPI *SetPreferredAppModeFn)(int);
    typedef void (WINAPI *RefreshImmersiveColorPolicyStateFn)(void);
    SetPreferredAppModeFn set_mode = (SetPreferredAppModeFn)(void*)GetProcAddress(uxtheme, MAKEINTRESOURCEA(135));
    RefreshImmersiveColorPolicyStateFn refresh_policy = (RefreshImmersiveColorPolicyStateFn)(void*)GetProcAddress(uxtheme, MAKEINTRESOURCEA(104));
    /* 2 = ForceDark, 3 = ForceLight on Win10 1903+ / Win11; no-op on Win7. */
    if (set_mode) set_mode(light ? 3 : 2);
    if (refresh_policy) refresh_policy();
}

static inline void nova_apply_window_chrome(HWND hwnd) {
    if (!hwnd || !IsWindow(hwnd)) return;
    HMODULE dwm = GetModuleHandleW(L"dwmapi.dll");
    if (!dwm) dwm = LoadLibraryW(L"dwmapi.dll");
    if (!dwm) return;
    typedef HRESULT (WINAPI *DwmSetWindowAttributeFn)(HWND, DWORD, LPCVOID, DWORD);
    DwmSetWindowAttributeFn set_attr = (DwmSetWindowAttributeFn)(void*)GetProcAddress(dwm, "DwmSetWindowAttribute");
    if (!set_attr) return;
    BOOL dark = !nova_light_theme;
    /* 20 = DWMWA_USE_IMMERSIVE_DARK_MODE (Win10 20H1+/Win11), 19 = pre-20H1 fallback. */
    if (FAILED(set_attr(hwnd, 20, &dark, sizeof(dark)))) {
        set_attr(hwnd, 19, &dark, sizeof(dark));
    }
    /* Win11 22000+ native caption/text/border colors; safely ignored on Win7/10. */
    COLORREF caption = nova_theme_titlebar();
    COLORREF text = nova_theme_text();
    COLORREF border = nova_theme_border();
    set_attr(hwnd, 35, &caption, sizeof(caption));
    set_attr(hwnd, 36, &text, sizeof(text));
    set_attr(hwnd, 34, &border, sizeof(border));
}

#endif
