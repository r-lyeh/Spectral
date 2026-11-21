// files of the online catalog: where they come from, and how to be a good guest of those servers.
//
// - spectrumcomputing.co.uk  has everything, but it is not meant for bulk downloads: one file at a time, some seconds apart. never thumbnails.
// - zxinfo.dk/media          pictures. its author is fine with emulators using it.
// - archive.org              mirror of old World of Spectrum (/pub/). this is the one that ZXDB suggests. slow.
//
// - when a server does not answer, or tells us to stop, it is left alone for a while. see: zx_host_result()
// - UI never waits: see zx_job_new(). whatever a job gets is handed over to next zxdb_download() of the same url.
// - all in here can be used from any thread.

enum { ZX_HOST_SC, ZX_HOST_INFO, ZX_HOST_WOS, ZX_HOST_NVG, ZX_HOSTS };

static struct zx_host_t {
    const char *url;
    int gap_ms;                 // between requests
    int fails, refused;         // in a row. refused: it did answer, and it was a no
    uint64_t last, until;       // last request, and when it can be asked again
} zx_hosts[ZX_HOSTS] = {
    { "https://spectrumcomputing.co.uk/", 10000 },
    { "https://zxinfo.dk/media/", 0 },
    { "https://archive.org/download/World_of_Spectrum_June_2017_Mirror/World%20of%20Spectrum%20June%202017%20Mirror.zip/World%20of%20Spectrum%20June%202017%20Mirror/", 0 },
    { "https://archive.org/download/mirror-ftp-nvg/Mirror_ftp_nvg.zip/", 0 },
};

enum { FETCHED_OK = 200, FETCHED_MISSING = 404, FETCHED_REFUSED = 403, FETCHED_NOTHING = 0 };
static __thread int zx_fetch_status; // of last download in this thread. one of the above

static thread_mutex_t zx_fetch_lock, zx_cache_lock; // cache: two threads must not write to the same .zip
static void zx_fetch_init() { do_once { thread_mutex_init(&zx_fetch_lock); thread_mutex_init(&zx_cache_lock); } }

static int zx_is_picture(const char *url) { return strendi(url, ".scr") || strendi(url, ".gif") || strendi(url, ".png") || strendi(url, ".jpg") || strendi(url, ".jpeg"); }
static int zx_is_webpage(const char *data, int len) { // errors, and also "are you a robot?" pages. they come with a 200 sometimes
    while( len > 0 && (*data == ' ' || *data == '\r' || *data == '\n' || *data == '\t' || (*data & 0x80)) ) ++data, --len;
    return len > 5 && data[0] == '<' && (data[1] == '!' || (data[1] | 32) == 'h');
}

static void zx_host_result(struct zx_host_t *h, int status) {
    if( status == FETCHED_OK || status == FETCHED_MISSING ) { h->fails = h->refused = 0, h->until = 0; return; }
    h->refused = status == FETCHED_REFUSED;
    int secs = (h->refused ? 120 : 5) << (h->fails < 6 ? h->fails : 6); if( secs > 600 ) secs = 600;
    h->fails++, h->until = time_ns() + secs * 1000000000ull;
}
static int zx_host_ready(int i, int patient) { // patient: user asked for it, so try even if server was down a moment ago. but no means no
    thread_mutex_lock(&zx_fetch_lock);
    int ok = time_ns() >= zx_hosts[i].until || (patient && !zx_hosts[i].refused);
    thread_mutex_unlock(&zx_fetch_lock);
    return ok;
}
static char *zx_host_download(int i, const char *path, int *len) {
    struct zx_host_t *h = &zx_hosts[i];
    for( ;; ) { // wait for our turn
        thread_mutex_lock(&zx_fetch_lock);
        uint64_t now = time_ns(), next = h->last ? h->last + h->gap_ms * 1000000ull : 0;
        if( now >= next ) h->last = now;
        thread_mutex_unlock(&zx_fetch_lock);
        if( now >= next ) break;
        sys_sleep_ns(100000000ull);
    }
    int status; char *data = download_status(va("%s%s", h->url, path), len, &status);
    if( data && zx_is_webpage(data, *len) ) free(data), data = 0, status = 403;
    status = data ? FETCHED_OK : status == 404 || status == 410 ? FETCHED_MISSING : status == 401 || status == 403 || status == 429 || status == 503 ? FETCHED_REFUSED : FETCHED_NOTHING;
    thread_mutex_lock(&zx_fetch_lock);
    zx_host_result(h, status);
    thread_mutex_unlock(&zx_fetch_lock);
    zx_fetch_status = status;
    printf("fetch %d %s%s\n", status, h->url, path);
    return data;
}

