#define _WIN32_WINNT 0x0601
#define WINVER 0x0601
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <windowsx.h>
#include <commctrl.h>
#include <winioctl.h>
#include <commdlg.h>
#include <shellapi.h>
#include <shlobj.h>
#include <tlhelp32.h>
#include <uxtheme.h>
#include <dwmapi.h>
#include <stdio.h>
#include <stdlib.h>
#include <wchar.h>
#include <math.h>
#include "core/workspace.h"
#include "core/launch_queue.h"
#include "platform/shell_icons.h"
#include "ui/overlay_gfx.h"
#include "ui/popup_menu.h"
#include "ui/themed_ui.h"
#include "ui/dock.h"
#include "ui/clover_menu.h"
#include "ui/file_manager.h"
#include "ui/batch_tasks.h"
#include "ui/sync_manager.h"
#include "platform/storage.h"
#include "platform/app_log.h"
#include "i18n.h"
#include "theme.h"

#define APP_NAME L"NOVA Desktop"
#define APP_CLASS L"NovaDesktopWindowV3"
#define IDI_NOVA 101
#define WM_TRAY (WM_APP+1)
#define WM_RESTORE_NOVA (WM_APP+2)
#define ID_SPACES 101
#define ID_APPS 102
#define ID_ADD 103
#define ID_PIN 104
#define ID_STARTUP 105
#define ID_NEW 106
#define ID_RENAME 107
#define ID_DELETE 108
#define ID_SEARCH 109
#define ID_NAME 110
#define ID_FOLDER 111
#define ID_REMOVE 112
#define ID_OPEN 113
#define ID_QUIT 114
#define ID_HOTKEY 115
#define ID_SETTINGS 116
#define ID_MINIMIZE 117
#define ID_MAXIMIZE 118
#define ID_CLOSE 119
#define ID_FILES 120
#define ID_DESKTOP 121
#define ID_LAUNCH_ALL 122
#define ID_LANGUAGE_ZH 123
#define ID_LANGUAGE_EN 124
#define ID_BATCH_TASKS 125
#define ID_SIDEBAR 126
#define ID_SYNC_MANAGER 127
#define ID_SYSTEM_DASHBOARD 128
#define ID_MONITOR_SETTINGS 129
#define ID_PROPERTIES 130
#define ID_THEME_DARK 131
#define ID_THEME_LIGHT 132
#define ID_APPEARANCE_SETTINGS 133
#define ID_CLOVER_MENU 134
#define ID_OPEN_SEARCH 135
#define ID_EDIT_APP 136
#define ID_THEME_APPLE_LIGHT 137
#define ID_THEME_APPLE_DARK 138
#define ID_THEME_APPLE_SYSTEM 139
#define ID_ADD_TO_SPACE_BASE 140
#define ID_SWITCH_SPACE_BASE 160
#define ID_WS_MOVE_LEFT 170
#define ID_WS_MOVE_RIGHT 171
#define ID_WS_MOVE_FIRST 172
#define ID_WS_MOVE_LAST 173
#define ID_FM_LAYOUT_BASE 180
#define ID_FM_SERVERS 195
#define ID_FM_HELP 196
#define ID_FM_COMMANDS 197
#define ID_FM_FAV_TOGGLE 198
#define ID_FM_TREE 199
#define ID_FM_PLACE_BASE 200
#define ID_FM_VIEW_BASE 210
#define ID_FM_FAV_BASE 220

#define STATS_TIMER 1
#define MONITOR_DRAG_TIMER 7702
#define MONITOR_HOLD_MS 350
#define START_PIN_TIMER 2
#define START_DESKTOP_TIMER 4
#define WHEEL_SAVE_TIMER 5

static Workspace spaces[MAX_WORKSPACES];
static int space_count=4, active_space, dpi=96;
static HWND main_window, search_edit;
static HWND launch_button, clover_button, pin_button, desktop_button, settings_button, tooltip, hover_button;
static HWND minimize_button, maximize_button, close_button, system_dashboard;
static HWND files_view;
static NovaDock *app_dock;
static NovaDockConfig dock_cfg;
static int dock_item_map[MAX_APPS];
static NovaCloverMenu *clover_menu;
static BOOL files_page;
static BOOL storage_failed;
static HFONT body_font, small_font, title_font, metric_font;
static HBRUSH background, panel_brush, input_brush;
static NOTIFYICONDATAW tray;
static UINT taskbar_message;
static BOOL pinned, prefer_pin, desktop_mode, prefer_desktop, sidebar_collapsed, startup_enabled, test_mode, bulk_launch_running, window_focused=TRUE, settings_menu_open;
BOOL nova_english=FALSE;
NOVA_DEFINE_THEME_GLOBALS();
static int workspace_wheel_delta;
static BOOL workspace_size_dirty;
static int test_launch_count;
static unsigned paint_generation;
static RECT floating_rect;
static BOOL floating_was_zoomed;
static LONG_PTR floating_style, floating_exstyle;
static wchar_t config_path[MAX_PATH], notice[256]=L"拖入项目添加 · 点击启动 · Ctrl+K 搜索";
static wchar_t configuration_directory[MAX_PATH];
static wchar_t isolated_dir_arg[MAX_PATH];
static ULONGLONG prev_idle, prev_kernel, prev_user;
static int system_cpu=-1, memory_load=-1;
static BOOL stats_baseline;
static wchar_t dashboard_description[1536];
static int space_rows[MAX_WORKSPACES];
static long long space_order[MAX_WORKSPACES];
static BOOL search_expanded=FALSE;
static int monitor_drag_from=-1,monitor_drag_to=-1;
static BOOL monitor_dragging,monitor_drag_cancelled;
static POINT monitor_drag_point;
static HINSTANCE (WINAPI *task_manager_execute)(HWND,LPCWSTR,LPCWSTR,LPCWSTR,LPCWSTR,INT)=ShellExecuteW;
#define BG nova_theme_bg()
#define PANEL nova_theme_panel()
#undef TEXT
#define TEXT nova_theme_text()
#define MUTED nova_theme_muted()

#include "ui/monitor.inc"

static int px(int x) { return MulDiv(x,dpi,96); }
static int caption_height(void){return px(nova_tokens().titlebar_h);}
static void refresh_apps(void);
static void layout_controls(void);
static BOOL save_config(void);
static BOOL set_pinned(BOOL value);
static BOOL set_desktop_mode(BOOL value);
static void set_sidebar_collapsed(BOOL value);
static void refresh_spaces(void);
static void launch_workspace(void);
static void error_message(const wchar_t *message);
static void edit_name(void);
static void delete_space(void);
static void new_space(void);
static void apply_language(BOOL english);
static void apply_theme_settings(int style,int color_mode,int accent,int density,BOOL translucent,BOOL anim);
static void apply_theme(BOOL light);
static void update_dashboard_description(void);
static BOOL workspace_reorder(int from,int to);
static void handle_drop_to(HDROP drop,int target_space);
static int first_launcher_space(void){
    for(int row=0;row<space_count;row++)if(space_rows[row]>0)return space_rows[row];
    return space_count>1?1:0;
}
static int action_bar_height(void){
    if(sidebar_collapsed)return px(44);
    int base=px(nova_tokens().actionbar_h);
    int min_need=px(dock_cfg.icon_size+(dock_cfg.label_mode==NOVA_DOCK_LABEL_ALWAYS?30:16));
    return base>min_need?base:min_need;
}
static void open_file_manager(void){
    wchar_t directory[MAX_PATH];lstrcpynW(directory,config_path,MAX_PATH);
    wchar_t *slash=wcsrchr(directory,L'\\');if(slash)*slash=0;
    if(configuration_directory[0])lstrcpyW(directory,configuration_directory);
    files_view=file_manager_open(main_window,directory);
    if(!files_view){error_message(nova_text(L"无法打开文件管理页面。",L"Unable to open the file manager."));return;}
    files_page=TRUE;
    file_manager_set_top_toolbar_visible(FALSE);
    if(active_space>=0&&active_space<space_count)file_manager_set_workspace_label(spaces[active_space].name);
    SetWindowPos(files_view,HWND_BOTTOM,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE);
    layout_controls();
    file_manager_set_status(notice);
    SetFocus(files_view);
}
static void set_notice(const wchar_t *text) {
    lstrcpynW(notice,text,256);
    if(IsWindow(files_view))file_manager_set_status(notice);
}
static void error_message(const wchar_t *message) { if(test_mode){fwprintf(stderr,L"NOVA error: %ls\n",message);return;} nova_message_box(main_window,message,APP_NAME,MB_OK|MB_ICONWARNING); }

static void defaults(void) {
    ZeroMemory(spaces,sizeof(spaces)); space_count=4; active_space=0;
    const wchar_t *names[]={L"目录",L"开发",L"创作",L"专注"};
    for(int i=0;i<4;i++){lstrcpyW(spaces[i].name,names[i]);spaces[i].items_loaded=1;}
    spaces[1].app_count=1; lstrcpyW(spaces[1].apps[0].name,L"PowerShell"); lstrcpyW(spaces[1].apps[0].target,L"powershell.exe");
    dock_cfg=nova_dock_default_config();
}

static BOOL legacy_placeholder(const wchar_t *value,int number) {
    const wchar_t *p=value;int marks=0;
    while(*p==L'?'){marks++;p++;}
    while(*p==L' ')p++;
    if(!marks)return FALSE;
    if(!*p)return TRUE;
    wchar_t *end=NULL;long parsed=wcstol(p,&end,10);
    while(end&&*end==L' ')end++;
    return parsed==number&&end&&!*end;
}
static BOOL repair_workspace_name(int index){
    if(index==0){if(!lstrcmpW(spaces[0].name,L"目录"))return FALSE;lstrcpyW(spaces[0].name,L"目录");return TRUE;}
    if(index<0||index>=space_count||!legacy_placeholder(spaces[index].name,index+1))return FALSE;
    const wchar_t *names[]={L"目录",L"开发",L"创作",L"专注"};
    if(index<4)lstrcpyW(spaces[index].name,names[index]);else swprintf(spaces[index].name,40,L"工作区 %d",index+1);
    return TRUE;
}
static BOOL repair_item_name(AppItem *item){
    if(!item||!legacy_placeholder(item->name,0))return FALSE;
    const wchar_t *targets[]={L"explorer.exe",L"https://www.bing.com",L"ms-settings:",L"notepad.exe",L"wt.exe",L"powershell.exe",L".",L"mspaint.exe",L"ms-photos:",L"ms-clock:"};
    const wchar_t *names[]={L"文件管理",L"浏览器",L"系统设置",L"记事本",L"终端",L"PowerShell",L"项目目录",L"画图",L"照片",L"时钟"};
    for(unsigned i=0;i<sizeof(targets)/sizeof(targets[0]);i++)if(lstrcmpiW(item->target,targets[i])==0){lstrcpyW(item->name,names[i]);return TRUE;}
    const wchar_t *base=wcsrchr(item->target,L'\\');lstrcpynW(item->name,base?base+1:item->target,64);return TRUE;
}
static BOOL repair_loaded_names(void){
    BOOL repaired=FALSE;
    for(int i=0;i<space_count;i++){
        repaired=repair_workspace_name(i)||repaired;
        if(spaces[i].items_loaded)for(int j=0;j<spaces[i].app_count;j++)repaired=repair_item_name(&spaces[i].apps[j])||repaired;
    }
    return repaired;
}

static BOOL ensure_storage(void){
    wchar_t directory[MAX_PATH];lstrcpynW(directory,config_path,MAX_PATH);
    wchar_t *slash=wcsrchr(directory,L'\\');if(!slash)return FALSE;*slash=0;
    if(!store_open_from(configuration_directory[0]?configuration_directory:directory,directory)){storage_failed=TRUE;set_notice(store_error());return FALSE;}return TRUE;
}
static BOOL ensure_items(int index){
    if(index<0||index>=space_count)return FALSE;
    if(spaces[index].items_loaded)return TRUE;
    if(!store_load_items(&spaces[index])){storage_failed=TRUE;set_notice(store_error());return FALSE;}return TRUE;
}
static BOOL save_config(void){
    if(storage_failed||!ensure_storage()||!store_begin())return FALSE;
    BOOL ok=store_save_workspaces(spaces,space_count,active_space,prefer_pin);
    if(ok)ok=store_set_int(L"app",L"Nova",L"DesktopMode",prefer_desktop);
    if(ok)ok=store_set_int(L"app",L"Nova",L"Language",nova_english?1:0);
    if(ok)ok=store_set_int(L"app",L"Nova",L"LightTheme",nova_light_theme?1:0);
    if(ok)ok=store_set_int(L"app",L"Nova",L"ThemeStyle",nova_theme_style);
    if(ok)ok=store_set_int(L"app",L"Nova",L"ColorMode",nova_color_mode);
    if(ok)ok=store_set_int(L"app",L"Nova",L"AccentPreset",nova_accent_preset);
    if(ok)ok=store_set_int(L"app",L"Nova",L"UiDensity",nova_ui_density);
    if(ok)ok=store_set_int(L"app",L"Nova",L"TranslucentEffects",nova_translucent_effects?1:0);
    if(ok)ok=store_set_int(L"app",L"Nova",L"AnimationEnabled",nova_animation_enabled?1:0);
    if(ok)ok=store_set_int(L"app",L"Nova",L"DockFloating",dock_cfg.floating?1:0);
    if(ok)ok=store_set_int(L"app",L"Nova",L"DockFisheye",dock_cfg.fisheye?1:0);
    if(ok)ok=store_set_int(L"app",L"Nova",L"DockEdgeFade",dock_cfg.edge_fade?1:0);
    if(ok)ok=store_set_int(L"app",L"Nova",L"DockMaxScale",dock_cfg.max_scale_pct);
    if(ok)ok=store_set_int(L"app",L"Nova",L"DockIconGap",dock_cfg.icon_gap);
    if(ok)ok=store_set_int(L"app",L"Nova",L"DockEdgeZone",dock_cfg.edge_zone);
    if(ok)ok=store_set_int(L"app",L"Nova",L"DockScrollSpeed",dock_cfg.scroll_speed);
    if(ok)ok=store_set_int(L"app",L"Nova",L"DockAnimSpeed",dock_cfg.anim_speed_pct);
    if(ok)ok=store_set_int(L"app",L"Nova",L"DockLabelMode",dock_cfg.label_mode);
    if(ok)ok=store_set(L"app",L"Nova",L"FontFamily",nova_ui_font_name());
    if(ok)ok=store_set_int(L"app",L"Nova",L"FontSize",nova_ui_font_size());
    if(ok)ok=store_set_int(L"app",L"Nova",L"FontMedium",nova_font_medium?1:0);
    if(ok)ok=store_set(L"app",L"Nova",L"TerminalFontFamily",nova_terminal_font_name());
    if(ok)ok=store_set_int(L"app",L"Nova",L"TerminalFontSize",nova_terminal_font_size_value());
    if(ok)ok=store_set_int(L"app",L"Nova",L"WorkspaceIconSize",nova_workspace_icon_size_value());
    if(ok)ok=store_set_int(L"app",L"Nova",L"FilesIconSize",nova_files_icon_size_value());
    if(ok)ok=store_set_int(L"app",L"Nova",L"SidebarCollapsed",sidebar_collapsed?1:0);
    ok=store_end(ok);
    if(!ok){nova_log_write(NOVA_LOG_ERROR,"app","config_save_failed",L"win32=%lu",GetLastError());set_notice(store_error());}
    return ok;
}

static void load_legacy_config(void) {
    defaults();
    if(GetFileAttributesW(config_path)==INVALID_FILE_ATTRIBUTES)return;
    int n=(int)GetPrivateProfileIntW(L"Nova",L"WorkspaceCount",4,config_path);
    if(n<1||n>MAX_WORKSPACES){storage_failed=TRUE;set_notice(nova_text(L"旧配置的工作区数量无效，已停止迁移并保留原文件。",L"The legacy workspace count is invalid. Migration stopped and the original file was preserved."));return;}
    space_count=n;
    active_space=(int)GetPrivateProfileIntW(L"Nova",L"Active",0,config_path);
    if(active_space<0||active_space>=space_count)active_space=0;
    prefer_pin=GetPrivateProfileIntW(L"Nova",L"AlwaysOnTop",0,config_path)!=0;
    for(int s=0;s<space_count;s++){
        wchar_t section[32],key[32],fallback[40]; swprintf(section,32,L"Workspace%d",s);swprintf(fallback,40,L"工作区 %d",s+1);
        GetPrivateProfileStringW(section,L"Name",fallback,spaces[s].name,40,config_path);
        n=(int)GetPrivateProfileIntW(section,L"AppCount",0,config_path);
        if(n<0||n>MAX_APPS){storage_failed=TRUE;set_notice(nova_text(L"旧配置的项目数量超过容量，已停止迁移并保留原文件。",L"The legacy item count exceeds capacity. Migration stopped and the original file was preserved."));return;}
        spaces[s].app_count=n;
        for(int a=0;a<spaces[s].app_count;a++){
            swprintf(key,32,L"App%dName",a);GetPrivateProfileStringW(section,key,L"启动项",spaces[s].apps[a].name,64,config_path);
            swprintf(key,32,L"App%dTarget",a);GetPrivateProfileStringW(section,key,L"",spaces[s].apps[a].target,MAX_PATH,config_path);
        }
    }
    BOOL repaired=repair_loaded_names();
    if(repaired)set_notice(nova_text(L"已在 JSON 迁移中修复旧版默认名称；原 INI 保留。",L"Legacy default names were repaired during JSON migration; the original INI was preserved."));
}

static int clamp_int(int v,int lo,int hi){return v<lo?lo:(v>hi?hi:v);}
static void load_config(void){
    storage_failed=FALSE;defaults();if(!ensure_storage())return;
    nova_english=store_int(L"app",L"Nova",L"Language",0)!=0;
    int stored_light=store_int(L"app",L"Nova",L"LightTheme",0)!=0;
    nova_theme_style=clamp_int(store_int(L"app",L"Nova",L"ThemeStyle",NOVA_THEME_CLASSIC),0,1);
    nova_color_mode=clamp_int(store_int(L"app",L"Nova",L"ColorMode",stored_light?NOVA_COLOR_LIGHT:NOVA_COLOR_DARK),0,2);
    nova_light_theme=nova_resolve_light_theme(nova_color_mode);
    nova_accent_preset=clamp_int(store_int(L"app",L"Nova",L"AccentPreset",NOVA_ACCENT_DEFAULT),0,6);
    nova_ui_density=clamp_int(store_int(L"app",L"Nova",L"UiDensity",NOVA_DENSITY_STANDARD),0,2);
    nova_translucent_effects=store_int(L"app",L"Nova",L"TranslucentEffects",1)!=0;
    nova_animation_enabled=store_int(L"app",L"Nova",L"AnimationEnabled",1)!=0;

    dock_cfg=nova_dock_default_config();
    dock_cfg.floating=store_int(L"app",L"Nova",L"DockFloating",1)!=0;
    dock_cfg.fisheye=store_int(L"app",L"Nova",L"DockFisheye",1)!=0;
    dock_cfg.edge_fade=store_int(L"app",L"Nova",L"DockEdgeFade",1)!=0;
    dock_cfg.max_scale_pct=clamp_int(store_int(L"app",L"Nova",L"DockMaxScale",160),110,200);
    dock_cfg.icon_gap=clamp_int(store_int(L"app",L"Nova",L"DockIconGap",10),4,24);
    dock_cfg.edge_zone=clamp_int(store_int(L"app",L"Nova",L"DockEdgeZone",64),32,120);
    dock_cfg.scroll_speed=clamp_int(store_int(L"app",L"Nova",L"DockScrollSpeed",480),150,900);
    dock_cfg.anim_speed_pct=clamp_int(store_int(L"app",L"Nova",L"DockAnimSpeed",100),50,200);
    dock_cfg.label_mode=clamp_int(store_int(L"app",L"Nova",L"DockLabelMode",NOVA_DOCK_LABEL_HOVER),0,2);
    dock_cfg.anim_enabled=nova_animation_enabled;

    store_get(L"app",L"Nova",L"FontFamily",NOVA_FONT_FAMILY_DEFAULT,nova_font_family,32);
    if(!nova_font_family[0])lstrcpyW(nova_font_family,NOVA_FONT_FAMILY_DEFAULT);
    nova_font_size=store_int(L"app",L"Nova",L"FontSize",NOVA_UI_FONT_DEFAULT);
    if(nova_font_size<NOVA_UI_FONT_MIN||nova_font_size>NOVA_UI_FONT_MAX)nova_font_size=NOVA_UI_FONT_DEFAULT;
    nova_font_medium=store_int(L"app",L"Nova",L"FontMedium",0)!=0;
    store_get(L"app",L"Nova",L"TerminalFontFamily",NOVA_TERM_FONT_FAMILY_DEFAULT,nova_terminal_font_family,32);
    if(!nova_terminal_font_family[0])lstrcpyW(nova_terminal_font_family,NOVA_TERM_FONT_FAMILY_DEFAULT);
    nova_terminal_font_size=store_int(L"app",L"Nova",L"TerminalFontSize",NOVA_TERM_FONT_DEFAULT);
    if(nova_terminal_font_size<NOVA_TERM_FONT_MIN||nova_terminal_font_size>NOVA_TERM_FONT_MAX)nova_terminal_font_size=NOVA_TERM_FONT_DEFAULT;
    nova_workspace_icon_size=store_int(L"app",L"Nova",L"WorkspaceIconSize",NOVA_WORKSPACE_ICON_DEFAULT);
    if(nova_workspace_icon_size<NOVA_WORKSPACE_ICON_MIN||nova_workspace_icon_size>NOVA_WORKSPACE_ICON_MAX)nova_workspace_icon_size=NOVA_WORKSPACE_ICON_DEFAULT;
    dock_cfg.icon_size=clamp_int(nova_workspace_icon_size,28,48);
    nova_files_icon_size=store_int(L"app",L"Nova",L"FilesIconSize",NOVA_FILES_ICON_DEFAULT);
    if(nova_files_icon_size<NOVA_FILES_ICON_MIN||nova_files_icon_size>NOVA_FILES_ICON_MAX)nova_files_icon_size=NOVA_FILES_ICON_DEFAULT;
    lstrcpynW(notice,nova_text(L"拖入项目添加 · 点击启动 · Ctrl+K 搜索",L"Drop items to add · Click to launch · Ctrl+K to search"),256);
    int count=store_load_workspaces(spaces);
    if(count<0){storage_failed=TRUE;set_notice(store_error());return;}
    if(count==0){
        load_legacy_config();
        if(storage_failed)return;
        for(int i=0;i<space_count;i++)spaces[i].items_loaded=1;
        if(!save_config()){storage_failed=TRUE;return;}
        if(!store_backup())set_notice(nova_text(L"JSON 配置已保存，但备份失败；原 INI 仍然保留。",L"JSON configuration was saved, but backup failed; the original INI is still preserved."));
        count=store_load_workspaces(spaces);
    }
    if(count<1){storage_failed=TRUE;return;}
    space_count=count;active_space=store_int(L"app",L"Nova",L"Active",0);
    if(active_space<0||active_space>=space_count)active_space=0;
    prefer_pin=store_int(L"app",L"Nova",L"AlwaysOnTop",0)!=0;
    prefer_desktop=store_int(L"app",L"Nova",L"DesktopMode",0)!=0;
    sidebar_collapsed=store_int(L"app",L"Nova",L"SidebarCollapsed",0)!=0;
    if(prefer_desktop)prefer_pin=FALSE;
    monitor_load();
    wchar_t ordering[256],*cursor,*end;
    store_get(L"app",L"Nova",L"WorkspaceDisplayOrder",L"",ordering,256);cursor=ordering;ZeroMemory(space_order,sizeof(space_order));
    for(int i=0;i<MAX_WORKSPACES&&*cursor;i++){long long id=wcstoll(cursor,&end,10);if(end==cursor||id<=0||(*end&&*end!=L','))break;space_order[i]=id;cursor=*end?end+1:end;}
    if(!ensure_items(active_space))return;
    if(repair_loaded_names()){
        save_config();
        set_notice(nova_text(L"已修复旧版留下的乱码默认名称。",L"Corrupted legacy default names were repaired."));
    }
}

static BOOL startup_command(wchar_t *command,size_t count) {
    wchar_t exe[MAX_PATH]; DWORD n=GetModuleFileNameW(NULL,exe,MAX_PATH);
    if(!n||n>=MAX_PATH)return FALSE;
    return swprintf(command,count,L"\"%ls\" --startup",exe)>0;
}
static BOOL read_startup(void) {
    HKEY key; wchar_t stored[MAX_PATH+40],expected[MAX_PATH+40]; DWORD bytes=sizeof(stored),type=0;
    if(!startup_command(expected,MAX_PATH+40))return FALSE;
    if(RegOpenKeyExW(HKEY_CURRENT_USER,L"Software\\Microsoft\\Windows\\CurrentVersion\\Run",0,KEY_QUERY_VALUE,&key)!=ERROR_SUCCESS)return FALSE;
    LONG result=RegQueryValueExW(key,L"NOVA Desktop",NULL,&type,(BYTE*)stored,&bytes);RegCloseKey(key);
    stored[MAX_PATH+39]=0;
    return result==ERROR_SUCCESS&&type==REG_SZ&&lstrcmpiW(stored,expected)==0;
}
static void toggle_startup(void) {
    NovaLogSpan span=nova_log_begin("app","startup_setting",0);
    HKEY key; wchar_t command[MAX_PATH+40];
    if(!startup_command(command,MAX_PATH+40)){nova_log_end(span,FALSE,ERROR_INSUFFICIENT_BUFFER);return;}
    LONG result=RegCreateKeyExW(HKEY_CURRENT_USER,L"Software\\Microsoft\\Windows\\CurrentVersion\\Run",0,NULL,0,KEY_SET_VALUE,NULL,&key,NULL);
    if(result==ERROR_SUCCESS){
        result=startup_enabled?RegDeleteValueW(key,L"NOVA Desktop"):RegSetValueExW(key,L"NOVA Desktop",0,REG_SZ,(BYTE*)command,(DWORD)((wcslen(command)+1)*sizeof(wchar_t)));
        RegCloseKey(key);
    }
    if(result!=ERROR_SUCCESS&&result!=ERROR_FILE_NOT_FOUND){nova_log_end(span,FALSE,(DWORD)result);error_message(nova_text(L"无法更新开机启动设置。请检查当前用户的注册表访问权限。",L"Unable to update startup settings. Check access to the current user's registry."));return;}
    startup_enabled=read_startup();
    nova_log_write(NOVA_LOG_INFO,"app","startup_setting_result",L"op=%ld enabled=%d registry=%ld",span.id,startup_enabled,result);nova_log_end(span,TRUE,0);
    set_notice(startup_enabled?nova_text(L"已开启：下次登录 Windows 时启动 NOVA，并恢复固定状态。",L"Startup enabled: NOVA will open at the next Windows sign-in and restore its window mode."):nova_text(L"已关闭开机启动。你仍可手动打开 NOVA。",L"Startup disabled. You can still open NOVA manually."));
}

