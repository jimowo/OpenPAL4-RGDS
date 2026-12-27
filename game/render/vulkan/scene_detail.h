#pragma once
#include "native_dff_frustum.h"
#include <cstdlib>

namespace pal4::vulkan {
// Optional detail budget for dense, masked scenery layers. World-space distance
// avoids popping while rotating the camera. Keep large silhouettes longer.
inline double DetailLimitSquared(const DffWorldBox& box,const DffMatrix& transform){
    if(!box.valid)return INFINITY;
    double radius2=0;
    for(int i=0;i<3;++i){
        double half=0;
        for(int j=0;j<3;++j)half+=std::abs(transform[j][i])*box.extent[j];
        radius2+=half*half;
    }
    if(!std::isfinite(radius2) || radius2>400.*400.)return INFINITY;
    double scale=1.;
#ifdef PAL4_RGDS_STATIC_MESH
    static const double budget=[]{
        const char* option=std::getenv("PAL4_RGDS_FOLIAGE");
        const int percent=option?std::atoi(option):100;
        return percent>=20 && percent<=100?percent*.01:1.;
    }();
    scale=budget;
#endif
    const double range=1300.*scale+(1.+5.*scale)*std::sqrt(radius2);
    return range*range;
}
inline bool DistantDetail(const DffWorldBox& box,const DffMatrix& transform,
                          const std::array<double,3>& eye){
    double distance2=0;
    for(int i=0;i<3;++i){
        const double delta=box.world[i]-eye[i];
        distance2+=delta*delta;
    }
    return std::isfinite(distance2) && distance2>DetailLimitSquared(box,transform);
}
}
