// Diagnostic builds only. Feed the same EV_ABS/SYN_REPORT parser without
// writing to a real input device. Test either touch or controller on Settings.
static int writer=-1;
static unsigned begin=SDL_GetTicks();
static int phase=0;
const unsigned elapsed=SDL_GetTicks()-begin;
if(std::getenv("PAL4_TEST_TOUCH") || std::getenv("PAL4_TEST_MENU7")){
    if(writer<0){
        if(fd>=0)close(fd);
        int pair[2];
        if(pipe2(pair,O_NONBLOCK|O_CLOEXEC)!=0)std::abort();
        fd=pair[0];writer=pair[1];
    }
    auto send=[&](unsigned short type,unsigned short code,int value){
        input_event ev{};
        ev.type=type;ev.code=code;ev.value=value;
        if(write(writer,&ev,sizeof ev)!=sizeof ev)std::abort();
    };
    if(std::getenv("PAL4_TEST_MENU7")){
        if(replayContact>0){
            send(EV_ABS,ABS_MT_TRACKING_ID,replayContact);
            send(EV_ABS,ABS_MT_POSITION_X,542);
            send(EV_ABS,ABS_MT_POSITION_Y,42+66*(replayContact-1));
            send(EV_SYN,SYN_REPORT,0);
            replayContact=-1;
        }else if(replayContact<0){
            send(EV_ABS,ABS_MT_TRACKING_ID,-1);
            send(EV_SYN,SYN_REPORT,0);
            replayContact=0;
        }
    }else if(!phase && elapsed>=2500){
        send(EV_ABS,ABS_MT_TRACKING_ID,1);
        send(EV_ABS,ABS_MT_POSITION_X,562);
        send(EV_ABS,ABS_MT_POSITION_Y,432);
        send(EV_SYN,SYN_REPORT,0);
        phase=1;
    }else if(phase==1 && elapsed>=2660){
        send(EV_ABS,ABS_MT_POSITION_X,566);
        send(EV_SYN,SYN_REPORT,0);
        phase=2;
    }else if(phase==2 && elapsed>=2800){
        send(EV_ABS,ABS_MT_TRACKING_ID,-1);
        send(EV_SYN,SYN_REPORT,0);
        phase=3;
        std::fprintf(stderr,"Pointer replay: lower tap and drag\n");
    }
}else{
    p={};
    if(!phase && elapsed>=1200){p.toggle=true;phase=1;}
    if(phase==1){
        if(x<561)p.dx=.77f;
        if(y<430)p.dy=.60f;
        if(x>=561 && y>=430){phase=2;begin=SDL_GetTicks();}
    }else if(phase==2 && elapsed>=400){
        p.left=true;phase=3;
        std::fprintf(stderr,"Pointer replay: mouse click %.1f %.1f\n",x,y);
    }else if(phase==3){
        p.left=elapsed<540;
        if(!p.left)phase=4;
    }else if(phase==4 && elapsed>=2600){
        p.up=true;phase=5;
    }else if(phase==5 && elapsed>=4100){
        p.right=true;phase=6;
    }else if(phase==6 && elapsed>=4900){
        p.toggle=true;phase=7;
    }
}
