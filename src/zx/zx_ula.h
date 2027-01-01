// contention: http://www.zxdesign.info/memContRevision.shtml
// @todo: dotcrawl (16/48) https://spectrumforeveryone.co.uk/technical/spectrum-compatibility-issues/
// @fixme: "on Issue 1 and 2 machines that do not have the ‘spider mod’ installed, the behaviour of the ULA is to contend all I/O access. This is important, as we’ll see later."

    // @todo: floating bus https://spectrumforeveryone.com/technical/memory-contention-floating-bus/
    // @todo: floating bus https://spectrumforeveryone.com/technical/memory-contention-floating-bus/
    //
    // floating bus [16,48,128,+2]
    //
    // [ref] https://sinclair.wiki.zxnet.co.uk/wiki/Floating_bus
    // [ref] https://github.com/jsmolina/z88dk-tutorial-sp1/blob/master/floating-bus.md
    // [ref] https://softspectrum48.weebly.com/notes/category/floating-bus
    //
    // note: for +2A/+3 models, it works this way:
    // While the effect is no longer present on unused ports, it is still evident when reading from ports
    // which match a particular addressing pattern, expressed as (1+n*4), or in binary, 0000 xxxx xxxx xx01.
    // This is only evident when the memory paging ports are unlocked, otherwise they will always return FF.
    // In detail:
    // 1. It is only found on ports that follow the pattern (1 + (4 * n) && n < 0x1000) (that is, ports 1, 5, 9, 13 . . . 4093).
    // 2. The bus always returns 0xFF if bit 5 of port 32765 is set (i.e. paging is disabled), so it won’t work in 48K mode.
    // 3. Otherwise, the value returned is the value currently read by the ULA ORed with 1 (i.e. Bit 0 is always set).
    // 4. During idling intervals (i.e. when the ULA is drawing the border or in between fetching the bitmap/attribute byte), the bus latches onto the last value that was written to, or read from, contended memory, and not strictly 0xFF. This is crucial to keep in mind.
    //
    // @fixme: for floatspy.tap to be stable
    // IM2 t_offs needs to be 25->22 (128K), 29->30 (48K)

byte ulaplus_mode = 0; // 0:pal,1:mode,else:undefined
byte ulaplus_data = 0;
byte ulaplus_enabled = 0;
byte ulaplus_grayscale = 0;
byte ulaplus_registers[64+1] = {0};

static void beam_reset();
void ula_reset() {
    ulaplus_mode = 0;
    ulaplus_data = 0;
    ulaplus_enabled = 0;
    ulaplus_grayscale = 0;
    memset(ulaplus_registers, 0, sizeof(ulaplus_registers));
    beam_reset();
}


void draw_8_pixels(rgba *texture, const unsigned *palette, rgba *begin, rgba *end, byte pixel, byte attr) {
    rgba fg, bg;

    if (ulaplus_enabled) {
        fg = palette[((attr & 0xc0) >> 2) | ((attr & 0x07))];
        bg = palette[((attr & 0xc0) >> 2) | ((attr & 0x38) >> 3) | 8];
    } else {
        fg = palette[((attr >> 3) & 0x08) | (attr & 0x07)];
        bg = palette[((attr >> 3) & 0x0F)];
        pixel ^= (attr & 0x80) && ZXFlashFlag ? 0xff : 0x00;
    }

    if( texture + 8 <= end ) {
        texture[0] = pixel & 0x80 ? fg : bg;
        texture[1] = pixel & 0x40 ? fg : bg;
        texture[2] = pixel & 0x20 ? fg : bg;
        texture[3] = pixel & 0x10 ? fg : bg;
        texture[4] = pixel & 0x08 ? fg : bg;
        texture[5] = pixel & 0x04 ? fg : bg;
        texture[6] = pixel & 0x02 ? fg : bg;
        texture[7] = pixel & 0x01 ? fg : bg;
    }
    else for( int i = 0; i < 8; ++i ) if( texture + i < end ) texture[i] = pixel & (0x80 >> i) ? fg : bg; // bottom-right corner
}

// the ULA beam. a frame is a sequence of segments: vsync, border lines, and (left border + paper + right border) lines.
// CPU drives it one T-state at a time (see zx_cpu.h), so state must persist between instructions, and between frames:
// last instruction of a frame often ends a few T-states within next frame (first segment is always invisible).

