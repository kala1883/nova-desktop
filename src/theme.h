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
#define NOVA_WORKSPACE_ICON_DEFAULT 36
#define NOVA_WORKSPACE_ICON_STEP 4
#define NOVA_FILES_ICON_MIN 16
#define NOVA_FILES_ICON_MAX 128
#define NOVA_FILES_ICON_DEFAULT 16
#define NOVA_FONT_FAMILY_DEFAULT L"Microsoft YaHei UI"
#define NOVA_TERM_FONT_FAMILY_DEFAULT L"Consolas"

enum NovaThemeStyle {
    NOVA_THEME_CLASSIC = 0,
    NOVA_THEME_APPLE = 1
};

enum NovaColorMode {
    NOVA_COLOR_DARK = 0,
    NOVA_COLOR_LIGHT = 1,
    NOVA_COLOR_SYSTEM = 2
};

enum NovaAccentPreset {
    NOVA_ACCENT_DEFAULT = 0,
    NOVA_ACCENT_BLUE = 1,
    NOVA_ACCENT_INDIGO = 2,
    NOVA_ACCENT_PURPLE = 3,
    NOVA_ACCENT_GREEN = 4,
    NOVA_ACCENT_ORANGE = 5,
    NOVA_ACCENT_GRAPHITE = 6
};

enum NovaUiDensity {
    NOVA_DENSITY_COMPACT = 0,
    NOVA_DENSITY_STANDARD = 1,
    NOVA_DENSITY_COMFORTABLE = 2
};

/* Resolved light/dark state (0 = Dark, 1 = Light). Backed by app/Nova/LightTheme + ColorMode. */
extern BOOL nova_light_theme;
extern int nova_theme_style;
extern int nova_color_mode;
extern int nova_accent_preset;
extern int nova_ui_density;
extern BOOL nova_translucent_effects;
extern BOOL nova_animation_enabled;
extern wchar_t nova_font_family[32];
extern int nova_font_size;
extern BOOL nova_font_medium;
extern wchar_t nova_terminal_font_family[32];
extern int nova_terminal_font_size;
extern int nova_workspace_icon_size;
extern int nova_files_icon_size;

#define NOVA_DEFINE_THEME_GLOBALS() \
    BOOL nova_light_theme = FALSE; \
    int nova_theme_style = NOVA_THEME_CLASSIC; \
    int nova_color_mode = NOVA_COLOR_DARK; \
    int nova_accent_preset = NOVA_ACCENT_DEFAULT; \
    int nova_ui_density = NOVA_DENSITY_STANDARD; \
    BOOL nova_translucent_effects = TRUE; \
    BOOL nova_animation_enabled = TRUE; \
    wchar_t nova_font_family[32] = NOVA_FONT_FAMILY_DEFAULT; \
    int nova_font_size = NOVA_UI_FONT_DEFAULT; \
    BOOL nova_font_medium = FALSE; \
    wchar_t nova_terminal_font_family[32] = NOVA_TERM_FONT_FAMILY_DEFAULT; \
    int nova_terminal_font_size = NOVA_TERM_FONT_DEFAULT; \
    int nova_workspace_icon_size = NOVA_WORKSPACE_ICON_DEFAULT; \
    int nova_files_icon_size = NOVA_FILES_ICON_DEFAULT

typedef struct NovaTokens {
    COLORREF bg;
    COLORREF panel;
    COLORREF titlebar;
    COLORREF input;
    COLORREF text;
    COLORREF muted;
    COLORREF hover;
    COLORREF active_row;
    COLORREF button;
    COLORREF button_disabled;
    COLORREF accent;
    COLORREF accent_hot;
    COLORREF border;
    COLORREF focus;
    COLORREF gauge_track;
    COLORREF disabled;
    COLORREF popup;
    COLORREF dock_bg;
    COLORREF dock_hover_bg;
    COLORREF primary_text;
    COLORREF tab_inactive_text;
    COLORREF drag_ghost;
    COLORREF drag_marker;
    COLORREF danger_fill;
    COLORREF danger_edge;
    COLORREF close_hot;
    COLORREF terminal_bg;
    COLORREF terminal_fg;
    COLORREF titlebar_bottom;
    COLORREF pane_header;
    COLORREF pane_header_bottom;
    COLORREF pane_header_inactive;
    COLORREF tab_track;
    COLORREF tab_active_bg;
    COLORREF glass_highlight;
    int titlebar_h;
    int actionbar_h;
    int dock_radius;
    int menu_radius;
    int pane_radius;
    int button_radius;
    int pane_gap;
    BYTE dock_alpha;
    BYTE menu_alpha;
    BOOL translucent;
    BOOL animations;
    BOOL is_apple;
    BOOL is_light;
} NovaTokens;

