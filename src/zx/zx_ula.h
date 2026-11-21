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
    int P;                    // paper tick [0..7]
    int B;                    // border tick
    unsigned Ts;              // T-states since segment started
    int pixels, attribs;      // next VRAM offsets to fetch. <0 if none
    byte fetch[4];            // pixel 0x4000, attrib 0x5800, pixel 0x4001, attrib 0x5801, IDLE, IDLE, IDLE, IDLE ...
    rgba *pix, *texture;      // whole frame, and next pixel to draw. NULL if invisible
} beam;

// timing constants:
// XX(T-states between INT and top-left of first scanline), ADD(extra T-states at end of frame), TOP/BOTTOM(border scanlines)
//
// tests used:
// debugbreak[48/128/Plus3/Pentagon].z80 to test the scanline Y/INT placement
// megashock[48/128].z80 to test the frame length (69888/70908)
// bonanzabros.dsk wont work if INT is not placed in scanlineY >= 3
//
// games that are sensitive to INT placement:
// 48: aticatac(game), sidewize(game), parapshock(menu), arkanoid(game),
// 128: blacklamp128(game) (I is set to 0x4000-0x7fff range for a couple of frames, might be that?)
// +3: bonanzabros.dsk(menu),
// ANY: floatspy.tap, overscan.tap,

static const struct ula_timing { int TS, XX, ADD, FIRST, TOP, BOTTOM, OFFSET_Y; } ula_timings[3] = {
    // 48K: see https://wiki.speccy.org/cursos/ensamblador/interrupciones http://www.zxdesign.info/interrupts.shtml
    // 312 scanlines = 16 vsync + 48  upper + 192 paper + 56 bottom
    // each scanline = 48 hsync + 24 border + 128 paper + 24 border = 224 TS/scanline
    // total = (16+48+192+56) * 224 = 312 * (48+24+128+24) = 312 * 224 = 69888 TS
    // @fixme: ADD should be 0. ADD(3) fixes sidewize. why? ADD(4) fixes borderbreak48. why?
    { 224, 28, 4, 1, 64, 56, _24 },
    // 128K:https://wiki.speccy.org/cursos/ensamblador/interrupciones https://zx-pk.ru/threads/7720-higgins-spectrum-emulator/page4.html
    // 311 scanlines = 15 vsync + 48  upper + 192 paper + 56 bottom
    // each scanline = 48 hsync + 26 border + 128 paper + 26 border = 228 TS/scanline
    // total = (15+48+192+56) * 228 = 311 * (48+26+128+26) = 311 * 228 = 70908 TS
    // @fixme: ADD should be 0. ADD(2) fixes bonanzabros.dsk. why? ADD(3) crashes borderbreak.
    // see: megashock128, bonanzabros.dsk, borderbreak128.sna
    { 228, 27, 2, 1, 63, 56, _24 },
    // Pentagon: see https://worldofspectrum.net/rusfaq/index.html
    // 320 scanlines = 16 vsync + 64  upper + 192 paper + 48 bottom
    // each scanline = 32 hsync + 36 border + 128 paper + 28 border = 224 TS/scanline
    // total = (16+64+192+48) * 224 = 320 * (32+36+128+28) = 320 * 224 = 71680 TS
    // @fixme: ADD here could be maybe 10Ts, according to 48k/128k cases. not sure.
    { 224, 188, 0, 0, 80, 48-1, _24+8 },
};
#define ULA_TIMING (&ula_timings[ ZX_PENTAGON ? 2 : ZX >= 128 ])

// converts scanline to VRAM offset
#define SCANLINE(y) \
    ((((((y)%64) & 0x38) >> 3 | (((y)%64) & 0x07) << 3) + ((y)/64) * 64) << 5)

static void beam_segment(struct beam *b, int TS, int x, int y) {
    b->left = TS;
    b->Ts = 0;
    b->P = 0;
    b->is_paper = TS == 128;
    b->is_contended = b->is_paper;
    b->pixels = b->attribs = -1;
    b->texture = b->pix && y >= 0 && y < _192 ? &b->pix[x + y * _256] : NULL;

    if( b->is_paper ) {
        y -= ULA_TIMING->OFFSET_Y;
        b->pixels = SCANLINE(y);
        b->attribs = 6144+((y&0xF8)<<2);

        if( ZX_PENTAGON ) b->is_contended = 0; // disable further contention
        if( ZX_TURBOROM && tape_feeding() ) b->is_contended = 0;
    }
}