static void redraw_surface(void){
    layout_controls();
    RedrawWindow(main_window,NULL,NULL,RDW_INVALIDATE|RDW_ERASE|RDW_FRAME|RDW_ALLCHILDREN|RDW_UPDATENOW);
}
static BOOL set_desktop_mode_impl(BOOL value){
    if(value==desktop_mode)return TRUE;
    if(value){
        if(pinned&&!set_pinned(FALSE))return FALSE;
        GetWindowRect(main_window,&floating_rect);floating_was_zoomed=IsZoomed(main_window);
        if(IsZoomed(main_window))ShowWindow(main_window,SW_RESTORE);
        floating_style=GetWindowLongPtrW(main_window,GWL_STYLE);floating_exstyle=GetWindowLongPtrW(main_window,GWL_EXSTYLE);
        LONG_PTR style=floating_style&~(WS_MAXIMIZE|WS_MINIMIZE);
        LONG_PTR exstyle=(floating_exstyle&~(WS_EX_TOPMOST|WS_EX_APPWINDOW))|WS_EX_TOOLWINDOW;
        SetWindowLongPtrW(main_window,GWL_STYLE,style);SetWindowLongPtrW(main_window,GWL_EXSTYLE,exstyle);
        RECT area;if(!SystemParametersInfoW(SPI_GETWORKAREA,0,&area,0))SetRect(&area,0,0,GetSystemMetrics(SM_CXSCREEN),GetSystemMetrics(SM_CYSCREEN));
        int margin=px(32),width=px(900),height=px(640);
        if(width>area.right-area.left-margin*2)width=area.right-area.left-margin*2;
        if(height>area.bottom-area.top-px(80))height=area.bottom-area.top-px(80);
        int x=area.right-width-margin,y=area.top+px(44);if(x<area.left)x=area.left;if(y+height>area.bottom)y=area.top+(area.bottom-area.top-height)/2;
        desktop_mode=TRUE;prefer_desktop=TRUE;unsigned before_paint=paint_generation;
        BOOL placed=SetWindowPos(main_window,HWND_BOTTOM,x,y,width,height,SWP_FRAMECHANGED|SWP_SHOWWINDOW|SWP_NOACTIVATE);
        redraw_surface();
        if(!placed||!IsWindowVisible(main_window)||paint_generation==before_paint){
            desktop_mode=FALSE;prefer_desktop=FALSE;SetWindowLongPtrW(main_window,GWL_STYLE,floating_style);SetWindowLongPtrW(main_window,GWL_EXSTYLE,floating_exstyle);
            SetWindowPos(main_window,HWND_NOTOPMOST,floating_rect.left,floating_rect.top,floating_rect.right-floating_rect.left,floating_rect.bottom-floating_rect.top,SWP_FRAMECHANGED|SWP_SHOWWINDOW);
            if(floating_was_zoomed)ShowWindow(main_window,SW_MAXIMIZE);
            redraw_surface();
            error_message(nova_text(L"桌面围栏没有正常绘制，NOVA 已恢复为普通窗口。",L"Desktop fence mode did not render correctly. NOVA has returned to a normal window."));return FALSE;
        }
        SetWindowTextW(desktop_button,nova_text(L"退出桌面围栏",L"Leave desktop fence"));InvalidateRect(desktop_button,NULL,TRUE);save_config();
        set_notice(nova_text(L"已放到桌面围栏，普通应用窗口会显示在 NOVA 上方。",L"NOVA is now on the desktop; normal app windows will appear above it."));return TRUE;
    }
    desktop_mode=FALSE;prefer_desktop=FALSE;
    SetWindowLongPtrW(main_window,GWL_STYLE,floating_style);SetWindowLongPtrW(main_window,GWL_EXSTYLE,floating_exstyle&~WS_EX_TOPMOST);
    SetWindowPos(main_window,HWND_NOTOPMOST,floating_rect.left,floating_rect.top,floating_rect.right-floating_rect.left,floating_rect.bottom-floating_rect.top,SWP_FRAMECHANGED|SWP_SHOWWINDOW);
    if(floating_was_zoomed)ShowWindow(main_window,SW_MAXIMIZE);
    redraw_surface();SetWindowTextW(desktop_button,nova_text(L"放到桌面",L"Place on desktop"));InvalidateRect(desktop_button,NULL,TRUE);save_config();
    set_notice(nova_text(L"已恢复为普通窗口。",L"Restored as a normal window."));return TRUE;
}
static BOOL set_pinned_impl(BOOL value) {
    if(value&&desktop_mode&&!set_desktop_mode(FALSE))return FALSE;
    if(value==pinned)return TRUE;
    LONG_PTR exstyle=GetWindowLongPtrW(main_window,GWL_EXSTYLE);
    SetWindowLongPtrW(main_window,GWL_EXSTYLE,value?(exstyle|WS_EX_TOPMOST):(exstyle&~WS_EX_TOPMOST));
    if(!SetWindowPos(main_window,value?HWND_TOPMOST:HWND_NOTOPMOST,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE|SWP_FRAMECHANGED)){
        SetWindowLongPtrW(main_window,GWL_EXSTYLE,exstyle);
        error_message(nova_text(L"无法改变窗口置顶状态，请重试。",L"Unable to change the always-on-top state. Try again."));return FALSE;
    }
    pinned=value;prefer_pin=value;save_config();SetWindowTextW(pin_button,pinned?nova_text(L"取消置顶 (F11)",L"Unpin (F11)"):nova_text(L"窗口置顶 (F11)",L"Always on top (F11)"));
    InvalidateRect(pin_button,NULL,TRUE);
    set_notice(pinned?nova_text(L"已置顶。窗口仍可拖动和缩放；再次点击图钉取消。",L"Always on top is enabled. The window can still be moved and resized; click the pin again to disable it."):nova_text(L"已取消置顶。",L"Always on top is disabled."));
    return TRUE;
}
static BOOL set_desktop_mode(BOOL value){
    NovaLogSpan span=nova_log_begin("app","desktop_mode",0);BOOL ok=set_desktop_mode_impl(value);
    nova_log_write(ok?NOVA_LOG_INFO:NOVA_LOG_WARN,"app","mode_result",L"op=%ld desired=%d desktop=%d pinned=%d",span.id,value,desktop_mode,pinned);return nova_log_end(span,ok,ok?0:GetLastError());
}
static BOOL set_pinned(BOOL value){
    NovaLogSpan span=nova_log_begin("app","pinned_mode",0);BOOL ok=set_pinned_impl(value);
    nova_log_write(ok?NOVA_LOG_INFO:NOVA_LOG_WARN,"app","mode_result",L"op=%ld desired=%d desktop=%d pinned=%d",span.id,value,desktop_mode,pinned);return nova_log_end(span,ok,ok?0:GetLastError());
}
static void text(HDC dc,const wchar_t *str,RECT rect,HFONT font,COLORREF color,UINT flags) {
    HFONT old=SelectObject(dc,font);SetBkMode(dc,TRANSPARENT);SetTextColor(dc,color);DrawTextW(dc,str,-1,&rect,flags|DT_NOPREFIX);SelectObject(dc,old);
}
static RECT box(int x,int y,int w,int h){RECT r={x,y,x+w,y+h};return r;}
static void paint(HDC dc,RECT client) {
    NovaTokens tok=nova_tokens();
    int ch=caption_height();
    RECT title=box(0,0,client.right,ch);
    if(tok.is_apple){
        nova_draw_vgradient_gdi(dc,title,tok.titlebar,tok.titlebar_bottom);
        HBRUSH sheen=CreateSolidBrush(tok.is_light?RGB(255,255,255):RGB(68,70,78));
        RECT sr=box(0,0,client.right,1);
        if(sheen){FillRect(dc,&sr,sheen);DeleteObject(sheen);}
        HICON app_icon=(HICON)LoadImageW(GetModuleHandleW(NULL),MAKEINTRESOURCEW(IDI_NOVA),IMAGE_ICON,px(16),px(16),LR_SHARED);
        int left_bound=px(14);
        int right_bound=client.right-px(284);
        if(system_dashboard&&IsWindowVisible(system_dashboard)){
            RECT mr;GetWindowRect(system_dashboard,&mr);MapWindowPoints(NULL,main_window,(POINT*)&mr,2);
            if(mr.left<right_bound)right_bound=mr.left-px(8);
        }else if(clover_button){
            RECT sr;GetWindowRect(clover_button,&sr);MapWindowPoints(NULL,main_window,(POINT*)&sr,2);
            if(sr.left<right_bound)right_bound=sr.left-px(8);
        }else if(settings_button){
            RECT sr;GetWindowRect(settings_button,&sr);MapWindowPoints(NULL,main_window,(POINT*)&sr,2);
            if(sr.left<right_bound)right_bound=sr.left-px(8);
        }
        int avail=right_bound-left_bound;
        if(avail>px(36)){
            SIZE tsz={0};
            HFONT tf=title_font?title_font:small_font;
            HFONT old=tf?(HFONT)SelectObject(dc,tf):NULL;
            GetTextExtentPoint32W(dc,APP_NAME,lstrlenW(APP_NAME),&tsz);
            if(old)SelectObject(dc,old);
            int icon_w=app_icon?px(21):0;
            int total_w=min(avail,icon_w+tsz.cx);
            int start_x=(client.right-total_w)/2;
            if(start_x<left_bound||start_x+total_w>right_bound)start_x=left_bound+(avail-total_w)/2;
            if(app_icon)DrawIconEx(dc,start_x,(ch-px(16))/2,app_icon,px(16),px(16),0,NULL,DI_NORMAL);
            text(dc,APP_NAME,box(start_x+icon_w,0,max(1,total_w-icon_w),ch),tf,window_focused?TEXT:tok.muted,DT_LEFT|DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS);
        }
    }else{
        HBRUSH titlebrush=CreateSolidBrush(tok.titlebar);FillRect(dc,&title,titlebrush);DeleteObject(titlebrush);
        HICON app_icon=(HICON)LoadImageW(GetModuleHandleW(NULL),MAKEINTRESOURCEW(IDI_NOVA),IMAGE_ICON,px(16),px(16),LR_SHARED);
        if(app_icon)DrawIconEx(dc,px(12),(ch-px(16))/2,app_icon,px(16),px(16),0,NULL,DI_NORMAL);
        text(dc,APP_NAME,box(px(app_icon?34:12),0,px(130),ch),small_font,TEXT,DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS);
    }
    COLORREF sep_col=tok.is_apple?(tok.is_light?RGB(206,210,218):RGB(24,25,29)):tok.border;
    RECT cap_rule=box(0,ch-1,client.right,1);HBRUSH csep=CreateSolidBrush(sep_col);if(csep){FillRect(dc,&cap_rule,csep);DeleteObject(csep);}
    int saved=SaveDC(dc);IntersectClipRect(dc,0,ch,client.right,client.bottom);
    SetViewportOrgEx(dc,0,ch,NULL);client.bottom-=ch;
    FillRect(dc,&client,background);
    RestoreDC(dc,saved);
}
static void create_fonts(void) {
    HFONT next_body=nova_create_ui_font(dpi,14,FW_NORMAL);
    HFONT next_small=nova_create_ui_font(dpi,12,FW_NORMAL);
    HFONT next_title=nova_create_ui_font(dpi,13,FW_SEMIBOLD);
    HFONT next_metric=CreateFontW(-px(12),0,0,0,nova_ui_font_weight_for(FW_MEDIUM,nova_font_medium),0,0,0,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,FIXED_PITCH|FF_MODERN,L"Consolas");
    if(next_body){if(body_font)DeleteObject(body_font);body_font=next_body;}
    if(next_small){if(small_font)DeleteObject(small_font);small_font=next_small;}
    if(next_title){if(title_font)DeleteObject(title_font);title_font=next_title;}
    if(next_metric){if(metric_font)DeleteObject(metric_font);metric_font=next_metric;}
}
static void apply_fonts_to_window(void){
    if(!main_window)return;
    HWND controls[]={system_dashboard,settings_button,pin_button,desktop_button,minimize_button,maximize_button,close_button,search_edit,launch_button,clover_button};
    for(unsigned i=0;i<sizeof(controls)/sizeof(controls[0]);i++)if(controls[i])SendMessageW(controls[i],WM_SETFONT,(WPARAM)body_font,FALSE);
    if(search_edit)SendMessageW(search_edit,EM_SETMARGINS,EC_LEFTMARGIN|EC_RIGHTMARGIN,MAKELPARAM(px(8),px(8)));
    batch_tasks_appearance_changed();
    sync_manager_appearance_changed();
    layout_controls();
    if(app_dock)nova_dock_appearance_changed(app_dock);
    RedrawWindow(main_window,NULL,NULL,RDW_INVALIDATE|RDW_FRAME|RDW_ALLCHILDREN|RDW_UPDATENOW);
}
static HWND control(const wchar_t *cls,const wchar_t *caption,DWORD style,int id) {
    HWND h=CreateWindowExW(0,cls,caption,WS_CHILD|WS_VISIBLE|WS_CLIPSIBLINGS|WS_TABSTOP|style,0,0,10,10,main_window,(HMENU)(INT_PTR)id,GetModuleHandleW(NULL),NULL);
    SendMessageW(h,WM_SETFONT,(WPARAM)body_font,TRUE);return h;
}
static HWND button(const wchar_t *caption,int id){return control(L"BUTTON",caption,BS_OWNERDRAW,id);}
static void add_tooltip(HWND h,const wchar_t *caption){
    TOOLINFOW t={0};t.cbSize=sizeof(t);t.uFlags=TTF_IDISHWND|TTF_SUBCLASS;t.hwnd=main_window;t.uId=(UINT_PTR)h;t.lpszText=(LPWSTR)caption;
    SendMessageW(tooltip,TTM_ADDTOOLW,0,(LPARAM)&t);
}
static void update_tooltip(HWND h,const wchar_t *caption){
    TOOLINFOW t={0};t.cbSize=sizeof(t);t.uFlags=TTF_IDISHWND;t.hwnd=main_window;t.uId=(UINT_PTR)h;t.lpszText=(LPWSTR)caption;
    SendMessageW(tooltip,TTM_UPDATETIPTEXTW,0,(LPARAM)&t);
}
static void update_clover_tooltip(void){
    if(!clover_button||!tooltip)return;
    const wchar_t *ws_name=(active_space>=0&&active_space<space_count)?spaces[active_space].name:L"";
    wchar_t tip[160];
    swprintf(tip,160,nova_text(L"工作区与功能菜单（当前：%ls）",L"Workspace & tools menu (current: %ls)"),ws_name);
    update_tooltip(clover_button,tip);
    if(IsWindow(files_view))file_manager_set_workspace_label(ws_name);
}
static void apply_language(BOOL english){
    if(nova_english==english&&main_window)return;
    nova_english=english;
    if(!main_window)return;
    SetWindowTextW(settings_button,nova_text(L"设置",L"Settings"));
    SetWindowTextW(pin_button,pinned?nova_text(L"取消置顶 (F11)",L"Unpin (F11)"):nova_text(L"窗口置顶 (F11)",L"Always on top (F11)"));
    SetWindowTextW(desktop_button,desktop_mode?nova_text(L"退出桌面围栏",L"Leave desktop fence"):nova_text(L"放到桌面",L"Place on desktop"));
    SetWindowTextW(minimize_button,nova_text(L"最小化",L"Minimize"));
    SetWindowTextW(maximize_button,IsZoomed(main_window)?nova_text(L"还原",L"Restore"):nova_text(L"最大化",L"Maximize"));
    SetWindowTextW(close_button,nova_text(L"关闭",L"Close"));
    SetWindowTextW(launch_button,nova_text(L"一键启动当前工作区应用",L"Launch all apps in current workspace"));
    SetWindowTextW(clover_button,nova_text(L"工作区与功能菜单",L"Workspace & tools menu"));
    SendMessageW(search_edit,EM_SETCUEBANNER,TRUE,(LPARAM)nova_text(L"搜索应用 Ctrl+K",L"Search apps Ctrl+K"));
    update_tooltip(desktop_button,nova_text(L"桌面围栏 / 恢复普通窗口",L"Desktop fence / restore normal window"));
    update_tooltip(pin_button,nova_text(L"置顶 / 取消置顶 (F11)",L"Always on top / unpin (F11)"));
    update_tooltip(settings_button,nova_text(L"设置（外观、主题、任务、同步与监控）",L"Settings (appearance, theme, tasks, sync, monitor)"));
    update_tooltip(launch_button,nova_text(L"一键启动当前工作区应用",L"Launch all apps in current workspace"));
    update_clover_tooltip();
    update_tooltip(minimize_button,nova_text(L"最小化",L"Minimize"));update_tooltip(maximize_button,nova_text(L"最大化 / 还原",L"Maximize / restore"));update_tooltip(close_button,nova_text(L"关闭",L"Close"));
    update_dashboard_description();
    refresh_spaces();
    refresh_apps();
    batch_tasks_language_changed();
    sync_manager_language_changed();
    file_manager_close();files_view=NULL;
    if(files_page)open_file_manager();
    set_notice(nova_text(L"界面语言已切换为简体中文。",L"Interface language changed to English."));
    save_config();layout_controls();InvalidateRect(main_window,NULL,TRUE);
}
static void apply_theme_settings(int style,int color_mode,int accent,int density,BOOL translucent,BOOL anim){
    nova_theme_style=clamp_int(style,0,1);
    nova_color_mode=clamp_int(color_mode,0,2);
    nova_accent_preset=clamp_int(accent,0,6);
    nova_ui_density=clamp_int(density,0,2);
    nova_translucent_effects=translucent?TRUE:FALSE;
    nova_animation_enabled=anim?TRUE:FALSE;
    nova_light_theme=nova_resolve_light_theme(nova_color_mode);
    dock_cfg.anim_enabled=nova_animation_enabled;
    nova_apply_uxtheme_mode(nova_light_theme);
    if(!main_window)return;
    HBRUSH next_bg=CreateSolidBrush(BG),next_panel=CreateSolidBrush(PANEL),next_input=CreateSolidBrush(nova_theme_input());
    if(next_bg){if(background)DeleteObject(background);background=next_bg;SetClassLongPtrW(main_window,GCLP_HBRBACKGROUND,(LONG_PTR)background);}
    if(next_panel){if(panel_brush)DeleteObject(panel_brush);panel_brush=next_panel;}
    if(next_input){if(input_brush)DeleteObject(input_brush);input_brush=next_input;}
    nova_apply_custom_frame_chrome(main_window);
    if(app_dock)nova_dock_set_config(app_dock,&dock_cfg);
    if(system_dashboard)InvalidateRect(system_dashboard,NULL,FALSE);
    batch_tasks_appearance_changed();
    sync_manager_appearance_changed();
    if(files_page)file_manager_appearance_changed();
    layout_controls();
    if(app_dock)nova_dock_appearance_changed(app_dock);
    set_notice(nova_theme_style==NOVA_THEME_APPLE
        ? nova_text(nova_light_theme?L"已切换为 Apple 风格（浅色）。":L"已切换为 Apple 风格（深色）。",nova_light_theme?L"Switched to Apple Style (Light).":L"Switched to Apple Style (Dark).")
        : nova_text(nova_light_theme?L"已切换为京都和纸（亮色）主题。":L"已切换为黑曜工作站（暗色）主题。",nova_light_theme?L"Switched to Kyoto Paper (Light) theme.":L"Switched to Obsidian (Dark) theme."));
    save_config();
    RedrawWindow(main_window,NULL,NULL,RDW_INVALIDATE|RDW_ALLCHILDREN|RDW_UPDATENOW);
}
static void apply_theme(BOOL light){
    apply_theme_settings(nova_theme_style,light?NOVA_COLOR_LIGHT:NOVA_COLOR_DARK,nova_accent_preset,nova_ui_density,nova_translucent_effects,nova_animation_enabled);
}

/* Uniform 1px linear hardware glyphs for title-bar monitor & detail popup */
static void gauge_symbol(HDC dc,int x,int y,int kind,BOOL compact,COLORREF color){
    (void)compact;
    int unit=px(1);if(unit<1)unit=1;
    HPEN pen=CreatePen(PS_SOLID,unit,color);if(!pen)return;
    HGDIOBJ old=SelectObject(dc,pen),brush=SelectObject(dc,GetStockObject(NULL_BRUSH));
    if(kind==MON_DISK){
        Rectangle(dc,x-5*unit,y-4*unit,x+5*unit,y+4*unit);
        Ellipse(dc,x-2*unit,y-2*unit,x+3*unit,y+3*unit);
    }else if(kind==MON_GPU){
        Rectangle(dc,x-6*unit,y-4*unit,x+6*unit,y+4*unit);
        Ellipse(dc,x-3*unit,y-3*unit,x+3*unit,y+3*unit);
    }else if(kind==MON_NET){
        POINT port[]={{x-5*unit,y-4*unit},{x+5*unit,y-4*unit},{x+5*unit,y+2*unit},
            {x+2*unit,y+2*unit},{x+2*unit,y+4*unit},{x-2*unit,y+4*unit},
            {x-2*unit,y+2*unit},{x-5*unit,y+2*unit},{x-5*unit,y-4*unit}};
        Polyline(dc,port,sizeof(port)/sizeof(port[0]));
        for(int i=-2;i<=2;i+=2){MoveToEx(dc,x+i*unit,y-3*unit,NULL);LineTo(dc,x+i*unit,y-unit);}
    }else if(kind==MON_RAM){
        Rectangle(dc,x-6*unit,y-3*unit,x+6*unit,y+3*unit);
        for(int i=-3;i<=3;i+=3)Rectangle(dc,x+(i-1)*unit,y-unit,x+(i+1)*unit,y+unit);
        for(int i=-4;i<=4;i+=2){MoveToEx(dc,x+i*unit,y+3*unit,NULL);LineTo(dc,x+i*unit,y+5*unit);}
    }else{
        Rectangle(dc,x-3*unit,y-3*unit,x+4*unit,y+4*unit);
        Rectangle(dc,x-unit,y-unit,x+2*unit,y+2*unit);
        for(int i=-2;i<=2;i+=2){
            MoveToEx(dc,x+i*unit,y-5*unit,NULL);LineTo(dc,x+i*unit,y-3*unit);
            MoveToEx(dc,x+i*unit,y+4*unit,NULL);LineTo(dc,x+i*unit,y+6*unit);
            MoveToEx(dc,x-5*unit,y+i*unit,NULL);LineTo(dc,x-3*unit,y+i*unit);
            MoveToEx(dc,x+4*unit,y+i*unit,NULL);LineTo(dc,x+6*unit,y+i*unit);
        }
    }
    SelectObject(dc,brush);SelectObject(dc,old);DeleteObject(pen);
}

static int monitor_item_weight(int kind){
    int mask=monitor.mask[kind];
    if(!mask)return 0;
    int attrs=0;for(int a=0;a<monitor_attrs[kind];a++)if(mask&(1<<a))attrs++;
    if(kind==MON_NET)return attrs>=2?18:13;
    return 10+max(0,attrs-1)*5;
}
static int monitor_preferred_width(void){
    int w=0;
    for(int i=0;i<MON_COUNT;i++){
        int kind=monitor.order[i];
        if(!monitor.mask[kind])continue;
        int attrs=0;for(int a=0;a<monitor_attrs[kind];a++)if(monitor.mask[kind]&(1<<a))attrs++;
        if(kind==MON_NET)w+=px(attrs>=2?112:76);
        else w+=px(62+max(0,attrs-1)*44);
    }
    return w;
}
static BOOL monitor_cell(int index,int width,int height,RECT *cell){
    int count=monitor_count();
    if(index<0||index>=count||width<=0||height<=0)return FALSE;
    int weights[MON_COUNT]={0},total_w=0,k=0;
    for(int i=0;i<MON_COUNT;i++){
        int kind=monitor.order[i];
        if(monitor.mask[kind]){weights[k]=monitor_item_weight(kind);total_w+=weights[k];k++;}
    }
    if(total_w<=0||index>=k)return FALSE;
    int acc=0;for(int i=0;i<index;i++)acc+=weights[i];
    int x0=MulDiv(width,acc,total_w),x1=MulDiv(width,acc+weights[index],total_w);
    *cell=(RECT){x0,0,x1,height};
    return TRUE;
}
static int monitor_hit(HWND hwnd,POINT point,BOOL allow_empty){
    RECT bounds,cell;GetClientRect(hwnd,&bounds);
    if(!PtInRect(&bounds,point))return -1;
    int count=monitor_count();
    for(int i=0;i<count;i++)if(monitor_cell(i,bounds.right,bounds.bottom,&cell)&&PtInRect(&cell,point))return i;
    if(allow_empty&&count)return count-1;
    return -1;
}
#include "ui/monitor_detail.inc"

static BOOL monitor_reorder(int from,int to){
    int positions[MON_COUNT],count=0;
    for(int i=0;i<MON_COUNT;i++)if(monitor.mask[monitor.order[i]])positions[count++]=i;
    if(from<0||from>=count||to<0||to>=count||from==to)return FALSE;
    MonitorConfig previous=monitor;int kind=monitor.order[positions[from]];
    for(int i=from;i!=to;i+=from<to?1:-1)monitor.order[positions[i]]=monitor.order[positions[i+(from<to?1:-1)]];
    monitor.order[positions[to]]=kind;
    NovaLogSpan span=nova_log_begin("monitor","reorder",0);
    BOOL ok=monitor_save();
    if(!ok){monitor=previous;set_notice(store_error());}
    nova_log_end(span,ok,ok?0:GetLastError());update_dashboard_description();return ok;
}
static void monitor_drag_reset(HWND hwnd){
    KillTimer(hwnd,MONITOR_DRAG_TIMER);monitor_drag_from=monitor_drag_to=-1;monitor_dragging=monitor_drag_cancelled=FALSE;
    if(GetCapture()==hwnd)ReleaseCapture();
    InvalidateRect(hwnd,NULL,FALSE);
}
static COLORREF monitor_load_color(int kind,double val,BOOL hovered){
    (void)kind;
    if(val>=90.0)return RGB(220,62,52);
    if(val>=75.0)return RGB(226,144,24);
    return hovered?TEXT:MUTED;
}
static void dashboard_surface(HDC dc,int width,int height,BOOL highlighted,BOOL pressed){
    (void)pressed;
    NovaTokens tok=nova_tokens();
    RECT bounds=box(0,0,width,height);
    if(tok.is_apple){
        nova_draw_vgradient_gdi(dc,bounds,tok.titlebar,tok.titlebar_bottom);
        if(tok.is_light){
            HBRUSH sheen=CreateSolidBrush(RGB(255,255,255));
            RECT sr=box(0,0,width,1);
            if(sheen){FillRect(dc,&sr,sheen);DeleteObject(sheen);}
        }
    }else{
        HBRUSH tb=CreateSolidBrush(tok.titlebar);
        if(tb){FillRect(dc,&bounds,tb);DeleteObject(tb);}
    }
    COLORREF cell_bg=tok.is_apple?tok.titlebar_bottom:tok.titlebar;
    int count=monitor_count();if(!count)return;
    int index=0;
    for(int i=0;i<MON_COUNT;i++){
        int kind=monitor.order[i],mask=monitor.mask[kind];if(!mask)continue;
        RECT cell;int visible_index=index++;
        if(!monitor_cell(visible_index,width,height,&cell))continue;
        int cw=cell.right-cell.left,ch=cell.bottom-cell.top;
        if(monitor_dragging&&visible_index==monitor_drag_from){
            nova_draw_rounded_box(dc,box(cell.left+px(2),px(4),cw-px(4),ch-px(8)),px(6),cell_bg,tok.drag_ghost,tok.border,FALSE);
        }else if(highlighted&&monitor_hover_kind==kind){
            nova_draw_rounded_box(dc,box(cell.left+px(2),px(4),cw-px(4),ch-px(8)),px(6),cell_bg,tok.hover,tok.border,FALSE);
        }
        int saved=SaveDC(dc);IntersectClipRect(dc,cell.left,cell.top,cell.right,cell.bottom);
        int primary=-1;
        for(int a=0;a<monitor_attrs[kind];a++)if(mask&(1<<a)){if(primary<0)primary=a;}
        double pv=(kind==MON_CPU&&primary==0)?system_cpu:(kind==MON_RAM&&primary==0)?memory_load:(primary>=0?monitor_value[kind][primary]:-1);
        COLORREF val_col=monitor_load_color(kind,pv,monitor_hover_kind==kind);
        COLORREF ico_col=(pv>=75.0)?val_col:MUTED;
        int cy=ch/2;
        int icon_cx=cell.left+px(12);
        gauge_symbol(dc,icon_cx,cy,kind,TRUE,ico_col);
        if(kind==MON_NET){
            wchar_t line[64]=L"";
            if((mask&1)&&(mask&2)){
                double dn=monitor_value[MON_NET][0],up=monitor_value[MON_NET][1];
                wchar_t sdn[16],sup[16];
                if(dn<0)lstrcpyW(sdn,L"--");else swprintf(sdn,16,dn>=100.0?L"%3.0f":L"%3.1f",dn);
                if(up<0)lstrcpyW(sup,L"--");else swprintf(sup,16,up>=100.0?L"%3.0f":L"%3.1f",up);
                swprintf(line,64,L"\x2193%ls \x2191%ls",sdn,sup);
            }else if(primary>=0){
                monitor_format(MON_NET,primary,line,64);
                if(!wcscmp(line,nova_text(L"暂无数据",L"N/A")))lstrcpyW(line,L"\x2014");
            }
            RECT tr={cell.left+px(22),0,cell.right-px(4),ch};
            text(dc,line,tr,metric_font?metric_font:small_font,val_col,DT_LEFT|DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS);
        }else{
            wchar_t summary[96]=L"";
            int shown=0;
            for(int a=0;a<monitor_attrs[kind];a++)if(mask&(1<<a)){
                wchar_t v[32];monitor_format(kind,a,v,32);
                if(!wcscmp(v,nova_text(L"暂无数据",L"N/A")))lstrcpyW(v,L"\x2014");
                if(shown>0&&wcslen(summary)+2<96)lstrcatW(summary,L" ");
                if(wcslen(summary)+wcslen(v)<96)lstrcatW(summary,v);
                shown++;
                if(cw<px(96))break;
            }
            RECT tr={cell.left+px(22),0,cell.right-px(3),ch};
            text(dc,summary,tr,metric_font?metric_font:small_font,val_col,DT_LEFT|DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS);
        }
        RestoreDC(dc,saved);
        if(monitor_dragging&&visible_index==monitor_drag_to&&monitor_drag_to!=monitor_drag_from){
            HPEN edge=CreatePen(PS_SOLID,px(2),nova_theme_drag_marker());
            if(edge){
                HGDIOBJ old=SelectObject(dc,edge);HGDIOBJ br=SelectObject(dc,GetStockObject(NULL_BRUSH));
                RECT mark={cell.left+px(2),px(4),cell.right-px(2),ch-px(4)};
                Rectangle(dc,mark.left,mark.top,mark.right,mark.bottom);
                SelectObject(dc,br);SelectObject(dc,old);DeleteObject(edge);
            }
        }
    }
}
static void draw_dashboard(DRAWITEMSTRUCT *d){
    int width=d->rcItem.right-d->rcItem.left,height=d->rcItem.bottom-d->rcItem.top;if(width<=0||height<=0)return;
    BOOL highlighted=hover_button==d->hwndItem||(d->itemState&ODS_FOCUS),pressed=(d->itemState&ODS_SELECTED)!=0;
    HDC buffer=CreateCompatibleDC(d->hDC);HBITMAP bitmap=buffer?CreateCompatibleBitmap(d->hDC,width,height):NULL;
    if(buffer&&bitmap){
        HGDIOBJ old=SelectObject(buffer,bitmap);
        dashboard_surface(buffer,width,height,highlighted,pressed);
        BitBlt(d->hDC,d->rcItem.left,d->rcItem.top,width,height,buffer,0,0,SRCCOPY);
        SelectObject(buffer,old);
    }else dashboard_surface(d->hDC,width,height,highlighted,pressed);
    if(bitmap)DeleteObject(bitmap);
    if(buffer)DeleteDC(buffer);
    if(d->itemState&ODS_FOCUS){RECT focus=d->rcItem;InflateRect(&focus,-px(3),-px(3));DrawFocusRect(d->hDC,&focus);}
}

