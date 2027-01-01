// AI Slop FM - Windows desktop, C11. SPDX-License-Identifier: GPL-3.0-or-later
#define _UNICODE
#define COBJMACROS
#define _WIN32_WINNT 0x0601
#define WINVER 0x0601
#include <windows.h>
#include <windowsx.h>
#include <commctrl.h>
#include <shlobj.h>
#include <shlwapi.h>
#include <uxtheme.h>
#include <strsafe.h>
#include <commdlg.h>
#include <dwmapi.h>
#include <wincodec.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <process.h>

enum {BACK=1,FORWARD,UP,HOME,REFRESH,CONTROL,FAV,HIDDEN,QUICK,MODE,WALL,TERMINAL,TREE_BTN,SEARCH_BTN,NEW_TAB,MORE,ABOUT,
      FIRST=50, LIMIT=64, READY=WM_APP+1, RELOAD};
#define CAP 1024
#define LEN(a) (sizeof(a)/sizeof(*(a)))
#define copy(a,b) StringCchCopyW(a,LEN(a),b)
#define PC L"This PC"
#define BG RGB(42,42,42)
#define FIELD RGB(23,23,23)
#define SURFACE RGB(32,32,32)
#define INK RGB(239,241,245)
#define MUTED RGB(173,183,194)
#define ACCENT RGB(185,224,255)
typedef WCHAR Path[CAP];
typedef struct {WCHAR name[MAX_PATH]; DWORD attr; ULONGLONG bytes; FILETIME time; int icon,thumb;} Entry;
static HWND mainWin,list,bar,tip,buttons[FIRST+LIMIT];
static HFONT font,small;
static HINSTANCE app;
static HBRUSH bg,field;
static HICON icons[32];
static Path folder,history[80],favorites[LIMIT],config;
static int pos=-1,last=-1,fcount,shown,dpi=96,count,capacity;
static BOOL hidden,details,descending;
static int sortBy,zoom=4;
static HICON logo;
static Entry *items;
static IContextMenu2 *cm2;
static IContextMenu3 *cm3;
static IDropTarget *drop;
static HANDLE watch=INVALID_HANDLE_VALUE;
static const WCHAR *labels[]={L"",L"Back (Alt+←)",L"Forward (Alt+→)",L"Up (Alt+↑)",
 PC,L"Refresh (F5)",L"Control Panel",L"Add or remove favorite (Ctrl+D)",
 L"Hidden files (Ctrl+H)",L"Quick Access (Alt+P)",L"Icon size and details (Ctrl+1)",L"Folder background",L"Open a terminal here",L"Folder tree (F9)",L"Find files (Ctrl+F)",L"New tab (Ctrl+T)",L"More favorites",L"About AI Slop FM"};
static int px(int n){return MulDiv(n,dpi,96);}
static void warn(LPCWSTR s){MessageBoxW(mainWin,s,L"AI Slop FM",MB_OK|MB_ICONWARNING);}
static LPCWSTR leaf(LPCWSTR p){LPCWSTR s=PathFindFileNameW(p);return *s?s:p;}
static BOOL full(Path out,int i){
    if(i<0||i>=count)return FALSE;
    return SUCCEEDED(StringCchPrintfW(out,CAP,L"%ls%ls%ls",folder,
        *folder&&folder[wcslen(folder)-1]!=L'\\'?L"\\":L"",items[i].name));
}
static int selected(void){return ListView_GetNextItem(list,-1,LVNI_SELECTED);}
static int favorite(void){
    for(int i=0;i<fcount;i++)if(!lstrcmpiW(folder,favorites[i]))return i;
    return -1;
}
static BOOL light;
static void fileColors(HWND view){
    SetWindowTheme(view,light?L"Explorer":L"DarkMode_Explorer",NULL);
    ListView_SetBkColor(view,light?RGB(229,229,229):SURFACE);
    ListView_SetTextBkColor(view,CLR_NONE);
    ListView_SetTextColor(view,light?RGB(25,25,25):INK);
}
static void prefs(void){
    Path tmp;
    if(FAILED(StringCchPrintfW(tmp,CAP,L"%ls.tmp",config)))return;
    FILE *f=_wfopen(tmp,L"wb");
    if(!f){warn(L"Could not save settings. Move the app to a writable folder.");return;}
    DWORD options=(hidden?1:0)|(light?16:0)|((zoom+1)<<8)|(sortBy<<16)|(descending?8:0)|(details?4:0);
    BOOL ok=fwrite(&options,sizeof options,1,f)==1;
    for(int i=0;i<fcount;i++){
        size_t n=wcslen(favorites[i])+1;
        if(fwrite(favorites[i],sizeof(WCHAR),n,f)!=n)ok=FALSE;
    }
    if(fclose(f)||!ok||!MoveFileExW(tmp,config,MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))
        warn(L"Could not save favorites in this folder.");
}
static void loadPrefs(void){
    GetModuleFileNameW(NULL,config,CAP);PathRemoveFileSpecW(config);
    StringCchCatW(config,CAP,L"\\AI_Slop_FM.dat");
    FILE *f=_wfopen(config,L"rb");
    if(!f){
        const KNOWNFOLDERID *ids[]={&FOLDERID_Desktop,&FOLDERID_Downloads,&FOLDERID_Documents,&FOLDERID_Pictures};
        for(size_t i=0;i<LEN(ids);i++){
            PWSTR p=NULL;
            if(SUCCEEDED(SHGetKnownFolderPath(ids[i],0,NULL,&p))){
                if(SUCCEEDED(copy(favorites[fcount],p)))fcount++;
                CoTaskMemFree(p);
            }
        }
        return;
    }
    DWORD opts;
    if(fread(&opts,sizeof opts,1,f)==1){
        light=!!(opts&16);hidden=opts&1;unsigned z=(opts>>8)&255;if(z&&z<=10)zoom=z-1;
        sortBy=(opts>>16)%3;descending=!!(opts&8);details=(opts&4)!=0;
        int n=0;WCHAR c;
        while(fcount<LIMIT&&n<CAP&&fread(&c,sizeof c,1,f)==1){
            favorites[fcount][n++]=c;
            if(!c){if(n>1)fcount++;n=0;}
        }
    }
    fclose(f);
}
#define PHOTO_MASK L"*.png;*.jpg;*.jpeg;*.tif;*.tiff;*.bmp;*.avif;*.webp;*.arw;*.dng;*.nef;*.gif;*.heic;*.cr2;*.cr3;*.svg;*.jpe;*.jfif;*.heif;*.ico;*.rw2;*.orf;*.raf;*.pef;*.srw;*.jxl;*.psd"
#define VIDEO_MASK L"*.mp4;*.avi;*.webm;*.mov;*.mkv;*.wmv;*.m4v;*.mpg;*.mpeg;*.mts;*.m2ts;*.3gp;*.ts;*.flv;*.vob;*.ogv;*.asf"
static int kind(const Entry *e){
    if(!*folder&&(e->attr&FILE_ATTRIBUTE_DIRECTORY))return 11;
    if(e->attr&FILE_ATTRIBUTE_DIRECTORY)return 0;
    LPCWSTR ext=e->name;
    static const WCHAR *types[]={L"*.txt;*.md;*.log;*.csv;*.ini;*.rtf",PHOTO_MASK,L"*.mp3;*.wav;*.flac;*.ogg;*.m4a",VIDEO_MASK,L"*.pdf",L"*.7z;*.rar;*.zip;*.gz;*.tar",L"*.exe;*.msi;*.com",L"*.doc;*.docx;*.odt",L"*.xls;*.xlsx;*.ods",L"*.c;*.h;*.py;*.js;*.bat;*.cmd;*.json;*.xml;*.css;*.html;*.ps1"};
    for(int i=0;i<(int)LEN(types);i++)if(PathMatchSpecW(ext,types[i]))return 12+i;
    return 22;
}
static int compare(const void *a,const void *b){
    const Entry *x=a,*y=b;
    int d=(int)(y->attr&FILE_ATTRIBUTE_DIRECTORY)-(int)(x->attr&FILE_ATTRIBUTE_DIRECTORY);
    if(d)return d;
    if(*folder&&sortBy==1)d=lstrcmpiW(PathFindExtensionW(x->name),PathFindExtensionW(y->name));
    if(*folder&&sortBy==2)d=CompareFileTime(&x->time,&y->time);
    if(!d)d=StrCmpLogicalW(x->name,y->name);
    if(!d)d=wcscmp(x->name,y->name);
    return *folder&&descending?-d:d;
}
static BOOL append(const WIN32_FIND_DATAW *d){
    if(count==capacity){
        int n=capacity?capacity*2:256;
        Entry *p=realloc(items,(size_t)n*sizeof *items);
        if(!p)return FALSE;
        items=p;capacity=n;
    }
    Entry *e=items+count++;
    copy(e->name,d->cFileName);e->attr=d->dwFileAttributes;e->time=d->ftLastWriteTime;
    e->bytes=((ULONGLONG)d->nFileSizeHigh<<32)|d->nFileSizeLow;
    e->thumb=0;e->icon=kind(e);return TRUE;
}
// Top-down 32-bit pixels, shared by WIC and the gallery renderer.
static HBITMAP surface(int w,int h,DWORD **pixels){
    BITMAPINFO info={0};
    info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth=w;info.bmiHeader.biHeight=-h;
    info.bmiHeader.biPlanes=1;info.bmiHeader.biBitCount=32;
    return CreateDIBSection(NULL,&info,DIB_RGB_COLORS,(void**)pixels,NULL,0);
}
static SIZE fitSize(int w,int h,int box){
    SIZE s={w,h};
    if(max(w,h)>box){
        s.cx=max(1,MulDiv(w,box,max(w,h)));
        s.cy=max(1,MulDiv(h,box,max(w,h)));
    }
    return s;
}
static HBITMAP decodeImage(LPCWSTR file,int edge){
    IWICImagingFactory *fac=NULL;
    IWICBitmapDecoder *dec=NULL;
    IWICBitmapFrameDecode *frame=NULL;
    IWICBitmapScaler *scale=NULL;
    IWICFormatConverter *conv=NULL;
    HBITMAP bmp=NULL;DWORD *pixels=NULL;
    UINT w=0,h=0;
    if(FAILED(CoCreateInstance(&CLSID_WICImagingFactory,NULL,CLSCTX_INPROC_SERVER,
            &IID_IWICImagingFactory,(void**)&fac)))return NULL;
    if(FAILED(IWICImagingFactory_CreateDecoderFromFilename(fac,file,NULL,GENERIC_READ,WICDecodeMetadataCacheOnDemand,&dec)))goto done;
    if(FAILED(IWICBitmapDecoder_GetFrame(dec,0,&frame)))goto done;
    if(FAILED(IWICBitmapFrameDecode_GetSize(frame,&w,&h))||!w||!h||w>INT_MAX||h>INT_MAX)goto done;
    SIZE size=fitSize((int)w,(int)h,edge);
    if(FAILED(IWICImagingFactory_CreateBitmapScaler(fac,&scale)))goto done;
    if(FAILED(IWICBitmapScaler_Initialize(scale,(IWICBitmapSource*)frame,size.cx,size.cy,WICBitmapInterpolationModeFant)))goto done;
    if(FAILED(IWICImagingFactory_CreateFormatConverter(fac,&conv)))goto done;
    if(FAILED(IWICFormatConverter_Initialize(conv,(IWICBitmapSource*)scale,&GUID_WICPixelFormat32bppPBGRA,
          WICBitmapDitherTypeNone,NULL,0,WICBitmapPaletteTypeCustom)))goto done;
    bmp=surface(size.cx,size.cy,&pixels);
    if(bmp&&FAILED(IWICFormatConverter_CopyPixels(conv,NULL,size.cx*4,size.cx*size.cy*4,(BYTE*)pixels))){
        DeleteObject(bmp);bmp=NULL;
    }
done:
    if(conv)IWICFormatConverter_Release(conv);
    if(scale)IWICBitmapScaler_Release(scale);
    if(frame)IWICBitmapFrameDecode_Release(frame);
    if(dec)IWICBitmapDecoder_Release(dec);
    IWICImagingFactory_Release(fac);
    return bmp;
}
static HBITMAP mediaImage(LPCWSTR file,int edge,BOOL photo){
    IShellItemImageFactory *factory=NULL;HBITMAP result=NULL;
    if(SUCCEEDED(SHCreateItemFromParsingName(file,NULL,&IID_IShellItemImageFactory,(void**)&factory))){
        SIZE sz={edge,edge};
        IShellItemImageFactory_GetImage(factory,sz,SIIGBF_THUMBNAILONLY,&result);
        IShellItemImageFactory_Release(factory);
    }
    if(!result&&photo)result=decodeImage(file,edge);
    return result;
}
static HBITMAP squareThumb(HBITMAP src,int edge,BOOL video){
    BITMAP bm;
    if(!GetObjectW(src,sizeof bm,&bm)||bm.bmWidth<=0||bm.bmHeight<=0)return NULL;
    SIZE sz=fitSize(bm.bmWidth,bm.bmHeight,edge);
    DWORD *data=NULL;
    HBITMAP out=surface(edge,edge,&data);
    if(!out)return NULL;
    HDC a=CreateCompatibleDC(NULL),b=CreateCompatibleDC(NULL);
    HGDIOBJ old=SelectObject(a,src),old2=SelectObject(b,out);
    int x=(edge-sz.cx)/2,y=(edge-sz.cy)/2;
    ZeroMemory(data,edge*edge*4);
    SetStretchBltMode(b,HALFTONE);SetBrushOrgEx(b,0,0,NULL);
    BOOL ok=StretchBlt(b,x,y,sz.cx,sz.cy,a,0,0,bm.bmWidth,bm.bmHeight,SRCCOPY);
    GdiFlush();
    for(int row=y;row<y+sz.cy;row++)
        for(int col=x;col<x+sz.cx;col++)data[row*edge+col]|=0xff000000u;
    if(video){
        int r=max(6,edge/10),cx=edge-r-4,cy=edge-r-4;
        for(int i=-r;i<=r;i++)for(int k=-r;k<=r;k++){
            if(k*k+i*i>r*r)continue;
            data[(cy+i)*edge+cx+k]=(k>=-r/3&&k+abs(i)*2<=r*2/3)?0xffffffffu:0xff16191du;
        }
    }
    SelectObject(a,old);SelectObject(b,old2);DeleteDC(a);DeleteDC(b);
    if(!ok){DeleteObject(out);return NULL;}
    return out;
}