static int beam_next(struct beam *b) { // moves to next segment. returns true if a new frame has started
    const struct ula_timing *t = ULA_TIMING;
    const int BR = 32, FIRST_PAPER = 1 + t->TOP - t->FIRST, LAST_LINE = FIRST_PAPER + 192 + t->BOTTOM;

    // next part of same scanline
    if( b->line >= FIRST_PAPER && b->line < FIRST_PAPER + 192 && b->part < 2 ) {
        int y = t->OFFSET_Y + b->line - FIRST_PAPER;
        if( ++b->part == 1 ) beam_segment(b, 128, BR*2, y);
        else beam_segment(b, t->TS - 128 - BR, (128+BR)*2, y);
        return 0;
    }

    // next scanline
    b->part = 0;
    if( ++b->line > LAST_LINE ) b->line = 0, b->frames++;

    if( b->line == 0 ) return beam_segment(b, t->TS - t->XX, 0, -1), 1;
    if( b->line == LAST_LINE ) return beam_segment(b, t->XX + t->ADD, 0, -1), 0;

    int y = t->OFFSET_Y + b->line - FIRST_PAPER;
    beam_segment(b, b->line >= FIRST_PAPER && b->line < FIRST_PAPER + 192 ? BR : t->TS, 0, y);
    return 0;
}

static int beam_is_last(struct beam *b) { // true if this is the last segment of the frame
    const struct ula_timing *t = ULA_TIMING;
    return b->line == 1 + t->TOP - t->FIRST + 192 + t->BOTTOM;
}

static void beam_reset() { // next T-state will be first one of a frame
    memset(&beam, 0, sizeof(beam));
    beam.line = 9999;
    floating_bus = NULL;
}

static inline void beam_tick(struct beam *b) { // fetch from VRAM, and draw
    // see: https://sinclair.wiki.zxnet.co.uk/wiki/Floating_bus
    floating_bus = NULL;
    if( b->is_paper ) {
        if( b->P < 4 ) {
            byte *v = VRAM, *fetch = b->fetch;
            floating_bus = fetch + b->P;
            /**/ if(b->P == 3-3) fetch[0] = v[b->pixels++];
            else if(b->P == 4-3) fetch[1] = v[b->attribs++];
            else if(b->P == 5-3) fetch[2] = v[b->pixels++];
            else {               fetch[3] = v[b->attribs++];
                // Output 16 pixels every 8 cycles
                if( b->texture )
                    draw_8_pixels( (b->texture += 8) - 8, ZXPalette, b->pix, &b->pix[_255 + _191 * _256], fetch[0], fetch[1]),
                    draw_8_pixels( (b->texture += 8) - 8, ZXPalette, b->pix, &b->pix[_255 + _191 * _256], fetch[2], fetch[3]);
            }
        }
        b->P = (b->P+1) & 7;
    } else {
        if( (b->B++/*ticks*/ & 3) == 1 )
            if( b->texture )
                draw_8_pixels( (b->texture += 8) - 8, ZXPalette, b->pix, &b->pix[_255 + _191 * _256], 0xFF, ZXBorderColor); // | 64);
    }
    ++b->Ts;
    --b->left;
}

static inline int is_contended_addr(word addr) {
    if( (addr & 0xC000) == 0x4000 ) return 1; // equivalent to (addr >= 0x4000 && addr < 0x8000)
    if( (addr & 0xC000) != 0xC000 ) return 0;
    // Contention is also applied if the address is between 0xc000 and 0xffff on a 128K Spectrum with a contended RAM bank paged into that address range. Note: 48K always has bank 0 paged in, which is not contended
    // 16/48/128/+2: pages 1,3,5,7 are contended (1), 0,2,4,6 not contended (0) -> so mask is 0001 (1)
    // +2A/+3:       pages 4,5,6,7 are contended (1), 0,1,2,3 not contended (0) -> so mask is 0100 (4)
    unsigned bank = page128&7; // (unsigned)(MEMr[addr >> 14] - mem) / 0x4000;
    return !!(bank & (ZX >= 210 ? 4 : 1));
}

