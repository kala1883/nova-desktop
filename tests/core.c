#define wWinMain nova_entry
#include "../src/main.c"
#undef wWinMain
#include "../src/platform/batch_runner.h"
#include <assert.h>
#include "log_capture.h"
#include <stdlib.h>

static int dashboard_dispatch_count;
static INT_PTR dashboard_dispatch_result=42;
static HINSTANCE WINAPI dashboard_fake_execute(HWND owner,LPCWSTR verb,LPCWSTR executable,LPCWSTR parameters,LPCWSTR directory,INT show){
    wchar_t expected[MAX_PATH];assert(GetSystemDirectoryW(expected,MAX_PATH));lstrcatW(expected,L"\\taskmgr.exe");
    assert(owner==main_window&&!wcscmp(verb,L"open")&&!wcscmp(executable,expected));
    assert(!parameters&&!directory&&show==SW_SHOWNORMAL);
    dashboard_dispatch_count++;return (HINSTANCE)dashboard_dispatch_result;
}
static int monitor_test_phase;
static BOOL CALLBACK monitor_find_dialog(HWND hwnd,LPARAM lp){
    if(GetWindow(hwnd,GW_OWNER)==main_window&&GetDlgItem(hwnd,MD_LIST)){*(HWND*)lp=hwnd;return FALSE;}return TRUE;
}
static VOID CALLBACK monitor_test_timer(HWND unused,UINT message,UINT_PTR timer,DWORD time){
    (void)unused;(void)message;(void)time;
    HWND dialog=NULL;EnumThreadWindows(GetCurrentThreadId(),monitor_find_dialog,(LPARAM)&dialog);if(!dialog)return;
    KillTimer(NULL,timer);monitor_test_phase++;
    SendDlgItemMessageW(dialog,MD_LIST,LB_SETCURSEL,MON_GPU,0);
    SendMessageW(dialog,WM_COMMAND,MAKEWPARAM(MD_LIST,LBN_SELCHANGE),(LPARAM)GetDlgItem(dialog,MD_LIST));
    SendMessageW(dialog,WM_COMMAND,MAKEWPARAM(MD_UP,BN_CLICKED),(LPARAM)GetDlgItem(dialog,MD_UP));
    SendMessageW(GetDlgItem(dialog,MD_ATTR+1),BM_CLICK,0,0);
    SendDlgItemMessageW(dialog,MD_COLUMNS,CB_SETCURSEL,2,0);
    SetDlgItemInt(dialog,MD_INTERVAL,1750,FALSE);
    SendMessageW(dialog,WM_COMMAND,monitor_test_phase==1?IDCANCEL:IDOK,0);
}
static void test_monitor_settings(HWND window){
    MonitorConfig previous=monitor;monitor_test_phase=0;
    UINT_PTR timer=SetTimer(NULL,0,10,monitor_test_timer);assert(timer);
    SendMessageW(window,WM_COMMAND,ID_MONITOR_SETTINGS,0);KillTimer(NULL,timer);
    assert(monitor_test_phase==1&&!memcmp(&previous,&monitor,sizeof(monitor)));
    timer=SetTimer(NULL,0,10,monitor_test_timer);assert(timer);
    SendMessageW(window,WM_COMMAND,ID_MONITOR_SETTINGS,0);KillTimer(NULL,timer);
    assert(monitor_test_phase==2&&monitor.interval==1750&&monitor.columns==3);
    assert(monitor.order[2]==MON_GPU&&(monitor.mask[MON_GPU]&2));
    MonitorConfig saved=monitor;monitor=previous;monitor_load();assert(!memcmp(&saved,&monitor,sizeof(monitor)));
    update_dashboard_description();assert(wcsstr(dashboard_description,L"GPU")&&wcsstr(dashboard_description,L"温度"));
    monitor=previous;assert(monitor_save());KillTimer(window,STATS_TIMER);SetTimer(window,STATS_TIMER,monitor.interval,NULL);layout_controls();update_dashboard_description();
    puts("PASS hardware monitor native settings dialog cancel/save, multi-attribute selection, order, columns, custom interval and persisted reload");
}
static void test_monitor_native_temperature(void){
    struct {NovaTempHeader header;NovaTempInfo info[3];} fixture={0};
    fixture.header.version=sizeof(NovaTempHeader);fixture.header.size=sizeof(fixture);fixture.header.count=3;
    fixture.info[0].temperature=46;fixture.info[1].temperature=47;fixture.info[2].temperature=-32768;
    assert(monitor_disk_temp_parse((const BYTE*)&fixture,sizeof(fixture))==47);
    assert(monitor_disk_temp_parse((const BYTE*)&fixture,sizeof(NovaTempHeader)-1)<0);
    fixture.header.count=4;assert(monitor_disk_temp_parse((const BYTE*)&fixture,sizeof(fixture))<0);
    fixture.header.count=3;fixture.header.size=sizeof(fixture)+1;assert(monitor_disk_temp_parse((const BYTE*)&fixture,sizeof(fixture))<0);
    puts("PASS native storage temperature descriptor, max sensor, sentinel and malformed bounds");
}
static void test_monitor_detail_hover(void){
    RECT r,a,b;GetClientRect(system_dashboard,&r);
    assert(monitor_cell(0,r.right,r.bottom,&a)&&monitor_cell(1,r.right,r.bottom,&b));
    LPARAM p=MAKELPARAM((a.left+a.right)/2,(a.top+a.bottom)/2),q=MAKELPARAM((b.left+b.right)/2,(b.top+b.bottom)/2);
    HWND focus=GetFocus();
    TOOLINFOW info={0};info.cbSize=sizeof(info);info.hwnd=main_window;info.uId=(UINT_PTR)system_dashboard;info.uFlags=TTF_IDISHWND;
    assert(!SendMessageW(tooltip,TTM_GETTOOLINFOW,0,(LPARAM)&info));
    SendMessageW(system_dashboard,WM_MOUSEMOVE,0,p);
    int kind=monitor_kind_at(0);
    assert(monitor_hover_kind==kind&&IsWindowVisible(monitor_detail)&&GetFocus()==focus);
    HWND detail=monitor_detail;RECT before,after;GetWindowRect(detail,&before);
    for(int attr=0;attr<monitor_attrs[kind];attr++)assert(wcsstr(monitor_detail_description,monitor_attr(kind,attr)));
    SendMessageW(system_dashboard,WM_MOUSEMOVE,0,p);update_dashboard_description();
    GetWindowRect(detail,&after);assert(EqualRect(&before,&after)&&detail==monitor_detail&&IsWindowVisible(detail));
    SendMessageW(system_dashboard,WM_MOUSEMOVE,0,q);
    assert(monitor_hover_kind==monitor_kind_at(1)&&detail==monitor_detail&&IsWindowVisible(detail));
    assert(!wcsncmp(monitor_detail_description,monitor_name(monitor_kind_at(1)),wcslen(monitor_name(monitor_kind_at(1)))));
    SendMessageW(system_dashboard,WM_MOUSELEAVE,0,0);assert(monitor_hover_kind<0&&!IsWindowVisible(detail));
    SendMessageW(system_dashboard,WM_MOUSEMOVE,0,p);assert(IsWindowVisible(detail));
    SendMessageW(system_dashboard,WM_LBUTTONDOWN,MK_LBUTTON,p);assert(!IsWindowVisible(detail));
    SendMessageW(system_dashboard,WM_CANCELMODE,0,0);assert(monitor_drag_from<0);
    if(GetEnvironmentVariableW(L"NOVA_TEST_CAPTURE",NULL,0)){
        SendMessageW(system_dashboard,WM_MOUSEMOVE,0,p);UpdateWindow(detail);
        SendMessageW(system_dashboard,WM_MOUSELEAVE,0,0);
    }
    puts("PASS hardware-specific full hover readings, stable window, no native tooltip, no focus theft, leave and drag hide");
}
static void test_monitor_detail_over_files(void){
    assert(files_page&&IsWindowVisible(files_view));
    RECT r,cell;GetClientRect(system_dashboard,&r);assert(monitor_cell(0,r.right,r.bottom,&cell));
    LPARAM point=MAKELPARAM((cell.left+cell.right)/2,(cell.top+cell.bottom)/2);
    HWND focus=GetFocus();
    SendMessageW(system_dashboard,WM_MOUSEMOVE,0,point);
    HWND detail=monitor_detail;
    assert(IsWindowVisible(detail)&&GetFocus()==focus);
    /* A sibling child cannot reliably overlay embedded native Shell descendants.
       Require an owned top-level popup and inspect real top-level z-order. */
    assert((GetWindowLongPtrW(detail,GWL_STYLE)&WS_POPUP)&&!(GetWindowLongPtrW(detail,GWL_STYLE)&WS_CHILD));
    assert(GetAncestor(detail,GA_ROOT)==detail&&GetWindow(detail,GW_OWNER)==main_window);
    assert((GetWindowLongPtrW(detail,GWL_EXSTYLE)&WS_EX_NOACTIVATE)&&!(GetWindowLongPtrW(detail,GWL_EXSTYLE)&WS_EX_TOPMOST));
    RECT popup,files,overlap;GetWindowRect(detail,&popup);GetWindowRect(files_view,&files);
    assert(IntersectRect(&overlap,&popup,&files));
    HWND next=detail;while(next&&next!=main_window)next=GetWindow(next,GW_HWNDNEXT);assert(next==main_window);
    RedrawWindow(files_view,NULL,NULL,RDW_INVALIDATE|RDW_ALLCHILDREN|RDW_UPDATENOW);
    update_dashboard_description();
    next=detail;while(next&&next!=main_window)next=GetWindow(next,GW_HWNDNEXT);
    assert(next==main_window&&IsWindowVisible(detail)&&GetFocus()==focus);
    RECT after;GetWindowRect(detail,&after);assert(EqualRect(&popup,&after));
    SendMessageW(system_dashboard,WM_MOUSELEAVE,0,0);assert(!IsWindowVisible(detail));
    puts("PASS owned hardware popup overlaps actual embedded file manager, stays above owner after repaint and does not activate or become topmost");
}
static void test_monitor_hold_drag(void){
    MonitorConfig previous=monitor;
    int first=monitor.order[0],second=monitor.order[1];
    assert(monitor.mask[first]&&monitor.mask[second]&&monitor_count()>=2);
    RECT r,a,b;GetClientRect(system_dashboard,&r);
    assert(monitor_cell(0,r.right,r.bottom,&a)&&monitor_cell(1,r.right,r.bottom,&b));
    LPARAM p=MAKELPARAM((a.left+a.right)/2,(a.top+a.bottom)/2),q=MAKELPARAM((b.left+b.right)/2,(b.top+b.bottom)/2);
    task_manager_execute=dashboard_fake_execute;dashboard_dispatch_count=0;
    SendMessageW(system_dashboard,WM_LBUTTONDOWN,MK_LBUTTON,p);
    assert(monitor_drag_from==0&&!monitor_dragging);
    SendMessageW(system_dashboard,WM_LBUTTONUP,0,p);
    assert(dashboard_dispatch_count==1&&!monitor_dragging&&monitor_drag_from<0);
    SendMessageW(system_dashboard,WM_LBUTTONDOWN,MK_LBUTTON,p);
    SendMessageW(system_dashboard,WM_MOUSEMOVE,MK_LBUTTON,q);
    SendMessageW(system_dashboard,WM_TIMER,MONITOR_DRAG_TIMER,0);
    SendMessageW(system_dashboard,WM_LBUTTONUP,0,q);
    assert(dashboard_dispatch_count==1&&!memcmp(&previous,&monitor,sizeof(monitor)));
    SendMessageW(system_dashboard,WM_LBUTTONDOWN,MK_LBUTTON,p);
    SendMessageW(system_dashboard,WM_TIMER,MONITOR_DRAG_TIMER,0);
    assert(monitor_dragging);
    SendMessageW(system_dashboard,WM_MOUSEMOVE,MK_LBUTTON,q);
    assert(monitor_drag_to==1);
    SendMessageW(system_dashboard,WM_LBUTTONUP,0,q);
    assert(!monitor_dragging&&dashboard_dispatch_count==1&&monitor.order[0]==second&&monitor.order[1]==first);
    MonitorConfig saved=monitor;monitor=previous;monitor_load();assert(!memcmp(&saved,&monitor,sizeof(monitor)));
    SendMessageW(system_dashboard,WM_LBUTTONDOWN,MK_LBUTTON,p);
    SendMessageW(system_dashboard,WM_TIMER,MONITOR_DRAG_TIMER,0);
    SendMessageW(system_dashboard,WM_KEYDOWN,VK_ESCAPE,0);
    assert(!monitor_dragging&&monitor_drag_from<0&&!memcmp(&saved,&monitor,sizeof(monitor)));
    SendMessageW(system_dashboard,WM_LBUTTONDOWN,MK_LBUTTON,p);
    SendMessageW(system_dashboard,WM_TIMER,MONITOR_DRAG_TIMER,0);
    SendMessageW(system_dashboard,WM_LBUTTONUP,0,MAKELPARAM(-1,-1));
    assert(!memcmp(&saved,&monitor,sizeof(monitor))&&dashboard_dispatch_count==1);
    monitor=previous;assert(monitor_save());update_dashboard_description();
    task_manager_execute=ShellExecuteW;
    puts("PASS monitor hold drag, short click, threshold, cancel, outside drop and persisted order");
}
/* Workspace bar drag replaced by Clover menu workspace ordering; verify workspace_reorder & stable IDs directly. */
static void test_workspace_display_order(void){
    int selected=active_space;long long first=spaces[1].id,second=spaces[2].id;
    assert(workspace_reorder(1,2));
    assert(workspace_at_row(1)==2&&workspace_at_row(2)==1&&active_space==selected&&spaces[1].id==first&&spaces[2].id==second);
    wchar_t saved[256];assert(store_get(L"app",L"Nova",L"WorkspaceDisplayOrder",L"",saved,256)&&*saved);
    int before=spaces[selected].app_count;moved_item(0,0,-1,NULL);assert(spaces[selected].app_count==before);
    assert(workspace_reorder(2,1)&&workspace_at_row(1)==1&&workspace_at_row(2)==2&&active_space==selected);
    puts("PASS workspace display reorder, stable identity/selection, persisted display order and protected Files drop mapping");
}
static HANDLE batch_gate,batch_cancel;
static volatile LONG batch_calls;
static int batch_parallel,batch_cancel_after_first;
static BOOL batch_fake_execute(const wchar_t *command,const wchar_t *directory,HANDLE cancel,DWORD *code,DWORD *error,wchar_t *output,DWORD output_capacity){
    (void)cancel;if(output&&output_capacity)output[0]=0;
    assert(!wcscmp(command,directory[0]==L'B'?L"second command":L"fake command"));
    LONG call=InterlockedIncrement(&batch_calls);
    if(batch_parallel){if(call==3)SetEvent(batch_gate);assert(WaitForSingleObject(batch_gate,5000)==WAIT_OBJECT_0);}
    else assert(directory[0]==L'A'+call-1);
    if(batch_cancel_after_first)SetEvent(batch_cancel);
    *code=directory[0]==L'B'?7:0;*error=0;return TRUE;
}
static void test_batch_modes(void){
    BatchTask value={0};lstrcpyW(value.command,L"fake command");
    assert(batch_task_add_directory(&value,L"A")==1);assert(batch_task_add_directory(&value,L"B")==1);assert(batch_task_add_directory(&value,L"C")==1);
    lstrcpyW(value.commands[1],L"second command");
    batch_gate=CreateEventW(NULL,TRUE,FALSE,NULL);batch_cancel=CreateEventW(NULL,TRUE,FALSE,NULL);assert(batch_gate&&batch_cancel);
    BatchResult result=batch_runner_task(&value,batch_cancel,NULL,NULL,batch_fake_execute);
    assert(batch_calls==3&&result.success==2&&result.failed==1&&!result.skipped);
    batch_calls=0;batch_parallel=1;value.mode=BATCH_PARALLEL;
    result=batch_runner_task(&value,batch_cancel,NULL,NULL,batch_fake_execute);
    assert(batch_calls==3&&result.success==2&&result.failed==1&&!result.skipped);
    batch_calls=0;batch_parallel=0;batch_cancel_after_first=1;value.mode=BATCH_SEQUENTIAL;
    result=batch_runner_task(&value,batch_cancel,NULL,NULL,batch_fake_execute);
    assert(batch_calls==1&&result.success==1&&result.skipped==2&&!result.failed);
    batch_calls=0;value.mode=BATCH_PARALLEL;
    result=batch_runner_task(&value,batch_cancel,NULL,NULL,batch_fake_execute);
    assert(batch_calls==0&&result.skipped==3);
    CloseHandle(batch_gate);CloseHandle(batch_cancel);
    puts("PASS sequential order, concurrent start barrier, failure accounting and pending cancellation (fake commands)");
}