static inline BOOL nova_system_uses_light_theme(void) {
    HKEY key = NULL;
    DWORD val = 0, type = 0, size = sizeof(val);
    if (RegOpenKeyExW(HKEY_CURRENT_USER,
            L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
            0, KEY_QUERY_VALUE, &key) == ERROR_SUCCESS) {
        LONG rc = RegQueryValueExW(key, L"AppsUseLightTheme", NULL, &type, (BYTE *)&val, &size);
        RegCloseKey(key);
        if (rc == ERROR_SUCCESS && type == REG_DWORD) return val != 0;
    }
    return FALSE;
}

static inline BOOL nova_resolve_light_theme(int color_mode) {
    if (color_mode == NOVA_COLOR_LIGHT) return TRUE;
    if (color_mode == NOVA_COLOR_SYSTEM) return nova_system_uses_light_theme();
    return FALSE;
}

static inline void nova_accent_colors_for(int style, BOOL light, int preset, COLORREF *accent, COLORREF *hot) {
    COLORREF a, h;
    if (style == NOVA_THEME_APPLE) {
        a = light ? RGB(0, 122, 255) : RGB(10, 132, 255);
        h = light ? RGB(0, 102, 224) : RGB(50, 152, 255);
    } else {
        a = light ? RGB(31, 110, 92) : RGB(255, 90, 31);
        h = light ? RGB(23, 89, 74) : RGB(255, 120, 71);
    }
    switch (preset) {
    case NOVA_ACCENT_BLUE:
        a = light ? RGB(0, 122, 255) : RGB(10, 132, 255);
        h = light ? RGB(0, 102, 224) : RGB(50, 152, 255);
        break;
    case NOVA_ACCENT_INDIGO:
        a = light ? RGB(88, 86, 214) : RGB(94, 92, 230);
        h = light ? RGB(72, 70, 192) : RGB(118, 116, 245);
        break;
    case NOVA_ACCENT_PURPLE:
        a = light ? RGB(175, 82, 222) : RGB(191, 90, 242);
        h = light ? RGB(149, 64, 194) : RGB(210, 120, 250);
        break;
    case NOVA_ACCENT_GREEN:
        a = light ? RGB(36, 138, 61) : RGB(48, 209, 88);
        h = light ? RGB(28, 114, 49) : RGB(75, 224, 112);
        break;
    case NOVA_ACCENT_ORANGE:
        a = light ? RGB(232, 105, 24) : RGB(255, 149, 0);
        h = light ? RGB(204, 88, 16) : RGB(255, 172, 52);
        break;
    case NOVA_ACCENT_GRAPHITE:
        a = light ? RGB(99, 102, 110) : RGB(142, 142, 147);
        h = light ? RGB(78, 81, 88) : RGB(168, 168, 174);
        break;
    default:
        break;
    }
    if (accent) *accent = a;
    if (hot) *hot = h;
}

