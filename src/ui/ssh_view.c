#define _WIN32_WINNT 0x0601
#define WINVER 0x0601
#ifndef UNICODE
#define UNICODE
#endif
#define _UNICODE
#define COBJMACROS
#include <windows.h>
#include <windowsx.h>
#include <commctrl.h>
#include <commdlg.h>
#include <shlobj.h>
#include <dwmapi.h>
#include <uxtheme.h>
#include <wincred.h>
#include <stdio.h>
#include <stdlib.h>
#include <wchar.h>
#include "ssh_view.h"
#include "terminal_view.h"
#include "../platform/storage.h"
#include "../platform/app_log.h"
#include "../platform/ssh_credentials.h"
#include "../i18n.h"
#include "../theme.h"
#include "popup_menu.h"
#include "themed_ui.h"

#define VIEW_CLASS L"NovaSshView"
#define DONE (WM_APP+80)
#define PROGRESS (WM_APP+81)
#define TERMINAL_OUTPUT (WM_APP+82)
#define TERMINAL_ENDED (WM_APP+83)
enum { S_LIST=5100,S_NAME,S_HOST,S_PORT,S_USER,S_DIR,S_KEY,S_SECRET,S_NEW,S_SAVE,S_REMOVE,S_CONNECT,S_KEY_PICK,S_FORGET };
enum { V_CONNECT=5200,V_DISCONNECT,V_UPLOAD,V_DOWNLOAD,V_CANCEL,V_LIST=5208,V_STATUS,V_FILES,V_TERMINAL };
enum { J_CONNECT=1,J_LIST,J_MKDIR,J_RENAME,J_DELETE,J_UPLOAD,J_DOWNLOAD,J_COPY,J_MOVE,J_TERMINAL };
typedef struct EmptyDialog { DLGTEMPLATE dialog; WORD menu,window_class,title; } EmptyDialog;
static int ssh_dpi(void){HDC dc=GetDC(NULL);int dpi=dc?GetDeviceCaps(dc,LOGPIXELSX):96;if(dc)ReleaseDC(NULL,dc);return dpi;}
static int dpi_scale(int value){return MulDiv(value,ssh_dpi(),96);}
static HWND ssh_hot_button;
static LRESULT CALLBACK ssh_button_proc(HWND h,UINT msg,WPARAM wp,LPARAM lp,UINT_PTR id,DWORD_PTR data){
    (void)id;(void)data;if(msg==WM_MOUSEMOVE&&ssh_hot_button!=h){if(ssh_hot_button)InvalidateRect(ssh_hot_button,NULL,TRUE);ssh_hot_button=h;TRACKMOUSEEVENT track={sizeof(track),TME_LEAVE,h,0};TrackMouseEvent(&track);InvalidateRect(h,NULL,TRUE);}
    if(msg==WM_MOUSELEAVE||msg==WM_NCDESTROY){if(ssh_hot_button==h)ssh_hot_button=NULL;InvalidateRect(h,NULL,TRUE);}
    if(msg==WM_ENABLE||msg==WM_SETFOCUS||msg==WM_KILLFOCUS)InvalidateRect(h,NULL,TRUE);
    return DefSubclassProc(h,msg,wp,lp);
}
static LRESULT draw_ssh_button(DRAWITEMSTRUCT *draw){
    if(draw->CtlType==ODT_LISTBOX){
        wchar_t label[SSH_NAME_CAP]=L"";
        if(draw->itemID!=(UINT)-1)SendMessageW(draw->hwndItem,LB_GETTEXT,draw->itemID,(LPARAM)label);
        nova_ui_draw_listbox_item(draw,ssh_dpi(),(HFONT)SendMessageW(draw->hwndItem,WM_GETFONT,0,0),label,nova_theme_panel());
        return TRUE;
    }
    BOOL selected=(draw->itemState&ODS_SELECTED)!=0||GetPropW(draw->hwndItem,L"NovaSelected")!=NULL;
    BOOL pressed=(draw->itemState&ODS_SELECTED)!=0;
    BOOL disabled=(draw->itemState&ODS_DISABLED)!=0;
    BOOL primary=(draw->CtlID==S_CONNECT||draw->CtlID==IDOK);
    BOOL is_seg=(draw->CtlID==V_FILES||draw->CtlID==V_TERMINAL);
    BOOL hot=ssh_hot_button==draw->hwndItem&&!disabled;
    HFONT font=(HFONT)SendMessageW(draw->hwndItem,WM_GETFONT,0,0);
    wchar_t text[128]=L"";GetWindowTextW(draw->hwndItem,text,128);
    COLORREF pbg=nova_ui_get_parent_bg(draw->hwndItem,nova_theme_panel());
    if(is_seg){
        nova_ui_draw_segmented_button(draw->hDC,draw->rcItem,ssh_dpi(),font,text,pbg,selected,hot,pressed,disabled,(draw->itemState&ODS_FOCUS)!=0);
    }else{
        nova_ui_draw_button(draw->hDC,draw->rcItem,ssh_dpi(),font,text,pbg,primary,selected&&!pressed,hot,pressed,disabled,(draw->itemState&ODS_FOCUS)!=0);
    }
    return TRUE;
}
static HWND control(HWND parent,const wchar_t *cls,const wchar_t *name,DWORD style,int id,int x,int y,int w,int h,HFONT font){
    BOOL is_button=!lstrcmpW(cls,L"BUTTON");
    BOOL is_edit=!lstrcmpW(cls,L"EDIT");
    if(is_button)style=(style&~BS_TYPEMASK)|BS_OWNERDRAW;
    HWND window=CreateWindowExW(0,cls,name,WS_CHILD|WS_VISIBLE|style,dpi_scale(x),dpi_scale(y),dpi_scale(w),dpi_scale(h),parent,(HMENU)(INT_PTR)id,GetModuleHandleW(NULL),NULL);
    SendMessageW(window,WM_SETFONT,(WPARAM)font,TRUE);SetWindowTheme(window,nova_light_theme?L"Explorer":L"DarkMode_Explorer",NULL);
    if(is_button)SetWindowSubclass(window,ssh_button_proc,1,0);
    if(is_edit)nova_ui_subclass_edit_focus(window);
    return window;
}
static void center_dialog(HWND h,int width,int height){
    RECT area;SystemParametersInfoW(SPI_GETWORKAREA,0,&area,0);width=min(dpi_scale(width),area.right-area.left);height=min(dpi_scale(height),area.bottom-area.top);
    SetWindowPos(h,NULL,area.left+(area.right-area.left-width)/2,area.top+(area.bottom-area.top-height)/2,width,height,SWP_NOZORDER);
    nova_apply_window_chrome(h);
}
typedef struct ServerDialog {
    SshServers servers;SshLogin *out;int selected;BOOL fixed,loading_fields,loaded_login;
    const SshCredentialStore *credential_store;HFONT font;HBRUSH brush,bg_brush,input_brush;
} ServerDialog;
enum { SERVER_SAVE_OK,SERVER_SAVE_CONFIG_ERROR,SERVER_SAVE_LOGIN_ERROR,SERVER_SAVE_ROLLBACK_ERROR };
static void credential_error(HWND h,DWORD error){
    wchar_t text[256];swprintf(text,256,nova_text(L"无法保存或清除本机登录信息（Windows 错误 %lu）。请重试。",L"Unable to save or clear local login details (Windows error %lu). Try again."),(unsigned long)error);
    nova_message_box(h,text,nova_text(L"SSH 登录信息",L"SSH login details"),MB_OK|MB_ICONERROR);
}
static int persist_server_change(ServerDialog *d,const SshServers *next,const SshLogin *login,int64_t removed_id,DWORD *error){
    *error=0;
    if(!ssh_servers_valid(next)){store_save_ssh_servers(next);return SERVER_SAVE_CONFIG_ERROR;}
    int64_t id=login?login->server.id:removed_id;SshCredentialSnapshot previous;
    nova_log_write(NOVA_LOG_INFO,"ssh_view","profile_update",L"server=%lld remove=%d",(long long)id,login==NULL);
    if(!ssh_credentials_snapshot(id,&previous,error,d->credential_store))return SERVER_SAVE_LOGIN_ERROR;
    BOOL ok=login?ssh_credentials_save(login,error,d->credential_store):ssh_credentials_delete(id,error,d->credential_store);
    int result=SERVER_SAVE_LOGIN_ERROR;
    if(ok){
        if(store_save_ssh_servers(next)){d->servers=*next;result=SERVER_SAVE_OK;}
        else {BOOL restored=ssh_credentials_restore(id,&previous,error,d->credential_store);nova_log_write(restored?NOVA_LOG_WARN:NOVA_LOG_ERROR,"ssh_view","profile_rollback",L"server=%lld ok=%d win32=%lu",(long long)id,restored,*error);result=restored?SERVER_SAVE_CONFIG_ERROR:SERVER_SAVE_ROLLBACK_ERROR;}
    }
    SecureZeroMemory(&previous,sizeof(previous));return result;
}
static BOOL save_result(HWND h,int result,DWORD error){
    nova_log_write(result==SERVER_SAVE_OK?NOVA_LOG_INFO:NOVA_LOG_ERROR,"ssh_view","profile_saved",L"result=%d win32=%lu",result,error);
    if(result==SERVER_SAVE_OK)return TRUE;
    if(result==SERVER_SAVE_LOGIN_ERROR)credential_error(h,error);
    else if(result==SERVER_SAVE_ROLLBACK_ERROR){
        wchar_t text[768];swprintf(text,768,nova_text(L"%ls\n\n原登录信息恢复失败（Windows 错误 %lu），请重新保存此服务器的登录信息。",L"%ls\n\nPrevious login details could not be restored (Windows error %lu). Save this server's login details again."),store_error(),(unsigned long)error);
        nova_message_box(h,text,nova_text(L"SSH 保存失败",L"SSH save failed"),MB_OK|MB_ICONERROR);
    }else nova_message_box(h,store_error(),L"NOVA Desktop",MB_OK|MB_ICONWARNING);
    return FALSE;
}
static void server_list(HWND h,ServerDialog *d){
    SendDlgItemMessageW(h,S_LIST,LB_RESETCONTENT,0,0);for(int i=0;i<d->servers.count;i++)SendDlgItemMessageW(h,S_LIST,LB_ADDSTRING,0,(LPARAM)d->servers.items[i].name);
    SendDlgItemMessageW(h,S_LIST,LB_SETCURSEL,d->selected,0);
    EnableWindow(GetDlgItem(h,S_NEW),!d->fixed&&d->servers.count<SSH_SERVER_LIMIT);EnableWindow(GetDlgItem(h,S_REMOVE),!d->fixed&&d->selected>=0);
    EnableWindow(GetDlgItem(h,S_CONNECT),d->selected>=0);
    EnableWindow(GetDlgItem(h,S_FORGET),d->selected>=0);
}
static void server_fields(HWND h,ServerDialog *d){
    SshServer empty={0};SshServer *s=d->selected>=0?&d->servers.items[d->selected]:&empty;wchar_t port[16];swprintf(port,16,L"%d",s->port?s->port:22);
    d->loading_fields=TRUE;d->loaded_login=FALSE;
    SetDlgItemTextW(h,S_NAME,s->name);SetDlgItemTextW(h,S_HOST,s->host);SetDlgItemTextW(h,S_PORT,port);SetDlgItemTextW(h,S_USER,s->user);SetDlgItemTextW(h,S_DIR,s->directory[0]?s->directory:L"/");
    SshLogin login={0};login.server=*s;DWORD error=0;BOOL found=FALSE,ok=TRUE;
    if(s->id>0&&s->host[0]&&s->user[0])ok=ssh_credentials_load(&login,&found,&error,d->credential_store);
    SetDlgItemTextW(h,S_SECRET,login.secret);SetDlgItemTextW(h,S_KEY,login.key_file);d->loaded_login=found;
    SecureZeroMemory(&login,sizeof(login));d->loading_fields=FALSE;server_list(h,d);
    if(ok)SetDlgItemTextW(h,5410,nova_text(L"登录信息仅保存在本机 Windows 凭据管理器。",L"Login details are saved locally in Windows Credential Manager."));
    else {wchar_t text[256];swprintf(text,256,nova_text(L"无法读取本机登录信息（Windows 错误 %lu）。原保存内容未被覆盖，可清除后重新填写。",L"Unable to read local login details (Windows error %lu). Saved data is unchanged; clear it to enter new details."),(unsigned long)error);SetDlgItemTextW(h,5410,text);}
}
static BOOL save_server(HWND h,ServerDialog *d){
    if(d->selected<0)return TRUE;
    SshServers *next=malloc(sizeof(*next));if(!next)return FALSE;*next=d->servers;SshServer *s=&next->items[d->selected];wchar_t port[24],*end;
    GetDlgItemTextW(h,S_NAME,s->name,SSH_NAME_CAP);GetDlgItemTextW(h,S_HOST,s->host,256);GetDlgItemTextW(h,S_USER,s->user,128);GetDlgItemTextW(h,S_DIR,s->directory,SSH_PATH_CAP);GetDlgItemTextW(h,S_PORT,port,24);
    long n=wcstol(port,&end,10);s->port=port[0]&&!*end&&n>=1&&n<=65535?(int)n:0;
    SshLogin login={0};login.server=*s;GetDlgItemTextW(h,S_SECRET,login.secret,512);GetDlgItemTextW(h,S_KEY,login.key_file,MAX_PATH);DWORD error=0;
    int result=persist_server_change(d,next,&login,0,&error);BOOL ok=save_result(h,result,error);
    if(ok){d->loaded_login=login.secret[0]||login.key_file[0];server_list(h,d);SetDlgItemTextW(h,5410,d->loaded_login?
        nova_text(L"服务器与登录信息已保存。密码/口令仅为当前 Windows 用户保存到本机。",L"Server and login details saved. Passwords/passphrases are stored locally for this Windows user."):
        nova_text(L"服务器已保存，登录信息已清除。",L"Server saved; login details cleared."));}
    SecureZeroMemory(&login,sizeof(login));free(next);return ok;
}
static INT_PTR CALLBACK server_proc(HWND h,UINT message,WPARAM wp,LPARAM lp){
    ServerDialog *d=(ServerDialog*)GetWindowLongPtrW(h,DWLP_USER);
    if(message==WM_INITDIALOG){d=(ServerDialog*)lp;SetWindowLongPtrW(h,DWLP_USER,(LONG_PTR)d);center_dialog(h,800,594);SetWindowTextW(h,nova_text(L"服务器管理 · SSH / SFTP",L"Servers · SSH / SFTP"));
        NovaTokens tok=nova_tokens();
        d->brush=CreateSolidBrush(tok.panel);d->bg_brush=CreateSolidBrush(tok.bg);d->input_brush=CreateSolidBrush(tok.input);
        d->font=nova_create_ui_font(ssh_dpi(),14,FW_NORMAL);
        HWND slist=control(h,L"LISTBOX",nova_text(L"已保存服务器",L"Saved servers"),WS_TABSTOP|WS_VSCROLL|LBS_NOTIFY|LBS_OWNERDRAWFIXED|LBS_HASSTRINGS|LBS_NOINTEGRALHEIGHT,S_LIST,16,18,192,414,d->font);
        SendMessageW(slist,LB_SETITEMHEIGHT,0,dpi_scale(30));
        HWND b_new=control(h,L"BUTTON",nova_text(L"新建",L"New"),WS_TABSTOP,S_NEW,16,446,90,32,d->font);
        HWND b_rem=control(h,L"BUTTON",nova_text(L"移除",L"Remove"),WS_TABSTOP,S_REMOVE,116,446,92,32,d->font);
        nova_ui_set_parent_bg(b_new,tok.bg);nova_ui_set_parent_bg(b_rem,tok.bg);
        const int ids[]={S_NAME,S_HOST,S_PORT,S_USER,S_DIR,S_KEY,S_SECRET};const wchar_t *labels[]={nova_text(L"名称",L"Name"),nova_text(L"主机",L"Host"),nova_text(L"端口",L"Port"),nova_text(L"用户名",L"Username"),nova_text(L"初始目录",L"Initial directory"),nova_text(L"私钥文件（不选 .pub；留空用密码）",L"Private key (not .pub; empty: password)"),nova_text(L"密码 / 私钥口令（本机保存）",L"Password / key passphrase (saved locally)")};
        const int caps[]={SSH_NAME_CAP,256,6,128,SSH_PATH_CAP,MAX_PATH,512};
        for(int i=0;i<7;i++){int y=18+i*61;control(h,L"STATIC",labels[i],0,5400+i,232,y,526,22,d->font);HWND edit=control(h,L"EDIT",L"",WS_TABSTOP|ES_AUTOHSCROLL|(ids[i]==S_SECRET?ES_PASSWORD:0),ids[i],232,y+24,ids[i]==S_KEY?436:526,30,d->font);SendMessageW(edit,EM_SETLIMITTEXT,caps[i]-1,0);SendMessageW(edit,EM_SETMARGINS,EC_LEFTMARGIN|EC_RIGHTMARGIN,MAKELPARAM(dpi_scale(8),dpi_scale(8)));}
        HWND b_pick=control(h,L"BUTTON",nova_text(L"浏览…",L"Browse…"),WS_TABSTOP,S_KEY_PICK,678,18+5*61+24,80,30,d->font);
        nova_ui_set_parent_bg(b_pick,tok.is_apple?tok.panel:tok.bg);
        control(h,L"STATIC",L"",0,5410,232,451,526,42,d->font);
        HWND b_save=control(h,L"BUTTON",nova_text(L"保存",L"Save"),WS_TABSTOP,S_SAVE,464,508,90,34,d->font);
        HWND b_conn=control(h,L"BUTTON",nova_text(L"连接",L"Connect"),WS_TABSTOP|BS_DEFPUSHBUTTON,S_CONNECT,564,508,90,34,d->font);
        HWND b_canc=control(h,L"BUTTON",nova_text(L"关闭",L"Close"),WS_TABSTOP,IDCANCEL,664,508,96,34,d->font);
        HWND b_forg=control(h,L"BUTTON",nova_text(L"清除登录信息",L"Forget login"),WS_TABSTOP,S_FORGET,16,508,192,34,d->font);
        nova_ui_set_parent_bg(b_save,tok.bg);nova_ui_set_parent_bg(b_conn,tok.bg);nova_ui_set_parent_bg(b_canc,tok.bg);nova_ui_set_parent_bg(b_forg,tok.bg);
        if(!d->servers.count&&!d->fixed){d->servers.count=1;d->selected=0;SshServer *s=&d->servers.items[0];s->id=store_new_id();s->port=22;lstrcpyW(s->name,nova_text(L"服务器 1",L"Server 1"));lstrcpyW(s->directory,L"/");}
        EnableWindow(GetDlgItem(h,S_LIST),!d->fixed);server_fields(h,d);return TRUE;
    }
    if(!d)return FALSE;
    switch(message){
    case WM_MEASUREITEM:if(((MEASUREITEMSTRUCT*)lp)->CtlType==ODT_LISTBOX){((MEASUREITEMSTRUCT*)lp)->itemHeight=dpi_scale(30);return TRUE;}break;
    case WM_DRAWITEM:return draw_ssh_button((DRAWITEMSTRUCT*)lp);
    case WM_COMMAND:
        if(HIWORD(wp)==EN_CHANGE&&!d->loading_fields&&d->loaded_login&&(LOWORD(wp)==S_HOST||LOWORD(wp)==S_PORT||LOWORD(wp)==S_USER)){
            d->loaded_login=FALSE;SetDlgItemTextW(h,S_SECRET,L"");SetDlgItemTextW(h,S_KEY,L"");SetDlgItemTextW(h,5410,nova_text(L"连接目标已改变，请重新填写此服务器的私钥或密码/口令后保存。",L"Connection target changed. Enter this server's key or password/passphrase before saving."));return TRUE;
        }
        if(LOWORD(wp)==S_LIST&&HIWORD(wp)==LBN_SELCHANGE){int index=(int)SendDlgItemMessageW(h,S_LIST,LB_GETCURSEL,0,0);if(index!=d->selected){if(save_server(h,d)){d->selected=index;server_fields(h,d);}else server_list(h,d);}return TRUE;}
        switch(LOWORD(wp)){
        case S_NEW:if(d->servers.count<SSH_SERVER_LIMIT&&save_server(h,d)){d->selected=d->servers.count++;SshServer *s=&d->servers.items[d->selected];ZeroMemory(s,sizeof(*s));s->id=store_new_id();s->port=22;swprintf(s->name,SSH_NAME_CAP,nova_text(L"服务器 %d",L"Server %d"),d->servers.count);lstrcpyW(s->directory,L"/");server_fields(h,d);}return TRUE;
        case S_SAVE:save_server(h,d);return TRUE;
        case S_FORGET:if(d->selected>=0){DWORD error=0;if(ssh_credentials_delete(d->servers.items[d->selected].id,&error,d->credential_store)){d->loaded_login=FALSE;SetDlgItemTextW(h,S_SECRET,L"");SetDlgItemTextW(h,S_KEY,L"");SetDlgItemTextW(h,5410,nova_text(L"已清除本机登录信息，下次连接需重新填写。",L"Local login details cleared. Enter them again to reconnect."));}else credential_error(h,error);}return TRUE;
        case S_REMOVE:if(d->selected>=0){wchar_t prompt[256];swprintf(prompt,256,nova_text(L"移除服务器「%ls」及本机登录信息？\n服务器上的文件不会被删除。",L"Remove server \"%ls\" and its local login details?\nNo server files will be deleted."),d->servers.items[d->selected].name);if(nova_message_box(h,prompt,L"NOVA Desktop",MB_YESNO|MB_DEFBUTTON2|MB_ICONQUESTION)==IDYES){
            SshServers *next=malloc(sizeof(*next));if(!next)return TRUE;*next=d->servers;memmove(&next->items[d->selected],&next->items[d->selected+1],(size_t)(next->count-d->selected-1)*sizeof(SshServer));next->count--;
            DWORD error=0;int result=persist_server_change(d,next,NULL,d->servers.items[d->selected].id,&error);
            if(save_result(h,result,error)){d->selected=next->count?min(d->selected,next->count-1):-1;server_fields(h,d);}free(next);}}return TRUE;
        case S_KEY_PICK:{wchar_t path[MAX_PATH]=L"";OPENFILENAMEW dialog={0};dialog.lStructSize=sizeof(dialog);dialog.hwndOwner=h;dialog.lpstrFile=path;dialog.nMaxFile=MAX_PATH;dialog.Flags=OFN_FILEMUSTEXIST|OFN_NOCHANGEDIR;dialog.lpstrTitle=nova_text(L"选择 SSH 私钥",L"Select SSH private key");if(GetOpenFileNameW(&dialog))SetDlgItemTextW(h,S_KEY,path);return TRUE;}
        case IDOK:case S_CONNECT:
            GetDlgItemTextW(h,S_SECRET,d->out->secret,512);GetDlgItemTextW(h,S_KEY,d->out->key_file,MAX_PATH);
            if(!d->out->secret[0]&&!d->out->key_file[0]){nova_message_box(h,nova_text(L"请填写服务器账号的登录密码，或选择 SSH 私钥。只填写主机和用户名无法完成登录。",L"Enter the server account password or select an SSH private key. A host and username alone cannot complete login."),nova_text(L"需要 SSH 登录凭据",L"SSH login credentials required"),MB_OK|MB_ICONWARNING);SetFocus(GetDlgItem(h,S_SECRET));return TRUE;}
            if(d->selected>=0&&save_server(h,d)){d->out->server=d->servers.items[d->selected];EndDialog(h,IDOK);}return TRUE;
        case IDCANCEL:EndDialog(h,IDCANCEL);return TRUE;
        }break;
    case DM_GETDEFID:SetWindowLongPtrW(h,DWLP_MSGRESULT,MAKELRESULT(S_CONNECT,DC_HASDEFID));return TRUE;
    case WM_ERASEBKGND:{RECT r;GetClientRect(h,&r);FillRect((HDC)wp,&r,d->bg_brush?d->bg_brush:d->brush);return TRUE;}
    case WM_PAINT:{
        PAINTSTRUCT ps;HDC dc=BeginPaint(h,&ps);
        NovaTokens tok=nova_tokens();
        int cur_dpi=ssh_dpi();
        if(tok.is_apple){
            RECT card={dpi_scale(220),dpi_scale(10),dpi_scale(774),dpi_scale(498)};
            nova_ui_draw_card(dc,card,cur_dpi,tok.bg);
        }
        nova_ui_draw_input_frame(dc,h,GetDlgItem(h,S_LIST),cur_dpi,tok.bg,tok.panel);
        COLORREF edit_pbg=tok.is_apple?tok.panel:tok.bg;
        const int framed[]={S_NAME,S_HOST,S_PORT,S_USER,S_DIR,S_KEY,S_SECRET};
        for(unsigned i=0;i<sizeof(framed)/sizeof(framed[0]);i++)nova_ui_draw_input_frame(dc,h,GetDlgItem(h,framed[i]),cur_dpi,edit_pbg,tok.input);
        EndPaint(h,&ps);return TRUE;
    }
    case WM_CTLCOLORDLG:return (INT_PTR)(d->bg_brush?d->bg_brush:d->brush);
    case WM_CTLCOLORSTATIC:{
        NovaTokens tok=nova_tokens();
        SetTextColor((HDC)wp,GetDlgCtrlID((HWND)lp)==5410?tok.muted:tok.text);
        SetBkColor((HDC)wp,tok.is_apple?tok.panel:tok.bg);
        return (INT_PTR)(tok.is_apple?d->brush:(d->bg_brush?d->bg_brush:d->brush));
    }
    case WM_CTLCOLOREDIT:SetTextColor((HDC)wp,nova_theme_text());SetBkColor((HDC)wp,nova_theme_input());return (INT_PTR)(d->input_brush?d->input_brush:d->brush);
    case WM_CTLCOLORLISTBOX:SetTextColor((HDC)wp,nova_theme_text());SetBkColor((HDC)wp,nova_theme_panel());return (INT_PTR)d->brush;
    case WM_CLOSE:EndDialog(h,IDCANCEL);return TRUE;
    }
    return FALSE;
}
BOOL ssh_choose_server(HWND owner,int64_t fixed_id,SshLogin *login){
    ServerDialog *d=calloc(1,sizeof(*d));if(!d)return FALSE;d->out=login;d->selected=-1;d->fixed=fixed_id!=0;
    if(!store_load_ssh_servers(&d->servers)){nova_message_box(owner,store_error(),L"NOVA Desktop",MB_OK|MB_ICONWARNING);free(d);return FALSE;}
    for(int i=0;i<d->servers.count;i++)if(!fixed_id||d->servers.items[i].id==fixed_id){d->selected=i;break;}
    if(fixed_id&&d->selected<0){nova_message_box(owner,nova_text(L"此服务器配置已被移除。请从服务器管理中新建连接。",L"This server profile was removed. Create a connection in Servers."),L"NOVA Desktop",MB_OK|MB_ICONWARNING);free(d);return FALSE;}
    EmptyDialog empty={0};empty.dialog.style=WS_POPUP|WS_CAPTION|WS_SYSMENU|DS_MODALFRAME|DS_CENTER;empty.dialog.cx=450;empty.dialog.cy=320;
    INT_PTR result=DialogBoxIndirectParamW(GetModuleHandleW(NULL),&empty.dialog,GetAncestor(owner,GA_ROOT),server_proc,(LPARAM)d);
    if(d->font)DeleteObject(d->font);
    if(d->brush)DeleteObject(d->brush);
    if(d->bg_brush)DeleteObject(d->bg_brush);
    if(d->input_brush)DeleteObject(d->input_brush);
    SecureZeroMemory(d,sizeof(*d));free(d);if(result!=IDOK)SecureZeroMemory(login,sizeof(*login));return result==IDOK;
}
BOOL ssh_pick_server(HWND owner,HWND anchor,SshLogin *login){
    SshServers *servers=calloc(1,sizeof(*servers));if(!servers)return FALSE;
    if(!store_load_ssh_servers(servers)){nova_message_box(owner,store_error(),L"NOVA Desktop",MB_OK|MB_ICONWARNING);free(servers);return FALSE;}
    if(!servers->count){free(servers);return ssh_choose_server(owner,0,login);}
    NovaPopupItem items[SSH_SERVER_LIMIT+2];int n=0;
    for(int i=0;i<servers->count&&i<SSH_SERVER_LIMIT;i++){
        items[n++]=(NovaPopupItem){NOVA_POPUP_ITEM,(UINT)(i+1),servers->items[i].name,NULL,FALSE,FALSE,NULL,0};
    }
    items[n++]=(NovaPopupItem){NOVA_POPUP_SEPARATOR,0,NULL,NULL,FALSE,FALSE,NULL,0};
    items[n++]=(NovaPopupItem){NOVA_POPUP_ITEM,SSH_SERVER_LIMIT+1,nova_text(L"管理服务器…",L"Manage servers…"),NULL,FALSE,FALSE,NULL,0};
    RECT area;GetWindowRect(anchor,&area);
    UINT id=nova_popup_menu_track(owner,area,NOVA_POPUP_ALIGN_LEFT,items,n);
    int64_t server_id=id>=1&&id<=(UINT)servers->count?servers->items[id-1].id:0;free(servers);
    if(!id)return FALSE;
    return ssh_choose_server(owner,server_id,login);
}
typedef struct TextDialog { const wchar_t *title; wchar_t *text; int cap;HBRUSH brush,bg_brush,input_brush;HFONT font; } TextDialog;
static INT_PTR CALLBACK text_proc(HWND h,UINT msg,WPARAM wp,LPARAM lp){
    TextDialog *d=(TextDialog*)GetWindowLongPtrW(h,DWLP_USER);
    if(msg==WM_INITDIALOG){d=(TextDialog*)lp;SetWindowLongPtrW(h,DWLP_USER,(LONG_PTR)d);center_dialog(h,490,164);SetWindowTextW(h,d->title);HFONT font=d->font?d->font:GetStockObject(DEFAULT_GUI_FONT);
        NovaTokens tok=nova_tokens();
        control(h,L"STATIC",nova_text(L"名称",L"Name"),0,99,20,16,434,18,font);
        HWND edit=control(h,L"EDIT",d->text,WS_TABSTOP|ES_AUTOHSCROLL,100,20,38,434,30,font);
        SendMessageW(edit,EM_SETLIMITTEXT,d->cap-1,0);SendMessageW(edit,EM_SETMARGINS,EC_LEFTMARGIN|EC_RIGHTMARGIN,MAKELPARAM(dpi_scale(8),dpi_scale(8)));
        HWND bok=control(h,L"BUTTON",nova_text(L"确定",L"OK"),WS_TABSTOP|BS_DEFPUSHBUTTON,IDOK,260,82,92,32,font);
        HWND bcanc=control(h,L"BUTTON",nova_text(L"取消",L"Cancel"),WS_TABSTOP,IDCANCEL,362,82,92,32,font);
        nova_ui_set_parent_bg(bok,tok.bg);nova_ui_set_parent_bg(bcanc,tok.bg);
        SetFocus(edit);SendMessageW(edit,EM_SETSEL,0,-1);return FALSE;}
    if(msg==DM_GETDEFID){SetWindowLongPtrW(h,DWLP_MSGRESULT,MAKELRESULT(IDOK,DC_HASDEFID));return TRUE;}
    if(msg==WM_ERASEBKGND){RECT r;GetClientRect(h,&r);FillRect((HDC)wp,&r,d->bg_brush?d->bg_brush:d->brush);return TRUE;}
    if(msg==WM_PAINT){PAINTSTRUCT ps;HDC dc=BeginPaint(h,&ps);
        NovaTokens tok=nova_tokens();int cur_dpi=ssh_dpi();
        if(tok.is_apple){RECT card={dpi_scale(10),dpi_scale(8),dpi_scale(464),dpi_scale(74)};nova_ui_draw_card(dc,card,cur_dpi,tok.bg);}
        nova_ui_draw_input_frame(dc,h,GetDlgItem(h,100),cur_dpi,tok.is_apple?tok.panel:tok.bg,tok.input);
        EndPaint(h,&ps);return TRUE;}
    if(msg==WM_COMMAND&&LOWORD(wp)==IDOK){GetDlgItemTextW(h,100,d->text,d->cap);EndDialog(h,IDOK);return TRUE;}
    if(msg==WM_DRAWITEM)return draw_ssh_button((DRAWITEMSTRUCT*)lp);
    if(msg==WM_CTLCOLORDLG)return (INT_PTR)(d->bg_brush?d->bg_brush:d->brush);
    if(msg==WM_CTLCOLOREDIT){SetTextColor((HDC)wp,nova_theme_text());SetBkColor((HDC)wp,nova_theme_input());return (INT_PTR)(d->input_brush?d->input_brush:d->brush);}
    if(msg==WM_CTLCOLORSTATIC){NovaTokens tok=nova_tokens();SetTextColor((HDC)wp,tok.text);SetBkColor((HDC)wp,tok.is_apple?tok.panel:tok.bg);return (INT_PTR)(tok.is_apple?d->brush:(d->bg_brush?d->bg_brush:d->brush));}
    if(msg==WM_CLOSE||(msg==WM_COMMAND&&LOWORD(wp)==IDCANCEL)){EndDialog(h,IDCANCEL);return TRUE;}return FALSE;
}
static BOOL ask_text(HWND owner,const wchar_t *title,wchar_t *text,int cap){TextDialog data={title,text,cap,NULL,NULL,NULL,NULL};data.brush=CreateSolidBrush(nova_theme_panel());data.bg_brush=CreateSolidBrush(nova_theme_bg());data.input_brush=CreateSolidBrush(nova_theme_input());data.font=nova_create_ui_font(ssh_dpi(),14,FW_NORMAL);EmptyDialog empty={0};empty.dialog.style=WS_POPUP|WS_CAPTION|WS_SYSMENU|DS_MODALFRAME;empty.dialog.cx=280;empty.dialog.cy=90;INT_PTR result=DialogBoxIndirectParamW(GetModuleHandleW(NULL),&empty.dialog,GetAncestor(owner,GA_ROOT),text_proc,(LPARAM)&data);if(data.font)DeleteObject(data.font);if(data.brush)DeleteObject(data.brush);if(data.bg_brush)DeleteObject(data.bg_brush);if(data.input_brush)DeleteObject(data.input_brush);return result==IDOK;}

