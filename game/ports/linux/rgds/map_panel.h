#pragma once
#include "panel_art.h"
#include "ui/game/minimap.h"
#include <algorithm>
#include <cstdlib>
#include <array>
#include <utility>

namespace pal4::rgds {
class MapPanel : private PanelArt {
    int animated=-1,depth=0;
    uint32_t began=0,released=0;
    bool releasing=false;
    int feedback(unsigned mask,uint32_t now,bool repaint){
        auto& p=lowerPanel;
        if(animated>=0 && Lower::pages[animated]!=p.pressed){
            button(animated,mask,0);
            animated=-1;
        }
        if(p.pressed<0)return -1;
        if(animated<0){
            for(int i=0;i<Lower::count;++i)if(Lower::pages[i]==p.pressed)animated=i;
            if(animated<0)return -1;
            began=now;depth=0;releasing=false;
        }
        // A quick tap stays visible even when down/up arrived in one poll.
        if(!p.held && now-began>=64 && !releasing){released=now;releasing=true;}
        int step=(now-began<24 || releasing)?1:2;
        if(releasing && now-released>=32)step=0;
        if(step!=depth || repaint)button(animated,mask,step);
        depth=step;
        if(step)return -1;
        const int page=p.pressed;
        animated=-1;p.cancel();
        return (mask&(1u<<page))?page:-1;
    }
    struct Key {
        const void* image;
        int x,y;
        unsigned mask;
        bool zoom,alpha,valid;
        bool operator==(const Key&)const=default;
    } prior{};
    uint32_t next=0;
    // Track every intermediate fog brush between 8 Hz updates, including turns.
    int left=0,right=0,top=0,bottom=0;
    int anchorX=0,anchorY=0;
    void draw(const portable::Texture* t,Key key,bool full){
        if(full)frame(key.mask);
        if(!t || !t->width || !t->height || t->rgba.size()<size_t(t->width)*t->height*4){
            if(!skin())label(9,180,216,gold);
            return;
        }
        const auto& rgba=t->rgba.Read();
        const int w=t->width,h=t->height;
        const float scale=std::min(406.f/w,388.f/h)*(key.zoom?2.f:1.f);
        const int cx=key.valid?std::clamp(key.x,0,w-1):w/2;
        const int cy=key.valid?std::clamp(key.y,0,h-1):h/2;
        auto offset=[&](int extent,int size,int center){
            const int total=int(size*scale);
            return total<=extent?(extent-total)/2:std::clamp(extent/2-int(center*scale),extent-total,0);
        };
        // Keep the close-up still until the marker leaves the centre area.
        const bool pan=full || !prior.valid || std::abs(cx-anchorX)*scale>90 ||
                       std::abs(cy-anchorY)*scale>86;
        if(pan){anchorX=cx;anchorY=cy;}
        const int ox=offset(406,w,anchorX),oy=offset(388,h,anchorY);
        int beginX=-11,endX=417,beginY=-10,endY=399;
        if(!full && (!key.zoom || !pan) && key.valid && prior.valid && key.alpha==prior.alpha){
            const int margin=12+(key.alpha?int(31*scale):0);
            beginX=std::clamp(ox+int(left*scale)-margin,-11,417);
            endX=std::clamp(ox+int(right*scale)+margin,-11,417);
            beginY=std::clamp(oy+int(top*scale)-margin,-10,399);
            endY=std::clamp(oy+int(bottom*scale)+margin,-10,399);
        }
        int samples[406];
        for(int i=0;i<406;++i)samples[i]=int((i-ox)/scale);
        // Write one sequential span per scanline to uncached DRM memory.
        const auto* atlas=skin();
        const auto* bed=atlas?atlas+baseSize+tileCount*tileSize+2*footerSize:nullptr;
        uint32_t line[428];
        for(int j=beginY;j<endY;++j){
            if(bed)std::copy_n(bed+(j+10)*428+11+beginX,endX-beginX,line+11+beginX);
            else std::fill(line+11+beginX,line+11+endX,0x112935);
            int sy=int((j-oy)/scale);
            if(j>=oy && j>=0 && j<388 && sy<h){
                auto* dst=line+11;
                const auto* src=rgba.data()+size_t(sy)*w*4;
                for(int i=std::max({0,ox,beginX});i<std::min(406,endX) && samples[i]<w;++i){
                    auto* p=src+4*samples[i];
                    // Opaque maps pad the unused margins with pure black.
                    if(!key.alpha && !(p[0]|p[1]|p[2]))continue;
                    unsigned a=key.alpha?p[3]:255;
                    if(a==255){dst[i]=(p[0]<<16)|(p[1]<<8)|p[2];continue;}
                    if(!a)continue;
                    // Composite against the actual map background, including
                    // partially revealed fog edges, instead of fading to black.
                    const unsigned inv=255-a;
                    const unsigned bg=dst[i];
                    dst[i]=(((p[0]*a+((bg>>16)&255)*inv+127)/255)<<16) |
                           (((p[1]*a+((bg>>8)&255)*inv+127)/255)<<8) |
                            ((p[2]*a+(bg&255)*inv+127)/255);
                }
            }
            std::copy_n(line+11+beginX,endX-beginX,row(24+j)+25+beginX);
        }
        if(key.valid){
            int x=25+ox+int(cx*scale),y=24+oy+int(cy*scale);
            for(int j=-10;j<=10;++j)for(int i=-10;i<=10;++i){
                int r=i*i+j*j;
                if(r<=100)row(y+j)[x+i]=r>64?ink:r>25?0xfff4c5:0xef502c;
            }
        }
        if(!full)return;
        if(const auto* atlas=skin()){
            blit(atlas+baseSize+tileCount*tileSize+(key.zoom?footerSize:0),14,423,428,44);
            capture(key.zoom?"/tmp/pal4-close.bgrx":"/tmp/pal4-region.bgrx");
            return;
        }
        box(34,423,388,1,0x35666b);
        label(key.zoom?8:7,180,425,gold);
        box(302,442,14,2,gold);
        if(!key.zoom)box(308,436,2,14,gold);
    }
public:
    int update(bool assistant,bool field,const portable::SceneMinimap* map,unsigned mask,uint32_t now){
        auto& panel=lowerPanel;
        bool repaint=false;
        if(!panel.pixels)return -1;
        panel.interactive=assistant && field;
        if(!panel.interactive){
            panel.cancel();
            if(animated>=0)button(animated,prior.mask,0);
            animated=-1;
            // Keep the last scanout intact across dialogue, menus and R3.
            panel.show(assistant);
            return -1;
        }
        const auto pos=map?map->Player():portable::MinimapPlayer{};
        left=std::min(left,pos.grid_x);right=std::max(right,pos.grid_x);
        top=std::min(top,pos.grid_y);bottom=std::max(bottom,pos.grid_y);
        if(!panel.showing || int32_t(now-next)>=0 || prior.zoom!=panel.zoom || prior.mask!=mask){
            next=now+125;
            auto* image=map?map->ActiveImage():nullptr;

            Key key{image,pos.grid_x,pos.grid_y,mask,panel.zoom,map && map->DisplayMode()==2,pos.valid};
            if(!panel.showing || !(key==prior) || (key.alpha && (left!=right || top!=bottom))){
                repaint=!panel.showing || key.mask!=prior.mask ||
                     key.zoom!=prior.zoom || key.image!=prior.image;
                // Only full repaints use the second scanout. Movement retains
                // the small dirty rectangle path, without copying the whole FB.
                const bool swap=repaint && panel.showing && panel.spare && panel.publish;
                if(swap)std::swap(panel.pixels,panel.spare);
                draw(image,key,repaint);
                if(swap && !panel.publish(panel.owner)){
                    std::swap(panel.pixels,panel.spare);
                    next=now;
                    return -1;
                }
                prior=key;
                left=right=key.x;top=bottom=key.y;
            }
            panel.show(true);
            // Keep the original touch mirror if the driver rejects this scanout.
            if(!panel.showing)panel.pixels=nullptr;
        }
        return feedback(mask,now,repaint);
    }
};
}
