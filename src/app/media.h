// tapes and disks: blocks of the tape, and sides (tapes, disks...) of same title. menu page and strip are in app/menu_tape.h
// commands: PREV, NEXT, FLIP.

extern int cmdkey;
void titlebar(const char *filename);
extern const char *cmdarg;

// ----------------------------------------------------------------------------
// sides: "game (Side A).dsk" -> "game (Side B).dsk", "game - tape 1.tzx" -> "game - tape 2.tzx", ...

// 1 if both files are different sides/tapes/disks from same title. ie, names only differ in the index that follows a well-known word
static int is_other_side(const char *file1, const char *file2) {
    #define BASE_(f) (strrchr(f, '/') ? strrchr(f, '/')+1 : strrchr(f, '\\') ? strrchr(f, '\\')+1 : f)
    const char *a = BASE_(file1), *b = BASE_(file2);
    #undef BASE_
    if( strlen(a) != strlen(b) ) return 0;
    int at = -1;
    for( int i = 0; a[i]; ++i ) if( a[i] != b[i] ) { if( at >= 0 ) return 0; at = i; }
    if( at < 0 ) return 0;
    if( isdigit((byte)a[at]) ? !isdigit((byte)b[at]) : !( toupper(a[at]) >= 'A' && toupper(a[at]) <= 'F' && toupper(b[at]) >= 'A' && toupper(b[at]) <= 'F' ) ) return 0;
    if( isalnum((byte)a[at+1]) ) return 0;

    int end = at; while( end > 0 && strchr(" _-.([#", a[end-1]) ) --end;
    const char *words[] = { "side","disk","disc","tape","part","cara","lado","cassette","cinta","disco","parte" };
    for( int i = 0; i < countof(words); ++i ) {
        int len = strlen(words[i]);
        if( end >= len && !strncasecmp(a + end - len, words[i], len) ) return 1;
    }
    return 0;
}

// all sides found for current media, sorted. returns number of items (0 if there is just one side), `at` gets current one.
// items can be passed to load(). result is valid until next call
static int media_sides(char ***out, int *at) {
    static char *list[32]; static char *names[32]; static int num, cur;
    static char *cached; // lookups are slow: check once per media
    *out = list, *at = cur;
    char media[1024]; snprintf(media, sizeof(media), "%s", ZX_MEDIA ? ZX_MEDIA : "");
    if( strrchr(media, '@') ) *strrchr(media, '@') = 0;
    if( cached && !strcmp(cached, media) ) return num;

    for( int i = 0; i < num; ++i ) free(list[i]), free(names[i]);
    num = cur = 0;
    if( cached ) free(cached); cached = strdup(media);

    #define ADD_(id, name) do { if( num < countof(list) ) list[num] = strdup(id), names[num++] = strdup(name); } while(0)

    if( media[0] == '#' ) { // zxdb
        const char *url = zxdb_url2(media);
        char mine[1024]; snprintf(mine, sizeof(mine), "%s", url ? url : "");
        if( mine[0] ) {
            zxdb z = zxdb_search(va("#%d", atoi(media+1)), 0);
            for( int slot = 0; z.tok; ++slot ) {
                const char *other = zxdb_url(z, va("%d", slot));
                if( !other ) break;
                if( is_other_side(mine, other) ) ADD_(va("#%d#%d", atoi(media+1), slot), other);
            }
            if( z.tok ) zxdb_free(z);
        }
        if( num ) ADD_(media, mine);
        else { // all sides within same .zip? these are "#id!2" or "#id#slot!2": second file in there. see: guess_entry
            int len = 0, want = strchr(media, '!') ? atoi(strchr(media, '!') + 1) : 0; char *data = zxdb_download2(media, &len); // it is in our cache already
            char base[64]; snprintf(base, sizeof(base), "%.*s", (int)strcspn(media, "!"), media);
            if( data && len > 4 && !memcmp(data, "PK\3\4", 4) && writefile(".Spectral/$$sides.zip", data, len) )
            for( zip *z = zip_open(".Spectral/$$sides.zip", "rb"); z; zip_close(z), z = 0 ) {
                int count = zip_count(z);
                for( int i = 0; i < count && !want; ++i ) if( file_is_supported(zip_name(z,i), GAMES_AND_ZIPS) ) want = i + 1;
                if( want < 1 || want > count ) continue;
                char inner[1024]; snprintf(inner, sizeof(inner), "%s", zip_name(z, want-1));
                for( int i = 0; i < count; ++i ) if( is_other_side(inner, zip_name(z,i)) ) ADD_(va("%s!%d", base, i + 1), zip_name(z,i));
                if( num ) ADD_(media, inner);
            }
            unlink(".Spectral/$$sides.zip");
            free(data);
        }
    }
    else if( media[0] ) { // local files
        for( const char *zip_ = strstri(media, ".zip"); zip_; zip_ = 0 ) { // many sides within same .zip?
            char file[1024]; snprintf(file, sizeof(file), "%.*s", (int)(zip_ + 4 - media), media);
            const char *inner = zip_[4] ? zip_ + 5 : guessnam_ ? guessnam_ : "";
            for( zip *z = zip_open(file, "rb"); z; zip_close(z), z = 0 )
            for( unsigned i = 0; i < zip_count(z); ++i ) {
                if( !strcmp(zip_name(z,i), inner) ) { // rename current item, so it can be compared later
                    snprintf(media, sizeof(media), "%s/%s", file, inner);
                    continue;
                }
                if( is_other_side(inner, zip_name(z,i)) ) ADD_(va("%s/%s", file, zip_name(z,i)), zip_name(z,i));
            }
            if( num ) ADD_(media, inner);
            else snprintf(media, sizeof(media), "%s", file); // each side may be in its own .zip
        }
        if( !num ) {
            char other[1024]; int len = snprintf(other, sizeof(other), "%s", media);
            for( int i = len; --i >= 0 && !strchr("/\\", media[i]); ) {
                if( !isalnum((byte)media[i]) ) continue;
                for( const char *s = isdigit((byte)media[i]) ? "123456789" : isupper((byte)media[i]) ? "ABCDEF" : "abcdef"; *s; ++s ) {
                    other[i] = *s;
                    if( *s != media[i] && is_other_side(media, other) && is_file(other) ) ADD_(other, other);
                    other[i] = media[i];
                }
            }
            if( num ) ADD_(media, media);
        }
    }
    #undef ADD_

    // sort by name, then find current one (it was added last)
    for( int i = 1; i < num; ++i ) for( int j = i; j > 0 && strcmpi(names[j-1], names[j]) > 0; --j ) {
        char *a = names[j]; names[j] = names[j-1]; names[j-1] = a;
              a = list[j];  list[j]  = list[j-1];  list[j-1] = a;
    }
    for( int i = 0; i < num; ++i ) if( !strcmp(list[i], media) ) cur = i;
    return *at = cur, num;
}

