if(o.hidden && std::getenv("PAL4_RGDS_QA") && std::getenv("PAL4_TEST_WALK")){
    static int n=0;
    pad={};
    if(n || panelMode.fieldFrames>=30){
        ++n;
        if(n<31)pad.up=true;
        if(n>=41 && n<71)pad.y=.5f;
        if(n>=81 && n<91)pad.up=pad.right=true;
        if(n>=101 && n<181){
            int k=(n-101)%20;
            pad.previous_category.held=k<8;
            if(k>=2 && k<13)switch((n-101)/20){
                case 0:pad.down=true;break;
                case 1:pad.up=true;break;
                case 2:pad.right=true;break;
                case 3:pad.left=true;break;
            }
        }
        if(n%5==1 && h.players.Prepared() && h.game_camera){
            auto& p=h.players.Slots()[h.players.Leader()];
            std::fprintf(stderr,"WALK %d t=%u pos=%.1f,%.1f anim=%s input=%.2f,%.2f camera=%.1f map=%d\n",
                n,SDL_GetTicks(),p.position[0],p.position[2],std::string(p.animation).c_str(),
                h.input_x,h.input_y,h.game_camera->Pose().requested_distance,int(pal4::rgds::lowerPanel.zoom));
        }
        if(n>=186)running=false;
    }
}
