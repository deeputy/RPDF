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
constexpr UINT wheelCommand=0x1A10;
bool wheelScroll=false;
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
Layout view;
Renderer renderer;
unsigned generation=0;
bool wasMaximized=false;
bool printing=false,choosingPrinter=false;
bool busy=false, loading=false, dragging=false, changing=false, full=false;
POINT last{};
WINDOWPLACEMENT placement{sizeof(WINDOWPLACEMENT)};
std::wstring message, name;
int bar=52, hover=-1;
HFONT normal{},title{};
HDC canvas{};
HBITMAP buffer{},original{};
struct Button { RECT box; std::wstring caption; int action; };
std::vector<Button> buttons;
enum {Open,PrintFile,Prev,Next,Minus,Actual,Plus,Width,Whole,Fullscreen,Counter};
struct Image { Result result; unsigned long long used; };
std::map<Key,Image> cache;
std::set<Key> failed;
size_t bytes=0;
unsigned long long frame=0;
constexpr size_t budget=128*1024*1024;

int px(double n){return int(std::round(n*view.dpi));}
void refresh(){InvalidateRect(window,nullptr,FALSE);}
int current(){return view.index(view.vh/2);}
void resize(){
    RECT rc{};
    GetClientRect(window,&rc);
    view.dpi=GetDpiForWindow(window)/96.;
    bar=full?0:px(54);
    view.vw=std::max(1L,rc.right);
    view.vh=std::max(1L,rc.bottom-bar);
    view.constrain();
    if(buffer){
        SelectObject(canvas,original);
        DeleteObject(buffer);
    }
    HDC dc=GetDC(window);
    if(!canvas) canvas=CreateCompatibleDC(dc);
    buffer=CreateCompatibleBitmap(dc,int(view.vw),int(view.vh)+bar);
    original=(HBITMAP)SelectObject(canvas,buffer);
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
    view.assign({});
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
    if(view.pages.empty()) return;
    view.scale(z,x,y);
    changing=true; SetTimer(window,1,95,nullptr);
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
        auto job=selectPrinter(window,unsigned(view.pages.size()),unsigned(i+1),name);
        choosingPrinter=false;
        if(job){
            printing=true;
            renderer.print(std::move(job));
            refresh();
        }
        return;
    }
    switch(id){
    case Prev: case Next: view.go(i+(id==Prev?-1:1));break;
    case Minus: case Plus: case Actual:
        zoom(id==Actual?view.dpi:view.zoom*std::pow(1.15,id==Plus?1:-1),view.vw/2,view.vh/2);break;
    case Width: case Whole: view.fit(i,id==Whole);break;
    }
    refresh();
}
void toolbar(){
    buttons.clear();
    int w=int(view.vw),mid=bar+int(view.vh)/2;
    if(bar){
        fill({0,0,w,bar},RGB(5,8,16));
        int left=px(12);
        auto add=[&](int id,int width,std::wstring text){
            buttons.push_back({{left,px(10),left+px(width),bar-px(10)},text,id});
            left+=px(width+4);
        };
        add(Open,90,L"Открыть");
        if(!view.pages.empty()){
            left+=px(10);
            add(Prev,32,L"‹");
            add(Counter,w<px(630)?76:104,std::to_wstring(current()+1)+L" / "+std::to_wstring(view.pages.size()));
            add(Next,32,L"›");
            left+=px(10);
            add(Minus,32,L"−");
            add(Actual,68,std::to_wstring(int(std::round(100*view.zoom/view.dpi)))+L"%");
            add(Plus,32,L"+");
            left+=px(10);
            const int f11Left=w-px(12)-px(50);
            const int printLeft=f11Left-px(4)-px(86);
            if(left+px(112)<=printLeft) add(Width,108,L"По ширине");
            if(left+px(90)<=printLeft) add(Whole,86,L"Целиком");
            left=printLeft;
            add(PrintFile,86,printing?L"Отмена":L"Печать");
            left=f11Left;
            add(Fullscreen,50,L"F11");
        }
    }
    if(view.pages.empty()){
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

void paintPages(){
    if(view.pages.empty()) return;
    ++frame;
    std::optional<Key> next;
    double best=1e30;
    auto draw=[&](const Key& k,RECT dest,double priority){
        auto it=cache.find(k);
        if(it==cache.end()){
            if(!busy && priority<best && !failed.count(k)){best=priority;next=k;}
            return false;
        }
        it->second.used=frame;
        auto& img=it->second.result;
        BITMAPINFO info{};
        auto& h=info.bmiHeader;
        h.biSize=sizeof(h); h.biWidth=img.w; h.biHeight=-img.h;
        h.biPlanes=1; h.biBitCount=32; h.biCompression=BI_RGB;
        if(!changing && !dragging && dest.right-dest.left<img.w){
            SetStretchBltMode(canvas,HALFTONE); SetBrushOrgEx(canvas,0,0,nullptr);
        }else SetStretchBltMode(canvas,COLORONCOLOR);
        StretchDIBits(canvas,dest.left,dest.top,dest.right-dest.left,dest.bottom-dest.top,
            0,0,img.w,img.h,img.data.data(),&info,DIB_RGB_COLORS,SRCCOPY);
        return true;
    };
    for(int i=view.index(0);i<int(view.pages.size());++i){
        auto& p=view.pages[i];
        double top=p.top*view.zoom-view.y;
        if(top>=view.vh) break;
        int x=int(std::round(view.left(p))),y=int(std::round(top))+bar;
        int w=std::max(1,int(std::round(p.w*view.zoom))),h=std::max(1,int(std::round(p.h*view.zoom)));
        if(y+h<=bar || x+w<=0 || x>=view.vw) continue;
        RECT page{x,y,x+w,y+h};
        fill(page,RGB(255,255,255));
        double dist=std::abs(i-current());
        int edge=std::max(w,h);
        // A stable low-resolution layer stays visible while zooming.
        double previewScale=(edge<=224?224.:edge<=448?448.:900.)/std::max(p.w,p.h);
        Key preview{i,std::max(1,int(std::round(p.w*previewScale))),std::max(1,int(std::round(p.h*previewScale)))};
        bool shown=draw(preview,page,dist);
        if(!shown){
            for(int alt : {900,448,224}){
                double f=alt/std::max(p.w,p.h);
                Key fallback{i,std::max(1,int(std::round(p.w*f))),std::max(1,int(std::round(p.h*f)))};
                if(draw(fallback,page,1e31)){shown=true;break;}
            }
        }
        if(!shown){
            RECT area{std::max(0,x),std::max(bar,y),std::min(x+w,int(view.vw)),std::min(y+h,bar+int(view.vh))};
            label(area,failed.count(preview)?L"Ошибка страницы":L"…",RGB(107,114,128));
        }
        if(edge<=900 || changing) continue;
        int c0=std::max(0,-x/tile),r0=std::max(0,(bar-y)/tile);
        for(int row=r0;row*tile<h && y+row*tile<bar+view.vh;++row)
        for(int col=c0;col*tile<w && x+col*tile<view.vw;++col){
            Key k{i,w,h,col,row};
            int a=x+col*tile,b=y+row*tile;
            draw(k,{a,b,a+k.tw(),b+k.th()},1000+std::hypot(a+k.tw()/2-view.vw/2,b+k.th()/2-bar-view.vh/2));
        }
    }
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
            view.assign(std::move(r->pages));
            view.fit(0,true);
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
    if(view.pages.empty() || (info.dwID!=GID_PAN && info.dwID!=GID_ZOOM)) return false;
    POINT pt{info.ptsLocation.x,info.ptsLocation.y};
    ScreenToClient(hwnd,&pt);
    if(dragging){
        dragging=false;
        if(GetCapture()==hwnd) ReleaseCapture();
    }
    auto kind=info.dwID==GID_PAN?input::Gesture::Kind::pan:input::Gesture::Kind::pinch;
    if(gesture.update(view,kind,pt.x,pt.y-bar,double(static_cast<DWORD>(info.ullArguments)),
                      (info.dwFlags&GF_BEGIN)!=0,(info.dwFlags&GF_END)!=0)){
        changing=true;
        SetTimer(hwnd,1,95,nullptr);
    }
    CloseGestureInfoHandle(handle);
    refresh();
    return true;
}

LRESULT CALLBACK procedure(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp){
    POINT pt{GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};
    switch(msg){
    case WM_SYSCOMMAND:
        if((wp & 0xFFF0)==wheelCommand){
            wheelScroll=!wheelScroll;
            CheckMenuItem(GetSystemMenu(hwnd,FALSE),wheelCommand,MF_BYCOMMAND|(wheelScroll?MF_CHECKED:MF_UNCHECKED));
            DWORD flag=wheelScroll?1:0;
            RegSetKeyValueW(HKEY_CURRENT_USER,windowState::key,L"WheelScroll",REG_DWORD,&flag,sizeof(flag));
            return 0;
        }
        if((wp & 0xFFF0)==aboutCommand){showAbout(hwnd);return 0;}
        break;
    case WM_CREATE:
        window=hwnd;
        configureGestures(hwnd);
        if(HMENU menu=GetSystemMenu(hwnd,FALSE)){
            DWORD flag=0,size=sizeof(flag);
            wheelScroll=RegGetValueW(HKEY_CURRENT_USER,windowState::key,L"WheelScroll",
                RRF_RT_REG_DWORD,nullptr,&flag,&size)==ERROR_SUCCESS && flag==1;
            AppendMenuW(menu,MF_SEPARATOR,0,nullptr);
            AppendMenuW(menu,MF_STRING|(wheelScroll?MF_CHECKED:MF_UNCHECKED),wheelCommand,
                        L"Колесо прокручивает, Ctrl + колесо меняет масштаб");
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
        double factor=HIWORD(wp)/(96.*view.dpi);
        view.zoom*=factor; view.x*=factor; view.y*=factor;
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
    case WM_TIMER:
        KillTimer(hwnd,1); changing=false;refresh();return 0;
    case WM_GESTURE:
        if(handleGesture(hwnd,reinterpret_cast<HGESTUREINFO>(lp))) return 0;
        break;
    case WM_MOUSEWHEEL:
    case WM_MOUSEHWHEEL:{
        if(view.pages.empty()) return 0;
        INPUT_MESSAGE_SOURCE source{};
        const bool pad=GetCurrentInputMessageSource(&source) && source.deviceType==IMDT_TOUCHPAD;
        const auto keys=GET_KEYSTATE_WPARAM(wp);
        const auto mode=input::wheel(msg==WM_MOUSEHWHEEL,pad || wheelScroll,
            (keys&MK_RBUTTON)!=0,(keys&MK_SHIFT)!=0,(keys&MK_CONTROL)!=0);
        const double n=GET_WHEEL_DELTA_WPARAM(wp)/double(WHEEL_DELTA);
        if(mode==input::Wheel::zoom){
            ScreenToClient(hwnd,&pt);
            zoom(view.zoom*std::pow(1.15,n),pt.x,std::max(0L,pt.y-bar));
        }else{
            if(mode==input::Wheel::horizontal) view.pan(-n*px(110),0);
            else view.pan(0,n*px(110));
            refresh();
        }
        return 0;
    }
    case WM_LBUTTONDBLCLK:
        if(pt.y>=bar && !view.pages.empty()) action(Whole);
        else action(hit(pt));
        return 0;
    case WM_LBUTTONDOWN: case WM_MBUTTONDOWN:{
        int id=hit(pt);
        if(id>=0){action(id);return 0;}
        if(pt.y>=bar && !view.pages.empty()){
            dragging=true;last=pt;SetCapture(hwnd);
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
            view.pan(pt.x-last.x,pt.y-last.y);last=pt;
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
            bool hand=hit(pt)>=0 || (pt.y>=bar && !view.pages.empty());
            SetCursor(LoadCursorW(nullptr,dragging?IDC_SIZEALL:(hand?IDC_HAND:IDC_ARROW)));return TRUE;
        }
        break;
    case WM_KEYDOWN:{
        bool ctrl=GetKeyState(VK_CONTROL)<0;
        if(wp=='P' && ctrl){if(!printing && !(lp & (1L<<30))) action(PrintFile);return 0;}
        if(wp=='O' && ctrl){choose();return 0;}
        if(wp==VK_F11 || (wp==VK_ESCAPE && full)){toggle();return 0;}
        if(view.pages.empty()) break;
        switch(wp){
        case VK_LEFT: view.pan(px(80),0);break;
        case VK_RIGHT: view.pan(-px(80),0);break;
        case VK_UP: view.pan(0,px(80));break;
        case VK_DOWN: view.pan(0,-px(80));break;
        case VK_PRIOR: action(Prev);break;
        case VK_NEXT: action(Next);break;
        case VK_SPACE: view.pan(0,-view.vh*0.9);break;
        case VK_HOME: view.y=-px(16);view.constrain();break;
        case VK_END: view.y=view.height*view.zoom;view.constrain();break;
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
        int w=int(view.vw),h=int(view.vh)+bar;
        fill({0,0,w,h},RGB(10,14,23));
        paintPages();toolbar();
        BitBlt(dc,0,0,w,h,canvas,0,0,SRCCOPY);
        EndPaint(hwnd,&ps);return 0;
    }
    case WM_DESTROY:
        SelectObject(canvas,original);DeleteObject(buffer);DeleteDC(canvas);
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
