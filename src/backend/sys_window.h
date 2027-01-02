// main window: bitmap + input + dialogs, on top of SDL3.
//
// - there are two bitmaps (see core/canvas.h), that get resized along with the window. each one has its own zoom:
//   `app` is the user interface. every pixel is `scale` x `scale` window pixels, so _320,_240 vars may change between frames.
//   `screen` is the picture behind it, `scale_pic` x `scale_pic`. RF, PAL and user shaders apply only to this one. CRT look goes over both.
// - zooms are always integers, in real pixels of the monitor (desktop scaling only helps to choose them). see window_layout()
// - `app` has premultiplied alpha, and has to be cleared in every frame.
// - window_update() shows the bitmap (see video/video.h), then processes input until next frame.
// - there is a single window.

#ifdef _WIN32 // libs needed by static SDL3
#pragma comment(lib, "user32")
#pragma comment(lib, "gdi32")
#pragma comment(lib, "winmm")
#pragma comment(lib, "imm32")
#pragma comment(lib, "ole32")
#pragma comment(lib, "oleaut32")
#pragma comment(lib, "version")
#pragma comment(lib, "uuid")
#pragma comment(lib, "advapi32")
#pragma comment(lib, "setupapi")
#pragma comment(lib, "shell32")
#pragma comment(lib, "comdlg32")
#pragma comment(lib, "dwmapi")
#pragma comment(lib, "dinput8")
#include <dwmapi.h>
#include <mmsystem.h>
#ifndef DWMWA_USE_IMMERSIVE_DARK_MODE
#define DWMWA_USE_IMMERSIVE_DARK_MODE 20
#endif
#endif

#define window Tigr
extern window *app, *screen;

window* window_create(const char *title, int fullscreen, int gl); // gl: 1 if OpenGL is required
void    window_picture(int w, int h, int min_w, int min_h); // size of the picture, and size of the part of it that has to be always visible
void    window_zoom(int ui, int pic); // 0: automatic. resizes the window, if needed
void    window_destroy(window *);
void    window_update(void);         // present + input
int     window_closed(void);         // user wants to quit
int     window_focused(void);
int     window_fullscreen(void);
unsigned window_pixel(int x, int y);
Tigr*   window_shot(void);
Tigr*   window_shot_tv(int on);     // last picture as seen, with TV look. menus are up to video.cap_layers. NULL if there is none yet. it has a cost: turn it off later
char*   window_title(const char *title); // sets title if not NULL. returns current one
char**  window_dropped(void);        // NULL-terminated list of files dropped in this frame, or NULL
char*   window_clipboard(void);      // must free() after use
float   window_delta(void);          // seconds since last call
void    window_keys_clear(void);     // forget all keys that are pressed right now
#define window_width()  (app->w)
#define window_height() (app->h)

void    window_override_icons();
void    window_replace_icons(const char *pathfile_ico);

char*   prompt(const char *title, const char *caption, const char *defaults );
int     (alert)(const char *title, const char *body);
#define alert(body) alert("Warning", body)
void    die(const char *msg);
int     pick_color(byte rgb[3]);     // returns 0 if cancelled

const char* app_loadfile(const char *cwd);
const char* app_savefile();
const char* app_selectfolder(const char *title, const char *origin);

// input state. see sys_keyboard.h and sys_mouse.h
static struct os {
    SDL_Window *win;
    int scale, scale_pic;    // window pixels per bitmap pixel
    int pos[4], pos_pic[4];  // where bitmaps are, in window pixels (left,top,right,bottom). they may be a bit larger than the window
    int want, want_pic;      // zooms that user wants. 0: automatic
    int pic_w, pic_h, pic_min_w, pic_min_h; // see: window_picture()
    int closed;
    char keys[256], prev[256], released[256]; // TK_*
    byte pressed_as[SDL_SCANCODE_COUNT];      // which TK_* did every physical key report
    int chars[32], num_chars; // unicode text typed in this frame
    int recreated; byte zx[40], recreated_as[40]; // Recreated ZX Spectrum keyboard. 0: none, 1: there is one, 2: and menus are open. zx[]: keys that are pressed, in same order as ZX_0..ZX_SYMB
    float wheel;
    int cursor;
    char *dropped[64+1]; int num_dropped;
    struct video_params params; // to be set by app
} os;

// ----------------------------------------------------------------------------- impl