static void draw_titlebar_backdrop(HDC dc,RECT rc,NovaTokens tok){
    if(tok.is_apple){
        nova_draw_vgradient_gdi(dc,rc,tok.titlebar,tok.titlebar_bottom);
        HBRUSH sheen=CreateSolidBrush(tok.is_light?RGB(255,255,255):RGB(68,70,78));
        RECT sr=box(rc.left,rc.top,rc.right-rc.left,1);
        if(sheen){FillRect(dc,&sr,sheen);DeleteObject(sheen);}
        if(rc.bottom>rc.top+1){
            HBRUSH sep=CreateSolidBrush(tok.is_light?RGB(206,210,218):RGB(24,25,29));
            RECT br=box(rc.left,rc.bottom-1,rc.right-rc.left,1);
            if(sep){FillRect(dc,&br,sep);DeleteObject(sep);}
        }
    }else{
        HBRUSH bg=CreateSolidBrush(tok.titlebar);
        if(bg){FillRect(dc,&rc,bg);DeleteObject(bg);}
    }
}
static void draw_icon(DRAWITEMSTRUCT *d){
    NovaTokens tok=nova_tokens();
    BOOL menu_open=(d->CtlID==ID_CLOVER_MENU)&&nova_clover_menu_is_open(clover_menu);
    BOOL settings_open=(d->CtlID==ID_SETTINGS)&&settings_menu_open;
    BOOL active=(d->CtlID==ID_PIN&&pinned)||(d->CtlID==ID_DESKTOP&&desktop_mode)||menu_open||settings_open;
    BOOL hovered=(hover_button==d->hwndItem||(d->itemState&ODS_SELECTED));
    if(tok.is_apple){
        int w=d->rcItem.right-d->rcItem.left,h=d->rcItem.bottom-d->rcItem.top;
        draw_titlebar_backdrop(d->hDC,d->rcItem,tok);
        NovaSurface surf={0};
        if(w>0&&h>0&&nova_surface_ensure(&surf,w,h)){
            BitBlt(surf.dc,0,0,w,h,d->hDC,d->rcItem.left,d->rcItem.top,SRCCOPY);
            for(int i=0;i<w*h;i++)surf.bits[i]|=0xFF000000u;
            BOOL close_hot=(d->CtlID==ID_CLOSE&&hovered);
            if(active||hovered){
                RECT pill={px(3),px(4),w-px(3),h-px(5)};
                COLORREF pfill=close_hot?RGB(232,69,60):active?tok.accent:(tok.is_light?RGB(224,227,234):RGB(66,68,76));
                nova_argb_round_rect(surf.bits,w,h,pill,(float)px(6),pfill,(active||close_hot)?245:205,tok.border,0);
            }
            BOOL is_win_btn=(d->CtlID==ID_MINIMIZE||d->CtlID==ID_MAXIMIZE||d->CtlID==ID_CLOSE);
            COLORREF ink=(d->itemState&ODS_DISABLED)?tok.disabled:(active||close_hot)?tok.primary_text:(hovered||is_win_btn)?tok.text:tok.muted;
            float cx=w*0.5f,cy=h*0.5f,u=(float)px(1);
            float sw=max(0.68f,u*0.72f);
            if(d->CtlID==ID_MINIMIZE){
                nova_argb_line_aa(surf.bits,w,h,cx-4.8f*u,cy,cx+4.8f*u,cy,sw,ink,240);
            }else if(d->CtlID==ID_CLOSE){
                nova_argb_line_aa(surf.bits,w,h,cx-4.3f*u,cy-4.3f*u,cx+4.3f*u,cy+4.3f*u,sw,ink,245);
                nova_argb_line_aa(surf.bits,w,h,cx+4.3f*u,cy-4.3f*u,cx-4.3f*u,cy+4.3f*u,sw,ink,245);
            }else if(d->CtlID==ID_MAXIMIZE){
                if(IsZoomed(main_window)){
                    RECT back={(LONG)floorf(cx-2.6f*u),(LONG)floorf(cy-4.8f*u),(LONG)ceilf(cx+5.0f*u),(LONG)ceilf(cy+2.8f*u)};
                    RECT front={(LONG)floorf(cx-5.0f*u),(LONG)floorf(cy-2.4f*u),(LONG)ceilf(cx+2.6f*u),(LONG)ceilf(cy+5.2f*u)};
                    nova_argb_round_rect(surf.bits,w,h,back,1.6f*u,ink,0,ink,215);
                    COLORREF bg_c=hovered?(tok.is_light?RGB(224,227,234):RGB(66,68,76)):tok.titlebar_bottom;
                    nova_argb_round_rect(surf.bits,w,h,front,1.6f*u,bg_c,255,ink,240);
                }else{
                    RECT box_r={(LONG)floorf(cx-4.8f*u),(LONG)floorf(cy-4.8f*u),(LONG)ceilf(cx+4.8f*u),(LONG)ceilf(cy+4.8f*u)};
                    nova_argb_round_rect(surf.bits,w,h,box_r,1.8f*u,ink,0,ink,240);
                }
            }else if(d->CtlID==ID_CLOVER_MENU){
                /* Clean macOS 4-leaf menu icon + subtle active-workspace indicator dot */
                float s=4.1f*u,g=1.2f*u,cr=1.5f*u;
                RECT q[4]={
                    {(LONG)floorf(cx-g-s),(LONG)floorf(cy-g-s),(LONG)ceilf(cx-g),(LONG)ceilf(cy-g)},
                    {(LONG)floorf(cx+g),(LONG)floorf(cy-g-s),(LONG)ceilf(cx+g+s),(LONG)ceilf(cy-g)},
                    {(LONG)floorf(cx-g-s),(LONG)floorf(cy+g),(LONG)ceilf(cx-g),(LONG)ceilf(cy+g+s)},
                    {(LONG)floorf(cx+g),(LONG)floorf(cy+g),(LONG)ceilf(cx+g+s),(LONG)ceilf(cy+g+s)}
                };
                for(int k=0;k<4;k++)nova_argb_round_rect(surf.bits,w,h,q[k],cr,ink,menu_open?40:0,ink,235);
                if(active_space>0&&!menu_open){
                    nova_argb_circle(surf.bits,w,h,cx+6.2f*u,cy+5.0f*u,1.8f*u,tok.accent,250);
                }
            }else if(d->CtlID==ID_SETTINGS){
                nova_argb_ring_aa(surf.bits,w,h,cx,cy,3.1f*u,sw,ink,240);
                nova_argb_ring_aa(surf.bits,w,h,cx,cy,5.4f*u,sw*0.85f,ink,240);
                for(int k=0;k<8;k++){
                    float ang=(float)k*0.78539816f;
                    nova_argb_line_aa(surf.bits,w,h,cx+cosf(ang)*5.5f*u,cy+sinf(ang)*5.5f*u,
                                      cx+cosf(ang)*7.1f*u,cy+sinf(ang)*7.1f*u,sw*0.9f,ink,240);
                }
            }else if(d->CtlID==ID_DESKTOP){
                RECT r1={(LONG)floorf(cx-6.2f*u),(LONG)floorf(cy-5.2f*u),(LONG)ceilf(cx+6.2f*u),(LONG)ceilf(cy+5.2f*u)};
                nova_argb_round_rect(surf.bits,w,h,r1,2.2f*u,ink,0,ink,235);
                nova_argb_line_aa(surf.bits,w,h,cx,cy-4.6f*u,cx,cy+4.6f*u,sw*0.72f,ink,225);
                nova_argb_line_aa(surf.bits,w,h,cx-5.6f*u,cy,cx+5.6f*u,cy,sw*0.72f,ink,225);
            }else{
                nova_argb_line_aa(surf.bits,w,h,cx-3.2f*u,cy-5.2f*u,cx+3.2f*u,cy-5.2f*u,sw,ink,240);
                nova_argb_line_aa(surf.bits,w,h,cx-2.2f*u,cy-5.0f*u,cx-2.6f*u,cy-0.4f*u,sw*0.85f,ink,240);
                nova_argb_line_aa(surf.bits,w,h,cx+2.2f*u,cy-5.0f*u,cx+2.6f*u,cy-0.4f*u,sw*0.85f,ink,240);
                nova_argb_line_aa(surf.bits,w,h,cx-4.6f*u,cy+0.6f*u,cx+4.6f*u,cy+0.6f*u,sw,ink,240);
                nova_argb_line_aa(surf.bits,w,h,cx,cy+0.8f*u,cx,cy+6.2f*u,sw,ink,240);
            }
            BitBlt(d->hDC,d->rcItem.left,d->rcItem.top,w,h,surf.dc,0,0,SRCCOPY);
            nova_surface_free(&surf);
        }
        if(d->itemState&ODS_FOCUS){RECT r=d->rcItem;InflateRect(&r,-3,-3);DrawFocusRect(d->hDC,&r);}
        return;
    }
    COLORREF fill=active?tok.accent:(d->CtlID==ID_CLOSE&&hovered)?tok.close_hot:hovered?tok.hover:tok.titlebar;
    HBRUSH bg=CreateSolidBrush(fill);FillRect(d->hDC,&d->rcItem,bg);DeleteObject(bg);
    BOOL close_hot=d->CtlID==ID_CLOSE&&hovered;
    COLORREF color=(d->itemState&ODS_DISABLED)?tok.disabled:(active||close_hot)?tok.primary_text:TEXT;
    HPEN pen=CreatePen(PS_SOLID,px(1),color);HGDIOBJ oldpen=SelectObject(d->hDC,pen),oldbrush=SelectObject(d->hDC,GetStockObject(NULL_BRUSH));
    int x=(d->rcItem.left+d->rcItem.right)/2,y=(d->rcItem.top+d->rcItem.bottom)/2;
    if(d->CtlID==ID_CLOVER_MENU){
        int s=px(4),g=px(2);
        RoundRect(d->hDC,x-g-s,y-g-s,x-g+1,y-g+1,px(2),px(2));
        RoundRect(d->hDC,x+g-1,y-g-s,x+g+s,y-g+1,px(2),px(2));
        RoundRect(d->hDC,x-g-s,y+g-1,x-g+1,y+g+s,px(2),px(2));
        RoundRect(d->hDC,x+g-1,y+g-1,x+g+s,y+g+s,px(2),px(2));
        if(active_space>0&&!menu_open){
            HBRUSH ab=CreateSolidBrush(tok.accent);
            if(ab){HGDIOBJ ob=SelectObject(d->hDC,ab),op=SelectObject(d->hDC,GetStockObject(NULL_PEN));Ellipse(d->hDC,x+px(5),y+px(4),x+px(9),y+px(8));SelectObject(d->hDC,op);SelectObject(d->hDC,ob);DeleteObject(ab);}
        }
    }else if(d->CtlID==ID_MINIMIZE){MoveToEx(d->hDC,x-px(5),y,NULL);LineTo(d->hDC,x+px(5),y);}
    else if(d->CtlID==ID_CLOSE){MoveToEx(d->hDC,x-px(5),y-px(5),NULL);LineTo(d->hDC,x+px(5),y+px(5));MoveToEx(d->hDC,x+px(5),y-px(5),NULL);LineTo(d->hDC,x-px(5),y+px(5));}
    else if(d->CtlID==ID_MAXIMIZE){
        if(IsZoomed(main_window)){Rectangle(d->hDC,x-px(3),y-px(5),x+px(5),y+px(3));HBRUSH b=CreateSolidBrush(fill);RECT r=box(x-px(5),y-px(3),px(8),px(8));FillRect(d->hDC,&r,b);DeleteObject(b);Rectangle(d->hDC,r.left,r.top,r.right,r.bottom);}
        else Rectangle(d->hDC,x-px(5),y-px(5),x+px(5),y+px(5));
    }else if(d->CtlID==ID_PIN){
        POINT p[]={{-4,-9},{5,-9},{4,-3},{8,2},{-7,2},{-3,-3},{-4,-9}};
        for(unsigned i=0;i<sizeof(p)/sizeof(p[0]);i++){p[i].x=x+MulDiv(px(p[i].x),2,3);p[i].y=y+MulDiv(px(p[i].y),2,3);}Polyline(d->hDC,p,7);
        MoveToEx(d->hDC,x,y+px(1),NULL);LineTo(d->hDC,x,y+px(7));
    }else if(d->CtlID==ID_DESKTOP){
        Rectangle(d->hDC,x-px(8),y-px(7),x+px(8),y+px(7));
        MoveToEx(d->hDC,x-px(4),y-px(3),NULL);LineTo(d->hDC,x-px(1),y-px(3));
        MoveToEx(d->hDC,x+px(2),y-px(3),NULL);LineTo(d->hDC,x+px(5),y-px(3));
        MoveToEx(d->hDC,x-px(4),y+px(2),NULL);LineTo(d->hDC,x-px(1),y+px(2));
        MoveToEx(d->hDC,x+px(2),y+px(2),NULL);LineTo(d->hDC,x+px(5),y+px(2));
    }else{
        POINT p[]={{-3,-10},{3,-10},{3,-7},{5,-5},{8,-6},{11,-1},{8,1},{7,4},{9,6},{5,10},{3,7},{-1,8},{-2,11},{-7,8},{-6,5},{-8,2},{-11,2},{-11,-3},{-8,-3},{-6,-6},{-7,-9},{-3,-10}};
        for(unsigned i=0;i<sizeof(p)/sizeof(p[0]);i++){p[i].x=x+MulDiv(px(p[i].x),2,3);p[i].y=y+MulDiv(px(p[i].y),2,3);}Polyline(d->hDC,p,22);
        Ellipse(d->hDC,x-px(2),y-px(2),x+px(3),y+px(3));
    }
    SelectObject(d->hDC,oldbrush);SelectObject(d->hDC,oldpen);DeleteObject(pen);
    if(d->itemState&ODS_FOCUS){RECT r=d->rcItem;InflateRect(&r,-3,-3);DrawFocusRect(d->hDC,&r);}
}
static void draw_action_icon_button(DRAWITEMSTRUCT *d){
    NovaTokens tok=nova_tokens();
    BOOL selected=(d->itemState&ODS_SELECTED)!=0,disabled=(d->itemState&ODS_DISABLED)!=0;
    BOOL hot=(hover_button==d->hwndItem);
    BOOL is_launch=(d->CtlID==ID_LAUNCH_ALL);
    BOOL is_clover=(d->CtlID==ID_CLOVER_MENU);
    BOOL menu_open=is_clover&&nova_clover_menu_is_open(clover_menu);
    COLORREF fill;
    if(is_launch){
        fill=disabled?tok.button_disabled:(selected||hot)?tok.accent_hot:tok.accent;
    }else{
        fill=menu_open?tok.active_row:(selected||hot)?tok.hover:tok.button;
    }
    RECT pill=d->rcItem;InflateRect(&pill,-px(1),-px(1));
    COLORREF fg=disabled?tok.disabled:is_launch?tok.primary_text:menu_open?tok.accent:tok.text;
    if(tok.is_apple){
        int bw=d->rcItem.right-d->rcItem.left,bh=d->rcItem.bottom-d->rcItem.top;
        NovaSurface surf={0};
        if(bw>0&&bh>0&&nova_surface_ensure(&surf,bw,bh)){
            nova_argb_fill_rect(surf.bits,bw,bh,(RECT){0,0,bw,bh},tok.bg,255);
            RECT lp={px(2),px(2),bw-px(2),bh-px(2)};
            float rad=(float)(is_launch?(lp.right-lp.left)/2:px(10));
            nova_argb_shadow(surf.bits,bw,bh,lp,rad,px(3),tok.is_light?36:72);
            COLORREF top_c,bot_c,edge_c;
            if(is_launch){
                top_c=disabled?tok.button_disabled:(selected||hot)?tok.accent_hot:tok.accent;
                bot_c=disabled?tok.button_disabled:(selected||hot)?tok.accent:tok.accent_hot;
                edge_c=disabled?tok.border:tok.accent_hot;
            }else{
                top_c=menu_open?tok.active_row:(selected||hot)?tok.hover:(tok.is_light?RGB(252,253,255):RGB(58,60,68));
                bot_c=menu_open?tok.active_row:(selected||hot)?tok.hover:(tok.is_light?RGB(238,241,247):RGB(42,44,50));
                edge_c=menu_open?tok.accent:(tok.is_light?RGB(204,209,218):RGB(74,77,86));
            }
            nova_argb_apple_tray(surf.bits,bw,bh,lp,rad,top_c,bot_c,255,edge_c,is_launch?110:230,
                                 RGB(255,255,255),(BYTE)(tok.is_light?200:70),(BYTE)(tok.is_light?110:26));
            float cx=(float)(lp.left+lp.right)*0.5f,cy=(float)(lp.top+lp.bottom)*0.5f,u=(float)px(1);
            if(is_launch){
                if(bulk_launch_running){
                    for(int k=-1;k<=1;k++)nova_argb_circle(surf.bits,bw,bh,cx+(float)k*4.5f*u,cy,1.8f*u,fg,245);
                }else{
                    nova_argb_triangle_aa(surf.bits,bw,bh,cx-2.6f*u,cy-5.2f*u,cx+5.2f*u,cy,cx-2.6f*u,cy+5.2f*u,fg,248);
                }
            }else if(is_clover){
                float s=4.4f*u,g=1.4f*u,cr=1.6f*u;
                RECT q[4]={
                    {(LONG)floorf(cx-g-s),(LONG)floorf(cy-g-s),(LONG)ceilf(cx-g),(LONG)ceilf(cy-g)},
                    {(LONG)floorf(cx+g),(LONG)floorf(cy-g-s),(LONG)ceilf(cx+g+s),(LONG)ceilf(cy-g)},
                    {(LONG)floorf(cx-g-s),(LONG)floorf(cy+g),(LONG)ceilf(cx-g),(LONG)ceilf(cy+g+s)},
                    {(LONG)floorf(cx+g),(LONG)floorf(cy+g),(LONG)ceilf(cx+g+s),(LONG)ceilf(cy+g+s)}
                };
                for(int k=0;k<4;k++)nova_argb_round_rect(surf.bits,bw,bh,q[k],cr,fg,menu_open?40:0,fg,235);
                if(active_space>0){
                    nova_argb_circle(surf.bits,bw,bh,(float)lp.right-4.5f*u,(float)lp.bottom-4.5f*u,2.4f*u,tok.accent,255);
                }
            }
            BitBlt(d->hDC,d->rcItem.left,d->rcItem.top,bw,bh,surf.dc,0,0,SRCCOPY);
            nova_surface_free(&surf);
            if(d->itemState&ODS_FOCUS){RECT f=pill;InflateRect(&f,-px(3),-px(3));DrawFocusRect(d->hDC,&f);}
            return;
        }
    }
    nova_draw_rounded_box(d->hDC,pill,px(is_launch?18:tok.button_radius+2),tok.bg,fill,menu_open?tok.accent:tok.border,!is_launch);
    int cx=(pill.left+pill.right)/2,cy=(pill.top+pill.bottom)/2;
    if(is_launch){
        if(bulk_launch_running){
            /* Active pulse dots during bulk launch */
            HBRUSH br=CreateSolidBrush(fg);
            if(br){
                for(int k=-1;k<=1;k++){
                    RECT dot={cx+k*px(5)-px(2),cy-px(2),cx+k*px(5)+px(2),cy+px(2)};
                    HGDIOBJ ob=SelectObject(d->hDC,br),op=SelectObject(d->hDC,GetStockObject(NULL_PEN));
                    Ellipse(d->hDC,dot.left,dot.top,dot.right,dot.bottom);
                    SelectObject(d->hDC,op);SelectObject(d->hDC,ob);
                }
                DeleteObject(br);
            }
        }else{
            POINT tri[3]={{cx-px(3),cy-px(6)},{cx+px(6),cy},{cx-px(3),cy+px(6)}};
            HBRUSH br=CreateSolidBrush(fg);
            HPEN pen=CreatePen(PS_SOLID,1,fg);
            if(br&&pen){
                HGDIOBJ ob=SelectObject(d->hDC,br),op=SelectObject(d->hDC,pen);
                Polygon(d->hDC,tri,3);
                SelectObject(d->hDC,op);SelectObject(d->hDC,ob);
            }
            if(pen)DeleteObject(pen);
            if(br)DeleteObject(br);
        }
    }else if(is_clover){
        /* Crisp 2x2 clover / 4-leaf rounded square vector icon */
        int s=px(5),g=px(2);
        HPEN pen=CreatePen(PS_SOLID,max(1,px(1)),fg);
        if(pen){
            HGDIOBJ op=SelectObject(d->hDC,pen),ob=SelectObject(d->hDC,GetStockObject(NULL_BRUSH));
            RoundRect(d->hDC,cx-g-s,cy-g-s,cx-g+1,cy-g+1,px(2),px(2));
            RoundRect(d->hDC,cx+g-1,cy-g-s,cx+g+s,cy-g+1,px(2),px(2));
            RoundRect(d->hDC,cx-g-s,cy+g-1,cx-g+1,cy+g+s,px(2),px(2));
            RoundRect(d->hDC,cx+g-1,cy+g-1,cx+g+s,cy+g+s,px(2),px(2));
            SelectObject(d->hDC,ob);SelectObject(d->hDC,op);DeleteObject(pen);
        }
        /* Subtle active-workspace status indicator dot */
        if(active_space>0){
            HBRUSH ab=CreateSolidBrush(tok.accent);
            if(ab){
                HGDIOBJ ob=SelectObject(d->hDC,ab),op=SelectObject(d->hDC,GetStockObject(NULL_PEN));
                Ellipse(d->hDC,pill.right-px(8),pill.bottom-px(8),pill.right-px(3),pill.bottom-px(3));
                SelectObject(d->hDC,op);SelectObject(d->hDC,ob);DeleteObject(ab);
            }
        }
    }
    if(d->itemState&ODS_FOCUS){RECT f=pill;InflateRect(&f,-px(3),-px(3));DrawFocusRect(d->hDC,&f);}
}

static void move(HWND h,int x,int y,int w,int height){MoveWindow(h,x,y+caption_height(),w,height,TRUE);}
static int workspace_at_row(int row){return row>=0&&row<space_count?space_rows[row]:-1;}
static int workspace_row(int index){for(int i=0;i<space_count;i++)if(space_rows[i]==index)return i;return -1;}

static void layout_controls(void) {
    if(!main_window||!launch_button||!clover_button)return;
    monitor_detail_hide();
    RECT r;GetClientRect(main_window,&r);
    int ch=caption_height();
    r.bottom-=ch;
    NovaTokens tok=nova_tokens();
    int cap_btn_w=px(r.right<px(860)?34:40);
    HWND caption_buttons[]={clover_button,settings_button,desktop_button,pin_button,minimize_button,maximize_button,close_button};
    for(int i=0;i<7;i++)MoveWindow(caption_buttons[i],r.right-cap_btn_w*(7-i),0,cap_btn_w,ch,TRUE);
    int cap_buttons_left=r.right-cap_btn_w*7;
    int left_reserved=px(164);
    (void)tok;
    SetWindowTextW(maximize_button,IsZoomed(main_window)?nova_text(L"还原",L"Restore"):nova_text(L"最大化",L"Maximize"));

    int mon_n=monitor_count();
    int max_mon_avail=max(0,cap_buttons_left-left_reserved-px(12));
    if(mon_n>0&&max_mon_avail>=px(60)){
        int mon_w=min(monitor_preferred_width(),max_mon_avail);
        if(mon_w<px(60))mon_w=px(60);
        ShowWindow(system_dashboard,SW_SHOW);
        MoveWindow(system_dashboard,cap_buttons_left-mon_w-px(6),0,mon_w,ch,TRUE);
    }else{
        ShowWindow(system_dashboard,SW_HIDE);
    }

    int bar_h=action_bar_height();
    int btn_sz=px(36);
    int right_pad=px(12);
    int launch_x=max(px(8),r.right-right_pad-btn_sz);
    int btn_y=(bar_h-btn_sz)/2;
    move(launch_button,launch_x,btn_y,btn_sz,btn_sz);

    int dock_w=max(px(80),launch_x-px(12)-px(10));
    if(app_dock){
        HWND dock_h=nova_dock_hwnd(app_dock);
        if(sidebar_collapsed){
            ShowWindow(dock_h,SW_HIDE);
            ShowWindow(nova_dock_overlay_hwnd(app_dock),SW_HIDE);
        }else{
            ShowWindow(dock_h,SW_SHOW);
            nova_dock_set_bounds(app_dock,px(12),ch+px(4),dock_w,max(px(36),bar_h-px(8)),dpi,body_font,small_font);
        }
    }
    if(search_edit){
        if(search_expanded){
            int sw=min(px(230),max(px(120),dock_w/2));
            int sx=launch_x-px(10)-sw;
            int sy=ch+(bar_h-px(28))/2;
            MoveWindow(search_edit,sx,sy,sw,px(28),TRUE);
            ShowWindow(search_edit,SW_SHOW);
            SetWindowPos(search_edit,HWND_TOP,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE);
        }else{
            ShowWindow(search_edit,SW_HIDE);
        }
    }

    if(IsWindow(files_view)){
        MoveWindow(files_view,0,ch,r.right,max(0,r.bottom),TRUE);
        file_manager_set_top_toolbar_visible(FALSE);
        file_manager_set_chrome(0,bar_h+px(4));
        SetWindowPos(files_view,HWND_BOTTOM,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE);
    }
    if(files_page)file_manager_update_visibility();
    InvalidateRect(main_window,NULL,FALSE);
}
static void set_sidebar_collapsed(BOOL value){
    if(value==sidebar_collapsed)return;
    sidebar_collapsed=value;
    save_config();layout_controls();InvalidateRect(main_window,NULL,TRUE);
}
static void refresh_spaces(void) {
    int used=0,n=0;
    for(int i=0;i<MAX_WORKSPACES;i++)if(space_order[i])for(int j=0;j<space_count;j++)if(spaces[j].id==space_order[i]&&!(used&(1<<j))){space_rows[n++]=j;used|=1<<j;break;}
    for(int j=0;j<space_count;j++)if(!(used&(1<<j)))space_rows[n++]=j;
    update_clover_tooltip();
}
static BOOL workspace_reorder(int from,int to){
    if(from<0||from>=space_count||to<0||to>=space_count||from==to)return FALSE;
    for(int i=0;i<space_count;i++)if(!spaces[i].id)return FALSE;
    long long previous[MAX_WORKSPACES];memcpy(previous,space_order,sizeof(previous));
    int index=space_rows[from];
    for(int i=from;i!=to;i+=from<to?1:-1)space_rows[i]=space_rows[i+(from<to?1:-1)];
    space_rows[to]=index;
    wchar_t value[256]=L"",part[32];ZeroMemory(space_order,sizeof(space_order));
    for(int i=0;i<space_count;i++){space_order[i]=spaces[space_rows[i]].id;swprintf(part,32,i?L",%lld":L"%lld",space_order[i]);lstrcatW(value,part);}
    NovaLogSpan span=nova_log_begin("app","workspace_reorder",0);
    BOOL ok=!storage_failed&&store_set(L"app",L"Nova",L"WorkspaceDisplayOrder",value);
    if(!ok){memcpy(space_order,previous,sizeof(previous));set_notice(store_error());}
    nova_log_end(span,ok,ok?0:GetLastError());refresh_spaces();return ok;
}

static BOOL contains(const wchar_t *value,const wchar_t *query) {
    if(!*query)return TRUE;
    return FindNLSStringEx(LOCALE_NAME_USER_DEFAULT,FIND_FROMSTART|NORM_IGNORECASE,value,-1,query,-1,NULL,NULL,NULL,0)>=0;
}
static void update_running_processes(void){
    if(!app_dock||test_mode||active_space<=0||active_space>=space_count)return;
    Workspace *ws=&spaces[active_space];
    if(ws->app_count<=0)return;
    HANDLE snap=CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS,0);
    if(snap==INVALID_HANDLE_VALUE)return;
    wchar_t procs[192][64];int pcount=0;
    PROCESSENTRY32W pe={0};pe.dwSize=sizeof(pe);
    if(Process32FirstW(snap,&pe)){
        do{
            if(pcount<192)lstrcpynW(procs[pcount++],pe.szExeFile,64);
        }while(Process32NextW(snap,&pe));
    }
    CloseHandle(snap);
    BOOL flags[MAX_APPS]={0};
    int shown=0;
    for(int i=0;i<MAX_APPS&&dock_item_map[i]>=0;i++)shown=i+1;
    for(int i=0;i<shown;i++){
        int idx=dock_item_map[i];
        if(idx<0||idx>=ws->app_count)continue;
        const wchar_t *tgt=ws->apps[idx].target;
        const wchar_t *base=wcsrchr(tgt,L'\\');base=base?base+1:tgt;
        size_t bl=wcslen(base);
        if(bl>4&&!lstrcmpiW(base+bl-4,L".exe")){
            for(int p=0;p<pcount;p++){
                if(!lstrcmpiW(procs[p],base)){flags[i]=TRUE;break;}
            }
        }
    }
    nova_dock_set_running_mask(app_dock,flags,shown);
}
static void refresh_apps(void) {
    for(int i=0;i<MAX_APPS;i++)dock_item_map[i]=-1;
    if(!app_dock)return;
    if(active_space==0){
        nova_dock_set_items(app_dock,NULL,0,nova_text(L"请在右上角四叶菜单中选择或新建工作区。",L"Select or create a workspace from the menu on the right."));
        EnableWindow(launch_button,FALSE);
        return;
    }
    if(!ensure_items(active_space))return;
    if(repair_loaded_names()){save_config();set_notice(nova_text(L"已修复旧版留下的乱码默认名称。",L"Corrupted legacy default names were repaired."));refresh_spaces();}
    wchar_t query[128]=L"";
    if(search_edit)GetWindowTextW(search_edit,query,128);
    Workspace *ws=&spaces[active_space];
    NovaDockItem items[MAX_APPS];
    int count=0;
    for(int i=0;i<ws->app_count&&count<MAX_APPS;i++){
        AppItem *a=&ws->apps[i];
        BOOL batch=wcsncmp(a->target,BATCH_TARGET_PREFIX,11)==0;
        BatchTask batch_value;wchar_t batch_name[128];const wchar_t *display=a->name;
        if(batch){
            if(batch_tasks_lookup(batch_task_target_id(a->target),&batch_value))display=batch_value.name;
            else{swprintf(batch_name,128,nova_text(L"%ls（任务已删除）",L"%ls (task unavailable)"),a->name);display=batch_name;}
        }
        if(!contains(display,query)&&!contains(a->target,query))continue;
        ZeroMemory(&items[count],sizeof(items[count]));
        items[count].id=a->id;
        lstrcpynW(items[count].name,display,64);
        lstrcpynW(items[count].target,a->target,NOVA_PATH_CAP);
        items[count].is_batch=batch;
        dock_item_map[count]=i;
        count++;
    }
    const wchar_t *hint=ws->app_count
        ? nova_text(L"没有匹配的启动项，按 Esc 清空搜索。",L"No matching items. Press Esc to clear search.")
        : nova_text(L"将应用、文件或文件夹拖放到此处，或从右侧四叶菜单添加。",L"Drop apps, files, or folders here, or add from the right menu.");
    nova_dock_set_items(app_dock,items,count,hint);
    EnableWindow(launch_button,ws->app_count>0&&!bulk_launch_running);
    update_running_processes();
    update_clover_tooltip();
}

static void switch_workspace(int target_space){
    if(target_space<=0||target_space>=space_count||target_space==active_space)return;
    active_space=target_space;
    save_config();
    refresh_spaces();
    if(search_edit)SetWindowTextW(search_edit,L"");
    search_expanded=FALSE;
    refresh_apps();
    layout_controls();
}

