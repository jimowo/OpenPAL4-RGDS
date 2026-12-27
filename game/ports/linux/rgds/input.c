#include <SDL.h>
#include <stdio.h>
int main(void) {
    if(SDL_Init(SDL_INIT_GAMECONTROLLER)) { puts(SDL_GetError());return 1; }
    for(int i=0;i<SDL_NumJoysticks();i++) {
        SDL_Joystick *j=SDL_JoystickOpen(i);
        if(!j) continue;
        char id[33];
        SDL_JoystickGetGUIDString(SDL_JoystickGetGUID(j),id,sizeof(id));
        printf("%s %s axes=%d buttons=%d hats=%d\n",id,SDL_JoystickName(j),SDL_JoystickNumAxes(j),SDL_JoystickNumButtons(j),SDL_JoystickNumHats(j));
        char *mapping=SDL_GameControllerMappingForDeviceIndex(i);
        if(mapping){puts(mapping);SDL_free(mapping);}
        SDL_JoystickClose(j);
    }
    SDL_Quit();
}
