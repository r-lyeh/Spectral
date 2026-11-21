// @fixme: excessive va()

zxdb ZXDB2;

rgba* thumbnail_inplace(const byte *VRAM_, int len, unsigned downfactor, int ZXFlashFlag, rgba *texture, const rgba *palette) {
    int w = 256 / downfactor, h = 192 / downfactor;

    rgba *cpy = texture;
    if( len != 6912 && len != (6912+64) && len != (6144+768*4) && len != (6144+768*8) )
        return texture; // @fixme: ula+/.ifl/.mlt 12k(T),9k(Z)oomblox

    if( DEV && len == (6912+64) )
        alert(va("vram: %d bytes found", len));

    #define SCANLINE_(y) \
        ((((((y)%64) & 0x38) >> 3 | (((y)%64) & 0x07) << 3) + ((y)/64) * 64) << 5)

    for( int y = 0; y < 192; y += downfactor ) {
        // paper
        const byte *pixels=VRAM_+SCANLINE_(y);
        const byte *attribs=VRAM_+6144+((y&0xF8)<<2);
        rgba *bak = texture;

        for(int x = 0; x < 32; ++x ) {
            byte attr = *attribs;
            byte pixel = *pixels;

            // @fixme: make section branchless

            pixel ^= (attr & 0x80) && ZXFlashFlag ? 0xff : 0x00;

            byte bright = (attr & 0x40) >> 3; // 0 or 8
            byte fg = (attr & 0x07) | bright;
            byte bg = ((attr >> 3) & 0x07) | bright;

            if( downfactor == 1 ) {
            texture[0]=palette[pixel & 0x80 ? fg : bg];
            texture[1]=palette[pixel & 0x40 ? fg : bg];
            texture[2]=palette[pixel & 0x20 ? fg : bg];
            texture[3]=palette[pixel & 0x10 ? fg : bg];
            texture[4]=palette[pixel & 0x08 ? fg : bg];
            texture[5]=palette[pixel & 0x04 ? fg : bg];
            texture[6]=palette[pixel & 0x02 ? fg : bg];
            texture[7]=palette[pixel & 0x01 ? fg : bg];
            texture += 8;
            }
            else if( downfactor == 2 ) {
            texture[0]=palette[pixel & 0x80 ? fg : bg];
            texture[1]=palette[pixel & 0x20 ? fg : bg];
            texture[2]=palette[pixel & 0x08 ? fg : bg];
            texture[3]=palette[pixel & 0x02 ? fg : bg];
            texture += 4;
            }
            else if( downfactor == 4 ) {
            texture[0]=palette[pixel & 0x80 ? fg : bg];
            texture[1]=palette[pixel & 0x08 ? fg : bg];
            texture += 2;
            }
            else if( downfactor == 8 ) {
            texture[0]=palette[pixel & 0x80 ? fg : bg];
            texture += 1;
            }

            pixels++;
            attribs++;
        }

        texture = bak + w;
    }

    return cpy;
}

rgba* thumbnail(const byte *VRAM_, int len, unsigned downfactor, int ZXFlashFlag) {
    int w = 256 / downfactor, h = 192 / downfactor;

    const
    rgba *palette = ZXPalettes[ZX_PALETTE]; // use B/W palette for a good noir effect!
    rgba *texture = malloc( w * h * 4 );

    return thumbnail_inplace(VRAM_, len, downfactor, ZXFlashFlag, texture, palette);
}



char *zxdb_screen(const char *id, int *len) {
    if( id && id[0] && strcmp(id, "0") && strcmp(id, "#") ) {
        ZXDB2 = zxdb_search( id, 0 );

        if( ZXDB2.ids[0] ) {
            static char *data = 0;
            if( data ) free(data), data = 0;
            if(!data ) data = zxdb_download(ZXDB2,zxdb_url(ZXDB2, "screen"), len);
            if(!data ) data = zxdb_download(ZXDB2,zxdb_url(ZXDB2, "running"), len);
            return data;
        }
    }
    return NULL;
}


// newer v2 function to grab a zxdb handle
zxdb* zxdb_handle2(const char *id_, const char **hint) { // do not zxdb_free()
    if( id_ && id_[0] && strcmp(id_, "0") && strcmp(id_, "#") ) {

        char *id = va("%s", id_);
        if(hint) *hint = "play";

        for( int gid, seq; sscanf(id, "#%d#%d", &gid, &seq ) == 2; ) {
            if(hint) *hint = strrchr(id,'#')+1;
            *strrchr(id,'#') = '\0';
            break;
        }

        static zxdb slots[16] = {0}; static int count = 0; count = (count + 1) % 16;
        if( slots[count].tok ) zxdb_free(slots[count]);
        slots[count] = zxdb_search(id, 0);

        return &slots[count];
    }
    return NULL;
}

