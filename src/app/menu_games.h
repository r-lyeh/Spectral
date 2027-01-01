// menu pages about games: list, info, versions, cheats, instructions, maps, pictures and bonus tracks.

// ----------------------------------------------------------------------------
// recent media. newest first

enum { MAX_RECENT = 100 };
static char *recent_media[MAX_RECENT], *recent_title[MAX_RECENT];
static int recent_num = -1;

static void recent_load() {
    if( recent_num >= 0 ) return;
    recent_num = 0;
    char line[2048];
    for( FILE *fp = fopen(".Spectral/Spectral.rec", "rb"); fp; fclose(fp), fp = 0 )
    while( recent_num < MAX_RECENT && fgets(line, sizeof(line), fp) ) {
        line[strcspn(line, "\r\n")] = 0;
        char *tab = strchr(line, '\t'); if( !tab || tab == line ) continue;
        *tab = 0, recent_media[recent_num] = strdup(line), recent_title[recent_num++] = strdup(tab+1);
    }
}
static void recent_add(const char *media, const char *title) {
    if( !media || !media[0] || ZX_PLAYER ) return;
    recent_load();
    char *m = strdup(media), *t = strdup(title && title[0] ? title : media);
    if( strrchr(m, '@') ) if( strspn(strrchr(m, '@') + 1, "0123456789") == strlen(strrchr(m, '@') + 1) ) *strrchr(m, '@') = 0; // tape position
    if( m[0] == '#' ) m[1 + strcspn(m+1, "#!")] = 0; // any version or side of same game
    int at = 0; while( at < recent_num && strcmp(recent_media[at], m) ) ++at;
    if( at == MAX_RECENT ) --at;
    if( at < recent_num ) free(recent_media[at]), free(recent_title[at]); else ++recent_num;
    for( ; at > 0; --at ) recent_media[at] = recent_media[at-1], recent_title[at] = recent_title[at-1];
    recent_media[0] = m, recent_title[0] = t;
    for( FILE *fp = fopen(".Spectral/Spectral.rec", "wb"); fp; fclose(fp), fp = 0 )
        for( int i = 0; i < recent_num; ++i ) fprintf(fp, "%s\t%s\n", recent_media[i], menu_clean(recent_title[i]));
}

// ----------------------------------------------------------------------------
// zxdb entries are "id|year|title|alias|brand|model|score|genre|tags\n@author\n@author\n/download\n/download..."

enum { ZX_ID, ZX_YEAR, ZX_NAME, ZX_ALIAS, ZX_BRAND, ZX_MODEL, ZX_PRESS, ZX_GENRE, ZX_TAGS };

static const char *zx_field(const char *entry, int field, int *len) {
    while( field-- ) { entry = strchr(entry, '|'); if( !entry ) { *len = 0; return ""; } ++entry; }
    *len = strcspn(entry, "|\r\n");
    return entry;
}
static const char *zx_text(const char *entry, int field) {
    int len; const char *s = zx_field(entry, field, &len);
    if( field == ZX_YEAR && s[0] == '9' ) return "?"; // never released
    if( field == ZX_BRAND && !len ) { // use first author
        const char *author = strstr(entry, "\n@"); if( !author ) return "";
        return menu_clean(va("%.*s", (int)strcspn(author+3, "@\r\n"), author+3));
    }
    if( field == ZX_MODEL ) for( const char *c = strstr(s, "Spectrum "); c && c < s + len; c = 0 ) len -= c + 9 - s, s = c + 9;
    if( field == ZX_GENRE ) while( len && isdigit((byte)*s) ) ++s, --len;
    return menu_clean(va("%.*s", len, s));
}
static const char *zx_entry(int id) { VAL *v = zxdb_loaded() ? map_find(&zxdb2, va("#%d", id)) : 0; return v ? *(const char**)v : NULL; }

// ----------------------------------------------------------------------------
// list of games

enum { TAB_ALL, TAB_MINE, TAB_RECENT, TAB_FILES };
enum { FOCUS_LIST, FOCUS_LETTERS, FOCUS_TABS };

struct game_item {
    const char *entry, *file; // zxdb game, or local file or folder
    int id, alias, folder, rank;
};
static struct games {
    int tab, letter, view, view_files, focus, // views are 0: list, 1..3: pictures, from large to small
        typing, fresh, dirty, files_ready, pick; uint64_t when, settled;
    char search[64];
    struct game_item *list; int num, cap;
    int selected, scroll;
} games_ = { TAB_ALL, 'A', 2 };
#define G games_

static const char *menu_open_file; static int menu_open_model; // file to load. see: main loop
static int menu_model; // model for next zxdb game. 0: best one

static int games_lower(int c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }
static int games_has(const char *text, const char *end, const char *word, int len) { // word has to be lowercase
    for( ; text + len <= end; ++text ) {
        int i = 0; while( i < len && games_lower((byte)text[i]) == (byte)word[i] ) ++i;
        if( i == len ) return 1;
    }
    return 0;
}
static int games_match_(const char *words, const char *text, const char *end) { // all words have to be found, in any order
    char s[64]; int n = 0; for( ; words[n]; ++n ) s[n] = games_lower((byte)words[n]); s[n] = 0;
    for( char *w = strtok(s, " "); w; w = strtok(NULL, " ") ) {
        if( !strcmp(w, "xxx") || !strcmp(w, "mia") || !strcmp(w, "rzx") ) continue; // see below
        if( !strcmp(w, "demos") || !strcmp(w, "texts") ) w[4] = 0;
        if( !games_has(text, end, w, strlen(w)) ) return 0;
    }
    return 1;
}
static int games_match(const char *text, const char *end) { return games_match_(G.search, text, end); }

// "genre:gambling" and "tag:sinclair basic" look only in there. "author:" looks for people and companies, and "press:8.11" for that very score. these take everything until next one, so other words go first: "horse genre:gambling"
static const char *games_keys[] = { "genre:", "tag:", "author:", "press:" };
static char *games_key(char *text) { // first one found, if any
    char *first = NULL;
    for( int k = 0; k < countof(games_keys); ++k ) { char *p = (char*)strstri(text, games_keys[k]); if( p && (!first || p < first) ) first = p; }
    return first;
}
static void games_mark(int x, int y, rgba color, const char *text) { // underlines the words that were searched
    char s[64]; snprintf(s, sizeof(s), "%s", G.search);
    char *key = games_key(s); if( key ) *key = 0;
    for( char *p = s; *p; ++p ) *p = games_lower((byte)*p);
    for( char *w = strtok(s, " "); w; w = strtok(NULL, " ") )
        for( int n = strlen(w), i = 0; text[i]; ++i )
            if( games_has(text + i, text + i + n, w, n) ) tigrFill(ui, x + menu_width(va("%.*s", i, text)), y + 9, menu_width(w) - 1, 1, color == menu_black() ? ui_00 : ui_ff);
}
static const char *games_why(const char *entry, const char *title) { // what was found, if it cannot be seen in the title nor in the year: company, other title, or author
    char s[64]; snprintf(s, sizeof(s), "%s", G.search);
    char *key = games_key(s); if( key ) *key = 0;
    for( char *p = s; *p; ++p ) *p = games_lower((byte)*p);
    const char *year = zx_text(entry, ZX_YEAR), *authors = strstr(entry, "\n@"), *end = strstr(entry, "\n/"); if( !authors ) authors = "";
    for( char *w = strtok(s, " "); w; w = strtok(NULL, " ") ) {
        int n = strlen(w);
        if( games_has(title, title + strlen(title), w, n) || games_has(year, year + strlen(year), w, n) ) continue;
        const char *fields[] = { zx_text(entry, ZX_BRAND), zx_text(entry, ZX_ALIAS), menu_clean(va("%.*s", (int)(end > authors ? end - authors : strlen(authors)), authors)) };
        for( int i = 0; i < countof(fields); ++i )
            for( const char *t = fields[i], *from = t; *t; ++t ) { // from the word where it is
                if( t > fields[i] && strchr(" @(", t[-1]) ) from = t;
                if( games_has(t, t + n, w, n) ) return va("%.*s", (int)strcspn(from, "@()"), from);
            }
    }
    return "";
}
static int games_online() { // is there anything of ZXDB to list?
    return zxdb_loaded() && (ZX_BROWSER || ZX_DEMOS);
}
static void games_next_kind() { // games > games and demos > demos
    if( !ZX_DEMOS ) ZX_DEMOS = 1; else if( ZX_BROWSER ) ZX_BROWSER = 0; else ZX_BROWSER = 1, ZX_DEMOS = 0;
}
static const char *games_kind(int next) { // what is listed now, or what is next
    if( next ) return !ZX_DEMOS ? "games and demos" : ZX_BROWSER ? "only demos" : "only games";
    return !ZX_DEMOS ? "Only games." : ZX_BROWSER ? "Games and demos." : "Only demos.";
}
static int games_asks(const char *word) { // is this special word there? alone, and not in the name of somebody: "author:jeremiah" is not "mia"
    const char *at = strstri(G.search, word), *key = at ? games_key(G.search) : NULL; int n = strlen(word);
    for( ; at && (!key || at < key); at = strstri(at + 1, word) ) if( (at == G.search || at[-1] == ' ') && (!at[n] || at[n] == ' ') ) return 1;
    return 0;
}
static int games_match_zxdb(const char *entry) {
    const char *head = strchr(entry, '|'), *end = strstr(entry, "\n/"); // everything but id and downloads
    if( !head ) return 0;
    if( !end ) end = entry + strlen(entry);
    int len; const char *avail = zx_field(entry, ZX_MODEL, &len);
    int is_xxx = avail[0] && avail[1] == 'X', is_mia = !strchr("ARD", avail[0]); // missing, for sale, never released... (A)vailable, (R)ecovered, (D)enied
    int xxx = games_asks("xxx"), mia = games_asks("mia");
    if( G.tab != TAB_ALL ) { if( (xxx && !is_xxx) || (mia && !is_mia) ) return 0; }
    else if( xxx != is_xxx || (mia ? !is_mia : is_mia && !G.search[0]) ) return 0; // missing ones are listed only when looking for them
    if( games_asks("rzx") && !strstr(entry, "|63|") ) return 0; // only the ones that have replays
    if( G.tab == TAB_ALL && !(ZX_BROWSER && ZX_DEMOS) ) {
        const char *genre = zx_field(entry, ZX_GENRE, &len); while( isdigit((byte)*genre) ) ++genre;
        int is_demo = !strncmp(genre, "Demoscene", 9);
        if( !is_demo && !ZX_BROWSER ) return 0;
        if( is_demo && !ZX_DEMOS && !strstri(G.search, "demo") && !strstri(G.search, "genre:") ) return 0; // they are listed also when looking for them
    }
    char words[64]; snprintf(words, sizeof(words), "%s", G.search);
    for( char *key; (key = games_key(words)) != NULL; ) {
        char value[64]; int kind = *key | 32, n = 0; // g,t,a,p
        char *from = strchr(key, ':') + 1, *to = games_key(from); if( !to ) to = from + strlen(from);
        while( from < to && *from == ' ' ) ++from;
        while( from + n < to ) value[n] = games_lower((byte)from[n]), ++n;
        while( n && value[n-1] == ' ' ) --n;
        const char *field = zx_field(entry, kind == 'g' ? ZX_GENRE : kind == 'p' ? ZX_PRESS : kind == 'a' ? ZX_BRAND : ZX_TAGS, &len), *people = strstr(entry, "\n@");
        if( n && !(kind == 'p' ? len == n && !strncmp(field, value, n) : games_has(field, field + len, value, n)) )
            if( kind != 'a' || !people || people > end || !games_has(people, end, value, n) ) return 0;
        memmove(key, to, strlen(to) + 1);
    }
    return games_match_(words, head, end);
}

