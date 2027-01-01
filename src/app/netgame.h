// netgame: glue between netplay (net/netplay.h) and our machine. no UI here, so it can be tested. see: tests/netplay.c
//
// inputs of both players are merged, as if both were sitting at the same Spectrum: keyboards are a single one, and so are
// joysticks. so players should use different keys/joysticks, as they would do in 1985.

enum { NETGAME_VERSION = 6, NETGAME_SLOT = 11 }; // quicksave slots

// options that change the behavior of the machine must be the same in both ends. we restore yours when session is over
#define NETGAME_OPTIONS(X) \
    X(ZX_TURBOROM) X(ZX_KLMODE) X(ZX_ULAPLUS) X(ZX_MOUSE) X(ZX_AUTOPLAY) X(ZX_AUTOSTOP) X(ZX_FLASHLOAD) X(ZX_MULTIFACE) \
    X(ZX_DISCIPLE) X(ZX_AUTOLOCALE) X(ZX_AUTOLOAD) X(ZX_HAL10H8) X(ZX_TURBOSOUND) X(ZX_AY) X(ZX_FASTZ80) X(ZX_LATE)

enum { NETGAME_PATCHES = 1
    #define X(opt) +1
    NETGAME_OPTIONS(X)
    #undef X
}; // position of rom_patches in options[]

struct netgame_header { // little endian
    char magic[4]; int version, quicksave;
    int options[32];
    uint64_t media;     // hash. 0 if none
    char media_id[64];  // zxdb "#id#slot", or a title
    // tape + disk
    int voc_pos, voc_count, voc_units, mic, mic_on, tape_hz, autoplay, autostop, autoplay_freq, autoplay_numreads, tap_pos, track, flipped;
    uint64_t tape_ticks;
    int kempston_mouse, tape_frame, flash;
    int rawlen;         // size of uncompressed .sav, that follows
};

static struct { int num, active; int options[32]; } netgame_backup;
static int netgame_same_media; // both players have same tape/disk
static int (*netgame_find_media)(const char *id, uint64_t hash); // host may load media that peer is using. returns 1 on success

static uint64_t netgame_fnv(uint64_t h, const void *ptr, size_t len) {
    const byte *p = ptr;
    for( ; len >= 8; len -= 8, p += 8 ) { uint64_t v; memcpy(&v, p, 8); h = (h ^ v) * 0x100000001b3ull; h ^= h >> 32; }
    for( ; len; --len ) h = (h ^ *p++) * 0x100000001b3ull;
    return h;
}
static uint64_t netgame_media_hash() { // tape or disk contents
    uint64_t h = 0;
    if( voc_len > LEAD_SILENCE ) h = netgame_fnv(1469598103934665603ull, voc, voc_len * (uint64_t)sizeof(voc[0]) );
    if( ZX == 300 && driveA.tracks ) for( int t = 0; t < driveA.tracks; ++t ) for( int s = 0; s <= driveA.sides; ++s )
        if( driveA.track[t][s].data ) h = netgame_fnv(h + 1, driveA.track[t][s].data, driveA.track[t][s].size);
    for( int i = 0; i < NUM_FDI_DRIVES; ++i ) if( fdd[i].Data ) h = netgame_fnv(h + 1, fdd[i].Data, fdd[i].DataSize);
    return h;
}

static void netgame_save(int slot) { quicksave(NETGAME_SLOT + slot); }
static void netgame_load(int slot) { quickload(NETGAME_SLOT + slot); }
static uint32_t netgame_hash(int slot) {
    struct quicksave *c = &quicksaves[NETGAME_SLOT + slot];
    uint64_t h = netgame_fnv(1469598103934665603ull, c->mem, 0x4000 * 8);
    word regs[] = { PC(c->cpu), SP(c->cpu), AF(c->cpu), BC(c->cpu), DE(c->cpu), HL(c->cpu), IX(c->cpu), IY(c->cpu), c->page128, c->page2a };
    h = netgame_fnv(h, regs, sizeof(regs));
    h = netgame_fnv(h, &c->ticks, sizeof(c->ticks));
    return (uint32_t)(h ^ h >> 32);
}

