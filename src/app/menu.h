// menu: everything that user can do is in here. ESC opens it.
//
// - `browser` is true while menu is open. machine is paused then, unless user is playing with somebody else.
// - a page is a function that declares its rows, once per frame. see: menu_row(), menu_pick(), menu_bar()... and app/menu_pages.h
// - all pages work with keyboard, mouse (wheel changes the value under the pointer, right button goes back) and gamepad.
// - bottom line tells what the selected row does. technical names go there. text after '|' lists the keys.
// - text and widgets are 1-bit: ink and paper, and a mix of both for whatever is secondary. ink and paper are colors 15 and 0 of the
//   palette in use. see: menu_theme()

#include "app/menu_ghost.h"

extern bool browser;
extern int cmdkey;
extern const char *cmdarg;

#define IC_STOP     "\xe2\x96\xa0"
#define IC_RESET    "\xf0\x9f\x97\xb2"
#define IC_MACHINE  "\xee\x80\x8c"
#define IC_TV       "\xe2\x96\x92"
#define IC_NOTE     "\xe2\x99\xac"
#define IC_MUSIC    "\xe2\x99\xab"
#define IC_PALETTE  "\xef\x80\xad"
#define IC_LOBBY    "\xef\x81\x82"
#define IC_MORE     "\xe2\x80\xa6"
#define IC_QUIT     "\xe2\x95\xb3"
#define IC_KEY      "\xef\x81\x94"
#define IC_WAND     "\xef\x80\x99"
#define IC_RUN      "\xf0\x9f\xaf\x87"
#define IC_SPEED    "\xef\x80\x9e"
#define IC_FIRE     "\xef\x81\x89"
#define IC_REC      "\xef\x81\x80"
#define IC_BUG      "\xef\x80\xb4"
#define IC_CONSOLE  "\xee\x80\x80"
#define IC_SKULL    "\xef\x81\x91"
#define IC_FULL     "\xf0\x9c\xb2\x8b"
#define IC_SIZE     "\xe2\x86\x95"
#define IC_MAP      "\xef\x81\x95"
#define IC_BOOK     "\xef\x80\x8a"
#define IC_K        "\xf0\x9c\xb3\xa0"
#define IC_L        "\xf0\x9c\xb3\xa1"
#define IC_F        "\xf0\x9c\xb3\x9b"
#define IC_U        "\xf0\x9c\xb3\xaa"
#define IC_E        "\xf0\x9c\xb3\x9a"
#define IC_WAVE     "\xf0\x9c\xb2\x80"
#define IC_HORACE   "\xee\x80\x81"
#define IC_STATIC   "\xf0\x9c\xb7\xbe"
#define IC_BACK     "\xe2\x86\xb2"
#define IC_OK       "\xe2\x9c\x93"
#define IC_CLOCK    "\xe2\x97\xb4"
#define IC_GHOST    "\xef\x81\x83"
#define IC_FACE     "\xe2\x98\xba"
#define IC_WIFI     "\xef\x80\xbe"
#define IC_LIST     "\xce\x9e"
#define IC_UP       "\xe2\xad\xa1"
#define IC_DOWN     "\xe2\xad\xa3"
#define IC_LENS     "\xf0\x9c\xb2\x8f"
#define IC_GLOBE    "\xe2\x97\x8b"
#define IC_BOX      "\xe2\x96\xa1"
#define IC_MAN      "\xef\x80\xa9"
#define IC_CROWN    "\xee\x80\x8a"
#define IC_LEFT     "\xe2\x86\x90"
#define IC_PREV     "\xe2\x80\xb9"
#define IC_NEXT     "\xe2\x80\xba"
#define IC_SIDES    "\xe2\x86\x94"
#define IC_PLAY     PLAY_STR
#define IC_PAUSE    PAUSE_STR
#define IC_FF       PLAY_STR "\b\b\b" PLAY_STR
#define IC_REW      REVPLAY_STR "\b\b\b" REVPLAY_STR