static inline NovaTokens nova_tokens_for(int style, BOOL light, int accent_preset, int density, BOOL translucent, BOOL anim) {
    NovaTokens t;
    ZeroMemory(&t, sizeof(t));
    t.is_apple = (style == NOVA_THEME_APPLE);
    t.is_light = light ? TRUE : FALSE;
    t.translucent = translucent ? TRUE : FALSE;
    t.animations = anim ? TRUE : FALSE;
    nova_accent_colors_for(style, light, accent_preset, &t.accent, &t.accent_hot);
    t.focus = t.accent_hot;
    t.close_hot = RGB(196, 43, 28);

    if (t.is_apple) {
        if (light) {
            t.bg = RGB(236, 238, 242);
            t.panel = RGB(255, 255, 255);
            t.titlebar = RGB(250, 251, 253);
            t.titlebar_bottom = RGB(238, 240, 245);
            t.pane_header = RGB(251, 251, 253);
            t.pane_header_bottom = RGB(242, 243, 247);
            t.pane_header_inactive = RGB(243, 244, 247);
            t.tab_track = RGB(232, 234, 239);
            t.tab_active_bg = RGB(255, 255, 255);
            t.input = RGB(238, 240, 245);
            t.text = RGB(29, 29, 31);
            t.muted = RGB(110, 112, 118);
            t.hover = RGB(228, 233, 242);
            t.active_row = RGB(226, 238, 255);
            t.button = RGB(255, 255, 255);
            t.button_disabled = RGB(240, 242, 246);
            t.border = RGB(208, 212, 220);
            t.gauge_track = RGB(224, 228, 236);
            t.disabled = RGB(166, 170, 178);
            t.popup = RGB(249, 250, 252);
            t.dock_bg = RGB(240, 242, 247);
            t.dock_hover_bg = RGB(251, 252, 255);
            t.glass_highlight = RGB(255, 255, 255);
            t.primary_text = RGB(255, 255, 255);
            t.tab_inactive_text = RGB(96, 100, 108);
            t.drag_ghost = RGB(222, 232, 246);
            t.drag_marker = t.accent;
            t.danger_fill = RGB(215, 58, 50);
            t.danger_edge = RGB(232, 108, 102);
            t.terminal_bg = RGB(28, 30, 34);
            t.terminal_fg = RGB(242, 244, 248);
        } else {
            t.bg = RGB(20, 21, 24);
            t.panel = RGB(32, 32, 32);
            t.titlebar = RGB(48, 49, 54);
            t.titlebar_bottom = RGB(39, 40, 44);
            t.pane_header = RGB(45, 46, 51);
            t.pane_header_bottom = RGB(38, 39, 43);
            t.pane_header_inactive = RGB(36, 37, 41);
            t.tab_track = RGB(27, 28, 32);
            t.tab_active_bg = RGB(64, 66, 73);
            t.input = RGB(26, 27, 30);
            t.text = RGB(245, 245, 247);
            t.muted = RGB(152, 154, 162);
            t.hover = RGB(58, 60, 67);
            t.active_row = RGB(30, 56, 88);
            t.button = RGB(52, 54, 61);
            t.button_disabled = RGB(34, 35, 39);
            t.border = RGB(62, 64, 71);
            t.gauge_track = RGB(52, 54, 60);
            t.disabled = RGB(105, 107, 114);
            t.popup = RGB(42, 43, 49);
            t.dock_bg = RGB(40, 42, 48);
            t.dock_hover_bg = RGB(58, 60, 68);
            t.glass_highlight = RGB(126, 130, 142);
            t.primary_text = RGB(255, 255, 255);
            t.tab_inactive_text = RGB(152, 154, 162);
            t.drag_ghost = RGB(44, 62, 86);
            t.drag_marker = t.accent;
            t.danger_fill = RGB(210, 58, 52);
            t.danger_edge = RGB(236, 104, 98);
            t.terminal_bg = RGB(18, 19, 22);
            t.terminal_fg = RGB(240, 242, 246);
        }
        t.titlebar_h = density == NOVA_DENSITY_COMPACT ? 32 : density == NOVA_DENSITY_COMFORTABLE ? 40 : 36;
        t.actionbar_h = density == NOVA_DENSITY_COMPACT ? 50 : density == NOVA_DENSITY_COMFORTABLE ? 62 : 56;
        t.dock_radius = 16;
        t.menu_radius = 12;
        t.pane_radius = 12;
        t.button_radius = 7;
        t.pane_gap = density == NOVA_DENSITY_COMPACT ? 5 : density == NOVA_DENSITY_COMFORTABLE ? 9 : 7;
        t.dock_alpha = translucent ? 228 : 255;
        t.menu_alpha = translucent ? 242 : 255;
    } else {
        if (light) {
            t.bg = RGB(237, 233, 224);
            t.panel = RGB(250, 248, 244);
            t.titlebar = RGB(229, 224, 213);
            t.titlebar_bottom = t.titlebar;
            t.pane_header = t.panel;
            t.pane_header_bottom = t.panel;
            t.pane_header_inactive = t.panel;
            t.tab_track = t.panel;
            t.tab_active_bg = RGB(227, 239, 234);
            t.input = RGB(255, 255, 255);
            t.text = RGB(28, 27, 24);
            t.muted = RGB(110, 106, 97);
            t.hover = RGB(236, 231, 221);
            t.active_row = RGB(227, 239, 234);
            t.button = RGB(243, 240, 233);
            t.button_disabled = RGB(239, 235, 227);
            t.border = RGB(220, 214, 202);
            t.gauge_track = RGB(225, 220, 209);
            t.disabled = RGB(165, 160, 150);
            t.popup = RGB(252, 250, 246);
            t.dock_bg = RGB(247, 244, 238);
            t.dock_hover_bg = RGB(252, 250, 246);
            t.glass_highlight = t.border;
            t.primary_text = RGB(250, 249, 246);
            t.tab_inactive_text = RGB(58, 66, 63);
            t.drag_ghost = RGB(214, 220, 214);
            t.drag_marker = t.accent;
            t.danger_fill = RGB(180, 62, 56);
            t.danger_edge = RGB(214, 112, 106);
            t.terminal_bg = RGB(25, 28, 26);
            t.terminal_fg = RGB(238, 240, 236);
        } else {
            t.bg = RGB(11, 13, 17);
            t.panel = RGB(19, 22, 30);
            t.titlebar = RGB(14, 17, 23);
            t.titlebar_bottom = t.titlebar;
            t.pane_header = t.panel;
            t.pane_header_bottom = t.panel;
            t.pane_header_inactive = t.panel;
            t.tab_track = t.panel;
            t.tab_active_bg = RGB(33, 26, 24);
            t.input = RGB(10, 12, 16);
            t.text = RGB(243, 245, 248);
            t.muted = RGB(126, 135, 153);
            t.hover = RGB(29, 34, 46);
            t.active_row = RGB(33, 26, 24);
            t.button = RGB(25, 29, 39);
            t.button_disabled = RGB(19, 22, 30);
            t.border = RGB(34, 39, 51);
            t.gauge_track = RGB(32, 37, 49);
            t.disabled = RGB(95, 103, 120);
            t.popup = RGB(22, 26, 35);
            t.dock_bg = RGB(20, 24, 33);
            t.dock_hover_bg = RGB(24, 28, 38);
            t.glass_highlight = t.border;
            t.primary_text = RGB(255, 255, 255);
            t.tab_inactive_text = t.muted;
            t.drag_ghost = RGB(30, 45, 60);
            t.drag_marker = t.accent;
            t.danger_fill = RGB(196, 54, 48);
            t.danger_edge = RGB(232, 102, 96);
            t.terminal_bg = RGB(9, 11, 15);
            t.terminal_fg = RGB(238, 241, 246);
        }
        t.titlebar_h = density == NOVA_DENSITY_COMPACT ? 30 : density == NOVA_DENSITY_COMFORTABLE ? 38 : 32;
        t.actionbar_h = density == NOVA_DENSITY_COMPACT ? 48 : density == NOVA_DENSITY_COMFORTABLE ? 60 : 54;
        t.dock_radius = 12;
        t.menu_radius = 10;
        t.pane_radius = 8;
        t.button_radius = 6;
        t.pane_gap = density == NOVA_DENSITY_COMPACT ? 4 : density == NOVA_DENSITY_COMFORTABLE ? 8 : 6;
        t.dock_alpha = translucent ? 242 : 255;
        t.menu_alpha = translucent ? 248 : 255;
    }
    return t;
}