static int games_by_name(const void *a, const void *b) {
    const struct game_item *x = a, *y = b; int n1, n2;
    const char *s1 = zx_field(x->entry, x->alias ? ZX_ALIAS : ZX_NAME, &n1), *s2 = zx_field(y->entry, y->alias ? ZX_ALIAS : ZX_NAME, &n2);
    for( int i = 0; i < n1 && i < n2; ++i ) { int d = games_lower((byte)s1[i]) - games_lower((byte)s2[i]); if( d ) return d; }
    return n1 != n2 ? n1 - n2 : x->id - y->id;
}
static int games_by_rank(const void *a, const void *b) { // search results
    const struct game_item *x = a, *y = b;
    return x->rank != y->rank ? x->rank - y->rank : games_by_name(a, b);
}
static int games_rank(const char *entry) { // 0: that is its name, 1: name starts like that, 2: found in its name, 3: found somewhere else
    int best = 3, len = strlen(G.search), n; char s[64];
    if( games_key(G.search) ) return best;
    while( len && G.search[len-1] == ' ' ) --len;
    for( int i = 0; i < len; ++i ) s[i] = games_lower((byte)G.search[i]);
    for( int f = ZX_NAME; f <= ZX_ALIAS; ++f ) {
        const char *name = zx_field(entry, f, &n); int r = 3;
        if( n >= len && games_has(name, name + len, s, len) ) r = n == len ? 0 : 1; else if( games_match(name, name + n) ) r = 2;
        if( r < best ) best = r;
    }
    return best;
}
static int games_by_hearts(const void *a, const void *b) {
    const struct game_item *x = a, *y = b;
    int d = cache_hearts(cache_get(y->id)) - cache_hearts(cache_get(x->id));
    return d ? d : games_by_name(a, b);
}
static void games_add(const char *entry, const char *file, int alias, int folder) {
    if( G.num == G.cap ) G.list = realloc(G.list, (G.cap = G.cap * 2 + 256) * sizeof(G.list[0]));
    struct game_item it = { entry, file, entry ? atoi(entry) & 0xffff : 0, alias, folder, 0 };
    G.list[G.num++] = it;
}
static void games_scan(const char *folder) {
    rescan(folder); G.files_ready = 1;
}
static const char *games_basename(const char *path) {
    const char *a = strrchr(path, '/'), *b = strrchr(path, '\\');
    return a > b ? a + 1 : b ? b + 1 : path;
}
static const char *games_file_title(const char *path) { // also for folders, which end with a slash
    char *s = va("%s", path); int n = strlen(s);
    if( strstr(s, "/../") ) return "..";
    while( n && strchr("/\\", s[n-1]) ) s[--n] = 0;
    return menu_clean(games_basename(s));
}
static void games_refresh() {
    G.dirty = 0, G.num = 0;
    if( !games_online() ) if( G.tab == TAB_ALL || G.tab == TAB_MINE ) G.tab = TAB_FILES;

    if( G.tab == TAB_ALL ) {
        // keys are titles, aliases and ids. first letter is enough to go through a small part of them
        int num = 0; VAL **found = map_multifind(&zxdb2, G.search[0] ? "*" : va("%c*", G.letter == '#' ? '?' : G.letter), &num);
        for( int i = 0; i < num; ++i ) {
            const char *entry = *(const char**)found[i]; int alias = 0, n1, n2;
            if( !games_match_zxdb(entry) ) continue;
            if( !G.search[0] ) { // which name brought us here?
                const char *name = zx_field(entry, ZX_NAME, &n1), *other = zx_field(entry, ZX_ALIAS, &n2);
                if( G.letter == '#' ) alias = n2 && isalpha((byte)*name);
                else alias = n2 && toupper((byte)*name) != G.letter && toupper((byte)*other) == G.letter;
            }
            games_add(entry, NULL, alias, 0);
            if( G.search[0] ) G.list[G.num-1].rank = games_rank(entry);
        }
        free(found);
    }
    if( G.tab == TAB_MINE ) for( int i = 1; i < 65536; ++i ) if( cache_hearts(cache_get(i)) ) {
        const char *entry = zx_entry(i);
        if( entry && games_match_zxdb(entry) ) games_add(entry, NULL, 0, 0);
    }
    if( G.tab == TAB_ALL || G.tab == TAB_MINE ) {
        qsort(G.list, G.num, sizeof(G.list[0]), G.tab == TAB_MINE ? games_by_hearts : G.search[0] ? games_by_rank : games_by_name);
        int n = 0; for( int i = 0; i < G.num; ++i ) if( !n || G.list[n-1].entry != G.list[i].entry ) G.list[n++] = G.list[i];
        G.num = n;
    }
    if( G.tab == TAB_RECENT ) {
        recent_load();
        for( int i = 0; i < recent_num; ++i ) {
            const char *entry = recent_media[i][0] == '#' ? zx_entry(atoi(recent_media[i]+1)) : NULL;
            if( recent_media[i][0] == '#' && !entry ) continue;
            if( entry ? games_match_zxdb(entry) : games_match(recent_title[i], recent_title[i] + strlen(recent_title[i])) ) games_add(entry, entry ? NULL : recent_media[i], 0, 0);
        }
    }
    if( G.tab == TAB_FILES ) {
        if( !G.files_ready && menu.preview ) { G.dirty = 1; return; } // it may take a while. wait until page is open
        if( !G.files_ready ) games_scan(ZX_FOLDER);
        for( int i = 0; i < numgames; ++i ) {
            const char *title = games_file_title(games[i]);
            if( i && !games_match(title, title + strlen(title)) ) continue;
            games_add(NULL, games[i], i, !!strendi(games[i], "/"));
        }
    }
    G.selected = CLAMP(G.selected, 0, G.num ? G.num - 1 : 0);

    // remember it. see: ZX_TABS
    ZX_TABS = G.tab == TAB_FILES ? 0 : G.tab == TAB_MINE ? 28 : G.tab == TAB_RECENT ? 30 : G.letter == '#' ? 1 : G.letter - 'A' + 2;
}
static void games_go(int tab, int letter, const char *search) { // NULL keeps current search
    G.tab = tab; if( letter ) G.letter = letter;
    if( !search && (tab == TAB_RECENT || (tab == TAB_FILES && games_key(G.search))) ) search = ""; // list everything played lately. and files have no genres or tags
    if( search ) snprintf(G.search, sizeof(G.search), "%s", search);
    G.selected = G.scroll = 0, G.typing = 0, G.focus = FOCUS_LIST, G.dirty = 1, G.when = 0;
}
static int games_escape() { // ESC clears the search first, then goes to the main menu, even if a function key brought us here
    if( menu_page() != PG_GAMES || menu.fetch ) return 0;
    if( G.search[0] ) { games_go(G.tab, 0, ""); return 1; }
    if( menu.depth <= 1 ) { menu_open(PG_ROOT); return 1; }
    return 0;
}
static void games_start() { // first time
    do_once {
        if( ZX_TABS == 0 ) G.tab = TAB_FILES;
        else if( ZX_TABS == 28 ) G.tab = TAB_MINE;
        else if( ZX_TABS == 30 ) G.tab = TAB_RECENT;
        else if( ZX_TABS >= 2 && ZX_TABS <= 27 ) G.letter = ZX_TABS - 2 + 'A';
        else if( ZX_TABS == 1 ) G.letter = '#';
        G.dirty = 1;
    }
    if( G.tab == TAB_MINE || G.tab == TAB_RECENT ) G.dirty = 1; // they change while playing
    G.typing = 0, G.focus = FOCUS_LIST;
}

static const char *menu_hearts(int n) { return va("%s%s%s", n >= 2 ? LOVE2_STR : n == 1 ? LOVE1_STR : LOVE0_STR, n >= 4 ? LOVE2_STR : n == 3 ? LOVE1_STR : LOVE0_STR, n >= 6 ? LOVE2_STR : n == 5 ? LOVE1_STR : LOVE0_STR); }
static int menu_hearts_at(int x, int y, int h) { // score below the mouse, in halves. -1 if it is somewhere else. hearts are a progress bar, from 0 to 3: each value takes 3 pixels
    if( num_options || !menu_inside(x - 3, y, 21 + 6, h) ) return -1; // easier to hit both ends
    mouse_cursor(2);
    return CLAMP((menu.mx - x) * (HEARTS_MAX + 1) / 21, 0, HEARTS_MAX);
}
static const char *menu_hearts_line(int score) { return va("Score: %d%s of 3.|Click Set", score / 2, score & 1 ? ".5" : ""); }
static const char *menu_works[] = { "Not tried", "Fails", "So so", "Fine" };

// hearts and works, 0..HEARTS_MAX and 0..3
static void games_get(const struct game_item *it, int *hearts, int *works) {
    if( it->entry ) { int v = cache_get(it->id); *hearts = cache_hearts(v), *works = (v >> 4) & 3; return; }
    int v = it->file && G.tab == TAB_FILES ? dbgames[it->alias] : 0, h = v >> 8; // 0, or 'B','C','D' (1,2,3 hearts), or 'E','F','G' (0.5,1.5,2.5 hearts)
    *hearts = h >= 'B' && h <= 'D' ? (h - 'B' + 1) * 2 : h >= 'E' && h <= 'G' ? (h - 'E') * 2 + 1 : 2 * !!h;
    *works = v & 3;
}
static void games_set(const struct game_item *it, int hearts, int works) {
    if( it->entry ) { cache_set(it->id, (cache_get(it->id) & 0xff00) | (works << 4) | hearts); return; }
    if( it->file && !it->folder && G.tab == TAB_FILES ) db_set(it->file, dbgames[it->alias] = works + ((!hearts ? 0 : hearts & 1 ? 'E' + hearts / 2 : 'B' + hearts / 2 - 1) << 8));
}
static const char *games_title(const struct game_item *it) {
    if( !it->entry ) return games_file_title(it->file);
    char *s = va("%s", zx_text(it->entry, it->alias ? ZX_ALIAS : ZX_NAME));
    s[0] = toupper((byte)s[0]);
    return s;
}
static void menu_game_info(int id); // see below
static void menu_play(const char *id, int model);
static void menu_choose(const char *id, int model);
static int saves_of(const char *id);          // see: app/menu_saves.h
static void saves_continue(const char *id);

static void games_play(const struct game_item *it, int model) {
    if( it->entry ) menu_choose(va("%d", it->id), model);
    else if( it->folder ) { games_scan(it->file); games_go(TAB_FILES, 0, ""); }
    else menu_open_file = it->file, menu_open_model = model;
}
static int games_loaded(const struct game_item *it) {
    if( it->entry ) return ZXDB.ids[0] && atoi(ZXDB.ids[0]) == it->id;
    return !it->folder && ZX_MEDIA && !strcmp(ZX_MEDIA, it->file);
}