// newer v2 function to retrieve game urls and specific releases
// supports both #4424 and #4424#10 formats
// @fixme: implement #id#play#1 or #id#mp3#2 in addition to #id#N
const char *zxdb_url2(const char *id_) {
    const char *hint;
    zxdb* handle = zxdb_handle2(id_, &hint);
    if( handle ) {
        char *url = zxdb_url(*handle, hint);
        if(url) url = va("%s", url);
        return url;
    }
    return NULL;
}

bool zxdb_unpack2(char **ptr, int *len) {
    repeat:; // avoid recursion

    // is it zip,rar or gzip? uncompress & try to recurse...
    if( !memcmp(*ptr, "\x1f\x8b\x08", 3) ) {
        unsigned unclen;
        char *unc = gunzip(*ptr, *len, &unclen);
        if( unc ) {
            free(*ptr);
            *ptr = unc;
            *len = unclen;
            goto repeat;
        }
        return 0;
    }
    if( !memcmp(*ptr, "Rar!", 4) ) {
        int unclen;
        char *ptr2 = unrar_mem(*ptr, *len, &unclen);
        if( ptr2 ) {
            free(*ptr);
            *ptr = ptr2;
            *len = unclen;
            goto repeat;
        }
        return 0;
    }
    if( !memcmp(*ptr, "PK\3\4", 4) || !memcmp(*ptr, "PK00PK\3\4", 8) ) { // @fixme: implement zip_openmem() in 3rd_zip.h and remove this local file
        for( FILE *fp = fopen(".Spectral/$$download2.zip", "wb"); fp; fwrite(*ptr, *len, 1, fp), fclose(fp), fp = 0) 
        {}
        char *ptr2 = unzip(".Spectral/$$download2.zip/*", len);
        unlink(".Spectral/$$download2.zip");
        if( ptr2 ) {
            free(*ptr);
            *ptr = ptr2;
            goto repeat;
        }
        return 0;
    }
    return 1;
}

// newer v2 function to download games and specific releases. also unzips.
// supports both #4424 and #4424#10 formats. outputs url as well if needed.
char *zxdb_download2(const char *id_, int *len) { // must free()
    char *data = 0;
    for( const char *url = zxdb_url2(id_); url; url = 0 ) {
        for( zxdb *handle = zxdb_handle2( id_, 0 ); handle; handle = 0 ) {
            data = zxdb_download(*handle,url,len);
        }
    }
    return data;
}







#pragma pack(push, 1)
typedef struct cache_t {
    uint16_t likes : 4;
    uint16_t flags : 4;
    uint16_t halves : 1;   // likes are half hearts. older files had whole hearts
    uint16_t reserved : 7;
} cache_t;
#pragma pack(pop)

typedef int static_assert_cache_t[sizeof(cache_t) == 2 ? 1:-1];

enum {
    CACHE_TRANSFER = 2, // if download is in progress

    CACHE_MP3 = 1,
    CACHE_TXT = 2,
    CACHE_POK = 4,
    CACHE_SCR = 8,
    CACHE_SNA = 16,
    CACHE_JPG = 32,
    CACHE_MAP = 64,
};

uint16_t *cache;

// 3x hearts, in halves: 0 (not bookmarked), 1 (half a heart), 2 (one heart), ... 6 (three hearts)
enum { HEARTS_MAX = 6 };
static int cache_hearts(int vars) { // 0..HEARTS_MAX
    int n = vars & 0x0f;
    return n > HEARTS_MAX ? HEARTS_MAX : n;
}

