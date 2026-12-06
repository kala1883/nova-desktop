#ifndef NOVA_DOCK_H
#define NOVA_DOCK_H

#include <windows.h>
#include <shellapi.h>
#include "../core/workspace.h"

#define NOVA_DOCK_LABEL_HOVER 0
#define NOVA_DOCK_LABEL_ALWAYS 1
#define NOVA_DOCK_LABEL_NEVER 2

typedef struct NovaDockConfig {
    BOOL floating;
    BOOL fisheye;
    BOOL edge_fade;
    int icon_size;      /* 28..48 logical px */
    int max_scale_pct;  /* 110..200 percent (default 160) */
    int icon_gap;       /* 4..24 logical px (default 10) */
    int edge_zone;      /* 32..120 logical px (default 64) */
    int scroll_speed;   /* 150..900 logical px/s (default 480) */
    int anim_speed_pct; /* 50..200 percent (default 100) */
    int label_mode;     /* NOVA_DOCK_LABEL_* */
    BOOL anim_enabled;
} NovaDockConfig;

typedef struct NovaDockItem {
    long long id;
    wchar_t name[64];
    wchar_t target[NOVA_PATH_CAP];
    BOOL is_batch;
    BOOL is_running;
} NovaDockItem;

typedef struct NovaDockCallbacks {
    void (*on_launch)(int item_index, void *ctx);
    void (*on_reorder)(int from_index, int insertion_index, void *ctx);
    void (*on_context_menu)(int item_index, POINT screen_pt, void *ctx);
    void (*on_drop_files)(HDROP drop, void *ctx);
    void *ctx;
} NovaDockCallbacks;

typedef struct NovaDockStats {
    int item_count;
    BOOL hovered;
    BOOL overlay_visible;
    BOOL dragging;
    BOOL animating;
    double expand_t;
    double scroll_offset;
    double max_scroll;
    double scroll_velocity;
    int hover_index;
    int focused_index;
    double last_frame_ms;
    double max_frame_ms;
    int frame_count;
} NovaDockStats;

typedef struct NovaDock NovaDock;

NovaDockConfig nova_dock_default_config(void);
NovaDock *nova_dock_create(HWND main_window, const NovaDockCallbacks *callbacks);
void nova_dock_destroy(NovaDock *dock);
HWND nova_dock_hwnd(const NovaDock *dock);
HWND nova_dock_overlay_hwnd(const NovaDock *dock);

void nova_dock_set_bounds(NovaDock *dock, int x, int y, int w, int h, int dpi, HFONT body_font, HFONT small_font);
void nova_dock_set_config(NovaDock *dock, const NovaDockConfig *cfg);
void nova_dock_set_items(NovaDock *dock, const NovaDockItem *items, int count, const wchar_t *empty_hint);
void nova_dock_set_running_mask(NovaDock *dock, const BOOL *running_flags, int count);
void nova_dock_set_paused(NovaDock *dock, BOOL paused_for_menu);
void nova_dock_set_window_active(NovaDock *dock, BOOL active);
void nova_dock_appearance_changed(NovaDock *dock);
void nova_dock_redraw(NovaDock *dock);

/* Deterministic test & inspection helpers (used by tests/core.c for D01-D22 verification). */
void nova_dock_test_hover(NovaDock *dock, int client_x, int client_y);
void nova_dock_test_leave(NovaDock *dock);
void nova_dock_test_step(NovaDock *dock, double dt_sec);
BOOL nova_dock_item_rect(const NovaDock *dock, int index, RECT *client_rc);
double nova_dock_item_scale(const NovaDock *dock, int index);
void nova_dock_get_stats(const NovaDock *dock, NovaDockStats *out);

#endif
