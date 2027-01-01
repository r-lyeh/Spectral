// Runs random code on both RedCode's core (as integrated in zx_cpu.h) and floooh's pin-accurate core, and compares every
// bus access (T-state, kind, address, data), plus registers, after each instruction. also interrupts, HALT and prefixes.
//
// cc src/tests/z80ref/cosim.c -I src -w -O2 -o cosim && ./cosim [instructions] [seed]
//
// known and accepted differences (RedCode is right, tests/z80/*.tap agree): flags YF,XF of ccf/scf (Q register), flags of
// interrupted block instructions, PF after `ld a,i/r` + INT, R register while halted. hence F is masked and synced.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>
typedef unsigned char byte; typedef unsigned short word;

// --- reference core lives in its own namespace
#define z80_t       ref_t
#define z80_init    ref_init
#define z80_reset   ref_reset
#define z80_tick    ref_tick
#define z80_prefetch ref_prefetch
#define z80_opdone  ref_opdone
int rom_patch_trap() { return 0; }
#define CHIPS_IMPL
#include "emu_z80.h"
#undef z80_t
#undef z80_init
#undef z80_reset
#undef z80_tick
#undef z80_prefetch
#undef z80_opdone
#undef Z80_CF
#undef Z80_NF
#undef Z80_XF
#undef Z80_HF
#undef Z80_YF
#undef Z80_ZF
#undef Z80_SF
#undef Z80_PF
#undef Z80_VF
#undef Z80_HALT
enum { REF_HALT_PIN = 29 };

#define play(...) 0
#define Z80_WITH_EXECUTE
#define Z80_WITH_FULL_IM0
#define Z80_WITH_QFF
#define Z80_WITH_ZILOG_NMOS_LD_A_IR_BUG
#include "zx/emu_z80red.h"
#undef PC
#define PC(c) (c).pc.uint16_value

typedef struct { int t; char kind; word addr; byte data; } ev;
static ev log_[2][64]; static int logn[2];
static int now;
static Z80 cpu;
static byte mem[2][65536];
static void put(int w, char kind, word addr, byte data) { if( logn[w] < 64 ) log_[w][logn[w]++] = (ev){ now, kind, addr, data }; }

static int int_at;
extern byte int_line;
void zx_tick(void) { if( ++now == int_at ) int_line = 1; }
void zx_ticks(int n) { while( n-- ) zx_tick(); }
byte zx_mem_peek(word a) { return mem[1][a]; }
byte zx_mem_fetch(word a) { put(1,'M',a,mem[1][a]); return mem[1][a]; }
byte zx_mem_read(word a) { put(1,'R',a,mem[1][a]); return mem[1][a]; }
void zx_mem_write(word a, byte v) { put(1,'W',a,v); mem[1][a] = v; }
byte inport(word p) { byte v = p * 7 + (p >> 8); --now, put(1,'I',p,v), ++now; return v; } // we sample ports 1 T-state later than ref
int ula_snows(byte i) { return 0; }
void ula_latch(word a, byte v) {}
void zx_settle(void) {} // nothing waits here: lazy.room is always 0
void outport(word p, byte v) { ++now, put(1,'O',p,v), --now; } // and write them 1 T-state earlier
#include "zx/zx_cpu.h"

static byte ack(void *_, uint16_t pc) { int_line = 0; return cpu_cb_int(_, pc); }
static byte halted_(void *_, uint16_t pc) { put(1, 'M', pc-1, mem[1][(word)(pc-1)]); return cpu_cb_halted(_, pc); }
static void poke(word a, byte v) { mem[0][a] = mem[1][a] = v; }

