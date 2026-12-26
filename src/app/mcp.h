// Spectral --mcp: a headless spectrum for AI assistants. no window, no sound, no .ini, no saved session.
//
// - model context protocol, over stdio: a json-rpc message per line. see: https://modelcontextprotocol.io
// - time stands still between calls. machine runs only when a tool asks for it, and as fast as possible.
// - stdout is only for the protocol. anything that is printed elsewhere goes to nowhere. see: mcp_begin()
// - `make mcpb` packs it as Spectral.mcpb, an extension for Claude desktop. see: res/mcp/manifest.json
// - to add a tool: a line in mcp_tools[], and a function

#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

static FILE *mcp_in, *mcp_out;

// ----------------------------------------------------------------------------
// text that grows

static struct { char *s; int len, cap; } mcp_text;

static void mcp_put(const char *s, int n) {
    if( mcp_text.len + n + 1 > mcp_text.cap ) mcp_text.s = realloc(mcp_text.s, mcp_text.cap = (mcp_text.len + n) * 2 + 256);
    memcpy(mcp_text.s + mcp_text.len, s, n), mcp_text.s[mcp_text.len += n] = 0;
}
static void mcp_say(const char *fmt, ...) { // result of current tool, as text
    char line[2048]; va_list ap; va_start(ap, fmt); int n = vsnprintf(line, sizeof(line), fmt, ap); va_end(ap);
    mcp_put(line, n < 0 ? 0 : n < (int)sizeof(line) ? n : (int)sizeof(line) - 1);
}
static void mcp_quoted(const char *s) { // to json string. what is not valid utf-8 is replaced
    fputc('"', mcp_out);
    for( const byte *c = (const byte*)(s ? s : ""); *c; ) {
        int n = *c < 0x80 ? 1 : *c >= 0xC2 && *c < 0xE0 ? 2 : (*c & 0xF0) == 0xE0 ? 3 : *c >= 0xF0 && *c < 0xF5 ? 4 : 0, ok = n > 0;
        for( int i = 1; i < n; ++i ) if( (c[i] & 0xC0) != 0x80 ) { ok = 0; break; }
        /**/ if( !ok ) fputc('?', mcp_out), ++c;
        else if( n > 1 ) fwrite(c, 1, n, mcp_out), c += n;
        else if( *c == '"' || *c == '\\' ) fprintf(mcp_out, "\\%c", *c++);
        else if( *c == '\n' ) fputs("\\n", mcp_out), ++c;
        else if( *c < 32 ) fprintf(mcp_out, "\\u%04x", *c++);
        else fputc(*c++, mcp_out);
    }
    fputc('"', mcp_out);
}
static void mcp_base64(const byte *data, int len) {
    static const char abc[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    for( int i = 0; i < len; i += 3 ) {
        unsigned v = data[i] << 16 | (i+1 < len ? data[i+1] : 0) << 8 | (i+2 < len ? data[i+2] : 0);
        char out[4] = { abc[v >> 18], abc[v >> 12 & 63], i+1 < len ? abc[v >> 6 & 63] : '=', i+2 < len ? abc[v & 63] : '=' };
        fwrite(out, 1, 4, mcp_out);
    }
}

// ----------------------------------------------------------------------------
// json reader. values are pointers into the message, NULL if they are not there

static const char *json_blank(const char *s) { while( *s && strchr(" \t\r\n", *s) ) ++s; return s; }
static const char *json_skip(const char *s) { // to the end of this value
    s = json_blank(s);
    if( *s == '"' ) { for( ++s; *s && *s != '"'; ++s ) if( *s == '\\' && s[1] ) ++s; return *s ? s + 1 : s; }
    if( *s == '{' || *s == '[' ) {
        for( int depth = 0; *s; ) {
            if( *s == '"' ) { s = json_skip(s); continue; }
            if( *s == '{' || *s == '[' ) ++depth;
            if( *s == '}' || *s == ']' ) if( !--depth ) return s + 1;
            ++s;
        }
        return s;
    }
    while( *s && !strchr(",]} \t\r\n", *s) ) ++s;
    return s;
}
static const char *json_get(const char *obj, const char *key) {
    if( !obj || *(obj = json_blank(obj)) != '{' ) return NULL;
    int len = strlen(key);
    for( ++obj; *(obj = json_blank(obj)) == '"'; ) {
        const char *name = obj + 1, *end = json_skip(obj), *value = json_blank(end);
        if( *value != ':' ) return NULL;
        value = json_blank(value + 1);
        if( end - 1 - name == len && !memcmp(name, key, len) ) return *value && memcmp(value, "null", 4) ? value : NULL;
        obj = json_blank(json_skip(value)); if( *obj != ',' ) return NULL; ++obj;
    }
    return NULL;
}
static const char *json_item(const char *list, int i) {
    if( !list || *(list = json_blank(list)) != '[' ) return NULL;
    for( list = json_blank(list + 1); *list && *list != ']'; list = json_blank(list + 1) ) {
        if( !i-- ) return list;
        list = json_blank(json_skip(list)); if( *list != ',' ) return NULL;
    }
    return NULL;
}
static unsigned json_hex4(const char *s) { unsigned v = 0; for( int i = 0; i < 4; ++i ) { if( !isxdigit((byte)s[i]) ) return 0xFFFD; v = v * 16 + (isdigit((byte)s[i]) ? s[i] - '0' : (s[i] | 32) - 'a' + 10); } return v; }
static char *json_text(const char *s) { // must free(). NULL if it is not a string
    if( !s || *s != '"' ) return NULL;
    const char *end = json_skip(s); char *text = malloc(end - s + 1), *o = text;
    for( ++s; s < end - 1; ++s ) {
        if( *s != '\\' ) { *o++ = *s; continue; }
        switch( *++s ) {
            default: *o++ = *s;
            break; case 'n': *o++ = '\n';
            break; case 't': *o++ = '\t';
            break; case 'r': *o++ = '\r';
            break; case 'b': case 'f': *o++ = ' ';
            break; case 'u': {
                if( end - 1 - s < 5 ) { s = end; break; }
                unsigned c = json_hex4(s + 1); s += 4;
                if( c >= 0xD800 && c < 0xDC00 && end - 1 - s > 6 && s[1] == '\\' && s[2] == 'u' ) { unsigned d = json_hex4(s + 3); if( d >= 0xDC00 && d < 0xE000 ) c = 0x10000 + ((c - 0xD800) << 10) + d - 0xDC00, s += 6; }
                if( !c || (c >= 0xD800 && c < 0xE000) ) c = '?';
                if( c < 0x80 ) *o++ = c;
                else if( c < 0x800 ) *o++ = 0xC0 | c >> 6, *o++ = 0x80 | (c & 63);
                else if( c < 0x10000 ) *o++ = 0xE0 | c >> 12, *o++ = 0x80 | (c >> 6 & 63), *o++ = 0x80 | (c & 63);
                else *o++ = 0xF0 | c >> 18, *o++ = 0x80 | (c >> 12 & 63), *o++ = 0x80 | (c >> 6 & 63), *o++ = 0x80 | (c & 63);
            }
        }
    }
    *o = 0;
    return text;
}
static int json_int(const char *obj, const char *key, int none) { // numbers, and also "0x8000", "$8000" and "8000h"
    const char *s = json_get(obj, key); if( !s ) return none;
    if( *s == 't' ) return 1; if( *s == 'f' ) return 0;
    if( *s != '"' ) return (int)strtod(s, NULL);
    char text[32] = {0}; for( int i = 0; i < 31 && s[i+1] && s[i+1] != '"'; ++i ) text[i] = s[i+1];
    int len = strlen(text); if( !len ) return none;
    if( text[0] == '$' || text[0] == '#' ) return strtol(text + 1, NULL, 16);
    if( (text[len-1] | 32) == 'h' ) return strtol(text, NULL, 16);
    return strtol(text, NULL, text[0] == '0' && (text[1] | 32) == 'x' ? 16 : 10);
}

// ----------------------------------------------------------------------------
// machine

enum { MCP_FRAMES = 30000 }; // most frames in a single call: 10 minutes for the machine, a few seconds for us
static int mcp_held[8], mcp_num_held, mcp_pad; // keys that are pressed now. pad: up 1, down 2, left 4, right 8, fire 16

static int mcp_frame(int until) { // runs a frame. until: stop there if PC gets to that address, or -1. returns 1 if so
    ZXKeyboardClear(); ZXJoysticksClear();
    for( int i = 0; i < mcp_num_held; ++i ) ZXKey(mcp_held[i]);
    if( mcp_pad ) ZXJoysticks(0, !!(mcp_pad & 1), !!(mcp_pad & 2), !!(mcp_pad & 4), !!(mcp_pad & 8), !!(mcp_pad & 16));
    if( nextkey > 0 ) ZXKey((nextkey & 255) - 1), nextkey >>= 8; // sent by patched roms

    static unsigned flash; if( !(++flash & 15) ) ZXFlashFlag ^= 1;
    rom_patch_klmode(PC(cpu));

    if( until < 0 ) { frame(1, 1); return 0; }

    // same as frame(), but looking at PC. see: zx/zx_ula.h
    frame_new();
    turbo_ticks = 0, beam.pix = zx_fb;
    if( beam.left <= 0 ) zx_int |= beam_next(&beam);
    int found = 0;
    for( unsigned now = beam.frames; !found && now == beam.frames && !(beam.left == 0 && beam_is_last(&beam)); ) {
        zx_cpu_step();
        found = PC(cpu) == until && !zx_cpu_busy();
    }
    for( int i = 0; !found && i < 64 && zx_cpu_busy(); ++i ) zx_cpu_step();
    audio_sync();
    return found;
}
static int mcp_loading() { return tape_busy() || disk_busy(); }
static int mcp_tape_left() { // some loaders decrypt for a while before next block, with the tape stopped. wizball takes 16 seconds
    const struct tape_entry *t; return tape_inserted() && tape_current() + 1 < tape_entries(&t);
}
static int mcp_run_loading() { // until tape or disk are not used anymore. returns number of frames
    int n = 0, idle = 0, seen = 0;
    while( n < MCP_FRAMES && idle < (!seen ? 400 : mcp_tape_left() ? 1000 : 50) ) mcp_frame(-1), ++n, mcp_loading() ? (idle = 0, seen = 1) : ++idle;
    return n;
}
static const char *mcp_model() {
    static const int ids[] = { 16, 48, 128, 200, 210, 300, 129 }; static const char *names[] = { "16K", "48K", "128K", "+2", "+2A", "+3", "Pentagon 128" };
    for( int i = 0; i < countof(ids); ++i ) if( ids[i] == ((ZX & ~1) | ZX_PENTAGON) ) return names[i];
    return "?";
}
static int mcp_model_id(const char *args) { // 0 if not given, -1 if unknown
    const char *s = json_get(args, "model"); if( !s ) return 0;
    char *text = json_text(s), copy[32]; snprintf(copy, sizeof(copy), "%s", text ? text : va("%d", atoi(s))); free(text);
    return strstri(copy, "pentagon") ? 129 : strstri(copy, "+3") ? 300 : strstri(copy, "+2a") ? 210 : strstri(copy, "+2") ? 200 :
        strstri(copy, "128") ? 128 : strstri(copy, "48") ? 48 : strstri(copy, "16") ? 16 : -1;
}
static void mcp_status() {
    mcp_say("%s. PC=%04X.%s", mcp_model(), PC(cpu), mcp_loading() ? " Still loading." : "");
    if( tape_inserted() ) { const struct tape_entry *t; int n = tape_entries(&t); mcp_say(" Tape: block %d of %d, %s.", tape_current() + 1, n, tape_playing() ? "playing" : "stopped"); }
    mcp_say("\n");
}

// text on the screen. it finds letters from the rom, and from the font in use by basic
static void mcp_screen() {
    const byte *fonts[2] = { rom48 + 0x3D00, NULL }; byte ram[96*8];
    int chars = (READ8(23606) | READ8(23607) << 8) + 256;
    for( int i = 0; i < 96*8; ++i ) ram[i] = READ8((chars + i) & 0xFFFF);
    fonts[1] = ram;
    int unknown = 0, letters = 0;
    for( int row = 0; row < 24; ++row ) {
        char line[32*3+1]; int len = 0, last = 0;
        for( int col = 0; col < 32; ++col ) {
            byte cell[8], paper = 0; for( int y = 0; y < 8; ++y ) cell[y] = VRAM[(row & 0x18) << 8 | y << 8 | (row & 7) << 5 | col];
            int solid = 1; for( int y = 1; y < 8; ++y ) solid &= cell[y] == cell[0];
            int c = solid && (cell[0] == 0 || cell[0] == 255) ? 32 : 0;
            for( int f = 0; !c && f < 2; ++f ) for( int i = 1; !c && i < 96; ++i ) {
                const byte *g = fonts[f] + i * 8; int same = 1, inverse = 1, ink = 0;
                for( int y = 0; y < 8; ++y ) same &= g[y] == cell[y], inverse &= (byte)~g[y] == cell[y], ink |= g[y];
                if( ink && (same || inverse) ) c = 32 + i;
            }
            const char *s = !c ? "\xc2\xb7" : c == 127 ? "\xc2\xa9" : c == 96 ? "\xc2\xa3" : va("%c", c);
            unknown += !c, letters += c > 32;
            memcpy(line + len, s, strlen(s)), len += strlen(s); if( c != 32 ) last = len;
        }
        line[last] = 0;
        mcp_say("%2d|%s\n", row, line);
    }
    mcp_say("%d letters. %d cells have graphics or letters of other fonts (\xc2\xb7): use screenshot to see them.\n", letters, unknown);
}

static const struct { const char *name; int key, pad; } mcp_keys[] = {
    {"ENTER",ZX_ENTER}, {"SPACE",ZX_SPACE}, {"SHIFT",ZX_SHIFT}, {"CAPS",ZX_SHIFT}, {"SYMBOL",ZX_SYMB},
    {"UP",-1,1}, {"DOWN",-1,2}, {"LEFT",-1,4}, {"RIGHT",-1,8}, {"FIRE",-1,16},
};
static int mcp_hold(const char *combo) { // "SHIFT+1", "RIGHT+FIRE". returns 0 if there is an unknown key
    mcp_num_held = mcp_pad = 0;
    while( *combo ) {
        char name[16] = {0}; int n = strcspn(combo, "+"), ok = 0;
        for( int i = 0; i < n && i < 15; ++i ) name[i] = toupper((byte)combo[i]);
        combo += n; if( *combo ) ++combo;
        if( mcp_num_held + 2 > countof(mcp_held) ) return 0;
        if( !strcmp(name, "BREAK") )  { mcp_held[mcp_num_held++] = ZX_SHIFT, mcp_held[mcp_num_held++] = ZX_SPACE; continue; }
        if( !strcmp(name, "DELETE") ) { mcp_held[mcp_num_held++] = ZX_SHIFT, mcp_held[mcp_num_held++] = ZX_0; continue; }
        if( !strcmp(name, "EDIT") )   { mcp_held[mcp_num_held++] = ZX_SHIFT, mcp_held[mcp_num_held++] = ZX_1; continue; }
        for( int i = 0; i < countof(mcp_keys) && !ok; ++i ) if( !strcmp(name, mcp_keys[i].name) ) { ok = 1; if( mcp_keys[i].pad ) mcp_pad |= mcp_keys[i].pad; else mcp_held[mcp_num_held++] = mcp_keys[i].key; }
        if( !ok && n == 1 && isdigit((byte)name[0]) ) mcp_held[mcp_num_held++] = ZX_0 + name[0] - '0', ok = 1;
        if( !ok && n == 1 && isalpha((byte)name[0]) ) mcp_held[mcp_num_held++] = ZX_A + name[0] - 'A', ok = 1;
        if( !ok ) return 0;
    }
    return mcp_num_held || mcp_pad;
}
static void mcp_release() { mcp_num_held = mcp_pad = 0; }

// ----------------------------------------------------------------------------
// tools. they return 0 if there was an error. mcp_say() tells what happened

static int mcp_picture; // a picture is wanted in the answer. 1: x1, 2: x2...
static int mcp_border;
static byte mcp_saved[10];

static void mcp_shot(const char *args, int by_default) {
    if( json_int(args, "screenshot", by_default) ) mcp_picture = CLAMP(json_int(args, "scale", 2), 1, 4), mcp_border = json_int(args, "border", 1);
}
static int mcp_search(const char *args) {
    if( !zxdb_loaded() ) return mcp_say("There is no catalog in this build."), 0;
    char *text = json_text(json_get(args, "text")); if( !text || !text[0] ) { free(text); return mcp_say("What to search?"), 0; }
    int most = CLAMP(json_int(args, "limit", 20), 1, 100);
    ZX_BROWSER = ZX_DEMOS = 1, games_.tab = TAB_ALL, snprintf(games_.search, sizeof(games_.search), "%s", text); free(text);
    games_refresh();
    mcp_say("%d found.%s\n", games_.num, games_.num > most ? va(" These are the first %d.", most) : "");
    for( int i = 0; i < games_.num && i < most; ++i ) {
        const char *e = games_.list[i].entry, *f[9]; int n[9]; for( int k = 0; k < 9; ++k ) f[k] = zx_field(e, k, &n[k]);
        const char *genre = f[ZX_GENRE]; while( n[ZX_GENRE] && isdigit((byte)*genre) ) ++genre, --n[ZX_GENRE];
        const char *model = memchr(f[ZX_MODEL], ',', n[ZX_MODEL]); model = model ? model + 1 : f[ZX_MODEL];
        int file = 0; for( const char *p = strstr(e, "\n/"); p && !file; p = strstr(p + 1, "\n/") ) { const char *t = strchr(p, '|'); if( t ) t = strchr(t + 1, '|'); int kind = t ? atoi(t + 1) : 0; file = (kind == 8 || kind == 10 || kind == 11) && strncmp(p + 1, "/denied/", 8); }
        mcp_say("id %d: %.*s (%.*s) %.*s. %.*s. %.*s%s\n", games_.list[i].id, n[ZX_NAME], f[ZX_NAME], n[ZX_YEAR], f[ZX_YEAR], n[ZX_BRAND], f[ZX_BRAND], n[ZX_GENRE], genre,
            (int)(f[ZX_MODEL] + n[ZX_MODEL] - model), model, file ? "" : ". No file available");
    }
    return 1;
}
static int mcp_open(const char *args) {
    int id = json_int(args, "id", 0), model = mcp_model_id(args); char media[1024] = {0};
    if( model < 0 ) return mcp_say("Unknown model."), 0;
    char *path = json_text(json_get(args, "path"));
    if( path ) snprintf(media, sizeof(media), "%s", path), free(path); else if( id > 0 ) snprintf(media, sizeof(media), "#%d", id); else return mcp_say("Give a path, or an id from search_games."), 0;
    if( media[0] != '#' && !file_is_supported(media, GAMES_AND_ZIPS) ) return mcp_say("Not a file for a spectrum: %s", media), 0;
    if( media[0] != '#' && !is_file(media) ) return mcp_say("File not found: %s", media), 0;

    mcp_release(), load_should_clear = 1;
    if( !load(media, model) ) return mcp_say(media[0] == '#' ? "Cannot get it. Its owners may have denied distribution, or there is no connection." : "Cannot read that file."), 0;
    free(ZX_MEDIA), ZX_MEDIA = strdup(media);
    int frames = json_int(args, "wait", 1) ? mcp_run_loading() : 0;
    mcp_say("%s inserted.%s ", ZXDB.ids[0] && ZXDB.ids[2] ? ZXDB.ids[2] : media, frames ? va(" Ran for %.1f seconds.", frames / 50.) : "");
    mcp_status(), mcp_shot(args, 1);
    return 1;
}
static int mcp_reset(const char *args) {
    int model = mcp_model_id(args); if( model < 0 ) return mcp_say("Unknown model."), 0;
    if( !model ) model = (ZX & ~1) | ZX_PENTAGON;
    mcp_release();
    if( json_int(args, "eject", 1) ) eject(1);
    ZX = model & ~1, ZX_PENTAGON = model & 1;
    boot(model, 0);
    for( int i = 0; i < 150; ++i ) mcp_frame(-1); // until there is something to see
    mcp_status(), mcp_shot(args, 1);
    return 1;
}
static int mcp_run(const char *args) {
    int frames = json_int(args, "frames", 50), until = json_int(args, "until_pc", -1), n = 0, found = 0;
    if( json_int(args, "until_loaded", 0) ) n = mcp_run_loading();
    else {
        if( until >= 0 && !json_get(args, "frames") ) frames = 500;
        frames = CLAMP(frames, 0, MCP_FRAMES);
        while( n < frames && !found ) found = mcp_frame(until), ++n;
    }
    mcp_say("Ran %d frames, %.2f seconds. ", n, n / 50.);
    if( until >= 0 ) mcp_say(found ? "Stopped at %04X. " : "It never got to %04X. ", until & 0xFFFF);
    mcp_status(), mcp_shot(args, until < 0);
    return 1;
}
static int mcp_press(const char *args) {
    const char *keys = json_get(args, "keys"), *key; char *one = json_text(keys);
    int hold = CLAMP(json_int(args, "hold", 5), 1, MCP_FRAMES), gap = CLAMP(json_int(args, "gap", 5), 0, 1000), after = CLAMP(json_int(args, "after", 10), 0, MCP_FRAMES), n = 0, total = 0;
    if( !keys ) return mcp_say("Which keys?"), 0;
    for( int i = 0; (key = one ? i ? NULL : keys : json_item(keys, i)) != NULL; ++i ) { // check them all first
        char *text = json_text(key); int ok = text && mcp_hold(text); mcp_release();
        if( !ok ) { mcp_say("Unknown key: %s. Nothing was pressed.", text ? text : "?"), free(text), free(one); return 0; }
        free(text), ++n;
    }
    if( (hold + gap) * (double)n > MCP_FRAMES ) { free(one); return mcp_say("Too long. Use many calls."), 0; }
    for( int i = 0; i < n; ++i ) {
        char *text = json_text(one ? keys : json_item(keys, i));
        mcp_hold(text); for( int f = 0; f < hold; ++f ) mcp_frame(-1), ++total;
        mcp_release();  for( int f = 0; f < gap; ++f ) mcp_frame(-1), ++total;
        free(text);
    }
    free(one);
    for( int f = 0; f < after; ++f ) mcp_frame(-1), ++total;
    mcp_say("Pressed %d. Ran %d frames. ", n, total), mcp_status(), mcp_shot(args, 1);
    return 1;
}
static int mcp_type(const char *args) {
    static const char shifted[] = "!1@2#3$4%5&6'7(8)9_0<R>T;O\"P-J+K=L:Z?C/V*B,N.M^H";
    char *text = json_text(json_get(args, "text")); int n = 0; if( !text ) return mcp_say("What to type?"), 0;
    if( strlen(text) > 2000 ) { free(text); return mcp_say("Too long. Up to 2000 letters."), 0; }
    if( !(rom_patches & ALT_PATCH) ) { // 48 BASIC: P has to be P, not PRINT. it needs another rom, so games do not get it unless something is typed
        ZX_KLMODE = ZX_KLMODE_PATCH_NEEDED = 1;
        for( int f = 0; f < 5 && ZX_KLMODE_PATCH_NEEDED; ++f ) mcp_frame(-1);
        if( !ZX_KLMODE_PATCH_NEEDED ) for( int f = 0; f < 10; ++f ) mcp_frame(-1);
        ZX_KLMODE = ZX_KLMODE_PATCH_NEEDED = 0;
    }
    for( char *c = text; *c; ++c ) {
        if( *c == '\r' ) continue;
        const char *s = NULL; for( const char *p = shifted; *p; p += 2 ) if( *p == *c ) s = p + 1;
        if( !(s || isalnum((byte)*c) || *c == ' ' || *c == '\n') ) { mcp_say("Cannot type '%c'. ", (byte)*c < 127 ? *c : '?'); continue; }
        mcp_hold(s ? va("SYMBOL+%c", *s) : *c == ' ' ? "SPACE" : *c == '\n' ? "ENTER" : isupper((byte)*c) ? va("SHIFT+%c", *c) : va("%c", *c));
        for( int f = 0; f < 4; ++f ) mcp_frame(-1);
        mcp_release();
        for( int f = 0; f < (*c == '\n' ? 25 : 4); ++f ) mcp_frame(-1);
        ++n;
    }
    free(text);
    mcp_say("Typed %d. ", n), mcp_status(), mcp_shot(args, 1);
    return 1;
}
static int mcp_screenshot(const char *args) { mcp_status(), mcp_shot(args, 1), mcp_picture = CLAMP(json_int(args, "scale", 2), 1, 4); return 1; }
static int mcp_read_screen(const char *args) { mcp_screen(); return 1; }
static int mcp_state(const char *args) {
    unsigned f = AF(cpu) & 255; char flags[9] = "SZ5H3VNC"; for( int i = 0; i < 8; ++i ) if( !(f & 128 >> i) ) flags[i] = '-';
    mcp_status();
    mcp_say("AF=%04X BC=%04X DE=%04X HL=%04X IX=%04X IY=%04X SP=%04X PC=%04X\n", AF(cpu), BC(cpu), DE(cpu), HL(cpu), IX(cpu), IY(cpu), SP(cpu), PC(cpu));
    mcp_say("AF'=%04X BC'=%04X DE'=%04X HL'=%04X I=%02X R=%02X IM%d %s flags %s\n", AF2(cpu), BC2(cpu), DE2(cpu), HL2(cpu), I(cpu), R(cpu), IM(cpu), IFF1(cpu) ? "EI" : "DI", flags);
    mcp_say("Border %d. Port 7FFD=%02X, 1FFD=%02X. Stack:", ZXBorderColor, page128, page2a);
    for( int i = 0; i < 8; ++i ) mcp_say(" %04X", READ8((SP(cpu) + i*2) & 0xFFFF) | READ8((SP(cpu) + i*2 + 1) & 0xFFFF) << 8);
    mcp_say("\nNext:\n%s", dis(PC(cpu), 8));
    return 1;
}
static int mcp_memory(const char *args) {
    int from = json_int(args, "address", -1), len = CLAMP(json_int(args, "length", 256), 1, 16384);
    if( from < 0 || from > 0xFFFF ) return mcp_say("Address goes from 0 to 65535."), 0;
    if( len > 0x10000 - from ) len = 0x10000 - from;
    for( int i = 0; i < len; i += 16 ) {
        char text[17] = {0}; mcp_say("%04X:", from + i);
        for( int k = 0; k < 16 && i + k < len; ++k ) { byte b = READ8(from + i + k); mcp_say(" %02X", b), text[k] = b > 32 && b < 127 ? b : '.'; }
        mcp_say("  %s\n", text);
    }
    return 1;
}
static int mcp_poke(const char *args) {
    int from = json_int(args, "address", -1), n = 0, rom = 0; char *hex = json_text(json_get(args, "bytes"));
    if( from < 0 || from > 0xFFFF || !hex ) { free(hex); return mcp_say("Give an address, and bytes in hexadecimal."), 0; }
    char *o = hex; for( char *c = hex; *c; ++c ) if( !strchr(" ,\n\r\t", *c) ) *o++ = *c; *o = 0;
    int len = strlen(hex); for( int i = 0; i < len; ++i ) if( !isxdigit((byte)hex[i]) || (len & 1) ) { free(hex); return mcp_say("Bytes are pairs of hexadecimal digits: 3E 02 D3 FE. Nothing was written."), 0; }
    if( from + len / 2 > 0x10000 ) { free(hex); return mcp_say("It goes beyond FFFF. Nothing was written."), 0; }
    for( ; n < len / 2; ++n ) { char pair[3] = { hex[n*2], hex[n*2+1], 0 }; int a = from + n; rom += a < 0x4000; WRITE8(a, strtol(pair, NULL, 16)); }
    free(hex);
    mcp_say("%d bytes written at %04X.%s\n", n, from, rom ? " Addresses below 4000 are ROM in most models: those have no effect." : "");
    int run = json_int(args, "run", 0);
    if( run ) { zx_cpu_jump(from), mcp_say("PC is there now. Use run to go on.\n"); }
    return 1;
}
static int mcp_registers(const char *args) {
    int v, n = 0;
    #define SET_(name, reg) if( (v = json_int(args, name, -1)) >= 0 ) reg = v, ++n
    SET_("af", AF(cpu)); SET_("bc", BC(cpu)); SET_("de", DE(cpu)); SET_("hl", HL(cpu)); SET_("ix", IX(cpu)); SET_("iy", IY(cpu)); SET_("sp", SP(cpu));
    SET_("af2", AF2(cpu)); SET_("bc2", BC2(cpu)); SET_("de2", DE2(cpu)); SET_("hl2", HL2(cpu));
    #undef SET_
    if( (v = json_int(args, "pc", -1)) >= 0 ) zx_cpu_jump(v), ++n;
    return n ? mcp_state(args) : (mcp_say("Which ones? af bc de hl ix iy sp pc af2 bc2 de2 hl2"), 0);
}
static int mcp_dis(const char *args) {
    int from = json_int(args, "address", PC(cpu)) & 0xFFFF, lines = CLAMP(json_int(args, "lines", 24), 1, 200);
    for( ; lines-- > 0; ) { char *line = z80dasm(from); mcp_say("%s\n", line + 1); from = (from + line[0] - '0') & 0xFFFF; }
    return 1;
}
static int mcp_step(const char *args) {
    int n = CLAMP(json_int(args, "count", 1), 1, 200);
    beam.pix = zx_fb;
    for( ; n-- > 0; ) {
        char *line = z80dasm(PC(cpu)); mcp_say("%s", line + 1);
        if( beam.left <= 0 ) zx_int |= beam_next(&beam);
        zx_cpu_step(); for( int i = 0; i < 64 && zx_cpu_busy(); ++i ) zx_cpu_step();
        mcp_say("  ; AF=%04X BC=%04X DE=%04X HL=%04X SP=%04X\n", AF(cpu), BC(cpu), DE(cpu), HL(cpu), SP(cpu));
    }
    audio_sync();
    return mcp_say("PC=%04X\n", PC(cpu)), 1;
}
static int mcp_save(const char *args) {
    int slot = json_int(args, "slot", 0); if( slot < 0 || slot > 9 ) return mcp_say("Slots go from 0 to 9."), 0;
    quicksave(slot), mcp_saved[slot] = 1;
    return mcp_say("Saved in slot %d, until this session ends.\n", slot), 1;
}
static int mcp_restore(const char *args) {
    int slot = json_int(args, "slot", 0); if( slot < 0 || slot > 9 || !mcp_saved[slot] ) return mcp_say("There is nothing in that slot."), 0;
    quickload(slot), mcp_release();
    frame(0, 0); // picture of that moment
    mcp_status(), mcp_shot(args, 1);
    return 1;
}

#define P_(name, type, text)  "\"" name "\":{\"type\":\"" type "\",\"description\":\"" text "\"}"
#define ADDRESS_(name, text)  "\"" name "\":{\"type\":[\"integer\",\"string\"],\"description\":\"" text " Decimal, or a string like 0x8000\"}"
#define MODEL_   "\"model\":{\"type\":\"string\",\"enum\":[\"16\",\"48\",\"128\",\"+2\",\"+2A\",\"+3\",\"Pentagon\"],\"description\":\"Spectrum model\"}"
#define SHOT_    P_("screenshot","boolean","Get a picture of the screen too")
static const struct { const char *name, *title; int reads, web; const char *about, *props, *required; int (*call)(const char *args); } mcp_tools[] = {
    {"search_games", "Search games", 1, 0, "Searches the embedded ZXDB catalog of ZX Spectrum software, by title, author, company, year... All words must match. Also genre:puzzle and tag:something, after any other word: tetris genre:puzzle. Gives ids for open_game.",
        P_("text","string","What to search") "," P_("limit","integer","Most results to list. 20 by default"), "\"text\"", mcp_search},
    {"open_game", "Open a game", 0, 1, "Loads a file of this computer (tap tzx pzx csw dsk trd scl mgt img fdi z80 sna szx rom, or a zip with them), or downloads one from the catalog by its id. It picks the model, resets, loads as fast as possible, and waits until it is loaded.",
        P_("path","string","Full path of the file") "," P_("id","integer","Or an id from search_games") "," MODEL_ "," P_("wait","boolean","Wait until it is loaded. True by default") "," SHOT_, "", mcp_open},
    {"reset", "Reset", 0, 0, "Restarts the machine, as another model if given, and waits until it is ready. 128K models start in a menu: press ENTER for the tape loader, or DOWN and ENTER for 128 BASIC.",
        MODEL_ "," P_("eject","boolean","Remove tapes and disks. True by default") "," SHOT_, "", mcp_reset},
    {"run", "Run", 0, 0, "Lets the machine run for some frames, 50 per second. Time stands still between calls. It can stop earlier at an address, as a breakpoint, or once tape or disk are not being used.",
        P_("frames","integer","How many. 50 by default, 30000 at most") "," ADDRESS_("until_pc","Stop before the instruction at this address.") "," P_("until_loaded","boolean","Until nothing is being loaded") "," SHOT_, "", mcp_run},
    {"press_keys", "Press keys", 0, 0, "Presses keys one after another, then runs a bit more. Keys: A..Z 0..9 ENTER SPACE SHIFT SYMBOL BREAK DELETE EDIT. Joystick (Kempston and cursors): UP DOWN LEFT RIGHT FIRE. Join them with + to press them together: RIGHT+FIRE.",
        "\"keys\":{\"type\":\"array\",\"items\":{\"type\":\"string\"},\"description\":\"Keys, in order\"}," P_("hold","integer","Frames that each one is held. 5 by default") "," P_("gap","integer","Frames in between. 5 by default") "," P_("after","integer","Frames to run at the end. 10 by default") "," SHOT_, "\"keys\"", mcp_press},
    {"type_text", "Type text", 0, 0, "Types a text, for BASIC and for games that ask for words. A line feed is ENTER. Keywords can be typed letter by letter in all models: 10 PRINT \\\"HI\\\"",
        P_("text","string","What to type") "," SHOT_, "\"text\"", mcp_type},
    {"screenshot", "Screenshot", 1, 0, "Picture of the screen now.",
        P_("scale","integer","1 to 4. 2 by default") "," P_("border","boolean","With its border. True by default"), "", mcp_screenshot},
    {"read_screen", "Read screen", 1, 0, "Text on the screen: 24 rows of 32 letters. It only knows the letters of the ROM, and of the font that BASIC is using. Cheaper than a screenshot.", "", "", mcp_read_screen},
    {"get_state", "Registers", 1, 0, "Z80 registers, flags, interrupts, memory paging, stack, and next instructions.", "", "", mcp_state},
    {"read_memory", "Read memory", 1, 0, "Bytes from memory, as the Z80 sees them now. Screen is at 0x4000, attributes at 0x5800, system variables at 0x5C00.",
        ADDRESS_("address","Where.") "," P_("length","integer","How many. 256 by default, 16384 at most"), "\"address\"", mcp_memory},
    {"write_memory", "Write memory", 0, 0, "Writes bytes: cheats, data or machine code.",
        ADDRESS_("address","Where.") "," P_("bytes","string","In hexadecimal: 3E 02 D3 FE") "," P_("run","boolean","Set PC to that address too"), "\"address\",\"bytes\"", mcp_poke},
    {"set_registers", "Set registers", 0, 0, "Changes Z80 registers. The ones not given stay as they are.",
        ADDRESS_("pc","") "," ADDRESS_("sp","") "," ADDRESS_("af","") "," ADDRESS_("bc","") "," ADDRESS_("de","") "," ADDRESS_("hl","") "," ADDRESS_("ix","") "," ADDRESS_("iy","") "," ADDRESS_("af2","AF'.") "," ADDRESS_("bc2","BC'.") "," ADDRESS_("de2","DE'.") "," ADDRESS_("hl2","HL'."), "", mcp_registers},
    {"disassemble", "Disassemble", 1, 0, "Z80 instructions from an address.",
        ADDRESS_("address","From where. Next instruction by default.") "," P_("lines","integer","How many. 24 by default, 200 at most"), "", mcp_dis},
    {"step", "Step", 0, 0, "Runs one or more Z80 instructions, and tells registers after each one.", P_("count","integer","How many. 1 by default, 200 at most"), "", mcp_step},
    {"save_state", "Save state", 0, 0, "Keeps this moment in memory, to come back to it with load_state.", P_("slot","integer","0 to 9. 0 by default"), "", mcp_save},
    {"load_state", "Load state", 0, 0, "Goes back to a moment kept with save_state.", P_("slot","integer","0 to 9. 0 by default") "," SHOT_, "", mcp_restore},
};
#undef P_
#undef ADDRESS_
#undef MODEL_
#undef SHOT_

// ----------------------------------------------------------------------------
// protocol

static void mcp_image() { // picture of canvas, as .png
    static Tigr *shot; int x0 = mcp_border ? 0 : _32, y0 = mcp_border ? 0 : _24, w = mcp_border ? _256 : 256, h = mcp_border ? _192 : 192, z = mcp_picture;
    if( !shot ) shot = tigrBitmap(w * z, h * z); else tigrResize(shot, w * z, h * z);
    for( int y = 0; y < h * z; ++y ) for( int x = 0; x < w * z; ++x ) shot->pix[x + y * shot->w] = canvas->pix[x0 + x / z + (y0 + y / z) * canvas->w], shot->pix[x + y * shot->w].a = 255;
    static char file[64]; if( !file[0] ) snprintf(file, sizeof(file), ".Spectral/$$mcp%llx.png", (unsigned long long)time_ns()); // there may be many of us
    int len = 0;
    char *png = tigrSaveImage(file, shot) ? readfile(file, &len) : NULL; unlink(file);
    if( png && len ) fprintf(mcp_out, ",{\"type\":\"image\",\"mimeType\":\"image/png\",\"data\":\""), mcp_base64((byte*)png, len), fprintf(mcp_out, "\"}");
    free(png);
}
static void mcp_reply(const char *id) { // id is a text or a number
    fprintf(mcp_out, "{\"jsonrpc\":\"2.0\",\"id\":");
    if( *id == '"' ) { char *text = json_text(id); mcp_quoted(text), free(text); }
    else if( isdigit((byte)*id) || (*id == '-' && isdigit((byte)id[1])) ) fprintf(mcp_out, "%lld", (long long)strtoll(id, NULL, 10));
    else fprintf(mcp_out, "null");
    fputc(',', mcp_out);
}
static void mcp_error(const char *id, int code, const char *text) { mcp_reply(id), fprintf(mcp_out, "\"error\":{\"code\":%d,\"message\":", code), mcp_quoted(text), fprintf(mcp_out, "}}\n"); }

static void mcp_message(const char *msg) {
    const char *id = json_get(msg, "id"), *params = json_get(msg, "params"); char *method = json_text(json_get(msg, "method"));
    if( *json_blank(msg) != '{' ) mcp_error("null", -32700, "Not a json object");
    else if( !id || !method ) ; // notifications, and answers to nothing we have asked
    else if( !strcmp(method, "initialize") ) {
        char *version = json_text(json_get(params, "protocolVersion"));
        mcp_reply(id), fprintf(mcp_out, "\"result\":{\"protocolVersion\":"), mcp_quoted(version && version[0] ? version : "2025-06-18");
        fprintf(mcp_out, ",\"capabilities\":{\"tools\":{}},\"serverInfo\":{\"name\":\"spectral\",\"title\":\"Spectral, a ZX Spectrum\",\"version\":"), mcp_quoted(SPECTRAL + (SPECTRAL[0] == 'v')), fprintf(mcp_out, "},\"instructions\":");
        mcp_quoted("A ZX Spectrum that you can use, with no window. It is a 48K in BASIC at first. Time stands still between calls: it runs only while a tool needs it. "
            "To play: search_games, open_game, then press_keys and look at the screenshots. To program: type_text for BASIC, or write_memory with run and then run. "
            "To look inside: get_state, disassemble, read_memory, run with until_pc, step. Use save_state before anything risky.");
        fprintf(mcp_out, "}}\n"), free(version);
    }
    else if( !strcmp(method, "ping") ) mcp_reply(id), fprintf(mcp_out, "\"result\":{}}\n");
    else if( !strcmp(method, "tools/list") ) {
        mcp_reply(id), fprintf(mcp_out, "\"result\":{\"tools\":[");
        for( int i = 0; i < countof(mcp_tools); ++i )
            fprintf(mcp_out, "%s{\"name\":\"%s\",\"title\":\"%s\",\"description\":\"%s\",\"inputSchema\":{\"type\":\"object\",\"properties\":{%s},\"required\":[%s]},\"annotations\":{\"readOnlyHint\":%s,\"destructiveHint\":false,\"openWorldHint\":%s}}", i ? "," : "",
                mcp_tools[i].name, mcp_tools[i].title, mcp_tools[i].about, mcp_tools[i].props, mcp_tools[i].required, mcp_tools[i].reads ? "true" : "false", mcp_tools[i].web ? "true" : "false");
        fprintf(mcp_out, "]}}\n");
    }
    else if( !strcmp(method, "tools/call") ) {
        char *name = json_text(json_get(params, "name")); int i = 0;
        while( i < countof(mcp_tools) && (!name || strcmp(name, mcp_tools[i].name)) ) ++i;
        if( i == countof(mcp_tools) ) mcp_error(id, -32602, "Unknown tool");
        else {
            mcp_text.len = 0, mcp_put("", 0), mcp_picture = 0;
            int ok = mcp_tools[i].call(json_get(params, "arguments"));
            mcp_reply(id), fprintf(mcp_out, "\"result\":{\"content\":[{\"type\":\"text\",\"text\":"), mcp_quoted(mcp_text.s), fprintf(mcp_out, "}");
            if( ok && mcp_picture ) mcp_image();
            fprintf(mcp_out, "],\"isError\":%s}}\n", ok ? "false" : "true");
        }
        free(name);
    }
    else mcp_error(id, -32601, "Unknown method");
    free(method);
    fflush(mcp_out);
}

int mcp_begin() { // to be called before anything else. returns 1 if this is what user wants
    for( int i = 1; i < __argc; ++i ) if( !strcmp(__argv[i], "--mcp") ) headless = 1;
    if( !headless ) return 0;
    // take both pipes, so nobody else can write to them
#ifdef _WIN32
    HANDLE self = GetCurrentProcess(), in = GetStdHandle(STD_INPUT_HANDLE), out = GetStdHandle(STD_OUTPUT_HANDLE), in2 = 0, out2 = 0;
    if( !DuplicateHandle(self, in, self, &in2, 0, FALSE, DUPLICATE_SAME_ACCESS) || !DuplicateHandle(self, out, self, &out2, 0, FALSE, DUPLICATE_SAME_ACCESS) ) exit(1); // nobody is there
    mcp_in  = _fdopen(_open_osfhandle((intptr_t)in2, _O_RDONLY | _O_BINARY), "rb");
    mcp_out = _fdopen(_open_osfhandle((intptr_t)out2, _O_BINARY), "wb");
    if( !freopen("NUL", "w", stdout) ) {}
#else
    mcp_in = fdopen(dup(0), "rb"), mcp_out = fdopen(dup(1), "wb");
    if( !freopen("/dev/null", "w", stdout) ) {}
#endif
    if( !mcp_in || !mcp_out ) exit(1);
    return 1;
}
int mcp_main() { // once ZXDB is ready
    zx_host.alert = zx_host_alert_, zx_host.prompt = zx_host_prompt_, zx_host.play = zx_host_play_, zx_host.audio = zx_host_audio_;
    zx_host.audio_reset = zx_host_nop_, zx_host.mouse_capture = zx_host_capture_, zx_host.cheats = zx_host_cheats_;
    do_audio = 0, loggers(0);
    ZX_RUNAHEAD = 0, ZX_TURBOROM = 0, ZX_MULTIFACE = 0, ZX_KLMODE = 0;
    sys_mkdir(".Spectral", 0777);
    canvas = tigrBitmap(_256, _192), zx_fb = (rgba*)canvas->pix;
    ZX = 48, ZX_PENTAGON = 0;
    boot(48, 0);
    for( int i = 0; i < 150; ++i ) mcp_frame(-1);
    char *line = NULL; int len = 0, cap = 0;
    for( int c; (c = fgetc(mcp_in)) != EOF; ) {
        if( len + 2 > cap ) line = realloc(line, cap = cap * 2 + 4096);
        if( c != '\n' ) { line[len++] = c; continue; }
        line[len] = 0; if( *json_blank(line) ) mcp_message(line);
        len = 0;
    }
    return 0;
}
