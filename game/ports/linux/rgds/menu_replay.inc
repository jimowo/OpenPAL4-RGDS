// Diagnostic build only. Read the live toolbar after actual lower-screen events.
if(o.hidden && std::getenv("PAL4_TEST_MENU7") && std::getenv("PAL4_RGDS_QA")){
    static unsigned step=0,ticks=0,slot=1,expected=0,toolbar=0;
    ++ticks;
    if(step==1 && system_input && ticks==20)capture=true;
    // Optional isolated fixture: toggle only the fourth inventory flag in
    // this disposable session. No save is exported.
    static bool fixture=false;
    if(!fixture && step==0 && showLowerMap && std::getenv("PAL4_TEST_FORGE_ROSTER")){
        fixture=true;ticks=0;
        const_cast<pal4::portable::PlayerSlot&>(h.players.Slots()[3]).inventory_enabled=true;
        slot=5;
    }
    if(step==0 && showLowerMap && lowerMask && ticks>=40 && panelMode.fieldFrames>=30){
        expected=lowerMask;
        std::fprintf(stderr,"MENU7 tap=%u mask=%u entry0=%d roster4=%d\n",slot,expected,
            int(h.game_entries.Get(0).value_or(0)),int(h.players.Slots()[3].inventory_enabled));
        pal4::rgds::replayContact=slot;
        step=1;ticks=0;
    }else if(step==1 && ticks>=22){
        const bool enabled=expected&(1u<<(slot-1));
        if(system_input){
            toolbar=0;
            for(unsigned n=1;n<=7;++n)if(rmlSystemViews->ToolbarButtonEnabled(n))toolbar|=1u<<(n-1);
            const auto page=rmlSystemViews->Observe().selected;
            std::fprintf(stderr,"MENU7 tap=%u actual=%u toolbar=%u expected=%u\n",slot,page,toolbar,expected);
            std::filesystem::copy_file(o.logs/"frame.bmp",o.logs/("menu7-"+std::to_string(slot)+".bmp"),
                std::filesystem::copy_options::overwrite_existing);
            if(!enabled || page!=slot || toolbar!=expected)throw std::runtime_error("MENU7 mismatch");
            step=2;ticks=0;
        }else{
            if(enabled || !showLowerMap || (toolbar&(1u<<(slot-1))))throw std::runtime_error("MENU7 tap not dispatched");
            std::fprintf(stderr,"MENU7 tap=%u locked confirmed\n",slot);
            step=3;
        }
    }else if(step==2){
        if(system_input && ticks%8==0)rmlSystemViews->Gamepad(SystemGamepadAction::key,1u);
        if(!system_input && showLowerMap)step=3;
    }
    if(step==3){
        if(++slot==8 || (fixture && slot==6 && (toolbar&16u))){std::fprintf(stderr,"MENU7 PASS\n");running=false;step=4;}
        else{step=0;ticks=0;}
    }
}