static void games_blank(int x, int y, int w, int h, const char *title, int loading) { // instead of a picture: its title
    tigrFill(ui, x, y, w, h, menu_mix(16));
    if( h < 40 ) { menu_print(x + 2, y + (h - 8) / 2, menu_gray(), menu_fit(title, w - 2)); return; }
    int lines = (menu_wrap(0, 0, w, 0, title, 0) + 8) / 9, room = (h - 2) / 9; if( lines > room ) lines = room;
    int ty = y + (h - lines * 9 + 1) / 2, end = ty + lines * 9;
    for( const char *t = title; *t && ty < end; ty += 9 ) { // same than menu_wrap(), but centered, and long words are cut
        int max = w / MENU_CHR, n = 0, chars = 0, cut = 0;
        while( t[n] && chars < max ) { if( t[n] == ' ' ) cut = n; ++n; while( (t[n] & 0xc0) == 0x80 ) ++n; ++chars; }
        if( t[n] && t[n] != ' ' && cut ) n = cut;
        const char *line = va("%.*s", n, t);
        menu_print(x + (w - menu_width(line)) / 2, ty, menu_gray(), line);
        t += n; while( *t == ' ' ) ++t;
    }
    if( loading ) { int at = time_ns() / 12000000 % (w + 12) - 12, x0 = at < 0 ? 0 : at, x1 = at + 12 > w ? w : at + 12; if( x1 > x0 ) tigrFill(ui, x + x0, y + h - 1, x1 - x0, 1, menu_mix(63)); }
}