struct beam {
    // where are we
    int line, part;           // current segment, see beam_next()
    int left;                 // T-states left in this segment
    unsigned frames;          // completed frames
    // what are we doing
    byte is_paper, is_contended;
    byte latch;               // +2A/+3: last byte that ULA read, or that CPU read or wrote in contended memory
    int P;                    // paper tick [0..7]
    int B;                    // border tick, since segment started
    byte snow;                // address of next fetch is disturbed by CPU. bit 7: on, bits 0-6: R
    word snow_page;           // and it comes from this RAM bank
    unsigned Ts;              // T-states since segment started
    int pixels, attribs;      // next VRAM offsets to fetch. <0 if none
    byte fetch[4];            // pixel 0x4000, attrib 0x5800, pixel 0x4001, attrib 0x5801, IDLE, IDLE, IDLE, IDLE ...
    rgba *pix, *texture;      // whole frame, and next pixel to draw. NULL if invisible
} beam;

// timing constants:
// XX(places INT, see below), TOP/BOTTOM(border scanlines)
//
// if first instruction that may accept the INT starts at T-state 0, then
//             first pixel   first contended   first byte in floating bus
// 48:         14336         14335             14338
// 128,+2:     14362         14361             14364
// +2A,+3:     14365         14361             14367 (guessed)
// Pentagon:   17985         none              none
// these are the "early" timings. machines show them until they are warm, then everything in the screen happens 1 T-state later. see: ZX_LATE
// first pixel here means that `OUT (254),A` changes the border right there if it starts 8 T-states before, or up to 5 T-states before.
//
// see: http://www.worldofspectrum.org/faq/reference/48kreference.htm and 128kreference.htm. fuse has same numbers.
// tests used: aquaplane(game), src/tests/timing.c. all of them measure this against CPU, so frames have to be exact as well.

static const struct ula_timing { int TS, XX, FIRST, TOP, BOTTOM, OFFSET_Y; } ula_timings[4] = {
    // 48K: see https://wiki.speccy.org/cursos/ensamblador/interrupciones http://www.zxdesign.info/interrupts.shtml
    // 312 scanlines = 16 vsync + 48  upper + 192 paper + 56 bottom
    // each scanline = 48 hsync + 24 border + 128 paper + 24 border = 224 TS/scanline
    // total = (16+48+192+56) * 224 = 312 * (48+24+128+24) = 312 * 224 = 69888 TS
    { 224, 29, 1, 64, 56, _24 },
    // 128K:https://wiki.speccy.org/cursos/ensamblador/interrupciones https://zx-pk.ru/threads/7720-higgins-spectrum-emulator/page4.html
    // 311 scanlines = 15 vsync + 48  upper + 192 paper + 56 bottom
    // each scanline = 48 hsync + 26 border + 128 paper + 26 border = 228 TS/scanline
    // total = (15+48+192+56) * 228 = 311 * (48+26+128+26) = 311 * 228 = 70908 TS
    { 228, 31, 1, 63, 56, _24 },
    // Pentagon: see https://worldofspectrum.net/rusfaq/index.html
    // 320 scanlines = 16 vsync + 64  upper + 192 paper + 48 bottom
    // each scanline = 32 hsync + 36 border + 128 paper + 28 border = 224 TS/scanline
    // total = (16+64+192+48) * 224 = 320 * (32+36+128+28) = 320 * 224 = 71680 TS
    // @fixme: fuse places first pixel at 17988, 3 T-states later than here. needs a test in real hardware
    { 224, 188, 0, 80, 48-1, _24+8 },
    // +2A/+3: same frame as 128K, 3 T-states later
    { 228, 28, 1, 63, 56, _24 },
};
#define ULA_LATE (ZX_LATE && ZX < 210 && !ZX_PENTAGON) // whole screen is 1 T-state later
#define ULA_TIMING (&ula_timings[ ZX_PENTAGON ? 2 : ZX >= 210 ? 3 : ZX >= 128 ])

// converts scanline to VRAM offset
#define SCANLINE(y) \
    ((((((y)%64) & 0x38) >> 3 | (((y)%64) & 0x07) << 3) + ((y)/64) * 64) << 5)

enum { BORDER_TS = 32 }; // T-states of left border that we care about