typedef struct RemoteView {
    HWND window,list,status,buttons[6];HFONT font;HBRUSH brush;
    HWND terminal,modes[2];BOOL terminal_mode,terminal_running,terminal_opened;
    CRITICAL_SECTION terminal_lock;char terminal_input[65536],terminal_output[65536];size_t input_length,output_length;BOOL output_posted;
    int terminal_columns,terminal_rows;BOOL terminal_resize;
    int64_t server_id;wchar_t path[SSH_PATH_CAP],request_path[SSH_PATH_CAP],other[SSH_PATH_CAP],local[MAX_PATH],pending_command[SSH_PATH_CAP];
    SshLogin login;SshEntry *entries;int count,job;BOOL busy,connected,runtime;volatile LONG stopping;
    HANDLE thread,event,cancel,input_event;SshResult result;NovaLogSpan log_job;
} RemoteView;
static int worker_count;
static struct { int64_t server_id;wchar_t path[SSH_PATH_CAP];BOOL cut,valid; } clipboard;
static RemoteView *view_state(HWND view){return (RemoteView*)GetWindowLongPtrW(view,GWLP_USERDATA);}
static void layout_view(RemoteView *v);
static void set_view_mode(RemoteView *v,BOOL terminal);
static void show_status(RemoteView *v,const wchar_t *text){SetWindowTextW(v->status,text);if(v->terminal_mode)layout_view(v);}
static void show_terminal_status(RemoteView *v){
    if(v->busy){show_status(v,nova_text(L"文件操作进行中；终端会话保留，输入将在操作完成后发送。",L"File operation in progress; the terminal session is retained and input will be sent when it finishes."));return;}
    wchar_t text[1024];swprintf(text,1024,nova_text(L"%ls@%ls:%d · 交互终端\r\nCtrl+C 中断 · Ctrl+Shift+C/V 复制/粘贴 · Ctrl+Shift+T 切换视图",L"%ls@%ls:%d · Terminal\r\nCtrl+C interrupt · Ctrl+Shift+C/V copy/paste · Ctrl+Shift+T switch view"),v->login.server.user,v->login.server.host,v->login.server.port);show_status(v,text);
}
static void controls_enabled(RemoteView *v){
    for(int i=0;i<6;i++)EnableWindow(v->buttons[i],i==4?v->busy:i==1?v->thread!=NULL:!v->busy&&(i==0||v->connected));
    EnableWindow(v->list,!v->busy&&v->connected);
    terminal_view_enable_input(v->terminal,v->connected&&v->terminal_running);
}
static BOOL terminal_send(void *context,const char *data,size_t length){
    RemoteView *v=context;if(!v->connected||!v->terminal_running)return FALSE;
    EnterCriticalSection(&v->terminal_lock);BOOL ok=length<=sizeof(v->terminal_input)-v->input_length;
    if(ok){memcpy(v->terminal_input+v->input_length,data,length);v->input_length+=length;}LeaveCriticalSection(&v->terminal_lock);if(ok)SetEvent(v->input_event);return ok;
}
static BOOL send_terminal_command(RemoteView *v,const wchar_t *command){
    char bytes[SSH_PATH_CAP*4+1];int n=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,command,-1,bytes,sizeof(bytes)-1,NULL,NULL);if(n<=0)return FALSE;
    bytes[n-1]='\r';BOOL ok=terminal_send(v,bytes,(size_t)n);SecureZeroMemory(bytes,sizeof(bytes));
    if(!ok)show_status(v,nova_text(L"命令未发送，请稍后重试。",L"The command was not sent; try again shortly."));
    return ok;
}
static void terminal_details(RemoteView *v,const wchar_t *details){
    char encoded[(SSH_PATH_CAP+4096)*4];int n=WideCharToMultiByte(CP_UTF8,0,details,-1,encoded,sizeof(encoded),NULL,NULL);
    if(n>0){terminal_view_feed(v->terminal,"\r\n",2);terminal_view_feed(v->terminal,encoded,(size_t)n-1);terminal_view_feed(v->terminal,"\r\n",2);}
}
static void terminal_resize(void *context,int columns,int rows){RemoteView *v=context;EnterCriticalSection(&v->terminal_lock);v->terminal_columns=columns;v->terminal_rows=rows;v->terminal_resize=TRUE;LeaveCriticalSection(&v->terminal_lock);SetEvent(v->input_event);}
static void terminal_drain(RemoteView *v){
    char data[65536];EnterCriticalSection(&v->terminal_lock);size_t length=v->output_length;memcpy(data,v->terminal_output,length);v->output_length=0;v->output_posted=FALSE;LeaveCriticalSection(&v->terminal_lock);
    if(length){terminal_view_feed(v->terminal,data,length);SetEvent(v->input_event);}
}
static void terminal_notice(RemoteView *v,const SshResult *result){
    SshResult *copy=malloc(sizeof(*copy));if(copy){*copy=*result;copy->entries=NULL;copy->output=NULL;if(!PostMessageW(v->window,TERMINAL_ENDED,0,(LPARAM)copy))free(copy);}
}
static BOOL terminal_pump(RemoteView *v,SshClient *client,char *pending,size_t *length,size_t *offset,int *columns,int *rows,BOOL *activity){
    *activity=FALSE;
    SshResult result={0};int new_columns,new_rows;BOOL resize;size_t room;
    EnterCriticalSection(&v->terminal_lock);
    if(*offset==*length){*offset=0;*length=v->input_length;memcpy(pending,v->terminal_input,*length);SecureZeroMemory(v->terminal_input,v->input_length);v->input_length=0;}
    new_columns=v->terminal_columns;new_rows=v->terminal_rows;resize=v->terminal_resize;v->terminal_resize=FALSE;room=sizeof(v->terminal_output)-v->output_length;
    LeaveCriticalSection(&v->terminal_lock);
    if(resize&&(new_columns!=*columns||new_rows!=*rows)){if(!ssh_client_terminal_resize(client,new_columns,new_rows,&result))goto ended;*columns=new_columns;*rows=new_rows;*activity=TRUE;}
    if(*offset<*length){size_t written;if(!ssh_client_terminal_write(client,pending+*offset,*length-*offset,&written,&result))goto ended;*offset+=written;if(written)*activity=TRUE;if(*offset==*length)SecureZeroMemory(pending,*length);}
    /* Backpressure preserves every byte of escape sequences under sustained output. */
    if(room){char data[8192];size_t received;BOOL eof;if(!ssh_client_terminal_read(client,data,min(room,sizeof(data)),&received,&eof,&result))goto ended;
        if(received){*activity=TRUE;EnterCriticalSection(&v->terminal_lock);memcpy(v->terminal_output+v->output_length,data,received);v->output_length+=received;BOOL post=!v->output_posted;v->output_posted=TRUE;LeaveCriticalSection(&v->terminal_lock);if(post)PostMessageW(v->window,TERMINAL_OUTPUT,0,0);}
        if(eof)goto ended;
    }return TRUE;
ended:terminal_notice(v,&result);return FALSE;
}
static void report_progress(void *context,int percent){RemoteView *v=context;PostMessageW(v->window,PROGRESS,(WPARAM)max(0,min(100,percent)),0);}
static DWORD WINAPI remote_worker(void *context){
    RemoteView *v=context;SshClient *client=NULL;BOOL terminal=FALSE,activity=FALSE;char pending[65536];size_t length=0,offset=0;int columns=80,rows=24;
    for(;;){DWORD wake=terminal?ssh_client_terminal_wait(client,v->event,v->input_event,activity?0:INFINITE):WaitForSingleObject(v->event,INFINITE);if(InterlockedCompareExchange(&v->stopping,0,0))break;
        if(wake!=WAIT_OBJECT_0){terminal=terminal_pump(v,client,pending,&length,&offset,&columns,&rows,&activity);if(!terminal){ssh_client_close(client);client=NULL;}continue;}
        NovaLogSpan span=v->log_job;
        nova_log_write(NOVA_LOG_INFO,"ssh_view","worker_started",L"op=%ld job=%d",span.id,v->job);
        SshResult *r=&v->result;ZeroMemory(r,sizeof(*r));
        if(v->job==J_CONNECT){terminal=FALSE;SecureZeroMemory(pending,sizeof(pending));length=offset=0;ssh_client_close(client);client=ssh_client_connect(&v->login,v->cancel,r);if(client){ssh_client_set_progress(client,report_progress,v);ssh_client_list(client,v->request_path,r);}}
        else if(!client){r->code=1;lstrcpyW(r->error,nova_text(L"SSH 已断开；未执行操作。",L"SSH is disconnected; no operation was executed."));}
        else switch(v->job){
        case J_LIST:ssh_client_list(client,v->request_path,r);break;
        case J_MKDIR:ssh_client_mkdir(client,v->other,r);break;
        case J_RENAME:case J_MOVE:ssh_client_rename(client,v->other,v->request_path,r);break;
        case J_DELETE:ssh_client_delete(client,v->other,r);break;
        case J_UPLOAD:case J_DOWNLOAD:ssh_client_transfer(client,v->job==J_UPLOAD,v->local,v->other,r);break;
        case J_COPY:ssh_client_copy(client,v->other,v->request_path,r);break;
        case J_TERMINAL:
            EnterCriticalSection(&v->terminal_lock);columns=v->terminal_columns;rows=v->terminal_rows;v->terminal_resize=FALSE;LeaveCriticalSection(&v->terminal_lock);
            terminal=ssh_client_terminal_open(client,v->request_path,columns,rows,r);activity=TRUE;break;
        }
        if(r->code==3||(r->code&&(!ssh_client_healthy(client)||v->job==J_TERMINAL))){terminal=FALSE;ssh_client_close(client);client=NULL;}
        if(InterlockedCompareExchange(&v->stopping,0,0))break;
        nova_log_write(r->code?NOVA_LOG_WARN:NOVA_LOG_INFO,"ssh_view","worker_result",L"op=%ld connection=%ld status=%d",span.id,ssh_client_log_id(client),r->code);
        BOOL posted=PostMessageW(v->window,DONE,client!=NULL,0);DWORD post_error=posted?0:GetLastError();
        nova_log_write(posted?NOVA_LOG_INFO:NOVA_LOG_ERROR,"ssh_view","completion_posted",L"op=%ld ok=%d win32=%lu",span.id,posted,post_error);
        if(!posted)break;
    }
    SecureZeroMemory(pending,sizeof(pending));ssh_client_close(client);return 0;
}
static BOOL submit(RemoteView *v,int job){
    if(v->busy){nova_log_write(NOVA_LOG_WARN,"ssh_view","request_rejected",L"job=%d reason=busy",job);return FALSE;}
    if(!v->connected&&job!=J_CONNECT){nova_log_write(NOVA_LOG_WARN,"ssh_view","request_rejected",L"job=%d reason=disconnected",job);show_status(v,nova_text(L"请先连接此服务器；未在本机执行任何操作。",L"Connect to this server first; nothing was executed locally."));return FALSE;}
    if(!v->thread){
        if(worker_count>=4){nova_log_write(NOVA_LOG_WARN,"ssh_view","request_rejected",L"job=%d reason=worker_limit",job);show_status(v,nova_text(L"最多同时使用 4 个远程标签，请先断开一个连接。",L"At most 4 remote tabs can be active. Disconnect one first."));return FALSE;}
        v->thread=CreateThread(NULL,0,remote_worker,v,0,NULL);if(!v->thread){nova_log_write(NOVA_LOG_ERROR,"ssh_view","worker_create_failed",L"job=%d win32=%lu",job,GetLastError());show_status(v,nova_text(L"无法启动 SSH 工作线程。",L"Unable to start SSH worker."));return FALSE;}worker_count++;
    }
    v->log_job=nova_log_begin("ssh_view","request",0);nova_log_write(NOVA_LOG_INFO,"ssh_view","request_accepted",L"op=%ld server=%lld job=%d",v->log_job.id,(long long)v->server_id,job);
    ResetEvent(v->cancel);v->job=job;v->busy=TRUE;controls_enabled(v);show_status(v,nova_text(L"正在处理…（远程写操作和命令不会自动重试）",L"Working… (remote writes and commands are never retried automatically)"));SetEvent(v->event);return TRUE;
}
static void stop_worker(RemoteView *v){
    if(v->thread){InterlockedExchange(&v->stopping,TRUE);SetEvent(v->cancel);SetEvent(v->event);WaitForSingleObject(v->thread,INFINITE);CloseHandle(v->thread);v->thread=NULL;worker_count--;InterlockedExchange(&v->stopping,FALSE);}
    if(v->log_job.id){nova_log_write(NOVA_LOG_WARN,"ssh_view","request_discarded",L"op=%ld reason=stopping",v->log_job.id);nova_log_end(v->log_job,FALSE,ERROR_CANCELLED);v->log_job.id=0;}
    v->busy=v->connected=v->terminal_running=FALSE;controls_enabled(v);ssh_result_dispose(&v->result);SecureZeroMemory(v->login.secret,sizeof(v->login.secret));SecureZeroMemory(v->login.key_file,sizeof(v->login.key_file));
    SecureZeroMemory(v->pending_command,sizeof(v->pending_command));
    terminal_drain(v);EnterCriticalSection(&v->terminal_lock);SecureZeroMemory(v->terminal_input,sizeof(v->terminal_input));v->input_length=0;LeaveCriticalSection(&v->terminal_lock);
    MSG message;while(PeekMessageW(&message,v->window,DONE,TERMINAL_ENDED,PM_REMOVE)){if(message.message==TERMINAL_ENDED)free((void*)message.lParam);}controls_enabled(v);
}
static void trust_target(const SshServer *server,wchar_t *target){swprintf(target,384,L"NOVA Desktop SSH host:%ls:%d",server->host,server->port);}
BOOL ssh_view_connect(HWND window,const SshLogin *login){
    RemoteView *v=view_state(window);if(!v||v->busy||login->server.id!=v->server_id)return FALSE;
    stop_worker(v);v->terminal_opened=FALSE;terminal_view_reset(v->terminal);
    v->login=*login;wchar_t target[384];trust_target(&login->server,target);PCREDENTIALW credential=NULL;
    if(CredReadW(target,CRED_TYPE_GENERIC,0,&credential)){if(credential->CredentialBlobSize==64){memcpy(v->login.fingerprint,credential->CredentialBlob,64);v->login.fingerprint[64]=0;}CredFree(credential);}
    lstrcpyW(v->request_path,v->path);return submit(v,J_CONNECT);
}
static void refresh_remote(RemoteView *v){if(v->busy)return;lstrcpyW(v->request_path,v->path);submit(v,J_LIST);}
static int selected(RemoteView *v){int row=ListView_GetNextItem(v->list,-1,LVNI_SELECTED);return row>=0&&row<v->count?row:-1;}
static void populate(RemoteView *v,SshResult *r){
    ListView_DeleteAllItems(v->list);free(v->entries);v->entries=r->entries;r->entries=NULL;v->count=r->count;
    for(int i=0;i<v->count;i++){SshEntry *e=&v->entries[i];LVITEMW item={0};item.mask=LVIF_TEXT;item.iItem=i;item.pszText=e->name;ListView_InsertItem(v->list,&item);
        wchar_t size[40],permissions[24];if(e->directory)lstrcpyW(size,nova_text(L"目录",L"Folder"));else swprintf(size,40,L"%llu",e->size);swprintf(permissions,24,L"%04lo",e->permissions&07777);ListView_SetItemText(v->list,i,1,size);ListView_SetItemText(v->list,i,2,permissions);if(e->link)ListView_SetItemText(v->list,i,1,(LPWSTR)nova_text(L"符号链接",L"Symlink"));}
    lstrcpyW(v->path,r->path);SendMessageW(GetParent(v->window),SSH_VIEW_NAVIGATED,(WPARAM)v->window,0);
}
static void finish(RemoteView *v,BOOL connected){
    NovaLogSpan span=v->log_job;v->log_job.id=0;
    nova_log_write(NOVA_LOG_INFO,"ssh_view","completion_consumed",L"op=%ld status=%d connected=%d",span.id,v->result.code,connected);
    if(span.id)nova_log_end(span,v->result.code==0,v->result.cancelled?ERROR_CANCELLED:(DWORD)v->result.native_error);
    v->busy=FALSE;v->connected=connected;if(!connected)v->terminal_running=FALSE;SshResult *r=&v->result;
    if(r->code==2){
        wchar_t hash[80],message[768];MultiByteToWideChar(CP_ACP,0,r->fingerprint,-1,hash,80);swprintf(message,768,nova_text(L"首次连接到 %ls:%d。\n\nSHA256（十六进制）：\n%ls\n\n请通过可信渠道核对指纹。信任并连接？",L"First connection to %ls:%d.\n\nSHA256 (hexadecimal):\n%ls\n\nVerify this fingerprint through a trusted channel. Trust and connect?"),v->login.server.host,v->login.server.port,hash);
        if(nova_message_box(v->window,message,nova_text(L"核验 SSH 主机",L"Verify SSH host"),MB_YESNO|MB_ICONQUESTION|MB_DEFBUTTON2)==IDYES){
            wchar_t target[384];trust_target(&v->login.server,target);CREDENTIALW credential={0};credential.Type=CRED_TYPE_GENERIC;credential.TargetName=target;credential.CredentialBlobSize=64;credential.CredentialBlob=(LPBYTE)r->fingerprint;credential.Persist=CRED_PERSIST_LOCAL_MACHINE;
            if(CredWriteW(&credential,0)){strcpy(v->login.fingerprint,r->fingerprint);ssh_result_dispose(r);submit(v,J_CONNECT);return;}
            show_status(v,nova_text(L"无法保存主机指纹；未连接。",L"Unable to save the host fingerprint; not connected."));
        }else show_status(v,nova_text(L"未信任主机，连接已取消。",L"Host was not trusted; connection cancelled."));
    }else if(r->code){
        wchar_t *details=calloc(SSH_PATH_CAP+4096,sizeof(wchar_t));
        if(details){wchar_t methods[256]=L"";MultiByteToWideChar(CP_UTF8,0,r->auth_methods,-1,methods,256);
            swprintf(details,SSH_PATH_CAP+4096,nova_text(L"服务器：%ls:%d\r\n目录：%ls\r\n失败阶段：%ls\r\nWindows 错误：%d\r\nSSH 错误：%d\r\nSFTP 错误：%lu\r\n服务器支持的认证方式：%ls\r\n\r\n%ls",L"Server: %ls:%d\r\nDirectory: %ls\r\nFailed stage: %ls\r\nWindows error: %d\r\nSSH error: %d\r\nSFTP error: %lu\r\nServer authentication methods: %ls\r\n\r\n%ls"),v->login.server.host,v->login.server.port,v->request_path,ssh_phase_name(r->phase),r->native_error,r->ssh_error,r->sftp_error,methods[0]?methods:nova_text(L"尚未取得",L"Not obtained"),r->error[0]?r->error:nova_text(L"操作失败；请检查连接和权限。",L"Operation failed; check the connection and permissions."));
            terminal_details(v,details);
            if(v->job==J_CONNECT&&!r->cancelled)nova_message_box(GetAncestor(v->window,GA_ROOT),details,nova_text(L"SSH 连接失败 · 完整错误详情",L"SSH connection failed · full error details"),MB_OK|MB_ICONERROR);
            free(details);
        }
        show_status(v,nova_text(L"操作失败；完整错误详情已保留在终端视图，可切换查看并复制。",L"Operation failed; switch to Terminal to view and copy the retained error details."));
    }
    else if(v->job==J_TERMINAL){
        v->terminal_opened=v->terminal_running=TRUE;
        show_terminal_status(v);
    }else {if(r->entries)populate(v,r);show_status(v,nova_text(L"SSH 已连接。文件操作遵循服务器权限；上传和下载不会覆盖已有目标。",L"SSH connected. Server permissions apply; uploads and downloads do not overwrite existing destinations."));}
    SecureZeroMemory(v->login.secret,sizeof(v->login.secret));SecureZeroMemory(v->login.key_file,sizeof(v->login.key_file));int job=v->job;BOOL success=!r->code;ssh_result_dispose(r);controls_enabled(v);
    if(success&&job==J_TERMINAL&&v->pending_command[0]){send_terminal_command(v,v->pending_command);SecureZeroMemory(v->pending_command,sizeof(v->pending_command));}
    if(!success)SecureZeroMemory(v->pending_command,sizeof(v->pending_command));
    if(v->connected&&v->terminal_mode&&!v->terminal_opened&&job!=J_TERMINAL)set_view_mode(v,TRUE);
    if(success&&job==J_TERMINAL&&v->terminal_mode&&IsChild(v->window,GetFocus()))SetFocus(v->terminal);
    if(success&&job!=J_TERMINAL&&v->terminal_mode&&v->terminal_running&&!v->busy)show_terminal_status(v);
    if(success&&job>=J_MKDIR&&job<=J_MOVE)refresh_remote(v);
}
BOOL ssh_view_location(HWND window,wchar_t *location,size_t capacity){RemoteView *v=view_state(window);return v&&ssh_location_format(location,capacity,v->server_id,v->path);}
void ssh_view_title(HWND window,wchar_t *title,int capacity){RemoteView *v=view_state(window);if(!v||capacity<128)return;const wchar_t *name=wcsrchr(v->path,L'/');swprintf(title,capacity,L"%.50ls · %.60ls",v->login.server.name[0]?v->login.server.name:L"SSH",name&&name[1]?name+1:L"/");}
BOOL ssh_view_navigate(HWND window,const wchar_t *location){
    RemoteView *v=view_state(window);if(!v||v->busy)return FALSE;int64_t id;const wchar_t *path=location;
    if(ssh_location_parse(location,&id,&path)&&id!=v->server_id){show_status(v,nova_text(L"请在新标签打开其他服务器。",L"Open another server in a new tab."));return FALSE;}
    if(path[0]!=L'/'||wcslen(path)>=SSH_PATH_CAP-40){show_status(v,nova_text(L"请输入有效的远程绝对目录。",L"Enter a valid absolute remote directory."));return FALSE;}
    lstrcpyW(v->request_path,path);return submit(v,J_LIST);
}
BOOL ssh_view_has_directory(HWND window,const wchar_t *name){RemoteView *v=view_state(window);if(!v)return FALSE;for(int i=0;i<v->count;i++)if((v->entries[i].directory||v->entries[i].link)&&!wcscmp(v->entries[i].name,name))return TRUE;return FALSE;}
BOOL ssh_view_run(HWND window,const wchar_t *command){
    RemoteView *v=view_state(window);if(!v||v->busy||!v->connected||!v->terminal||!command||!command[0]||wcslen(command)>=SSH_PATH_CAP)return FALSE;
    if(!WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,command,-1,NULL,0,NULL,NULL))return FALSE;
    if(v->terminal_running){set_view_mode(v,TRUE);BOOL ok=send_terminal_command(v,command);if(ok)SetFocus(v->terminal);return ok;}
    /* Only this explicitly submitted command may wait for PTY startup. Clear it
       on failure, cancellation or disconnect; never replay it after reconnect. */
    lstrcpyW(v->pending_command,command);set_view_mode(v,TRUE);
    if(v->busy&&v->job==J_TERMINAL)return TRUE;
    SecureZeroMemory(v->pending_command,sizeof(v->pending_command));return FALSE;
}
static BOOL choose_folder(HWND owner,wchar_t *path){BROWSEINFOW info={0};info.hwndOwner=owner;info.lpszTitle=nova_text(L"选择本地文件夹（不会覆盖同名目标）",L"Choose a local folder (existing destinations are not overwritten)");info.ulFlags=BIF_RETURNONLYFSDIRS|BIF_NEWDIALOGSTYLE;PIDLIST_ABSOLUTE id=SHBrowseForFolderW(&info);if(!id)return FALSE;BOOL ok=SHGetPathFromIDListW(id,path);CoTaskMemFree(id);return ok;}
static void transfer_dialog(RemoteView *v,BOOL upload){
    if(v->busy||!v->connected)return;
    if(upload){
        NovaPopupItem items[]={
            {NOVA_POPUP_ITEM,1,nova_text(L"上传文件…",L"Upload file…"),NULL,FALSE,FALSE,NULL,0},
            {NOVA_POPUP_ITEM,2,nova_text(L"上传文件夹…",L"Upload folder…"),NULL,FALSE,FALSE,NULL,0}
        };
        POINT point;GetCursorPos(&point);
        int id=(int)nova_popup_menu_track_point(v->window,point,NOVA_POPUP_ALIGN_LEFT,items,2);if(!id)return;
        if(id==2){if(!choose_folder(v->window,v->local))return;}else{v->local[0]=0;OPENFILENAMEW dialog={0};dialog.lStructSize=sizeof(dialog);dialog.hwndOwner=v->window;dialog.lpstrFile=v->local;dialog.nMaxFile=MAX_PATH;dialog.lpstrTitle=nova_text(L"上传到当前远程目录",L"Upload into current remote directory");dialog.Flags=OFN_FILEMUSTEXIST|OFN_NOCHANGEDIR;if(!GetOpenFileNameW(&dialog))return;}
        const wchar_t *name=wcsrchr(v->local,L'\\');if(!name||!ssh_path_join(v->other,SSH_PATH_CAP,v->path,name+1)){show_status(v,nova_text(L"路径无效或过长。",L"Invalid or oversized path."));return;}submit(v,J_UPLOAD);
    }else{int index=selected(v);if(index<0)return;if(!ssh_path_join(v->other,SSH_PATH_CAP,v->path,v->entries[index].name)||!choose_folder(v->window,v->local))return;
        const wchar_t *name=v->entries[index].name;size_t n=wcslen(v->local);if(wcspbrk(name,L"\\/:*?\"<>|")||n+wcslen(name)+2>=MAX_PATH){show_status(v,nova_text(L"远程名称无法作为 Windows 文件名或路径过长。",L"The remote name is not a valid Windows filename, or the path is too long."));return;}
        wcscat(v->local,L"\\");wcscat(v->local,name);submit(v,J_DOWNLOAD);
    }
}
void ssh_view_action(HWND window,int action){
    RemoteView *v=view_state(window);if(!v||v->busy)return;
    if(action==SSH_COMMAND){if(v->terminal)set_view_mode(v,TRUE);return;}
    if(v->terminal_mode&&action!=SSH_REFRESH&&action!=SSH_UP){show_status(v,nova_text(L"请切换到文件夹视图后选择文件并操作。",L"Switch to Files to select and operate on files."));return;}
    if(action==SSH_REFRESH){refresh_remote(v);return;}
    if(action==SSH_UP){wchar_t parent[SSH_PATH_CAP];lstrcpyW(parent,v->path);wchar_t *slash=wcsrchr(parent,L'/');if(slash==parent)parent[1]=0;else if(slash)*slash=0;ssh_view_navigate(window,parent);return;}
    if(!v->connected){show_status(v,nova_text(L"请先连接服务器。",L"Connect to the server first."));return;}
    if(action==SSH_NEWFOLDER){wchar_t name[512]=L"";if(ask_text(window,nova_text(L"新建远程文件夹",L"New remote folder"),name,512)&&ssh_path_join(v->other,SSH_PATH_CAP,v->path,name))submit(v,J_MKDIR);return;}
    if(action==SSH_PASTE){if(!clipboard.valid||clipboard.server_id!=v->server_id){show_status(v,nova_text(L"请先复制同一服务器的项目；本地传输请使用上传/下载。",L"Copy an item from the same server first; use Upload/Download for local transfers."));return;}
        const wchar_t *name=wcsrchr(clipboard.path,L'/');if(!name||!ssh_path_join(v->request_path,SSH_PATH_CAP,v->path,name+1))return;lstrcpyW(v->other,clipboard.path);if(submit(v,clipboard.cut?J_MOVE:J_COPY)&&clipboard.cut)clipboard.valid=FALSE;return;}
    int index=selected(v);if(index<0){show_status(v,nova_text(L"请先选择一个远程项目。",L"Select a remote item first."));return;}
    if(!ssh_path_join(v->other,SSH_PATH_CAP,v->path,v->entries[index].name))return;
    if(action==SSH_COPY||action==SSH_CUT){clipboard.server_id=v->server_id;lstrcpyW(clipboard.path,v->other);clipboard.cut=action==SSH_CUT;clipboard.valid=TRUE;show_status(v,nova_text(L"已记录远程文件引用；粘贴时才执行操作。",L"Remote file reference recorded; the operation starts only when pasted."));return;}
    if(action==SSH_RENAME){wchar_t name[512];lstrcpyW(name,v->entries[index].name);if(ask_text(window,nova_text(L"重命名远程项目",L"Rename remote item"),name,512)&&ssh_path_join(v->request_path,SSH_PATH_CAP,v->path,name))submit(v,J_RENAME);return;}
    if(action==SSH_DELETE){wchar_t message[2600];swprintf(message,2600,nova_text(L"永久删除服务器上的此项目及其目录内容？\n\n%ls\n\n不进入 Windows 回收站；操作可能部分完成。",L"Permanently delete this server item and its directory contents?\n\n%ls\n\nNo Windows Recycle Bin; the operation may partially complete."),v->other);if(nova_message_box(window,message,nova_text(L"永久删除远程项目",L"Permanently delete remote item"),MB_YESNO|MB_DEFBUTTON2|MB_ICONWARNING)==IDYES)submit(v,J_DELETE);}
}
static void set_view_mode(RemoteView *v,BOOL terminal){
    v->terminal_mode=terminal;
    for(int i=0;i<2;i++){if(i==(terminal?1:0))SetPropW(v->modes[i],L"NovaSelected",(HANDLE)1);else RemovePropW(v->modes[i],L"NovaSelected");InvalidateRect(v->modes[i],NULL,TRUE);}
    ShowWindow(v->terminal,terminal?SW_SHOW:SW_HIDE);ShowWindow(v->list,terminal?SW_HIDE:SW_SHOW);
    for(int i=2;i<6;i++)ShowWindow(v->buttons[i],terminal?SW_HIDE:SW_SHOW);
    layout_view(v);
    if(terminal){
        if(v->connected&&!v->busy&&!v->terminal_opened){lstrcpyW(v->request_path,v->path);submit(v,J_TERMINAL);}
        else if(v->terminal_running)show_terminal_status(v);
        else if(!v->busy)show_status(v,nova_text(L"点击连接以打开交互终端。恢复标签不会自动连接。",L"Connect to open an interactive terminal. Restored tabs never auto-connect."));
    }else if(v->connected&&!v->busy)refresh_remote(v);
    controls_enabled(v);SetFocus(terminal&&v->terminal_running?v->terminal:terminal?v->modes[1]:v->list);
}
static void layout_view(RemoteView *v){
    RECT r;GetClientRect(v->window,&r);int gap=dpi_scale(5),width=r.right,height=r.bottom;int columns=max(1,min(6,(width-gap)/dpi_scale(66))),button_width=max(1,(width-gap)/columns-gap),rows=(6+columns-1)/columns;
    int mode_width=max(1,min(dpi_scale(116),(width-3*gap)/2));
    for(int i=0;i<2;i++)MoveWindow(v->modes[i],gap+i*(mode_width+gap),gap,mode_width,dpi_scale(28),TRUE);
    int toolbar_y=gap+dpi_scale(33);
    if(v->terminal_mode){int first=gap+2*(mode_width+gap);BOOL inline_buttons=width-first>=dpi_scale(190);int w=inline_buttons?min(dpi_scale(100),(width-first-2*gap)/2):(width-3*gap)/2,x=inline_buttons?width-2*w-2*gap:gap,y=inline_buttons?gap:toolbar_y;
        for(int i=0;i<2;i++)MoveWindow(v->buttons[i],x+i*(w+gap),y,max(1,w),dpi_scale(28),TRUE);
        wchar_t status[1200];GetWindowTextW(v->status,status,1200);RECT measure={0,0,max(1,width-2*gap),0};HDC dc=GetDC(v->window);HFONT old=SelectObject(dc,v->font);DrawTextW(dc,status,-1,&measure,DT_CALCRECT|DT_WORDBREAK|DT_NOPREFIX);SelectObject(dc,old);ReleaseDC(v->window,dc);
        int status_height=max(dpi_scale(32),min(dpi_scale(90),measure.bottom+dpi_scale(4))),top=y+dpi_scale(33);
        MoveWindow(v->terminal,gap,top,max(1,width-2*gap),max(1,height-top-status_height-gap),TRUE);
        MoveWindow(v->status,gap,max(top,height-status_height),max(1,width-2*gap),status_height,TRUE);return;}
    for(int i=0;i<6;i++)MoveWindow(v->buttons[i],gap+(i%columns)*(button_width+gap),toolbar_y+(i/columns)*dpi_scale(33),button_width,dpi_scale(28),TRUE);
    int top=toolbar_y+rows*dpi_scale(33),list_height=max(1,height-top-dpi_scale(36));MoveWindow(v->list,gap,top,max(1,width-2*gap),list_height,TRUE);
    ListView_SetColumnWidth(v->list,0,max(dpi_scale(80),width-dpi_scale(190)));ListView_SetColumnWidth(v->list,1,dpi_scale(110));ListView_SetColumnWidth(v->list,2,dpi_scale(60));
    MoveWindow(v->status,gap,height-dpi_scale(32),max(1,width-2*gap),dpi_scale(30),TRUE);
}
static LRESULT CALLBACK ssh_list_proc(HWND h,UINT msg,WPARAM wp,LPARAM lp,UINT_PTR id,DWORD_PTR data){
    (void)id;(void)data;if(msg==WM_NOTIFY&&((NMHDR*)lp)->code==NM_CUSTOMDRAW)return SendMessageW(GetParent(h),WM_NOTIFY,wp,lp);return DefSubclassProc(h,msg,wp,lp);
}
static LRESULT CALLBACK remote_proc(HWND h,UINT msg,WPARAM wp,LPARAM lp){
    RemoteView *v=view_state(h);if(msg==WM_NCCREATE){v=((CREATESTRUCTW*)lp)->lpCreateParams;v->window=h;SetWindowLongPtrW(h,GWLP_USERDATA,(LONG_PTR)v);}if(!v)return DefWindowProcW(h,msg,wp,lp);
    switch(msg){
    case WM_DRAWITEM:return draw_ssh_button((DRAWITEMSTRUCT*)lp);
    case WM_CREATE:{
        v->brush=CreateSolidBrush(nova_theme_panel());const int ids[]={V_CONNECT,V_DISCONNECT,V_UPLOAD,V_DOWNLOAD,V_CANCEL,SSH_REFRESH};const wchar_t *names[]={nova_text(L"连接",L"Connect"),nova_text(L"断开",L"Disconnect"),nova_text(L"上传",L"Upload"),nova_text(L"下载",L"Download"),nova_text(L"取消",L"Cancel"),nova_text(L"刷新",L"Refresh")};
        for(int i=0;i<6;i++)v->buttons[i]=control(h,L"BUTTON",names[i],WS_TABSTOP,ids[i],0,0,1,1,v->font);
        v->modes[0]=control(h,L"BUTTON",nova_text(L"文件夹",L"Files"),WS_TABSTOP,V_FILES,0,0,1,1,v->font);
        v->modes[1]=control(h,L"BUTTON",nova_text(L"终端",L"Terminal"),WS_TABSTOP,V_TERMINAL,0,0,1,1,v->font);SetPropW(v->modes[0],L"NovaSelected",(HANDLE)1);
        v->terminal=terminal_view_create(h,terminal_send,terminal_resize,v);EnableWindow(v->modes[1],v->terminal!=NULL);
        v->list=control(h,WC_LISTVIEWW,nova_text(L"远程文件列表",L"Remote file list"),WS_TABSTOP|WS_BORDER|LVS_REPORT|LVS_SINGLESEL|LVS_SHOWSELALWAYS,V_LIST,0,0,1,1,v->font);ListView_SetExtendedListViewStyle(v->list,LVS_EX_FULLROWSELECT|LVS_EX_DOUBLEBUFFER);ListView_SetBkColor(v->list,nova_theme_panel());ListView_SetTextBkColor(v->list,nova_theme_panel());ListView_SetTextColor(v->list,nova_theme_text());
        SetWindowSubclass(v->list,ssh_list_proc,1,0);
        const wchar_t *columns[]={nova_text(L"名称",L"Name"),nova_text(L"字节 / 类型",L"Bytes / type"),nova_text(L"权限",L"Mode")};for(int i=0;i<3;i++){LVCOLUMNW col={0};col.mask=LVCF_TEXT|LVCF_WIDTH;col.cx=100;col.pszText=(LPWSTR)columns[i];ListView_InsertColumn(v->list,i,&col);}
        v->status=control(h,L"STATIC",nova_text(L"尚未连接。恢复标签不会自动连接或执行命令。",L"Disconnected. Restoring tabs never connects or runs commands automatically."),0,V_STATUS,0,0,1,1,v->font);controls_enabled(v);layout_view(v);return 0;}
    case WM_SIZE:layout_view(v);return 0;
    case DONE:finish(v,wp!=0);return 0;
    case TERMINAL_OUTPUT:terminal_drain(v);return 0;
    case TERMINAL_ENDED:{SshResult *result=(SshResult*)lp;nova_log_write(NOVA_LOG_INFO,"ssh_view","terminal_ended",L"status=%d exit=%d cancelled=%d",result->code,result->exit_code,result->cancelled);terminal_drain(v);v->terminal_running=v->connected=FALSE;controls_enabled(v);wchar_t text[1200];
        if(result->code)swprintf(text,1200,nova_text(L"终端连接已中断：%ls\r\n点击连接以重新打开；命令不会自动重试。",L"Terminal disconnected: %ls\r\nConnect to reopen; commands are never retried automatically."),result->error);
        else swprintf(text,1200,nova_text(L"终端已退出（退出码 %d）。点击连接以重新打开。",L"Terminal exited (code %d). Connect to reopen."),result->exit_code);
        char encoded[4800];int n=WideCharToMultiByte(CP_UTF8,0,text,-1,encoded,sizeof(encoded),NULL,NULL);terminal_view_feed(v->terminal,"\r\n",2);if(n>0)terminal_view_feed(v->terminal,encoded,(size_t)n-1);
        show_status(v,text);free(result);return 0;}
    case PROGRESS:if(v->busy){wchar_t text[160];swprintf(text,160,nova_text(L"正在传输：当前文件 %u%%（同名目标不会覆盖）",L"Transferring: current file %u%% (existing destinations are not overwritten)"),(unsigned)wp);show_status(v,text);}return 0;
    case WM_COMMAND:if(HIWORD(wp)==BN_CLICKED)switch(LOWORD(wp)){
        case V_FILES:set_view_mode(v,FALSE);return 0;
        case V_TERMINAL:if(v->terminal)set_view_mode(v,TRUE);return 0;
        case V_CONNECT:{SshLogin *login=calloc(1,sizeof(*login));if(login){if(ssh_choose_server(h,v->server_id,login))ssh_view_connect(h,login);SecureZeroMemory(login,sizeof(*login));free(login);}return 0;}
        case V_DISCONNECT:stop_worker(v);show_status(v,nova_text(L"已断开。远端运行中的命令可能继续执行。",L"Disconnected. Commands already running remotely may continue."));return 0;
        case V_UPLOAD:transfer_dialog(v,TRUE);return 0;case V_DOWNLOAD:transfer_dialog(v,FALSE);return 0;
        case V_CANCEL:nova_log_write(NOVA_LOG_WARN,"ssh_view","cancel_requested",L"op=%ld",v->log_job.id);SecureZeroMemory(v->pending_command,sizeof(v->pending_command));SetEvent(v->cancel);show_status(v,nova_text(L"正在取消等待；请随后刷新确认远端状态。",L"Cancelling waiting; refresh afterwards to check remote state."));return 0;
        case SSH_REFRESH:refresh_remote(v);return 0;
        }break;
    case WM_NOTIFY:
        if(((NMHDR*)lp)->hwndFrom==ListView_GetHeader(v->list)&&((NMHDR*)lp)->code==NM_CUSTOMDRAW){NMCUSTOMDRAW *draw=(NMCUSTOMDRAW*)lp;if(draw->dwDrawStage==CDDS_PREPAINT)return CDRF_NOTIFYITEMDRAW;if(draw->dwDrawStage==CDDS_ITEMPREPAINT){const wchar_t *label=draw->dwItemSpec==0?nova_text(L"名称",L"Name"):draw->dwItemSpec==1?nova_text(L"字节 / 类型",L"Bytes / type"):nova_text(L"权限",L"Mode");nova_ui_draw_header_item(draw,ssh_dpi(),v->font,label);return CDRF_SKIPDEFAULT;}}
        if(((NMHDR*)lp)->hwndFrom==v->list){
        if(((NMHDR*)lp)->code==LVN_GETEMPTYMARKUP){NMLVEMPTYMARKUP *empty=(NMLVEMPTYMARKUP*)lp;empty->dwFlags=EMF_CENTERED;lstrcpynW(empty->szMarkup,v->connected?nova_text(L"此远程目录为空。",L"This remote folder is empty."):nova_text(L"尚未连接。点击上方「连接」打开此服务器。",L"Disconnected. Click Connect above to open this server."),sizeof(empty->szMarkup)/sizeof(empty->szMarkup[0]));return TRUE;}
        if(((NMHDR*)lp)->code==NM_DBLCLK||((NMHDR*)lp)->code==LVN_ITEMACTIVATE){int index=selected(v);if(index>=0&&(v->entries[index].directory||v->entries[index].link)){wchar_t path[SSH_PATH_CAP];if(ssh_path_join(path,SSH_PATH_CAP,v->path,v->entries[index].name))ssh_view_navigate(h,path);}else if(index>=0)transfer_dialog(v,FALSE);return 0;}
        if(((NMHDR*)lp)->code==NM_RCLICK){
            NovaPopupItem items[]={
                {NOVA_POPUP_ITEM,SSH_COPY,nova_text(L"复制",L"Copy"),L"Ctrl+C",FALSE,FALSE,NULL,0},
                {NOVA_POPUP_ITEM,SSH_CUT,nova_text(L"剪切",L"Cut"),L"Ctrl+X",FALSE,FALSE,NULL,0},
                {NOVA_POPUP_ITEM,SSH_PASTE,nova_text(L"粘贴",L"Paste"),L"Ctrl+V",FALSE,FALSE,NULL,0},
                {NOVA_POPUP_SEPARATOR,0,NULL,NULL,FALSE,FALSE,NULL,0},
                {NOVA_POPUP_ITEM,SSH_RENAME,nova_text(L"重命名…",L"Rename…"),L"F2",FALSE,FALSE,NULL,0},
                {NOVA_POPUP_ITEM,SSH_DELETE,nova_text(L"永久删除…",L"Permanently delete…"),L"Del",FALSE,FALSE,NULL,0},
                {NOVA_POPUP_SEPARATOR,0,NULL,NULL,FALSE,FALSE,NULL,0},
                {NOVA_POPUP_ITEM,SSH_NEWFOLDER,nova_text(L"新建文件夹…",L"New folder…"),L"Ctrl+Shift+N",FALSE,FALSE,NULL,0}
            };
            POINT p;GetCursorPos(&p);int action=(int)nova_popup_menu_track_point(h,p,NOVA_POPUP_ALIGN_LEFT,items,(int)(sizeof(items)/sizeof(items[0])));if(action)ssh_view_action(h,action);return 0;
        }
        }break;
    case WM_CTLCOLORSTATIC:case WM_CTLCOLOREDIT:SetTextColor((HDC)wp,nova_theme_text());SetBkColor((HDC)wp,nova_theme_panel());return (LRESULT)v->brush;
    case WM_ERASEBKGND:{RECT r;GetClientRect(h,&r);FillRect((HDC)wp,&r,v->brush);return 1;}
    case WM_DESTROY:stop_worker(v);free(v->entries);CloseHandle(v->event);CloseHandle(v->cancel);CloseHandle(v->input_event);DeleteCriticalSection(&v->terminal_lock);DeleteObject(v->brush);if(v->runtime)ssh_runtime_release();SetWindowLongPtrW(h,GWLP_USERDATA,0);SecureZeroMemory(v,sizeof(*v));free(v);return 0;
    }
    return DefWindowProcW(h,msg,wp,lp);
}
HWND ssh_view_create(HWND parent,HFONT font,const wchar_t *location){
    int64_t id;const wchar_t *path;if(!ssh_location_parse(location,&id,&path)||wcslen(path)>=SSH_PATH_CAP-40)return NULL;
    RemoteView *v=calloc(1,sizeof(*v));if(!v)return NULL;InitializeCriticalSection(&v->terminal_lock);v->terminal_columns=80;v->terminal_rows=24;v->server_id=id;v->font=font;lstrcpyW(v->path,path);v->runtime=ssh_runtime_acquire();v->event=CreateEventW(NULL,FALSE,FALSE,NULL);v->cancel=CreateEventW(NULL,TRUE,FALSE,NULL);v->input_event=CreateEventW(NULL,FALSE,FALSE,NULL);
    SshServers *servers=calloc(1,sizeof(*servers));if(servers){if(store_load_ssh_servers(servers))for(int i=0;i<servers->count;i++)if(servers->items[i].id==id){v->login.server=servers->items[i];break;}free(servers);}
    if(!v->runtime||!v->event||!v->cancel||!v->input_event){if(v->runtime)ssh_runtime_release();if(v->event)CloseHandle(v->event);if(v->cancel)CloseHandle(v->cancel);if(v->input_event)CloseHandle(v->input_event);DeleteCriticalSection(&v->terminal_lock);free(v);return NULL;}
    WNDCLASSW wc={0};wc.lpfnWndProc=remote_proc;wc.hInstance=GetModuleHandleW(NULL);wc.hCursor=LoadCursorW(NULL,IDC_ARROW);wc.lpszClassName=VIEW_CLASS;RegisterClassW(&wc);
    HWND window=CreateWindowExW(WS_EX_CONTROLPARENT,VIEW_CLASS,nova_text(L"SSH 远程文件视图",L"SSH remote file view"),WS_CHILD|WS_CLIPCHILDREN|WS_CLIPSIBLINGS,0,0,100,100,parent,NULL,wc.hInstance,v);
    if(!window){CloseHandle(v->event);CloseHandle(v->cancel);CloseHandle(v->input_event);DeleteCriticalSection(&v->terminal_lock);ssh_runtime_release();free(v);}return window;
}
void ssh_view_focus(HWND view){RemoteView *v=view_state(view);if(v)SetFocus(v->terminal_mode?(v->terminal_running?v->terminal:v->modes[1]):v->list);}
BOOL ssh_view_is_terminal(HWND view){RemoteView *v=view_state(view);return v&&v->terminal_mode;}
BOOL ssh_view_message(HWND window,MSG *message){
    RemoteView *v=view_state(window);if(!v)return FALSE;
    if(message->message==WM_KEYDOWN&&(GetKeyState(VK_CONTROL)&0x8000)&&(GetKeyState(VK_SHIFT)&0x8000)&&message->wParam=='T'&&v->terminal){set_view_mode(v,!v->terminal_mode);return TRUE;}
    if(v->terminal_mode&&terminal_view_message(v->terminal,message))return TRUE;
    if(message->message!=WM_KEYDOWN)return FALSE;
    if(message->hwnd!=v->list)return FALSE;
    BOOL ctrl=(GetKeyState(VK_CONTROL)&0x8000)!=0;int action=0;
    if(ctrl&&message->wParam=='C')action=SSH_COPY;else if(ctrl&&message->wParam=='X')action=SSH_CUT;else if(ctrl&&message->wParam=='V')action=SSH_PASTE;else if(message->wParam==VK_F2)action=SSH_RENAME;else if(message->wParam==VK_DELETE)action=SSH_DELETE;else if(ctrl&&(GetKeyState(VK_SHIFT)&0x8000)&&message->wParam=='N')action=SSH_NEWFOLDER;
    if(action){ssh_view_action(window,action);return TRUE;}return FALSE;
}
void ssh_view_appearance_changed(HWND view,HFONT font){
    RemoteView *v=view_state(view);if(!v)return;
    if(font)v->font=font;
    HBRUSH next_brush=CreateSolidBrush(nova_theme_panel());
    if(next_brush){if(v->brush)DeleteObject(v->brush);v->brush=next_brush;}
    HWND controls[]={v->modes[0],v->modes[1],v->list,v->status,v->buttons[0],v->buttons[1],v->buttons[2],v->buttons[3],v->buttons[4],v->buttons[5]};
    for(unsigned i=0;i<sizeof(controls)/sizeof(controls[0]);i++)if(controls[i]){
        if(v->font)SendMessageW(controls[i],WM_SETFONT,(WPARAM)v->font,FALSE);
        SetWindowTheme(controls[i],nova_light_theme?L"Explorer":L"DarkMode_Explorer",NULL);
    }
    if(v->list){
        ListView_SetBkColor(v->list,nova_theme_panel());
        ListView_SetTextBkColor(v->list,nova_theme_panel());
        ListView_SetTextColor(v->list,nova_theme_text());
    }
    if(v->terminal)terminal_view_appearance_changed(v->terminal);
    layout_view(v);
    RedrawWindow(view,NULL,NULL,RDW_INVALIDATE|RDW_ERASE|RDW_ALLCHILDREN|RDW_UPDATENOW);
}
