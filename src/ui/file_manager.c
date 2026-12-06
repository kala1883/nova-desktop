#define _WIN32_WINNT 0x0601
#define WINVER 0x0601
#define COBJMACROS
#ifndef UNICODE
#define UNICODE
#endif
#define _UNICODE
#include <windows.h>
#include <windowsx.h>
#include <commctrl.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <shlwapi.h>
#include <dwmapi.h>
#include <stdio.h>
#include <stdlib.h>
#include <wchar.h>
#include "file_manager.h"
#include "ssh_view.h"
#include "../platform/storage.h"
#include "../platform/app_log.h"
#include "../i18n.h"
#include "../theme.h"

#define FM_CLASS L"NovaFileManager"
#define PANE_CLASS L"NovaFilePane"
#define COMMANDS_CLASS L"NovaFileCommands"
#define TAB_LIMIT 12
#define FAVORITE_LIMIT 32
#define LOCATION_SIZE 2048
#define HOME L"shell:MyComputerFolder"
#define START_FOLDER L"shell:Profile"
#define VIEW_IDLE_MS 30000
#define HISTORY_LIMIT 24
#define SAVE_TIMER 2
#define SPLIT_SCALE 10000
#define SPLIT_MIN_LOGICAL 96
#define MANAGER_TOOLBAR_COUNT 5
#define TAB_DRAG_TIMER_ID 7702
#define TAB_DRAG_HOLD_MS 350
#define PANE_LAYOUT_MESSAGE (WM_APP+42)
enum { C_LAYOUT=200, C_FAVORITES, C_VIEW, C_COPY, C_CUT, C_PASTE, C_RENAME,
       C_DELETE, C_NEWFOLDER, C_HELP, C_BACK=240, C_FORWARD, C_UP, C_GO,
       C_NEWTAB, C_CLOSETAB, C_REFRESH, C_ADDRESS, C_TABS, C_NAVMENU,
       C_COMMAND, C_COMMAND_MENU, C_SERVERS, C_PANE_MODE, C_PANE_LOCAL, C_PANE_SERVER };
enum { COMMAND_MENU_RUN=3000, COMMAND_MENU_DEFAULT=3040, COMMAND_MENU_MANAGE=3080 };
enum { COMMAND_LIST=3100, COMMAND_NAME, COMMAND_TEXT, COMMAND_NEW, COMMAND_DELETE,
       COMMAND_SAVE, COMMAND_SET_DEFAULT, COMMAND_CLOSE };
