// panels: page behind the selected row is revealed at the right of current one, so user can see what is in there before opening it.
// when opened, both of them scroll to the left. when going back, both scroll to the right.
//
// - pages know nothing about this: they are drawn as usual, but in a layer of their own. see: menu_layer()
// - next panel grows from nothing to its whole width. its background is dithered, from solid (top left) to almost nothing (bottom right).
//   text and pictures are not: they are always crisp. when opened, the dithering goes with the panel and becomes solid.
// - mouse can use the next panel right away: whatever changes a value does it in place. a row that opens another page needs some room at
//   its right: if there is none, everything scrolls one panel. wide screens have room for more than two panels.

enum { SLIDE_MS = 220, REVEAL_MS = 180 };

static int menu_is_full(int page) { // pages that use the whole screen. others are a panel, and maybe something else at its right
    return page == PG_GAMES || page == PG_SAVES || page == PG_TEXT || page == PG_IMAGE || page == PG_KEYS || page == PG_PAD || page == PG_RANKS || page == PG_CHOOSE || (page == PG_LOBBY && lobby.state == LOBBY_ON);
}
static float menu_since(uint64_t from, int ms) { return CLAMP((time_ns() - from) / (ms * 1000000.f), 0, 1); }

static void menu_draw(int page);
static void menu_no_keys()  { menu.up = menu.down = menu.left = menu.right = menu.enter = menu.tab = menu.space = menu.del = menu.home = menu.end = menu.pgup = menu.pgdn = 0; }
static void menu_no_mouse() { menu.mx = menu.my = -10000, menu.click = menu.press = menu.moved = 0, menu.wheel = 0; }

static Tigr *menu_layer_new(int slot) {
    static Tigr *layers[2]; TPixel none = {0};
    if( layers[slot] && (layers[slot]->w != ui->w || layers[slot]->h != ui->h) ) tigrFree(layers[slot]), layers[slot] = 0;
    if( !layers[slot] ) layers[slot] = tigrBitmap(ui->w, ui->h);
    tigrFill(layers[slot], 0,0, ui->w,ui->h, none);
    return layers[slot];
}
static int menu_layer_next; // page behind its selected row
static Tigr *menu_layer(int slot, int page, int depth, int mode) { // draws a page in a layer. mode: 0: page with focus, 1: next one, 2: the one that is leaving
    Tigr *to = menu_layer_new(slot), *ui_ = ui;
    ui = to, menu_paper = MENU_PAPER;
    if( !mode ) menu_draw(page);
    else { // it must not change anything: no input, and everything gets restored later
        static struct menu bak; bak = menu; int cmd = cmdkey; const char *arg = cmdarg;
        menu_no_keys(), menu_no_mouse(), menu.lb = 0;
        menu.preview = mode, menu.depth = depth, menu.stack[depth-1] = page, menu.next = 0; // next: a row that opens nothing leaves it as it is
        if( mode == 1 ) menu.sel[page] = menu.scroll[page] = 0;
        menu_draw(page);
        int count = menu.count[page]; menu_layer_next = menu.next;
        menu = bak, menu.count[page] = count, cmdkey = cmd, cmdarg = arg;
    }
    ui = ui_, menu_paper = 255;
    return to;
}

// draws a layer, with its background dithered.
// `offset`: where the layer goes. `area`: width of the gradient. it goes with the layer. `solid`: 0..1, dithering fades out. `ink`: 0..1, everything else fades in
static void menu_dither(Tigr *from, int offset, int width, int height, int area, float solid, float ink) {
    enum { CELL = 2 };
    static byte bayer[64]; // thresholds, 0..63
    do_once for( int i = 0; i < 64; ++i ) { int x = i & 7, y = i >> 3, v = 0; for( int b = 0; b < 3; ++b ) v = v * 4 + (((x ^ y) >> b & 1) * 2 + (y >> b & 1)); bayer[i] = v; }

    byte paper[256]; // how many cells are on, along the diagonal
    for( int i = 0; i < 256; ++i ) { float d = CLAMP(1.05f - 0.95f * i / 255, 0, 1); paper[i] = (d + (1 - d) * solid) * ink * 64 + 0.5f; }
    int fg = ink * 64 + 0.5f;

    int x0 = offset < 0 ? 0 : offset, x1 = offset + width; if( x1 > ui->w ) x1 = ui->w; if( area < 1 ) area = 1;
    for( int y = 0; y < height; ++y ) {
        const TPixel *src = from->pix + y * from->w - offset; TPixel *dst = ui->pix + y * ui->w;
        for( int x = x0; x < x1; ++x ) {
            if( !src[x].a ) continue;
            int at = x - offset, far_ = at * 255 / area, u = ((far_ > 255 ? 255 : far_) + y * 255 / height) / 2;
            if( bayer[(y / CELL & 7) * 8 + (at / CELL & 7)] >= (src[x].a == MENU_PAPER ? paper[u] : fg) ) continue;
            dst[x] = src[x]; if( src[x].a == MENU_PAPER ) dst[x].a = 255;
        }
    }
}
enum { MENU_ROOM = 150, MENU_COLS = 6 }; // a panel needs this room, at least