static int window_best_ui(int w, int h, float dpi) { // smallest zoom that can be read with no effort
    enum { MIN_W = 320, MIN_H = 240 }; // menus need this much
    int zoom = os.want ? os.want : max(1, (int)(dpi + 0.01f)) * 2; // letters are 8 pixels tall. x2 is fine up to 200%
    while( zoom > 1 && (w / zoom < MIN_W || h / zoom < MIN_H) ) --zoom;
    return zoom < 1 ? 1 : zoom;
}
static int window_best_pic(int w, int h) { // largest zoom that shows the whole paper, and some border
    int fits = min(w / os.pic_min_w, h / os.pic_min_h);
    int zoom = os.want_pic ? min(os.want_pic, max(fits, min(w, h * 4 / 3) / 256)) : fits; // user may prefer to have no border at all
    return zoom < 1 ? 1 : zoom;
}
static void window_place(Tigr *bmp, int zoom, int w, int h, int centered, int pos[4]) { // bitmap has to cover the whole window
    tigrResize(bmp, (w + zoom - 1) / zoom, (h + zoom - 1) / zoom);
    pos[0] = centered ? (w - bmp->w * zoom) / 2 : 0;
    pos[1] = centered ? (h - bmp->h * zoom) / 2 : 0;
    pos[2] = pos[0] + bmp->w * zoom;
    pos[3] = pos[1] + bmp->h * zoom;
}
static void window_layout() { // fit bitmaps to window
    int w = 0, h = 0;
    SDL_GetWindowSizeInPixels(os.win, &w, &h);
    if( w < 32 || h < 32 ) return; // minimized
    float dpi = SDL_GetWindowDisplayScale(os.win); if( dpi <= 0 ) dpi = 1;
    os.scale = window_best_ui(w, h, dpi);
    os.scale_pic = window_best_pic(w, h);
    window_place(app, os.scale, w, h, 0, os.pos);
    window_place(screen, os.scale_pic, w, h, 1, os.pos_pic);
}
static void window_fit() { // largest window that fits in the desktop, unless picture is smaller. borders of the picture may be clipped
    SDL_DisplayID display = SDL_GetDisplayForWindow(os.win); if( !display ) display = SDL_GetPrimaryDisplay();
    SDL_Rect desk; // in window coordinates. taskbars are not included
    if( window_fullscreen() || !SDL_GetDisplayUsableBounds(display, &desk) ) return;
    float density = SDL_GetWindowPixelDensity(os.win), dpi = SDL_GetDisplayContentScale(display); density += !density;
    int top = 0, left = 0, bottom = 0, right = 0;
    if( !SDL_GetWindowBordersSize(os.win, &top, &left, &bottom, &right) || !top ) top = 32 * (dpi / density) + 0.5f, left = right = bottom = 1; // not known yet
    int room_w = (desk.w - left - right) * density, room_h = (desk.h - top - bottom) * density;
    int zoom = window_best_pic(room_w, room_h);
    int w = min(os.pic_w * zoom, room_w) / density, h = min(os.pic_h * zoom, room_h) / density;
    SDL_SetWindowSize(os.win, w, h);
    SDL_SetWindowPosition(os.win, desk.x + left + (desk.w - left - right - w) / 2, desk.y + top + (desk.h - top - bottom - h) / 2);
}
void window_picture(int w, int h, int min_w, int min_h) {
    os.pic_w = w, os.pic_h = h, os.pic_min_w = min_w, os.pic_min_h = min_h;
}
void window_zoom(int ui, int pic) {
    int resize = os.want_pic != pic;
    os.want = ui, os.want_pic = pic;
    if( os.win && resize ) window_fit(), SDL_SyncWindow(os.win);
    if( os.win ) window_layout();
}