static void beam_segment(struct beam *b, int TS, int x, int y) {
    b->left = TS;
    b->Ts = 0;
    b->P = 0;
    b->B = 0;
    b->is_paper = TS == 128;
    b->is_contended = b->is_paper || TS == BORDER_TS; // contention starts a few T-states before paper. see ula_contends()
    b->snow = 0;
    b->pixels = b->attribs = -1;
    b->texture = b->pix && y >= 0 && y < _192 ? &b->pix[x + y * _256] : NULL;

    if( b->is_paper ) {
        y -= ULA_TIMING->OFFSET_Y;
        b->pixels = SCANLINE(y);
        b->attribs = 6144+((y&0xF8)<<2);
    }

    if( ZX_PENTAGON ) b->is_contended = 0; // disable further contention
    if( ZX_TURBOROM && b->is_contended && tape_feeding() ) b->is_contended = 0;
}

static int beam_next(struct beam *b) { // moves to next segment. returns true if a new frame has started
    const struct ula_timing *t = ULA_TIMING;
    const int FIRST_PAPER = 1 + t->TOP - t->FIRST, LAST_LINE = FIRST_PAPER + 192 + t->BOTTOM;

    // next part of same scanline
    if( b->line >= FIRST_PAPER && b->line < FIRST_PAPER + 192 && b->part < 2 ) {
        int y = t->OFFSET_Y + b->line - FIRST_PAPER;
        if( ++b->part == 1 ) beam_segment(b, 128, BORDER_TS*2, y);
        else beam_segment(b, t->TS - 128 - BORDER_TS, (128+BORDER_TS)*2, y);
        return 0;
    }

    // next scanline
    b->part = 0;
    if( ++b->line > LAST_LINE ) b->line = 0, b->frames++;

    if( b->line == 0 ) return beam_segment(b, t->TS - t->XX + ULA_LATE, 0, -1), 1;
    if( b->line == LAST_LINE ) return beam_segment(b, t->XX - ULA_LATE, 0, -1), 0;

    int y = t->OFFSET_Y + b->line - FIRST_PAPER;
    beam_segment(b, b->line >= FIRST_PAPER && b->line < FIRST_PAPER + 192 ? BORDER_TS : t->TS, 0, y);
    return 0;
}

static int beam_is_last(struct beam *b) { // true if this is the last segment of the frame
    const struct ula_timing *t = ULA_TIMING;
    return b->line == 1 + t->TOP - t->FIRST + 192 + t->BOTTOM;
}

int beam_tstates(void) { // T-states since INT. 0 if next frame is about to start
    zx_settle();
    const struct ula_timing *t = ULA_TIMING;
    if( beam.line == 9999 || (beam.left <= 0 && beam_is_last(&beam)) ) return 0;
    if( beam.line == 0 ) return beam.Ts;
    return t->TS - t->XX + ULA_LATE + (beam.line - 1) * t->TS + (beam.part > 1 ? BORDER_TS + 128 : beam.part > 0 ? BORDER_TS : 0) + beam.Ts;
}

static void beam_reset() { // next T-state will be first one of a frame
    memset(&beam, 0, sizeof(beam));
    beam.line = 9999;
    lazy.owed = lazy.room = 0;
    floating_bus = NULL;
}

// snow: ULA does not stop the CPU during refresh cycles. so if I register points to contended memory, both of them drive the
// memory at same time. there are two cases, given the T-state of ULA cycle (1..8, pixels are read at 3) where T4 of M1 happens:
// 3: R replaces the lower 7 bits of the address of both pixels and attributes. they may come from another bank as well
// 5: ULA misses the second pair of bytes, and shows the first pair again
// +2A, +3 and Pentagon have no snow. see: https://hype.retroscene.org/blog/1089.html (Weiv, TheMartian)
static void ula_snow(struct beam *b) {
    int screen = page128 & 8 ? 7 : 5, bank = (bus_addr & 0xC000) == 0xC000 ? page128 & 7 : 5;
    b->snow = 128 | (bus_addr & 127);
    b->snow_page = bank & 4 ? screen : screen & 3;
}
static int is_contended_addr(word addr);
int ula_snows(byte i) { // called on every opcode, so be quick
    return (i & 0x40) && ZX < 210 && !ZX_PENTAGON && beam.is_paper && is_contended_addr(i << 8);
}

