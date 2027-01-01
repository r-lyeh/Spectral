// Checks when things happen in the screen, as seen by the CPU: contention, floating bus, border, frame and INT length.
// expected values are the documented ones (http://www.worldofspectrum.org/faq/reference/48kreference.htm), same as in fuse.
//
// cc src/tests/timing.c -I src -o timing -DNDEBUG=3 -D_GNU_SOURCE -w -lm -lpthread && ./timing
//
// T-state 0 is where first instruction that may accept the INT starts. exit code is the number of errors.

#define main harness_main
#include "tests/harness.c"
#undef main

static uint64_t zero;
static void go(int T) { // to given T-state of a new frame
    beam_reset(), beam.pix = zx_fb;
    int_line = int_counter = zx_int = 0;
    for( bus_ctl = BUS_HOLD; !int_line; ) zx_tick();
    for( zero = ticks; (int)(ticks - zero) < T; ) bus_ctl = BUS_HOLD, zx_tick();
}
static int run(int T, word pc, int a, int b) { // runs opcode `a b` at given T-state. returns its length
    go(T);
    WRITE8(pc, a), WRITE8(pc+1, b);
    cpu.iff1 = 0, zx_cpu_jump(pc);
    uint64_t now = ticks;
    zx_cpu_step();
    zx_settle();
    return ticks - now;
}

static int errors;
static void check(const char *what, int got, int want) {
    if( got != want ) ++errors, fprintf(stderr, "%d: %s: %d, expected %d\n", ZX, what, got, want);
}

int main() {
    static const struct { int model, frame, interrupt, line, contended, bus, pixel; const char *pattern; } t[] = {
        {  48, 69888, 32, 224, 14335, 14338, 14336, "65432100" },
        { 128, 70908, 36, 228, 14361, 14364, 14362, "65432100" },
        { 200, 70908, 36, 228, 14361, 14364, 14362, "65432100" },
        { 300, 70908, 32, 228, 14361,     0, 14365, "10765432" },
    };

    Tigr *canvas = tigrBitmap(_256, _192);
    zx_fb = (rgba*)canvas->pix;
    ZX_TURBOROM = 0, do_audio = 0;

    for( int n = 0; n < 4+3; ++n ) { // early timings, then late ones. +2A/+3 have no late ones
        int m = n & 3, late = ZX_LATE = n > 3;
        ZX = t[m].model, ZX_PENTAGON = 0, boot(ZX, 0);

        go(0);
        uint64_t first = zero;
        for( unsigned now = beam.frames; now == beam.frames; ) bus_ctl = BUS_HOLD, zx_tick();
        check("frame length", ticks - first, t[m].frame);

        go(t[m].interrupt - 1), check("INT, last T-state", int_line, 1);
        go(t[m].interrupt - 0), check("INT, after last T-state", int_line, 0);

        for( int i = -8; i < 24; ++i ) { // first cells of first and last scanlines
            int stop = i < 0 ? 0 : t[m].pattern[i&7] - '0', T = t[m].contended + late + i, ula = ZX < 210;
            for( int y = 0; y < 192; y += 191 ) {
                check("opcode fetch", run(T + y * t[m].line, 0x6000, 0x00, 0) - 4, stop);
                HL(cpu) = 0x4000, check("memory read", run(T + y * t[m].line - 4, 0x8000, 0x7E, 0) - 7, stop);
                HL(cpu) = 0x5B00, check("memory write", run(T + y * t[m].line - 4, 0x8000, 0x77, 0) - 7, stop);
                A(cpu) = 0, check("port FE", run(T + y * t[m].line - 8, 0x8000, 0xDB, 0xFE) - 11, ula * stop);
                A(cpu) = 0, check("port FF", run(T + y * t[m].line - 7, 0x8000, 0xDB, 0xFF) - 11, 0);
            }
        }
        check("right border", run(t[m].contended + late + 128, 0x6000, 0x00, 0), ZX >= 210 ? 5 : 4); // +2A/+3 complete their last group. see: Timing Test v0.3 in a real +3

        for( int i = 0; i < 32; ++i ) RAM_BANK(5)[i] = i + 1, RAM_BANK(5)[6144+i] = i + 101;
        for( int i = -8; t[m].bus && i < 128; ++i ) {
            int cell = i / 8 * 2, bytes[8] = { cell + 1, cell + 101, cell + 2, cell + 102, 255, 255, 255, 255 };
            A(cpu) = 0, run(t[m].bus + late + i - 10, 0x8000, 0xDB, 0xFF);
            check("floating bus", A(cpu), i < 0 ? 255 : bytes[i&7]);
        }

        for( int i = 8; i < 40; ++i ) { // left border, 8 cells
            ZXBorderColor = 0, A(cpu) = 2;
            run(t[m].pixel + late - 40 + i - 8 + t[m].line, 0x8000, 0xD3, 0xFE);
            while( beam.line == ULA_TIMING->TOP - ULA_TIMING->FIRST + 2 && beam.part == 0 ) bus_ctl = BUS_HOLD, zx_tick();
            rgba *line = zx_fb + (ULA_TIMING->OFFSET_Y + 1) * _256;
            int x = 0; while( x < 64 && line[x] != ZXPalette[2] ) x += 8;
            check("border", x, i / 4 * 8 - 16);
            ZXBorderColor = 0;
        }
    }
    fprintf(stderr, "%d errors\n", errors);
    return errors;
}
