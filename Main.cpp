#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <windowsx.h>
#include <objbase.h>
#include <commdlg.h>
#include <shellapi.h>
#include <winrt/Windows.Foundation.Collections.h>
#include "Renderer.h"
#include <map>
#include <set>
#include <filesystem>
#include "Association.h"
#include "Version.h"
#include "WindowState.h"
#include "Input.h"

namespace {
input::Gesture gesture;
constexpr UINT aboutCommand=0x1A00;
void showAbout(HWND hwnd){
    MSGBOXPARAMSW box{};
    box.cbSize=sizeof(box);
    box.hwndOwner=hwnd;
    box.hInstance=GetModuleHandleW(nullptr);
    box.lpszCaption=L"О программе";
    box.lpszText=L"RPDF Viewer " RPDF_WIDE(RPDF_VERSION) L"  (x64)\n"
                 L"Просмотр и печать PDF\n\n"
                 L"Ryabov Development\nhttps://ryabov.bz";
    box.dwStyle=MB_OK | MB_USERICON;
    box.lpszIcon=MAKEINTRESOURCEW(101);
    MessageBoxIndirectW(&box);
}
HWND window;
Layout g_documentView;
Renderer renderer;
unsigned generation=0;
bool wasMaximized=false;
bool printing=false,choosingPrinter=false;
bool busy=false, loading=false, dragging=false, full=false;
POINT g_lastDragPoint{};
WINDOWPLACEMENT placement{sizeof(WINDOWPLACEMENT)};
std::wstring message, name;
int bar=52, hover=-1;
HFONT normal{},title{};
HDC canvas{};
HBITMAP g_backBitmap{},original{};
struct Button { RECT box; std::wstring caption; int action; };
std::vector<Button> buttons;
enum {Open,PrintFile,Prev,Next,Minus,Actual,Plus,Width,Whole,Fullscreen,Counter};
struct Image { Result result; unsigned long long used; };
std::map<Key,Image> cache;
std::set<Key> failed;
size_t bytes=0;
unsigned long long frame=0;
constexpr size_t budget=128*1024*1024;

int px(double n){return int(std::round(n*g_documentView.dpi));}
void refresh(){InvalidateRect(window,nullptr,FALSE);}
int current(){return g_documentView.index(g_documentView.vh/2);}
void resize(){
    RECT rc{};
    GetClientRect(window,&rc);
    g_documentView.dpi=GetDpiForWindow(window)/96.;
    bar=full?0:px(54);
    g_documentView.vw=std::max(1L,rc.right);
    g_documentView.vh=std::max(1L,rc.bottom-bar);
    g_documentView.constrain();
    if(g_backBitmap){
        SelectObject(canvas,original);
        DeleteObject(g_backBitmap);
    }
    HDC dc=GetDC(window);
    if(!canvas) canvas=CreateCompatibleDC(dc);
    g_backBitmap=CreateCompatibleBitmap(dc,int(g_documentView.vw),int(g_documentView.vh)+bar);
    original=(HBITMAP)SelectObject(canvas,g_backBitmap);
    ReleaseDC(window,dc);
    if(normal) DeleteObject(normal);
    if(title) DeleteObject(title);
    auto font=[](int size,int weight){
        return CreateFontW(-px(size),0,0,0,weight,FALSE,FALSE,FALSE,DEFAULT_CHARSET,
            OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI");
    };
    normal=font(14,500); title=font(29,600);
    refresh();
}
void fill(RECT r,COLORREF c){
    SetDCBrushColor(canvas,c);
    FillRect(canvas,&r,(HBRUSH)GetStockObject(DC_BRUSH));
}
void label(RECT r,const std::wstring& text,COLORREF c,bool big=false){
    auto old=SelectObject(canvas,big?title:normal);
    SetBkMode(canvas,TRANSPARENT);
    SetTextColor(canvas,c);
    DrawTextW(canvas,text.c_str(),-1,&r,DT_CENTER|DT_VCENTER|DT_SINGLELINE|DT_NOPREFIX|DT_END_ELLIPSIS);
    SelectObject(canvas,old);
}
void pill(RECT r,COLORREF c){
    auto b=SelectObject(canvas,GetStockObject(DC_BRUSH));
    auto p=SelectObject(canvas,GetStockObject(NULL_PEN));
    SetDCBrushColor(canvas,c);
    RoundRect(canvas,r.left,r.top,r.right,r.bottom,px(12),px(12));
    SelectObject(canvas,b); SelectObject(canvas,p);
}
void openFile(const std::wstring& path){
    gesture.reset();
    if(printing || choosingPrinter) return;
    std::error_code ec;
    auto file=std::filesystem::absolute(path,ec);
    if(ec){MessageBoxW(window,L"Ошибка пути.",L"RPDF Viewer",MB_OK);return;}
    name=file.filename().wstring();
    SetWindowTextW(window,name.c_str());
    g_documentView.assign({});
    cache.clear(); failed.clear(); bytes=0;
    loading=busy=true;
    message=L"Открываю документ…";
    renderer.submit({++generation,file.wstring(),{}});
    refresh();
}
void choose(){
    if(printing || choosingPrinter) return;
    std::vector<wchar_t> path(32768);
    OPENFILENAMEW dialog{sizeof(OPENFILENAMEW)};
    dialog.hwndOwner=window;
    dialog.lpstrFilter=L"Документы PDF\0*.pdf\0Все файлы\0*.*\0";
    dialog.lpstrFile=path.data();
    dialog.nMaxFile=DWORD(path.size());
    dialog.Flags=OFN_FILEMUSTEXIST|OFN_NOCHANGEDIR|OFN_EXPLORER;
    if(GetOpenFileNameW(&dialog)) openFile(path.data());
}
void zoom(double z,double x,double y){
    if(g_documentView.pages.empty()) return;
    g_documentView.scale(z,x,y);
    refresh();
}
void toggle(){
    full=!full;
    if(full){
        GetWindowPlacement(window,&placement);
        MONITORINFO m{sizeof(m)};
        GetMonitorInfoW(MonitorFromWindow(window,MONITOR_DEFAULTTONEAREST),&m);
        RECT r=m.rcMonitor;
        SetWindowLongPtrW(window,GWL_STYLE,WS_POPUP|WS_VISIBLE);
        SetWindowPos(window,HWND_TOP,r.left,r.top,r.right-r.left,r.bottom-r.top,SWP_FRAMECHANGED);
    }else{
        SetWindowLongPtrW(window,GWL_STYLE,WS_OVERLAPPEDWINDOW|WS_VISIBLE);
        SetWindowPlacement(window,&placement);
        SetWindowPos(window,nullptr,0,0,0,0,SWP_FRAMECHANGED|SWP_NOMOVE|SWP_NOSIZE|SWP_NOZORDER);
    }
    resize();
}
void action(int id){
    int i=current();
    if(id==Open){choose();return;}
    if(id==Fullscreen){toggle();return;}
    if(i<0) return;
    if(id==PrintFile){
        if(printing){renderer.cancelPrint();return;}
        if(choosingPrinter) return;
        choosingPrinter=true;
        auto job=selectPrinter(window,unsigned(g_documentView.pages.size()),unsigned(i+1),name);
        choosingPrinter=false;
        if(job){
            printing=true;
            renderer.print(std::move(job));
            refresh();
        }
        return;
    }
    switch(id){
    case Prev: case Next: g_documentView.go(i+(id==Prev?-1:1));break;
    case Minus: case Plus: case Actual:
        zoom(id==Actual?g_documentView.dpi:g_documentView.zoom*std::pow(1.15,id==Plus?1:-1),g_documentView.vw/2,g_documentView.vh/2);break;
    case Width: case Whole: g_documentView.fit(i,id==Whole);break;
    }
    refresh();
}
void toolbar(){
    buttons.clear();
    int w=int(g_documentView.vw),mid=bar+int(g_documentView.vh)/2;
    if(bar){
        fill({0,0,w,bar},RGB(5,8,16));
        int left=px(12);
        auto add=[&](int id,int width,std::wstring text){
            buttons.push_back({{left,px(10),left+px(width),bar-px(10)},text,id});
            left+=px(width+4);
        };
        if(g_documentView.pages.empty()){
            add(Open,90,L"Открыть");
        }else{
            // Leave all controls visible at the minimum window width.
            const bool compact=w<px(710);
            left=0;
            add(Prev,compact?28:32,L"‹");
            const auto pageCount=std::to_wstring(g_documentView.pages.size());
            const auto pageCounter=std::to_wstring(current()+1)+L" / "+pageCount;
            // Keep the arrows steady while paging by reserving room for the largest number.
            const auto widestCounter=std::wstring(pageCount.size(),L'0')+L" / "+std::wstring(pageCount.size(),L'0');
            SIZE counterSize{};
            const auto oldFont=SelectObject(canvas,normal);
            GetTextExtentPoint32W(canvas,widestCounter.c_str(),int(widestCounter.size()),&counterSize);
            SelectObject(canvas,oldFont);
            const int counterWidth=std::max(28,int(std::ceil(counterSize.cx/g_documentView.dpi))+6);
            add(Counter,counterWidth,pageCounter);
            add(Next,compact?28:32,L"›");
            left+=px(8);
            add(Minus,compact?28:32,L"−");
            add(Actual,compact?60:68,std::to_wstring(int(std::round(100*g_documentView.zoom/g_documentView.dpi)))+L"%");
            add(Plus,compact?28:32,L"+");
            left+=px(8);
            add(Width,compact?92:108,L"По ширине");
            add(Whole,compact?72:86,L"Целиком");
            const int divider=left+px(5);
            left+=px(16);
            add(PrintFile,compact?72:86,printing?L"Отмена":L"Печать");
            // add(Fullscreen,compact?42:50,L"F11");

            const int offset=(w-buttons.back().box.right)/2;
            for(auto& button:buttons) OffsetRect(&button.box,offset,0);
            const int line=offset+divider;
            fill({line,px(16),line+std::max(1,px(1)),bar-px(16)},RGB(52,59,75));
        }
    }
    if(g_documentView.pages.empty()){
        label({0,mid-px(85),w,mid-px(30)},L"RPDF Viewer",RGB(255,255,255),true);
        int cx=w/2;
        fill({cx-px(36),mid-px(31),cx-px(12),mid-px(28)},RGB(255,51,102));
        fill({cx-px(12),mid-px(31),cx+px(12),mid-px(28)},RGB(102,51,153));
        fill({cx+px(12),mid-px(31),cx+px(36),mid-px(28)},RGB(107,220,155));
        label({px(12),mid-px(22),w-px(12),mid+px(14)},message.empty()?L"Перетащите PDF в окно":message,RGB(156,163,175));
        if(!loading) buttons.push_back({{w/2-px(85),mid+px(32),w/2+px(85),mid+px(75)},L"Открыть PDF   Ctrl+O",Open});
    }
    for(auto& b:buttons){
        bool active=b.action==hover;
        if(b.action!=Counter) pill(b.box,b.action==Open?(active?RGB(122,77,184):RGB(102,51,153)):
            (active?RGB(102,51,153):RGB(18,24,38)));
        label(b.box,b.caption,b.action==PrintFile && !active ? (printing?RGB(255,51,102):RGB(107,220,155)) :
              (b.action==Counter?RGB(209,213,219):RGB(255,255,255)));
    }
}
int hit(POINT p){
    for(auto& b:buttons) if(b.action!=Counter && PtInRect(&b.box,p)) return b.action;
    return -1;
}

// Fixed resolution levels let neighbouring zoom steps share the same pixels.
// Round up, so the finished image never needs magnification.
Key pageLevel(int i,const Page& p,int edge){
    double level=128;
    while(level<edge) level*=2;
    if(level>128 && edge<=std::floor(level/std::sqrt(2.)))
        level=std::floor(level/std::sqrt(2.));
    const double scale=level/std::max(p.w,p.h);
    return {i,std::max(1,int(std::round(p.w*scale))),std::max(1,int(std::round(p.h*scale)))};
}

void paintPages(){
    if(g_documentView.pages.empty()) return;
    ++frame;
    std::optional<Key> next;
    std::optional<Key> ahead;
    double best=1e30;
    const int vw=int(g_documentView.vw),vh=int(g_documentView.vh);
    const RECT viewport{0,bar,vw,bar+vh};
    POINT focus{vw/2,bar+vh/2};
    POINT cursor{};
    if(GetCursorPos(&cursor) && ScreenToClient(window,&cursor) && PtInRect(&viewport,cursor))
        focus=cursor;
    auto request=[&](const Key& k,double priority){
        if(!busy && priority<best && !failed.count(k)){best=priority;next=k;}
    };
    auto draw=[&](const Image& image,RECT dest){
        const auto& img=image.result;
        BITMAPINFO info{};
        auto& h=info.bmiHeader;
        h.biSize=sizeof(h); h.biWidth=img.w; h.biHeight=-img.h;
        h.biPlanes=1; h.biBitCount=32; h.biCompression=BI_RGB;
        const int dw=dest.right-dest.left,dh=dest.bottom-dest.top;
        if(dw!=img.w || dh!=img.h){
            SetStretchBltMode(canvas,HALFTONE);
            SetBrushOrgEx(canvas,0,0,nullptr);
        }else SetStretchBltMode(canvas,COLORONCOLOR);
        StretchDIBits(canvas,dest.left,dest.top,dw,dh,0,0,img.w,img.h,
                      img.data.data(),&info,DIB_RGB_COLORS,SRCCOPY);
    };
    for(int i=g_documentView.index(0);i<int(g_documentView.pages.size());++i){
        const auto& p=g_documentView.pages[i];
        const int x=int(std::round(g_documentView.left(p)));
        const int y=int(std::round(p.top*g_documentView.zoom-g_documentView.y))+bar;
        if(y>=bar+vh) break;
        const int w=std::max(1,int(std::round(p.w*g_documentView.zoom)));
        const int h=std::max(1,int(std::round(p.h*g_documentView.zoom)));
        if(y+h<=bar || x+w<=0 || x>=vw) continue;
        RECT page{x,y,x+w,y+h};
        fill(page,RGB(255,255,255));
        const int edge=std::max(w,h);
        const Key level=pageLevel(i,p,edge);
        // Warm one tile at the next level only when the visible work is done.
        if(!busy && !printing && PtInRect(&page,focus) && bytes+size_t(tile)*tile*4<=budget
           && g_documentView.zoom<32*g_documentView.dpi){
            Key warm=pageLevel(i,p,std::max(level.w,level.h)+1);
            warm.col=int(double(focus.x-x)*warm.w/w/tile);
            warm.row=int(double(focus.y-y)*warm.h/h/tile);
            if(!cache.count(warm) && !failed.count(warm)) ahead=warm;
        }
        // Share rounded boundaries between adjacent tiles to avoid gaps.
        auto bounds=[&](const Key& k){
            const int a=k.col*tile,b=k.row*tile;
            auto dx=[&](int u){return x+int(std::round(double(u)*w/k.w));};
            auto dy=[&](int v){return y+int(std::round(double(v)*h/k.h));};
            return RECT{dx(a),dy(b),dx(a+k.tw()),dy(b+k.th())};
        };
        std::vector<std::pair<Key,RECT>> hits;
        bool missing=false;
        const int c0=int(std::max(0.,-double(x))*level.w/w/tile);
        const int r0=int(std::max(0.,double(bar-y))*level.h/h/tile);
        for(int row=r0;row*tile<level.h;++row){
            Key k=level;
            k.row=row;
            if(bounds(k).top>=bar+vh) break;
            for(int col=c0;col*tile<level.w;++col){
                k.col=col;
                RECT rect=bounds(k),visible{};
                if(rect.left>=vw) break;
                if(!IntersectRect(&visible,&rect,&viewport)) continue;
                if(cache.count(k)){hits.emplace_back(k,rect);continue;}
                missing=true;
                double distance=std::hypot(double(std::clamp(focus.x,visible.left,visible.right)-focus.x),
                                           double(std::clamp(focus.y,visible.top,visible.bottom)-focus.y));
                request(k,distance+0.01*std::hypot((visible.left+visible.right)*.5-focus.x,
                                                   (visible.top+visible.bottom)*.5-focus.y));
            }
        }
        if(missing){
            // Cover gaps with the closest cached resolution, skipping covered pixels.
            std::vector<std::pair<double,Image*>> layers;
            for(auto it=cache.lower_bound(Key{i});it!=cache.end() && it->first.page==i;++it){
                const Key& k=it->first;
                if(k.w==level.w && k.h==level.h) continue;
                RECT visible{},rect=bounds(k);
                if(!IntersectRect(&visible,&rect,&viewport)) continue;
                double ratio=double(std::max(k.w,k.h))/edge;
                if(ratio>4 || rect.right-rect.left>16384 || rect.bottom-rect.top>16384) continue;
                layers.emplace_back(ratio<1?1/ratio:1+(ratio-1)*.12,&it->second);
            }
            if(!layers.empty()){
                int saved=SaveDC(canvas);
                std::sort(layers.begin(),layers.end(),[saved](const auto& a,const auto& b){
                    return saved?a.first<b.first:a.first>b.first;
                });
                auto exclude=[&](RECT r){ExcludeClipRect(canvas,r.left,r.top,r.right,r.bottom);};
                if(saved){
                    IntersectClipRect(canvas,0,bar,vw,bar+vh);
                    for(const auto& hit:hits) exclude(hit.second);
                }
                for(const auto& layer:layers){
                    const Image& img=*layer.second;
                    RECT dest=bounds(img.result.job.key);
                    if(saved && !RectVisible(canvas,&dest)) continue;
                    draw(img,dest);
                    if(saved) exclude(dest);
                }
                if(saved) RestoreDC(canvas,saved);
            }
            if(layers.empty() && hits.empty()){
                RECT area{};
                IntersectRect(&area,&page,&viewport);
                label(area,failed.count(level)?L"Ошибка страницы":L"…",RGB(107,114,128));
            }
        }
        for(const auto& hit:hits){
            auto& image=cache.at(hit.first);
            image.used=frame;
            draw(image,hit.second);
        }
    }
    if(!next) next=ahead;
    if(next){busy=true;renderer.submit({generation,{},*next});}
}
void receive(){
    auto r=renderer.take();
    if(!r || r->job.id!=generation) return;
    busy=false;
    if(!r->job.path.empty()){
        loading=false;
        message=r->error;
        if(message.empty()){
            g_documentView.assign(std::move(r->pages));
            g_documentView.fit(0,true);
        }
    }else if(!r->error.empty()) failed.insert(r->job.key);
    else{
        Key k=r->job.key;
        bytes+=r->data.size();
        cache.emplace(k,Image{std::move(*r),frame+1});
        while(bytes>budget && cache.size()>1){
            auto victim=std::min_element(cache.begin(),cache.end(),[](auto& a,auto& b){
                return a.second.used<b.second.used;
            });
            if(victim->second.used>=frame) break;
            bytes-=victim->second.result.data.size();
            cache.erase(victim);
        }
    }
    refresh();
}
void configureGestures(HWND hwnd){
    GESTURECONFIG config[]={
        {GID_ZOOM,GC_ZOOM,0},
        {GID_PAN,GC_PAN | GC_PAN_WITH_SINGLE_FINGER_VERTICALLY |
            GC_PAN_WITH_SINGLE_FINGER_HORIZONTALLY | GC_PAN_WITH_INERTIA,GC_PAN_WITH_GUTTER},
        {GID_ROTATE,0,GC_ROTATE}
    };
    SetGestureConfig(hwnd,0,ARRAYSIZE(config),config,sizeof(GESTURECONFIG));
}

bool handleGesture(HWND hwnd,HGESTUREINFO handle){
    GESTUREINFO info{};
    info.cbSize=sizeof(info);
    if(!GetGestureInfo(handle,&info)) return false;
    if(info.dwID==GID_BEGIN || info.dwID==GID_END){
        gesture.reset();
        return false; // DefWindowProc owns unhandled gesture handles.
    }
    if(g_documentView.pages.empty() || (info.dwID!=GID_PAN && info.dwID!=GID_ZOOM)) return false;
    POINT pt{info.ptsLocation.x,info.ptsLocation.y};
    ScreenToClient(hwnd,&pt);
    if(dragging){
        dragging=false;
        if(GetCapture()==hwnd) ReleaseCapture();
    }
    auto kind=info.dwID==GID_PAN?input::Gesture::Kind::pan:input::Gesture::Kind::pinch;
    gesture.update(g_documentView,kind,pt.x,pt.y-bar,double(static_cast<DWORD>(info.ullArguments)),
                      (info.dwFlags&GF_BEGIN)!=0,(info.dwFlags&GF_END)!=0);
    CloseGestureInfoHandle(handle);
    refresh();
    return true;
}

LRESULT CALLBACK procedure(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp){
    POINT pt{GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};
    switch(msg){
    case WM_SYSCOMMAND:
        if((wp & 0xFFF0)==aboutCommand){showAbout(hwnd);return 0;}
        break;
    case WM_CREATE:
        window=hwnd;
        configureGestures(hwnd);
        if(HMENU menu=GetSystemMenu(hwnd,FALSE)){
            AppendMenuW(menu,MF_SEPARATOR,0,nullptr);
            AppendMenuW(menu,MF_STRING,aboutCommand,L"О программе…");
        }
        DragAcceptFiles(hwnd,TRUE);
        renderer.start(hwnd);
        resize();
        return 0;
    case WM_GETMINMAXINFO:{
        auto limits=reinterpret_cast<MINMAXINFO*>(lp);
        limits->ptMinTrackSize={px(610),px(330)};
        return 0;
    }
    case WM_SIZE:
        if(!full && (wp==SIZE_MAXIMIZED || wp==SIZE_RESTORED)) wasMaximized=(wp==SIZE_MAXIMIZED);
        if(wp!=SIZE_MINIMIZED) resize();
        return 0;
    case WM_DPICHANGED:{
        RECT r=*reinterpret_cast<RECT*>(lp);
        double factor=HIWORD(wp)/(96.*g_documentView.dpi);
        g_documentView.zoom*=factor; g_documentView.x*=factor; g_documentView.y*=factor;
        SetWindowPos(hwnd,nullptr,r.left,r.top,r.right-r.left,r.bottom-r.top,SWP_NOZORDER|SWP_NOACTIVATE);
        resize();return 0;
    }
    case WM_DROPFILES:{
        auto drop=reinterpret_cast<HDROP>(wp);
        std::vector<wchar_t> path(DragQueryFileW(drop,0,nullptr,0)+1);
        if(DragQueryFileW(drop,0,path.data(),UINT(path.size()))) openFile(path.data());
        DragFinish(drop);return 0;
    }
    case printProgress:{
        auto caption=L"Печать "+std::to_wstring(wp)+L" / "+std::to_wstring(lp)+L"   —   "+name;
        SetWindowTextW(hwnd,caption.c_str());return 0;
    }
    case printDone:
        printing=false;
        SetWindowTextW(hwnd,name.c_str());
        refresh();
        if(!wp && !lp) MessageBoxW(hwnd,L"Не удалось завершить печать. Проверьте очередь принтера.",L"RPDF Viewer",MB_ICONERROR);
        return 0;
    case WM_ENDSESSION:
        if(wp) windowState::save(hwnd,full?&placement:nullptr,wasMaximized);
        return 0;
    case WM_CLOSE:
        if(printing){
            if(MessageBoxW(hwnd,L"Отменить печать и закрыть RPDF Viewer?",L"RPDF Viewer",MB_YESNO|MB_ICONQUESTION)!=IDYES) return 0;
            renderer.cancelPrint();
        }
        windowState::save(hwnd,full?&placement:nullptr,wasMaximized);
        break;
    case ready: receive();return 0;
    case WM_GESTURE:
        if(handleGesture(hwnd,reinterpret_cast<HGESTUREINFO>(lp))) return 0;
        break;
    case WM_MOUSEWHEEL:
    case WM_MOUSEHWHEEL:{
        if(g_documentView.pages.empty()) return 0;
        INPUT_MESSAGE_SOURCE source{};
        const bool pad=GetCurrentInputMessageSource(&source) && source.deviceType==IMDT_TOUCHPAD;
        const auto keys=GET_KEYSTATE_WPARAM(wp);
        const auto mode=input::wheel(msg==WM_MOUSEHWHEEL,(keys&MK_SHIFT)!=0,
            (keys&MK_LBUTTON)!=0,pad && (keys&MK_CONTROL)!=0);
        const double n=GET_WHEEL_DELTA_WPARAM(wp)/double(WHEEL_DELTA);
        if(mode==input::Wheel::zoom){
            ScreenToClient(hwnd,&pt);
            zoom(g_documentView.zoom*std::pow(1.15,n),pt.x,std::max(0L,pt.y-bar));
        }else{
            if(mode==input::Wheel::horizontal) g_documentView.pan(-n*px(110),0);
            else g_documentView.pan(0,n*px(110));
            refresh();
        }
        return 0;
    }
    case WM_LBUTTONDBLCLK:
        if(pt.y>=bar && !g_documentView.pages.empty()) action(Whole);
        else action(hit(pt));
        return 0;
    case WM_LBUTTONDOWN: case WM_MBUTTONDOWN:{
        int id=hit(pt);
        if(id>=0){action(id);return 0;}
        if(pt.y>=bar && !g_documentView.pages.empty()){
            dragging=true;g_lastDragPoint=pt;SetCapture(hwnd);
            SetCursor(LoadCursorW(nullptr,IDC_SIZEALL));
        }
        return 0;
    }
    case WM_CAPTURECHANGED: dragging=false;return 0;
    case WM_LBUTTONUP: case WM_MBUTTONUP:
        if(dragging){dragging=false;ReleaseCapture();refresh();SetCursor(LoadCursorW(nullptr,IDC_HAND));}
        return 0;
    case WM_MOUSEMOVE:
        if(dragging){
            g_documentView.pan(pt.x-g_lastDragPoint.x,pt.y-g_lastDragPoint.y);g_lastDragPoint=pt;
            refresh();
        }else if(hover!=hit(pt)){
            hover=hit(pt);refresh();
            TRACKMOUSEEVENT t{sizeof(t),TME_LEAVE,hwnd,0};TrackMouseEvent(&t);
        }
        return 0;
    case WM_MOUSELEAVE: hover=-1;refresh();return 0;
    case WM_SETCURSOR:
        if(LOWORD(lp)==HTCLIENT){
            GetCursorPos(&pt); ScreenToClient(hwnd,&pt);
            bool hand=hit(pt)>=0 || (pt.y>=bar && !g_documentView.pages.empty());
            SetCursor(LoadCursorW(nullptr,dragging?IDC_SIZEALL:(hand?IDC_HAND:IDC_ARROW)));return TRUE;
        }
        break;
    case WM_KEYDOWN:{
        bool ctrl=GetKeyState(VK_CONTROL)<0;
        if(wp=='P' && ctrl){if(!printing && !(lp & (1L<<30))) action(PrintFile);return 0;}
        if(wp=='O' && ctrl){choose();return 0;}
        if(wp==VK_F11 || (wp==VK_ESCAPE && full)){toggle();return 0;}
        if(g_documentView.pages.empty()) break;
        switch(wp){
        case VK_LEFT: g_documentView.pan(px(80),0);break;
        case VK_RIGHT: g_documentView.pan(-px(80),0);break;
        case VK_UP: g_documentView.pan(0,px(80));break;
        case VK_DOWN: g_documentView.pan(0,-px(80));break;
        case VK_PRIOR: action(Prev);break;
        case VK_NEXT: action(Next);break;
        case VK_SPACE: g_documentView.pan(0,-g_documentView.vh*0.9);break;
        case VK_HOME: g_documentView.y=-px(16);g_documentView.constrain();break;
        case VK_END: g_documentView.y=g_documentView.height*g_documentView.zoom;g_documentView.constrain();break;
        case VK_ADD: case VK_OEM_PLUS: action(Plus);break;
        case VK_SUBTRACT: case VK_OEM_MINUS: action(Minus);break;
        case '0': action(Whole);break;
        case '1': action(Actual);break;
        case '2': action(Width);break;
        }
        refresh();return 0;
    }
    case WM_ERASEBKGND:return 1;
    case WM_PAINT:{
        PAINTSTRUCT ps{};
        auto dc=BeginPaint(hwnd,&ps);
        int w=int(g_documentView.vw),h=int(g_documentView.vh)+bar;
        fill({0,0,w,h},RGB(10,14,23));
        paintPages();toolbar();
        BitBlt(dc,0,0,w,h,canvas,0,0,SRCCOPY);
        EndPaint(hwnd,&ps);return 0;
    }
    case WM_DESTROY:
        SelectObject(canvas,original);DeleteObject(g_backBitmap);DeleteDC(canvas);
        DeleteObject(normal);DeleteObject(title);PostQuitMessage(0);return 0;
    }
    return DefWindowProcW(hwnd,msg,wp,lp);
}
}
int WINAPI wWinMain(HINSTANCE instance,HINSTANCE,PWSTR commandLine,int show){
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    winrt::init_apartment(winrt::apartment_type::single_threaded);
    if(commandLine && wcscmp(commandLine,L"--register")==0){
        int result=registerRPDF();
        winrt::uninit_apartment();
        return result;
    }
    WNDCLASSEXW cls{}; cls.cbSize=sizeof(cls);
    cls.hInstance=instance;cls.lpszClassName=L"RPDF.Viewer";
    cls.lpfnWndProc=procedure;cls.style=CS_DBLCLKS;
    cls.hIcon=LoadIconW(instance,MAKEINTRESOURCEW(101));
    cls.hIconSm=(HICON)LoadImageW(instance,MAKEINTRESOURCEW(103),IMAGE_ICON,
        GetSystemMetrics(SM_CXSMICON),GetSystemMetrics(SM_CYSMICON),LR_SHARED);
    if(!RegisterClassExW(&cls)) return 1;
    HWND hwnd=CreateWindowExW(0,cls.lpszClassName,L"RPDF Viewer",WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT,CW_USEDEFAULT,1100,820,nullptr,nullptr,instance,nullptr);
    if(!hwnd) return 2;
    int count=0;
    auto args=CommandLineToArgvW(GetCommandLineW(),&count);
    if(args && count>1) openFile(args[1]);
    if(args) LocalFree(args);
    windowState::show(hwnd,show);
    MSG msg{};
    while(GetMessageW(&msg,nullptr,0,0)>0){
        TranslateMessage(&msg);DispatchMessageW(&msg);
    }
    winrt::uninit_apartment();
    return int(msg.wParam);
}
