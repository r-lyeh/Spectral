#pragma once
// CPU: RedCode's Z80 core (emu_z80red.h, LGPL3) + exact T-state for every bus access.
//
// RedCode runs a whole instruction per call, and calls us back for every memory/port access without telling when they
// happen. z80_timing.h knows (measured on a pin-accurate core), so before serving any access we first bring the rest of
// the machine (ULA beam, audio, tape, disks) up to that very T-state, by calling zx_tick(). hence raster effects,
// contention and floating bus behave as if the CPU was ticked one T-state at a time.
//
// to be provided before including this file:
//   void zx_tick(void);                 // run the machine for 1 CPU T-state (+ any T-states the ULA steals from CPU)
//   void zx_ticks(int n);               // same, n times
//   byte zx_mem_fetch(word), zx_mem_read(word), zx_mem_peek(word); void zx_mem_write(word,byte); // memory
//   byte inport(word); void outport(word,byte);                               // ports

#include "zx/z80_timing.h"

// what CPU is doing on the bus during current T-state. ULA decides whether to stop the clock with this. see ula_contends()
enum {
    BUS_IDLE = 0,    // internal T-states. 16/48/128/+2 look at the address only, so they can be stopped as well
    BUS_MREQ = 1,    // T1 of any memory access
    BUS_IORQ = 2,    // T1 of any port access
    BUS_IORQ2 = 3,   // T2 of any port access
    BUS_HOLD = 4,    // access in progress: cannot be stopped anymore
    BUS_REFRESH = 5, // T4 of opcode fetches, when I points to contended memory: ULA does not stop it. see snow in beam_tick()
};
word bus_addr;           // address bus. holds last value while bus is idle
byte bus_ctl = BUS_IDLE;
byte int_line;           // INT pin, driven by ULA
uint64_t cpu_fetches;    // M1 cycles so far (used by .rzx)

static struct {
    int pos;             // T-states since current M1 cycle started. 0 is T1
    int used;            // T-states in previous M1 cycles of this instruction (prefixes)
    int m1s;             // M1 cycles seen in this instruction
    int refresh;         // T-state where refresh address shows up in bus
    int hold;            // T-states until this one belong to a bus access that is already running
    int set;             // z80_timing[] table in use
    byte i, r;           // refresh address, as it was before running the instruction
    uint32_t when;       // T-states of next bus accesses
} cpu_bus;

// most of the T-states cannot be noticed by anyone: they are added up here, and machine runs all of them at once later.
// zx_settle() brings the machine up to date. it has to be called before reading or changing anything that depends on time.
static struct {
    int owed;            // T-states that machine did not run yet
    int room;            // how many more could wait: up to next change of ULA segment or INT line
    byte stops[4];       // true if ULA may stop the CPU when address bus points to this 16K page
} lazy;
void zx_settle(void);

static inline void cpu_ticks(int n) { // same as zx_ticks()
    if( n <= lazy.room && (bus_ctl == BUS_HOLD || !lazy.stops[bus_addr >> 14]) ) lazy.owed += n, lazy.room -= n;
    else zx_ticks(n);
}

int late_in; // address of last keyboard read. see: late_loop()
int ula_snows(byte i); // true if refresh cycles disturb the ULA
void ula_latch(word addr, byte value); // byte stays in the floating bus of +2A/+3

