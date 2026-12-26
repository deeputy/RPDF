#pragma once
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Storage.h>
#include <winrt/Windows.Storage.Streams.h>
#include <winrt/Windows.Data.Pdf.h>
#include <winrt/Windows.Graphics.Imaging.h>
#include <atomic>
#include <condition_variable>
#include <mutex>
#include <thread>
#include <optional>
#include <stdexcept>
#include <string>
#include <tuple>
#include "Layout.h"

constexpr UINT ready=WM_APP+1;
constexpr int tile=1024;
struct Key {
    int page=0, w=0,h=0, col=0,row=0;
    bool operator<(const Key& k) const {
        return std::tie(page,w,h,col,row)<std::tie(k.page,k.w,k.h,k.col,k.row);
    }
    int tw() const {return std::min(tile,w-col*tile);}
    int th() const {return std::min(tile,h-row*tile);}
};
struct Job {
    unsigned id;
    std::wstring path;
    Key key;
};
struct Result {
    Job job;
    std::vector<Page> pages;
    std::vector<unsigned char> data;
    int w=0,h=0;
    std::wstring error;
};

inline void renderPixels(const winrt::Windows::Data::Pdf::PdfPage& p,Result& r,
                         float x,float y,float w,float h,int width,int height){
    using namespace winrt::Windows::Data::Pdf;
    using namespace winrt::Windows::Graphics::Imaging;
    using namespace winrt::Windows::Storage;
    PdfPageRenderOptions opt;
    opt.SourceRect({x,y,w,h});
    opt.DestinationWidth(width);
    opt.DestinationHeight(height);
    opt.IsIgnoringHighContrast(true);
    opt.BitmapEncoderId(BitmapEncoder::BmpEncoderId());
    Streams::InMemoryRandomAccessStream stream;
    p.RenderToStreamAsync(stream,opt).get();
    p.Close();
    stream.Seek(0);
    auto decoder=BitmapDecoder::CreateAsync(stream).get();
    r.w=int(decoder.PixelWidth()); r.h=int(decoder.PixelHeight());
    auto pixels=decoder.GetPixelDataAsync(BitmapPixelFormat::Bgra8,
        BitmapAlphaMode::Ignore,BitmapTransform{},ExifOrientationMode::IgnoreExifOrientation,
        ColorManagementMode::DoNotColorManage).get().DetachPixelData();
    if(r.w<=0 || r.h<=0 || pixels.size()!=size_t(r.w)*r.h*4)
        throw std::runtime_error("Invalid pixels");
    r.data.assign(pixels.begin(),pixels.end());
}
#include "Print.h"

class Renderer {
    using Document=winrt::Windows::Data::Pdf::PdfDocument;
    std::mutex lock;
    std::condition_variable signal;
    std::optional<Job> todo;
    std::optional<Result> done;
    std::atomic<unsigned> generation{0};
    std::atomic<bool> stop{false};
    std::thread worker;
    std::unique_ptr<PrintTask> queued;
    std::atomic<bool> cancel{false};

    void run(HWND hwnd){
        using namespace winrt::Windows::Data::Pdf;
        using namespace winrt::Windows::Graphics::Imaging;
        using namespace winrt::Windows::Storage;
        Document doc{nullptr};
        for(;;){
            Result r{};
            {
                std::unique_lock guard(lock);
                signal.wait(guard,[&]{return stop || queued || todo.has_value();});
                if(stop) return;
                if(queued){
                    auto task=std::move(queued);
                    guard.unlock();
                    bool ok=printPages(hwnd,*task,doc,cancel);
                    task.reset();
                    PostMessageW(hwnd,printDone,ok,cancel.load());
                    continue;
                }
                r.job=std::move(*todo);
                todo.reset();
            }
            try {
                if(!r.job.path.empty()){
                    doc=nullptr;
                    auto file=StorageFile::GetFileFromPathAsync(winrt::hstring(r.job.path)).get();
                    doc=Document::LoadFromFileAsync(file).get();
                    const auto n=doc.PageCount();
                    if(!n) throw std::runtime_error("Empty document");
                    for(unsigned i=0;i<n;++i){
                        if(stop || generation!=r.job.id) break;
                        auto p=doc.GetPage(i);
                        auto s=p.Size();
                        p.Close();
                        if(!(s.Width>0 && s.Height>0 && s.Width<1e6 && s.Height<1e6))
                            throw std::runtime_error("Invalid page size");
                        r.pages.push_back({s.Width,s.Height});
                    }
                } else {
                    auto k=r.job.key;
                    auto p=doc.GetPage(k.page);
                    auto s=p.Size();
                    // Work in page DIPs. Round the far edge inward to avoid exceeding the crop box.
                    float x=s.Width*(float(k.col*tile)/k.w);
                    float y=s.Height*(float(k.row*tile)/k.h);
                    float w=std::min(s.Width-x,s.Width*(float(k.tw())/k.w));
                    float h=std::min(s.Height-y,s.Height*(float(k.th())/k.h));
                    renderPixels(p,r,x,y,w,h,k.tw(),k.th());
                }
            } catch(const winrt::hresult_error& e){
                r.error=e.message().c_str();
                if(r.error.empty()) r.error=L"Ошибка PDF";
            } catch(...){r.error=L"Не удалось обработать PDF.";}
            std::lock_guard guard(lock);
            if(!stop && generation==r.job.id){
                done=std::move(r);
                PostMessageW(hwnd,ready,0,0);
            }
        }
    }
public:
    void print(std::unique_ptr<PrintTask> task){
        std::lock_guard guard(lock);
        cancel=false;
        queued=std::move(task);
        signal.notify_one();
    }
    void cancelPrint(){cancel=true;}
    void start(HWND hwnd){
        worker=std::thread([this,hwnd]{
            winrt::init_apartment(winrt::apartment_type::multi_threaded);
            run(hwnd);
            winrt::uninit_apartment();
        });
    }
    void submit(Job job){
        std::lock_guard guard(lock);
        generation=job.id;
        todo=std::move(job);
        signal.notify_one();
    }
    std::optional<Result> take(){
        std::lock_guard guard(lock);
        auto result=std::move(done);
        done.reset();
        return result;
    }
    ~Renderer(){
        { std::lock_guard guard(lock); stop=true;cancel=true; }
        signal.notify_one();
        if(worker.joinable()) worker.join();
    }
};
