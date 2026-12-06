#ifndef NOVA_HOLD_DRAG_H
#define NOVA_HOLD_DRAG_H
#include <windows.h>
#define HOLD_DRAG_TIMER_ID 7701
typedef void (*DropCallback)(int source,int destination_workspace,int destination_index,void *context);
typedef int (*WorkspaceHitCallback)(POINT screen,void *context);
typedef struct {HWND list,spaces;int source,source_row,hover_workspace,armed,dragging,enabled,left_down,fixed_workspace_row;POINT down;DropCallback drop;WorkspaceHitCallback workspace_hit;void *context;} HoldDrag;
void hold_drag_init(HoldDrag *drag,HWND list,HWND spaces,DropCallback drop,void *context);
void hold_drag_cancel(HoldDrag *drag);
/* Returns TRUE if consumed; call before native list-view processing. */
BOOL hold_drag_message(HoldDrag *drag,UINT message,WPARAM wp,LPARAM lp);
#endif