static inline NovaTokens nova_tokens(void) {
    return nova_tokens_for(nova_theme_style, nova_light_theme, nova_accent_preset,
                           nova_ui_density, nova_translucent_effects, nova_animation_enabled);
}

static inline COLORREF nova_theme_bg_for(BOOL light) {
    return nova_tokens_for(nova_theme_style, light, nova_accent_preset, nova_ui_density, nova_translucent_effects, nova_animation_enabled).bg;
}
static inline COLORREF nova_theme_panel_for(BOOL light) {
    return nova_tokens_for(nova_theme_style, light, nova_accent_preset, nova_ui_density, nova_translucent_effects, nova_animation_enabled).panel;
}
static inline COLORREF nova_theme_titlebar_for(BOOL light) {
    return nova_tokens_for(nova_theme_style, light, nova_accent_preset, nova_ui_density, nova_translucent_effects, nova_animation_enabled).titlebar;
}
static inline COLORREF nova_theme_input_for(BOOL light) {
    return nova_tokens_for(nova_theme_style, light, nova_accent_preset, nova_ui_density, nova_translucent_effects, nova_animation_enabled).input;
}
static inline COLORREF nova_theme_text_for(BOOL light) {
    return nova_tokens_for(nova_theme_style, light, nova_accent_preset, nova_ui_density, nova_translucent_effects, nova_animation_enabled).text;
}
static inline COLORREF nova_theme_muted_for(BOOL light) {
    return nova_tokens_for(nova_theme_style, light, nova_accent_preset, nova_ui_density, nova_translucent_effects, nova_animation_enabled).muted;
}
static inline COLORREF nova_theme_hover_for(BOOL light) {
    return nova_tokens_for(nova_theme_style, light, nova_accent_preset, nova_ui_density, nova_translucent_effects, nova_animation_enabled).hover;
}
static inline COLORREF nova_theme_active_row_for(BOOL light) {
    return nova_tokens_for(nova_theme_style, light, nova_accent_preset, nova_ui_density, nova_translucent_effects, nova_animation_enabled).active_row;
}
static inline COLORREF nova_theme_button_for(BOOL light) {
    return nova_tokens_for(nova_theme_style, light, nova_accent_preset, nova_ui_density, nova_translucent_effects, nova_animation_enabled).button;
}
static inline COLORREF nova_theme_button_disabled_for(BOOL light) {
    return nova_tokens_for(nova_theme_style, light, nova_accent_preset, nova_ui_density, nova_translucent_effects, nova_animation_enabled).button_disabled;
}
static inline COLORREF nova_theme_accent_for(BOOL light) {
    return nova_tokens_for(nova_theme_style, light, nova_accent_preset, nova_ui_density, nova_translucent_effects, nova_animation_enabled).accent;
}
static inline COLORREF nova_theme_accent_hot_for(BOOL light) {
    return nova_tokens_for(nova_theme_style, light, nova_accent_preset, nova_ui_density, nova_translucent_effects, nova_animation_enabled).accent_hot;
}
static inline COLORREF nova_theme_border_for(BOOL light) {
    return nova_tokens_for(nova_theme_style, light, nova_accent_preset, nova_ui_density, nova_translucent_effects, nova_animation_enabled).border;
}
static inline COLORREF nova_theme_focus_for(BOOL light) {
    return nova_tokens_for(nova_theme_style, light, nova_accent_preset, nova_ui_density, nova_translucent_effects, nova_animation_enabled).focus;
}
static inline COLORREF nova_theme_gauge_track_for(BOOL light) {
    return nova_tokens_for(nova_theme_style, light, nova_accent_preset, nova_ui_density, nova_translucent_effects, nova_animation_enabled).gauge_track;
}
static inline COLORREF nova_theme_disabled_for(BOOL light) {
    return nova_tokens_for(nova_theme_style, light, nova_accent_preset, nova_ui_density, nova_translucent_effects, nova_animation_enabled).disabled;
}
static inline COLORREF nova_theme_popup_for(BOOL light) {
    return nova_tokens_for(nova_theme_style, light, nova_accent_preset, nova_ui_density, nova_translucent_effects, nova_animation_enabled).popup;
}
static inline COLORREF nova_theme_primary_text_for(BOOL light) {
    return nova_tokens_for(nova_theme_style, light, nova_accent_preset, nova_ui_density, nova_translucent_effects, nova_animation_enabled).primary_text;
}

