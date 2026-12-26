#pragma once
#include <algorithm>
#include <cmath>
#include <vector>
#include <utility>

struct Page {
    double w,h,top=0;
};
struct Layout {
    std::vector<Page> pages;
    double width=0, height=0, zoom=1, x=0,y=0, vw=900,vh=600,dpi=1;
    void assign(std::vector<Page> input) {
        pages=std::move(input);
        width=height=0;
        for(auto& p:pages){
            p.top=height;
            height+=p.h+16;
            width=std::max(width,p.w);
        }
        if(!pages.empty()) height-=16;
        x=y=0;
    }
    static double limit(double pos,double size,double viewport,double margin) {
        if(size+2*margin<=viewport) return (size-viewport)/2;
        return std::clamp(pos,-margin,size-viewport+margin);
    }
    void constrain(){
        x=limit(x,width*zoom,vw,16*dpi);
        y=limit(y,height*zoom,vh,16*dpi);
    }
    void scale(double z,double ax,double ay){
        z=std::clamp(z,0.01*dpi,32*dpi);
        x=(x+ax)*z/zoom-ax;
        y=(y+ay)*z/zoom-ay;
        zoom=z;
        constrain();
    }
    void pan(double dx,double dy){
        x-=dx; y-=dy; constrain();
    }
    int index(double sy) const {
        if(pages.empty()) return -1;
        auto it=std::upper_bound(pages.begin(),pages.end(),(sy+y)/zoom,
            [](double v,const Page& p){return v<p.top;});
        return std::max(0,int(it-pages.begin())-1);
    }
    double left(const Page& p) const {return (width-p.w)*zoom/2-x;}
    void go(int i){
        if(pages.empty()) return;
        auto& p=pages[std::clamp(i,0,int(pages.size())-1)];
        y=p.top*zoom-16*dpi;
        if(p.h*zoom<vh-32*dpi) y=p.top*zoom+(p.h*zoom-vh)/2;
        constrain();
    }
    void fit(int i,bool whole){
        if(pages.empty()) return;
        auto& p=pages.at(i);
        double z=(vw-32*dpi)/p.w;
        if(whole) z=std::min(z,(vh-32*dpi)/p.h);
        scale(z,0,0);
        x=(width*zoom-vw)/2;
        go(i);
    }
};

struct PrintFit {
    int x,y,w,h,rasterW,rasterH;
};
inline PrintFit fitPaper(double w,double h,int pw,int ph,int dx,int dy){
    double scale=std::min(pw/(dx*w),ph/(dy*h));
    int width=std::clamp(int(std::round(w*scale*dx)),1,pw);
    int height=std::clamp(int(std::round(h*scale*dy)),1,ph);
    double dpi=std::min({300.,double(dx),double(dy),4500./(scale*std::max(w,h))});
    return {(pw-width)/2,(ph-height)/2,width,height,
        std::max(1,int(std::round(w*scale*dpi))),std::max(1,int(std::round(h*scale*dpi)))};
}
