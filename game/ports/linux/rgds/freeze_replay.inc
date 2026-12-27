// Isolated QA: run the real dialog presentation service without a script wait.
if(o.hidden && std::getenv("PAL4_RGDS_QA") && std::getenv("PAL4_TEST_FREEZE")){
    static unsigned n=0,errors=0,visible=0;
    static std::unique_ptr<pal4::portable::DialogServices> original;
    static uint8_t* scan=nullptr;
    static std::vector<uint8_t> snapshot;
    auto& lower=pal4::rgds::lowerPanel;
    if(n || (panelMode.fieldFrames>=30 && h.dialog && h.dialog_assets && lower.pixels)){
        if(!n){
            original=std::move(h.dialog);
            h.dialog=std::make_unique<pal4::portable::DialogServices>(*h.dialog_assets,h.media_generation);
            scan=lower.pixels;
            snapshot.assign(scan,scan+480*lower.pitch);
        }
        if(n && n<=320){
            const bool mirror=n>248 && n<=288;
            bool dialog=h.dialog->View().visible;
            visible+=dialog;
            if(lower.showing==mirror || (dialog && lower.interactive) ||
                scan!=lower.pixels || (n%40==36 && !std::equal(snapshot.begin(),snapshot.end(),scan)))++errors;
            if(n%20==10)std::fprintf(stderr,"FREEZE frame=%u dialog=%d assistant=%d input=%d errors=%u\n",
                n,dialog,lower.showing,lower.interactive,errors);
            if(dialog && n%40==10){
                lower.touch(true,140,120);lower.touch(false,140,120);
                lower.touch(true,540,38);lower.touch(false,540,38);
                if(lower.pressed>=0 || lower.zoom)++errors;
            }
        }
        mirrorToggle=n==248 || n==288;
        if(n<320 && n%40==0)h.dialog->PresentText("青鸾峰");
        if(n<320 && n%40==36)h.dialog->ClosePresentation();
        if(n==320){
            h.dialog=std::move(original);
            std::fprintf(stderr,"FREEZE %s dialogs=8 visible=%u errors=%u resumed=%d\n",
                !errors && visible==288 && lower.interactive?"PASS":"FAIL",visible,errors,lower.interactive);
            running=false;
        }
        ++n;
    }
}