static void cpu_advance(int to) { // to T-state, relative to current M1 cycle
    while( cpu_bus.pos < to ) {
        int stop = to;
        if( cpu_bus.pos < cpu_bus.hold && stop > cpu_bus.hold ) stop = cpu_bus.hold;
        if( cpu_bus.pos < cpu_bus.refresh && stop > cpu_bus.refresh ) stop = cpu_bus.refresh;
        bus_ctl = cpu_bus.pos < cpu_bus.hold ? BUS_HOLD : BUS_IDLE;
        if( cpu_bus.pos == cpu_bus.refresh ) {
            bus_addr = (cpu_bus.i << 8) | (cpu_bus.r & 127);
            if( ula_snows(cpu_bus.i) ) bus_ctl = BUS_REFRESH, stop = cpu_bus.pos + 1;
        }
        if( bus_ctl == BUS_REFRESH ) zx_tick();
        else cpu_ticks(stop - cpu_bus.pos);
        cpu_bus.pos = stop;
    }
}
static void cpu_next_access(word addr, byte ctl, int late) { // z80_timing[] tells T2 of every access, but T3 (late) when reading ports
    int T2 = (cpu_bus.when & 255) - late;
    cpu_bus.when >>= 8;
    cpu_advance(T2 - 2);
    bus_addr = addr, bus_ctl = ctl;
    if( ctl == BUS_MREQ ) cpu_ticks(1); else zx_tick();
    cpu_bus.pos = T2 - 1;
}
static void cpu_mem_access(word addr) {
    cpu_next_access(addr, BUS_MREQ, 0);
    bus_ctl = BUS_HOLD, cpu_ticks(1);
    cpu_bus.pos++, cpu_bus.hold = cpu_bus.pos + 1; // T3
}
static void cpu_port_access(word port) { // T2
    bus_ctl = BUS_IORQ2, zx_tick();
    cpu_bus.pos++, cpu_bus.hold = port & 1 ? 0 : cpu_bus.pos + 2; // T3+T4. odd ports in contended addresses can be stopped at any T-state
}

static uint8_t cpu_cb_opcode(void *_, uint16_t addr) {
    if( cpu_bus.m1s++ ) { // after a prefix
        cpu_advance(3), cpu_bus.used += 4, cpu_bus.pos = 0;
        bus_addr = addr, bus_ctl = BUS_MREQ, cpu_ticks(1);
    }
    cpu_bus.i = cpu.i, cpu_bus.r = cpu.r;
    ++cpu_fetches;

    byte op = zx_mem_fetch(addr); ula_latch(addr, op);
    switch( cpu_bus.set ) {
        case 0: case 3:
            /**/ if( op == 0xDD || op == 0xFD ) cpu_bus.set = 3;
            else if( op == 0xED ) cpu_bus.set = 2;
            else if( op == 0xCB ) {
                if( cpu_bus.set == 3 ) cpu_bus.set = 4, cpu_bus.when = z80_timing[4][0]; // displacement and opcode are plain reads
                else cpu_bus.set = 1;
            }
            else cpu_bus.when = z80_timing[cpu_bus.set][op];
        break; default:
            cpu_bus.when = z80_timing[cpu_bus.set][op];
    }
    return op;
}
static uint8_t cpu_cb_read(void *_, uint16_t addr) {
    cpu_mem_access(addr);
    byte v = zx_mem_read(addr); ula_latch(addr, v);
    return v;
}
static uint8_t cpu_cb_operand(void *_, uint16_t addr) {
    byte v = cpu_cb_read(_, addr);
    if( cpu_bus.set == 4 && ++cpu_bus.m1s == 4 ) cpu_bus.when = z80_timing[4][v] >> 16; // DD CB d xx: opcode is known now
    return v;
}
static void cpu_cb_write(void *_, uint16_t addr, uint8_t value) {
    cpu_mem_access(addr);
    zx_settle(); // it may be in the screen
    zx_mem_write(addr, value); ula_latch(addr, value);
}
static uint8_t cpu_cb_in(void *_, uint16_t port) {
    cpu_next_access(port, BUS_IORQ, 1);
    cpu_port_access(port);
    cpu_advance(cpu_bus.pos + 2); // data is sampled during last T-state. this matters for the floating bus
    zx_settle();
    if( !(port & 1) ) late_in = PC(cpu);
    return inport(port);
}
static void cpu_cb_out(void *_, uint16_t port, uint8_t value) {
    cpu_next_access(port, BUS_IORQ, 0);
    zx_settle();
    outport(port, value); // before ULA has a chance to stop T2
    cpu_port_access(port);
}
static uint8_t cpu_cb_halted(void *_, uint16_t pc) {
    cpu_bus.i = cpu.i, cpu_bus.r = cpu.r;
    return ++cpu_fetches, 0;
}
static uint8_t cpu_cb_int(void *_, uint16_t pc) { // INT acknowledge. pushes at T9,T12; vector is read at T15,T18 (IM2)
    cpu_bus.when = cpu.im == 2 ? 0x110E0B08 : 0x0B08;
    cpu_bus.refresh = 4, cpu_bus.hold = 6;
    cpu_bus.i = cpu.i, cpu_bus.r = cpu.r;
    return ++cpu_fetches, 0xFF;
}
static uint8_t cpu_cb_nmi(void *_, uint16_t pc) { // NMI acknowledge. pushes at T7,T10
    cpu_bus.when = 0x0906;
    cpu_bus.i = cpu.i, cpu_bus.r = cpu.r;
    return ++cpu_fetches, 0;
}