enum {
    PG_NONE, PG_ROOT, PG_GAME, PG_TEXT, PG_IMAGE, PG_CHEATS, PG_TRACKS, PG_GAMES, PG_VERSIONS, PG_REPLAYS, PG_SAVES, PG_TAPE, PG_LOADING,
    PG_MACHINE, PG_PICTURE, PG_COLOURS, PG_EDITOR, PG_SOUND, PG_CONTROLS, PG_PAD, PG_KEYS, PG_KEY, PG_TYPING, PG_MORE, PG_ABOUT,
    PG_LOBBY, PG_PERSON, PG_CODE, PG_FACE, PG_FILTERS, PG_RANKS, PG_CHOOSE, PG_COUNT
};

enum { // sizes, in pixels
    MENU_PANEL = 224,// width of the panel
    MENU_X = 10,     // left side of the rows. PAL composite smears the first 8 pixels of each line
    MENU_TOP = 32,   // first row
    MENU_FOOT = 20,  // bottom line
    MENU_CHR = 7,    // width of a character
};
static int menu_w = MENU_PANEL; // width of the panel being drawn. narrower if it is at the right of another one, and there is no room for it
#define MENU_W menu_w

enum { MENU_ENTER = 1, MENU_NEXT = 2, MENU_PREV = 4, MENU_DEL = 8 }; // what user did to a row

static struct menu {
    int stack[12], depth;
    int sel[PG_COUNT], count[PG_COUNT], scroll[PG_COUNT]; // selected row, number of rows, and pixels scrolled of each page
    // input
    int up, down, left, right, enter, tab, space, del, home, end, pgup, pgdn;
    int mx, my, lb, moved, click, press;
    float wheel;
    // layout of current page
    int page, row, y, pitch, sel_y;
    // bottom line
    char line[256], keys[128], told[256]; uint64_t told_until, hint_until;
    // things that happen later
    int fetch;                                                  // what is being downloaded. see: menu_fetch()
    unsigned lazy; char lazy_arg[32]; uint64_t lazy_at;         // values that restart something: wait until user makes up his mind
    int key;                                                    // PG_KEY: function key being set
    int pad_wait;                                               // ignore gamepad until its buttons are released
    // panels. see: app/menu_slide.h
    int preview;                                                // drawing a page that has no focus. 1: next one, 2: one that is leaving, 3: next one, below the mouse
    int next, touched;                                          // page behind the selected row, and whether user has moved yet
    int slide, slide_page, slide_by; uint64_t slide_from;       // +1: opening a page, -1: going back from slide_page. slide_by: number of panels
    int looking;                                                // page that user is dealing with: current one, or any of the panels at its right
    int hotkey;                                                 // command launched from a function key
} menu;

enum { MENU_PAPER = 254 };
static int menu_paper = 255;   // alpha of the background of a page. panels need to tell it from everything else. see: app/menu_slide.h
static int menu_pad_listening; // PG_PAD: next key is for a gamepad button

static int menu_height() { return _240 - MENU_FOOT; }
static int menu_page() { return browser && menu.depth ? menu.stack[menu.depth-1] : PG_NONE; }

// ----------------------------------------------------------------------------
// text

static const rgba menu_white() { return ui_ff.rgba; }
static const rgba menu_black() { return ui_00.rgba; }
static TPixel menu_mix(int ink) { // 0: paper, 100: ink
    return tigrRGB(ui_00.r + (ui_ff.r - ui_00.r) * ink / 100, ui_00.g + (ui_ff.g - ui_00.g) * ink / 100, ui_00.b + (ui_ff.b - ui_00.b) * ink / 100);
}
static int menu_dim = 63;      // how much ink secondary texts have
static const rgba menu_gray()  { return menu_mix(menu_dim).rgba; }
static TPixel menu_paper_() { TPixel p = ui_00; p.a = menu_paper; return p; }

