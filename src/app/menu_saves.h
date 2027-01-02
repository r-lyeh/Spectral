// saved games, pictures and videos
//
// thumbnails are alive: each one is a machine that keeps on running from the moment it was saved, with no sound, keys, tapes nor disks.
// it starts over after a while. see: save_live()
//
// everything goes to .Spectral/Spectral.zip, as F/Firelord[1761]/00.sav. comment of each file is "when|tape position|disk side|media".
// each game has its own list. newest ones (up to 10) are kept in memory too, and those are what is displayed.

enum { SAVES = 10 }; // quicksaves[0..9]. newest first
enum { SAVE_SELF = 23, SAVE_LIVE = 24, SAVE_LOOP = 8 * 50 }; // other quicksaves[]: running machine while others are being played, and those
static struct save { long long when; int seek, flipped, serial; char *media, *file; } saves[SAVES]; static int num_saves, saves_all; // file: NULL if it could not be written
static struct save_file { long long when; char *name, *comment; } *save_files; static int num_save_files = -1; // all of them, newest first
static char saves_key[256]; // game whose saves are in memory: "[1761]/", "G/Game.tap/" or "" for all of them
#define SAVES_ZIP ".Spectral/Spectral.zip"
#define SAVES_TMP ".Spectral/$$sav"
static struct { Tigr *pic; int frames; } lives[SAVES + 1]; // last one is the current machine

static void save_restart() { for( int i = 0; i <= SAVES; ++i ) lives[i].frames = 0; }

static int save_files_sort(const void *a, const void *b) { long long x = ((struct save_file*)a)->when, y = ((struct save_file*)b)->when; return x < y ? 1 : x > y ? -1 : 0; }
static void save_files_read() {
    for( int i = 0; i < num_save_files; ++i ) free(save_files[i].name), free(save_files[i].comment);
    num_save_files = 0;
    for( zip *z = zip_open(SAVES_ZIP, "rb"); z; zip_close(z), z = 0 )
    for( unsigned i = 0; i < zip_count(z); ++i ) if( strendi(zip_name(z,i), ".sav") ) {
        save_files = realloc(save_files, (num_save_files + 1) * sizeof(save_files[0]));
        struct save_file *f = &save_files[num_save_files++];
        f->name = strdup(zip_name(z,i)), f->comment = strdup(zip_comment(z,i) ? zip_comment(z,i) : ""), f->when = strtoll(f->comment, 0, 10);
    }
    if( num_save_files ) qsort(save_files, num_save_files, sizeof(save_files[0]), save_files_sort);
}
static int save_files_write(const char *add, const char *data, int len, const char *comment, const char *drop) { // a copy is made first, so a crash cannot ruin them
    const char *tmp = SAVES_ZIP ".tmp"; int ok = 0, old = is_file(SAVES_ZIP);
    unlink(tmp);
    if( old && !drop ) {
        int size; char *all = readfile(SAVES_ZIP, &size); FILE *fp = all ? fopen(tmp, "wb") : NULL;
        if( fp ) ok = fwrite(all, size, 1, fp) == 1, ok &= !fclose(fp);
        free(all); if( !ok ) { unlink(tmp); return 0; }
    }
    int left = 0;
    for( zip *out = zip_open(tmp, old && !drop ? "a+b" : "wb"); out; zip_close(out), out = 0 ) {
        ok = 1;
        if( old && drop ) for( zip *in = zip_open(SAVES_ZIP, "rb"); in; zip_close(in), in = 0 )
        for( unsigned i = 0; ok && i < zip_count(in); ++i ) if( strcmp(zip_name(in,i), drop) ) {
            long long when = strtoll(zip_comment(in,i) ? zip_comment(in,i) : "0", 0, 10); time_t t = when > 0 ? when : 1; struct tm *tm = localtime(&t);
            void *bin = zip_extract(in, i);
            ok = bin && tm && zip_append_mem_timeinfo(out, zip_name(in,i), zip_comment(in,i), bin, zip_size(in,i), 6, tm), ++left;
            free(bin);
        }
        if( ok && add ) { time_t t = time(0); ok = zip_append_mem_timeinfo(out, add, comment, data, len, 6, localtime(&t)), ++left; }
    }
    if( !ok ) { unlink(tmp); return 0; }
    unlink(SAVES_ZIP);
    if( drop && !left ) unlink(tmp); else ok = !rename(tmp, SAVES_ZIP);
    save_files_read();
    return ok;
}

