// rzx: playback of input recordings ------------------------------------------
//
// a recording is a snapshot, plus how many opcodes were fetched in each frame and what every IN returned meanwhile.
// so T-states do not matter: interrupts happen after the given number of fetches, wherever the beam is. see rzx_frame().
//
// rules are the ones in SkoolKit's rzxplay.py (Richard Dymond, https://github.com/skoolkid/skoolkit) and fuse's rzx.c:
// - fetches are counted as R does (so 2 for CB/ED/DD/FD opcodes), but the interrupt response is not counted
// - an input count of 65535 means "same as previous frame". 0 means that there is none
// - if a frame ends just after EI, INT is accepted unless next frame is a very short one (it will be accepted after that one)
// format: https://worldofspectrum.net/RZXformat.html
//
// @todo: recording. emu_rzx.h can write the files already, but we need to write .z80 or .szx snapshots first

static struct {
    byte *data; int size, next;             // whole file, and offset to next block
    byte *irb; int irb_len, irb_pos;        // unpacked recording in use
    unsigned frames;                        // frames left in there
    int in, in_end;                         // inputs left in this frame: irb[in..in_end)
    int fetches;                            // opcodes to fetch in this frame
    int tstates;                            // where the beam is when starting from a snapshot. <0 otherwise
    int loading, lost;
} rzxp;

static unsigned rzx_get32(const byte *p) { return p[0] | p[1] << 8 | p[2] << 16 | (unsigned)p[3] << 24; }

static byte *rzx_unpack(const byte *src, int len, int packed, int *outlen) { // zlib or raw. to be freed
    int cap = packed ? 1 << 16 : len, used = 0;
    byte *out = malloc(cap + 1);
    if( !packed ) return memcpy(out, src, len), *outlen = len, out;

    mz_stream z = {0};
    if( mz_inflateInit(&z) != MZ_OK ) return free(out), NULL;
    z.next_in = (void*)src, z.avail_in = len;
    for( int rc = MZ_OK; rc == MZ_OK; ) {
        if( used == cap ) out = realloc(out, (cap *= 2) + 1);
        z.next_out = out + used, z.avail_out = cap - used;
        rc = mz_inflate(&z, MZ_NO_FLUSH);
        int now = cap - (int)z.avail_out;
        if( now == used && !z.avail_in ) break; // truncated file
        used = now;
    }
    mz_inflateEnd(&z);
    return *outlen = used, out;
}

static byte *rzx_snapshot(const byte *file, int size, int at, int *len) { // block at given offset, if it is an embedded snapshot
    if( at + 17 > size || file[at] != 0x30 ) return NULL;
    unsigned blk = rzx_get32(file + at + 1), flags = rzx_get32(file + at + 5);
    if( blk < 17 || blk > (unsigned)(size - at) || (flags & 1) ) return NULL; // external snapshots are not supported
    return rzx_unpack(file + at + 17, blk - 17, flags & 2, len);
}

int guess_v1(const byte *ptr, int size);
int rzx_guess(const byte *file, int size) { // model of first snapshot
    for( int at = 10; at + 5 <= size; ) {
        int len, model = 0; byte *snap = rzx_snapshot(file, size, at, &len);
        if( snap ) return model = guess_v1(snap, len), free(snap), model ? model : 48;
        unsigned blk = rzx_get32(file + at + 1);
        if( blk < 5 || blk > (unsigned)(size - at) ) break;
        at += blk;
    }
    return 0;
}

static int rzx_next_block() { // loads snapshots, until a recording is found. returns 0 if there are no more
    int fresh = 0;
    while( rzxp.next + 5 <= rzxp.size ) {
        const byte *b = rzxp.data + rzxp.next;
        unsigned blk = rzx_get32(b + 1);
        if( blk < 5 || blk > (unsigned)(rzxp.size - rzxp.next) ) return 0;

        if( b[0] == 0x30 ) {
            int len, ok = 0; byte *snap = rzx_snapshot(rzxp.data, rzxp.size, rzxp.next, &len);
            if( snap ) {
                rzxp.loading = 1; // loaders may reset the machine. do not stop playback then
                ok = !memcmp(snap, "ZXST", 4) ? szx_load(snap, len) : sna_load(snap, len) || z80_load(snap, len);
                rzxp.loading = 0;
                free(snap);
            }
            if( !ok ) return 0;
            fresh = 1;
        }
        rzxp.next += blk;

        if( b[0] == 0x80 && blk >= 18 ) {
            free(rzxp.irb);
            rzxp.irb = rzx_unpack(b + 18, blk - 18, b[14] & 2, &rzxp.irb_len);
            rzxp.irb_pos = rzxp.in = rzxp.in_end = 0;
            rzxp.frames = rzx_get32(b + 5);
            rzxp.tstates = fresh ? rzx_get32(b + 10) & 0xFFFFF : -1; // machine keeps running if there was no snapshot
            if( rzxp.irb && rzxp.frames ) return 1;
        }
    }
    return 0;
}

static int rzx_next_frame() { // returns 0 at end of recording
    static int first, last; // inputs of previous frame
    for( rzxp.tstates = -1;; ) {
        if( !rzxp.frames ) { if( !rzx_next_block() ) return 0; first = last = 0; }
        const byte *f = rzxp.irb + rzxp.irb_pos;
        if( rzxp.irb_pos + 4 > rzxp.irb_len ) { rzxp.frames = 0; continue; }
        --rzxp.frames;

        int inputs = f[2] | f[3] << 8;
        rzxp.fetches = f[0] | f[1] << 8;
        rzxp.irb_pos += 4;
        if( inputs != 65535 ) {
            first = rzxp.irb_pos, last = first + inputs;
            if( last > rzxp.irb_len ) last = rzxp.irb_len;
            rzxp.irb_pos = last;
        }
        rzxp.in = first, rzxp.in_end = last;
        if( rzxp.fetches ) return 1;
    }
}

int rzx_input() { // next recorded input. <0 if recording does not match what we are running
    if( rzxp.in < rzxp.in_end ) return rzxp.irb[rzxp.in++];
    return rzxp.lost = 1, -1;
}

bool RZX_stop() {
    if( rzxp.loading ) return 0;
    free(rzxp.data), free(rzxp.irb);
    memset(&rzxp, 0, sizeof(rzxp));
    rzx.mode = RZX_IDLE;
    return 1;
}
void RZX_reset() {
    RZX_stop();
}
void rom_restore();
bool RZX_load(const void *ptr, int len) {
    if( len < 10 || memcmp(ptr, "RZX!", 4) ) return 0;

    RZX_stop();
    rom_restore(); // original ROM is needed: patches take a different number of fetches. see also: rom_patch_turbo(), rom_patch_klmode()
    rzxp.data = memcpy(malloc(len), ptr, len), rzxp.size = len, rzxp.next = 10;
    if( !rzx_next_frame() ) return RZX_stop(), zx_alert("Unable to start playback"), 0;
    rzx.mode = RZX_PLAYBACK;
    return 1;
}
