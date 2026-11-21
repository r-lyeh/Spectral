//-----------------------------------------------------------------------------
// 3rd party emu libs

#include "zx/zx_host.h"
#define play(sample,count) zx_host.play(sample,count)

#define Read1793(...)  (play('seek',1), play('moto',10), Read1793(__VA_ARGS__)) // @fixme: restore 'read'. does not sound right
//#define SeekFDI(...)   (play('seek',1), play('moto',10), SeekFDI(__VA_ARGS__)) // @fixme: restore 'seek', once issue above is fixed
//#define Write1793(...) (play('read',1), play('moto',10), Write1793(__VA_ARGS__))

#define fdc_read()     (play('read',1),        fdc_read())          // @fixme: this audio can never be heard...
#define fdc_seek()     (play('seek',1), play('read',1), fdc_seek()) // ...so i'm playing it here.
#define fdc_motor(on)  (play('moto',on?10:0), fdc_motor(on)) // beware, looping audio! some +3 games left motor of disk drive spinning forever (see: cybernoid2,smaily,rickdangerous2,afterthewar-reimagined)

#define CHIPS_IMPL
#define CHIPS_UTIL_IMPL
#include "zx/emu_spk.h"
#include "zx/emu_ay.h"
#include "zx/emu_ayumi.h"
#include "zx/emu_fdc.h"
#include "zx/emu_wd1793.h"
#define block block2
#include "zx/emu_rzx.h"

// z80. see zx_cpu.h for integration details
// these are the options that redcode recommends for the ZX Spectrum. Q is a boolean with Z80_WITH_QFF, and not a copy of F
#define Z80_WITH_EXECUTE
#define Z80_WITH_FULL_IM0
#define Z80_WITH_QFF
#define Z80_WITH_ZILOG_NMOS_LD_A_IR_BUG
#pragma push_macro("IN")
#pragma push_macro("OUT")
#undef IN
#undef OUT
#include "zx/emu_z80red.h"
#pragma pop_macro("OUT")
#pragma pop_macro("IN")

#include "zx/emu_z80dasm.h"

// RedCode defines lots of short macros. do not leak them
#undef  A
#undef  ADC_SBC_HL_SS
#undef  ADD_16
#undef  AF
#undef  AF_
#undef  A_SYX
#undef  A_YX
#undef  B
#undef  BC
#undef  BC_
#undef  C
#undef  CF
#undef  CONTEXT
#undef  CPX
#undef  CPXR
#undef  DATA
#undef  DE
#undef  DE_
#undef  DJNZ_JR_Z
#undef  E
#undef  EX
#undef  EXIT_HALT
#undef  EX_VSP
#undef  F
#undef  FAQTOR
#undef  FETCH
#undef  FETCH_16
#undef  FETCH_OPCODE
#undef  FETCH_XY_EA
#undef  FLAGS
#undef  FULL_R
#undef  F_C
#undef  F_SZC
#undef  F_SZP
#undef  F_SZPC
#undef  G1
#undef  G3
#undef  H
#undef  HALT_LINE
#undef  HCF
#undef  HF
#undef  HL
#undef  HL_
#undef  I
#undef  IFF1
#undef  IFF2
#undef  IM
#undef  IM0_NOTIFY_RETX
#undef  IN
#undef  INSN
#undef  INT_LINE
#undef  INX
#undef  INXR
#undef  INXR_OTXR_COMMON
#undef  INX_OUTX_COMMON
#undef  IN_VC
#undef  IS_XY_PREFIX
#undef  IX
#undef  IY
#undef  J0
#undef  J1
#undef  K0
#undef  K1
#undef  K3
#undef  L
#undef  LDX
#undef  LDXR
#undef  LD_A_IR
#undef  LD_VWORD_COMMON
#undef  M1
#undef  M3
#undef  MEMPTR
#undef  MEMPTRH
#undef  MEMPTRL
#undef  N
#undef  NF
#undef  NOTIFY
#undef  O
#undef  OPTIONS
#undef  OTXR
#undef  OUT
#undef  OUTX
#undef  P
#undef  PC
#undef  PCH
#undef  PF
#undef  PF_OVERFLOW
#undef  PF_PARITY
#undef  PUSH
#undef  Q
#undef  Q_0
#undef  R
#undef  R7
#undef  READ
#undef  READ_16
#undef  REGISTER_16
#undef  REGISTER_8
#undef  REQUEST
#undef  RESUME
#undef  RET
#undef  RETX
#undef  ROL
#undef  ROR
#undef  RXA
#undef  RXD
#undef  SF
#undef  SP
#undef  SS0
#undef  SS1
#undef  SYXF
#undef  SZCF
#undef  SZPCF
#undef  SZPF
#undef  TT
#undef  U0
#undef  U1
#undef  V0
#undef  V1
#undef  WRITE
#undef  WRITE_16B
#undef  WRITE_16F
#undef  WW
#undef  XCF_SET_FLAGS
#undef  XF
#undef  XY
#undef  XY_PREFIX
#undef  YF
#undef  YXCF
#undef  YXF
#undef  Z
#undef  ZF
#undef  ZF_ZERO
#undef  ZPF
#undef  reti_retn
#undef  xy_xcf
#define AF(cpu)    (cpu).af.uint16_value
#define BC(cpu)    (cpu).bc.uint16_value
#define DE(cpu)    (cpu).de.uint16_value
#define HL(cpu)    (cpu).hl.uint16_value
#define AF2(cpu)   (cpu).af_.uint16_value
#define BC2(cpu)   (cpu).bc_.uint16_value
#define DE2(cpu)   (cpu).de_.uint16_value
#define HL2(cpu)   (cpu).hl_.uint16_value
#define IX(cpu)    (cpu).ix_iy[0].uint16_value
#define IY(cpu)    (cpu).ix_iy[1].uint16_value
#define PC(cpu)    (cpu).pc.uint16_value
#define SP(cpu)    (cpu).sp.uint16_value
#define WZ(cpu)    (cpu).memptr.uint16_value
#define A(cpu)     (cpu).af.uint8_values.at_1
#define F(cpu)     (cpu).af.uint8_values.at_0
#define I(cpu)     (cpu).i
#define R(cpu)     (cpu).r
#define IR(cpu)    (*(uint16_t*)&(cpu).r) // r,i are adjacent
#define IM(cpu)    (cpu).im
#define IFF1(cpu)  (cpu).iff1
#define IFF2(cpu)  (cpu).iff2
#define EI         IFF1
