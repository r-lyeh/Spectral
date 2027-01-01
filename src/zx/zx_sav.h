// warning: the format spec is yet subject to change. wip.

// ## snapshot spec v0: big endian (readable when hexdumped)
// [optional .png screenshot, variable size]
// header [16] + version [16]
// @todo: uncompressed SCR page, then get this page excluded in 16ram pages block
// z80 regs (in alphabetical order) [16 each]
//  AF AF2 BC BC2 DE DE2 HL HL2 IFF1 IFF2 IM IR IX IY PC SP WZ
// ports (in ascending order, ideally)
//  addr [16], data [16]
//  [...]
//  null terminator [16]
// 04 rom pages in ascending order
//  size [16], blob [N] (@todo: z80rle if size < 16k; not paged in if size == 0, thus blob is skipped)
// 16 ram pages in ascending order
//  size [16], blob [N] (@todo: z80rle if size < 16k; not paged in if size == 0, thus blob is skipped)
// num attached medias (tap, tzx, dsk, ...) [16]
//  pages [16], bytes in last page [16], seek percent [16]
//  [...]
// attached blobs for medias
//  blob
//  [...]
// @todo: checksum [16] (checksum of all the previous blocks found. initial hash = snap version that your emu supports)

// @todo: save/load to mem
// @todo: png header,
//        then make screenshot() to write a snapshots too,
//        then allow .pngs to be dropped,
//        and load them
//        Length:32  ChunkType:32  ChunkData:32  CRC:32 (computed over the chunk type and chunk data)
//        z - not critical
//        x - not standardised
//        s - unrecognised chunk
//        v - may be safely copied regardless of the extent of modifications to the file

const uint16_t STATE_HEADER = 'Xp';
const uint16_t STATE_VERSION = '1\x1a';

int export_state(FILE *fp) {
    if( !fp ) return 0;

    puts(regs("export_state"));

    uint64_t count = 0, errors = 0, temp;

    #define putnn(ptr,len) \
        ( errors += fwrite( (count += (len), (ptr)), (len), 1, fp ) != 1 )

    #define put16(value) \
        putnn( ( temp = (value), temp = bswap16(temp), &temp ), 2 )

    #define put64(value) \
        putnn( ( temp = (value), temp = bswap64(temp), &temp ), 8 )

    put16(STATE_HEADER);
    put16(STATE_VERSION);

    // model and submodel flags
    put16(ZX);
    put16( (!!(rom_patches&TURBO_PATCH)) << 15 | (!!ZX_PENTAGON) << 1 | issue2 );

    put16(AF(cpu));
    put16(AF2(cpu));
    put16(BC(cpu));
    put16(BC2(cpu));
    put16(DE(cpu));
    put16(DE2(cpu));
    put16(HL(cpu));
    put16(HL2(cpu));
    put16(IFF1(cpu));
    put16(IFF2(cpu));
    put16(IM(cpu));
    put16(IR(cpu));
    put16(IX(cpu));
    put16(IY(cpu));
    put16(PC(cpu) - !!cpu.halt_line); // if halted, resume at HALT itself
    put16(SP(cpu));
    put16(WZ(cpu));
    put16(0); // legacy: cpu step and pins of previous Z80 core (Spectral v1). zeros mean "fetch next opcode at PC" there
    put64(0);

                    put16(0x00fe), put16(ZXBorderColor); // any ZX
    if( ZX >= 210 ) put16(0x1ffd), put16(page2a); // +2A, +3
    if( ZX >= 128 ) put16(0x7ffd), put16(page128); // any 128

    if( ZX >= 128 ) put16(65533), put16(255-turbosound^1); // dump alt ay (turbosound)
    if( ZX >= 128 ) for( int i = 0, reg; i < 16; ++i ) { // any 128
                        put16(0xfffd), put16(reg = (ay_current_reg[turbosound^1] + i + 1 ) & 15);
                        put16(0xbffd), put16(ay_registers[turbosound^1][reg]);
                    }

    if( ZX >= 128 ) put16(65533), put16(255-turbosound); // dump active ay (turbosound)
    if( ZX >= 128 ) for( int i = 0, reg; i < 16; ++i ) { // any 128
                        put16(0xfffd), put16(reg = (ay_current_reg[turbosound] + i + 1 ) & 15);
                        put16(0xbffd), put16(ay_registers[turbosound][reg]);
                    }

    if( ZX_ULAPLUS && ulaplus_enabled ) {
        put16(0xBF3B), put16( 64 ); // mode group
        put16(0xFF3B), put16(  1 ); // turn palette mode on
        for( int i = 0; i < 64; ++i ) { // dump palette
            put16(0xBF3B), put16( i ),
            put16(0xFF3B), put16( ulaplus_registers[i] );
        }
    }

    put16(0x0000); // terminator

    for( int i = 0; i < 4; ++i ) {
        put16(0x4000);
        putnn(ROM_BANK(i), 0x4000);
    }

    for( int i = 0; i < 16; ++i ) {
        put16(0x4000);
        putnn(RAM_BANK(i), 0x4000);
    }

#if 0
    put16(medias);
    for( int i = 0; i < medias; ++i ) {
        printf("saving media [%d] @%f %u\n", i, media[i].pos, media[i].len);
        uint16_t pages = media[i].len / 65536;
        uint16_t bytes = media[i].len % 65536;
        uint16_t seekp = (uint16_t)(media[i].pos * 65335.0);
        put16(pages);
        put16(bytes);
        put16(seekp);
    }
    for( int i = 0; i < medias; ++i ) {
        putnn(media[i].bin, media[i].len);
    }
#endif

    if( errors ) zx_alert("export errors");
    return errors ? 0 : ZX;
}