// Only the UI thread touches entries and the image list. Workers use immutable snapshots.
enum {CACHE_SIZE=256, MAX_WAITING=384, GRID_DONE=WM_APP+10, GRID_NEXT};
typedef struct {Path file;UINT generation;int index,edge;BOOL video,searchHit;HBITMAP image;} Thumb;
typedef struct {int index;ULONGLONG used;} Cached;
static Cached cache[CACHE_SIZE];
static int waiting[MAX_WAITING],queued,front,slots,thumbEdge;
static UINT generation;
static ULONGLONG clockTick;
static BOOL busy,posted,closing;
static DWORD WINAPI fetchThumb(void *data){
    Thumb *t=data;
    HRESULT init=CoInitializeEx(NULL,COINIT_APARTMENTTHREADED);
    if(SUCCEEDED(init)){
        HBITMAP bmp=mediaImage(t->file,t->edge,!t->video);
        if(bmp){t->image=squareThumb(bmp,t->edge,t->video);DeleteObject(bmp);}
        CoUninitialize();
    }
    if(!PostMessageW(mainWin,GRID_DONE,0,(LPARAM)t)){
        if(t->image)DeleteObject(t->image);
        free(t);
    }
    return 0;
}
static void clearGrid(void){
    generation++;front=queued=slots=0;
    HIMAGELIST im=ListView_GetImageList(list,LVSIL_NORMAL);
    if(im&&ImageList_GetImageCount(im)>28)ImageList_SetImageCount(im,28);
}
static void nextThumb(void){
    if(!busy&&!posted&&queued&&!closing)posted=PostMessageW(mainWin,GRID_NEXT,0,0);
}
static int iconFor(int i){
    Entry *e=items+i;
    if(details||closing||(e->icon!=13&&e->icon!=15)||
       (e->attr&(FILE_ATTRIBUTE_OFFLINE|FILE_ATTRIBUTE_RECALL_ON_DATA_ACCESS)))return e->icon;
    if(e->thumb>0){
        cache[e->thumb-1].used=++clockTick;
        return 28+e->thumb-1;
    }
    if(e->thumb==0){
        if(queued==MAX_WAITING){
            items[waiting[front]].thumb=0;
            front=(front+1)%MAX_WAITING;queued--;
        }
        waiting[(front+queued++)%MAX_WAITING]=i;
        e->thumb=-1;nextThumb();
    }
    return e->icon;
}
static void dispatchThumb(void){
    posted=FALSE;
    RECT view;GetClientRect(list,&view);
    while(queued&&!busy&&!closing){
        int i=waiting[front];front=(front+1)%MAX_WAITING;queued--;
        RECT r={0},visible;
        if(details||!ListView_GetItemRect(list,i,&r,LVIR_BOUNDS)||!IntersectRect(&visible,&view,&r)){
            items[i].thumb=0;continue;
        }
        Thumb *t=calloc(1,sizeof *t);
        if(!t||!full(t->file,i)){free(t);items[i].thumb=-2;continue;}
        t->generation=generation;t->index=i;t->video=items[i].icon==15;t->edge=thumbEdge;
        busy=QueueUserWorkItem(fetchThumb,t,WT_EXECUTEDEFAULT);
        if(!busy){free(t);items[i].thumb=-2;}
    }
}
static void installThumb(Thumb *t){
    busy=FALSE;
    if(t->generation==generation&&t->index<count&&!closing){
        int i=t->index;
        items[i].thumb=-2;
        if(t->image){
            HIMAGELIST im=ListView_GetImageList(list,LVSIL_NORMAL);
            int k=slots;
            if(slots==min(CACHE_SIZE,12582912/(thumbEdge*thumbEdge))){
                k=0;
                for(int j=1;j<slots;j++)if(cache[j].used<cache[k].used)k=j;
            }
            BOOL ok=k==slots?ImageList_Add(im,t->image,NULL)==28+k:ImageList_Replace(im,28+k,t->image,NULL);
            if(ok){
                if(k==slots)slots++;
                else items[cache[k].index].thumb=0;
                cache[k]=(Cached){i,++clockTick};items[i].thumb=k+1;
                if(!details)ListView_RedrawItems(list,i,i);
            }
        }
    }
    if(t->image)DeleteObject(t->image);
    free(t);nextThumb();
}

// Each tab keeps its own travel history, selection by filename and scroll anchor.
typedef struct {
    Path trail[80]; int at,end,top;
    Entry *selection; int n;
} Tab;
static Tab **pages;
static int pageCount,activePage;
static HWND tabs,tree;
static BOOL treeShown,syncTree;
static HIMAGELIST treeImages;
static int contentTop(void){return px(pageCount>1?104:76);}
static void savePage(void){
    Tab *t=pages[activePage];
    memcpy(t->trail,history,sizeof history);
    t->at=pos;t->end=last;
    t->top=ListView_GetTopIndex(list);
    if(!details){
        LVHITTESTINFO hit={0};hit.pt=(POINT){px(64),px(55)};
        int i=ListView_HitTest(list,&hit);
        if(i>=0)t->top=i;
    }
    free(t->selection);t->selection=NULL;t->n=0;
    UINT n=ListView_GetSelectedCount(list);
    if(n)t->selection=calloc(n,sizeof(Entry));
    if(t->selection)for(int i=selected();i>=0&&(UINT)t->n<n;i=ListView_GetNextItem(list,i,LVNI_SELECTED))
        t->selection[t->n++]=items[i];
}
static void labelPage(void){
    if(!pageCount)return;
    TCITEMW it={0};it.mask=TCIF_TEXT;
    it.pszText=(LPWSTR)(*folder?leaf(folder):PC);
    TabCtrl_SetItem(tabs,activePage,&it);TabCtrl_SetCurSel(tabs,activePage);
    InvalidateRect(tabs,NULL,FALSE);
}
static void populateNode(HTREEITEM parent,const WCHAR *path);
static void resetTree(void);
static void followTree(void);
static void layout(void);
static BOOL navigate(LPCWSTR dest,BOOL record);
static BOOL newPage(LPCWSTR dest){
    Path next;
    if(FAILED(copy(next,dest)))return FALSE;
    Tab *t=calloc(1,sizeof *t);
    Tab **grown=t?realloc(pages,(pageCount+1)*sizeof *pages):NULL;
    if(!grown){free(t);warn(L"Not enough memory to open another tab.");return FALSE;}
    pages=grown;
    if(pageCount)savePage();
    activePage=pageCount;pages[pageCount++]=t;
    TCITEMW item={0};item.mask=TCIF_TEXT;item.pszText=L"";
    TabCtrl_InsertItem(tabs,activePage,&item);
    pos=last=-1;
    if(!navigate(next,TRUE))navigate(L"",TRUE);
    ListView_SetItemState(list,-1,0,LVIS_SELECTED|LVIS_FOCUSED);
    return TRUE;
}
static void switchPage(int index){
    if(index<0||index>=pageCount||index==activePage)return;
    savePage();
    activePage=index;
    Tab *t=pages[index];
    pos=t->at;last=t->end;memcpy(history,t->trail,sizeof history);
    if(!navigate(history[pos],FALSE)){pos=last=-1;navigate(L"",TRUE);}
    ListView_SetItemState(list,-1,0,LVIS_SELECTED|LVIS_FOCUSED);
    if(!lstrcmpiW(folder,t->trail[t->at])){
        for(int k=0;k<t->n&&count;k++){
            Entry *e=bsearch(t->selection+k,items,count,sizeof *items,compare);
            if(e&&!lstrcmpW(e->name,t->selection[k].name)){
                ListView_SetItemState(list,(int)(e-items),LVIS_SELECTED,LVIS_SELECTED);
            }
        }
        if(t->top>0&&t->top<count)ListView_EnsureVisible(list,t->top,FALSE);
    }
    free(t->selection);t->selection=NULL;t->n=0;
    
}
static void closePage(int index){
    if(index<0||index>=pageCount||pageCount==1)return;
    if(index==activePage)switchPage(index?index-1:1);
    free(pages[index]->selection);free(pages[index]);
    --pageCount;
    memmove(pages+index,pages+index+1,(pageCount-index)*sizeof *pages);
    if(index<activePage)activePage--;
    TabCtrl_DeleteItem(tabs,index);
    labelPage();layout();
}
static LRESULT CALLBACK tabProc(HWND w,UINT msg,WPARAM wp,LPARAM lp,UINT_PTR id,DWORD_PTR data){
    (void)id;(void)data;
    if(msg==WM_MBUTTONUP||msg==WM_LBUTTONDOWN){
        TCHITTESTINFO test={0};test.pt=(POINT){GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};
        int i=TabCtrl_HitTest(w,&test);RECT r;
        if(i>=0&&TabCtrl_GetItemRect(w,i,&r)&&(msg==WM_MBUTTONUP||test.pt.x>=r.right-px(23))){
            closePage(i);return 0;
        }
    }
    return DefSubclassProc(w,msg,wp,lp);
}
static HTREEITEM node(HTREEITEM parent,LPCWSTR name,LPCWSTR path,int icon){
    TVINSERTSTRUCTW add={0};
    add.hParent=parent;add.hInsertAfter=TVI_LAST;
    add.item.mask=TVIF_TEXT|TVIF_PARAM|TVIF_CHILDREN|TVIF_IMAGE|TVIF_SELECTEDIMAGE;
    add.item.pszText=(LPWSTR)name;add.item.cChildren=1;
    add.item.iImage=add.item.iSelectedImage=icon;
    WCHAR *value=_wcsdup(path);
    if(!value)return NULL;
    add.item.lParam=(LPARAM)value;
    HTREEITEM result=TreeView_InsertItem(tree,&add);
    if(!result)free(value);
    return result;
}
static void populateNode(HTREEITEM parent,LPCWSTR path){
    if(TreeView_GetChild(tree,parent))return;
    if(!*path){
        DWORD drives=GetLogicalDrives();
        for(int i=0;i<26;i++)if(drives&(1u<<i)){
            WCHAR root[]={L'A'+i,L':',L'\\',0};node(parent,root,root,11);
        }
        return;
    }
    Path mask,child;
    LPCWSTR slash=path[wcslen(path)-1]==L'\\'?L"":L"\\";
    if(FAILED(StringCchPrintfW(mask,CAP,L"%ls%ls*",path,slash)))return;
    WIN32_FIND_DATAW d;
    HANDLE h=FindFirstFileW(mask,&d);
    if(h==INVALID_HANDLE_VALUE)return;
    do{
        if(!(d.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY)||(!hidden&&(d.dwFileAttributes&FILE_ATTRIBUTE_HIDDEN)))continue;
        if(!wcscmp(d.cFileName,L".")||!wcscmp(d.cFileName,L".."))continue;
        if(SUCCEEDED(StringCchPrintfW(child,CAP,L"%ls%ls%ls",path,slash,d.cFileName)))
            node(parent,d.cFileName,child,0);
    }while(FindNextFileW(h,&d));
    FindClose(h);TreeView_SortChildren(tree,parent,FALSE);
    if(!TreeView_GetChild(tree,parent)){
        TVITEMW it={0};it.hItem=parent;it.mask=TVIF_CHILDREN;TreeView_SetItem(tree,&it);
    }
}
static void resetTree(void){
    syncTree=TRUE;TreeView_DeleteAllItems(tree);
    HTREEITEM root=node(TVI_ROOT,PC,L"",11);
    if(root)TreeView_Expand(tree,root,TVE_EXPAND);
    syncTree=FALSE;
}
static void followTree(void){
    if(!treeShown||syncTree)return;
    syncTree=TRUE;
    HTREEITEM p=TreeView_GetRoot(tree);
    while(p&&*folder){
        TreeView_Expand(tree,p,TVE_EXPAND);
        HTREEITEM c=TreeView_GetChild(tree,p);
        for(;c;c=TreeView_GetNextSibling(tree,c)){
            TVITEMW it={0};it.mask=TVIF_PARAM;it.hItem=c;
            if(!TreeView_GetItem(tree,&it))continue;
            LPCWSTR path=(LPCWSTR)it.lParam;size_t n=wcslen(path);
            if(!_wcsnicmp(folder,path,n)&&(path[n-1]==L'\\'||!folder[n]||folder[n]==L'\\'))break;
        }
        if(!c)break;
        p=c;
        TVITEMW it={0};it.mask=TVIF_PARAM;it.hItem=c;
        if(TreeView_GetItem(tree,&it)&&!lstrcmpiW(folder,(LPCWSTR)it.lParam))break;
    }
    TreeView_SelectItem(tree,p);TreeView_EnsureVisible(tree,p);syncTree=FALSE;
}
static LRESULT treeEvent(NMTREEVIEWW *v){
    if(v->hdr.code==TVN_DELETEITEMW)free((void*)v->itemOld.lParam);
    if(v->hdr.code==TVN_ITEMEXPANDINGW&&v->action==TVE_EXPAND)
        populateNode(v->itemNew.hItem,(LPCWSTR)v->itemNew.lParam);
    if(v->hdr.code==TVN_SELCHANGEDW&&!syncTree&&!closing&&v->itemNew.lParam){
        LPCWSTR p=(LPCWSTR)v->itemNew.lParam;
        if(lstrcmpiW(p,folder)&&!navigate(p,TRUE))followTree();
        if(v->action==TVC_BYKEYBOARD)SetFocus(tree);
    }
    return 0;
}

static void bindFolder(void);
static void address(void){SetWindowTextW(bar,*folder?folder:PC);}
static BOOL navigate(LPCWSTR dest,BOOL record){
    Path next,mask;
    if(FAILED(copy(next,dest)))return FALSE;
    size_t length=wcslen(next);
    if(length>1&&next[length-1]==L'\\'&&!PathIsRootW(next))next[length-1]=0;
    BOOL same=!lstrcmpiW(folder,next);

    WIN32_FIND_DATAW d={0};HANDLE h=INVALID_HANDLE_VALUE;
    if(*next){
        if(FAILED(StringCchPrintfW(mask,CAP,L"%ls%ls*",next,next[wcslen(next)-1]==L'\\'?L"":L"\\")))return FALSE;
        h=FindFirstFileW(mask,&d);
        if(h==INVALID_HANDLE_VALUE&&GetLastError()!=ERROR_FILE_NOT_FOUND){
            address();warn(L"Could not open this folder. Check the path and permissions.");return FALSE;
        }
    }
    if(record&&(!same||pos<0)){
        if(pos==79){memmove(history,history+1,79*sizeof(Path));pos--;}
        last=++pos;copy(history[pos],next);
    }
    // Preserve multi-selection across refreshes by name, never by the old row numbers.
    int n=0;
    UINT wanted=same?ListView_GetSelectedCount(list):0;
    Entry *saved=wanted?calloc(wanted,sizeof *saved):NULL;
    if(saved)for(int i=selected();i>=0&&i<count&&(UINT)n<wanted;i=ListView_GetNextItem(list,i,LVNI_SELECTED))
        saved[n++]=items[i];
    SendMessageW(list,WM_SETREDRAW,FALSE,0);
    ListView_SetItemCount(list,0);clearGrid();count=0;copy(folder,next);
    if(!*folder){
        DWORD drives=GetLogicalDrives();
        for(int i=0;i<26;i++)if(drives&(1u<<i)){
            StringCchPrintfW(d.cFileName,MAX_PATH,L"%c:\\",L'A'+i);
            d.dwFileAttributes=FILE_ATTRIBUTE_DIRECTORY;append(&d);
        }
    }else if(h!=INVALID_HANDLE_VALUE){
        do{
            if(!lstrcmpW(d.cFileName,L".")||!lstrcmpW(d.cFileName,L".."))continue;
            if(!hidden&&(d.dwFileAttributes&FILE_ATTRIBUTE_HIDDEN))continue;
            if(!append(&d)){warn(L"Not enough memory to list all files.");break;}
        }while(FindNextFileW(h,&d));
        FindClose(h);
        if(count>1)qsort(items,count,sizeof *items,compare);
    }
    ListView_SetItemCount(list,count);
    int focus=-1;
    for(int k=0;k<n&&count;k++){
        Entry *match=bsearch(saved+k,items,count,sizeof *items,compare);
        if(!match||lstrcmpW(match->name,saved[k].name))continue;
        int index=(int)(match-items);
        ListView_SetItemState(list,index,LVIS_SELECTED,LVIS_SELECTED);
        if(focus<0)focus=index;
    }
    free(saved);
    if(focus>=0){
        ListView_SetItemState(list,focus,LVIS_FOCUSED,LVIS_FOCUSED);
        ListView_EnsureVisible(list,focus,FALSE);
    }
    SendMessageW(list,WM_SETREDRAW,TRUE,0);InvalidateRect(list,NULL,TRUE);
    address();bindFolder();labelPage();layout();followTree();SetFocus(list);
    return TRUE;
}
static IShellFolder *parentFolder(void){
    IShellFolder *desk=NULL,*parent=NULL;
    if(FAILED(SHGetDesktopFolder(&desk)))return NULL;
    PIDLIST_ABSOLUTE id=NULL;
    if(!*folder)SHGetSpecialFolderLocation(mainWin,CSIDL_DRIVES,&id);
    else SHParseDisplayName(folder,NULL,&id,0,NULL);
    if(id){
        IShellFolder_BindToObject(desk,id,NULL,&IID_IShellFolder,(void**)&parent);
        CoTaskMemFree(id);
    }
    IShellFolder_Release(desk);return parent;
}
static void unbind(void){
    if(drop){RevokeDragDrop(list);IDropTarget_Release(drop);drop=NULL;}
    if(watch!=INVALID_HANDLE_VALUE){FindCloseChangeNotification(watch);watch=INVALID_HANDLE_VALUE;}
}
static void bindFolder(void){
    unbind();
    if(!*folder)return;
    IShellFolder *p=parentFolder();
    if(p){
        if(SUCCEEDED(IShellFolder_CreateViewObject(p,mainWin,&IID_IDropTarget,(void**)&drop))){
            if(FAILED(RegisterDragDrop(list,drop))){IDropTarget_Release(drop);drop=NULL;}
        }
        IShellFolder_Release(p);
    }
    watch=FindFirstChangeNotificationW(folder,FALSE,FILE_NOTIFY_CHANGE_FILE_NAME|FILE_NOTIFY_CHANGE_DIR_NAME|FILE_NOTIFY_CHANGE_ATTRIBUTES|FILE_NOTIFY_CHANGE_SIZE);
}
static HRESULT shellObject(REFIID iid,void **out,BOOL background){
    *out=NULL;
    IShellFolder *p=parentFolder();
    if(!p)return E_FAIL;
    HRESULT hr=E_FAIL;
    if(background){
        hr=IShellFolder_CreateViewObject(p,mainWin,iid,out);
    }else{
        UINT n=ListView_GetSelectedCount(list),k=0;
        PITEMID_CHILD *ids=calloc(n,sizeof *ids);
        if(ids&&n){
            for(int i=selected();i>=0&&k<n;i=ListView_GetNextItem(list,i,LVNI_SELECTED)){
                if(FAILED(IShellFolder_ParseDisplayName(p,mainWin,NULL,items[i].name,NULL,&ids[k],NULL)))break;
                k++;
            }
            if(k==n)hr=IShellFolder_GetUIObjectOf(p,mainWin,n,(PCUITEMID_CHILD_ARRAY)ids,iid,NULL,out);
            while(k)CoTaskMemFree(ids[--k]);
        }
        free(ids);
    }
    IShellFolder_Release(p);return hr;
}
static BOOL modal;
static void startDrag(void){
    IDataObject *data=NULL;
    if(FAILED(shellObject(&IID_IDataObject,(void**)&data,FALSE)))return;
    DWORD effect=0;modal=TRUE;
    SHDoDragDrop(list,data,NULL,DROPEFFECT_COPY|DROPEFFECT_MOVE|DROPEFFECT_LINK,&effect);
    modal=FALSE;IDataObject_Release(data);
}
static void columns(HWND view,LPCWSTR first,LPCWSTR second,LPCWSTR third){
    RECT r;GetClientRect(view,&r);
    int width=r.right-GetSystemMetrics(SM_CXVSCROLL)-4;
    LPCWSTR titles[]={first,second,third};
    int a=width*(third?39:34)/100,b=third?width*40/100:width-a;
    for(int i=0;i<(third?3:2);i++){
        LVCOLUMNW c={0};c.mask=LVCF_TEXT|LVCF_WIDTH|LVCF_SUBITEM;c.iSubItem=i;
        c.pszText=(LPWSTR)titles[i];c.cx=i==0?a:i==1?b:width-a-b;
        ListView_InsertColumn(view,i,&c);
    }
    ListView_SetExtendedListViewStyle(view,LVS_EX_FULLROWSELECT|LVS_EX_DOUBLEBUFFER|LVS_EX_LABELTIP);
    ListView_SetBkColor(view,SURFACE);ListView_SetTextBkColor(view,CLR_NONE);ListView_SetTextColor(view,INK);
    BOOL dark=TRUE;DwmSetWindowAttribute(GetParent(view),20,&dark,sizeof dark);
}
static INT_PTR dialogColors(UINT msg,WPARAM wp){
    if(msg==WM_CTLCOLORDLG)return (INT_PTR)bg;
    if(msg==WM_CTLCOLORSTATIC||msg==WM_CTLCOLOREDIT||msg==WM_CTLCOLORLISTBOX){
        BOOL label=msg==WM_CTLCOLORSTATIC;
        SetTextColor((HDC)wp,INK);SetBkColor((HDC)wp,label?BG:FIELD);
        return (INT_PTR)(label?bg:field);
    }
    return FALSE;
}
static void choices(HWND dlg,int id,LPCWSTR *values,int n,int index){
    HWND box=GetDlgItem(dlg,id);
    for(int i=0;i<n;i++)ComboBox_AddString(box,values[i]);
    ComboBox_SetCurSel(box,index);
}
static void revealFile(LPCWSTR base,LPCWSTR name){
    if(!navigate(base,TRUE))return;
    for(int i=0;i<count;i++)if(!lstrcmpW(items[i].name,name)){
        ListView_SetItemState(list,-1,0,LVIS_SELECTED|LVIS_FOCUSED);
        ListView_SetItemState(list,i,LVIS_SELECTED|LVIS_FOCUSED,LVIS_SELECTED|LVIS_FOCUSED);
        ListView_EnsureVisible(list,i,FALSE);return;
    }
    warn(L"This file is no longer in the folder.");
}