static void menu_page_games() {
    static const char *views[] = { "Pictures", "Smaller", "Smallest", "List" };
    static const char *tabs[] = { IC_LIST " All", LOVE2_STR " Like", IC_CLOCK " Recent", FOLDER_STR " Files" };
    int catalog = games_online(), H = menu_height();
    menu_full(NULL);

    // typing
    int len = strlen(G.search), typed = 0;
    for( int i = 0; !num_options && !menu.preview; ++i ) {
        int c = key_char(i); if( !c ) break;
        if( key_pressed(TK_CONTROL) ) break;
        if( G.fresh && (c == '\b' || (c > 32 && c < 127)) ) G.fresh = 0, G.search[len = 0] = 0, typed = 1; // search from last time
        if( c == '\b' ) { if( len ) G.search[--len] = 0, typed = 1; continue; }
        if( c < 32 || c > 126 || (c == ' ' && !(G.typing && len)) ) continue;
        if( len < (int)sizeof(G.search) - 1 && len < 26 ) G.search[len++] = c, G.search[len] = 0, typed = 1;
    }
    if( len && key_longpress(TK_BACKSPACE) ) G.search[0] = 0, typed = 1;
    if( typed ) G.typing = 1, G.focus = FOCUS_LIST, G.dirty = 1, G.when = time_ns() + 150000000ull, G.selected = G.scroll = 0;
    if( G.dirty && time_ns() >= G.when ) games_refresh();

    // search box
    int x = MENU_X + 4, y = 9;
    menu_print(x, y, menu_white(), SEARCH_STR);
    if( G.search[0] ) {
        menu_print(x + 13, y, menu_white(), menu_fit(va("%s%s", G.search, G.typing && ZXFlashFlag ? "\xe2\x96\x81" : ""), 120));
        if( menu_inside(x, y-3, 130, 14) ) { mouse_cursor(2); menu_line("Clear the search.|ESC Clear"); if( menu.click ) games_go(G.tab, 0, ""); }
    }
    else menu_print(x + 13, y, menu_gray(), "Type to search");

    // tabs
    x = _320 - 10;
    int change = 0;
    for( int i = 4; i-- > 0; ) {
        int w = menu_width(tabs[i]) + 6; x -= w + 2;
        int hover = menu_inside(x, y-3, w, 14) && !num_options, on = i == G.tab, off = !catalog && i < TAB_RECENT;
        if( on ) tigrFill(ui, x, y-3, w, 14, ui_ff);
        if( on && G.focus == FOCUS_TABS ) ui_rect(ui, x-2, y-5, x+w+1, y+12);
        menu_print(x + 3, y, on ? menu_black() : off ? menu_gray() : menu_white(), tabs[i]);
        if( hover && !off ) {
            mouse_cursor(2);
            menu_line(i == TAB_ALL ? on ? va("%s Click again: %s.", games_kind(0), games_kind(1)) : "ZXDB: every game there is." : i == TAB_MINE ? "Games with hearts. Best ones first." : i == TAB_RECENT ? "What you have played lately." : on ? "Click again to choose another folder." : va("Games in %s", ZX_FOLDER));
            if( menu.click ) { if( on && i == TAB_FILES ) cmdkey = 'SCAN', cmdarg = 0; else if( on && i == TAB_ALL ) games_next_kind(), games_go(i, 0, NULL); else games_go(i, 0, NULL); }
        }
    }
    if( key_pressed(TK_CONTROL) && !num_options && !menu.preview ) { // as in any browser: CTRL+TAB, CTRL+SHIFT+TAB, CTRL+PGDN, CTRL+PGUP
        int step = (menu.tab ? key_pressed(TK_SHIFT) ? -1 : 1 : 0) + menu.pgdn - menu.pgup, t = G.tab;
        if( step ) { do t = (t + step + 4) % 4; while( !catalog && t < TAB_RECENT ); games_go(t, 0, NULL); }
        menu.tab = menu.pgup = menu.pgdn = 0;
    }
    if( G.focus == FOCUS_TABS ) {
        int step = menu.right - menu.left, t = G.tab;
        if( step ) { do t = (t + step + 4) % 4; while( !catalog && t < TAB_RECENT ); games_go(t, 0, NULL); G.focus = FOCUS_TABS; }
        if( menu.enter && G.tab == TAB_FILES ) cmdkey = 'SCAN', cmdarg = 0, menu.enter = 0;
        if( menu.enter && G.tab == TAB_ALL ) games_next_kind(), games_go(TAB_ALL, 0, NULL), G.focus = FOCUS_TABS, menu.enter = 0;
        menu_line(G.tab == TAB_ALL ? va("%s|ENTER %s  " IC_LEFT " \xe2\x86\x92 Change", games_kind(0), games_kind(1)) : G.tab == TAB_FILES ? va("%s|ENTER Other folder  " IC_LEFT " \xe2\x86\x92 Change", ZX_FOLDER) : "What to list.|" IC_LEFT " \xe2\x86\x92 Change");
        menu.left = menu.right = 0;
    }

    // letters, or a summary
    y = 26;
    int letters = G.tab == TAB_ALL && !G.search[0];
    if( letters ) {
        for( int i = 0; i < 27; ++i ) {
            int c = i ? 'A' + i - 1 : '#', cx = MENU_X + i * (_320 - 20) / 27, on = c == G.letter;
            if( on ) tigrFill(ui, cx, y-3, 13, 14, ui_ff);
            if( on && G.focus == FOCUS_LETTERS ) ui_rect(ui, cx-2, y-5, cx+14, y+12);
            menu_print(cx + 3, y, on ? menu_black() : menu_white(), va("%c", c));
            if( menu_inside(cx, y-3, 13, 14) ) { mouse_cursor(2); if( menu.click ) games_go(TAB_ALL, c, ""); }
        }
        if( G.focus == FOCUS_LETTERS ) {
            int step = menu.right - menu.left;
            if( step ) { int i = G.letter == '#' ? 0 : G.letter - 'A' + 1; i = (i + step + 27) % 27; games_go(TAB_ALL, i ? 'A' + i - 1 : '#', ""); G.focus = FOCUS_LETTERS; }
            menu_line("First letter.|" IC_LEFT " \xe2\x86\x92 Change");
            menu.left = menu.right = 0;
        }
    } else {
        int total = numok + numwarn + numerr;
        const char *text = va("%d%s", G.num - (G.tab == TAB_FILES && !G.search[0]), G.search[0] ? " found" : G.tab == TAB_MINE ? " games, best ones first" : G.tab == TAB_RECENT ? " games, last ones first" : total ? va(" items. %d%% of the tried ones work", (total - numerr) * 100 / total) : " items");
        menu_print(MENU_X + 4, y, menu_gray(), G.dirty ? "..." : text);
    }
    tigrFill(ui, MENU_X, y + 13, _320 - 20, 1, ui_ff);
    if( screens_failing >= 3 && !G.typing && !menu.preview && !menu.fetch ) { static uint64_t told; if( !told || time_ns() - told > 60000000000ull ) told = time_ns(), menu_tell("Cannot get the pictures now. Trying again in a while."); }
    { // downloads in progress
        double p = 1 - worker_progress(); if( p > 0 ) tigrFill(ui, MENU_X, y + 15, (int)((_320 - 20) * p), 1, ui_ff);
    }

    // cells
    static const int min_[] = { 0, 136, 74, 40 }, h_[] = { 14, 114, 59, 28 };
    y = 45;
    int *view = G.tab == TAB_FILES ? &G.view_files : &G.view, v = *view; // there are no pictures of local files
    int cols = v ? (_320 - 14) / min_[v] : 1, rows = (H - y) / h_[v]; if( cols < 1 ) cols = 1; if( rows < 1 ) rows = 1;
    int cw = v ? (_320 - 14) / cols : _320 - 170, left = v ? (_320 - cols * cw) / 2 : MENU_X; // use the whole width. list leaves room for details

    // keys
    if( menu.tab ) *view = (*view + 1) % 4, G.typing = 0, menu.tab = 0;
    if( G.focus == FOCUS_LIST ) {
        int old = G.selected;
        if( menu.up && G.selected < cols ) { G.focus = letters ? FOCUS_LETTERS : FOCUS_TABS; menu.up = 0; }
        else G.selected += (menu.down - menu.up) * cols;
        G.selected += (menu.pgdn - menu.pgup) * cols * rows;
        if( v ) G.selected += menu.right - menu.left;
        if( menu.home ) G.selected = 0; if( menu.end ) G.selected = G.num - 1;
        G.selected = CLAMP(G.selected, 0, G.num ? G.num - 1 : 0);
        if( old != G.selected ) G.settled = time_ns(), G.typing = 0;
    }
    else if( menu.down ) G.focus = G.focus == FOCUS_TABS && letters ? FOCUS_LETTERS : FOCUS_LIST;
    else if( menu.up && G.focus == FOCUS_LETTERS ) G.focus = FOCUS_TABS;
    else if( menu.enter ) G.focus = FOCUS_LIST, menu.enter = 0;

    int row = G.selected / cols, last = (G.num + cols - 1) / cols - rows;
    static int seen, seen_cols; if( seen != G.selected || seen_cols != cols * 100 + rows ) { seen = G.selected, seen_cols = cols * 100 + rows; // also when view or window size change
        if( row < G.scroll ) G.scroll = row; if( row >= G.scroll + rows ) G.scroll = row - rows + 1; }
    if( menu.wheel ) G.scroll -= menu.wheel > 0 ? 1 + 2 * !v : -(1 + 2 * !v);
    G.scroll = CLAMP(G.scroll, 0, last > 0 ? last : 0);

    if( !G.num && !G.dirty ) menu_print(MENU_X + 4, y + 8, menu_gray(), G.search[0] ? G.tab == TAB_ALL ? "Nothing found" : "Nothing found in here" : G.tab == TAB_MINE ? "Give some hearts to the games you like: SPACE" : G.tab == TAB_RECENT ? "Play something first" : "No games in this folder");

    int focus = G.focus == FOCUS_LIST && !num_options, larger = -1;
    for( int c = 0; c < cols * rows; ++c ) {
        int i = G.scroll * cols + c; if( i >= G.num || G.dirty ) break;
        struct game_item *it = &G.list[i];
        int cx = left + (c % cols) * cw, cy = y + (c / cols) * h_[v];
        int hover = menu_inside(cx, cy, cw, h_[v]) && !num_options, on = G.selected == i, chosen = 0;
        if( hover ) { mouse_cursor(2); if( menu.moved || menu.click ) { if( G.selected != i ) G.settled = time_ns(); seen = G.selected = i, G.focus = FOCUS_LIST; } }

        int hearts, works; games_get(it, &hearts, &works); int hearts_ = hearts, works_ = works;
        rgba ink = on ? menu_black() : menu_white();

        if( v == 0 ) {
            if( on ) tigrFill(ui, cx, cy, cw, h_[0], ui_ff);
            int file = !it->entry && (it->folder || G.tab != TAB_FILES), ty = cy + 3;
            if( file ) menu_print(cx + 4, ty, ink, it->folder ? FOLDER_STR : IC_CLOCK);
            else {
                int hot = hover ? menu_hearts_at(cx + 4, cy, h_[0]) : -1;
                menu_print(cx + 4, ty, ink, menu_hearts(hot >= 0 ? hot : hearts));
                menu_print(cx + 29, ty, on ? ink : works == 1 ? menu_white() : menu_gray(), works == 0 ? "\xc2\xb7" : works == 1 ? IC_QUIT : works == 2 ? "!" : IC_OK);
                if( hot >= 0 ) { menu_line(menu_hearts_line(hot)); if( menu.click ) hearts_ = hot, menu.click = 0; }
                if( hover && menu.mx >= cx+26 && menu.mx < cx+38 ) { menu_line("Works? Fine, so so, or fails."); if( menu.click ) works_ = (works + 3) & 3, menu.click = 0; }
            }
            int tx = cx + (file ? 18 : 40);
            const char *year = it->entry ? zx_text(it->entry, ZX_YEAR) : "";
            int tw = cx + cw - 4 - tx - (it->entry ? 34 : 0), wide = it->entry && tw > 420; // full screen: there is room for more columns
            int find = it->entry && G.search[0], room = wide ? tw * 45 / 100 - 8 : tw;
            char full[256]; snprintf(full, sizeof(full), "%s", games_title(it));
            const char *name = full, *why = find && !wide ? games_why(it->entry, name) : ""; int ww = 0;
            if( why[0] ) { // whole text if there is space, or first word of it
                int left = room - menu_width(name) - MENU_CHR;
                if( left < menu_width(why) ) why = va("%.*s", (int)strcspn(why, " "), why);
                ww = CLAMP(menu_width(why), 0, room / 2);
            }
            name = menu_fit(name, room - (ww ? ww + MENU_CHR : 0)), menu_print(tx, ty, ink, name);
            if( find ) games_mark(tx, ty, ink, name);
            if( ww ) { int wx = tx + menu_width(name) + MENU_CHR; why = menu_fit(why, ww), menu_print(wx, ty, on ? ink : menu_gray(), why), games_mark(wx, ty, ink, why); }
            if( wide ) {
                const char *brand = menu_fit(zx_text(it->entry, ZX_BRAND), tw * 25 / 100 - 8);
                menu_print(tx + tw * 45 / 100, ty, on ? ink : menu_gray(), brand); if( find ) games_mark(tx + tw * 45 / 100, ty, ink, brand);
                menu_print(tx + tw * 70 / 100, ty, on ? ink : menu_gray(), menu_fit(zx_text(it->entry, ZX_GENRE), tw * 30 / 100 - 8));
            }
            if( year[0] ) menu_print_right(cx + cw - 4, ty, on ? ink : menu_gray(), year);
            if( year[0] && find ) games_mark(cx + cw - 4 - menu_width(year), ty, ink, year);
            if( games_loaded(it) && ZXFlashFlag ) ui_rect(ui, cx, cy, cx + cw - 1, cy + h_[0] - 1);
        } else {
            int pw = 256 >> v, ph = 192 >> v, px = cx + (cw - pw) / 2, py = cy + 3, plen = 0;
            const char *pix = it->entry ? zxdb_screen_async(va("#%d", it->id), &plen, v) : NULL;
            if( on ) tigrFill(ui, px-2, py-2, pw+4, ph+4 + (v < 3 ? 10 : 0), ui_ff);
            if( pix ) menu_blit(px, py, (const rgba*)pix, pw, ph);
            else games_blank(px, py, pw, ph, games_title(it), it->entry && !zxdb_screen_state(it->id));
            if( v < 3 && (it->entry || G.tab == TAB_FILES) && !it->folder ) {
                int hot = hover ? menu_hearts_at(px, py + ph - 1, 13) : -1;
                menu_print(px, py + ph + 1, ink, menu_hearts(hot >= 0 ? hot : hearts));
                if( hot >= 0 ) { menu_line(menu_hearts_line(hot)); if( menu.click ) hearts_ = hot, menu.click = 0; }
            }
            if( v == 1 ) { if( it->entry ) menu_print(px + 26, py + ph + 1, on ? ink : menu_gray(), menu_fit(games_title(it), pw - 28)); }
            if( v == 3 && on && it->entry ) larger = c;
        }

        // actions
        if( hover && menu.click ) { menu.click = 0; if( it->entry ) menu_game_info(it->id); else chosen = 1; }
        if( on && focus ) {
            if( menu.enter ) chosen = 1;
            if( menu.space && !G.typing ) { if( key_held(TK_SHIFT) ) works_ = (works + 3) & 3; else hearts_ = (hearts + 1) % (HEARTS_MAX + 1); }
            if( menu.right && !v && it->entry ) { menu_game_info(it->id); menu.right = 0; }
            if( menu.enter && it->entry && key_pressed(TK_CONTROL) ) { menu.enter = chosen = 0; menu_game_info(it->id); }
            if( v && menu.line[0] ) {}
            else if( v ) menu_line(va("%s%s%s|%s%sTAB %s", games_title(it), it->entry ? ", " : "", it->entry ? zx_text(it->entry, ZX_YEAR) : "", _320 > 500 || !it->entry ? "ENTER Play  " : "", it->entry ? "CTRL+ENTER Info  " : "", views[v]));
            else if( !menu.line[0] ) menu_line(it->folder ? "Look inside.|ENTER Open" : it->entry ? "Play it.|\xe2\x86\x92 Info  SPACE Score  TAB Pictures" : G.tab == TAB_FILES ? "Play it.|SPACE Score  F2 Rename" : "Play it.|ENTER Play");
        }
        if( hearts_ != hearts || works_ != works ) games_set(it, hearts_, works_);
        if( chosen ) { G.selected = i; menu.enter = 0; games_play(it, key_held(TK_SHIFT) ? (ZX < 128 ? 128 : 48) : 0); break; } // list may be gone
    }
    if( larger >= 0 && G.selected < G.num ) { // tiny pictures: show a readable one too
        int plen, cx = left + (larger % cols) * cw, cy = y + (larger / cols) * h_[3];
        const char *pix = zxdb_screen_async(va("#%d", G.list[G.selected].id), &plen, 1);
        int px = cx + cw + 4, py = cy; if( px + 130 > _320 ) px = cx - 134; if( py + 98 > H ) py = H - 98;
        if( pix ) { menu_blit(px, py, (const rgba*)pix, 128, 96); ui_rect(ui, px-1, py-1, px+128, py+96); }
    }

    // details of selected game
    if( !v && !G.dirty && G.selected < G.num ) {
        struct game_item *it = &G.list[G.selected];
        int px = MENU_X + cw + 12, w = _320 - px - 10, py = y + 1; if( w > 128 + 20 ) px += (w - 148) / 2, w = 148;
        if( it->entry ) {
            int plen = 0; const char *pix = time_ns() - G.settled > 120000000ull ? zxdb_screen_async(va("#%d", it->id), &plen, 1) : NULL;
            if( pix ) menu_blit(px, py, (const rgba*)pix, 128, 96); else ui_rect(ui, px, py, px+127, py+95), menu_print(px + 6, py + 6, menu_gray(), zxdb_screen_state(it->id) == SCREEN_NONE ? "No picture" : "");
            py = menu_wrap(px, py + 104, w - 4, menu_white(), games_title(it), 1) + 2;
            const char *year = zx_text(it->entry, ZX_YEAR), *brand = zx_text(it->entry, ZX_BRAND);
            for( int k = 0; k < 2; ++k ) { // links
                const char *t = k ? brand : year; if( !t[0] ) continue;
                int hover = menu_inside(px, py-1, menu_width(menu_fit(t, w)), 10) && !num_options;
                menu_print(px, py, hover ? menu_white() : menu_gray(), menu_fit(t, w));
                if( hover ) { mouse_cursor(2); menu_line(k ? "More games of this company." : "More games of this year."); tigrFill(ui, px, py+8, menu_width(menu_fit(t, w)), 1, ui_ff); if( menu.click ) { games_go(TAB_ALL, 0, t); break; } }
                py += 9;
            }
            if( G.selected < G.num && !G.dirty ) {
                py = menu_wrap(px, py, w, menu_gray(), zx_text(it->entry, ZX_GENRE), 1);
                py = menu_wrap(px, py, w, menu_gray(), zx_text(it->entry, ZX_MODEL), 1) + 5;
                const char *d = strstr(it->entry, "\n/"); char extras[128] = "";
                static const char *what[][2] = { {"|31|","map"},{"|74|","cheats"},{"|23|","music"},{"|28|","instructions"} };
                for( int k = 0; k < 4 && d; ++k ) if( strstr(d, what[k][0]) ) strcat(extras, extras[0] ? ", " : ""), strcat(extras, what[k][1]);
                if( extras[0] ) py = menu_wrap(px, py, w, menu_gray(), va("With %s.", extras), 1) + 5;
                if( py < H - 14 ) {
                    int hover = menu_inside(px, py-2, 60, 12) && !num_options;
                    if( hover ) { tigrFill(ui, px-3, py-3, 64, 14, ui_ff); mouse_cursor(2); menu_line("Map, cheats, versions and more."); if( menu.click ) menu_game_info(it->id); }
                    menu_print(px, py, hover ? menu_black() : menu_white(), "\xe2\x86\x92 Info");
                }
            }
        }
        else {
            py = menu_wrap(px, py + 2, w, menu_white(), games_title(it), 1) + 5;
            menu_wrap(px, py, w, menu_gray(), it->folder ? "Folder" : it->file, 1);
        }
    }
}
static void games_rename() { // local files only
    if( menu_page() != PG_GAMES || G.tab != TAB_FILES || G.selected >= G.num || G.list[G.selected].folder ) return;
    int i = G.list[G.selected].alias;
    const char *title = games_basename(games[i]), *name = prompt("Rename", "Rename file to...", title);
    if( !name || !name[0] || !strcmp(name, title) || strchr(name, '/') || strchr(name, '\\') ) return;
    char *src = va("%s", games[i]), *dst = va("%.*s%s", (int)(title - games[i]), games[i], name);
    if( rename(src, dst) ) { menu_tell("Could not rename it."); return; }
    rename(va("%s.db", src), va("%s.db", dst));
    free(games[i]), games[i] = strdup(dst), G.dirty = 1;
}

