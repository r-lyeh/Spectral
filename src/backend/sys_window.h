// main window: bitmap + input + dialogs, on top of SDL3.
//
// - `app` is a plain bitmap (see core/canvas.h) that gets resized along with the window: every bitmap pixel is always
//   drawn as `scale` x `scale` window pixels. so _320,_240 vars may change between frames.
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
extern window *app;

window* window_create(int w, int h, const char *title, int fullscreen, int zoom, int gl); // gl: 1 if OpenGL is required
void    window_destroy(window *);
void    window_update(void);         // present + input
int     window_closed(void);         // user wants to quit
int     window_focused(void);
int     window_fullscreen(void);
void    window_desktop(int *w, int *h);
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
    int scale;               // window pixels per bitmap pixel
    int pos[4];              // where bitmap is, in window pixels (left,top,right,bottom)
    int closed;
    char keys[256], prev[256], released[256]; // TK_*
    byte pressed_as[SDL_SCANCODE_COUNT];      // which TK_* did every physical key report
    int chars[32], num_chars; // unicode text typed in this frame
    float wheel;
    int cursor;
    char *dropped[64+1]; int num_dropped;
    struct video_params params; // to be set by app
} os;

// ----------------------------------------------------------------------------- impl

static void window_layout() { // fit bitmap to window
    int w = 0, h = 0;
    SDL_GetWindowSizeInPixels(os.win, &w, &h);
    if( w < os.scale || h < os.scale ) return; // minimized
    tigrResize(app, w / os.scale, h / os.scale);
    os.pos[0] = (w - app->w * os.scale) / 2;
    os.pos[1] = (h - app->h * os.scale) / 2;
    os.pos[2] = os.pos[0] + app->w * os.scale;
    os.pos[3] = os.pos[1] + app->h * os.scale;
}

window* window_create(int w, int h, const char *title, int fullscreen, int zoom, int gl) {
    SDL_SetHint(SDL_HINT_VIDEO_ALLOW_SCREENSAVER, "0");
    SDL_SetHint(SDL_HINT_APP_NAME, "Spectral");
    SDL_SetMainReady();
    if( !SDL_Init(SDL_INIT_VIDEO) ) return NULL;
    SDL_InitSubSystem(SDL_INIT_GAMEPAD); // optional

    // zoom levels are relative to desktop scaling
    float dpi = SDL_GetDisplayContentScale(SDL_GetPrimaryDisplay());
    memset(&os, 0, sizeof(os));
    os.scale = zoom * (dpi >= 1.5f ? (int)(dpi + 0.5f) : 1);
    os.cursor = 1;

    // pick best api available
    int apis[] = { VIDEO_GPU, VIDEO_GL, VIDEO_SOFT }, i = gl ? 1 : 0;
    const char *force = getenv("SPECTRAL_VIDEO"); // gpu,gl,soft. for troubleshooting
    if( force ) i = !strcmp(force, "soft") ? 2 : !strcmp(force, "gl") ? 1 : i;
    for( ; i < countof(apis); ++i ) {
        SDL_WindowFlags flags = video_window_flags(apis[i]) | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIDDEN | (fullscreen ? SDL_WINDOW_FULLSCREEN : 0);
        os.win = SDL_CreateWindow(title, w * os.scale, h * os.scale, flags);
        if( os.win ) {
            if( video_open(os.win, apis[i]) ) break;
            SDL_DestroyWindow(os.win), os.win = NULL;
        }
    }
    if( !os.win ) return NULL;

    app = tigrBitmap(w, h);
    app->handle = os.win;

    SDL_SetWindowMinimumSize(os.win, 32 * os.scale, 32 * os.scale);
    if( !fullscreen ) SDL_SetWindowPosition(os.win, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED);
    SDL_StartTextInput(os.win);
    SDL_ShowWindow(os.win);
    SDL_RaiseWindow(os.win);
    window_title(title);
    window_layout();
    return app;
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
void window_desktop(int *w, int *h) {
    *w = *h = 0;
    SDL_SetMainReady();
    if( !SDL_Init(SDL_INIT_VIDEO) ) return;
    const SDL_DisplayMode *mode = SDL_GetDesktopDisplayMode(SDL_GetPrimaryDisplay());
    if( mode ) *w = mode->w * mode->pixel_density, *h = mode->h * mode->pixel_density;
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

static void window_event(const SDL_Event *e) {
    static int is_repeat = 0; // autorepeated keys do not type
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
            if( !is_repeat )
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
    video_present(app->pix, app->w, app->h, os.pos, os.params);
    mouse_cursor_apply();

    // input, since last frame
    memcpy(os.prev, os.keys, sizeof(os.prev));
    for( int i = 0; i < countof(os.keys); ++i ) if( os.released[i] ) os.keys[i] = os.released[i] = 0;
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

int (alert)(const char *title, const char *body) {
    fprintf(stderr, "%s\n", body);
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