static inline void beam_tick(struct beam *b) { // fetch from VRAM, and draw
    // see: https://sinclair.wiki.zxnet.co.uk/wiki/Floating_bus
    floating_bus = NULL;
    if( b->is_paper ) {
        if( b->P < 4 ) {
            byte *v = VRAM, *fetch = b->fetch;
            floating_bus = fetch + b->P;
            /**/ if(b->P == 0) {
                b->snow = 0;
                if( bus_ctl == BUS_REFRESH ) ula_snow(b);
                fetch[0] = b->snow ? RAM_BANK(b->snow_page)[(b->pixels & ~127) | (b->snow & 127)] : v[b->pixels];
                b->pixels++;
            }
            else if(b->P == 1) {
                fetch[1] = b->snow ? RAM_BANK(b->snow_page)[(b->attribs & ~127) | (b->snow & 127)] : v[b->attribs];
                b->attribs++;
            }
            else if(b->P == 2) {
                b->snow = bus_ctl == BUS_REFRESH; // second pair is lost: first one is shown twice
                fetch[2] = b->snow ? fetch[0] : v[b->pixels];
                b->pixels++;
            }
            else {
                fetch[3] = b->snow ? fetch[1] : v[b->attribs];
                b->attribs++;
                // Output 16 pixels every 8 cycles
                if( b->texture )
                    draw_8_pixels( (b->texture += 8) - 8, ZXPalette, b->pix, &b->pix[_255 + _191 * _256], fetch[0], fetch[1]),
                    draw_8_pixels( (b->texture += 8) - 8, ZXPalette, b->pix, &b->pix[_255 + _191 * _256], fetch[2], fetch[3]);
            }
        }
        if( b->P < 4 ) b->latch = b->fetch[b->P];
        b->P = (b->P+1) & 7;
    } else {
        if( (b->B++/*ticks*/ & 3) == 1 )
            if( b->texture )
                draw_8_pixels( (b->texture += 8) - 8, ZXPalette, b->pix, &b->pix[_255 + _191 * _256], 0xFF, ZXBorderColor); // | 64);
    }
    ++b->Ts;
    --b->left;
}

static inline void beam_char(struct beam *b) { // same as 8 x beam_tick(), when b->P is 0 and there is no snow
    byte *v = VRAM, *fetch = b->fetch;
    fetch[0] = v[b->pixels++], fetch[1] = v[b->attribs++];
    fetch[2] = v[b->pixels++], fetch[3] = b->latch = v[b->attribs++];
    if( b->texture ) {
        draw_8_pixels( b->texture + 0, ZXPalette, b->pix, &b->pix[_255 + _191 * _256], fetch[0], fetch[1] );
        draw_8_pixels( b->texture + 8, ZXPalette, b->pix, &b->pix[_255 + _191 * _256], fetch[2], fetch[3] );
        b->texture += 16;
    }
    floating_bus = NULL, b->snow = 0;
    b->Ts += 8, b->left -= 8;
}

static int is_contended_addr(word addr) {
    if( (addr & 0xC000) == 0x4000 ) return 1; // equivalent to (addr >= 0x4000 && addr < 0x8000)
    if( (addr & 0xC000) != 0xC000 ) return 0;
    // Contention is also applied if the address is between 0xc000 and 0xffff on a 128K Spectrum with a contended RAM bank paged into that address range. Note: 48K always has bank 0 paged in, which is not contended
    // 16/48/128/+2: pages 1,3,5,7 are contended (1), 0,2,4,6 not contended (0) -> so mask is 0001 (1)
    // +2A/+3:       pages 4,5,6,7 are contended (1), 0,1,2,3 not contended (0) -> so mask is 0100 (4)
    unsigned bank = page128&7; // (unsigned)(MEMr[addr >> 14] - mem) / 0x4000;
    return !!(bank & (ZX >= 210 ? 4 : 1));
}

void ula_latch(word addr, byte value) { // called on every memory access, so be quick
    if( ZX >= 210 && is_contended_addr(addr) ) zx_settle(), beam.latch = value;
}

