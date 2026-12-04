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

/* 0 = Dark (night), 1 = Light (eye-friendly day). Stored in app/Nova/LightTheme. */
extern BOOL nova_light_theme;
extern wchar_t nova_font_family[32];
extern int nova_font_size;
extern BOOL nova_font_medium;
extern wchar_t nova_terminal_font_family[32];
extern int nova_terminal_font_size;
extern int nova_workspace_icon_size;
extern int nova_files_icon_size;

static inline COLORREF nova_theme_bg_for(BOOL light) {
    return light ? RGB(240, 238, 231) : RGB(14, 19, 29);
}
static inline COLORREF nova_theme_panel_for(BOOL light) {
    return light ? RGB(230, 228, 220) : RGB(22, 29, 42);
}
static inline COLORREF nova_theme_titlebar_for(BOOL light) {
    return light ? RGB(221, 219, 210) : RGB(18, 24, 36);
}
static inline COLORREF nova_theme_text_for(BOOL light) {
    return light ? RGB(42, 47, 45) : RGB(236, 241, 249);
}
static inline COLORREF nova_theme_muted_for(BOOL light) {
    return light ? RGB(96, 104, 100) : RGB(167, 181, 202);
}
static inline COLORREF nova_theme_hover_for(BOOL light) {
    return light ? RGB(210, 213, 205) : RGB(39, 51, 71);
}
static inline COLORREF nova_theme_active_row_for(BOOL light) {
    return light ? RGB(205, 219, 212) : RGB(42, 56, 79);
}
static inline COLORREF nova_theme_button_for(BOOL light) {
    return light ? RGB(221, 220, 212) : RGB(25, 34, 49);
}
static inline COLORREF nova_theme_button_disabled_for(BOOL light) {
    return light ? RGB(233, 231, 224) : RGB(30, 38, 51);
}
static inline COLORREF nova_theme_accent_for(BOOL light) {
    return light ? RGB(64, 112, 128) : RGB(53, 77, 122);
}
static inline COLORREF nova_theme_accent_hot_for(BOOL light) {
    return light ? RGB(50, 92, 107) : RGB(76, 103, 159);
}
static inline COLORREF nova_theme_border_for(BOOL light) {
    return light ? RGB(194, 193, 185) : RGB(42, 54, 74);
}
static inline COLORREF nova_theme_focus_for(BOOL light) {
    return light ? RGB(74, 126, 143) : RGB(105, 151, 224);
}
static inline COLORREF nova_theme_gauge_track_for(BOOL light) {
    return light ? RGB(206, 205, 197) : RGB(39, 52, 73);
}
static inline COLORREF nova_theme_disabled_for(BOOL light) {
    return light ? RGB(149, 154, 149) : RGB(112, 128, 150);
}
static inline COLORREF nova_theme_popup_for(BOOL light) {
    return light ? RGB(246, 245, 240) : RGB(27, 36, 51);
}
static inline COLORREF nova_theme_primary_text_for(BOOL light) {
    return light ? RGB(250, 249, 246) : RGB(255, 255, 255);
}

static inline COLORREF nova_theme_bg(void) { return nova_theme_bg_for(nova_light_theme); }
static inline COLORREF nova_theme_panel(void) { return nova_theme_panel_for(nova_light_theme); }
static inline COLORREF nova_theme_titlebar(void) { return nova_theme_titlebar_for(nova_light_theme); }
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
    return nova_light_theme ? RGB(64, 112, 128) : RGB(63, 209, 242);
}
static inline COLORREF nova_theme_danger_fill(void) {
    return nova_light_theme ? RGB(184, 82, 82) : RGB(180, 62, 68);
}
static inline COLORREF nova_theme_danger_edge(void) {
    return nova_light_theme ? RGB(224, 134, 134) : RGB(226, 118, 118);
}
static inline COLORREF nova_theme_close_hot(void) {
    return RGB(196, 43, 28);
}
static inline COLORREF nova_theme_terminal_bg(void) {
    return RGB(14, 19, 29);
}
static inline COLORREF nova_theme_terminal_fg(void) {
    return RGB(236, 241, 249);
}
static inline COLORREF nova_theme_monitor_color(int kind) {
    static const COLORREF dark_colors[5] = {
        RGB(63, 209, 242), RGB(175, 137, 255), RGB(245, 183, 94), RGB(93, 216, 152), RGB(104, 166, 255)
    };
    static const COLORREF light_colors[5] = {
        RGB(52, 120, 134), RGB(116, 88, 148), RGB(168, 108, 48), RGB(58, 128, 92), RGB(66, 108, 152)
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

#endif