// ----------------------------------------------------------------------------
// info of a game

enum { FETCH_NONE, FETCH_TEXT, FETCH_MAP, FETCH_COVER, FETCH_SCREEN, FETCH_TUNES, FETCH_TRACKS, FETCH_CHEATS, FETCH_PLAY };

static zxdb menu_game; // game being displayed. not always the one that is loaded
static struct { char kind[16], name[128], what[96], model[10]; int slot, rank, other; } versions[64]; // other: side B, tape 2...
static int num_versions;

static char menu_play_id[32]; // "#id" or "#id#slot"

static void menu_versions_find() {
    num_versions = 0;
    for( int slot = 0; menu_game.tok && slot < countof(menu_game.downloads) && menu_game.downloads[slot] && num_versions < countof(versions); ++slot ) {
        const char *url = zxdb_url(menu_game, va("%d", slot)); if( !url ) continue;
        const char *base = strrchr(url, '/') ? strrchr(url, '/') + 1 : url;
        // game images only: no wav/mp3/ay/html/pdf/txt/pok. for .rzx see replays_find(). neither .szx, .slt, microdrives or other disk interfaces, yet
        static const char *exts[] = { ".tap.zip",".tzx.zip",".pzx.zip",".dsk.zip",".trd.zip",".scl.zip",".fdi.zip",".mgt.zip",".sna.zip",".z80.zip",".rom.zip" };
        int e = 0; while( e < countof(exts) && !strendi(base, exts[e]) ) ++e;
        if( e == countof(exts) || strstri(base, "(MasterTape)") || strstri(base, "(MasterDisk)") ) continue;
        snprintf(versions[num_versions].kind, sizeof(versions[0].kind), "%s %.4s", e < 3 ? "Tape" : e < 8 ? "Disk" : e < 10 ? "Snapshot" : "Cartridge", exts[e]);
        snprintf(versions[num_versions].name, sizeof(versions[0].name), "%.*s", (int)strlen(base) - 4, menu_clean(base));
        snprintf(versions[num_versions].model, sizeof(versions[0].model), "%s", strstr(base, "Pentagon") || (e >= 4 && e <= 6) ? "Pentagon" : e == 3 ? "+3" : strstr(base, "128") ? "128K" : strstr(base, "48") ? "48K" : strstr(base, "16K") ? "16K" : "");
        // what makes it different is in last parentheses: Myth-HistoryInTheMaking(MCMSoftwareSA)(SideA).dsk
        char *w = versions[num_versions].what; w[0] = 0;
        for( const char *p = base + strlen(base); --p > base; ) if( *p == '(' || *p == '[' ) {
            int n = strcspn(p+1, ")]");
            if( strlen(w) + n + 3 < sizeof(versions[0].what) ) sprintf(w + strlen(w), "%s%.*s", w[0] ? ", " : "", n, p+1);
        }
        // best ones first: 128K, then 48K, then clones. and .dsk, .tap, .pzx, .tzx, then anything else
        const char *model = versions[num_versions].model; static const int order[] = { 1, 3, 2, 0, 5, 6, 7, 4, 9, 10, 8 };
        versions[num_versions].rank = (!strcmp(model, "128K") || !strcmp(model, "+3") ? 0 : !strcmp(model, "Pentagon") ? 2 : 1) * 1000 + order[e] * 10 + !strstr(url, "ugfix");
        versions[num_versions].other = 0;
        versions[num_versions++].slot = slot;
    }
    for( int i = 1; i < num_versions; ++i ) for( int j = i; j > 0 && versions[j-1].rank > versions[j].rank; --j ) { // stable
        static byte t[sizeof(versions[0])]; memcpy(t, &versions[j], sizeof(t)), versions[j] = versions[j-1], memcpy(&versions[j-1], t, sizeof(t));
    }
    for( int i = 0; i < num_versions; ++i ) for( int j = 0; j < num_versions; ++j )
        if( i != j && is_other_side(versions[i].name, versions[j].name) && strcmpi(versions[i].name, versions[j].name) > 0 ) versions[i].other = 1;
}
// .rzx: somebody else playing the game, from start to end most of the times
static struct { int slot; char name[96]; } replays[8]; static int num_replays;

static void replays_find() {
    num_replays = 0;
    for( int slot = 0; menu_game.tok && slot < countof(menu_game.downloads) && menu_game.downloads[slot] && num_replays < countof(replays); ++slot ) {
        const char *d = menu_game.downloads[slot], *bar = strchr(d, '|'), *type = bar ? strchr(bar + 1, '|') : 0;
        if( !type || atoi(type + 1) != 63 ) continue;
        const char *base = bar; while( base > d && base[-1] != '/' ) --base;
        const char *dot = memchr(base, '.', bar - base); if( !dot ) dot = bar;
        snprintf(replays[num_replays].name, sizeof(replays[0].name), "%s", menu_clean(va("%.*s", (int)(dot - base), base)));
        replays[num_replays++].slot = slot;
    }
}
static int replay_now(int i) { // is this one running?
    const char *id = va("#%s#%d", menu_game.ids[0], replays[i].slot); int n = strlen(id);
    return rzx.mode == RZX_PLAYBACK && ZX_MEDIA && !strncmp(ZX_MEDIA, id, n) && !isdigit((byte)ZX_MEDIA[n]);
}
static void menu_game_set(const char *id) { // "123"
    if( menu_game.tok && !strcmp(menu_game.ids[0], id) ) return;
    if( menu_game.tok ) menu_game = zxdb_free(menu_game);
    menu_game = zxdb_search(va("#%s", id), 0);
    menu_versions_find();
    replays_find();
}
static void menu_game_info(int id) { menu_game_set(va("%d", id)); menu_push(PG_GAME); }
static void menu_game_loaded() { if( ZXDB.ids[0] ) menu_game_set(ZXDB.ids[0]); else if( menu_game.tok ) menu_game = zxdb_free(menu_game), num_versions = num_replays = 0; }
static int menu_game_is_loaded() { return menu_game.tok && ZXDB.ids[0] && !strcmp(ZXDB.ids[0], menu_game.ids[0]); }
static const char *menu_media_title() { // of whatever is loaded
    if( ZXDB.ids[0] ) return menu_clean(ZXDB.ids[2]);
    char *s = va("%s", ZX_MEDIA && ZX_MEDIA[0] ? ZX_MEDIA : "");
    if( strrchr(s, '@') && !strpbrk(strrchr(s, '@'), "/\\.") ) *strrchr(s, '@') = 0;
    return games_file_title(s);
}

// downloads: a job gets the files in background, and then menu_fetch_now() does something with them. user can go on, or cancel it with ESC
static zx_job *menu_job; static uint64_t menu_job_from; static int menu_job_page;

static int menu_fetch_cancel() { // returns 0 if there was nothing to cancel
    if( !menu.fetch ) return 0;
    if( menu_job ) zx_job_end(menu_job), menu_job = 0;
    menu.fetch = 0, menu.told[0] = 0;
    return 1;
}
// pictures: a game may have many covers, screens and maps
static struct { int slot; char name[96]; } pictures[64]; static int num_pictures, picture, picture_want, pictures_what;

static int pictures_find(int what, int fill) { // returns how many of them. best one goes first
    static const int types[][4] = { [FETCH_COVER] = {5,6,7}, [FETCH_SCREEN] = {1,2}, [FETCH_MAP] = {31,-31} }; // 31: colorful .png maps first, else scanned ones
    static const char *exts[] = { ".png",".jpg",".jpeg",".gif",".bmp",".scr",".mlt",".mc",".ifl" };
    int n = 0;
    for( int k = 0; menu_game.tok && k < 4 && types[what][k]; ++k )
    for( int slot = 0; slot < countof(menu_game.downloads) && menu_game.downloads[slot] && n < countof(pictures); ++slot ) {
        const char *d = menu_game.downloads[slot], *bar = strchr(d, '|'), *type = bar ? strchr(bar + 1, '|') : 0;
        if( !type || atoi(type + 1) != abs(types[what][k]) ) continue;
        const char *url = va("%.*s", (int)(bar - d), d);
        int e = 0; while( e < countof(exts) && !strendi(url, exts[e]) ) ++e; if( e == countof(exts) ) continue;
        if( what == FETCH_MAP && (e == 0) != (types[what][k] > 0) ) continue;
        if( fill ) {
            const char *base = strrchr(url, '/') ? strrchr(url, '/') + 1 : url;
            pictures[n].slot = slot, snprintf(pictures[n].name, sizeof(pictures[n].name), "%.*s", (int)(strrchr(base, '.') - base), menu_clean(base));
        }
        ++n;
    }
    if( fill ) num_pictures = n, pictures_what = what;
    return n;
}
static int is_picture(int what) { return what == FETCH_MAP || what == FETCH_COVER || what == FETCH_SCREEN; }

static const char *menu_fetch_url(int what) { // of current game
    if( is_picture(what) ) return pictures_what == what && picture_want < num_pictures ? zxdb_url(menu_game, va("%d", pictures[picture_want].slot)) : NULL;
    static const char *names[] = { [FETCH_TEXT] = "instructions", [FETCH_TUNES] = "ay", [FETCH_TRACKS] = "mp3", [FETCH_CHEATS] = "pok" };
    return zxdb_url(menu_game, names[what]);
}
static void menu_fetch_(int what) {
    menu_fetch_cancel();
    const char *url = 0, *more = 0; zxdb z = menu_game;
    if( what == FETCH_PLAY ) {
        zxdb *handle = zxdb_handle2(menu_play_id, NULL);
        if( handle && handle->tok ) z = *handle, url = zxdb_url2(menu_play_id);
        if( !strcmp(menu_play_id, "#4424") ) more = zxdb_url2("#4424#10"); // rom of shadow of the unicorn. see: 'ZXDB' command
    }
    else if( menu_game.tok ) url = menu_fetch_url(what), more = what == FETCH_TUNES ? zxdb_url(menu_game, "screen") : NULL;
    if( !url ) { menu_tell(what == FETCH_PLAY ? "Nothing to download. Its owners may have denied it." : "There is none for this game."); return; }
    menu.fetch = what, menu_job = zx_job_new(z, url, more), menu_job_from = time_ns(), menu_job_page = menu_page();
}
static void menu_fetch(int what) {
    if( is_picture(what) ) pictures_find(what, 1), picture_want = 0;
    menu_fetch_(what);
}
static void menu_fetch_picture(int i) { if( i != picture || menu.fetch ) picture_want = i, menu_fetch_(pictures_what); }
static void menu_fetch_now(int what);
static void menu_fetch_frame() {
    if( !menu.fetch ) return;
    if( menu_page() != menu_job_page ) { menu_fetch_cancel(); return; } // user is somewhere else
    if( zx_job_done(menu_job) ) {
        int what = menu.fetch, status = menu_job->status;
        menu_fetch_cancel();
        if( status == FETCHED_OK ) menu_fetch_now(what);
        else menu_tell(status == FETCHED_MISSING ? "It is not in the server." : status == FETCHED_REFUSED ? "The server says no. Try again later." : "No answer from the server. Try later.");
        return;
    }
    uint64_t ms = (time_ns() - menu_job_from) / 1000000;
    if( ms > 250 ) menu_tell(va("Downloading%.*s  ESC cancels", (int)(ms / 300 % 4), "..."));
}

