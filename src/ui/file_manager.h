#ifndef NOVA_FILE_MANAGER_H
#define NOVA_FILE_MANAGER_H
#include <windows.h>
BOOL file_manager_migrate_settings(const wchar_t *legacy_directory);
/* Uses the caller's STA/OLE apartment. No secondary process or Q-Dir dependency. */
HWND file_manager_open(HWND owner, const wchar_t *settings_directory);
void file_manager_hide(void);
void file_manager_update_visibility(void);
BOOL file_manager_message(MSG *message);
BOOL file_manager_ctrl_wheel(POINT screen_pt,int delta);
void file_manager_appearance_changed(void);
void file_manager_set_chrome(int toolbar_left_inset, int panes_top_offset);
void file_manager_set_top_toolbar_visible(BOOL visible);
void file_manager_set_workspace_label(const wchar_t *name);
int file_manager_get_layout(void);
void file_manager_set_layout(int layout);
const wchar_t *file_manager_layout_name(int layout);
int file_manager_favorite_count(void);
const wchar_t *file_manager_favorite_at(int index);
BOOL file_manager_current_is_favorite(void);
BOOL file_manager_navigation_tree_visible(void);
int file_manager_current_view_mode(void);
void file_manager_run_action(int action_id, int param);
void file_manager_set_status(const wchar_t *text);
void file_manager_close(void);
#endif