enum {SORT_NAME=0x7100,SORT_TYPE,SORT_DATE,ASCEND,DESCEND,SIZE_BASE=0x7120,SHOW_DETAILS=0x7130};
static HIMAGELIST images(int n);
static HWND results;
static SIZE searchBase;
static RECT searchLayout[5];
static int resultSize,deltaGrid,deltaResults;
static const int edges[]={32,48,64,80,100,128,160,192,224,256};
static void resetResults(BOOL clear);
static void sizeView(HWND view,int at){
    int n=min(256,px(edges[at]));
    HIMAGELIST next=images(n);
    if(!next){warn(L"Not enough memory for this size.");return;}
    int focus=ListView_GetNextItem(view,-1,LVNI_FOCUSED);
    SendMessageW(view,WM_SETREDRAW,FALSE,0);
    if(view==list){
        clearGrid();
        for(int i=0;i<count;i++)items[i].thumb=0;
        thumbEdge=n;zoom=at;details=FALSE;
    }else{resultSize=at;resetResults(FALSE);}
    HIMAGELIST old=ListView_SetImageList(view,next,LVSIL_NORMAL);
    if(old)ImageList_Destroy(old);
    ListView_SetView(view,LV_VIEW_ICON);
    ListView_SetIconSpacing(view,max(px(104),n+px(38)),n+px(52));
    ListView_Arrange(view,LVA_DEFAULT);
    if(focus>=0)ListView_EnsureVisible(view,focus,FALSE);
    SendMessageW(view,WM_SETREDRAW,TRUE,0);InvalidateRect(view,NULL,TRUE);
    if(view==list)prefs();
}
static void addSizes(HMENU parent,BOOL main){
    HMENU sub=CreatePopupMenu();
    LPCWSTR names[]={L"Small icons",L"Medium icons",L"Large icons",L"Extra large icons"};
    int levels[]={0,2,5,9},at=main?zoom:resultSize;
    int check=at<2?0:at<5?1:at<8?2:3;
    for(int i=3;i>=0;i--)AppendMenuW(sub,MF_STRING|((!main||!details)&&i==check?MF_CHECKED:0),SIZE_BASE+levels[i],names[i]);
    if(main)AppendMenuW(sub,MF_STRING|(details?MF_CHECKED:0),SHOW_DETAILS,L"Details");
    AppendMenuW(parent,MF_POPUP,(UINT_PTR)sub,L"View");
}
static BOOL resultBusy,resultPosted;
static void scheduleResults(void){
    if(results&&!resultBusy&&!resultPosted)
        resultPosted=PostMessageW(GetParent(results),WM_APP+22,0,0);
}
static LRESULT CALLBACK zoomProc(HWND view,UINT msg,WPARAM wp,LPARAM lp,UINT_PTR id,DWORD_PTR data){
    (void)id;(void)data;
    if(view==results&&(msg==WM_PAINT||msg==WM_SIZE||msg==WM_VSCROLL||msg==WM_MOUSEWHEEL))
        scheduleResults();
    if(msg==WM_MOUSEWHEEL&&(GET_KEYSTATE_WPARAM(wp)&MK_CONTROL)){
        int *delta=view==list?&deltaGrid:&deltaResults;
        *delta+=GET_WHEEL_DELTA_WPARAM(wp);
        int step=*delta/WHEEL_DELTA;*delta%=WHEEL_DELTA;
        int at=view==list?zoom:resultSize;
        if(step){
            int next=max(0,min((int)LEN(edges)-1,at+step));
            if(next!=at||(view==list&&details))sizeView(view,next);
        }
        return 0;
    }
    return DefSubclassProc(view,msg,wp,lp);
}
static void addViewMenu(HMENU m){
    addSizes(m,TRUE);
    HMENU sort=CreatePopupMenu();
    AppendMenuW(sort,MF_STRING,SORT_NAME,L"Name");
    AppendMenuW(sort,MF_STRING,SORT_TYPE,L"Type");
    AppendMenuW(sort,MF_STRING,SORT_DATE,L"Date modified");
    AppendMenuW(sort,MF_SEPARATOR,0,NULL);
    AppendMenuW(sort,MF_STRING,ASCEND,L"Ascending");
    AppendMenuW(sort,MF_STRING,DESCEND,L"Descending");
    CheckMenuRadioItem(sort,SORT_NAME,SORT_DATE,SORT_NAME+sortBy,MF_BYCOMMAND);
    CheckMenuRadioItem(sort,ASCEND,DESCEND,descending?DESCEND:ASCEND,MF_BYCOMMAND);
    AppendMenuW(m,MF_POPUP,(UINT_PTR)sort,L"Sort by");
}
static BOOL viewCommand(UINT id){
    if(id>=SIZE_BASE&&id<SIZE_BASE+LEN(edges)){sizeView(list,id-SIZE_BASE);return TRUE;}
    if(id==SHOW_DETAILS){details=TRUE;ListView_SetView(list,LV_VIEW_DETAILS);layout();prefs();return TRUE;}
    if(id<SORT_NAME||id>DESCEND)return FALSE;
    if(id<=SORT_DATE){sortBy=id-SORT_NAME;descending=id==SORT_DATE;}
    else descending=id==DESCEND;
    prefs();navigate(folder,FALSE);return TRUE;
}

enum {MAX_RESULTS=20000};
typedef struct Hit {struct Hit *next;Path dir;WCHAR name[MAX_PATH];int slot,icon;FILETIME modified;ULONGLONG bytes;} Hit;
static int resultOrder;
// The search window owns the paths. Only visible results request thumbnail work.
static Hit *hits[MAX_RESULTS];
static int hitCount,usedSlots;
static Cached resultCache[2048];
static UINT resultGeneration;

static void resetResults(BOOL clear){
    ++resultGeneration;usedSlots=0;
    if(clear)ListView_SetItemCount(results,0);
    for(int i=0;i<hitCount;i++){
        if(clear){free(hits[i]);hits[i]=NULL;}
        else if(hits[i]->slot!=-1)hits[i]->slot=0;
    }
    if(clear)hitCount=0;
    HIMAGELIST im=ListView_GetImageList(results,LVSIL_NORMAL);
    if(im&&ImageList_GetImageCount(im)>28)ImageList_SetImageCount(im,28);
}
// Auto-arranged icon rows are ordered vertically. Inspect only the visible rows.
static int visibleResult(int *first,int *end){
    RECT area,r;
    GetClientRect(results,&area);
    int low=0,high=hitCount;
    while(low<high){
        int mid=low+(high-low)/2;
        if(!ListView_GetItemRect(results,mid,&r,LVIR_ICON))return -1;
        if(r.bottom<=0)low=mid+1;else high=mid;
    }
    *first=low;
    int candidate=-1;
    for(;low<hitCount;low++){
        if(!ListView_GetItemRect(results,low,&r,LVIR_ICON)||r.top>=area.bottom)break;
        Hit *h=hits[low];
        if(candidate<0&&!h->slot&&(h->icon==13||h->icon==15)&&r.left<area.right&&r.right>0)
            candidate=low;
    }
    *end=low;
    return candidate;
}
static int cachePosition(int edge,int first,int end){
    int limit=min((int)LEN(resultCache),32*1024*1024/(edge*edge*4));
    if(usedSlots<limit)return usedSlots;
    int oldest=-1;
    for(int j=0;j<usedSlots;j++){
        int owner=resultCache[j].index;
        if(owner>=first&&owner<end)continue;
        if(oldest<0||resultCache[j].used<resultCache[oldest].used)oldest=j;
    }
    return oldest;
}
static void requestResult(void){
    if(!results||resultBusy||!hitCount)return;
    int first=0,end=0,i=visibleResult(&first,&end);
    int edge=min(256,px(edges[resultSize]));
    if(i<0||cachePosition(edge,first,end)<0)return;
    Hit *h=hits[i];
    Thumb *t=calloc(1,sizeof *t);
    if(!t)return;
    if(FAILED(StringCchPrintfW(t->file,CAP,L"%ls%ls%ls",h->dir,h->dir[wcslen(h->dir)-1]==L'\\'?L"":L"\\",h->name))){
        free(t);h->slot=-1;scheduleResults();return;
    }
    t->searchHit=TRUE;t->index=i;t->generation=resultGeneration;t->video=h->icon==15;
    t->edge=edge;
    resultBusy=QueueUserWorkItem(fetchThumb,t,WT_EXECUTEDEFAULT);
    if(!resultBusy){free(t);h->slot=-1;scheduleResults();}
}
static void installResult(Thumb *t){
    resultBusy=FALSE;
    if(results&&t->generation==resultGeneration&&t->index<hitCount){
        int i=t->index,first=0,end=0;
        visibleResult(&first,&end);
        int k=cachePosition(t->edge,first,end);
        if(!t->image)hits[i]->slot=-1;
        else if(k>=0&&i>=first&&i<end){
            HIMAGELIST im=ListView_GetImageList(results,LVSIL_NORMAL);
            hits[i]->slot=-1;
            BOOL ok=k==usedSlots?ImageList_Add(im,t->image,NULL)==28+k:ImageList_Replace(im,28+k,t->image,NULL);
            if(ok){
                if(k==usedSlots)usedSlots++;else hits[resultCache[k].index]->slot=0;
                resultCache[k]=(Cached){i,++clockTick};hits[i]->slot=k+1;
                ListView_RedrawItems(results,i,i);
            }
        }
    }
    if(t->image)DeleteObject(t->image);
    free(t);
    scheduleResults();
}
static void resultInfo(LVITEMW *v){
    int i=v->iItem;if(i<0||i>=hitCount)return;
    Hit *h=hits[i];
    if(v->mask&LVIF_TEXT)StringCchCopyW(v->pszText,v->cchTextMax,h->name);
    if(v->mask&LVIF_IMAGE){
        v->iImage=h->icon;
        if(h->slot>0){
            resultCache[h->slot-1].used=++clockTick;v->iImage=27+h->slot;
        }
    }
}