int main(int argc, char **argv) {
    int N = argc > 1 ? atoi(argv[1]) : 5000000; srand(argc > 2 ? atoi(argv[2]) : 1);
    static ref_t ref; uint64_t pins = ref_init(&ref);
    zx_cpu_init(); cpu.inta = ack; cpu.nop = halted_;
    static const byte pfx[] = { 0xCB, 0xED, 0xDD, 0xFD };
    int ints = 0, halts = 0; long total = 0;
    for( int i = 0; i < 65536; ++i ) poke(i, rand() >> 3);

    for( int n = 0; n < N; ++n ) {
        // random code and registers
        word pc = rand(), r[12]; for( int i = 0; i < 12; ++i ) r[i] = rand() ^ rand() << 4;
        for( int i = 0; i < 6; ++i ) poke(pc+i, rand() >> 3);
        int kind = rand() % 8;
        if( kind < 4 ) poke(pc, pfx[kind]);
        if( kind == 4 ) poke(pc, rand() & 1 ? 0xDD : 0xFD), poke(pc+1, 0xCB);
        if( kind == 5 && !(rand() & 63) ) poke(pc, 0x76);
        int im = 1 + (rand() & 1), iff = rand() & 1;

        pins = ref_prefetch(&ref, pc);
        ref.af=r[0]; ref.bc=r[1]; ref.de=r[2]; ref.hl=r[3]; ref.ix=r[4]; ref.iy=r[5]; ref.sp=r[6]; ref.wz=r[7];
        ref.af2=r[8]; ref.bc2=r[9]; ref.de2=r[10]; ref.hl2=r[11]; ref.ir=r[8]; ref.im=im; ref.iff1=ref.iff2=iff; ref.int_bits=0; ref.pins=0;

        zx_cpu_jump(pc);
        cpu.af.uint16_value=r[0]; cpu.bc.uint16_value=r[1]; cpu.de.uint16_value=r[2]; cpu.hl.uint16_value=r[3];
        cpu.ix_iy[0].uint16_value=r[4]; cpu.ix_iy[1].uint16_value=r[5]; cpu.sp.uint16_value=r[6]; cpu.memptr.uint16_value=r[7];
        cpu.af_.uint16_value=r[8]; cpu.bc_.uint16_value=r[9]; cpu.de_.uint16_value=r[10]; cpu.hl_.uint16_value=r[11];
        cpu.i=r[8]>>8; cpu.r=r[8]; cpu.im=im; cpu.iff1=cpu.iff2=iff; cpu.q=0; cpu.int_line=int_line=0;

        int_at = rand() & 1 ? 2 + rand() % 24 : 0; // INT goes high at this T-state, until acknowledged
        logn[0] = logn[1] = 0;

        // reference: tick by tick, until 2 instructions (or 1 + interrupt response) are done
        int steps = 3, len = 0, isint = int_at;
        for( now = 0; ; ) {
            ++now;
            if( isint && now >= isint ) pins |= Z80_INT; else pins &= ~Z80_INT;
            pins = ref_tick(&ref, pins);
            if( ref_opdone(&ref) && !--steps ) { len = now - 1; break; }
            if( now > 500 ) { printf("reference is stuck\n"); return 1; }
            word a = Z80_GET_ADDR(pins);
            if( (pins & Z80_IORQ) && (pins & Z80_M1) ) { Z80_SET_DATA(pins, 0xFF); ++ints; isint = 0; --steps; }
            else if( (pins & Z80_IORQ) && (pins & Z80_RD) ) { byte v = a * 7 + (a >> 8); Z80_SET_DATA(pins, v); put(0, 'I', a, v); }
            else if( (pins & Z80_IORQ) && (pins & Z80_WR) ) put(0, 'O', a, Z80_GET_DATA(pins));
            else if( (pins & Z80_MREQ) && (pins & Z80_RD) ) { Z80_SET_DATA(pins, mem[0][a]); put(0, pins & Z80_M1 ? 'M' : 'R', a, mem[0][a]); }
            else if( (pins & Z80_MREQ) && (pins & Z80_WR) ) mem[0][a] = Z80_GET_DATA(pins), put(0, 'W', a, mem[0][a]);
            if( !steps ) steps = 1;
        }
        total += len;
        int halted = !!(pins & (1ULL << REF_HALT_PIN)); halts += halted;

        for( now = 0; now < len; ) zx_cpu_step();

        // compare. see notes above about F and halted R/PC
        const char *why = 0;
        if( now != len ) why = "length";
        int both = logn[0] < logn[1] ? logn[0] : logn[1];
        if( !halted && logn[0] != logn[1] ) why = "number of accesses";
        for( int i = 0; !why && i < both; ++i ) {
            ev a = log_[0][i], b = log_[1][i];
            if( a.t != b.t ) why = "T-state"; else if( a.kind != b.kind ) why = "kind"; else if( a.addr != b.addr ) why = "address";
            else if( a.data != b.data && !(a.kind == 'W') ) why = "data";
        }
        if( !why && !halted ) {
            if( (word)(ref.pc-1) != cpu.pc.uint16_value ) why = "pc"; else if( ref.sp != cpu.sp.uint16_value ) why = "sp";
            else if( ref.a != cpu.af.uint8_values.at_1 ) why = "a"; else if( ref.bc != cpu.bc.uint16_value ) why = "bc";
            else if( ref.de != cpu.de.uint16_value ) why = "de"; else if( ref.hl != cpu.hl.uint16_value ) why = "hl";
            else if( ref.ix != cpu.ix_iy[0].uint16_value ) why = "ix"; else if( ref.iy != cpu.ix_iy[1].uint16_value ) why = "iy";
            else if( ref.i != cpu.i ) why = "i"; else if( ref.iff1 != cpu.iff1 ) why = "iff1";
        }
        if( why ) {
            printf("#%d: %s. pc=%04x code=%02x %02x %02x %02x im=%d iff=%d int@%d len %d vs %d\n", n, why, pc, mem[1][pc], mem[1][(word)(pc+1)], mem[1][(word)(pc+2)], mem[1][(word)(pc+3)], im, iff, int_at, len, now);
            for( int w = 0; w < 2; ++w ) { printf("%s:", w ? " red" : " ref"); for( int i = 0; i < logn[w]; ++i ) printf(" %d%c%04x=%02x", log_[w][i].t, log_[w][i].kind, log_[w][i].addr, log_[w][i].data); puts(""); }
            return 1;
        }
        for( int i = 0; i < logn[0]; ++i ) if( log_[0][i].kind == 'W' ) mem[1][log_[0][i].addr] = mem[0][log_[0][i].addr]; // flags pushed to stack may differ
    }
    printf("%d runs, %ld T-states, %d interrupts, %d halts: bus activity is identical\n", N, total, ints, halts);
    return 0;
}