/* Returns 1 on insertion, 0 for duplicate, -1 invalid, -2 full. Never launches dropped files. */
static int insert_path_to(int target_space,const wchar_t *path) {
    if(target_space<=0||target_space>=space_count)return -3;
    if(!ensure_items(target_space))return -1;
    Workspace *ws=&spaces[target_space];if(!path||!*path||wcslen(path)>=MAX_PATH)return -1;
    for(int i=0;i<ws->app_count;i++)if(lstrcmpiW(ws->apps[i].target,path)==0)return 0;
    if(GetFileAttributesW(path)==INVALID_FILE_ATTRIBUTES)return -1;
    if(ws->app_count==MAX_APPS)return -2;
    AppItem *a=&ws->apps[ws->app_count++];ZeroMemory(a,sizeof(*a));lstrcpynW(a->target,path,MAX_PATH);
    const wchar_t *base=wcsrchr(path,L'\\');lstrcpynW(a->name,base&&base[1]?base+1:path,64);
    if(!(GetFileAttributesW(path)&FILE_ATTRIBUTE_DIRECTORY)) {wchar_t *dot=wcsrchr(a->name,L'.');if(dot&&dot!=a->name)*dot=0;}
    return 1;
}
static int insert_path(const wchar_t *path) {
    return insert_path_to(active_space,path);
}
static void finish_import_to(int target_space,int added,int skipped) {
    if(target_space<=0||target_space>=space_count){
        set_notice(nova_text(L"请先从右侧菜单新建一个工作区，再添加或拖入项目。",L"Create a workspace from the menu before adding or dropping items."));
        return;
    }
    nova_log_write(NOVA_LOG_INFO,"launcher","metadata_import",L"workspace=%lld added=%d skipped=%d executes_files=0",spaces[target_space].id,added,skipped);
    wchar_t message[220];swprintf(message,220,nova_text(L"已添加 %d 项到「%ls」；跳过 %d 项（重复、无效路径或超过 64 项上限）。",L"Added %d items to \"%ls\"; skipped %d (duplicate, invalid, or beyond the 64-item limit)."),added,spaces[target_space].name,skipped);
    if(added>0&&target_space!=active_space){active_space=target_space;refresh_spaces();}
    set_notice(message);
    if(save_config()){if(search_edit)SetWindowTextW(search_edit,L"");refresh_apps();layout_controls();}
}
static void finish_import(int added,int skipped) {
    finish_import_to(active_space,added,skipped);
}
static void handle_drop_to(HDROP drop,int target_space) {
    UINT n=DragQueryFileW(drop,0xffffffff,NULL,0);int added=0;
    for(UINT i=0;i<n;i++){
        wchar_t path[MAX_PATH];UINT len=DragQueryFileW(drop,i,NULL,0);
        if(len<MAX_PATH&&DragQueryFileW(drop,i,path,MAX_PATH)&&insert_path_to(target_space,path)==1)added++;
    }
    DragFinish(drop);finish_import_to(target_space,added,(int)n-added);
}
static void handle_drop(HDROP drop) {
    handle_drop_to(drop,active_space);
}
static void pick_file(void) {
    wchar_t path[MAX_PATH]=L"";OPENFILENAMEW ofn={0};ofn.lStructSize=sizeof(ofn);ofn.hwndOwner=main_window;ofn.lpstrFile=path;ofn.nMaxFile=MAX_PATH;
    ofn.lpstrTitle=nova_text(L"添加应用、快捷方式或启动文件",L"Add an app, shortcut, or launch file");ofn.lpstrFilter=nova_text(L"所有文件\0*.*\0应用与快捷方式\0*.exe;*.lnk;*.bat;*.cmd\0",L"All files\0*.*\0Apps and shortcuts\0*.exe;*.lnk;*.bat;*.cmd\0");
    ofn.Flags=OFN_FILEMUSTEXIST|OFN_PATHMUSTEXIST|OFN_NOCHANGEDIR|OFN_NODEREFERENCELINKS;
    if(GetOpenFileNameW(&ofn)){int added=insert_path(path)==1;finish_import(added,!added);}
}
static void pick_folder(void) {
    BROWSEINFOW bi={0};bi.hwndOwner=main_window;bi.lpszTitle=nova_text(L"选择要添加到当前工作区的文件夹",L"Choose a folder to add to the current workspace");bi.ulFlags=BIF_RETURNONLYFSDIRS|BIF_NEWDIALOGSTYLE;
    PIDLIST_ABSOLUTE id=SHBrowseForFolderW(&bi);if(!id)return;
    wchar_t path[MAX_PATH];if(SHGetPathFromIDListW(id,path)){int added=insert_path(path)==1;finish_import(added,!added);}CoTaskMemFree(id);
}
static void moved_item(int source,int destination,int at,void *context){
    (void)context;if(destination<0)destination=active_space;else destination=workspace_at_row(destination);
    if(destination<0)return;
    if(destination==0){set_notice(nova_text(L"「目录」是固定的文件管理工作区，不接收启动项。",L"Files is a fixed file-management workspace and cannot receive launch items."));return;}
    if(!ensure_items(active_space)||!ensure_items(destination))return;
    Workspace source_before=spaces[active_space],destination_before=spaces[destination];
    int result=workspace_move(spaces,space_count,active_space,source,destination,at);
    nova_log_write(result<0?NOVA_LOG_WARN:NOVA_LOG_INFO,"launcher","metadata_move",L"source_workspace=%d destination_workspace=%d source_index=%d insertion=%d result=%d original_file_untouched=1",active_space,destination,source,at,result);
    if(result<0){set_notice(nova_text(L"无法移动：目标工作区已满或已有此项目。",L"Unable to move: the destination is full or already contains this item."));return;}
    if(result>0){
        if(save_config())set_notice(destination==active_space?nova_text(L"已保存新的图标顺序。",L"The new icon order has been saved."):nova_text(L"已移动到目标工作区。原文件位置不变。",L"Moved to the destination workspace. The original file remains in place."));
        else{nova_log_write(NOVA_LOG_WARN,"launcher","metadata_move_rollback",L"reason=save_failed");spaces[active_space]=source_before;spaces[destination]=destination_before;set_notice(nova_text(L"无法保存这次移动，启动项已恢复到原工作区。",L"The move could not be saved, so the launch item was restored to its original workspace."));}
        refresh_apps();
    }
}
static int open_item_impl(const AppItem *item,LONG operation){
    if(!item||!*item->target)return 0;
    if(wcsncmp(item->target,BATCH_TARGET_PREFIX,11)==0){
        long long id=batch_task_target_id(item->target);BatchTask value;
        if(!batch_tasks_lookup(id,&value)||!value.directory_count)return 0;
        if(test_mode){test_launch_count++;return 1;}
        return batch_tasks_launch(main_window,id);
    }
    if(test_mode){test_launch_count++;return 1;}
    if(!lstrcmpiW(item->target,L"explorer.exe")){open_file_manager();return files_page&&IsWindow(files_view);}
    INT_PTR result=(INT_PTR)ShellExecuteW(main_window,L"open",item->target,NULL,NULL,SW_SHOWNORMAL);
    nova_log_write(result>32?NOVA_LOG_INFO:NOVA_LOG_WARN,"launcher","shell_dispatch",L"op=%ld shell_result=%lld accepted=%d",operation,(long long)result,result>32);return result>32;
}
static int open_item(const AppItem *item){
    NovaLogSpan span=nova_log_begin("launcher","open_item",0);int ok=open_item_impl(item,span.id);DWORD error=ok?0:GetLastError();
    nova_log_write(ok?NOVA_LOG_INFO:NOVA_LOG_WARN,"launcher","dispatch_result",L"op=%ld item=%lld accepted=%d batch=%d test=%d completion_unknown=%d",span.id,item?item->id:0,ok,item&&wcsncmp(item->target,BATCH_TARGET_PREFIX,11)==0,test_mode,ok&&!test_mode);
    nova_log_end(span,ok,error);return ok;
}
static void launch_workspace(void){
    if(active_space==0)return;
    if(!ensure_items(active_space))return;
    if(bulk_launch_running){set_notice(nova_text(L"当前工作区已在执行一键启动。",L"Launch all is already running for this workspace."));return;}
    Workspace snapshot=spaces[active_space];
    if(snapshot.app_count<1){set_notice(nova_text(L"当前工作区没有可启动的项目。",L"This workspace has no items to launch."));return;}
    bulk_launch_running=TRUE;
    EnableWindow(launch_button,FALSE);InvalidateRect(launch_button,NULL,TRUE);
    int failed=0,batch_count=0;for(int i=0;i<snapshot.app_count;i++){
        if(!open_item(&snapshot.apps[i]))failed++;
        else if(wcsncmp(snapshot.apps[i].target,BATCH_TARGET_PREFIX,11)==0)batch_count++;
    }
    bulk_launch_running=FALSE;EnableWindow(launch_button,spaces[active_space].app_count>0);InvalidateRect(launch_button,NULL,TRUE);
    wchar_t message[256];
    if(batch_count)swprintf(message,256,nova_text(L"已提交 %d 个启动项，其中 %d 个批量任务已接受（运行中或排队）；失败 %d 个。",L"Submitted %d items; %d batch tasks accepted (running or queued); %d failed."),snapshot.app_count,batch_count,failed);
    else swprintf(message,256,nova_text(L"一键启动完成：已对 %d 个项目各执行一次打开，失败 %d 个。",L"Launch all finished: opened %d items once each; %d failed."),snapshot.app_count,failed);
    nova_log_write(failed?NOVA_LOG_WARN:NOVA_LOG_INFO,"launcher","workspace_dispatch_result",L"workspace=%lld submitted=%d batch=%d failed=%d",snapshot.id,snapshot.app_count,batch_count,failed);
    set_notice(message);
}
static void open_app_at(int i){
    if(active_space<=0||active_space>=space_count||i<0||i>=spaces[active_space].app_count)return;
    if(!open_item(&spaces[active_space].apps[i]))error_message(wcsncmp(spaces[active_space].apps[i].target,BATCH_TARGET_PREFIX,11)==0?nova_text(L"批量任务无法启动：任务可能已删除、没有执行目录，或队列已满。请在设置中检查任务。",L"Unable to start batch task: it may be deleted, have no folders, or the queue may be full. Check Batch tasks in Settings."):nova_text(L"启动失败。请检查文件是否被移动、删除，或是否存在对应的默认打开程序。",L"Launch failed. Check whether the file was moved or deleted and whether a default app is available."));
}
static void remove_app_at(int i){
    if(active_space<=0||active_space>=space_count||i<0||i>=spaces[active_space].app_count)return;
    const wchar_t *item_name=spaces[active_space].apps[i].name;
    wchar_t prompt[256];
    if(nova_english)swprintf(prompt,256,L"Remove \"%ls\" from \"%ls\"?\nThe original file will remain.",item_name,spaces[active_space].name);
    else swprintf(prompt,256,L"从「%ls」移除「%ls」？\n原文件会保留。",spaces[active_space].name,item_name);
    if(!test_mode&&nova_message_box(main_window,prompt,APP_NAME,MB_YESNO|MB_DEFBUTTON2|MB_ICONQUESTION)!=IDYES)return;
    Workspace *ws=&spaces[active_space];Workspace before=*ws;for(int j=i;j<ws->app_count-1;j++)ws->apps[j]=ws->apps[j+1];ws->app_count--;if(!save_config()){*ws=before;refresh_apps();return;}refresh_apps();set_notice(nova_text(L"已移除启动项，原文件保持不变。",L"Launch item removed. The original file was not changed."));
}
static void copy_app_to_workspace(int source_index,int destination){
    if(destination==0){set_notice(nova_text(L"「目录」是固定的文件管理工作区，不接收启动项。",L"Files is a fixed file-management workspace and cannot receive launch items."));return;}
    if(source_index<0||destination<0||destination>=space_count||destination==active_space)return;
    if(!ensure_items(active_space)||!ensure_items(destination))return;
    Workspace destination_before=spaces[destination];
    int result=workspace_copy(spaces,space_count,active_space,source_index,destination);
    nova_log_write(result<0?NOVA_LOG_WARN:NOVA_LOG_INFO,"launcher","metadata_copy",L"source_workspace=%d destination_workspace=%d source_index=%d result=%d original_file_untouched=1",active_space,destination,source_index,result);
    if(result==0){set_notice(nova_text(L"目标工作区已有此项目。",L"The destination workspace already contains this item."));return;}
    if(result==-2){set_notice(nova_text(L"无法加入：目标工作区已满（最多 64 项）。",L"Unable to add: the destination is full (64 items maximum)."));return;}
    if(result<0){set_notice(nova_text(L"无法加入到目标工作区。",L"Unable to add to the destination workspace."));return;}
    if(save_config())set_notice(nova_text(L"已加入到目标工作区。原工作区与原文件均保持不变。",L"Added to the destination workspace. The original workspace and file remain unchanged."));
    else{nova_log_write(NOVA_LOG_WARN,"launcher","metadata_copy_rollback",L"reason=save_failed");spaces[destination]=destination_before;set_notice(nova_text(L"无法保存这次加入操作，目标工作区已恢复。",L"The addition could not be saved, so the destination workspace was restored."));}
}
static BOOL show_app_properties_at(int i){
    if(active_space<=0||active_space>=space_count||i<0||i>=spaces[active_space].app_count)return FALSE;
    const AppItem *item=&spaces[active_space].apps[i];
    NovaLogSpan span=nova_log_begin("launcher","app_properties",0);
    if(wcsncmp(item->target,BATCH_TARGET_PREFIX,11)==0){
        BatchTask value;BOOL found=batch_tasks_lookup(batch_task_target_id(item->target),&value);
        nova_log_write(found?NOVA_LOG_INFO:NOVA_LOG_WARN,"launcher","app_properties_batch",L"op=%ld item=%lld found=%d",span.id,item->id,found);
        if(found){
            wchar_t details[BATCH_COMMAND_CAP+BATCH_NAME_CAP+160];
            swprintf(details,sizeof(details)/sizeof(details[0]),nova_text(L"名称：%ls\n类型：批量任务\n执行模式：%ls\n目录数量：%d\n默认命令：%ls",L"Name: %ls\nType: Batch task\nExecution mode: %ls\nFolders: %d\nDefault command: %ls"),value.name,value.mode==BATCH_PARALLEL?nova_text(L"同时执行",L"Parallel"):nova_text(L"顺序执行",L"Sequential"),value.directory_count,value.command);
            if(!test_mode)nova_message_box(main_window,details,nova_text(L"属性",L"Properties"),MB_OK|MB_ICONINFORMATION);
        }else{
            const wchar_t *msg=nova_text(L"任务已删除或不可用。",L"Task deleted or unavailable.");
            set_notice(msg);if(!test_mode)error_message(msg);
        }
        return nova_log_end(span,found,0);
    }
    wchar_t resolved[MAX_PATH];const wchar_t *target=item->target;
    if(!wcschr(target,L'\\')&&SearchPathW(NULL,target,NULL,MAX_PATH,resolved,NULL))target=resolved;
    if(GetFileAttributesW(target)==INVALID_FILE_ATTRIBUTES){
        DWORD error=GetLastError();
        nova_log_write(NOVA_LOG_WARN,"launcher","app_properties_missing",L"op=%ld item=%lld error=%lu",span.id,item->id,error);
        const wchar_t *msg=nova_text(L"无法查看属性：目标文件或文件夹不存在，或已被移动。",L"Unable to show properties: the target file or folder does not exist or was moved.");
        set_notice(msg);if(!test_mode)error_message(msg);
        return nova_log_end(span,FALSE,error);
    }
    if(test_mode)return nova_log_end(span,TRUE,0);
    SHELLEXECUTEINFOW sei={0};sei.cbSize=sizeof(sei);sei.fMask=SEE_MASK_INVOKEIDLIST;sei.hwnd=main_window;sei.lpVerb=L"properties";sei.lpFile=target;sei.nShow=SW_SHOW;
    BOOL ok=ShellExecuteExW(&sei);DWORD error=ok?0:GetLastError();
    nova_log_write(ok?NOVA_LOG_INFO:NOVA_LOG_WARN,"launcher","app_properties_shell",L"op=%ld item=%lld ok=%d error=%lu",span.id,item->id,ok,error);
    if(!ok){const wchar_t *msg=nova_text(L"无法打开系统属性窗口。",L"Unable to open the system properties dialog.");set_notice(msg);error_message(msg);}
    return nova_log_end(span,ok,error);
}

/* Modal dialog helpers declared before edit dialogs */
static HWND dialog_hot_button;
static int dpx(int value){
    int scale=max(NOVA_UI_FONT_DEFAULT,nova_ui_font_size());
    return MulDiv(MulDiv(value,scale,NOVA_UI_FONT_DEFAULT),dpi,96);
}
static LRESULT CALLBACK dialog_button_proc(HWND h,UINT msg,WPARAM wp,LPARAM lp,UINT_PTR id,DWORD_PTR data){
    (void)id;(void)data;
    if(msg==WM_MOUSEMOVE&&dialog_hot_button!=h){
        if(dialog_hot_button)InvalidateRect(dialog_hot_button,NULL,TRUE);
        dialog_hot_button=h;TRACKMOUSEEVENT t={sizeof(t),TME_LEAVE,h,0};TrackMouseEvent(&t);InvalidateRect(h,NULL,TRUE);
    }
    if(msg==WM_MOUSELEAVE||msg==WM_NCDESTROY){if(dialog_hot_button==h)dialog_hot_button=NULL;InvalidateRect(h,NULL,TRUE);}
    if(msg==WM_ENABLE||msg==WM_SETFOCUS||msg==WM_KILLFOCUS)InvalidateRect(h,NULL,TRUE);
    return DefSubclassProc(h,msg,wp,lp);
}
static void dialog_frame_init(HWND dialog,int client_w,int client_h){
    nova_apply_window_chrome(dialog);
    RECT rect={0,0,dpx(client_w),dpx(client_h)};
    DWORD style=(DWORD)GetWindowLongPtrW(dialog,GWL_STYLE),exstyle=(DWORD)GetWindowLongPtrW(dialog,GWL_EXSTYLE);
    AdjustWindowRectEx(&rect,style,FALSE,exstyle);
    int win_w=rect.right-rect.left,win_h=rect.bottom-rect.top;
    RECT area;
    MONITORINFO mi={0};mi.cbSize=sizeof(mi);
    if(GetMonitorInfoW(MonitorFromWindow(main_window?main_window:dialog,MONITOR_DEFAULTTONEAREST),&mi))area=mi.rcWork;
    else if(!SystemParametersInfoW(SPI_GETWORKAREA,0,&area,0))SetRect(&area,0,0,GetSystemMetrics(SM_CXSCREEN),GetSystemMetrics(SM_CYSCREEN));
    if(win_w>area.right-area.left)win_w=area.right-area.left;
    if(win_h>area.bottom-area.top)win_h=area.bottom-area.top;
    RECT owner_rect;int x=area.left+(area.right-area.left-win_w)/2,y=area.top+(area.bottom-area.top-win_h)/2;
    if(main_window&&GetWindowRect(main_window,&owner_rect)){
        x=owner_rect.left+(owner_rect.right-owner_rect.left-win_w)/2;
        y=owner_rect.top+(owner_rect.bottom-owner_rect.top-win_h)/2;
    }
    if(x<area.left)x=area.left;
    if(y<area.top)y=area.top;
    if(x+win_w>area.right)x=area.right-win_w;
    if(y+win_h>area.bottom)y=area.bottom-win_h;
    SetWindowPos(dialog,NULL,x,y,win_w,win_h,SWP_NOZORDER|SWP_NOACTIVATE);
}
static HWND dialog_control_ex(HWND dialog,const wchar_t *cls,const wchar_t *title,DWORD style,int id,int x,int y,int w,int h,HFONT font,BOOL on_card){
    BOOL is_button=!lstrcmpW(cls,L"BUTTON");
    BOOL is_check=is_button&&((style&BS_TYPEMASK)==BS_AUTOCHECKBOX);
    BOOL is_combo=!lstrcmpW(cls,L"COMBOBOX");
    BOOL is_edit=!lstrcmpW(cls,L"EDIT");
    if(is_button&&!is_check)style=(style&~BS_TYPEMASK)|BS_OWNERDRAW;
    if(is_combo)style|=CBS_OWNERDRAWFIXED|CBS_HASSTRINGS;
    HWND child=CreateWindowExW(0,cls,title,WS_CHILD|WS_VISIBLE|style,dpx(x),dpx(y),dpx(w),dpx(h),dialog,(HMENU)(INT_PTR)id,GetModuleHandleW(NULL),NULL);
    if(child){
        NovaTokens tok=nova_tokens();
        COLORREF surface_bg=(on_card&&tok.is_apple)?tok.panel:tok.bg;
        SendMessageW(child,WM_SETFONT,(WPARAM)(font?font:body_font),TRUE);
        if(is_check){
            SetWindowTheme(child,L"",L"");
            nova_ui_subclass_checkbox(child,surface_bg);
        }else if(is_combo){
            SetWindowTheme(child,nova_light_theme?L"Explorer":L"DarkMode_Explorer",NULL);
            nova_ui_subclass_combobox(child,surface_bg);
            SendMessageW(child,CB_SETITEMHEIGHT,(WPARAM)-1,dpx(22));
            SendMessageW(child,CB_SETITEMHEIGHT,0,dpx(26));
        }else if(!is_button){
            SetWindowTheme(child,nova_light_theme?L"Explorer":L"DarkMode_Explorer",NULL);
            if(is_edit)nova_ui_subclass_edit_focus(child);
        }else{
            nova_ui_set_parent_bg(child,surface_bg);
            SetWindowSubclass(child,dialog_button_proc,1,0);
        }
    }
    return child;
}
static HWND dialog_control(HWND dialog,const wchar_t *cls,const wchar_t *title,DWORD style,int id,int x,int y,int w,int h,HFONT font){
    return dialog_control_ex(dialog,cls,title,style,id,x,y,w,h,font,TRUE);
}
static INT_PTR draw_dialog_button(DRAWITEMSTRUCT *d,BOOL primary){
    if(d->CtlType==ODT_COMBOBOX){nova_ui_draw_combobox_item(d,dpi,body_font);return TRUE;}
    if(d->CtlType==ODT_LISTBOX){
        wchar_t label[160]=L"";
        if(d->itemID!=(UINT)-1)SendMessageW(d->hwndItem,LB_GETTEXT,d->itemID,(LPARAM)label);
        NovaTokens tok=nova_tokens();
        nova_ui_draw_listbox_item(d,dpi,body_font,label,tok.is_apple?tok.input:tok.panel);
        return TRUE;
    }
    BOOL selected=(d->itemState&ODS_SELECTED)!=0,disabled=(d->itemState&ODS_DISABLED)!=0;
    BOOL hot=dialog_hot_button==d->hwndItem&&!disabled;
    COLORREF parent_bg=nova_ui_get_parent_bg(d->hwndItem,BG);
    wchar_t caption[128];GetWindowTextW(d->hwndItem,caption,128);
    nova_ui_draw_button(d->hDC,d->rcItem,dpi,body_font,caption,parent_bg,primary,FALSE,hot,selected,disabled,(d->itemState&ODS_FOCUS)!=0);
    return TRUE;
}
static INT_PTR dialog_ctlcolor(UINT msg,WPARAM wp,LPARAM lp,int muted_id1,int muted_id2){
    NovaTokens tok=nova_tokens();
    BOOL apple_card=tok.is_apple;
    COLORREF surf_col=apple_card?tok.panel:tok.bg;
    HBRUSH surf_br=apple_card?panel_brush:background;
    if(msg==WM_CTLCOLORDLG)return (INT_PTR)background;
    if(msg==WM_CTLCOLORSTATIC){
        int cid=GetDlgCtrlID((HWND)lp);
        SetTextColor((HDC)wp,(cid==muted_id1||cid==muted_id2)?MUTED:TEXT);
        SetBkColor((HDC)wp,surf_col);
        return (INT_PTR)surf_br;
    }
    if(msg==WM_CTLCOLORBTN){SetTextColor((HDC)wp,TEXT);SetBkColor((HDC)wp,surf_col);return (INT_PTR)surf_br;}
    if(msg==WM_CTLCOLOREDIT){SetTextColor((HDC)wp,TEXT);SetBkColor((HDC)wp,tok.input);return (INT_PTR)(input_brush?input_brush:panel_brush);}
    if(msg==WM_CTLCOLORLISTBOX){
        COLORREF lb_col=tok.is_apple?tok.input:tok.panel;
        SetTextColor((HDC)wp,TEXT);SetBkColor((HDC)wp,lb_col);
        return (INT_PTR)(tok.is_apple?(input_brush?input_brush:panel_brush):panel_brush);
    }
    return FALSE;
}

enum { ED_NAME=4301,ED_TARGET,ED_BROWSE };
typedef struct { wchar_t name[64]; wchar_t target[NOVA_PATH_CAP]; BOOL is_batch; } AppEditDraft;
static INT_PTR CALLBACK app_edit_proc(HWND dialog,UINT msg,WPARAM wp,LPARAM lp){
    AppEditDraft *d=(AppEditDraft*)GetWindowLongPtrW(dialog,DWLP_USER);
    if(msg==WM_INITDIALOG){
        d=(AppEditDraft*)lp;SetWindowLongPtrW(dialog,DWLP_USER,(LONG_PTR)d);
        SetWindowTextW(dialog,nova_text(L"编辑应用",L"Edit app"));
        dialog_frame_init(dialog,460,186);
        dialog_control(dialog,L"STATIC",nova_text(L"名称",L"Name"),0,-1,24,26,66,22,body_font);
        HWND nm=dialog_control(dialog,L"EDIT",d->name,WS_TABSTOP|ES_AUTOHSCROLL,ED_NAME,96,22,340,28,body_font);
        SendMessageW(nm,EM_SETLIMITTEXT,63,0);SendMessageW(nm,EM_SETMARGINS,EC_LEFTMARGIN|EC_RIGHTMARGIN,MAKELPARAM(dpx(8),dpx(8)));
        dialog_control(dialog,L"STATIC",nova_text(L"路径",L"Target"),0,-1,24,68,66,22,body_font);
        HWND tg=dialog_control(dialog,L"EDIT",d->target,WS_TABSTOP|ES_AUTOHSCROLL|(d->is_batch?ES_READONLY:0),ED_TARGET,96,64,260,28,body_font);
        SendMessageW(tg,EM_SETLIMITTEXT,NOVA_PATH_CAP-1,0);SendMessageW(tg,EM_SETMARGINS,EC_LEFTMARGIN|EC_RIGHTMARGIN,MAKELPARAM(dpx(8),dpx(8)));
        HWND br=dialog_control(dialog,L"BUTTON",nova_text(L"浏览…",L"Browse…"),WS_TABSTOP,ED_BROWSE,362,62,74,32,body_font);
        if(d->is_batch)EnableWindow(br,FALSE);
        dialog_control_ex(dialog,L"BUTTON",nova_text(L"保存",L"Save"),WS_TABSTOP|BS_DEFPUSHBUTTON,IDOK,256,134,88,34,body_font,FALSE);
        dialog_control_ex(dialog,L"BUTTON",nova_text(L"取消",L"Cancel"),WS_TABSTOP,IDCANCEL,352,134,88,34,body_font,FALSE);
        return TRUE;
    }
    if(msg==WM_ERASEBKGND){RECT r;GetClientRect(dialog,&r);FillRect((HDC)wp,&r,background);return TRUE;}
    if(msg==WM_PAINT){
        PAINTSTRUCT ps;HDC dc=BeginPaint(dialog,&ps);
        NovaTokens tok=nova_tokens();
        if(tok.is_apple){
            RECT card={dpx(12),dpx(10),dpx(448),dpx(116)};
            nova_ui_draw_card(dc,card,dpi,tok.bg);
        }
        COLORREF surf=tok.is_apple?tok.panel:tok.bg;
        int ids[]={ED_NAME,ED_TARGET};
        for(int i=0;i<2;i++)nova_ui_draw_input_frame(dc,dialog,GetDlgItem(dialog,ids[i]),dpi,surf,tok.input);
        EndPaint(dialog,&ps);return TRUE;
    }
    if(msg==WM_DRAWITEM){DRAWITEMSTRUCT *di=(DRAWITEMSTRUCT*)lp;return draw_dialog_button(di,di->CtlID==IDOK);}
    if(msg==WM_CTLCOLORDLG||msg==WM_CTLCOLORSTATIC||msg==WM_CTLCOLORBTN||msg==WM_CTLCOLOREDIT){
        INT_PTR res=dialog_ctlcolor(msg,wp,lp,-1,-1);if(res)return res;
    }
    if(msg==DM_GETDEFID){SetWindowLongPtrW(dialog,DWLP_MSGRESULT,MAKELRESULT(IDOK,DC_HASDEFID));return TRUE;}
    if(msg==WM_CLOSE){EndDialog(dialog,IDCANCEL);return TRUE;}
    if(msg==WM_COMMAND&&d){
        int id=LOWORD(wp);
        if(id==IDCANCEL){EndDialog(dialog,IDCANCEL);return TRUE;}
        if(id==ED_BROWSE){
            wchar_t path[MAX_PATH]=L"";GetDlgItemTextW(dialog,ED_TARGET,path,MAX_PATH);
            OPENFILENAMEW ofn={0};ofn.lStructSize=sizeof(ofn);ofn.hwndOwner=dialog;ofn.lpstrFile=path;ofn.nMaxFile=MAX_PATH;
            ofn.Flags=OFN_FILEMUSTEXIST|OFN_PATHMUSTEXIST|OFN_NOCHANGEDIR|OFN_NODEREFERENCELINKS;
            if(GetOpenFileNameW(&ofn))SetDlgItemTextW(dialog,ED_TARGET,path);
            return TRUE;
        }
        if(id==IDOK){
            GetDlgItemTextW(dialog,ED_NAME,d->name,64);
            GetDlgItemTextW(dialog,ED_TARGET,d->target,NOVA_PATH_CAP);
            if(!d->name[0]||!d->target[0]){
                nova_message_box(dialog,nova_text(L"请填写名称和目标路径。",L"Enter both a name and target path."),APP_NAME,MB_OK|MB_ICONWARNING);
                return TRUE;
            }
            EndDialog(dialog,IDOK);return TRUE;
        }
    }
    return FALSE;
}
static void edit_app_at(int i){
    if(active_space<=0||active_space>=space_count||i<0||i>=spaces[active_space].app_count)return;
    Workspace *ws=&spaces[active_space];
    AppEditDraft draft={0};
    lstrcpynW(draft.name,ws->apps[i].name,64);
    lstrcpynW(draft.target,ws->apps[i].target,NOVA_PATH_CAP);
    draft.is_batch=wcsncmp(draft.target,BATCH_TARGET_PREFIX,11)==0;
    struct {DLGTEMPLATE dialog;WORD menu,window_class,title;} def={0};
    def.dialog.style=WS_POPUP|WS_CAPTION|WS_SYSMENU|DS_MODALFRAME|DS_CENTER;
    def.dialog.cx=260;def.dialog.cy=120;
    if(DialogBoxIndirectParamW(GetModuleHandleW(NULL),&def.dialog,main_window,app_edit_proc,(LPARAM)&draft)!=IDOK)return;
    for(int j=0;j<ws->app_count;j++)if(j!=i&&!lstrcmpiW(ws->apps[j].target,draft.target)){
        error_message(nova_text(L"当前工作区已存在相同路径的项目。",L"This workspace already contains an item with that target."));return;
    }
    Workspace before=*ws;
    lstrcpynW(ws->apps[i].name,draft.name,64);
    lstrcpynW(ws->apps[i].target,draft.target,NOVA_PATH_CAP);
    if(!save_config()){*ws=before;error_message(nova_text(L"无法保存修改，已恢复原项目。",L"Unable to save edits; item restored."));return;}
    refresh_apps();
    set_notice(nova_text(L"已更新应用信息。",L"App details updated."));
}

enum { RN_NAME=4351 };
static INT_PTR CALLBACK rename_space_proc(HWND dialog,UINT msg,WPARAM wp,LPARAM lp){
    wchar_t *buf=(wchar_t*)GetWindowLongPtrW(dialog,DWLP_USER);
    if(msg==WM_INITDIALOG){
        buf=(wchar_t*)lp;SetWindowLongPtrW(dialog,DWLP_USER,(LONG_PTR)buf);
        SetWindowTextW(dialog,nova_text(L"重命名工作区",L"Rename workspace"));
        dialog_frame_init(dialog,360,142);
        dialog_control(dialog,L"STATIC",nova_text(L"工作区名称",L"Workspace name"),0,-1,22,18,200,20,body_font);
        HWND ed=dialog_control(dialog,L"EDIT",buf,WS_TABSTOP|ES_AUTOHSCROLL,RN_NAME,22,44,316,28,body_font);
        SendMessageW(ed,EM_SETLIMITTEXT,39,0);SendMessageW(ed,EM_SETMARGINS,EC_LEFTMARGIN|EC_RIGHTMARGIN,MAKELPARAM(dpx(8),dpx(8)));
        SendMessageW(ed,EM_SETSEL,0,-1);
        dialog_control_ex(dialog,L"BUTTON",nova_text(L"确定",L"OK"),WS_TABSTOP|BS_DEFPUSHBUTTON,IDOK,156,94,88,34,body_font,FALSE);
        dialog_control_ex(dialog,L"BUTTON",nova_text(L"取消",L"Cancel"),WS_TABSTOP,IDCANCEL,252,94,88,34,body_font,FALSE);
        return TRUE;
    }
    if(msg==WM_ERASEBKGND){RECT r;GetClientRect(dialog,&r);FillRect((HDC)wp,&r,background);return TRUE;}
    if(msg==WM_PAINT){
        PAINTSTRUCT ps;HDC dc=BeginPaint(dialog,&ps);
        NovaTokens tok=nova_tokens();
        if(tok.is_apple){
            RECT card={dpx(12),dpx(10),dpx(348),dpx(82)};
            nova_ui_draw_card(dc,card,dpi,tok.bg);
        }
        nova_ui_draw_input_frame(dc,dialog,GetDlgItem(dialog,RN_NAME),dpi,tok.is_apple?tok.panel:tok.bg,tok.input);
        EndPaint(dialog,&ps);return TRUE;
    }
    if(msg==WM_DRAWITEM){DRAWITEMSTRUCT *di=(DRAWITEMSTRUCT*)lp;return draw_dialog_button(di,di->CtlID==IDOK);}
    if(msg==WM_CTLCOLORDLG||msg==WM_CTLCOLORSTATIC||msg==WM_CTLCOLORBTN||msg==WM_CTLCOLOREDIT){INT_PTR res=dialog_ctlcolor(msg,wp,lp,-1,-1);if(res)return res;}
    if(msg==DM_GETDEFID){SetWindowLongPtrW(dialog,DWLP_MSGRESULT,MAKELRESULT(IDOK,DC_HASDEFID));return TRUE;}
    if(msg==WM_CLOSE){EndDialog(dialog,IDCANCEL);return TRUE;}
    if(msg==WM_COMMAND&&buf){
        int id=LOWORD(wp);
        if(id==IDCANCEL){EndDialog(dialog,IDCANCEL);return TRUE;}
        if(id==IDOK){GetDlgItemTextW(dialog,RN_NAME,buf,40);size_t n=wcslen(buf);while(n&&buf[n-1]==L' ')buf[--n]=0;if(!n)return TRUE;EndDialog(dialog,IDOK);return TRUE;}
    }
    return FALSE;
}
static void edit_name(void){
    if(active_space<=0)return;
    wchar_t value[40];lstrcpynW(value,spaces[active_space].name,40);
    struct {DLGTEMPLATE dialog;WORD menu,window_class,title;} def={0};
    def.dialog.style=WS_POPUP|WS_CAPTION|WS_SYSMENU|DS_MODALFRAME|DS_CENTER;
    def.dialog.cx=200;def.dialog.cy=90;
    if(DialogBoxIndirectParamW(GetModuleHandleW(NULL),&def.dialog,main_window,rename_space_proc,(LPARAM)value)!=IDOK)return;
    wchar_t previous[40];lstrcpyW(previous,spaces[active_space].name);
    lstrcpyW(spaces[active_space].name,value);
    if(!save_config())lstrcpyW(spaces[active_space].name,previous);
    refresh_spaces();
}
static void new_space(void){
    if(space_count==MAX_WORKSPACES)return;
    int previous=active_space;active_space=space_count++;
    ZeroMemory(&spaces[active_space],sizeof(Workspace));spaces[active_space].items_loaded=1;
    swprintf(spaces[active_space].name,40,nova_text(L"工作区 %d",L"Workspace %d"),space_count-1);
    if(!save_config()){space_count--;active_space=previous;return;}
    refresh_spaces();if(search_edit)SetWindowTextW(search_edit,L"");
    refresh_apps();layout_controls();
    if(!test_mode)edit_name();
}
static void delete_space(void){
    if(active_space==0||space_count<=1)return;
    ensure_items(active_space);
    wchar_t prompt[256];
    swprintf(prompt,256,nova_text(L"删除工作区「%ls」（共 %d 个启动项）？\n原始文件和应用不会被删除。",L"Delete workspace \"%ls\" (%d launch items)?\nOriginal files and apps will not be deleted."),spaces[active_space].name,spaces[active_space].app_count);
    if(!test_mode&&nova_message_box(main_window,prompt,APP_NAME,MB_YESNO|MB_DEFBUTTON2|MB_ICONQUESTION)!=IDYES)return;
    Workspace previous[MAX_WORKSPACES];memcpy(previous,spaces,sizeof(previous));int old_count=space_count,old_active=active_space;
    for(int i=active_space;i<space_count-1;i++)spaces[i]=spaces[i+1];
    space_count--;if(active_space>=space_count)active_space=space_count-1;
    if(active_space==0&&space_count>1)active_space=first_launcher_space();
    if(!save_config()){memcpy(spaces,previous,sizeof(previous));space_count=old_count;active_space=old_active;return;}
    refresh_spaces();if(search_edit)SetWindowTextW(search_edit,L"");
    refresh_apps();layout_controls();
}