static inline int bus_contends() { // true if ULA could stop the CPU during this T-state
    // see: https://sinclair.wiki.zxnet.co.uk/wiki/Contended_memory
    // see: https://sinclair.wiki.zxnet.co.uk/wiki/Contended_I/O
    // see: http://www.zxdesign.info/memContRevision.shtml
    //
    // I/O operations, 16/48/128/+2. N: no contention, C: stops if needed (+2A/+3 do not contend them)
    //
    // A15-A14 in contended page | A0 Low bit | T1 T2 T3 T4
    //        No                 |      0     | N  C  N  N
    //        No                 |      1     | N  N  N  N
    //        Yes                |      0     | C  C  N  N
    //        Yes                |      1     | C  C  C  C
    if( bus_ctl >= BUS_HOLD ) return 0;
    if( ZX >= 210 && bus_ctl != BUS_MREQ ) return 0;
    if( bus_ctl == BUS_IORQ2 && !(bus_addr & 1) ) return 1;
    return is_contended_addr(bus_addr);
}

static inline int ula_contends() { // true if CPU clock is stopped during next T-state. border has no contention
    if( !beam.is_contended ) return 0;
    int x = (int)beam.Ts + (beam.is_paper ? 2 : 2 - BORDER_TS); // T-states since first pixel of this scanline
    if( ZX >= 210 ) return x >= -4 && x < 125 && (x & 7) != 5; // 10765432 pattern. see: Timing Test v0.3 in a real +3
    return x >= -1 && x < 127 && (x & 7) != 5 && (x & 7) != 6; // 65432100 pattern
}

static void zx_ticks_idle(int n) { // n T-states where nothing can stop the CPU
    if( beam.is_paper ) for( int i = 0; i < n; ) {
        if( beam.P || n - i < 8 ) { beam_tick(&beam), ++i; continue; }
        beam_char(&beam), i += 8;
    }
    else {
        if( beam.texture ) // draws when (B&3)==1. see beam_tick()
            for( int i = (beam.B + n + 2) / 4 - (beam.B + 2) / 4; i > 0; --i )
                draw_8_pixels( (beam.texture += 8) - 8, ZXPalette, beam.pix, &beam.pix[_255 + _191 * _256], 0xFF, ZXBorderColor );
        beam.B += n, beam.Ts += n, beam.left -= n, floating_bus = NULL;
    }
    ticks += n;
    audio_lag += n;
    fdc_tick(n);
    if( mic_on ) tape_ticks += n;
    int_counter -= int_counter > 0 ? n : 0;
}

// fast z80: everything else runs at usual speed, so frames and AY music last the same. beeper sounds are made by cpu, so they are higher.
// cpu is never stopped by ULA then. tapes, disks and replays need the real speed.
static int turbo_ticks; // cpu T-states that machine did not notice yet
static int zx_turbo_allowed() { return !mic_on && rzx.mode != RZX_PLAYBACK && disk_idle >= 100; }
int zx_turbo() { // cpu speed: 1, 2 or 4
    return ZX_FASTZ80 % 3 && zx_turbo_allowed() ? 1 << ZX_FASTZ80 : 1;
}
static int turbo_skip(int n) { // n cpu T-states. returns how many of them belong to the machine
    int speed = zx_turbo(); if( speed == 1 ) return n;
    n += turbo_ticks, turbo_ticks = n % speed;
    if( int_counter > 32 / speed ) int_counter = 32 / speed; // INT lasts the same for the cpu, or it would be served twice
    bus_ctl = BUS_HOLD;
    return n / speed;
}

// auto: games that are late get some extra cpu time, while everything else is stopped. so they do not slow down when there are many things in the screen.
// - games that wait for next frame: late if they are not waiting at the end of it. see: late_frame()
// - games that do not wait (exolon): they read keyboard once or twice per loop. late if it takes longer than usual since last time. see: late_loop()
// if they are late all the time, then it is not late but usual. so each screen has its own pace: 25 fps games are still so.
enum { LATE_KEYS = 8, LATE_LOG = 32, LATE_RUN = 12 }; // LATE_RUN: times in a row that it is late, until we believe that it is the usual
static struct late {
    int every, run, since, waits;      // frames that game needs usually, times in a row that it needed more, frames since it was waiting, and since it waited at all
    struct { word pc; int pos, run, T[LATE_LOG]; } keys[LATE_KEYS]; // T-states from each place that reads the keyboard until next one
    int key, usual, buzz;              // current one, its usual T-states (0: unknown), and times that speaker moved
    int room;                          // T-states that we could add now: a loop never goes more than 1.5x faster for long
    int next, spk;                     // next in keys[] to be used, and speaker as it was
    int64_t when;                      // ticks when it was read. extra time counts as well
} late;
static int late_extra; // T-states left, while machine is stopped
extern int late_in;    // address of last keyboard read. 0 if none