window* window_create(const char *title, int fullscreen, int gl) {
    SDL_SetHint(SDL_HINT_VIDEO_ALLOW_SCREENSAVER, "0");
    SDL_SetHint(SDL_HINT_APP_NAME, "Spectral");
    SDL_SetMainReady();
    if( !SDL_Init(SDL_INIT_VIDEO) ) return NULL;
    SDL_InitSubSystem(SDL_INIT_GAMEPAD); // optional

    struct os old = os;
    memset(&os, 0, sizeof(os));
    os.want = old.want, os.want_pic = old.want_pic;
    os.pic_w = old.pic_w, os.pic_h = old.pic_h, os.pic_min_w = old.pic_min_w, os.pic_min_h = old.pic_min_h;
    os.cursor = 1;

    // pick best api available
    int apis[] = { VIDEO_GPU, VIDEO_GL, VIDEO_SOFT }, i = gl ? 1 : 0;
    const char *force = getenv("SPECTRAL_VIDEO"); // gpu,gl,soft. for troubleshooting
    if( force ) i = !strcmp(force, "soft") ? 2 : !strcmp(force, "gl") ? 1 : i;
    for( ; i < countof(apis); ++i ) {
        SDL_WindowFlags flags = video_window_flags(apis[i]) | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIDDEN | SDL_WINDOW_HIGH_PIXEL_DENSITY | (fullscreen ? SDL_WINDOW_FULLSCREEN : 0);
        os.win = SDL_CreateWindow(title, os.pic_w * 2, os.pic_h * 2, flags);
        if( os.win ) {
            if( video_open(os.win, apis[i]) ) break;
            SDL_DestroyWindow(os.win), os.win = NULL;
        }
    }
    if( !os.win ) return NULL;

    app = tigrBitmap(320, 240);
    app->handle = os.win;
    if( !screen ) screen = tigrBitmap(os.pic_w, os.pic_h);

    SDL_SetWindowMinimumSize(os.win, 320, 240);
    window_fit();
    SDL_StartTextInput(os.win);
    SDL_ShowWindow(os.win);
    SDL_RaiseWindow(os.win);
    window_title(title);
    window_layout();
    return app;
}
unsigned window_pixel(int x, int y) { // color of a pixel of the user interface, as user sees it: there may be just picture in there
    TPixel c = tigrGet(app, x, y);
    if( c.a < 128 ) c = tigrGet(screen, ((x + 0.5f) * os.scale - os.pos_pic[0]) / os.scale_pic, ((y + 0.5f) * os.scale - os.pos_pic[1]) / os.scale_pic);
    return c.rgba | 0xff000000;
}
Tigr* window_shot(void) { // both bitmaps together, and no effects. do not free()
    static Tigr *shot;
    int a = os.scale, b = os.scale_pic; while( b ) { int r = a % b; a = b, b = r; } // no need of pixels smaller than this
    int w = os.pos[2] / a, h = os.pos[3] / a, ui = os.scale / a;
    if( !shot ) shot = tigrBitmap(w, h); else tigrResize(shot, w, h);
    for( int y = 0; y < h; ++y ) for( int x = 0; x < w; ++x ) {
        TPixel top = app->pix[x / ui + y / ui * app->w], c = tigrGet(screen, (x * a - os.pos_pic[0]) / os.scale_pic, (y * a - os.pos_pic[1]) / os.scale_pic);
        c.r = top.r + c.r * (255 - top.a) / 255, c.g = top.g + c.g * (255 - top.a) / 255, c.b = top.b + c.b * (255 - top.a) / 255, c.a = 255;
        shot->pix[x + y * w] = c;
    }
    return shot;
}
Tigr* window_shot_tv(int on) { // do not free()
    static Tigr shot;
    if( !on ) { if( video.cap_w ) video_capture(0, 0); return NULL; }
    if( !video.cap_w ) { // 1080 lines at most: bigger ones take too long to encode
        int w, h; SDL_GetWindowSizeInPixels(os.win, &w, &h);
        float zoom = min(1.f, min(1920.f / max(w, 1), 1080.f / max(h, 1)));
        video_capture(max(16, (int)(w * zoom)) & ~1, max(16, (int)(h * zoom)) & ~1);
    }
    shot.pix = (TPixel*)video_captured(&shot.w, &shot.h);
    return shot.pix ? &shot : NULL;
}
void window_destroy(window *win) {
    if( !win ) return;
    video_close();
    SDL_DestroyWindow(os.win), os.win = NULL;
    tigrFree(win);
    if( app == win ) app = NULL;
}
int window_closed(void) {
    return os.closed;
}
int window_focused(void) {
    return !!(SDL_GetWindowFlags(os.win) & SDL_WINDOW_INPUT_FOCUS);
}
int window_fullscreen(void) {
    return !!(SDL_GetWindowFlags(os.win) & SDL_WINDOW_FULLSCREEN);
}
char* window_title(const char *title) {
    static char copy[128] = {0};
    if( title ) {
#if DEV
        puts(title);
#endif
        snprintf(copy, sizeof(copy), "%s", title);
        if( os.win ) SDL_SetWindowTitle(os.win, copy);
    }
    return copy;
}
char* window_clipboard(void) {
    char *text = SDL_GetClipboardText(), *copy = strdup(text ? text : "");
    SDL_free(text);
    return copy;
}
char** window_dropped(void) {
    if( !os.num_dropped ) return NULL;
    os.dropped[os.num_dropped] = NULL;
    os.num_dropped = 0;
    return os.dropped;
}
float window_delta(void) {
    static uint64_t prev = 0;
    uint64_t now = time_ns(), diff = prev ? now - prev : 0;
    prev = now;
    return diff / 1e9;
}
void window_keys_clear(void) {
    memset(os.keys, 0, sizeof(os.keys));
    memset(os.prev, 0, sizeof(os.prev));
    memset(os.released, 0, sizeof(os.released));
    memset(os.zx, 0, sizeof(os.zx));
}

