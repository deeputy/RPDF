#pragma once
#include "Layout.h"

namespace input {
enum class Wheel { zoom, vertical, horizontal };

inline Wheel wheel(bool horizontal, bool touchpad, bool right, bool shift, bool ctrl){
    if(horizontal) return Wheel::horizontal;
    if(right || shift || (touchpad && !ctrl)) return Wheel::vertical;
    return Wheel::zoom;
}

struct Gesture {
    enum class Kind { none, pan, pinch };
    Kind kind=Kind::none;
    double x=0,y=0,distance=0;
    void reset(){kind=Kind::none;}
    bool update(Layout& view,Kind next,double nx,double ny,double span,bool begin,bool end){
        bool scaled=false;
        if(!begin && kind==next){
            if(next==Kind::pan) view.pan(nx-x,ny-y);
            else if(distance>0 && span>0){
                const double factor=span/distance;
                view.scale(view.zoom*factor,x,y);
                view.pan(nx-x,ny-y);
                scaled=true;
            }
        }
        x=nx; y=ny; distance=span;
        kind=end?Kind::none:next;
        return scaled;
    }
};
}