static int late_ready(int reset) { // to be called before every instruction. true while game keeps on waiting
    static struct { word r[8]; int age, span, hits, last; } was;
    if( reset ) was.age = was.hits = was.last = 0, was.span = 16, was.r[0] = ~PC(cpu);
    if( cpu.halt_line ) return 1;
    if( ++was.last > 256 ) was.hits = 0;
    if( was.r[0] == PC(cpu) && was.r[1] == AF(cpu) && was.r[2] == BC(cpu) && was.r[3] == DE(cpu) && was.r[4] == HL(cpu) &&
        was.r[5] == IX(cpu) && was.r[6] == IY(cpu) && was.r[7] == SP(cpu) ) ++was.hits, was.last = 0;
    if( ++was.age >= was.span ) {
        was.age = 0, was.span = was.span < 256 ? was.span * 2 : 16;
        was.r[0] = PC(cpu), was.r[1] = AF(cpu), was.r[2] = BC(cpu), was.r[3] = DE(cpu), was.r[4] = HL(cpu);
        was.r[5] = IX(cpu), was.r[6] = IY(cpu), was.r[7] = SP(cpu);
    }
    return was.hits >= 8;
}
static int late_run(int T, int keys) { // runs cpu only, until game waits or reads keyboard. T-states at most. returns how many
    zx_settle();
    if( !keys ) late_ready(1);
    int ready = 0;
    for( late_extra = T, late_in = 0; late_extra > 1 && !ready; ready = keys ? late_in : late_ready(0) ) zx_cpu_step();
    for( int i = 0; i < 64 && zx_cpu_busy(); ++i ) zx_cpu_step();
    T -= late_extra, late_extra = 0;
    late.when -= T;
    return T;
}
static void late_frame(int ready) { // end of frame
    ++late.since, ++late.waits;
    late.room += ZX_TS / 2; if( late.room > ZX_TS * 3 ) late.room = ZX_TS * 3;
    if( !ready && late.since == late.every && !int_line && !zx_int && zx_turbo_allowed() ) {
        late_run(ZX_TS * 2, 0);
        if( late_ready(0) ) ready = 1, ++late.since; // it would have been late
    }
    if( !ready ) return;
    int n = late.since; late.since = late.waits = 0;
    if( n <= late.every || !late.every ) late.every = n, late.run = 0; // as fast as ever
    else if( ++late.run >= LATE_RUN ) late.every = n, late.run = 0;
    if( late.every > 4 ) late.every = 0;
}
static void late_loop() { // keyboard was read
    int pc = late_in, T = ticks - late.when; late_in = 0;
    if( T < 0 ) late.when = ticks; // machine was reset
    if( T < 8000 ) { if( late.key >= 0 && late.keys[late.key].pc == pc ) return; if( T < 3000 ) return; } // same read
    if( late.key >= 0 && T < 1000000 && late.buzz < 16 ) {
        int *v = late.keys[late.key].T, *run = &late.keys[late.key].run;
        v[late.keys[late.key].pos++ % LATE_LOG] = T;
        *run = late.usual && T > late.usual * 3 / 2 ? *run + 1 : 0;
        if( *run >= LATE_RUN ) *run = late.keys[late.key].pos = 0, memset(v, 0, sizeof(late.keys[0].T)); // other screen
    }
    int k = 0; while( k < LATE_KEYS && late.keys[k].pc != pc ) ++k;
    if( k == LATE_KEYS ) { k = late.next++ % LATE_KEYS; memset(&late.keys[k], 0, sizeof(late.keys[k])), late.keys[k].pc = pc; }
    int num = late.keys[k].pos < LATE_LOG ? late.keys[k].pos : LATE_LOG, best[LATE_LOG];
    for( int i = 0; i < num; ++i ) { int v = late.keys[k].T[i], j = i; for( ; j > 0 && best[j-1] > v; --j ) best[j] = best[j-1]; best[j] = v; }
    late.key = k, late.when = ticks, late.buzz = 0, late.usual = num < 8 || best[num / 2] > best[num / 5] * 7 / 4 ? 0 : best[num / 5]; // not the shortest, just a good one. 0 if there is no clear one
}
static void late_step() { // before every instruction
    if( late.spk != spk ) late.spk = spk, ++late.buzz;
    if( late_in ) late_loop();
    if( late.usual && late.waits > 50 && late.buzz < 16 && !int_line && !zx_int && (int64_t)ticks - late.when > late.usual && late.room > 8000 && zx_turbo_allowed() )
        late.room -= late_run(late.room, 1), late.usual = 0;
}