static int window_translate_key(SDL_Scancode sc, SDL_Keycode kc) {
    // letters and numbers go by what is printed on them in current keyboard layout. or by position, if not latin.
    if( kc >= 'a' && kc <= 'z' ) return kc - 'a' + 'A';
    if( kc >= '0' && kc <= '9' ) return kc;
    if( sc >= SDL_SCANCODE_A && sc <= SDL_SCANCODE_Z && kc >= 128 ) return sc - SDL_SCANCODE_A + 'A';
    if( sc >= SDL_SCANCODE_1 && sc <= SDL_SCANCODE_9 ) return sc - SDL_SCANCODE_1 + '1';
    if( sc >= SDL_SCANCODE_F1 && sc <= SDL_SCANCODE_F12 ) return sc - SDL_SCANCODE_F1 + TK_F1;
    if( sc >= SDL_SCANCODE_KP_1 && sc <= SDL_SCANCODE_KP_9 ) return sc - SDL_SCANCODE_KP_1 + TK_PAD1;
    switch( sc ) {
        default: return 0;
        break; case SDL_SCANCODE_0:            return '0';
        break; case SDL_SCANCODE_KP_0:         return TK_PAD0;
        break; case SDL_SCANCODE_KP_MULTIPLY:  return TK_PADMUL;
        break; case SDL_SCANCODE_KP_PLUS:      return TK_PADADD;
        break; case SDL_SCANCODE_KP_ENTER:     return TK_PADENTER;
        break; case SDL_SCANCODE_KP_MINUS:     return TK_PADSUB;
        break; case SDL_SCANCODE_KP_PERIOD:    return TK_PADDOT;
        break; case SDL_SCANCODE_KP_DIVIDE:    return TK_PADDIV;
        break; case SDL_SCANCODE_BACKSPACE:    return TK_BACKSPACE;
        break; case SDL_SCANCODE_TAB:          return TK_TAB;
        break; case SDL_SCANCODE_RETURN:       return TK_RETURN;
        break; case SDL_SCANCODE_LSHIFT:       return TK_LSHIFT;
        break; case SDL_SCANCODE_RSHIFT:       return TK_RSHIFT;
        break; case SDL_SCANCODE_LCTRL:        return TK_LCONTROL;
        break; case SDL_SCANCODE_RCTRL:        return TK_RCONTROL;
        break; case SDL_SCANCODE_LALT:         return TK_LALT;
        break; case SDL_SCANCODE_RALT:         return TK_RALT;
        break; case SDL_SCANCODE_PAUSE:        return TK_PAUSE;
        break; case SDL_SCANCODE_CAPSLOCK:     return TK_CAPSLOCK;
        break; case SDL_SCANCODE_ESCAPE:       return TK_ESCAPE;
        break; case SDL_SCANCODE_SPACE:        return TK_SPACE;
        break; case SDL_SCANCODE_PAGEUP:       return TK_PAGEUP;
        break; case SDL_SCANCODE_PAGEDOWN:     return TK_PAGEDN;
        break; case SDL_SCANCODE_END:          return TK_END;
        break; case SDL_SCANCODE_HOME:         return TK_HOME;
        break; case SDL_SCANCODE_LEFT:         return TK_LEFT;
        break; case SDL_SCANCODE_UP:           return TK_UP;
        break; case SDL_SCANCODE_RIGHT:        return TK_RIGHT;
        break; case SDL_SCANCODE_DOWN:         return TK_DOWN;
        break; case SDL_SCANCODE_INSERT:       return TK_INSERT;
        break; case SDL_SCANCODE_DELETE:       return TK_DELETE;
        break; case SDL_SCANCODE_LGUI:         return TK_LWIN;
        break; case SDL_SCANCODE_RGUI:         return TK_RWIN;
        break; case SDL_SCANCODE_NUMLOCKCLEAR: return TK_NUMLOCK;
        break; case SDL_SCANCODE_SCROLLLOCK:   return TK_SCROLL;
        break; case SDL_SCANCODE_SEMICOLON:    return TK_SEMICOLON;
        break; case SDL_SCANCODE_EQUALS:       return TK_EQUALS;
        break; case SDL_SCANCODE_COMMA:        return TK_COMMA;
        break; case SDL_SCANCODE_MINUS:        return TK_MINUS;
        break; case SDL_SCANCODE_PERIOD:       return TK_DOT;
        break; case SDL_SCANCODE_SLASH:        return TK_SLASH;
        break; case SDL_SCANCODE_GRAVE:        return TK_BACKTICK;
        break; case SDL_SCANCODE_LEFTBRACKET:  return TK_LSQUARE;
        break; case SDL_SCANCODE_BACKSLASH:    return TK_BACKSLASH;
        break; case SDL_SCANCODE_RIGHTBRACKET: return TK_RSQUARE;
        break; case SDL_SCANCODE_APOSTROPHE:   return TK_TICK;
        break; case SDL_SCANCODE_PRINTSCREEN:  return TK_PRINT;
    }
}

static void window_key(int tk, int down) {
    if( !tk ) return;
    if( down ) os.keys[tk] = 1, os.released[tk] = 0;
    else if( os.keys[tk] && !os.prev[tk] ) os.released[tk] = 1; // pressed and released within same frame: release it in next one
    else os.keys[tk] = 0;
}

static void window_char(int codepoint) {
    if( os.num_chars < countof(os.chars) ) os.chars[os.num_chars++] = codepoint;
}

