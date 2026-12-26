// mouse

struct mouse {
    int x, y, lb, mb, rb, buttons, cursor; // position in the user interface. buttons: R2M1L0 bits
    int px, py;  // position in the picture. see: window_picture()
    float wx, wy; // position in the window, in real pixels
    float wheel; // positive is up
};

struct mouse mouse();
void mouse_cursor(int mode); // 0(hide),1(arrow),2(hand),3(ibeam),4(cross). last request in a frame wins
void mouse_wrap(int on);     // moves pointer to the opposite side when it reaches any window edge. to be called once per frame

static int* mouse_offsets() { // where window starts, in picture pixels
    static int off[2] = {0};
    return off;
}
static int* mouse_wraps() { // distance that pointer has jumped so far, in real pixels. add it to mouse().wx,wy for endless movement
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

    // from window to bitmaps
    float density = SDL_GetWindowPixelDensity(os.win); density += !density;
    fx *= density, fy *= density;
    float w = os.pos_pic[2] - os.pos_pic[0], h = os.pos_pic[3] - os.pos_pic[1];
    float u = (fx - os.pos_pic[0]) / (w + !w), v = (fy - os.pos_pic[1]) / (h + !h);
    video_unwarp(&u, &v);
    float ui_w = os.pos[2] - os.pos[0], ui_h = os.pos[3] - os.pos[1], ui_u = (fx - os.pos[0]) / (ui_w + !ui_w), ui_v = (fy - os.pos[1]) / (ui_h + !ui_h);
    video_unwarp(&ui_u, &ui_v); // user interface is curved too

    struct mouse m = {0};
    m.wx = fx, m.wy = fy;
    m.x = (int)floorf(ui_u * app->w), m.y = (int)floorf(ui_v * app->h);
    m.px = (int)floorf(u * screen->w) + mouse_offsets()[0], m.py = (int)floorf(v * screen->h) + mouse_offsets()[1];
    m.lb = !!(bits & SDL_BUTTON_LMASK), m.mb = !!(bits & SDL_BUTTON_MMASK), m.rb = !!(bits & SDL_BUTTON_RMASK);
    m.buttons = m.lb | m.mb*2 | m.rb*4;
    m.cursor = os.cursor, m.wheel = os.wheel;
    return m;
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

    int w = 0, h = 0; SDL_GetWindowSizeInPixels(os.win, &w, &h);
    struct mouse m = mouse();
    int dx = m.wx <= 2 ? w - 12 : m.wx >= w - 3 ? -(w - 12) : 0;
    int dy = m.wy <= 2 ? h - 12 : m.wy >= h - 3 ? -(h - 12) : 0;
    if( !dx && !dy ) return;

    mouse_wraps()[0] -= dx;
    mouse_wraps()[1] -= dy;
    float density = SDL_GetWindowPixelDensity(os.win); density += !density;
    SDL_WarpMouseInWindow(os.win, (m.wx + dx) / density, (m.wy + dy) / density);
    SDL_PumpEvents();
}