/* Dock callbacks */
static void dock_cb_launch(int dock_idx,void *ctx){
    (void)ctx;
    if(dock_idx<0||dock_idx>=MAX_APPS)return;
    int item_idx=dock_item_map[dock_idx];
    if(item_idx>=0)open_app_at(item_idx);
}
static void dock_cb_reorder(int from_dock,int ins_dock,void *ctx){
    (void)ctx;
    if(from_dock<0||from_dock>=MAX_APPS)return;
    int from_item=dock_item_map[from_dock];
    if(from_item<0)return;
    int target_dock=(ins_dock>from_dock)?(ins_dock-1):ins_dock;
    int at=max(0,spaces[active_space].app_count-1);
    if(target_dock>=0&&target_dock<MAX_APPS&&dock_item_map[target_dock]>=0)at=dock_item_map[target_dock];
    moved_item(from_item,workspace_row(active_space),at,NULL);
}
static void dock_cb_context_menu(int dock_idx,POINT p,void *ctx){
    (void)ctx;
    if(dock_idx<0||dock_idx>=MAX_APPS)return;
    int index=dock_item_map[dock_idx];
    if(index<0||index>=spaces[active_space].app_count)return;
    if(clover_menu)nova_clover_menu_close(clover_menu);
    if(app_dock)nova_dock_set_paused(app_dock,TRUE);
    NovaPopupItem sub_items[MAX_WORKSPACES];int sc=0;
    for(int row=0;row<space_count;row++){
        int space_index=workspace_at_row(row);
        if(space_index>0&&space_index!=active_space&&sc<MAX_WORKSPACES){
            sub_items[sc++]=(NovaPopupItem){NOVA_POPUP_ITEM,(UINT)(ID_ADD_TO_SPACE_BASE+space_index),spaces[space_index].name,NULL,FALSE,FALSE,NULL,0};
        }
    }
    if(!sc)sub_items[sc++]=(NovaPopupItem){NOVA_POPUP_ITEM,0,nova_text(L"没有其他普通工作区",L"No other launcher workspaces"),NULL,FALSE,TRUE,NULL,0};
    NovaPopupItem items[]={
        {NOVA_POPUP_ITEM,ID_OPEN,nova_text(L"启动应用",L"Launch"),NULL,FALSE,FALSE,NULL,0},
        {NOVA_POPUP_ITEM,ID_EDIT_APP,nova_text(L"编辑应用…",L"Edit app…"),NULL,FALSE,FALSE,NULL,0},
        {NOVA_POPUP_SUBMENU,0,nova_text(L"加入到其它工作区",L"Add to other workspace"),NULL,FALSE,FALSE,sub_items,sc},
        {NOVA_POPUP_ITEM,ID_PROPERTIES,nova_text(L"查看属性",L"Properties"),NULL,FALSE,FALSE,NULL,0},
        {NOVA_POPUP_SEPARATOR,0,NULL,NULL,FALSE,FALSE,NULL,0},
        {NOVA_POPUP_ITEM,ID_REMOVE,nova_text(L"从工作区移除",L"Remove from workspace"),NULL,FALSE,FALSE,NULL,0}
    };
    UINT id=nova_popup_menu_track_point(main_window,p,NOVA_POPUP_ALIGN_LEFT,items,(int)(sizeof(items)/sizeof(items[0])));
    if(app_dock)nova_dock_set_paused(app_dock,FALSE);
    if(id==ID_OPEN)open_app_at(index);
    else if(id==ID_EDIT_APP)edit_app_at(index);
    else if(id==ID_REMOVE)remove_app_at(index);
    else if(id==ID_PROPERTIES)show_app_properties_at(index);
    else if(id>=ID_ADD_TO_SPACE_BASE&&id<ID_ADD_TO_SPACE_BASE+MAX_WORKSPACES)copy_app_to_workspace(index,(int)(id-ID_ADD_TO_SPACE_BASE));
}
static void dock_cb_drop(HDROP drop,void *ctx){(void)ctx;handle_drop(drop);}

/* Clover Menu assembly & dispatch */
static void open_clover_menu(void){
    if(!clover_menu||!clover_button)return;
    if(nova_clover_menu_is_open(clover_menu)){nova_clover_menu_close(clover_menu);return;}
    if(nova_clover_menu_was_just_closed(clover_menu))return;

    NovaCloverEntry ws_manage[8];int wm=0;
    int visible_rows[MAX_WORKSPACES];int vn=0,pos=-1;
    for(int r=0;r<space_count;r++)if(space_rows[r]>0){visible_rows[vn]=r;if(space_rows[r]==active_space)pos=vn;vn++;}
    (void)visible_rows;
    ws_manage[wm++]=(NovaCloverEntry){CLOVER_ITEM,CLOVER_ICON_PLUS,ID_NEW,nova_text(L"新建工作区",L"New workspace"),NULL,NULL,FALSE,space_count>=MAX_WORKSPACES,NULL,0};
    ws_manage[wm++]=(NovaCloverEntry){CLOVER_ITEM,CLOVER_ICON_EDIT,ID_RENAME,nova_text(L"重命名当前工作区…",L"Rename current workspace…"),NULL,NULL,FALSE,active_space<=0,NULL,0};
    ws_manage[wm++]=(NovaCloverEntry){CLOVER_SEPARATOR,0,0,NULL,NULL,NULL,FALSE,FALSE,NULL,0};
    ws_manage[wm++]=(NovaCloverEntry){CLOVER_ITEM,CLOVER_ICON_ARROW_L,ID_WS_MOVE_LEFT,nova_text(L"左移工作区",L"Move left"),NULL,NULL,FALSE,pos<=0,NULL,0};
    ws_manage[wm++]=(NovaCloverEntry){CLOVER_ITEM,CLOVER_ICON_ARROW_R,ID_WS_MOVE_RIGHT,nova_text(L"右移工作区",L"Move right"),NULL,NULL,FALSE,pos<0||pos>=vn-1,NULL,0};
    ws_manage[wm++]=(NovaCloverEntry){CLOVER_ITEM,CLOVER_ICON_ARROW_L,ID_WS_MOVE_FIRST,nova_text(L"移至最前",L"Move to front"),NULL,NULL,FALSE,pos<=0,NULL,0};
    ws_manage[wm++]=(NovaCloverEntry){CLOVER_ITEM,CLOVER_ICON_ARROW_R,ID_WS_MOVE_LAST,nova_text(L"移至最后",L"Move to end"),NULL,NULL,FALSE,pos<0||pos>=vn-1,NULL,0};
    ws_manage[wm++]=(NovaCloverEntry){CLOVER_ITEM,CLOVER_ICON_TRASH,ID_DELETE,nova_text(L"删除当前工作区…",L"Delete current workspace…"),NULL,NULL,FALSE,active_space<=0||space_count<=1,NULL,0};

    NovaCloverEntry layouts[12];
    int cur_layout=file_manager_get_layout();
    for(int i=0;i<12;i++){
        layouts[i]=(NovaCloverEntry){CLOVER_ITEM,CLOVER_ICON_LAYOUT,(UINT)(ID_FM_LAYOUT_BASE+i),file_manager_layout_name(i),NULL,NULL,i==cur_layout,FALSE,NULL,0};
    }

    NovaCloverEntry favs[40];int fc=0;
    BOOL is_fav=file_manager_current_is_favorite();
    favs[fc++]=(NovaCloverEntry){CLOVER_ITEM,CLOVER_ICON_STAR,ID_FM_FAV_TOGGLE,is_fav?nova_text(L"移除当前目录收藏",L"Remove current folder"):nova_text(L"收藏当前目录",L"Favorite current folder"),NULL,NULL,is_fav,FALSE,NULL,0};
    favs[fc++]=(NovaCloverEntry){CLOVER_SEPARATOR,0,0,NULL,NULL,NULL,FALSE,FALSE,NULL,0};
    const wchar_t *places_zh[]={L"此电脑",L"桌面",L"下载",L"用户文件夹"};
    const wchar_t *places_en[]={L"This PC",L"Desktop",L"Downloads",L"User folder"};
    for(int i=0;i<4;i++){
        favs[fc++]=(NovaCloverEntry){CLOVER_ITEM,CLOVER_ICON_ADD_FOLDER,(UINT)(ID_FM_PLACE_BASE+i),nova_english?places_en[i]:places_zh[i],NULL,NULL,FALSE,FALSE,NULL,0};
    }
    int custom_favs=file_manager_favorite_count();
    if(custom_favs>0){
        favs[fc++]=(NovaCloverEntry){CLOVER_SEPARATOR,0,0,NULL,NULL,NULL,FALSE,FALSE,NULL,0};
        for(int i=0;i<custom_favs&&fc<40;i++){
            favs[fc++]=(NovaCloverEntry){CLOVER_ITEM,CLOVER_ICON_STAR,(UINT)(ID_FM_FAV_BASE+i),file_manager_favorite_at(i),NULL,NULL,FALSE,FALSE,NULL,0};
        }
    }

    NovaCloverEntry views[8];int vc=0;
    const wchar_t *v_zh[]={L"详细信息",L"列表",L"小图标",L"大图标 / 缩略图",L"内容",L"平铺"};
    const wchar_t *v_en[]={L"Details",L"List",L"Small icons",L"Large icons / thumbnails",L"Content",L"Tiles"};
    int cur_vm=file_manager_current_view_mode();
    for(int i=0;i<6;i++){
        views[vc++]=(NovaCloverEntry){CLOVER_ITEM,CLOVER_ICON_VIEW,(UINT)(ID_FM_VIEW_BASE+i),nova_english?v_en[i]:v_zh[i],NULL,NULL,i==cur_vm,FALSE,NULL,0};
    }
    views[vc++]=(NovaCloverEntry){CLOVER_SEPARATOR,0,0,NULL,NULL,NULL,FALSE,FALSE,NULL,0};
    views[vc++]=(NovaCloverEntry){CLOVER_ITEM,CLOVER_ICON_LAYOUT,ID_FM_TREE,nova_text(L"显示导航栏 / 目录树",L"Navigation pane / folder tree"),NULL,NULL,file_manager_navigation_tree_visible(),FALSE,NULL,0};

    NovaCloverEntry tools[7];int tc=0;
    tools[tc++]=(NovaCloverEntry){CLOVER_ITEM,CLOVER_ICON_VIEW,ID_SIDEBAR,sidebar_collapsed?nova_text(L"显示顶部 Dock",L"Show top Dock"):nova_text(L"隐藏顶部 Dock",L"Hide top Dock"),L"Ctrl+B",NULL,FALSE,FALSE,NULL,0};
    tools[tc++]=(NovaCloverEntry){CLOVER_ITEM,CLOVER_ICON_TOOLS,ID_FM_COMMANDS,nova_text(L"命令预设管理…",L"Command presets…"),NULL,NULL,FALSE,FALSE,NULL,0};
    tools[tc++]=(NovaCloverEntry){CLOVER_ITEM,CLOVER_ICON_BATCH,ID_BATCH_TASKS,nova_text(L"批量任务…",L"Batch tasks…"),NULL,NULL,FALSE,FALSE,NULL,0};
    tools[tc++]=(NovaCloverEntry){CLOVER_ITEM,CLOVER_ICON_SYNC,ID_SYNC_MANAGER,nova_text(L"设备与同步…",L"Devices and sync…"),NULL,NULL,FALSE,FALSE,NULL,0};
    tools[tc++]=(NovaCloverEntry){CLOVER_SEPARATOR,0,0,NULL,NULL,NULL,FALSE,FALSE,NULL,0};
    tools[tc++]=(NovaCloverEntry){CLOVER_ITEM,CLOVER_ICON_HELP,ID_FM_HELP,nova_text(L"快捷键与操作说明",L"Shortcuts & tips"),NULL,NULL,FALSE,FALSE,NULL,0};

    NovaCloverEntry root[28];int n=0;
    wchar_t ws_badges[MAX_WORKSPACES][16];
    root[n++]=(NovaCloverEntry){CLOVER_HEADER,0,0,nova_text(L"工作区",L"Workspaces"),NULL,NULL,FALSE,FALSE,NULL,0};
    for(int r=0;r<space_count&&n<12;r++){
        int sp=space_rows[r];
        if(sp<=0)continue;
        swprintf(ws_badges[sp],16,L"%d",spaces[sp].app_count);
        int icon=sp==1?CLOVER_ICON_CODE:sp==2?CLOVER_ICON_PALETTE:sp==3?CLOVER_ICON_TARGET:CLOVER_ICON_WORKSPACE;
        root[n++]=(NovaCloverEntry){CLOVER_ITEM,icon,(UINT)(ID_SWITCH_SPACE_BASE+sp),spaces[sp].name,NULL,ws_badges[sp],sp==active_space,FALSE,NULL,0};
    }
    root[n++]=(NovaCloverEntry){CLOVER_SUBMENU,CLOVER_ICON_WORKSPACE,0,nova_text(L"工作区管理",L"Manage workspaces"),NULL,NULL,FALSE,FALSE,ws_manage,wm};
    root[n++]=(NovaCloverEntry){CLOVER_SEPARATOR,0,0,NULL,NULL,NULL,FALSE,FALSE,NULL,0};
    root[n++]=(NovaCloverEntry){CLOVER_ITEM,CLOVER_ICON_ADD_FILE,ID_ADD,nova_text(L"添加应用 / 文件…",L"Add app / file…"),NULL,NULL,FALSE,active_space<=0,NULL,0};
    root[n++]=(NovaCloverEntry){CLOVER_ITEM,CLOVER_ICON_ADD_FOLDER,ID_FOLDER,nova_text(L"添加文件夹…",L"Add folder…"),NULL,NULL,FALSE,active_space<=0,NULL,0};
    root[n++]=(NovaCloverEntry){CLOVER_ITEM,CLOVER_ICON_SEARCH,ID_OPEN_SEARCH,nova_text(L"搜索应用",L"Search apps"),L"Ctrl+K",NULL,FALSE,active_space<=0,NULL,0};
    root[n++]=(NovaCloverEntry){CLOVER_SEPARATOR,0,0,NULL,NULL,NULL,FALSE,FALSE,NULL,0};
    root[n++]=(NovaCloverEntry){CLOVER_SUBMENU,CLOVER_ICON_LAYOUT,0,nova_text(L"窗格布局",L"Pane layout"),NULL,NULL,FALSE,FALSE,layouts,12};
    root[n++]=(NovaCloverEntry){CLOVER_SUBMENU,CLOVER_ICON_VIEW,0,nova_text(L"文件视图",L"File view"),NULL,NULL,FALSE,FALSE,views,vc};
    root[n++]=(NovaCloverEntry){CLOVER_SUBMENU,CLOVER_ICON_STAR,0,nova_text(L"目录收藏",L"Favorites"),NULL,NULL,FALSE,FALSE,favs,fc};
    root[n++]=(NovaCloverEntry){CLOVER_ITEM,CLOVER_ICON_SERVER,ID_FM_SERVERS,L"Servers",NULL,NULL,FALSE,FALSE,NULL,0};
    root[n++]=(NovaCloverEntry){CLOVER_SUBMENU,CLOVER_ICON_TOOLS,0,nova_text(L"其他工具",L"More tools"),NULL,NULL,FALSE,FALSE,tools,tc};

    RECT anchor;GetWindowRect(clover_button,&anchor);
    if(app_dock)nova_dock_set_paused(app_dock,TRUE);
    nova_clover_menu_open(clover_menu,anchor,dpi,body_font,small_font,root,n);
    InvalidateRect(clover_button,NULL,TRUE);
}
static void clover_cb_command(UINT cmd_id,void *ctx){
    (void)ctx;
    SendMessageW(main_window,WM_COMMAND,cmd_id,0);
}
static void clover_cb_close(void *ctx){
    (void)ctx;
    if(app_dock)nova_dock_set_paused(app_dock,FALSE);
    if(clover_button)InvalidateRect(clover_button,NULL,TRUE);
}

static BOOL zoom_workspace_wheel(int delta){
    if(!main_window||!app_dock||!delta)return FALSE;
    if((delta>0&&workspace_wheel_delta<0)||(delta<0&&workspace_wheel_delta>0))workspace_wheel_delta=0;
    workspace_wheel_delta+=delta;
    int steps=0;
    while(workspace_wheel_delta>=WHEEL_DELTA){steps++;workspace_wheel_delta-=WHEEL_DELTA;}
    while(workspace_wheel_delta<=-WHEEL_DELTA){steps--;workspace_wheel_delta+=WHEEL_DELTA;}
    if(!steps)return TRUE;
    int next=nova_workspace_icon_size_value()+steps*NOVA_WORKSPACE_ICON_STEP;
    if(next<NOVA_WORKSPACE_ICON_MIN)next=NOVA_WORKSPACE_ICON_MIN;
    if(next>NOVA_WORKSPACE_ICON_MAX)next=NOVA_WORKSPACE_ICON_MAX;
    if(next!=nova_workspace_icon_size_value()){
        nova_workspace_icon_size=next;
        dock_cfg.icon_size=clamp_int(next,28,48);
        nova_dock_set_config(app_dock,&dock_cfg);
        layout_controls();
        workspace_size_dirty=TRUE;
        if(!SetTimer(main_window,WHEEL_SAVE_TIMER,400,NULL)){workspace_size_dirty=FALSE;save_config();}
        wchar_t msg[128];swprintf(msg,128,nova_text(L"工作区图标大小：%d px（按住 Ctrl 滚轮可调节）",L"Workspace icon size: %d px (hold Ctrl + Wheel to adjust)"),next);
        set_notice(msg);
    }
    return TRUE;
}
static BOOL handle_ctrl_wheel(MSG *msg){
    if(!msg||msg->message!=WM_MOUSEWHEEL||!(GetKeyState(VK_CONTROL)&0x8000))return FALSE;
    if(!main_window||!IsWindowVisible(main_window)||GetAncestor(msg->hwnd,GA_ROOT)!=main_window)return FALSE;
    POINT pt={GET_X_LPARAM(msg->lParam),GET_Y_LPARAM(msg->lParam)};
    int delta=GET_WHEEL_DELTA_WPARAM(msg->wParam);
    if(app_dock&&IsWindowVisible(nova_dock_hwnd(app_dock))){
        RECT r;GetWindowRect(nova_dock_hwnd(app_dock),&r);
        if(PtInRect(&r,pt)||msg->hwnd==nova_dock_hwnd(app_dock))return zoom_workspace_wheel(delta);
    }
    if(files_page&&IsWindowVisible(files_view))return file_manager_ctrl_wheel(pt,delta);
    return FALSE;
}

static LRESULT CALLBACK child_proc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp,UINT_PTR id,DWORD_PTR data){
    (void)id;(void)data;
    if(hwnd==pin_button||hwnd==desktop_button||hwnd==settings_button||hwnd==minimize_button||hwnd==maximize_button||hwnd==close_button||hwnd==launch_button||hwnd==clover_button){
        if(msg==WM_MOUSEMOVE&&hover_button!=hwnd){
            HWND prev=hover_button;hover_button=hwnd;
            TRACKMOUSEEVENT t={sizeof(t),TME_LEAVE,hwnd,0};TrackMouseEvent(&t);
            if(prev)InvalidateRect(prev,NULL,TRUE);
            InvalidateRect(hwnd,NULL,TRUE);
        }
        if(msg==WM_MOUSELEAVE){
            if(hover_button==hwnd)hover_button=NULL;
            InvalidateRect(hwnd,NULL,TRUE);
        }
    }
    if(hwnd==system_dashboard){
        if(msg==WM_MOUSEMOVE&&monitor_drag_from<0){
            POINT cur;RECT swr;
            if(GetCursorPos(&cur)&&GetWindowRect(hwnd,&swr)&&PtInRect(&swr,cur)){
                TRACKMOUSEEVENT t={sizeof(t),TME_LEAVE,hwnd,0};TrackMouseEvent(&t);
            }
            POINT point={GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};monitor_detail_hover(hwnd,point);
            InvalidateRect(hwnd,NULL,FALSE);return 0;
        }
        if(msg==WM_MOUSELEAVE){monitor_detail_hide();InvalidateRect(hwnd,NULL,FALSE);return 0;}
        if(msg==WM_SHOWWINDOW&&!wp)monitor_detail_hide();
        if(msg==BM_CLICK){SendMessageW(main_window,WM_COMMAND,MAKEWPARAM(ID_SYSTEM_DASHBOARD,BN_CLICKED),(LPARAM)hwnd);return 0;}
        if(msg==WM_LBUTTONDOWN){
            POINT point={GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};
            int from=monitor_hit(hwnd,point,FALSE);if(from<0)return 0;
            monitor_detail_hide();SetFocus(hwnd);monitor_drag_reset(hwnd);
            monitor_drag_from=monitor_drag_to=from;monitor_drag_point=point;
            SetCapture(hwnd);if(!SetTimer(hwnd,MONITOR_DRAG_TIMER,MONITOR_HOLD_MS,NULL))monitor_drag_cancelled=TRUE;
            return 0;
        }
        if(msg==WM_TIMER&&wp==MONITOR_DRAG_TIMER){
            KillTimer(hwnd,MONITOR_DRAG_TIMER);
            if(monitor_drag_from>=0&&!monitor_drag_cancelled&&GetCapture()==hwnd){
                monitor_dragging=TRUE;SetCursor(LoadCursorW(NULL,IDC_SIZEALL));InvalidateRect(hwnd,NULL,FALSE);
            }
            return 0;
        }
        if(msg==WM_MOUSEMOVE&&monitor_drag_from>=0){
            POINT point={GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};
            if(!monitor_dragging&&!monitor_drag_cancelled&&(abs(point.x-monitor_drag_point.x)>=GetSystemMetrics(SM_CXDRAG)||abs(point.y-monitor_drag_point.y)>=GetSystemMetrics(SM_CYDRAG))){
                KillTimer(hwnd,MONITOR_DRAG_TIMER);monitor_drag_cancelled=TRUE;
            }
            if(monitor_dragging){int to=monitor_hit(hwnd,point,TRUE);if(to!=monitor_drag_to){monitor_drag_to=to;InvalidateRect(hwnd,NULL,FALSE);}SetCursor(LoadCursorW(NULL,to<0?IDC_NO:IDC_SIZEALL));}
            return 0;
        }
        if(msg==WM_LBUTTONUP&&monitor_drag_from>=0){
            POINT point={GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};
            int from=monitor_drag_from,to=monitor_hit(hwnd,point,TRUE);BOOL dragging=monitor_dragging;
            BOOL click=!dragging&&!monitor_drag_cancelled&&monitor_hit(hwnd,point,FALSE)==from;
            monitor_drag_reset(hwnd);
            if(dragging&&to>=0)monitor_reorder(from,to);
            else if(click)SendMessageW(main_window,WM_COMMAND,MAKEWPARAM(ID_SYSTEM_DASHBOARD,BN_CLICKED),(LPARAM)hwnd);
            return 0;
        }
        if(msg==WM_CANCELMODE||(msg==WM_CAPTURECHANGED&&(HWND)lp!=hwnd)||(msg==WM_KEYDOWN&&wp==VK_ESCAPE&&monitor_drag_from>=0)){
            monitor_detail_hide();monitor_drag_reset(hwnd);if(msg==WM_KEYDOWN)return 0;
        }
        if(msg==WM_SETCURSOR){SetCursor(LoadCursorW(NULL,monitor_dragging?(monitor_drag_to<0?IDC_NO:IDC_SIZEALL):IDC_HAND));return TRUE;}
        if(msg==WM_GETDLGCODE&&wp==VK_RETURN)return DLGC_WANTALLKEYS;
        if(msg==WM_KEYDOWN&&wp==VK_RETURN){SendMessageW(main_window,WM_COMMAND,MAKEWPARAM(ID_SYSTEM_DASHBOARD,BN_CLICKED),(LPARAM)hwnd);return 0;}
    }
    if(msg==WM_DROPFILES){handle_drop((HDROP)wp);return 0;}
    if(hwnd==search_edit&&msg==WM_NCPAINT){
        HDC dc=GetWindowDC(hwnd);
        if(dc){
            RECT wr;GetWindowRect(hwnd,&wr);OffsetRect(&wr,-wr.left,-wr.top);
            NovaTokens tok=nova_tokens();
            COLORREF edge=GetFocus()==hwnd?tok.focus:tok.border;
            if(tok.is_apple){
                nova_frame_rounded(dc,wr,px(7),edge);
            }else{
                HBRUSH br=CreateSolidBrush(edge);
                if(br){FrameRect(dc,&wr,br);DeleteObject(br);}
            }
            ReleaseDC(hwnd,dc);
        }
        return 0;
    }
    if(hwnd==search_edit&&(msg==WM_SETFOCUS||msg==WM_KILLFOCUS))RedrawWindow(hwnd,NULL,NULL,RDW_FRAME|RDW_INVALIDATE);
    if(hwnd==search_edit&&msg==WM_CHAR&&(wp==L'\r'||wp==VK_ESCAPE))return 0;
    if(msg==WM_KEYDOWN){
        if(wp==VK_F11){set_pinned(!pinned);return 0;}
        if(wp=='B'&&(GetKeyState(VK_CONTROL)&0x8000)){set_sidebar_collapsed(!sidebar_collapsed);return 0;}
        if(wp=='K'&&(GetKeyState(VK_CONTROL)&0x8000)){search_expanded=TRUE;layout_controls();SetFocus(search_edit);return 0;}
        if(hwnd==search_edit&&wp==VK_ESCAPE){
            if(GetWindowTextLengthW(search_edit)>0)SetWindowTextW(search_edit,L"");
            search_expanded=FALSE;layout_controls();if(app_dock)SetFocus(nova_dock_hwnd(app_dock));
            return 0;
        }
        if(hwnd==search_edit&&wp==VK_RETURN){
            if(dock_item_map[0]>=0)open_app_at(dock_item_map[0]);
            return 0;
        }
        if(wp==VK_ESCAPE&&pinned){set_pinned(FALSE);return 0;}
    }
    if(msg==WM_NCDESTROY)RemoveWindowSubclass(hwnd,child_proc,1);
    return DefSubclassProc(hwnd,msg,wp,lp);
}
static void add_tray(void){
    ZeroMemory(&tray,sizeof(tray));tray.cbSize=sizeof(tray);tray.hWnd=main_window;tray.uID=1;tray.uFlags=NIF_MESSAGE|NIF_ICON|NIF_TIP;tray.uCallbackMessage=WM_TRAY;
    tray.hIcon=(HICON)LoadImageW(GetModuleHandleW(NULL),MAKEINTRESOURCEW(IDI_NOVA),IMAGE_ICON,GetSystemMetrics(SM_CXSMICON),GetSystemMetrics(SM_CYSMICON),LR_SHARED);
    if(!tray.hIcon)tray.hIcon=LoadIconW(NULL,IDI_APPLICATION);
    lstrcpyW(tray.szTip,APP_NAME);Shell_NotifyIconW(NIM_ADD,&tray);
}
static void toggle_maximize(void){
    if(desktop_mode&&!set_desktop_mode(FALSE))return;
    if(!IsZoomed(main_window)){ShowWindow(main_window,SW_MAXIMIZE);return;}
    MONITORINFO mi={0};mi.cbSize=sizeof(mi);
    if(!GetMonitorInfoW(MonitorFromWindow(main_window,MONITOR_DEFAULTTONEAREST),&mi)){ShowWindow(main_window,SW_RESTORE);return;}
    RECT work=mi.rcWork;
    int available_width=work.right-work.left,available_height=work.bottom-work.top;
    int width=px(1100),height=px(760);
    if(width>available_width*85/100)width=available_width*85/100;
    if(height>available_height*85/100)height=available_height*85/100;
    if(width<px(780))width=px(780);
    if(height<px(600))height=px(600);
    if(width>available_width)width=available_width;
    if(height>available_height)height=available_height;
    ShowWindow(main_window,SW_RESTORE);
    SetWindowPos(main_window,NULL,work.left+(available_width-width)/2,work.top+(available_height-height)/2,width,height,SWP_NOZORDER|SWP_NOACTIVATE|SWP_FRAMECHANGED);
}
static void restore_window(void){ShowWindow(main_window,SW_RESTORE);SetForegroundWindow(main_window);if(files_page)file_manager_update_visibility();}
static int insert_batch_shortcut(long long task_id,int destination){
    if(destination<=0||destination>=space_count)return -3;
    BatchTask value;if(!batch_tasks_lookup(task_id,&value)||!ensure_items(destination)||storage_failed)return -1;
    Workspace *ws=&spaces[destination];wchar_t target[NOVA_PATH_CAP];if(!batch_task_target(task_id,target,NOVA_PATH_CAP))return -1;
    for(int i=0;i<ws->app_count;i++)if(!lstrcmpW(ws->apps[i].target,target))return 0;
    if(ws->app_count==MAX_APPS)return -2;
    Workspace previous=*ws;AppItem *item=&ws->apps[ws->app_count++];ZeroMemory(item,sizeof(*item));lstrcpynW(item->name,value.name,64);lstrcpyW(item->target,target);
    if(!store_save_workspaces(spaces,space_count,active_space,prefer_pin)){*ws=previous;return -1;}
    if(destination==active_space)refresh_apps();
    return 1;
}
static void choose_batch_workspace(const BatchTask *value){
    if(!value)return;
    NovaPopupItem items[MAX_WORKSPACES];int n=0;
    for(int i=1;i<space_count&&n<MAX_WORKSPACES;i++){
        items[n++]=(NovaPopupItem){NOVA_POPUP_ITEM,(UINT)(i+1),spaces[i].name,NULL,FALSE,FALSE,NULL,0};
    }
    if(!n)items[n++]=(NovaPopupItem){NOVA_POPUP_ITEM,0,nova_text(L"请先新建普通工作区",L"Create a launcher workspace first"),NULL,FALSE,TRUE,NULL,0};
    POINT p;GetCursorPos(&p);HWND owner=batch_tasks_window();if(!owner)owner=main_window;
    UINT choice=nova_popup_menu_track_point(owner,p,NOVA_POPUP_ALIGN_LEFT,items,n);if(!choice)return;
    int result=insert_batch_shortcut(value->id,(int)choice-1);
    const wchar_t *message=result==1?nova_text(L"批量任务已添加到工作区，可点击或使用一键启动。",L"Batch task added. Click it or use Launch all."):result==0?nova_text(L"该工作区已经有此任务的快捷入口。",L"This workspace already has a shortcut to this task."):result==-2?nova_text(L"工作区已满，最多 64 个启动项。",L"The workspace is full (64 launch items maximum)."):nova_text(L"无法保存任务快捷入口，请检查工作区和本地数据库。",L"Unable to save the task shortcut. Check the workspace and local database.");
    set_notice(message);nova_message_box(owner,message,L"NOVA Desktop",MB_OK|(result>=0?MB_ICONINFORMATION:MB_ICONWARNING));
}
static void sample_stats(void);
enum { MD_LIST=4101,MD_UP,MD_DOWN,MD_COLUMNS,MD_INTERVAL,MD_HINT_HIDE,MD_HINT_RANGE,MD_ATTR=4120 };
static void monitor_dialog_attrs(HWND dialog,const MonitorConfig *draft){
    int row=(int)SendDlgItemMessageW(dialog,MD_LIST,LB_GETCURSEL,0,0);if(row<0||row>=MON_COUNT)row=0;
    int kind=draft->order[row];
    for(int a=0;a<MON_ATTRS;a++){HWND h=GetDlgItem(dialog,MD_ATTR+a);BOOL available=a<monitor_attrs[kind];ShowWindow(h,available?SW_SHOW:SW_HIDE);
        if(available){SetWindowTextW(h,monitor_attr(kind,a));SendMessageW(h,BM_SETCHECK,(draft->mask[kind]&(1<<a))?BST_CHECKED:BST_UNCHECKED,0);}}
    EnableWindow(GetDlgItem(dialog,MD_UP),row>0);EnableWindow(GetDlgItem(dialog,MD_DOWN),row<MON_COUNT-1);
}
static void monitor_dialog_list(HWND dialog,const MonitorConfig *draft,int row){
    SendDlgItemMessageW(dialog,MD_LIST,LB_RESETCONTENT,0,0);
    for(int i=0;i<MON_COUNT;i++){
        int kind=draft->order[i];wchar_t label[80];
        if(draft->mask[kind])lstrcpynW(label,monitor_name(kind),80);
        else swprintf(label,80,nova_text(L"%ls（已隐藏）",L"%ls (Hidden)"),monitor_name(kind));
        SendDlgItemMessageW(dialog,MD_LIST,LB_ADDSTRING,0,(LPARAM)label);
    }
    SendDlgItemMessageW(dialog,MD_LIST,LB_SETCURSEL,row,0);monitor_dialog_attrs(dialog,draft);
}
static INT_PTR CALLBACK monitor_dialog_proc(HWND dialog,UINT message,WPARAM wp,LPARAM lp){
    MonitorConfig *draft=(MonitorConfig*)GetWindowLongPtrW(dialog,DWLP_USER);
    if(message==WM_INITDIALOG){
        draft=(MonitorConfig*)lp;SetWindowLongPtrW(dialog,DWLP_USER,(LONG_PTR)draft);
        SetWindowTextW(dialog,nova_text(L"硬件监控设置",L"Hardware monitor settings"));
        dialog_frame_init(dialog,496,396);
        dialog_control(dialog,L"STATIC",nova_text(L"硬件顺序",L"Hardware order"),0,-1,22,18,192,20,body_font);
        HWND list=dialog_control(dialog,L"LISTBOX",L"",WS_TABSTOP|LBS_NOTIFY|LBS_OWNERDRAWFIXED|LBS_HASSTRINGS|LBS_NOINTEGRALHEIGHT,MD_LIST,22,42,192,154,body_font);
        SendMessageW(list,LB_SETITEMHEIGHT,0,dpx(30));
        dialog_control(dialog,L"BUTTON",nova_text(L"上移",L"Move up"),WS_TABSTOP,MD_UP,22,204,92,32,body_font);
        dialog_control(dialog,L"BUTTON",nova_text(L"下移",L"Move down"),WS_TABSTOP,MD_DOWN,122,204,92,32,body_font);
        dialog_control(dialog,L"STATIC",nova_text(L"显示属性",L"Displayed metrics"),0,-1,236,18,236,20,body_font);
        for(int a=0;a<MON_ATTRS;a++)dialog_control(dialog,L"BUTTON",L"",WS_TABSTOP|BS_AUTOCHECKBOX,MD_ATTR+a,236,44+a*30,236,26,body_font);
        dialog_control(dialog,L"STATIC",nova_text(L"全部取消即隐藏该项",L"Uncheck all to hide"),0,MD_HINT_HIDE,236,200,236,18,small_font);
        dialog_control(dialog,L"STATIC",nova_text(L"布局列数",L"Columns"),0,-1,22,265,98,20,body_font);
        dialog_control(dialog,L"COMBOBOX",L"",WS_TABSTOP|CBS_DROPDOWNLIST|WS_VSCROLL,MD_COLUMNS,124,261,126,110,body_font);
        for(int i=1;i<=3;i++){wchar_t value[16];swprintf(value,16,nova_text(L"%d 列",L"%d columns"),i);SendDlgItemMessageW(dialog,MD_COLUMNS,CB_ADDSTRING,0,(LPARAM)value);}
        SendDlgItemMessageW(dialog,MD_COLUMNS,CB_SETCURSEL,draft->columns-1,0);
        dialog_control(dialog,L"STATIC",nova_text(L"采样间隔",L"Interval"),0,-1,22,303,98,20,body_font);
        HWND interval=dialog_control(dialog,L"EDIT",L"",WS_TABSTOP|ES_NUMBER|ES_AUTOHSCROLL,MD_INTERVAL,124,299,126,28,body_font);
        SendMessageW(interval,EM_SETLIMITTEXT,7,0);SendMessageW(interval,EM_SETMARGINS,EC_LEFTMARGIN|EC_RIGHTMARGIN,MAKELPARAM(dpx(8),dpx(8)));
        SetDlgItemInt(dialog,MD_INTERVAL,draft->interval,FALSE);
        dialog_control(dialog,L"STATIC",L"250–3600000 ms",0,MD_HINT_RANGE,258,304,214,18,small_font);
        dialog_control_ex(dialog,L"BUTTON",nova_text(L"保存",L"Save"),WS_TABSTOP|BS_DEFPUSHBUTTON,IDOK,292,348,88,34,body_font,FALSE);
        dialog_control_ex(dialog,L"BUTTON",nova_text(L"取消",L"Cancel"),WS_TABSTOP,IDCANCEL,388,348,88,34,body_font,FALSE);
        monitor_dialog_list(dialog,draft,0);return TRUE;
    }
    if(message==WM_ERASEBKGND){RECT r;GetClientRect(dialog,&r);FillRect((HDC)wp,&r,background);return TRUE;}
    if(message==WM_PAINT){
        PAINTSTRUCT ps;HDC dc=BeginPaint(dialog,&ps);
        NovaTokens tok=nova_tokens();
        if(tok.is_apple){
            RECT card1={dpx(12),dpx(10),dpx(484),dpx(244)};
            RECT card2={dpx(12),dpx(252),dpx(484),dpx(336)};
            nova_ui_draw_card(dc,card1,dpi,tok.bg);
            nova_ui_draw_card(dc,card2,dpi,tok.bg);
        }else{
            HBRUSH border=CreateSolidBrush(nova_theme_border());
            if(border){RECT div={dpx(20),dpx(248),dpx(476),dpx(249)};FillRect(dc,&div,border);DeleteObject(border);}
        }
        COLORREF surf=tok.is_apple?tok.panel:tok.bg;
        nova_ui_draw_input_frame(dc,dialog,GetDlgItem(dialog,MD_LIST),dpi,surf,tok.is_apple?tok.input:tok.panel);
        nova_ui_draw_input_frame(dc,dialog,GetDlgItem(dialog,MD_INTERVAL),dpi,surf,tok.input);
        EndPaint(dialog,&ps);return TRUE;
    }
    if(message==WM_MEASUREITEM){
        MEASUREITEMSTRUCT *mi=(MEASUREITEMSTRUCT*)lp;
        if(mi->CtlType==ODT_LISTBOX){mi->itemHeight=dpx(30);return TRUE;}
        if(mi->CtlType==ODT_COMBOBOX){mi->itemHeight=dpx(26);return TRUE;}
    }
    if(message==WM_DRAWITEM){DRAWITEMSTRUCT *d=(DRAWITEMSTRUCT*)lp;return draw_dialog_button(d,d->CtlID==IDOK);}
    if(message==WM_CTLCOLORDLG||message==WM_CTLCOLORSTATIC||message==WM_CTLCOLORBTN||message==WM_CTLCOLOREDIT||message==WM_CTLCOLORLISTBOX){
        INT_PTR res=dialog_ctlcolor(message,wp,lp,MD_HINT_HIDE,MD_HINT_RANGE);if(res)return res;
    }
    if(message==DM_GETDEFID){SetWindowLongPtrW(dialog,DWLP_MSGRESULT,MAKELRESULT(IDOK,DC_HASDEFID));return TRUE;}
    if(message==WM_CLOSE){EndDialog(dialog,IDCANCEL);return TRUE;}
    if(message!=WM_COMMAND||!draft)return FALSE;
    int id=LOWORD(wp),row=(int)SendDlgItemMessageW(dialog,MD_LIST,LB_GETCURSEL,0,0);
    if(id==IDCANCEL){EndDialog(dialog,IDCANCEL);return TRUE;}
    if(id==IDOK){
        BOOL valid=FALSE;UINT interval=GetDlgItemInt(dialog,MD_INTERVAL,&valid,FALSE);
        if(!valid||interval<250||interval>3600000){nova_message_box(dialog,nova_text(L"采样间隔无效：仅支持 250–3600000 毫秒。请修改后重新保存。",L"Invalid sample interval: must be 250–3600000 ms. Adjust the value and save again."),APP_NAME,MB_OK|MB_ICONWARNING);SetFocus(GetDlgItem(dialog,MD_INTERVAL));return TRUE;}
        int columns=(int)SendDlgItemMessageW(dialog,MD_COLUMNS,CB_GETCURSEL,0,0);if(columns<0||columns>2)return TRUE;
        draft->interval=(int)interval;draft->columns=columns+1;EndDialog(dialog,IDOK);return TRUE;
    }
    if(row<0||row>=MON_COUNT)return FALSE;
    if(id==MD_LIST&&HIWORD(wp)==LBN_SELCHANGE){monitor_dialog_attrs(dialog,draft);return TRUE;}
    if(id==MD_UP||id==MD_DOWN){int target=row+(id==MD_UP?-1:1);if(target>=0&&target<MON_COUNT){int kind=draft->order[row];draft->order[row]=draft->order[target];draft->order[target]=kind;monitor_dialog_list(dialog,draft,target);}return TRUE;}
    if(id>=MD_ATTR&&id<MD_ATTR+MON_ATTRS&&HIWORD(wp)==BN_CLICKED){int kind=draft->order[row],a=id-MD_ATTR;if(a<monitor_attrs[kind]){draft->mask[kind]^=1<<a;monitor_dialog_list(dialog,draft,row);SetFocus(GetDlgItem(dialog,id));}return TRUE;}
    return FALSE;
}
static void monitor_settings(void){
    struct {DLGTEMPLATE dialog;WORD menu,window_class,title;} definition={0};
    definition.dialog.style=WS_POPUP|WS_CAPTION|WS_SYSMENU|DS_MODALFRAME|DS_CENTER;
    definition.dialog.cx=280;definition.dialog.cy=240;
    MonitorConfig draft=monitor,previous=monitor;
    INT_PTR result=DialogBoxIndirectParamW(GetModuleHandleW(NULL),&definition.dialog,main_window,monitor_dialog_proc,(LPARAM)&draft);
    if(result!=IDOK)return;
    monitor=draft;
    if(!monitor_save()){monitor=previous;error_message(nova_text(L"无法保存监控配置，原配置已恢复。",L"Unable to save monitor settings; previous settings restored."));return;}
    KillTimer(main_window,STATS_TIMER);SetTimer(main_window,STATS_TIMER,monitor.interval,NULL);
    sample_stats();layout_controls();InvalidateRect(system_dashboard,NULL,FALSE);
}