static int disk_inserted() { // tracks. +3 (.dsk), or betadisk/disciple (.trd, .scl, .mgt, ...)
    if( ZX == 300 ) return driveA.tracks;
    return (ZX_PENTAGON || disciple_enabled) && fdd[0].Data ? fdd[0].Tracks : 0;
}
static int disk_two_sided() { // image has both sides, but +3 drive reads one at a time. other drives have two heads already
    return ZX == 300 && driveA.tracks && driveA.sides;
}
static int tape_loaded() { // unlike tape_inserted(), still true once an instant .tap has been read to its end
    return tape_inserted() || tape_entries(0) > 0;
}

static const char *media_side_name() { // "A","B",... or NULL if media has a single side only
    char **sides; int at, num = media_sides(&sides, &at);
    if( num > 1 ) return va("%c", 'A' + at);
    if( disk_two_sided() ) return driveA.flipped ? "B" : "A";
    return NULL;
}

int media_flip() { // turn disk over, or insert next side/tape/disk. machine is not reset
    char **sides; int at, num = media_sides(&sides, &at);
    if( num < 2 ) {
        if( !disk_two_sided() ) return 0;
        driveA.flipped ^= 1;
        play('ejct', 1);
        return 1;
    }
    char *next = strdup(sides[(at + 1) % num]);
    load_should_clear = 0;
    int ok = load(next, ZX|ZX_PENTAGON);
    load_should_clear = 1;
    if( ok ) {
        if( ZX_MEDIA ) free(ZX_MEDIA);
        ZX_MEDIA = strdup(next);
        titlebar( ZXDB.ids[0] ? ZXDB.ids[2] : ZX_MEDIA );
        tape_stop(); // so user/autoplay decides when
    }
    free(next);
    return ok;
}

// ----------------------------------------------------------------------------
// tape blocks

static const char *tape_kind(char kind) {
    return kind == 'P' ? "Program" : kind == 'B' ? "Bytes" : kind == 'N' || kind == 'C' ? "Array" : kind == 'T' ? "Turbo" : kind == 'A' ? "Audio" : "Data";
}
static int tape_is_payload(const struct tape_entry *t, int i) { // block belongs to previous header
    return i > 0 && strchr("PNCB", t[i-1].kind) && t[i].kind == 'D' && t[i].bytes == t[i-1].bytes;
}
static int tape_step(int dir) { // previous/next block, from a user perspective (header+data are a single thing)
    const struct tape_entry *t; int n = tape_entries(&t), cur = tape_current();
    if( cur >= 0 && tape_is_payload(t, cur) ) --cur;
    if( dir < 0 ) {
        if( cur >= 0 && tape_seconds() - t[cur].time > 3 ) return tape_select(cur); // like a cd player
        do --cur; while( cur > 0 && tape_is_payload(t, cur) );
        return tape_select(cur < 0 ? 0 : cur);
    }
    do ++cur; while( cur < n && tape_is_payload(t, cur) );
    return tape_select(cur < n ? cur : n - 1);
}
