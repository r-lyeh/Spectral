// St<<15|Bk<<14|RS<<13|LS<<12  // 4 extra buttons (thumbs+menus)
// RT<<11|LT<<10|RB<< 9|LB<< 8  // 4 extra buttons (shoulders)
//  Y<< 7| X<< 6| B<< 5| A<< 4  // 4 buttons
//  D<< 3| U<< 2| R<< 1| L<< 0; // d-pad

enum {
    PADVK_L  = 0,
    #define PAD_L (1 <<  0)
    PADVK_R  = 1,
    #define PAD_R (1 <<  1)
    PADVK_U  = 2,
    #define PAD_U (1 <<  2)
    PADVK_D  = 3,
    #define PAD_D (1 <<  3)
    PADVK_A  = 4,
    #define PAD_A (1 <<  4)
    PADVK_B  = 5,
    #define PAD_B (1 <<  5)
    PADVK_X  = 6,
    #define PAD_X (1 <<  6)
    PADVK_Y  = 7,
    #define PAD_Y (1 <<  7)
    PADVK_LB = 8,
    #define PAD_LB (1 <<  8)
    PADVK_RB = 9,
    #define PAD_RB (1 <<  9)
    PADVK_LT = 10,
    #define PAD_LT (1 << 10)
    PADVK_RT = 11,
    #define PAD_RT (1 << 11)
    PADVK_LS = 12,
    #define PAD_LS (1 << 12)
    PADVK_RS = 13,
    #define PAD_RS (1 << 13)
    PADVK_BK = 14,
    #define PAD_BK (1 << 14)
    PADVK_ST = 15,
    #define PAD_ST (1 << 15)
    PADVK_ON = 16,
    #define PAD_ON (1 << 16)
};

static
unsigned gamepad_update(SDL_Gamepad *dev, float deadzoneX, float deadzoneY) {

    if (!dev) {
        return 0;
    }

    #define BUTTON(x) (unsigned)SDL_GetGamepadButton(dev, SDL_GAMEPAD_BUTTON_##x)
    #define AXIS(x)   (SDL_GetGamepadAxis(dev, SDL_GAMEPAD_AXIS_##x) / 32767.f)

    unsigned U = BUTTON(DPAD_UP);
    unsigned D = BUTTON(DPAD_DOWN);
    unsigned L = BUTTON(DPAD_LEFT);
    unsigned R = BUTTON(DPAD_RIGHT);

    unsigned A = BUTTON(SOUTH);
    unsigned B = BUTTON(EAST);
    unsigned X = BUTTON(WEST);
    unsigned Y = BUTTON(NORTH);

    unsigned Bk= BUTTON(BACK);
    unsigned St= BUTTON(START);

    unsigned LB = BUTTON(LEFT_SHOULDER);
    unsigned RB = BUTTON(RIGHT_SHOULDER);
    unsigned LS = BUTTON(LEFT_STICK);
    unsigned RS = BUTTON(RIGHT_STICK);

    unsigned LT = AXIS(LEFT_TRIGGER)  >= 0.15f; // @todo: deadzoneLT
    unsigned RT = AXIS(RIGHT_TRIGGER) >= 0.15f; // @todo: deadzoneRT

    float lx = AXIS(LEFTX), ly = -AXIS(LEFTY); // positive is up

    #undef BUTTON
    #undef AXIS

    if( (lx*lx) > (deadzoneX*deadzoneX) )
        if( lx < 0 ) L = 1;
        else
        if( lx > 0 ) R = 1;

    if( (ly*ly) > (deadzoneY*deadzoneY) )
        if( ly < 0 ) D = 1;
        else
        if( ly > 0 ) U = 1;

    if( deadzoneX < 0 ) { unsigned SWAP = L; L = R; R = SWAP; }
    if( deadzoneY < 0 ) { unsigned SWAP = D; D = U; U = SWAP; }

    return 1<<16
        | St<<15|Bk<<14|RS<<13|LS<<12  // 4 extra buttons (thumbs+menus)
        | RT<<11|LT<<10|RB<< 9|LB<< 8  // 4 extra buttons (shoulders)
        |  Y<< 7| X<< 6| B<< 5| A<< 4  // 4 buttons
        |  D<< 3| U<< 2| R<< 1| L<< 0; // d-pad
}


// gamepad id [1,2,3,4] -> status from current frame
// gamepad id [1,2,3,4] -> status from previous frame
// gamepad id [0] -> update controller status (during next frame)
unsigned gamepad3(int id, float deadzoneX, float deadzoneY) {
    static unsigned old[4] = {0};
    static unsigned pad[4] = {0};
    if( id == 0 ) {
        int count = 0;
        SDL_JoystickID *ids = SDL_GetGamepads(&count);
        for( int i = 0; i < 4; ++i ) {
            old[i] = pad[i];
            pad[i] = gamepad_update(ids && i < count ? SDL_GetGamepadFromID(ids[i]) : NULL, deadzoneX,deadzoneY);
        }
        SDL_free(ids);
        return 0;
    }
    if( id > 0 ) return pad[(id-1) & 3];
    return old[(-id-1)&3];
}

unsigned gamepad(int id) {
    return gamepad3(id,0.15f,0.15f);
}