static const char *menu_text_title; static char *menu_text; static char **menu_lines; static int num_menu_lines;
static Tigr *menu_image; static const char *menu_image_title;

static void menu_text_set(const char *title, const char *text, int cols) { // word wrap
    if( menu_text ) free(menu_text); menu_text = calloc(1, strlen(text) * 2 + 16);
    // texts were wrapped at 80 columns or so. join lines from same paragraph, but keep tables and lists as they are
    int longest = 0; for( const char *p = text; *p; p += strcspn(p, "\n"), p += *p == '\n' ) { int n = strcspn(p, "\r\n"); if( n > longest && n < 200 ) longest = n; }
    char *o = menu_text;
    for( const char *p = text; *p; ) {
        int n = strcspn(p, "\r\n"); while( n && p[n-1] == ' ' ) --n;
        for( int i = 0; i < n; ++i ) { byte c = p[i]; *o++ = c == '~' ? '-' : c < 32 ? ' ' : c; }
        int table = 0; for( int i = 1; i + 2 < n; ++i ) if( p[i] == ' ' && p[i+1] == ' ' && p[i+2] == ' ' && i > 2 ) table = 1;
        int joined = n > cols && n > longest * 6 / 10 && !table;
        p += strcspn(p, "\r\n"); if( *p == '\r' ) ++p; if( *p == '\n' ) ++p;
        *o++ = joined && *p > 32 && *p != '-' && *p != '*' ? ' ' : '\n';
    }
    *o = 0;
    num_menu_lines = 0;
    for( char *p = menu_text; *p; ) {
        int n = 0, cut = 0, px = 0;
        while( p[n] && p[n] != '\n' ) { if( p[n] == ' ' && px ) cut = n; if( px == cols ) { if( cut ) n = cut; break; } ++px, ++n; while( (p[n] & 0xc0) == 0x80 ) ++n; }
        menu_lines = realloc(menu_lines, (num_menu_lines + 1) * sizeof(char*)); menu_lines[num_menu_lines++] = p;
        p += n;
        if( *p ) { *p++ = 0; } // replaces a space or a line feed
    }
    menu_text_title = title;
}
static int menu_image_set(const char *title, const char *data, int len) {
    unsigned w = 256, h = 192; rgba *pix = 0;
    if( ui_image_info(data, len, &w, &h) ) pix = ui_image(data, len, w, h, 0);
    else if( len == 6912 || len == 6912+64 || len == 6144+768*4 || len == 6144+768*8 ) pix = thumbnail((const byte*)data, len, 1, 0);
    if( !pix ) return 0;
    if( menu_image ) tigrFree(menu_image); menu_image = tigrBitmap(w, h);
    memcpy(menu_image->pix, pix, w * h * 4); free(pix);
    menu_image_title = title;
    tigrRenderInitMap();
    return 1;
}

static struct { char *name, *data; int len; } tracks[64]; static int num_tracks; static char tracks_of[16]; static int track_playing = -1;
static void tracks_add(const char *name, void *data, int len) {
    if( num_tracks == countof(tracks) ) { free(data); return; }
    tracks[num_tracks].name = strdup(menu_clean(name)), tracks[num_tracks].data = data, tracks[num_tracks++].len = len;
}

static void menu_play(const char *id, int model) { snprintf(menu_play_id, sizeof(menu_play_id), "%s", id), menu_model = model, menu_fetch(FETCH_PLAY); }

static void menu_fetch_now(int what) {
    if( what == FETCH_PLAY ) { cmdkey = 'ZXDB', cmdarg = menu_play_id; return; }
    if( !menu_game.tok ) return;
    const char *url = menu_fetch_url(what); if( !url ) return;
    int len = 0, ok = 0; char *data = zxdb_download(menu_game, url, &len);
    if( !data || !len ) { menu_tell("Could not download it."); free(data); return; }

    if( what == FETCH_TEXT || what == FETCH_CHEATS ) {
        zxdb_unpack2(&data, &len); // needed sometimes. see: IndianaJonesAndTheLastCrusade
        data = realloc(data, len + 1), data[len] = 0; // both of them are text
    }
    if( what == FETCH_TEXT ) {
        menu_text_set("Instructions", as_utf8(data), (_320 - 44) / MENU_CHR), ok = 1;
        menu_push(PG_TEXT);
    }
    if( what == FETCH_MAP || what == FETCH_COVER || what == FETCH_SCREEN ) {
        ok = menu_image_set(what == FETCH_MAP ? "Map" : what == FETCH_COVER ? "Cassette cover" : "Loading screen", data, len);
        if( ok ) picture = picture_want, menu_push(PG_IMAGE);
    }
    if( what == FETCH_TUNES ) { // replaces what is running. use loading screen as a background
        int scrlen = 0; char *scr = zxdb_download(menu_game, zxdb_url(menu_game, "screen"), &scrlen);
        zxdb_unpack2(&data, &len);
        loadbin(data, len, false), ok = 1;
        if( scr && scrlen == 6912 ) memcpy(VRAM, scr, scrlen);
        free(scr);
        menu_close();
    }
    if( what == FETCH_CHEATS ) ok = pok_load((const byte*)data, len); // see: menu_cheats()
    if( what == FETCH_TRACKS ) {
        for( int i = 0; i < num_tracks; ++i ) if( i != track_playing ) free(tracks[i].name), free(tracks[i].data);
        num_tracks = 0, track_playing = -1, cmdkey = 'MP3M';
        if( len > 2 && data[0] == 'P' && data[1] == 'K' ) {
            writefile(".Spectral/$$mp3.zip", data, len);
            for( zip *z = zip_open(".Spectral/$$mp3.zip", "rb"); z; zip_close(z), z = 0 )
            for( int i = 0; i < zip_count(z); ++i ) if( strendi(zip_name(z,i), ".mp3") ) tracks_add(games_basename(zip_name(z,i)), zip_extract(z,i), zip_size(z,i));
            unlink(".Spectral/$$mp3.zip");
        }
        else tracks_add(games_basename(url), data, len), data = 0;
        snprintf(tracks_of, sizeof(tracks_of), "%s", menu_game.ids[0]);
        ok = num_tracks > 0; if( ok ) menu_push(PG_TRACKS);
    }
    menu.told[0] = 0;
    if( !ok ) menu_tell("Cannot read it.");
    free(data);
}
static void menu_show(int what) { // from function keys: show or hide something of current game
    int pg = menu_page();
    if( (what == FETCH_TEXT && pg == PG_TEXT) || (what == FETCH_MAP && pg == PG_IMAGE) ) { menu_back(); return; }
    if( !browser || !menu_game.tok ) menu_game_loaded();
    if( !menu_game.tok ) { menu_tell(ZX_MEDIA && ZX_MEDIA[0] ? "Only for games of the online catalog." : "Load a game first."); return; }
    menu_fetch(what);
}

// ----------------------------------------------------------------------------
// cheats

static struct { char *name, *poke; int on; short old[128]; } cheats[64]; static int num_cheats; static char *cheats_of;

static int cheats_on() { int n = 0; for( int i = 0; i < num_cheats; ++i ) n += cheats[i].on; return n; }
static void cheats_forget() { for( int i = 0; i < num_cheats; ++i ) cheats[i].on = 0; } // machine was reset
static void menu_cheats(int count, char **names, char **pokes) { // zx_host.cheats
    for( int i = 0; i < num_cheats; ++i ) free(cheats[i].name), free(cheats[i].poke);
    memset(cheats, 0, sizeof(cheats)), num_cheats = 0;
    for( int i = 0; i < count && i < countof(cheats); ++i ) cheats[num_cheats].name = strdup(menu_clean(names[i])), cheats[num_cheats++].poke = strdup(pokes[i]);
    if( cheats_of ) free(cheats_of); cheats_of = strdup(ZX_MEDIA ? ZX_MEDIA : "");
    menu_push(PG_CHEATS);
}
static void cheat_set(int i, int on) { // off: puts back whatever was in memory
    const char *p = cheats[i].poke;
    for( int k = 0; *p && k < countof(cheats[0].old); ++k ) {
        while( *p && !isdigit((byte)*p) ) ++p;
        int bank, addr, value, defaults;
        if( sscanf(p, "%d,%d,%d,%d", &bank, &addr, &value, &defaults) != 4 ) break;
        while( *p && *p != ':' ) ++p;
        addr &= 0xffff;
        if( on && value == 256 ) {
            const char *s = prompt("Cheat", cheats[i].name, va("%d", defaults));
            if( !s || !s[0] ) { if( !k ) return; value = defaults; } else value = atoi(s);
        }
        byte *at = bank & 8 ? &MEMw[addr >> 14][addr & 0x3fff] : &RAM_BANK(bank & 7)[addr & 0x3fff];
        if( on ) cheats[i].old[k] = *at, *at = (byte)value;
        else *at = (byte)cheats[i].old[k];
    }
    cheats[i].on = on;
}
static void menu_page_cheats() {
    menu_begin("Cheats");
    for( int i = 0; i < num_cheats; ++i ) {
        int ask = !!strstr(cheats[i].poke, ",256,");
        if( menu_row(cheats[i].on ? IC_OK : IC_BOX, cheats[i].name, cheats[i].on ? "On" : ask ? "Type it" : "Off", va("%s|ENTER Change", menu_fit(cheats[i].name, 200))) ) cheat_set(i, !cheats[i].on);
    }
    if( num_cheats ) menu_rule();
    if( menu_row(IC_BACK, "All off", NULL, "Undoes all of them.|ENTER Undo") ) for( int i = num_cheats; i-- > 0; ) if( cheats[i].on ) cheat_set(i, 0);
    menu_end();
}

// ----------------------------------------------------------------------------
// viewers