void cache_load() {
    if(!cache) {
        cache = calloc(2, 65536); // zxdb_count());
        for( FILE *fp = fopen(".Spectral/Spectral.fav", "rb"); fp; fclose(fp), fp = 0) {
            fread(cache, 2 * 65536, 1, fp);
        }
        for( int i = 0; i < 65536; ++i ) if( (cache[i] & 0x0f) && !(cache[i] & 0x100) ) { // upgrade: whole hearts to halves
            int n = cache[i] & 0x0f; n = n > 3 ? 3 : n;
            cache[i] = (cache[i] & 0xfff0) | 0x100 | (n * 2);
        }
    }
}
void cache_save() {
    for( FILE *fp = fopen(".Spectral/Spectral.fav", "wb"); fp; fclose(fp), fp = 0) {
        fwrite(cache, 2 * 65536, 1, fp);
    }
}
uint16_t cache_get(unsigned zxdb) {
    cache_load();
    return cache[zxdb];
}
void (*cache_on_hearts)(unsigned zxdb, int hearts); // called when user (un)bookmarks a game

uint16_t cache_set(unsigned zxdb, uint16_t v) {
    cache_load();
    v |= 0x100;
    int changed = cache[zxdb] ^ v;
    if( (changed & 0x0f) && cache_on_hearts ) cache_on_hearts(zxdb, cache_hearts(v));
    cache[zxdb] = v;
    if( changed ) cache_save();
    return v;
}

// screens + thumbnails
// 64K ZXDB entries max, x2 flash versions (on/off) each, x4 versions each (1:1,2:1,4:1,8:1 shrinks)
const byte* screens[65536][2][4];
int screens_len[65536]; // 0: none, 1: in progress, >1: ready
static int screens_datalen[65536]; // [0][0] holds original data, which does not depend on palette
static unsigned screens_pal[65536]; // palette that bitmaps were made with
static uint64_t screens_seen[65536]; // last time that somebody wanted to see it
static uint64_t screens_retry[65536]; // could not be downloaded. do not try again until then
static byte screens_none[65536]; // there is no such picture

enum { SCREEN_NONE = 1, SCREEN_FAILED = 2 };
static int zxdb_screen_state(int id) { id &= 0xffff; return screens_none[id] ? SCREEN_NONE : screens_retry[id] ? SCREEN_FAILED : 0; } // why is there no picture
static int screens_failing; // downloads that failed in a row

static int screens_known(const char *bin, int len) { // can we draw it?
    int x, y, n;
    return len == 6912 || len == 6912+64 || len == 6144+768*4 || len == 6144+768*8 || stbi_info_from_memory((const stbi_uc*)bin, len, &x, &y, &n);
}

static unsigned screens_palette() { // colors in use. user can edit them, so palette number is not enough
    return fnv1a((const char*)ZXPalettes[ZX_PALETTE], 16 * sizeof(rgba));
}
static void screens_trash(int id) { // bitmaps have old colors. main thread only, while not in progress
    for( int size = 1; size < 4; ++size ) {
        const byte *a = screens[id][0][size], *b = screens[id][1][size], *data = screens[id][0][0];
        if( a && a != data ) free((void*)a);
        if( b && b != data && b != a ) free((void*)b);
        screens[id][0][size] = screens[id][1][size] = 0;
    }
    screens_len[id] = 0;
}