static float menu_light(TPixel c) { // relative luminance, 0..1
    float r = c.r / 255.f, g = c.g / 255.f, b = c.b / 255.f;
    return 0.2126f * powf(r, 2.2f) + 0.7152f * powf(g, 2.2f) + 0.0722f * powf(b, 2.2f);
}
static void menu_theme() { // once per frame. menu has the colors of the palette in use
    TPixel paper, ink; paper.rgba = ZXPalette[0] | 0xff000000, ink.rgba = ZXPalette[15] | 0xff000000;
    float a = menu_light(paper), b = menu_light(ink), contrast = a > b ? (a + 0.05f) / (b + 0.05f) : (b + 0.05f) / (a + 0.05f);
    if( contrast < 3 ) paper = tigrRGB(0,0,0), ink = tigrRGB(255,255,224); // not readable. 3:1 is what WCAG asks for large texts
    menu_dim = contrast >= 3 && contrast < 6 ? 80 : 63;
    ui_00 = paper, ui_ff = ink, ui_colors[0] = paper.rgba, ui_colors[1] = ink.rgba;
}

static const char *menu_clean(const char *text) { // text from outside may have some of our control codes
    char *s = va("%s", text ? text : "");
    for( char *p = s; *p; ++p ) if( *p == '~' ) *p = '-'; else if( (byte)*p < 32 ) *p = ' ';
    return s;
}
static int menu_width(const char *text) { ui_monospaced = 1; return ui_print(NULL, 0,0, NULL, text) & 0xffff; }
static void menu_print(int x, int y, rgba color, const char *text) {
    rgba colors[2] = { color == menu_black() ? menu_white() : menu_black(), color };
    ui_print(ui, x, y, colors, text);
}
static void menu_print_right(int x, int y, rgba color, const char *text) { menu_print(x - menu_width(text), y, color, text); }
static const char *menu_fit(const char *text, int w) { // truncates text to given width
    if( menu_width(text) <= w ) return text;
    char *s = va("%s", text); int n = strlen(s);
    while( n > 0 && menu_width(s) > w - MENU_CHR ) { do --n; while( n > 0 && (s[n] & 0xc0) == 0x80 ); s[n] = 0; }
    while( n > 0 && s[n-1] == ' ' ) s[--n] = 0;
    return va("%s" IC_MORE, s);
}
static int menu_wrap(int x, int y, int w, rgba color, const char *text, int draw) { // returns y of next line
    while( *text ) {
        int n = 0, cut = 0, px = 0; // bytes that fit in this line
        while( text[n] && text[n] != '\n' ) {
            if( text[n] == ' ' ) cut = n;
            int c = 1; while( (text[n+c] & 0xc0) == 0x80 ) ++c;
            if( px + MENU_CHR > w ) { if( text[n] == ' ' ) cut = n; if( cut ) n = cut; break; }
            px += MENU_CHR, n += c;
        }
        if( n == 0 && *text != '\n' ) break;
        if( draw && y + 8 <= menu_height() ) menu_print(x, y, color, va("%.*s", n, text));
        y += 9, text += n;
        if( *text == '\n' ) ++text; else while( *text == ' ' ) ++text;
    }
    return y;
}
static void menu_big(int x, int y, const char *text) { // double size
    static Tigr *t; if( !t ) t = tigrBitmap(400, 10);
    tigrFill(t, 0,0, t->w,t->h, tigrRGB(0,0,0));
    rgba colors[2] = { tigrRGB(0,0,0).rgba, tigrRGB(255,255,255).rgba };
    ui_print(t, 0,0, colors, text);
    int w = menu_width(text) + 1; if( w > t->w ) w = t->w;
    for( int j = 0; j < t->h; ++j ) for( int i = 0; i < w; ++i ) if( t->pix[i + j * t->w].r ) tigrFill(ui, x+i*2, y+j*2, 2,2, ui_ff);
}

// ----------------------------------------------------------------------------
// bottom line