static void zx_tick_();
static void zx_ticks_(int n) {
    int contends = bus_contends();
    while( n > 0 ) {
        int m = beam.left < n ? beam.left : n;
        if( zx_int || (beam.is_contended && contends) ) m = 0;
        if( int_counter > 0 && int_counter <= m ) m = 0; // INT line is about to change
        if( m > 0 ) zx_ticks_idle(m), n -= m;
        else zx_tick_(), --n;
    }
}

static void zx_tick_() { // 1 CPU T-state, plus all the T-states that the ULA steals from CPU before it
    for( int stopped = 1; stopped; ) {
        if( beam.left <= 0 ) zx_int |= beam_next(&beam);
        stopped = ula_contends() && bus_contends();
        beam_tick(&beam);

        ++ticks;
        ++audio_lag;
        fdc_tick(1);
    }

    tape_ticks += !!mic_on; // tick tape after contention, otherwise turborom will break

    // clear INT pin after 32/36 ticks
    if( int_counter > 0 ) if( !--int_counter ) int_line = 0;

    if( zx_int ) {
        zx_int = 0;
        if( rzx.mode == RZX_PLAYBACK ) return; // see rzx_frame()

        // request vblank interrupt
        int_line = 1;

        // hold the INT pin for 32/36 ticks
        int_counter = 32 + 4 * (ZX == 128 || ZX == 200 || ZX_PENTAGON);
    }
}

void zx_settle() { // runs the T-states that were waiting. see cpu_ticks()
    int n = lazy.owed, ctl = bus_ctl; lazy.owed = lazy.room = 0;
    if( n ) bus_ctl = BUS_HOLD, zx_ticks_idle(n), bus_ctl = ctl;
}
void zx_ticks(int n) { // same as calling zx_tick() n times
    zx_settle();
    if( late_extra > 0 ) { late_extra = late_extra > n ? late_extra - n : 1; return; }
    if( ZX_FASTZ80 % 3 ) { zx_ticks_(turbo_skip(n)); return; }

    // could they wait?
    if( !zx_int && fdc.phase != EXEC_PHASE ) {
        int room = beam.left - 1; // somebody has to see the end of the segment
        if( int_counter > 0 && room >= int_counter ) room = int_counter - 1;
        for( int i = 0; i < 4; ++i ) lazy.stops[i] = beam.is_contended && is_contended_addr(i << 14);
        if( n <= room && !(beam.is_contended && bus_contends()) ) { lazy.owed = n, lazy.room = room - n; return; }
    }
    zx_ticks_(n);
}
void zx_tick() {
    zx_settle();
    if( late_extra > 0 ) { late_extra -= late_extra > 1; return; }
    if( !(ZX_FASTZ80 % 3) || turbo_skip(1) ) zx_tick_();
}

#define CLAMP(v, minv, maxv) ((v) < (minv) ? (minv) : (v) > (maxv) ? (maxv) : (v))
#define REMAP(var, src_min, src_max, dst_min, dst_max) \
    (dst_min + ((CLAMP(var, src_min, src_max) - src_min) / (float)(src_max - src_min)) * (dst_max - dst_min))

void beam_seek(int ts) { // places the beam, T-states since INT. CPU does not run meanwhile
    beam_reset(), int_line = int_counter = zx_int = 0;
    if( ts <= 0 || ts >= 80000 ) return;
    beam.pix = NULL, bus_ctl = BUS_IDLE;
    int hold = 32 + 4 * (ZX == 128 || ZX == 200 || ZX_PENTAGON);
    if( ts < hold ) int_line = 1, int_counter = hold - ts;
    for( beam_next(&beam); ts > 0; --ts ) {
        if( beam.left <= 0 ) beam_next(&beam);
        beam_tick(&beam);
    }
}

