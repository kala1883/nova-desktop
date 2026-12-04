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
#include <uxtheme.h>
#include <dwmapi.h>
#include <stdio.h>
#include <stdlib.h>
#include <wchar.h>
#include <math.h>
#include "core/workspace.h"
#include "core/launch_queue.h"
#include "platform/shell_icons.h"
#include "ui/hold_drag.h"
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
#define ID_ADD_TO_SPACE_BASE 140
#define STATS_TIMER 1
#define MONITOR_DRAG_TIMER 7702
#define MONITOR_HOLD_MS 350
#define START_PIN_TIMER 2
#define START_DESKTOP_TIMER 4
#define WHEEL_SAVE_TIMER 5

static HoldDrag hold_drag;
static Workspace spaces[MAX_WORKSPACES];
static int space_count=4, active_space, dpi=96;
static HWND main_window, space_list, app_list, search_edit, name_edit;
static HWND add_button, folder_button, launch_button, pin_button, desktop_button, settings_button, new_button, sidebar_button, tooltip, hover_button;
static HWND minimize_button, maximize_button, close_button, system_dashboard;
static HWND files_view;
static BOOL files_page;
static BOOL storage_failed;
static HFONT body_font, small_font, title_font, brand_font, metric_font;
static HBRUSH background, panel_brush, input_brush;
static HIMAGELIST images;
static NOTIFYICONDATAW tray;
static UINT taskbar_message;
static BOOL pinned, prefer_pin, desktop_mode, prefer_desktop, sidebar_collapsed, editing_name, startup_enabled, test_mode, bulk_launch_running;
BOOL nova_english=FALSE;
BOOL nova_light_theme=FALSE;
wchar_t nova_font_family[32]=NOVA_FONT_FAMILY_DEFAULT;
int nova_font_size=NOVA_UI_FONT_DEFAULT;
BOOL nova_font_medium=FALSE;
wchar_t nova_terminal_font_family[32]=NOVA_TERM_FONT_FAMILY_DEFAULT;
int nova_terminal_font_size=NOVA_TERM_FONT_DEFAULT;
int nova_workspace_icon_size=NOVA_WORKSPACE_ICON_DEFAULT;
int nova_files_icon_size=NOVA_FILES_ICON_DEFAULT;
static int workspace_wheel_delta;
static BOOL workspace_size_dirty;
static int test_launch_count;
static unsigned paint_generation;
static RECT floating_rect;
static BOOL floating_was_zoomed;
static LONG_PTR floating_style, floating_exstyle;
static wchar_t config_path[MAX_PATH], notice[256]=L"拖入项目添加 · 双击启动 · Ctrl+K 搜索";
static int visible_app_count;
static BOOL search_filtering;
static wchar_t configuration_directory[MAX_PATH];
static ULONGLONG prev_idle, prev_kernel, prev_user;
static int system_cpu=-1, memory_load=-1;
static BOOL stats_baseline;
static wchar_t dashboard_description[1536];
static int space_rows[MAX_WORKSPACES];
static long long space_order[MAX_WORKSPACES];
static int workspace_drag_from=-1,workspace_drag_to=-1;
static POINT workspace_drag_point;
static BOOL workspace_dragging;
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
static int caption_height(void){return px(30);}
static void refresh_apps(void);
static void layout_controls(void);
static BOOL save_config(void);
static BOOL set_pinned(BOOL value);
static BOOL set_desktop_mode(BOOL value);
static void set_sidebar_collapsed(BOOL value);
static void refresh_spaces(void);
static void launch_workspace(void);
static void error_message(const wchar_t *message);
static void end_name_edit(BOOL commit);
static void edit_name(void);
static void delete_space(void);
static void apply_language(BOOL english);
static void update_dashboard_description(void);
static void show_workspace_page(void){
    if(active_space==0){if(IsWindow(files_view))SetFocus(files_view);return;}
    files_page=FALSE;file_manager_hide();
    HWND controls[]={search_edit,add_button,folder_button,launch_button,app_list};
    for(unsigned i=0;i<sizeof(controls)/sizeof(controls[0]);i++)ShowWindow(controls[i],SW_SHOW);
    layout_controls();SetFocus(app_list);
}
static void open_file_manager(void){
    end_name_edit(TRUE);
    wchar_t directory[MAX_PATH];lstrcpynW(directory,config_path,MAX_PATH);
    wchar_t *slash=wcsrchr(directory,L'\\');if(slash)*slash=0;
    if(configuration_directory[0])lstrcpyW(directory,configuration_directory);
    files_view=file_manager_open(main_window,directory);
    if(!files_view){error_message(nova_text(L"无法打开文件管理页面。",L"Unable to open the file manager."));return;}
    files_page=TRUE;
    HWND controls[]={search_edit,add_button,folder_button,launch_button,app_list,name_edit};
    for(unsigned i=0;i<sizeof(controls)/sizeof(controls[0]);i++)ShowWindow(controls[i],SW_HIDE);
    layout_controls();SetFocus(files_view);
}

static void set_notice(const wchar_t *text) {
    lstrcpynW(notice,text,256);
    if(main_window) { RECT r; GetClientRect(main_window,&r); r.top=r.bottom-px(62); InvalidateRect(main_window,&r,FALSE); }
}
static void error_message(const wchar_t *message) { if(test_mode){fwprintf(stderr,L"NOVA error: %ls\n",message);return;} MessageBoxW(main_window,message,APP_NAME,MB_OK|MB_ICONWARNING); }

static void defaults(void) {
    ZeroMemory(spaces,sizeof(spaces)); space_count=4; active_space=0;
    const wchar_t *names[]={L"目录",L"开发",L"创作",L"专注"};
    for(int i=0;i<4;i++){lstrcpyW(spaces[i].name,names[i]);spaces[i].items_loaded=1;}
    spaces[1].app_count=1; lstrcpyW(spaces[1].apps[0].name,L"PowerShell"); lstrcpyW(spaces[1].apps[0].target,L"powershell.exe");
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
    /* Older releases wrote ANSI INIs. Repair only recognizable placeholder names. */
    BOOL repaired=repair_loaded_names();
    if(repaired)set_notice(nova_text(L"已在 JSON 迁移中修复旧版默认名称；原 INI 保留。",L"Legacy default names were repaired during JSON migration; the original INI was preserved."));
}