typedef struct {
    LONG refs,stop,done,missed,found;
    CRITICAL_SECTION guard;
    Hit *head,*tail;
    Path root,patterns;
    WCHAR term[MAX_PATH];
    int type,days,words;BOOL showHidden,recursive;ULONGLONG cutoff;WCHAR *tokens[MAX_PATH];LONG visited;
} Search;
static Search *search;
static void releaseSearch(Search *s){
    if(InterlockedDecrement(&s->refs))return;
    while(s->head){Hit *h=s->head;s->head=h->next;free(h);}
    DeleteCriticalSection(&s->guard);free(s);
}
static BOOL stopSearch(Search *s){
    return InterlockedCompareExchange(&s->stop,0,0)||s->found>=MAX_RESULTS;
}
static BOOL matchWords(Search *s,LPCWSTR name){
    for(int i=0;i<s->words;i++){
        LPCWSTR word=s->tokens[i];
        BOOL exclude=*word==L'-'&&word[1];
        if(exclude)word++;
        BOOL ok=wcspbrk(word,L"*?")?PathMatchSpecW(name,word):
            FindNLSStringEx(LOCALE_NAME_USER_DEFAULT,FIND_FROMSTART|NORM_IGNORECASE|NORM_IGNORENONSPACE,
                            name,-1,word,-1,NULL,NULL,NULL,0)>=0;
        if(ok==exclude)return FALSE;
    }
    return TRUE;
}
static void parseWords(Search *s){
    WCHAR *p=s->term;
    while(*p){
        while(*p==L' '||*p==L'\t')p++;
        if(!*p)break;
        BOOL quoted=*p==L'"';
        if(quoted)p++;
        s->tokens[s->words++]=p;
        while(*p&&(quoted?*p!=L'"':*p!=L' '&&*p!=L'\t'))p++;
        if(*p)*p++=0;
    }
}
static BOOL matches(Search *s,const WIN32_FIND_DATAW *d){
    LPCWSTR name=d->cFileName;
    BOOL dir=!!(d->dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY);
    if(dir&&s->type!=0&&s->type!=8)return FALSE;
    if(!dir&&s->type==8)return FALSE;
    if(dir&&*s->patterns)return FALSE;
    if(s->days){
        ULARGE_INTEGER stamp;
        stamp.LowPart=d->ftLastWriteTime.dwLowDateTime;stamp.HighPart=d->ftLastWriteTime.dwHighDateTime;
        if(stamp.QuadPart<s->cutoff)return FALSE;
    }
    if(!matchWords(s,name))return FALSE;
    if(*s->patterns&&!PathMatchSpecW(name,s->patterns))return FALSE;
    if(!s->type||dir)return TRUE;
    static LPCWSTR masks[]={
        L"",PHOTO_MASK,VIDEO_MASK,L"*.mp3;*.wav;*.flac;*.ogg;*.m4a;*.aac;*.wma;*.opus",
        L"*.pdf;*.txt;*.doc;*.docx;*.odt;*.rtf;*.xls;*.xlsx;*.ods;*.ppt;*.pptx;*.csv;*.md",
        L"*.zip;*.rar;*.7z;*.tar;*.gz;*.bz2;*.xz",L"*.exe;*.msi;*.com;*.bat;*.cmd",
        L"*.arw;*.cr2;*.cr3;*.dng;*.nef;*.raf;*.orf;*.rw2;*.pef;*.srw"};
    return (unsigned)s->type<LEN(masks)&&PathMatchSpecW(name,masks[s->type]);
}
static BOOL patterns(Search *s,WCHAR *input){
    while(*input){
        input+=wcsspn(input,L" ;,");
        WCHAR *part=input;
        input+=wcscspn(input,L" ;,");
        if(*input)*input++=0;
        if(!wcscmp(part,L"*.*")||!wcscmp(part,L"*"))continue;
        if(*part==L'*')part++;
        if(*part==L'.')part++;
        if(!*part)continue;
        if(wcspbrk(part,L"\\/:*?\"<>|"))return FALSE;
        if(FAILED(StringCchCatW(s->patterns,CAP,*s->patterns?L";*.":L"*."))||
           FAILED(StringCchCatW(s->patterns,CAP,part)))return FALSE;
    }
    return TRUE;
}
typedef struct Dir {struct Dir *next;Path path;} Dir;
static void scanRoot(Search *s,LPCWSTR root){
    Dir *stack=calloc(1,sizeof *stack);
    if(!stack){InterlockedIncrement(&s->missed);return;}
    copy(stack->path,root);
    while(stack&&!stopSearch(s)){
        Dir *d=stack;stack=d->next;InterlockedIncrement(&s->visited);
        Path path;
        LPCWSTR sep=d->path[wcslen(d->path)-1]==L'\\'?L"":L"\\";
        WIN32_FIND_DATAW fd;HANDLE h=INVALID_HANDLE_VALUE;
        if(SUCCEEDED(StringCchPrintfW(path,CAP,L"%ls%ls*",d->path,sep)))
            h=FindFirstFileW(path,&fd);
        if(h==INVALID_HANDLE_VALUE){
            if(GetLastError()!=ERROR_FILE_NOT_FOUND)InterlockedIncrement(&s->missed);
            free(d);continue;
        }
        do{
            if(stopSearch(s))break;
            if(!s->showHidden&&(fd.dwFileAttributes&FILE_ATTRIBUTE_HIDDEN))continue;
            if(fd.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY){
                if(!wcscmp(fd.cFileName,L".")||!wcscmp(fd.cFileName,L"..")||
                   (fd.dwFileAttributes&FILE_ATTRIBUTE_REPARSE_POINT))continue;
                if(s->recursive){
                    Dir *child=malloc(sizeof *child);
                    if(!child||FAILED(StringCchPrintfW(child->path,CAP,L"%ls%ls%ls",d->path,sep,fd.cFileName))){
                        free(child);InterlockedIncrement(&s->missed);continue;
                    }
                    child->next=stack;stack=child;
                }
            }
            if(matches(s,&fd)){
                Hit *hit=calloc(1,sizeof *hit);
                if(!hit){InterlockedIncrement(&s->missed);InterlockedExchange(&s->stop,1);break;}
                hit->modified=fd.ftLastWriteTime;hit->bytes=((ULONGLONG)fd.nFileSizeHigh<<32)|fd.nFileSizeLow;
                Entry e={0};copy(e.name,fd.cFileName);e.attr=fd.dwFileAttributes;
                hit->icon=kind(&e);
                if(e.attr&(FILE_ATTRIBUTE_OFFLINE|FILE_ATTRIBUTE_RECALL_ON_DATA_ACCESS))hit->slot=-1;
                copy(hit->dir,d->path);copy(hit->name,fd.cFileName);
                EnterCriticalSection(&s->guard);
                if(s->tail)s->tail->next=hit;else s->head=hit;
                s->tail=hit;s->found++;
                LeaveCriticalSection(&s->guard);
            }
        }while(FindNextFileW(h,&fd));
        FindClose(h);free(d);
    }
    while(stack){Dir *d=stack;stack=d->next;free(d);}
}
static unsigned __stdcall scanner(void *data){
    Search *s=data;
    if(*s->root)scanRoot(s,s->root);
    else{
        DWORD drives=GetLogicalDrives();
        for(int i=0;i<26&&!stopSearch(s);i++)if(drives&(1u<<i)){
            WCHAR root[]={L'A'+i,L':',L'\\',0};
            if(GetDriveTypeW(root)==DRIVE_FIXED)scanRoot(s,root);
        }
    }
    InterlockedExchange(&s->done,1);releaseSearch(s);return 0;
}
static void cancelSearch(HWND dlg){
    KillTimer(dlg,1);
    if(search){InterlockedExchange(&search->stop,1);releaseSearch(search);search=NULL;}
    SetDlgItemTextW(dlg,IDOK,L"Search");
}
static void searchScope(HWND dlg){
    int scope=ComboBox_GetCurSel(GetDlgItem(dlg,504));
    EnableWindow(GetDlgItem(dlg,511),scope!=2);
    SetDlgItemTextW(dlg,510,scope==2?L"All fixed drives":L"Enter a folder path above.");
}
static void beginSearch(HWND dlg){
    Search *s=calloc(1,sizeof *s);
    if(!s){warn(L"Not enough memory to start the search.");return;}
    WCHAR input[MAX_PATH];
    GetDlgItemTextW(dlg,501,s->term,MAX_PATH);
    GetDlgItemTextW(dlg,502,input,MAX_PATH);
    if(!patterns(s,input)){
        MessageBoxW(dlg,L"Enter extensions such as jpg, png or *.mp4.",L"Search",MB_OK);free(s);return;
    }
    s->type=ComboBox_GetCurSel(GetDlgItem(dlg,503));s->showHidden=hidden;
    parseWords(s);
    int scope=ComboBox_GetCurSel(GetDlgItem(dlg,504));
    if(scope!=2){
        GetDlgItemTextW(dlg,511,s->root,CAP);
        PathUnquoteSpacesW(s->root);
        if(!*s->root||PathIsRelativeW(s->root)||!PathIsDirectoryW(s->root)){
            MessageBoxW(dlg,L"Choose a valid starting folder.",L"Search",MB_OK);
            SetFocus(GetDlgItem(dlg,511));free(s);return;
        }
    }
    SetDlgItemTextW(dlg,510,scope==2?L"All fixed drives":s->root);
    s->recursive=scope!=1;
    const int days[]={0,1,7,30,365};
    int opt=ComboBox_GetCurSel(GetDlgItem(dlg,508));
    s->days=(unsigned)opt<LEN(days)?days[opt]:0;
    FILETIME now;GetSystemTimeAsFileTime(&now);
    s->cutoff=(((ULONGLONG)now.dwHighDateTime<<32)|now.dwLowDateTime)-864000000000ULL*s->days;
    s->refs=2;InitializeCriticalSection(&s->guard);
    uintptr_t th=_beginthreadex(NULL,0,scanner,s,0,NULL);
    if(!th){s->refs=1;releaseSearch(s);warn(L"Could not start the search.");return;}
    CloseHandle((HANDLE)th);search=s;
    resetResults(TRUE);
    SetDlgItemTextW(dlg,IDOK,L"Stop");SetDlgItemTextW(dlg,506,L"Searching…");
    if(!SetTimer(dlg,1,75,NULL)){cancelSearch(dlg);SetDlgItemTextW(dlg,506,L"Could not refresh the search results.");}
}
static void orderHits(void);
static void pollResults(HWND dlg){
    Search *s=search;if(!s)return;
    HWND view=GetDlgItem(dlg,505);
    BOOL finished=InterlockedCompareExchange(&s->done,0,0)!=0;
    EnterCriticalSection(&s->guard);
    Hit *first=s->head,*lastHit=first;
    for(int i=1;lastHit&&lastHit->next&&i<200;i++)lastHit=lastHit->next;
    if(lastHit){s->head=lastHit->next;lastHit->next=NULL;if(!s->head)s->tail=NULL;}
    if(s->head)finished=FALSE;
    LeaveCriticalSection(&s->guard);
    if(first){
        while(first){
            Hit *h=first;first=h->next;h->next=NULL;hits[hitCount++]=h;
        }
        ListView_SetItemCount(view,hitCount);
        scheduleResults();
    }
    if(finished)orderHits();
    WCHAR msg[180];
    StringCchPrintfW(msg,LEN(msg),L"%ls   •   %d items   •   %ld folders checked   •   %ld skipped",
        hitCount==MAX_RESULTS?L"Limit reached":finished?L"Done":L"Searching",hitCount,
        InterlockedCompareExchange(&s->visited,0,0),InterlockedCompareExchange(&s->missed,0,0));
    SetDlgItemTextW(dlg,506,msg);
    if(finished){
        cancelSearch(dlg);
        if(!hitCount)SetDlgItemTextW(dlg,510,L"No results. Check the path or try fewer filters.");
    }
}
static int sortHits(const void *a,const void *b){
    const Hit *x=*(Hit *const*)a,*y=*(Hit *const*)b;
    int d=0;
    if(resultOrder==1)d=CompareFileTime(&y->modified,&x->modified);
    if(resultOrder==2)d=lstrcmpiW(PathFindExtensionW(x->name),PathFindExtensionW(y->name));
    if(resultOrder==3)d=lstrcmpiW(x->dir,y->dir);
    if(resultOrder==4)d=(x->bytes<y->bytes)-(x->bytes>y->bytes);
    if(!d)d=StrCmpLogicalW(x->name,y->name);
    return d?d:lstrcmpiW(x->dir,y->dir);
}
static void orderHits(void){
    if(hitCount<2)return;
    int i=ListView_GetNextItem(results,-1,LVNI_SELECTED);
    Hit *keep=i>=0&&i<hitCount?hits[i]:NULL;
    ListView_SetItemState(results,-1,0,LVIS_FOCUSED|LVIS_SELECTED);
    // Slot numbers travel with their owners. Invalidate pending jobs from the old order.
    resultGeneration++;
    qsort(hits,hitCount,sizeof *hits,sortHits);
    for(i=0;i<hitCount;i++){

        if(hits[i]->slot>0)resultCache[hits[i]->slot-1].index=i;
        if(hits[i]==keep){
            ListView_SetItemState(results,i,LVIS_FOCUSED|LVIS_SELECTED,LVIS_FOCUSED|LVIS_SELECTED);
            ListView_EnsureVisible(results,i,FALSE);
        }
    }
    InvalidateRect(results,NULL,TRUE);scheduleResults();
}
static Path matchFolder,matchName;
static void resizeSearch(HWND dlg,BOOL init){
    static const int ids[]={505,510,506,507,IDCANCEL};
    RECT client;GetClientRect(dlg,&client);
    if(init)searchBase=(SIZE){client.right,client.bottom};
    if(!searchBase.cx)return;
    int dx=client.right-searchBase.cx,dy=client.bottom-searchBase.cy;
    for(size_t j=0;j<LEN(ids);j++){
        HWND child=GetDlgItem(dlg,ids[j]);
        if(init){
            GetWindowRect(child,&searchLayout[j]);
            MapWindowPoints(NULL,dlg,(POINT*)&searchLayout[j],2);
        }else{
            RECT r=searchLayout[j];
            if(!j){r.right+=dx;r.bottom+=dy;}
            else {OffsetRect(&r,j>=3?dx:0,dy);if(j<3)r.right+=dx;}
            MoveWindow(child,r.left,r.top,r.right-r.left,r.bottom-r.top,TRUE);
        }
    }
}
static BOOL copyHit(HWND owner,int i){
    if(i<0||i>=hitCount)return FALSE;
    Hit *h=hits[i];Path file;
    if(FAILED(StringCchPrintfW(file,CAP,L"%ls%ls%ls",h->dir,h->dir[wcslen(h->dir)-1]==L'\\'?L"":L"\\",h->name)))return FALSE;
    SIZE_T bytes=(wcslen(file)+1)*sizeof(WCHAR);
    HGLOBAL handle=GlobalAlloc(GMEM_MOVEABLE,bytes);
    if(!handle)return FALSE;
    void *buf=GlobalLock(handle);
    if(!buf){GlobalFree(handle);return FALSE;}
    memcpy(buf,file,bytes);GlobalUnlock(handle);
    BOOL ok=FALSE;
    if(OpenClipboard(owner)){
        ok=EmptyClipboard()&&SetClipboardData(CF_UNICODETEXT,handle)!=NULL;
        CloseClipboard();
    }
    if(!ok)GlobalFree(handle);
    return ok;
}
static INT_PTR CALLBACK searchDialog(HWND dlg,UINT msg,WPARAM wp,LPARAM lp){
    HWND view=GetDlgItem(dlg,505);
    if(msg==WM_INITDIALOG){
        LPCWSTR types[]={L"All types",L"Images",L"Videos",L"Audio",L"Documents",L"Archives",L"Programs",L"RAW photos",L"Folders"};
        LPCWSTR scopes[]={L"Folder and subfolders",L"This folder only",L"All fixed drives"};
        LPCWSTR dates[]={L"Any date",L"Last 24 hours",L"Last 7 days",L"Last 30 days",L"Last 365 days"};
        LPCWSTR order[]={L"Name",L"Newest first",L"Type",L"Folder",L"Largest first"};
        choices(dlg,503,types,LEN(types),0);
        choices(dlg,504,scopes,LEN(scopes),*folder?0:2);
        choices(dlg,508,dates,LEN(dates),0);
        choices(dlg,509,order,LEN(order),0);
        resultOrder=0;results=view;deltaResults=0;
        resizeSearch(dlg,TRUE);
        ListView_SetUnicodeFormat(view,TRUE);
        SendDlgItemMessageW(dlg,511,EM_LIMITTEXT,CAP-1,0);
        SetDlgItemTextW(dlg,511,folder);
        searchScope(dlg);
        fileColors(view);
        ListView_SetExtendedListViewStyle(view,LVS_EX_DOUBLEBUFFER|LVS_EX_LABELTIP);
        SetWindowSubclass(view,zoomProc,2,0);
        sizeView(view,zoom);
        BOOL dark=TRUE;DwmSetWindowAttribute(dlg,20,&dark,sizeof dark);
        SendDlgItemMessageW(dlg,501,EM_SETCUEBANNER,TRUE,(LPARAM)L"Try beach -copy or IMG_*.jpg");
        SetDlgItemTextW(dlg,510,*folder?folder:L"All fixed drives");
        SetFocus(GetDlgItem(dlg,501));return FALSE;
    }
    if(msg==WM_GETMINMAXINFO&&searchBase.cx){
        RECT r={0,0,searchBase.cx,searchBase.cy};
        AdjustWindowRectEx(&r,(DWORD)GetWindowLongPtrW(dlg,GWL_STYLE),FALSE,(DWORD)GetWindowLongPtrW(dlg,GWL_EXSTYLE));
        ((MINMAXINFO*)lp)->ptMinTrackSize=(POINT){r.right-r.left,r.bottom-r.top};return TRUE;
    }
    if(msg==WM_SIZE&&wp!=SIZE_MINIMIZED&&view==results&&view){resizeSearch(dlg,FALSE);return TRUE;}
    if(msg==WM_APP+22){
        resultPosted=FALSE;requestResult();
        return TRUE;
    }
    if(msg==WM_MOUSEWHEEL&&(GET_KEYSTATE_WPARAM(wp)&MK_CONTROL)){SendMessageW(view,msg,wp,lp);return TRUE;}
    if(msg==WM_TIMER&&wp==1){pollResults(dlg);return TRUE;}
    if(msg==WM_DESTROY){cancelSearch(dlg);resetResults(TRUE);results=NULL;resultPosted=FALSE;searchBase.cx=0;return TRUE;}
    if(msg==WM_COMMAND&&LOWORD(wp)==512){
        BROWSEINFOW b={0};b.hwndOwner=dlg;b.lpszTitle=L"Choose where to search";
        b.ulFlags=BIF_RETURNONLYFSDIRS|BIF_NEWDIALOGSTYLE;
        PIDLIST_ABSOLUTE pid=SHBrowseForFolderW(&b);
        if(pid){
            Path p;
            if(SHGetPathFromIDListW(pid,p)){
                SetDlgItemTextW(dlg,511,p);
                ComboBox_SetCurSel(GetDlgItem(dlg,504),0);searchScope(dlg);
            }
            CoTaskMemFree(pid);
        }
        return TRUE;
    }
    if(msg==WM_COMMAND&&LOWORD(wp)==509&&HIWORD(wp)==CBN_SELCHANGE){
        resultOrder=ComboBox_GetCurSel(GetDlgItem(dlg,509));orderHits();return TRUE;
    }
    if(msg==WM_COMMAND&&LOWORD(wp)==504&&HIWORD(wp)==CBN_SELCHANGE){
        searchScope(dlg);return TRUE;
    }
    if(msg==WM_CONTEXTMENU&&(HWND)wp==view){
        HMENU menu=CreatePopupMenu();addSizes(menu,FALSE);
        int hit=ListView_GetNextItem(view,-1,LVNI_SELECTED);
        if(GET_X_LPARAM(lp)!=-1){
            LVHITTESTINFO info={0};info.pt=(POINT){GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};
            ScreenToClient(view,&info.pt);hit=ListView_HitTest(view,&info);
        }
        if(hit>=0&&hit<hitCount){
            ListView_SetItemState(view,hit,LVIS_FOCUSED|LVIS_SELECTED,LVIS_FOCUSED|LVIS_SELECTED);
            AppendMenuW(menu,MF_SEPARATOR,0,NULL);
            AppendMenuW(menu,MF_STRING,1,L"Show in folder");
            AppendMenuW(menu,MF_STRING,2,L"Copy full path");
        }
        POINT p={GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};
        if(p.x==-1&&p.y==-1)GetCursorPos(&p);
        UINT choice=TrackPopupMenu(menu,TPM_RETURNCMD|TPM_RIGHTBUTTON,p.x,p.y,0,dlg,NULL);
        DestroyMenu(menu);
        if(choice==1)SendMessageW(dlg,WM_COMMAND,507,0);
        else if(choice==2&&!copyHit(dlg,ListView_GetNextItem(view,-1,LVNI_SELECTED)))warn(L"Could not copy the path.");
        else if(choice>=SIZE_BASE&&choice<SIZE_BASE+LEN(edges))sizeView(view,choice-SIZE_BASE);
        return TRUE;
    }
    if(msg==WM_COMMAND&&LOWORD(wp)==IDOK&&(GetFocus()!=view||search)){
        if(search){cancelSearch(dlg);SetDlgItemTextW(dlg,506,L"Search stopped.");}
        else beginSearch(dlg);
        return TRUE;
    }
    if(msg==WM_NOTIFY&&((NMHDR*)lp)->hwndFrom==view){
        UINT code=((NMHDR*)lp)->code;
        if(code==LVN_GETDISPINFOW){resultInfo(&((NMLVDISPINFOW*)lp)->item);return TRUE;}
        if(code==LVN_ITEMCHANGED){
            int i=ListView_GetNextItem(view,-1,LVNI_SELECTED);
            if(i>=0&&i<hitCount){
                WCHAR path[CAP+MAX_PATH+1];
                StringCchPrintfW(path,LEN(path),L"%ls%ls%ls",hits[i]->dir,PathIsRootW(hits[i]->dir)?L"":L"\\",hits[i]->name);
                SetDlgItemTextW(dlg,510,path);
            }
        }
    }
    if((msg==WM_COMMAND&&(LOWORD(wp)==507||LOWORD(wp)==IDOK))||
       (msg==WM_NOTIFY&&((NMHDR*)lp)->hwndFrom==view&&((NMHDR*)lp)->code==NM_DBLCLK)){
        int i=ListView_GetNextItem(view,-1,LVNI_SELECTED);
        if(i>=0&&i<hitCount){
            copy(matchName,hits[i]->name);copy(matchFolder,hits[i]->dir);
            EndDialog(dlg,IDOK);
        }
        return TRUE;
    }
    if(msg==WM_CLOSE||(msg==WM_COMMAND&&LOWORD(wp)==IDCANCEL)){EndDialog(dlg,IDCANCEL);return TRUE;}
    return dialogColors(msg,wp);
}

