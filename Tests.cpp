#include "Input.h"
#include "Layout.h"
#include <cassert>
#include <iostream>
int main(){
    using input::Wheel;
    using input::wheel;
    assert(wheel(false,false,false,false,false)==Wheel::zoom);
    assert(wheel(false,false,true,false,false)==Wheel::vertical);
    assert(wheel(false,false,false,true,false)==Wheel::vertical);
    assert(wheel(false,true,false,false,false)==Wheel::vertical);
    assert(wheel(false,true,false,false,true)==Wheel::zoom);
    assert(wheel(true,true,false,false,false)==Wheel::horizontal);
    Layout touch;
    touch.assign({{2000,2000}});
    touch.pan(-300,-400);
    input::Gesture g;
    using K=input::Gesture::Kind;
    g.update(touch,K::pan,100,100,0,true,false);
    g.update(touch,K::pan,120,70,0,false,true);
    assert(touch.x==280 && touch.y==430);
    g.update(touch,K::pinch,220,170,100,true,false);
    assert(g.update(touch,K::pinch,250,180,200,false,false));
    assert(touch.zoom==2 && touch.x==750 && touch.y==1020);
    g.update(touch,K::pinch,220,170,100,false,true);
    assert(touch.zoom==1 && touch.x==280 && touch.y==430);
    g.update(touch,K::pinch,10,10,0,true,false);
    assert(!g.update(touch,K::pinch,10,10,30,false,true));
    assert(touch.zoom==1 && touch.x==280);
    g.update(touch,K::pan,10,100,0,true,false);
    g.reset();
    g.update(touch,K::pan,30,200,0,false,true);
    assert(touch.y==430);
    Layout l;
    assert(l.index(10)==-1);
    l.assign({{1200,1600},{900,1100},{1500,1000}});
    l.fit(0,false);
    assert(std::abs(l.left(l.pages[0])-16)<1e-8);
    l.scale(2,450,300);
    l.pan(-100,-500);
    for(int i=1;i<=1000;i++){
        double x=i%899,y=i%599;
        double a=(x+l.x)/l.zoom,b=(y+l.y)/l.zoom;
        l.scale(l.zoom*1.14,x,y);
        assert(std::abs(a*l.zoom-l.x-x)<1e-7);
        assert(std::abs(b*l.zoom-l.y-y)<1e-7);
        l.scale(l.zoom/1.14,x,y);
    }
    l.pan(80,100);
    double x=l.x,y=l.y;
    l.pan(-80,-100);
    assert(l.x==x+80 && l.y==y+100);
    for(int i=0;i<3;i++){
        l.fit(i,true);
        assert(l.index(l.vh/2)==i);
        assert(l.pages[i].h*l.zoom<=l.vh-31.99);
    }
    l.scale(100,0,0); assert(l.zoom==32);
    l.pan(-1e10,-1e10); assert(l.index(0)==2);
    l.scale(0,0,0); assert(l.zoom==0.01);
    l.assign(std::vector<Page>(100000,{800,1200}));
    l.scale(32,0,0); l.go(99999); assert(l.index(300)==99999);
    for(auto p : {Page{800,1100},Page{1100,800},Page{400,400}}){
        for(int dy : {300,600,1200}){
            auto f=fitPaper(p.w,p.h,4800,dy*11,600,dy);
            assert(f.x>=0 && f.y>=0 && f.x*2+f.w<=4800 && f.y*2+f.h<=dy*11);
            assert(f.w==4800 || f.h==dy*11);
            assert(std::abs(double(f.w)*dy/(600.*f.h)-p.w/p.h)<0.001);
            assert(std::max(f.rasterW,f.rasterH)<=4500);
        }
    }
    std::cout<<"Layout and input OK\n";
}