typedef struct Pane Pane;
typedef struct Tab {
    IExplorerBrowserEvents events;
    LONG references;
    Pane *pane;
    IExplorerBrowser *browser;
    HWND host;
    DWORD cookie;
    BOOL advised, pending, remote;
    NovaLogSpan navigation_log;
    ULONGLONG hidden_since;
    wchar_t *history[HISTORY_LIMIT];
    int history_count, history_pos, travel_target;
    FOLDERVIEWMODE view_mode;
    int icon_size;
    wchar_t location[LOCATION_SIZE], title[128];
} Tab;
struct Pane {
    HWND window, address, tabs, back, forward, up, go, add, close, refresh;
    HWND cut, paste, delete_file, new_folder, navigation_menu, command_button,mode_button;
    Tab *items[TAB_LIMIT];
    int count, selected, index, tab_drag_source, tab_drop_index;
    POINT tab_drag_down;
    BOOL tab_drag_armed, tab_dragging, tab_left_down, command_dropdown,server_mode;
};
typedef struct Splitter {
    BOOL vertical;
    int coordinate, range_start, range_end;
} Splitter;
static struct {
    HWND window, status, toolbar[MANAGER_TOOLBAR_COUNT], tooltip, hot_button;
    HFONT font, icon_font;
    HBRUSH background, panel, input;
    Pane panes[4];
    int active, layout, dpi, splits[12][3];
    int drag_layout, drag_split, drag_original;
    wchar_t settings[MAX_PATH], favorites[FAVORITE_LIMIT][LOCATION_SIZE];
    int favorite_count;
    int tooltips_added;
    BOOL loading, closing, navigation_tree, dirty, icon_size_dirty, test_mode, splitter_dragging, top_toolbar_hidden;
    int toolbar_left_inset, panes_top_offset;
    wchar_t workspace_label[48];
    int wheel_delta;
    int command_runs;
    wchar_t last_command[LOCATION_SIZE],last_command_directory[LOCATION_SIZE];
    FileCommandList commands,command_draft;
    HWND command_window,command_list,command_name_label,command_name,command_text_label,command_text,command_new,
         command_delete,command_save,command_default,command_close;
    int command_selected;
    ULONGLONG notice_until;
    /* UI-boundary callbacks let integration tests select a server without network access. */
    BOOL (*server_picker)(HWND owner,HWND anchor,SshLogin *login);
    BOOL (*server_connector)(HWND view,const SshLogin *login);
} fm;
static const wchar_t *layout_names_zh[]={L"四窗格",L"双栏",L"双行",L"单窗格",L"左一右二",L"左二右一",L"上一下二",L"上二下一",L"四列",L"四行",L"三列",L"三行"};
static const wchar_t *layout_names_en[]={L"Four panes",L"Two columns",L"Two rows",L"Single pane",L"One left, two right",L"Two left, one right",L"One top, two bottom",L"Two top, one bottom",L"Four columns",L"Four rows",L"Three columns",L"Three rows"};
static const wchar_t *layout_name(int index){return nova_english?layout_names_en[index]:layout_names_zh[index];}
static int scale(int n){return MulDiv(n,fm.dpi?fm.dpi:96,96);}
static Tab *current(Pane *p){return p->count?p->items[p->selected]:NULL;}
static void arrange(void);
static void pane_layout(Pane *p);
static void save_session(void);
static BOOL flush_session(void);
static BOOL ensure_browser(Tab *t);
static void select_tab(Pane *p,int index);
static void cancel_tab_drag(Pane *p);
static void popup_commands(Pane *p,HWND anchor);
static void open_command_manager(void);
static void update_pane_mode(Pane *p);
static void update_nav_buttons(Pane *p){
    if(!p)return;
    Tab *t=current(p);
    if(p->back)EnableWindow(p->back,t&&t->history_pos>0);
    if(p->forward)EnableWindow(p->forward,t&&t->history_pos+1<t->history_count);
}
static void status_text(const wchar_t *s){SetWindowTextW(fm.status,s);fm.notice_until=GetTickCount64()+6000;}
static void failure(const wchar_t *action,HRESULT hr){
    wchar_t text[320];swprintf(text,320,nova_text(L"%ls（0x%08lX）。请检查路径、设备连接或访问权限。",L"%ls (0x%08lX). Check the path, device connection, and access permissions."),action,(unsigned long)hr);status_text(text);
}
static void activate(Pane *p){
    if(fm.active!=p->index){int old=fm.active;fm.active=p->index;InvalidateRect(fm.panes[old].window,NULL,FALSE);InvalidateRect(fm.panes[old].tabs,NULL,FALSE);InvalidateRect(p->window,NULL,FALSE);InvalidateRect(p->tabs,NULL,FALSE);}
}
static void focus_view(Tab *t){
    if(t&&t->remote){ssh_view_focus(t->host);return;}
    IShellView *view=NULL;
    if(t&&t->browser&&SUCCEEDED(IExplorerBrowser_GetCurrentView(t->browser,&IID_IShellView,(void**)&view))){
        IShellView_UIActivate(view,SVUIA_ACTIVATE_FOCUS);IShellView_Release(view);
    }
}
static void navigation_end(Tab *t,BOOL ok,DWORD code){
    if(t->navigation_log.id){NovaLogSpan span=t->navigation_log;t->navigation_log.id=0;nova_log_end(span,ok,code);}
}
static void log_tab(Tab *t,const char *event,LONG operation){
    int pane=-1,tab=-1;
    for(int i=0;t&&i<4;i++)if(t->pane==&fm.panes[i]){pane=i;for(int j=0;j<t->pane->count;j++)if(t->pane->items[j]==t){tab=j;break;}break;}
    nova_log_write(NOVA_LOG_INFO,"files",event,L"op=%ld pane=%d tab=%d remote=%d",operation,pane,tab,t&&t->remote);
}
static HRESULT navigate(Tab *t,const wchar_t *location){
    if(t&&t->remote)return ensure_browser(t)&&ssh_view_navigate(t->host,location)?S_OK:E_FAIL;
    if(!t||!t->browser)return E_FAIL;
    navigation_end(t,FALSE,ERROR_CANCELLED);t->navigation_log=nova_log_begin("files","navigate",0);
    log_tab(t,"navigation_requested",t->navigation_log.id);
    PIDLIST_ABSOLUTE id=NULL;
    HRESULT hr=SHParseDisplayName(location,NULL,&id,0,NULL);
    if(SUCCEEDED(hr)){hr=IExplorerBrowser_BrowseToIDList(t->browser,id,SBSP_ABSOLUTE);CoTaskMemFree(id);}
    if(FAILED(hr)){navigation_end(t,FALSE,(DWORD)hr);failure(nova_text(L"无法打开目录",L"Unable to open the folder"),hr);}
    return hr;
}
static BOOL filesystem_directory(const wchar_t *location,wchar_t *directory){
    wchar_t expanded[LOCATION_SIZE];DWORD n=ExpandEnvironmentStringsW(location,expanded,LOCATION_SIZE);
    if(!n||n>LOCATION_SIZE)lstrcpynW(expanded,location,LOCATION_SIZE);
    DWORD attributes=GetFileAttributesW(expanded);
    if(attributes!=INVALID_FILE_ATTRIBUTES&&(attributes&FILE_ATTRIBUTE_DIRECTORY)){lstrcpynW(directory,expanded,LOCATION_SIZE);return TRUE;}
    PIDLIST_ABSOLUTE id=NULL;BOOL ok=FALSE;
    if(SUCCEEDED(SHParseDisplayName(expanded,NULL,&id,0,NULL))){
        if(SHGetPathFromIDListW(id,directory)){attributes=GetFileAttributesW(directory);ok=attributes!=INVALID_FILE_ATTRIBUTES&&(attributes&FILE_ATTRIBUTE_DIRECTORY);}
        CoTaskMemFree(id);
    }
    return ok;
}
static void command_directory(Tab *t,wchar_t *directory){
    if(t&&filesystem_directory(t->location,directory))return;
    DWORD n=GetEnvironmentVariableW(L"USERPROFILE",directory,LOCATION_SIZE);
    if(!n||n>=LOCATION_SIZE)GetCurrentDirectoryW(LOCATION_SIZE,directory);
}
static BOOL relative_directory(Tab *t,const wchar_t *input,wchar_t *resolved){
    wchar_t expanded[LOCATION_SIZE],base[LOCATION_SIZE];DWORD n=ExpandEnvironmentStringsW(input,expanded,LOCATION_SIZE);
    if(!n||n>LOCATION_SIZE)lstrcpynW(expanded,input,LOCATION_SIZE);
    if(filesystem_directory(expanded,resolved))return TRUE;
    if(!PathIsRelativeW(expanded)||!t||!filesystem_directory(t->location,base))return FALSE;
    size_t base_length=wcslen(base),input_length=wcslen(expanded);
    if(base_length+input_length+2>=LOCATION_SIZE)return FALSE;
    swprintf(resolved,LOCATION_SIZE,L"%ls%ls%ls",base,base_length&&base[base_length-1]==L'\\'?L"":L"\\",expanded);
    DWORD attributes=GetFileAttributesW(resolved);return attributes!=INVALID_FILE_ATTRIBUTES&&(attributes&FILE_ATTRIBUTE_DIRECTORY);
}
static BOOL location_syntax(const wchar_t *value){
    return !PathIsRelativeW(value)||!wcsncmp(value,L"shell:",6)||!wcsncmp(value,L"::{",3)||value[0]==L'\\'||wcschr(value,L'\\')||wcschr(value,L'/');
}
static BOOL run_command_impl(Tab *t,const wchar_t *command){
    if(t&&t->remote)return ensure_browser(t)&&ssh_view_run(t->host,command);
    wchar_t directory[LOCATION_SIZE],parameters[LOCATION_SIZE+32];command_directory(t,directory);
    if(wcslen(command)+16>=sizeof(parameters)/sizeof(parameters[0])){status_text(nova_text(L"命令过长，请缩短后重试。",L"The command is too long. Shorten it and try again."));return FALSE;}
    if(fm.test_mode){fm.command_runs++;lstrcpynW(fm.last_command,command,LOCATION_SIZE);lstrcpynW(fm.last_command_directory,directory,LOCATION_SIZE);return TRUE;}
    swprintf(parameters,sizeof(parameters)/sizeof(parameters[0]),L"/D /S /K \"%ls\"",command);
    SHELLEXECUTEINFOW execute={0};execute.cbSize=sizeof(execute);execute.fMask=SEE_MASK_FLAG_NO_UI;execute.hwnd=fm.window;execute.lpVerb=L"open";execute.lpFile=L"cmd.exe";execute.lpParameters=parameters;execute.lpDirectory=directory;execute.nShow=SW_SHOWNORMAL;
    if(!ShellExecuteExW(&execute)){wchar_t message[320];swprintf(message,320,nova_text(L"无法在当前目录启动命令（Windows 错误 %lu）。",L"Unable to start the command in this folder (Windows error %lu)."),GetLastError());status_text(message);return FALSE;}
    wchar_t message[320];swprintf(message,320,nova_text(L"已在 %ls 中启动命令窗口。",L"Command window started in %ls."),directory);status_text(message);return TRUE;
}
static BOOL run_command(Tab *t,const wchar_t *command){
    NovaLogSpan span=nova_log_begin("files","command_dispatch",0);log_tab(t,"command_target",span.id);BOOL ok=run_command_impl(t,command);
    nova_log_write(ok?NOVA_LOG_INFO:NOVA_LOG_WARN,"files","command_accepted",L"op=%ld accepted=%d remote=%d completion_unknown=%d",span.id,ok,t&&t->remote,ok);
    return nova_log_end(span,ok,ok?0:GetLastError());
}
static BOOL set_default_command(int index){
    if(index<0||index>=fm.commands.count)return FALSE;
    int previous=fm.commands.default_index;fm.commands.default_index=index;
    if(!store_save_file_commands(&fm.commands)){fm.commands.default_index=previous;status_text(store_error());return FALSE;}
    wchar_t message[192];swprintf(message,192,nova_text(L"默认命令已设为“%ls”。",L"Default command set to \"%ls\"."),fm.commands.items[index].name);status_text(message);
    for(int i=0;i<4;i++)if(fm.panes[i].command_button)InvalidateRect(fm.panes[i].command_button,NULL,TRUE);
    return TRUE;
}
static void popup_commands(Pane *p,HWND anchor){
    if(p&&current(p)&&current(p)->remote){ssh_view_action(current(p)->host,SSH_COMMAND);return;}
    if(!p||!fm.commands.count)return;
    HMENU menu=CreatePopupMenu(),defaults=CreatePopupMenu();if(!menu||!defaults){if(menu)DestroyMenu(menu);if(defaults)DestroyMenu(defaults);return;}
    for(int i=0;i<fm.commands.count;i++){
        UINT state=MF_STRING|(i==fm.commands.default_index?MF_CHECKED:0);
        AppendMenuW(menu,state,COMMAND_MENU_RUN+i,fm.commands.items[i].name);
        AppendMenuW(defaults,MF_STRING|(i==fm.commands.default_index?MF_CHECKED:0),COMMAND_MENU_DEFAULT+i,fm.commands.items[i].name);
    }
    AppendMenuW(menu,MF_SEPARATOR,0,NULL);
    AppendMenuW(menu,MF_POPUP,(UINT_PTR)defaults,nova_text(L"设为默认命令",L"Set default command"));
    AppendMenuW(menu,MF_SEPARATOR,0,NULL);
    AppendMenuW(menu,MF_STRING,COMMAND_MENU_MANAGE,nova_text(L"管理命令…",L"Manage commands…"));
    RECT r;GetWindowRect(anchor,&r);UINT id=TrackPopupMenu(menu,TPM_RETURNCMD|TPM_RIGHTBUTTON,r.left,r.bottom,0,p->window,NULL);DestroyMenu(menu);
    if(id>=COMMAND_MENU_RUN&&id<(UINT)(COMMAND_MENU_RUN+fm.commands.count))run_command(current(p),fm.commands.items[id-COMMAND_MENU_RUN].command);
    else if(id>=COMMAND_MENU_DEFAULT&&id<(UINT)(COMMAND_MENU_DEFAULT+fm.commands.count))set_default_command((int)id-COMMAND_MENU_DEFAULT);
    else if(id==COMMAND_MENU_MANAGE)open_command_manager();
}
static void open_address(Pane *p){
    Tab *t=current(p);if(!t)return;
    wchar_t input[LOCATION_SIZE],expanded[LOCATION_SIZE],resolved[LOCATION_SIZE];GetWindowTextW(p->address,input,LOCATION_SIZE);
    wchar_t *value=input;while(*value==L' '||*value==L'\t')value++;size_t length=wcslen(value);while(length&&(value[length-1]==L' '||value[length-1]==L'\t'))value[--length]=0;
    if(!*value){SetWindowTextW(p->address,t->location);return;}
    if(t->remote){
        if(*value==L'>'){value++;while(*value==L' '||*value==L'\t')value++;run_command(t,value);SetWindowTextW(p->address,t->location);return;}
        if(!wcsncmp(value,L"nova-ssh:",9)||value[0]==L'/'){navigate(t,value);return;}
        const wchar_t *space=wcspbrk(value,L" \t"),*slash=wcschr(value,L'/');
        if(!space||(slash&&slash<space)||ssh_view_has_directory(t->host,value)){wchar_t location[LOCATION_SIZE],path[LOCATION_SIZE];int64_t id;const wchar_t *base;
            if(ssh_view_location(t->host,location,LOCATION_SIZE)&&ssh_location_parse(location,&id,&base)&&wcslen(base)+wcslen(value)+2<LOCATION_SIZE){swprintf(path,LOCATION_SIZE,L"%ls/%ls",base,value);navigate(t,path);}return;}
        run_command(t,value);SetWindowTextW(p->address,t->location);return;
    }
    BOOL forced=*value==L'>';if(forced){value++;while(*value==L' '||*value==L'\t')value++;}
    DWORD n=ExpandEnvironmentStringsW(value,expanded,LOCATION_SIZE);if(!n||n>LOCATION_SIZE)lstrcpynW(expanded,value,LOCATION_SIZE);
    if(!forced&&relative_directory(t,value,resolved)){if(SUCCEEDED(navigate(t,resolved)))focus_view(t);return;}
    if(!forced&&location_syntax(expanded)){if(SUCCEEDED(navigate(t,expanded)))focus_view(t);return;}
    if(!*value){status_text(nova_text(L"请在 > 后输入命令。",L"Enter a command after >."));SetWindowTextW(p->address,t->location);return;}
    run_command(t,value);SetWindowTextW(p->address,t->location);
}
static HRESULT STDMETHODCALLTYPE event_query(IExplorerBrowserEvents *self,REFIID iid,void **out){
    if(!out)return E_POINTER;
    *out=NULL;
    if(IsEqualIID(iid,&IID_IUnknown)||IsEqualIID(iid,&IID_IExplorerBrowserEvents)){*out=self;IExplorerBrowserEvents_AddRef(self);return S_OK;}
    return E_NOINTERFACE;
}
static ULONG STDMETHODCALLTYPE event_add(IExplorerBrowserEvents *self){return (ULONG)InterlockedIncrement(&((Tab*)self)->references);}
static ULONG STDMETHODCALLTYPE event_release(IExplorerBrowserEvents *self){
    Tab *t=(Tab*)self;LONG n=InterlockedDecrement(&t->references);if(!n)free(t);return (ULONG)n;
}
static HRESULT STDMETHODCALLTYPE event_pending(IExplorerBrowserEvents *self,PCIDLIST_ABSOLUTE id){
    (void)id;Tab *t=(Tab*)self;t->pending=TRUE;
    if(!t->navigation_log.id)t->navigation_log=nova_log_begin("files","navigate",0);
    nova_log_write(NOVA_LOG_INFO,"files","navigation_pending",L"op=%ld",t->navigation_log.id);return S_OK;
}
static BOOL CALLBACK apply_dark_explorer_child(HWND child,LPARAM data){
    (void)data;
    HMODULE uxtheme=GetModuleHandleW(L"uxtheme.dll");
    if(uxtheme){
        typedef BOOL (WINAPI *AllowDarkModeForWindowFn)(HWND,BOOL);
        AllowDarkModeForWindowFn allow_dark=(AllowDarkModeForWindowFn)(void*)GetProcAddress(uxtheme,MAKEINTRESOURCEA(133));
        if(allow_dark)allow_dark(child,!nova_light_theme);
    }
    wchar_t cls[64]=L"";GetClassNameW(child,cls,64);
    /* Never override ExplorerBrowserControl, SHELLDLL_DefView, DirectUIHWND, or SysHeader32:
       doing so strips native ItemsView selection highlights in both Dark and Light modes. */
    if(!lstrcmpiW(cls,L"ScrollBar")||!lstrcmpiW(cls,WC_TREEVIEWW)||!lstrcmpiW(cls,WC_LISTVIEWW)||!lstrcmpiW(cls,UPDOWN_CLASSW)){
        SetWindowTheme(child,nova_light_theme?L"Explorer":L"DarkMode_Explorer",NULL);
    }
    if(!lstrcmpiW(cls,WC_LISTVIEWW)){
        ListView_SetBkColor(child,nova_theme_bg());
        ListView_SetTextBkColor(child,nova_theme_bg());
        ListView_SetTextColor(child,nova_theme_text());
    }
    SendMessageW(child,WM_THEMECHANGED,0,0);
    return TRUE;
}
static void apply_dark_explorer(HWND host,IShellView *view){
    if(host){apply_dark_explorer_child(host,0);EnumChildWindows(host,apply_dark_explorer_child,0);}
    if(view){
        HWND view_hwnd=NULL;
        if(SUCCEEDED(IShellView_GetWindow(view,&view_hwnd))&&view_hwnd){
            apply_dark_explorer_child(view_hwnd,0);
            EnumChildWindows(view_hwnd,apply_dark_explorer_child,0);
        }
    }
}
static HRESULT STDMETHODCALLTYPE event_created(IExplorerBrowserEvents *self,IShellView *view){
    Tab *t=(Tab*)self;IFolderView2 *folder=NULL;
    if(SUCCEEDED(IShellView_QueryInterface(view,&IID_IFolderView2,(void**)&folder))){IFolderView2_SetViewModeAndIconSize(folder,t->view_mode,t->icon_size);IFolderView2_Release(folder);}
    apply_dark_explorer(t->host,view);
    /* Shell creates views asynchronously. Resize after its callback unwinds. */
    if(!fm.closing)PostMessageW(t->pane->window,PANE_LAYOUT_MESSAGE,0,0);
    return S_OK;
}
static int compare_location(const wchar_t *a,const wchar_t *b){return !wcsncmp(a,L"nova-ssh:",9)||!wcsncmp(b,L"nova-ssh:",9)?lstrcmpW(a,b):lstrcmpiW(a,b);}
static void record_history(Tab *t){
    if(t->travel_target>=0&&t->travel_target<t->history_count&&!compare_location(t->location,t->history[t->travel_target]))t->history_pos=t->travel_target;
    else if(!t->history_count||compare_location(t->location,t->history[t->history_pos])){
        wchar_t *path=_wcsdup(t->location);if(!path){t->travel_target=-1;return;}
        while(t->history_count>t->history_pos+1)free(t->history[--t->history_count]);
        if(t->history_count==HISTORY_LIMIT){free(t->history[0]);memmove(t->history,t->history+1,(HISTORY_LIMIT-1)*sizeof(t->history[0]));--t->history_count;}
        t->history[t->history_count++]=path;t->history_pos=t->history_count-1;
    }
    t->travel_target=-1;
}
static HRESULT STDMETHODCALLTYPE event_complete(IExplorerBrowserEvents *self,PCIDLIST_ABSOLUTE id){
    Tab *t=(Tab*)self;PWSTR value=NULL;t->pending=FALSE;navigation_end(t,TRUE,0);
    if(SUCCEEDED(SHGetNameFromIDList(id,SIGDN_DESKTOPABSOLUTEPARSING,&value))){lstrcpynW(t->location,value,LOCATION_SIZE);CoTaskMemFree(value);}
    if(SUCCEEDED(SHGetNameFromIDList(id,SIGDN_NORMALDISPLAY,&value))){lstrcpynW(t->title,value,128);CoTaskMemFree(value);}
    record_history(t);
    Pane *p=t->pane;
    for(int i=0;i<p->count;i++)if(p->items[i]==t){TCITEMW item={0};item.mask=TCIF_TEXT;item.pszText=t->title;TabCtrl_SetItem(p->tabs,i,&item);}
    if(current(p)==t){SetWindowTextW(p->address,t->location);update_nav_buttons(p);}
    if(!fm.closing)PostMessageW(p->window,PANE_LAYOUT_MESSAGE,0,0);
    if(!fm.loading&&!fm.closing)PostMessageW(fm.window,WM_APP+41,0,0);
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE event_failed(IExplorerBrowserEvents *self,PCIDLIST_ABSOLUTE id){
    (void)id;Tab *t=(Tab*)self;t->pending=FALSE;t->travel_target=-1;navigation_end(t,FALSE,(DWORD)E_FAIL);
    failure(nova_text(L"目录加载失败；原目录保留，可在地址栏输入其他路径",L"Folder loading failed; the previous folder remains open. Enter another path in the address bar"),E_FAIL);return S_OK;
}
static IExplorerBrowserEventsVtbl event_vtable={event_query,event_add,event_release,event_pending,event_created,event_complete,event_failed};
static void suspend_tab(Tab *t){
    if(!t||!t->browser)return;
    navigation_end(t,FALSE,ERROR_CANCELLED);nova_log_write(NOVA_LOG_INFO,"files","view_suspended",L"remote=%d",t->remote);
    IFolderView2 *view=NULL;
    if(SUCCEEDED(IExplorerBrowser_GetCurrentView(t->browser,&IID_IFolderView2,(void**)&view))){
        IFolderView2_GetViewModeAndIconSize(view,&t->view_mode,&t->icon_size);IFolderView2_Release(view);
    }
    if(t->advised)IExplorerBrowser_Unadvise(t->browser,t->cookie);
    t->advised=FALSE;IExplorerBrowser_Destroy(t->browser);IExplorerBrowser_Release(t->browser);t->browser=NULL;
    if(t->host)DestroyWindow(t->host);
    t->host=NULL;t->pending=FALSE;
}
static void release_tab(Tab *t){
    if(!t)return;
    if(t->remote&&t->host){DestroyWindow(t->host);t->host=NULL;}
    suspend_tab(t);
    for(int i=0;i<t->history_count;i++)free(t->history[i]);
    IExplorerBrowserEvents_Release(&t->events);
}
static BOOL ensure_browser_impl(Tab *t){
    if(!t)return FALSE;
    if(t->remote){if(!t->host){t->host=ssh_view_create(t->pane->window,fm.font,t->location);if(t->host){ssh_view_title(t->host,t->title,128);for(int i=0;i<t->pane->count;i++)if(t->pane->items[i]==t){TCITEMW item={0};item.mask=TCIF_TEXT;item.pszText=t->title;TabCtrl_SetItem(t->pane->tabs,i,&item);}}else status_text(nova_text(L"无法创建远程文件视图；请检查服务器配置和路径。",L"Unable to create the remote file view; check the server profile and path."));}return t->host!=NULL;}
    if(t->browser)return TRUE;
    RECT bounds;GetClientRect(t->pane->window,&bounds);
    int width=bounds.right-2*scale(4),height=bounds.bottom-scale(107);
    if(width<1)width=1;
    if(height<1)height=1;
    t->host=CreateWindowExW(WS_EX_CONTROLPARENT,L"STATIC",nova_text(L"文件视图",L"File view"),WS_CHILD|WS_CLIPCHILDREN,scale(4),scale(103),width,height,t->pane->window,NULL,GetModuleHandleW(NULL),NULL);
    if(t->host)apply_dark_explorer(t->host,NULL);
    HRESULT hr=t->host?CoCreateInstance(&CLSID_ExplorerBrowser,NULL,CLSCTX_INPROC_SERVER,&IID_IExplorerBrowser,(void**)&t->browser):E_OUTOFMEMORY;
    if(SUCCEEDED(hr)){
        RECT r;GetClientRect(t->host,&r);FOLDERSETTINGS fs={t->view_mode,FWF_AUTOARRANGE|FWF_SHOWSELALWAYS};
        IExplorerBrowser_SetOptions(t->browser,EBO_NOBORDER|(fm.navigation_tree?EBO_SHOWFRAMES:0));
        hr=IExplorerBrowser_Initialize(t->browser,t->host,&r,&fs);
    }
    if(SUCCEEDED(hr)){hr=IExplorerBrowser_Advise(t->browser,&t->events,&t->cookie);t->advised=SUCCEEDED(hr);apply_dark_explorer(t->host,NULL);}
    if(FAILED(hr)){failure(nova_text(L"无法创建 Windows 文件视图",L"Unable to create the Windows file view"),hr);suspend_tab(t);if(t->host){DestroyWindow(t->host);t->host=NULL;}return FALSE;}
    /* Do not replace unavailable removable/network paths with a different persisted folder. */
    navigate(t,t->location);return TRUE;
}
static FOLDERVIEWMODE mode_for_icon_size(FOLDERVIEWMODE current_mode,int size){
    if(size<=16)return FVM_DETAILS;
    if(size<=24)return (current_mode==FVM_DETAILS||current_mode==FVM_LIST)?FVM_SMALLICON:current_mode;
    if(current_mode==FVM_DETAILS||current_mode==FVM_LIST||current_mode==FVM_SMALLICON)return FVM_ICON;
    return current_mode;
}
static void apply_tab_icon_size(Tab *t,int size){
    if(!t||t->remote)return;
    t->icon_size=size;
    t->view_mode=mode_for_icon_size(t->view_mode,size);
    IFolderView2 *v=NULL;
    if(t->browser&&SUCCEEDED(IExplorerBrowser_GetCurrentView(t->browser,&IID_IFolderView2,(void**)&v))){
        IFolderView2_SetViewModeAndIconSize(v,t->view_mode,t->icon_size);
        IFolderView2_Release(v);
    }
}
static BOOL add_tab(Pane *p,const wchar_t *location){
    if(p->count==TAB_LIMIT){status_text(nova_text(L"每个窗格最多 12 个标签，请先关闭不需要的标签。",L"Each pane supports up to 12 tabs. Close an unused tab first."));return FALSE;}
    Tab *t=calloc(1,sizeof(*t));if(!t)return FALSE;
    int icon_size=nova_files_icon_size_value();
    t->events.lpVtbl=&event_vtable;t->references=1;t->pane=p;t->travel_target=-1;t->view_mode=mode_for_icon_size(FVM_DETAILS,icon_size);t->icon_size=icon_size;
    lstrcpynW(t->location,location,LOCATION_SIZE);
    t->remote=!wcsncmp(location,L"nova-ssh:",9);
    const wchar_t *base=wcsrchr(location,t->remote?L'/':L'\\');lstrcpynW(t->title,base&&base[1]?base+1:location,128);
    if(t->remote){wchar_t title[128];swprintf(title,128,L"SSH · %.110ls",t->title);lstrcpyW(t->title,title);}
    int n=p->count++;p->items[n]=t;
    TCITEMW item={0};item.mask=TCIF_TEXT;item.pszText=t->title;TabCtrl_InsertItem(p->tabs,n,&item);
    select_tab(p,n);return TRUE;
}
static void select_tab(Pane *p,int index){
    if(index<0||index>=p->count)return;
    p->selected=index;TabCtrl_SetCurSel(p->tabs,index);
    for(int i=0;i<p->count;i++)ShowWindow(p->items[i]->host,i==index?SW_SHOW:SW_HIDE);
    SetWindowTextW(p->address,current(p)->location);EnableWindow(p->close,p->count>1);EnableWindow(p->add,p->count<TAB_LIMIT);update_nav_buttons(p);InvalidateRect(p->tabs,NULL,FALSE);
    SetWindowTextW(p->command_button,current(p)->remote?nova_text(L"打开远程终端",L"Open remote terminal"):nova_text(L"执行默认命令或选择命令",L"Run default or choose a command"));
    arrange();
}
static void close_tab(Pane *p){
    cancel_tab_drag(p);
    if(p->count<=1)return;
    int index=p->selected;Tab *t=p->items[index];
    for(int i=index;i<p->count-1;i++)p->items[i]=p->items[i+1];
    --p->count;TabCtrl_DeleteItem(p->tabs,index);release_tab(t);
    select_tab(p,index<p->count?index:p->count-1);save_session();focus_view(current(p));
}
static void shell_verb(Tab *t,const char *verb,BOOL background){
    NovaLogSpan span=nova_log_begin("files","shell_dispatch",0);
    log_tab(t,"shell_target",span.id);
    nova_log_write(NOVA_LOG_INFO,"files","shell_requested",L"op=%ld verb=%hs background=%d",span.id,verb,background);
    IShellView *view=NULL;IContextMenu *menu=NULL;
    HRESULT hr=t&&t->browser?IExplorerBrowser_GetCurrentView(t->browser,&IID_IShellView,(void**)&view):E_FAIL;
    if(FAILED(hr)){nova_log_end(span,FALSE,(DWORD)hr);return;}
    hr=IShellView_GetItemObject(view,background?SVGIO_BACKGROUND:SVGIO_SELECTION,&IID_IContextMenu,(void**)&menu);
    if(SUCCEEDED(hr)){
        HMENU popup=CreatePopupMenu();IContextMenu_QueryContextMenu(menu,popup,0,1,0x7fff,CMF_NORMAL|CMF_CANRENAME);
        CMINVOKECOMMANDINFO info={0};info.cbSize=sizeof(info);info.hwnd=fm.window;info.lpVerb=verb;info.nShow=SW_SHOWNORMAL;
        hr=IContextMenu_InvokeCommand(menu,&info);DestroyMenu(popup);IContextMenu_Release(menu);
    }
    IShellView_Release(view);
    nova_log_write(SUCCEEDED(hr)?NOVA_LOG_INFO:NOVA_LOG_WARN,"files","shell_accepted",L"op=%ld accepted=%d hresult=%lu completion_unknown=%d",span.id,SUCCEEDED(hr),(DWORD)hr,SUCCEEDED(hr));nova_log_end(span,SUCCEEDED(hr),(DWORD)hr);
    if(FAILED(hr))failure(nova_text(L"操作未完成，请选择文件或使用文件视图的右键菜单",L"The operation did not complete. Select a file or use the file view context menu"),hr);
}
static void refresh(Tab *t){
    if(t&&t->remote){ssh_view_action(t->host,SSH_REFRESH);return;}
    if(t)pane_layout(t->pane);
    IShellView *view=NULL;if(t&&t->browser&&SUCCEEDED(IExplorerBrowser_GetCurrentView(t->browser,&IID_IShellView,(void**)&view))){IShellView_Refresh(view);IShellView_Release(view);}
}
static void popup_favorites(void){
    Tab *t=current(&fm.panes[fm.active]);
    BOOL is_fav=FALSE;
    if(t)for(int i=0;i<fm.favorite_count;i++)if(!compare_location(t->location,fm.favorites[i])){is_fav=TRUE;break;}
    HMENU m=CreatePopupMenu();
    AppendMenuW(m,MF_STRING|(!t||is_fav||fm.favorite_count>=FAVORITE_LIMIT?MF_GRAYED:0),1,nova_text(L"收藏当前目录",L"Add current folder to favorites"));
    AppendMenuW(m,MF_STRING|(!t||!is_fav?MF_GRAYED:0),2,nova_text(L"移除当前目录收藏",L"Remove current folder from favorites"));
    AppendMenuW(m,MF_SEPARATOR,0,NULL);
    AppendMenuW(m,MF_STRING,3,nova_text(L"此电脑",L"This PC"));AppendMenuW(m,MF_STRING,4,nova_text(L"桌面",L"Desktop"));AppendMenuW(m,MF_STRING,5,nova_text(L"下载",L"Downloads"));AppendMenuW(m,MF_STRING,6,nova_text(L"用户文件夹",L"User folder"));
    AppendMenuW(m,MF_SEPARATOR,0,NULL);
    if(!fm.favorite_count)AppendMenuW(m,MF_STRING|MF_GRAYED,0,nova_text(L"暂无自定义收藏",L"No custom favorites yet"));
    for(int i=0;i<fm.favorite_count;i++)AppendMenuW(m,MF_STRING,100+i,fm.favorites[i]);
    RECT r;GetWindowRect(fm.toolbar[1],&r);UINT id=TrackPopupMenu(m,TPM_RETURNCMD|TPM_RIGHTBUTTON,r.left,r.bottom,0,fm.window,NULL);DestroyMenu(m);
    if(!t)return;
    if(id==1){
        for(int i=0;i<fm.favorite_count;i++)if(!compare_location(t->location,fm.favorites[i])){status_text(nova_text(L"此目录已在收藏中。",L"This folder is already a favorite."));return;}
        if(fm.favorite_count==FAVORITE_LIMIT){status_text(nova_text(L"收藏已满（32 项），请先移除不需要的收藏。",L"Favorites are full (32 items). Remove an unused favorite first."));return;}
        lstrcpynW(fm.favorites[fm.favorite_count++],t->location,LOCATION_SIZE);save_session();status_text(nova_text(L"已收藏当前目录。",L"Current folder added to favorites."));
    }else if(id==2){
        for(int i=0;i<fm.favorite_count;i++)if(!compare_location(t->location,fm.favorites[i])){
            for(int j=i;j<fm.favorite_count-1;j++)memcpy(fm.favorites[j],fm.favorites[j+1],sizeof(fm.favorites[j]));
            --fm.favorite_count;save_session();status_text(nova_text(L"已移除目录收藏。",L"Folder removed from favorites."));break;
        }
    }else if(id>=3&&id<=6){const wchar_t *places[]={HOME,L"shell:Desktop",L"shell:Downloads",L"shell:Profile"};if(t->remote)add_tab(t->pane,places[id-3]);else navigate(t,places[id-3]);}
    else if(id>=100&&id<(UINT)(100+fm.favorite_count)){const wchar_t *target=fm.favorites[id-100];int64_t a=0,b=0;ssh_location_parse(t->location,&a,NULL);ssh_location_parse(target,&b,NULL);if(a!=b)add_tab(t->pane,target);else navigate(t,target);}
}
static void view_menu_apply(int id){
    Tab *t=current(&fm.panes[fm.active]);
    IFolderView2 *v=NULL;
    if(id>=1&&id<=6&&t&&t->browser&&SUCCEEDED(IExplorerBrowser_GetCurrentView(t->browser,&IID_IFolderView2,(void**)&v))){
        FOLDERVIEWMODE modes[]={FVM_DETAILS,FVM_LIST,FVM_SMALLICON,FVM_ICON,FVM_CONTENT,FVM_TILE};
        int size=id==4?max(48,nova_files_icon_size_value()):(id==5||id==6)?max(32,min(64,nova_files_icon_size_value())):id==3?24:16;
        t->view_mode=modes[id-1];t->icon_size=size;
        IFolderView2_SetViewModeAndIconSize(v,t->view_mode,t->icon_size);IFolderView2_Release(v);
    }
    if(id==20){fm.navigation_tree=!fm.navigation_tree;
        for(int i=0;i<4;i++)for(int j=0;j<fm.panes[i].count;j++)if(fm.panes[i].items[j]->browser)IExplorerBrowser_SetOptions(fm.panes[i].items[j]->browser,EBO_NOBORDER|(fm.navigation_tree?EBO_SHOWFRAMES:0));
        arrange();save_session();
    }
}
static void view_menu(void){
    Tab *t=current(&fm.panes[fm.active]);
    HMENU m=CreatePopupMenu();const wchar_t *labels_zh[]={L"详细信息",L"列表",L"小图标",L"大图标 / 缩略图",L"内容",L"平铺"};
    const wchar_t *labels_en[]={L"Details",L"List",L"Small icons",L"Large icons / thumbnails",L"Content",L"Tiles"};const wchar_t **labels=nova_english?labels_en:labels_zh;
    FOLDERVIEWMODE modes[]={FVM_DETAILS,FVM_LIST,FVM_SMALLICON,FVM_ICON,FVM_CONTENT,FVM_TILE};
    for(int i=0;i<6;i++)AppendMenuW(m,MF_STRING|(t&&!t->remote&&t->view_mode==modes[i]?MF_CHECKED:0),i+1,labels[i]);
    AppendMenuW(m,MF_SEPARATOR,0,NULL);
    AppendMenuW(m,MF_STRING|(fm.navigation_tree?MF_CHECKED:0),20,nova_text(L"显示导航栏 / 目录树",L"Show navigation pane / folder tree"));
    RECT r;GetWindowRect(fm.toolbar[2],&r);UINT id=TrackPopupMenu(m,TPM_RETURNCMD,r.left,r.bottom,0,fm.window,NULL);DestroyMenu(m);
    if(id)view_menu_apply((int)id);
}
static void update_tip(HWND control,const wchar_t *text){
    TOOLINFOW info={0};info.cbSize=TTTOOLINFOW_V2_SIZE;info.uFlags=TTF_IDISHWND;info.hwnd=GetParent(control);info.uId=(UINT_PTR)control;info.lpszText=(LPWSTR)text;
    SendMessageW(fm.tooltip,TTM_UPDATETIPTEXTW,0,(LPARAM)&info);
}
static void update_pane_mode(Pane *p){
    SetWindowTextW(p->mode_button,p->server_mode?nova_text(L"服务器",L"Servers"):nova_text(L"本地",L"Local"));
    SetWindowTextW(p->add,p->server_mode?nova_text(L"选择服务器并新建标签",L"Choose server for new tab"):nova_text(L"新建本地标签",L"New local tab"));
    update_tip(p->mode_button,p->server_mode?nova_text(L"服务器模式：新标签选择服务器；点击可切换模式",L"Server mode: new tabs choose a server; click to switch mode"):nova_text(L"本地模式：新标签打开本地目录；点击可切换模式",L"Local mode: new tabs open local folders; click to switch mode"));
    update_tip(p->add,p->server_mode?nova_text(L"选择服务器并新建标签 (Ctrl+T)",L"Choose server for new tab (Ctrl+T)"):nova_text(L"新建本地目录标签 (Ctrl+T)",L"New local folder tab (Ctrl+T)"));
    InvalidateRect(p->mode_button,NULL,TRUE);
}
static void set_pane_server_mode(Pane *p,BOOL server){
    if(p->server_mode==(server!=FALSE))return;
    cancel_tab_drag(p);p->server_mode=server!=FALSE;update_pane_mode(p);save_session();
    status_text(p->server_mode?nova_text(L"此窗格已切换为服务器模式；新标签选择服务器，已有标签保留。",L"This pane is in server mode. New tabs choose a server; existing tabs are retained."):nova_text(L"此窗格已切换为本地模式；新标签打开本地目录，已有标签保留。",L"This pane is in local mode. New tabs open local folders; existing tabs are retained."));
}
static void new_server_tab(Pane *p,BOOL quick){
    if(p->count>=TAB_LIMIT){status_text(nova_text(L"每个窗格最多 12 个标签，请先关闭一个标签。",L"Each pane supports at most 12 tabs. Close a tab first."));return;}
    SshLogin *login=calloc(1,sizeof(*login));if(!login)return;
    BOOL chosen=quick?(fm.server_picker?fm.server_picker:ssh_pick_server)(fm.window,p->add,login):ssh_choose_server(fm.window,0,login);
    if(chosen){wchar_t location[LOCATION_SIZE];
        if(ssh_location_format(location,LOCATION_SIZE,login->server.id,login->server.directory)){
            set_pane_server_mode(p,TRUE);
            if(add_tab(p,location)){Tab *t=current(p);if(ensure_browser(t))(fm.server_connector?fm.server_connector:ssh_view_connect)(t->host,login);save_session();}
        }else status_text(nova_text(L"服务器配置或远程目录无效，未新建标签。",L"The server profile or remote directory is invalid. No tab was created."));
    }
    SecureZeroMemory(login,sizeof(*login));free(login);
}
static int pane_mode_menu(Pane *p){
    HMENU menu=CreatePopupMenu();if(!menu)return 0;
    AppendMenuW(menu,MF_STRING|(!p->server_mode?MF_CHECKED:0),C_PANE_LOCAL,nova_text(L"本地模式",L"Local mode"));
    AppendMenuW(menu,MF_STRING|(p->server_mode?MF_CHECKED:0),C_PANE_SERVER,nova_text(L"服务器模式",L"Server mode"));
    AppendMenuW(menu,MF_SEPARATOR,0,NULL);AppendMenuW(menu,MF_STRING,C_NEWTAB,p->server_mode?nova_text(L"新建服务器标签…    Ctrl+T",L"New server tab…    Ctrl+T"):nova_text(L"新建本地标签    Ctrl+T",L"New local tab    Ctrl+T"));
    AppendMenuW(menu,MF_STRING|(p->count<=1?MF_GRAYED:0),C_CLOSETAB,nova_text(L"关闭当前标签    Ctrl+W",L"Close current tab    Ctrl+W"));
    RECT area;GetWindowRect(p->mode_button,&area);UINT id=TrackPopupMenu(menu,TPM_RETURNCMD|TPM_RIGHTBUTTON,area.left,area.bottom,0,p->window,NULL);DestroyMenu(menu);return (int)id;
}
static void new_local_tab(Pane *p){
    const wchar_t *location=START_FOLDER;
    for(int offset=0;offset<p->count;offset++){int index=(p->selected-offset+p->count)%p->count;Tab *t=p->items[index];if(!t->remote){location=t->location;break;}}
    wchar_t copy[LOCATION_SIZE];lstrcpynW(copy,location,LOCATION_SIZE);if(add_tab(p,copy))save_session();
}
static void command(Pane *p,int id){
    Tab *t=current(p);activate(p);
    if(id==C_PANE_MODE){int chosen=pane_mode_menu(p);if(chosen)command(p,chosen);return;}
    if(id==C_PANE_LOCAL||id==C_PANE_SERVER){set_pane_server_mode(p,id==C_PANE_SERVER);return;}
    if(id==C_SERVERS){new_server_tab(p,FALSE);return;}
    if(id==C_NEWTAB){if(p->server_mode)new_server_tab(p,TRUE);else new_local_tab(p);return;}
    if(!t)return;
    if(id==C_CLOSETAB){close_tab(p);return;}
    if(!ensure_browser(t))return;
    if(t->remote){
        int action=0;switch(id){case C_COPY:action=SSH_COPY;break;case C_CUT:action=SSH_CUT;break;case C_PASTE:action=SSH_PASTE;break;case C_RENAME:action=SSH_RENAME;break;case C_DELETE:action=SSH_DELETE;break;case C_NEWFOLDER:action=SSH_NEWFOLDER;break;case C_UP:action=SSH_UP;break;case C_COMMAND:case C_COMMAND_MENU:action=SSH_COMMAND;break;}
        if(action){ssh_view_action(t->host,action);return;}
    }
    switch(id){
    case C_CLOSETAB:close_tab(p);break;
    case C_GO:open_address(p);break;
    case C_BACK:case C_FORWARD:{
        int target=t->history_pos+(id==C_BACK?-1:1);
        if(target<0||target>=t->history_count){status_text(nova_text(L"此方向没有可打开的目录。",L"There is no folder to open in this direction."));break;}
        t->travel_target=target;if(FAILED(navigate(t,t->history[target])))t->travel_target=-1;break;}
    case C_UP:if(FAILED(IExplorerBrowser_BrowseToIDList(t->browser,NULL,SBSP_PARENT)))status_text(nova_text(L"此方向没有可打开的目录。",L"There is no folder to open in this direction."));break;
    case C_REFRESH:refresh(t);break;
    case C_COMMAND:if(p->command_dropdown)popup_commands(p,p->command_button);else run_command(t,fm.commands.items[fm.commands.default_index].command);break;
    case C_COMMAND_MENU:popup_commands(p,p->navigation_menu);break;
    case C_COPY:shell_verb(t,"copy",FALSE);break;
    case C_CUT:shell_verb(t,"cut",FALSE);break;
    case C_PASTE:shell_verb(t,"paste",TRUE);break;
    case C_RENAME:focus_view(t);shell_verb(t,"rename",FALSE);break;
    case C_DELETE:if(MessageBoxW(fm.window,nova_text(L"删除当前窗格中选中的文件？Windows 将处理回收站和后续确认。",L"Delete the selected files in this pane? Windows will handle the Recycle Bin and any further confirmation."),nova_text(L"删除文件",L"Delete files"),MB_YESNO|MB_ICONWARNING|MB_DEFBUTTON2)==IDYES)shell_verb(t,"delete",FALSE);break;
    case C_NEWFOLDER:shell_verb(t,"NewFolder",TRUE);break;
    case C_NAVMENU:{
        HMENU menu=CreatePopupMenu();UINT back=t->history_pos>0?MF_STRING:MF_STRING|MF_GRAYED,forward=t->history_pos+1<t->history_count?MF_STRING:MF_STRING|MF_GRAYED;
        AppendMenuW(menu,back,C_BACK,nova_text(L"后退    Alt+←",L"Back    Alt+Left"));AppendMenuW(menu,forward,C_FORWARD,nova_text(L"前进    Alt+→",L"Forward    Alt+Right"));
        AppendMenuW(menu,MF_STRING,C_UP,nova_text(L"上级目录    Alt+↑",L"Parent folder    Alt+Up"));AppendMenuW(menu,MF_STRING,C_REFRESH,nova_text(L"刷新    F5",L"Refresh    F5"));
        AppendMenuW(menu,MF_SEPARATOR,0,NULL);
        AppendMenuW(menu,MF_STRING,C_COMMAND,t->remote?nova_text(L"打开远程终端…",L"Open remote terminal…"):nova_text(L"执行默认命令",L"Run default command"));if(!t->remote)AppendMenuW(menu,MF_STRING,C_COMMAND_MENU,nova_text(L"选择或管理命令…",L"Choose or manage commands…"));
        RECT rect;GetWindowRect(p->navigation_menu,&rect);UINT chosen=TrackPopupMenu(menu,TPM_RETURNCMD|TPM_RIGHTBUTTON,rect.left,rect.bottom,0,p->window,NULL);DestroyMenu(menu);
        if(chosen)command(p,(int)chosen);
        break;}
    }
}
static HWND child(HWND parent,const wchar_t *cls,const wchar_t *title,DWORD style,int id){
    HWND h=CreateWindowExW(0,cls,title,WS_CHILD|WS_VISIBLE|WS_TABSTOP|style,0,0,10,10,parent,(HMENU)(INT_PTR)id,GetModuleHandleW(NULL),NULL);
    SendMessageW(h,WM_SETFONT,(WPARAM)fm.font,TRUE);return h;
}
static LRESULT CALLBACK button_proc(HWND h,UINT message,WPARAM wp,LPARAM lp,UINT_PTR id,DWORD_PTR data){
    (void)id;(void)data;
    Pane *pane=(Pane*)GetWindowLongPtrW(GetParent(h),GWLP_USERDATA);
    if(pane&&h==pane->mode_button&&message==WM_KEYDOWN&&wp==VK_DOWN){SendMessageW(pane->window,WM_COMMAND,MAKEWPARAM(C_PANE_MODE,BN_CLICKED),(LPARAM)h);return 0;}
    if(pane&&h==pane->command_button){
        if(message==WM_LBUTTONDOWN){RECT area;GetClientRect(h,&area);pane->command_dropdown=GET_X_LPARAM(lp)>=area.right-scale(16);}
        if(message==WM_CONTEXTMENU){pane->command_dropdown=TRUE;SendMessageW(pane->window,WM_COMMAND,MAKEWPARAM(C_COMMAND,BN_CLICKED),(LPARAM)h);pane->command_dropdown=FALSE;return 0;}
        if(message==WM_KEYDOWN&&wp==VK_DOWN){pane->command_dropdown=TRUE;SendMessageW(pane->window,WM_COMMAND,MAKEWPARAM(C_COMMAND,BN_CLICKED),(LPARAM)h);pane->command_dropdown=FALSE;return 0;}
    }
    if(message==WM_MOUSEMOVE&&fm.hot_button!=h&&IsWindowEnabled(h)){
        HWND old=fm.hot_button;fm.hot_button=h;if(old)InvalidateRect(old,NULL,TRUE);
        TRACKMOUSEEVENT track={sizeof(track),TME_LEAVE,h,0};TrackMouseEvent(&track);InvalidateRect(h,NULL,TRUE);
    }
    if(message==WM_MOUSELEAVE){if(fm.hot_button==h)fm.hot_button=NULL;InvalidateRect(h,NULL,TRUE);}
    if(message==WM_ENABLE||message==WM_SETFOCUS||message==WM_KILLFOCUS)InvalidateRect(h,NULL,TRUE);
    if(message==WM_NCDESTROY){if(fm.hot_button==h)fm.hot_button=NULL;RemoveWindowSubclass(h,button_proc,1);}
    LRESULT result=DefSubclassProc(h,message,wp,lp);
    if(pane&&h==pane->command_button&&message==WM_LBUTTONUP)pane->command_dropdown=FALSE;
    return result;
}
static HWND button(HWND p,const wchar_t *title,int id){HWND h=child(p,L"BUTTON",title,BS_OWNERDRAW,id);SetWindowSubclass(h,button_proc,1,0);return h;}
static void add_tip(HWND control,const wchar_t *text){
    TOOLINFOW info={0};info.cbSize=TTTOOLINFOW_V2_SIZE;info.uFlags=TTF_IDISHWND|TTF_SUBCLASS;info.hwnd=GetParent(control);info.uId=(UINT_PTR)control;info.lpszText=(LPWSTR)text;
    if(SendMessageW(fm.tooltip,TTM_ADDTOOLW,0,(LPARAM)&info))fm.tooltips_added++;
}
static const wchar_t *button_glyph(int id){
    switch(id){
    case C_LAYOUT:return L"\xE8A9";case C_FAVORITES:return L"\xE734";case C_VIEW:return L"\xE890";
    case C_COPY:return L"\xE8C8";case C_CUT:return L"\xE8C6";case C_PASTE:return L"\xE77F";
    case C_RENAME:return L"\xE8AC";case C_DELETE:return L"\xE74D";case C_NEWFOLDER:return L"\xE8F4";case C_HELP:return L"\xE897";
    case C_BACK:return L"\xE72B";case C_FORWARD:return L"\xE72A";case C_UP:return L"\xE74A";case C_GO:return L"\xE8AD";
    case C_NEWTAB:return L"\xE710";case C_CLOSETAB:return L"\xE711";case C_REFRESH:return L"\xE72C";
    case C_NAVMENU:return L"\xE712";case C_COMMAND:return L"\xE756";case C_SERVERS:return L"\xE968";case C_PANE_MODE:return L"\xE713";
    }return L"";
}
static LRESULT draw_button(DRAWITEMSTRUCT *d){
    RECT r=d->rcItem;BOOL disabled=(d->itemState&ODS_DISABLED)!=0,pressed=(d->itemState&ODS_SELECTED)!=0,hot=fm.hot_button==d->hwndItem&&!disabled;
    BOOL top_toolbar=(GetParent(d->hwndItem)==fm.window);
    COLORREF parent_bg=top_toolbar?nova_theme_bg():nova_theme_panel();
    Pane *pane=d->CtlID==C_PANE_MODE?(Pane*)GetWindowLongPtrW(GetParent(d->hwndItem),GWLP_USERDATA):NULL;
    BOOL is_pill=(d->CtlID==C_LAYOUT||d->CtlID==C_SERVERS||d->CtlID==C_PANE_MODE||d->CtlID==C_COMMAND);
    BOOL accent_active=pressed||(pane&&pane->server_mode&&!disabled);
    COLORREF fill=disabled?(is_pill?nova_theme_button_disabled():parent_bg):accent_active?nova_theme_accent():hot?nova_theme_hover():(is_pill?nova_theme_button():parent_bg);
    BOOL has_border=is_pill&&!accent_active&&!disabled;
    nova_draw_rounded_box(d->hDC,r,scale(6),parent_bg,fill,nova_theme_border(),has_border);
    if(pressed)OffsetRect(&r,0,scale(1));
    SetBkMode(d->hDC,TRANSPARENT);SetTextColor(d->hDC,disabled?nova_theme_disabled():accent_active?nova_theme_primary_text():nova_theme_text());
    HFONT old=(HFONT)SelectObject(d->hDC,fm.icon_font);
    if(d->CtlID==C_LAYOUT&&r.right-r.left>=scale(78)){
        RECT icon={r.left+scale(8),r.top,r.left+scale(26),r.bottom};DrawTextW(d->hDC,button_glyph(d->CtlID),-1,&icon,DT_CENTER|DT_VCENTER|DT_SINGLELINE|DT_NOPREFIX);
        wchar_t text[64];GetWindowTextW(d->hwndItem,text,64);SelectObject(d->hDC,fm.font);
        RECT label={r.left+scale(28),r.top,r.right-scale(20),r.bottom};DrawTextW(d->hDC,text,-1,&label,DT_LEFT|DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS|DT_NOPREFIX);
        SelectObject(d->hDC,fm.icon_font);RECT arrow={r.right-scale(20),r.top,r.right-scale(4),r.bottom};DrawTextW(d->hDC,L"\xE70D",-1,&arrow,DT_CENTER|DT_VCENTER|DT_SINGLELINE|DT_NOPREFIX);
    }else if(d->CtlID==C_SERVERS&&r.right-r.left>=scale(68)){
        RECT icon={r.left+scale(8),r.top,r.left+scale(26),r.bottom};DrawTextW(d->hDC,button_glyph(d->CtlID),-1,&icon,DT_CENTER|DT_VCENTER|DT_SINGLELINE|DT_NOPREFIX);
        wchar_t text[64];GetWindowTextW(d->hwndItem,text,64);SelectObject(d->hDC,fm.font);
        RECT label={r.left+scale(28),r.top,r.right-scale(8),r.bottom};DrawTextW(d->hDC,text,-1,&label,DT_CENTER|DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS|DT_NOPREFIX);
    }else if(d->CtlID==C_PANE_MODE){
        if(r.right-r.left>=scale(64)){wchar_t text[64];GetWindowTextW(d->hwndItem,text,64);SelectObject(d->hDC,fm.font);RECT label=r;label.left+=scale(4);label.right-=scale(16);DrawTextW(d->hDC,text,-1,&label,DT_CENTER|DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS|DT_NOPREFIX);SelectObject(d->hDC,fm.icon_font);RECT arrow=r;arrow.left=arrow.right-scale(18);arrow.right-=scale(2);DrawTextW(d->hDC,L"\xE70D",-1,&arrow,DT_CENTER|DT_VCENTER|DT_SINGLELINE|DT_NOPREFIX);}
        else DrawTextW(d->hDC,pane&&pane->server_mode?L"\xE968":L"\xE7F8",-1,&r,DT_CENTER|DT_VCENTER|DT_SINGLELINE|DT_NOPREFIX);
    }else if(d->CtlID==C_COMMAND){
        RECT icon=r;icon.right-=scale(16);DrawTextW(d->hDC,button_glyph(d->CtlID),-1,&icon,DT_CENTER|DT_VCENTER|DT_SINGLELINE|DT_NOPREFIX);
        RECT divider=r;divider.left=divider.right-scale(16);divider.right=divider.left+1;divider.top+=scale(4);divider.bottom-=scale(4);HBRUSH line=CreateSolidBrush(nova_theme_border());if(line){FillRect(d->hDC,&divider,line);DeleteObject(line);}
        RECT arrow=r;arrow.left=arrow.right-scale(16);DrawTextW(d->hDC,L"\xE70D",-1,&arrow,DT_CENTER|DT_VCENTER|DT_SINGLELINE|DT_NOPREFIX);
    }else DrawTextW(d->hDC,button_glyph(d->CtlID),-1,&r,DT_CENTER|DT_VCENTER|DT_SINGLELINE|DT_NOPREFIX);
    SelectObject(d->hDC,old);
    if(d->itemState&ODS_FOCUS){RECT focus=d->rcItem;InflateRect(&focus,-3,-3);DrawFocusRect(d->hDC,&focus);}return TRUE;
}
static LRESULT draw_tab(Pane *p,DRAWITEMSTRUCT *d){
    if(d->itemID==(UINT)-1)return TRUE;
    wchar_t text[128]=L"";TCITEMW item={0};item.mask=TCIF_TEXT;item.pszText=text;item.cchTextMax=128;TabCtrl_GetItem(d->hwndItem,(int)d->itemID,&item);
    BOOL selected=(int)d->itemID==p->selected;
    BOOL active_pane=(p->index==fm.active);
    COLORREF fill=selected?(active_pane?nova_theme_accent():nova_theme_active_row()):nova_theme_panel();
    COLORREF ink=selected?(active_pane?nova_theme_primary_text():nova_theme_text()):nova_theme_tab_inactive_text();
    FillRect(d->hDC,&d->rcItem,fm.panel);
    RECT pill=d->rcItem;InflateRect(&pill,-scale(1),-scale(2));
    nova_draw_rounded_box(d->hDC,pill,scale(6),nova_theme_panel(),fill,selected&&!active_pane?nova_theme_border():fill,selected&&!active_pane);
    if(!selected&&(int)d->itemID+1<p->count&&(int)d->itemID+1!=p->selected){
        RECT sep={d->rcItem.right-1,d->rcItem.top+scale(6),d->rcItem.right,d->rcItem.bottom-scale(6)};
        HBRUSH border=CreateSolidBrush(nova_theme_border());if(border){FillRect(d->hDC,&sep,border);DeleteObject(border);}
    }
    RECT label=pill;label.left+=scale(8);label.right-=scale(8);
    SetBkMode(d->hDC,TRANSPARENT);SetTextColor(d->hDC,ink);HFONT old=(HFONT)SelectObject(d->hDC,fm.font);
    DrawTextW(d->hDC,text,-1,&label,DT_CENTER|DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS|DT_NOPREFIX);SelectObject(d->hDC,old);
    if(p->tab_dragging&&(p->tab_drop_index==(int)d->itemID||(p->tab_drop_index==p->count&&(int)d->itemID==p->count-1))){
        RECT marker=d->rcItem;int width=scale(2);if(p->tab_drop_index==p->count){marker.left=marker.right-width;}else marker.right=marker.left+width;
        HBRUSH accent=CreateSolidBrush(nova_theme_focus());FillRect(d->hDC,&marker,accent);DeleteObject(accent);
    }
    if(d->itemState&ODS_FOCUS){RECT focus=pill;InflateRect(&focus,-2,-2);DrawFocusRect(d->hDC,&focus);}return TRUE;
}
static int tab_at(Pane *p,POINT point){
    TCHITTESTINFO hit={0};hit.pt=point;return TabCtrl_HitTest(p->tabs,&hit);
}
static int tab_insertion_at(Pane *p,POINT point){
    RECT client;GetClientRect(p->tabs,&client);if(!PtInRect(&client,point))return -1;
    for(int i=0;i<p->count;i++){RECT item;if(TabCtrl_GetItemRect(p->tabs,i,&item)&&point.x<(item.left+item.right)/2)return i;}
    return p->count;
}
static void cancel_tab_drag(Pane *p){
    if(!p||!p->tabs)return;
    p->tab_drag_armed=FALSE;p->tab_dragging=FALSE;p->tab_left_down=FALSE;p->tab_drag_source=-1;p->tab_drop_index=-1;
    KillTimer(p->tabs,TAB_DRAG_TIMER_ID);InvalidateRect(p->tabs,NULL,FALSE);
    if(GetCapture()==p->tabs)ReleaseCapture();
    SetCursor(LoadCursorW(NULL,IDC_ARROW));
}
static BOOL reorder_tab(Pane *p,int source,int insertion){
    if(source<0||source>=p->count||insertion<0||insertion>p->count)return FALSE;
    int destination=insertion>source?insertion-1:insertion;if(destination==source)return FALSE;
    Tab *moved=p->items[source],*selected=current(p);
    if(destination<source)memmove(&p->items[destination+1],&p->items[destination],(size_t)(source-destination)*sizeof(p->items[0]));
    else memmove(&p->items[source],&p->items[source+1],(size_t)(destination-source)*sizeof(p->items[0]));
    p->items[destination]=moved;TabCtrl_DeleteAllItems(p->tabs);
    nova_log_write(NOVA_LOG_INFO,"files","tab_reordered",L"source=%d destination=%d",source,destination);
    for(int i=0;i<p->count;i++){TCITEMW item={0};item.mask=TCIF_TEXT;item.pszText=p->items[i]->title;TabCtrl_InsertItem(p->tabs,i,&item);if(p->items[i]==selected)p->selected=i;}
    TabCtrl_SetCurSel(p->tabs,p->selected);InvalidateRect(p->tabs,NULL,FALSE);save_session();NotifyWinEvent(EVENT_OBJECT_REORDER,p->tabs,OBJID_CLIENT,CHILDID_SELF);
    wchar_t message[240];swprintf(message,240,nova_text(L"已将“%ls”移到第 %d 个标签。",L"Moved \"%ls\" to tab %d."),moved->title,destination+1);status_text(message);return TRUE;
}
static LRESULT CALLBACK tab_proc(HWND h,UINT message,WPARAM wp,LPARAM lp,UINT_PTR subclass_id,DWORD_PTR data){
    Pane *p=(Pane*)data;(void)subclass_id;
    if(message==WM_ERASEBKGND){RECT r;GetClientRect(h,&r);FillRect((HDC)wp,&r,fm.panel);return 1;}
    if(message==WM_PARENTNOTIFY||message==WM_SIZE){EnumChildWindows(h,apply_dark_explorer_child,0);}
    if(message==WM_LBUTTONDOWN){
        cancel_tab_drag(p);POINT point={GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};int source=tab_at(p,point);
        if(source>=0){activate(p);select_tab(p,source);save_session();if(p->count>1){p->tab_drag_source=source;p->tab_drop_index=source;p->tab_drag_down=point;p->tab_drag_armed=TRUE;p->tab_left_down=TRUE;SetCapture(h);if(!SetTimer(h,TAB_DRAG_TIMER_ID,TAB_DRAG_HOLD_MS,NULL))cancel_tab_drag(p);}return 0;}
    }
    if(message==WM_TIMER&&wp==TAB_DRAG_TIMER_ID){
        KillTimer(h,TAB_DRAG_TIMER_ID);if(p->tab_drag_armed&&p->tab_left_down){p->tab_dragging=TRUE;p->tab_drop_index=tab_insertion_at(p,p->tab_drag_down);InvalidateRect(h,NULL,FALSE);SetCursor(LoadCursorW(NULL,IDC_SIZEALL));}else p->tab_drag_armed=FALSE;return 0;
    }
    if(message==WM_MOUSEMOVE&&p->tab_drag_armed){
        if(p->tab_dragging){POINT point={GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};int insertion=tab_insertion_at(p,point);if(insertion!=p->tab_drop_index){p->tab_drop_index=insertion;InvalidateRect(h,NULL,FALSE);}SetCursor(LoadCursorW(NULL,IDC_SIZEALL));}return 0;
    }
    if(message==WM_LBUTTONUP&&p->tab_drag_armed){
        p->tab_left_down=FALSE;BOOL dragging=p->tab_dragging;int source=p->tab_drag_source,insertion=p->tab_drop_index;cancel_tab_drag(p);if(dragging&&insertion>=0)reorder_tab(p,source,insertion);return 0;
    }
    if(message==WM_LBUTTONDBLCLK)cancel_tab_drag(p);
    if(message==WM_CANCELMODE||(message==WM_CAPTURECHANGED&&GetCapture()!=h))cancel_tab_drag(p);
    if(message==WM_SETCURSOR&&p->tab_dragging){SetCursor(LoadCursorW(NULL,IDC_SIZEALL));return TRUE;}
    if(message==WM_NCDESTROY){cancel_tab_drag(p);RemoveWindowSubclass(h,tab_proc,1);}
    return DefSubclassProc(h,message,wp,lp);
}
static void command_editor_layout(void){
    if(!fm.command_window)return;
    RECT r;GetClientRect(fm.command_window,&r);int margin=scale(24),left=scale(214),gap=scale(8),button_height=scale(36);
    MoveWindow(fm.command_list,margin,scale(72),scale(166),r.bottom-scale(142),TRUE);
    MoveWindow(fm.command_new,margin,r.bottom-scale(56),scale(80),button_height,TRUE);
    MoveWindow(fm.command_delete,margin+scale(86),r.bottom-scale(56),scale(80),button_height,TRUE);
    int width=r.right-left-margin;
    MoveWindow(fm.command_name_label,left,scale(78),width,scale(24),TRUE);
    MoveWindow(fm.command_name,left,scale(104),width,scale(32),TRUE);
    MoveWindow(fm.command_text_label,left,scale(154),width,scale(24),TRUE);
    MoveWindow(fm.command_text,left,scale(180),width,scale(32),TRUE);
    int y=r.bottom-scale(56);
    MoveWindow(fm.command_save,left,y,scale(92),button_height,TRUE);
    MoveWindow(fm.command_default,left+scale(92)+gap,y,scale(126),button_height,TRUE);
    MoveWindow(fm.command_close,r.right-margin-scale(80),y,scale(80),button_height,TRUE);
}
static void refresh_command_editor_list(void){
    if(!fm.command_list)return;
    SendMessageW(fm.command_list,LB_RESETCONTENT,0,0);
    for(int i=0;i<fm.command_draft.count;i++){
        wchar_t label[FILE_COMMAND_NAME_CAP+24];
        if(i==fm.command_draft.default_index)swprintf(label,sizeof(label)/sizeof(label[0]),nova_text(L"%ls（默认）",L"%ls (default)"),fm.command_draft.items[i].name);
        else lstrcpynW(label,fm.command_draft.items[i].name,sizeof(label)/sizeof(label[0]));
        SendMessageW(fm.command_list,LB_ADDSTRING,0,(LPARAM)label);
    }
    SendMessageW(fm.command_list,LB_SETCURSEL,fm.command_selected,0);
    EnableWindow(fm.command_new,fm.command_draft.count<FILE_COMMAND_LIMIT);
    EnableWindow(fm.command_delete,fm.command_draft.count>1);
    EnableWindow(fm.command_default,fm.command_selected>=0&&fm.command_selected!=fm.command_draft.default_index);
}
static void show_command_editor_item(void){
    if(fm.command_selected<0||fm.command_selected>=fm.command_draft.count)return;
    FileCommand *item=&fm.command_draft.items[fm.command_selected];
    SetWindowTextW(fm.command_name,item->name);SetWindowTextW(fm.command_text,item->command);
    refresh_command_editor_list();
}
static BOOL save_command_editor_item(void){
    if(fm.command_selected<0||fm.command_selected>=fm.command_draft.count)return TRUE;
    FileCommandList next=fm.command_draft;FileCommand *item=&next.items[fm.command_selected];
    GetWindowTextW(fm.command_name,item->name,FILE_COMMAND_NAME_CAP);GetWindowTextW(fm.command_text,item->command,FILE_COMMAND_TEXT_CAP);
    if(!file_command_list_is_valid(&next)){
        MessageBoxW(fm.command_window,nova_text(L"请填写名称和命令，并确保每条命令的名称都不重复。",L"Enter a name and command, and make sure every command name is unique."),nova_text(L"无法保存命令",L"Unable to save command"),MB_OK|MB_ICONWARNING);return FALSE;
    }
    if(!store_save_file_commands(&next)){MessageBoxW(fm.command_window,store_error(),L"NOVA Desktop",MB_OK|MB_ICONWARNING);return FALSE;}
    fm.command_draft=next;fm.commands=next;refresh_command_editor_list();
    for(int i=0;i<4;i++)if(fm.panes[i].command_button)InvalidateRect(fm.panes[i].command_button,NULL,TRUE);
    status_text(nova_text(L"命令预设已保存。",L"Command presets saved."));return TRUE;
}
static void new_command_editor_item(void){
    if(fm.command_draft.count>=FILE_COMMAND_LIMIT||!save_command_editor_item())return;
    int number=fm.command_draft.count+1;FileCommand *item=&fm.command_draft.items[fm.command_draft.count++];
    swprintf(item->name,FILE_COMMAND_NAME_CAP,nova_text(L"命令 %d",L"Command %d"),number);lstrcpyW(item->command,L"git status");
    fm.command_selected=fm.command_draft.count-1;show_command_editor_item();SetFocus(fm.command_name);SendMessageW(fm.command_name,EM_SETSEL,0,-1);
}
static void delete_command_editor_item(void){
    if(fm.command_draft.count<=1||fm.command_selected<0||!save_command_editor_item())return;
    wchar_t prompt[256];
    swprintf(prompt,256,nova_text(L"删除命令预设「%ls」？\n不会执行命令，也不会修改目录内容。",L"Delete command preset \"%ls\"?\nNo command will run and folder contents will not change."),fm.command_draft.items[fm.command_selected].name);
    if(MessageBoxW(fm.command_window,prompt,nova_text(L"删除命令",L"Delete command"),MB_YESNO|MB_ICONQUESTION|MB_DEFBUTTON2)!=IDYES)return;
    FileCommandList next=fm.command_draft;if(!file_command_remove(&next,fm.command_selected))return;
    if(!store_save_file_commands(&next)){MessageBoxW(fm.command_window,store_error(),L"NOVA Desktop",MB_OK|MB_ICONWARNING);return;}
    fm.command_draft=next;fm.commands=next;if(fm.command_selected>=next.count)fm.command_selected=next.count-1;show_command_editor_item();status_text(nova_text(L"命令预设已删除；未执行任何命令。",L"Command preset deleted; no command was run."));
}
static void default_command_editor_item(void){
    if(!save_command_editor_item())return;
    FileCommandList next=fm.command_draft;next.default_index=fm.command_selected;
    if(!store_save_file_commands(&next)){MessageBoxW(fm.command_window,store_error(),L"NOVA Desktop",MB_OK|MB_ICONWARNING);return;}
    fm.command_draft=next;fm.commands=next;refresh_command_editor_list();status_text(nova_text(L"默认命令已更新。",L"Default command updated."));
}
static LRESULT draw_command_editor_button(DRAWITEMSTRUCT *draw){
    BOOL disabled=(draw->itemState&ODS_DISABLED)!=0,hot=fm.hot_button==draw->hwndItem&&!disabled,pressed=(draw->itemState&ODS_SELECTED)!=0;
    BOOL primary=draw->CtlID==COMMAND_SAVE;
    COLORREF fill=disabled?nova_theme_button_disabled():primary?(pressed||hot?nova_theme_accent_hot():nova_theme_accent()):(pressed||hot?nova_theme_hover():nova_theme_button());
    nova_draw_rounded_box(draw->hDC,draw->rcItem,scale(6),nova_theme_bg(),fill,nova_theme_border(),!primary);
    wchar_t label[80];GetWindowTextW(draw->hwndItem,label,80);SetBkMode(draw->hDC,TRANSPARENT);SetTextColor(draw->hDC,disabled?nova_theme_disabled():primary?nova_theme_primary_text():nova_theme_text());
    HFONT old=SelectObject(draw->hDC,fm.font);DrawTextW(draw->hDC,label,-1,&draw->rcItem,DT_CENTER|DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS|DT_NOPREFIX);SelectObject(draw->hDC,old);
    if(draw->itemState&ODS_FOCUS){RECT focus=draw->rcItem;InflateRect(&focus,-3,-3);DrawFocusRect(draw->hDC,&focus);}return TRUE;
}
static LRESULT CALLBACK command_editor_proc(HWND h,UINT msg,WPARAM wp,LPARAM lp){
    switch(msg){
    case WM_CREATE:{fm.command_window=h;
        fm.command_list=child(h,L"LISTBOX",nova_text(L"命令预设",L"Command presets"),WS_VSCROLL|LBS_NOTIFY|LBS_NOINTEGRALHEIGHT,COMMAND_LIST);
        SetWindowTheme(fm.command_list,nova_light_theme?L"Explorer":L"DarkMode_Explorer",NULL);
        fm.command_name_label=child(h,L"STATIC",nova_text(L"名称",L"Name"),SS_LEFT,3200);
        SetWindowLongPtrW(fm.command_name_label,GWL_STYLE,GetWindowLongPtrW(fm.command_name_label,GWL_STYLE)&~WS_TABSTOP);
        fm.command_name=child(h,L"EDIT",L"",ES_AUTOHSCROLL,COMMAND_NAME);SendMessageW(fm.command_name,EM_SETLIMITTEXT,FILE_COMMAND_NAME_CAP-1,0);SendMessageW(fm.command_name,EM_SETMARGINS,EC_LEFTMARGIN|EC_RIGHTMARGIN,MAKELPARAM(scale(8),scale(8)));
        fm.command_text_label=child(h,L"STATIC",nova_text(L"命令",L"Command"),SS_LEFT,3201);
        SetWindowLongPtrW(fm.command_text_label,GWL_STYLE,GetWindowLongPtrW(fm.command_text_label,GWL_STYLE)&~WS_TABSTOP);
        fm.command_text=child(h,L"EDIT",L"",ES_AUTOHSCROLL,COMMAND_TEXT);SendMessageW(fm.command_text,EM_SETLIMITTEXT,FILE_COMMAND_TEXT_CAP-1,0);SendMessageW(fm.command_text,EM_SETMARGINS,EC_LEFTMARGIN|EC_RIGHTMARGIN,MAKELPARAM(scale(8),scale(8)));
        fm.command_new=button(h,nova_text(L"新建",L"New"),COMMAND_NEW);fm.command_delete=button(h,nova_text(L"删除",L"Delete"),COMMAND_DELETE);
        fm.command_save=button(h,nova_text(L"保存",L"Save"),COMMAND_SAVE);fm.command_default=button(h,nova_text(L"设为默认",L"Set as default"),COMMAND_SET_DEFAULT);fm.command_close=button(h,nova_text(L"关闭",L"Close"),COMMAND_CLOSE);
        refresh_command_editor_list();show_command_editor_item();command_editor_layout();nova_apply_window_chrome(h);return 0;}
    case WM_GETMINMAXINFO:((MINMAXINFO*)lp)->ptMinTrackSize.x=scale(660);((MINMAXINFO*)lp)->ptMinTrackSize.y=scale(360);return 0;
    case WM_SIZE:command_editor_layout();return 0;
    case WM_COMMAND:
        if(LOWORD(wp)==COMMAND_LIST&&HIWORD(wp)==LBN_SELCHANGE){int next=(int)SendMessageW(fm.command_list,LB_GETCURSEL,0,0);if(next>=0&&next<fm.command_draft.count&&next!=fm.command_selected){if(save_command_editor_item()){fm.command_selected=next;show_command_editor_item();}else SendMessageW(fm.command_list,LB_SETCURSEL,fm.command_selected,0);}return 0;}
        if(HIWORD(wp)==BN_CLICKED){switch(LOWORD(wp)){case COMMAND_NEW:new_command_editor_item();return 0;case COMMAND_DELETE:delete_command_editor_item();return 0;case COMMAND_SAVE:save_command_editor_item();return 0;case COMMAND_SET_DEFAULT:default_command_editor_item();return 0;case COMMAND_CLOSE:if(save_command_editor_item())DestroyWindow(h);return 0;}}break;
    case WM_DRAWITEM:return draw_command_editor_button((DRAWITEMSTRUCT*)lp);
    case WM_CTLCOLORSTATIC:SetTextColor((HDC)wp,nova_theme_muted());SetBkColor((HDC)wp,nova_theme_bg());return (LRESULT)fm.background;
    case WM_CTLCOLOREDIT:case WM_CTLCOLORLISTBOX:SetTextColor((HDC)wp,nova_theme_text());SetBkColor((HDC)wp,nova_theme_panel());return (LRESULT)fm.panel;
    case WM_PAINT:{PAINTSTRUCT ps;HDC dc=BeginPaint(h,&ps);RECT r;GetClientRect(h,&r);FillRect(dc,&r,fm.background);SetBkMode(dc,TRANSPARENT);SetTextColor(dc,nova_theme_text());HFONT old=SelectObject(dc,fm.font);
        RECT title={scale(24),scale(18),r.right-scale(24),scale(46)};DrawTextW(dc,nova_text(L"命令预设",L"Command presets"),-1,&title,DT_LEFT|DT_VCENTER|DT_SINGLELINE|DT_NOPREFIX);
        HWND framed[]={fm.command_list,fm.command_name,fm.command_text};
        for(int i=0;i<3;i++)if(framed[i]){RECT cr;GetWindowRect(framed[i],&cr);MapWindowPoints(NULL,h,(POINT*)&cr,2);InflateRect(&cr,2,2);nova_frame_rounded(dc,cr,scale(6),nova_theme_border());}
        RECT help={scale(214),scale(224),r.right-scale(24),r.bottom-scale(72)};SetTextColor(dc,nova_theme_muted());DrawTextW(dc,nova_text(L"以当前活动窗格目录作为工作目录。",L"Runs in the active pane folder."),-1,&help,DT_LEFT|DT_TOP|DT_SINGLELINE|DT_END_ELLIPSIS|DT_NOPREFIX);SelectObject(dc,old);EndPaint(h,&ps);return 0;}
    case WM_ERASEBKGND:return 1;
    case WM_CLOSE:if(save_command_editor_item())DestroyWindow(h);return 0;
    case WM_DESTROY:fm.command_window=fm.command_list=fm.command_name_label=fm.command_name=fm.command_text_label=fm.command_text=fm.command_new=fm.command_delete=fm.command_save=fm.command_default=fm.command_close=NULL;return 0;
    }return DefWindowProcW(h,msg,wp,lp);
}
static void open_command_manager(void){
    if(fm.command_window){ShowWindow(fm.command_window,SW_RESTORE);SetForegroundWindow(fm.command_window);return;}
    fm.command_draft=fm.commands;fm.command_selected=fm.commands.default_index;
    HWND root=GetAncestor(fm.window,GA_ROOT);RECT owner;GetWindowRect(root,&owner);int width=scale(720),height=scale(400);
    HWND h=CreateWindowExW(WS_EX_CONTROLPARENT,COMMANDS_CLASS,nova_text(L"命令预设",L"Command presets"),WS_OVERLAPPED|WS_CAPTION|WS_SYSMENU|WS_THICKFRAME|WS_MINIMIZEBOX,
        owner.left+(owner.right-owner.left-width)/2,owner.top+(owner.bottom-owner.top-height)/2,width,height,root,NULL,GetModuleHandleW(NULL),NULL);
    if(!h){status_text(nova_text(L"无法打开命令预设窗口。",L"Unable to open the command presets window."));return;}
    HICON large=(HICON)SendMessageW(root,WM_GETICON,ICON_BIG,0),small=(HICON)SendMessageW(root,WM_GETICON,ICON_SMALL,0);if(large)SendMessageW(h,WM_SETICON,ICON_BIG,(LPARAM)large);if(small)SendMessageW(h,WM_SETICON,ICON_SMALL,(LPARAM)small);
    ShowWindow(h,SW_SHOW);UpdateWindow(h);
}
static void pane_layout(Pane *p){
    if(!p->window)return;
    RECT r;GetClientRect(p->window,&r);int w=r.right,h=r.bottom,s=scale(6),bh=scale(max(26,nova_ui_scaled_size(14)+10));
    BOOL compact_tabs=w<scale(180);int mode_width=w>=scale(300)?scale(84):scale(32),add_left=w-s-scale(compact_tabs?30:64),mode_left=add_left-scale(4)-mode_width;
    MoveWindow(p->tabs,s,s,max(1,mode_left-s-scale(4)),bh,TRUE);MoveWindow(p->mode_button,mode_left,s,mode_width,bh,TRUE);
    MoveWindow(p->add,add_left,s,scale(30),bh,TRUE);ShowWindow(p->close,compact_tabs?SW_HIDE:SW_SHOW);MoveWindow(p->close,w-s-scale(30),s,scale(30),bh,TRUE);
    int y=s+bh+scale(4),button_width=scale(30),button_gap=scale(3),group_gap=scale(10),command_width=scale(48);HWND nav[]={p->back,p->forward,p->up,p->refresh};HWND actions[]={p->cut,p->paste,p->delete_file,p->new_folder};
    int needed=2*s+8*button_width+6*button_gap+2*group_gap+command_width;
    if(w>=needed){
        ShowWindow(p->navigation_menu,SW_HIDE);int x=s;
        for(int i=0;i<4;i++){ShowWindow(nav[i],SW_SHOW);MoveWindow(nav[i],x,y,button_width,bh,TRUE);x+=button_width+(i<3?button_gap:group_gap);}
        for(int i=0;i<4;i++){ShowWindow(actions[i],SW_SHOW);MoveWindow(actions[i],x,y,button_width,bh,TRUE);x+=button_width+button_gap;}
        x+=group_gap-button_gap;ShowWindow(p->command_button,SW_SHOW);MoveWindow(p->command_button,x,y,command_width,bh,TRUE);
    }else{
        for(int i=0;i<4;i++)ShowWindow(nav[i],SW_HIDE);
        ShowWindow(p->command_button,SW_HIDE);
        ShowWindow(p->navigation_menu,SW_SHOW);
        button_gap=scale(2);button_width=(w-2*s-4*button_gap)/5;if(button_width<scale(16))button_width=scale(16);if(button_width>scale(28))button_width=scale(28);
        int x=s;MoveWindow(p->navigation_menu,x,y,button_width,bh,TRUE);x+=button_width+button_gap;
        for(int i=0;i<4;i++){ShowWindow(actions[i],SW_SHOW);MoveWindow(actions[i],x,y,button_width,bh,TRUE);x+=button_width+button_gap;}
    }
    int addr_y=y+bh+scale(5),host_y=addr_y+bh+scale(6);
    MoveWindow(p->address,s+scale(2),addr_y,max(1,w-2*s-scale(4)),bh,TRUE);
    for(int i=0;i<p->count;i++){
        Tab *t=p->items[i];if(t->remote&&t->host){MoveWindow(t->host,s,host_y,max(1,w-2*s),max(1,h-host_y-s),TRUE);continue;}if(!t->browser)continue;MoveWindow(t->host,s,host_y,w-2*s>0?w-2*s:1,h-host_y-s>0?h-host_y-s:1,TRUE);
        RECT rect;GetClientRect(t->host,&rect);IExplorerBrowser_SetRect(t->browser,NULL,rect);
    }
}
/* Same layout vocabulary as the reference. Geometry is shared with integration tests. */
static int split_count(int layout){
    if(layout==3)return 0;
    if(layout==8||layout==9)return 3;
    if(layout==0||(layout>=4&&layout<=7)||layout==10||layout==11)return 2;
    return 1;
}
static BOOL split_vertical(int layout,int index){
    if(layout==0)return index==0;
    if(layout==1||layout==8||layout==10)return TRUE;
    if(layout==2||layout==9||layout==11)return FALSE;
    if(layout==4||layout==5)return index==0;
    return index==1;
}
static int default_split(int layout,int index){
    if(layout==8||layout==9){const int values[]={2500,5000,7500};return values[index];}
    if(layout==10||layout==11){const int values[]={3333,6667};return values[index];}
    return 5000;
}
static int split_value(int layout,int index){int value=fm.splits[layout][index];return value>=200&&value<=9800?value:default_split(layout,index);}
static int split_pixel(int layout,int index,int total){return MulDiv(total,split_value(layout,index),SPLIT_SCALE);}
static int pane_rects(int layout,int width,int height,RECT out[4]){
    int count=4;
    for(int i=0;i<4;i++)SetRect(&out[i],0,0,width,height);
    if(layout==3)return 1;
    if(layout==1||layout==2)count=2;
    else if(layout>=4&&layout<=7)count=3;
    else if(layout==10||layout==11)count=3;
    int a=split_pixel(layout,0,split_vertical(layout,0)?width:height),b=split_pixel(layout,1,split_vertical(layout,1)?width:height);
    if(layout==0){SetRect(&out[0],0,0,a,b);SetRect(&out[1],a,0,width,b);SetRect(&out[2],0,b,a,height);SetRect(&out[3],a,b,width,height);}
    else if(layout==1){SetRect(&out[0],0,0,a,height);SetRect(&out[1],a,0,width,height);}
    else if(layout==2){SetRect(&out[0],0,0,width,a);SetRect(&out[1],0,a,width,height);}
    else if(layout==8||layout==10){int edges[5]={0,a,b,layout==8?split_pixel(layout,2,width):width,width};for(int i=0;i<count;i++)SetRect(&out[i],edges[i],0,edges[i+1],height);}
    else if(layout==9||layout==11){int edges[5]={0,a,b,layout==9?split_pixel(layout,2,height):height,height};for(int i=0;i<count;i++)SetRect(&out[i],0,edges[i],width,edges[i+1]);}
    else if(layout==4){SetRect(&out[0],0,0,a,height);SetRect(&out[1],a,0,width,b);SetRect(&out[2],a,b,width,height);}
    else if(layout==5){SetRect(&out[0],0,0,a,b);SetRect(&out[1],0,b,a,height);SetRect(&out[2],a,0,width,height);}
    else if(layout==6){SetRect(&out[0],0,0,width,a);SetRect(&out[1],0,a,b,height);SetRect(&out[2],b,a,width,height);}
    else if(layout==7){SetRect(&out[0],0,0,b,a);SetRect(&out[1],b,0,width,a);SetRect(&out[2],0,a,width,height);}
    return count;
}
static BOOL splitter_geometry(int layout,int index,int width,int height,Splitter *out){
    if(index<0||index>=split_count(layout))return FALSE;
    out->vertical=split_vertical(layout,index);out->coordinate=split_pixel(layout,index,out->vertical?width:height);
    out->range_start=0;out->range_end=out->vertical?height:width;
    if(index==1&&layout==4)out->range_start=split_pixel(layout,0,width);
    else if(index==1&&layout==5)out->range_end=split_pixel(layout,0,width);
    else if(index==1&&layout==6)out->range_start=split_pixel(layout,0,height);
    else if(index==1&&layout==7)out->range_end=split_pixel(layout,0,height);
    return TRUE;
}
static int hit_splitter(POINT point,int *split){
    RECT r;GetClientRect(fm.window,&r);int top=(fm.top_toolbar_hidden?0:scale(46))+fm.panes_top_offset,height=r.bottom-top-scale(27),tolerance=scale(6);point.y-=top;
    if(point.y<0||point.y>height)return 0;
    for(int i=0;i<split_count(fm.layout);i++){Splitter s={0};if(!splitter_geometry(fm.layout,i,r.right,height,&s))continue;
        int across=s.vertical?point.y:point.x,delta=(s.vertical?point.x:point.y)-s.coordinate;
        if(across>=s.range_start&&across<=s.range_end&&delta>=-tolerance&&delta<=tolerance){*split=i;return s.vertical?1:2;}
    }return 0;
}
static void update_splitter(POINT point){
    RECT r;GetClientRect(fm.window,&r);int top=(fm.top_toolbar_hidden?0:scale(46))+fm.panes_top_offset,height=r.bottom-top-scale(27),vertical=split_vertical(fm.drag_layout,fm.drag_split);
    int total=vertical?r.right:height,coordinate=vertical?point.x:point.y-top;if(total<=0)return;
    int count=split_count(fm.drag_layout),minimum=min(scale(SPLIT_MIN_LOGICAL),total/(count+1));if(minimum<scale(24))minimum=scale(24);
    int low=minimum,high=total-minimum;
    if((fm.drag_layout==8||fm.drag_layout==9||fm.drag_layout==10||fm.drag_layout==11)){
        if(fm.drag_split>0)low=split_pixel(fm.drag_layout,fm.drag_split-1,total)+minimum;
        if(fm.drag_split+1<count)high=split_pixel(fm.drag_layout,fm.drag_split+1,total)-minimum;
    }
    if(low>high)return;
    if(coordinate<low)coordinate=low;
    if(coordinate>high)coordinate=high;
    fm.splits[fm.drag_layout][fm.drag_split]=MulDiv(coordinate,SPLIT_SCALE,total);arrange();
}
static void cancel_splitter(BOOL restore){
    if(!fm.splitter_dragging)return;
    if(restore)fm.splits[fm.drag_layout][fm.drag_split]=fm.drag_original;
    fm.splitter_dragging=FALSE;if(GetCapture()==fm.window)ReleaseCapture();arrange();
}
static void arrange(void){
    if(!fm.window)return;
    RECT r;GetClientRect(fm.window,&r);
    NovaTokens tok=nova_tokens();
    int gap=scale(tok.pane_gap),top=(fm.top_toolbar_hidden?0:scale(46))+fm.panes_top_offset,bottom=scale(27);
    if(fm.top_toolbar_hidden){
        for(int i=0;i<MANAGER_TOOLBAR_COUNT;i++)ShowWindow(fm.toolbar[i],SW_HIDE);
    }else{
        for(int i=0;i<MANAGER_TOOLBAR_COUNT;i++)ShowWindow(fm.toolbar[i],SW_SHOW);
        int x=scale(8)+fm.toolbar_left_inset,y=scale(7),th=scale(32);
        int avail=max(0,r.right-fm.toolbar_left_inset);
        int layout_w=avail>=scale(420)?scale(124):scale(36);
        int servers_w=avail>=scale(360)?scale(96):scale(36);
        MoveWindow(fm.toolbar[0],x,y,layout_w,th,TRUE);x+=layout_w+scale(10);
        for(int i=1;i<=3;i++){
            MoveWindow(fm.toolbar[i],x,y,scale(34),th,TRUE);x+=scale(38);
        }
        int servers_x=max(x+scale(8),r.right-scale(8)-servers_w);
        MoveWindow(fm.toolbar[4],servers_x,y,servers_w,th,TRUE);
    }
    MoveWindow(fm.status,scale(8),r.bottom-bottom,r.right-scale(16),bottom,TRUE);
    RECT boxes[4];int count=pane_rects(fm.layout,r.right,r.bottom-top-bottom,boxes);
    if(fm.active>=count)fm.active=0;
    for(int i=0;i<4;i++){
        Pane *p=&fm.panes[i];ShowWindow(p->window,i<count?SW_SHOW:SW_HIDE);
        /* Establish the final host geometry before starting asynchronous navigation. */
        if(i<count){RECT q=boxes[i];MoveWindow(p->window,q.left+gap,q.top+top+gap,q.right-q.left-2*gap,q.bottom-q.top-2*gap,TRUE);}
        for(int j=0;j<p->count;j++){
            Tab *t=p->items[j];BOOL visible=i<count&&j==p->selected&&IsWindowVisible(fm.window)&&!IsIconic(GetAncestor(fm.window,GA_ROOT));
            if(visible){t->hidden_since=0;if(!fm.loading)ensure_browser(t);}
            else if(t->browser&&!t->hidden_since)t->hidden_since=GetTickCount64();
            if(t->host)ShowWindow(t->host,visible?SW_SHOW:SW_HIDE);
        }
        if(i<count)pane_layout(p);
    }
    SetWindowTextW(fm.toolbar[0],layout_name(fm.layout));
}
static int session_int(const wchar_t *section,const wchar_t *key,int fallback){return store_int(L"files",section,key,fallback);}
static void session_get(const wchar_t *section,const wchar_t *key,const wchar_t *fallback,wchar_t *value,int size){store_get(L"files",section,key,fallback,value,size);}
static void load_split_positions(void){
    for(int layout=0;layout<12;layout++){
        int count=split_count(layout),valid=TRUE;
        for(int i=0;i<count;i++){wchar_t key[32];swprintf(key,32,L"Split%d_%d",layout,i);fm.splits[layout][i]=session_int(L"Manager",key,default_split(layout,i));
            if(fm.splits[layout][i]<200||fm.splits[layout][i]>9800)valid=FALSE;
            if(i&&split_vertical(layout,i)==split_vertical(layout,i-1)&&fm.splits[layout][i]<=fm.splits[layout][i-1]+200)valid=FALSE;
        }
        if(!valid)for(int i=0;i<count;i++)fm.splits[layout][i]=default_split(layout,i);
    }
}
static BOOL migrate_session(void){
    if(session_int(L"Manager",L"Migrated",0))return TRUE;
    if(!store_begin())return FALSE;
    BOOL ok=TRUE;wchar_t section[32],key[32],value[LOCATION_SIZE];
    int layout=GetPrivateProfileIntW(L"Manager",L"Layout",0,fm.settings);
    ok=store_set_int(L"files",L"Manager",L"Layout",layout>=0&&layout<12?layout:0)&&ok;
    ok=store_set_int(L"files",L"Manager",L"NavigationTree",GetPrivateProfileIntW(L"Manager",L"NavigationTree",0,fm.settings)!=0)&&ok;
    int favorites=GetPrivateProfileIntW(L"Manager",L"FavoriteCount",0,fm.settings);
    if(favorites<0||favorites>FAVORITE_LIMIT)return store_end(FALSE);
    ok=store_set_int(L"files",L"Manager",L"FavoriteCount",favorites)&&ok;
    for(int i=0;i<favorites;i++){swprintf(key,32,L"Item%d",i);GetPrivateProfileStringW(L"Favorites",key,L"",value,LOCATION_SIZE,fm.settings);ok=store_set(L"files",L"Favorites",key,value)&&ok;}
    for(int i=0;i<4;i++){
        swprintf(section,32,L"Pane%d",i);int count=GetPrivateProfileIntW(section,L"Count",1,fm.settings);
        if(count<1||count>TAB_LIMIT)return store_end(FALSE);
        ok=store_set_int(L"files",section,L"Count",count)&&ok;
        int selected=GetPrivateProfileIntW(section,L"Selected",0,fm.settings);
        ok=store_set_int(L"files",section,L"Selected",selected>=0&&selected<count?selected:0)&&ok;
        for(int j=0;j<count;j++){swprintf(key,32,L"Tab%d",j);GetPrivateProfileStringW(section,key,START_FOLDER,value,LOCATION_SIZE,fm.settings);ok=store_set(L"files",section,key,value)&&ok;}
    }
    ok=store_set_int(L"files",L"Manager",L"Migrated",1)&&ok;return store_end(ok);
}
BOOL file_manager_migrate_settings(const wchar_t *legacy_directory){
    if(!store_ready()||!legacy_directory||wcslen(legacy_directory)+20>=MAX_PATH)return FALSE;
    swprintf(fm.settings,MAX_PATH,L"%ls\\file-manager.ini",legacy_directory);return migrate_session();
}
static void save_session(void){
    if(fm.loading||fm.closing)return;
    fm.dirty=TRUE;
    if(!SetTimer(fm.window,SAVE_TIMER,400,NULL))flush_session();
}
static BOOL flush_session(void){
    KillTimer(fm.window,SAVE_TIMER);if(!fm.dirty&&!fm.icon_size_dirty)return TRUE;
    nova_log_write(NOVA_LOG_INFO,"files","session_save",L"layout=%d tabs=%d favorites=%d",fm.layout,fm.panes[0].count+fm.panes[1].count+fm.panes[2].count+fm.panes[3].count,fm.favorite_count);
    if(!store_begin()){status_text(store_error());return FALSE;}
    BOOL ok=TRUE;wchar_t section[32],key[32];
    if(fm.dirty){
        ok=store_set_int(L"files",L"Manager",L"Layout",fm.layout)&&ok;
        ok=store_set_int(L"files",L"Manager",L"NavigationTree",fm.navigation_tree)&&ok;
        for(int layout=0;layout<12;layout++)for(int i=0;i<split_count(layout);i++){swprintf(key,32,L"Split%d_%d",layout,i);ok=store_set_int(L"files",L"Manager",key,fm.splits[layout][i])&&ok;}
        ok=store_set_int(L"files",L"Manager",L"FavoriteCount",fm.favorite_count)&&ok;
        for(int i=0;i<fm.favorite_count;i++){swprintf(key,32,L"Item%d",i);ok=store_set(L"files",L"Favorites",key,fm.favorites[i])&&ok;}
        for(int i=0;i<4;i++){
            Pane *p=&fm.panes[i];swprintf(section,32,L"Pane%d",i);
            ok=store_set_int(L"files",section,L"Count",p->count)&&ok;ok=store_set_int(L"files",section,L"Selected",p->selected)&&ok;
            ok=store_set_int(L"files",section,L"ServerMode",p->server_mode)&&ok;
            for(int j=0;j<p->count;j++){swprintf(key,32,L"Tab%d",j);ok=store_set(L"files",section,key,p->items[j]->location)&&ok;}
        }
    }
    if(fm.icon_size_dirty){
        ok=store_set_int(L"app",L"Nova",L"FilesIconSize",nova_files_icon_size_value())&&ok;
        ok=store_set_int(L"app",L"Nova",L"TerminalFontSize",nova_terminal_font_size_value())&&ok;
    }
    if(!store_end(ok)){status_text(store_error());return FALSE;}
    fm.dirty=FALSE;fm.icon_size_dirty=FALSE;return TRUE;
}
static void evict_views(ULONGLONG now){
    BOOL hidden=!IsWindowVisible(fm.window)||IsIconic(GetAncestor(fm.window,GA_ROOT));
    for(int i=0;i<4;i++)for(int j=0;j<fm.panes[i].count;j++){
        Tab *t=fm.panes[i].items[j];
        if(hidden&&t->browser&&!t->hidden_since)t->hidden_since=now;
        if(t->browser&&t->hidden_since&&now-t->hidden_since>=VIEW_IDLE_MS)suspend_tab(t);
    }
}
static LRESULT CALLBACK pane_proc(HWND h,UINT msg,WPARAM wp,LPARAM lp){
    Pane *p=(Pane*)GetWindowLongPtrW(h,GWLP_USERDATA);
    if(msg==WM_NCCREATE){p=(Pane*)((CREATESTRUCTW*)lp)->lpCreateParams;SetWindowLongPtrW(h,GWLP_USERDATA,(LONG_PTR)p);p->window=h;}
    if(!p)return DefWindowProcW(h,msg,wp,lp);
    switch(msg){
    case SSH_VIEW_NAVIGATED:for(int i=0;i<p->count;i++){Tab *t=p->items[i];if(t->remote&&t->host==(HWND)wp&&ssh_view_location(t->host,t->location,LOCATION_SIZE)){
        ssh_view_title(t->host,t->title,128);TCITEMW item={0};item.mask=TCIF_TEXT;item.pszText=t->title;TabCtrl_SetItem(p->tabs,i,&item);record_history(t);if(current(p)==t){SetWindowTextW(p->address,t->location);update_nav_buttons(p);}save_session();break;}}return 0;
    case WM_COMMAND:activate(p);if(HIWORD(wp)==BN_CLICKED)command(p,LOWORD(wp));return 0;
    case WM_NOTIFY:if(((NMHDR*)lp)->hwndFrom==p->tabs&&((NMHDR*)lp)->code==TCN_SELCHANGE){activate(p);select_tab(p,TabCtrl_GetCurSel(p->tabs));save_session();}return 0;
    case WM_SIZE:case PANE_LAYOUT_MESSAGE:pane_layout(p);return 0;
    case WM_DRAWITEM:{DRAWITEMSTRUCT *draw=(DRAWITEMSTRUCT*)lp;return draw->hwndItem==p->tabs?draw_tab(p,draw):draw_button(draw);}
    case WM_CTLCOLOREDIT:SetTextColor((HDC)wp,nova_theme_text());SetBkColor((HDC)wp,nova_theme_input());return (LRESULT)(fm.input?fm.input:fm.panel);
    case WM_PAINT:{PAINTSTRUCT ps;HDC dc=BeginPaint(h,&ps);RECT r;GetClientRect(h,&r);
        BOOL is_active=(p->index==fm.active);
        NovaTokens tok=nova_tokens();
        nova_draw_rounded_box(dc,r,scale(tok.pane_radius),nova_theme_bg(),nova_theme_panel(),is_active?nova_theme_accent():nova_theme_border(),TRUE);
        if(is_active&&!tok.is_apple){RECT top={r.left+scale(10),r.top+1,r.right-scale(10),r.top+scale(3)};nova_draw_accent_bar(dc,top,nova_theme_accent());}
        if(p->address){RECT ar;GetWindowRect(p->address,&ar);MapWindowPoints(NULL,h,(POINT*)&ar,2);InflateRect(&ar,scale(2),scale(2));nova_draw_rounded_box(dc,ar,scale(tok.button_radius),nova_theme_panel(),nova_theme_input(),nova_theme_border(),TRUE);}
        EndPaint(h,&ps);return 0;}
    case WM_ERASEBKGND:return 1;
    }return DefWindowProcW(h,msg,wp,lp);
}
static void initialize_panes(void){
    for(int i=0;i<4;i++){
        Pane *p=&fm.panes[i];p->index=i;
        p->window=CreateWindowExW(WS_EX_CONTROLPARENT,PANE_CLASS,nova_text(L"目录窗格",L"Folder pane"),WS_CHILD|WS_VISIBLE|WS_CLIPCHILDREN,0,0,300,300,fm.window,NULL,GetModuleHandleW(NULL),p);
        p->tabs=child(p->window,WC_TABCONTROLW,nova_text(L"目录标签",L"Folder tabs"),TCS_FOCUSNEVER|TCS_OWNERDRAWFIXED,C_TABS);SetWindowSubclass(p->tabs,tab_proc,1,(DWORD_PTR)p);p->tab_drag_source=-1;p->tab_drop_index=-1;
        p->add=button(p->window,nova_text(L"新页",L"New tab"),C_NEWTAB);p->close=button(p->window,nova_text(L"关页",L"Close tab"),C_CLOSETAB);
        p->mode_button=button(p->window,nova_text(L"本地",L"Local"),C_PANE_MODE);
        p->back=button(p->window,nova_text(L"后退",L"Back"),C_BACK);p->forward=button(p->window,nova_text(L"前进",L"Forward"),C_FORWARD);p->up=button(p->window,nova_text(L"上级",L"Up"),C_UP);p->refresh=button(p->window,nova_text(L"刷新",L"Refresh"),C_REFRESH);
        p->cut=button(p->window,nova_text(L"剪切",L"Cut"),C_CUT);p->paste=button(p->window,nova_text(L"粘贴",L"Paste"),C_PASTE);p->delete_file=button(p->window,nova_text(L"删除",L"Delete"),C_DELETE);p->new_folder=button(p->window,nova_text(L"新建文件夹",L"New folder"),C_NEWFOLDER);p->navigation_menu=button(p->window,nova_text(L"更多导航",L"More navigation"),C_NAVMENU);p->command_button=button(p->window,nova_text(L"执行默认命令或选择命令",L"Run default or choose a command"),C_COMMAND);
        p->address=child(p->window,L"EDIT",L"",ES_AUTOHSCROLL,C_ADDRESS);SendMessageW(p->address,EM_SETLIMITTEXT,LOCATION_SIZE-1,0);SendMessageW(p->address,EM_SETMARGINS,EC_LEFTMARGIN|EC_RIGHTMARGIN,MAKELPARAM(scale(6),scale(6)));SendMessageW(p->address,EM_SETCUEBANNER,TRUE,(LPARAM)nova_text(L"目录或命令（> 强制命令）  Ctrl+L",L"Folder or command (> forces command)  Ctrl+L"));
        p->go=NULL;
        add_tip(p->add,nova_text(L"新建标签 (Ctrl+T)",L"New tab (Ctrl+T)"));add_tip(p->close,nova_text(L"关闭标签 (Ctrl+W)",L"Close tab (Ctrl+W)"));add_tip(p->back,nova_text(L"后退 (Alt+←)",L"Back (Alt+Left)"));add_tip(p->forward,nova_text(L"前进 (Alt+→)",L"Forward (Alt+Right)"));add_tip(p->up,nova_text(L"上级目录 (Alt+↑)",L"Parent folder (Alt+Up)"));add_tip(p->refresh,nova_text(L"刷新 (F5)",L"Refresh (F5)"));add_tip(p->address,nova_text(L"输入目录按 Enter 切换；输入命令在当前目录启动 cmd；> 强制按命令执行",L"Enter a folder and press Enter to navigate, or a command to start cmd here; > forces command mode"));
        add_tip(p->tabs,nova_text(L"按住标签后拖动可更改顺序",L"Press and hold a tab, then drag to reorder"));add_tip(p->cut,nova_text(L"剪切当前窗格的所选文件 (Ctrl+X)",L"Cut the selected files in this pane (Ctrl+X)"));add_tip(p->paste,nova_text(L"粘贴到当前窗格 (Ctrl+V)",L"Paste into this pane (Ctrl+V)"));add_tip(p->delete_file,nova_text(L"删除当前窗格的所选文件 (Delete)",L"Delete the selected files in this pane (Delete)"));add_tip(p->new_folder,nova_text(L"在当前窗格新建文件夹 (Ctrl+Shift+N)",L"Create a folder in this pane (Ctrl+Shift+N)"));add_tip(p->navigation_menu,nova_text(L"更多导航操作和命令",L"More navigation actions and commands"));add_tip(p->command_button,nova_text(L"单击左侧执行默认命令；单击箭头选择或管理命令",L"Click the left side to run the default command; click the arrow to choose or manage commands"));
        add_tip(p->mode_button,nova_text(L"切换此窗格的本地 / 服务器模式",L"Switch this pane between local and server mode"));
        wchar_t section[32],key[32],location[LOCATION_SIZE];swprintf(section,32,L"Pane%d",i);
        p->server_mode=session_int(section,L"ServerMode",0)!=0;update_pane_mode(p);
        int count=session_int(section,L"Count",1);if(count<1||count>TAB_LIMIT)count=1;
        for(int j=0;j<count;j++){swprintf(key,32,L"Tab%d",j);session_get(section,key,START_FOLDER,location,LOCATION_SIZE);if(!add_tab(p,location))break;}
        int selected=session_int(section,L"Selected",0);select_tab(p,selected>=0&&selected<p->count?selected:0);
    }
}
static void update_status(void){
    Tab *t=current(&fm.panes[fm.active]);IFolderView2 *v=NULL;
    if(GetTickCount64()<fm.notice_until||!t||!t->browser||t->pending||FAILED(IExplorerBrowser_GetCurrentView(t->browser,&IID_IFolderView2,(void**)&v)))return;
    int all=0,selected=0;IFolderView2_ItemCount(v,SVGIO_ALLVIEW,&all);IFolderView2_ItemCount(v,SVGIO_SELECTION,&selected);IFolderView2_Release(v);
    wchar_t ws_prefix[72]=L"";
    if(fm.workspace_label[0])swprintf(ws_prefix,72,L"[%ls]   ",fm.workspace_label);
    wchar_t message[280];swprintf(message,280,nova_text(L"%ls窗格 %d   ·   %d 项   ·   已选择 %d 项      Ctrl+L 目录/命令   Ctrl+T 新标签   F6 切换窗格",L"%lsPane %d   ·   %d items   ·   %d selected      Ctrl+L folder/command   Ctrl+T new tab   F6 next pane"),ws_prefix,fm.active+1,all,selected);SetWindowTextW(fm.status,message);
}
static LRESULT CALLBACK manager_proc(HWND h,UINT msg,WPARAM wp,LPARAM lp){
    switch(msg){
    case WM_CREATE:{fm.window=h;fm.loading=TRUE;
        HDC dc=GetDC(h);fm.dpi=GetDeviceCaps(dc,LOGPIXELSX);ReleaseDC(h,dc);
        fm.background=CreateSolidBrush(nova_theme_bg());fm.panel=CreateSolidBrush(nova_theme_panel());fm.input=CreateSolidBrush(nova_theme_input());
        fm.font=nova_create_ui_font(fm.dpi,14,FW_NORMAL);
        fm.icon_font=CreateFontW(-scale(16),0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe MDL2 Assets");
        fm.tooltip=CreateWindowExW(WS_EX_TOPMOST,TOOLTIPS_CLASSW,NULL,WS_POPUP|TTS_ALWAYSTIP|TTS_NOPREFIX,CW_USEDEFAULT,CW_USEDEFAULT,CW_USEDEFAULT,CW_USEDEFAULT,h,NULL,GetModuleHandleW(NULL),NULL);
        const int toolbar_ids[]={C_LAYOUT,C_FAVORITES,C_VIEW,C_HELP,C_SERVERS};
        const wchar_t *names_zh[]={L"四窗格",L"目录收藏",L"视图",L"帮助",L"服务器"};
        const wchar_t *names_en[]={L"Four panes",L"Favorites",L"View",L"Help",L"Servers"};
        const wchar_t *tips_zh[]={L"切换窗格布局",L"目录收藏",L"切换文件视图",L"帮助与快捷键",L"管理 SSH 服务器并在新标签连接"};
        const wchar_t *tips_en[]={L"Change pane layout",L"Folder favorites",L"Change file view",L"Help and keyboard shortcuts",L"Manage SSH servers and connect in a new tab"};
        const wchar_t **names=nova_english?names_en:names_zh,**tips=nova_english?tips_en:tips_zh;
        for(int i=0;i<MANAGER_TOOLBAR_COUNT;i++){fm.toolbar[i]=button(h,names[i],toolbar_ids[i]);add_tip(fm.toolbar[i],tips[i]);}
        fm.status=child(h,L"STATIC",nova_text(L"正在加载目录…",L"Loading folders…"),SS_LEFTNOWORDWRAP,300);
        fm.layout=session_int(L"Manager",L"Layout",0);if(fm.layout<0||fm.layout>11)fm.layout=0;load_split_positions();
        fm.navigation_tree=session_int(L"Manager",L"NavigationTree",0)!=0;
        fm.favorite_count=session_int(L"Manager",L"FavoriteCount",0);if(fm.favorite_count<0||fm.favorite_count>FAVORITE_LIMIT)fm.favorite_count=0;
        for(int i=0;i<fm.favorite_count;i++){wchar_t key[32];swprintf(key,32,L"Item%d",i);session_get(L"Favorites",key,L"",fm.favorites[i],LOCATION_SIZE);}
        initialize_panes();fm.loading=FALSE;fm.active=0;arrange();SetTimer(h,1,1500,NULL);
        nova_apply_window_chrome(h);return 0;}
    case WM_SIZE:arrange();return 0;
    case WM_SETCURSOR:
        if(LOWORD(lp)==HTCLIENT){POINT point;int split;GetCursorPos(&point);ScreenToClient(h,&point);int axis=hit_splitter(point,&split);if(axis){SetCursor(LoadCursorW(NULL,axis==1?IDC_SIZEWE:IDC_SIZENS));return TRUE;}}
        break;
    case WM_LBUTTONDOWN:{POINT point={GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};int split,axis=hit_splitter(point,&split);if(axis){
        fm.splitter_dragging=TRUE;fm.drag_layout=fm.layout;fm.drag_split=split;fm.drag_original=fm.splits[fm.layout][split];SetCapture(h);SetCursor(LoadCursorW(NULL,axis==1?IDC_SIZEWE:IDC_SIZENS));return 0;}break;}
    case WM_MOUSEMOVE:if(fm.splitter_dragging){POINT point={GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};update_splitter(point);SetCursor(LoadCursorW(NULL,split_vertical(fm.drag_layout,fm.drag_split)?IDC_SIZEWE:IDC_SIZENS));return 0;}break;
    case WM_LBUTTONUP:if(fm.splitter_dragging){POINT point={GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};update_splitter(point);fm.splitter_dragging=FALSE;if(GetCapture()==h)ReleaseCapture();save_session();return 0;}break;
    case WM_CANCELMODE:cancel_splitter(TRUE);return 0;
    case WM_CAPTURECHANGED:if(fm.splitter_dragging)cancel_splitter(TRUE);return 0;
    case WM_GETMINMAXINFO:((MINMAXINFO*)lp)->ptMinTrackSize.x=scale(880);((MINMAXINFO*)lp)->ptMinTrackSize.y=scale(640);return 0;
    case WM_COMMAND:
        if(LOWORD(wp)==C_SERVERS){command(&fm.panes[fm.active],C_SERVERS);return 0;}
        if(LOWORD(wp)==C_LAYOUT){
            HMENU m=CreatePopupMenu();for(int i=0;i<12;i++)AppendMenuW(m,MF_STRING|(fm.layout==i?MF_CHECKED:0),i+1,layout_name(i));
            RECT r;GetWindowRect(fm.toolbar[0],&r);UINT id=TrackPopupMenu(m,TPM_RETURNCMD,r.left,r.bottom,0,h,NULL);DestroyMenu(m);
            if(id){fm.layout=id-1;arrange();save_session();}return 0;
        }
        if(LOWORD(wp)==C_FAVORITES){popup_favorites();return 0;}
        if(LOWORD(wp)==C_VIEW){view_menu();return 0;}
        if(LOWORD(wp)==C_HELP){MessageBoxW(h,nova_text(L"常用快捷键：\nCtrl+L  地址/命令栏（> 前缀强制按命令执行）\nCtrl+T / Ctrl+W / Ctrl+Tab  新建 / 关闭 / 切换标签\nAlt+← / → / ↑  后退 / 前进 / 上级目录\nF5  刷新    F6  下一窗格    Ctrl+滚轮  缩放图标/终端\nCtrl+C / X / V  复制 / 剪切 / 粘贴    F2 / Delete  重命名 / 删除\nCtrl+Shift+N  新建文件夹    Ctrl+Shift+T  远程文件/终端切换\n\n提示：按住标签拖动可排序；拖动窗格边界可调比例；远程删除为永久删除。",L"Shortcuts:\nCtrl+L  Address / command bar (> forces command)\nCtrl+T / Ctrl+W / Ctrl+Tab  New / close / next tab\nAlt+Left / Right / Up  Back / forward / parent\nF5  Refresh    F6  Next pane    Ctrl+Wheel  Zoom icons/terminal\nCtrl+C / X / V  Copy / cut / paste    F2 / Delete  Rename / delete\nCtrl+Shift+N  New folder    Ctrl+Shift+T  Remote Files/Terminal\n\nTips: hold and drag tabs to reorder; drag dividers to resize; remote delete is permanent."),nova_text(L"快捷键与操作",L"Shortcuts & tips"),MB_OK);return 0;}
        command(&fm.panes[fm.active],LOWORD(wp));return 0;
    case WM_DRAWITEM:return draw_button((DRAWITEMSTRUCT*)lp);
    case WM_CTLCOLORSTATIC:SetTextColor((HDC)wp,nova_theme_muted());SetBkColor((HDC)wp,nova_theme_bg());return (LRESULT)fm.background;
    case WM_PAINT:{PAINTSTRUCT ps;HDC dc=BeginPaint(h,&ps);RECT r;GetClientRect(h,&r);FillRect(dc,&r,fm.background);
        if(!fm.top_toolbar_hidden&&fm.toolbar_left_inset>scale(4)){
            RECT div={fm.toolbar_left_inset+scale(2),scale(10),fm.toolbar_left_inset+scale(3),scale(36)};
            HBRUSH border=CreateSolidBrush(nova_theme_border());
            if(border){FillRect(dc,&div,border);DeleteObject(border);}
        }
        if(!fm.top_toolbar_hidden&&fm.panes_top_offset>scale(8)){
            RECT card={scale(6),scale(46),max(scale(18),r.right-scale(6)),scale(46)+fm.panes_top_offset-scale(4)};
            nova_draw_rounded_box(dc,card,scale(10),nova_theme_bg(),nova_theme_panel(),nova_theme_border(),TRUE);
        }
        EndPaint(h,&ps);return 0;}
    case WM_ERASEBKGND:return 1;
    case WM_TIMER:if(wp==SAVE_TIMER){flush_session();return 0;}evict_views(GetTickCount64());if(IsWindowVisible(h)&&!IsIconic(GetAncestor(h,GA_ROOT)))update_status();return 0;
    case WM_SHOWWINDOW:if(wp)PostMessageW(h,WM_APP+42,0,0);return 0;
    case WM_APP+42:arrange();return 0;
    case WM_APP+41:save_session();return 0;
    case WM_CLOSE:cancel_splitter(FALSE);for(int i=0;i<4;i++)cancel_tab_drag(&fm.panes[i]);if(fm.command_window)DestroyWindow(fm.command_window);save_session();flush_session();fm.closing=TRUE;DestroyWindow(h);return 0;
    case WM_DESTROY:
        fm.closing=TRUE;KillTimer(h,1);KillTimer(h,SAVE_TIMER);
        for(int i=0;i<4;i++){for(int j=0;j<fm.panes[i].count;j++)release_tab(fm.panes[i].items[j]);fm.panes[i].count=0;}
        DeleteObject(fm.font);DeleteObject(fm.icon_font);DeleteObject(fm.background);DeleteObject(fm.panel);if(fm.input)DeleteObject(fm.input);fm.window=NULL;return 0;
    }return DefWindowProcW(h,msg,wp,lp);
}
HWND file_manager_open(HWND owner,const wchar_t *settings_directory){
    if(!IsWindow(owner)||!store_open(settings_directory))return NULL;
    if(fm.window){ShowWindow(fm.window,SW_SHOW);arrange();return fm.window;}
    ZeroMemory(&fm,sizeof(fm));fm.dpi=96;
    if(wcslen(settings_directory)+20>=MAX_PATH)return NULL;
    swprintf(fm.settings,MAX_PATH,L"%ls\\file-manager.ini",store_legacy_directory());
    if(!migrate_session())return NULL;
    if(!store_load_file_commands(&fm.commands))return NULL;
    INITCOMMONCONTROLSEX ic={sizeof(ic),ICC_WIN95_CLASSES};InitCommonControlsEx(&ic);
    WNDCLASSW wc={0};wc.hInstance=GetModuleHandleW(NULL);wc.hCursor=LoadCursorW(NULL,IDC_ARROW);wc.lpfnWndProc=manager_proc;wc.lpszClassName=FM_CLASS;RegisterClassW(&wc);
    wc.lpfnWndProc=pane_proc;wc.lpszClassName=PANE_CLASS;RegisterClassW(&wc);
    wc.lpfnWndProc=command_editor_proc;wc.lpszClassName=COMMANDS_CLASS;wc.hbrBackground=NULL;RegisterClassW(&wc);
    RECT area;GetClientRect(owner,&area);
    HWND h=CreateWindowExW(WS_EX_CONTROLPARENT,FM_CLASS,nova_text(L"NOVA 文件管理",L"NOVA File Manager"),WS_CHILD|WS_CLIPCHILDREN|WS_CLIPSIBLINGS,0,0,area.right,area.bottom,owner,NULL,wc.hInstance,NULL);
    if(h){ShowWindow(h,SW_SHOW);arrange();UpdateWindow(h);}return h;
}
BOOL file_manager_ctrl_wheel(POINT screen_pt,int delta){
    if(!fm.window||!IsWindowVisible(fm.window)||!delta)return FALSE;
    RECT wr;GetWindowRect(fm.window,&wr);
    if(!PtInRect(&wr,screen_pt))return FALSE;
    Pane *target=&fm.panes[fm.active];
    for(int i=0;i<4;i++){
        if(IsWindowVisible(fm.panes[i].window)){
            RECT pr;GetWindowRect(fm.panes[i].window,&pr);
            if(PtInRect(&pr,screen_pt)){target=&fm.panes[i];break;}
        }
    }
    Tab *t=current(target);if(!t)return FALSE;
    if((delta>0&&fm.wheel_delta<0)||(delta<0&&fm.wheel_delta>0))fm.wheel_delta=0;
    fm.wheel_delta+=delta;
    int steps=0;
    while(fm.wheel_delta>=WHEEL_DELTA){steps++;fm.wheel_delta-=WHEEL_DELTA;}
    while(fm.wheel_delta<=-WHEEL_DELTA){steps--;fm.wheel_delta+=WHEEL_DELTA;}
    if(!steps)return TRUE;
    if(t->remote&&t->host&&ssh_view_is_terminal(t->host)){
        int size=nova_terminal_font_size_value()+steps;
        if(size<NOVA_TERM_FONT_MIN)size=NOVA_TERM_FONT_MIN;
        if(size>NOVA_TERM_FONT_MAX)size=NOVA_TERM_FONT_MAX;
        if(size!=nova_terminal_font_size_value()){
            nova_terminal_font_size=size;
            ssh_view_appearance_changed(t->host,NULL);
            fm.icon_size_dirty=TRUE;
            if(!SetTimer(fm.window,SAVE_TIMER,400,NULL))flush_session();
            wchar_t msg[128];swprintf(msg,128,nova_text(L"终端字号：%d px（Ctrl+滚轮可调节）",L"Terminal font size: %d px (Ctrl+Wheel to adjust)"),size);
            status_text(msg);
        }
        return TRUE;
    }
    if(!t->remote){
        int dir=steps>0?1:-1,count=steps>0?steps:-steps;
        int size=t->icon_size>0?t->icon_size:nova_files_icon_size_value();
        for(int s=0;s<count;s++)size=nova_files_icon_step(size,dir);
        nova_files_icon_size=size;
        apply_tab_icon_size(t,size);
        fm.icon_size_dirty=TRUE;
        if(!SetTimer(fm.window,SAVE_TIMER,400,NULL))flush_session();
        wchar_t msg[128];swprintf(msg,128,nova_text(L"文件夹视图图标大小：%d px（Ctrl+滚轮可调节）",L"Files icon size: %d px (Ctrl+Wheel to adjust)"),size);
        status_text(msg);
        return TRUE;
    }
    return FALSE;
}
BOOL file_manager_message(MSG *msg){
    if(fm.command_window&&(msg->hwnd==fm.command_window||IsChild(fm.command_window,msg->hwnd))){if(!IsDialogMessageW(fm.command_window,msg)){TranslateMessage(msg);DispatchMessageW(msg);}return TRUE;}
    if(!fm.window||!IsWindowVisible(fm.window)||!(msg->hwnd==fm.window||IsChild(fm.window,msg->hwnd)))return FALSE;
    if(msg->message==WM_MOUSEWHEEL&&(GetKeyState(VK_CONTROL)&0x8000)){
        POINT pt={GET_X_LPARAM(msg->lParam),GET_Y_LPARAM(msg->lParam)};
        if(file_manager_ctrl_wheel(pt,GET_WHEEL_DELTA_WPARAM(msg->wParam)))return TRUE;
    }
    if(fm.splitter_dragging&&(msg->message==WM_KEYDOWN||msg->message==WM_SYSKEYDOWN)&&msg->wParam==VK_ESCAPE){SendMessageW(fm.window,WM_CANCELMODE,0,0);return TRUE;}
    if((msg->message==WM_KEYDOWN||msg->message==WM_SYSKEYDOWN)&&msg->wParam==VK_ESCAPE)for(int i=0;i<4;i++)if(fm.panes[i].tab_drag_armed||fm.panes[i].tab_dragging){cancel_tab_drag(&fm.panes[i]);return TRUE;}
    Pane *p=&fm.panes[fm.active];
    for(int i=0;i<4;i++)if(msg->hwnd==fm.panes[i].window||IsChild(fm.panes[i].window,msg->hwnd)){
        p=&fm.panes[i];
        /* Paint, timers and shell notifications must never steal the active pane. */
        if(msg->message==WM_KEYDOWN||msg->message==WM_SYSKEYDOWN||
           msg->message==WM_LBUTTONDOWN||msg->message==WM_RBUTTONDOWN||msg->message==WM_MBUTTONDOWN)activate(p);
        break;
    }
    Tab *t=current(p);IShellView *view=NULL;
    /* The PTY owns Ctrl+C/W/T, Tab, arrows and function keys while focused. */
    if(t&&t->remote&&t->host&&ssh_view_message(t->host,msg))return TRUE;
    if(msg->message==WM_KEYDOWN||msg->message==WM_SYSKEYDOWN){
        BOOL ctrl=(GetKeyState(VK_CONTROL)&0x8000)!=0,alt=(GetKeyState(VK_MENU)&0x8000)!=0;
        int id=0;
        if(ctrl&&msg->wParam=='L'){SetFocus(p->address);SendMessageW(p->address,EM_SETSEL,0,-1);return TRUE;}
        if(ctrl&&msg->wParam=='T')id=C_NEWTAB;
        else if(ctrl&&msg->wParam=='W')id=C_CLOSETAB;
        else if(ctrl&&msg->wParam==VK_TAB){select_tab(p,(p->selected+1)%max(p->count,1));save_session();focus_view(current(p));return TRUE;}
        else if(msg->wParam==VK_F6){RECT r[4];int n=pane_rects(fm.layout,100,100,r);p=&fm.panes[(fm.active+1)%n];activate(p);focus_view(current(p));return TRUE;}
        else if(alt&&msg->wParam==VK_LEFT)id=C_BACK;
        else if(alt&&msg->wParam==VK_RIGHT)id=C_FORWARD;
        else if(alt&&msg->wParam==VK_UP)id=C_UP;
        else if(msg->hwnd==p->address&&msg->wParam==VK_RETURN)id=C_GO;
        else if(msg->hwnd==p->address&&msg->wParam==VK_ESCAPE){if(t)SetWindowTextW(p->address,t->location);focus_view(t);return TRUE;}
        else if(msg->wParam==VK_F5)id=C_REFRESH;
        if(id){command(p,id);return TRUE;}
    }
    if(msg->message>=WM_KEYFIRST&&msg->message<=WM_KEYLAST&&t&&t->browser&&IsChild(t->host,msg->hwnd)&&SUCCEEDED(IExplorerBrowser_GetCurrentView(t->browser,&IID_IShellView,(void**)&view))){
        HRESULT hr=IShellView_TranslateAccelerator(view,msg);IShellView_Release(view);if(hr==S_OK)return TRUE;
    }
    if(!IsDialogMessageW(fm.window,msg)){TranslateMessage(msg);DispatchMessageW(msg);}return TRUE;
}
void file_manager_close(void){if(fm.window)SendMessageW(fm.window,WM_CLOSE,0,0);}
void file_manager_hide(void){if(fm.window){cancel_splitter(FALSE);for(int i=0;i<4;i++)cancel_tab_drag(&fm.panes[i]);if(fm.command_window)DestroyWindow(fm.command_window);save_session();flush_session();ShowWindow(fm.window,SW_HIDE);evict_views(GetTickCount64());}}
void file_manager_update_visibility(void){if(fm.window)arrange();}
void file_manager_set_chrome(int toolbar_left_inset, int panes_top_offset){
    if(toolbar_left_inset<0)toolbar_left_inset=0;
    if(panes_top_offset<0)panes_top_offset=0;
    if(fm.toolbar_left_inset==toolbar_left_inset&&fm.panes_top_offset==panes_top_offset)return;
    fm.toolbar_left_inset=toolbar_left_inset;
    fm.panes_top_offset=panes_top_offset;
    if(fm.window){arrange();InvalidateRect(fm.window,NULL,FALSE);}
}
void file_manager_set_top_toolbar_visible(BOOL visible){
    BOOL hidden=!visible;
    if(fm.top_toolbar_hidden==hidden)return;
    fm.top_toolbar_hidden=hidden;
    if(fm.window){arrange();InvalidateRect(fm.window,NULL,TRUE);}
}
void file_manager_set_workspace_label(const wchar_t *name){
    lstrcpynW(fm.workspace_label,name?name:L"",48);
    if(fm.window&&fm.status)update_status();
}
int file_manager_get_layout(void){return fm.layout;}
void file_manager_set_layout(int layout){
    if(!fm.window||layout<0||layout>11)return;
    fm.layout=layout;arrange();save_session();
}
const wchar_t *file_manager_layout_name(int layout){
    if(layout<0||layout>11)return L"";
    return layout_name(layout);
}
int file_manager_favorite_count(void){return fm.favorite_count;}
const wchar_t *file_manager_favorite_at(int index){
    return (index>=0&&index<fm.favorite_count)?fm.favorites[index]:L"";
}
BOOL file_manager_current_is_favorite(void){
    if(!fm.window)return FALSE;
    Tab *t=current(&fm.panes[fm.active]);
    if(!t)return FALSE;
    for(int i=0;i<fm.favorite_count;i++)if(!compare_location(t->location,fm.favorites[i]))return TRUE;
    return FALSE;
}
BOOL file_manager_navigation_tree_visible(void){return fm.navigation_tree;}
int file_manager_current_view_mode(void){
    if(!fm.window)return -1;
    Tab *t=current(&fm.panes[fm.active]);
    if(!t||t->remote)return -1;
    FOLDERVIEWMODE modes[]={FVM_DETAILS,FVM_LIST,FVM_SMALLICON,FVM_ICON,FVM_CONTENT,FVM_TILE};
    for(int i=0;i<6;i++)if(t->view_mode==modes[i])return i;
    return 0;
}
void file_manager_run_action(int action_id, int param){
    if(!fm.window)return;
    Tab *t=current(&fm.panes[fm.active]);
    switch(action_id){
    case 1:{ /* toggle favorite */
        if(!t)return;
        if(file_manager_current_is_favorite()){
            for(int i=0;i<fm.favorite_count;i++)if(!compare_location(t->location,fm.favorites[i])){
                for(int j=i;j<fm.favorite_count-1;j++)memcpy(fm.favorites[j],fm.favorites[j+1],sizeof(fm.favorites[j]));
                --fm.favorite_count;save_session();status_text(nova_text(L"已移除目录收藏。",L"Folder removed from favorites."));break;
            }
        }else{
            if(fm.favorite_count>=FAVORITE_LIMIT){status_text(nova_text(L"收藏已满（32 项）。",L"Favorites are full (32 items)."));return;}
            lstrcpynW(fm.favorites[fm.favorite_count++],t->location,LOCATION_SIZE);save_session();status_text(nova_text(L"已收藏当前目录。",L"Current folder added to favorites."));
        }
        break;
    }
    case 2:{ /* builtin place 0..3 */
        if(!t||param<0||param>3)return;
        const wchar_t *places[]={HOME,L"shell:Desktop",L"shell:Downloads",L"shell:Profile"};
        if(t->remote)add_tab(t->pane,places[param]);else navigate(t,places[param]);
        break;
    }
    case 3:{ /* custom favorite */
        if(!t||param<0||param>=fm.favorite_count)return;
        const wchar_t *target=fm.favorites[param];int64_t a=0,b=0;
        ssh_location_parse(t->location,&a,NULL);ssh_location_parse(target,&b,NULL);
        if(a!=b)add_tab(t->pane,target);else navigate(t,target);
        break;
    }
    case 4: view_menu_apply(param+1); break;
    case 5: view_menu_apply(20); break;
    case 6: command(&fm.panes[fm.active],C_SERVERS); break;
    case 7: SendMessageW(fm.window,WM_COMMAND,C_HELP,0); break;
    case 8: open_command_manager(); break;
    }
}
void file_manager_set_status(const wchar_t *text){
    if(fm.window&&fm.status&&text&&*text)status_text(text);
}
void file_manager_appearance_changed(void){
    if(!fm.window)return;
    HBRUSH next_bg=CreateSolidBrush(nova_theme_bg()),next_panel=CreateSolidBrush(nova_theme_panel()),next_input=CreateSolidBrush(nova_theme_input());
    HFONT next_font=nova_create_ui_font(fm.dpi?fm.dpi:96,14,FW_NORMAL),old_font=fm.font;
    if(next_bg){if(fm.background)DeleteObject(fm.background);fm.background=next_bg;}
    if(next_panel){if(fm.panel)DeleteObject(fm.panel);fm.panel=next_panel;}
    if(next_input){if(fm.input)DeleteObject(fm.input);fm.input=next_input;}
    if(next_font)fm.font=next_font;
    if(fm.status&&fm.font)SendMessageW(fm.status,WM_SETFONT,(WPARAM)fm.font,FALSE);
    for(int i=0;i<MANAGER_TOOLBAR_COUNT;i++)if(fm.toolbar[i]&&fm.font)SendMessageW(fm.toolbar[i],WM_SETFONT,(WPARAM)fm.font,FALSE);
    for(int i=0;i<4;i++){
        Pane *p=&fm.panes[i];
        HWND controls[]={p->tabs,p->mode_button,p->add,p->close,p->back,p->forward,p->up,p->refresh,p->cut,p->paste,p->delete_file,p->new_folder,p->navigation_menu,p->command_button,p->address,p->go};
        for(unsigned k=0;k<sizeof(controls)/sizeof(controls[0]);k++)if(controls[k]&&fm.font)SendMessageW(controls[k],WM_SETFONT,(WPARAM)fm.font,FALSE);
        for(int j=0;j<p->count;j++){
            if(p->items[j]->remote&&p->items[j]->host)ssh_view_appearance_changed(p->items[j]->host,fm.font);
            else apply_tab_icon_size(p->items[j],nova_files_icon_size_value());
        }
    }
    if(fm.command_window){
        nova_apply_window_chrome(fm.command_window);
        HWND cmd_controls[]={fm.command_list,fm.command_name_label,fm.command_name,fm.command_text_label,fm.command_text,fm.command_new,fm.command_delete,fm.command_save,fm.command_default,fm.command_close};
        for(unsigned k=0;k<sizeof(cmd_controls)/sizeof(cmd_controls[0]);k++)if(cmd_controls[k]&&fm.font)SendMessageW(cmd_controls[k],WM_SETFONT,(WPARAM)fm.font,FALSE);
        if(fm.command_list)SetWindowTheme(fm.command_list,nova_light_theme?L"Explorer":L"DarkMode_Explorer",NULL);
        RedrawWindow(fm.command_window,NULL,NULL,RDW_INVALIDATE|RDW_ERASE|RDW_ALLCHILDREN|RDW_UPDATENOW);
    }
    if(old_font&&old_font!=fm.font)DeleteObject(old_font);
    arrange();
    RedrawWindow(fm.window,NULL,NULL,RDW_INVALIDATE|RDW_ERASE|RDW_ALLCHILDREN|RDW_UPDATENOW);
}

static BOOL ensure_browser(Tab *t){
    BOOL existing=t&&(t->browser||t->host);
    if(existing)return ensure_browser_impl(t);
    NovaLogSpan span=nova_log_begin("files","view_create",0);log_tab(t,"view_requested",span.id);BOOL ok=ensure_browser_impl(t);
    return nova_log_end(span,ok,ok?0:GetLastError());
}