typedef struct {
    int source;
    WCHAR target[MAX_PATH];
    LPCWSTR problem;
    BOOL change,moved;
} Rename;
typedef struct {
    int mode,scope,first,width;
    WCHAR a[MAX_PATH],b[MAX_PATH];
} Rule;
static Rename *plan;
static int total;
static BOOL validLeaf(LPCWSTR s){
    size_t n=wcslen(s);
    if(!n||n>255||s[n-1]==L'.'||s[n-1]==L' '||wcspbrk(s,L"\\/:*?\"<>|"))return FALSE;
    for(size_t i=0;i<n;i++)if(s[i]<32)return FALSE;
    WCHAR base[16]={0};
    size_t k=wcscspn(s,L".");
    while(k&&s[k-1]==L' ')k--;
    if(k>=LEN(base))return TRUE;
    memcpy(base,s,k*sizeof(WCHAR));
    if(!lstrcmpiW(base,L"CON")||!lstrcmpiW(base,L"NUL")||!lstrcmpiW(base,L"PRN")||
       !lstrcmpiW(base,L"AUX")||!lstrcmpiW(base,L"CONIN$")||!lstrcmpiW(base,L"CONOUT$"))return FALSE;
    return !(k==4&&(!_wcsnicmp(base,L"COM",3)||!_wcsnicmp(base,L"LPT",3))&&wcschr(L"0123456789¹²³",base[3]));
}
static BOOL transform(WCHAR *out,LPCWSTR name,const Rule *r,int row,BOOL directory){
    WCHAR stem[MAX_PATH],result[MAX_PATH],suffix[MAX_PATH]={0};
    if(FAILED(copy(stem,name)))return FALSE;
    WCHAR *dot=wcsrchr(stem,L'.');
    if(!directory&&r->scope!=2&&dot&&dot!=stem){
        copy(suffix,dot+1);*dot=0;
    }
    if(r->scope==1&&directory)return FALSE;
    LPCWSTR value=r->scope==1?suffix:stem;
    HRESULT hr=S_OK;
    switch(r->mode){
    case 0:
        if(r->first<0||r->first>99999999||r->width<1||r->width>9)return FALSE;
        hr=StringCchPrintfW(result,MAX_PATH,L"%ls%0*d%ls",r->a,r->width,r->first+row,r->b);break;
    case 1:{
        if(!*r->a)return FALSE;
        result[0]=0;
        LPCWSTR start=value,hit;
        while((hit=wcsstr(start,r->a))!=NULL){
            if(FAILED(StringCchCatNW(result,MAX_PATH,start,hit-start))||
               FAILED(StringCchCatW(result,MAX_PATH,r->b)))return FALSE;
            start=hit+wcslen(r->a);
        }
        hr=StringCchCatW(result,MAX_PATH,start);break;}
    case 2:hr=StringCchPrintfW(result,MAX_PATH,L"%ls%ls%ls",r->a,value,r->b);break;
    case 3:case 4:
        copy(result,value);
        if(r->mode==3)CharLowerBuffW(result,(DWORD)wcslen(result));
        else CharUpperBuffW(result,(DWORD)wcslen(result));
        break;
    case 5:case 6:{
        if(r->first<1||r->first>256)return FALSE;
        size_t at=(size_t)r->first-1,n=wcslen(value);
        if(at>n||(at<n&&IS_LOW_SURROGATE(value[at])))return FALSE;
        size_t end=at;
        if(r->mode==5){
            if(r->width<1||r->width>255)return FALSE;
            end=min(n,at+(size_t)r->width);
            if(end<n&&IS_LOW_SURROGATE(value[end]))return FALSE;
        }
        StringCchCopyNW(result,MAX_PATH,value,at);
        if(r->mode==6&&FAILED(StringCchCatW(result,MAX_PATH,r->a)))return FALSE;
        hr=StringCchCatW(result,MAX_PATH,value+end);break;}
    default:return FALSE;
    }
    if(FAILED(hr)||(!*result&&r->scope!=1))return FALSE;
    if(r->scope==1)return SUCCEEDED(StringCchPrintfW(out,MAX_PATH,L"%ls%ls%ls",stem,*result?L".":L"",result));
    return SUCCEEDED(StringCchPrintfW(out,MAX_PATH,L"%ls%ls%ls",result,*suffix?L".":L"",suffix));
}
static BOOL destPath(WCHAR *out,LPCWSTR name){
    return SUCCEEDED(StringCchPrintfW(out,CAP,L"%ls%ls%ls",folder,folder[wcslen(folder)-1]==L'\\'?L"":L"\\",name));
}
static int byTarget(const void *a,const void *b){
    const Rename *x=*(Rename*const*)a,*y=*(Rename*const*)b;
    return CompareStringOrdinal(x->target,-1,y->target,-1,TRUE)-CSTR_EQUAL;
}
static BOOL previewNames(HWND dlg,BOOL checkDisk){
    Rule r={0};
    r.mode=ComboBox_GetCurSel(GetDlgItem(dlg,601));r.scope=ComboBox_GetCurSel(GetDlgItem(dlg,602));
    GetDlgItemTextW(dlg,605,r.a,MAX_PATH);GetDlgItemTextW(dlg,606,r.b,MAX_PATH);
    BOOL ok;
    r.first=GetDlgItemInt(dlg,608,&ok,FALSE);if(!ok)r.first=-1;
    r.width=GetDlgItemInt(dlg,610,&ok,FALSE);if(!ok)r.width=-1;
    Rename **sorted=calloc(total,sizeof *sorted);
    if(!sorted){EnableWindow(GetDlgItem(dlg,IDOK),FALSE);return FALSE;}
    for(int i=0;i<total;i++){
        Rename *p=plan+i;Entry *e=items+p->source;
        p->target[0]=0;p->problem=NULL;p->change=FALSE;sorted[i]=p;
        Path path;
        if(!transform(p->target,e->name,&r,i,!!(e->attr&FILE_ATTRIBUTE_DIRECTORY))||
           !validLeaf(p->target)||!destPath(path,p->target))p->problem=L"Invalid";
        else if(wcscmp(p->target,e->name)){
            p->change=TRUE;
            if(CompareStringOrdinal(p->target,-1,e->name,-1,TRUE)!=CSTR_EQUAL){
                Entry key={0};copy(key.name,p->target);
                BOOL exists=!!bsearch(&key,items,count,sizeof *items,compare);
                key.attr=FILE_ATTRIBUTE_DIRECTORY;
                if(exists||bsearch(&key,items,count,sizeof *items,compare)||
                   (checkDisk&&GetFileAttributesW(path)!=INVALID_FILE_ATTRIBUTES))p->problem=L"Already exists";
            }
        }
    }
    qsort(sorted,total,sizeof *sorted,byTarget);
    for(int i=1;i<total;i++)if(!byTarget(&sorted[i-1],&sorted[i])&&*sorted[i]->target)
        sorted[i-1]->problem=sorted[i]->problem=L"Duplicate";
    free(sorted);
    int errors=0,changes=0;
    for(int i=0;i<total;i++){
        if(plan[i].problem)errors++;
        else if(plan[i].change)changes++;
    }
    WCHAR status[180];
    StringCchPrintfW(status,LEN(status),L"%d selected    •    %d changes    •    %d conflicts",total,changes,errors);
    SetDlgItemTextW(dlg,612,status);
    EnableWindow(GetDlgItem(dlg,IDOK),changes>0&&!errors);
    InvalidateRect(GetDlgItem(dlg,611),NULL,TRUE);
    return changes>0&&!errors;
}
static void modeFields(HWND dlg){
    int m=ComboBox_GetCurSel(GetDlgItem(dlg,601));
    BOOL pair=m<3;
    SetDlgItemTextW(dlg,603,m==1?L"Find":m==6?L"Text":L"Prefix");
    SetDlgItemTextW(dlg,604,m==1?L"Replace with":L"Suffix");
    SetDlgItemTextW(dlg,607,m==0?L"Start":L"Position");
    SetDlgItemTextW(dlg,609,m==0?L"Digits":L"Count");
    for(int id=603;id<=606;id++)ShowWindow(GetDlgItem(dlg,id),pair||(m==6&&(id==603||id==605))?SW_SHOW:SW_HIDE);
    for(int id=607;id<=610;id++)ShowWindow(GetDlgItem(dlg,id),m==0||m==5||(m==6&&id<=608)?SW_SHOW:SW_HIDE);
}
static BOOL executeNames(HWND dlg){
    if(!previewNames(dlg,TRUE))return FALSE;
    if(MessageBoxW(dlg,L"Apply the new names shown in the preview?",L"Batch rename",
        MB_YESNO|MB_ICONQUESTION|MB_DEFBUTTON2)!=IDYES)return FALSE;
    Path from,to;
    // Recheck every source before the first move, after the confirmation prompt.
    for(int i=0;i<total;i++){
        Rename *p=plan+i;
        if(!p->change)continue;
        Entry *e=items+p->source;
        WIN32_FILE_ATTRIBUTE_DATA info;
        if(!full(from,p->source)||!destPath(to,p->target)||
           !GetFileAttributesExW(from,GetFileExInfoStandard,&info)||
           ((info.dwFileAttributes^e->attr)&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT))||
           CompareFileTime(&info.ftLastWriteTime,&e->time)||
           (((ULONGLONG)info.nFileSizeHigh<<32)|info.nFileSizeLow)!=e->bytes||
           (CompareStringOrdinal(p->target,-1,e->name,-1,TRUE)!=CSTR_EQUAL&&GetFileAttributesW(to)!=INVALID_FILE_ATTRIBUTES)){
            MessageBoxW(dlg,L"The folder has changed since the preview. No files were renamed. Check your selection and try again.",L"Batch rename",MB_ICONWARNING);
            return TRUE;
        }
    }
    for(int i=0;i<total;i++){
        Rename *p=plan+i;
        if(!p->change)continue;
        if(full(from,p->source)&&destPath(to,p->target)&&MoveFileW(from,to)){p->moved=TRUE;continue;}
        int failed=0;
        for(int k=i-1;k>=0;k--)if(plan[k].moved){
            if(!full(from,plan[k].source)||!destPath(to,plan[k].target)||!MoveFileW(to,from))failed++;
        }
        WCHAR msg[600];
        StringCchPrintfW(msg,LEN(msg),L"Could not rename %ls.\n%d changes could not be undone. Check the folder.",items[p->source].name,failed);
        MessageBoxW(dlg,msg,L"Renaming stopped",MB_ICONWARNING);
        return TRUE;
    }
    return TRUE;
}
static INT_PTR CALLBACK renameDialog(HWND dlg,UINT msg,WPARAM wp,LPARAM lp){
    HWND view=GetDlgItem(dlg,611);
    if(msg==WM_INITDIALOG){
        LPCWSTR modes[]={L"Number files",L"Find and replace",L"Add prefix and suffix",L"Lowercase",L"Uppercase",L"Remove characters",L"Insert text"};
        LPCWSTR parts[]={L"Name without extension",L"Extension only",L"Full name"};
        choices(dlg,601,modes,LEN(modes),0);choices(dlg,602,parts,LEN(parts),0);
        columns(view,L"Current name",L"New name",L"Status");
        SetDlgItemInt(dlg,608,1,FALSE);SetDlgItemInt(dlg,610,3,FALSE);
        SetDlgItemTextW(dlg,605,L"Photo_");
        ListView_SetItemCount(view,total);modeFields(dlg);previewNames(dlg,FALSE);return TRUE;
    }
    if(msg==WM_NOTIFY&&((NMHDR*)lp)->code==LVN_GETDISPINFOW){
        LVITEMW *v=&((NMLVDISPINFOW*)lp)->item;
        if(v->iItem>=0&&v->iItem<total&&(v->mask&LVIF_TEXT)){
            Rename *p=plan+v->iItem;
            LPCWSTR state=p->problem?p->problem:p->change?L"Ready":L"Unchanged";
            StringCchCopyW(v->pszText,v->cchTextMax,v->iSubItem==0?items[p->source].name:v->iSubItem==1?p->target:state);
        }
        return TRUE;
    }
    if(msg==WM_COMMAND){
        if(LOWORD(wp)==IDOK){if(executeNames(dlg))EndDialog(dlg,IDOK);return TRUE;}
        if(HIWORD(wp)==CBN_SELCHANGE||HIWORD(wp)==EN_CHANGE){
            if(LOWORD(wp)==601)modeFields(dlg);
            EnableWindow(GetDlgItem(dlg,IDOK),FALSE);SetTimer(dlg,1,100,NULL);return TRUE;
        }
    }
    if(msg==WM_TIMER){KillTimer(dlg,1);previewNames(dlg,FALSE);return TRUE;}
    if(msg==WM_CLOSE||(msg==WM_COMMAND&&LOWORD(wp)==IDCANCEL)){EndDialog(dlg,IDCANCEL);return TRUE;}
    return dialogColors(msg,wp);
}
static void bulkRename(void){
    if(!*folder||!ListView_GetSelectedCount(list))return;
    plan=calloc(ListView_GetSelectedCount(list),sizeof *plan);
    if(!plan){warn(L"Not enough memory for the preview.");return;}
    total=0;
    for(int i=selected();i>=0;i=ListView_GetNextItem(list,i,LVNI_SELECTED))plan[total++].source=i;
    modal=TRUE;
    INT_PTR result=DialogBoxW(app,MAKEINTRESOURCEW(402),mainWin,renameDialog);
    modal=FALSE;
    free(plan);plan=NULL;total=0;
    if(result==IDOK){if(treeShown)resetTree();navigate(folder,FALSE);}
    if(result==-1)warn(L"Could not open the rename window.");
}