static void load_config(void){
    storage_failed=FALSE;defaults();if(!ensure_storage())return;
    nova_english=store_int(L"app",L"Nova",L"Language",0)!=0;
    nova_light_theme=store_int(L"app",L"Nova",L"LightTheme",0)!=0;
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
    nova_files_icon_size=store_int(L"app",L"Nova",L"FilesIconSize",NOVA_FILES_ICON_DEFAULT);
    if(nova_files_icon_size<NOVA_FILES_ICON_MIN||nova_files_icon_size>NOVA_FILES_ICON_MAX)nova_files_icon_size=NOVA_FILES_ICON_DEFAULT;
    lstrcpynW(notice,nova_text(L"拖入项目添加 · 双击启动 · Ctrl+K 搜索",L"Drop items to add · Double-click to launch · Ctrl+K to search"),256);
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

/* A WeChat-style pin changes only the topmost band; geometry and ownership stay unchanged. */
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
static int sidebar_width(void){return px(sidebar_collapsed?70:228);}
static int content_left(void){return sidebar_width()+px(26);}
static void workspace_button_metrics(int *launch_w,int *add_w,int *folder_w,int *control_h){
    int extra=max(0,nova_ui_font_size()-NOVA_UI_FONT_DEFAULT);
    if(launch_w)*launch_w=px(116+extra*6);
    if(add_w)*add_w=px(96+extra*5);
    if(folder_w)*folder_w=px(108+extra*6);
    if(control_h)*control_h=px(36+extra);
}
static void paint_edit_frame(HDC dc,HWND edit){
    if(!edit||!IsWindowVisible(edit))return;
    RECT rect;GetWindowRect(edit,&rect);
    MapWindowPoints(NULL,main_window,(POINT*)&rect,2);
    OffsetRect(&rect,0,-caption_height());
    InflateRect(&rect,px(3),px(3));
    nova_draw_rounded_box(dc,rect,px(7),BG,nova_theme_input(),nova_theme_border(),TRUE);
}
static void paint(HDC dc,RECT client) {
    RECT title=box(0,0,client.right,caption_height());HBRUSH titlebrush=CreateSolidBrush(nova_theme_titlebar());FillRect(dc,&title,titlebrush);DeleteObject(titlebrush);
    HICON app_icon=(HICON)LoadImageW(GetModuleHandleW(NULL),MAKEINTRESOURCEW(IDI_NOVA),IMAGE_ICON,px(16),px(16),LR_SHARED);
    if(app_icon)DrawIconEx(dc,px(10),(caption_height()-px(16))/2,app_icon,px(16),px(16),0,NULL,DI_NORMAL);
    text(dc,APP_NAME,box(px(app_icon?32:12),0,client.right-px(316),caption_height()),small_font,TEXT,DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS);
    int saved=SaveDC(dc);IntersectClipRect(dc,0,caption_height(),client.right,client.bottom);
    SetViewportOrgEx(dc,0,caption_height(),NULL);client.bottom-=caption_height();
    FillRect(dc,&client,background);
    RECT top_rule=box(0,0,client.right,1);HBRUSH sep=CreateSolidBrush(nova_theme_border());if(sep){FillRect(dc,&top_rule,sep);DeleteObject(sep);}
    RECT island=box(px(10),px(10),sidebar_width()-px(14),max(px(40),client.bottom-px(20)));
    nova_draw_rounded_box(dc,island,px(12),BG,PANEL,nova_theme_border(),TRUE);
    if(!sidebar_collapsed){
        text(dc,L"NOVA",box(px(24),px(24),px(130),px(36)),brand_font,TEXT,DT_LEFT);
        text(dc,nova_text(L"工作区",L"WORKSPACES"),box(px(24),px(76),px(126),px(22)),small_font,MUTED,DT_LEFT);
    }
    if(!files_page){
        int left=content_left(),width=client.right-left-px(32);
        int launch_w=0,control_h=0;workspace_button_metrics(&launch_w,NULL,NULL,&control_h);
        text(dc,active_space==0?nova_text(L"目录",L"Files"):spaces[active_space].name,box(left,px(27),max(px(80),width-launch_w-px(16)),px(47)),title_font,TEXT,DT_LEFT|DT_END_ELLIPSIS);
        paint_edit_frame(dc,search_edit);
        if(editing_name)paint_edit_frame(dc,name_edit);
        wchar_t section[96];
        if(search_filtering)swprintf(section,96,nova_text(L"启动项 · 匹配 %d / 共 %d 项",L"LAUNCH ITEMS · %d OF %d MATCHING"),visible_app_count,spaces[active_space].app_count);
        else swprintf(section,96,nova_text(L"启动项 · %d / %d",L"LAUNCH ITEMS · %d / %d"),spaces[active_space].app_count,MAX_APPS);
        int section_y=px(157)+max(0,control_h-px(36));
        text(dc,section,box(left,section_y,width,px(25)),small_font,MUTED,DT_LEFT|DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS);
        RECT status=box(left,client.bottom-px(56),width,px(50));FillRect(dc,&status,background);
        text(dc,notice,box(left,client.bottom-px(49),width,px(23)),small_font,MUTED,DT_LEFT|DT_SINGLELINE|DT_END_ELLIPSIS);
    }

    RestoreDC(dc,saved);
}
static void create_fonts(void) {
    HFONT next_body=nova_create_ui_font(dpi,15,FW_NORMAL);
    HFONT next_small=nova_create_ui_font(dpi,12,FW_NORMAL);
    HFONT next_title=nova_create_ui_font(dpi,32,FW_SEMIBOLD);
    HFONT next_metric=CreateFontW(-px(23),0,0,0,nova_ui_font_weight_for(FW_SEMIBOLD,nova_font_medium),0,0,0,DEFAULT_CHARSET,0,0,ANTIALIASED_QUALITY,0,L"Segoe UI");
    HFONT next_brand=CreateFontW(-px(29),0,0,0,FW_BOLD,0,0,0,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Segoe UI");
    if(next_body){if(body_font)DeleteObject(body_font);body_font=next_body;}
    if(next_small){if(small_font)DeleteObject(small_font);small_font=next_small;}
    if(next_title){if(title_font)DeleteObject(title_font);title_font=next_title;}
    if(next_metric){if(metric_font)DeleteObject(metric_font);metric_font=next_metric;}
    if(next_brand){if(brand_font)DeleteObject(brand_font);brand_font=next_brand;}
}
static void apply_workspace_icon_spacing(void){
    if(!app_list)return;
    int icon_size=nova_workspace_icon_size_value();
    int font_extra=max(0,(nova_ui_font_size()-NOVA_UI_FONT_DEFAULT)*3);
    ListView_SetIconSpacing(app_list,px(icon_size+96),px(icon_size+72+font_extra));
}
static void apply_fonts_to_window(void){
    if(!main_window)return;
    HWND controls[]={space_list,system_dashboard,new_button,sidebar_button,settings_button,pin_button,desktop_button,minimize_button,maximize_button,close_button,search_edit,add_button,folder_button,launch_button,app_list,name_edit};
    for(unsigned i=0;i<sizeof(controls)/sizeof(controls[0]);i++)if(controls[i])SendMessageW(controls[i],WM_SETFONT,(WPARAM)body_font,FALSE);
    if(space_list)SendMessageW(space_list,LB_SETITEMHEIGHT,0,px(max(44,nova_ui_font_size()*2+12)));
    if(search_edit)SendMessageW(search_edit,EM_SETMARGINS,EC_LEFTMARGIN|EC_RIGHTMARGIN,MAKELPARAM(px(8),px(8)));
    if(name_edit)SendMessageW(name_edit,EM_SETMARGINS,EC_LEFTMARGIN|EC_RIGHTMARGIN,MAKELPARAM(px(8),px(8)));
    apply_workspace_icon_spacing();
    batch_tasks_appearance_changed();
    sync_manager_appearance_changed();
    layout_controls();
    RedrawWindow(main_window,NULL,NULL,RDW_INVALIDATE|RDW_ALLCHILDREN|RDW_UPDATENOW);
}
static HWND control(const wchar_t *cls,const wchar_t *caption,DWORD style,int id) {
    HWND h=CreateWindowExW(0,cls,caption,WS_CHILD|WS_VISIBLE|WS_TABSTOP|style,0,0,10,10,main_window,(HMENU)(INT_PTR)id,GetModuleHandleW(NULL),NULL);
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
static void apply_language(BOOL english){
    if(nova_english==english&&main_window)return;
    nova_english=english;
    if(!main_window)return;
    SetWindowTextW(new_button,nova_text(L"新建工作区",L"New workspace"));
    SetWindowTextW(sidebar_button,sidebar_collapsed?nova_text(L"展开侧边栏 (Ctrl+B)",L"Expand sidebar (Ctrl+B)"):nova_text(L"折叠侧边栏 (Ctrl+B)",L"Collapse sidebar (Ctrl+B)"));
    SetWindowTextW(settings_button,nova_text(L"设置",L"Settings"));
    SetWindowTextW(pin_button,pinned?nova_text(L"取消置顶 (F11)",L"Unpin (F11)"):nova_text(L"窗口置顶 (F11)",L"Always on top (F11)"));
    SetWindowTextW(desktop_button,desktop_mode?nova_text(L"退出桌面围栏",L"Leave desktop fence"):nova_text(L"放到桌面",L"Place on desktop"));
    SetWindowTextW(minimize_button,nova_text(L"最小化",L"Minimize"));
    SetWindowTextW(maximize_button,IsZoomed(main_window)?nova_text(L"还原",L"Restore"):nova_text(L"最大化",L"Maximize"));
    SetWindowTextW(close_button,nova_text(L"关闭",L"Close"));
    SetWindowTextW(add_button,nova_text(L"添加文件",L"Add file"));SetWindowTextW(folder_button,nova_text(L"添加文件夹",L"Add folder"));SetWindowTextW(launch_button,nova_text(L"全部启动",L"Launch all"));
    SetWindowTextW(app_list,nova_text(L"工作区启动项",L"Workspace launch items"));
    SendMessageW(search_edit,EM_SETCUEBANNER,TRUE,(LPARAM)nova_text(L"搜索当前工作区  Ctrl+K",L"Search this workspace  Ctrl+K"));
    update_tooltip(desktop_button,nova_text(L"桌面围栏 / 恢复普通窗口",L"Desktop fence / restore normal window"));
    update_tooltip(pin_button,nova_text(L"置顶 / 取消置顶 (F11)",L"Always on top / unpin (F11)"));
    update_tooltip(settings_button,nova_text(L"设置（外观、任务、同步、监控与工作区）",L"Settings (appearance, tasks, sync, monitor, workspaces)"));
    update_tooltip(new_button,nova_text(L"新建工作区（最多 8 个）",L"New workspace (up to 8)"));
    update_tooltip(sidebar_button,sidebar_collapsed?nova_text(L"展开侧边栏 (Ctrl+B)",L"Expand sidebar (Ctrl+B)"):nova_text(L"折叠侧边栏 (Ctrl+B)",L"Collapse sidebar (Ctrl+B)"));
    update_tooltip(launch_button,nova_text(L"将当前工作区的每个项目各打开一次",L"Open every item in this workspace once"));
    update_tooltip(minimize_button,nova_text(L"最小化",L"Minimize"));update_tooltip(maximize_button,nova_text(L"最大化 / 还原",L"Maximize / restore"));update_tooltip(close_button,nova_text(L"关闭",L"Close"));
    update_dashboard_description();
    refresh_spaces();
    batch_tasks_language_changed();
    sync_manager_language_changed();
    file_manager_close();files_view=NULL;
    if(files_page)open_file_manager();
    set_notice(nova_text(L"界面语言已切换为简体中文。",L"Interface language changed to English."));
    save_config();layout_controls();InvalidateRect(main_window,NULL,TRUE);
}
static void apply_theme(BOOL light){
    if(nova_light_theme==light&&main_window)return;
    nova_light_theme=light;
    nova_apply_uxtheme_mode(light);
    if(!main_window)return;
    HBRUSH next_bg=CreateSolidBrush(BG),next_panel=CreateSolidBrush(PANEL),next_input=CreateSolidBrush(nova_theme_input());
    if(next_bg){if(background)DeleteObject(background);background=next_bg;SetClassLongPtrW(main_window,GCLP_HBRBACKGROUND,(LONG_PTR)background);}
    if(next_panel){if(panel_brush)DeleteObject(panel_brush);panel_brush=next_panel;}
    if(next_input){if(input_brush)DeleteObject(input_brush);input_brush=next_input;}
    nova_apply_window_chrome(main_window);
    if(app_list){
        ListView_SetBkColor(app_list,BG);ListView_SetTextBkColor(app_list,BG);ListView_SetTextColor(app_list,TEXT);
        SetWindowTheme(app_list,light?L"Explorer":L"DarkMode_Explorer",NULL);
        InvalidateRect(app_list,NULL,TRUE);
    }
    if(system_dashboard)InvalidateRect(system_dashboard,NULL,FALSE);
    batch_tasks_appearance_changed();
    sync_manager_appearance_changed();
    if(files_page){file_manager_close();files_view=NULL;open_file_manager();}
    set_notice(nova_text(light?L"已切换为京都和纸（亮色）主题。":L"已切换为黑曜工作站（暗色）主题。",light?L"Switched to Kyoto Paper (Light) theme.":L"Switched to Obsidian (Dark) theme."));
    save_config();RedrawWindow(main_window,NULL,NULL,RDW_INVALIDATE|RDW_ALLCHILDREN|RDW_UPDATENOW);
}
/* Only the small dashboard is supersampled; no animation timer or full-window buffer. */
static POINT gauge_point(int x,int y,int radius,double fraction){
    double angle=(135.0+270.0*fraction)*3.14159265358979323846/180.0;
    POINT p={x+(LONG)lround(radius*cos(angle)),y+(LONG)lround(radius*sin(angle))};return p;
}
static void gauge_arc(HDC dc,int x,int y,int radius,int width,COLORREF color,double fraction){
    if(fraction<=0.0)return;
    if(fraction>1.0)fraction=1.0;
    POINT points[73];int count=(int)ceil(72*fraction);if(count<1)count=1;
    for(int i=0;i<=count;i++)points[i]=gauge_point(x,y,radius,fraction*i/count);
    LOGBRUSH brush={BS_SOLID,color,0};HPEN pen=ExtCreatePen(PS_GEOMETRIC|PS_SOLID|PS_ENDCAP_ROUND|PS_JOIN_ROUND,width,&brush,0,NULL);
    if(!pen)return;
    HGDIOBJ old=SelectObject(dc,pen);Polyline(dc,points,count+1);SelectObject(dc,old);DeleteObject(pen);
}
static void gauge_symbol(HDC dc,int x,int y,int kind,BOOL compact,COLORREF color){
    BOOL memory=kind==MON_RAM;
    int unit=px(compact?1:2);if(unit<1)unit=1;
    HPEN pen=CreatePen(PS_SOLID,px(1),color);if(!pen)return;
    HGDIOBJ old=SelectObject(dc,pen),brush=SelectObject(dc,GetStockObject(NULL_BRUSH));
    if(kind==MON_DISK){Rectangle(dc,x-5*unit,y-4*unit,x+5*unit,y+4*unit);Ellipse(dc,x-3*unit,y-3*unit,x+3*unit,y+3*unit);Ellipse(dc,x-unit,y-unit,x+unit,y+unit);}
    else if(kind==MON_GPU){Rectangle(dc,x-6*unit,y-4*unit,x+6*unit,y+4*unit);Ellipse(dc,x-3*unit,y-3*unit,x+3*unit,y+3*unit);}
    else if(kind==MON_NET){
        /* RJ45 socket: same hardware-outline style as the other glyphs. */
        POINT port[]={{x-6*unit,y-4*unit},{x+6*unit,y-4*unit},{x+6*unit,y+2*unit},
            {x+3*unit,y+2*unit},{x+3*unit,y+4*unit},{x-3*unit,y+4*unit},
            {x-3*unit,y+2*unit},{x-6*unit,y+2*unit},{x-6*unit,y-4*unit}};
        Polyline(dc,port,sizeof(port)/sizeof(port[0]));
        for(int i=-3;i<=3;i+=2){MoveToEx(dc,x+i*unit,y-3*unit,NULL);LineTo(dc,x+i*unit,y-unit);}
    }
    else if(memory){
        Rectangle(dc,x-6*unit,y-3*unit,x+6*unit,y+3*unit);
        for(int i=-3;i<=3;i+=3)Rectangle(dc,x+(i-1)*unit,y-unit,x+(i+1)*unit,y+unit);
        for(int i=-4;i<=4;i+=2){MoveToEx(dc,x+i*unit,y+3*unit,NULL);LineTo(dc,x+i*unit,y+5*unit);}
    }else{
        Rectangle(dc,x-3*unit,y-3*unit,x+3*unit,y+3*unit);
        Rectangle(dc,x-unit,y-unit,x+unit,y+unit);
        for(int i=-2;i<=2;i+=2){
            MoveToEx(dc,x+i*unit,y-5*unit,NULL);LineTo(dc,x+i*unit,y-3*unit);
            MoveToEx(dc,x+i*unit,y+3*unit,NULL);LineTo(dc,x+i*unit,y+5*unit);
            MoveToEx(dc,x-5*unit,y+i*unit,NULL);LineTo(dc,x-3*unit,y+i*unit);
            MoveToEx(dc,x+3*unit,y+i*unit,NULL);LineTo(dc,x+5*unit,y+i*unit);
        }
    }
    SelectObject(dc,brush);SelectObject(dc,old);DeleteObject(pen);
}
static int monitor_columns(void){return sidebar_collapsed?1:monitor.columns;}
static BOOL monitor_cell(int index,int width,int height,RECT *cell){
    int count=monitor_count(),columns=monitor_columns(),rows=(count+columns-1)/columns;
    if(index<0||index>=count||width<=0||height<=0||!rows)return FALSE;
    int col=index%columns,row=index/columns;
    *cell=(RECT){width*col/columns,height*row/rows,width*(col+1)/columns,height*(row+1)/rows};return TRUE;
}
static int monitor_hit(HWND hwnd,POINT point,BOOL allow_empty){
    RECT bounds,cell;GetClientRect(hwnd,&bounds);
    if(!PtInRect(&bounds,point))return -1;
    int count=monitor_count();
    for(int i=0;i<count;i++)if(monitor_cell(i,bounds.right,bounds.bottom,&cell)&&PtInRect(&cell,point))return i;
    if(allow_empty&&count){int columns=monitor_columns(),rows=(count+columns-1)/columns;
        int row=point.y*rows/bounds.bottom,col=point.x*columns/bounds.right;
        if(row*columns+col>=count)return count-1;}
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
static void dashboard_surface(HDC dc,int width,int height,BOOL highlighted,BOOL pressed){
    (void)highlighted;(void)pressed;
    RECT bounds=box(0,0,width,height);FillRect(dc,&bounds,panel_brush);
    int count=monitor_count();if(!count)return;
    int index=0;
    for(int i=0;i<MON_COUNT;i++){
        int kind=monitor.order[i],mask=monitor.mask[kind];if(!mask)continue;
        RECT cell;int visible_index=index++;
        if(!monitor_cell(visible_index,width,height,&cell))continue;
        if(monitor_dragging&&visible_index==monitor_drag_from){HBRUSH ghost=CreateSolidBrush(nova_theme_drag_ghost());if(ghost){FillRect(dc,&cell,ghost);DeleteObject(ghost);}}
        int cw=cell.right-cell.left,ch=cell.bottom-cell.top,x=(cell.left+cell.right)/2;
        int attrs=0,primary=-1;for(int a=0;a<monitor_attrs[kind];a++)if(mask&(1<<a)){attrs++;if(primary<0)primary=a;}
        BOOL compact=cw<px(88)||ch<px(85);int line=px(compact?11:15);
        if(attrs>1&&line*attrs+px(17)>ch)line=(ch-px(17))/attrs;
        if(line<px(8))line=px(8);
        BOOL arc=monitor_percent(kind,primary)&&ch>=px(56)+line*(attrs-1)&&cw>=px(42);
        int top=cell.top+px(2);
        int saved=SaveDC(dc);IntersectClipRect(dc,cell.left,cell.top,cell.right,cell.bottom);
        HFONT compact_font=line<px(12)?CreateFontW(-line,0,0,0,FW_NORMAL,0,0,0,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Segoe UI"):NULL;
        if(kind==MON_NET)monitor_network_surface(dc,cell,mask,attrs,line,compact_font);
        else if(arc){
            int radius=(cw-px(12))/2,vertical=(ch-line*(attrs-1)-px(6))/2;if(radius>vertical)radius=vertical;if(radius>px(42))radius=px(42);
            int y=top+radius+px(2);
            double v=kind==MON_CPU?system_cpu:kind==MON_RAM?memory_load:monitor_value[kind][primary];
            gauge_arc(dc,x,y,radius,px(compact?3:4),nova_theme_gauge_track(),1.0);
            if(v>=0)gauge_arc(dc,x,y,radius,px(compact?3:4),nova_theme_monitor_color(kind),v/100.0);
            gauge_symbol(dc,x,y-px(8),kind,TRUE,nova_theme_monitor_color(kind));
            wchar_t value[64];monitor_format(kind,primary,value,64);if(v<0)lstrcpyW(value,L"\x2014");
            text(dc,value,box(cell.left,y-px(1),cw,px(19)),compact?small_font:metric_font,TEXT,DT_CENTER|DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS);
            top=y+radius+px(3);
        }else{
            gauge_symbol(dc,cell.left+px(12),top+px(7),kind,TRUE,nova_theme_monitor_color(kind));
            text(dc,monitor_name(kind),box(cell.left+px(23),top,cw-px(24),px(14)),small_font,nova_theme_monitor_color(kind),DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS);
            top+=px(15);
        }
        for(int a=0;kind!=MON_NET&&a<monitor_attrs[kind];a++)if((mask&(1<<a))&&(!arc||a!=primary)){
            wchar_t value[64],label[100];monitor_format(kind,a,value,64);
            if(cw<px(78)){
                const wchar_t *short_label=kind==MON_NET&&a==0?L"↓":kind==MON_NET&&a==1?L"↑":L"";
                swprintf(label,100,L"%ls%ls",short_label,wcscmp(value,nova_text(L"暂无数据",L"N/A"))?value:L"N/A");
            }else swprintf(label,100,L"%ls %ls",monitor_attr(kind,a),value);
            text(dc,label,box(cell.left+px(2),top,cw-px(4),line),compact_font?compact_font:small_font,TEXT,DT_CENTER|DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS);top+=line;
        }
        RestoreDC(dc,saved);if(compact_font)DeleteObject(compact_font);
        if(monitor_dragging&&visible_index==monitor_drag_to&&monitor_drag_to!=monitor_drag_from){
            HPEN edge=CreatePen(PS_SOLID,px(2),nova_theme_drag_marker());if(edge){HGDIOBJ old=SelectObject(dc,edge);HGDIOBJ brush=SelectObject(dc,GetStockObject(NULL_BRUSH));
                RECT mark=cell;InflateRect(&mark,-px(2),-px(2));Rectangle(dc,mark.left,mark.top,mark.right,mark.bottom);
                SelectObject(dc,brush);SelectObject(dc,old);DeleteObject(edge);}
        }
    }
}
static void draw_dashboard(DRAWITEMSTRUCT *d){
    int width=d->rcItem.right-d->rcItem.left,height=d->rcItem.bottom-d->rcItem.top;if(width<=0||height<=0)return;
    BOOL highlighted=hover_button==d->hwndItem||(d->itemState&ODS_FOCUS),pressed=(d->itemState&ODS_SELECTED)!=0;
    HDC buffer=CreateCompatibleDC(d->hDC);HBITMAP bitmap=buffer?CreateCompatibleBitmap(d->hDC,width*2,height*2):NULL;
    if(buffer&&bitmap){
        HGDIOBJ old=SelectObject(buffer,bitmap);SetMapMode(buffer,MM_ANISOTROPIC);SetWindowExtEx(buffer,width,height,NULL);SetViewportExtEx(buffer,width*2,height*2,NULL);
        dashboard_surface(buffer,width,height,highlighted,pressed);
        SetMapMode(buffer,MM_TEXT);int saved=SaveDC(d->hDC);SetStretchBltMode(d->hDC,HALFTONE);SetBrushOrgEx(d->hDC,0,0,NULL);
        StretchBlt(d->hDC,d->rcItem.left,d->rcItem.top,width,height,buffer,0,0,width*2,height*2,SRCCOPY);RestoreDC(d->hDC,saved);
        SelectObject(buffer,old);
    }else dashboard_surface(d->hDC,width,height,highlighted,pressed);
    if(bitmap)DeleteObject(bitmap);
    if(buffer)DeleteDC(buffer);
    if(d->itemState&ODS_FOCUS){RECT focus=d->rcItem;InflateRect(&focus,-px(4),-px(4));DrawFocusRect(d->hDC,&focus);}
}

static void draw_icon(DRAWITEMSTRUCT *d){
    BOOL active=(d->CtlID==ID_PIN&&pinned)||(d->CtlID==ID_DESKTOP&&desktop_mode);
    BOOL panel_icon=d->CtlID==ID_NEW||d->CtlID==ID_SIDEBAR;
    BOOL caption=!panel_icon;
    BOOL close_hot=caption&&d->CtlID==ID_CLOSE&&(hover_button==d->hwndItem||(d->itemState&ODS_SELECTED));
    COLORREF fill=active?nova_theme_accent():(hover_button==d->hwndItem||(d->itemState&ODS_SELECTED))?nova_theme_hover():panel_icon?PANEL:BG;
    if(caption)fill=active?nova_theme_accent():close_hot?nova_theme_close_hot():(hover_button==d->hwndItem||(d->itemState&ODS_SELECTED))?nova_theme_hover():nova_theme_titlebar();
    if(panel_icon){RECT pill=d->rcItem;InflateRect(&pill,-px(2),-px(2));nova_draw_rounded_box(d->hDC,pill,px(7),PANEL,fill,fill,FALSE);}
    else{HBRUSH bg=CreateSolidBrush(fill);FillRect(d->hDC,&d->rcItem,bg);DeleteObject(bg);}
    COLORREF color=(d->itemState&ODS_DISABLED)?nova_theme_disabled():(active||close_hot)?nova_theme_primary_text():TEXT;
    HPEN pen=CreatePen(PS_SOLID,caption?px(1):px(2),color);HGDIOBJ oldpen=SelectObject(d->hDC,pen),oldbrush=SelectObject(d->hDC,GetStockObject(NULL_BRUSH));
    int x=(d->rcItem.left+d->rcItem.right)/2,y=(d->rcItem.top+d->rcItem.bottom)/2;
    if(d->CtlID==ID_NEW){MoveToEx(d->hDC,x-px(7),y,NULL);LineTo(d->hDC,x+px(7),y);MoveToEx(d->hDC,x,y-px(7),NULL);LineTo(d->hDC,x,y+px(7));}
    else if(d->CtlID==ID_SIDEBAR){
        int direction=sidebar_collapsed?1:-1;
        MoveToEx(d->hDC,x-direction*px(3),y-px(6),NULL);LineTo(d->hDC,x+direction*px(3),y);LineTo(d->hDC,x-direction*px(3),y+px(6));
    }
    else if(d->CtlID==ID_MINIMIZE){MoveToEx(d->hDC,x-px(5),y,NULL);LineTo(d->hDC,x+px(5),y);}
    else if(d->CtlID==ID_CLOSE){MoveToEx(d->hDC,x-px(5),y-px(5),NULL);LineTo(d->hDC,x+px(5),y+px(5));MoveToEx(d->hDC,x+px(5),y-px(5),NULL);LineTo(d->hDC,x-px(5),y+px(5));}
    else if(d->CtlID==ID_MAXIMIZE){
        if(IsZoomed(main_window)){Rectangle(d->hDC,x-px(3),y-px(5),x+px(5),y+px(3));HBRUSH b=CreateSolidBrush(fill);RECT r=box(x-px(5),y-px(3),px(8),px(8));FillRect(d->hDC,&r,b);DeleteObject(b);Rectangle(d->hDC,r.left,r.top,r.right,r.bottom);}
        else Rectangle(d->hDC,x-px(5),y-px(5),x+px(5),y+px(5));
    }
    else if(d->CtlID==ID_PIN){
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
static void move(HWND h,int x,int y,int w,int height){MoveWindow(h,x,y+caption_height(),w,height,TRUE);}
static void layout_controls(void) {
    if(!app_list)return;
    monitor_detail_hide();
    RECT r;GetClientRect(main_window,&r);r.bottom-=caption_height();int left=content_left(),width=r.right-left-px(32);
    int list_x=px(sidebar_collapsed?11:20),list_width=sidebar_collapsed?px(48):(sidebar_width()-list_x-px(16));
    int columns=monitor_columns(),rows=(monitor_count()+columns-1)/columns,attrs=1;
    for(int i=0;i<MON_COUNT;i++){int n=0;for(int a=0;a<monitor_attrs[i];a++)if(monitor.mask[i]&(1<<a))n++;if(n>attrs)attrs=n;}
    int dashboard_height=rows*px((sidebar_collapsed?52:100)+(attrs-1)*14);
    int maximum=r.bottom-px(196);if(maximum<0)maximum=0;if(dashboard_height>maximum)dashboard_height=maximum;
    int dashboard_top=r.bottom-px(22)-dashboard_height;
    ShowWindow(system_dashboard,rows?SW_SHOW:SW_HIDE);
    int list_height=dashboard_top-px(122);if(list_height<px(44))list_height=px(44);
    move(space_list,list_x,px(110),list_width,list_height);
    move(system_dashboard,list_x,dashboard_top,list_width,dashboard_height);
    move(sidebar_button,px(sidebar_collapsed?18:174),px(sidebar_collapsed?20:25),px(36),px(36));
    move(new_button,px(sidebar_collapsed?18:174),px(66),px(36),px(36));
    HWND caption_buttons[]={settings_button,desktop_button,pin_button,minimize_button,maximize_button,close_button};
    for(int i=0;i<6;i++)MoveWindow(caption_buttons[i],r.right-px(46)*(6-i),0,px(46),caption_height(),TRUE);
    SetWindowTextW(maximize_button,IsZoomed(main_window)?nova_text(L"还原",L"Restore"):nova_text(L"最大化",L"Maximize"));
    int launch_w=0,add_w=0,folder_w=0,control_h=0;
    workspace_button_metrics(&launch_w,&add_w,&folder_w,&control_h);
    int right_edge=r.right-px(32);
    move(launch_button,right_edge-launch_w,px(27),launch_w,control_h+px(4));
    int folder_x=right_edge-folder_w;
    int add_x=folder_x-px(8)-add_w;
    int search_w=max(px(120),add_x-px(12)-left);
    move(search_edit,left,px(98),search_w,control_h-px(2));
    move(add_button,add_x,px(97),add_w,control_h);
    move(folder_button,folder_x,px(97),folder_w,control_h);
    int list_top=px(190)+max(0,control_h-px(36));
    move(app_list,left,list_top,width,max(px(60),r.bottom-list_top-px(65)));
    move(name_edit,left,px(30),max(px(120),width-launch_w-px(16)),control_h+px(3));
    if(IsWindow(files_view))move(files_view,sidebar_width()+px(8),0,r.right-sidebar_width()-px(16),r.bottom-px(8));
    if(files_page)file_manager_update_visibility();
    InvalidateRect(main_window,NULL,FALSE);
}
static void set_sidebar_collapsed(BOOL value){
    if(value==sidebar_collapsed)return;
    if(monitor_drag_from>=0)monitor_drag_reset(system_dashboard);
    if(hold_drag.dragging||hold_drag.armed)hold_drag_cancel(&hold_drag);
    end_name_edit(TRUE);sidebar_collapsed=value;
    SetWindowTextW(sidebar_button,sidebar_collapsed?nova_text(L"展开侧边栏 (Ctrl+B)",L"Expand sidebar (Ctrl+B)"):nova_text(L"折叠侧边栏 (Ctrl+B)",L"Collapse sidebar (Ctrl+B)"));
    update_tooltip(sidebar_button,sidebar_collapsed?nova_text(L"展开侧边栏 (Ctrl+B)",L"Expand sidebar (Ctrl+B)"):nova_text(L"折叠侧边栏 (Ctrl+B)",L"Collapse sidebar (Ctrl+B)"));
    save_config();layout_controls();InvalidateRect(main_window,NULL,TRUE);
}
static int workspace_at_row(int row){return row>=0&&row<space_count?space_rows[row]:-1;}
static int workspace_row(int index){for(int i=0;i<space_count;i++)if(space_rows[i]==index)return i;return -1;}
static void refresh_spaces(void) {
    int used=0,n=0;
    for(int i=0;i<MAX_WORKSPACES;i++)if(space_order[i])for(int j=0;j<space_count;j++)if(spaces[j].id==space_order[i]&&!(used&(1<<j))){space_rows[n++]=j;used|=1<<j;break;}
    for(int j=0;j<space_count;j++)if(!(used&(1<<j)))space_rows[n++]=j;
    SendMessageW(space_list,LB_RESETCONTENT,0,0);
    for(int row=0;row<space_count;row++){int i=space_rows[row];SendMessageW(space_list,LB_ADDSTRING,0,(LPARAM)(i==0?nova_text(L"目录",L"Files"):spaces[i].name));}
    SendMessageW(space_list,LB_SETCURSEL,workspace_row(active_space),0);
    hold_drag.fixed_workspace_row=workspace_row(0);
    EnableWindow(new_button,space_count<MAX_WORKSPACES);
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
    nova_log_end(span,ok,ok?0:GetLastError());refresh_spaces();InvalidateRect(space_list,NULL,TRUE);return ok;
}
static void workspace_order_menu(int row,POINT p){
    if(row<0||row>=space_count)return;
    int target_space=workspace_at_row(row);
    HMENU menu=CreatePopupMenu();if(!menu)return;
    AppendMenuW(menu,MF_STRING|(row==0?MF_GRAYED:0),1,nova_text(L"上移",L"Move up"));
    AppendMenuW(menu,MF_STRING|(row==space_count-1?MF_GRAYED:0),2,nova_text(L"下移",L"Move down"));
    AppendMenuW(menu,MF_STRING|(row==0?MF_GRAYED:0),3,nova_text(L"移至顶部",L"Move to top"));
    AppendMenuW(menu,MF_STRING|(row==space_count-1?MF_GRAYED:0),4,nova_text(L"移至底部",L"Move to bottom"));
    AppendMenuW(menu,MF_SEPARATOR,0,NULL);
    AppendMenuW(menu,MF_STRING|(target_space==0?MF_GRAYED:0),5,nova_text(L"重命名",L"Rename"));
    AppendMenuW(menu,MF_STRING|(target_space==0||space_count<=1?MF_GRAYED:0),6,nova_text(L"删除工作区…",L"Delete workspace…"));
    UINT id=TrackPopupMenu(menu,TPM_RETURNCMD|TPM_RIGHTBUTTON,p.x,p.y,0,main_window,NULL);DestroyMenu(menu);
    if(id>=1&&id<=4)workspace_reorder(row,id==1?row-1:id==2?row+1:id==3?0:space_count-1);
    else if((id==5||id==6)&&target_space>0){
        if(active_space!=target_space){
            active_space=target_space;save_config();refresh_spaces();SetWindowTextW(search_edit,L"");
            if(files_page)show_workspace_page();
            refresh_apps();
        }
        if(id==5)edit_name();
        else if(space_count>1)delete_space();
    }
}

static BOOL contains(const wchar_t *value,const wchar_t *query) {
    if(!*query)return TRUE;
    return FindNLSStringEx(LOCALE_NAME_USER_DEFAULT,FIND_FROMSTART|NORM_IGNORECASE,value,-1,query,-1,NULL,NULL,NULL,0)>=0;
}
static void refresh_apps(void) {
    if(!app_list||!ensure_items(active_space))return;
    if(repair_loaded_names()){save_config();set_notice(nova_text(L"已修复旧版留下的乱码默认名称。",L"Corrupted legacy default names were repaired."));refresh_spaces();}
    wchar_t query[128];GetWindowTextW(search_edit,query,128);
    hold_drag.enabled=!*query;
    SendMessageW(app_list,WM_SETREDRAW,FALSE,0);ListView_DeleteAllItems(app_list);
    int icon_px=px(nova_workspace_icon_size_value());
    HIMAGELIST next=ImageList_Create(icon_px,icon_px,ILC_COLOR32|ILC_MASK,MAX_APPS,1);
    Workspace *ws=&spaces[active_space];int row=0;
    for(int i=0;i<ws->app_count;i++){
        AppItem *a=&ws->apps[i];BOOL batch=wcsncmp(a->target,BATCH_TARGET_PREFIX,11)==0;
        BatchTask batch_value;wchar_t batch_name[128];const wchar_t *display=a->name;
        if(batch){
            if(batch_tasks_lookup(batch_task_target_id(a->target),&batch_value))display=batch_value.name;
            else{swprintf(batch_name,128,nova_text(L"%ls（任务已删除）",L"%ls (task unavailable)"),a->name);display=batch_name;}
        }
        if(!contains(display,query)&&!contains(a->target,query))continue;
        wchar_t resolved[MAX_PATH];const wchar_t *target=a->target;
        if(!batch&&!wcschr(target,L'\\')&&SearchPathW(NULL,target,NULL,MAX_PATH,resolved,NULL))target=resolved;
        HICON owned=batch?(HICON)LoadImageW(GetModuleHandleW(NULL),MAKEINTRESOURCEW(IDI_NOVA),IMAGE_ICON,icon_px,icon_px,0):shell_icon_sized(target,icon_px);
        HICON icon=owned?owned:LoadIconW(NULL,IDI_APPLICATION);int image_index=ImageList_AddIcon(next,icon);if(owned)DestroyIcon(owned);
        LVITEMW item={0};item.mask=LVIF_TEXT|LVIF_IMAGE|LVIF_PARAM;item.iItem=row++;item.pszText=(LPWSTR)display;item.iImage=image_index;item.lParam=i;
        SendMessageW(app_list,LVM_INSERTITEMW,0,(LPARAM)&item);
    }
    visible_app_count=row;search_filtering=(*query!=0);
    ListView_SetImageList(app_list,next,LVSIL_NORMAL);if(images)ImageList_Destroy(images);images=next;
    EnableWindow(add_button,ws->app_count<MAX_APPS);EnableWindow(folder_button,ws->app_count<MAX_APPS);
    EnableWindow(launch_button,ws->app_count>0&&!bulk_launch_running);
    SendMessageW(app_list,WM_SETREDRAW,TRUE,0);InvalidateRect(app_list,NULL,TRUE);InvalidateRect(main_window,NULL,FALSE);
}
/* Returns 1 on insertion, 0 for duplicate, -1 invalid, -2 full. Never launches dropped files. */
static int insert_path(const wchar_t *path) {
    if(active_space==0)return -3;
    if(!ensure_items(active_space))return -1;
    Workspace *ws=&spaces[active_space];if(!path||!*path||wcslen(path)>=MAX_PATH)return -1;
    for(int i=0;i<ws->app_count;i++)if(lstrcmpiW(ws->apps[i].target,path)==0)return 0;
    if(GetFileAttributesW(path)==INVALID_FILE_ATTRIBUTES)return -1;
    if(ws->app_count==MAX_APPS)return -2;
    AppItem *a=&ws->apps[ws->app_count++];ZeroMemory(a,sizeof(*a));lstrcpynW(a->target,path,MAX_PATH);
    const wchar_t *base=wcsrchr(path,L'\\');lstrcpynW(a->name,base&&base[1]?base+1:path,64);
    if(!(GetFileAttributesW(path)&FILE_ATTRIBUTE_DIRECTORY)) {wchar_t *dot=wcsrchr(a->name,L'.');if(dot&&dot!=a->name)*dot=0;}
    return 1;
}
static void finish_import(int added,int skipped) {
    nova_log_write(NOVA_LOG_INFO,"launcher","metadata_import",L"workspace=%lld added=%d skipped=%d executes_files=0",spaces[active_space].id,added,skipped);
    wchar_t message[220];swprintf(message,220,nova_text(L"已添加 %d 项到「%ls」；跳过 %d 项（重复、无效路径或超过 20 项上限）。",L"Added %d items to \"%ls\"; skipped %d (duplicate, invalid, or beyond the 20-item limit)."),added,spaces[active_space].name,skipped);
    set_notice(message);if(save_config()){SetWindowTextW(search_edit,L"");refresh_apps();}
}
static void handle_drop(HDROP drop) {
    UINT n=DragQueryFileW(drop,0xffffffff,NULL,0);int added=0;
    for(UINT i=0;i<n;i++){
        wchar_t path[MAX_PATH];UINT len=DragQueryFileW(drop,i,NULL,0);
        if(len<MAX_PATH&&DragQueryFileW(drop,i,path,MAX_PATH)&&insert_path(path)==1)added++;
    }
    DragFinish(drop);finish_import(added,(int)n-added);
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
static int selected_app(void) {
    int index=ListView_GetNextItem(app_list,-1,LVNI_SELECTED);if(index<0)return -1;
    LVITEMW item={0};item.mask=LVIF_PARAM;item.iItem=index;SendMessageW(app_list,LVM_GETITEMW,0,(LPARAM)&item);return (int)item.lParam;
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
    if(bulk_launch_running){set_notice(nova_text(L"当前工作区已在执行全部启动。",L"Launch all is already running for this workspace."));return;}
    Workspace snapshot=spaces[active_space];
    if(snapshot.app_count<1){set_notice(nova_text(L"当前工作区没有可启动的项目。",L"This workspace has no items to launch."));return;}
    bulk_launch_running=TRUE;
    EnableWindow(launch_button,FALSE);
    int failed=0,batch_count=0;for(int i=0;i<snapshot.app_count;i++){
        if(!open_item(&snapshot.apps[i]))failed++;
        else if(wcsncmp(snapshot.apps[i].target,BATCH_TARGET_PREFIX,11)==0)batch_count++;
    }
    bulk_launch_running=FALSE;EnableWindow(launch_button,spaces[active_space].app_count>0);
    wchar_t message[256];
    if(batch_count)swprintf(message,256,nova_text(L"已提交 %d 个启动项，其中 %d 个批量任务已接受（运行中或排队）；失败 %d 个。",L"Submitted %d items; %d batch tasks accepted (running or queued); %d failed."),snapshot.app_count,batch_count,failed);
    else swprintf(message,256,nova_text(L"全部启动完成：已对 %d 个项目各执行一次打开，失败 %d 个。",L"Launch all finished: opened %d items once each; %d failed."),snapshot.app_count,failed);
    nova_log_write(failed?NOVA_LOG_WARN:NOVA_LOG_INFO,"launcher","workspace_dispatch_result",L"workspace=%lld submitted=%d batch=%d failed=%d",snapshot.id,snapshot.app_count,batch_count,failed);
    set_notice(message);
}
static void open_app(void) {
    int i=selected_app();if(i<0)return;
    if(!open_item(&spaces[active_space].apps[i]))error_message(wcsncmp(spaces[active_space].apps[i].target,BATCH_TARGET_PREFIX,11)==0?nova_text(L"批量任务无法启动：任务可能已删除、没有执行目录，或队列已满。请在设置中检查任务。",L"Unable to start batch task: it may be deleted, have no folders, or the queue may be full. Check Batch tasks in Settings."):nova_text(L"启动失败。请检查文件是否被移动、删除，或是否存在对应的默认打开程序。",L"Launch failed. Check whether the file was moved or deleted and whether a default app is available."));
}
static void remove_app(void) {
    int i=selected_app();if(i<0)return;
    const wchar_t *item_name=spaces[active_space].apps[i].name;
    wchar_t prompt[256];
    if(nova_english)swprintf(prompt,256,L"Remove \"%ls\" from \"%ls\"?\nThe original file will remain.",item_name,spaces[active_space].name);
    else swprintf(prompt,256,L"从「%ls」移除「%ls」？\n原文件会保留。",spaces[active_space].name,item_name);
    if(MessageBoxW(main_window,prompt,APP_NAME,MB_YESNO|MB_DEFBUTTON2|MB_ICONQUESTION)!=IDYES)return;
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
    if(result==-2){set_notice(nova_text(L"无法加入：目标工作区已满（最多 20 项）。",L"Unable to add: the destination workspace is full (20 items maximum)."));return;}
    if(result<0){set_notice(nova_text(L"无法加入到目标工作区。",L"Unable to add to the destination workspace."));return;}
    if(save_config())set_notice(nova_text(L"已加入到目标工作区。原工作区与原文件均保持不变。",L"Added to the destination workspace. The original workspace and file remain unchanged."));
    else{nova_log_write(NOVA_LOG_WARN,"launcher","metadata_copy_rollback",L"reason=save_failed");spaces[destination]=destination_before;set_notice(nova_text(L"无法保存这次加入操作，目标工作区已恢复。",L"The addition could not be saved, so the destination workspace was restored."));}
}
static BOOL show_app_properties(void){
    int i=selected_app();if(i<0)return FALSE;
    const AppItem *item=&spaces[active_space].apps[i];
    NovaLogSpan span=nova_log_begin("launcher","app_properties",0);
    if(wcsncmp(item->target,BATCH_TARGET_PREFIX,11)==0){
        BatchTask value;BOOL found=batch_tasks_lookup(batch_task_target_id(item->target),&value);
        nova_log_write(found?NOVA_LOG_INFO:NOVA_LOG_WARN,"launcher","app_properties_batch",L"op=%ld item=%lld found=%d",span.id,item->id,found);
        if(found){
            wchar_t details[BATCH_COMMAND_CAP+BATCH_NAME_CAP+160];
            swprintf(details,sizeof(details)/sizeof(details[0]),nova_text(L"名称：%ls\n类型：批量任务\n执行模式：%ls\n目录数量：%d\n默认命令：%ls",L"Name: %ls\nType: Batch task\nExecution mode: %ls\nFolders: %d\nDefault command: %ls"),value.name,value.mode==BATCH_PARALLEL?nova_text(L"同时执行",L"Parallel"):nova_text(L"顺序执行",L"Sequential"),value.directory_count,value.command);
            if(!test_mode)MessageBoxW(main_window,details,nova_text(L"属性",L"Properties"),MB_OK|MB_ICONINFORMATION);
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
static void app_context_menu(HWND hwnd,LPARAM lp){
    int index=selected_app();if(index<0)return;
    HMENU m=CreatePopupMenu();if(!m)return;
    HMENU sub=CreatePopupMenu();
    if(sub){
        int other_count=0;
        for(int row=0;row<space_count;row++){
            int space_index=workspace_at_row(row);
            if(space_index>0&&space_index!=active_space){
                AppendMenuW(sub,MF_STRING,(UINT_PTR)(ID_ADD_TO_SPACE_BASE+space_index),spaces[space_index].name);
                other_count++;
            }
        }
        if(!other_count)AppendMenuW(sub,MF_STRING|MF_GRAYED,0,nova_text(L"没有其他普通工作区",L"No other launcher workspaces"));
        AppendMenuW(m,MF_POPUP,(UINT_PTR)sub,nova_text(L"加入到其它工作区",L"Add to other workspace"));
    }
    AppendMenuW(m,MF_STRING,ID_PROPERTIES,nova_text(L"查看属性",L"Properties"));
    AppendMenuW(m,MF_SEPARATOR,0,NULL);
    AppendMenuW(m,MF_STRING,ID_REMOVE,nova_text(L"从工作区移除",L"Remove from workspace"));
    POINT p={GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};
    if(p.x==-1&&p.y==-1){
        int sel=ListView_GetNextItem(app_list,-1,LVNI_SELECTED);
        RECT r={0};if(sel>=0)ListView_GetItemRect(app_list,sel,&r,LVIR_BOUNDS);
        p=(POINT){(r.left+r.right)/2,(r.top+r.bottom)/2};ClientToScreen(app_list,&p);
    }
    UINT id=TrackPopupMenu(m,TPM_RETURNCMD|TPM_RIGHTBUTTON,p.x,p.y,0,hwnd,NULL);
    DestroyMenu(m);
    if(id==ID_REMOVE)remove_app();
    else if(id==ID_PROPERTIES)show_app_properties();
    else if(id>=ID_ADD_TO_SPACE_BASE&&id<ID_ADD_TO_SPACE_BASE+MAX_WORKSPACES)copy_app_to_workspace(index,(int)(id-ID_ADD_TO_SPACE_BASE));
}
static void end_name_edit(BOOL commit) {
    if(!editing_name)return;
    editing_name=FALSE;
    if(commit){wchar_t value[40];GetWindowTextW(name_edit,value,40);size_t n=wcslen(value);while(n&&value[n-1]==L' ')value[--n]=0;
        if(n){wchar_t previous[40];lstrcpyW(previous,spaces[active_space].name);lstrcpyW(spaces[active_space].name,value);if(!save_config())lstrcpyW(spaces[active_space].name,previous);refresh_spaces();}}
    editing_name=FALSE;ShowWindow(name_edit,SW_HIDE);SetFocus(space_list);InvalidateRect(main_window,NULL,FALSE);
}
static void edit_name(void){if(active_space==0)return;editing_name=TRUE;SetWindowTextW(name_edit,spaces[active_space].name);ShowWindow(name_edit,SW_SHOW);SetFocus(name_edit);SendMessageW(name_edit,EM_SETSEL,0,-1);}
static void new_space(void){if(space_count==MAX_WORKSPACES)return;end_name_edit(TRUE);int previous=active_space;active_space=space_count++;ZeroMemory(&spaces[active_space],sizeof(Workspace));spaces[active_space].items_loaded=1;swprintf(spaces[active_space].name,40,nova_text(L"工作区 %d",L"Workspace %d"),space_count);if(!save_config()){space_count--;active_space=previous;return;}refresh_spaces();SetWindowTextW(search_edit,L"");if(files_page)show_workspace_page();refresh_apps();edit_name();}
static void delete_space(void){
    if(active_space==0||space_count<=1)return;
    ensure_items(active_space);
    wchar_t prompt[256];
    swprintf(prompt,256,nova_text(L"删除工作区「%ls」（共 %d 个启动项）？\n原始文件和应用不会被删除。",L"Delete workspace \"%ls\" (%d launch items)?\nOriginal files and apps will not be deleted."),spaces[active_space].name,spaces[active_space].app_count);
    if(MessageBoxW(main_window,prompt,APP_NAME,MB_YESNO|MB_DEFBUTTON2|MB_ICONQUESTION)!=IDYES)return;
    Workspace previous[MAX_WORKSPACES];memcpy(previous,spaces,sizeof(previous));int old_count=space_count,old_active=active_space;
    for(int i=active_space;i<space_count-1;i++)spaces[i]=spaces[i+1];
    space_count--;if(active_space>=space_count)active_space=space_count-1;
    if(!save_config()){memcpy(spaces,previous,sizeof(previous));space_count=old_count;active_space=old_active;return;}
    refresh_spaces();SetWindowTextW(search_edit,L"");
    if(active_space==0)open_file_manager();
    else refresh_apps();
}

static BOOL zoom_workspace_wheel(int delta){
    if(!main_window||!app_list||files_page||!delta)return FALSE;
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
        apply_workspace_icon_spacing();
        refresh_apps();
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
    if(files_page&&IsWindowVisible(files_view))return file_manager_ctrl_wheel(pt,delta);
    if(!files_page&&IsWindowVisible(app_list)){
        RECT r;GetWindowRect(app_list,&r);
        if(PtInRect(&r,pt)||msg->hwnd==app_list)return zoom_workspace_wheel(delta);
    }
    return FALSE;
}
static LRESULT CALLBACK child_proc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp,UINT_PTR id,DWORD_PTR data){
    (void)id;(void)data;
    if(hwnd==app_list&&msg==WM_MOUSEWHEEL&&(GetKeyState(VK_CONTROL)&0x8000)&&zoom_workspace_wheel(GET_WHEEL_DELTA_WPARAM(wp)))return 0;
    if(hwnd==app_list&&hold_drag_message(&hold_drag,msg,wp,lp))return 0;
    if(hwnd==space_list){
        if(msg==WM_LBUTTONDOWN){LRESULT hit=SendMessageW(hwnd,LB_ITEMFROMPOINT,0,lp);workspace_drag_from=HIWORD(hit)?-1:LOWORD(hit);workspace_drag_to=workspace_drag_from;workspace_drag_point=(POINT){GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};workspace_dragging=FALSE;
            RECT item;if(workspace_drag_from>=0&&SendMessageW(hwnd,LB_GETITEMRECT,workspace_drag_from,(LPARAM)&item)!=LB_ERR&&PtInRect(&item,workspace_drag_point)){SetFocus(hwnd);SetCapture(hwnd);return 0;}workspace_drag_from=-1;}
        if(msg==WM_LBUTTONDBLCLK){workspace_drag_from=-1;workspace_dragging=FALSE;if(GetCapture()==hwnd)ReleaseCapture();SendMessageW(main_window,WM_COMMAND,MAKEWPARAM(ID_SPACES,LBN_DBLCLK),(LPARAM)hwnd);return 0;}
        if(msg==WM_MOUSEMOVE&&workspace_drag_from>=0&&(wp&MK_LBUTTON)){
            if(!workspace_dragging&&(abs(GET_X_LPARAM(lp)-workspace_drag_point.x)>=GetSystemMetrics(SM_CXDRAG)||abs(GET_Y_LPARAM(lp)-workspace_drag_point.y)>=GetSystemMetrics(SM_CYDRAG))){workspace_dragging=TRUE;if(GetCapture()!=hwnd)SetCapture(hwnd);}
            if(workspace_dragging){RECT r;GetClientRect(hwnd,&r);POINT point={GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};int next=-1;
                if(point.x>=r.left&&point.x<r.right){int top=(int)SendMessageW(hwnd,LB_GETTOPINDEX,0,0);if(point.y<px(10)&&top>0)SendMessageW(hwnd,LB_SETTOPINDEX,top-1,0);else if(point.y>=r.bottom-px(10)&&top<space_count-1)SendMessageW(hwnd,LB_SETTOPINDEX,top+1,0);
                    LRESULT hit=SendMessageW(hwnd,LB_ITEMFROMPOINT,0,lp);next=LOWORD(hit);if(next>=space_count)next=space_count-1;}
                if(next!=workspace_drag_to){workspace_drag_to=next;InvalidateRect(hwnd,NULL,FALSE);}return 0;}
        }
        if(msg==WM_LBUTTONUP&&workspace_drag_from>=0){int from=workspace_drag_from,to=workspace_drag_to;BOOL dragging=workspace_dragging;workspace_dragging=FALSE;workspace_drag_from=-1;if(GetCapture()==hwnd)ReleaseCapture();
            if(dragging)workspace_reorder(from,to);else{SendMessageW(hwnd,LB_SETCURSEL,from,0);if(workspace_at_row(from)!=active_space)SendMessageW(main_window,WM_COMMAND,MAKEWPARAM(ID_SPACES,LBN_SELCHANGE),(LPARAM)hwnd);}InvalidateRect(hwnd,NULL,FALSE);return 0;}
        if(msg==WM_KEYDOWN&&wp==VK_ESCAPE&&workspace_drag_from>=0){workspace_drag_from=-1;workspace_dragging=FALSE;if(GetCapture()==hwnd)ReleaseCapture();InvalidateRect(hwnd,NULL,FALSE);return 0;}
        if(msg==WM_LBUTTONUP||(msg==WM_CAPTURECHANGED&&(HWND)lp!=hwnd)||msg==WM_CANCELMODE){workspace_drag_from=-1;workspace_dragging=FALSE;InvalidateRect(hwnd,NULL,FALSE);}
        if(msg==WM_CONTEXTMENU){POINT p={GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};int row=(int)SendMessageW(hwnd,LB_GETCURSEL,0,0);if(p.x==-1&&p.y==-1){RECT r;GetWindowRect(hwnd,&r);p=(POINT){r.left,r.top+px(22)};}else{POINT q=p;ScreenToClient(hwnd,&q);LRESULT hit=SendMessageW(hwnd,LB_ITEMFROMPOINT,0,MAKELPARAM(q.x,q.y));if(HIWORD(hit))return 0;row=LOWORD(hit);}workspace_order_menu(row,p);return 0;}
        if((msg==WM_KEYDOWN||msg==WM_SYSKEYDOWN)&&(GetKeyState(VK_MENU)&0x8000)&&(wp==VK_UP||wp==VK_DOWN)){int row=workspace_row(active_space);workspace_reorder(row,row+(wp==VK_UP?-1:1));return 0;}
    }
    if(hwnd==pin_button||hwnd==desktop_button||hwnd==settings_button||hwnd==new_button||hwnd==sidebar_button||hwnd==minimize_button||hwnd==maximize_button||hwnd==close_button||hwnd==add_button||hwnd==folder_button||hwnd==launch_button){
        if(msg==WM_MOUSEMOVE&&hover_button!=hwnd){hover_button=hwnd;TRACKMOUSEEVENT t={sizeof(t),TME_LEAVE,hwnd,0};TrackMouseEvent(&t);InvalidateRect(hwnd,NULL,TRUE);}
        if(msg==WM_MOUSELEAVE){if(hover_button==hwnd)hover_button=NULL;InvalidateRect(hwnd,NULL,TRUE);}
    }
    if(hwnd==system_dashboard){
        if(msg==WM_MOUSEMOVE&&monitor_drag_from<0){
            TRACKMOUSEEVENT t={sizeof(t),TME_LEAVE,hwnd,0};TrackMouseEvent(&t);
            POINT point={GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};monitor_detail_hover(hwnd,point);return 0;
        }
        if(msg==WM_MOUSELEAVE){monitor_detail_hide();return 0;}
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
    if((hwnd==search_edit||hwnd==name_edit)&&msg==WM_CHAR&&(wp==L'\r'||wp==VK_ESCAPE))return 0;
    if(msg==WM_KEYDOWN){
        if(wp==VK_F11){set_pinned(!pinned);return 0;}
        if(wp=='B'&&(GetKeyState(VK_CONTROL)&0x8000)){set_sidebar_collapsed(!sidebar_collapsed);return 0;}
        if(wp=='K'&&(GetKeyState(VK_CONTROL)&0x8000)){SetFocus(search_edit);return 0;}
        if(hwnd==search_edit&&wp==VK_ESCAPE){if(GetWindowTextLengthW(search_edit)>0)SetWindowTextW(search_edit,L"");else SetFocus(app_list);return 0;}
        if(hwnd==search_edit&&wp==VK_RETURN){if(ListView_GetItemCount(app_list)>0){ListView_SetItemState(app_list,0,LVIS_SELECTED|LVIS_FOCUSED,LVIS_SELECTED|LVIS_FOCUSED);SetFocus(app_list);}return 0;}
        if(hwnd==name_edit&&wp==VK_RETURN){end_name_edit(TRUE);return 0;}
        if(hwnd==name_edit&&wp==VK_ESCAPE){end_name_edit(FALSE);return 0;}
        if(hwnd==app_list&&wp==VK_RETURN){open_app();return 0;}
        if(hwnd==app_list&&wp==VK_DELETE){remove_app();return 0;}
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
    MONITORINFO monitor={0};monitor.cbSize=sizeof(monitor);
    if(!GetMonitorInfoW(MonitorFromWindow(main_window,MONITOR_DEFAULTTONEAREST),&monitor)){ShowWindow(main_window,SW_RESTORE);return;}
    RECT work=monitor.rcWork;
    int available_width=work.right-work.left,available_height=work.bottom-work.top;
    int width=px(1100),height=px(760);
    if(width>available_width*85/100)width=available_width*85/100;
    if(height>available_height*85/100)height=available_height*85/100;
    if(width<px(780))width=px(780);
    if(height<px(600))height=px(600);
    if(width>available_width)width=available_width;
    if(height>available_height)height=available_height;
    ShowWindow(main_window,SW_RESTORE);
    SetWindowPos(main_window,NULL,work.left+(available_width-width)/2,work.top+(available_height-height)/2,width,height,SWP_NOZORDER|SWP_NOACTIVATE);
}
static void restore_window(void){ShowWindow(main_window,SW_RESTORE);SetForegroundWindow(main_window);if(files_page)file_manager_update_visibility();}
/* Store an internal task reference, never a copy of its command or a disk shortcut. */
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
    HMENU menu=CreatePopupMenu();if(!menu)return;
    for(int i=1;i<space_count;i++)AppendMenuW(menu,MF_STRING,(UINT_PTR)(i+1),spaces[i].name);
    if(space_count<=1)AppendMenuW(menu,MF_STRING|MF_GRAYED,0,nova_text(L"请先新建普通工作区",L"Create a launcher workspace first"));
    POINT p;GetCursorPos(&p);HWND owner=batch_tasks_window();if(!owner)owner=main_window;
    UINT choice=TrackPopupMenu(menu,TPM_RETURNCMD|TPM_RIGHTBUTTON,p.x,p.y,0,owner,NULL);DestroyMenu(menu);if(!choice)return;
    int result=insert_batch_shortcut(value->id,(int)choice-1);
    const wchar_t *message=result==1?nova_text(L"批量任务已添加到工作区，可双击或使用全部启动。",L"Batch task added. Double-click it or use Launch all."):result==0?nova_text(L"该工作区已经有此任务的快捷入口。",L"This workspace already has a shortcut to this task."):result==-2?nova_text(L"工作区已满，最多 20 个启动项。",L"The workspace is full (20 launch items maximum)."):nova_text(L"无法保存任务快捷入口，请检查工作区和本地数据库。",L"Unable to save the task shortcut. Check the workspace and local database.");
    set_notice(message);MessageBoxW(owner,message,L"NOVA Desktop",MB_OK|(result>=0?MB_ICONINFORMATION:MB_ICONWARNING));
}
static void sample_stats(void);
enum { MD_LIST=4101,MD_UP,MD_DOWN,MD_COLUMNS,MD_INTERVAL,MD_HINT_HIDE,MD_HINT_RANGE,MD_ATTR=4120 };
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
static HWND dialog_control(HWND dialog,const wchar_t *cls,const wchar_t *title,DWORD style,int id,int x,int y,int w,int h,HFONT font){
    BOOL is_button=!lstrcmpW(cls,L"BUTTON");
    BOOL is_check=is_button&&((style&BS_TYPEMASK)==BS_AUTOCHECKBOX);
    if(is_button&&!is_check)style=(style&~BS_TYPEMASK)|BS_OWNERDRAW;
    HWND child=CreateWindowExW(0,cls,title,WS_CHILD|WS_VISIBLE|style,dpx(x),dpx(y),dpx(w),dpx(h),dialog,(HMENU)(INT_PTR)id,GetModuleHandleW(NULL),NULL);
    if(child){
        SendMessageW(child,WM_SETFONT,(WPARAM)(font?font:body_font),TRUE);
        if(is_check)SetWindowTheme(child,nova_light_theme?L"Explorer":L"",nova_light_theme?NULL:L"");
        else if(!is_button)SetWindowTheme(child,nova_light_theme?L"Explorer":L"DarkMode_Explorer",NULL);
        else SetWindowSubclass(child,dialog_button_proc,1,0);
    }
    return child;
}
static INT_PTR draw_dialog_button(DRAWITEMSTRUCT *d,BOOL primary){
    BOOL selected=(d->itemState&ODS_SELECTED)!=0,disabled=(d->itemState&ODS_DISABLED)!=0;
    BOOL hot=dialog_hot_button==d->hwndItem;
    COLORREF fill=disabled?nova_theme_button_disabled():primary?(selected||hot?nova_theme_accent_hot():nova_theme_accent()):(selected||hot?nova_theme_hover():nova_theme_button());
    nova_draw_rounded_box(d->hDC,d->rcItem,dpx(6),BG,fill,nova_theme_border(),!primary);
    wchar_t caption[128];GetWindowTextW(d->hwndItem,caption,128);
    text(d->hDC,caption,d->rcItem,body_font,disabled?nova_theme_disabled():primary?nova_theme_primary_text():TEXT,DT_CENTER|DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS);
    if(d->itemState&ODS_FOCUS){RECT f=d->rcItem;InflateRect(&f,-3,-3);DrawFocusRect(d->hDC,&f);}
    return TRUE;
}
static INT_PTR dialog_ctlcolor(UINT msg,WPARAM wp,LPARAM lp,int muted_id1,int muted_id2){
    if(msg==WM_CTLCOLORDLG)return (INT_PTR)background;
    if(msg==WM_CTLCOLORSTATIC){
        int cid=GetDlgCtrlID((HWND)lp);
        SetTextColor((HDC)wp,(cid==muted_id1||cid==muted_id2)?MUTED:TEXT);
        SetBkColor((HDC)wp,BG);
        return (INT_PTR)background;
    }
    if(msg==WM_CTLCOLORBTN){SetTextColor((HDC)wp,TEXT);SetBkColor((HDC)wp,BG);return (INT_PTR)background;}
    if(msg==WM_CTLCOLOREDIT||msg==WM_CTLCOLORLISTBOX){SetTextColor((HDC)wp,TEXT);SetBkColor((HDC)wp,PANEL);return (INT_PTR)panel_brush;}
    return FALSE;
}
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
        dialog_control(dialog,L"STATIC",nova_text(L"硬件顺序",L"Hardware order"),0,-1,20,16,196,20,body_font);
        HWND list=dialog_control(dialog,L"LISTBOX",L"",WS_TABSTOP|LBS_NOTIFY|LBS_NOINTEGRALHEIGHT,MD_LIST,20,40,196,156,body_font);
        SendMessageW(list,LB_SETITEMHEIGHT,0,dpx(28));
        dialog_control(dialog,L"BUTTON",nova_text(L"上移",L"Move up"),WS_TABSTOP,MD_UP,20,204,94,32,body_font);
        dialog_control(dialog,L"BUTTON",nova_text(L"下移",L"Move down"),WS_TABSTOP,MD_DOWN,122,204,94,32,body_font);
        dialog_control(dialog,L"STATIC",nova_text(L"显示属性",L"Displayed metrics"),0,-1,236,16,240,20,body_font);
        for(int a=0;a<MON_ATTRS;a++)dialog_control(dialog,L"BUTTON",L"",WS_TABSTOP|BS_AUTOCHECKBOX,MD_ATTR+a,236,42+a*30,240,26,body_font);
        dialog_control(dialog,L"STATIC",nova_text(L"全部取消即隐藏该项",L"Uncheck all to hide"),0,MD_HINT_HIDE,236,198,240,18,small_font);
        dialog_control(dialog,L"STATIC",nova_text(L"布局列数",L"Columns"),0,-1,20,263,98,20,body_font);
        dialog_control(dialog,L"COMBOBOX",L"",WS_TABSTOP|CBS_DROPDOWNLIST|WS_VSCROLL,MD_COLUMNS,124,259,120,110,body_font);
        for(int i=1;i<=3;i++){wchar_t value[16];swprintf(value,16,nova_text(L"%d 列",L"%d columns"),i);SendDlgItemMessageW(dialog,MD_COLUMNS,CB_ADDSTRING,0,(LPARAM)value);}
        SendDlgItemMessageW(dialog,MD_COLUMNS,CB_SETCURSEL,draft->columns-1,0);
        dialog_control(dialog,L"STATIC",nova_text(L"采样间隔",L"Interval"),0,-1,20,303,98,20,body_font);
        HWND interval=dialog_control(dialog,L"EDIT",L"",WS_TABSTOP|ES_NUMBER|ES_AUTOHSCROLL,MD_INTERVAL,124,299,120,28,body_font);
        SendMessageW(interval,EM_SETLIMITTEXT,7,0);SendMessageW(interval,EM_SETMARGINS,EC_LEFTMARGIN|EC_RIGHTMARGIN,MAKELPARAM(dpx(8),dpx(8)));
        SetDlgItemInt(dialog,MD_INTERVAL,draft->interval,FALSE);
        dialog_control(dialog,L"STATIC",L"250–3600000 ms",0,MD_HINT_RANGE,254,304,220,18,small_font);
        dialog_control(dialog,L"BUTTON",nova_text(L"保存",L"Save"),WS_TABSTOP|BS_DEFPUSHBUTTON,IDOK,292,346,88,34,body_font);
        dialog_control(dialog,L"BUTTON",nova_text(L"取消",L"Cancel"),WS_TABSTOP,IDCANCEL,388,346,88,34,body_font);
        monitor_dialog_list(dialog,draft,0);return TRUE;
    }
    if(message==WM_ERASEBKGND){RECT r;GetClientRect(dialog,&r);FillRect((HDC)wp,&r,background);return TRUE;}
    if(message==WM_PAINT){
        PAINTSTRUCT ps;HDC dc=BeginPaint(dialog,&ps);
        HBRUSH border=CreateSolidBrush(nova_theme_border());
        if(border){RECT div={dpx(20),dpx(244),dpx(476),dpx(245)};FillRect(dc,&div,border);DeleteObject(border);}
        int frame_ids[]={MD_LIST,MD_INTERVAL};
        for(int i=0;i<2;i++){HWND c=GetDlgItem(dialog,frame_ids[i]);if(c){RECT cr;GetWindowRect(c,&cr);MapWindowPoints(NULL,dialog,(POINT*)&cr,2);InflateRect(&cr,2,2);nova_frame_rounded(dc,cr,dpx(6),nova_theme_border());}}
        EndPaint(dialog,&ps);return TRUE;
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
        if(!valid||interval<250||interval>3600000){MessageBoxW(dialog,nova_text(L"采样间隔无效：仅支持 250–3600000 毫秒。请修改后重新保存。",L"Invalid sample interval: must be 250–3600000 ms. Adjust the value and save again."),APP_NAME,MB_OK|MB_ICONWARNING);SetFocus(GetDlgItem(dialog,MD_INTERVAL));return TRUE;}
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
    /* No resource-file change: a native, modal dialog template with runtime controls. */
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
enum { AD_THEME=4201,AD_UI_FONT,AD_UI_SIZE,AD_UI_MEDIUM,AD_TERM_FONT,AD_TERM_SIZE,AD_WS_ICON_SIZE,AD_FM_ICON_SIZE,AD_PREVIEW,AD_RESET,AD_HINT_ZOOM };
typedef struct AppearanceDraft {
    BOOL light_theme;
    wchar_t font_family[32];
    int font_size;
    BOOL font_medium;
    wchar_t terminal_font_family[32];
    int terminal_font_size;
    int workspace_icon_size;
    int files_icon_size;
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
static int files_icon_stop_index(int size){
    int count=(int)(sizeof(files_icon_stops)/sizeof(files_icon_stops[0]));
    int best=0;
    for(int i=0;i<count;i++)if(abs(files_icon_stops[i]-size)<abs(files_icon_stops[best]-size))best=i;
    return best;
}
static void appearance_sync_draft(HWND dialog,AppearanceDraft *draft){
    int t=(int)SendDlgItemMessageW(dialog,AD_THEME,CB_GETCURSEL,0,0);
    draft->light_theme=(t==1);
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
    InvalidateRect(GetDlgItem(dialog,AD_PREVIEW),NULL,FALSE);
}
static void appearance_draw_preview(DRAWITEMSTRUCT *draw,const AppearanceDraft *draft){
    HDC dc=draw->hDC;RECT r=draw->rcItem;BOOL light=draft->light_theme;
    HBRUSH bg=CreateSolidBrush(nova_theme_bg_for(light)),panel_b=CreateSolidBrush(nova_theme_panel_for(light));
    HBRUSH border=CreateSolidBrush(nova_theme_border_for(light)),accent=CreateSolidBrush(nova_theme_accent_for(light));
    HBRUSH term_bg=CreateSolidBrush(nova_theme_terminal_bg());
    if(bg){FillRect(dc,&r,bg);DeleteObject(bg);}
    HFONT title_f=nova_create_ui_font_spec(dpi,17,FW_SEMIBOLD,draft->font_family,draft->font_size,draft->font_medium);
    HFONT body_f=nova_create_ui_font_spec(dpi,15,FW_NORMAL,draft->font_family,draft->font_size,draft->font_medium);
    HFONT small_f=nova_create_ui_font_spec(dpi,12,FW_NORMAL,draft->font_family,draft->font_size,draft->font_medium);
    HFONT term_f=nova_create_terminal_font_spec(dpi,FALSE,draft->terminal_font_family,draft->terminal_font_size);
    HFONT use_title=title_f?title_f:body_font,use_body=body_f?body_f:body_font,use_small=small_f?small_f:small_font,use_term=term_f?term_f:body_font;
    int title_h=nova_ui_scaled_size_for(17,draft->font_size)+px(8);
    int body_h=nova_ui_scaled_size_for(15,draft->font_size)+px(6);
    int meta_h=nova_ui_scaled_size_for(12,draft->font_size)+px(6);
    int term_h=max(px(30),draft->terminal_font_size+px(14));
    int pad=px(10),total_h=r.bottom-r.top;
    if(term_h>total_h/2)term_h=total_h/2;
    int split_y=r.bottom-px(8)-term_h-px(4);
    RECT card={r.left+px(8),r.top+px(8),r.right-px(8),split_y};
    nova_draw_rounded_box(dc,card,px(8),nova_theme_bg_for(light),nova_theme_panel_for(light),nova_theme_border_for(light),TRUE);
    if(panel_b)DeleteObject(panel_b);
    const wchar_t *btn_label=nova_text(L"全部启动",L"Launch all");
    SIZE btn_sz={0};HGDIOBJ old_f=SelectObject(dc,use_body);GetTextExtentPoint32W(dc,btn_label,lstrlenW(btn_label),&btn_sz);SelectObject(dc,old_f);
    int btn_w=max(px(82),btn_sz.cx+px(20)),btn_h=max(px(26),body_h+px(4));
    RECT btn={card.right-pad-btn_w,card.top+pad,card.right-pad,min(card.bottom-px(4),card.top+pad+btn_h)};
    nova_draw_rounded_box(dc,btn,px(6),nova_theme_panel_for(light),nova_theme_accent_for(light),nova_theme_accent_for(light),FALSE);
    if(accent)DeleteObject(accent);
    text(dc,btn_label,btn,use_body,nova_theme_primary_text_for(light),DT_CENTER|DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS);
    int y_title=card.top+px(8),y_body=y_title+title_h+px(2),y_meta=card.bottom-meta_h-px(4);
    if(y_body+body_h>y_meta)y_body=max(y_title+px(16),y_meta-body_h);
    text(dc,nova_text(L"开发",L"Development"),box(card.left+pad,y_title,max(px(40),btn.left-card.left-pad*2),title_h),use_title,nova_theme_text_for(light),DT_LEFT|DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS);
    text(dc,nova_text(L"工作区启动项与文件列表 AaBbCc 123",L"Workspace items & file list AaBbCc 123"),box(card.left+pad,y_body,card.right-card.left-pad*2,body_h),use_body,nova_theme_text_for(light),DT_LEFT|DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS);
    wchar_t meta[160];swprintf(meta,160,nova_text(L"%ls · %d px%ls · 图标 %d / %d px",L"%ls · %d px%ls · Icons %d / %d px"),draft->font_family,draft->font_size,draft->font_medium?nova_text(L" · 偏粗",L" · Medium"):L"",draft->workspace_icon_size,draft->files_icon_size);
    text(dc,meta,box(card.left+pad,y_meta,card.right-card.left-pad*2,meta_h),use_small,nova_theme_muted_for(light),DT_LEFT|DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS);
    RECT term={r.left+px(8),split_y+px(4),r.right-px(8),r.bottom-px(8)};
    nova_draw_rounded_box(dc,term,px(6),nova_theme_bg_for(light),light?RGB(25,28,26):RGB(9,11,15),nova_theme_border_for(light),TRUE);
    if(term_bg)DeleteObject(term_bg);
    wchar_t tline[96];swprintf(tline,96,L"$ ssh dev@host  # %ls %d px",draft->terminal_font_family,draft->terminal_font_size);
    text(dc,tline,box(term.left+pad,term.top+px(2),term.right-term.left-pad*2,term.bottom-term.top-px(4)),use_term,nova_theme_terminal_fg(),DT_LEFT|DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS);
    if(border){FrameRect(dc,&r,border);DeleteObject(border);}
    if(title_f)DeleteObject(title_f);
    if(body_f)DeleteObject(body_f);
    if(small_f)DeleteObject(small_f);
    if(term_f)DeleteObject(term_f);
}
static INT_PTR CALLBACK appearance_dialog_proc(HWND dialog,UINT message,WPARAM wp,LPARAM lp){
    AppearanceDraft *draft=(AppearanceDraft*)GetWindowLongPtrW(dialog,DWLP_USER);
    if(message==WM_INITDIALOG){
        draft=(AppearanceDraft*)lp;SetWindowLongPtrW(dialog,DWLP_USER,(LONG_PTR)draft);
        SetWindowTextW(dialog,nova_text(L"字体与外观设置",L"Fonts & appearance settings"));
        dialog_frame_init(dialog,560,504);
        dialog_control(dialog,L"STATIC",nova_text(L"主题模式",L"Theme"),0,-1,20,20,96,20,body_font);
        HWND theme_cb=dialog_control(dialog,L"COMBOBOX",L"",WS_TABSTOP|CBS_DROPDOWNLIST|WS_VSCROLL,AD_THEME,122,16,418,120,body_font);
        SendMessageW(theme_cb,CB_ADDSTRING,0,(LPARAM)nova_text(L"黑曜工作站（暗色）",L"Obsidian (Dark)"));
        SendMessageW(theme_cb,CB_ADDSTRING,0,(LPARAM)nova_text(L"京都和纸（亮色）",L"Kyoto Paper (Light)"));
        SendMessageW(theme_cb,CB_SETCURSEL,draft->light_theme?1:0,0);
        dialog_control(dialog,L"STATIC",nova_text(L"界面字体",L"Interface font"),0,-1,20,56,96,20,body_font);
        HWND ui_font_cb=dialog_control(dialog,L"COMBOBOX",L"",WS_TABSTOP|CBS_DROPDOWNLIST|WS_VSCROLL,AD_UI_FONT,122,52,418,220,body_font);
        populate_font_combo(ui_font_cb,FALSE,draft->font_family,NOVA_FONT_FAMILY_DEFAULT);
        dialog_control(dialog,L"STATIC",nova_text(L"界面字号",L"Interface size"),0,-1,20,92,96,20,body_font);
        HWND ui_size_cb=dialog_control(dialog,L"COMBOBOX",L"",WS_TABSTOP|CBS_DROPDOWNLIST|WS_VSCROLL,AD_UI_SIZE,122,88,150,200,body_font);
        for(int s=NOVA_UI_FONT_MIN;s<=NOVA_UI_FONT_MAX;s++){wchar_t label[32];swprintf(label,32,s==NOVA_UI_FONT_DEFAULT?nova_text(L"%d px（默认）",L"%d px (default)"):L"%d px",s);SendMessageW(ui_size_cb,CB_ADDSTRING,0,(LPARAM)label);}
        SendMessageW(ui_size_cb,CB_SETCURSEL,draft->font_size-NOVA_UI_FONT_MIN,0);
        HWND med=dialog_control(dialog,L"BUTTON",nova_text(L"适度加粗",L"Medium weight"),WS_TABSTOP|BS_AUTOCHECKBOX,AD_UI_MEDIUM,292,89,248,24,body_font);
        SendMessageW(med,BM_SETCHECK,draft->font_medium?BST_CHECKED:BST_UNCHECKED,0);
        dialog_control(dialog,L"STATIC",nova_text(L"终端字体",L"Terminal font"),0,-1,20,128,96,20,body_font);
        HWND term_font_cb=dialog_control(dialog,L"COMBOBOX",L"",WS_TABSTOP|CBS_DROPDOWNLIST|WS_VSCROLL,AD_TERM_FONT,122,124,418,220,body_font);
        populate_font_combo(term_font_cb,TRUE,draft->terminal_font_family,NOVA_TERM_FONT_FAMILY_DEFAULT);
        dialog_control(dialog,L"STATIC",nova_text(L"终端字号",L"Terminal size"),0,-1,20,164,96,20,body_font);
        HWND term_size_cb=dialog_control(dialog,L"COMBOBOX",L"",WS_TABSTOP|CBS_DROPDOWNLIST|WS_VSCROLL,AD_TERM_SIZE,122,160,150,200,body_font);
        for(int s=NOVA_TERM_FONT_MIN;s<=NOVA_TERM_FONT_MAX;s++){wchar_t label[32];swprintf(label,32,s==NOVA_TERM_FONT_DEFAULT?nova_text(L"%d px（默认）",L"%d px (default)"):L"%d px",s);SendMessageW(term_size_cb,CB_ADDSTRING,0,(LPARAM)label);}
        SendMessageW(term_size_cb,CB_SETCURSEL,draft->terminal_font_size-NOVA_TERM_FONT_MIN,0);
        dialog_control(dialog,L"STATIC",nova_text(L"工作区图标",L"Workspace icons"),0,-1,20,200,96,20,body_font);
        HWND ws_icon_cb=dialog_control(dialog,L"COMBOBOX",L"",WS_TABSTOP|CBS_DROPDOWNLIST|WS_VSCROLL,AD_WS_ICON_SIZE,122,196,150,200,body_font);
        for(int s=NOVA_WORKSPACE_ICON_MIN;s<=NOVA_WORKSPACE_ICON_MAX;s+=NOVA_WORKSPACE_ICON_STEP){wchar_t label[32];swprintf(label,32,s==NOVA_WORKSPACE_ICON_DEFAULT?nova_text(L"%d px（默认）",L"%d px (default)"):L"%d px",s);SendMessageW(ws_icon_cb,CB_ADDSTRING,0,(LPARAM)label);}
        SendMessageW(ws_icon_cb,CB_SETCURSEL,(draft->workspace_icon_size-NOVA_WORKSPACE_ICON_MIN)/NOVA_WORKSPACE_ICON_STEP,0);
        dialog_control(dialog,L"STATIC",nova_text(L"目录图标",L"Files icons"),0,-1,292,200,92,20,body_font);
        HWND fm_icon_cb=dialog_control(dialog,L"COMBOBOX",L"",WS_TABSTOP|CBS_DROPDOWNLIST|WS_VSCROLL,AD_FM_ICON_SIZE,390,196,150,200,body_font);
        for(unsigned i=0;i<sizeof(files_icon_stops)/sizeof(files_icon_stops[0]);i++){wchar_t label[32];swprintf(label,32,files_icon_stops[i]==NOVA_FILES_ICON_DEFAULT?nova_text(L"%d px（默认）",L"%d px (default)"):L"%d px",files_icon_stops[i]);SendMessageW(fm_icon_cb,CB_ADDSTRING,0,(LPARAM)label);}
        SendMessageW(fm_icon_cb,CB_SETCURSEL,files_icon_stop_index(draft->files_icon_size),0);
        dialog_control(dialog,L"STATIC",nova_text(L"预览",L"Preview"),0,-1,20,254,120,18,body_font);
        dialog_control(dialog,L"STATIC",nova_text(L"Ctrl + 滚轮也可缩放",L"Ctrl+Wheel also zooms"),SS_RIGHT,AD_HINT_ZOOM,220,255,320,18,small_font);
        dialog_control(dialog,L"STATIC",L"",SS_OWNERDRAW,AD_PREVIEW,20,278,520,156,body_font);
        dialog_control(dialog,L"BUTTON",nova_text(L"恢复默认",L"Reset defaults"),WS_TABSTOP,AD_RESET,20,452,112,34,body_font);
        dialog_control(dialog,L"BUTTON",nova_text(L"保存",L"Save"),WS_TABSTOP|BS_DEFPUSHBUTTON,IDOK,356,452,88,34,body_font);
        dialog_control(dialog,L"BUTTON",nova_text(L"取消",L"Cancel"),WS_TABSTOP,IDCANCEL,452,452,88,34,body_font);
        return TRUE;
    }
    if(message==WM_ERASEBKGND){RECT r;GetClientRect(dialog,&r);FillRect((HDC)wp,&r,background);return TRUE;}
    if(message==WM_PAINT){
        PAINTSTRUCT ps;HDC dc=BeginPaint(dialog,&ps);
        HBRUSH border=CreateSolidBrush(nova_theme_border());
        if(border){RECT div={dpx(20),dpx(238),dpx(540),dpx(239)};FillRect(dc,&div,border);DeleteObject(border);}
        EndPaint(dialog,&ps);return TRUE;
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
        draft->light_theme=FALSE;
        lstrcpyW(draft->font_family,NOVA_FONT_FAMILY_DEFAULT);draft->font_size=NOVA_UI_FONT_DEFAULT;draft->font_medium=FALSE;
        lstrcpyW(draft->terminal_font_family,NOVA_TERM_FONT_FAMILY_DEFAULT);draft->terminal_font_size=NOVA_TERM_FONT_DEFAULT;
        draft->workspace_icon_size=NOVA_WORKSPACE_ICON_DEFAULT;draft->files_icon_size=NOVA_FILES_ICON_DEFAULT;
        SendDlgItemMessageW(dialog,AD_THEME,CB_SETCURSEL,0,0);
        select_combo_by_text(GetDlgItem(dialog,AD_UI_FONT),draft->font_family);
        SendDlgItemMessageW(dialog,AD_UI_SIZE,CB_SETCURSEL,draft->font_size-NOVA_UI_FONT_MIN,0);
        SendDlgItemMessageW(dialog,AD_UI_MEDIUM,BM_SETCHECK,BST_UNCHECKED,0);
        select_combo_by_text(GetDlgItem(dialog,AD_TERM_FONT),draft->terminal_font_family);
        SendDlgItemMessageW(dialog,AD_TERM_SIZE,CB_SETCURSEL,draft->terminal_font_size-NOVA_TERM_FONT_MIN,0);
        SendDlgItemMessageW(dialog,AD_WS_ICON_SIZE,CB_SETCURSEL,(draft->workspace_icon_size-NOVA_WORKSPACE_ICON_MIN)/NOVA_WORKSPACE_ICON_STEP,0);
        SendDlgItemMessageW(dialog,AD_FM_ICON_SIZE,CB_SETCURSEL,files_icon_stop_index(draft->files_icon_size),0);
        InvalidateRect(GetDlgItem(dialog,AD_PREVIEW),NULL,FALSE);return TRUE;
    }
    if((id==AD_THEME||id==AD_UI_FONT||id==AD_UI_SIZE||id==AD_TERM_FONT||id==AD_TERM_SIZE||id==AD_WS_ICON_SIZE||id==AD_FM_ICON_SIZE)&&HIWORD(wp)==CBN_SELCHANGE){appearance_sync_draft(dialog,draft);return TRUE;}
    if(id==AD_UI_MEDIUM&&HIWORD(wp)==BN_CLICKED){appearance_sync_draft(dialog,draft);return TRUE;}
    return FALSE;
}
static void appearance_settings(void){
    struct {DLGTEMPLATE dialog;WORD menu,window_class,title;} definition={0};
    definition.dialog.style=WS_POPUP|WS_CAPTION|WS_SYSMENU|DS_MODALFRAME|DS_CENTER;
    definition.dialog.cx=340;definition.dialog.cy=290;
    AppearanceDraft draft={0};
    draft.light_theme=nova_light_theme;
    lstrcpynW(draft.font_family,nova_ui_font_name(),32);
    draft.font_size=nova_ui_font_size();
    draft.font_medium=nova_font_medium;
    lstrcpynW(draft.terminal_font_family,nova_terminal_font_name(),32);
    draft.terminal_font_size=nova_terminal_font_size_value();
    draft.workspace_icon_size=nova_workspace_icon_size_value();
    draft.files_icon_size=nova_files_icon_size_value();
    AppearanceDraft previous=draft;
    INT_PTR result=DialogBoxIndirectParamW(GetModuleHandleW(NULL),&definition.dialog,main_window,appearance_dialog_proc,(LPARAM)&draft);
    if(result!=IDOK)return;
    BOOL theme_changed=(draft.light_theme!=previous.light_theme);
    BOOL font_changed=lstrcmpW(draft.font_family,previous.font_family)!=0||draft.font_size!=previous.font_size||draft.font_medium!=previous.font_medium||lstrcmpW(draft.terminal_font_family,previous.terminal_font_family)!=0||draft.terminal_font_size!=previous.terminal_font_size;
    BOOL ws_icon_changed=draft.workspace_icon_size!=previous.workspace_icon_size;
    BOOL files_icon_changed=draft.files_icon_size!=previous.files_icon_size;
    if(!theme_changed&&!font_changed&&!ws_icon_changed&&!files_icon_changed)return;
    lstrcpynW(nova_font_family,draft.font_family,32);
    nova_font_size=draft.font_size;
    nova_font_medium=draft.font_medium;
    lstrcpynW(nova_terminal_font_family,draft.terminal_font_family,32);
    nova_terminal_font_size=draft.terminal_font_size;
    nova_workspace_icon_size=draft.workspace_icon_size;
    nova_files_icon_size=draft.files_icon_size;
    BOOL saved=TRUE;
    if(theme_changed){
        /* apply_theme persists all settings when LightTheme changes. */
        BOOL prev_light=nova_light_theme;
        nova_light_theme=draft.light_theme;
        saved=save_config();
        nova_light_theme=prev_light;
    }else saved=save_config();
    if(!saved){
        lstrcpynW(nova_font_family,previous.font_family,32);
        nova_font_size=previous.font_size;nova_font_medium=previous.font_medium;
        lstrcpynW(nova_terminal_font_family,previous.terminal_font_family,32);
        nova_terminal_font_size=previous.terminal_font_size;
        nova_workspace_icon_size=previous.workspace_icon_size;
        nova_files_icon_size=previous.files_icon_size;
        error_message(nova_text(L"无法保存字体与外观设置，原配置已恢复。",L"Unable to save font and appearance settings; previous settings restored."));
        return;
    }
    nova_log_write(NOVA_LOG_INFO,"app","appearance_updated",L"light=%d ui_size=%d medium=%d term_size=%d ws_icon=%d files_icon=%d",draft.light_theme,nova_font_size,nova_font_medium,nova_terminal_font_size,nova_workspace_icon_size,nova_files_icon_size);
    if(font_changed){
        create_fonts();
        apply_fonts_to_window();
    }
    if(ws_icon_changed){
        apply_workspace_icon_spacing();
        refresh_apps();
    }
    if((font_changed||files_icon_changed)&&files_page&&!theme_changed)file_manager_appearance_changed();
    if(theme_changed)apply_theme(draft.light_theme);
    else set_notice(nova_text(L"字体、图标大小与外观设置已保存并立即生效。",L"Font, icon size, and appearance settings saved and applied."));
}
static void settings_menu(void){
    startup_enabled=read_startup();HMENU menu=CreatePopupMenu();
    HMENU language=CreatePopupMenu();
    AppendMenuW(language,MF_STRING|(!nova_english?MF_CHECKED:0),ID_LANGUAGE_ZH,L"简体中文");
    AppendMenuW(language,MF_STRING|(nova_english?MF_CHECKED:0),ID_LANGUAGE_EN,L"English");
    AppendMenuW(menu,MF_POPUP,(UINT_PTR)language,nova_text(L"语言",L"Language"));
    HMENU theme=CreatePopupMenu();
    AppendMenuW(theme,MF_STRING|(!nova_light_theme?MF_CHECKED:0),ID_THEME_DARK,nova_text(L"黑曜工作站（暗色）",L"Obsidian (Dark)"));
    AppendMenuW(theme,MF_STRING|(nova_light_theme?MF_CHECKED:0),ID_THEME_LIGHT,nova_text(L"京都和纸（亮色）",L"Kyoto Paper (Light)"));
    AppendMenuW(menu,MF_POPUP,(UINT_PTR)theme,nova_text(L"主题",L"Theme"));
    AppendMenuW(menu,MF_STRING,ID_APPEARANCE_SETTINGS,nova_text(L"字体与外观…",L"Fonts & appearance…"));
    AppendMenuW(menu,MF_STRING|(startup_enabled?MF_CHECKED:0),ID_STARTUP,nova_text(L"开机启动",L"Start with Windows"));
    AppendMenuW(menu,MF_STRING,ID_BATCH_TASKS,nova_text(L"批量任务…",L"Batch tasks…"));
    AppendMenuW(menu,MF_STRING,ID_SYNC_MANAGER,nova_text(L"设备与同步…",L"Devices and synchronization…"));
    AppendMenuW(menu,MF_STRING,ID_MONITOR_SETTINGS,nova_text(L"硬件监控…",L"Hardware monitor…"));
    AppendMenuW(menu,MF_SEPARATOR,0,NULL);
    AppendMenuW(menu,MF_STRING|(active_space==0?MF_GRAYED:0),ID_RENAME,nova_text(L"重命名当前工作区",L"Rename current workspace"));
    AppendMenuW(menu,MF_STRING|(active_space==0||space_count<=1?MF_GRAYED:0),ID_DELETE,nova_text(L"删除当前工作区…",L"Delete current workspace…"));
    AppendMenuW(menu,MF_SEPARATOR,0,NULL);AppendMenuW(menu,MF_STRING,ID_QUIT,nova_text(L"退出 NOVA",L"Exit NOVA"));
    RECT r;GetWindowRect(settings_button,&r);SetForegroundWindow(main_window);
    UINT id=TrackPopupMenu(menu,TPM_RETURNCMD|TPM_RIGHTALIGN|TPM_RIGHTBUTTON,r.right,r.bottom,0,main_window,NULL);
    DestroyMenu(menu);if(id)SendMessageW(main_window,WM_COMMAND,id,0);
}
static void tray_menu(void){
    HMENU m=CreatePopupMenu();POINT p;GetCursorPos(&p);
    AppendMenuW(m,MF_STRING,ID_OPEN,nova_text(L"打开 NOVA 窗口",L"Open NOVA window"));AppendMenuW(m,MF_STRING|(pinned?MF_CHECKED:0),ID_PIN,nova_text(L"窗口置顶",L"Always on top"));
    AppendMenuW(m,MF_STRING|(startup_enabled?MF_CHECKED:0),ID_STARTUP,nova_text(L"开机启动",L"Start with Windows"));AppendMenuW(m,MF_SEPARATOR,0,NULL);AppendMenuW(m,MF_STRING,ID_QUIT,nova_text(L"退出 NOVA",L"Exit NOVA"));
    SetForegroundWindow(main_window);UINT id=TrackPopupMenu(m,TPM_RETURNCMD|TPM_RIGHTBUTTON,p.x,p.y,0,main_window,NULL);DestroyMenu(m);if(id)SendMessageW(main_window,WM_COMMAND,id,0);PostMessageW(main_window,WM_NULL,0,0);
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
        space_list=control(L"LISTBOX",nova_text(L"工作区",L"Workspaces"),LBS_NOTIFY|LBS_OWNERDRAWFIXED|LBS_HASSTRINGS|WS_VSCROLL,ID_SPACES);SendMessageW(space_list,LB_SETITEMHEIGHT,0,px(max(44,nova_ui_font_size()*2+12)));
        system_dashboard=button(nova_text(L"打开 Windows 任务管理器",L"Open Windows Task Manager"),ID_SYSTEM_DASHBOARD);
        dashboard_description[0]=0;stats_baseline=FALSE;
        new_button=button(nova_text(L"新建工作区",L"New workspace"),ID_NEW);
        sidebar_button=button(sidebar_collapsed?nova_text(L"展开侧边栏 (Ctrl+B)",L"Expand sidebar (Ctrl+B)"):nova_text(L"折叠侧边栏 (Ctrl+B)",L"Collapse sidebar (Ctrl+B)"),ID_SIDEBAR);
        startup_enabled=read_startup();settings_button=button(nova_text(L"设置",L"Settings"),ID_SETTINGS);pin_button=button(nova_text(L"窗口置顶 (F11)",L"Always on top (F11)"),ID_PIN);desktop_button=button(nova_text(L"放到桌面",L"Place on desktop"),ID_DESKTOP);
        minimize_button=button(nova_text(L"最小化",L"Minimize"),ID_MINIMIZE);maximize_button=button(nova_text(L"最大化",L"Maximize"),ID_MAXIMIZE);close_button=button(nova_text(L"关闭",L"Close"),ID_CLOSE);
        search_edit=control(L"EDIT",L"",ES_AUTOHSCROLL,ID_SEARCH);SendMessageW(search_edit,EM_SETCUEBANNER,TRUE,(LPARAM)nova_text(L"搜索当前工作区  Ctrl+K",L"Search this workspace  Ctrl+K"));SendMessageW(search_edit,EM_SETLIMITTEXT,127,0);SendMessageW(search_edit,EM_SETMARGINS,EC_LEFTMARGIN|EC_RIGHTMARGIN,MAKELPARAM(px(8),px(8)));
        add_button=button(nova_text(L"添加文件",L"Add file"),ID_ADD);folder_button=button(nova_text(L"添加文件夹",L"Add folder"),ID_FOLDER);launch_button=button(nova_text(L"全部启动",L"Launch all"),ID_LAUNCH_ALL);
        app_list=control(WC_LISTVIEWW,nova_text(L"工作区启动项",L"Workspace launch items"),LVS_ICON|LVS_AUTOARRANGE|LVS_SINGLESEL|LVS_SHOWSELALWAYS,ID_APPS);
        hold_drag_init(&hold_drag,app_list,space_list,moved_item,NULL);
        ListView_SetBkColor(app_list,BG);ListView_SetTextBkColor(app_list,BG);ListView_SetTextColor(app_list,TEXT);ListView_SetExtendedListViewStyle(app_list,LVS_EX_DOUBLEBUFFER|LVS_EX_INFOTIP);apply_workspace_icon_spacing();SetWindowTheme(app_list,nova_light_theme?L"Explorer":L"DarkMode_Explorer",NULL);
        name_edit=control(L"EDIT",L"",ES_AUTOHSCROLL,ID_NAME);SendMessageW(name_edit,EM_SETLIMITTEXT,39,0);SendMessageW(name_edit,EM_SETMARGINS,EC_LEFTMARGIN|EC_RIGHTMARGIN,MAKELPARAM(px(8),px(8)));ShowWindow(name_edit,SW_HIDE);
        HWND children[]={space_list,system_dashboard,new_button,sidebar_button,settings_button,pin_button,desktop_button,minimize_button,maximize_button,close_button,search_edit,add_button,folder_button,launch_button,app_list,name_edit};
        for(unsigned i=0;i<sizeof(children)/sizeof(children[0]);i++){SetWindowSubclass(children[i],child_proc,1,0);DragAcceptFiles(children[i],TRUE);}DragAcceptFiles(hwnd,TRUE);
        tooltip=CreateWindowExW(WS_EX_TOPMOST,TOOLTIPS_CLASSW,NULL,WS_POPUP|TTS_ALWAYSTIP|TTS_NOPREFIX,CW_USEDEFAULT,CW_USEDEFAULT,CW_USEDEFAULT,CW_USEDEFAULT,hwnd,NULL,GetModuleHandleW(NULL),NULL);
        add_tooltip(desktop_button,nova_text(L"桌面围栏 / 恢复普通窗口",L"Desktop fence / restore normal window"));add_tooltip(pin_button,nova_text(L"置顶 / 取消置顶 (F11)",L"Always on top / unpin (F11)"));add_tooltip(settings_button,nova_text(L"设置（外观、任务、同步、监控与工作区）",L"Settings (appearance, tasks, sync, monitor, workspaces)"));add_tooltip(new_button,nova_text(L"新建工作区（最多 8 个）",L"New workspace (up to 8)"));
        add_tooltip(sidebar_button,sidebar_collapsed?nova_text(L"展开侧边栏 (Ctrl+B)",L"Expand sidebar (Ctrl+B)"):nova_text(L"折叠侧边栏 (Ctrl+B)",L"Collapse sidebar (Ctrl+B)"));
        add_tooltip(launch_button,nova_text(L"将当前工作区的每个项目各打开一次",L"Open every item in this workspace once"));
        add_tooltip(minimize_button,nova_text(L"最小化",L"Minimize"));add_tooltip(maximize_button,nova_text(L"最大化 / 还原",L"Maximize / restore"));add_tooltip(close_button,nova_text(L"关闭",L"Close"));
        refresh_spaces();refresh_apps();layout_controls();sample_stats();SetTimer(hwnd,STATS_TIMER,monitor.interval,NULL);if(prefer_desktop)SetTimer(hwnd,START_DESKTOP_TIMER,800,NULL);else if(prefer_pin)SetTimer(hwnd,START_PIN_TIMER,800,NULL);
        if(!test_mode){add_tray();RegisterHotKey(hwnd,ID_HOTKEY,MOD_CONTROL|MOD_ALT|MOD_NOREPEAT,'N');}
        nova_apply_window_chrome(hwnd);return 0;
    }
    case WM_WINDOWPOSCHANGING:if(desktop_mode){WINDOWPOS *position=(WINDOWPOS*)lp;if(!(position->flags&SWP_NOZORDER))position->hwndInsertAfter=HWND_BOTTOM;}break;
    case WM_NCCALCSIZE:if(wp){RECT original=((NCCALCSIZE_PARAMS*)lp)->rgrc[0];DefWindowProcW(hwnd,msg,wp,lp);((NCCALCSIZE_PARAMS*)lp)->rgrc[0].top=original.top+(IsZoomed(hwnd)?GetSystemMetrics(SM_CYSIZEFRAME)+GetSystemMetrics(SM_CXPADDEDBORDER):1);return 0;}break;
    case WM_NCHITTEST:{LRESULT result=DefWindowProcW(hwnd,msg,wp,lp);if(result!=HTCLIENT)return result;POINT p={GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};ScreenToClient(hwnd,&p);RECT r;GetClientRect(hwnd,&r);if(!IsZoomed(hwnd)&&p.y<px(4))return HTTOP;if(p.y<caption_height()&&p.x<r.right-px(276))return HTCAPTION;return HTCLIENT;}
    case WM_GETMINMAXINFO:{MINMAXINFO *m=(MINMAXINFO*)lp;m->ptMinTrackSize.x=px(780);m->ptMinTrackSize.y=px(600);return 0;}
    case WM_MOVE:monitor_detail_hide();break;
    case WM_SIZE:layout_controls();SetWindowTextW(maximize_button,IsZoomed(hwnd)?nova_text(L"还原",L"Restore"):nova_text(L"最大化",L"Maximize"));InvalidateRect(maximize_button,NULL,TRUE);if(wp==SIZE_MINIMIZED&&!pinned)ShowWindow(hwnd,SW_HIDE);return 0;
    case WM_ERASEBKGND:return 1;
    case WM_PAINT:{PAINTSTRUCT ps;HDC dc=BeginPaint(hwnd,&ps);RECT r;GetClientRect(hwnd,&r);paint(dc,r);paint_generation++;EndPaint(hwnd,&ps);return 0;}
    case WM_CTLCOLOREDIT:SetTextColor((HDC)wp,TEXT);SetBkColor((HDC)wp,nova_theme_input());return (LRESULT)(input_brush?input_brush:panel_brush);
    case WM_CTLCOLORLISTBOX:case WM_CTLCOLORSTATIC:SetTextColor((HDC)wp,TEXT);SetBkColor((HDC)wp,PANEL);return (LRESULT)panel_brush;
    case WM_DRAWITEM:{
        DRAWITEMSTRUCT *d=(DRAWITEMSTRUCT*)lp;wchar_t caption[80];BOOL selected=(d->itemState&ODS_SELECTED)!=0,disabled=(d->itemState&ODS_DISABLED)!=0;
        if(d->CtlID==ID_PIN||d->CtlID==ID_DESKTOP||d->CtlID==ID_SETTINGS||d->CtlID==ID_NEW||d->CtlID==ID_SIDEBAR||d->CtlID==ID_MINIMIZE||d->CtlID==ID_MAXIMIZE||d->CtlID==ID_CLOSE){draw_icon(d);return TRUE;}
        if(d->CtlID==ID_SYSTEM_DASHBOARD){draw_dashboard(d);return TRUE;}
        BOOL primary_btn=(d->CtlID==ID_LAUNCH_ALL);
        BOOL secondary_btn=(d->CtlID==ID_ADD||d->CtlID==ID_FOLDER);
        COLORREF fill=(selected||hover_button==d->hwndItem)?nova_theme_hover():secondary_btn?nova_theme_button():PANEL;
        if(primary_btn)fill=disabled?nova_theme_button_disabled():(selected||hover_button==d->hwndItem)?nova_theme_accent_hot():nova_theme_accent();
        else if(secondary_btn&&disabled)fill=nova_theme_button_disabled();
        BOOL active_space_row=(d->CtlID==ID_SPACES&&workspace_at_row((int)d->itemID)==active_space);
        BOOL drop_hover=d->CtlID==ID_SPACES&&hold_drag.dragging&&hold_drag.hover_workspace==(int)d->itemID;
        if(d->CtlID==ID_SPACES){
            if(d->itemID==(UINT)-1)return TRUE;
            SendMessageW(space_list,LB_GETTEXT,d->itemID,(LPARAM)caption);
            if(active_space_row)fill=nova_theme_active_row();
            if(drop_hover)fill=workspace_at_row((int)d->itemID)!=0?nova_theme_accent():nova_theme_danger_fill();
            RECT pill=d->rcItem;InflateRect(&pill,-px(2),-px(2));
            FillRect(d->hDC,&d->rcItem,panel_brush);
            nova_draw_rounded_box(d->hDC,pill,px(7),PANEL,fill,drop_hover?(workspace_at_row((int)d->itemID)!=0?nova_theme_focus():nova_theme_danger_edge()):fill,drop_hover);
            if(active_space_row&&!drop_hover){
                RECT bar={pill.left+px(3),pill.top+px(8),pill.left+px(6),pill.bottom-px(8)};
                nova_draw_rounded_box(d->hDC,bar,px(2),fill,nova_light_theme?nova_theme_accent():nova_theme_focus(),fill,FALSE);
            }
        }else{
            GetWindowTextW(d->hwndItem,caption,80);
            nova_draw_rounded_box(d->hDC,d->rcItem,px(7),BG,fill,nova_theme_border(),secondary_btn);
        }
        RECT t=d->rcItem;t.left+=px(sidebar_collapsed&&d->CtlID==ID_SPACES?2:16);t.right-=px(sidebar_collapsed&&d->CtlID==ID_SPACES?2:10);
        wchar_t compact[3]={0};const wchar_t *label=caption;UINT alignment=d->CtlID==ID_SPACES?DT_LEFT:DT_CENTER;
        if(sidebar_collapsed&&d->CtlID==ID_SPACES){compact[0]=caption[0];if(caption[0]>=0xd800&&caption[0]<=0xdbff&&caption[1]>=0xdc00&&caption[1]<=0xdfff)compact[1]=caption[1];label=compact;alignment=DT_CENTER;}
        text(d->hDC,label,t,body_font,disabled?nova_theme_disabled():((primary_btn&&!disabled)||drop_hover)?nova_theme_primary_text():TEXT,DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS|alignment);
        if(d->CtlID==ID_SPACES&&workspace_dragging&&(int)d->itemID==workspace_drag_to){RECT edge=d->rcItem;if(workspace_drag_to>workspace_drag_from)edge.top=edge.bottom-px(2);else edge.bottom=edge.top+px(2);HBRUSH mark=CreateSolidBrush(nova_theme_drag_marker());FillRect(d->hDC,&edge,mark);DeleteObject(mark);}
        if(d->itemState&ODS_FOCUS){RECT f=d->rcItem;InflateRect(&f,-4,-4);DrawFocusRect(d->hDC,&f);}return TRUE;
    }
    case WM_COMMAND:{int id=LOWORD(wp);
        if(id==ID_SPACES&&HIWORD(wp)==LBN_DBLCLK){if(active_space==0)open_file_manager();else launch_workspace();return 0;}
        if(id==ID_MINIMIZE){ShowWindow(hwnd,SW_MINIMIZE);return 0;}
        if(id==ID_MAXIMIZE){toggle_maximize();return 0;}
        if(id==ID_CLOSE){PostMessageW(hwnd,WM_CLOSE,0,0);return 0;}
        if(id==ID_SYSTEM_DASHBOARD){open_task_manager();return 0;}
        if(id==ID_SETTINGS){settings_menu();return 0;}
        if(id==ID_APPEARANCE_SETTINGS){appearance_settings();return 0;}
        if(id==ID_MONITOR_SETTINGS){monitor_settings();return 0;}
        if(id==ID_BATCH_TASKS){batch_tasks_open(main_window);return 0;}
        if(id==ID_SYNC_MANAGER){if(!sync_manager_open(main_window))error_message(nova_text(L"无法打开同步管理；本机配置可能损坏或来自更新版本，原文件保留。",L"Unable to open synchronization; local configuration may be damaged or newer. Original data preserved."));return 0;}
        if(id==ID_DESKTOP){set_desktop_mode(!desktop_mode);return 0;}
        if(id==ID_SIDEBAR){set_sidebar_collapsed(!sidebar_collapsed);return 0;}
        if(id==ID_LAUNCH_ALL){launch_workspace();return 0;}
        if(id==ID_FILES){if(active_space!=0){active_space=0;save_config();refresh_spaces();}open_file_manager();return 0;}
        if(id==ID_SPACES&&HIWORD(wp)==LBN_SELCHANGE){end_name_edit(TRUE);int i=workspace_at_row((int)SendMessageW(space_list,LB_GETCURSEL,0,0));if(i>=0){active_space=i;save_config();SetWindowTextW(search_edit,L"");if(active_space==0)open_file_manager();else{if(files_page)show_workspace_page();refresh_apps();}}return 0;}
        if(id==ID_SEARCH&&HIWORD(wp)==EN_CHANGE){refresh_apps();return 0;}
        if(id==ID_NAME&&HIWORD(wp)==EN_KILLFOCUS){end_name_edit(TRUE);return 0;}
        switch(id){case ID_ADD:pick_file();break;case ID_FOLDER:pick_folder();break;case ID_PIN:set_pinned(!pinned);break;case ID_STARTUP:toggle_startup();break;case ID_LANGUAGE_ZH:apply_language(FALSE);break;case ID_LANGUAGE_EN:apply_language(TRUE);break;case ID_THEME_DARK:apply_theme(FALSE);break;case ID_THEME_LIGHT:apply_theme(TRUE);break;case ID_NEW:new_space();break;case ID_RENAME:edit_name();break;case ID_DELETE:delete_space();break;case ID_REMOVE:remove_app();break;case ID_PROPERTIES:show_app_properties();break;case ID_OPEN:restore_window();break;case ID_QUIT:DestroyWindow(hwnd);break;}return 0;
    }
    case WM_NOTIFY:{NMHDR *n=(NMHDR*)lp;
        if(n->idFrom==ID_APPS&&n->code==NM_DBLCLK&&!hold_drag.dragging)open_app();
        if(n->idFrom==ID_APPS&&n->code==LVN_GETINFOTIPW){
            NMLVGETINFOTIPW *tip=(NMLVGETINFOTIPW*)lp;LVITEMW i={0};i.mask=LVIF_PARAM;i.iItem=tip->iItem;
            if(!SendMessageW(app_list,LVM_GETITEMW,0,(LPARAM)&i)||i.lParam<0||i.lParam>=spaces[active_space].app_count)return 0;
            const wchar_t *target=spaces[active_space].apps[i.lParam].target;
            if(wcsncmp(target,BATCH_TARGET_PREFIX,11)==0){
                BatchTask value;
                if(batch_tasks_lookup(batch_task_target_id(target),&value)){
                    wchar_t details[BATCH_COMMAND_CAP+BATCH_NAME_CAP+128];
                    swprintf(details,sizeof(details)/sizeof(details[0]),nova_text(L"批量任务：%ls\n%ls · %d 个子任务（独立命令）\n默认命令：%ls",L"Batch task: %ls\n%ls · %d subtasks (individual commands)\nDefault command: %ls"),value.name,value.mode==BATCH_PARALLEL?nova_text(L"同时执行",L"Parallel"):nova_text(L"顺序执行",L"Sequential"),value.directory_count,value.command);
                    lstrcpynW(tip->pszText,details,tip->cchTextMax);
                }else lstrcpynW(tip->pszText,nova_text(L"任务已删除或不可用。可移除此快捷入口。",L"Task deleted or unavailable. You can remove this shortcut."),tip->cchTextMax);
            }else lstrcpynW(tip->pszText,target,tip->cchTextMax);
        }
        if(n->idFrom==ID_APPS&&n->code==LVN_GETEMPTYMARKUP){NMLVEMPTYMARKUP *m=(NMLVEMPTYMARKUP*)lp;m->dwFlags=EMF_CENTERED;lstrcpyW(m->szMarkup,spaces[active_space].app_count?nova_text(L"没有匹配的启动项。清空搜索以查看全部。",L"No matching launch items. Clear the search to show all items."):nova_text(L"把应用或文件拖到这里\n也可以点击上方「添加文件」。",L"Drop an app or file here\nor click Add file above."));return TRUE;}
        return 0;
    }
    case WM_CONTEXTMENU:if((HWND)wp==app_list)app_context_menu(hwnd,lp);return 0;
    case WM_DROPFILES:handle_drop((HDROP)wp);return 0;
    case WM_KEYDOWN:if(wp==VK_F11)set_pinned(!pinned);if(wp=='B'&&(GetKeyState(VK_CONTROL)&0x8000))set_sidebar_collapsed(!sidebar_collapsed);if(wp==VK_ESCAPE&&pinned)set_pinned(FALSE);return 0;
    case WM_TIMER:
        if(wp==START_DESKTOP_TIMER){KillTimer(hwnd,START_DESKTOP_TIMER);set_desktop_mode(TRUE);return 0;}
        if(wp==START_PIN_TIMER){KillTimer(hwnd,START_PIN_TIMER);set_pinned(TRUE);return 0;}
        if(wp==WHEEL_SAVE_TIMER){KillTimer(hwnd,WHEEL_SAVE_TIMER);if(workspace_size_dirty){workspace_size_dirty=FALSE;save_config();}return 0;}
        if(wp==STATS_TIMER&&IsWindowVisible(hwnd)&&!IsIconic(hwnd)){sample_stats();InvalidateRect(system_dashboard,NULL,FALSE);}return 0;
    case WM_RESTORE_NOVA:case WM_HOTKEY:restore_window();return 0;
    case WM_NOVA_BATCH_EVENT:batch_tasks_handle_event(lp);return 0;
    case WM_NOVA_BATCH_SHORTCUT:choose_batch_workspace((const BatchTask*)lp);return 0;
    case WM_NOVA_BATCH_CHANGED:if(app_list)refresh_apps();return 0;
    case WM_TRAY:if(lp==WM_LBUTTONUP)restore_window();if(lp==WM_RBUTTONUP)tray_menu();return 0;
    case WM_SHOWWINDOW:if(!wp)monitor_detail_hide();break;
    case WM_ACTIVATE:if(LOWORD(wp)==WA_INACTIVE)monitor_detail_hide();break;
    case WM_CLOSE:monitor_detail_hide();file_manager_close();DestroyWindow(hwnd);return 0;
    case WM_DESTROY:monitor_detail_hide();if(IsWindow(monitor_detail))DestroyWindow(monitor_detail);monitor_detail=NULL;nova_log_write(NOVA_LOG_INFO,"app","shutdown_begin",L"workers_join_before_storage_close=1");sync_manager_shutdown();batch_tasks_shutdown();file_manager_close();KillTimer(hwnd,WHEEL_SAVE_TIMER);workspace_size_dirty=FALSE;save_config();KillTimer(hwnd,STATS_TIMER);monitor_shutdown();KillTimer(hwnd,START_PIN_TIMER);KillTimer(hwnd,START_DESKTOP_TIMER);UnregisterHotKey(hwnd,ID_HOTKEY);if(input_brush){DeleteObject(input_brush);input_brush=NULL;}if(!test_mode)Shell_NotifyIconW(NIM_DELETE,&tray);PostQuitMessage(0);return 0;
    }return DefWindowProcW(hwnd,msg,wp,lp);
}

static BOOL resolve_config_directory(const wchar_t *executable,wchar_t *directory){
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
    /* Must run before OleInitialize/InitCommonControlsEx so uxtheme caches ForceDark for ExplorerBrowser. */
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
    /* Explicit snapshot tools validate isolated copies without opening UI or
       reading the user's legacy AppData. The caller owns this directory. */
    int argument_count=0;wchar_t **arguments=CommandLineToArgvW(GetCommandLineW(),&argument_count);
    if(arguments&&argument_count>=2&&!wcscmp(arguments[1],L"--check-data")){
        BOOL ok=argument_count==3&&wcslen(arguments[2])<=MAX_PATH-80&&store_open_from(arguments[2],arguments[2]);
        store_close();LocalFree(arguments);OleUninitialize();return ok?0:4;
    }
    if(arguments)LocalFree(arguments);
    BOOL migrate_only=command&&!wcscmp(command,L"--migrate-data");
    HDC screen=GetDC(NULL);dpi=GetDeviceCaps(screen,LOGPIXELSX);ReleaseDC(NULL,screen);
    HANDLE mutex=CreateMutexW(NULL,FALSE,L"NOVA_DESKTOP_SINGLE_INSTANCE");
    if(GetLastError()==ERROR_ALREADY_EXISTS){
        if(migrate_only){CloseHandle(mutex);OleUninitialize();return 5;}
        HWND existing=FindWindowW(APP_CLASS,NULL);if(existing){PostMessageW(existing,WM_RESTORE_NOVA,0,0);if(command&&wcsstr(command,L"--files"))PostMessageW(existing,WM_COMMAND,ID_FILES,0);if(command&&wcsstr(command,L"--sync"))PostMessageW(existing,WM_COMMAND,ID_SYNC_MANAGER,0);}CloseHandle(mutex);OleUninitialize();return 0;
    }
    wchar_t dir[MAX_PATH];if(FAILED(SHGetFolderPathW(NULL,CSIDL_APPDATA,NULL,SHGFP_TYPE_CURRENT,dir))||wcslen(dir)>MAX_PATH-40)return 1;
    wcscat(dir,L"\\NOVA Desktop");swprintf(config_path,MAX_PATH,L"%ls\\config.ini",dir);
    wchar_t executable[MAX_PATH];DWORD length=GetModuleFileNameW(NULL,executable,MAX_PATH);
    if(!length||length>=MAX_PATH||!resolve_config_directory(executable,configuration_directory)){
        MessageBoxW(NULL,nova_text(L"无法定位 JSON 配置目录，请将程序放在较短的路径下。",L"Unable to locate the JSON configuration folder. Use a shorter executable path."),APP_NAME,MB_OK|MB_ICONERROR);CloseHandle(mutex);OleUninitialize();return 4;
    }
    if(!CreateDirectoryW(configuration_directory,NULL)&&GetLastError()!=ERROR_ALREADY_EXISTS){
        MessageBoxW(NULL,nova_text(L"无法创建 JSON 配置目录，请检查目录权限。",L"Unable to create the JSON configuration folder. Check folder permissions."),APP_NAME,MB_OK|MB_ICONERROR);CloseHandle(mutex);OleUninitialize();return 4;
    }
    nova_log_init(configuration_directory);
    nova_log_write(NOVA_LOG_INFO,"app","start",L"build=%hs %hs migrate=%d",__DATE__,__TIME__,migrate_only);
    load_config();
    nova_apply_uxtheme_mode(nova_light_theme);
    if(!storage_failed&&!file_manager_migrate_settings(dir)){storage_failed=TRUE;set_notice(store_error());}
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
    HWND hwnd=CreateWindowExW(WS_EX_CONTROLPARENT,APP_CLASS,APP_NAME,WS_OVERLAPPEDWINDOW|WS_CLIPCHILDREN,CW_USEDEFAULT,CW_USEDEFAULT,px(1100),px(760),NULL,NULL,instance,NULL);
    if(!hwnd){nova_log_write(NOVA_LOG_ERROR,"app","window_create_failed",L"win32=%lu",GetLastError());return 3;}
    nova_log_write(NOVA_LOG_INFO,"app","window_ready",L"dpi=%d workspaces=%d",dpi,space_count);
    if(command&&wcsstr(command,L"--files")&&active_space!=0){active_space=0;save_config();refresh_spaces();}
    ShowWindow(hwnd,show==SW_HIDE?SW_HIDE:SW_MAXIMIZE);UpdateWindow(hwnd);
    if(active_space==0)open_file_manager();
    sync_manager_startup(hwnd);
    if(command&&wcsstr(command,L"--sync"))PostMessageW(hwnd,WM_COMMAND,ID_SYNC_MANAGER,0);
    MSG msg={0};while(GetMessageW(&msg,NULL,0,0)>0){
        if(handle_ctrl_wheel(&msg))continue;
        if(msg.message==WM_KEYDOWN&&msg.wParam==VK_F11){set_pinned(!pinned);continue;}
        if(msg.message==WM_KEYDOWN&&msg.wParam=='B'&&(GetKeyState(VK_CONTROL)&0x8000)&&GetAncestor(msg.hwnd,GA_ROOT)==hwnd){set_sidebar_collapsed(!sidebar_collapsed);continue;}
        if(msg.message==WM_KEYDOWN&&msg.wParam=='K'&&(GetKeyState(VK_CONTROL)&0x8000)&&files_page)show_workspace_page();
        if(file_manager_message(&msg))continue;
        HWND batch_window=batch_tasks_window();if(batch_window&&IsDialogMessageW(batch_window,&msg))continue;
        HWND sync_window=sync_manager_window();if(sync_window&&IsDialogMessageW(sync_window,&msg))continue;
        if(msg.message==WM_KEYDOWN&&msg.wParam==VK_ESCAPE&&(hold_drag.dragging||hold_drag.armed)){hold_drag_cancel(&hold_drag);continue;}
        if(msg.message==WM_KEYDOWN&&(msg.wParam==VK_F11||(msg.wParam=='K'&&(GetKeyState(VK_CONTROL)&0x8000)))){if(msg.wParam==VK_F11)set_pinned(!pinned);else SetFocus(search_edit);continue;}
        if(msg.message==WM_KEYDOWN&&((msg.hwnd==name_edit&&(msg.wParam==VK_RETURN||msg.wParam==VK_ESCAPE))||(msg.hwnd==app_list&&(msg.wParam==VK_RETURN||msg.wParam==VK_DELETE))||(pinned&&msg.wParam==VK_ESCAPE))){DispatchMessageW(&msg);continue;}
        if(!IsDialogMessageW(hwnd,&msg)){TranslateMessage(&msg);DispatchMessageW(&msg);}
    }
    if(images)ImageList_Destroy(images);
    DeleteObject(body_font);DeleteObject(small_font);DeleteObject(title_font);DeleteObject(brand_font);DeleteObject(metric_font);DeleteObject(background);DeleteObject(panel_brush);store_close();nova_log_write(NOVA_LOG_INFO,"app","stop",L"exit=%llu",(unsigned long long)msg.wParam);nova_log_close();CloseHandle(mutex);OleUninitialize();return (int)msg.wParam;
}
