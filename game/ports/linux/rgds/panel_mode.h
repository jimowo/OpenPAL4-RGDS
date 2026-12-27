#pragma once
namespace pal4::rgds {
// Field readiness is used by diagnostic replays only, never to select a screen.
struct PanelMode {
    unsigned fieldFrames=0;
    void reset(){fieldFrames=0;}
    void observe(bool field){
        if(!field)reset();
        else if(fieldFrames<30)++fieldFrames;
    }
};
}