static inline COLORREF nova_theme_bg(void) { return nova_tokens().bg; }
static inline COLORREF nova_theme_panel(void) { return nova_tokens().panel; }
static inline COLORREF nova_theme_titlebar(void) { return nova_tokens().titlebar; }
static inline COLORREF nova_theme_input(void) { return nova_tokens().input; }
static inline COLORREF nova_theme_text(void) { return nova_tokens().text; }
static inline COLORREF nova_theme_muted(void) { return nova_tokens().muted; }
static inline COLORREF nova_theme_hover(void) { return nova_tokens().hover; }
static inline COLORREF nova_theme_active_row(void) { return nova_tokens().active_row; }
static inline COLORREF nova_theme_button(void) { return nova_tokens().button; }
static inline COLORREF nova_theme_button_disabled(void) { return nova_tokens().button_disabled; }
static inline COLORREF nova_theme_accent(void) { return nova_tokens().accent; }
static inline COLORREF nova_theme_accent_hot(void) { return nova_tokens().accent_hot; }
static inline COLORREF nova_theme_border(void) { return nova_tokens().border; }
static inline COLORREF nova_theme_focus(void) { return nova_tokens().focus; }
static inline COLORREF nova_theme_gauge_track(void) { return nova_tokens().gauge_track; }
static inline COLORREF nova_theme_disabled(void) { return nova_tokens().disabled; }
static inline COLORREF nova_theme_popup(void) { return nova_tokens().popup; }
static inline COLORREF nova_theme_primary_text(void) { return nova_tokens().primary_text; }
static inline COLORREF nova_theme_tab_inactive_text(void) { return nova_tokens().tab_inactive_text; }
static inline COLORREF nova_theme_drag_ghost(void) { return nova_tokens().drag_ghost; }
static inline COLORREF nova_theme_drag_marker(void) { return nova_tokens().drag_marker; }
static inline COLORREF nova_theme_danger_fill(void) { return nova_tokens().danger_fill; }
static inline COLORREF nova_theme_danger_edge(void) { return nova_tokens().danger_edge; }
static inline COLORREF nova_theme_close_hot(void) { return nova_tokens().close_hot; }
static inline COLORREF nova_theme_terminal_bg(void) { return nova_tokens().terminal_bg; }
static inline COLORREF nova_theme_terminal_fg(void) { return nova_tokens().terminal_fg; }
static inline COLORREF nova_theme_pane_header(void) { return nova_tokens().pane_header; }
static inline COLORREF nova_theme_tab_track(void) { return nova_tokens().tab_track; }
static inline COLORREF nova_theme_tab_active_bg(void) { return nova_tokens().tab_active_bg; }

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
    static const COLORREF apple_dark[5] = {
        RGB(10, 132, 255), RGB(48, 209, 88), RGB(255, 159, 10), RGB(191, 90, 242), RGB(100, 210, 255)
    };
    static const COLORREF apple_light[5] = {
        RGB(0, 122, 255), RGB(40, 167, 69), RGB(217, 119, 6), RGB(147, 51, 234), RGB(14, 116, 144)
    };
    static const COLORREF dark_colors[5] = {
        RGB(255, 90, 31), RGB(56, 189, 248), RGB(245, 158, 11), RGB(52, 211, 153), RGB(167, 139, 250)
    };
    static const COLORREF light_colors[5] = {
        RGB(31, 110, 92), RGB(184, 93, 59), RGB(166, 124, 55), RGB(59, 91, 126), RGB(79, 122, 77)
    };
    int idx = (kind >= 0 && kind < 5) ? kind : 4;
    if (nova_theme_style == NOVA_THEME_APPLE) {
        return nova_light_theme ? apple_light[idx] : apple_dark[idx];
    }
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
    typedef void (WINAPI *FlushMenuThemesFn)(void);
    SetPreferredAppModeFn set_mode = (SetPreferredAppModeFn)(void *)GetProcAddress(uxtheme, MAKEINTRESOURCEA(135));
    RefreshImmersiveColorPolicyStateFn refresh_policy = (RefreshImmersiveColorPolicyStateFn)(void *)GetProcAddress(uxtheme, MAKEINTRESOURCEA(104));
    FlushMenuThemesFn flush_menus = (FlushMenuThemesFn)(void *)GetProcAddress(uxtheme, MAKEINTRESOURCEA(136));
    /* 2 = ForceDark, 3 = ForceLight on Win10 1903+ / Win11; no-op on Win7. */
    if (set_mode) set_mode(light ? 3 : 2);
    if (refresh_policy) refresh_policy();
    if (flush_menus) flush_menus();
}