enum {
    AD_STYLE=4201,AD_THEME,AD_ACCENT,AD_DENSITY,AD_TRANSLUCENT,AD_ANIM,
    AD_UI_FONT,AD_UI_SIZE,AD_UI_MEDIUM,AD_TERM_FONT,AD_TERM_SIZE,AD_WS_ICON_SIZE,AD_FM_ICON_SIZE,
    AD_DOCK_FLOAT,AD_DOCK_FISHEYE,AD_DOCK_FADE,AD_DOCK_SCALE,AD_DOCK_GAP,
    AD_DOCK_EDGE,AD_DOCK_SPEED,AD_DOCK_ANIM_SPD,AD_DOCK_LABELS,
    AD_PREVIEW,AD_RESET,AD_HINT_ZOOM
};
typedef struct AppearanceDraft {
    int theme_style;
    int color_mode;
    BOOL light_theme;
    int accent_preset;
    int ui_density;
    BOOL translucent;
    BOOL anim_enabled;
    wchar_t font_family[32];
    int font_size;
    BOOL font_medium;
    wchar_t terminal_font_family[32];
    int terminal_font_size;
    int workspace_icon_size;
    int files_icon_size;
    NovaDockConfig dock;
} AppearanceDraft;
typedef struct FontEnumList {
    wchar_t names[256][32];
    int count;
    BOOL monospace_only;
} FontEnumList;
static int cmp_font_name(const void *a,const void *b){return _wcsicmp((const wchar_t*)a,(const wchar_t*)b);}
static int CALLBACK enum_font_family_proc(const LOGFONTW *lf,const TEXTMETRICW *tm,DWORD type,LPARAM lp){
    (void)tm;(void)type;
    FontEnumList *list=(FontEnumList*)lp;
    if(!lf||!lf->lfFaceName[0]||lf->lfFaceName[0]==L'@'||lf->lfCharSet==SYMBOL_CHARSET)return 1;
    if(list->monospace_only&&!(lf->lfPitchAndFamily&FIXED_PITCH))return 1;
    for(int i=0;i<list->count;i++)if(!lstrcmpiW(list->names[i],lf->lfFaceName))return 1;
    if(list->count<256)lstrcpynW(list->names[list->count++],lf->lfFaceName,32);
    return 1;
}
static void populate_font_combo(HWND combo,BOOL monospace_only,const wchar_t *current,const wchar_t *fallback){
    FontEnumList *list=calloc(1,sizeof(*list));if(!list)return;
    HDC dc=GetDC(NULL);
    if(dc){LOGFONTW query={0};query.lfCharSet=DEFAULT_CHARSET;list->monospace_only=monospace_only;EnumFontFamiliesExW(dc,&query,enum_font_family_proc,(LPARAM)list,0);ReleaseDC(NULL,dc);}
    if(list->count>1)qsort(list->names,(size_t)list->count,sizeof(list->names[0]),cmp_font_name);
    BOOL has_fallback=FALSE,has_current=FALSE;
    for(int i=0;i<list->count;i++){
        if(!lstrcmpiW(list->names[i],fallback))has_fallback=TRUE;
        if(current&&current[0]&&!lstrcmpiW(list->names[i],current))has_current=TRUE;
    }
    if(!has_fallback&&list->count<256){lstrcpynW(list->names[list->count++],fallback,32);qsort(list->names,(size_t)list->count,sizeof(list->names[0]),cmp_font_name);}
    if(current&&current[0]&&!has_current&&list->count<256){lstrcpynW(list->names[list->count++],current,32);qsort(list->names,(size_t)list->count,sizeof(list->names[0]),cmp_font_name);}
    SendMessageW(combo,CB_RESETCONTENT,0,0);
    int select_index=0;
    for(int i=0;i<list->count;i++){
        SendMessageW(combo,CB_ADDSTRING,0,(LPARAM)list->names[i]);
        if(current&&current[0]&&!lstrcmpiW(list->names[i],current))select_index=i;
    }
    SendMessageW(combo,CB_SETCURSEL,select_index,0);
    free(list);
}
static void select_combo_by_text(HWND combo,const wchar_t *value){
    int n=(int)SendMessageW(combo,CB_GETCOUNT,0,0);
    for(int i=0;i<n;i++){wchar_t item[64];SendMessageW(combo,CB_GETLBTEXT,i,(LPARAM)item);if(!lstrcmpiW(item,value)){SendMessageW(combo,CB_SETCURSEL,i,0);return;}}
}
static const int files_icon_stops[]={16,24,32,40,48,64,80,96,112,128};
static const int dock_scale_stops[]={120,140,160,180,200};
static const int dock_gap_stops[]={6,8,10,12,16,20};
static const int dock_edge_stops[]={36,48,64,80,96};
static const int dock_speed_stops[]={240,360,480,640,800};
static const int dock_anim_stops[]={75,100,125,150,200};
static int stop_index(const int *arr,int count,int val){
    int best=0;for(int i=0;i<count;i++)if(abs(arr[i]-val)<abs(arr[best]-val))best=i;return best;
}
static void appearance_sync_draft(HWND dialog,AppearanceDraft *draft){
    int st=(int)SendDlgItemMessageW(dialog,AD_STYLE,CB_GETCURSEL,0,0);
    if(st>=0&&st<=1)draft->theme_style=st;
    int cm=(int)SendDlgItemMessageW(dialog,AD_THEME,CB_GETCURSEL,0,0);
    if(cm>=0&&cm<=2)draft->color_mode=cm;
    draft->light_theme=nova_resolve_light_theme(draft->color_mode);
    int ac=(int)SendDlgItemMessageW(dialog,AD_ACCENT,CB_GETCURSEL,0,0);
    if(ac>=0&&ac<=6)draft->accent_preset=ac;
    int dn=(int)SendDlgItemMessageW(dialog,AD_DENSITY,CB_GETCURSEL,0,0);
    if(dn>=0&&dn<=2)draft->ui_density=dn;
    draft->translucent=SendDlgItemMessageW(dialog,AD_TRANSLUCENT,BM_GETCHECK,0,0)==BST_CHECKED;
    draft->anim_enabled=SendDlgItemMessageW(dialog,AD_ANIM,BM_GETCHECK,0,0)==BST_CHECKED;

    int ui_idx=(int)SendDlgItemMessageW(dialog,AD_UI_FONT,CB_GETCURSEL,0,0);
    if(ui_idx>=0)SendDlgItemMessageW(dialog,AD_UI_FONT,CB_GETLBTEXT,ui_idx,(LPARAM)draft->font_family);
    int ui_sz=(int)SendDlgItemMessageW(dialog,AD_UI_SIZE,CB_GETCURSEL,0,0);
    if(ui_sz>=0&&ui_sz<=NOVA_UI_FONT_MAX-NOVA_UI_FONT_MIN)draft->font_size=NOVA_UI_FONT_MIN+ui_sz;
    draft->font_medium=SendDlgItemMessageW(dialog,AD_UI_MEDIUM,BM_GETCHECK,0,0)==BST_CHECKED;
    int tm_idx=(int)SendDlgItemMessageW(dialog,AD_TERM_FONT,CB_GETCURSEL,0,0);
    if(tm_idx>=0)SendDlgItemMessageW(dialog,AD_TERM_FONT,CB_GETLBTEXT,tm_idx,(LPARAM)draft->terminal_font_family);
    int tm_sz=(int)SendDlgItemMessageW(dialog,AD_TERM_SIZE,CB_GETCURSEL,0,0);
    if(tm_sz>=0&&tm_sz<=NOVA_TERM_FONT_MAX-NOVA_TERM_FONT_MIN)draft->terminal_font_size=NOVA_TERM_FONT_MIN+tm_sz;
    int ws_sz=(int)SendDlgItemMessageW(dialog,AD_WS_ICON_SIZE,CB_GETCURSEL,0,0);
    if(ws_sz>=0){int val=NOVA_WORKSPACE_ICON_MIN+ws_sz*NOVA_WORKSPACE_ICON_STEP;if(val<=NOVA_WORKSPACE_ICON_MAX)draft->workspace_icon_size=val;}
    int fm_sz=(int)SendDlgItemMessageW(dialog,AD_FM_ICON_SIZE,CB_GETCURSEL,0,0);
    if(fm_sz>=0&&fm_sz<(int)(sizeof(files_icon_stops)/sizeof(files_icon_stops[0])))draft->files_icon_size=files_icon_stops[fm_sz];

    draft->dock.floating=SendDlgItemMessageW(dialog,AD_DOCK_FLOAT,BM_GETCHECK,0,0)==BST_CHECKED;
    draft->dock.fisheye=SendDlgItemMessageW(dialog,AD_DOCK_FISHEYE,BM_GETCHECK,0,0)==BST_CHECKED;
    draft->dock.edge_fade=SendDlgItemMessageW(dialog,AD_DOCK_FADE,BM_GETCHECK,0,0)==BST_CHECKED;
    draft->dock.anim_enabled=draft->anim_enabled;
    draft->dock.icon_size=clamp_int(draft->workspace_icon_size,28,48);
    int sc=(int)SendDlgItemMessageW(dialog,AD_DOCK_SCALE,CB_GETCURSEL,0,0);
    if(sc>=0&&sc<5)draft->dock.max_scale_pct=dock_scale_stops[sc];
    int gp=(int)SendDlgItemMessageW(dialog,AD_DOCK_GAP,CB_GETCURSEL,0,0);
    if(gp>=0&&gp<6)draft->dock.icon_gap=dock_gap_stops[gp];
    int ez=(int)SendDlgItemMessageW(dialog,AD_DOCK_EDGE,CB_GETCURSEL,0,0);
    if(ez>=0&&ez<5)draft->dock.edge_zone=dock_edge_stops[ez];
    int sp=(int)SendDlgItemMessageW(dialog,AD_DOCK_SPEED,CB_GETCURSEL,0,0);
    if(sp>=0&&sp<5)draft->dock.scroll_speed=dock_speed_stops[sp];
    int asp=(int)SendDlgItemMessageW(dialog,AD_DOCK_ANIM_SPD,CB_GETCURSEL,0,0);
    if(asp>=0&&asp<5)draft->dock.anim_speed_pct=dock_anim_stops[asp];
    int lb=(int)SendDlgItemMessageW(dialog,AD_DOCK_LABELS,CB_GETCURSEL,0,0);
    if(lb>=0&&lb<=2)draft->dock.label_mode=lb;

    InvalidateRect(GetDlgItem(dialog,AD_PREVIEW),NULL,FALSE);
}
static void appearance_draw_preview(DRAWITEMSTRUCT *draw,const AppearanceDraft *draft){
    HDC dc=draw->hDC;RECT r=draw->rcItem;
    NovaTokens tok=nova_tokens_for(draft->theme_style,draft->light_theme,draft->accent_preset,draft->ui_density,draft->translucent,draft->anim_enabled);
    HBRUSH bg=CreateSolidBrush(tok.bg),border=CreateSolidBrush(tok.border);
    if(bg){FillRect(dc,&r,bg);DeleteObject(bg);}
    HFONT title_f=nova_create_ui_font_spec(dpi,16,FW_SEMIBOLD,draft->font_family,draft->font_size,draft->font_medium);
    HFONT body_f=nova_create_ui_font_spec(dpi,14,FW_NORMAL,draft->font_family,draft->font_size,draft->font_medium);
    HFONT small_f=nova_create_ui_font_spec(dpi,12,FW_NORMAL,draft->font_family,draft->font_size,draft->font_medium);
    HFONT use_title=title_f?title_f:body_font,use_body=body_f?body_f:body_font,use_small=small_f?small_f:small_font;

    RECT dock_r={r.left+px(10),r.top+px(8),r.right-px(10),r.top+px(44)};
    if(tok.is_apple){
        RECT bar_r={r.left+px(1),r.top+px(1),r.right-px(1),r.top+px(20)};
        nova_draw_vgradient_gdi(dc,bar_r,tok.titlebar,tok.titlebar_bottom);
        COLORREF tl_c[3]={RGB(255,95,87),RGB(254,188,46),RGB(40,200,64)};
        for(int t=0;t<3;t++){
            nova_draw_rounded_box(dc,box(bar_r.left+px(8+t*11),bar_r.top+px(5),px(7),px(7)),px(4),tok.titlebar,tl_c[t],tl_c[t],FALSE);
        }
        dock_r=(RECT){r.left+px(40),r.top+px(24),r.right-px(40),r.top+px(56)};
        nova_draw_rounded_box(dc,dock_r,px(tok.dock_radius),tok.bg,tok.dock_bg,tok.border,TRUE);
        int ix=dock_r.left+px(14),iy=(dock_r.top+dock_r.bottom)/2;
        COLORREF dot_colors[]={tok.accent,RGB(52,199,89),RGB(255,159,10),RGB(175,82,222),RGB(90,200,250)};
        for(int k=0;k<5;k++){
            int sz=k==2&&draft->dock.fisheye?px(20):px(15);
            nova_draw_rounded_box(dc,box(ix,iy-sz/2,sz,sz),px(4),tok.dock_bg,dot_colors[k],tok.border,FALSE);
            ix+=sz+px(7);
        }
        RECT pane={r.left+px(10),r.top+px(62),r.right-px(10),r.bottom-px(8)};
        nova_draw_rounded_box(dc,pane,px(tok.pane_radius),tok.bg,tok.panel,tok.accent,TRUE);
        RECT hdr={pane.left+1,pane.top+1,pane.right-1,pane.top+px(24)};
        HBRUSH hb=CreateSolidBrush(tok.pane_header);if(hb){FillRect(dc,&hdr,hb);DeleteObject(hb);}
        RECT tab_pill={pane.left+px(10),pane.top+px(4),pane.left+px(90),pane.top+px(20)};
        nova_draw_rounded_box(dc,tab_pill,px(5),tok.pane_header,tok.tab_active_bg,tok.border,TRUE);
        text(dc,nova_text(L"Apple macOS 风格预览  AaBbCc 123",L"Apple macOS Preview  AaBbCc 123"),
             box(pane.left+px(100),pane.top+px(2),pane.right-pane.left-px(112),px(22)),use_title,tok.text,DT_LEFT|DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS);
        wchar_t meta[180];
        swprintf(meta,180,nova_text(L"Apple · 缩放 %.1fx · 边缘 %d px · %ls %d px",L"Apple · %.1fx · Edge %d px · %ls %d px"),
                 draft->dock.max_scale_pct/100.0,draft->dock.edge_zone,draft->font_family,draft->font_size);
        text(dc,meta,box(pane.left+px(12),pane.top+px(28),pane.right-pane.left-px(24),px(20)),use_small,tok.muted,DT_LEFT|DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS);
    }else{
        nova_draw_rounded_box(dc,dock_r,px(tok.dock_radius),tok.bg,tok.dock_bg,tok.border,TRUE);
        int ix=dock_r.left+px(16),iy=(dock_r.top+dock_r.bottom)/2;
        COLORREF dot_colors[]={tok.accent,RGB(52,199,89),RGB(255,159,10),RGB(175,82,222),RGB(90,200,250)};
        for(int k=0;k<5;k++){
            int sz=k==2&&draft->dock.fisheye?px(22):px(16);
            nova_draw_rounded_box(dc,box(ix,iy-sz/2,sz,sz),px(4),tok.dock_bg,dot_colors[k],tok.border,FALSE);
            ix+=sz+px(8);
        }
        RECT launch_p={dock_r.right-px(58),iy-px(11),dock_r.right-px(36),iy+px(11)};
        nova_draw_rounded_box(dc,launch_p,px(11),tok.dock_bg,tok.accent,tok.accent,FALSE);
        RECT clover_p={dock_r.right-px(30),iy-px(11),dock_r.right-px(8),iy+px(11)};
        nova_draw_rounded_box(dc,clover_p,px(6),tok.dock_bg,tok.button,tok.border,TRUE);

        RECT pane={r.left+px(10),r.top+px(52),r.right-px(10),r.bottom-px(8)};
        nova_draw_rounded_box(dc,pane,px(tok.pane_radius),tok.bg,tok.panel,tok.accent,TRUE);
        text(dc,nova_text(L"经典风格 · 四窗格工作区预览  AaBbCc 123",L"Theme & Dock Preview  AaBbCc 123"),
             box(pane.left+px(12),pane.top+px(8),pane.right-pane.left-px(24),px(24)),use_title,tok.text,DT_LEFT|DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS);
        wchar_t meta[180];
        swprintf(meta,180,nova_text(L"经典 · 缩放 %.1fx · 边缘 %d px · %ls %d px",L"Classic · %.1fx · Edge %d px · %ls %d px"),
                 draft->dock.max_scale_pct/100.0,draft->dock.edge_zone,draft->font_family,draft->font_size);
        text(dc,meta,box(pane.left+px(12),pane.top+px(34),pane.right-pane.left-px(24),px(20)),use_small,tok.muted,DT_LEFT|DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS);
    }
    (void)use_body;
    if(border){FrameRect(dc,&r,border);DeleteObject(border);}
    if(title_f)DeleteObject(title_f);
    if(body_f)DeleteObject(body_f);
    if(small_f)DeleteObject(small_f);
}
static INT_PTR CALLBACK appearance_dialog_proc(HWND dialog,UINT message,WPARAM wp,LPARAM lp){
    AppearanceDraft *draft=(AppearanceDraft*)GetWindowLongPtrW(dialog,DWLP_USER);
    if(message==WM_INITDIALOG){
        draft=(AppearanceDraft*)lp;SetWindowLongPtrW(dialog,DWLP_USER,(LONG_PTR)draft);
        SetWindowTextW(dialog,nova_text(L"外观主题与动态 Dock 设置",L"Appearance, theme & dynamic Dock settings"));
        dialog_frame_init(dialog,760,552);

        /* Left column: Theme & Typography */
        dialog_control(dialog,L"STATIC",nova_text(L"界面主题",L"Theme style"),0,-1,20,20,90,20,body_font);
        HWND st_cb=dialog_control(dialog,L"COMBOBOX",L"",WS_TABSTOP|CBS_DROPDOWNLIST|WS_VSCROLL,AD_STYLE,116,16,252,120,body_font);
        SendMessageW(st_cb,CB_ADDSTRING,0,(LPARAM)nova_text(L"原有默认主题",L"Classic Default"));
        SendMessageW(st_cb,CB_ADDSTRING,0,(LPARAM)nova_text(L"Apple 风格",L"Apple Style"));
        SendMessageW(st_cb,CB_SETCURSEL,draft->theme_style,0);

        dialog_control(dialog,L"STATIC",nova_text(L"明暗模式",L"Color mode"),0,-1,20,54,90,20,body_font);
        HWND cm_cb=dialog_control(dialog,L"COMBOBOX",L"",WS_TABSTOP|CBS_DROPDOWNLIST|WS_VSCROLL,AD_THEME,116,50,252,120,body_font);
        SendMessageW(cm_cb,CB_ADDSTRING,0,(LPARAM)nova_text(L"深色",L"Dark"));
        SendMessageW(cm_cb,CB_ADDSTRING,0,(LPARAM)nova_text(L"浅色",L"Light"));
        SendMessageW(cm_cb,CB_ADDSTRING,0,(LPARAM)nova_text(L"跟随系统",L"Follow system"));
        SendMessageW(cm_cb,CB_SETCURSEL,draft->color_mode,0);

        dialog_control(dialog,L"STATIC",nova_text(L"强调色",L"Accent"),0,-1,20,88,90,20,body_font);
        HWND ac_cb=dialog_control(dialog,L"COMBOBOX",L"",WS_TABSTOP|CBS_DROPDOWNLIST|WS_VSCROLL,AD_ACCENT,116,84,122,160,body_font);
        const wchar_t *ac_zh[]={L"主题默认",L"Apple 蓝",L"靛蓝",L"紫罗兰",L"翡翠绿",L"活力橙",L"石墨灰"};
        const wchar_t *ac_en[]={L"Default",L"Blue",L"Indigo",L"Purple",L"Green",L"Orange",L"Graphite"};
        for(int i=0;i<7;i++)SendMessageW(ac_cb,CB_ADDSTRING,0,(LPARAM)(nova_english?ac_en[i]:ac_zh[i]));
        SendMessageW(ac_cb,CB_SETCURSEL,draft->accent_preset,0);

        dialog_control(dialog,L"STATIC",nova_text(L"密度",L"Density"),0,-1,246,88,44,20,body_font);
        HWND dn_cb=dialog_control(dialog,L"COMBOBOX",L"",WS_TABSTOP|CBS_DROPDOWNLIST|WS_VSCROLL,AD_DENSITY,294,84,74,120,body_font);
        SendMessageW(dn_cb,CB_ADDSTRING,0,(LPARAM)nova_text(L"紧凑",L"Compact"));
        SendMessageW(dn_cb,CB_ADDSTRING,0,(LPARAM)nova_text(L"标准",L"Standard"));
        SendMessageW(dn_cb,CB_ADDSTRING,0,(LPARAM)nova_text(L"舒适",L"Comfy"));
        SendMessageW(dn_cb,CB_SETCURSEL,draft->ui_density,0);

        HWND tr_chk=dialog_control(dialog,L"BUTTON",nova_text(L"透明磨砂效果",L"Translucent glass"),WS_TABSTOP|BS_AUTOCHECKBOX,AD_TRANSLUCENT,20,122,168,24,body_font);
        SendMessageW(tr_chk,BM_SETCHECK,draft->translucent?BST_CHECKED:BST_UNCHECKED,0);
        HWND an_chk=dialog_control(dialog,L"BUTTON",nova_text(L"启用流畅动画",L"Smooth animations"),WS_TABSTOP|BS_AUTOCHECKBOX,AD_ANIM,200,122,168,24,body_font);
        SendMessageW(an_chk,BM_SETCHECK,draft->anim_enabled?BST_CHECKED:BST_UNCHECKED,0);

        dialog_control(dialog,L"STATIC",nova_text(L"界面字体",L"UI font"),0,-1,20,158,90,20,body_font);
        HWND ui_font_cb=dialog_control(dialog,L"COMBOBOX",L"",WS_TABSTOP|CBS_DROPDOWNLIST|WS_VSCROLL,AD_UI_FONT,116,154,252,220,body_font);
        populate_font_combo(ui_font_cb,FALSE,draft->font_family,NOVA_FONT_FAMILY_DEFAULT);

        dialog_control(dialog,L"STATIC",nova_text(L"界面字号",L"UI size"),0,-1,20,192,90,20,body_font);
        HWND ui_size_cb=dialog_control(dialog,L"COMBOBOX",L"",WS_TABSTOP|CBS_DROPDOWNLIST|WS_VSCROLL,AD_UI_SIZE,116,188,122,200,body_font);
        for(int s=NOVA_UI_FONT_MIN;s<=NOVA_UI_FONT_MAX;s++){wchar_t label[32];swprintf(label,32,s==NOVA_UI_FONT_DEFAULT?nova_text(L"%d px（默认）",L"%d px (default)"):L"%d px",s);SendMessageW(ui_size_cb,CB_ADDSTRING,0,(LPARAM)label);}
        SendMessageW(ui_size_cb,CB_SETCURSEL,draft->font_size-NOVA_UI_FONT_MIN,0);
        HWND med=dialog_control(dialog,L"BUTTON",nova_text(L"适度加粗",L"Medium"),WS_TABSTOP|BS_AUTOCHECKBOX,AD_UI_MEDIUM,248,189,120,24,body_font);
        SendMessageW(med,BM_SETCHECK,draft->font_medium?BST_CHECKED:BST_UNCHECKED,0);

        dialog_control(dialog,L"STATIC",nova_text(L"终端字体",L"Term font"),0,-1,20,226,90,20,body_font);
        HWND term_font_cb=dialog_control(dialog,L"COMBOBOX",L"",WS_TABSTOP|CBS_DROPDOWNLIST|WS_VSCROLL,AD_TERM_FONT,116,222,252,220,body_font);
        populate_font_combo(term_font_cb,TRUE,draft->terminal_font_family,NOVA_TERM_FONT_FAMILY_DEFAULT);

        dialog_control(dialog,L"STATIC",nova_text(L"终端字号",L"Term size"),0,-1,20,260,90,20,body_font);
        HWND term_size_cb=dialog_control(dialog,L"COMBOBOX",L"",WS_TABSTOP|CBS_DROPDOWNLIST|WS_VSCROLL,AD_TERM_SIZE,116,256,104,200,body_font);
        for(int s=NOVA_TERM_FONT_MIN;s<=NOVA_TERM_FONT_MAX;s++){wchar_t label[32];swprintf(label,32,L"%d px",s);SendMessageW(term_size_cb,CB_ADDSTRING,0,(LPARAM)label);}
        SendMessageW(term_size_cb,CB_SETCURSEL,draft->terminal_font_size-NOVA_TERM_FONT_MIN,0);

        dialog_control(dialog,L"STATIC",nova_text(L"目录图标",L"Files icon"),0,-1,228,260,64,20,body_font);
        HWND fm_icon_cb=dialog_control(dialog,L"COMBOBOX",L"",WS_TABSTOP|CBS_DROPDOWNLIST|WS_VSCROLL,AD_FM_ICON_SIZE,294,256,74,200,body_font);
        for(unsigned i=0;i<sizeof(files_icon_stops)/sizeof(files_icon_stops[0]);i++){wchar_t label[32];swprintf(label,32,L"%d px",files_icon_stops[i]);SendMessageW(fm_icon_cb,CB_ADDSTRING,0,(LPARAM)label);}
        SendMessageW(fm_icon_cb,CB_SETCURSEL,stop_index(files_icon_stops,(int)(sizeof(files_icon_stops)/sizeof(files_icon_stops[0])),draft->files_icon_size),0);

        dialog_control(dialog,L"STATIC",nova_text(L"默认图标",L"Dock icon"),0,-1,20,294,90,20,body_font);
        HWND ws_icon_cb=dialog_control(dialog,L"COMBOBOX",L"",WS_TABSTOP|CBS_DROPDOWNLIST|WS_VSCROLL,AD_WS_ICON_SIZE,116,290,122,200,body_font);
        for(int s=NOVA_WORKSPACE_ICON_MIN;s<=NOVA_WORKSPACE_ICON_MAX;s+=NOVA_WORKSPACE_ICON_STEP){wchar_t label[32];swprintf(label,32,s==NOVA_WORKSPACE_ICON_DEFAULT?nova_text(L"%d px（默认）",L"%d px (default)"):L"%d px",s);SendMessageW(ws_icon_cb,CB_ADDSTRING,0,(LPARAM)label);}
        SendMessageW(ws_icon_cb,CB_SETCURSEL,(draft->workspace_icon_size-NOVA_WORKSPACE_ICON_MIN)/NOVA_WORKSPACE_ICON_STEP,0);

        /* Right column: Dynamic Dock settings */
        HWND fl_chk=dialog_control(dialog,L"BUTTON",nova_text(L"启用 Dock 悬浮展开",L"Enable floating Dock"),WS_TABSTOP|BS_AUTOCHECKBOX,AD_DOCK_FLOAT,400,18,170,24,body_font);
        SendMessageW(fl_chk,BM_SETCHECK,draft->dock.floating?BST_CHECKED:BST_UNCHECKED,0);
        HWND fi_chk=dialog_control(dialog,L"BUTTON",nova_text(L"启用鱼眼放大",L"Fisheye zoom"),WS_TABSTOP|BS_AUTOCHECKBOX,AD_DOCK_FISHEYE,576,18,164,24,body_font);
        SendMessageW(fi_chk,BM_SETCHECK,draft->dock.fisheye?BST_CHECKED:BST_UNCHECKED,0);
        HWND fd_chk=dialog_control(dialog,L"BUTTON",nova_text(L"显示边缘渐隐提示",L"Show edge fade cue"),WS_TABSTOP|BS_AUTOCHECKBOX,AD_DOCK_FADE,400,48,340,24,body_font);
        SendMessageW(fd_chk,BM_SETCHECK,draft->dock.edge_fade?BST_CHECKED:BST_UNCHECKED,0);

        dialog_control(dialog,L"STATIC",nova_text(L"最大放大倍率",L"Max zoom"),0,-1,400,88,116,20,body_font);
        HWND sc_cb=dialog_control(dialog,L"COMBOBOX",L"",WS_TABSTOP|CBS_DROPDOWNLIST|WS_VSCROLL,AD_DOCK_SCALE,520,84,220,160,body_font);
        for(int i=0;i<5;i++){wchar_t b[24];swprintf(b,24,L"%.1fx",dock_scale_stops[i]/100.0);SendMessageW(sc_cb,CB_ADDSTRING,0,(LPARAM)b);}
        SendMessageW(sc_cb,CB_SETCURSEL,stop_index(dock_scale_stops,5,draft->dock.max_scale_pct),0);

        dialog_control(dialog,L"STATIC",nova_text(L"图标间距",L"Icon gap"),0,-1,400,122,116,20,body_font);
        HWND gp_cb=dialog_control(dialog,L"COMBOBOX",L"",WS_TABSTOP|CBS_DROPDOWNLIST|WS_VSCROLL,AD_DOCK_GAP,520,118,220,160,body_font);
        for(int i=0;i<6;i++){wchar_t b[24];swprintf(b,24,L"%d px",dock_gap_stops[i]);SendMessageW(gp_cb,CB_ADDSTRING,0,(LPARAM)b);}
        SendMessageW(gp_cb,CB_SETCURSEL,stop_index(dock_gap_stops,6,draft->dock.icon_gap),0);

        dialog_control(dialog,L"STATIC",nova_text(L"边缘感应范围",L"Edge zone"),0,-1,400,156,116,20,body_font);
        HWND ez_cb=dialog_control(dialog,L"COMBOBOX",L"",WS_TABSTOP|CBS_DROPDOWNLIST|WS_VSCROLL,AD_DOCK_EDGE,520,152,220,160,body_font);
        for(int i=0;i<5;i++){wchar_t b[24];swprintf(b,24,L"%d px",dock_edge_stops[i]);SendMessageW(ez_cb,CB_ADDSTRING,0,(LPARAM)b);}
        SendMessageW(ez_cb,CB_SETCURSEL,stop_index(dock_edge_stops,5,draft->dock.edge_zone),0);

        dialog_control(dialog,L"STATIC",nova_text(L"最大滚动速度",L"Scroll speed"),0,-1,400,190,116,20,body_font);
        HWND sp_cb=dialog_control(dialog,L"COMBOBOX",L"",WS_TABSTOP|CBS_DROPDOWNLIST|WS_VSCROLL,AD_DOCK_SPEED,520,186,220,160,body_font);
        for(int i=0;i<5;i++){wchar_t b[24];swprintf(b,24,L"%d px/s",dock_speed_stops[i]);SendMessageW(sp_cb,CB_ADDSTRING,0,(LPARAM)b);}
        SendMessageW(sp_cb,CB_SETCURSEL,stop_index(dock_speed_stops,5,draft->dock.scroll_speed),0);

        dialog_control(dialog,L"STATIC",nova_text(L"动画速度",L"Anim speed"),0,-1,400,224,116,20,body_font);
        HWND asp_cb=dialog_control(dialog,L"COMBOBOX",L"",WS_TABSTOP|CBS_DROPDOWNLIST|WS_VSCROLL,AD_DOCK_ANIM_SPD,520,220,220,160,body_font);
        for(int i=0;i<5;i++){wchar_t b[24];swprintf(b,24,L"%d%%",dock_anim_stops[i]);SendMessageW(asp_cb,CB_ADDSTRING,0,(LPARAM)b);}
        SendMessageW(asp_cb,CB_SETCURSEL,stop_index(dock_anim_stops,5,draft->dock.anim_speed_pct),0);

        dialog_control(dialog,L"STATIC",nova_text(L"应用名称显示",L"App labels"),0,-1,400,258,116,20,body_font);
        HWND lb_cb=dialog_control(dialog,L"COMBOBOX",L"",WS_TABSTOP|CBS_DROPDOWNLIST|WS_VSCROLL,AD_DOCK_LABELS,520,254,220,140,body_font);
        SendMessageW(lb_cb,CB_ADDSTRING,0,(LPARAM)nova_text(L"仅悬停显示",L"Show on hover"));
        SendMessageW(lb_cb,CB_ADDSTRING,0,(LPARAM)nova_text(L"始终显示",L"Always show"));
        SendMessageW(lb_cb,CB_ADDSTRING,0,(LPARAM)nova_text(L"不显示",L"Never show"));
        SendMessageW(lb_cb,CB_SETCURSEL,draft->dock.label_mode,0);

        dialog_control(dialog,L"STATIC",nova_text(L"实时预览",L"Live preview"),0,-1,20,342,120,18,body_font);
        dialog_control(dialog,L"STATIC",nova_text(L"Ctrl + 滚轮也可缩放图标",L"Ctrl+Wheel also zooms icons"),SS_RIGHT,AD_HINT_ZOOM,420,342,320,18,small_font);
        dialog_control(dialog,L"STATIC",L"",SS_OWNERDRAW,AD_PREVIEW,20,366,720,122,body_font);
        dialog_control_ex(dialog,L"BUTTON",nova_text(L"恢复默认",L"Reset defaults"),WS_TABSTOP,AD_RESET,20,502,118,34,body_font,FALSE);
        dialog_control_ex(dialog,L"BUTTON",nova_text(L"保存",L"Save"),WS_TABSTOP|BS_DEFPUSHBUTTON,IDOK,556,502,88,34,body_font,FALSE);
        dialog_control_ex(dialog,L"BUTTON",nova_text(L"取消",L"Cancel"),WS_TABSTOP,IDCANCEL,652,502,88,34,body_font,FALSE);
        return TRUE;
    }
    if(message==WM_ERASEBKGND){RECT r;GetClientRect(dialog,&r);FillRect((HDC)wp,&r,background);return TRUE;}
    if(message==WM_PAINT){
        PAINTSTRUCT ps;HDC dc=BeginPaint(dialog,&ps);
        NovaTokens tok=nova_tokens();
        if(tok.is_apple){
            RECT left_card={dpx(12),dpx(10),dpx(376),dpx(326)};
            RECT right_card={dpx(388),dpx(10),dpx(748),dpx(326)};
            RECT prev_card={dpx(12),dpx(334),dpx(748),dpx(494)};
            nova_ui_draw_card(dc,left_card,dpi,tok.bg);
            nova_ui_draw_card(dc,right_card,dpi,tok.bg);
            nova_ui_draw_card(dc,prev_card,dpi,tok.bg);
        }else{
            HBRUSH border=CreateSolidBrush(nova_theme_border());
            if(border){
                RECT vdiv={dpx(384),dpx(18),dpx(385),dpx(322)};FillRect(dc,&vdiv,border);
                RECT hdiv={dpx(20),dpx(330),dpx(740),dpx(331)};FillRect(dc,&hdiv,border);
                DeleteObject(border);
            }
        }
        EndPaint(dialog,&ps);return TRUE;
    }
    if(message==WM_MEASUREITEM){
        MEASUREITEMSTRUCT *mi=(MEASUREITEMSTRUCT*)lp;
        if(mi->CtlType==ODT_COMBOBOX){mi->itemHeight=dpx(26);return TRUE;}
    }
    if(message==WM_CTLCOLORDLG||message==WM_CTLCOLORSTATIC||message==WM_CTLCOLORBTN||message==WM_CTLCOLOREDIT||message==WM_CTLCOLORLISTBOX){
        INT_PTR res=dialog_ctlcolor(message,wp,lp,AD_HINT_ZOOM,-1);if(res)return res;
    }
    if(message==DM_GETDEFID){SetWindowLongPtrW(dialog,DWLP_MSGRESULT,MAKELRESULT(IDOK,DC_HASDEFID));return TRUE;}
    if(message==WM_CLOSE){EndDialog(dialog,IDCANCEL);return TRUE;}
    if(message==WM_DRAWITEM&&draft){
        DRAWITEMSTRUCT *d=(DRAWITEMSTRUCT*)lp;
        if(d->CtlID==AD_PREVIEW){appearance_draw_preview(d,draft);return TRUE;}
        return draw_dialog_button(d,d->CtlID==IDOK);
    }
    if(message!=WM_COMMAND||!draft)return FALSE;
    int id=LOWORD(wp);
    if(id==IDCANCEL){EndDialog(dialog,IDCANCEL);return TRUE;}
    if(id==IDOK){appearance_sync_draft(dialog,draft);EndDialog(dialog,IDOK);return TRUE;}
    if(id==AD_RESET){
        draft->theme_style=NOVA_THEME_APPLE;draft->color_mode=NOVA_COLOR_LIGHT;draft->light_theme=TRUE;
        draft->accent_preset=NOVA_ACCENT_DEFAULT;draft->ui_density=NOVA_DENSITY_STANDARD;
        draft->translucent=TRUE;draft->anim_enabled=TRUE;
        lstrcpyW(draft->font_family,NOVA_FONT_FAMILY_DEFAULT);draft->font_size=NOVA_UI_FONT_DEFAULT;draft->font_medium=FALSE;
        lstrcpyW(draft->terminal_font_family,NOVA_TERM_FONT_FAMILY_DEFAULT);draft->terminal_font_size=NOVA_TERM_FONT_DEFAULT;
        draft->workspace_icon_size=NOVA_WORKSPACE_ICON_DEFAULT;draft->files_icon_size=NOVA_FILES_ICON_DEFAULT;
        draft->dock=nova_dock_default_config();
        SendDlgItemMessageW(dialog,AD_STYLE,CB_SETCURSEL,draft->theme_style,0);
        SendDlgItemMessageW(dialog,AD_THEME,CB_SETCURSEL,draft->color_mode,0);
        SendDlgItemMessageW(dialog,AD_ACCENT,CB_SETCURSEL,draft->accent_preset,0);
        SendDlgItemMessageW(dialog,AD_DENSITY,CB_SETCURSEL,draft->ui_density,0);
        SendDlgItemMessageW(dialog,AD_TRANSLUCENT,BM_SETCHECK,BST_CHECKED,0);
        SendDlgItemMessageW(dialog,AD_ANIM,BM_SETCHECK,BST_CHECKED,0);
        select_combo_by_text(GetDlgItem(dialog,AD_UI_FONT),draft->font_family);
        SendDlgItemMessageW(dialog,AD_UI_SIZE,CB_SETCURSEL,draft->font_size-NOVA_UI_FONT_MIN,0);
        SendDlgItemMessageW(dialog,AD_UI_MEDIUM,BM_SETCHECK,BST_UNCHECKED,0);
        select_combo_by_text(GetDlgItem(dialog,AD_TERM_FONT),draft->terminal_font_family);
        SendDlgItemMessageW(dialog,AD_TERM_SIZE,CB_SETCURSEL,draft->terminal_font_size-NOVA_TERM_FONT_MIN,0);
        SendDlgItemMessageW(dialog,AD_WS_ICON_SIZE,CB_SETCURSEL,(draft->workspace_icon_size-NOVA_WORKSPACE_ICON_MIN)/NOVA_WORKSPACE_ICON_STEP,0);
        SendDlgItemMessageW(dialog,AD_FM_ICON_SIZE,CB_SETCURSEL,stop_index(files_icon_stops,10,draft->files_icon_size),0);
        SendDlgItemMessageW(dialog,AD_DOCK_FLOAT,BM_SETCHECK,BST_CHECKED,0);
        SendDlgItemMessageW(dialog,AD_DOCK_FISHEYE,BM_SETCHECK,BST_CHECKED,0);
        SendDlgItemMessageW(dialog,AD_DOCK_FADE,BM_SETCHECK,BST_CHECKED,0);
        SendDlgItemMessageW(dialog,AD_DOCK_SCALE,CB_SETCURSEL,stop_index(dock_scale_stops,5,draft->dock.max_scale_pct),0);
        SendDlgItemMessageW(dialog,AD_DOCK_GAP,CB_SETCURSEL,stop_index(dock_gap_stops,6,draft->dock.icon_gap),0);
        SendDlgItemMessageW(dialog,AD_DOCK_EDGE,CB_SETCURSEL,stop_index(dock_edge_stops,5,draft->dock.edge_zone),0);
        SendDlgItemMessageW(dialog,AD_DOCK_SPEED,CB_SETCURSEL,stop_index(dock_speed_stops,5,draft->dock.scroll_speed),0);
        SendDlgItemMessageW(dialog,AD_DOCK_ANIM_SPD,CB_SETCURSEL,stop_index(dock_anim_stops,5,draft->dock.anim_speed_pct),0);
        SendDlgItemMessageW(dialog,AD_DOCK_LABELS,CB_SETCURSEL,draft->dock.label_mode,0);
        InvalidateRect(GetDlgItem(dialog,AD_PREVIEW),NULL,FALSE);return TRUE;
    }
    if(HIWORD(wp)==CBN_SELCHANGE||HIWORD(wp)==BN_CLICKED){appearance_sync_draft(dialog,draft);return TRUE;}
    return FALSE;
}
static void appearance_settings(void){
    struct {DLGTEMPLATE dialog;WORD menu,window_class,title;} definition={0};
    definition.dialog.style=WS_POPUP|WS_CAPTION|WS_SYSMENU|DS_MODALFRAME|DS_CENTER;
    definition.dialog.cx=440;definition.dialog.cy=320;
    AppearanceDraft draft={0};
    draft.theme_style=nova_theme_style;draft.color_mode=nova_color_mode;draft.light_theme=nova_light_theme;
    draft.accent_preset=nova_accent_preset;draft.ui_density=nova_ui_density;
    draft.translucent=nova_translucent_effects;draft.anim_enabled=nova_animation_enabled;
    lstrcpynW(draft.font_family,nova_ui_font_name(),32);
    draft.font_size=nova_ui_font_size();
    draft.font_medium=nova_font_medium;
    lstrcpynW(draft.terminal_font_family,nova_terminal_font_name(),32);
    draft.terminal_font_size=nova_terminal_font_size_value();
    draft.workspace_icon_size=nova_workspace_icon_size_value();
    draft.files_icon_size=nova_files_icon_size_value();
    draft.dock=dock_cfg;
    AppearanceDraft previous=draft;
    INT_PTR result=DialogBoxIndirectParamW(GetModuleHandleW(NULL),&definition.dialog,main_window,appearance_dialog_proc,(LPARAM)&draft);
    if(result!=IDOK)return;
    BOOL theme_changed=(draft.theme_style!=previous.theme_style||draft.color_mode!=previous.color_mode||
                        draft.accent_preset!=previous.accent_preset||draft.ui_density!=previous.ui_density||
                        draft.translucent!=previous.translucent||draft.anim_enabled!=previous.anim_enabled);
    BOOL font_changed=lstrcmpW(draft.font_family,previous.font_family)!=0||draft.font_size!=previous.font_size||draft.font_medium!=previous.font_medium||lstrcmpW(draft.terminal_font_family,previous.terminal_font_family)!=0||draft.terminal_font_size!=previous.terminal_font_size;
    BOOL ws_icon_changed=draft.workspace_icon_size!=previous.workspace_icon_size;
    BOOL files_icon_changed=draft.files_icon_size!=previous.files_icon_size;
    BOOL dock_changed=memcmp(&draft.dock,&previous.dock,sizeof(draft.dock))!=0;
    if(!theme_changed&&!font_changed&&!ws_icon_changed&&!files_icon_changed&&!dock_changed)return;

    lstrcpynW(nova_font_family,draft.font_family,32);
    nova_font_size=draft.font_size;nova_font_medium=draft.font_medium;
    lstrcpynW(nova_terminal_font_family,draft.terminal_font_family,32);
    nova_terminal_font_size=draft.terminal_font_size;
    nova_workspace_icon_size=draft.workspace_icon_size;
    nova_files_icon_size=draft.files_icon_size;
    dock_cfg=draft.dock;
    nova_theme_style=draft.theme_style;nova_color_mode=draft.color_mode;nova_light_theme=draft.light_theme;
    nova_accent_preset=draft.accent_preset;nova_ui_density=draft.ui_density;
    nova_translucent_effects=draft.translucent;nova_animation_enabled=draft.anim_enabled;
    if(!save_config()){
        lstrcpynW(nova_font_family,previous.font_family,32);
        nova_font_size=previous.font_size;nova_font_medium=previous.font_medium;
        lstrcpynW(nova_terminal_font_family,previous.terminal_font_family,32);
        nova_terminal_font_size=previous.terminal_font_size;
        nova_workspace_icon_size=previous.workspace_icon_size;
        nova_files_icon_size=previous.files_icon_size;
        dock_cfg=previous.dock;
        nova_theme_style=previous.theme_style;nova_color_mode=previous.color_mode;nova_light_theme=previous.light_theme;
        nova_accent_preset=previous.accent_preset;nova_ui_density=previous.ui_density;
        nova_translucent_effects=previous.translucent;nova_animation_enabled=previous.anim_enabled;
        error_message(nova_text(L"无法保存外观与 Dock 设置，原配置已恢复。",L"Unable to save appearance and Dock settings; previous settings restored."));
        return;
    }
    nova_log_write(NOVA_LOG_INFO,"app","appearance_updated",L"style=%d mode=%d light=%d ui_size=%d dock_float=%d dock_fish=%d",nova_theme_style,nova_color_mode,nova_light_theme,nova_font_size,dock_cfg.floating,dock_cfg.fisheye);
    if(font_changed){create_fonts();apply_fonts_to_window();}
    if(app_dock)nova_dock_set_config(app_dock,&dock_cfg);
    if(theme_changed)apply_theme_settings(nova_theme_style,nova_color_mode,nova_accent_preset,nova_ui_density,nova_translucent_effects,nova_animation_enabled);
    else{
        layout_controls();
        if((font_changed||files_icon_changed)&&files_page)file_manager_appearance_changed();
        set_notice(nova_text(L"外观与 Dock 设置已保存并立即生效。",L"Appearance and Dock settings saved and applied."));
    }
}
static void settings_menu(void){
    if(settings_menu_open)return;
    if(clover_menu)nova_clover_menu_close(clover_menu);
    startup_enabled=read_startup();
    NovaPopupItem lang_items[]={
        {NOVA_POPUP_ITEM,ID_LANGUAGE_ZH,L"简体中文",NULL,!nova_english,FALSE,NULL,0},
        {NOVA_POPUP_ITEM,ID_LANGUAGE_EN,L"English",NULL,nova_english,FALSE,NULL,0}
    };
    NovaPopupItem theme_items[]={
        {NOVA_POPUP_ITEM,ID_THEME_DARK,nova_text(L"原有默认 · 黑曜工作站（暗色）",L"Classic · Obsidian (Dark)"),NULL,nova_theme_style==NOVA_THEME_CLASSIC&&nova_color_mode==NOVA_COLOR_DARK,FALSE,NULL,0},
        {NOVA_POPUP_ITEM,ID_THEME_LIGHT,nova_text(L"原有默认 · 京都和纸（亮色）",L"Classic · Kyoto Paper (Light)"),NULL,nova_theme_style==NOVA_THEME_CLASSIC&&nova_color_mode==NOVA_COLOR_LIGHT,FALSE,NULL,0},
        {NOVA_POPUP_SEPARATOR,0,NULL,NULL,FALSE,FALSE,NULL,0},
        {NOVA_POPUP_ITEM,ID_THEME_APPLE_LIGHT,nova_text(L"Apple 风格（浅色）",L"Apple Style (Light)"),NULL,nova_theme_style==NOVA_THEME_APPLE&&nova_color_mode==NOVA_COLOR_LIGHT,FALSE,NULL,0},
        {NOVA_POPUP_ITEM,ID_THEME_APPLE_DARK,nova_text(L"Apple 风格（深色）",L"Apple Style (Dark)"),NULL,nova_theme_style==NOVA_THEME_APPLE&&nova_color_mode==NOVA_COLOR_DARK,FALSE,NULL,0},
        {NOVA_POPUP_ITEM,ID_THEME_APPLE_SYSTEM,nova_text(L"Apple 风格（跟随系统）",L"Apple Style (Follow system)"),NULL,nova_theme_style==NOVA_THEME_APPLE&&nova_color_mode==NOVA_COLOR_SYSTEM,FALSE,NULL,0}
    };
    NovaPopupItem items[]={
        {NOVA_POPUP_SUBMENU,0,nova_text(L"语言",L"Language"),NULL,FALSE,FALSE,lang_items,2},
        {NOVA_POPUP_SUBMENU,0,nova_text(L"界面主题",L"Theme"),NULL,FALSE,FALSE,theme_items,6},
        {NOVA_POPUP_ITEM,ID_APPEARANCE_SETTINGS,nova_text(L"外观与 Dock 设置…",L"Appearance & Dock settings…"),NULL,FALSE,FALSE,NULL,0},
        {NOVA_POPUP_SEPARATOR,0,NULL,NULL,FALSE,FALSE,NULL,0},
        {NOVA_POPUP_ITEM,ID_STARTUP,nova_text(L"开机启动",L"Start with Windows"),NULL,startup_enabled,FALSE,NULL,0},
        {NOVA_POPUP_ITEM,ID_BATCH_TASKS,nova_text(L"批量任务…",L"Batch tasks…"),NULL,FALSE,FALSE,NULL,0},
        {NOVA_POPUP_ITEM,ID_SYNC_MANAGER,nova_text(L"设备与同步…",L"Devices and synchronization…"),NULL,FALSE,FALSE,NULL,0},
        {NOVA_POPUP_ITEM,ID_MONITOR_SETTINGS,nova_text(L"硬件监控…",L"Hardware monitor…"),NULL,FALSE,FALSE,NULL,0},
        {NOVA_POPUP_SEPARATOR,0,NULL,NULL,FALSE,FALSE,NULL,0},
        {NOVA_POPUP_ITEM,ID_QUIT,nova_text(L"退出 NOVA",L"Exit NOVA"),NULL,FALSE,FALSE,NULL,0}
    };
    RECT r;GetWindowRect(settings_button,&r);
    settings_menu_open=TRUE;
    if(app_dock)nova_dock_set_paused(app_dock,TRUE);
    if(settings_button)InvalidateRect(settings_button,NULL,TRUE);
    UINT id=nova_popup_menu_track(main_window,r,NOVA_POPUP_ALIGN_RIGHT,items,(int)(sizeof(items)/sizeof(items[0])));
    settings_menu_open=FALSE;
    if(app_dock)nova_dock_set_paused(app_dock,FALSE);
    if(settings_button)InvalidateRect(settings_button,NULL,TRUE);
    if(id)SendMessageW(main_window,WM_COMMAND,id,0);
}
static void tray_menu(void){
    POINT p;GetCursorPos(&p);
    NovaPopupItem items[]={
        {NOVA_POPUP_ITEM,ID_OPEN,nova_text(L"打开 NOVA 窗口",L"Open NOVA window"),NULL,FALSE,FALSE,NULL,0},
        {NOVA_POPUP_ITEM,ID_PIN,nova_text(L"窗口置顶",L"Always on top"),L"F11",pinned,FALSE,NULL,0},
        {NOVA_POPUP_ITEM,ID_STARTUP,nova_text(L"开机启动",L"Start with Windows"),NULL,startup_enabled,FALSE,NULL,0},
        {NOVA_POPUP_SEPARATOR,0,NULL,NULL,FALSE,FALSE,NULL,0},
        {NOVA_POPUP_ITEM,ID_QUIT,nova_text(L"退出 NOVA",L"Exit NOVA"),NULL,FALSE,FALSE,NULL,0}
    };
    UINT id=nova_popup_menu_track_point(main_window,p,NOVA_POPUP_ALIGN_LEFT|NOVA_POPUP_ACTIVATE,items,(int)(sizeof(items)/sizeof(items[0])));
    if(id)SendMessageW(main_window,WM_COMMAND,id,0);
}
static ULONGLONG ft(FILETIME v){ULARGE_INTEGER n;n.LowPart=v.dwLowDateTime;n.HighPart=v.dwHighDateTime;return n.QuadPart;}
static void update_dashboard_description(void){
    if(!IsWindow(system_dashboard))return;
    wchar_t next[1536]=L"";
    for(int i=0;i<MON_COUNT;i++){int kind=monitor.order[i],mask=monitor.mask[kind];if(!mask)continue;
        lstrcatW(next,monitor_name(kind));lstrcatW(next,L": ");
        for(int a=0;a<monitor_attrs[kind];a++)if(mask&(1<<a)){wchar_t value[64],part[120];monitor_format(kind,a,value,64);swprintf(part,120,L"%ls %ls; ",monitor_attr(kind,a),value);if(wcslen(next)+wcslen(part)<1450)lstrcatW(next,part);}
    }
    lstrcatW(next,nova_text(L"点击打开 Windows 任务管理器；长按拖动调整监控位置。",L"Click to open Windows Task Manager; hold and drag to reorder monitors."));
    if(lstrcmpW(dashboard_description,next)){lstrcpyW(dashboard_description,next);SetWindowTextW(system_dashboard,dashboard_description);}
    monitor_detail_refresh();
}
static void sample_stats(void){
    system_cpu=-1;memory_load=-1;
    FILETIME a,b,c;
    if(GetSystemTimes(&a,&b,&c)){
        ULONGLONG idle=ft(a),kernel=ft(b),user=ft(c);
        if(stats_baseline&&idle>=prev_idle&&kernel>=prev_kernel&&user>=prev_user){
            ULONGLONG total=kernel-prev_kernel+user-prev_user,rest=idle-prev_idle;
            if(total&&rest<=total)system_cpu=(int)(100*(total-rest)/total);
        }
        prev_idle=idle;prev_kernel=kernel;prev_user=user;stats_baseline=TRUE;
    }else stats_baseline=FALSE;
    MEMORYSTATUSEX ms={0};ms.dwLength=sizeof(ms);if(GlobalMemoryStatusEx(&ms)&&ms.dwMemoryLoad<=100)memory_load=(int)ms.dwMemoryLoad;
    monitor_sample_extra(&ms);
    update_dashboard_description();
}
static BOOL open_task_manager(void){
    NovaLogSpan span=nova_log_begin("app","task_manager",0);
    wchar_t path[MAX_PATH];UINT length=GetSystemDirectoryW(path,MAX_PATH);DWORD error=0;BOOL accepted=FALSE;
    if(!length)error=GetLastError();
    else if(length>=MAX_PATH-13)error=ERROR_INSUFFICIENT_BUFFER;
    else{
        lstrcatW(path,L"\\taskmgr.exe");
        INT_PTR result=(INT_PTR)task_manager_execute(main_window,L"open",path,NULL,NULL,SW_SHOWNORMAL);
        accepted=result>32;if(!accepted)error=(DWORD)result;
    }
    nova_log_write(accepted?NOVA_LOG_INFO:NOVA_LOG_WARN,"app","task_manager_dispatch",L"op=%ld accepted=%d code=%lu",span.id,accepted,error);
    nova_log_end(span,accepted,error);
    if(!accepted)error_message(nova_text(L"无法打开 Windows 任务管理器。请按 Ctrl+Shift+Esc 重试。",L"Unable to open Windows Task Manager. Try Ctrl+Shift+Esc."));
    return accepted;
}
static LRESULT CALLBACK window_proc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp){
    if(taskbar_message&&msg==taskbar_message){add_tray();return 0;}
    switch(msg){
    case WM_CREATE:{
        main_window=hwnd;HDC dc=GetDC(hwnd);dpi=GetDeviceCaps(dc,LOGPIXELSX);ReleaseDC(hwnd,dc);create_fonts();
        if(!input_brush)input_brush=CreateSolidBrush(nova_theme_input());
        system_dashboard=button(nova_text(L"打开 Windows 任务管理器",L"Open Windows Task Manager"),ID_SYSTEM_DASHBOARD);
        dashboard_description[0]=0;stats_baseline=FALSE;
        startup_enabled=read_startup();settings_button=button(nova_text(L"设置",L"Settings"),ID_SETTINGS);pin_button=button(nova_text(L"窗口置顶 (F11)",L"Always on top (F11)"),ID_PIN);desktop_button=button(nova_text(L"放到桌面",L"Place on desktop"),ID_DESKTOP);
        minimize_button=button(nova_text(L"最小化",L"Minimize"),ID_MINIMIZE);maximize_button=button(nova_text(L"最大化",L"Maximize"),ID_MAXIMIZE);close_button=button(nova_text(L"关闭",L"Close"),ID_CLOSE);
        launch_button=button(nova_text(L"一键启动当前工作区应用",L"Launch all apps in current workspace"),ID_LAUNCH_ALL);
        clover_button=button(nova_text(L"工作区与功能菜单",L"Workspace & tools menu"),ID_CLOVER_MENU);
        search_edit=control(L"EDIT",L"",WS_BORDER|ES_AUTOHSCROLL,ID_SEARCH);SendMessageW(search_edit,EM_SETCUEBANNER,TRUE,(LPARAM)nova_text(L"搜索应用 Ctrl+K",L"Search apps Ctrl+K"));SendMessageW(search_edit,EM_SETLIMITTEXT,127,0);SendMessageW(search_edit,EM_SETMARGINS,EC_LEFTMARGIN|EC_RIGHTMARGIN,MAKELPARAM(px(8),px(8)));ShowWindow(search_edit,SW_HIDE);

        NovaDockCallbacks dcb={dock_cb_launch,dock_cb_reorder,dock_cb_context_menu,dock_cb_drop,NULL};
        app_dock=nova_dock_create(hwnd,&dcb);
        if(app_dock)nova_dock_set_config(app_dock,&dock_cfg);
        clover_menu=nova_clover_menu_create(hwnd,clover_cb_command,clover_cb_close,NULL);

        HWND children[]={system_dashboard,settings_button,pin_button,desktop_button,minimize_button,maximize_button,close_button,search_edit,launch_button,clover_button};
        for(unsigned i=0;i<sizeof(children)/sizeof(children[0]);i++){SetWindowSubclass(children[i],child_proc,1,0);DragAcceptFiles(children[i],TRUE);}DragAcceptFiles(hwnd,TRUE);
        tooltip=CreateWindowExW(WS_EX_TOPMOST,TOOLTIPS_CLASSW,NULL,WS_POPUP|TTS_ALWAYSTIP|TTS_NOPREFIX,CW_USEDEFAULT,CW_USEDEFAULT,CW_USEDEFAULT,CW_USEDEFAULT,hwnd,NULL,GetModuleHandleW(NULL),NULL);
        add_tooltip(desktop_button,nova_text(L"桌面围栏 / 恢复普通窗口",L"Desktop fence / restore normal window"));add_tooltip(pin_button,nova_text(L"置顶 / 取消置顶 (F11)",L"Always on top / unpin (F11)"));
        add_tooltip(settings_button,nova_text(L"设置（外观、主题、任务、同步与监控）",L"Settings (appearance, theme, tasks, sync, monitor)"));
        add_tooltip(launch_button,nova_text(L"一键启动当前工作区应用",L"Launch all apps in current workspace"));
        add_tooltip(clover_button,nova_text(L"工作区与功能菜单",L"Workspace & tools menu"));
        add_tooltip(minimize_button,nova_text(L"最小化",L"Minimize"));add_tooltip(maximize_button,nova_text(L"最大化 / 还原",L"Maximize / restore"));add_tooltip(close_button,nova_text(L"关闭",L"Close"));
        refresh_spaces();
        if(active_space==0&&space_count>1)active_space=first_launcher_space();
        refresh_apps();layout_controls();sample_stats();SetTimer(hwnd,STATS_TIMER,monitor.interval,NULL);
        if(prefer_desktop)SetTimer(hwnd,START_DESKTOP_TIMER,800,NULL);else if(prefer_pin)SetTimer(hwnd,START_PIN_TIMER,800,NULL);
        if(!test_mode){add_tray();RegisterHotKey(hwnd,ID_HOTKEY,MOD_CONTROL|MOD_ALT|MOD_NOREPEAT,'N');}
        nova_apply_custom_frame_chrome(hwnd);
        SetWindowPos(hwnd,NULL,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE|SWP_FRAMECHANGED);
        return 0;
    }
    case WM_WINDOWPOSCHANGING:if(desktop_mode){WINDOWPOS *position=(WINDOWPOS*)lp;if(!(position->flags&SWP_NOZORDER))position->hwndInsertAfter=HWND_BOTTOM;}break;
    case WM_NCACTIVATE:
        window_focused=(wp!=FALSE);
        if(!IsIconic(hwnd)){
            InvalidateRect(hwnd,NULL,FALSE);
            return DefWindowProcW(hwnd,msg,wp,(LPARAM)-1);
        }
        break;
    case WM_NCCALCSIZE:
        if(wp){
            RECT original=((NCCALCSIZE_PARAMS*)lp)->rgrc[0];
            DefWindowProcW(hwnd,msg,wp,lp);
            if(IsZoomed(hwnd)){
                MONITORINFO mi={0};mi.cbSize=sizeof(mi);
                if(GetMonitorInfoW(MonitorFromWindow(hwnd,MONITOR_DEFAULTTONEAREST),&mi)){
                    ((NCCALCSIZE_PARAMS*)lp)->rgrc[0]=mi.rcWork;
                }else{
                    ((NCCALCSIZE_PARAMS*)lp)->rgrc[0].top=original.top+GetSystemMetrics(SM_CYSIZEFRAME)+GetSystemMetrics(SM_CXPADDEDBORDER);
                }
            }else{
                /* 0px top non-client removes Windows 10's pure-black top strip on restored/shrunk windows. */
                ((NCCALCSIZE_PARAMS*)lp)->rgrc[0].top=original.top;
            }
            return 0;
        }
        break;
    case WM_NCHITTEST:{
        LRESULT result=DefWindowProcW(hwnd,msg,wp,lp);if(result!=HTCLIENT)return result;
        POINT p={GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};ScreenToClient(hwnd,&p);
        RECT cr;GetClientRect(hwnd,&cr);
        if(!IsZoomed(hwnd)&&p.y<px(4)){
            if(p.x<px(8))return HTTOPLEFT;
            if(p.x>=cr.right-px(8))return HTTOPRIGHT;
            return HTTOP;
        }
        if(p.y<caption_height())return HTCAPTION;
        return HTCLIENT;
    }
    case WM_GETMINMAXINFO:{
        MINMAXINFO *m=(MINMAXINFO*)lp;
        m->ptMinTrackSize.x=px(780);m->ptMinTrackSize.y=px(600);
        MONITORINFO mi={0};mi.cbSize=sizeof(mi);
        if(GetMonitorInfoW(MonitorFromWindow(hwnd,MONITOR_DEFAULTTONEAREST),&mi)){
            int bx=GetSystemMetrics(SM_CXSIZEFRAME)+GetSystemMetrics(SM_CXPADDEDBORDER);
            int by=GetSystemMetrics(SM_CYSIZEFRAME)+GetSystemMetrics(SM_CXPADDEDBORDER);
            m->ptMaxPosition.x=(mi.rcWork.left-mi.rcMonitor.left)-bx;
            m->ptMaxPosition.y=(mi.rcWork.top-mi.rcMonitor.top)-by;
            m->ptMaxSize.x=(mi.rcWork.right-mi.rcWork.left)+bx*2;
            m->ptMaxSize.y=(mi.rcWork.bottom-mi.rcWork.top)+by*2;
        }
        return 0;
    }
    case WM_MOVE:monitor_detail_hide();if(clover_menu)nova_clover_menu_close(clover_menu);break;
    case WM_SIZE:
        monitor_detail_hide();if(clover_menu)nova_clover_menu_close(clover_menu);
        layout_controls();SetWindowTextW(maximize_button,IsZoomed(hwnd)?nova_text(L"还原",L"Restore"):nova_text(L"最大化",L"Maximize"));InvalidateRect(maximize_button,NULL,TRUE);
        if(app_dock)nova_dock_set_window_active(app_dock,wp!=SIZE_MINIMIZED);
        if(wp==SIZE_MINIMIZED&&!pinned)ShowWindow(hwnd,SW_HIDE);
        return 0;
    case WM_ERASEBKGND:return 1;
    case WM_PAINT:{PAINTSTRUCT ps;HDC dc=BeginPaint(hwnd,&ps);RECT r;GetClientRect(hwnd,&r);paint(dc,r);paint_generation++;EndPaint(hwnd,&ps);return 0;}
    case WM_CTLCOLOREDIT:SetTextColor((HDC)wp,TEXT);SetBkColor((HDC)wp,nova_theme_input());return (LRESULT)(input_brush?input_brush:panel_brush);
    case WM_CTLCOLORLISTBOX:case WM_CTLCOLORSTATIC:SetTextColor((HDC)wp,TEXT);SetBkColor((HDC)wp,PANEL);return (LRESULT)panel_brush;
    case WM_DRAWITEM:{
        DRAWITEMSTRUCT *d=(DRAWITEMSTRUCT*)lp;
        if(d->CtlID==ID_CLOVER_MENU||d->CtlID==ID_PIN||d->CtlID==ID_DESKTOP||d->CtlID==ID_SETTINGS||d->CtlID==ID_MINIMIZE||d->CtlID==ID_MAXIMIZE||d->CtlID==ID_CLOSE){draw_icon(d);return TRUE;}
        if(d->CtlID==ID_SYSTEM_DASHBOARD){draw_dashboard(d);return TRUE;}
        if(d->CtlID==ID_LAUNCH_ALL){draw_action_icon_button(d);return TRUE;}
        return FALSE;
    }
    case WM_SETTINGCHANGE:
        if(nova_color_mode==NOVA_COLOR_SYSTEM&&lp&&!lstrcmpiW((LPCWSTR)lp,L"ImmersiveColorSet")){
            apply_theme_settings(nova_theme_style,NOVA_COLOR_SYSTEM,nova_accent_preset,nova_ui_density,nova_translucent_effects,nova_animation_enabled);
        }
        break;
    case WM_COMMAND:{int id=LOWORD(wp);
        if(id==ID_MINIMIZE){ShowWindow(hwnd,SW_MINIMIZE);return 0;}
        if(id==ID_MAXIMIZE){toggle_maximize();return 0;}
        if(id==ID_CLOSE){PostMessageW(hwnd,WM_CLOSE,0,0);return 0;}
        if(id==ID_SYSTEM_DASHBOARD){open_task_manager();return 0;}
        if(id==ID_SETTINGS){settings_menu();return 0;}
        if(id==ID_CLOVER_MENU){open_clover_menu();return 0;}
        if(id==ID_OPEN_SEARCH){search_expanded=TRUE;layout_controls();SetFocus(search_edit);return 0;}
        if(id==ID_APPEARANCE_SETTINGS){appearance_settings();return 0;}
        if(id==ID_MONITOR_SETTINGS){monitor_settings();return 0;}
        if(id==ID_BATCH_TASKS){batch_tasks_open(main_window);return 0;}
        if(id==ID_SYNC_MANAGER){if(!sync_manager_open(main_window))error_message(nova_text(L"无法打开同步管理；本机配置可能损坏或来自更新版本，原文件保留。",L"Unable to open synchronization; local configuration may be damaged or newer. Original data preserved."));return 0;}
        if(id==ID_DESKTOP){set_desktop_mode(!desktop_mode);return 0;}
        if(id==ID_SIDEBAR){set_sidebar_collapsed(!sidebar_collapsed);return 0;}
        if(id==ID_LAUNCH_ALL){launch_workspace();return 0;}
        if(id==ID_FILES){open_file_manager();return 0;}
        if(id==ID_SEARCH&&HIWORD(wp)==EN_CHANGE){refresh_apps();return 0;}
        if(id>=ID_SWITCH_SPACE_BASE&&id<ID_SWITCH_SPACE_BASE+MAX_WORKSPACES){switch_workspace(id-ID_SWITCH_SPACE_BASE);return 0;}
        if(id==ID_WS_MOVE_LEFT||id==ID_WS_MOVE_RIGHT||id==ID_WS_MOVE_FIRST||id==ID_WS_MOVE_LAST){
            int rows[MAX_WORKSPACES],n=0,pos=-1;
            for(int r=0;r<space_count;r++)if(space_rows[r]>0){rows[n]=r;if(space_rows[r]==active_space)pos=n;n++;}
            if(pos>=0){
                int to=id==ID_WS_MOVE_LEFT?rows[max(0,pos-1)]:id==ID_WS_MOVE_RIGHT?rows[min(n-1,pos+1)]:id==ID_WS_MOVE_FIRST?rows[0]:rows[n-1];
                workspace_reorder(rows[pos],to);
            }
            return 0;
        }
        if(id>=ID_FM_LAYOUT_BASE&&id<ID_FM_LAYOUT_BASE+12){file_manager_set_layout(id-ID_FM_LAYOUT_BASE);return 0;}
        if(id==ID_FM_SERVERS){file_manager_run_action(6,0);return 0;}
        if(id==ID_FM_HELP){file_manager_run_action(7,0);return 0;}
        if(id==ID_FM_COMMANDS){file_manager_run_action(8,0);return 0;}
        if(id==ID_FM_FAV_TOGGLE){file_manager_run_action(1,0);return 0;}
        if(id==ID_FM_TREE){file_manager_run_action(5,0);return 0;}
        if(id>=ID_FM_PLACE_BASE&&id<ID_FM_PLACE_BASE+4){file_manager_run_action(2,id-ID_FM_PLACE_BASE);return 0;}
        if(id>=ID_FM_VIEW_BASE&&id<ID_FM_VIEW_BASE+6){file_manager_run_action(4,id-ID_FM_VIEW_BASE);return 0;}
        if(id>=ID_FM_FAV_BASE&&id<ID_FM_FAV_BASE+32){file_manager_run_action(3,id-ID_FM_FAV_BASE);return 0;}
        switch(id){
        case ID_ADD:pick_file();break;
        case ID_FOLDER:pick_folder();break;
        case ID_PIN:set_pinned(!pinned);break;
        case ID_STARTUP:toggle_startup();break;
        case ID_LANGUAGE_ZH:apply_language(FALSE);break;
        case ID_LANGUAGE_EN:apply_language(TRUE);break;
        case ID_THEME_DARK:nova_theme_style=NOVA_THEME_CLASSIC;apply_theme(FALSE);break;
        case ID_THEME_LIGHT:nova_theme_style=NOVA_THEME_CLASSIC;apply_theme(TRUE);break;
        case ID_THEME_APPLE_LIGHT:apply_theme_settings(NOVA_THEME_APPLE,NOVA_COLOR_LIGHT,nova_accent_preset,nova_ui_density,nova_translucent_effects,nova_animation_enabled);break;
        case ID_THEME_APPLE_DARK:apply_theme_settings(NOVA_THEME_APPLE,NOVA_COLOR_DARK,nova_accent_preset,nova_ui_density,nova_translucent_effects,nova_animation_enabled);break;
        case ID_THEME_APPLE_SYSTEM:apply_theme_settings(NOVA_THEME_APPLE,NOVA_COLOR_SYSTEM,nova_accent_preset,nova_ui_density,nova_translucent_effects,nova_animation_enabled);break;
        case ID_NEW:new_space();break;
        case ID_RENAME:edit_name();break;
        case ID_DELETE:delete_space();break;
        case ID_OPEN:restore_window();break;
        case ID_QUIT:DestroyWindow(hwnd);break;
        }
        return 0;
    }
    case WM_DROPFILES:handle_drop((HDROP)wp);return 0;
    case WM_KEYDOWN:if(wp==VK_F11)set_pinned(!pinned);if(wp=='B'&&(GetKeyState(VK_CONTROL)&0x8000))set_sidebar_collapsed(!sidebar_collapsed);if(wp==VK_ESCAPE&&pinned)set_pinned(FALSE);return 0;
    case WM_TIMER:
        if(wp==START_DESKTOP_TIMER){KillTimer(hwnd,START_DESKTOP_TIMER);set_desktop_mode(TRUE);return 0;}
        if(wp==START_PIN_TIMER){KillTimer(hwnd,START_PIN_TIMER);set_pinned(TRUE);return 0;}
        if(wp==WHEEL_SAVE_TIMER){KillTimer(hwnd,WHEEL_SAVE_TIMER);if(workspace_size_dirty){workspace_size_dirty=FALSE;save_config();}return 0;}
        if(wp==STATS_TIMER&&IsWindowVisible(hwnd)&&!IsIconic(hwnd)){sample_stats();InvalidateRect(system_dashboard,NULL,FALSE);update_running_processes();}return 0;
    case WM_RESTORE_NOVA:case WM_HOTKEY:restore_window();return 0;
    case WM_NOVA_BATCH_EVENT:batch_tasks_handle_event(lp);return 0;
    case WM_NOVA_BATCH_SHORTCUT:choose_batch_workspace((const BatchTask*)lp);return 0;
    case WM_NOVA_BATCH_CHANGED:if(app_dock)refresh_apps();return 0;
    case WM_TRAY:if(lp==WM_LBUTTONUP)restore_window();if(lp==WM_RBUTTONUP)tray_menu();return 0;
    case WM_SHOWWINDOW:if(!wp){monitor_detail_hide();if(clover_menu)nova_clover_menu_close(clover_menu);if(app_dock)nova_dock_set_window_active(app_dock,FALSE);}else if(app_dock)nova_dock_set_window_active(app_dock,TRUE);break;
    case WM_ACTIVATE:
        if(LOWORD(wp)==WA_INACTIVE){
            window_focused=FALSE;
            monitor_detail_hide();
            if(clover_menu)nova_clover_menu_close(clover_menu);
            if(app_dock)nova_dock_set_window_active(app_dock,FALSE);
        }else{
            window_focused=TRUE;
            if(app_dock)nova_dock_set_window_active(app_dock,TRUE);
        }
        if(nova_theme_style==NOVA_THEME_APPLE){
            if(close_button)InvalidateRect(close_button,NULL,TRUE);
            if(minimize_button)InvalidateRect(minimize_button,NULL,TRUE);
            if(maximize_button)InvalidateRect(maximize_button,NULL,TRUE);
        }
        break;
    case WM_CLOSE:monitor_detail_hide();if(clover_menu)nova_clover_menu_close(clover_menu);file_manager_close();DestroyWindow(hwnd);return 0;
    case WM_DESTROY:
        monitor_detail_hide();if(IsWindow(monitor_detail))DestroyWindow(monitor_detail);monitor_detail=NULL;monitor_detail_destroy_surface();
        if(clover_menu){nova_clover_menu_destroy(clover_menu);clover_menu=NULL;}
        if(app_dock){nova_dock_destroy(app_dock);app_dock=NULL;}
        nova_log_write(NOVA_LOG_INFO,"app","shutdown_begin",L"workers_join_before_storage_close=1");
        sync_manager_shutdown();batch_tasks_shutdown();file_manager_close();
        KillTimer(hwnd,WHEEL_SAVE_TIMER);workspace_size_dirty=FALSE;save_config();KillTimer(hwnd,STATS_TIMER);monitor_shutdown();
        KillTimer(hwnd,START_PIN_TIMER);KillTimer(hwnd,START_DESKTOP_TIMER);UnregisterHotKey(hwnd,ID_HOTKEY);
        if(input_brush){DeleteObject(input_brush);input_brush=NULL;}
        if(!test_mode)Shell_NotifyIconW(NIM_DELETE,&tray);
        PostQuitMessage(0);return 0;
    }return DefWindowProcW(hwnd,msg,wp,lp);
}