void zx_cpu_init(void) {
    memset(&cpu, 0, sizeof(cpu));
    z80_power(&cpu, 1);
    cpu.options = Z80_MODEL_ZILOG_NMOS;
    cpu.fetch_opcode = cpu_cb_opcode;
    cpu.fetch        = cpu_cb_operand;
    cpu.read         = cpu_cb_read;
    cpu.write        = cpu_cb_write;
    cpu.in           = cpu_cb_in;
    cpu.out          = cpu_cb_out;
    cpu.nop          = cpu_cb_halted;
    cpu.inta         = cpu_cb_int;
    cpu.int_fetch    = cpu_cb_read; // IM0 only. never happens, since inta is always 0xFF (rst 38h) here
    cpu.nmia         = cpu_cb_nmi;
    memset(&cpu_bus, 0, sizeof(cpu_bus));
    bus_ctl = BUS_IDLE;
    int_line = 0;
}
void zx_cpu_jump(word pc) { // set PC from outside (snapshots, traps): also leaves HALT and drops half-read prefixes
    PC(cpu) = pc;
    cpu.resume = cpu.halt_line = cpu.request = 0;
    cpu.data.uint32_value = 0;
    cpu.q = 0;
}
void zx_cpu_nmi(void) {
    z80_nmi(&cpu);
}
int zx_cpu_busy(void) { // true if stopped between a DD/FD prefix and its opcode
    return cpu.resume == Z80_RESUME_XY;
}

int rom_patch_trap(); // tape loader trap

void zx_cpu_step(void) { // runs a single instruction, or interrupt response, or prefix, or 4 T-states of HALT
    // INT is sampled at last T-state of previous instruction, before T1
    int irq = !!int_line;
    int ack = irq && cpu.iff1 && cpu.resume != Z80_RESUME_XY && cpu.data.uint8_array[0] != 0xFB;
    bus_addr = PC(cpu) + (cpu.resume == Z80_RESUME_XY); // while halted, it keeps on reading the address after HALT. see: halt2int test
    bus_ctl = ack ? BUS_HOLD : BUS_MREQ;
    cpu_ticks(1);

    if( cpu.resume != Z80_RESUME_XY ) cpu_bus.set = 0;
    cpu_bus.pos = cpu_bus.used = cpu_bus.m1s = 0;
    cpu_bus.refresh = 2, cpu_bus.hold = 3;

    if( irq != cpu.int_line || irq ) z80_int(&cpu, irq);

    // flashload: LD-BYTES in ROM calls LD-EDGE-1 at 0x056C. load whole tape block at once, and skip loader
    if( PC(cpu) == 0x056C && cpu.resume == 0 && !(irq && cpu.iff1) ) if( zx_mem_peek(0x056C) == 0xCD ) {
        PC(cpu) = 0x056C + 1, zx_settle();
        if( rom_patch_trap() ) { cpu_advance(3); return; }
        PC(cpu) = 0x056C;
    }

    int T = irq || cpu.request ? z80_run(&cpu, 1) : z80_execute(&cpu, 1);
    cpu_advance(T - cpu_bus.used - 1);
}
