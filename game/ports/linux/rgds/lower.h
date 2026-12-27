#pragma once
#include <cstdint>
namespace pal4::rgds {
// UI thread only. The display owner unregisters before releasing scanout.
struct Lower {
    void* owner{};
    bool (*select)(void*,bool){};
    uint8_t* pixels{};
    unsigned pitch{};
    bool showing{},held{},zoom{};
    int pressed=-1;
    uint8_t* spare{};
    bool (*publish)(void*){};
    bool interactive{};
    void cancel(){pressed=-1;}
    void show(bool on) {
        if(on!=showing && select && select(owner,on)) showing=on;
    }
    static constexpr int pages[]={0,1,2,3,4,5,6};
    static constexpr int count=sizeof(pages)/sizeof(pages[0]);
    static constexpr int step=66,buttonHeight=60;
    static int hit(int x,int y) {
        if(x<456 || x>=628 || y<12 || y>=468 || (y-12)%step>=buttonHeight)return -1;
        return pages[(y-12)/step];
    }
    bool touch(bool down,int x,int y) {
        if(held){
            if(pressed!=hit(x,y))cancel();
            held=down;
            return true;
        }
        if(!showing || !down)return false;
        held=true;
        if(!interactive){cancel();return true;}
        pressed=hit(x,y);
        if(x>=12 && x<444 && y>=12 && y<468)zoom=!zoom;
        return true;
    }
};
inline Lower lowerPanel;
}
