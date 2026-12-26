// Multiface (Romantic Robot, 1986-1989). press NMI button (red button) to freeze any game.
// - 8 KiB ROM + 8 KiB RAM, paged over 0x0000..0x3FFF.
// - Multiface One (16/48), Multiface 128 (128/+2/Pentagon) and Multiface 3 (+2A/+3).
// - reference: fuse/peripherals/multiface.c
//
// ports are partially decoded (mask 0x72), and A7 selects page in or out:
//           MF1    MF128  MF3
//   page in  9F     BF     3F   (reads)
//   page out 1F     3F     BF   (reads)
// - writing to any of those ports enables NMI button again. it gets disabled while menu is running.
// - MF128,MF3: writes also select whether software can page the interface in (A7=1) or not (A7=0): "ON/OFF" option in menu.
// - MF128: bit7 of page-in value tells which screen is on (last 0x7FFD bit3).
// - MF3: page-in returns last values written to 0x1FFD,0x3FFD,0x5FFD,0x7FFD, as selected in A13,A14.

struct multiface {
    byte enabled;        // ZX_MULTIFACE && nothing else is using the NMI button. cached at reset (hot path flag)
    byte active;         // 1 if paged in
    byte type;           // 1, 128 or 3
    byte locked;         // software paging is disabled, until button is pressed
    byte busy;           // button was pressed, and menu is still running. ignores further presses
    byte pressed;        // waiting for opcode fetch at 0x0066
    byte page[0x4000];   // ROM + RAM
} multiface;

#define multiface_enabled multiface.enabled
#define multiface_active  multiface.active

void multiface_map() {
    MEMr[0] = multiface.page;
    MEMw[0] = DUMMY_BANK(0); // writes are filtered in multiface_write()
}
void multiface_pagein() {
    multiface.active = 1;
    multiface.locked = 0;
    multiface_map();
}
void multiface_pageout() {
    if( !multiface.active ) return;
    multiface.active = 0;
    if( ZX >= 210 && (page2a & 1) ) { // +2A/+3 all-ram modes
        MEMr[0] = MEMw[0] = RAM_BANK((page2a & 6) ? 4 : 0);
    } else {
        MEMr[0] = ROM_BANK(GET_MAPPED_ROMBANK());
        MEMw[0] = DUMMY_BANK(0);
    }
}
void multiface_write(word addr, byte v) { // addr < 0x4000 && multiface_active
    if( addr >= 0x2000 ) multiface.page[addr] = v;
}

void multiface_reset(int hard) {
    multiface.enabled = ZX_MULTIFACE && !disciple_enabled; // disciple has its own NMI menu (snapshots)
    multiface.active = multiface.busy = multiface.pressed = 0;
    multiface.type = ZX >= 210 ? 3 : ZX >= 128 ? 128 : 1;
    multiface.locked = 1; // unlocked after button is pressed once: "upon powering up the MULTIFACE is automatically OFF" (MF128 manual). MF3 does the same.
                          // a real MF1 is always visible unless its switch is off (see fuse's stealth option), but then some loaders find it and fail:
                          // ie, Cauldron 1+2 (Silverbird). so we do as in MF128, for convenience and not for accuracy
    memcpy(multiface.page, multiface.type == 3 ? rommf3 : multiface.type == 128 ? rommf128 : rommf1, 0x2000);
    if( hard ) memset(multiface.page + 0x2000, 0, 0x2000);
}

void multiface_button() {
    if( multiface.busy ) return;
    multiface.busy = multiface.pressed = 1;
    zx_cpu_nmi();
}
static inline
void multiface_trap() { // call on opcode fetches at 0x0066
    if( multiface.pressed ) multiface.pressed = 0, multiface_pagein();
}

int multiface_out(word port, byte v) { // returns 1 if handled
    if( (port & 0x72) != (multiface.type == 1 ? 0x12 : 0x32) ) return 0;
    if( multiface.type != 1 && multiface.active ) multiface.locked = !(port & 0x80);
    multiface.busy = 0;
    return 0; // other devices see it as well
}
int multiface_in(word port, byte *v) { // returns 1 if handled
    if( (port & 0x72) != (multiface.type == 1 ? 0x12 : 0x32) ) return 0;

    int in = !!(port & 0x80) ^ (multiface.type == 3);
    if( !in ) {
        int was = multiface.active;
        multiface_pageout();
        if( multiface.type != 3 ) return 0; // MF1's 0x1F is kempston joystick too
        if( multiface.locked && !was ) return 0;
    } else {
        if( multiface.locked ) return 0;
        multiface_pagein();
    }

    *v = 0xFF;
    if( multiface.type == 128 ) *v = page128 & 8 ? 0xFF : 0x7F;
    if( multiface.type == 3 ) {
        int reg = (port >> 13) & 3;
        *v = 0xF0 | (reg == 0 ? page2a & 15 : reg == 3 ? page128 & 15 : 0);
    }
    return 1;
}