static const char *save_dir() { // "F/Firelord[1761]/"
    char title[96]; int n = 0;
    for( const char *p = ZXDB.ids[0] || (ZX_MEDIA && ZX_MEDIA[0]) ? menu_media_title() : "BASIC"; *p && n < (int)sizeof(title) - 4; ++p ) if( !strchr("<>:\"/\\|?*[]", *p) ) title[n++] = *p;
    while( n && (title[n-1] == ' ' || title[n-1] == '.') ) --n; title[n] = 0;
    return va("%c/%s%s/", isalpha((byte)title[0]) ? toupper(title[0]) : '#', title, ZXDB.ids[0] ? va("[%s]", ZXDB.ids[0]) : "");
}
static int save_file_find(const char *key, int nth) { // nth newest one, or -1
    for( int i = 0; i < num_save_files; ++i ) if( strstr(save_files[i].name, key) ) if( !nth-- ) return i;
    return -1;
}
static void save_free(int i) { free(saves[i].media), free(saves[i].file); memset(&saves[i], 0, sizeof(saves[0])), quicksaves[i].ZX = 0; }
static void saves_list(const char *key) {
    snprintf(saves_key, sizeof(saves_key), "%s", key);
    for( int i = 0; i < SAVES; ++i ) save_free(i);
    num_saves = 0, save_restart();
    for( int at; num_saves < SAVES && (at = save_file_find(saves_key, num_saves)) >= 0; ++num_saves ) {
        struct save *s = &saves[num_saves]; int media = 0;
        sscanf(save_files[at].comment, "%lld|%d|%d|%n", &s->when, &s->seek, &s->flipped, &media);
        s->media = strdup(save_files[at].comment + media), s->file = strdup(save_files[at].name), s->serial = -1;
    }
}
static int saves_every() { return saves_all || !(ZXDB.ids[0] || (ZX_MEDIA && ZX_MEDIA[0])); } // all games: also when there is none
static void saves_sync() { // makes sure that they are the ones of current game
    int first = num_save_files < 0; if( first ) save_files_read();
    const char *key = saves_every() ? "" : ZXDB.ids[0] ? va("[%s]/", ZXDB.ids[0]) : save_dir();
    if( first || strcmp(key, saves_key) ) saves_list(key);
}
static int saves_of(const char *id) { if( num_save_files < 0 ) save_files_read(); return save_file_find(va("[%s]/", id), 0) >= 0; }

