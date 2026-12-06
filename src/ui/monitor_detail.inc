/* Per-device hover detail. Included by main.c after monitor_hit.
 * An owned non-activating layered popup overlays embedded Shell child windows
 * cleanly with anti-aliased rounded glass and zero flicker. */
static int monitor_hover_kind=-1;
static HWND monitor_detail;
static wchar_t monitor_detail_description[768];
static NovaSurface monitor_detail_surface;
static NovaSurface monitor_detail_scratch;
static int monitor_kind_at(int index){
    for(int i=0;i<MON_COUNT;i++)if(monitor.mask[monitor.order[i]]&&index--==0)return monitor.order[i];
    return -1;
}
static void monitor_detail_hide(void){
    monitor_hover_kind=-1;
    if(IsWindow(monitor_detail))ShowWindow(monitor_detail,SW_HIDE);
}
static void monitor_detail_destroy_surface(void){
    nova_surface_free(&monitor_detail_surface);
    nova_surface_free(&monitor_detail_scratch);
}
static int monitor_detail_header_height(void){return px(max(36,nova_ui_scaled_size(14)+20));}
static int monitor_detail_row_height(void){return px(max(24,nova_ui_scaled_size(12)+11));}
static void monitor_detail_render(int width,int height,int kind){
    if(!nova_surface_ensure(&monitor_detail_surface,width,height))return;
    NovaTokens tok=nova_tokens();
    int pad=px(8);
    RECT card={pad,px(4),width-pad,height-px(10)};
    if(card.right<=card.left+4||card.bottom<=card.top+4)return;
    float radius=(float)px(tok.menu_radius);
    nova_argb_shadow(monitor_detail_surface.bits,width,height,card,radius,px(tok.is_apple?9:7),
                     tok.is_light?(tok.is_apple?52:36):(tok.is_apple?96:72));
    if(tok.is_apple){
        nova_argb_glass_capsule(monitor_detail_surface.bits,width,height,card,radius,
                                tok.popup,tok.dock_bg,tok.menu_alpha,tok.border,235,
                                tok.glass_highlight,(BYTE)(tok.is_light?190:80));
    }else{
        nova_argb_round_rect(monitor_detail_surface.bits,width,height,card,radius,tok.popup,tok.menu_alpha,tok.border,230);
    }
    if(kind<0||kind>=MON_COUNT)return;

    int cw=card.right-card.left;
    int header_h=monitor_detail_header_height(),row_h=monitor_detail_row_height();
    COLORREF accent=nova_theme_monitor_color(kind);
    if(!tok.is_apple){
        RECT accent_bar={card.left+px(14),card.top+px(1),card.right-px(14),card.top+px(3)};
        nova_argb_fill_rect(monitor_detail_surface.bits,width,height,accent_bar,accent,240);
    }

    /* Vector symbol in header via scratch-safe GDI or pixel circle + glyph */
    nova_argb_circle(monitor_detail_surface.bits,width,height,(float)(card.left+px(20)),(float)(card.top+header_h/2+px(1)),(float)px(5),accent,235);
    RECT title_rc={card.left+px(32),card.top+px(4),card.right-px(14),card.top+header_h-px(2)};
    nova_argb_draw_text_ex(&monitor_detail_surface,&monitor_detail_scratch,monitor_name(kind),title_rc,body_font,tok.text,DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS,255);

    RECT divider={card.left+px(12),card.top+header_h,card.right-px(12),card.top+header_h+1};
    nova_argb_fill_rect(monitor_detail_surface.bits,width,height,divider,tok.border,180);

    const wchar_t *na_raw=nova_text(L"暂无数据",L"N/A");
    const wchar_t *unavail=nova_text(L"不可用",L"Unavailable");
    int top=card.top+header_h+px(5);
    int split=cw*52/100;
    for(int a=0;a<monitor_attrs[kind];a++){
        wchar_t value[64];monitor_format(kind,a,value,64);
        BOOL missing=(wcscmp(value,na_raw)==0);
        const wchar_t *shown=missing?unavail:value;
        COLORREF val_color=missing?tok.muted:tok.text;
        RECT k_rc={card.left+px(14),top,card.left+split-px(6),top+row_h-px(2)};
        RECT v_rc={card.left+split,top,card.right-px(14),top+row_h-px(2)};
        nova_argb_draw_text_ex(&monitor_detail_surface,&monitor_detail_scratch,monitor_attr(kind,a),k_rc,small_font,tok.muted,DT_LEFT|DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS,255);
        nova_argb_draw_text_ex(&monitor_detail_surface,&monitor_detail_scratch,shown,v_rc,small_font,val_color,DT_RIGHT|DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS,255);
        top+=row_h;
    }
    if(kind==MON_CPU&&monitor_cpu_threads>0){
        wchar_t topo[64];
        swprintf(topo,64,nova_text(L"%d 核 / %d 线程",L"%d cores / %d threads"),monitor_cpu_cores>0?monitor_cpu_cores:monitor_cpu_threads,monitor_cpu_threads);
        RECT k_rc={card.left+px(14),top,card.left+split-px(6),top+row_h-px(2)};
        RECT v_rc={card.left+split,top,card.right-px(14),top+row_h-px(2)};
        nova_argb_draw_text_ex(&monitor_detail_surface,&monitor_detail_scratch,nova_text(L"核心 / 线程",L"Topology"),k_rc,small_font,tok.muted,DT_LEFT|DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS,255);
        nova_argb_draw_text_ex(&monitor_detail_surface,&monitor_detail_scratch,topo,v_rc,small_font,tok.text,DT_RIGHT|DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS,255);
        top+=row_h;
        if(monitor_core_count>0){
            RECT lbl_rc={card.left+px(14),top,card.right-px(14),top+px(16)};
            nova_argb_draw_text_ex(&monitor_detail_surface,&monitor_detail_scratch,nova_text(L"各核心负载",L"Per-core load"),lbl_rc,small_font,tok.muted,DT_LEFT|DT_SINGLELINE|DT_VCENTER,255);
            top+=px(18);
            int avail_w=cw-px(28),bars=monitor_core_count,gap_b=px(3);
            int bar_w=max(px(6),(avail_w-(bars-1)*gap_b)/bars);
            int bar_h=px(20);
            for(int c=0;c<bars;c++){
                int bx=card.left+px(14)+c*(bar_w+gap_b);
                RECT track={bx,top,bx+bar_w,top+bar_h};
                nova_argb_round_rect(monitor_detail_surface.bits,width,height,track,(float)px(2),tok.gauge_track,200,tok.border,0);
                int fill_h=(int)(bar_h*(monitor_core_load[c]/100.0)+0.5);
                if(fill_h<px(2)&&monitor_core_load[c]>0.5)fill_h=px(2);
                if(fill_h>bar_h)fill_h=bar_h;
                if(fill_h>0){
                    RECT fill={bx,top+bar_h-fill_h,bx+bar_w,top+bar_h};
                    COLORREF bc=monitor_core_load[c]>=90.0?RGB(220,68,55):monitor_core_load[c]>=75.0?RGB(234,154,28):accent;
                    nova_argb_round_rect(monitor_detail_surface.bits,width,height,fill,(float)px(2),bc,235,bc,0);
                }
            }
        }
    }
}
static void monitor_detail_present(HWND hwnd,POINT screen_pos,int width,int height,int kind){
    monitor_detail_render(width,height,kind);
    if(!monitor_detail_surface.dc)return;
    POINT src={0,0};SIZE sz={width,height};
    BLENDFUNCTION bf={AC_SRC_OVER,0,255,AC_SRC_ALPHA};
    UpdateLayeredWindow(hwnd,NULL,&screen_pos,&sz,monitor_detail_surface.dc,&src,0,&bf,ULW_ALPHA);
}
static void monitor_detail_refresh(void){
    int kind=monitor_hover_kind;
    if(kind<0||kind>=MON_COUNT||!IsWindow(monitor_detail))return;
    wchar_t next[768];lstrcpynW(next,monitor_name(kind),768);
    for(int a=0;a<monitor_attrs[kind];a++){
        wchar_t value[64],part[120];monitor_format(kind,a,value,64);
        swprintf(part,120,L"; %ls: %ls",monitor_attr(kind,a),value);
        if(wcslen(next)+wcslen(part)<768)lstrcatW(next,part);
    }
    if(lstrcmpW(next,monitor_detail_description)){
        lstrcpyW(monitor_detail_description,next);
        SetWindowTextW(monitor_detail,next);
    }
    if(IsWindowVisible(monitor_detail)){
        RECT wr;GetWindowRect(monitor_detail,&wr);
        POINT pos={wr.left,wr.top};
        monitor_detail_present(monitor_detail,pos,wr.right-wr.left,wr.bottom-wr.top,kind);
    }
}
static LRESULT CALLBACK monitor_detail_proc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp){
    if(msg==WM_NCHITTEST)return HTTRANSPARENT;
    if(msg==WM_MOUSEACTIVATE)return MA_NOACTIVATE;
    if(msg==WM_ERASEBKGND)return 1;
    if(msg==WM_PRINTCLIENT&&wp&&monitor_detail_surface.dc){
        BitBlt((HDC)wp,0,0,monitor_detail_surface.w,monitor_detail_surface.h,monitor_detail_surface.dc,0,0,SRCCOPY);
        return 0;
    }
    if(msg==WM_PAINT){
        PAINTSTRUCT ps;BeginPaint(hwnd,&ps);EndPaint(hwnd,&ps);return 0;
    }
    return DefWindowProcW(hwnd,msg,wp,lp);
}
static void monitor_detail_hover(HWND hwnd,POINT point){
    int index=monitor_hit(hwnd,point,FALSE),kind=index<0?-1:monitor_kind_at(index);
    if(kind<0||!IsWindowVisible(hwnd)||monitor_drag_from>=0){monitor_detail_hide();return;}
    if(kind==monitor_hover_kind&&IsWindowVisible(monitor_detail))return;
    if(!IsWindow(monitor_detail)){
        WNDCLASSW wc={0};wc.lpfnWndProc=monitor_detail_proc;wc.hInstance=GetModuleHandleW(NULL);wc.lpszClassName=L"NovaMonitorDetail";
        if(!RegisterClassW(&wc)&&GetLastError()!=ERROR_CLASS_ALREADY_EXISTS)return;
        monitor_detail=CreateWindowExW(WS_EX_NOACTIVATE|WS_EX_TOOLWINDOW|WS_EX_TRANSPARENT|WS_EX_LAYERED,wc.lpszClassName,L"",WS_POPUP,
            0,0,0,0,main_window,NULL,wc.hInstance,NULL);
        DWORD error=monitor_detail?0:GetLastError();
        nova_log_write(monitor_detail?NOVA_LOG_INFO:NOVA_LOG_WARN,"monitor","detail_window_create",L"ok=%d code=%lu owned_popup=1",monitor_detail!=NULL,error);
        if(!monitor_detail)return;
        monitor_detail_description[0]=0;
    }
    RECT client,cell;GetClientRect(hwnd,&client);
    if(!monitor_cell(index,client.right,client.bottom,&cell)){monitor_detail_hide();return;}
    RECT cell_screen=cell;MapWindowPoints(hwnd,NULL,(POINT*)&cell_screen,2);

    int header_h=monitor_detail_header_height(),row_h=monitor_detail_row_height();
    int extra_rows=(kind==MON_CPU&&monitor_cpu_threads>0)?(row_h+(monitor_core_count>0?px(44):0)):0;
    int shadow_pad_x=px(8),shadow_pad_top=px(4),shadow_pad_bot=px(10);
    int card_w=px(252+max(0,nova_ui_font_size()-NOVA_UI_FONT_DEFAULT)*10);
    int card_h=header_h+px(12)+row_h*monitor_attrs[kind]+extra_rows;
    int width=card_w+shadow_pad_x*2,height=card_h+shadow_pad_top+shadow_pad_bot;

    MONITORINFO mi={0};mi.cbSize=sizeof(mi);
    RECT work={0,0,GetSystemMetrics(SM_CXSCREEN),GetSystemMetrics(SM_CYSCREEN)};
    if(GetMonitorInfoW(MonitorFromWindow(main_window,MONITOR_DEFAULTTONEAREST),&mi))work=mi.rcWork;

    int left=(cell_screen.left+cell_screen.right-width)/2;
    if(left+width>work.right-px(4))left=work.right-px(4)-width;
    if(left<work.left+px(4))left=work.left+px(4);
    int top=cell_screen.bottom+px(4)-shadow_pad_top;
    if(top+height>work.bottom-px(4))top=cell_screen.top-height+shadow_pad_bot-px(4);
    if(top<work.top+px(2))top=work.top+px(2);

    monitor_hover_kind=kind;
    wchar_t next[768];lstrcpynW(next,monitor_name(kind),768);
    for(int a=0;a<monitor_attrs[kind];a++){
        wchar_t value[64],part[120];monitor_format(kind,a,value,64);
        swprintf(part,120,L"; %ls: %ls",monitor_attr(kind,a),value);
        if(wcslen(next)+wcslen(part)<768)lstrcatW(next,part);
    }
    lstrcpyW(monitor_detail_description,next);
    SetWindowTextW(monitor_detail,next);

    POINT position={left,top};
    monitor_detail_present(monitor_detail,position,width,height,kind);
    HWND previous=GetWindow(main_window,GW_HWNDPREV);
    UINT flags=SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE|SWP_NOOWNERZORDER|SWP_SHOWWINDOW;
    if(previous==monitor_detail)flags|=SWP_NOZORDER;
    if(!SetWindowPos(monitor_detail,previous?previous:HWND_TOP,0,0,0,0,flags)){
        DWORD error=GetLastError();monitor_detail_hide();
        nova_log_write(NOVA_LOG_WARN,"monitor","detail_window_place_failed",L"code=%lu",error);return;
    }
}
