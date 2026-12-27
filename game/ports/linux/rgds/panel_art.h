#pragma once
#include "lower.h"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <vector>
namespace pal4::rgds {
struct PanelArt {
    static constexpr unsigned baseSize=640*480,tileSize=172*Lower::buttonHeight,tileCount=6*Lower::count,footerSize=428*44;
    static const uint32_t* skin(){
        static const auto pixels=[]{
            std::vector<uint32_t> data;
            if(auto* file=std::fopen("assistant.bin","rb")){
                char id[8];
                if(std::fread(id,1,8,file)==8 && !std::memcmp(id,"PAL4ART3",8)){
                    data.resize(baseSize+tileCount*tileSize+2*footerSize+428*409);
                    if(std::fread(data.data(),4,data.size(),file)!=data.size())data.clear();
                }
                std::fclose(file);
            }
            std::fprintf(stderr,"RGDS assistant skin=%s\n",data.empty()?"fallback":"jade");
            return data;
        }();
        return pixels.empty()?nullptr:pixels.data();
    }
    static void blit(const uint32_t* src,int x,int y,int w,int h){
        for(int j=0;j<h;++j)std::memcpy(row(y+j)+x,src+w*j,w*4);
    }
    static void capture(const char* name){
        if(!std::getenv("PAL4_RGDS_QA") || !std::getenv("PAL4_RGDS_PANEL_CAPTURE"))return;
        if(auto* file=std::fopen(name,"wb")){
            for(int j=0;j<480;++j)std::fwrite(row(j),4,640,file);
            std::fclose(file);
        }
    }
    static constexpr uint8_t labels[][480]={
#include "map_labels.inc"
    };
    static constexpr uint32_t ink=0x0c1b25,gold=0xffd88c;
    static uint32_t* row(int y){
        return reinterpret_cast<uint32_t*>(lowerPanel.pixels+y*lowerPanel.pitch);
    }
    static void box(int x,int y,int w,int h,uint32_t color){
        for(int j=y;j<y+h;++j)std::fill_n(row(j)+x,w,color);
    }
    static void label(int id,int x,int y,uint32_t color){
        for(int j=0;j<40;++j)for(int i=0;i<96;++i)
            if(labels[id][j*12+i/8]&(1<<(i%8)))row(y+j)[x+i]=color;
    }
    static void button(int n,unsigned mask,int depth){
        const bool unlocked=mask&(1u<<Lower::pages[n]);
        const int y=12+Lower::step*n;
        if(const auto* atlas=skin()){
            blit(atlas+baseSize+(((unlocked?3:0)+depth)*Lower::count+n)*tileSize,456,y,172,Lower::buttonHeight);
            return;
        }
        box(456,y,172,Lower::buttonHeight,ink);
        const uint32_t edge=unlocked?(depth?gold:0x35666b):(depth?0x72818a:0x21333c);
        const uint32_t fill=unlocked?(depth==2?0x397672:depth?0x265b60:0x18434b):0x182934;
        box(456+depth*2,y+3*depth,172-4*depth,Lower::buttonHeight-4*depth,edge);
        box(458+depth*2,y+2+3*depth,168-4*depth,Lower::buttonHeight-4-4*depth,fill);
        box(456+depth*2,y+15+depth,4,30,unlocked?gold:0x52646b);
        label(n,494,y+10+depth*2,unlocked?0xffedc3:0x627985);
    }
    static void frame(unsigned mask){
        if(const auto* atlas=skin()){
            blit(atlas,0,0,640,480);
            for(int n=0;n<Lower::count;++n)if(mask&(1u<<Lower::pages[n]))button(n,mask,0);
            return;
        }
        box(0,0,640,480,ink);
        box(12,12,432,456,0x31545c);
        box(14,14,428,452,0x112935);
        for(int n=0;n<Lower::count;++n)button(n,mask,0);
    }
    static void standby(){
        frame(0);
        if(!skin())label(9,180,216,gold);
        capture("/tmp/pal4-standby.bgrx");
    }
};
}
