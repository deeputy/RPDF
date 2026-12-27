#pragma once
#include <memory>
constexpr UINT printDone=WM_APP+2;
constexpr UINT printProgress=WM_APP+3;
struct PrintTask {
    HDC dc=nullptr;
    unsigned first=1,last=1;
    std::wstring title;
    ~PrintTask(){if(dc) DeleteDC(dc);}
};
inline std::unique_ptr<PrintTask> selectPrinter(HWND window,unsigned count,unsigned page,const std::wstring& title){
    auto job=std::make_unique<PrintTask>();
    PRINTPAGERANGE range{page,page};
    PRINTDLGEXW d{};
    d.lStructSize=sizeof(d); d.hwndOwner=window;
    d.Flags=PD_RETURNDC|PD_NOSELECTION|PD_USEDEVMODECOPIESANDCOLLATE|PD_HIDEPRINTTOFILE;
    d.nStartPage=START_PAGE_GENERAL;
    d.nMinPage=1; d.nMaxPage=count; d.nCopies=1;
    d.lpPageRanges=&range; d.nMaxPageRanges=1; d.nPageRanges=0;
    HRESULT hr=PrintDlgExW(&d);
    job->dc=d.hDC;
    if(d.hDevNames) GlobalFree(d.hDevNames);
    if(d.hDevMode) GlobalFree(d.hDevMode);
    if(FAILED(hr) || (d.dwResultAction==PD_RESULT_PRINT && !job->dc)){
        MessageBoxW(window,L"Не удалось открыть принтер.",L"RPDF Viewer",MB_ICONERROR);
        return {};
    }
    if(d.dwResultAction!=PD_RESULT_PRINT) return {};
    job->title=title;
    job->last=count;
    if(d.Flags & PD_CURRENTPAGE) job->first=job->last=page;
    else if(d.Flags & PD_PAGENUMS){
        job->first=range.nFromPage; job->last=range.nToPage;
        if(!d.nPageRanges || !job->first || job->first>job->last || job->last>count){
            MessageBoxW(window,L"Проверьте диапазон страниц.",L"RPDF Viewer",MB_ICONWARNING);
            return {};
        }
    }
    return job;
}
inline bool printPages(HWND hwnd,PrintTask& job,const winrt::Windows::Data::Pdf::PdfDocument& doc,
                       const std::atomic<bool>& cancel){
    HDC dc=job.dc;
    DOCINFOW di{};
    di.cbSize=sizeof(di);di.lpszDocName=job.title.c_str();
    if(cancel || StartDocW(dc,&di)<=0) return false;
    try{
        int pw=GetDeviceCaps(dc,HORZRES),ph=GetDeviceCaps(dc,VERTRES);
        int dx=GetDeviceCaps(dc,LOGPIXELSX),dy=GetDeviceCaps(dc,LOGPIXELSY);
        if(std::min({pw,ph,dx,dy})<=0) throw std::runtime_error("Printer metrics");
        for(unsigned n=job.first;n<=job.last;++n){
            if(cancel){AbortDoc(dc);return false;}
            PostMessageW(hwnd,printProgress,n,job.last);
            auto page=doc.GetPage(n-1);
            auto s=page.Size();
            auto fit=fitPaper(s.Width,s.Height,pw,ph,dx,dy);
            Result img{};
            renderPixels(page,img,0,0,s.Width,s.Height,fit.rasterW,fit.rasterH);
            if(cancel){AbortDoc(dc);return false;}
            if(StartPage(dc)<=0) throw std::runtime_error("StartPage");
            BITMAPINFO info{};
            auto& h=info.bmiHeader;
            h.biSize=sizeof(h);h.biWidth=img.w;h.biHeight=-img.h;
            h.biPlanes=1;h.biBitCount=32;h.biCompression=BI_RGB;
            SetStretchBltMode(dc,HALFTONE); SetBrushOrgEx(dc,0,0,nullptr);
            int lines=StretchDIBits(dc,fit.x,fit.y,fit.w,fit.h,0,0,img.w,img.h,
                img.data.data(),&info,DIB_RGB_COLORS,SRCCOPY);
            if(lines==0 || lines==-1 || EndPage(dc)<=0) throw std::runtime_error("Page");
        }
        if(!cancel && EndDoc(dc)>0) return true;
    } catch(...){}
    AbortDoc(dc);return false;
}
