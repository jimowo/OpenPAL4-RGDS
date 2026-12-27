#include "pointer.h"
#include "cursor.h"
#include "lower.h"
#include <linux/input.h>
#include <sys/ioctl.h>
#include <fcntl.h>
#include <unistd.h>
#include <algorithm>
#include <cerrno>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace pal4::rgds {
Pointer::Pointer(SDL_Window* w):window(SDL_GetWindowID(w)),last(SDL_GetTicks()){
    const char* path=std::getenv("PAL4_RGDS_TOUCH");
    if(!path)return;
    fd=open(path,O_RDONLY|O_CLOEXEC|O_NONBLOCK);
    input_absinfo a{},b{};
    if(fd<0 || ioctl(fd,EVIOCGABS(ABS_MT_POSITION_X),&a)<0 ||
       ioctl(fd,EVIOCGABS(ABS_MT_POSITION_Y),&b)<0 ||
       a.maximum<=a.minimum || b.maximum<=b.minimum){
        if(fd>=0)close(fd);
        fd=-1;
        std::fprintf(stderr,"RGDS touch unavailable: %s\n",path);
        return;
    }
    minX=a.minimum;maxX=a.maximum;minY=b.minimum;maxY=b.maximum;
    rawX=a.value;rawY=b.value;
    std::fprintf(stderr,"RGDS lower touch %s X=%d..%d Y=%d..%d\n",path,minX,maxX,minY,maxY);
}
Pointer::~Pointer(){if(fd>=0)close(fd);cursor=-1;}
void Pointer::button(bool primary,bool down){
    bool& state=primary?left:right;
    if(state==down)return;
    state=down;
    SDL_Event e{};
    auto& b=e.button;
    b.type=down?SDL_MOUSEBUTTONDOWN:SDL_MOUSEBUTTONUP;
    b.windowID=window;b.timestamp=last;b.clicks=1;
    b.button=primary?SDL_BUTTON_LEFT:SDL_BUTTON_RIGHT;
    b.state=down?SDL_PRESSED:SDL_RELEASED;
    b.x=std::lround(x*(width-1)/639.f);b.y=std::lround(y*(height-1)/479.f);
    events.push_back(e);
}
void Pointer::move(float px,float py,bool force){
    px=std::clamp(px,0.f,639.f);py=std::clamp(py,0.f,479.f);
    SDL_Event e{};
    auto& m=e.motion;
    m.x=std::lround(px*(width-1)/639.f);m.y=std::lround(py*(height-1)/479.f);
    m.xrel=m.x-std::lround(x*(width-1)/639.f);m.yrel=m.y-std::lround(y*(height-1)/479.f);
    x=px;y=py;
    if(!force && !m.xrel && !m.yrel)return;
    m.type=SDL_MOUSEMOTION;m.windowID=window;m.timestamp=last;
    m.state=(left?SDL_BUTTON_LMASK:0)|(right?SDL_BUTTON_RMASK:0);
    events.push_back(e);
}
void Pointer::touch(bool down){
    if(!contact && lowerPanel.touch(down,int(639.f*(rawX-minX)/(maxX-minX)),int(479.f*(rawY-minY)/(maxY-minY))))return;
    if(down){
        if(!contact){button(true,false);button(false,false);block=true;}
        move(639.f*(rawX-minX)/(maxX-minX),479.f*(rawY-minY)/(maxY-minY),!contact);
        button(true,true);
    }else if(contact)button(true,false);
    contact=down;
}
void Pointer::readTouch(){
    if(fd<0)return;
    input_event ev{};
    for(int count=0;count<512;++count){
        auto n=read(fd,&ev,sizeof ev);
        if(n!=sizeof ev){
            if(n<0 && (errno==EAGAIN || errno==EINTR))break;
            lowerPanel.cancel();touch(false);close(fd);fd=-1;break;
        }
        if(ev.type==EV_SYN){
            if(ev.code==SYN_DROPPED){lost=true;finger=false;lowerPanel.cancel();touch(false);}
            if(ev.code==SYN_REPORT){if(!lost)touch(finger);lost=false;}
        }else if(!lost && ev.type==EV_ABS){
            if(ev.code==ABS_MT_SLOT)slot=ev.value;
            if(slot!=0)continue;
            if(ev.code==ABS_MT_TRACKING_ID)finger=ev.value>=0;
            if(ev.code==ABS_MT_POSITION_X)rawX=ev.value;
            if(ev.code==ABS_MT_POSITION_Y)rawY=ev.value;
        }
    }
}
void Pointer::poll(SDL_Window* w,Pad p){
    SDL_GetWindowSize(w,&width,&height);
#ifdef PAL4_RGDS_POINTER_REPLAY
    if(!std::getenv("PAL4_TEST_WALK") && !std::getenv("PAL4_TEST_FREEZE")){
#include "pointer_replay.inc"
    }
#endif
    auto now=SDL_GetTicks();
    float dt=std::min(0.08f,(now-last)/1000.f);
    last=now;
    if(p.toggle && !prior.toggle){
        enabled=!enabled;
        waitRelease=!enabled;
        if(!contact){button(true,false);button(false,false);}
        block=true;
        if(enabled)move(x,y,true);
    }
    if(!p.left && !p.right && !p.up && !p.down && std::hypot(p.dx,p.dy)<0.20f)
        waitRelease=false;
    readTouch();
    if(enabled && !contact){
        float mag=std::hypot(p.dx,p.dy);
        if(mag>0.20f){
            float f=(std::min(mag,1.f)-0.20f)/0.80f;
            float dist=dt*(25.f+430.f*f*f)/mag;
            move(x+p.dx*dist,y+p.dy*dist);
        }
        if(!p.left && !p.right)block=false;
        if(!block){button(true,p.left);button(false,p.right);}
        if(p.up!=p.down && (p.up!=prior.up || p.down!=prior.down || SDL_TICKS_PASSED(now,repeat))){
            SDL_Event e{};
            e.wheel.type=SDL_MOUSEWHEEL;e.wheel.windowID=window;e.wheel.timestamp=now;
            e.wheel.y=p.up?1:-1;e.wheel.preciseY=float(e.wheel.y);
            events.push_back(e);
            repeat=now+((p.up!=prior.up || p.down!=prior.down)?340:110);
        }
    }
    cursor=(enabled || contact)?int(std::lround(y)*640+std::lround(x)):-1;
    prior=p;
}
}
