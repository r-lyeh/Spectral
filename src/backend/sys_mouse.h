// mouse

struct mouse {
    int x, y, lb, mb, rb, buttons, cursor; // buttons: R2M1L0 bits
    float wheel; // positive is up
};

struct mouse mouse();
void mouse_cursor(int mode); // 0(hide),1(arrow),2(hand),3(ibeam),4(cross). last request in a frame wins
void mouse_wrap(int on);     // moves pointer to the opposite side when it reaches any window edge. to be called once per frame

static int* mouse_offsets() {
    static int off[2] = {0};
    return off;
}
static int* mouse_wraps() { // distance that pointer has jumped so far. add it to mouse() for endless movement
    static int off[2] = {0};
    return off;
}


// impl

struct mouse mouse() {
    // pointer may be out of window, so prefer desktop coordinates
    float fx = 0, fy = 0;
    SDL_MouseButtonFlags bits = SDL_GetMouseState(&fx, &fy);
    if( SDL_GetMouseFocus() != os.win ) {
        int wx = 0, wy = 0;
        float gx = 0, gy = 0;
        SDL_GetGlobalMouseState(&gx, &gy);
        if( (gx || gy) && SDL_GetWindowPosition(os.win, &wx, &wy) ) fx = gx - wx, fy = gy - wy;
    }
    if( !window_focused() ) bits = 0;

    // from window to bitmap
    float density = SDL_GetWindowPixelDensity(os.win); density += !density;
    float w = os.pos[2] - os.pos[0], h = os.pos[3] - os.pos[1];
    float u = (fx * density - os.pos[0]) / (w + !w), v = (fy * density - os.pos[1]) / (h + !h);
    video_unwarp(&u, &v);

    int lmb = !!(bits & SDL_BUTTON_LMASK), mmb = !!(bits & SDL_BUTTON_MMASK), rmb = !!(bits & SDL_BUTTON_RMASK);
    return ( (struct mouse) {(int)floorf(u * _320), (int)floorf(v * _240), lmb, mmb, rmb, lmb|mmb*2|rmb*4, os.cursor, os.wheel } );
}
void mouse_cursor(int mode) { // just a request, so cursor does not flicker when many modes are requested per frame
    os.cursor = mode % 5;
}
enum { MOUSE_HIDE_MS = 2000 };
void mouse_cursor_apply() { // called once per frame. see: window_update()
    static SDL_Cursor *cursors[5];
    static const SDL_SystemCursor ids[5] = { SDL_SYSTEM_CURSOR_DEFAULT, SDL_SYSTEM_CURSOR_DEFAULT, SDL_SYSTEM_CURSOR_POINTER, SDL_SYSTEM_CURSOR_TEXT, SDL_SYSTEM_CURSOR_CROSSHAIR };
    static int current = -1;
    int mode = os.cursor;
    // full screen: pointer hides when it is not used, and comes back once moved
    static float px, py; static Uint64 moved;
    float x = 0, y = 0; int buttons = SDL_GetGlobalMouseState(&x, &y);
    if( x != px || y != py || buttons || os.wheel || !moved ) px = x, py = y, moved = SDL_GetTicks() + 1;
    if( os.win && SDL_GetTicks() - moved + 1 > MOUSE_HIDE_MS && (SDL_GetWindowFlags(os.win) & SDL_WINDOW_FULLSCREEN) ) mode = 0;
    if( !os.win || mode == current ) return;
    current = mode;
    if( mode == 0 ) { SDL_HideCursor(); return; }
    if( !cursors[mode] ) cursors[mode] = SDL_CreateSystemCursor(ids[mode]);
    if( cursors[mode] ) SDL_SetCursor(cursors[mode]);
    SDL_ShowCursor();
}
void mouse_wrap(int on) {
    if( !on || !window_focused() ) return;

    struct mouse m = mouse();
    int dx = m.x <= 0 ? _320-4 : m.x >= _320-1 ? -(_320-4) : 0;
    int dy = m.y <= 0 ? _240-4 : m.y >= _240-1 ? -(_240-4) : 0;
    if( !dx && !dy ) return;

    mouse_wraps()[0] -= dx;
    mouse_wraps()[1] -= dy;
    float density = SDL_GetWindowPixelDensity(os.win); density += !density;
    SDL_WarpMouseInWindow(os.win, ((m.x + dx + 0.5f) * os.scale + os.pos[0]) / density, ((m.y + dy + 0.5f) * os.scale + os.pos[1]) / density);
    SDL_PumpEvents();
}