static void renameItem(void){
    if(ListView_GetSelectedCount(list)>1)bulkRename();
    else if(*folder&&selected()>=0)ListView_EditLabel(list,selected());
}
static void openTerminal(BOOL powershell);
enum {CMD_HERE=0x7001, PS_HERE,RENAME_MANY};
static void addTerminals(HMENU menu){
    AppendMenuW(menu,MF_STRING,CMD_HERE,L"Open CMD here\tCtrl+Shift+C");
    AppendMenuW(menu,MF_STRING,PS_HERE,L"Open PowerShell here\tCtrl+Shift+P");
}
static void shellMenu(POINT pt,LPCSTR verb,BOOL background){
    IContextMenu *menu=NULL;
    if(FAILED(shellObject(&IID_IContextMenu,(void**)&menu,background))){
        if(background&&!verb){
            HMENU fallback=CreatePopupMenu();addViewMenu(fallback);if(*folder)addTerminals(fallback);
            UINT id=TrackPopupMenuEx(fallback,TPM_RETURNCMD|TPM_RIGHTBUTTON,pt.x,pt.y,mainWin,NULL);
            DestroyMenu(fallback);
            if(id&&!viewCommand(id))openTerminal(id==PS_HERE);
        }else warn(L"Windows could not display this menu.");
        return;
    }
    HMENU m=CreatePopupMenu();
    UINT flags=CMF_NORMAL|CMF_CANRENAME;
    if(GetKeyState(VK_SHIFT)<0)flags|=CMF_EXTENDEDVERBS;
    modal=TRUE;
    HRESULT hr=IContextMenu_QueryContextMenu(menu,m,0,1,0x6fff,flags);
    UINT cmd=0;
    if(!verb&&background){
        if(GetMenuItemCount(m)>0)AppendMenuW(m,MF_SEPARATOR,0,NULL);
        addViewMenu(m);
        if(GetMenuItemCount(m)>0)AppendMenuW(m,MF_SEPARATOR,0,NULL);
        if(*folder)addTerminals(m);
    }
    if(!verb&&!background){
        AppendMenuW(m,MF_SEPARATOR,0,NULL);addViewMenu(m);
    }
    if(!verb&&!background&&*folder&&ListView_GetSelectedCount(list)>1){
        AppendMenuW(m,MF_SEPARATOR,0,NULL);
        AppendMenuW(m,MF_STRING,RENAME_MANY,L"Batch rename…\tF2");
    }
    if(!verb&&(SUCCEEDED(hr)||background)){
        if(FAILED(IContextMenu_QueryInterface(menu,&IID_IContextMenu3,(void**)&cm3)))
            IContextMenu_QueryInterface(menu,&IID_IContextMenu2,(void**)&cm2);
        cmd=TrackPopupMenuEx(m,TPM_RETURNCMD|TPM_RIGHTBUTTON,pt.x,pt.y,mainWin,NULL);
        if(cm3){IContextMenu3_Release(cm3);cm3=NULL;}
        if(cm2){IContextMenu2_Release(cm2);cm2=NULL;}
    }
    if(!verb&&viewCommand(cmd))hr=S_OK;
    else if(cmd==RENAME_MANY)bulkRename();
    else if(cmd==CMD_HERE||cmd==PS_HERE)openTerminal(cmd==PS_HERE);
    else if(cmd||verb){
        char name[128]={0};
        if(cmd)IContextMenu_GetCommandString(menu,cmd-1,GCS_VERBA,NULL,name,sizeof name);
        if(!lstrcmpiA(name,"rename"))renameItem();
        else{
            CMINVOKECOMMANDINFOEX info={0};
            info.cbSize=sizeof info;info.hwnd=mainWin;info.nShow=SW_SHOWNORMAL;
            info.lpVerb=verb?verb:MAKEINTRESOURCEA(cmd-1);
            info.fMask=CMIC_MASK_PTINVOKE;info.ptInvoke=pt;
            if(!verb&&GetKeyState(VK_SHIFT)<0)info.fMask|=CMIC_MASK_SHIFT_DOWN;
            if(GetKeyState(VK_CONTROL)<0)info.fMask|=CMIC_MASK_CONTROL_DOWN;
            hr=IContextMenu_InvokeCommand(menu,(CMINVOKECOMMANDINFO*)&info);
            if(FAILED(hr)&&hr!=HRESULT_FROM_WIN32(ERROR_CANCELLED))warn(L"Windows could not complete this command.");
        }
    }
    modal=FALSE;DestroyMenu(m);IContextMenu_Release(menu);
}
static void openItem(int i){
    Path file;
    if(!full(file,i))return;
    if(items[i].attr&FILE_ATTRIBUTE_DIRECTORY)navigate(file,TRUE);
    else if((INT_PTR)ShellExecuteW(mainWin,NULL,file,NULL,folder,SW_SHOWNORMAL)<=32)
        warn(L"Could not open the file in its associated app.");
}
static void typed(void){
    Path input,expanded,path,base;
    GetWindowTextW(bar,input,CAP);StrTrimW(input,L" \"\t");
    if(!*input||!lstrcmpiW(input,PC)){navigate(L"",TRUE);return;}
    DWORD n=ExpandEnvironmentStringsW(input,expanded,CAP);
    if(!n||n>CAP)return;
    for(WCHAR *s=expanded;*s;s++)if(*s==L'/')*s=L'\\';
    if(wcslen(expanded)==2&&expanded[1]==L':')StringCchCatW(expanded,CAP,L"\\");
    if(*folder&&PathIsRelativeW(expanded)){
        if(FAILED(StringCchPrintfW(base,CAP,L"%ls\\%ls",folder,expanded)))return;
    }else copy(base,expanded);
    n=GetFullPathNameW(base,CAP,path,NULL);
    if(n&&n<CAP&&PathIsDirectoryW(path))navigate(path,TRUE);
    else warn(L"Enter a folder path such as C:\\ or %USERPROFILE%.");
}
static void pin(int i){
    if(i<0){
        if(!*folder)return;
        if(fcount==LIMIT){warn(L"The bar already has 64 favorites.");return;}
        copy(favorites[fcount],folder);fcount++;
    }else{
        fcount--;
        memmove(favorites+i,favorites+i+1,(fcount-i)*sizeof(Path));
    }
    prefs();layout();
}
static HBITMAP wall;
static int strength=35;
static Path wallConfig,wallPath;
static void storeWall(void){
    FILE *file=_wfopen(wallConfig,L"wb");
    if(!file){warn(L"Could not write background preferences in this folder.");return;}
    BOOL ok=fwrite(&strength,sizeof strength,1,file)==1&&
        fwrite(wallPath,sizeof(WCHAR),wcslen(wallPath)+1,file)==wcslen(wallPath)+1;
    if(fclose(file)||!ok)warn(L"Could not save background settings.");
}
static void loadWall(void){
    copy(wallConfig,config);PathRemoveFileSpecW(wallConfig);
    StringCchCatW(wallConfig,CAP,L"\\AI_Slop_FM.fundo");
    FILE *file=_wfopen(wallConfig,L"rb");
    if(!file)return;
    if(fread(&strength,sizeof strength,1,file)==1&&strength>=15&&strength<=60){
        size_t n=fread(wallPath,sizeof(WCHAR),CAP-1,file);
        wallPath[n]=0;
        if(n&&*wallPath&&!PathIsRelativeW(wallPath)&&!PathIsUNCW(wallPath))
            wall=decodeImage(wallPath,2560);
    }else strength=35;
    fclose(file);
}
static void drawWall(void){

    LVBKIMAGEW bgImage={0};
    if(wall){
        BITMAP original;
        if(!GetObjectW(wall,sizeof original,&original))return;
        int w=original.bmWidth,h=original.bmHeight;
        DWORD *data=NULL;
        bgImage.hbm=surface(w,h,&data);
        if(!bgImage.hbm)return;
        HDC src=CreateCompatibleDC(NULL),dst=CreateCompatibleDC(NULL);
        HGDIOBJ a=SelectObject(src,wall),b=SelectObject(dst,bgImage.hbm);
        BitBlt(dst,0,0,w,h,src,0,0,SRCCOPY);
        SelectObject(src,a);SelectObject(dst,b);DeleteDC(src);DeleteDC(dst);
        GdiFlush();
        for(size_t i=0;i<(size_t)w*h;i++){
            DWORD p=data[i],k=(DWORD)strength;
            DWORD red=(((p>>16)&255)*k+30*(100-k))/100;
            DWORD green=(((p>>8)&255)*k+32*(100-k))/100;
            DWORD blue=((p&255)*k+35*(100-k))/100;
            data[i]=0xff000000u|(red<<16)|(green<<8)|blue;
        }
        bgImage.ulFlags=LVBKIF_SOURCE_HBITMAP|LVBKIF_STYLE_TILE;
    }else bgImage.ulFlags=LVBKIF_SOURCE_NONE;
    if(!SendMessageW(list,LVM_SETBKIMAGEW,0,(LPARAM)&bgImage)&&bgImage.hbm)DeleteObject(bgImage.hbm);
    InvalidateRect(list,NULL,TRUE);
}
static int popupAt(HMENU menu,int id){
    RECT r;GetWindowRect(buttons[id],&r);
    int choice=TrackPopupMenu(menu,TPM_RETURNCMD|(id==QUICK?TPM_LEFTALIGN:TPM_RIGHTALIGN),id==QUICK?r.left:r.right,r.bottom,0,mainWin,NULL);
    DestroyMenu(menu);
    return choice;
}
static void wallpaper(void){
    HMENU m=CreatePopupMenu();
    AppendMenuW(m,MF_STRING,1,L"Choose a background image…");
    AppendMenuW(m,MF_STRING|(!wall&&!light?MF_CHECKED:0),2,L"Dark background");
    AppendMenuW(m,MF_STRING|(light?MF_CHECKED:0),6,L"Light gray background");
    AppendMenuW(m,MF_SEPARATOR,0,NULL);
    int levels[]={20,35,50};
    LPCWSTR names[]={L"Subtle",L"Normal",L"Strong"};
    for(int i=0;i<3;i++)
        AppendMenuW(m,MF_STRING|(!wall?MF_GRAYED:strength==levels[i]?MF_CHECKED:0),3+i,names[i]);
    int action=popupAt(m,WALL);
    if(!action)return;
    if(action==1){
        Path path=L"";
        OPENFILENAMEW dialog={0};
        dialog.lStructSize=sizeof dialog;dialog.hwndOwner=mainWin;
        dialog.lpstrFilter=L"Images\0*.jpg;*.jpeg;*.png;*.bmp;*.tif;*.tiff;*.webp\0All files\0*.*\0";
        dialog.lpstrTitle=L"Choose a folder background";
        dialog.lpstrFile=path;dialog.nMaxFile=CAP;
        dialog.Flags=OFN_FILEMUSTEXIST|OFN_NOCHANGEDIR|OFN_EXPLORER;
        if(!GetOpenFileNameW(&dialog))return;
        if(PathIsUNCW(path)){warn(L"Choose an image on a local drive.");return;}
        HBITMAP image=decodeImage(path,2560);
        if(!image){warn(L"Could not open this image. Try a JPEG or PNG.");return;}
        if(wall)DeleteObject(wall);
        wall=image;copy(wallPath,path);
    }else if(action==2||action==6){
        if(wall)DeleteObject(wall);
        wall=NULL;wallPath[0]=0;
    }else strength=levels[action-3];
    light=action==6;fileColors(list);drawWall();storeWall();prefs();InvalidateRect(buttons[WALL],NULL,TRUE);
}

// Supply the directory separately from the command. Never concatenate a path into shell code.
static void openTerminal(BOOL powershell){
    if(!*folder){warn(L"Open a folder or drive to start a terminal.");return;}
    Path exe,cmd;
    UINT n=GetSystemDirectoryW(exe,CAP);
    if(!n||n>=CAP)return;
    BOOL network=PathIsUNCW(folder);
    LPCWSTR start=network?NULL:folder;
    LPCWSTR args=powershell?L"-NoLogo -NoProfile -NoExit":L"/D";
    if(network)args=powershell?
        L"-NoLogo -NoProfile -NoExit -Command \"Set-Location -LiteralPath $env:AI_SLOP_FM_UNC\"":
        L"/D /V:OFF /K pushd \"%AI_SLOP_FM_UNC%\"";
    if(FAILED(StringCchCatW(exe,CAP,powershell?L"\\WindowsPowerShell\\v1.0\\powershell.exe":L"\\cmd.exe"))||
       FAILED(StringCchPrintfW(cmd,CAP,L"\"%ls\" %ls",exe,args)))return;
    STARTUPINFOW si={0};PROCESS_INFORMATION pi={0};si.cb=sizeof si;
    Path prev;
    if(network){
        DWORD size=GetEnvironmentVariableW(L"AI_SLOP_FM_UNC",prev,CAP);
        if(!size)*prev=0;
        if(size>=CAP||!SetEnvironmentVariableW(L"AI_SLOP_FM_UNC",folder)){
            warn(L"Could not prepare the network path.");return;
        }
    }
    BOOL ok=CreateProcessW(exe,cmd,NULL,NULL,FALSE,CREATE_NEW_CONSOLE,NULL,start,&si,&pi);
    if(network)SetEnvironmentVariableW(L"AI_SLOP_FM_UNC",*prev?prev:NULL);
    if(ok){CloseHandle(pi.hThread);CloseHandle(pi.hProcess);}
    else warn(L"Could not start a terminal in this folder.");
}
static void terminalMenu(void){
    HMENU m=CreatePopupMenu();
    addTerminals(m);
    int action=popupAt(m,TERMINAL);
    if(action)openTerminal(action==PS_HERE);
}