static void netgame_read_input(netplay_input *i) { // whatever this user is pressing
    static const byte at[8][2] = { {4,1},{3,1},{2,1},{1,1},{1,2},{2,2},{3,2},{4,2} };
    for( int k = 0; k < 8; ++k ) i->b[k] = keymap[at[k][0]][at[k][1]];
    i->b[8] = kempston, i->b[9] = kempston2, i->b[10] = fuller;
}
static void netgame_write_input(const netplay_input *i) {
    static const byte at[8][2] = { {4,1},{3,1},{2,1},{1,1},{1,2},{2,2},{3,2},{4,2} };
    for( int k = 0; k < 8; ++k ) keymap[at[k][0]][at[k][1]] = i->b[k];
    kempston = i->b[8], kempston2 = i->b[9], fuller = i->b[10];
}
static void netgame_step(const netplay_input *mix, int f, int visible) {
    netgame_write_input(mix);
    memset(&zx_input, 0, sizeof(zx_input));
    ZX_MOUSE_AUTOFIRE_BUTTON = 0;
    nextkey = 0;
    ZXFlashFlag = f >> 4 & 1;
    int audio = do_audio; do_audio = visible && audio;
    frame(visible ? 1 : -1, 1);
    do_audio = audio;
}

static void netgame_get_options(int *o) { int i = 0;
    #define X(opt) o[i++] = opt;
    NETGAME_OPTIONS(X)
    #undef X
    o[i++] = issue2; o[i++] = rom_patches;
}
static void netgame_set_options(const int *o) { int i = 0;
    #define X(opt) opt = o[i++];
    NETGAME_OPTIONS(X)
    #undef X
    issue2 = o[i++]; i++;
}

static uint8_t *netgame_pack(int *len) {
    RZX_reset(); // replays are only for one
    struct netgame_header h; memset(&h, 0, sizeof(h));
    memcpy(h.magic, "ZXNP", 4), h.version = NETGAME_VERSION, h.quicksave = sizeof(struct quicksave);

    ZX_MOUSE = 0; // both pointers cannot be merged
    netgame_get_options(h.options);
    h.media = netgame_media_hash();
    snprintf(h.media_id, sizeof(h.media_id), "%s", ZX_MEDIA && ZX_MEDIA[0] == '#' ? ZX_MEDIA : ""); // never tell local paths
    h.voc_pos = voc_pos, h.voc_count = voc_count, h.voc_units = voc_units, h.mic = mic, h.mic_on = mic_on, h.tape_hz = tape_hz;
    h.autoplay = autoplay, h.autostop = autostop, h.autoplay_freq = autoplay_freq, h.autoplay_numreads = autoplay_numreads;
    h.tap_pos = TAP_sof ? TAP_pof - TAP_sof : 0, h.track = driveA.current_track, h.flipped = driveA.flipped, h.tape_ticks = tape_ticks;
    h.kempston_mouse = kempston_mouse, h.tape_frame = tape_frame, h.flash = ZXFlashFlag;

    byte *raw = 0; int rawlen = 0;
    for( FILE *fp = tmpfile(); fp; fclose(fp), fp = 0 ) {
        if( !export_state(fp) ) continue;
        rawlen = ftell(fp); rewind(fp);
        raw = malloc(rawlen); if( fread(raw, 1, rawlen, fp) != rawlen ) free(raw), raw = 0;
    }
    if( !raw ) return 0;
    h.rawlen = rawlen;
    unsigned max = deflate_bounds(rawlen, 6);
    byte *out = malloc(sizeof(h) + max + 64);
    memcpy(out, &h, sizeof(h));
    unsigned n = deflate_encode(raw, rawlen, out + sizeof(h), max, 6);
    free(raw);
    if( !n ) return free(out), (uint8_t*)0;
    *len = sizeof(h) + n;
    return out;
}

enum { NETGAME_WITH_MEDIA = 1, NETGAME_WITHOUT_MEDIA = 2 };

