#pragma once
namespace pal4::rgds {
// Startup and scene changes can transiently expose one controllable frame.
// A missing HUD alone must never request the shared framebuffer.
struct PanelMode {
    unsigned fieldFrames=0;
    static constexpr unsigned readyFrames=30;
    void reset(){fieldFrames=0;}
    bool assistant(bool started,bool field,bool manualMirror,bool interactive){
        if(!started)reset();
        else if(fieldFrames<readyFrames){
            if(field)++fieldFrames;
            else fieldFrames=0;
        }
        return !manualMirror && (fieldFrames<readyFrames || !interactive);
    }
};
}