static BOOL resolve_config_directory(const wchar_t *executable,wchar_t *directory){
    if(isolated_dir_arg[0]){lstrcpynW(directory,isolated_dir_arg,MAX_PATH);return TRUE;}
    if(!executable||wcslen(executable)>=MAX_PATH)return FALSE;
    wchar_t ancestor[MAX_PATH],local[MAX_PATH];lstrcpyW(ancestor,executable);
    wchar_t *slash=wcsrchr(ancestor,L'\\');if(!slash)return FALSE;*slash=0;
    if(wcslen(ancestor)>MAX_PATH-80)return FALSE;
    swprintf(local,MAX_PATH,L"%ls\\config",ancestor);
    while(ancestor[0]){
        wchar_t marker[MAX_PATH],json[MAX_PATH];swprintf(marker,MAX_PATH,L"%ls\\.git",ancestor);swprintf(json,MAX_PATH,L"%ls\\config\\nova.json",ancestor);
        if(GetFileAttributesW(marker)!=INVALID_FILE_ATTRIBUTES&&GetFileAttributesW(json)!=INVALID_FILE_ATTRIBUTES){swprintf(directory,MAX_PATH,L"%ls\\config",ancestor);return TRUE;}
        slash=wcsrchr(ancestor,L'\\');if(!slash||slash<=ancestor+2)break;*slash=0;
    }
    lstrcpyW(directory,local);return TRUE;
}
int WINAPI wWinMain(HINSTANCE instance,HINSTANCE previous,PWSTR command,int show){
    (void)previous;SetProcessDPIAware();
    {
        HMODULE uxtheme=LoadLibraryW(L"uxtheme.dll");
        if(uxtheme){
            typedef int (WINAPI *SetPreferredAppModeFn)(int);
            typedef void (WINAPI *RefreshImmersiveColorPolicyStateFn)(void);
            SetPreferredAppModeFn set_mode=(SetPreferredAppModeFn)(void*)GetProcAddress(uxtheme,MAKEINTRESOURCEA(135));
            RefreshImmersiveColorPolicyStateFn refresh_policy=(RefreshImmersiveColorPolicyStateFn)(void*)GetProcAddress(uxtheme,MAKEINTRESOURCEA(104));
            if(set_mode)set_mode(2);
            if(refresh_policy)refresh_policy();
        }
    }
    OleInitialize(NULL);
    int argument_count=0;wchar_t **arguments=CommandLineToArgvW(GetCommandLineW(),&argument_count);
    if(arguments&&argument_count>=2&&!wcscmp(arguments[1],L"--check-data")){
        BOOL ok=argument_count==3&&wcslen(arguments[2])<=MAX_PATH-80&&store_open_from(arguments[2],arguments[2]);
        store_close();LocalFree(arguments);OleUninitialize();return ok?0:4;
    }
    for(int a=1;arguments&&a<argument_count-1;a++){
        if(!wcscmp(arguments[a],L"--isolated-dir")&&wcslen(arguments[a+1])<MAX_PATH-80){
            lstrcpynW(isolated_dir_arg,arguments[a+1],MAX_PATH);
        }
    }
    if(arguments)LocalFree(arguments);
    BOOL migrate_only=command&&!wcscmp(command,L"--migrate-data");
    HDC screen=GetDC(NULL);dpi=GetDeviceCaps(screen,LOGPIXELSX);ReleaseDC(NULL,screen);
    wchar_t mutex_name[96];
    if(isolated_dir_arg[0])swprintf(mutex_name,96,L"NOVA_DESKTOP_ISOLATED_%lu",GetCurrentProcessId());
    else lstrcpyW(mutex_name,L"NOVA_DESKTOP_SINGLE_INSTANCE");
    HANDLE mutex=CreateMutexW(NULL,FALSE,mutex_name);
    if(!isolated_dir_arg[0]&&GetLastError()==ERROR_ALREADY_EXISTS){
        if(migrate_only){CloseHandle(mutex);OleUninitialize();return 5;}
        HWND existing=FindWindowW(APP_CLASS,NULL);if(existing){PostMessageW(existing,WM_RESTORE_NOVA,0,0);if(command&&wcsstr(command,L"--files"))PostMessageW(existing,WM_COMMAND,ID_FILES,0);if(command&&wcsstr(command,L"--sync"))PostMessageW(existing,WM_COMMAND,ID_SYNC_MANAGER,0);}CloseHandle(mutex);OleUninitialize();return 0;
    }
    wchar_t dir[MAX_PATH];if(FAILED(SHGetFolderPathW(NULL,CSIDL_APPDATA,NULL,SHGFP_TYPE_CURRENT,dir))||wcslen(dir)>MAX_PATH-40)return 1;
    wcscat(dir,L"\\NOVA Desktop");swprintf(config_path,MAX_PATH,L"%ls\\config.ini",isolated_dir_arg[0]?isolated_dir_arg:dir);
    wchar_t executable[MAX_PATH];DWORD length=GetModuleFileNameW(NULL,executable,MAX_PATH);
    if(!length||length>=MAX_PATH||!resolve_config_directory(executable,configuration_directory)){
        MessageBoxW(NULL,nova_text(L"无法定位 JSON 配置目录，请将程序放在较短的路径下。",L"Unable to locate the JSON configuration folder. Use a shorter executable path."),APP_NAME,MB_OK|MB_ICONERROR);CloseHandle(mutex);OleUninitialize();return 4;
    }
    if(!CreateDirectoryW(configuration_directory,NULL)&&GetLastError()!=ERROR_ALREADY_EXISTS){
        MessageBoxW(NULL,nova_text(L"无法创建 JSON 配置目录，请检查目录权限。",L"Unable to create the JSON configuration folder. Check folder permissions."),APP_NAME,MB_OK|MB_ICONERROR);CloseHandle(mutex);OleUninitialize();return 4;
    }
    nova_log_init(configuration_directory);
    nova_log_write(NOVA_LOG_INFO,"app","start",L"build=%hs %hs migrate=%d isolated=%d",__DATE__,__TIME__,migrate_only,isolated_dir_arg[0]!=0);
    load_config();
    nova_apply_uxtheme_mode(nova_light_theme);
    if(!isolated_dir_arg[0]&&!storage_failed&&!file_manager_migrate_settings(dir)){storage_failed=TRUE;set_notice(store_error());}
    if(storage_failed){nova_log_write(NOVA_LOG_ERROR,"app","storage_open_failed",L"win32=%lu",GetLastError());if(!migrate_only)MessageBoxW(NULL,notice,APP_NAME,MB_OK|MB_ICONERROR);store_close();nova_log_close();CloseHandle(mutex);OleUninitialize();return 4;}
    BOOL backed_up=store_backup();
    if(!backed_up)nova_log_write(NOVA_LOG_WARN,"app","backup_failed",L"win32=%lu",GetLastError());
    if(migrate_only){store_close();nova_log_close();CloseHandle(mutex);OleUninitialize();return backed_up?0:6;}
    if(!backed_up)set_notice(nova_text(L"无法更新 JSON 配置备份，请检查配置目录权限。",L"Unable to update the JSON configuration backup. Check permissions for the configuration folder."));
    INITCOMMONCONTROLSEX ic={sizeof(ic),ICC_LISTVIEW_CLASSES|ICC_STANDARD_CLASSES};InitCommonControlsEx(&ic);
    background=CreateSolidBrush(BG);panel_brush=CreateSolidBrush(PANEL);taskbar_message=RegisterWindowMessageW(L"TaskbarCreated");
    WNDCLASSEXW wc={0};wc.cbSize=sizeof(wc);wc.hInstance=instance;wc.lpfnWndProc=window_proc;wc.lpszClassName=APP_CLASS;wc.hCursor=LoadCursorW(NULL,IDC_ARROW);
    wc.hIcon=(HICON)LoadImageW(instance,MAKEINTRESOURCEW(IDI_NOVA),IMAGE_ICON,GetSystemMetrics(SM_CXICON),GetSystemMetrics(SM_CYICON),LR_SHARED);
    wc.hIconSm=(HICON)LoadImageW(instance,MAKEINTRESOURCEW(IDI_NOVA),IMAGE_ICON,GetSystemMetrics(SM_CXSMICON),GetSystemMetrics(SM_CYSMICON),LR_SHARED);
    if(!wc.hIcon)wc.hIcon=LoadIconW(NULL,IDI_APPLICATION);
    if(!wc.hIconSm)wc.hIconSm=wc.hIcon;
    wc.hbrBackground=background;
    if(!RegisterClassExW(&wc)){nova_log_write(NOVA_LOG_ERROR,"app","window_class_failed",L"win32=%lu",GetLastError());return 2;}
    RECT init_work={0,0,GetSystemMetrics(SM_CXSCREEN),GetSystemMetrics(SM_CYSCREEN)};
    SystemParametersInfoW(SPI_GETWORKAREA,0,&init_work,0);
    int init_w=min(px(1100),init_work.right-init_work.left);
    int init_h=min(px(760),init_work.bottom-init_work.top);
    int init_x=init_work.left+(init_work.right-init_work.left-init_w)/2;
    int init_y=init_work.top+(init_work.bottom-init_work.top-init_h)/2;
    HWND hwnd=CreateWindowExW(WS_EX_CONTROLPARENT,APP_CLASS,APP_NAME,WS_POPUP|WS_THICKFRAME|WS_MINIMIZEBOX|WS_MAXIMIZEBOX|WS_SYSMENU|WS_CLIPCHILDREN,init_x,init_y,init_w,init_h,NULL,NULL,instance,NULL);
    if(!hwnd){nova_log_write(NOVA_LOG_ERROR,"app","window_create_failed",L"win32=%lu",GetLastError());return 3;}
    nova_log_write(NOVA_LOG_INFO,"app","window_ready",L"dpi=%d workspaces=%d",dpi,space_count);
    ShowWindow(hwnd,show==SW_HIDE?SW_HIDE:SW_MAXIMIZE);UpdateWindow(hwnd);
    open_file_manager();
    if(command&&wcsstr(command,L"--files")&&IsWindow(files_view))SetFocus(files_view);
    sync_manager_startup(hwnd);
    if(command&&wcsstr(command,L"--sync"))PostMessageW(hwnd,WM_COMMAND,ID_SYNC_MANAGER,0);
    MSG msg={0};while(GetMessageW(&msg,NULL,0,0)>0){
        if(clover_menu&&nova_clover_menu_is_open(clover_menu)){
            HWND cm_h=nova_clover_menu_hwnd(clover_menu),sm_h=nova_clover_menu_sub_hwnd(clover_menu);
            if((msg.message==WM_LBUTTONDOWN||msg.message==WM_RBUTTONDOWN||msg.message==WM_MBUTTONDOWN)&&msg.hwnd!=cm_h&&msg.hwnd!=sm_h){
                nova_clover_menu_close(clover_menu);
            }else if(msg.message==WM_KEYDOWN&&(msg.wParam==VK_ESCAPE||msg.wParam==VK_UP||msg.wParam==VK_DOWN||msg.wParam==VK_LEFT||msg.wParam==VK_RIGHT||msg.wParam==VK_RETURN)){
                SendMessageW(cm_h,WM_KEYDOWN,msg.wParam,msg.lParam);
                continue;
            }
        }
        if(handle_ctrl_wheel(&msg))continue;
        if(msg.message==WM_KEYDOWN&&msg.wParam==VK_F11){set_pinned(!pinned);continue;}
        if(msg.message==WM_KEYDOWN&&msg.wParam=='B'&&(GetKeyState(VK_CONTROL)&0x8000)&&GetAncestor(msg.hwnd,GA_ROOT)==hwnd){set_sidebar_collapsed(!sidebar_collapsed);continue;}
        if(msg.message==WM_KEYDOWN&&(GetKeyState(VK_CONTROL)&0x8000)&&msg.wParam>='1'&&msg.wParam<='8'&&GetAncestor(msg.hwnd,GA_ROOT)==hwnd){
            wchar_t cls[32]=L"";GetClassNameW(msg.hwnd,cls,32);
            if(lstrcmpW(cls,L"NovaSshTerminal")){
                int idx=(int)(msg.wParam-'0');
                if(idx>0&&idx<space_count){switch_workspace(idx);continue;}
            }
        }
        if(msg.message==WM_KEYDOWN&&msg.wParam=='K'&&(GetKeyState(VK_CONTROL)&0x8000)&&GetAncestor(msg.hwnd,GA_ROOT)==hwnd){
            wchar_t cls[32]=L"";GetClassNameW(msg.hwnd,cls,32);
            if(lstrcmpW(cls,L"NovaSshTerminal")){
                search_expanded=TRUE;if(sidebar_collapsed)set_sidebar_collapsed(FALSE);else layout_controls();
                SetFocus(search_edit);continue;
            }
        }
        if(file_manager_message(&msg))continue;
        HWND batch_window=batch_tasks_window();if(batch_window&&IsDialogMessageW(batch_window,&msg))continue;
        HWND sync_window=sync_manager_window();if(sync_window&&IsDialogMessageW(sync_window,&msg))continue;
        if(msg.message==WM_KEYDOWN&&msg.wParam==VK_F11){set_pinned(!pinned);continue;}
        if(msg.message==WM_KEYDOWN&&((msg.hwnd==search_edit&&(msg.wParam==VK_RETURN||msg.wParam==VK_ESCAPE))||(pinned&&msg.wParam==VK_ESCAPE))){DispatchMessageW(&msg);continue;}
        if(!IsDialogMessageW(hwnd,&msg)){TranslateMessage(&msg);DispatchMessageW(&msg);}
    }
    DeleteObject(body_font);DeleteObject(small_font);if(title_font)DeleteObject(title_font);DeleteObject(metric_font);DeleteObject(background);DeleteObject(panel_brush);store_close();nova_log_write(NOVA_LOG_INFO,"app","stop",L"exit=%llu",(unsigned long long)msg.wParam);nova_log_close();CloseHandle(mutex);OleUninitialize();return (int)msg.wParam;
}