static void menu_page_text() {
    int rows = (menu_height() - 16) / 10, last = num_menu_lines - rows + 1; if( last < 0 ) last = 0;
    int *at = &menu.scroll[PG_TEXT];
    menu_full(NULL);
    *at += menu.down - menu.up + (menu.pgdn + menu.space - menu.pgup) * (rows - 2);
    if( menu.wheel ) *at -= menu.wheel > 0 ? 3 : -3;
    if( menu.home ) *at = 0; if( menu.end ) *at = last;
    *at = CLAMP(*at, 0, last);
    for( int i = 0; i < rows && *at + i < num_menu_lines; ++i ) menu_print(MENU_X + 4, 12 + i * 10, menu_white(), menu_lines[*at + i]);
    if( last ) {
        int h = menu_height() - 24, len = h * rows / (num_menu_lines + 1), y = 12 + (h - len) * *at / last;
        static int grab; if( menu.press && menu.mx > _320 - 16 ) grab = 1; if( !menu.lb ) grab = 0;
        if( grab ) *at = CLAMP((menu.my - 12 - len/2) * last / (h - len + !(h - len)), 0, last);
        tigrFill(ui, _320 - 9, 12, 3, h, menu_mix(25)), tigrFill(ui, _320 - 9, y, 3, len, ui_ff);
    }
    menu_line(va("%s, page %d of %d|" "\xe2\x86\x91\xe2\x86\x93" " Scroll  ESC Back", menu_text_title, *at >= last ? (last + rows - 3) / (rows - 2) + 1 : *at / (rows - 2) + 1, (last + rows - 3) / (rows - 2) + 1));
}
static void menu_page_image() {
    menu_full(NULL);
    if( !menu_image ) return;
    int step = 12, busy = num_options || menu.my >= menu_height() || menu.my < 0;

    // which one. TAB goes to next one
    int over = -1, size = 18, cols = (_320 - 8) / size;
    if( num_pictures > 1 && !num_options ) {
        for( int i = 0; i < num_pictures; ++i ) if( menu_inside(4 + i % cols * size, 4 + i / cols * 16, size, 16) ) over = i;
        if( over >= 0 && menu.click ) menu_fetch_picture(over);
        if( menu.tab ) menu_fetch_picture(((menu.fetch ? picture_want : picture) + (key_held(TK_SHIFT) ? num_pictures - 1 : 1)) % num_pictures);
    }

    tigrRenderMapMove((menu.right - menu.left) * step, (menu.down - menu.up) * step, menu.pgup | menu.enter ? 1.5f : menu.pgdn | menu.del ? 1/1.5f : 1);
    if( over >= 0 ) tigrRenderMap(ui, menu_image, -100, -100, 0, 0); else
    tigrRenderMap(ui, menu_image, menu.mx, menu.my, busy ? 0 : menu.lb, busy ? 0 : menu.wheel);
    if( !busy ) mouse_cursor(over >= 0 ? 2 : 0);

    if( num_pictures > 1 ) for( int i = 0; i < num_pictures; ++i ) {
        int x = 4 + i % cols * size, y = 4 + i / cols * 16, on = i == (menu.fetch ? picture_want : picture); const char *t = va("%d", i + 1);
        tigrFill(ui, x, y, size - 1, 15, on || i == over ? ui_ff : ui_00); if( i == over && !on ) tigrFill(ui, x + 1, y + 1, size - 3, 13, menu_mix(30));
        menu_print(x + (size - menu_width(t)) / 2, y + 4, on ? menu_black() : menu_white(), t);
    }
    int i = over >= 0 ? over : picture, room = (_320 - 170) / MENU_CHR - 16, len = strlen(pictures[i].name); // what makes them different is at the end
    menu_line(num_pictures > 1 ? va("%s %d of %d, %s%s|TAB Next  ESC Back", menu_image_title, i + 1, num_pictures, len > room ? IC_MORE : "", pictures[i].name + (len > room ? len - room : 0)) : va("%s|Wheel Zoom  Drag Move  ESC Back", menu_image_title));
}
static void menu_page_tracks() {
    menu_begin("Bonus tracks");
    if( track_playing >= 0 && !play_findvoice('mp3') ) track_playing = -1;
    for( int i = 0; i < num_tracks; ++i )
        if( menu_row(i == track_playing ? IC_NOTE : IC_PLAY, tracks[i].name, NULL, va("%s|ENTER Play", menu_fit(tracks[i].name, 270))) ) cmdkey = 'MP3P', cmdarg = va("%p %d", tracks[track_playing = i].data, tracks[i].len);
    menu_rule();
    if( menu_row(IC_STOP, "Silence", NULL, "Stops the music.|ENTER Stop") ) cmdkey = 'MP3M', track_playing = -1;
    menu_end();
}

// ----------------------------------------------------------------------------

// a game may be in many tapes and disks: ask which one. best one is on top, and already selected
static int choose_model;

static void menu_choose(const char *id, int model) { // "123"
    menu_game_set(id);
    int n = 0; for( int i = 0; i < num_versions; ++i ) n += !versions[i].other;
    if( n < 2 || !strcmp(id, "4424") ) { menu_play(va("#%s", id), model); return; }
    choose_model = model;
    menu_push(PG_CHOOSE); menu.slide = 0; // it goes on top of current page
}
static const char *versions_icon(int i) { return versions[i].kind[0] == 'T' ? IC_FF : versions[i].kind[0] == 'D' ? DISK_STR : versions[i].kind[0] == 'S' ? SNAP_STR : IC_MACHINE; }

static void menu_page_choose() {
    int list[countof(versions)], n = 0; for( int i = 0; i < num_versions; ++i ) if( !versions[i].other ) list[n++] = i;

    if( menu.depth > 1 && !menu.preview ) { // page below, dimmed
        Tigr *below = menu_layer(0, menu.stack[menu.depth-2], menu.depth - 1, 2);
        for( int i = 0; i < ui->w * menu_height(); ++i ) if( below->pix[i].a ) {
            TPixel p = below->pix[i];
            ui->pix[i] = tigrRGB((p.r + ui_00.r * 2) / 3, (p.g + ui_00.g * 2) / 3, (p.b + ui_00.b * 2) / 3);
        }
    }

    enum { ROW = 17, HEAD = 36 };
    int H = menu_height(), rows = (H - HEAD - 24) / ROW; if( rows > n ) rows = n;
    int w = _320 - 40 < 380 ? _320 - 40 : 380, h = HEAD + rows * ROW + 6, x = (_320 - w) / 2, y = (H - h) / 2;
    int pg = menu.page = menu_page(), *s = &menu.sel[pg], *top = &menu.scroll[pg];
    if( menu.click && !menu_inside(x, y, w, h) && menu.my < H && menu.my >= 0 && !num_options ) { menu.click = 0; menu_back(); return; }
    if( menu.wheel ) *top += menu.wheel > 0 ? -1 : 1;
    int old = *s; menu_grid_keys(1, n);
    if( *s != old ) { if( *top > *s ) *top = *s; if( *top < *s - rows + 1 ) *top = *s - rows + 1; }
    *top = CLAMP(*top, 0, n - rows);

    tigrFill(ui, x - 1, y - 1, w + 2, h + 2, ui_ff);
    tigrFill(ui, x, y, w, h, ui_00);
    menu_print(x + 10, y + 9, menu_white(), menu_fit(menu_clean(menu_game.ids[2]), w - 20));
    menu_print(x + 10, y + 21, menu_gray(), "Which one? Best one is on top.");
    for( int r = 0; r < rows; ++r ) {
        int k = *top + r, i = list[k];
        int chosen = menu_button(k, x + 6, y + HEAD + r * ROW, w - (n > rows ? 18 : 12), ROW, va("  %s%s%s", versions[i].kind, "  ", versions[i].what[0] ? versions[i].what : versions[i].name), versions[i].model[0] ? versions[i].model : NULL);
        menu_print(x + 10, y + HEAD + r * ROW + 5, menu_selected(k) ? menu_black() : menu_white(), versions_icon(i));
        if( chosen ) { menu_play(va("#%s#%d", menu_game.ids[0], versions[i].slot), choose_model); return; }
    }
    if( n > rows ) { int bar = rows * ROW, len = bar * rows / n; tigrFill(ui, x + w - 7, y + HEAD + (bar - len) * *top / (n - rows), 2, len, ui_ff); }
    if( !menu.preview ) menu_line(va("%s|ENTER Load  ESC Back", versions[list[CLAMP(*s, 0, n - 1)]].name));
}

static void menu_page_versions() {
    static const char *names[] = { "Best one", "16K", "48K", "128K", "+2", "+2A", "+3", "Pentagon" }; static const int models[] = { 0, 16, 48, 128, 200, 210, 300, 129 }; static int model;
    menu_begin("Versions");
    menu_note(menu_fit(menu_game.tok ? menu_clean(menu_game.ids[2]) : "", MENU_W - 30));
    int shown = -1;
    for( int i = 0; i < num_versions; ++i ) {
        const char *id = va("#%s#%d", menu_game.ids[0], versions[i].slot);
        int now = ZX_MEDIA && !strncmp(ZX_MEDIA, id, strlen(id)) && !isdigit((byte)ZX_MEDIA[strlen(id)]), row = menu.row;
        const char *icon = now ? IC_OK : versions_icon(i);
        if( menu_row(icon, va("%s%s%s", versions[i].kind, versions[i].what[0] ? ", " : "", versions[i].what), versions[i].model, now ? "Loaded now.|ENTER Load again" : "Load this one.|ENTER Load") )
            menu_play(va("#%s#%d", menu_game.ids[0], versions[i].slot), models[model]);
        if( menu.sel[PG_VERSIONS] == row ) shown = i;
    }
    if( !num_versions ) menu_note("Nothing that can be loaded. Its owners may have denied distribution.");
    menu_rule();
    menu_pick(IC_MACHINE, "Machine", &model, countof(names), names, "ZX Spectrum model to load it in.");
    menu_end();
    menu_side();
    int len; const char *pix = menu_game.tok ? zxdb_screen_async(va("#%s", menu_game.ids[0]), &len, 1) : NULL;
    if( pix ) menu_blit(MENU_W + 16, menu_side_y, (const rgba*)pix, 128, 96);
    menu_side_y += 104;
    if( shown >= 0 ) menu_side_text(menu_gray(), versions[shown].name);
}

static void menu_page_replays() {
    menu_begin("Replays");
    menu_note(menu_fit(menu_game.tok ? menu_clean(menu_game.ids[2]) : "", MENU_W - 30));
    for( int i = 0; i < num_replays; ++i )
        if( menu_row(replay_now(i) ? IC_OK : IC_PLAY, replays[i].name, NULL, "RZX recording. It replaces what is running.|ENTER Watch") ) menu_play(va("#%s#%d", menu_game.ids[0], replays[i].slot), 0);
    menu_end();
}

