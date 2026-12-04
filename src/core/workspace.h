#ifndef NOVA_WORKSPACE_H
#define NOVA_WORKSPACE_H
#include <wchar.h>
#define MAX_WORKSPACES 8
#define MAX_APPS 20
#define NOVA_PATH_CAP 260
typedef struct { wchar_t name[64], target[NOVA_PATH_CAP]; long long id; } AppItem;
typedef struct { wchar_t name[40]; int app_count; AppItem apps[MAX_APPS]; long long id; int items_loaded; } Workspace;
/* destination_index=-1 appends. Returns 1 changed, 0 unchanged, -1 invalid/full/duplicate. */
int workspace_move(Workspace *spaces,int count,int source,int index,int destination,int destination_index);
/* Appends a copy of an item to destination. Returns 1 added, 0 duplicate, -2 full, -1 invalid. */
int workspace_copy(Workspace *spaces,int count,int source,int index,int destination);
#endif