static int netgame_unpack(const uint8_t *data, int len, int answer) { // answer: 0 if we are the guest
    RZX_reset();
    struct netgame_header h;
    if( len <= (int)sizeof(h) ) return 0;
    memcpy(&h, data, sizeof(h)); h.media_id[sizeof(h.media_id)-1] = 0;
    if( memcmp(h.magic, "ZXNP", 4) || h.version != NETGAME_VERSION || h.quicksave != sizeof(struct quicksave) ) return 0;
    if( h.rawlen <= 0 || h.rawlen > (1 << 20) ) return 0;

    // uncompress and check: this comes from the network. a .sav is: header, ports (variable), then 4+16 pages with their size
    byte *raw = calloc(1, h.rawlen + 64);
    unsigned n = deflate_decode(data + sizeof(h), len - sizeof(h), raw, h.rawlen);
    int ok = n == (unsigned)h.rawlen && h.rawlen > 100 && raw[0] == 'X' && raw[1] == 'p';
    if( ok ) {
        int at = h.rawlen - 20 * (2 + 0x4000); ok = at >= 50;
        for( int i = 0; ok && i < 20; ++i, at += 2 + 0x4000 ) ok = raw[at] == 0x40 && raw[at+1] == 0;
        int model = raw[4] << 8 | raw[5]; ok = ok && ( model == 16 || model == 48 || model == 128 || model == 200 || model == 210 || model == 300 );
    }
    FILE *fp = ok ? tmpfile() : 0;
    if( fp ) fwrite(raw, 1, h.rawlen, fp), rewind(fp);
    free(raw);
    if( !fp ) return 0;

    // same tapes and disks? if not, both play without them: machine must be the same in both ends
    uint64_t mine = netgame_media_hash();
    if( !answer && mine != h.media && h.media && netgame_find_media && h.media_id[0] == '#' && netgame_find_media(h.media_id, h.media) ) mine = netgame_media_hash();
    if( !answer ) answer = mine == h.media ? NETGAME_WITH_MEDIA : NETGAME_WITHOUT_MEDIA;
    if( answer == NETGAME_WITHOUT_MEDIA ) eject(0);

    if( !netgame_backup.active ) netgame_get_options(netgame_backup.options), netgame_backup.active = 1;
    netgame_set_options(h.options);

    ok = import_state(fp, KEEP_MEDIA);
    fclose(fp);
    netgame_set_options(h.options); // boot() may have changed some
    rom_patches = h.options[NETGAME_PATCHES];

    // whatever .sav does not hold
    fdc_reset(); Reset1793(&wd, fdd, WD1793_KEEP);
    driveA.current_track = h.track, driveA.flipped = h.flipped;
    tape_play(0);
    voc_pos = h.voc_pos >= 0 && h.voc_pos < voc_len ? h.voc_pos : 0, voc_count = h.voc_count, voc_units = h.voc_units;
    memset(&q, 0, sizeof(q)); if( voc_len ) q = mic_read_tapeblock(voc_pos);
    mic = h.mic, mic_on = h.mic_on && voc_len, tape_level = LEVEL_FLIP, tape_tstate = 0;
    if( TAP_sof ) TAP_pof = h.tap_pos >= 0 && h.tap_pos <= TAP_eof - TAP_sof ? TAP_sof + h.tap_pos : TAP_eof;
    tape_hz = h.tape_hz, autoplay = h.autoplay, autostop = h.autostop, autoplay_freq = h.autoplay_freq, autoplay_numreads = h.autoplay_numreads;
    tape_maybe = 0, tape_mark = tape_here = tape_position(), tape_ticks = 0, tape_frame = h.tape_frame, kempston_mouse = 0;
    netgame_same_media = answer == NETGAME_WITH_MEDIA;
    return ok ? answer : 0;
}

static void netgame_restore() { // session is over: give user his options back
    if( !netgame_backup.active ) return;
    netgame_backup.active = 0;
    int patches = rom_patches, keyboard = issue2;
    netgame_set_options(netgame_backup.options);
    rom_patches = patches, issue2 = keyboard; // belong to running machine
}

static struct netplay_machine netgame_machine() {
    struct netplay_machine m = { netgame_save, netgame_load, netgame_hash, netgame_step, netgame_pack, netgame_unpack };
    return m;
}