// Recreated ZX Spectrum (bluetooth and usb keyboard) in game mode, also known as layer A: each key types a letter when pressed, and another one when released.
// it goes by position in an US keyboard, so language of the system does not matter.
// see: https://recreatedzxspectrum.com/downloads/ZX%20Keyboard%20Technical%20Document%202015_05_13.pdf
static int window_recreated(SDL_Scancode sc, int shift) { // returns false if it is not one of its keys
    enum { ZX_CAPS = 38, ZX_SYMBOL = 39 };
    static const char codes[] = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789<>-=[];:,./?{}!$%^"; // pressed, released, pressed, released...
    static const char order[] = "1234567890QWERTYUIOPASDFGHJKL\n^ZXCVBNM$ "; // ^: caps shift, $: symbol shift
    static const char symbols[] = "_!@#$%&'()a*?defg^i-+=.,;\"q<s>u/w$y:";
    int chr = 0;
    if( sc >= SDL_SCANCODE_A && sc <= SDL_SCANCODE_Z ) chr = (shift ? 'A' : 'a') + (sc - SDL_SCANCODE_A);
    else switch( sc ) {
        default: break;
        case SDL_SCANCODE_LSHIFT: case SDL_SCANCODE_RSHIFT: return 1; // part of the letter
        case SDL_SCANCODE_1: case SDL_SCANCODE_2: case SDL_SCANCODE_3: case SDL_SCANCODE_4: case SDL_SCANCODE_5:
        case SDL_SCANCODE_6: case SDL_SCANCODE_7: case SDL_SCANCODE_8: case SDL_SCANCODE_9: case SDL_SCANCODE_0:
            chr = (shift ? "!@#$%^&*()" : "1234567890")[sc - SDL_SCANCODE_1];
        break; case SDL_SCANCODE_COMMA:        chr = shift ? '<' : ',';
        break; case SDL_SCANCODE_PERIOD:       chr = shift ? '>' : '.';
        break; case SDL_SCANCODE_MINUS:        chr = shift ? 0 : '-';
        break; case SDL_SCANCODE_EQUALS:       chr = shift ? 0 : '=';
        break; case SDL_SCANCODE_LEFTBRACKET:  chr = shift ? '{' : '[';
        break; case SDL_SCANCODE_RIGHTBRACKET: chr = shift ? '}' : ']';
        break; case SDL_SCANCODE_SEMICOLON:    chr = shift ? ':' : ';';
        break; case SDL_SCANCODE_SLASH:        chr = shift ? '?' : '/';
        break; case SDL_SCANCODE_NONUSBACKSLASH: chr = shift ? '>' : '<'; // if it is set as an european one
    }
    const char *at = chr ? strchr(codes, chr) : NULL; if( !at ) return 0;
    int down = !((at - codes) & 1), key = order[(at - codes) / 2];
    int zx = key == ' ' ? 36 : key == '\n' ? 37 : key == '^' ? ZX_CAPS : key == '$' ? ZX_SYMBOL : key <= '9' ? key - '0' : key - 'A' + 10;

    // what the menus understand. caps shift does the same as in a real one: cursors, delete, and break to go back
    int tk = key == '\n' ? TK_RETURN : zx < ZX_CAPS ? key : 0;
    if( down && os.recreated > 1 && tk ) {
        const char *with = "5678 0", *c = os.zx[ZX_CAPS] ? strchr(with, key) : NULL;
        int special = c ? ((int[]){ TK_LEFT, TK_DOWN, TK_UP, TK_RIGHT, TK_ESCAPE, TK_BACKSPACE })[c - with] : 0;
        if( special ) tk = special;
        window_key(os.recreated_as[zx] = tk, 1);
        if( tk == TK_BACKSPACE || tk == TK_ESCAPE ) window_char(tk == TK_ESCAPE ? 27 : '\b');
        else if( !special ) window_char(os.zx[ZX_SYMBOL] && zx < 36 && !isalpha(symbols[zx]) ? symbols[zx] : os.zx[ZX_CAPS] ? key : tolower(key));
    }
    if( !down ) window_key(os.recreated_as[zx], 0), os.recreated_as[zx] = 0;
    if( down ) os.zx[zx] = 2; else if( os.zx[zx] ) os.zx[zx] = os.zx[zx] == 1 ? 0 : 3; // pressed and released within same frame: release it in next one
    return 1;
}