static void capture_batch(HWND target,const wchar_t *path){
    RECT r;GetWindowRect(target,&r);int width=r.right-r.left,height=r.bottom-r.top;
    HDC dc=GetDC(target),memory=CreateCompatibleDC(dc);BITMAPINFO info={0};
    info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);info.bmiHeader.biWidth=width;info.bmiHeader.biHeight=-height;info.bmiHeader.biPlanes=1;info.bmiHeader.biBitCount=32;
    void *bits=NULL;HBITMAP bitmap=CreateDIBSection(dc,&info,DIB_RGB_COLORS,&bits,NULL,0);assert(bitmap&&bits);
    HGDIOBJ previous=SelectObject(memory,bitmap);RedrawWindow(target,NULL,NULL,RDW_INVALIDATE|RDW_ERASE|RDW_ALLCHILDREN|RDW_UPDATENOW);if(target==system_dashboard){
        /* Owner-drawn BUTTON does not implement PrintWindow; use its real parent draw callback. */
        DRAWITEMSTRUCT draw={0};draw.CtlType=ODT_BUTTON;draw.CtlID=ID_SYSTEM_DASHBOARD;draw.itemAction=ODA_DRAWENTIRE;
        draw.hwndItem=target;draw.hDC=memory;GetClientRect(target,&draw.rcItem);
        assert(SendMessageW(GetParent(target),WM_DRAWITEM,ID_SYSTEM_DASHBOARD,(LPARAM)&draw));
    }else assert(PrintWindow(target,memory,0));
    BITMAPFILEHEADER header={0};header.bfType=0x4d42;header.bfOffBits=sizeof(header)+sizeof(info.bmiHeader);header.bfSize=header.bfOffBits+(DWORD)(width*height*4);
    HANDLE file=CreateFileW(path,GENERIC_WRITE,0,NULL,CREATE_ALWAYS,0,NULL);assert(file!=INVALID_HANDLE_VALUE);DWORD written;
    assert(WriteFile(file,&header,sizeof(header),&written,NULL));assert(WriteFile(file,&info.bmiHeader,sizeof(info.bmiHeader),&written,NULL));assert(WriteFile(file,bits,(DWORD)(width*height*4),&written,NULL));CloseHandle(file);
    SelectObject(memory,previous);DeleteObject(bitmap);DeleteDC(memory);ReleaseDC(target,dc);
}

static void wait_batch_idle(void){
    ULONGLONG deadline=GetTickCount64()+10000;
    while(batch_tasks_busy()&&GetTickCount64()<deadline){MSG event;while(PeekMessageW(&event,NULL,0,0,PM_REMOVE)){TranslateMessage(&event);DispatchMessageW(&event);}Sleep(1);}
    assert(!batch_tasks_busy());
}
static void wait_batch_row(HWND steps,int row,const wchar_t *expected){
    ULONGLONG deadline=GetTickCount64()+10000;wchar_t status[1200];
    do{
        MSG event;while(PeekMessageW(&event,NULL,0,0,PM_REMOVE)){TranslateMessage(&event);DispatchMessageW(&event);}
        ListView_GetItemText(steps,row,2,status,1200);if(wcsstr(status,expected))return;
        Sleep(1);
    }while(GetTickCount64()<deadline);
    assert(!"Timed out waiting for subtask status");
}

static void test_subtask_reorder(HWND steps){
    RECT first,last;assert(ListView_GetItemRect(steps,0,&first,LVIR_BOUNDS));assert(ListView_GetItemRect(steps,1,&last,LVIR_BOUNDS));
    LPARAM down=MAKELPARAM(20,(last.top+last.bottom)/2),up=MAKELPARAM(20,first.top+1);
    wchar_t folder[BATCH_DIRECTORY_CAP],command[BATCH_COMMAND_CAP],status[1200],value[1200];
    ListView_GetItemText(steps,1,0,folder,BATCH_DIRECTORY_CAP);ListView_GetItemText(steps,1,1,command,BATCH_COMMAND_CAP);ListView_GetItemText(steps,1,2,status,1200);
    for(int cancel=0;cancel<4;cancel++){
        SendMessageW(steps,WM_LBUTTONDOWN,MK_LBUTTON,down);assert(GetCapture()==steps);
        if(cancel)SendMessageW(steps,WM_TIMER,7801,0); /* A short click must not reorder. */
        SendMessageW(steps,WM_MOUSEMOVE,MK_LBUTTON,up);
        if(cancel==1)SendMessageW(steps,WM_KEYDOWN,VK_ESCAPE,0);
        if(cancel==2)ReleaseCapture();
        SendMessageW(steps,WM_LBUTTONUP,0,cancel==3?MAKELPARAM(-10,-10):up);
        assert(GetCapture()!=steps);ListView_GetItemText(steps,1,0,value,1200);assert(!wcscmp(value,folder));
    }
    SendMessageW(steps,WM_LBUTTONDOWN,MK_LBUTTON,down);SendMessageW(steps,WM_TIMER,7801,0);
    SendMessageW(steps,WM_MOUSEMOVE,MK_LBUTTON,up);SendMessageW(steps,WM_LBUTTONUP,0,up);
    assert(ListView_GetNextItem(steps,-1,LVNI_SELECTED)==0);
    ListView_GetItemText(steps,0,0,value,1200);assert(!wcscmp(value,folder));
    ListView_GetItemText(steps,0,2,value,1200);assert(!wcscmp(value,status));
    BatchTaskList *saved=calloc(1,sizeof(*saved));assert(saved&&store_load_batch_tasks(saved));
    assert(!wcscmp(saved->tasks[0].directories[0],folder)&&!wcscmp(batch_task_command(&saved->tasks[0],0),command));free(saved);
    /* Restore the original order, exercising a downward drop after the last row. */
    SendMessageW(steps,WM_LBUTTONDOWN,MK_LBUTTON,up);SendMessageW(steps,WM_TIMER,7801,0);
    SendMessageW(steps,WM_LBUTTONUP,0,MAKELPARAM(20,last.bottom-1));
    assert(ListView_GetNextItem(steps,-1,LVNI_SELECTED)==1);
    ListView_GetItemText(steps,1,0,value,1200);assert(!wcscmp(value,folder));
    ListView_GetItemText(steps,1,2,value,1200);assert(!wcscmp(value,status));
    puts("PASS subtask hold-drag order persists with commands/results, short clicks and cancelled drags preserve order");
}