static void rzx_frame(rgba *pix) { // same as frame(), but interrupts happen after a number of opcode fetches
    static int ei_pending = 0;
    beam_reset();
    beam.pix = pix;
    beam_next(&beam);
    for( ; rzxp.tstates > 0; --rzxp.tstates ) { // recording may start anywhere in a frame
        if( beam.left <= 0 ) beam_next(&beam);
        beam_tick(&beam);
    }

    if( rzxp.tstates < 0 && cpu.iff1 && !ei_pending ) { // snapshots do not start with an INT
        cpu.data.uint8_array[0] = 0; // forget about any EI
        int_line = 1, zx_cpu_step(), int_line = 0;
    }

    for( uint64_t end = cpu_fetches + rzxp.fetches; cpu_fetches < end || zx_cpu_busy(); ) zx_cpu_step();

    zx_settle();
    for( unsigned now = beam.frames; now == beam.frames && beam.frames < 2; ) { // draw what is left
        bus_ctl = BUS_IDLE;
        if( beam.left <= 0 ) { beam_next(&beam); continue; }
        beam_tick(&beam);
    }
    beam.line = 9999, beam.left = 0; // next frame is a new one, whatever comes next
    zx_int = 0;
    audio_sync();

    int was_ei = cpu.data.uint8_array[0] == 0xFB;
    if( rzxp.lost ) RZX_stop(), zx_alert(".rzx playback stopped: it does not match this machine");
    else if( !rzx_next_frame() ) RZX_stop();
    ei_pending = rzx.mode == RZX_PLAYBACK && was_ei && rzxp.fetches <= 2;
}

void frame(int drawmode, int do_sim) { // no render (<0), whole frame (0), scanlines (1)
    // drawmode < 0 (no render), == 0 (frame based), > 0 (scanline based)
    rgba *pix = drawmode < 0 ? NULL : zx_fb;

    if( !do_sim ) {
        // draw current VRAM only. machine does not advance
        byte *bus = floating_bus;
        byte ctl = bus_ctl; bus_ctl = BUS_IDLE; // no snow
        struct beam b = {0}; b.line = 9999; b.pix = pix;
        while( b.frames < 2 ) { if( b.left <= 0 ) beam_next(&b); if( b.frames < 2 ) beam_tick(&b); }
        floating_bus = bus, bus_ctl = ctl;
        return;
    }

    // notify new frame
    frame_new();

    if( rzx.mode == RZX_PLAYBACK ) { rzx_frame(pix); return; }

    turbo_ticks = 0; // so it does not have to be saved
    // run until beam enters next frame. do not stop between a DD/FD prefix and its opcode
    beam.pix = pix;
    if( beam.left <= 0 ) zx_int |= beam_next(&beam);
    int watch = ZX_FASTZ80 == 3, ready = 0; if( watch ) late_ready(1), late_in = 0;
    for( unsigned now = beam.frames; now == beam.frames && !(beam.left == 0 && beam_is_last(&beam)); ) {
        if( watch ) late_step(), ready = late_ready(0);
        zx_cpu_step();
    }
    for( int i = 0; i < 64 && zx_cpu_busy(); ++i ) zx_cpu_step();
    if( watch ) late_frame(ready);

    audio_sync();

    // emulate faulty ZX_HAL10H8 chip as used in 128/+2 models
    // http://www.worldofspectrum.org/forums/showthread.php?t=38284
    // https://sinclair.wiki.zxnet.co.uk/wiki/ZX_Spectrum_128#HAL_bugs
    // seen: 2 frames after loading BlackLamp(128), 3000 frames while loading HuntForRedOctober(128)
    if( ZX_HAL10H8 )
    if( (ZX|ZX_PENTAGON) == 128 || ZX == 200 ) {
        static int seen = 0;
        if( I(cpu) & 0xC0 ) {
            int bank = (page128 & 7);
            int is_contended_bank = bank & 1; // Banks 1, 3, 5, 7 are contended
            int doit = 0;
            if( I(cpu) >= 0x40 && I(cpu) < 0x80 ) doit = 1; // @todo: ula corruption instead? [0x4000-0x7fff]
            if( I(cpu) >= 0xC0 && is_contended_bank ) doit = 1; // contended bank in [0xc000-0xffff]
            if( doit ) {
                seen = (seen + 1) * !!(I(cpu) & 0xC0);
                printf("HAL10 I=$%02x[bank:%d] (seen %d frames)\n", I(cpu), I(cpu) < 0xC0 ? 2 : bank, seen);
                // PC(cpu) = 0;
            } else {
                seen = 0;
            }
        } else {
            seen = 0;
        }
    }

}
