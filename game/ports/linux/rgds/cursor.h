#pragma once
#include <atomic>
#include <cstdint>

namespace pal4::rgds {
// Both CRTCs scan the same XRGB8888 buffer. Keep the game image and save
// thumbnails cursor-free; add the pointer only after the Vulkan readback.
inline std::atomic<int> cursor{-1};
inline void drawCursor(void* pixels, unsigned pitch) {
    int p=cursor.load();
    if(p<0)return;
    int x=p%640,y=p/640;
    for(int j=-9;j<=9;++j)for(int i=-9;i<=9;++i){
        if(x+i<0 || x+i>=640 || y+j<0 || y+j>=480)continue;
        const int r=i*i+j*j;
        bool ring=r>=25 && r<=64;
        bool cross=(i>=-1 && i<=1) || (j>=-1 && j<=1);
        if(!ring && !cross)continue;
        bool bright=(r>=34 && r<=49) || i==0 || j==0;
        auto* row=reinterpret_cast<uint32_t*>(static_cast<uint8_t*>(pixels)+(y+j)*pitch);
        row[x+i]=bright?0xffffe754u:0xff101824u;
    }
}
}