static inline void nova_apply_custom_frame_chrome(HWND hwnd) {
    if (!hwnd || !IsWindow(hwnd)) return;
    /* Do NOT call AllowDarkModeForWindow on custom-WM_NCCALCSIZE frameless-caption windows:
       on Windows 10, uxtheme's dark titlebar hook paints an unclickable phantom native -[]x bar above the client area. */
    HMODULE dwm = GetModuleHandleW(L"dwmapi.dll");
    if (!dwm) dwm = LoadLibraryW(L"dwmapi.dll");
    if (!dwm) return;
    typedef HRESULT (WINAPI *DwmSetWindowAttributeFn)(HWND, DWORD, LPCVOID, DWORD);
    DwmSetWindowAttributeFn set_attr = (DwmSetWindowAttributeFn)(void *)GetProcAddress(dwm, "DwmSetWindowAttribute");
    if (set_attr) {
        COLORREF border = nova_theme_border();
        DWORD corner = 2; /* DWMWCP_ROUND on Win11; ignored on Win10/7 */
        set_attr(hwnd, 33, &corner, sizeof(corner));
        set_attr(hwnd, 34, &border, sizeof(border));
    }
    /* Extend 1px bottom margin so Win10/11 keeps crisp DWM drop shadow around frameless restored windows
       without touching the top 0px non-client edge. */
    typedef struct NovaMargins { int cxLeftWidth, cxRightWidth, cyTopHeight, cyBottomHeight; } NovaMargins;
    typedef HRESULT (WINAPI *DwmExtendFrameFn)(HWND, const NovaMargins *);
    DwmExtendFrameFn extend_frame = (DwmExtendFrameFn)(void *)GetProcAddress(dwm, "DwmExtendFrameIntoClientArea");
    if (extend_frame) {
        NovaMargins m = { 0, 0, 0, 1 };
        extend_frame(hwnd, &m);
    }
}