static void menu_line(const char *line) { // "what it does|ENTER Key  DEL Other key"
    snprintf(menu.line, sizeof(menu.line), "%s", line ? line : "");
    char *bar = strchr(menu.line, '|');
    snprintf(menu.keys, sizeof(menu.keys), "%s", bar ? bar + 1 : "");
    if( bar ) *bar = 0;
}
static void menu_tell(const char *text) { // result of some action. stays there for a while
    snprintf(menu.told, sizeof(menu.told), "%s", text);
    menu.told_until = time_ns() + 2500000000ull;
}
static void menu_foot(int alpha) {
    int y = _240 - MENU_FOOT, told = menu.told[0] && time_ns() < menu.told_until;
    TPixel paper = ui_00; paper.a = alpha;
    tigrFill(ui, 0,y, _320,MENU_FOOT, paper);
    tigrFill(ui, 0,y, _320,1, ui_ff);
    int w = told ? 0 : menu_width(menu.keys);
    if( w && menu_width(menu.line) > _320 - 38 - w ) w = 0; // no room for both
    if( w ) menu_print(_320 - 14 - w, y + 7, menu_gray(), menu.keys);
    menu_print(MENU_X + 4, y + 7, menu_white(), menu_fit(told ? menu.told : menu.line, _320 - 28 - (w ? w + 10 : 0)));
}

// ----------------------------------------------------------------------------
// navigation

static void menu_leave(int page); // see: app/menu_pages.h
static int menu_fetch_cancel();   // see: app/menu_games.h
static Tigr *menu_layer(int slot, int page, int depth, int mode); // see: app/menu_slide.h

static void menu_later(unsigned cmd, const char *arg) { menu.lazy = cmd; snprintf(menu.lazy_arg, sizeof(menu.lazy_arg), "%s", arg); menu.lazy_at = time_ns() + 600000000ull; }
static void menu_flush() { if( menu.lazy && !cmdkey ) cmdkey = menu.lazy, cmdarg = va("%s", menu.lazy_arg), menu.lazy = 0; }

static void menu_close() {
    if( !browser ) return;
    menu_leave(menu_page());
    menu_flush();
    browser = 0, menu.depth = 0, menu.slide = 0, menu.pad_wait = 1;
    window_keys_clear(); // so machine does not get the key that closed the menu
}
static void menu_push(int page) {
    if( menu_page() == page ) return;
    menu_flush();
    if( !browser ) menu.depth = 0, menu.slide = 0, menu.touched = 0;
    else menu_leave(menu_page());
    if( menu.depth == countof(menu.stack) ) memmove(menu.stack, menu.stack + 1, sizeof(menu.stack[0]) * --menu.depth);
    browser = 1;
    menu.stack[menu.depth++] = page;
    if( menu.depth > 1 ) menu.slide = 1, menu.slide_by = 1, menu.slide_from = time_ns();
    menu.sel[page] = menu.scroll[page] = menu.count[page] = 0;
    menu.told[0] = 0;
}
static void menu_open(int page) { // from outside of the menu. ESC goes straight back to the game
    if( browser ) menu_leave(menu_page());
    browser = 0; menu_push(page);
}
static void menu_toggle(int page) { if( menu_page() == page ) menu_close(); else if( browser ) menu_push(page); else menu_open(page); }
static void menu_back() {
    if( menu_fetch_cancel() ) { menu_tell("Cancelled."); return; }
    if( menu.depth <= 1 ) { menu_close(); return; }
    menu_leave(menu_page());
    menu_flush();
    menu.slide = menu_page() == PG_CHOOSE ? 0 : -1, menu.slide_by = 1, menu.slide_page = menu_page(), menu.slide_from = time_ns();
    --menu.depth, menu.told[0] = 0;
}

static int games_escape(); // see: app/menu_games.h
static void menu_escape() { if( !games_escape() ) menu_back(); } // ESC key, right button, or B in the gamepad