static int menu_area(int left, int page) { int w = ui->w - left; return menu_is_full(page) || w < MENU_PANEL + 1 ? w : MENU_PANEL + 1; } // width of a panel, when it is the next one
static int menu_narrow(int left) { int w = ui->w - left - 1; return w >= MENU_PANEL ? MENU_PANEL : w < MENU_ROOM ? MENU_ROOM : w; } // its contents have to fit

static void menu_slide_frame(int page) { // panels are moving. mouse has to wait until they stop
    float t = menu_since(menu.slide_from, SLIDE_MS);
    int back = menu.slide < 0, depth = menu.depth + back, by = menu.slide_by; // depth: of the page at the right
    if( by > depth - 1 ) by = depth - 1;
    int right = back ? menu.slide_page : page;
    t = 1 - (1-t)*(1-t)*(1-t); if( back ) t = 1 - t;
    menu_no_mouse();
    menu.next = 0;

    int H = menu_height(), left = menu.stack[depth-1-by], step = by == 1 && menu_is_full(left) ? ui->w : MENU_PANEL;
    int at = (int)(step * by * (1 - t) + 0.5f), area = menu_area(step * by, right);
    char line[sizeof(menu.line)] = "", keys[sizeof(menu.keys)] = "";
    for( int i = by; i > 0; --i ) { // the ones at the left
        if( at - step * i + step <= 0 ) continue;
        Tigr *a = menu_layer(0, menu.stack[depth-1-i], depth - i, back && i == 1 ? 0 : 2);
        if( back && i == 1 ) strcpy(line, menu.line), strcpy(keys, menu.keys);
        if( back && (!browser || menu.depth != depth - 1) ) return; // user is in a hurry
        if( menu.stack[depth-1-i] == PG_ROOT ) menu_ghost.x += at - step * i;
        menu_dither(a, at - step * i, step, H, area, 1, 1);
    }
    int full = menu_is_full(right), w = menu_narrow(step * by);
    menu_w = full ? MENU_PANEL : w + (int)((MENU_PANEL - w) * t);
    Tigr *b = menu_layer(1, right, depth, back ? 2 : 0);
    if( back ) strcpy(menu.line, line), strcpy(menu.keys, keys);
    if( full ) menu_dither(b, at, ui->w, H, area, t, 1);
    else {
        menu_dither(b, at, MENU_W + 1, H, area, t, 1);
        for( int y = 0; y < H; ++y ) for( int x = 0; x <= MENU_W && x < b->w; ++x ) b->pix[x + y * b->w].a = 0; // and whatever is at the right of the panel
        menu_dither(b, at, ui->w, H, area, 1, t);
    }
    menu_w = MENU_PANEL;
}

static struct { int page; uint64_t since; int wanted; uint64_t when; float solid; } menu_cols[MENU_COLS + 1]; // panels at the right of current one: 1, 2...
static int menu_col; // the one with the mouse

static void menu_go(int n) { // opens n-th panel at the right. it stays as it is
    menu_leave(menu_page());
    for( int i = 1; i <= n; ++i ) menu.stack[menu.depth++] = menu_cols[i].page;
    menu.slide = 1, menu.slide_by = n, menu.slide_from = time_ns();
    menu.looking = menu_page();
}

