#ifndef NOVA_CLOVER_MENU_H
#define NOVA_CLOVER_MENU_H

#include <windows.h>

enum NovaCloverKind {
    CLOVER_ITEM = 0,
    CLOVER_HEADER = 1,
    CLOVER_SEPARATOR = 2,
    CLOVER_SUBMENU = 3
};

enum NovaCloverIcon {
    CLOVER_ICON_NONE = 0,
    CLOVER_ICON_WORKSPACE,
    CLOVER_ICON_CODE,
    CLOVER_ICON_PALETTE,
    CLOVER_ICON_TARGET,
    CLOVER_ICON_ADD_FILE,
    CLOVER_ICON_ADD_FOLDER,
    CLOVER_ICON_SEARCH,
    CLOVER_ICON_LAYOUT,
    CLOVER_ICON_SERVER,
    CLOVER_ICON_STAR,
    CLOVER_ICON_TOOLS,
    CLOVER_ICON_SETTINGS,
    CLOVER_ICON_VIEW,
    CLOVER_ICON_BATCH,
    CLOVER_ICON_SYNC,
    CLOVER_ICON_HELP,
    CLOVER_ICON_PLUS,
    CLOVER_ICON_EDIT,
    CLOVER_ICON_TRASH,
    CLOVER_ICON_ARROW_L,
    CLOVER_ICON_ARROW_R
};

typedef struct NovaCloverEntry NovaCloverEntry;
struct NovaCloverEntry {
    int kind;
    int icon;
    UINT command_id;
    const wchar_t *label;
    const wchar_t *shortcut;
    const wchar_t *badge;
    BOOL checked;
    BOOL disabled;
    const NovaCloverEntry *children;
    int child_count;
};

typedef struct NovaCloverMenu NovaCloverMenu;

typedef void (*NovaCloverCommandFn)(UINT command_id, void *ctx);
typedef void (*NovaCloverCloseFn)(void *ctx);

NovaCloverMenu *nova_clover_menu_create(HWND owner, NovaCloverCommandFn on_command, NovaCloverCloseFn on_close, void *ctx);
void nova_clover_menu_destroy(NovaCloverMenu *menu);

BOOL nova_clover_menu_open(NovaCloverMenu *menu, RECT anchor_screen, int dpi, HFONT body_font, HFONT small_font,
                           const NovaCloverEntry *entries, int count);
void nova_clover_menu_close(NovaCloverMenu *menu);
BOOL nova_clover_menu_is_open(const NovaCloverMenu *menu);
BOOL nova_clover_menu_was_just_closed(const NovaCloverMenu *menu);
HWND nova_clover_menu_hwnd(const NovaCloverMenu *menu);
HWND nova_clover_menu_sub_hwnd(const NovaCloverMenu *menu);
void nova_clover_menu_test_hover(NovaCloverMenu *menu, int index);

#endif
