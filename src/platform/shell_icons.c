#define WIN32_LEAN_AND_MEAN
#define COBJMACROS
#include "shell_icons.h"
#include <shellapi.h>
#include <commctrl.h>
#include <commoncontrols.h>
static const IID NOVA_IID_IImageList={0x46eb5926,0x582e,0x4017,{0x9f,0xdf,0xe8,0x99,0x8d,0xaa,0x09,0x50}};
HICON shell_icon_sized(const wchar_t *path, int size){
    SHFILEINFOW info={0};
    HIMAGELIST system=(HIMAGELIST)SHGetFileInfoW(path,0,&info,sizeof(info),SHGFI_SYSICONINDEX|(size<=20?SHGFI_SMALLICON:SHGFI_LARGEICON));
    if(!system)return NULL;
    if(size>32){
        IImageList *image_list=NULL;
        int list_id=size>64?SHIL_JUMBO:SHIL_EXTRALARGE;
        if(SUCCEEDED(SHGetImageList(list_id,&NOVA_IID_IImageList,(void**)&image_list))&&image_list){
            HICON sized=NULL;
            HRESULT hr=IImageList_GetIcon(image_list,info.iIcon,ILD_NORMAL,&sized);
            IImageList_Release(image_list);
            if(SUCCEEDED(hr)&&sized)return sized;
        }
    }
    return ImageList_GetIcon(system,info.iIcon,ILD_NORMAL);
}
HICON shell_icon_without_overlay(const wchar_t *path){
    return shell_icon_sized(path, 32);
}