static int menu_panel_mouse(int i, int left, Tigr **layer) { // draws a panel that is below the mouse. returns 1 if user went somewhere else
    static struct menu bak; bak = menu;
    int page = menu_cols[i].page, depth = menu.depth + i, cursor = mouse().cursor, cmd = cmdkey;
    Tigr *ui_ = ui;
    ui = *layer = menu_layer_new(1);
    menu_no_keys();
    if( menu.mx >= 0 ) menu.mx -= left;
    for( int k = 1; k <= i; ++k ) menu.stack[bak.depth + k - 1] = menu_cols[k].page;
    menu.preview = 3, menu.depth = depth, menu.next = 0;
    menu_paper = MENU_PAPER;
    mouse_cursor(1);
    menu_draw(page);
    int hot = mouse().cursor == 2, click = menu.click, top = menu_page();
    ui = ui_, menu_paper = 255;
    if( !hot ) mouse_cursor(cursor);
    menu.preview = 0;
    if( !browser || !menu.depth ) return 1; // closed

    if( menu.depth != depth || top != page ) {
        if( menu.depth == depth + 1 && menu.stack[depth-1] == page ) { // opens another page
            if( top == menu.next && !menu_is_full(top) ) { // it is the one that gets revealed at its right
                menu.depth = bak.depth, menu.slide = 0;
                if( ui->w - left - MENU_PANEL < MENU_ROOM ) { menu_go(i); return 1; }
                menu.sel[top] = 0; // there it is
            }
            else { if( menu.slide ) menu.slide_by = i + 1; menu.looking = top; return 1; }
        }
        else if( menu.depth >= depth ) return 1; // somewhere else
    }
    int go = (menu.fetch && !bak.fetch) || (click && !hot); // downloads belong to a page. and a click on nothing opens the panel
    int next = menu.next;
    // back to current page. values have changed, and nothing else
    memcpy(menu.stack, bak.stack, sizeof(menu.stack[0]) * bak.depth);
    menu.depth = bak.depth, menu.slide = bak.slide, menu.preview = bak.preview, menu.page = bak.page, menu.row = bak.row, menu.y = bak.y, menu.sel_y = bak.sel_y;
    menu.up = bak.up, menu.down = bak.down, menu.left = bak.left, menu.right = bak.right, menu.enter = bak.enter, menu.tab = bak.tab, menu.space = bak.space;
    menu.mx = bak.mx, menu.my = bak.my, menu.click = 0;
    menu.next = next;
    if( go && cmdkey == cmd ) { menu_go(i); return 1; }
    return 0;
}

static void menu_aim(int col, int last) { // safe triangle: mouse can go diagonally to the next panel, without selecting the rows in between
    enum { AIM_MS = 300, AIM_SLOP = 4 };  // how long it can go without getting any closer, and some room for hands that shake
    static int x, y, best, from = -1; static uint64_t until; // where the triangle starts. it ends at both corners of the next panel
    int edge = (col + 1) * MENU_PANEL, H = menu_height(), was = until != 0;
    if( col >= 0 && col < last && col == from && !menu.lb && !menu.click && menu.mx >= x ) {
        float t = (menu.mx - x + AIM_SLOP) / (float)(edge - x + AIM_SLOP);
        if( menu.my >= y - y * t && menu.my <= y + (H - y) * t ) {
            if( menu.mx > best ) best = menu.mx, until = time_ns() + AIM_MS * 1000000ull;
            if( time_ns() < until ) { menu.moved = 0; return; }
        }
    }
    if( was && col == from ) menu.moved = 1; // it was not going there: select the row below the mouse, even if it has stopped
    x = best = menu.mx, y = menu.my, from = col, until = 0;
}

