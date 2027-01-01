// .szx test: saves a machine at many moments, loads it in another one that was doing something else, and both have to stay identical.
// build: cc src/tests/szx.c -I src -o szx -DNDEBUG=3 -D_GNU_SOURCE -w -lm -lpthread
// usage: szx [model media [frames]]    no arguments: BASIC in all models
// files are kept in current folder as szx_<model>_<media>.szx, so they can be tried in other emulators

#define main harness_main
#include "tests/harness.c"
#undef main

static const char *basename_(const char *s) { const char *a = strrchr(s, '/'), *b = strrchr(s, '\\'); return a ? a+1 : b ? b+1 : s; }

static unsigned hash_machine() { // memory and registers. not the tape
    unsigned h = 2166136261u;
    #define H_(p,n) for( int i_ = 0; i_ < (int)(n); ++i_ ) h = (h ^ ((byte*)(p))[i_]) * 16777619u
    for( int b = 0; b < 8; ++b ) if( ZX > 48 || (ZX == 48 ? b == 0 || b == 2 || b == 5 : b == 5) ) H_(RAM_BANK(b), 16384);
    int regs[] = { AF(cpu),BC(cpu),DE(cpu),HL(cpu),AF2(cpu),BC2(cpu),DE2(cpu),HL2(cpu),IX(cpu),IY(cpu),SP(cpu),PC(cpu),I(cpu),R(cpu),!!IFF1(cpu),!!IFF2(cpu),IM(cpu),WZ(cpu), ZXBorderColor&7, ZX>=128?page128:0, ZX>=210?page2a:0, beam_tstates(), !!issue2 };
    H_(regs, sizeof(regs));
    if( ZX >= 128 ) H_(ay_registers[turbosound], 16 * sizeof(int));
    return h;
}
static int szx_test(int model, const char *media, int frames) {
    static rgba fb[_256*_192]; zx_fb = fb;
    int len = 0; char *d = media ? readfile(media, &len) : 0, name[64];
    ZX = model & ~1, ZX_PENTAGON = model & 1; boot(model, 0);
    if( d ) zx_load(media, d, len, 0, model);
    model = ZX | ZX_PENTAGON; // media may pick another one
    sprintf(name, "szx_%d_%.20s.szx", model, media ? basename_(media) : "BASIC");
    for( int i = 0; i < frames; ++i ) { ZXKeyboardClear(); ZXJoysticksClear(); if( i % 50 == 20 && (!media || i > frames - 2000) ) ZXKey(i % 100 == 20 ? ZX_ENTER : ZX_SPACE); frame(1,1); }

    if( media ) eject(0);
    int bad = 0, tries = 24, biggest = 0;
    for( int t = 0; t < tries; ++t ) {
        ZXKeyboardClear();
        frame(1,1);
        if( t & 1 ) for( int i = 0; i < 400 * t; ++i ) { if( beam.left <= 0 ) zx_int |= beam_next(&beam); zx_cpu_step(); } // anywhere in a frame
        while( zx_cpu_busy() ) zx_cpu_step();
        FILE *fp = fopen(name, "wb"); int ok = szx_save(fp, "Spectral", 2, 2); fclose(fp);
        int ts = beam_tstates(), n; char *s = readfile(name, &n); if( n > biggest ) biggest = n;
        unsigned a0 = hash_machine(), pc = PC(cpu); int halted = !!cpu.halt_line;
        fdc_reset(); // disk controller is not in the file. +3DOS notices
        quicksave(0);
        for( int i = 0; i < 30; ++i ) frame(1,1); unsigned a = hash_machine();
        // another machine, in the middle of something
        boot(model, 0); for( int i = 0; i < 37; ++i ) frame(1,1);
        ok &= szx_load((byte*)s, n); beam_seek(szx_tstates); fdc_reset(); unsigned b0 = hash_machine(); int ts2 = beam_tstates();
        for( int i = 0; i < 30; ++i ) frame(1,1); unsigned b = hash_machine();
        if( !ok || a != b || ts != ts2 || a0 != b0 ) ++bad, printf("  model %d try %d: PC=%04X ts %d>%d halted %d  now %s  later %s\n", model, t, pc, ts, ts2, halted, a0 == b0 ? "same" : "DIFFERS", a == b ? "same" : "DIFFERS");
        free(s); quickload(0);
    }
    printf("%s %3d %s: %d of %d moments, %d bytes\n", bad ? "FAIL" : "PASS", model, media ? media : "BASIC", tries - bad, tries, biggest);
    return bad;
}
int main(int argc, char **argv) {
    printer = stderr; ZX_TURBOROM = 0; do_audio = 1;
    if( argc > 2 ) return szx_test(atoi(argv[1]), argv[2], argc > 3 ? atoi(argv[3]) : 1500);
    int models[] = { 16, 48, 128, 129, 200, 210, 300 }, bad = 0;
    for( int i = 0; i < countof(models); ++i ) bad += szx_test(models[i], 0, 200);
    return bad;
}