static void window_event(const SDL_Event *e) {
    static int is_repeat = 0; // autorepeated keys do not type
    static int is_recreated = 0; // neither do these
    switch( e->type ) {
        default:
        break; case SDL_EVENT_QUIT:
               case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
            os.closed = 1;
        break; case SDL_EVENT_WINDOW_MAXIMIZED:
            // if someone tried to maximize us, prefer instead to be borderless
            SDL_RestoreWindow(os.win);
            SDL_SetWindowFullscreen(os.win, true);
        break; case SDL_EVENT_WINDOW_FOCUS_LOST:
               case SDL_EVENT_WINDOW_FOCUS_GAINED:
            window_keys_clear();
        break; case SDL_EVENT_KEY_DOWN: {
            is_repeat = e->key.repeat;
            if( is_repeat ) break;
            is_recreated = os.recreated && window_recreated(e->key.scancode, !!(e->key.mod & SDL_KMOD_SHIFT));
            if( is_recreated ) break;
            int tk = window_translate_key(e->key.scancode, e->key.key);
            if( tk == TK_RETURN && (e->key.mod & SDL_KMOD_LALT) ) { SDL_SetWindowFullscreen(os.win, !window_fullscreen()); break; }
            window_key(os.pressed_as[e->key.scancode] = tk, 1);
            // text input does not report these
            if( tk == TK_BACKSPACE ) window_char('\b');
            if( tk == TK_TAB ) window_char('\t');
            if( tk == TK_RETURN || tk == TK_PADENTER ) window_char('\n');
            if( tk == TK_ESCAPE ) window_char(27);
        }
        break; case SDL_EVENT_KEY_UP:
            window_key(os.pressed_as[e->key.scancode], 0);
        break; case SDL_EVENT_TEXT_INPUT:
            if( !is_repeat && !is_recreated )
            for( const char *text = e->text.text; *text; ) {
                int codepoint; text = tigrDecodeUTF8(text, &codepoint);
                if( codepoint >= 32 ) window_char(codepoint);
            }
        break; case SDL_EVENT_MOUSE_WHEEL:
            os.wheel += e->wheel.y;
        break; case SDL_EVENT_DROP_FILE:
            if( os.num_dropped < countof(os.dropped)-1 ) {
                char **slot = &os.dropped[os.num_dropped++];
                free(*slot), *slot = strdup(e->drop.data);
            }
        break; case SDL_EVENT_GAMEPAD_ADDED:
            SDL_OpenGamepad(e->gdevice.which);
        break; case SDL_EVENT_GAMEPAD_REMOVED:
            SDL_CloseGamepad(SDL_GetGamepadFromID(e->gdevice.which));
    }
}

void mouse_cursor_apply();
void window_update(void) {
    int i = app->w * app->h; while( i > 0 && !app->pix[i-1].rgba ) --i; // nothing to show, most of the time. a layer costs a lot in slow GPUs
    video_overlay(i ? app->pix : NULL, app->w, app->h, os.pos[0], os.pos[1], os.pos[2], os.pos[3]);
    video_present(screen->pix, screen->w, screen->h, os.pos_pic, os.params);
    mouse_cursor_apply();

    // input, since last frame
    memcpy(os.prev, os.keys, sizeof(os.prev));
    for( int i = 0; i < countof(os.keys); ++i ) if( os.released[i] ) os.keys[i] = os.released[i] = 0;
    if( !os.recreated == !SDL_TextInputActive(os.win) ) os.recreated ? SDL_StopTextInput(os.win) : SDL_StartTextInput(os.win); // or dead keys (accents) would not arrive
    for( int i = 0; i < countof(os.zx); ++i ) os.zx[i] = os.zx[i] == 1 || os.zx[i] == 2; // 1: held, 2: new, 3: new but it was released already
    os.wheel = 0;
    os.num_chars = 0;
    for( SDL_Event e; SDL_PollEvent(&e); ) window_event(&e);

    // these are true if any of both sides is pressed
    os.keys[TK_SHIFT]   = os.keys[TK_LSHIFT]   | os.keys[TK_RSHIFT];
    os.keys[TK_CONTROL] = os.keys[TK_LCONTROL] | os.keys[TK_RCONTROL];
    os.keys[TK_ALT]     = os.keys[TK_LALT]     | os.keys[TK_RALT];

    window_layout();
}

// ----------------------------------------------------------------------------- dialogs

#ifdef _WIN32
static HWND window_hwnd() {
    return os.win ? (HWND)SDL_GetPointerProperty(SDL_GetWindowProperties(os.win), SDL_PROP_WINDOW_WIN32_HWND_POINTER, NULL) : NULL;
}
#endif

#ifdef __APPLE__

char* prompt(const char *title, const char *body, const char *defaults ) {
    static char buffer[256]; buffer[0] = '\0';
    char *cmd = va("osascript -e 'text returned of (display dialog \"%s - %s\" default answer \"%s\")'", title, body, defaults);
    for( FILE *fp = popen(cmd, "r"); fp; pclose(fp), fp = 0 ) {
        if( fgets(buffer, 256, fp) >= 0 )
            while(buffer[0] && strchr("\r\n", buffer[strlen(buffer)-1])) buffer[strlen(buffer)-1] = '\0';
    }
    puts(buffer);
    return buffer;
}
#define window_override_icons()
#define window_replace_icons(file)

#elif defined _WIN32

#if 0
void ApplyDarkModeToControls(HWND hwnd, BOOL darkMode) {
    HWND hChild = GetWindow(hwnd, GW_CHILD);

    while (hChild) {
#       pragma comment(lib, "uxtheme")
        SetWindowTheme(hChild, darkMode ? L"DarkMode_Explorer" : NULL, NULL);

        ApplyDarkModeToControls(hChild, darkMode);
        hChild = GetWindow(hChild, GW_HWNDNEXT);
    }
}
#endif