int import_state(FILE *fp, unsigned flags) {
    if( !fp ) return 0;

    uint64_t count = 0, errors = 0, temp;

    #define getnn(ptr,len) \
        ( errors += fread( (count += (len), (ptr)), (len), 1, fp ) != 1 )

    #define get16(value) \
        (getnn(&temp, 2), value = bswap16(temp))

    #define get64(value) \
        (getnn(&temp, 8), value = bswap64(temp))

    #define check16(value) \
        if( (get16(temp), temp) != value ) return 0

    check16(STATE_HEADER);
    check16(STATE_VERSION);

    get16(ZX);

    // @fixme: we should put boolean flags here like: has_snow, has_contended, has_beta128, has_timings, etc
    uint16_t submodel;
    get16(submodel);
    boot(ZX | !!(submodel & 2), flags); // keep pentagon bit, so reset-time decisions (DISCiPLE) see the right model
    rom_patches |= !!(submodel&0x8000) * TURBO_PATCH;
    ZX_PENTAGON = !!(submodel & 2);
    issue2 = !!(submodel & 1);

    get16(AF(cpu));
    get16(AF2(cpu));
    get16(BC(cpu));
    get16(BC2(cpu));
    get16(DE(cpu));
    get16(DE2(cpu));
    get16(HL(cpu));
    get16(HL2(cpu));
    get16(IFF1(cpu));
    get16(IFF2(cpu));
    get16(IM(cpu));
    get16(IR(cpu));
    get16(IX(cpu));
    get16(IY(cpu));
    get16(PC(cpu));
    get16(SP(cpu));
    get16(WZ(cpu));
    // legacy: previous Z80 core (Spectral v1) used to prefetch next opcode: address is in lower bits of pins, with PC past it
    uint64_t step, pins;
    get16(step);
    get64(pins);
    if( pins & (1ull << 24) ) PC(cpu) = pins & 0xFFFF; // M1 pin
    zx_cpu_jump(PC(cpu));

    for(;;) {
        uint16_t port, data;
        get16(port); if(!port) break; get16(data);

        /**/ if( port == 0x00fe ) outport(port, ZXBorderColor = data );
        else if( port == 0x7ffd ) page128 = 0, outport(port, data ); // unlock first, otherwise 48K mode (bit 5) would not page its ROM in
        else if( port == 0x1ffd ) outport(port, page2a = data );
        else                      outport(port, data);
    }

    for( int i = 0; i < 4; ++i ) {
        uint16_t banklen;
        get16(banklen);

        getnn(ROM_BANK(i), banklen);
    }

    for( int i = 0; i < 16; ++i ) {
        uint16_t banklen;
        get16(banklen);

        getnn(RAM_BANK(i), banklen);
    }

#if 0
    get16(medias);
    for( int i = 0; i < medias; ++i ) {
        uint16_t pages; get16(pages);
        uint16_t bytes; get16(bytes);
        uint16_t seekp; get16(seekp);

        media[i].len = pages * 65536 + bytes;
        media[i].bin = realloc(media[i].bin, media[i].len);
        media[i].pos = seekp / 65535.0;

        printf("loading media [%d] @%f %u\n", i, media[i].pos, media[i].len);
    }
    for( int i = 0; i < medias; ++i ) {
        getnn(media[i].bin, media[i].len);
        if(loadbin_(media[i].bin, media[i].len, 0, ZX))
            tape_seekf(media[i].pos); // @fixme: dsk side/sector case. needed?
    }
#endif

    puts(regs("import_state"));

    if( errors ) zx_alert(".sav import errors");
    return errors ? 0 : ZX;
}

// disciple goes in a block of its own, after the state. optional, so older files are still fine

int export_disciple(FILE *fp) {
    byte head[8] = { 'D','I', ZX_DISCIPLE, disciple_enabled, disciple_active, disciple_memswap, disciple_control, disciple_printer };
    return !ZX_DISCIPLE || (fwrite(head, sizeof(head), 1, fp) == 1 && fwrite(disciple_page, sizeof(disciple_page), 1, fp) == 1);
}
int import_disciple(FILE *fp) {
    byte head[8];
    if( fread(head, sizeof(head), 1, fp) != 1 || head[0] != 'D' || head[1] != 'I' ) return 0;
    if( fread(disciple_page, sizeof(disciple_page), 1, fp) != 1 ) return 0;
    ZX_DISCIPLE = head[2], disciple_enabled = head[3], disciple_active = head[4], disciple_memswap = head[5], disciple_control = head[6], disciple_printer = head[7];
    disciple_wait = 0; if( disciple_enabled ) disciple_map();
    return 1;
}