static char *zx_fetch(const char *url, int *len, int thumbnail) { // must free(). no cache
    zx_fetch_status = FETCHED_NOTHING;
    int hosts[4], num = 0; const char *paths[4];
    #define HOST_(id, path) (hosts[num] = (id), paths[num++] = (path))
    if( !strncmp(url, "/nvg/", 5) ) HOST_(ZX_HOST_NVG, url + 5);
    else if( !strncmp(url, "/pub/", 5) || !strncmp(url, "/zxdb/", 6) ) {
        int pub = url[1] == 'p', picture = zx_is_picture(url);
        if( picture ) HOST_(ZX_HOST_INFO, url + 1);
        if( picture && pub ) HOST_(ZX_HOST_WOS, url + 5);
        if( !thumbnail ) {
            HOST_(ZX_HOST_SC, url + 1);
            if( !picture ) if( pub ) HOST_(ZX_HOST_WOS, url + 5); else HOST_(ZX_HOST_INFO, url + 1);
            // asked it a moment ago? then go to the mirror first
            thread_mutex_lock(&zx_fetch_lock);
            int busy = zx_hosts[ZX_HOST_SC].last && time_ns() < zx_hosts[ZX_HOST_SC].last + zx_hosts[ZX_HOST_SC].gap_ms * 1000000ull;
            thread_mutex_unlock(&zx_fetch_lock);
            if( busy && !picture && pub ) hosts[0] = ZX_HOST_WOS, paths[0] = url + 5, hosts[1] = ZX_HOST_SC, paths[1] = url + 1;
        }
    }
    else { // full url
        int status; char *data = download_status(url[0] == '/' ? va("https://%s", url + 1) : url, len, &status);
        if( data && zx_is_webpage(data, *len) ) free(data), data = 0, status = 403;
        zx_fetch_status = data ? FETCHED_OK : status == 404 ? FETCHED_MISSING : status ? FETCHED_REFUSED : FETCHED_NOTHING;
        return data;
    }
    #undef HOST_
    int worst = FETCHED_MISSING; // it is missing only if all of them say so
    for( int i = 0; i < num; ++i ) {
        if( !zx_host_ready(hosts[i], !thumbnail) ) { worst = zx_hosts[hosts[i]].refused ? FETCHED_REFUSED : FETCHED_NOTHING; continue; }
        char *data = zx_host_download(hosts[i], paths[i], len);
        if( data ) return data;
        if( zx_fetch_status != FETCHED_MISSING ) worst = zx_fetch_status;
    }
    zx_fetch_status = worst;
    return 0;
}

// ----------------------------------------------------------------------------
// jobs: one or more files, in background

static struct { char *url, *data; int len; } zx_ready[4]; // what last job got. no data: could not get it, do not try again
static void zx_ready_clear() {
    for( int i = 0; i < countof(zx_ready); ++i ) free(zx_ready[i].url), free(zx_ready[i].data);
    memset(zx_ready, 0, sizeof(zx_ready));
}
static int zx_ready_take(const char *url, char **data, int *len) {
    int found = 0;
    thread_mutex_lock(&zx_fetch_lock);
    for( int i = 0; i < countof(zx_ready) && !found; ++i ) if( zx_ready[i].url && !strcmp(zx_ready[i].url, url) ) {
        found = 1, *data = zx_ready[i].data, *len = zx_ready[i].len;
        free(zx_ready[i].url); memset(&zx_ready[i], 0, sizeof(zx_ready[i]));
    }
    thread_mutex_unlock(&zx_fetch_lock);
    return found;
}

typedef struct zx_job {
    zxdb z;
    char *urls[4]; int num;
    int done, forgotten, status; // status of the first file. others are optional
} zx_job;

static void zx_job_free(zx_job *j) {
    for( int i = 0; i < j->num; ++i ) free(j->urls[i]);
    zxdb_free(j->z); free(j);
}
static int zx_job_fn(void *arg) {
    zx_job *j = arg; char *data[4] = {0}; int len[4] = {0};
    for( int i = 0; i < j->num && !j->forgotten; ++i ) {
        data[i] = zxdb_download(j->z, j->urls[i], &len[i]);
        if( !i ) { j->status = data[0] ? FETCHED_OK : zx_fetch_status; if( !data[0] ) break; }
    }
    thread_mutex_lock(&zx_fetch_lock);
    int forgotten = j->forgotten;
    if( !forgotten ) {
        zx_ready_clear();
        for( int i = 0; i < j->num; ++i ) zx_ready[i].url = strdup(j->urls[i]), zx_ready[i].data = data[i], zx_ready[i].len = len[i], data[i] = 0;
        j->done = 1;
    }
    thread_mutex_unlock(&zx_fetch_lock);
    for( int i = 0; i < countof(data); ++i ) free(data[i]);
    if( forgotten ) zx_job_free(j);
    return 0;
}
static zx_job *zx_job_new(const zxdb z, const char *url1, const char *url2) { // any url may be null
    zx_job *j = calloc(1, sizeof(zx_job));
    j->z = zxdb_dup(z);
    if( url1 ) j->urls[j->num++] = strdup(url1);
    if( url2 ) j->urls[j->num++] = strdup(url2);
    thread_mutex_lock(&zx_fetch_lock); zx_ready_clear(); thread_mutex_unlock(&zx_fetch_lock);
    thread_detach( thread_init(zx_job_fn, j, "zx_job_fn", THREAD_STACK_SIZE_DEFAULT) );
    return j;
}
static int zx_job_done(zx_job *j) { // then see j->status, and zx_job_end() it
    thread_mutex_lock(&zx_fetch_lock); int done = j->done; thread_mutex_unlock(&zx_fetch_lock);
    return done;
}
static void zx_job_end(zx_job *j) { // also if it is not over yet
    thread_mutex_lock(&zx_fetch_lock); int done = j->done; j->forgotten = 1; thread_mutex_unlock(&zx_fetch_lock);
    if( done ) zx_job_free(j);
}