int wmain(int argc,wchar_t **argv) {
    wchar_t tempdir[MAX_PATH],dir[MAX_PATH],path[MAX_PATH],command[MAX_PATH+40];
    GetTempPathW(MAX_PATH,tempdir);swprintf(dir,MAX_PATH,L"%lsnova-test-%lu",tempdir,GetCurrentProcessId());
    assert(CreateDirectoryW(dir,NULL));assert(nova_log_init(dir));swprintf(config_path,MAX_PATH,L"%ls\\config.ini",dir);
    WritePrivateProfileStringW(L"Fixture",L"Preserve",L"legacy",config_path);
    defaults();lstrcpyW(spaces[0].name,L"中文工作区 演示");active_space=2;prefer_pin=TRUE;sidebar_collapsed=TRUE;
    assert(save_config());ZeroMemory(spaces,sizeof(spaces));active_space=0;prefer_pin=FALSE;load_config();
    assert(lstrcmpW(spaces[0].name,L"目录")==0&&active_space==2&&prefer_pin&&sidebar_collapsed);
    assert(spaces[0].app_count==0);puts("PASS fixed directory workspace, UTF-16 config, pin and sidebar preferences");
    space_count=5;ZeroMemory(&spaces[4],sizeof(spaces[4]));spaces[4].items_loaded=1;lstrcpyW(spaces[4].name,L"??? 5");
    assert(repair_workspace_name(4)&&lstrcmpW(spaces[4].name,L"工作区 5")==0);assert(save_config());
    ZeroMemory(spaces,sizeof(spaces));load_config();assert(space_count==5&&lstrcmpW(spaces[4].name,L"工作区 5")==0);
    puts("PASS legacy numbered placeholder repaired in SQLite data");
    store_set_int(L"app",L"Nova",L"Active",-5);load_config();assert(active_space==0);
    puts("PASS malformed active workspace bounded");
    assert(store_set_int(L"app",L"Nova",L"Language",1));nova_english=FALSE;load_config();
    assert(nova_english&&!lstrcmpW(nova_text(L"中文",L"English"),L"English"));
    nova_english=FALSE;assert(store_set_int(L"app",L"Nova",L"Language",0));
    sidebar_collapsed=FALSE;assert(save_config());
    puts("PASS persisted Simplified Chinese / English language preference");
    assert(store_set_int(L"app",L"Nova",L"LightTheme",1)&&store_set_int(L"app",L"Nova",L"ColorMode",NOVA_COLOR_LIGHT));nova_light_theme=FALSE;load_config();
    assert(nova_light_theme&&nova_theme_bg()!=RGB(14,19,29)&&nova_theme_text()!=RGB(236,241,249));
    assert(nova_theme_bg()!=RGB(255,255,255)&&nova_theme_popup()!=RGB(255,255,255));
    NovaTokens apple_light_tok=nova_tokens_for(NOVA_THEME_APPLE,TRUE,NOVA_ACCENT_DEFAULT,NOVA_DENSITY_STANDARD,TRUE,TRUE);
    NovaTokens apple_dark_tok=nova_tokens_for(NOVA_THEME_APPLE,FALSE,NOVA_ACCENT_DEFAULT,NOVA_DENSITY_STANDARD,TRUE,TRUE);
    assert(apple_light_tok.is_apple&&apple_light_tok.bg!=RGB(255,255,255)&&apple_light_tok.popup!=RGB(255,255,255));
    assert(apple_light_tok.pane_header!=apple_light_tok.panel&&apple_dark_tok.pane_header!=apple_dark_tok.panel);
    assert(apple_dark_tok.panel==RGB(32,32,32));
    COLORREF light_net=nova_theme_monitor_color(MON_NET);
    nova_light_theme=FALSE;assert(light_net!=nova_theme_monitor_color(MON_NET));
    nova_theme_style=NOVA_THEME_APPLE;nova_color_mode=NOVA_COLOR_LIGHT;nova_light_theme=TRUE;
    nova_accent_preset=NOVA_ACCENT_INDIGO;nova_ui_density=NOVA_DENSITY_COMPACT;
    dock_cfg.max_scale_pct=180;dock_cfg.edge_zone=80;dock_cfg.scroll_speed=640;dock_cfg.label_mode=NOVA_DOCK_LABEL_ALWAYS;
    lstrcpyW(nova_font_family,L"Segoe UI");nova_font_size=18;nova_font_medium=TRUE;
    lstrcpyW(nova_terminal_font_family,L"Courier New");nova_terminal_font_size=16;
    nova_workspace_icon_size=48;nova_files_icon_size=48;
    assert(save_config());
    nova_theme_style=NOVA_THEME_CLASSIC;nova_color_mode=NOVA_COLOR_DARK;nova_light_theme=FALSE;
    dock_cfg=nova_dock_default_config();
    lstrcpyW(nova_font_family,L"");nova_font_size=0;nova_font_medium=FALSE;
    lstrcpyW(nova_terminal_font_family,L"");nova_terminal_font_size=0;
    nova_workspace_icon_size=0;nova_files_icon_size=0;
    load_config();
    assert(nova_theme_style==NOVA_THEME_APPLE&&nova_color_mode==NOVA_COLOR_LIGHT&&nova_light_theme);
    assert(nova_accent_preset==NOVA_ACCENT_INDIGO&&nova_ui_density==NOVA_DENSITY_COMPACT);
    assert(dock_cfg.max_scale_pct==180&&dock_cfg.edge_zone==80&&dock_cfg.scroll_speed==640&&dock_cfg.label_mode==NOVA_DOCK_LABEL_ALWAYS);
    assert(!lstrcmpW(nova_font_family,L"Segoe UI")&&nova_font_size==18&&nova_font_medium);
    assert(!lstrcmpW(nova_terminal_font_family,L"Courier New")&&nova_terminal_font_size==16);
    assert(nova_workspace_icon_size==48&&nova_files_icon_size==48);
    nova_theme_style=NOVA_THEME_CLASSIC;nova_color_mode=NOVA_COLOR_DARK;nova_light_theme=FALSE;
    nova_accent_preset=NOVA_ACCENT_DEFAULT;nova_ui_density=NOVA_DENSITY_STANDARD;
    dock_cfg=nova_dock_default_config();
    lstrcpyW(nova_font_family,NOVA_FONT_FAMILY_DEFAULT);nova_font_size=NOVA_UI_FONT_DEFAULT;nova_font_medium=FALSE;
    lstrcpyW(nova_terminal_font_family,NOVA_TERM_FONT_FAMILY_DEFAULT);nova_terminal_font_size=NOVA_TERM_FONT_DEFAULT;
    nova_workspace_icon_size=NOVA_WORKSPACE_ICON_DEFAULT;nova_files_icon_size=NOVA_FILES_ICON_DEFAULT;
    assert(save_config());
    puts("PASS persisted Classic / Apple theme, Dock settings, font/size, and workspace/files icon size preferences");
    active_space=3;assert(ensure_items(3));spaces[3].app_count=0;
    swprintf(path,MAX_PATH,L"%ls\\启动文件.cmd",dir);
    HANDLE f=CreateFileW(path,GENERIC_WRITE,0,NULL,CREATE_NEW,0,NULL);assert(f!=INVALID_HANDLE_VALUE);CloseHandle(f);
    assert(insert_path(path)==1);assert(insert_path(path)==0);assert(insert_path(dir)==1);
    assert(insert_path(L"Z:\\NOVA_DOES_NOT_EXIST_1735.exe")==-1);
    assert(spaces[3].app_count==2&&spaces[0].app_count==0);
    spaces[3].app_count=MAX_APPS;assert(insert_path(config_path)==-2);spaces[3].app_count=2;
    assert(contains(L"PowerShell",L"shell")&&contains(L"中文文件",L"文件")&&!contains(L"abc",L"xyz"));
    puts("PASS file/folder import, duplicate, limit, workspace isolation, search");
    test_mode=TRUE;test_launch_count=0;launch_workspace();test_mode=FALSE;
    assert(test_launch_count==spaces[3].app_count&&!bulk_launch_running);
    puts("PASS bulk launch opens every snapshot item exactly once");
    assert(startup_command(command,MAX_PATH+40));assert(command[0]==L'"');assert(wcsstr(command,L"\" --startup"));
    puts("PASS quoted startup command; user registry untouched");
    DWORD saved_path_size=GetEnvironmentVariableW(L"PATH",NULL,0);wchar_t *saved_path=saved_path_size?malloc((size_t)saved_path_size*sizeof(wchar_t)):NULL;
    if(saved_path)GetEnvironmentVariableW(L"PATH",saved_path,saved_path_size);
    wchar_t old_directory[MAX_PATH],fake_git[MAX_PATH],found_git[MAX_PATH];GetCurrentDirectoryW(MAX_PATH,old_directory);swprintf(fake_git,MAX_PATH,L"%ls\\git.exe",dir);
    f=CreateFileW(fake_git,GENERIC_WRITE,0,NULL,CREATE_NEW,0,NULL);assert(f!=INVALID_HANDLE_VALUE);CloseHandle(f);assert(SetCurrentDirectoryW(dir));assert(SetEnvironmentVariableW(L"PATH",L"."));
    DWORD find_error=0;assert(!batch_runner_find_git(found_git,MAX_PATH,&find_error)&&find_error==ERROR_FILE_NOT_FOUND);assert(SetEnvironmentVariableW(L"PATH",dir));assert(batch_runner_find_git(found_git,MAX_PATH,&find_error)&&!lstrcmpiW(found_git,fake_git));
    assert(SetCurrentDirectoryW(old_directory));assert(SetEnvironmentVariableW(L"PATH",saved_path));free(saved_path);assert(DeleteFileW(fake_git));
    puts("PASS Git executable resolution ignores relative PATH entries and never executes the test file");
    DWORD command_exit=0,command_error=0;wchar_t command_output[BATCH_OUTPUT_CAP];
    assert(batch_runner_command(L"echo actionable failure 1>&2 & exit /b 17",dir,NULL,&command_exit,&command_error,command_output,BATCH_OUTPUT_CAP)&&command_exit==17&&command_error==0&&wcsstr(command_output,L"actionable failure"));
    assert(batch_runner_command(L"for /L %i in (1,1,2000) do @echo output-%i",dir,NULL,&command_exit,&command_error,command_output,BATCH_OUTPUT_CAP)&&command_exit==0&&wcsstr(command_output,L"output-2000"));
    assert(batch_runner_command(L"ver >nul && exit /b 0",dir,NULL,&command_exit,&command_error,command_output,BATCH_OUTPUT_CAP)&&command_exit==0);
    HANDLE command_cancel=CreateEventW(NULL,TRUE,TRUE,NULL);assert(command_cancel);
    ULONGLONG cancel_started=GetTickCount64();
    assert(!batch_runner_command(L"ping -n 30 127.0.0.1 >nul",dir,command_cancel,&command_exit,&command_error,command_output,BATCH_OUTPUT_CAP)&&command_error==ERROR_CANCELLED&&GetTickCount64()-cancel_started<5000);
    CloseHandle(command_cancel);
    puts("PASS configurable cmd commands, captured failure output, exit codes and active cancellation in isolated folder");
    test_batch_modes();
    /* Real WM_DROPFILES payload through production handler, using isolated config. */
    size_t bytes=sizeof(DROPFILES)+(wcslen(path)+2)*sizeof(wchar_t);
    HGLOBAL memory=GlobalAlloc(GHND,bytes);DROPFILES *drop=GlobalLock(memory);drop->pFiles=sizeof(DROPFILES);drop->fWide=TRUE;
    wcscpy((wchar_t*)((BYTE*)drop+sizeof(DROPFILES)),path);GlobalUnlock(memory);
    spaces[3].app_count=0;handle_drop((HDROP)memory);assert(spaces[3].app_count==1);
    load_config();assert(spaces[3].app_count==1);puts("PASS HDROP import and persisted launch path");
    /* Registry redirection verifies enable/disable without changing real startup. */
    wchar_t regpath[100];swprintf(regpath,100,L"Software\\NovaDesktopTest-%lu",GetCurrentProcessId());
    HKEY isolated;assert(RegCreateKeyExW(HKEY_CURRENT_USER,regpath,0,NULL,0,KEY_ALL_ACCESS,NULL,&isolated,NULL)==ERROR_SUCCESS);
    assert(RegOverridePredefKey(HKEY_CURRENT_USER,isolated)==ERROR_SUCCESS);
    assert(!read_startup());startup_enabled=FALSE;toggle_startup();assert(read_startup());toggle_startup();assert(!read_startup());
    assert(RegOverridePredefKey(HKEY_CURRENT_USER,NULL)==ERROR_SUCCESS);RegCloseKey(isolated);RegDeleteTreeW(HKEY_CURRENT_USER,regpath);
    puts("PASS startup enable/disable in isolated registry (real startup unchanged)");
    if(argc>1&&(lstrcmpW(argv[1],L"--desktop")==0||lstrcmpW(argv[1],L"--interactions")==0)){
        test_mode=TRUE;prefer_pin=FALSE;SetProcessDPIAware();OleInitialize(NULL);
        INITCOMMONCONTROLSEX ic={sizeof(ic),ICC_LISTVIEW_CLASSES|ICC_STANDARD_CLASSES};InitCommonControlsEx(&ic);
        background=CreateSolidBrush(BG);panel_brush=CreateSolidBrush(PANEL);
        WNDCLASSEXW wc={0};wc.cbSize=sizeof(wc);wc.hInstance=GetModuleHandleW(NULL);wc.lpfnWndProc=window_proc;wc.lpszClassName=L"NovaDesktopIntegrationTest";
        assert(LoadImageW(wc.hInstance,MAKEINTRESOURCEW(IDI_NOVA),IMAGE_ICON,32,32,LR_SHARED));
        assert(RegisterClassExW(&wc));
        HDC test_dc=GetDC(NULL);dpi=GetDeviceCaps(test_dc,LOGPIXELSX);ReleaseDC(NULL,test_dc);
        HWND window=CreateWindowExW(WS_EX_CONTROLPARENT,wc.lpszClassName,L"NOVA integration test",WS_POPUP|WS_THICKFRAME|WS_MINIMIZEBOX|WS_MAXIMIZEBOX|WS_SYSMENU|WS_CLIPCHILDREN,100,100,px(1100),px(760),NULL,NULL,wc.hInstance,NULL);
        assert(window);ShowWindow(window,SW_SHOWNOACTIVATE);RECT before,after;GetWindowRect(window,&before);
        if(lstrcmpW(argv[1],L"--desktop")==0){
        assert(set_pinned(TRUE)&&pinned&&!GetParent(window));
        unsigned painted_before=paint_generation;assert(set_desktop_mode(TRUE));
        assert(desktop_mode&&!GetParent(window)&&IsWindowVisible(window)&&paint_generation>painted_before);
        assert(!pinned&&!(GetWindowLongPtrW(window,GWL_STYLE)&WS_CHILD));assert(!(GetWindowLongPtrW(window,GWL_EXSTYLE)&WS_EX_TOPMOST));assert(GetWindowLongPtrW(window,GWL_EXSTYLE)&WS_EX_TOOLWINDOW);
        assert(set_desktop_mode(FALSE));assert(!desktop_mode&&!GetParent(window));
        GetWindowRect(window,&after);assert(EqualRect(&before,&after));
        }
        else assert(set_pinned(FALSE));
        assert(!GetDlgItem(window,ID_STARTUP)&&!GetDlgItem(window,ID_RENAME)&&!GetDlgItem(window,ID_DELETE));
        assert(!GetDlgItem(window,ID_FILES)&&!GetDlgItem(window,ID_ADD)&&!GetDlgItem(window,ID_FOLDER)&&!GetDlgItem(window,ID_NEW)&&!GetDlgItem(window,ID_SIDEBAR));
        assert(GetDlgItem(window,ID_SETTINGS)&&GetDlgItem(window,ID_DESKTOP)&&GetDlgItem(window,ID_LAUNCH_ALL)&&GetDlgItem(window,ID_CLOVER_MENU));
        assert(app_dock&&IsWindow(nova_dock_hwnd(app_dock))&&clover_menu);
        RECT settings_rect,desktop_rect,launch_rect,clover_rect;
        GetWindowRect(settings_button,&settings_rect);GetWindowRect(desktop_button,&desktop_rect);
        GetWindowRect(launch_button,&launch_rect);GetWindowRect(clover_button,&clover_rect);
        assert(clover_rect.right<=settings_rect.left+1&&settings_rect.left<desktop_rect.left);
        assert(clover_rect.top==settings_rect.top&&launch_rect.right-launch_rect.left<=px(44));
        SendMessageW(window,WM_COMMAND,ID_MAXIMIZE,0);assert(IsZoomed(window));
        SendMessageW(window,WM_COMMAND,ID_MAXIMIZE,0);assert(!IsZoomed(window));
        MONITORINFO monitor={0};monitor.cbSize=sizeof(monitor);assert(GetMonitorInfoW(MonitorFromWindow(window,MONITOR_DEFAULTTONEAREST),&monitor));GetWindowRect(window,&after);
        assert(after.left>=monitor.rcWork.left&&after.top>=monitor.rcWork.top&&after.right<=monitor.rcWork.right&&after.bottom<=monitor.rcWork.bottom);
        assert(after.right-after.left<=px(1100)&&after.bottom-after.top<=px(760));
        assert(IsWindow(system_dashboard)&&(GetWindowLongPtrW(system_dashboard,GWL_STYLE)&WS_TABSTOP));
        task_manager_execute=dashboard_fake_execute;dashboard_dispatch_count=0;
        SendMessageW(system_dashboard,BM_CLICK,0,0);assert(dashboard_dispatch_count==1);
        assert(SendMessageW(system_dashboard,WM_GETDLGCODE,VK_RETURN,0)&DLGC_WANTALLKEYS);
        SendMessageW(system_dashboard,WM_KEYDOWN,VK_RETURN,0);assert(dashboard_dispatch_count==2);
        SetFocus(system_dashboard);SendMessageW(system_dashboard,WM_KEYDOWN,VK_SPACE,0);SendMessageW(system_dashboard,WM_KEYUP,VK_SPACE,0);assert(dashboard_dispatch_count==3);
        dashboard_dispatch_result=SE_ERR_FNF;assert(!open_task_manager()&&dashboard_dispatch_count==4);
        dashboard_dispatch_result=42;task_manager_execute=ShellExecuteW;
        wchar_t metric_name[224];system_cpu=-1;memory_load=-1;update_dashboard_description();
        GetWindowTextW(system_dashboard,metric_name,224);assert(wcsstr(metric_name,L"暂无数据"));
        system_cpu=0;memory_load=100;update_dashboard_description();
        GetWindowTextW(system_dashboard,metric_name,224);assert(wcsstr(metric_name,L"0%")&&wcsstr(metric_name,L"100%"));
        nova_english=TRUE;update_dashboard_description();GetWindowTextW(system_dashboard,metric_name,224);assert(wcsstr(metric_name,L"Task Manager"));
        nova_english=FALSE;stats_baseline=FALSE;sample_stats();assert(system_cpu==-1);
        system_cpu=29;memory_load=79;update_dashboard_description();
        RECT gauge_rect,win_rect,dock_rect;GetWindowRect(system_dashboard,&gauge_rect);GetWindowRect(window,&win_rect);GetWindowRect(nova_dock_hwnd(app_dock),&dock_rect);GetWindowRect(clover_button,&clover_rect);GetWindowRect(settings_button,&settings_rect);
        assert(gauge_rect.top>=win_rect.top&&gauge_rect.bottom<=win_rect.top+caption_height()+px(4)&&gauge_rect.right<=clover_rect.left&&clover_rect.right<=settings_rect.left+1);
        assert(dock_rect.top>=gauge_rect.bottom);
        SendMessageW(window,WM_TIMER,STATS_TIMER,0);assert(GetUpdateRect(system_dashboard,NULL,FALSE));
        system_cpu=29;memory_load=79;update_dashboard_description();
        for(int warmup=0;warmup<100;warmup++)RedrawWindow(system_dashboard,NULL,NULL,RDW_INVALIDATE|RDW_UPDATENOW);
        DWORD before_gdi=GetGuiResources(GetCurrentProcess(),GR_GDIOBJECTS);
        for(int draw=0;draw<100;draw++)RedrawWindow(system_dashboard,NULL,NULL,RDW_INVALIDATE|RDW_UPDATENOW);
        assert(GetGuiResources(GetCurrentProcess(),GR_GDIOBJECTS)<=before_gdi+1);
        if(GetEnvironmentVariableW(L"NOVA_TEST_CAPTURE",NULL,0))capture_batch(system_dashboard,L"build\\dashboard-expanded.bmp");
        SetWindowPos(window,NULL,0,0,px(780),px(600),SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE);
        GetWindowRect(system_dashboard,&gauge_rect);GetWindowRect(nova_dock_hwnd(app_dock),&dock_rect);GetWindowRect(launch_button,&launch_rect);
        assert(dock_rect.right<=launch_rect.left&&gauge_rect.right<=after.right);
        SetWindowPos(window,NULL,0,0,after.right-after.left,after.bottom-after.top,SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE);
        puts("PASS titlebar compact dashboard mouse/Enter/Space dispatch, trusted target, failure path, localized accessible values, minimum geometry, partial redraw and GDI lifetime");
        if(GetEnvironmentVariableW(L"NOVA_TEST_CAPTURE",NULL,0))capture_batch(window,L"build\\sidebar-expanded.bmp");
        SendMessageW(window,WM_COMMAND,ID_SIDEBAR,0);
        if(GetEnvironmentVariableW(L"NOVA_TEST_CAPTURE",NULL,0))capture_batch(window,L"build\\sidebar-collapsed.bmp");
        assert(sidebar_collapsed&&!IsWindowVisible(nova_dock_hwnd(app_dock)));
        SendMessageW(window,WM_COMMAND,ID_SIDEBAR,0);assert(!sidebar_collapsed&&IsWindowVisible(nova_dock_hwnd(app_dock))&&store_int(L"app",L"Nova",L"SidebarCollapsed",1)==0);
        puts("PASS collapsible top Dock persists its state and leaves action buttons accessible");
        test_monitor_settings(window);test_monitor_native_temperature();test_monitor_detail_hover();test_monitor_hold_drag();test_workspace_display_order();
        BatchTaskList *shortcut_tasks=calloc(1,sizeof(*shortcut_tasks));assert(shortcut_tasks);shortcut_tasks->count=2;
        for(int task_index=0;task_index<2;task_index++){
            BatchTask *value=&shortcut_tasks->tasks[task_index];swprintf(value->name,BATCH_NAME_CAP,L"Task %d",task_index+1);lstrcpyW(value->command,task_index?L"exit /b 0":L"exit /b 17");value->mode=task_index;
            assert(batch_task_add_directory(value,dir)==1);
        }
        wchar_t single_directory[MAX_PATH];swprintf(single_directory,MAX_PATH,L"%ls\\single-step",dir);assert(CreateDirectoryW(single_directory,NULL));
        assert(batch_task_add_directory(&shortcut_tasks->tasks[0],single_directory)==1);lstrcpyW(shortcut_tasks->tasks[0].commands[1],L"echo second row & exit /b 0");
        assert(store_save_batch_tasks(shortcut_tasks));long long first_task_id=shortcut_tasks->tasks[0].id,second_task_id=shortcut_tasks->tasks[1].id;free(shortcut_tasks);
        assert(ensure_items(2));Workspace original_workspace=spaces[2];int original_active=active_space;
        assert(insert_batch_shortcut(first_task_id,0)==-3);assert(insert_batch_shortcut(first_task_id,2)==1);assert(insert_batch_shortcut(first_task_id,2)==0);assert(insert_batch_shortcut(second_task_id,2)==1);
        int shortcut_count=spaces[2].app_count;spaces[2].app_count=MAX_APPS;assert(insert_batch_shortcut(first_task_id,2)==0);spaces[2].app_count=shortcut_count;
        assert(batch_task_target_id(spaces[2].apps[0].target)==first_task_id);
        Workspace reloaded=spaces[2];reloaded.items_loaded=0;assert(store_load_items(&reloaded));assert(!wcscmp(reloaded.apps[0].target,spaces[2].apps[0].target));
        AppItem invalid_shortcut={0};lstrcpyW(invalid_shortcut.target,L"nova-batch:0");test_launch_count=0;assert(!open_item(&invalid_shortcut)&&!test_launch_count);
        active_space=2;test_launch_count=0;launch_workspace();assert(test_launch_count==2);
        test_mode=FALSE;launch_workspace();assert(batch_tasks_busy());launch_workspace();
        ULONGLONG batch_deadline=GetTickCount64()+10000;
        while(batch_tasks_busy()&&GetTickCount64()<batch_deadline){MSG event;while(PeekMessageW(&event,NULL,0,0,PM_REMOVE)){TranslateMessage(&event);DispatchMessageW(&event);}Sleep(1);}
        assert(!batch_tasks_busy());test_mode=TRUE;
        wchar_t completed_command[BATCH_COMMAND_CAP];GetWindowTextW(GetDlgItem(batch_tasks_window(),2106),completed_command,BATCH_COMMAND_CAP);assert(!wcscmp(completed_command,L"exit /b 0"));
        SendMessageW(batch_tasks_window(),WM_CLOSE,0,0);
        spaces[2]=original_workspace;active_space=original_active;assert(save_config());refresh_apps();
        puts("PASS persistent task shortcuts, protected Files workspace, duplicate guard and Launch all queues two harmless tasks once");
        SendMessageW(window,WM_COMMAND,ID_SYNC_MANAGER,0);
        assert(sync_manager_window()&&GetWindow(sync_manager_window(),GW_OWNER)==window&&IsWindowVisible(sync_manager_window()));
        apply_theme(TRUE);assert(nova_light_theme);
        lstrcpyW(nova_font_family,L"Segoe UI");nova_font_size=17;nova_font_medium=TRUE;
        create_fonts();apply_fonts_to_window();
        struct {DLGTEMPLATE dialog;WORD menu,window_class,title;} app_def={0};
        app_def.dialog.style=WS_POPUP|WS_CAPTION|WS_SYSMENU|DS_MODALFRAME;app_def.dialog.cx=440;app_def.dialog.cy=320;
        AppearanceDraft app_draft={NOVA_THEME_CLASSIC,NOVA_COLOR_LIGHT,TRUE,NOVA_ACCENT_DEFAULT,NOVA_DENSITY_STANDARD,TRUE,TRUE,L"Segoe UI",17,TRUE,L"Consolas",16,64,48,nova_dock_default_config()};
        HWND app_dlg=CreateDialogIndirectParamW(GetModuleHandleW(NULL),&app_def.dialog,window,appearance_dialog_proc,(LPARAM)&app_draft);
        assert(app_dlg);
        assert(SendDlgItemMessageW(app_dlg,AD_STYLE,CB_GETCURSEL,0,0)==NOVA_THEME_CLASSIC);
        assert(SendDlgItemMessageW(app_dlg,AD_THEME,CB_GETCURSEL,0,0)==NOVA_COLOR_LIGHT);
        assert(SendDlgItemMessageW(app_dlg,AD_UI_FONT,CB_GETCOUNT,0,0)>=1);
        assert(SendDlgItemMessageW(app_dlg,AD_TERM_FONT,CB_GETCOUNT,0,0)>=1);
        assert(SendDlgItemMessageW(app_dlg,AD_WS_ICON_SIZE,CB_GETCOUNT,0,0)>=1);
        assert(SendDlgItemMessageW(app_dlg,AD_FM_ICON_SIZE,CB_GETCOUNT,0,0)>=1);
        assert(SendDlgItemMessageW(app_dlg,AD_DOCK_SCALE,CB_GETCOUNT,0,0)>=1);
        SendMessageW(app_dlg,WM_COMMAND,AD_RESET,0);
        assert(app_draft.theme_style==NOVA_THEME_APPLE&&app_draft.light_theme&&SendDlgItemMessageW(app_dlg,AD_STYLE,CB_GETCURSEL,0,0)==NOVA_THEME_APPLE);
        assert(!lstrcmpW(app_draft.font_family,NOVA_FONT_FAMILY_DEFAULT)&&app_draft.font_size==NOVA_UI_FONT_DEFAULT&&!app_draft.font_medium);
        assert(!lstrcmpW(app_draft.terminal_font_family,NOVA_TERM_FONT_FAMILY_DEFAULT)&&app_draft.terminal_font_size==NOVA_TERM_FONT_DEFAULT);
        assert(app_draft.workspace_icon_size==NOVA_WORKSPACE_ICON_DEFAULT&&app_draft.files_icon_size==NOVA_FILES_ICON_DEFAULT);
        RedrawWindow(GetDlgItem(app_dlg,AD_PREVIEW),NULL,NULL,RDW_INVALIDATE|RDW_UPDATENOW);
        DestroyWindow(app_dlg);
        assert(zoom_workspace_wheel(WHEEL_DELTA)&&nova_workspace_icon_size==NOVA_WORKSPACE_ICON_DEFAULT+NOVA_WORKSPACE_ICON_STEP);
        assert(zoom_workspace_wheel(-WHEEL_DELTA*2)&&nova_workspace_icon_size==NOVA_WORKSPACE_ICON_DEFAULT-NOVA_WORKSPACE_ICON_STEP);
        assert(zoom_workspace_wheel(-WHEEL_DELTA*10)&&nova_workspace_icon_size==NOVA_WORKSPACE_ICON_MIN);
        assert(zoom_workspace_wheel(WHEEL_DELTA*30)&&nova_workspace_icon_size==NOVA_WORKSPACE_ICON_MAX);
        nova_workspace_icon_size=NOVA_WORKSPACE_ICON_DEFAULT;dock_cfg.icon_size=NOVA_WORKSPACE_ICON_DEFAULT;workspace_size_dirty=FALSE;KillTimer(window,WHEEL_SAVE_TIMER);nova_dock_set_config(app_dock,&dock_cfg);refresh_apps();
        apply_theme(FALSE);assert(!nova_light_theme);
        lstrcpyW(nova_font_family,NOVA_FONT_FAMILY_DEFAULT);nova_font_size=NOVA_UI_FONT_DEFAULT;nova_font_medium=FALSE;
        create_fonts();apply_fonts_to_window();
        SendMessageW(sync_manager_window(),WM_CLOSE,0,0);assert(!IsWindowVisible(sync_manager_window()));
        puts("PASS Settings opens the native sync manager; live theme/font updates apply across windows and close hides without transfer");
        SendMessageW(window,WM_COMMAND,ID_BATCH_TASKS,0);assert(batch_tasks_window()&&GetWindow(batch_tasks_window(),GW_OWNER)==window);
        HWND batch_window=batch_tasks_window();SendMessageW(GetDlgItem(batch_window,2110),LB_SETCURSEL,0,0);SendMessageW(batch_window,WM_COMMAND,MAKEWPARAM(2110,LBN_SELCHANGE),0);SetWindowTextW(GetDlgItem(batch_window,2111),L"更新代码");SetWindowTextW(GetDlgItem(batch_window,2106),L"git pull origin main");SendMessageW(batch_window,WM_COMMAND,2107,0);
        SendMessageW(batch_window,WM_COMMAND,2108,0);SetWindowTextW(GetDlgItem(batch_window,2111),L"构建项目");SetWindowTextW(GetDlgItem(batch_window,2106),L"npm run build");SendMessageW(GetDlgItem(batch_window,2112),CB_SETCURSEL,BATCH_PARALLEL,0);SendMessageW(batch_window,WM_COMMAND,2107,0);
        BatchTaskList *saved_tasks=calloc(1,sizeof(*saved_tasks));assert(saved_tasks&&store_load_batch_tasks(saved_tasks));assert(saved_tasks->count==3&&saved_tasks->tasks[2].mode==BATCH_PARALLEL&&!wcscmp(saved_tasks->tasks[2].command,L"npm run build"));assert(saved_tasks->tasks[0].id==first_task_id);free(saved_tasks);
        SendMessageW(GetDlgItem(batch_window,2110),LB_SETCURSEL,0,0);SendMessageW(batch_window,WM_COMMAND,MAKEWPARAM(2110,LBN_SELCHANGE),0);
        wchar_t selected_command[BATCH_COMMAND_CAP];GetWindowTextW(GetDlgItem(batch_window,2106),selected_command,BATCH_COMMAND_CAP);assert(!wcscmp(selected_command,L"git pull origin main"));assert(SendMessageW(GetDlgItem(batch_window,2112),CB_GETCURSEL,0,0)==BATCH_SEQUENTIAL);
        HWND steps=GetDlgItem(batch_window,2101);
        assert(!IsWindowEnabled(GetDlgItem(batch_window,2120)));SendMessageW(batch_window,WM_COMMAND,2120,0);assert(!batch_tasks_busy());
        assert(!IsWindowEnabled(GetDlgItem(batch_window,2119)));SendMessageW(batch_window,WM_COMMAND,2119,0);assert(!batch_tasks_busy());
        ListView_SetItemState(steps,1,LVIS_SELECTED|LVIS_FOCUSED,LVIS_SELECTED|LVIS_FOCUSED);
        assert(IsWindowEnabled(GetDlgItem(batch_window,2119)));
        /* Only isolated echo/exit commands are eligible for execution in this test. */
        SetWindowTextW(GetDlgItem(batch_window,2106),L"echo unexpected first row & exit /b 19");
        SetWindowTextW(GetDlgItem(batch_window,2118),L"echo selected row output & exit /b 0");
        SendMessageW(batch_window,WM_COMMAND,2119,0);assert(batch_tasks_busy());assert(!IsWindowEnabled(GetDlgItem(batch_window,2119)));
        SendMessageW(batch_window,WM_COMMAND,2119,0); /* A rapid duplicate must not enqueue anything. */
        wait_batch_idle();
        wchar_t row_status[1200];ListView_GetItemText(steps,0,2,row_status,1200);assert(!wcscmp(row_status,nova_text(L"等待",L"Waiting")));
        ListView_GetItemText(steps,1,2,row_status,1200);assert(wcsstr(row_status,L"selected row output"));
        assert(ListView_GetItemCount(steps)==2&&ListView_GetNextItem(steps,-1,LVNI_SELECTED)==1);
        saved_tasks=calloc(1,sizeof(*saved_tasks));assert(saved_tasks&&store_load_batch_tasks(saved_tasks));assert(saved_tasks->tasks[0].directory_count==2&&!wcscmp(saved_tasks->tasks[0].commands[1],L"echo selected row output & exit /b 0"));free(saved_tasks);
        test_subtask_reorder(steps);
        SetWindowTextW(GetDlgItem(batch_window,2118),L"echo selected failure & exit /b 23");SendMessageW(batch_window,WM_COMMAND,2119,0);wait_batch_idle();
        ListView_GetItemText(steps,1,2,row_status,1200);assert(wcsstr(row_status,L"23")&&wcsstr(row_status,L"selected failure"));
        ListView_GetItemText(steps,0,2,row_status,1200);assert(!wcscmp(row_status,nova_text(L"等待",L"Waiting")));
        SetWindowTextW(GetDlgItem(batch_window,2118),L"ping -n 30 127.0.0.1 >nul");SendMessageW(batch_window,WM_COMMAND,2119,0);
        ULONGLONG single_deadline=GetTickCount64()+5000;
        do{MSG event;while(PeekMessageW(&event,NULL,0,0,PM_REMOVE)){TranslateMessage(&event);DispatchMessageW(&event);}ListView_GetItemText(steps,1,2,row_status,1200);if(!wcscmp(row_status,nova_text(L"执行中",L"Running")))break;Sleep(1);}while(GetTickCount64()<single_deadline);
        assert(!wcscmp(row_status,nova_text(L"执行中",L"Running")));
        assert(!IsWindowEnabled(GetDlgItem(batch_window,2118)));assert(!IsWindowEnabled(GetDlgItem(batch_window,2103)));
        ListView_SetItemState(steps,0,LVIS_SELECTED|LVIS_FOCUSED,LVIS_SELECTED|LVIS_FOCUSED);
        assert(IsWindowEnabled(GetDlgItem(batch_window,2119))&&IsWindowEnabled(GetDlgItem(batch_window,2118))&&IsWindowEnabled(GetDlgItem(batch_window,2103)));
        if(GetEnvironmentVariableW(L"NOVA_TEST_CAPTURE",NULL,0)){
            capture_batch(batch_window,L"build\\batch-subtasks-running-zh.bmp");nova_english=TRUE;batch_tasks_language_changed();capture_batch(batch_window,L"build\\batch-subtasks-running-en.bmp");nova_english=FALSE;batch_tasks_language_changed();
        }
        SetWindowTextW(GetDlgItem(batch_window,2118),L"echo concurrent row output & exit /b 0");SendMessageW(batch_window,WM_COMMAND,2119,0);
        SendMessageW(batch_window,WM_COMMAND,2119,0); /* Duplicate while its slot is reserved. */
        wait_batch_row(steps,0,L"concurrent row output");assert(batch_tasks_busy());
        ListView_GetItemText(steps,1,2,row_status,1200);assert(!wcscmp(row_status,nova_text(L"执行中",L"Running")));
        /* A completed row becomes editable again without waiting for the long row. */
        ULONGLONG editor_deadline=GetTickCount64()+5000;
        while(!IsWindowEnabled(GetDlgItem(batch_window,2118))&&GetTickCount64()<editor_deadline){MSG event;while(PeekMessageW(&event,NULL,0,0,PM_REMOVE)){TranslateMessage(&event);DispatchMessageW(&event);}Sleep(1);}
        assert(IsWindowEnabled(GetDlgItem(batch_window,2118)));
        SetWindowTextW(GetDlgItem(batch_window,2118),L"ping -n 30 127.0.0.1 >nul");SendMessageW(batch_window,WM_COMMAND,2119,0);
        wait_batch_row(steps,0,nova_text(L"执行中",L"Running"));
        assert(batch_tasks_launch(window,second_task_id)); /* Queued whole task cannot replace active row state. */
        SendMessageW(batch_window,WM_COMMAND,2104,0);assert(!IsWindowEnabled(GetDlgItem(batch_window,2119)));wait_batch_idle();
        ListView_GetItemText(steps,1,2,row_status,1200);assert(!wcscmp(row_status,nova_text(L"已取消",L"Cancelled")));
        ListView_GetItemText(steps,0,2,row_status,1200);assert(!wcscmp(row_status,nova_text(L"已取消",L"Cancelled")));
        assert(IsWindowEnabled(GetDlgItem(batch_window,2119)));
        puts("PASS selected non-first subtask runs alone, saves edits, maps success/failure output, ignores duplicates and cancels");
        puts("PASS long-running subtask permits independent editing, concurrent execution, rerun and cancellation of all active rows and queue");
        SetWindowTextW(GetDlgItem(batch_window,2118),L"ping -n 30 127.0.0.1 >nul");SendMessageW(batch_window,WM_COMMAND,2119,0);
        assert(IsWindowEnabled(GetDlgItem(batch_window,2120)));
        ListView_SetItemState(steps,1,LVIS_SELECTED|LVIS_FOCUSED,LVIS_SELECTED|LVIS_FOCUSED);
        assert(!IsWindowEnabled(GetDlgItem(batch_window,2120)));SendMessageW(batch_window,WM_COMMAND,2120,0); /* Idle row cannot cancel another row. */
        SetWindowTextW(GetDlgItem(batch_window,2118),L"ping -n 30 127.0.0.1 >nul");SendMessageW(batch_window,WM_COMMAND,2119,0);
        assert(batch_tasks_launch(window,second_task_id));
        ListView_SetItemState(steps,0,LVIS_SELECTED|LVIS_FOCUSED,LVIS_SELECTED|LVIS_FOCUSED);
        SendMessageW(batch_window,WM_COMMAND,2120,0);assert(!IsWindowEnabled(GetDlgItem(batch_window,2120)));
        ListView_GetItemText(steps,0,2,row_status,1200);assert(!wcscmp(row_status,nova_text(L"正在取消…",L"Cancelling…")));
        SendMessageW(batch_window,WM_COMMAND,2120,0); /* A repeated cancellation is harmless. */
        wait_batch_row(steps,0,nova_text(L"已取消",L"Cancelled"));assert(batch_tasks_busy());
        ListView_GetItemText(steps,1,2,row_status,1200);assert(!wcscmp(row_status,nova_text(L"执行中",L"Running")));
        editor_deadline=GetTickCount64()+5000;
        while(!IsWindowEnabled(GetDlgItem(batch_window,2118))&&GetTickCount64()<editor_deadline){MSG event;while(PeekMessageW(&event,NULL,0,0,PM_REMOVE)){TranslateMessage(&event);DispatchMessageW(&event);}Sleep(1);}
        assert(IsWindowEnabled(GetDlgItem(batch_window,2118))&&!IsWindowEnabled(GetDlgItem(batch_window,2120)));
        SetWindowTextW(GetDlgItem(batch_window,2118),L"echo rerun after individual cancel & exit /b 0");SendMessageW(batch_window,WM_COMMAND,2119,0);
        wait_batch_row(steps,0,L"rerun after individual cancel");
        ListView_SetItemState(steps,1,LVIS_SELECTED|LVIS_FOCUSED,LVIS_SELECTED|LVIS_FOCUSED);
        assert(IsWindowEnabled(GetDlgItem(batch_window,2120))&&!IsWindowEnabled(GetDlgItem(batch_window,2119)));
        if(GetEnvironmentVariableW(L"NOVA_TEST_CAPTURE",NULL,0)){
            SetWindowPos(batch_window,NULL,0,0,px(1000),px(720),SWP_NOMOVE|SWP_NOZORDER);
            capture_batch(batch_window,L"build\\batch-subtask-actions-zh.bmp");nova_english=TRUE;batch_tasks_language_changed();capture_batch(batch_window,L"build\\batch-subtask-actions-en.bmp");nova_english=FALSE;batch_tasks_language_changed();
        }
        SendMessageW(batch_window,WM_COMMAND,2120,0);wait_batch_idle();
        GetWindowTextW(GetDlgItem(batch_window,2106),selected_command,BATCH_COMMAND_CAP);assert(!wcscmp(selected_command,L"exit /b 0")); /* Individual cancel preserves the queued task. */
        SendMessageW(GetDlgItem(batch_window,2110),LB_SETCURSEL,0,0);SendMessageW(batch_window,WM_COMMAND,MAKEWPARAM(2110,LBN_SELCHANGE),0);
        puts("PASS individual cancellation leaves other rows running and queue intact; cancelled rows can be edited and rerun");
        ListView_SetItemState(steps,1,LVIS_SELECTED|LVIS_FOCUSED,LVIS_SELECTED|LVIS_FOCUSED);
        SetWindowTextW(GetDlgItem(batch_window,2118),L"ping -n 3 127.0.0.1 >nul & echo delayed completion");SendMessageW(batch_window,WM_COMMAND,2119,0);
        ListView_SetItemState(steps,0,LVIS_SELECTED|LVIS_FOCUSED,LVIS_SELECTED|LVIS_FOCUSED);
        assert(batch_tasks_launch(window,second_task_id));
        SetWindowTextW(GetDlgItem(batch_window,2118),L""); /* Invalid pending edit must hold the queue. */
        wait_batch_row(steps,1,L"delayed completion");
        ULONGLONG queue_deadline=GetTickCount64()+5000;
        while(!IsWindowEnabled(GetDlgItem(batch_window,2110))&&GetTickCount64()<queue_deadline){MSG event;while(PeekMessageW(&event,NULL,0,0,PM_REMOVE)){TranslateMessage(&event);DispatchMessageW(&event);}Sleep(1);}
        assert(IsWindowEnabled(GetDlgItem(batch_window,2110))&&batch_tasks_busy());
        GetWindowTextW(GetDlgItem(batch_window,2118),selected_command,BATCH_COMMAND_CAP);assert(!selected_command[0]);
        SetWindowTextW(GetDlgItem(batch_window,2118),L"echo preserved pending edit & exit /b 0");SendMessageW(batch_window,WM_COMMAND,2115,0);wait_batch_idle();
        saved_tasks=calloc(1,sizeof(*saved_tasks));assert(saved_tasks&&store_load_batch_tasks(saved_tasks));
        assert(!wcscmp(saved_tasks->tasks[0].commands[0],L"echo preserved pending edit & exit /b 0"));free(saved_tasks);
        SendMessageW(GetDlgItem(batch_window,2110),LB_SETCURSEL,0,0);SendMessageW(batch_window,WM_COMMAND,MAKEWPARAM(2110,LBN_SELCHANGE),0);
        puts("PASS completion preserves idle-row edits; invalid edits pause whole-task queue until corrected and saved");
        ListView_SetItemState(steps,1,LVIS_SELECTED|LVIS_FOCUSED,LVIS_SELECTED|LVIS_FOCUSED);
        SetWindowTextW(GetDlgItem(batch_window,2118),L"ping -n 30 127.0.0.1 >nul");SendMessageW(batch_window,WM_COMMAND,2119,0);
        ListView_SetItemState(steps,0,LVIS_SELECTED|LVIS_FOCUSED,LVIS_SELECTED|LVIS_FOCUSED);
        SetWindowTextW(GetDlgItem(batch_window,2118),L"");SendMessageW(batch_window,WM_COMMAND,2104,0);
        SendMessageW(batch_window,WM_CLOSE,0,0);assert(batch_tasks_window()==batch_window); /* Invalid edit does not prevent cancellation or disappear on close. */
        SetWindowTextW(GetDlgItem(batch_window,2118),L"echo saved during cancellation & exit /b 0");SendMessageW(batch_window,WM_CLOSE,0,0);
        assert(!batch_tasks_window());wait_batch_idle();assert(batch_tasks_open(window));batch_window=batch_tasks_window();steps=GetDlgItem(batch_window,2101);
        saved_tasks=calloc(1,sizeof(*saved_tasks));assert(saved_tasks&&store_load_batch_tasks(saved_tasks));
        assert(!wcscmp(saved_tasks->tasks[0].commands[0],L"echo saved during cancellation & exit /b 0"));free(saved_tasks);
        puts("PASS cancellation accepts invalid pending edits; closing still validates and preserves corrected edits");
        SetWindowTextW(GetDlgItem(batch_window,2106),L"git pull origin main");
        ListView_SetItemState(steps,0,LVIS_SELECTED|LVIS_FOCUSED,LVIS_SELECTED|LVIS_FOCUSED);
        SetWindowTextW(GetDlgItem(batch_window,2117),L"C:\\NOVA test metadata only");
        SetWindowTextW(GetDlgItem(batch_window,2118),L"git status && git log -1");SendMessageW(batch_window,WM_COMMAND,2115,0);
        saved_tasks=calloc(1,sizeof(*saved_tasks));assert(saved_tasks&&store_load_batch_tasks(saved_tasks));
        assert(!wcscmp(saved_tasks->tasks[0].commands[0],L"git status && git log -1")&&!wcscmp(saved_tasks->tasks[0].command,L"git pull origin main"));free(saved_tasks);
        wchar_t row_directory[BATCH_DIRECTORY_CAP];ListView_GetItemText(steps,0,0,row_directory,BATCH_DIRECTORY_CAP);assert(!wcscmp(row_directory,L"C:\\NOVA test metadata only"));
        if(GetEnvironmentVariableW(L"NOVA_TEST_CAPTURE",NULL,0)){
            capture_batch(batch_window,L"build\\batch-tasks-zh.bmp");nova_english=TRUE;batch_tasks_language_changed();SetWindowPos(batch_window,NULL,0,0,px(1000),px(720),SWP_NOMOVE|SWP_NOZORDER);capture_batch(batch_window,L"build\\batch-tasks-en.bmp");nova_english=FALSE;batch_tasks_language_changed();
        }
        ListView_SetItemState(steps,1,LVIS_SELECTED|LVIS_FOCUSED,LVIS_SELECTED|LVIS_FOCUSED);
        SetWindowTextW(GetDlgItem(batch_window,2118),L"ping -n 30 127.0.0.1 >nul");
        SendMessageW(batch_window,WM_COMMAND,2119,0);assert(batch_tasks_busy());
        ListView_SetItemState(steps,0,LVIS_SELECTED|LVIS_FOCUSED,LVIS_SELECTED|LVIS_FOCUSED);
        SendMessageW(batch_window,WM_COMMAND,2103,0);assert(ListView_GetItemCount(steps)==1);
        SendMessageW(batch_window,WM_CLOSE,0,0);assert(!batch_tasks_window()&&batch_tasks_busy());
        assert(batch_tasks_open(window));batch_window=batch_tasks_window();steps=GetDlgItem(batch_window,2101);
        ListView_SetItemState(steps,0,LVIS_SELECTED|LVIS_FOCUSED,LVIS_SELECTED|LVIS_FOCUSED);
        assert(!IsWindowEnabled(GetDlgItem(batch_window,2119)));
        SendMessageW(batch_window,WM_COMMAND,2104,0);wait_batch_idle();
        ListView_GetItemText(steps,0,2,row_status,1200);assert(!wcscmp(row_status,nova_text(L"已取消",L"Cancelled")));
        puts("PASS deleting an idle row preserves active result mapping across manager close/reopen");
        SendMessageW(batch_window,WM_CLOSE,0,0);assert(!batch_tasks_window());
        assert(RemoveDirectoryW(single_directory));
        puts("PASS independent named tasks, command editing, mode selection and task switching through native controls");
        puts("PASS settings opens the localized batch-task manager without running commands");
        /* Verify Dynamic Dock D01-D22 and Clover Menu with real 4-pane file manager open */
        wchar_t fm_settings[MAX_PATH];swprintf(fm_settings,MAX_PATH,L"%ls\\file-manager.ini",dir);
        for(int i=0;i<4;i++){wchar_t section[32];swprintf(section,32,L"Pane%d",i);WritePrivateProfileStringW(section,L"Tab0",dir,fm_settings);}
        open_file_manager();assert(files_page&&IsWindow(files_view));
        assert(GetParent(files_view)==window&&GetAncestor(files_view,GA_ROOT)==window);
        assert(IsWindowVisible(files_view)&&IsWindowVisible(nova_dock_hwnd(app_dock)));
        test_monitor_detail_over_files();

        /* D01-D22 Dynamic Dock comprehensive verification */
        assert(active_space==3&&insert_path(dir)==1&&save_config());SetWindowTextW(search_edit,L"");refresh_apps();assert(spaces[3].app_count>=2);
        RECT files_before_rc;GetWindowRect(files_view,&files_before_rc);
        RECT dock_rc;GetClientRect(nova_dock_hwnd(app_dock),&dock_rc);
        RECT item0_rc={0},item1_rc={0};assert(nova_dock_item_rect(app_dock,0,&item0_rc)&&nova_dock_item_rect(app_dock,1,&item1_rc));
        /* D01-D03: hover enters Dock -> overlay expands smoothly, fisheye magnifies hovered & neighbor without overlap */
        nova_dock_test_hover(app_dock,(item0_rc.left+item0_rc.right)/2,(item0_rc.top+item0_rc.bottom)/2);
        for(int f=0;f<15;f++)nova_dock_test_step(app_dock,0.016);
        NovaDockStats ds={0};nova_dock_get_stats(app_dock,&ds);
        assert(ds.hovered&&ds.overlay_visible&&ds.expand_t>0.8);
        assert(nova_dock_item_scale(app_dock,0)>1.35&&nova_dock_item_scale(app_dock,1)>1.10);
        assert(nova_dock_item_rect(app_dock,0,&item0_rc)&&nova_dock_item_rect(app_dock,1,&item1_rc));
        assert(item0_rc.right<item1_rc.left);
        /* D22: file manager size & position unchanged during Dock expansion */
        RECT files_during_rc;GetWindowRect(files_view,&files_during_rc);
        assert(EqualRect(&files_before_rc,&files_during_rc));
        /* D16: non-overflow Dock does not auto-scroll */
        nova_dock_test_hover(app_dock,dock_rc.right-10,(item0_rc.top+item0_rc.bottom)/2);
        for(int f=0;f<10;f++)nova_dock_test_step(app_dock,0.016);
        nova_dock_get_stats(app_dock,&ds);assert(ds.max_scroll==0.0&&ds.scroll_offset==0.0);
        /* D11: clicking magnified item launches exact app */
        nova_dock_test_hover(app_dock,(item0_rc.left+item0_rc.right)/2,(item0_rc.top+item0_rc.bottom)/2);
        for(int f=0;f<10;f++)nova_dock_test_step(app_dock,0.016);
        assert(nova_dock_item_rect(app_dock,0,&item0_rc));
        test_launch_count=0;
        SendMessageW(nova_dock_hwnd(app_dock),WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM((item0_rc.left+item0_rc.right)/2,(item0_rc.top+item0_rc.bottom)/2));
        SendMessageW(nova_dock_hwnd(app_dock),WM_LBUTTONUP,0,MAKELPARAM((item0_rc.left+item0_rc.right)/2,(item0_rc.top+item0_rc.bottom)/2));
        assert(test_launch_count==1);
        /* D14: drag reorder on Dock */
        Workspace reorder_before=spaces[3];
        assert(nova_dock_item_rect(app_dock,0,&item0_rc)&&nova_dock_item_rect(app_dock,1,&item1_rc));
        LPARAM dp0=MAKELPARAM((item0_rc.left+item0_rc.right)/2,(item0_rc.top+item0_rc.bottom)/2);
        LPARAM dp1=MAKELPARAM(item1_rc.right+4,(item1_rc.top+item1_rc.bottom)/2);
        SendMessageW(nova_dock_hwnd(app_dock),WM_LBUTTONDOWN,MK_LBUTTON,dp0);
        SendMessageW(nova_dock_hwnd(app_dock),WM_MOUSEMOVE,MK_LBUTTON,dp1);
        nova_dock_test_step(app_dock,0.016);
        SendMessageW(nova_dock_hwnd(app_dock),WM_LBUTTONUP,0,dp1);
        assert(!wcscmp(spaces[3].apps[0].target,reorder_before.apps[1].target)&&!wcscmp(spaces[3].apps[1].target,reorder_before.apps[0].target));
        spaces[3]=reorder_before;assert(save_config());refresh_apps();
        /* D12/D13: leave smoothly restores; rapid enter/leave stable */
        for(int c=0;c<4;c++){nova_dock_test_hover(app_dock,100,20);nova_dock_test_leave(app_dock);}
        for(int f=0;f<30;f++)nova_dock_test_step(app_dock,0.016);
        nova_dock_get_stats(app_dock,&ds);assert(!ds.hovered&&!ds.overlay_visible&&ds.expand_t<0.01&&nova_dock_item_scale(app_dock,0)<1.01);

        /* D04-D10, D17, D18: 55 apps overflow, edge nonlinear scroll, fisheye synergy & 60FPS frame budget */
        Workspace saved_ws3=spaces[3];
        spaces[3].app_count=0;
        for(int k=0;k<55;k++){
            AppItem *it=&spaces[3].apps[spaces[3].app_count++];ZeroMemory(it,sizeof(*it));
            swprintf(it->name,64,L"App %02d",k+1);
            lstrcpyW(it->target,k%2?L"notepad.exe":L"powershell.exe");
        }
        refresh_apps();
        nova_dock_get_stats(app_dock,&ds);assert(ds.item_count==55&&ds.max_scroll>200.0);
        /* Right edge slow vs fast zone */
        nova_dock_test_hover(app_dock,dock_rc.right-30,20);
        for(int f=0;f<8;f++)nova_dock_test_step(app_dock,0.016);
        double slow_vel;nova_dock_get_stats(app_dock,&ds);slow_vel=ds.scroll_velocity;
        nova_dock_test_hover(app_dock,dock_rc.right-4,20);
        for(int f=0;f<25;f++)nova_dock_test_step(app_dock,0.016);
        nova_dock_get_stats(app_dock,&ds);
        assert(ds.scroll_velocity>slow_vel&&ds.scroll_offset>40.0&&ds.overlay_visible);
        /* Scroll to end clamps cleanly without overshoot */
        for(int f=0;f<300;f++)nova_dock_test_step(app_dock,0.016);
        nova_dock_get_stats(app_dock,&ds);assert(ds.scroll_offset<=ds.max_scroll+0.01&&ds.scroll_offset>=ds.max_scroll-1.0);
        /* Return to middle decelerates and stops */
        nova_dock_test_hover(app_dock,dock_rc.right/2,20);
        for(int f=0;f<40;f++)nova_dock_test_step(app_dock,0.016);
        nova_dock_get_stats(app_dock,&ds);assert(fabs(ds.scroll_velocity)<2.0);
        /* Left edge reverses scroll and stops at 0 */
        nova_dock_test_hover(app_dock,4,20);
        for(int f=0;f<300;f++)nova_dock_test_step(app_dock,0.016);
        nova_dock_get_stats(app_dock,&ds);assert(ds.scroll_offset==0.0&&ds.scroll_velocity==0.0);
        assert(ds.last_frame_ms<16.0);
        printf("PASS Dynamic Dock D01-D22 (55 apps frame last=%.2f ms max=%.2f ms)\n",ds.last_frame_ms,ds.max_frame_ms);
        nova_dock_test_leave(app_dock);for(int f=0;f<30;f++)nova_dock_test_step(app_dock,0.016);
        spaces[3]=saved_ws3;refresh_apps();

        /* Search filter (Ctrl+K) & Launch All */
        SendMessageW(window,WM_COMMAND,ID_OPEN_SEARCH,0);assert(search_expanded&&IsWindowVisible(search_edit));
        SetWindowTextW(search_edit,L"filter");
        SendMessageW(search_edit,WM_KEYDOWN,VK_ESCAPE,0);assert(GetWindowTextLengthW(search_edit)==0&&!search_expanded);
        active_space=1;assert(ensure_items(1));test_launch_count=0;int expected_launches=spaces[1].app_count;SendMessageW(window,WM_COMMAND,ID_LAUNCH_ALL,0);
        assert(test_launch_count==expected_launches&&!bulk_launch_running);

        /* Clover Menu open, submenu hover stability across card margin/gap, bounds, switch workspace, Esc close */
        GetWindowRect(window,&after);
        SendMessageW(window,WM_COMMAND,ID_CLOVER_MENU,0);
        assert(nova_clover_menu_is_open(clover_menu));
        HWND cm_h=nova_clover_menu_hwnd(clover_menu),sm_h=nova_clover_menu_sub_hwnd(clover_menu);
        assert(IsWindow(cm_h)&&IsWindowVisible(cm_h));
        GetWindowRect(clover_button,&clover_rect);
        RECT cm_r;GetWindowRect(cm_h,&cm_r);assert(cm_r.right<=after.right+px(16)&&cm_r.top>=clover_rect.top);
        /* Hover a submenu row -> submenu opens and stays open when cursor moves across main card left edge into sub_panel */
        int sub_idx=-1;
        for(int k=0;k<20;k++){
            nova_clover_menu_test_hover(clover_menu,k);
            if(IsWindowVisible(sm_h)){sub_idx=k;break;}
        }
        assert(sub_idx>=0&&IsWindowVisible(sm_h));
        SendMessageW(cm_h,WM_MOUSEMOVE,0,MAKELPARAM(2,px(40)));
        assert(IsWindowVisible(sm_h));
        SendMessageW(sm_h,WM_MOUSEMOVE,0,MAKELPARAM(px(24),px(24)));
        assert(IsWindowVisible(sm_h));
        SendMessageW(cm_h,WM_KEYDOWN,VK_ESCAPE,0);assert(!IsWindowVisible(sm_h)&&nova_clover_menu_is_open(clover_menu));
        SendMessageW(cm_h,WM_KEYDOWN,VK_ESCAPE,0);assert(!nova_clover_menu_is_open(clover_menu));
        switch_workspace(2);assert(active_space==2);

        /* Verify Apple theme keeps top-right window controls (-, [], x) alongside Menu & utility controls & GDI safety */
        apply_theme_settings(NOVA_THEME_APPLE,NOVA_COLOR_LIGHT,NOVA_ACCENT_DEFAULT,NOVA_DENSITY_STANDARD,TRUE,TRUE);
        RECT tl_close,tl_min,tl_max,pin_rect;
        GetWindowRect(close_button,&tl_close);GetWindowRect(minimize_button,&tl_min);GetWindowRect(maximize_button,&tl_max);
        GetWindowRect(clover_button,&clover_rect);GetWindowRect(settings_button,&settings_rect);GetWindowRect(desktop_button,&desktop_rect);GetWindowRect(pin_button,&pin_rect);GetWindowRect(system_dashboard,&gauge_rect);
        assert(gauge_rect.right<=clover_rect.left&&clover_rect.left<settings_rect.left&&settings_rect.left<desktop_rect.left&&desktop_rect.left<pin_rect.left);
        assert(pin_rect.right<=tl_min.left&&tl_min.left<tl_max.left&&tl_max.left<tl_close.left);
        apply_theme_settings(NOVA_THEME_APPLE,NOVA_COLOR_DARK,NOVA_ACCENT_DEFAULT,NOVA_DENSITY_STANDARD,TRUE,TRUE);
        /* Verify centered Apple Dock fisheye magnification, non-overlap, empty-space guard & drag reorder */
        switch_workspace(3);assert(active_space==3&&spaces[3].app_count>=2);
        GetClientRect(nova_dock_hwnd(app_dock),&dock_rc);
        assert(nova_dock_item_rect(app_dock,0,&item0_rc)&&nova_dock_item_rect(app_dock,1,&item1_rc));
        assert(item0_rc.left>dock_rc.right/4);
        SendMessageW(nova_dock_hwnd(app_dock),WM_MOUSEMOVE,0,MAKELPARAM(2,20));
        nova_dock_get_stats(app_dock,&ds);assert(!ds.hovered);
        nova_dock_test_hover(app_dock,(item0_rc.left+item0_rc.right)/2,(item0_rc.top+item0_rc.bottom)/2);
        for(int f=0;f<15;f++)nova_dock_test_step(app_dock,0.016);
        nova_dock_get_stats(app_dock,&ds);
        assert(ds.hovered&&ds.overlay_visible&&ds.hover_index==0);
        assert(nova_dock_item_scale(app_dock,0)>1.40&&nova_dock_item_scale(app_dock,1)>1.15);
        assert(nova_dock_item_rect(app_dock,0,&item0_rc)&&nova_dock_item_rect(app_dock,1,&item1_rc));
        assert(item0_rc.right<item1_rc.left);
        Workspace apple_reorder_before=spaces[3];
        LPARAM adp0=MAKELPARAM((item0_rc.left+item0_rc.right)/2,(item0_rc.top+item0_rc.bottom)/2);
        LPARAM adp1=MAKELPARAM(item1_rc.right+6,(item1_rc.top+item1_rc.bottom)/2);
        SendMessageW(nova_dock_hwnd(app_dock),WM_LBUTTONDOWN,MK_LBUTTON,adp0);
        SendMessageW(nova_dock_hwnd(app_dock),WM_MOUSEMOVE,MK_LBUTTON,adp1);
        nova_dock_test_step(app_dock,0.016);
        SendMessageW(nova_dock_hwnd(app_dock),WM_LBUTTONUP,0,adp1);
        assert(!wcscmp(spaces[3].apps[0].target,apple_reorder_before.apps[1].target)&&!wcscmp(spaces[3].apps[1].target,apple_reorder_before.apps[0].target));
        spaces[3]=apple_reorder_before;assert(save_config());refresh_apps();
        nova_dock_test_leave(app_dock);for(int f=0;f<30;f++)nova_dock_test_step(app_dock,0.016);
        DWORD apple_gdi_before=GetGuiResources(GetCurrentProcess(),GR_GDIOBJECTS);
        for(int r=0;r<40;r++){
            RedrawWindow(close_button,NULL,NULL,RDW_INVALIDATE|RDW_UPDATENOW);
            RedrawWindow(launch_button,NULL,NULL,RDW_INVALIDATE|RDW_UPDATENOW);
            RedrawWindow(clover_button,NULL,NULL,RDW_INVALIDATE|RDW_UPDATENOW);
        }
        assert(GetGuiResources(GetCurrentProcess(),GR_GDIOBJECTS)<=apple_gdi_before+2);
        apply_theme_settings(NOVA_THEME_CLASSIC,NOVA_COLOR_DARK,NOVA_ACCENT_DEFAULT,NOVA_DENSITY_STANDARD,TRUE,TRUE);
        GetWindowRect(close_button,&tl_close);GetWindowRect(settings_button,&settings_rect);
        assert(settings_rect.right<=tl_close.left);
        puts("PASS Clover Menu, Apple Theme traffic lights, Apple Dock magnification & 4-pane Files integration");
        file_manager_close();DestroyWindow(window);DeleteFileW(fm_settings);OleUninitialize();puts("PASS window control integration");
    }
    store_close();{const char *events[]={"event=collection_saved","event=command_result","event=dispatch_result"};check_diagnostics(dir,events,3);}
    DeleteFileW(path);DeleteFileW(config_path);
    wchar_t db_file[MAX_PATH];swprintf(db_file,MAX_PATH,L"%ls\\nova.json",dir);DeleteFileW(db_file);swprintf(db_file,MAX_PATH,L"%ls\\nova.backup.json",dir);DeleteFileW(db_file);swprintf(db_file,MAX_PATH,L"%ls\\local.json",dir);DeleteFileW(db_file);swprintf(db_file,MAX_PATH,L"%ls\\local.backup.json",dir);DeleteFileW(db_file);{wchar_t cleanup[MAX_PATH];const wchar_t *names[]={L"runtime.json",L"runtime.backup.json",L"runtime.base.json",L"runtime.seed.json",L"nova.migration.json"};for(unsigned i=0;i<sizeof(names)/sizeof(names[0]);i++){swprintf(cleanup,MAX_PATH,L"%ls\\%ls",dir,names[i]);DeleteFileW(cleanup);}}assert(RemoveDirectoryW(dir));
    return 0;
}