#define SITE L"https://github.com/BrunoMaiaGiordano/AI-Slop-FM"
static INT_PTR CALLBACK aboutDialog(HWND dlg,UINT msg,WPARAM wp,LPARAM lp){
    (void)lp;
    if(msg==WM_INITDIALOG){
        BOOL dark=TRUE;DwmSetWindowAttribute(dlg,20,&dark,sizeof dark);
        return TRUE;
    }
    if(msg==WM_COMMAND&&LOWORD(wp)==701){
        if((INT_PTR)ShellExecuteW(dlg,L"open",SITE,NULL,NULL,SW_SHOWNORMAL)<=32)warn(L"Could not open the website.");
        return TRUE;
    }
    if(msg==WM_CLOSE||(msg==WM_COMMAND&&(LOWORD(wp)==IDOK||LOWORD(wp)==IDCANCEL))){
        EndDialog(dlg,0);return TRUE;
    }
    return dialogColors(msg,wp);
}
static void showAbout(void){DialogBoxW(app,MAKEINTRESOURCEW(403),mainWin,aboutDialog);}
static void quickAccess(void){
    HMENU menu=CreatePopupMenu();
    static const KNOWNFOLDERID *ids[]={&FOLDERID_Desktop,&FOLDERID_Downloads,&FOLDERID_Documents,&FOLDERID_Pictures,&FOLDERID_Music,&FOLDERID_Videos};
    static LPCWSTR names[]={L"Desktop",L"Downloads",L"Documents",L"Images",L"Music",L"Videos"};
    AppendMenuW(menu,MF_DISABLED,0,L"Quick Access");
    for(size_t i=0;i<LEN(ids);i++)AppendMenuW(menu,MF_STRING,i+1,names[i]);
    if(fcount)AppendMenuW(menu,MF_DISABLED,0,L"Pinned");
    for(int i=0;i<fcount;i++)AppendMenuW(menu,MF_STRING,100+i,favorites[i]);
    int visits[6],n=0;
    for(int i=pos-1;i>=0&&n<6;i--){
        if(!*history[i]||!lstrcmpiW(history[i],folder))continue;
        int j=0;while(j<n&&lstrcmpiW(history[i],history[visits[j]]))j++;
        if(j<n)continue;
        if(!n)AppendMenuW(menu,MF_DISABLED,0,L"Recent in this tab");
        visits[n]=i;AppendMenuW(menu,MF_STRING,200+n,history[i]);n++;
    }
    AppendMenuW(menu,MF_SEPARATOR,0,NULL);
    AppendMenuW(menu,MF_STRING,500,L"About AI Slop FM\tF1");
    int id=popupAt(menu,QUICK);
    if(id==500){showAbout();return;}
    if(id>=200&&id<200+n)navigate(history[visits[id-200]],TRUE);
    else if(id>=100&&id<100+fcount)navigate(favorites[id-100],TRUE);
    else if(id>0&&id<=(int)LEN(ids)){
        PWSTR p=NULL;
        if(SUCCEEDED(SHGetKnownFolderPath(ids[id-1],0,NULL,&p))){navigate(p,TRUE);CoTaskMemFree(p);}
        else warn(L"Folder unavailable.");
    }
}