// Set the window icon for every window in your app (including MessageBox() calls and assertion failures) instead of just your primary window.
static HICON appIcon; // = (HICON)GetClassLong(hWnd, GCL_HICON);
static LRESULT WINAPI
window_create_callback(int type, WPARAM wparam, LPARAM lparam) {
    if (type == HCBT_CREATEWND) {
        SendMessage((HWND)wparam, WM_SETICON, ICON_SMALL, (LPARAM)appIcon);
        SendMessage((HWND)wparam, WM_SETICON, ICON_BIG, (LPARAM)appIcon);
        
        // does not work
        //ApplyDarkModeToControls((HWND)wparam, TRUE);
    }

#if 1 //< @r-lyeh dark mode: titlebar
    if (type == HCBT_ACTIVATE) {
        HWND hWnd = (HWND)wparam;
        {
            DWORD light_mode1 = 0;
            DWORD light_mode1_size = sizeof(light_mode1);
            LSTATUS result1 = RegGetValueW(HKEY_CURRENT_USER,
                L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize", L"AppsUseLightTheme",
                RRF_RT_REG_DWORD, NULL, &light_mode1, &light_mode1_size);

            DWORD light_mode2 = 0;
            DWORD light_mode2_size = sizeof(light_mode2);
            LSTATUS result2 = RegGetValueW(HKEY_CURRENT_USER,
                L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize", L"SystemUsesLightTheme",
                RRF_RT_REG_DWORD, NULL, &light_mode2, &light_mode2_size);

            if( result1 == ERROR_SUCCESS || result2 == ERROR_SUCCESS ) {
                // dark titlebar
                enum DWMNCRENDERINGPOLICY ncrp = DWMNCRP_ENABLED;
                DwmSetWindowAttribute(hWnd, DWMWA_NCRENDERING_POLICY, &ncrp, sizeof(ncrp));
                BOOL enabled = (light_mode1 == 0 || light_mode2 == 0);

                DwmSetWindowAttribute(hWnd, DWMWA_USE_IMMERSIVE_DARK_MODE, &enabled, sizeof(enabled));

                // dark controls. does not work. @fixme
                // if(enabled) ApplyDarkModeToControls(hWnd, TRUE);
            }
        }
    }
#endif

    return CallNextHookEx(NULL, type, wparam, lparam);
}
void window_override_icons() {
    do_once {
        HINSTANCE hInstance = (HINSTANCE)GetModuleHandleA(NULL);
        appIcon = ExtractIconA(hInstance, __argv[0], 0 );
        if(!appIcon) appIcon = ExtractIconA(hInstance, va("%s.exe", __argv[0]), 0 );
    }
    SetWindowsHookEx(WH_CBT, (HOOKPROC)window_create_callback, NULL, GetCurrentThreadId());
}
void window_replace_icons(const char *pathfile_ico) {
    HWND hwndMain = window_hwnd();
    HICON hIcon32 = (HICON)LoadImageA(NULL, pathfile_ico, IMAGE_ICON, 32, 32, LR_LOADFROMFILE); // @leak
    HICON hIcon16 = (HICON)LoadImageA(NULL, pathfile_ico, IMAGE_ICON, 16, 16, LR_LOADFROMFILE); // @leak

    // Set on the window itself (title bar + taskbar)
    if(hIcon32) SendMessage(hwndMain, WM_SETICON, ICON_BIG,   (LPARAM)hIcon32);
    if(hIcon16) SendMessage(hwndMain, WM_SETICON, ICON_SMALL, (LPARAM)hIcon16);

    // Also update the class (helps with Alt+Tab consistency)
    if(hIcon32) SetClassLongPtr(hwndMain, GCLP_HICON,   (LONG_PTR)hIcon32);
    if(hIcon16) SetClassLongPtr(hwndMain, GCLP_HICONSM, (LONG_PTR)hIcon16);

    /**/ if(hIcon32) appIcon = hIcon32;
    else if(hIcon16) appIcon = hIcon16;
}
#else

char* prompt(const char *title, const char *body, const char *defaults ) {
    // order should be: kdialog, then zenity, then Xdialog
    // kdialog --title "title" --inputbox "" "body"
    // zenity --title "title" --entry --text "body"
    // Xdialog
    static char buffer[256]; buffer[0] = '\0';
    char *cmdk = va("kdialog --title \"%s\" --inputbox \"%s\" \"%s\"", title, body, defaults);
    char *cmdz = va("zenity --title \"%s\" --entry --text \"%s\" --entry-text \"%s\"", title, body, defaults);
    for( FILE *fp = popen(va("%s || %s", cmdk, cmdz), "r"); fp; pclose(fp), fp = 0 ) {
        if( fgets(buffer, 256, fp) >= 0 )
            while(buffer[0] && strchr("\r\n", buffer[strlen(buffer)-1])) buffer[strlen(buffer)-1] = '\0';
    }
    puts(buffer);
    return buffer;
}