thread_ptr_t worker, worker2;
thread_queue_t queue, queue2;
struct queue_t {
    zxdb z;
    char *url;
};
void* queue_values[12*12]; // 12x12 thumbnails max
void* queue_values2[12*12]; // 12x12 thumbnails max
struct queue_t *queue_t_new(zxdb z,const char *url) {
    struct queue_t *q = malloc(sizeof(struct queue_t));
    q->z = zxdb_dup(z);
    q->url = url ? strdup(url) : NULL;
    return q;
}
double worker_progress() {
    unsigned capacity = sizeof(queue_values) / sizeof(queue_values[0]);
    unsigned count = (worker ? thread_queue_count(&queue) : 0) + (worker2 ? thread_queue_count(&queue2) : 0);
    return 1 - (count / (double)(capacity * 2));
}
int worker_fn( void* userdata ) {
    for(;;) {
        void* item = thread_queue_consume((thread_queue_t*)userdata, THREAD_QUEUE_WAIT_INFINITE);
        struct queue_t *q = (struct queue_t*)item;

        int id = atoi(q->z.ids[0]), len = 0;
        if( screens_len[id] == 1 && time_ns() - screens_seen[id] > 700000000ull ) screens_len[id] = 0; // user has moved on. it will be asked for again, if needed
        if( screens_len[id] == 1 ) {
            screens_pal[id] = screens_palette();
            char *bin = (char*)screens[id][0][0]; len = screens_datalen[id]; // already downloaded: palette has changed
            if( !bin ) {
                bin = zxdb_download_thumbnail(q->z, q->url, &len);
                int status = zx_fetch_status;
                if( bin && !screens_known(bin, len) ) free(bin), bin = 0, status = FETCHED_MISSING; // broken
                if( status == FETCHED_OK || status == FETCHED_MISSING ) screens_failing = 0; else screens_failing++;
                if( bin ) screens_retry[id] = 0;
                else if( status == FETCHED_MISSING ) screens_none[id] = 1;
                else screens_retry[id] = time_ns() + 20000000000ull;
            }
            if( !bin ) screens_len[id] = 0;
            else {
                screens[id][0][0] =
                screens[id][0][1] =
                screens[id][0][2] =
                screens[id][0][3] =
                screens[id][1][0] =
                screens[id][1][1] =
                screens[id][1][2] =
                screens[id][1][3] = (const byte*)bin;

                int ix,iy,in;
                rgba *bitmap = (rgba*)stbi_load_from_memory(bin, len, &ix, &iy, &in, 4);
                if( bitmap ) {
                    screens[id][0][1] = screens[id][1][1] = (const byte*)ui_resize(bitmap, ix, iy, 256/2, 192/2, 1, 0);
                    screens[id][0][2] = screens[id][1][2] = (const byte*)ui_resize(bitmap, ix, iy, 256/4, 192/4, 0, 0);
                    screens[id][0][3] = screens[id][1][3] = (const byte*)ui_resize(bitmap, ix, iy, 256/8, 192/8, 0, 0);
                    stbi_image_free(bitmap);
                } else {
                    bitmap = thumbnail(bin, len, 1, 0); ix = 256, iy = 192;
                    screens[id][0][1] = screens[id][1][1] = (const byte*)ui_resize(bitmap, ix, iy, 256/2, 192/2, 1, 0);
                    screens[id][0][2] = screens[id][1][2] = (const byte*)ui_resize(bitmap, ix, iy, 256/4, 192/4, 0, 0);
                    screens[id][0][3] = screens[id][1][3] = (const byte*)ui_resize(bitmap, ix, iy, 256/8, 192/8, 0, 0);
                    free(bitmap);

                    if( len >= 768 )
                    for( int i = 0; i < 768; ++i) {
                        int has_flash = ((byte*)bin)[i] & 0x80;
                        if( has_flash ) {
                            bitmap = thumbnail(bin, len, 1, 1); ix = 256, iy = 192;
                            screens[id][1][1] = (const byte*)ui_resize(bitmap, ix, iy, 256/2, 192/2, 1, 0);
                            screens[id][1][2] = (const byte*)ui_resize(bitmap, ix, iy, 256/4, 192/4, 0, 0);
                            screens[id][1][3] = (const byte*)ui_resize(bitmap, ix, iy, 256/8, 192/8, 0, 0);
                            free(bitmap);
                            break;
                        }
                    }
                }

                screens_datalen[id] = len;
                screens_len[id] = len;
            }
        }

        zxdb_free(q->z);
        free(q->url);
        free(q);
    }
    return 0;
}
int worker_push(const zxdb z, const char *url, int ms) {
    unsigned hash = url ? fnv1a(url, strlen(url)) : (unsigned)(uintptr_t)url;
    unsigned bucket = hash & 1;

    if( hash & 1 ) {
        // init
        int capacity = sizeof(queue_values) / sizeof(queue_values[0]);
        if(!worker)  thread_queue_init(&queue, capacity, queue_values, 0);
        if(!worker)  thread_detach( worker = thread_init(worker_fn, &queue, "worker_fn", THREAD_STACK_SIZE_DEFAULT) );

        if( thread_queue_count(&queue) < capacity )
            if( thread_queue_produce(&queue, queue_t_new(z,url), ms ) ) // THREAD_QUEUE_WAIT_INFINITE );
                return 1;
    } else {
        // init2
        int capacity2 = sizeof(queue_values2) / sizeof(queue_values2[0]);
        if(!worker2) thread_queue_init(&queue2, capacity2, queue_values2, 0);
        if(!worker2) thread_detach( worker2 = thread_init(worker_fn, &queue2, "worker_fn2", THREAD_STACK_SIZE_DEFAULT) );

        if( thread_queue_count(&queue2) < capacity2 )
            if( thread_queue_produce(&queue2, queue_t_new(z,url), ms ) ) // THREAD_QUEUE_WAIT_INFINITE );
                return 1;
    }
    return 0;
}