static inline void nova_apply_window_chrome(HWND hwnd) {
    if (!hwnd || !IsWindow(hwnd)) return;
    HMODULE uxtheme = GetModuleHandleW(L"uxtheme.dll");
    if (!uxtheme) uxtheme = LoadLibraryW(L"uxtheme.dll");
    if (uxtheme) {
        typedef BOOL (WINAPI *AllowDarkModeForWindowFn)(HWND, BOOL);
        AllowDarkModeForWindowFn allow_dark = (AllowDarkModeForWindowFn)(void *)GetProcAddress(uxtheme, MAKEINTRESOURCEA(133));
        if (allow_dark) allow_dark(hwnd, !nova_light_theme);
    }
    HMODULE dwm = GetModuleHandleW(L"dwmapi.dll");
    if (!dwm) dwm = LoadLibraryW(L"dwmapi.dll");
    if (!dwm) return;
    typedef HRESULT (WINAPI *DwmSetWindowAttributeFn)(HWND, DWORD, LPCVOID, DWORD);
    DwmSetWindowAttributeFn set_attr = (DwmSetWindowAttributeFn)(void *)GetProcAddress(dwm, "DwmSetWindowAttribute");
    if (!set_attr) return;
    BOOL dark = !nova_light_theme;
    if (FAILED(set_attr(hwnd, 20, &dark, sizeof(dark)))) {
        set_attr(hwnd, 19, &dark, sizeof(dark));
    }
    COLORREF caption = nova_theme_titlebar();
    COLORREF text = nova_theme_text();
    COLORREF border = nova_theme_border();
    DWORD corner = 2; /* DWMWCP_ROUND on Win11; ignored on Win10/7 */
    set_attr(hwnd, 33, &corner, sizeof(corner));
    set_attr(hwnd, 35, &caption, sizeof(caption));
    set_attr(hwnd, 36, &text, sizeof(text));
    set_attr(hwnd, 34, &border, sizeof(border));
}

#endif