#define window_override_icons()
#define window_replace_icons(file)

#endif

int headless; // there is nobody to see a window. see: app/mcp.h

int (alert)(const char *title, const char *body) {
    fprintf(stderr, "%s\n", body);
    if( headless ) return 1;
    return SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_WARNING, title, body, os.win), 1;
}

void die(const char *msg) {
    fprintf(stderr, "%s\n", msg);
    alert(msg);
#ifdef _WIN32
    if(IsDebuggerPresent()) DebugBreak();
#endif
    exit(-1);
}

// file dialogs are asynchronous in SDL3. these wait for the user, like all other dialogs do.
static struct { SDL_AtomicInt done; char path[4096]; } file_dialog;
static void SDLCALL file_dialog_done(void *_, const char * const *files, int filter) {
    file_dialog.path[0] = '\0';
    if( files && files[0] ) snprintf(file_dialog.path, sizeof(file_dialog.path), "%s", files[0]);
    else if( !files ) fprintf(stderr, "file dialog: %s\n", SDL_GetError());
    SDL_SetAtomicInt(&file_dialog.done, 1);
}
static const char *file_dialog_run(SDL_FileDialogType type, const char *title, const char *origin) {
    char cwd[DIR_MAX] = {0}; if( !origin || !origin[0] ) getcwd(cwd, DIR_MAX), origin = cwd;
    SDL_SetAtomicInt(&file_dialog.done, 0);
    SDL_PropertiesID props = SDL_CreateProperties();
    SDL_SetPointerProperty(props, SDL_PROP_FILE_DIALOG_WINDOW_POINTER, os.win);
    SDL_SetStringProperty(props, SDL_PROP_FILE_DIALOG_LOCATION_STRING, origin);
    if( title ) SDL_SetStringProperty(props, SDL_PROP_FILE_DIALOG_TITLE_STRING, title);
    SDL_ShowFileDialogWithProperties(type, file_dialog_done, NULL, props);
    while( !SDL_GetAtomicInt(&file_dialog.done) ) SDL_PumpEvents(), SDL_Delay(10);
    SDL_DestroyProperties(props);
    window_keys_clear();
    return file_dialog.path[0] ? file_dialog.path : NULL;
}
const char* app_loadfile(const char *cwd) {
    return file_dialog_run(SDL_FILEDIALOG_OPENFILE, NULL, cwd);
}
const char* app_savefile() {
    return file_dialog_run(SDL_FILEDIALOG_SAVEFILE, NULL, NULL);
}
const char* app_selectfolder(const char *title, const char *origin) {
    return file_dialog_run(SDL_FILEDIALOG_OPENFOLDER, title, origin);
}

int pick_color(byte rgb[3]) {
#ifdef _WIN32
    static COLORREF custom[16];
    CHOOSECOLORA c = { sizeof(c) };
    c.hwndOwner = window_hwnd();
    c.lpCustColors = custom;
    c.rgbResult = RGB(rgb[0], rgb[1], rgb[2]);
    c.Flags = CC_RGBINIT | CC_FULLOPEN | CC_ANYCOLOR;
    if( !ChooseColorA(&c) ) return 0;
    rgb[0] = c.rgbResult, rgb[1] = c.rgbResult >> 8, rgb[2] = c.rgbResult >> 16;
    return 1;
#else
    unsigned r = 0, g = 0, b = 0; int ok = 0;
#ifdef __APPLE__
    char *cmd = va("osascript -e 'choose color default color {%d,%d,%d}'", rgb[0]*257, rgb[1]*257, rgb[2]*257);
#else
    char *cmd = va("kdialog --getcolor --default '#%02x%02x%02x' 2>/dev/null || zenity --color-selection --color='#%02x%02x%02x' 2>/dev/null", rgb[0],rgb[1],rgb[2], rgb[0],rgb[1],rgb[2]);
#endif
    char line[128] = {0};
    for( FILE *fp = popen(cmd, "r"); fp; pclose(fp), fp = 0 ) while( fgets(line, sizeof(line), fp) ) {
        /**/ if( sscanf(line, "rgb(%u,%u,%u", &r,&g,&b) == 3 || sscanf(line, "rgba(%u,%u,%u", &r,&g,&b) == 3 ) ok = 1; // zenity
        else if( sscanf(line, "#%2x%2x%2x", &r,&g,&b) == 3 ) ok = 1; // kdialog
        else if( sscanf(line, "%u, %u, %u", &r,&g,&b) == 3 ) r /= 257, g /= 257, b /= 257, ok = 1; // osascript
    }
    if( ok ) rgb[0] = r, rgb[1] = g, rgb[2] = b;
    return ok;
#endif
}