static void menu_panels(int page) {
    static int base, grab = -1; int H = menu_height();
    menu.looking = page;

    if( menu.slide && menu_since(menu.slide_from, SLIDE_MS) >= 1 ) menu.slide = 0;
    if( base != page || menu.slide ) base = page, menu_col = 0, menu_cols[1].page = 0, grab = -1;
    if( menu.slide ) { menu_slide_frame(page); return; }

    // panel below the mouse. it keeps the mouse while a button is held
    int col = -1, last = 0; while( last < MENU_COLS && menu_cols[last+1].page ) ++last;
    if( grab >= 0 ) col = grab;
    else if( menu.my < 0 || menu.my >= H || num_options || !last ) col = 0;
    else {
        col = menu.mx <= MENU_PANEL ? 0 : (menu.mx - 1) / MENU_PANEL;
        if( col >= last ) col = menu_is_full(menu_cols[last].page) || col == last ? last : -1;
    }
    if( col > last ) col = 0;
    if( menu.press ) grab = col; if( !menu.lb ) grab = -1;
    int keys = menu.up | menu.down | menu.left | menu.right | menu.pgup | menu.pgdn | menu.home | menu.end | menu.enter;
    if( keys ) menu_col = 0;
    if( col >= 0 && (menu.moved || menu.click || menu.press) && menu.my >= 0 && menu.my < H ) menu_col = col; // above or below the panels: they stay as they are
    if( menu.up | menu.down | menu.pgup | menu.pgdn | menu.home | menu.end | (menu.moved && !col && menu.mx >= 0 && menu.mx < MENU_PANEL) ) menu.touched = 1;

    menu_aim(col, last);

    // current one
    struct { int mx, my, click, press, moved; float wheel; } m = { menu.mx, menu.my, menu.click, menu.press, menu.moved, menu.wheel };
    int lb = menu.lb;
    if( col ) menu_no_mouse(), menu.lb = 0;
    menu.next = 0;
    menu_draw(page);
    if( !browser || menu_page() != page || menu.slide ) return;
    int first = menu.next, next = menu_is_full(page) || (page == PG_ROOT && !menu.touched) || num_options ? 0 : first; // first thing to see is the main menu, and nothing else

    // and the ones at its right
    for( int i = 1; i <= MENU_COLS; ++i ) {
        int left = i * MENU_PANEL, full = next && menu_is_full(next);
        if( !next || menu.depth + i > countof(menu.stack) - 1 || (i > 1 && ui->w - left < MENU_ROOM) ) { menu_cols[i].page = 0; if( menu_col >= i ) menu_col = 0; break; }
        if( menu_cols[i].wanted != next ) menu_cols[i].wanted = next, menu_cols[i].when = time_ns();
        if( menu_cols[i].page != next ) {
            if( next == PG_GAMES ) { // this one is slow to prepare: do it only if user stays there
                if( time_ns() - menu_cols[i].when < 120000000ull ) { menu_cols[i].page = 0; if( menu_col >= i ) menu_col = 0; break; }
                games_start();
            }
            menu_cols[i].page = next, menu_cols[i].since = time_ns(), menu_cols[i].solid = 0, menu_cols[i+1 <= MENU_COLS ? i+1 : i].page = i+1 <= MENU_COLS ? 0 : next;
            menu.sel[next] = menu.scroll[next] = 0;
            if( menu_col >= i ) menu_col = i - 1, col = -1;
        }
        if( i == 1 ) { TPixel p = ui_00; p.a = menu_col && (menu_cols[1].page == PG_PICTURE || menu_cols[1].page == PG_COLOURS) ? 0 : 144; tigrFill(ui, MENU_PANEL + 1,0, ui->w - MENU_PANEL - 1,H, p); } // what current page had at its right. leave only the dimmed game

        float t = menu_since(menu_cols[i].since, REVEAL_MS); t = 1 - (1-t)*(1-t)*(1-t);
        int width = menu_area(left, next) * t + 0.5f, focus = menu_col >= i && !full, following = 0;
        float solid = !focus ? 0 : (next == PG_PICTURE || next == PG_COLOURS) && ui->w - left - MENU_PANEL < 100 ? 0.6f : 1; // easier to read. but there must be some game to look at
        menu_cols[i].solid += (solid - menu_cols[i].solid) * 0.25f;
        Tigr *layer;
        if( !full ) menu_w = menu_narrow(left);
        if( full && col == i ) {
            mouse_cursor(2);
            if( m.click ) { menu.sel[next] = 0; menu_go(i); return; }
        }
        if( focus && col == i ) {
            menu.mx = m.mx, menu.my = m.my, menu.click = m.click, menu.press = m.press, menu.moved = m.moved, menu.wheel = m.wheel, menu.lb = lb;
            int gone = menu_panel_mouse(i, left, &layer);
            menu_w = MENU_PANEL;
            if( gone ) return;
            following = menu.next, menu.looking = next;
            menu_no_mouse(), menu.lb = 0;
        }
        else if( focus ) { // its selected row remains there, so do the panels that come after
            layer = menu_layer(1, next, menu.depth + i, 2);
            following = menu_layer_next, menu.looking = next;
        }
        else layer = menu_layer(1, next, menu.depth + i, 1);
        menu_w = MENU_PANEL;

        menu_dither(layer, left, width, H, width, menu_cols[i].solid, 1);
        if( t < 1 ) tigrFill(ui, left + width,0, 1,H, ui_ff); // moving edge
        else if( !full && left + MENU_PANEL < ui->w ) tigrFill(ui, left + MENU_PANEL,0, 1,H, ui_ff);
        tigrFill(ui, left,0, 1,H, ui_ff);
        next = following;
    }
    menu.next = menu_cols[1].page ? first : 0;
    menu.mx = m.mx, menu.my = m.my;
}