static void command(int id){
    Path up;
    if(id>=FIRST&&id<FIRST+fcount){navigate(favorites[id-FIRST],TRUE);return;}
    switch(id){
    case BACK:case FORWARD:{
        int target=pos+(id==BACK?-1:1);
        if(target>=0&&target<=last&&navigate(history[target],FALSE)){pos=target;layout();}
        break;}
    case NEW_TAB:newPage(folder);break;
    case TREE_BTN:
        treeShown=!treeShown;
        if(treeShown){resetTree();followTree();}
        layout();break;
    case SEARCH_BTN:{
        modal=TRUE;
        INT_PTR result=DialogBoxW(app,MAKEINTRESOURCEW(401),mainWin,searchDialog);
        modal=FALSE;
        if(result==IDOK)revealFile(matchFolder,matchName);
        if(result==-1)warn(L"Could not open Search.");
        break;}
    case HOME:navigate(L"",TRUE);break;
    case UP:copy(up,folder);if(PathIsRootW(up)||!PathRemoveFileSpecW(up))up[0]=0;navigate(up,TRUE);break;
    case REFRESH:if(treeShown)resetTree();navigate(folder,FALSE);break;
    case CONTROL:{
        WCHAR path[MAX_PATH];
        GetSystemDirectoryW(path,MAX_PATH);PathAppendW(path,L"control.exe");
        if((INT_PTR)ShellExecuteW(mainWin,L"open",path,NULL,NULL,SW_SHOW)<=32)warn(L"Could not open Control Panel.");
        break;}
    case WALL:wallpaper();break;
    case TERMINAL:terminalMenu();break;
    case FAV:pin(favorite());break;
    case HIDDEN:hidden=!hidden;if(treeShown)resetTree();prefs();navigate(folder,FALSE);break;
    case QUICK:quickAccess();break;
    case ABOUT:showAbout();break;
    case MODE:{
        HMENU m=CreatePopupMenu();addSizes(m,TRUE);
        RECT rc;GetWindowRect(buttons[MODE],&rc);
        int pick=TrackPopupMenu(GetSubMenu(m,0),TPM_RETURNCMD|TPM_RIGHTALIGN,rc.right,rc.bottom,0,mainWin,NULL);
        DestroyMenu(m);if(pick)viewCommand(pick);break;
    }
    case MORE:{
        HMENU m=CreatePopupMenu();RECT r;GetWindowRect(buttons[MORE],&r);
        for(int i=shown;i<fcount;i++)AppendMenuW(m,MF_STRING,FIRST+i,favorites[i]);
        int k=TrackPopupMenu(m,TPM_RETURNCMD|TPM_RIGHTALIGN,r.right,r.bottom,0,mainWin,NULL);
        DestroyMenu(m);
        if(k)command(k);
        break;}
    }
}
static void fill(HDC dc,RECT r,COLORREF color){
    SetDCBrushColor(dc,color);FillRect(dc,&r,GetStockObject(DC_BRUSH));
}
static void pill(HDC dc,RECT r,COLORREF color,int radius){
    SelectObject(dc,GetStockObject(NULL_PEN));SelectObject(dc,GetStockObject(DC_BRUSH));
    SetDCBrushColor(dc,color);RoundRect(dc,r.left,r.top,r.right,r.bottom,px(radius),px(radius));
}
static void text(HDC dc,RECT r,LPCWSTR s,COLORREF color,HFONT f,UINT flags){
    SelectObject(dc,f);SetTextColor(dc,color);SetBkMode(dc,TRANSPARENT);
    DrawTextW(dc,s,-1,&r,flags|DT_NOPREFIX|DT_END_ELLIPSIS);
}
static BOOL active(int id){
    return (id==TREE_BTN&&treeShown)||(id==WALL&&wall)||(id==HIDDEN&&hidden)||(id==FAV&&favorite()>=0)
        ||(id>=FIRST&&id-FIRST==favorite());
}
static void drawButton(DRAWITEMSTRUCT *d){
    int id=d->CtlID;
    HDC dc=d->hDC;RECT r=d->rcItem;
    int saved=SaveDC(dc);
    fill(dc,r,BG);
    if(d->hwndItem==tabs){
        int i=(int)d->itemID;
        if(i>=0&&i<pageCount){
            LPCWSTR path=i==activePage?folder:pages[i]->trail[pages[i]->at];
            InflateRect(&r,-1,0);
            pill(dc,r,i==activePage?RGB(68,76,89):RGB(49,52,58),10);
            RECT close=r;close.left=r.right-px(23);
            text(dc,close,L"×",MUTED,font,DT_CENTER|DT_SINGLELINE|DT_VCENTER);
            r.left+=px(8);r.right=close.left;
            text(dc,r,*path?leaf(path):PC,INK,small,DT_LEFT|DT_SINGLELINE|DT_VCENTER);
        }
        RestoreDC(dc,saved);return;
    }
    BOOL on=active(id),hot=(SendMessageW(d->hwndItem,BM_GETSTATE,0,0)&BST_HOT)!=0;
    if(on||hot||d->itemState&ODS_SELECTED){
        InflateRect(&r,-1,-1);
        pill(dc,r,on?RGB(50,76,101):RGB(67,71,77),12);
    }
    if(id==QUICK){
        DrawIconEx(dc,px(5),px(4),icons[7],px(16),px(16),0,NULL,DI_NORMAL);
        r.left=px(26);text(dc,r,L"Quick Access  ▾",INK,small,DT_VCENTER|DT_SINGLELINE);
    }else if(id==MORE||id==NEW_TAB)text(dc,r,id==MORE?L"»":L"+",INK,font,DT_CENTER|DT_VCENTER|DT_SINGLELINE);
    else{
        if(id==ABOUT){
            int n=px(39);DrawIconEx(dc,(r.right-n)/2,(r.bottom-n)/2,logo,n,n,0,NULL,DI_NORMAL);
            RestoreDC(dc,saved);return;
        }
        int size=px(id>=FIRST?16:20),x=id>=FIRST?px(7):(d->rcItem.right-size)/2;
        int icon=id>=FIRST?0:id==MODE&&details?27:id==WALL?29:id==TERMINAL?31:id==TREE_BTN?30:id==SEARCH_BTN?28:id;
        if(id>=FIRST){
            LPCWSTR s=leaf(favorites[id-FIRST]);
            if(!lstrcmpiW(s,L"Pictures"))icon=24;
            if(!lstrcmpiW(s,L"Downloads"))icon=23;
            if(!lstrcmpiW(s,L"Documents"))icon=25;
            if(!lstrcmpiW(s,L"Desktop"))icon=26;
            r.left=px(28);r.right-=px(5);
            text(dc,r,s,on?ACCENT:INK,small,DT_VCENTER|DT_SINGLELINE);
        }
        int y=(d->rcItem.bottom-size)/2;
        if(id<=SEARCH_BTN){
            static LPCWSTR names[]={L"",L"Back",L"Forward",L"Up",L"Home",L"Refresh",L"Control",L"Pin",L"Hidden",L"Access",L"View",L"Theme",L"Terminal",L"Tree",L"Search"};

            y=px(3);r.top=px(23);
            text(dc,r,id==FAV&&on?L"Unpin":names[id],d->itemState&ODS_DISABLED?MUTED:INK,small,DT_CENTER|DT_VCENTER|DT_SINGLELINE);
        }
        if(d->itemState&ODS_DISABLED)DrawStateW(dc,NULL,NULL,(LPARAM)icons[icon],0,x,y,size,size,DST_ICON|DSS_DISABLED);
        else DrawIconEx(dc,x,y,icons[icon],size,size,0,NULL,DI_NORMAL);
    }
    if(d->itemState&ODS_FOCUS)DrawFocusRect(dc,&r);
    RestoreDC(dc,saved);
}
static void tool(int id,LPCWSTR name,BOOL add){
    TOOLINFOW t={0};t.cbSize=sizeof t;t.hwnd=mainWin;t.uFlags=TTF_IDISHWND|TTF_SUBCLASS;
    t.uId=(UINT_PTR)buttons[id];t.lpszText=(WCHAR*)name;
    SendMessageW(tip,add?TTM_ADDTOOLW:TTM_UPDATETIPTEXTW,0,(LPARAM)&t);
}
static void makeButton(int id,LPCWSTR name){
    buttons[id]=CreateWindowW(L"BUTTON",name,WS_CHILD|BS_OWNERDRAW,0,0,1,1,mainWin,(HMENU)(INT_PTR)id,app,NULL);
    tool(id,name,TRUE);
}
static void place(int id,int x,int y,int w,int h){
    MoveWindow(buttons[id],x,y,w,h,TRUE);ShowWindow(buttons[id],SW_SHOWNOACTIVATE);
    InvalidateRect(buttons[id],NULL,TRUE);
}
static void layout(void){
    if(!list||!tree||!tabs)return;
    RECT r;GetClientRect(mainWin,&r);int w=r.right,h=r.bottom;
    int b=px(30),y=px(2),cell=px(55);
    for(int i=BACK;i<=REFRESH;i++)place(i,px(3)+(i-1)*cell,y,cell,px(43));
    int right=w-px(52);
    for(int i=SEARCH_BTN;i>=CONTROL;i--){
        if(i==QUICK)continue;
        right-=cell;place(i,right,y,cell,px(43));
    }
    place(QUICK,px(5),px(48),px(124),px(25));
    place(ABOUT,w-px(50),y,px(47),px(43));
    EnableWindow(buttons[BACK],pos>0);EnableWindow(buttons[FORWARD],pos<last);
    EnableWindow(buttons[TERMINAL],!!*folder);
    EnableWindow(buttons[UP],!!*folder);EnableWindow(buttons[FAV],!!*folder);
    MoveWindow(bar,5*cell+px(16),px(14),max(1,w-13*cell-px(82)),px(21),TRUE);
    HDC dc=GetDC(mainWin);HFONT old=SelectObject(dc,small);
    int x=px(135);shown=0;
    for(int i=0;i<fcount;i++){
        if(!buttons[FIRST+i])makeButton(FIRST+i,favorites[i]);
        SetWindowTextW(buttons[FIRST+i],favorites[i]);tool(FIRST+i,favorites[i],FALSE);
        LPCWSTR s=leaf(favorites[i]);SIZE z;
        GetTextExtentPoint32W(dc,s,lstrlenW(s),&z);
        int width=min(px(175),z.cx+px(39));
        if(x+width>w-px(72))break;
        place(FIRST+i,x,px(48),width,px(25));x+=width+px(2);shown++;
    }
    SelectObject(dc,old);ReleaseDC(mainWin,dc);
    for(int i=shown;i<LIMIT&&buttons[FIRST+i];i++)ShowWindow(buttons[FIRST+i],SW_HIDE);
    place(NEW_TAB,w-px(36),px(48),b,px(25));
    if(shown<fcount)place(MORE,w-px(68),px(48),b,px(25));else ShowWindow(buttons[MORE],SW_HIDE);

    int top=contentTop(),left=treeShown?min(px(220),w/4):0;
    if(pageCount>1){
        TabCtrl_SetItemSize(tabs,min(px(188),max(px(108),(w-px(15))/pageCount)),px(23));
        MoveWindow(tabs,px(3),px(75),w-px(6),px(28),TRUE);
    }
    ShowWindow(tabs,pageCount>1?SW_SHOWNA:SW_HIDE);
    if(left)MoveWindow(tree,0,top,left,max(1,h-top),TRUE);
    ShowWindow(tree,treeShown?SW_SHOWNA:SW_HIDE);
    MoveWindow(list,left,top,max(1,w-left),max(1,h-top),TRUE);

    if(details)ListView_SetColumnWidth(list,0,max(px(125),w-left-px(284)));
    InvalidateRect(mainWin,NULL,TRUE);
}
static void paint(void){
    PAINTSTRUCT ps;HDC dc=BeginPaint(mainWin,&ps);
    RECT r;GetClientRect(mainWin,&r);
    pill(dc,(RECT){px(6)+5*px(55),px(8),r.right-px(56)-8*px(55),px(39)},FIELD,28);
    if(!fcount)text(dc,(RECT){px(140),px(51),r.right,px(75)},L"Press Ctrl+D to add a folder to favorites",MUTED,small,DT_SINGLELINE);
    fill(dc,(RECT){0,px(75),r.right,px(76)},RGB(65,68,75));

    EndPaint(mainWin,&ps);
}
static void display(LVITEMW *v){
    if(v->iItem<0||v->iItem>=count)return;
    Entry *e=items+v->iItem;
    if(v->mask&LVIF_IMAGE)v->iImage=iconFor(v->iItem);
    if(!(v->mask&LVIF_TEXT)||!v->pszText)return;
    *v->pszText=0;
    if(!v->iSubItem)StringCchCopyW(v->pszText,v->cchTextMax,e->name);
    else if(v->iSubItem==1&&!(e->attr&FILE_ATTRIBUTE_DIRECTORY))StrFormatByteSizeW(e->bytes,v->pszText,v->cchTextMax);
    else if(v->iSubItem==2&&*folder){
        SYSTEMTIME t;FILETIME local;
        if(FileTimeToLocalFileTime(&e->time,&local)&&FileTimeToSystemTime(&local,&t))
            StringCchPrintfW(v->pszText,v->cchTextMax,L"%04u-%02u-%02u  %02u:%02u",t.wYear,t.wMonth,t.wDay,t.wHour,t.wMinute);
    }
}
static LRESULT notify(NMHDR *hdr){
    if(tree&&hdr->hwndFrom==tree)return treeEvent((NMTREEVIEWW*)hdr);
    if(tabs&&hdr->hwndFrom==tabs&&hdr->code==TCN_SELCHANGE){switchPage(TabCtrl_GetCurSel(tabs));return 0;}
    if(hdr->hwndFrom!=list)return 0;
    NM_LISTVIEW *a=(NM_LISTVIEW*)hdr;
    LVITEMW *v=&((NMLVDISPINFOW*)hdr)->item;
    switch(hdr->code){
    case LVN_GETDISPINFOW:display(v);break;
    case LVN_ITEMCHANGED:case LVN_ODSTATECHANGED:break;
    case LVN_BEGINDRAG:startDrag();break;
    case NM_DBLCLK:
        if(a->iItem>=0&&a->iItem<count){
            Path dest;
            if(GetKeyState(VK_CONTROL)<0&&(items[a->iItem].attr&FILE_ATTRIBUTE_DIRECTORY)&&full(dest,a->iItem))newPage(dest);
            else openItem(a->iItem);
        }
        break;
    case LVN_BEGINLABELEDITW:return !*folder;
    case LVN_ENDLABELEDITW:{
        Path src,dst;
        if(!v->pszText||!*v->pszText||!full(src,v->iItem))return FALSE;
        if(wcspbrk(v->pszText,L"\\/:*?\"<>|")||!lstrcmpW(v->pszText,L".")||!lstrcmpW(v->pszText,L".."))return FALSE;
        copy(dst,src);
        WCHAR *s=PathFindFileNameW(dst);
        if(FAILED(StringCchCopyW(s,CAP-(s-dst),v->pszText))||!MoveFileW(src,dst)){
            warn(L"Could not rename the item. Check its name and permissions.");return FALSE;
        }
        PostMessageW(mainWin,RELOAD,0,0);return TRUE;}
    case LVN_ODFINDITEMW:{
        NMLVFINDITEMW *q=(NMLVFINDITEMW*)hdr;
        if(q->lvfi.flags&LVFI_STRING)for(int i=0;i<count;i++){
            int k=(i+max(q->iStart,0))%count;
            if(StrStrIW(items[k].name,q->lvfi.psz)==items[k].name)return k;
        }
        return -1;}
    case NM_CUSTOMDRAW:{
        NMLVCUSTOMDRAW *d=(NMLVCUSTOMDRAW*)hdr;
        if(d->nmcd.dwDrawStage==CDDS_PREPAINT)return CDRF_NOTIFYITEMDRAW;
        if(d->nmcd.dwDrawStage==CDDS_ITEMPREPAINT&&d->nmcd.dwItemSpec<(DWORD_PTR)count)
            d->clrText=(items[d->nmcd.dwItemSpec].attr&FILE_ATTRIBUTE_HIDDEN)?
                (light?RGB(90,90,90):MUTED):(light?RGB(25,25,25):INK);
        return CDRF_DODEFAULT;}
    }
    return 0;
}
static void context(HWND from,POINT pt){
    int id=GetDlgCtrlID(from);
    if(id>=FIRST&&id<FIRST+fcount){
        HMENU m=CreatePopupMenu();
        AppendMenuW(m,MF_STRING,1,L"Remove from favorites");
        if(TrackPopupMenu(m,TPM_RETURNCMD,pt.x,pt.y,0,mainWin,NULL))pin(id-FIRST);
        DestroyMenu(m);return;
    }
    if(from!=list)return;
    BOOL blank=FALSE;
    if(pt.x==-1&&pt.y==-1){
        RECT r={0};int i=selected();
        if(i>=0)ListView_GetItemRect(list,i,&r,LVIR_BOUNDS);else blank=TRUE;
        pt=(POINT){r.left+12,r.top+12};ClientToScreen(list,&pt);
    }else{
        LVHITTESTINFO hit={0};hit.pt=pt;ScreenToClient(list,&hit.pt);
        int i=ListView_HitTest(list,&hit);blank=i<0;
        if(i>=0&&!ListView_GetItemState(list,i,LVIS_SELECTED)){
            ListView_SetItemState(list,-1,0,LVIS_SELECTED);
            ListView_SetItemState(list,i,LVIS_SELECTED|LVIS_FOCUSED,LVIS_SELECTED|LVIS_FOCUSED);
        }
    }
    shellMenu(pt,NULL,blank);
}
static BOOL keys(MSG *msg){
    if((msg->message!=WM_KEYDOWN&&msg->message!=WM_SYSKEYDOWN)||ListView_GetEditControl(list))return FALSE;
    int k=(int)msg->wParam;BOOL ctrl=GetKeyState(VK_CONTROL)<0,alt=GetKeyState(VK_MENU)<0;
    if(ctrl&&k=='T'){newPage(folder);return TRUE;}
    if(ctrl&&k=='W'){closePage(activePage);return TRUE;}
    if(ctrl&&k==VK_TAB&&pageCount){switchPage((activePage+(GetKeyState(VK_SHIFT)<0?-1:1)+pageCount)%pageCount);return TRUE;}
    if(k==VK_F1){showAbout();return TRUE;}
    if(k==VK_F9){command(TREE_BTN);return TRUE;}
    if(ctrl&&k=='F'){command(SEARCH_BTN);return TRUE;}
    if(GetFocus()==tree&&!ctrl&&!alt)return FALSE;
    if(ctrl&&GetKeyState(VK_SHIFT)<0&&(k=='C'||k=='P')){
        openTerminal(k=='P');return TRUE;
    }
    if((ctrl&&k=='L')||(alt&&k=='D')){SetFocus(bar);SendMessageW(bar,EM_SETSEL,0,-1);return TRUE;}
    if(alt&&(k==VK_LEFT||k==VK_RIGHT||k==VK_UP||k=='P')){
        command(k==VK_LEFT?BACK:k==VK_RIGHT?FORWARD:k==VK_UP?UP:QUICK);return TRUE;
    }
    if(GetFocus()==bar){
        if(k==VK_RETURN)typed();
        else if(k==VK_ESCAPE){address();SetFocus(list);}
        else return FALSE;
        return TRUE;
    }
    if(ctrl&&GetKeyState(VK_SHIFT)<0&&k>='1'&&k<='4'){
        const int levels[]={9,5,2,0};sizeView(list,levels[k-'1']);return TRUE;
    }
    if(ctrl&&k=='D')command(FAV);
    else if(ctrl&&k=='H')command(HIDDEN);
    else if(ctrl&&k=='1')viewCommand(details?SIZE_BASE+zoom:SHOW_DETAILS);
    else if(k==VK_F5)command(REFRESH);
    else if(k==VK_BACK)command(UP);
    else if(k==VK_F2)renameItem();
    else if(ctrl&&k=='A'){ListView_SetItemState(list,-1,LVIS_SELECTED,LVIS_SELECTED);}
    else if(alt&&k==VK_RETURN&&selected()>=0)shellMenu(msg->pt,"properties",FALSE);
    else if(k==VK_RETURN)openItem(selected());
    else if(ctrl&&k=='V'&&*folder)shellMenu(msg->pt,"paste",TRUE);
    else if(selected()>=0&&(k==VK_DELETE||(ctrl&&(k=='C'||k=='X'))))
        shellMenu(msg->pt,k==VK_DELETE?"delete":k=='C'?"copy":"cut",FALSE);
    else return FALSE;
    return TRUE;
}
static HIMAGELIST images(int n){
    HIMAGELIST im=ImageList_Create(n,n,ILC_COLOR32,28,16);
    for(int i=0;i<28;i++){
        HICON h=LoadImageW(app,MAKEINTRESOURCEW(100+i),IMAGE_ICON,n,n,LR_DEFAULTCOLOR);
        ImageList_AddIcon(im,h?h:icons[0]);
        if(h)DestroyIcon(h);
    }
    return im;
}
static void init(void){
    HDC dc=GetDC(mainWin);dpi=GetDeviceCaps(dc,LOGPIXELSY);ReleaseDC(mainWin,dc);
    font=CreateFontW(-px(14),0,0,0,FW_NORMAL,0,0,0,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Segoe UI");
    small=CreateFontW(-px(13),0,0,0,FW_NORMAL,0,0,0,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Segoe UI");
    for(int i=0;i<32;i++){
        int size=px(i>=11&&i<=22?64:20);
        icons[i]=LoadImageW(app,MAKEINTRESOURCEW(100+i),IMAGE_ICON,size,size,0);
    }
    BOOL dark=TRUE;
    if(FAILED(DwmSetWindowAttribute(mainWin,20,&dark,sizeof dark)))
        DwmSetWindowAttribute(mainWin,19,&dark,sizeof dark);
    logo=LoadImageW(app,MAKEINTRESOURCEW(10),IMAGE_ICON,px(40),px(40),0);
    loadPrefs();loadWall();
    tip=CreateWindowExW(WS_EX_TOPMOST,TOOLTIPS_CLASSW,NULL,WS_POPUP|TTS_ALWAYSTIP|TTS_NOPREFIX,0,0,0,0,mainWin,NULL,app,NULL);
    for(int i=1;i<=ABOUT;i++)makeButton(i,labels[i]);
    bar=CreateWindowW(L"EDIT",NULL,WS_VISIBLE|WS_CHILD|ES_AUTOHSCROLL,0,0,0,0,mainWin,NULL,app,NULL);
    SendMessageW(bar,WM_SETFONT,(WPARAM)font,TRUE);SendMessageW(bar,EM_LIMITTEXT,CAP-1,0);
    SHAutoComplete(bar,SHACF_FILESYS_DIRS);
    list=CreateWindowW(WC_LISTVIEWW,NULL,WS_VISIBLE|WS_CHILD|LVS_OWNERDATA|LVS_EDITLABELS|LVS_SHOWSELALWAYS|LVS_AUTOARRANGE|(details?LVS_REPORT:LVS_ICON),0,0,1,1,mainWin,(HMENU)200,app,NULL);
    SendMessageW(list,WM_SETFONT,(WPARAM)small,TRUE);
    tabs=CreateWindowW(WC_TABCONTROLW,NULL,WS_CHILD|TCS_OWNERDRAWFIXED|TCS_FIXEDWIDTH|TCS_FOCUSNEVER|TCS_BUTTONS,
        0,0,1,1,mainWin,(HMENU)202,app,NULL);
    SendMessageW(tabs,WM_SETFONT,(WPARAM)small,TRUE);
    SetWindowSubclass(tabs,tabProc,1,0);
    tree=CreateWindowW(WC_TREEVIEWW,NULL,WS_CHILD|TVS_HASBUTTONS|TVS_HASLINES|TVS_LINESATROOT|TVS_SHOWSELALWAYS|TVS_DISABLEDRAGDROP,
        0,0,1,1,mainWin,(HMENU)201,app,NULL);
    SendMessageW(tree,WM_SETFONT,(WPARAM)small,TRUE);
    treeImages=images(px(16));TreeView_SetImageList(tree,treeImages,TVSIL_NORMAL);
    TreeView_SetBkColor(tree,BG);TreeView_SetTextColor(tree,INK);TreeView_SetItemHeight(tree,px(23));
    fileColors(list);
    ListView_SetExtendedListViewStyle(list,LVS_EX_DOUBLEBUFFER|LVS_EX_FULLROWSELECT|LVS_EX_LABELTIP);
    thumbEdge=min(256,px(edges[zoom]));
    SetWindowSubclass(list,zoomProc,2,0);
    ListView_SetImageList(list,images(thumbEdge),LVSIL_NORMAL);
    ListView_SetImageList(list,images(px(16)),LVSIL_SMALL);
    ListView_SetIconSpacing(list,max(px(104),thumbEdge+px(38)),thumbEdge+px(52));
    LPCWSTR names[]={L"Name",L"Size",L"Modified"};
    for(int i=0;i<3;i++){
        LVCOLUMNW col={0};col.mask=LVCF_TEXT|LVCF_WIDTH|LVCF_SUBITEM;
        col.pszText=(WCHAR*)names[i];col.cx=px(i==1?96:158);col.iSubItem=i;
        ListView_InsertColumn(list,i,&col);
    }
    SetWindowTheme(ListView_GetHeader(list),L"DarkMode_Explorer",NULL);
    if(wall)drawWall();
    SetTimer(mainWin,2,750,NULL);
}
static LRESULT CALLBACK window(HWND w,UINT msg,WPARAM wp,LPARAM lp){
    switch(msg){
    case WM_CREATE:mainWin=w;init();return list&&bar&&tree&&tabs?0:-1;
    case WM_GETMINMAXINFO:((MINMAXINFO*)lp)->ptMinTrackSize=(POINT){px(990),px(390)};return 0;
    case WM_SIZE:if(wp!=SIZE_MINIMIZED)layout();return 0;
    case WM_DRAWITEM:case WM_MEASUREITEM:case WM_INITMENUPOPUP:case WM_MENUCHAR:{
        if(cm3){LRESULT out=0;if(IContextMenu3_HandleMenuMsg2(cm3,msg,wp,lp,&out)==S_OK)return out;}
        else if(cm2&&IContextMenu2_HandleMenuMsg(cm2,msg,wp,lp)==S_OK)return TRUE;
        if(msg==WM_DRAWITEM&&wp){drawButton((DRAWITEMSTRUCT*)lp);return TRUE;}
        break;}
    case WM_COMMAND:if(HIWORD(wp)==BN_CLICKED&&LOWORD(wp)>0)command(LOWORD(wp));return 0;
    case WM_CONTEXTMENU:context((HWND)wp,(POINT){GET_X_LPARAM(lp),GET_Y_LPARAM(lp)});return 0;
    case WM_MOUSEWHEEL:
        if(GET_KEYSTATE_WPARAM(wp)&MK_CONTROL)return SendMessageW(list,msg,wp,lp);
        break;
    case WM_XBUTTONUP:command(GET_XBUTTON_WPARAM(wp)==XBUTTON1?BACK:FORWARD);return TRUE;
    case WM_NOTIFY:return notify((NMHDR*)lp);
    case WM_PAINT:paint();return 0;
    case WM_CTLCOLOREDIT:if((HWND)lp==bar){SetTextColor((HDC)wp,INK);SetBkColor((HDC)wp,FIELD);return (LRESULT)field;}break;
    case GRID_NEXT:dispatchThumb();return 0;
    case GRID_DONE:if(((Thumb*)lp)->searchHit)installResult((Thumb*)lp);else installThumb((Thumb*)lp);return 0;
    case WM_TIMER:


        if(wp==2&&!modal&&GetFocus()!=bar&&!(GetKeyState(VK_LBUTTON)&0x8000)&&!ListView_GetEditControl(list)&&watch!=INVALID_HANDLE_VALUE&&WaitForSingleObject(watch,0)==WAIT_OBJECT_0){
            unbind();PostMessageW(w,RELOAD,0,0);
        }
        return 0;
    case RELOAD:if(!modal)command(REFRESH);return 0;
    case WM_CLOSE:if(modal)return 0;closing=TRUE;unbind();DestroyWindow(w);return 0;
    case WM_DESTROY:
        if(wall)DeleteObject(wall);
PostQuitMessage(0);return 0;
    }
    return DefWindowProcW(w,msg,wp,lp);
}
int WINAPI wWinMain(HINSTANCE instance,HINSTANCE previous,PWSTR args,int show){
    (void)previous;(void)args;app=instance;
    if(FAILED(OleInitialize(NULL)))return 1;
    INITCOMMONCONTROLSEX cc={sizeof cc,ICC_WIN95_CLASSES};InitCommonControlsEx(&cc);
    bg=CreateSolidBrush(BG);field=CreateSolidBrush(FIELD);
    WNDCLASSW c={0};c.hInstance=app;c.lpfnWndProc=window;c.lpszClassName=L"AI_Slop_FMMain";
    c.hCursor=LoadCursorW(NULL,IDC_ARROW);c.hIcon=LoadIconW(app,MAKEINTRESOURCEW(10));c.hbrBackground=bg;
    if(!RegisterClassW(&c))return 2;
    HWND w=CreateWindowW(c.lpszClassName,L"AI Slop FM",WS_OVERLAPPEDWINDOW|WS_CLIPCHILDREN,
        CW_USEDEFAULT,CW_USEDEFAULT,1060,690,NULL,NULL,app,NULL);
    if(!w)return 3;
    int argc=0;LPWSTR *argv=CommandLineToArgvW(GetCommandLineW(),&argc);
    if(!newPage(argv&&argc>1&&PathIsDirectoryW(argv[1])?argv[1]:L""))return 4;
    if(argv)LocalFree(argv);
    ShowWindow(w,show);UpdateWindow(w);
    MSG m;
    while(GetMessageW(&m,NULL,0,0)>0){
        if(keys(&m))continue;
        TranslateMessage(&m);DispatchMessageW(&m);
    }
    for(int i=0;i<pageCount;i++){free(pages[i]->selection);free(pages[i]);}
    free(pages);ImageList_Destroy(treeImages);
    DestroyIcon(logo);free(items);DeleteObject(field);DeleteObject(bg);DeleteObject(font);DeleteObject(small);
    for(int i=0;i<32;i++)if(icons[i])DestroyIcon(icons[i]);
    OleUninitialize();return 0;
}