static int menu_konami() { // returns 1 if keys were for us. up, up, down, down, left, right, left, right, B, A. in main menu, with keyboard or gamepad
    static const int keys[] = { TK_UP,TK_UP,TK_DOWN,TK_DOWN,TK_LEFT,TK_RIGHT,TK_LEFT,TK_RIGHT,'B','A' };
    static const int pads[] = { PADVK_U,PADVK_U,PADVK_D,PADVK_D,PADVK_L,PADVK_R,PADVK_L,PADVK_R,PADVK_B,PADVK_A };
    static int n; static uint64_t when; int any = 0;
    if( !browser || menu_page() != PG_ROOT || num_options || (n && time_ns() - when > 2000000000ull) ) n = 0;
    if( !browser || menu_page() != PG_ROOT || num_options ) return 0;

    for( int i = 0; i < 256; ++i ) any |= key_down(i);
    int mine = n > 3; // from here, rest of the menu does not get these keys
    if( any ) {
        int hit = key_down(keys[n]) || key_down(pads[n]), up = key_down(TK_UP) || key_down(PADVK_U);
        n = hit ? n + 1 : up ? n == 2 ? 2 : 1 : 0, when = time_ns();
        mine = mine && hit;
    }
    if( mine ) menu.left = menu.right = menu.enter = 0;
    if( n < countof(keys) ) return mine;

    n = 0, ZX_KONAMI ^= 1, app_apply_shader();
    menu_tell(ZX_KONAMI ? "Hot off the press! Look in Picture > TV." : "The press is closed.");
    return 1;
}
static void menu_input() { // once per frame
    static int tbl[256], lb, rb, px, py;
    struct mouse m = mouse();
    int busy = num_options > 0;
    menu.moved = m.x != px || m.y != py, px = m.x, py = m.y;
    menu.mx = m.x, menu.my = m.y, menu.wheel = busy ? 0 : m.wheel;
    menu.press = m.lb && !lb && !busy, menu.click = !m.lb && lb && !busy, lb = m.lb, menu.lb = m.lb && !busy;
    int back = !m.rb && rb && !busy; rb = m.rb;

    #define REPEAT_(a,b) (key_repeat_(a, tbl) | (menu.pad_wait ? 0 : key_repeat_(b, tbl)))
    #define PRESS_(a,b)  (key_down(a) || (!menu.pad_wait && key_down(b)))
    menu.up = REPEAT_(TK_UP, PADVK_U), menu.down = REPEAT_(TK_DOWN, PADVK_D), menu.left = REPEAT_(TK_LEFT, PADVK_L), menu.right = REPEAT_(TK_RIGHT, PADVK_R);
    menu.pgup = REPEAT_(TK_PAGEUP, PADVK_LB), menu.pgdn = REPEAT_(TK_PAGEDN, PADVK_RB);
    menu.enter = PRESS_(TK_RETURN, PADVK_A), menu.tab = PRESS_(TK_TAB, PADVK_Y), menu.space = PRESS_(TK_SPACE, PADVK_X), menu.del = key_down(TK_DELETE);
    menu.home = key_down(TK_HOME), menu.end = key_down(TK_END);
    back |= !menu.pad_wait && key_down(PADVK_B);
    #undef REPEAT_
    #undef PRESS_
    if( key_held(TK_ALT) ) menu.enter = 0; // ALT+ENTER is full screen
    if( busy || !browser ) menu.up = menu.down = menu.left = menu.right = menu.pgup = menu.pgdn = menu.enter = menu.tab = menu.space = menu.del = menu.home = menu.end = back = 0;
    if( menu.pad_wait && !(gamepad(1) & 0xffff) ) menu.pad_wait = 0;
    if( menu_konami() ) back = 0;
    if( back ) menu_escape();
}

// ----------------------------------------------------------------------------
// rows

static int menu_selected(int i) { return menu.sel[menu.page] == i && menu.preview != 1; } // previews have no selection
static int menu_inside(int x, int y, int w, int h) { return menu.mx >= x && menu.mx < x+w && menu.my >= y && menu.my < y+h; }