static void save_shrink(Tigr *to, const rgba *src, int stride) { // 256x192 pixels to any smaller size. lanczos
    enum { TAPS = 24 };
    static float mid[192][256][3];
    static struct axis { int size, from[256]; float w[256][TAPS]; } axes[2];
    for( int k = 0; k < 2; ++k ) {
        int in = k ? 192 : 256, out = k ? to->h : to->w; struct axis *a = &axes[k];
        if( a->size == out ) continue; a->size = out;
        float scale = in / (float)out, reach = 2 * scale;
        for( int i = 0; i < out; ++i ) {
            float center = (i + 0.5f) * scale - 0.5f, sum = 0; a->from[i] = (int)ceilf(center - reach);
            for( int t = 0; t < TAPS; ++t ) {
                float d = fabsf(a->from[i] + t - center) / scale, pi = 3.14159265f;
                a->w[i][t] = d < 1e-4f ? 1 : d >= 2 ? 0 : 2 * sinf(pi * d) * sinf(pi * d / 2) / (pi * pi * d * d);
                sum += a->w[i][t];
            }
            for( int t = 0; t < TAPS; ++t ) a->w[i][t] /= sum;
        }
    }
    for( int y = 0; y < 192; ++y ) for( int x = 0; x < to->w; ++x ) {
        float c[3] = {0};
        for( int t = 0; t < TAPS; ++t ) {
            float w = axes[0].w[x][t]; if( !w ) continue;
            int at = axes[0].from[x] + t; at = at < 0 ? 0 : at > 255 ? 255 : at;
            TPixel p; p.rgba = src[at + y * stride]; c[0] += p.r * w, c[1] += p.g * w, c[2] += p.b * w;
        }
        for( int n = 0; n < 3; ++n ) mid[y][x][n] = c[n];
    }
    for( int y = 0; y < to->h; ++y ) for( int x = 0; x < to->w; ++x ) {
        float c[3] = {0};
        for( int t = 0; t < TAPS; ++t ) {
            float w = axes[1].w[y][t]; if( !w ) continue;
            int at = axes[1].from[y] + t; at = at < 0 ? 0 : at > 191 ? 191 : at;
            for( int n = 0; n < 3; ++n ) c[n] += mid[at][x][n] * w;
        }
        to->pix[x + y * to->w] = tigrRGB((int)(CLAMP(c[0], 0, 255) + 0.5f), (int)(CLAMP(c[1], 0, 255) + 0.5f), (int)(CLAMP(c[2], 0, 255) + 0.5f));
    }
}
static Tigr *save_pic(int i, int w, int h) { // returns NULL if there is no picture of that size yet
    if( lives[i].pic && (lives[i].pic->w != w || lives[i].pic->h != h) ) tigrFree(lives[i].pic), lives[i].pic = 0, lives[i].frames = 0;
    return lives[i].frames ? lives[i].pic : NULL;
}
// other machines run in place of ours. nobody hears them
static struct { struct zx_host host; struct zx_input input; rgba *fb; int audio, klmode, klmode_needed; byte rom[0x4000 * 4]; } save_ours;
static void save_swap_in() {
    static const struct zx_host silent = { "v0.00", zx_host_alert_, zx_host_prompt_, zx_host_play_, zx_host_audio_, zx_host_nop_, zx_host_capture_, zx_host_nop_, zx_host_cheats_ };
    static rgba *screen; if( !screen ) screen = calloc(_256 * _192, 4);
    quicksave(SAVE_SELF); memcpy(save_ours.rom, rom, sizeof(save_ours.rom));
    save_ours.host = zx_host, save_ours.input = zx_input, save_ours.fb = zx_fb, save_ours.audio = do_audio, save_ours.klmode = ZX_KLMODE, save_ours.klmode_needed = ZX_KLMODE_PATCH_NEEDED;
    zx_host = silent, zx_host.version = save_ours.host.version, zx_fb = screen, do_audio = 0; memset(&zx_input, 0, sizeof(zx_input));
}
static void save_swap_out() {
    zx_host = save_ours.host, zx_input = save_ours.input, zx_fb = save_ours.fb, do_audio = save_ours.audio, ZX_KLMODE = save_ours.klmode, ZX_KLMODE_PATCH_NEEDED = save_ours.klmode_needed;
    quickload(SAVE_SELF); memcpy(rom, save_ours.rom, sizeof(save_ours.rom));
}
static int save_fetch(int i) { // from file to memory
    if( quicksaves[i].ZX ) return 1;
    if( i >= num_saves || !saves[i].file ) return 0;
    int ok = 0;
    for( zip *z = zip_open(SAVES_ZIP, "rb"); z; zip_close(z), z = 0 ) {
        int at = zip_find(z, saves[i].file); FILE *fp = at >= 0 ? fopen(SAVES_TMP, "wb") : NULL;
        if( fp ) ok = zip_extract_file(z, at, fp), fclose(fp);
    }
    FILE *fp = ok ? fopen(SAVES_TMP, "rb") : NULL; ok = 0;
    if( fp ) {
        save_swap_in();
        ok = !!import_state(fp, KEEP_MEDIA);
        if( ok ) import_disciple(fp), quicksave(i);
        save_swap_out();
        fclose(fp);
    }
    unlink(SAVES_TMP);
    if( !ok ) quicksaves[i].ZX = 0;
    return ok;
}
static void save_live(int i, int w, int h) { // runs a frame of that machine, and takes a picture
    save_pic(i, w, h);
    save_swap_in();
    if( !lives[i].frames || lives[i].frames >= SAVE_LOOP ) memcpy(&quicksaves[SAVE_LIVE + i], &quicksaves[i], sizeof(quicksaves[0])), lives[i].frames = 0;
    quickload(SAVE_LIVE + i);
    memcpy(ZXPalette, quicksaves[SAVE_SELF].ZXPalette, sizeof(rgba) * 16); // colors that user is seeing now
    ZXKeyboardClear(); ZXJoysticksClear(); nextkey = 0;
    mic_on = 0, voc_len = voc_pos = 0, autoplay = autostop = 0, TAP_sof = TAP_pof = TAP_eof = NULL; // media may be another one, or gone
    fdc_reset(); memset(fdd, 0, sizeof(fdd)); Reset1793(&wd, fdd, WD1793_KEEP);
    frame(1, 1);
    if( !lives[i].pic ) lives[i].pic = tigrBitmap(w, h);
    save_shrink(lives[i].pic, zx_fb + _32 + _24 * _256, _256), ++lives[i].frames;
    quicksave(SAVE_LIVE + i);
    save_swap_out();
}