static inline int ula_contends() { // true if CPU clock is stopped during this T-state. border has no contention
    // see: https://sinclair.wiki.zxnet.co.uk/wiki/Contended_memory
    // see: https://sinclair.wiki.zxnet.co.uk/wiki/Contended_I/O
    // see: http://www.zxdesign.info/memContRevision.shtml
    unsigned Ts = beam.Ts & 7;
    unsigned Ys = ZX > 200 ? Ts != 1 : Ts < 6; // either 1N765432 pattern for +2A/+3 case, or 654321NN pattern for 48/128/+2.
    if( !Ys ) return 0;

    // this happens on the first tstate (T1) of any instruction fetch, memory read or memory write operation.
    if( ZX >= 210 ? bus_ctl & BUS_MREQ : bus_ctl || !floating_bus ) {
        if( bus_ctl & BUS_IORQ )
        if( (bus_addr & 0x0001) == 0x0000 ) return 1;
        return is_contended_addr(bus_addr);
    }

    // I/O operations performed during T3 and T4 cycles.
    // Same than memory but it adds extra checks: contention of paged-in bank and A0 low bit.
    //
    // A15-A14 in contended page | A0 Low bit | Contention T3 pattern | Contention T4 pattern
    //        No                 |      0     |  N                    |  YNNN
    //        No                 |      1     |  N                    |  NNN
    //        Yes                |      0     |  YN                   |  YNNN
    //        Yes                |      1     |  YN                   |  YN, YN, YN
    return 0;
}

static void zx_ticks_idle(int n) { // n T-states where nothing can stop the CPU
    if( beam.is_paper ) for( int i = 0; i < n; ++i ) beam_tick(&beam);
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

void zx_ticks(int n) { // same as calling zx_tick() n times, while bus is idle
    // paper does not stop the CPU if bus is idle, unless address bus still holds a contended address in 16/48/128/+2. see ula_contends()
    int contends = ZX < 210 && is_contended_addr(bus_addr);
    while( n > 0 ) {
        int m = beam.left < n ? beam.left : n;
        if( zx_int || (beam.is_contended && contends) ) m = 0;
        if( int_counter > 0 && int_counter <= m ) m = 0; // INT line is about to change
        if( m > 0 ) zx_ticks_idle(m), n -= m;
        else zx_tick(), --n;
    }
}

void zx_tick() { // 1 CPU T-state, plus all the T-states that the ULA steals from CPU
    do {
        if( beam.left <= 0 ) zx_int |= beam_next(&beam);
        beam_tick(&beam);

        ++ticks;
        ++audio_lag;
        fdc_tick(1);
    } while( beam.is_contended && ula_contends() );

    tape_ticks += !!mic_on; // tick tape after contention, otherwise turborom will break

    // clear INT pin after 32/36 ticks
    if( int_counter > 0 ) if( !--int_counter ) int_line = 0;

    if( zx_int ) {
        zx_int = 0;

        // request vblank interrupt
        int_line = 1;
        beam.B = 0;

        // hold the INT pin for 32/36 ticks (or 37 if late timings)
        // most models start in late_timings, and convert into early_timings as they heat up
        // however, +2 is always late_timings.
        int late = 1;
        int_counter = 32 + (4+late) * (ZX == 128 || ZX == 200 || ZX_PENTAGON);

        RZX_tick();
    }
}

#define CLAMP(v, minv, maxv) ((v) < (minv) ? (minv) : (v) > (maxv) ? (maxv) : (v))
#define REMAP(var, src_min, src_max, dst_min, dst_max) \
    (dst_min + ((CLAMP(var, src_min, src_max) - src_min) / (float)(src_max - src_min)) * (dst_max - dst_min))

void frame(int drawmode, int do_sim) { // no render (<0), whole frame (0), scanlines (1)
    // drawmode < 0 (no render), == 0 (frame based), > 0 (scanline based)
    rgba *pix = drawmode < 0 ? NULL : zx_fb;

    if( !do_sim ) {
        // draw current VRAM only. machine does not advance
        byte *bus = floating_bus;
        struct beam b = {0}; b.line = 9999; b.B = -1; b.pix = pix;
        while( b.frames < 2 ) { if( b.left <= 0 ) beam_next(&b); if( b.frames < 2 ) beam_tick(&b); }
        floating_bus = bus;
        return;
    }

    // notify new frame
    frame_new();

    // run until beam enters next frame. do not stop between a DD/FD prefix and its opcode
    beam.pix = pix;
    if( beam.left <= 0 ) zx_int |= beam_next(&beam);
    for( unsigned now = beam.frames; now == beam.frames && !(beam.left == 0 && beam_is_last(&beam)); ) zx_cpu_step();
    for( int i = 0; i < 64 && zx_cpu_busy(); ++i ) zx_cpu_step();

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