// .szx writer. see szx_load() in zx_sna.h ------------------------------------

static int szx_block(FILE *fp, const char *id, const void *data, unsigned len) {
    byte head[8] = { id[0],id[1],id[2],id[3], len,len>>8,len>>16,len>>24 };
    return fwrite(head, 8, 1, fp) == 1 && fwrite(data, len, 1, fp) == 1;
}
int szx_save(FILE *fp, const char *creator, int major, int minor) { // what machine is doing now. to be called between frames
    if( !fp ) return 0;
    #define put8(x)  *p++ = (byte)(x)
    #define put16_(x) ((p[0] = (byte)(x), p[1] = (byte)((x) >> 8)), p += 2)
    static byte buf[3 + 16384 + 256]; byte *p;

    // v1.5. early timings
    int machine = ZX_PENTAGON ? 7 : ZX == 16 ? 0 : ZX == 48 ? 1 : ZX == 128 ? 2 : ZX == 200 ? 3 : ZX == 210 ? 4 : 5;
    byte head[8] = { 'Z','X','S','T', 1,5, machine, 0 };
    int ok = fwrite(head, 8, 1, fp) == 1;

    p = buf; memset(buf, 0, 32); strncpy((char*)buf, creator, 31); p += 32;
    put16_(major); put16_(minor);
    ok &= szx_block(fp, "CRTR", buf, p - buf);

    p = buf;
    put8(AF(cpu)); put8(AF(cpu) >> 8); put16_(BC(cpu)); put16_(DE(cpu)); put16_(HL(cpu));
    put8(AF2(cpu)); put8(AF2(cpu) >> 8); put16_(BC2(cpu)); put16_(DE2(cpu)); put16_(HL2(cpu));
    int pc = PC(cpu) - !!cpu.halt_line; // if halted, it is the address of HALT itself
    put16_(IX(cpu)); put16_(IY(cpu)); put16_(SP(cpu)); put16_(pc);
    put8(I(cpu)); put8(R(cpu)); put8(!!IFF1(cpu)); put8(!!IFF2(cpu)); put8(IM(cpu));
    int ts = beam_tstates(), hold = 32 + 4 * (ZX == 128 || ZX == 200 || ZX_PENTAGON);
    put16_(ts); put16_(ts >> 16); put8(ts < hold ? hold - ts : 0);
    put8((cpu.data.uint8_array[0] == 0xFB ? 1 : 0) | (cpu.halt_line ? 2 : 0) | (cpu.q ? 4 : 0));
    put16_(WZ(cpu));
    ok &= szx_block(fp, "Z80R", buf, p - buf);

    p = buf;
    put8(ZXBorderColor & 7); put8(ZX >= 128 ? page128 : 0); put8(ZX >= 210 ? page2a : 0); put8(ZXBorderColor & 7); put16_(0); put16_(0);
    ok &= szx_block(fp, "SPCR", buf, p - buf);

    p = buf;
    put16_(!!issue2); put16_(0); put8(8); // no joystick typing keys
    ok &= szx_block(fp, "KEYB", buf, p - buf);

    if( ZX >= 128 ) { // active chip only. format knows nothing about turbosound
        p = buf;
        put8(0); put8(ay_current_reg[turbosound]); for( int i = 0; i < 16; ++i ) put8(ay_registers[turbosound][i]);
        ok &= szx_block(fp, "AY\0\0", buf, p - buf);
    }
    if( ZX_ULAPLUS && ulaplus_enabled ) {
        p = buf;
        put8(1); put8(ulaplus_mode << 6 | ulaplus_data); for( int i = 0; i < 64; ++i ) put8(ulaplus_registers[i]); put8(0);
        ok &= szx_block(fp, "PLTT", buf, p - buf);
    }

    for( int i = 0; i < 8; ++i ) {
        if( ZX == 16 ? i != 5 : ZX == 48 ? i != 0 && i != 2 && i != 5 : 0 ) continue;
        mz_stream z = {0};
        z.next_in = RAM_BANK(i), z.avail_in = 16384, z.next_out = buf + 3, z.avail_out = 16384;
        int packed = mz_deflateInit(&z, 9) == MZ_OK && mz_deflate(&z, MZ_FINISH) == MZ_STREAM_END, len = packed ? z.total_out : 16384;
        mz_deflateEnd(&z);
        if( !packed ) memcpy(buf + 3, RAM_BANK(i), 16384); // noise. it does not get any smaller
        p = buf; put16_(packed); put8(i);
        ok &= szx_block(fp, "RAMP", buf, 3 + len);
    }
    #undef put16_
    #undef put8
    return ok;
}