const
char *zxdb_screen_async(const char *id, int *len, int factor) {
    if( id && id[0] == '#' && !strchr(id+1, '#') ) { // there may be hundreds of them per frame: search only for new ones
        int zxdb_id = atoi(id+1) & 0xffff, n = screens_len[zxdb_id];
        screens_seen[zxdb_id] = time_ns();
        if( n == 1 || screens_none[zxdb_id] || screens_seen[zxdb_id] < screens_retry[zxdb_id] ) return NULL; // in progress, or see zxdb_screen_state()
        if( n > 1 && screens_pal[zxdb_id] == screens_palette() ) { if( len ) *len = n; return screens[zxdb_id][ZXFlashFlag][factor & 3]; }
    }
    if( id && id[0] && strcmp(id, "0") && strcmp(id, "#") ) {
        ZXDB2 = zxdb_search( id, 0 );

        if( ZXDB2.ids[0] ) {
            int zxdb_id = atoi(ZXDB2.ids[0]);
            if( screens_len[zxdb_id] > 1 && screens_pal[zxdb_id] != screens_palette() ) screens_trash(zxdb_id);
            if( screens_len[zxdb_id] == 0 ) {
                char *url = 0;
                if(!url ) url = zxdb_url(ZXDB2, "screen");
                if(!url ) url = zxdb_url(ZXDB2, "running");
                if(!url ) { screens_none[zxdb_id] = 1; return NULL; }
                screens_seen[zxdb_id] = time_ns();
                screens_len[zxdb_id] = 1; // before pushing: worker may be faster than us, and it ignores ids that are not in progress
                if( !worker_push(ZXDB2, url, 1) )
                    screens_len[zxdb_id] = 0;
            }
            if( screens_len[zxdb_id] > 1 ) {
                if( len ) *len = screens_len[zxdb_id];
                return screens[zxdb_id][ZXFlashFlag][factor & 3];
            }
        }
    }
    return NULL;
}







bool browser; // menu is open. see: app/menu.h

extern Tigr *ui;

char **games;
int *dbgames;
int numgames;
int numok,numwarn,numerr; // stats
char *last_scanned_folder;
void rescan(const char *folder) {
    if(!folder) return;
    if(ZX_PLAYER) return; // zxplayer has no library

    char *copy = va("%s", folder); folder = copy;
    if( ZX_FOLDER ) free(ZX_FOLDER); ZX_FOLDER = STRDUP(folder);

    printf("scanning `%s` folder...\n", folder);

    // convert to absolute
    char buffer[MAX_PATH]={0};
    realpath(folder, buffer);
    folder = buffer;

    char parent[MAX_PATH]={0};
    snprintf(parent, MAX_PATH, "%s/../", folder);

    // clean up
    while( numgames ) free(games[--numgames]);
    games = realloc(games, 0);

    // refresh stats
    {
        numok=0,numwarn=0,numerr=0;

        // add parent folder `..`
        ++numgames;
        games = realloc(games, numgames * sizeof(char*) );
        games[numgames-1] = strdup(parent);
        dbgames = realloc(dbgames, numgames * sizeof(char*) );
        dbgames[numgames-1] = 0;

        for( dir *d = dir_open(folder, NULL); d; dir_close(d), d = NULL ) {
            for( unsigned is_file = 0; is_file < 2; ++is_file )
            for( unsigned count = 0, end = dir_count(d); count < end; ++count ) {
                if( is_file ^ dir_file(d,count) ) continue;

                const char *fname = dir_name(d, count);
                if( is_file ? file_is_supported(fname,ALL_FILES) : 1 ) {

                    // append
                    ++numgames;
                    games = realloc(games, numgames * sizeof(char*) );
                    games[numgames-1] = strdup(fname);
                    //
                    dbgames = realloc(dbgames, numgames * sizeof(char*) );
                    dbgames[numgames-1] = is_file ? db_get(fname) : 0;
                }
                if( is_file && strendi(fname, ".db") ) {
                    for(FILE *fp2 = fopen(fname, "rb"); fp2; fclose(fp2), fp2=0) {
                        int ch;
                        fscanf(fp2, "%d", &ch); ch &= 0xFF;
                        numok += ch == 1;
                        numerr += ch == 2;
                        numwarn += ch == 3;
                    }
                }
            }
        }
    }

    printf("%d games\n", numgames);

    if(last_scanned_folder) free(last_scanned_folder), last_scanned_folder = 0;
    last_scanned_folder = strdup(folder);
}