static void save_game() {
    saves_sync();
    save_free(SAVES-1);
    memmove(&quicksaves[1], &quicksaves[0], sizeof(quicksaves[0]) * (SAVES-1));
    memmove(&saves[1], &saves[0], sizeof(saves[0]) * (SAVES-1));
    memset(&saves[0], 0, sizeof(saves[0]));
    if( num_saves < SAVES ) ++num_saves;
    quicksave(0), save_restart();

    struct save *s = &saves[0];
    s->when = time(0), s->seek = voc_pos, s->flipped = driveA.flipped, s->serial = media_serial, s->media = strdup(ZX_MEDIA ? ZX_MEDIA : "");
    char *at = strrchr(s->media, '@'); if( at && !strpbrk(at, "/\\.") ) *at = 0; // position of tape

    // next number
    char dir[256]; snprintf(dir, sizeof(dir), "%s", save_dir());
    byte used[100] = {0}; int last = -1; for( int i = 0; i < num_save_files; ++i ) if( !strncmp(save_files[i].name, dir, strlen(dir)) ) { int n = atoi(save_files[i].name + strlen(dir)); if( n >= 0 && n < 100 ) used[n] = 1, last = max(last, n); }
    int num = last + 1; if( num > 99 ) for( num = 0; num < 100 && used[num]; ++num ) {}

    int ok = 0; sys_mkdir(".Spectral", 0777);
    FILE *fp = num < 100 ? fopen(SAVES_TMP, "wb") : NULL;
    if( fp ) {
        ok = export_state(fp) && export_disciple(fp); ok &= !fclose(fp);
        int len; char *data = ok ? readfile(SAVES_TMP, &len) : NULL;
        char name[300]; snprintf(name, sizeof(name), "%s%02d.sav", dir, num);
        ok = data && save_files_write(name, data, len, va("%lld|%d|%d|%s", s->when, s->seek, s->flipped, s->media), NULL);
        if( ok ) s->file = strdup(name);
        free(data);
        unlink(SAVES_TMP);
    }
    play('cam', 1);
    menu_tell(ok ? "Saved." : num > 99 ? "There are 100 already. This one is lost when you quit." : "Cannot write it. It is lost when you quit.");
}
static void save_load(int i) {
    if( lobby_playing_together() && !lobby.host_role ) { menu_tell(va("Only %s can load.", lobby.friend_name)); return; }
    if( i >= num_saves ) { menu_tell("Nothing was saved yet."); return; }
    if( !save_fetch(i) ) { menu_tell("Cannot read it."); return; }

    int missing = 0;
    if( saves[i].serial == media_serial ) quickload(i);
    else { // tape or disk have been changed since then
        char now[1024]; snprintf(now, sizeof(now), "%s", ZX_MEDIA ? ZX_MEDIA : ""); char *at = strrchr(now, '@'); if( at && !strpbrk(at, "/\\.") ) *at = 0;
        if( strcmp(now, saves[i].media) ) {
            if( !saves[i].media[0] ) eject(1), titlebar("");
            else if( load(saves[i].media, quicksaves[i].ZX | quicksaves[i].ZX_PENTAGON) ) {
                if( ZX_MEDIA ) free(ZX_MEDIA); ZX_MEDIA = strdup(saves[i].media);
                titlebar(ZXDB.ids[0] ? ZXDB.ids[2] : ZX_MEDIA);
            }
            else missing = 1, eject(1), titlebar("");
        }
        quicksave_media(&quicksaves[i], quicksave(SAVE_SELF));
        quickload(i);
        tape_seeki(saves[i].seek), driveA.flipped = saves[i].flipped;
        quicksave_media(&quicksaves[i], quicksave(SAVE_SELF)), saves[i].serial = media_serial;
    }
    RZX_reset(); // media could be a replay. play from here
    menu_close(), menu_tell(missing ? "Loaded, but its tape or disk is missing." : "Loaded.");
}
static void saves_continue(const char *id) { saves_all = 0, saves_list(va("[%s]/", id)), save_load(0); } // newest one of a game
static void save_remove(int i) {
    if( saves[i].file && !save_files_write(NULL, NULL, 0, NULL, saves[i].file) ) { menu_tell("Cannot remove it."); return; }
    saves_list(va("%s", saves_key));
    menu_tell("Removed.");
}
static const char *save_when(long long when) {
    time_t t = when, now = time(0); int s = (int)difftime(now, t);
    if( s < 60 ) return "Just now";
    if( s < 3600 ) return va("%d min ago", s / 60);
    struct tm *tm = localtime(&t); if( !tm ) return "";
    return s < 12 * 3600 ? va("%d:%02d", tm->tm_hour, tm->tm_min) : va("%02d/%02d %02d:%02d", tm->tm_mday, tm->tm_mon + 1, tm->tm_hour, tm->tm_min);
}
static const char *save_title(int i) { // "F/Firelord[1761]/00.sav" > "Firelord"
    const char *s = saves[i].file && saves[i].file[0] ? saves[i].file + 2 : "";
    return va("%.*s", (int)strcspn(s, "[/"), s);
}
static const char *menu_fn_for(unsigned cmd); // see: app/menu_pages.h