static void menu_begin(const char *title) { // panel, title, and selection
    int pg = menu.page = menu_page(), n = menu.count[pg], H = menu_height();
    tigrFill(ui, 0,0, MENU_W,H, menu_paper_());
    tigrFill(ui, MENU_W,0, 1,H, ui_ff);
    int x = MENU_X + 4;
    if( menu.depth > 1 ) {
        menu_big(x, 10, IC_LEFT); x += 18;
        if( !menu.preview && menu_inside(0,0, x,MENU_TOP-2) ) { mouse_cursor(2); if( menu.click ) { menu.click = 0; menu_back(); } }
    }
    if( pg == PG_ROOT ) { // ghost flies between title and ESC
        int from = (x -= 4) + menu_width(title) * 2, to = MENU_W - 10 - menu_width("ESC Resume");
        menu_ghost.on = 1, menu_ghost.x = (from + to - GHOST_SIZE) / 2, menu_ghost.y = 9;
    }
    menu_big(x, 10, menu_fit(title, (MENU_W - x - 4) / 2));

    if( menu.up   && n ) menu.sel[pg] = (menu.sel[pg] + n - 1) % n;
    if( menu.down && n ) menu.sel[pg] = (menu.sel[pg] + 1) % n;
    if( menu.pgup ) menu.sel[pg] -= 10;
    if( menu.pgdn ) menu.sel[pg] += 10;
    if( menu.home ) menu.sel[pg] = 0;
    if( menu.end  ) menu.sel[pg] = n;
    if( n ) menu.sel[pg] = CLAMP(menu.sel[pg], 0, n - 1);

    menu.row = 0, menu.sel_y = MENU_TOP;
    menu.y = MENU_TOP;
}
static void menu_end() { // scroll, if there are too many rows
    int pg = menu.page, H = menu_height() - 2, over = menu.y - H;
    if( menu.sel[pg] == 0 ) menu.sel_y = MENU_TOP;
    int target = menu.sel_y + menu.pitch * 2 - H; // there is one more row at sight
    if( menu.sel[pg] == menu.row - 1 ) target = over;
    if( menu.scroll[pg] < target ) menu.scroll[pg] = target;
    if( menu.scroll[pg] > menu.sel_y - MENU_TOP ) menu.scroll[pg] = menu.sel_y - MENU_TOP;
    if( menu.scroll[pg] > over ) menu.scroll[pg] = over;
    if( menu.scroll[pg] < 0 ) menu.scroll[pg] = 0;
    if( over > 0 ) { // scrollbar
        int h = H - MENU_TOP, len = h * h / (h + over);
        tigrFill(ui, MENU_W - 4, MENU_TOP + (h - len) * menu.scroll[pg] / over, 2, len, ui_ff);
    }
    menu.count[pg] = menu.row;
}

enum { ROW_VALUE = 1, ROW_LOCKED = 2, ROW_OFF = 4 }; // locked: value does not move when selected, because it can be clicked