static int menu_find(int x, int y, const char *text, const char *key, const char *value) { // text is a link to the games that share the value. returns 1 if clicked
    int w = menu_width(text), hover = menu_inside(x, y - 1, w, 11) && !num_options;
    menu_print(x, y, menu_white(), text);
    tigrFill(ui, x, y + 9, w, 1, hover ? ui_ff : menu_mix(30));
    if( !hover ) return 0;
    mouse_cursor(2); menu_line(va("More games: %s", menu_clean(value)));
    if( !menu.click ) return 0;
    char find[64]; snprintf(find, sizeof(find), "%s%s", key, value); for( char *c = find; *key && *c; ++c ) *c = games_lower((byte)*c);
    menu.click = 0, games_go(TAB_ALL, 0, find), menu_open(PG_GAMES);
    return 1;
}
static void menu_fact(const char *name, const char *value, const char *link) { // link: NULL if it is not one, or the key to search with
    if( !value || !value[0] || menu_side_y > menu_height() - 12 ) return;
    int x = MENU_W + 58, y = menu_side_y, w = _320 - 6 - x;
    menu_print(MENU_W + 16, y, menu_gray(), name);
    if( link ) { menu_side_y += 11; menu_find(x, y, menu_fit(value, w), link, value); }
    else menu_side_y = menu_wrap(x, y, w, menu_white(), value, 1) + 2;
}
static void menu_fact_links(const char *name, const char *key, const char *values, const char *separators) { // each value is a link
    if( !values || !values[0] || menu_side_y > menu_height() - 12 ) return;
    int left = MENU_W + 58, right = _320 - 6, x = left;
    menu_print(MENU_W + 16, menu_side_y, menu_gray(), name);
    for( const char *t = values; *t; ) {
        t += strspn(t, separators); while( *t == ' ' ) ++t;
        int n = strcspn(t, separators); if( !n ) break;
        const char *value = menu_fit(menu_clean(va("%.*s", n, t)), right - left); int w = menu_width(value);
        if( x > left && x + w > right ) { x = left, menu_side_y += 11; if( menu_side_y > menu_height() - 12 ) return; }
        if( menu_find(x, menu_side_y, value, key, va("%.*s", n, t)) ) return;
        x += w + 9, t += n;
    }
    menu_side_y += 13;
}
static void menu_fact_team() { // a line for each one: "Paul Owens (Sensible Software), Code". people and companies are links
    int left = MENU_W + 58, right = _320 - 6;
    for( int i = 0; i < countof(menu_game.authors) && menu_game.authors[i]; ++i ) {
        const char *a = menu_game.authors[i];
        const char *role = *a == 'C' ? "Code" : *a == 'D' ? "Design" : *a == 'G' ? "Graphics" : *a == 'A' ? "Inlay" : *a == 'V' ? "Levels" : *a == 'S' ? "Screen" : *a == 'T' ? "Translation" : *a == 'M' ? "Music" : *a == 'X' ? "Sound" : *a == 'W' ? "Story" : "";
        if( menu_side_y > menu_height() - 12 ) return;
        if( !i ) menu_print(MENU_W + 16, menu_side_y, menu_gray(), "Team");
        char who[128]; snprintf(who, sizeof(who), "%s", a + 1); int n = strlen(who);
        char *firm = n && who[n-1] == ')' ? strchr(who, '(') : NULL; if( firm ) who[n-1] = 0, *firm++ = 0;
        n = strlen(who); while( n && who[n-1] == ' ' ) who[--n] = 0;

        int x = left;
        const char *t = menu_fit(menu_clean(who), right - x);
        if( who[0] ) { if( menu_find(x, menu_side_y, t, "author:", who) ) return; x += menu_width(t) + MENU_CHR; }
        if( firm && firm[0] ) {
            t = menu_fit(menu_clean(firm), right - left);
            if( x > left && x + menu_width(t) > right ) { x = left, menu_side_y += 11; if( menu_side_y > menu_height() - 12 ) return; }
            if( menu_find(x, menu_side_y, t, "author:", firm) ) return;
            x += menu_width(t) + MENU_CHR;
        }
        if( role[0] && x + menu_width(role) <= right ) menu_print(x, menu_side_y, menu_gray(), role);
        menu_side_y += 11;
    }
}
static void menu_page_game() {
    int loaded = menu_game_is_loaded(), db = !!menu_game.tok;
    menu_begin(db ? menu_clean(menu_game.ids[2]) : menu_media_title());
    int saved = db && !loaded && saves_of(menu_game.ids[0]);
    #define HAS_(x) (db && zxdb_url(menu_game, x))
    #define PICTURES_(x) (pictures_find(x, 0) > 1 ? va("%d", pictures_find(x, 0)) : NULL)
    if( db && !HAS_("play") ) menu_row_(ROW_OFF, IC_PLAY, "Play", "Not available", -1, "ZXDB knows about it, but nobody shares its tape or disk.");
    else
    if( db ) { if( menu_row(IC_PLAY, "Play", loaded ? "Loaded" : NULL, loaded ? "Again, from the start.|ENTER Play" : "If there are many versions, it asks.|ENTER Play") ) menu_choose(va("%s", menu_game.ids[0]), 0); }
    int watching = rzx.mode == RZX_PLAYBACK && (loaded || !db);
    if( watching ) { if( menu_row(JOYSTICK_STR, "Play from here", "Replay", "Stops the replay. Your turn.|ENTER Play") ) RZX_stop(), menu_close(); }
    if( num_replays && !lobby_playing_together() ) {
        int many = num_replays > 1;
        if( menu_row(IC_TV, "Watch a replay", many ? va("%d", num_replays) : NULL, "RZX: see how others play it.|ENTER Watch") ) { if( many ) menu_push(PG_REPLAYS); else menu_play(va("#%s#%d", menu_game.ids[0], replays[0].slot), 0); }
        if( many ) menu_next(PG_REPLAYS);
    }
    if( saved ) if( menu_row(DISK_STR, "Continue", NULL, "From your last save.|ENTER Load") ) { char id[16]; snprintf(id, sizeof(id), "%s", menu_game.ids[0]); saves_continue(id); return; }
    if( db ) menu_rule();
    if( HAS_("instr") )  if( menu_row(IC_BOOK, "Instructions", NULL, "How to play.|ENTER Read") ) menu_fetch(FETCH_TEXT);
    if( pictures_find(FETCH_MAP, 0) ) if( menu_row(IC_MAP, "Map", PICTURES_(FETCH_MAP), "Maps of the whole game.|ENTER Look") ) menu_fetch(FETCH_MAP);
    if( loaded || !db ) {
        int mine = num_cheats && cheats_of && !strcmp(cheats_of, ZX_MEDIA ? ZX_MEDIA : "");
        if( mine || HAS_("pok") ) if( menu_row(IC_KEY, "Cheats", mine && cheats_on() ? va("%d on", cheats_on()) : NULL, "POKE files.|ENTER Open") ) { if( mine ) menu_push(PG_CHEATS); else menu_fetch(FETCH_CHEATS); }
        if( mine ) menu_next(PG_CHEATS); // others have to be downloaded first
    }
    if( pictures_find(FETCH_COVER, 0) ) if( menu_row(SNAP_STR, "Cassette cover", PICTURES_(FETCH_COVER), "Inlay.|ENTER Look") ) menu_fetch(FETCH_COVER);
    if( pictures_find(FETCH_SCREEN, 0) ) if( menu_row(IC_TV, "Loading screen", PICTURES_(FETCH_SCREEN), "SCREEN$.|ENTER Look") ) menu_fetch(FETCH_SCREEN);
    if( HAS_("|23|") || HAS_("ay") ) if( menu_row(IC_MUSIC, "Music", NULL, "AY files. It replaces what is running.|ENTER Play") ) menu_fetch(FETCH_TUNES);
    if( HAS_("mp3") )    if( menu_row(IC_NOTE, "Bonus tracks", play_findvoice('mp3') ? "Playing" : NULL, "MP3 files.|ENTER Open") ) { if( num_tracks && !strcmp(tracks_of, menu_game.ids[0]) ) menu_push(PG_TRACKS); else menu_fetch(FETCH_TRACKS); }
    if( HAS_("mp3") && num_tracks && !strcmp(tracks_of, menu_game.ids[0]) ) menu_next(PG_TRACKS);
    if( db && menu.row > 1 + saved + watching + (num_replays && !lobby_playing_together()) ) menu_rule();
    if( num_versions ) menu_link(DISK_STR, "Other versions", va("%d", num_versions), "Tapes, disks and snapshots.", PG_VERSIONS);
    if( loaded || !db ) if( menu_row(IC_E, "Menus in English", ZX_AUTOLOCALE ? "On" : "Off", "Pokes menu texts. Then restart it.|ENTER Change") ) cmdkey = 'TENG', cmdarg = 0;
    if( db ) if( menu_row(LINK_STR, "Web page", NULL, "Opens spectrumcomputing.co.uk|ENTER Open") ) visit(va("https://spectrumcomputing.co.uk/entry/%s", menu_game.ids[0]));
    #undef HAS_
    #undef PICTURES_

    // bookmark and compatibility
    int id = db ? atoi(menu_game.ids[0]) & 0xffff : 0, v = db ? cache_get(id) : 0, hearts = cache_hearts(v), works = (v >> 4) & 3, y = menu.y + 7 - menu.scroll[PG_GAME];
    if( db ) {
        menu_rule();
        int hot = menu_hearts_at(MENU_W - 31, y, menu.pitch), click = hot >= 0 && menu.click; if( click ) menu.click = 0;
        int rc = menu_row_(ROW_VALUE | ROW_LOCKED, LOVE2_STR, "Your score", menu_hearts(hot >= 0 ? hot : hearts), -1, "0 to 3 hearts, in halves.|" IC_LEFT " \xe2\x86\x92 Change");
        if( click ) hearts = hot;
        else if( rc & MENU_NEXT ) hearts = (hearts + 1) % (HEARTS_MAX + 1);
        else if( rc & MENU_PREV ) hearts = (hearts + HEARTS_MAX) % (HEARTS_MAX + 1);
        int step = menu_step(works == 1 ? IC_QUIT : IC_OK, "Works", menu_works[works], "Fine, so so, or fails. Only for you.");
        works = (works + 4 + step) & 3;
        int now = (v & 0xff00) | (works << 4) | hearts;
        if( (now ^ v) & 0x3f ) cache_set(id, now);
    }
    menu_end();

    if( !db ) return;
    menu_side(); menu_side_y = 12;
    int len; const char *pix = zxdb_screen_async(va("#%s", menu_game.ids[0]), &len, 1);
    if( pix ) menu_blit(MENU_W + 16, menu_side_y, (const rgba*)pix, 128, 96); else ui_rect(ui, MENU_W + 16, menu_side_y, MENU_W + 143, menu_side_y + 95);
    if( menu_inside(MENU_W + 16, menu_side_y, 128, 96) && !num_options && pictures_find(FETCH_SCREEN, 0) ) {
        mouse_cursor(2); menu_line("Larger."); ui_rect(ui, MENU_W + 15, menu_side_y - 1, MENU_W + 144, menu_side_y + 96);
        if( menu.click ) menu.click = 0, menu_fetch(FETCH_SCREEN);
    }
    menu_side_y += 103;
    const char *entry = zx_entry(atoi(menu_game.ids[0]));
    if( !entry ) return;
    menu_fact("Year", zx_text(entry, ZX_YEAR), "");
    menu_fact("Brand", zx_text(entry, ZX_BRAND), "");
    menu_fact_links("Genre", "genre:", zx_text(entry, ZX_GENRE), ":");
    menu_fact("Model", zx_text(entry, ZX_MODEL), 0);
    menu_fact("Alias", zx_text(entry, ZX_ALIAS), 0);
    menu_fact("Press", zx_text(entry, ZX_PRESS), "press:");
    menu_fact("ZXDB", va("#%s", menu_game.ids[0]), 0);
    menu_fact_links("Tags", "tag:", menu_game.ids[8], "#"); // "#Tag#Other tag"
    menu_fact_team();
}
#undef G