static void menu_page_saves() {
    int big = _320 >= 580 && _240 >= 350, W = big ? 128 : 80, H = big ? 96 : 60, CELL_W = W + 6, CELL_H = H + 16;
    int cols = (_320 - 16) / CELL_W; if( cols > 6 ) cols = 6;
    menu_full("Save and load");
    saves_sync();
    int cells = 1 + num_saves, x0 = (_320 - cols * CELL_W) / 2, y0 = MENU_TOP + 2, *s = &menu.sel[PG_SAVES], *top = &menu.scroll[PG_SAVES], old = *s;
    int bottom = menu_height() - 21, rows = (bottom - y0) / CELL_H, total = (cells + cols - 1) / cols, slots = (total > rows ? total : rows) * cols;

    // arrows: a grid of pictures, and a few options below
    if( *s < cells ) {
        if( menu.left ) --*s; if( menu.right ) ++*s;
        if( menu.up ) *s -= *s >= cols ? cols : 0;
        if( menu.down ) *s = *s / cols + 1 < total ? min(*s + cols, cells - 1) : cells;
        if( menu.right && *s == cells ) --*s;
    }
    else if( menu.up ) *s = cells - 1;
    else *s = CLAMP(*s + menu.right - menu.left, cells, cells + 5);
    *s = CLAMP(*s, 0, cells + 5);
    if( *s != old && *s < cells ) { if( *top > *s / cols ) *top = *s / cols; if( *top < *s / cols - rows + 1 ) *top = *s / cols - rows + 1; }
    if( menu.wheel ) *top += menu.wheel > 0 ? -1 : 1;
    *top = CLAMP(*top, 0, total > rows ? total - rows : 0);

    // keep them running, as long as there is time. ours is stopped, unless there is somebody else playing
    static int turn; uint64_t from = time_ns();
    int alive = !lobby_playing_together() && rzx.mode == RZX_IDLE && !num_options, first = *top * cols, shown = min(cells - first, rows * cols);
    for( int k = 0; alive && k < shown && time_ns() - from < 9000000; ++k ) { int c = first + turn++ % shown; if( c > 0 ) { int first = !quicksaves[c-1].ZX; if( save_fetch(c - 1) ) save_live(c - 1, W, H); if( first ) break; } }
    turn %= 1 << 20;

    for( int c = first; c < slots && c < first + rows * cols; ++c ) {
        int x = x0 + c % cols * CELL_W, y = y0 + (c / cols - *top) * CELL_H, on = menu_selected(c) && c < cells;
        int hover = menu_inside(x, y, CELL_W, CELL_H) && !num_options && c < cells, chosen = on && menu.enter;
        if( hover ) { mouse_cursor(2); if( menu.moved || menu.click ) *s = c; if( menu.click ) chosen = 1, menu.click = 0; }
        if( on ) tigrFill(ui, x + 1, y, W + 4, CELL_H - 2, ui_ff);
        if( c >= cells ) { ui_rect(ui, x + 3, y + 2, x + 2 + W, y + 1 + H); tigrFill(ui, x + 4, y + 3, W - 2, H - 2, ui_00); menu_print(x + 3 + (W - 35) / 2, y + H / 2 - 2, menu_gray(), "Empty"); continue; }
        Tigr *pic;
        if( c == 0 ) {
            static Tigr *now; static rgba screen[256*192];
            if( now && now->w != W ) tigrFree(now), now = 0; if( !now ) now = tigrBitmap(W, H);
            thumbnail_inplace(VRAM, 6912, 1, ZXFlashFlag, screen, ZXPalette), save_shrink(now, screen, 256), pic = now;
        }
        else pic = save_pic(c-1, W, H);
        if( pic ) tigrBlit(ui, pic, x + 3, y + 2, 0,0, W,H); else tigrFill(ui, x + 3, y + 2, W, H, menu_mix(16));
        menu_print(x + 3, y + H + 5, on ? menu_black() : c ? menu_gray() : menu_white(), menu_fit(!c ? IC_DOWN "Save now" : saves_every() ? save_title(c-1) : save_when(saves[c-1].when), W));
        if( on ) menu_line(c ? saves_every() ? va("%s, %s|ENTER Load  DEL Remove", menu_fit(save_title(c-1), 110), save_when(saves[c-1].when)) : "Go back to this moment.|ENTER Load  DEL Remove" : "Keep this moment.|ENTER Save");
        if( chosen ) { menu.enter = 0; if( c ) save_load(c-1); else save_game(), *s = 0; return; }
        if( on && c && menu.del ) {
            static uint64_t asked; static long long which;
            if( which == saves[c-1].when && time_ns() - asked < 4000000000ull ) { which = 0, save_remove(c-1); return; }
            which = saves[c-1].when, asked = time_ns(), menu_tell("DEL again to remove it for good.");
        }
    }
    if( total > rows ) { int bar = rows * CELL_H, len = bar * rows / total; tigrFill(ui, _320 - 5, y0 + (bar - len) * *top / (total - rows), 2, len, ui_ff); }

    static const int bws[] = { 37, 59, 45, 70, 49, 36 }; // as their words need in the narrowest window. any room left is shared
    int y = bottom, bx[7] = { MENU_X }, more = (_320 - 20 - 296) / 6, keys = more >= 24;
    for( int k = 0; k < 6; ++k ) bx[k+1] = bx[k] + bws[k] + more;
    #define SAVES_BUTTON(k, text, value) menu_button(cells + k, bx[k], y, bx[k+1] - bx[k] - 2, 17, text, value)
    tigrFill(ui, MENU_X, y, _320 - 20, 1, ui_ff); y += 3;
    if( SAVES_BUTTON(0, va("%sAll%s", saves_every() ? IC_OK : "", more >= 42 ? " games" : ""), NULL) ) { saves_all ^= 1, saves_sync(), *s = num_saves + 1; return; }
    if( SAVES_BUTTON(1, "Picture", keys ? menu_fn_for('PIC') : NULL) ) cmdkey = 'PIC', menu_tell("Picture taken.");
    if( SAVES_BUTTON(2, record_enabled() ? "Stop" : "Video", keys ? menu_fn_for('REC') : NULL) ) cmdkey = 'REC', cmdarg = 0;
    if( SAVES_BUTTON(3, "Crisp", ZX_SHOTS & 1 ? "No" : "Yes") ) ZX_SHOTS ^= 1;
    if( SAVES_BUTTON(4, "UI", ZX_SHOTS & 2 ? "Yes" : "No") ) ZX_SHOTS ^= 2;
    if( SAVES_BUTTON(5, ".szx", keys ? menu_fn_for('SZX') : NULL) ) cmdkey = 'SZX';
    #undef SAVES_BUTTON
    if( *s == cells + 0 ) menu_line("Saves of any game, or just of this one.|ENTER Change");
    if( *s == cells + 1 ) menu_line("Takes a picture, .png|ENTER Take it");
    if( *s == cells + 2 ) menu_line("Records a video, .mp4|ENTER Change");
    if( *s == cells + 3 ) menu_line("Clean pixels in pictures and videos.|ENTER Change");
    if( *s == cells + 4 ) menu_line("Menus in pictures and videos.|ENTER Change");
    if( *s == cells + 5 ) menu_line("For other emulators. No media in it.|ENTER Save");
}