static int menu_row_(int flags, const char *icon, const char *label, const char *value, int bar, const char *line) {
    int pg = menu.page, i = menu.row++, y0 = menu.y, y = y0 - menu.scroll[pg], rc = 0;
    menu.y += menu.pitch;
    int visible = y >= MENU_TOP - 1 && y + menu.pitch <= menu_height(), x = MENU_X, w = MENU_W - MENU_X - 6;
    int hover = visible && menu_inside(x, y, w, menu.pitch) && !num_options, on = menu.sel[pg] == i && menu.preview != 1;
    if( hover && !on && (menu.moved || menu.click || menu.wheel) ) menu.sel[pg] = i; // drawn as selected since next frame
    if( hover ) mouse_cursor(2);
    if( on ) menu.sel_y = y0;

    int right = x + w - 4, change = flags & ROW_VALUE;
    if( change && on && bar < 0 && !(flags & ROW_LOCKED) ) value = va(IC_PREV " %s " IC_NEXT, value);
    int vw = bar >= 0 ? 74 : value ? menu_width(value) : 0, vx = right - vw;

    // events
    if( flags & ROW_OFF ) { // cannot be used now. help line tells why
        if( hover ) mouse_cursor(1);
        if( on ) menu.enter = 0, menu_line(line);
        if( hover ) menu.click = 0;
    }
    else
    if( hover && menu.click ) {
        if( bar >= 0 ) {}
        else if( change ) rc |= menu.mx >= vx - 4 && menu.mx < vx + 12 ? MENU_PREV : MENU_NEXT;
        else rc |= MENU_ENTER;
    }
    if( hover && menu.wheel && change ) rc |= menu.wheel > 0 ? MENU_NEXT : MENU_PREV, menu.wheel = 0;
    if( on && !(flags & ROW_OFF) ) {
        if( menu.enter ) rc |= change ? MENU_NEXT : MENU_ENTER;
        if( menu.left && change ) rc |= MENU_PREV;
        if( menu.right ) rc |= change ? MENU_NEXT : 0;
        if( menu.del ) rc |= MENU_DEL;
        menu_line(line);
    }
    if( rc && rc != MENU_DEL ) menu.enter = menu.click = 0;
    if( !visible ) return rc;

    // draw
    rgba ink = on ? menu_black() : flags & ROW_OFF ? menu_gray() : menu_white();
    int ty = y + (menu.pitch - 8) / 2;
    if( on ) tigrFill(ui, x, y, w, menu.pitch, flags & ROW_OFF ? menu_mix(35) : ui_ff);
    if( icon ) menu_print(x + 4, ty, ink, icon);
    menu_print(x + 4 + (icon ? 14 : 0), ty, ink, menu_fit(label, w - 8 - (icon ? 14 : 0) - (vw ? vw + 6 : 0)));
    if( bar >= 0 ) {
        TPixel c; c.rgba = ink;
        tigrFill(ui, vx, ty + 1, vw, 7, c);
        TPixel p; p.rgba = on ? menu_white() : menu_black();
        int fill = (vw - 2) * bar / 100;
        tigrFill(ui, vx + 1 + fill, ty + 2, vw - 2 - fill, 5, p);
    }
    else if( value ) menu_print(vx, ty, on ? ink : menu_gray(), value);
    return rc;
}
static int menu_row(const char *icon, const char *label, const char *value, const char *line) { // returns 1 if user chose it
    return !!(menu_row_(0, icon, label, value, -1, line) & MENU_ENTER);
}
static void menu_next(int page) { if( menu.sel[menu.page] == menu.row - 1 ) menu.next = page; } // to be called after a row that opens a page: it is revealed at the right
static void menu_link(const char *icon, const char *label, const char *value, const char *line, int page) {
    menu.next = menu.sel[menu.page] == menu.row ? page : menu.next;
    if( menu_row(icon, label, value, va("%s|ENTER Open", line)) ) menu_push(page);
}
static int menu_do(const char *icon, const char *label, const char *value, const char *line, unsigned cmd, const char *arg) { // sends a command
    if( !menu_row(icon, label, value, line) ) return 0;
    cmdkey = cmd, cmdarg = arg;
    return 1;
}
static int menu_step(const char *icon, const char *label, const char *value, const char *line) { // returns -1, 0 or +1
    int rc = menu_row_(ROW_VALUE, icon, label, value, -1, va("%s|" IC_LEFT " " "\xe2\x86\x92" " Change", line));
    return !!(rc & MENU_NEXT) - !!(rc & MENU_PREV);
}
static int menu_pick(const char *icon, const char *label, int *v, int num, const char **names, const char *line) { // one of many. returns 1 if changed
    int step = menu_step(icon, label, names[CLAMP(*v, 0, num-1)], line);
    if( step ) *v = (CLAMP(*v, 0, num-1) + num + step) % num;
    return !!step;
}
static int menu_onoff(const char *icon, const char *label, int *v, const char *line) {
    if( !menu_row(icon, label, *v ? "On" : "Off", va("%s|ENTER Change", line)) ) return 0;
    *v = !*v;
    return 1;
}
static int menu_bar(const char *icon, const char *label, int *v, const char *line) { // 0..100
    int i = menu.row, y = menu.y - menu.scroll[menu.page], old = *v, right = MENU_W - 10, w = 74;
    int rc = menu_row_(ROW_VALUE, icon, label, NULL, CLAMP(*v, 0, 100), va("%s|" IC_LEFT " " "\xe2\x86\x92" " Change", line));
    if( rc & MENU_NEXT ) *v = *v >= 100 ? 100 : (*v / 10 + 1) * 10;
    if( rc & MENU_PREV ) *v = *v <= 0 ? 0 : ((*v + 9) / 10 - 1) * 10;
    static int grab = -1; // dragging
    if( menu.press && menu_inside(right - w - 6, y, w + 12, menu.pitch) ) grab = menu.page * 1000 + i;
    if( !menu.lb && !menu.click ) grab = -1;
    if( grab == menu.page * 1000 + i ) *v = CLAMP((menu.mx - (right - w)) * 100 / w, 0, 100), menu.sel[menu.page] = i, menu.click = 0;
    return *v != old;
}
static void menu_rule() {
    int y = menu.y - menu.scroll[menu.page] + 3; menu.y += 7;
    if( y > MENU_TOP && y < menu_height() - 1 ) tigrFill(ui, MENU_X, y, MENU_W - MENU_X - 6, 1, ui_ff);
}
static void menu_note(const char *text) { // gray text between rows
    int y = menu.y - menu.scroll[menu.page] + 2, end = menu_wrap(0, y, MENU_W - MENU_X - 14, 0, text, 0);
    if( y >= MENU_TOP && end <= menu_height() ) menu_wrap(MENU_X + 4, y, MENU_W - MENU_X - 14, menu_gray(), text, 1);
    menu.y += end - y + 6;
}

