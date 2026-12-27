#pragma once
#include <SDL.h>
#include <deque>
#include <cstdint>

namespace pal4::rgds {
#ifdef PAL4_RGDS_POINTER_REPLAY
inline int replayContact=0;
#endif
struct Pad {
    bool toggle, left, right, up, down;
    float dx,dy;
};
class Pointer {
    int fd=-1, slot=0, rawX=0,rawY=0, minX=0,minY=0,maxX=639,maxY=479;
    int width=640,height=480;
    float x=320,y=240;
    uint32_t window=0, last=0, repeat=0;
    bool enabled=false, finger=false, contact=false, lost=false;
    bool left=false,right=false,block=false,waitRelease=false;
    Pad prior{};
    std::deque<SDL_Event> events;
    void button(bool primary,bool down);
    void move(float px,float py,bool force=false);
    void touch(bool down);
    void readTouch();
public:
    explicit Pointer(SDL_Window*);
    ~Pointer();
    Pointer(const Pointer&)=delete;
    Pointer& operator=(const Pointer&)=delete;
    bool touching() const {return contact;}
    bool mirror() const {return enabled;}
    bool active() const {return enabled || waitRelease;}
    void poll(SDL_Window*,Pad);
    bool pop(SDL_Event& e){
        if(events.empty())return false;
        e=events.front();events.pop_front();return true;
    }
};
}