// right side: whatever goes with current page
static int menu_side_y;
static void menu_side() { tigrFill(ui, MENU_W + 1, 0, _320 - MENU_W - 1, menu_height(), menu_paper_()); menu_side_y = MENU_TOP + 4; }
static void menu_side_text(rgba color, const char *text) { menu_side_y = menu_wrap(MENU_W + 16, menu_side_y, _320 - MENU_W - 26, color, text, 1) + 4; }

// pages without panel
static void menu_full(const char *title) {
    menu.page = menu_page();
    tigrFill(ui, 0,0, _320,menu_height(), menu_paper_());
    if( !title ) return;
    int x = MENU_X + 4;
    if( menu.depth > 1 ) {
        menu_big(x, 10, IC_LEFT); x += 18;
        if( menu_inside(0,0, x,MENU_TOP-2) ) { mouse_cursor(2); if( menu.click ) { menu.click = 0; menu_back(); } }
    }
    menu_big(x, 10, menu_fit(title, (_320 - x - 10) / 2));
}
static int menu_button(int i, int x, int y, int w, int h, const char *text, const char *value) { // cells of a grid. returns 1 if chosen
    int pg = menu.page, hover = menu_inside(x,y,w,h) && !num_options, on = menu.sel[pg] == i && menu.preview != 1, rc = 0;
    if( hover ) { mouse_cursor(2); if( menu.moved || menu.click ) menu.sel[pg] = i; if( menu.click ) rc = 1, menu.click = 0; }
    if( on && menu.enter ) rc = 1, menu.enter = 0;
    if( on ) tigrFill(ui, x,y,w,h, ui_ff);
    rgba ink = on ? menu_black() : menu_white();
    int vw = value ? menu_width(value) : 0;
    menu_print(x + 4, y + (h - 8) / 2, ink, menu_fit(text, w - 8 - (vw ? vw + 4 : 0)));
    if( value ) menu_print(x + w - 4 - vw, y + (h - 8) / 2, on ? ink : menu_gray(), value);
    return rc;
}
static void menu_grid_keys(int cols, int num) { // arrows move across cells, by rows
    int *s = &menu.sel[menu.page];
    if( menu.left ) --*s; if( menu.right ) ++*s;
    if( menu.up ) *s -= cols; if( menu.down ) *s += cols;
    if( menu.home ) *s = 0; if( menu.end ) *s = num - 1;
    *s = CLAMP(*s, 0, num - 1);
}

static void menu_blit(int x, int y, const rgba *src, int w, int h) { // clipped
    Tigr t = {0}; t.pix = (TPixel*)src, t.w = w, t.h = h;
    if( src ) tigrBlit(ui, &t, x,y, 0,0, w,h);
}
