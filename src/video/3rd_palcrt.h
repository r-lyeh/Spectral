// PAL-CRT 1.2.2, single header version (pal.h + pal_core.h + pal.c + pal_core.c, unmodified except for includes, and
// line length + number of lines being variable: see pal_hres, pal_vres. sample rate does not change, so wider pictures get more samples)
// https://github.com/LMP88959/PAL-CRT by EMMIR 2018-2023
/*
Feel free to use the code in any way you would like, however, if you release anything with it,
a comment in your code/README saying where you got this code would be a nice gesture but it’s not mandatory.

The software is provided "as is", without warranty of any kind, express or implied,
including but not limited to the warranties of merchantability,
fitness for a particular purpose and noninfringement.
In no event shall the authors or copyright holders be liable for any claim,
damages or other liability, whether in an action of contract, tort or otherwise,
arising from, out of or in connection with the software or the use or other dealings in the software.
*/

#include <stdlib.h>
#include <string.h>

/*****************************************************************************/
/*
 * PAL/CRT - integer-only PAL video signal encoding / decoding emulation
 *
 *   by EMMIR 2018-2023
 *
 *   GitHub : https://github.com/LMP88959/PAL-CRT
 *   YouTube: https://www.youtube.com/@EMMIR_KC/videos
 *   Discord: https://discord.com/invite/hdYctSmyQJ
 */
/*****************************************************************************/

#ifndef _PAL_H_
#define _PAL_H_

#ifdef __cplusplus
extern "C" {
#endif

/* pal.h
 *
 * An interface to convert a digital image to an analog PAL signal.
 * 
 */

/* 283.75 color cycles per line */
#define PAL_CC_LINE 28375

/* NOTE, in general, increasing PAL_CB_FREQ reduces blur and bleed */
#define PAL_CB_FREQ     4 /* carrier frequency relative to sample rate */
#define PAL_HRES_STD    (PAL_CC_LINE * PAL_CB_FREQ / 100) /* standard horizontal res */
#define PAL_VRES_STD    312                       /* standard vertical resolution */
#define PAL_HRES_MAX    (PAL_HRES_STD + 1600)     /* must be PAL_HRES_STD + multiple of 4 (keeps carrier phase) */
#define PAL_VRES_MAX    (PAL_VRES_STD + 400)      /* must be multiple of 4 (keeps PAL switch) */
static int pal_hres = PAL_HRES_STD, pal_vres = PAL_VRES_STD, pal_rows = 0; /* current values; same rules apply */
#define PAL_HRES        pal_hres
#define PAL_VRES        pal_vres
#define PAL_INPUT_SIZE  (PAL_HRES * PAL_VRES)

#define PAL_TOP         22     /* first line with active video */
#define PAL_BOT         (PAL_VRES - 1) /* final line with active video */
#define PAL_LINES       (PAL_BOT - PAL_TOP) /* number of active video lines */

/*
 *                      FULL HORIZONTAL LINE SIGNAL (~64000 ns)
 * |---------------------------------------------------------------------------|
 *   HBLANK (~12000 ns)                 ACTIVE VIDEO (~52000 ns)
 * |-------------------||------------------------------------------------------|
 *   
 *   
 *   WITHIN HBLANK PERIOD:
 *   
 *   FP (~1600 ns)  SYNC (~4700 ns)  BW (~800 ns)  CB (~2500 ns)  BP (~2400 ns)
 * |--------------||---------------||------------||-------------||-------------|
 *      BLANK            SYNC           BLANK          BLANK          BLANK
 * 
 */
#define LINE_BEG         0
#define FP_ns            1600      /* front porch */
#define SYNC_ns          4700      /* sync tip */
#define BW_ns            800       /* breezeway with PAL switch */
#define CB_ns            2500      /* color burst */
#define BP_ns            2400      /* back porch */
#define AV_ns            52000     /* active video */
#define HB_ns            (FP_ns + SYNC_ns + BW_ns + CB_ns + BP_ns) /* h blank */
/* line duration should be ~64 ns */
#define LINE_ns          (FP_ns + SYNC_ns + BW_ns + CB_ns + BP_ns + AV_ns)

/* convert nanosecond offset to its corresponding point on the sampled line */
#define ns2pos(ns)       ((ns) * PAL_HRES_STD / LINE_ns)
/* starting points for all the different pulses */
#define FP_BEG           ns2pos(0)
#define SYNC_BEG         ns2pos(FP_ns)
#define BW_BEG           ns2pos(FP_ns + SYNC_ns)
#define CB_BEG           ns2pos(FP_ns + SYNC_ns + BW_ns)
#define BP_BEG           ns2pos(FP_ns + SYNC_ns + BW_ns + CB_ns)
#define AV_BEG           ns2pos(HB_ns)
#define AV_LEN           (ns2pos(AV_ns) + PAL_HRES - PAL_HRES_STD)
#define AV_LEN_MAX       (ns2pos(AV_ns) + PAL_HRES_MAX - PAL_HRES_STD)

#define CB_CYCLES        10

/* 25 Hz offset applied to each line */
#define OFFSET_25Hz(y)  ((((y * 10) * 8192) / 3125))

/* frequencies for bandlimiting */
#define L_FREQ           1773448 /* full line, 4 f_SC PAL sampling */
#define Y_FREQ           520000  /* Luma   (Y) 5.2  MHz */
#define U_FREQ           129000  /* Chroma (U) 1.29 MHz */
#define V_FREQ           129000  /* Chroma (V) 1.29 MHz */

/* IRE units (100 = 1.0V, -40 = 0.0V) */
#define WHITE_LEVEL      100
#define BURST_LEVEL      20
#define BLACK_LEVEL      0
#define BLANK_LEVEL      0
#define SYNC_LEVEL      -40

struct PAL_SETTINGS {
    const unsigned char *data; /* image data */
    int format;     /* pix format (one of the PAL_PIX_FORMATs in pal_core.h) */
    int w, h;       /* width and height of image */
    int raw;        /* 0 = scale image to fit monitor, 1 = don't scale */
    int as_color;   /* 0 = monochrome, 1 = full color */
    unsigned field; /* 0 - infinity */
    int hue;        /* 0-359 */
    int xoffset;    /* x offset in sample space. 0 is minimum value */
    int yoffset;    /* y offset in # of lines. 0 is minimum value */
    int color_phase_error; /* 0-2, 0 = none, 1 = mild, 2 = wild */
    /* make sure your PAL_SETTINGS struct is zeroed out before you do anything */
    int iirs_initialized; /* internal state */
};

#ifdef __cplusplus
}
#endif

#endif

/*****************************************************************************/
/*
 * PAL/CRT - integer-only PAL video signal encoding / decoding emulation
 *
 *   by EMMIR 2018-2023
 *
 *   GitHub : https://github.com/LMP88959/PAL-CRT
 *   YouTube: https://www.youtube.com/@EMMIR_KC/videos
 *   Discord: https://discord.com/invite/hdYctSmyQJ
 */
/*****************************************************************************/

#ifndef _PAL_CORE_H_
#define _PAL_CORE_H_

#ifdef __cplusplus
extern "C" {
#endif

/* pal_core.h
 *
 * The demodulator. This is also where you can define which system to emulate.
 * 
 */

/* library version */
#define PAL_MAJOR 1
#define PAL_MINOR 2
#define PAL_PATCH 2

#define PAL_SYSTEM_PAL    0 /* 'standard' PAL */
#define PAL_SYSTEM_NES    1 /* decode 6 or 9-bit NES pixels */
#define PAL_SYSTEM_NESRGB 2 /* encode RGB image with NES artifacts */

/* the system to be compiled */
#define PAL_SYSTEM PAL_SYSTEM_PAL

#if (PAL_SYSTEM == PAL_SYSTEM_NES)
#elif (PAL_SYSTEM == PAL_SYSTEM_NESRGB)
#elif (PAL_SYSTEM == PAL_SYSTEM_PAL)
/* pal.h inlined above */
#else
#error No system defined
#endif

/* NOTE: this library does not use the alpha channel at all */
#define PAL_PIX_FORMAT_RGB  0  /* 3 bytes per pixel [R,G,B,R,G,B,R,G,B...] */
#define PAL_PIX_FORMAT_BGR  1  /* 3 bytes per pixel [B,G,R,B,G,R,B,G,R...] */
#define PAL_PIX_FORMAT_ARGB 2  /* 4 bytes per pixel [A,R,G,B,A,R,G,B...]   */
#define PAL_PIX_FORMAT_RGBA 3  /* 4 bytes per pixel [R,G,B,A,R,G,B,A...]   */
#define PAL_PIX_FORMAT_ABGR 4  /* 4 bytes per pixel [A,B,G,R,A,B,G,R...]   */
#define PAL_PIX_FORMAT_BGRA 5  /* 4 bytes per pixel [B,G,R,A,B,G,R,A...]   */

/* do bloom emulation (side effect: makes screen have black borders) */
#define PAL_DO_BLOOM    0  /* does not work for NES */
#define PAL_DO_VSYNC    1  /* look for VSYNC */
#define PAL_DO_HSYNC    1  /* look for HSYNC */

struct PAL_CRT {
    signed char analog[PAL_HRES_MAX * PAL_VRES_MAX];
    signed char inp[PAL_HRES_MAX * PAL_VRES_MAX + 64]; /* CRT input, can be noisy */

    int outw, outh; /* output width/height */
    int out_format; /* output pixel format (one of the PAL_PIX_FORMATs) */
    unsigned char *out; /* output image */

    int brightness, contrast, saturation; /* common monitor settings */
    int black_point, white_point; /* user-adjustable */
    int scanlines; /* leave gaps between lines if necessary */
    int blend; /* blend new field onto previous image */
    int chroma_correction; /* aka Hanover bar correction */ 
    int chroma_lag; /* misalignment of Y and UV due to decoding delay */
    /* NOTE!!! chroma_lag is only defined between [-8, 8]
     * anything else provokes undefined behavior and might crash the program
     */
    unsigned v_fac; /* factor to stretch img vertically onto the output img */

    /* internal data */
    int ccf[PAL_VRES_MAX][4]; /* faster color carrier convergence */
    int cc_period; /* vertically */
    int hsync, vsync; /* keep track of sync over frames */
    int rn; /* seed for the 'random' noise */
};

/* Initializes the library. Sets up filters.
 *   w   - width of the output image
 *   h   - height of the output image
 *   f   - format of the output image
 *   out - pointer to output image data
 */
extern void pal_init(struct PAL_CRT *v, int w, int h, int f, unsigned char *out);

/* Updates the output image parameters
 *   w   - width of the output image
 *   h   - height of the output image
 *   f   - format of the output image
 *   out - pointer to output image data
 */
extern void pal_resize(struct PAL_CRT *v, int w, int h, int f, unsigned char *out);

/* Resets the PAL_CRT settings back to their defaults */
extern void pal_reset(struct PAL_CRT *v);

/* Modulates RGB image into an analog PAL signal
 *   s - struct containing settings to apply to this field
 */
extern void pal_modulate(struct PAL_CRT *v, struct PAL_SETTINGS *s);
    
/* Demodulates the PAL signal generated by pal_modulate()
 *   noise - the amount of noise added to the signal (0 - inf)
 */
extern void pal_demodulate(struct PAL_CRT *v, int noise);

/* Get the bytes per pixel for a certain PAL_PIX_FORMAT_
 * 
 *   format - the format to get the bytes per pixel for
 *   
 * returns 0 if the specified format does not exist
 */
extern int pal_bpp4fmt(int format);

/*****************************************************************************/
/*************************** FIXED POINT SIN/COS *****************************/
/*****************************************************************************/

#define T14_2PI           16384
#define T14_MASK          (T14_2PI - 1)
#define T14_PI            (T14_2PI / 2)

extern void pal_sincos14(int *s, int *c, int n);

#ifdef __cplusplus
}
#endif

#endif

#define init_iir pal_init_iir
#define EQF PAL_EQF
/*****************************************************************************/
/*
 * PAL/CRT - integer-only PAL video signal encoding / decoding emulation
 *
 *   by EMMIR 2018-2023
 *
 *   GitHub : https://github.com/LMP88959/PAL-CRT
 *   YouTube: https://www.youtube.com/@EMMIR_KC/videos
 *   Discord: https://discord.com/invite/hdYctSmyQJ
 */
/*****************************************************************************/


#if (PAL_SYSTEM == PAL_SYSTEM_PAL)
#include <stdlib.h>
#include <string.h>

#define EXP_P         11
#define EXP_ONE       (1 << EXP_P)
#define EXP_MASK      (EXP_ONE - 1)
#define EXP_PI        6434
#define EXP_MUL(x, y) (((x) * (y)) >> EXP_P)
#define EXP_DIV(x, y) (((x) << EXP_P) / (y))

static int e11[] = {
    EXP_ONE,
    5567,  /* e   */
    15133, /* e^2 */
    41135, /* e^3 */
    111817 /* e^4 */
}; 

/* fixed point e^x */
static int
expx(int n)
{
    int neg, idx, res;
    int nxt, acc, del;
    int i;

    if (n == 0) {
        return EXP_ONE;
    }
    neg = n < 0;
    if (neg) {
        n = -n;
    }
    idx = n >> EXP_P;
    res = EXP_ONE;
    for (i = 0; i < idx / 4; i++) {
        res = EXP_MUL(res, e11[4]);
    }
    idx &= 3;
    if (idx > 0) {
        res = EXP_MUL(res, e11[idx]);
    }
    
    n &= EXP_MASK;
    nxt = EXP_ONE;
    acc = 0;
    del = 1;
    for (i = 1; i < 17; i++) {
        acc += nxt / del;
        nxt = EXP_MUL(nxt, n);
        del *= i;
        if (del > nxt || nxt <= 0 || del <= 0) {
            break;
        }
    }
    res = EXP_MUL(res, acc);

    if (neg) {
        res = EXP_DIV(EXP_ONE, res);
    }
    return res;
}

/*****************************************************************************/
/********************************* FILTERS ***********************************/
/*****************************************************************************/

/* infinite impulse response low pass filter for bandlimiting YUV */
static struct IIRLP {
    int c;
    int h; /* history */
} iirY, iirU, iirV;

/* freq  - total bandwidth
 * limit - max frequency
 */
static void
init_iir(struct IIRLP *f, int freq, int limit)
{
    int rate; /* cycles/pixel rate */
    
    memset(f, 0, sizeof(struct IIRLP));
    rate = (freq << 9) / limit;
    f->c = EXP_ONE - expx(-((EXP_PI << 9) / rate));
}

static void
reset_iir(struct IIRLP *f)
{
    f->h = 0;
}

/* hi-pass for debugging */
#define HIPASS 0

static int
iirf(struct IIRLP *f, int s)
{
    f->h += EXP_MUL(s - f->h, f->c);
#if HIPASS
    return s - f->h;
#else
    return f->h;
#endif
}

extern void
pal_modulate(struct PAL_CRT *v, struct PAL_SETTINGS *s)
{
    int x, y, xo, yo;
    int destw = AV_LEN;
    int desth = pal_rows ? pal_rows : ((PAL_LINES * 64500) >> 16);
    static int iccf[PAL_VRES_MAX][4];
    int ccsin[4][4]; /* color phase for mod */
    int ccburst[4][4]; /* color phase for burst */
    int bsign[4];
    int sn, cs, n;
    int framephase;

    int bpp;
    if (!s->iirs_initialized) {
        init_iir(&iirY, L_FREQ, Y_FREQ);
        init_iir(&iirU, L_FREQ, U_FREQ);
        init_iir(&iirV, L_FREQ, V_FREQ);
        s->iirs_initialized = 1;
    }

#if PAL_DO_BLOOM
    if (s->raw) {
        destw = s->w;
        desth = s->h;
        if (destw > ((AV_LEN * 55500) >> 16)) {
            destw = ((AV_LEN * 55500) >> 16);
        }
        if (desth > ((PAL_LINES * 63500) >> 16)) {
            desth = ((PAL_LINES * 63500) >> 16);
        }
    } else {
        destw = (AV_LEN * 55500) >> 16;
        desth = (PAL_LINES * 63500) >> 16;
    }
#else
    if (s->raw) {
        destw = s->w;
        desth = s->h;
        if (destw > AV_LEN) {
            destw = AV_LEN;
        }
        if (desth > ((PAL_LINES * 64500) >> 16)) {
            desth = ((PAL_LINES * 64500) >> 16);
        }
    }
#endif
    /* phase changes by 270 degrees each frame */
    framephase = (s->field & 7) * 270;
    s->field &= 1;
    if (s->as_color) {
        for (y = 0; y < 4; y++) {
            int vert = (y) * 90;
            bsign[y] = ((y & 1) ? -1 : 1);
            for (x = 0; x < 4; x++) {
                int calign;
                n = -vert + s->hue + x * 90 + 45 + framephase;
                n += s->field * 180;
                /* swinging burst */
                ccburst[y][x] = (n + bsign[y] * 45) * 8192 / 180;
                calign = 25 - (s->color_phase_error * 20);
                ccsin[y][x] = (n - (180 + calign)) * 8192 / 180;
            }
        }
    } else {
        memset(ccburst, 0, sizeof(ccburst));
        memset(ccsin, 0, sizeof(ccsin));
    }

    bpp = pal_bpp4fmt(s->format);
    if (bpp == 0) {
        return; /* just to be safe */
    }
    xo = AV_BEG  + s->xoffset + (AV_LEN    - destw) / 2;
    yo = PAL_TOP + s->yoffset + (PAL_LINES - desth) / 2;
    
    /* align signal */
    xo = (xo & ~3);

    for (n = 0; n < PAL_VRES; n++) {
        int t; /* time */
        signed char *line = &v->analog[n * PAL_HRES];
        
        t = LINE_BEG;

        if (n <= 3) {
            /* equalizing pulses - small blips of sync, mostly blank */
            while (t < (46   * PAL_HRES / 100)) line[t++] = BLANK_LEVEL;
            while (t < (50  * PAL_HRES / 100)) line[t++] = SYNC_LEVEL;
            while (t < (96  * PAL_HRES / 100)) line[t++] = BLANK_LEVEL;
            while (t < (100 * PAL_HRES / 100)) line[t++] = SYNC_LEVEL;
        } else if (n >= 4 && n <= 6) {
            int even[4] = { 46, 50, 96, 100 };
            int odd[4] =  { 4, 50, 96, 100 };
            int *offs = even;
            if (s->field == 1) {
                offs = odd;
            }
            /* vertical sync pulse - small blips of blank, mostly sync */
            while (t < (offs[0] * PAL_HRES / 100)) line[t++] = SYNC_LEVEL;
            while (t < (offs[1] * PAL_HRES / 100)) line[t++] = BLANK_LEVEL;
            while (t < (offs[2] * PAL_HRES / 100)) line[t++] = SYNC_LEVEL;
            while (t < (offs[3] * PAL_HRES / 100)) line[t++] = BLANK_LEVEL;
        } else {
            /* video line */
            while (t < SYNC_BEG) line[t++] = BLANK_LEVEL; /* FP */
            while (t < BW_BEG)   line[t++] = SYNC_LEVEL;  /* SYNC */
            /* PAL switch */
            if (bsign[n & 3] == 1) {
                while (t < CB_BEG) line[t++] = BLANK_LEVEL;
            } else {
                while (t < CB_BEG) line[t++] = SYNC_LEVEL;
            }
           
            while (t < AV_BEG)   line[t++] = BLANK_LEVEL; /* CB + BP */
            if (n < PAL_TOP) {
                while (t < PAL_HRES) line[t++] = BLANK_LEVEL;
            }
            for (t = CB_BEG; t < CB_BEG + (CB_CYCLES * PAL_CB_FREQ); t++) {
                pal_sincos14(&sn, &cs, ccburst[n & 3][t & 3] - OFFSET_25Hz(n));
                line[t] = (BLANK_LEVEL + ((sn >> 10) * BURST_LEVEL)) >> 5;
                iccf[(n + 3) % PAL_VRES][t & 3] = line[t];
            }
        }
    }
    
    for (y = 0; y < desth; y++) {
        int field_offset;
        int sy;
        int o25Hz;
        
        field_offset = (s->field * s->h + desth) / desth / 2;
        sy = (y * s->h) / desth;
    
        sy += field_offset;

        if (sy >= s->h) sy = s->h - 1;
        
        sy *= s->w;
        
        reset_iir(&iirY);
        reset_iir(&iirU);
        reset_iir(&iirV);
        
        o25Hz = OFFSET_25Hz(y + yo);
        int sn4[4], cs4[4]; /* phases repeat every 4 samples */
        for (x = 0; x < 4; x++) pal_sincos14(&sn4[x], &cs4[x], ccsin[(y + yo) & 3][x] - o25Hz);
        int step = (s->w << 16) / destw, at = 0;
        
        for (x = 0; x < destw; x++, at += step) {
            int fy, fu = 0, fv = 0;
            int rA, gA, bA;
            const unsigned char *pix;
            int ire; /* composite signal */
            int voff;
            
            pix = s->data + (((at >> 16) + sy) * bpp);
            switch (s->format) {
                case PAL_PIX_FORMAT_RGB:
                case PAL_PIX_FORMAT_RGBA:
                    rA = pix[0];
                    gA = pix[1];
                    bA = pix[2];
                    break;
                case PAL_PIX_FORMAT_BGR: 
                case PAL_PIX_FORMAT_BGRA:
                    rA = pix[2];
                    gA = pix[1];
                    bA = pix[0];
                    break;
                case PAL_PIX_FORMAT_ARGB:
                    rA = pix[1];
                    gA = pix[2];
                    bA = pix[3];
                    break;
                case PAL_PIX_FORMAT_ABGR:
                    rA = pix[3];
                    gA = pix[2];
                    bA = pix[1];
                    break;
                default:
                    rA = gA = bA = 0;
                    break;
            }
            /* RGB to YUV */
            fy = (19595 * rA + 38470 * gA +  7471 * bA) >> 14;
            ire = BLACK_LEVEL + v->black_point;
            /* bandlimit Y,U,V */
            voff = ((y + yo) & 3);
            fy = iirf(&iirY, fy);
            if (s->as_color) {
                sn = sn4[(x + xo) & 3], cs = cs4[(x + xo) & 3];
                fu = 32244 * ((bA << 2) - fy) >> 16;
                fv = 57475 * ((rA << 2) - fy) >> 16;
                fu = iirf(&iirU, fu) * sn >> 14;
                fv = bsign[voff] * iirf(&iirV, fv) * cs >> 14;
            }
            ire += (fy + fu + fv) * (WHITE_LEVEL * v->white_point / 100) >> 10;
            if (ire < 0)   ire = 0;
            if (ire > 110) ire = 110;

            v->analog[(x + xo) + (y + yo) * PAL_HRES] = ire;
        }
    }
    /* 25 Hz offset makes it so the phase does not repeat in a field */
    for (n = 0; n < PAL_VRES; n++) {
        for (x = 0; x < 4; x++) {
            v->ccf[n][x] = iccf[n][x] << 7;
        }
    }
    v->cc_period = PAL_VRES;
}
#endif

/*****************************************************************************/
/*
 * PAL/CRT - integer-only PAL video signal encoding / decoding emulation
 *
 *   by EMMIR 2018-2023
 *
 *   GitHub : https://github.com/LMP88959/PAL-CRT
 *   YouTube: https://www.youtube.com/@EMMIR_KC/videos
 *   Discord: https://discord.com/invite/hdYctSmyQJ
 */
/*****************************************************************************/


#include <stdlib.h>
#include <string.h>

/* ensure negative values for x get properly modulo'd */
#define POSMOD(x, n)     (((x) % (n) + (n)) % (n))

static int sigpsin15[18] = { /* significant points on sine wave (15-bit) */
    0x0000,
    0x0c88,0x18f8,0x2528,0x30f8,0x3c50,0x4718,0x5130,0x5a80,
    0x62f0,0x6a68,0x70e0,0x7640,0x7a78,0x7d88,0x7f60,0x8000,
    0x7f60
};

static int
sintabil8(int n)
{
    int f, i, a, b;

    /* looks scary but if you don't change T14_2PI
     * it won't cause out of bounds memory reads
     */
    f = n >> 0 & 0xff;
    i = n >> 8 & 0xff;
    a = sigpsin15[i];
    b = sigpsin15[i + 1];
    return (a + ((b - a) * f >> 8));
}

/* 14-bit interpolated sine/cosine */
extern void
pal_sincos14(int *s, int *c, int n)
{
    int h;

    n &= T14_MASK;
    h = n & ((T14_2PI >> 1) - 1);

    if (h > ((T14_2PI >> 2) - 1)) {
        *c = -sintabil8(h - (T14_2PI >> 2));
        *s = sintabil8((T14_2PI >> 1) - h);
    } else {
        *c = sintabil8((T14_2PI >> 2) - h);
        *s = sintabil8(h);
    }
    if (n > ((T14_2PI >> 1) - 1)) {
        *c = -*c;
        *s = -*s;
    }
}

extern int
pal_bpp4fmt(int format)
{
    switch (format) {
        case PAL_PIX_FORMAT_RGB:
        case PAL_PIX_FORMAT_BGR:
            return 3;
        case PAL_PIX_FORMAT_ARGB:
        case PAL_PIX_FORMAT_RGBA:
        case PAL_PIX_FORMAT_ABGR:
        case PAL_PIX_FORMAT_BGRA:
            return 4;
        default:
            return 0;
    }
}

/*****************************************************************************/
/********************************* FILTERS ***********************************/
/*****************************************************************************/

/* convolution is much faster but the EQ looks softer, more authentic, and more analog */
#define USE_CONVOLUTION 0
#define USE_7_SAMPLE 0
#define USE_6_SAMPLE 0
#define USE_5_SAMPLE 1

#if USE_CONVOLUTION

/* NOT 3 band equalizer, faster convolution instead.
 * eq function names preserved to keep code clean
 */
static struct EQF {
    int h[7];
} eqY, eqU, eqV;

/* params unused to keep the function the same */
static void
init_eq(struct EQF *f,
        int f_lo, int f_hi, int rate,
        int g_lo, int g_mid, int g_hi)
{
    memset(f, 0, sizeof(struct EQF));
}

static void
reset_eq(struct EQF *f)
{
    memset(f->h, 0, sizeof(f->h));
}

static int
eqf(struct EQF *f, int s)
{
    int i;
    int *h = f->h;

    for (i = 6; i > 0; i--) {
        h[i] = h[i - 1];
    }
    h[0] = s;
#if USE_7_SAMPLE
    /* index : 0 1 2 3 4 5 6 */
    /* weight: 1 4 7 8 7 4 1 */
    return (s + h[6] + ((h[1] + h[5]) * 4) + ((h[2] + h[4]) * 7) + (h[3] * 8)) >> 5;
#elif USE_6_SAMPLE
    /* index : 0 1 2 3 4 5 */
    /* weight: 1 3 4 4 3 1 */
    return (s + h[5] + 3 * (h[1] + h[4]) + 4 * (h[2] + h[3])) >> 4;
#elif USE_5_SAMPLE
    /* index : 0 1 2 3 4 */
    /* weight: 1 2 2 2 1 */
    return (s + h[4] + ((h[1] + h[2] + h[3]) << 1)) >> 3;
#else
    /* index : 0 1 2 3 */
    /* weight: 1 1 1 1*/
    return (s + h[3] + h[1] + h[2]) >> 2;
#endif
}

#else

#define HISTLEN     3
#define HISTOLD     (HISTLEN - 1) /* oldest entry */
#define HISTNEW     0             /* newest entry */

#define EQ_P        16 /* if changed, the gains will need to be adjusted */
#define EQ_R        (1 << (EQ_P - 1)) /* rounding */
/* three band equalizer */
static struct EQF {
    int lf, hf; /* fractions */
    int g[3]; /* gains */
    int fL[4];
    int fH[4];
    int h[HISTLEN]; /* history */
} eqY, eqU, eqV;

/* f_lo - low cutoff frequency
 * f_hi - high cutoff frequency
 * rate - sampling rate
 * g_lo, g_mid, g_hi - gains
 */
static void
init_eq(struct EQF *f,
        int f_lo, int f_hi, int rate,
        int g_lo, int g_mid, int g_hi)
{
    int sn, cs;

    memset(f, 0, sizeof(struct EQF));

    f->g[0] = g_lo;
    f->g[1] = g_mid;
    f->g[2] = g_hi;

    pal_sincos14(&sn, &cs, T14_PI * f_lo / rate);
#if (EQ_P >= 15)
    f->lf = 2 * (sn << (EQ_P - 15));
#else
    f->lf = 2 * (sn >> (15 - EQ_P));
#endif
    pal_sincos14(&sn, &cs, T14_PI * f_hi / rate);
#if (EQ_P >= 15)
    f->hf = 2 * (sn << (EQ_P - 15));
#else
    f->hf = 2 * (sn >> (15 - EQ_P));
#endif
}

static void
reset_eq(struct EQF *f)
{
    memset(f->fL, 0, sizeof(f->fL));
    memset(f->fH, 0, sizeof(f->fH));
    memset(f->h, 0, sizeof(f->h));
}

static int
eqf(struct EQF *f, int s)
{
    int i, r[3];

    f->fL[0] += (f->lf * (s - f->fL[0]) + EQ_R) >> EQ_P;
    f->fH[0] += (f->hf * (s - f->fH[0]) + EQ_R) >> EQ_P;

    for (i = 1; i < 4; i++) {
        f->fL[i] += (f->lf * (f->fL[i - 1] - f->fL[i]) + EQ_R) >> EQ_P;
        f->fH[i] += (f->hf * (f->fH[i - 1] - f->fH[i]) + EQ_R) >> EQ_P;
    }

    r[0] = f->fL[3];
    r[1] = f->fH[3] - f->fL[3];
    r[2] = f->h[HISTOLD] - f->fH[3];

    for (i = 0; i < 3; i++) {
        r[i] = (r[i] * f->g[i]) >> EQ_P;
    }

    for (i = HISTOLD; i > 0; i--) {
        f->h[i] = f->h[i - 1];
    }
    f->h[HISTNEW] = s;

    return (r[0] + r[1] + r[2]);
}

#endif

/*****************************************************************************/
/***************************** PUBLIC FUNCTIONS ******************************/
/*****************************************************************************/

extern void
pal_resize(struct PAL_CRT *v, int w, int h, int f, unsigned char *out)
{
    v->outw = w;
    v->outh = h;
    v->out_format = f;
    v->out = out;
}

extern void
pal_reset(struct PAL_CRT *v)
{
    v->saturation = 10;
    v->brightness = 0;
    v->contrast = 180;
    v->black_point = 0;
    v->white_point = 100;
    v->hsync = 0;
    v->vsync = 0;
}

extern void
pal_init(struct PAL_CRT *v, int w, int h, int f, unsigned char *out)
{
    memset(v, 0, sizeof(struct PAL_CRT));
    pal_resize(v, w, h, f, out);
    pal_reset(v);
    v->rn = 194;

    /* kilohertz to line sample conversion */
#define kHz2L(kHz) (PAL_HRES_STD * (kHz * 100) / L_FREQ)

    /* band gains are pre-scaled as 16-bit fixed point
     * if you change the EQ_P define, you'll need to update these gains too
     */
    init_eq(&eqY, kHz2L(1890), kHz2L(3320), PAL_HRES_STD, 65536, 8192, 9175);
    init_eq(&eqU, kHz2L(80),   kHz2L(1320), PAL_HRES_STD, 65536, 65536, 1311);
    init_eq(&eqV, kHz2L(80),   kHz2L(1320), PAL_HRES_STD, 65536, 65536, 1311);
}

/* search windows, in samples */
#define HSYNC_WINDOW 6
#define VSYNC_WINDOW 6

/* decodes a range of lines. bands are independent, so they can run in parallel */
static int
pal_demod_band(struct PAL_CRT *c, int noise, int field, int from, int to)
{
    struct {
        int y, u, v;
    } outbuf[AV_LEN_MAX + 16], *out = outbuf + 8, *yuvA, *yuvB;
    struct { int u, v; } delay_line[AV_LEN_MAX + 1] = {{0}};
    struct EQF eqY_ = eqY, eqU_ = eqU, eqV_ = eqV;
    int i, line, s;
    signed char *sig;
    int *ccr, ccline[4]; /* color carrier signal */
    int huesn, huecs;
    int xnudge = -3, ynudge = 3;
    int bright = c->brightness - (BLACK_LEVEL + c->black_point);
    int bpp = pal_bpp4fmt(c->out_format), pitch = c->outw * bpp;

    /* first line is only decoded to fill the delay line, unless it is the first one of the picture */
    int hsync = 0; // our lines are always aligned. c->hsync is no good: it comes from last lines, which have no sync
    for (line = from - (from > PAL_TOP); line < to; line++) {
        int hidden = line < from;
        unsigned pos, ln, scanR;
        int scanL, dx;
        int L, R;
        unsigned char *cL, *cR;
        int wave[4];
        int dcu, dcv; /* decoded U, V */
        int xpos, ypos;
        int beg, end;
        int phasealign;
        int odd;
#if PAL_DO_BLOOM
        int line_w;
#endif

        beg = (line - PAL_TOP + 0) * (c->outh + c->v_fac) / PAL_LINES + field;
        end = (line - PAL_TOP + 1) * (c->outh + c->v_fac) / PAL_LINES + field;

        if (beg >= c->outh) { continue; }
        if (end > c->outh) { end = c->outh; }

        /* Look for horizontal sync.
         * See comment above regarding vertical sync.
         */
        ln = (POSMOD(line + c->vsync, PAL_VRES)) * PAL_HRES;
        sig = c->inp + ln + hsync;

        s = 0;
        for (i = -HSYNC_WINDOW; i < HSYNC_WINDOW; i++) {
            s += sig[SYNC_BEG + i];
            if (s <= (4 * SYNC_LEVEL)) {
                break;
            }
        }
#if PAL_DO_HSYNC
        hsync = POSMOD(i + hsync, PAL_HRES);
#else
        hsync = 0;
#endif

        xpos = POSMOD(AV_BEG + hsync + xnudge, PAL_HRES);
        ypos = POSMOD(line + c->vsync + ynudge, PAL_VRES);
        pos = xpos + ypos * PAL_HRES;

        sig = c->inp + ln + hsync;
        odd = 0; /* PAL switch, odd line has SYNC in breezeway, even is blank */
        s = 0;
        for (i = 0; i < 8; i++) {
            s += sig[BW_BEG + i];
            if (s <= (4 * SYNC_LEVEL)) {
                odd = 1;
                break;
            }
        }
        memcpy(ccline, c->ccf[ypos % c->cc_period], sizeof(ccline)); /* copied, as bands share a line */
        ccr = ccline;
        sig = c->inp + ln + (hsync & ~3);
        for (i = CB_BEG; i < CB_BEG + (CB_CYCLES * PAL_CB_FREQ); i++) {
            int p, n;
            p = ccr[i & 3] * 127 / 128; /* fraction of the previous */
            n = sig[i];                 /* mixed with the new sample */
            ccr[i & 3] = p + n;
        }

        phasealign = POSMOD(hsync, 4);

        if (!odd) {
            phasealign -= 1;
        }
        odd = odd ? -1 : 1;

        pal_sincos14(&huesn, &huecs, 90 * 8192 / 180 - OFFSET_25Hz(line));
        huesn >>= 7; /* make 8-bit */
        huecs >>= 7;

        /* amplitude of carrier = saturation, phase difference = hue */
        dcu = ccr[(phasealign + 1) & 3] - ccr[(phasealign + 3) & 3];
        dcv = ccr[(phasealign + 2) & 3] - ccr[(phasealign + 0) & 3];

        wave[0] = ((dcu * huecs - dcv * huesn) >> 8) * c->saturation;
        wave[1] = ((dcv * huecs + dcu * huesn) >> 8) * c->saturation;
        wave[2] = -wave[0];
        wave[3] = -wave[1];

        sig = c->inp + pos;
#if PAL_DO_BLOOM
        s = 0;
        for (i = 0; i < AV_LEN; i++) {
            s += sig[i]; /* sum up the scan line */
        }
        /* bloom emulation */
        prev_e = (prev_e * 123 / 128) + ((((max_e >> 1) - s) << 10) / max_e);
        line_w = (AV_LEN * 112 / 128) + (prev_e >> 9);

        dx = (line_w << 12) / c->outw;
        scanL = ((AV_LEN / 2) - (line_w >> 1) + 8) << 12;
        scanR = (AV_LEN - 1) << 12;

        L = (scanL >> 12);
        R = (scanR >> 12);
#else
        dx = ((AV_LEN - 1) << 12) / c->outw;
        scanL = 0;
        scanR = (AV_LEN - 1) << 12;
        L = 0;
        R = AV_LEN;
#endif
        reset_eq(&eqY_);
        reset_eq(&eqU_);
        reset_eq(&eqV_);

        for (i = L; i < R; i++) {
            int dmU, dmV;
            int ou, ov;

            dmU = sig[i] * wave[(i + 0) & 3];
            dmV = sig[i] * wave[(i + 3) & 3] * odd;
            if (c->chroma_correction) {
                                ou = dmU;
                ov = dmV;
                dmU = (delay_line[i].u + dmU) / 2;
                dmV = (delay_line[i].v + dmV) / 2;
                delay_line[i].u = ou;
                delay_line[i].v = ov;
            }
            out[i].y = eqf(&eqY_, sig[i] + bright) << 4;
            out[i + c->chroma_lag].u = eqf(&eqU_, dmU >> 9) >> 3;
            out[i + c->chroma_lag].v = eqf(&eqV_, dmV >> 9) >> 3;
        }

        if (hidden) { continue; }

        cL = c->out + (beg * pitch);
        cR = cL + pitch;

        for (pos = scanL; pos < scanR && cL < cR; pos += dx) {
            int y, u, v;
            int r, g, b;
            int aa, bb;

            R = pos & 0xfff;
            L = 0xfff - R;
            s = pos >> 12;

            yuvA = out + s;
            yuvB = out + s + 1;

            /* interpolate between samples if needed */
            y = ((yuvA->y * L) >>  2) + ((yuvB->y * R) >>  2);
            u = ((yuvA->u * L) >> 14) + ((yuvB->u * R) >> 14);
            v = ((yuvA->v * L) >> 14) + ((yuvB->v * R) >> 14);

            /* YUV to RGB */
            r = (((y + 4669 * v) >> 12) * c->contrast) >> 8;
            g = (((y - 1622 * u - 2380 * v) >> 12) * c->contrast) >> 8;
            b = (((y + 8311 * u) >> 12) * c->contrast) >> 8;

            if (r < 0) r = 0;
            if (g < 0) g = 0;
            if (b < 0) b = 0;
            if (r > 255) r = 255;
            if (g > 255) g = 255;
            if (b > 255) b = 255;

            if (c->blend) {
                aa = (r << 16 | g << 8 | b);

                switch (c->out_format) {
                    case PAL_PIX_FORMAT_RGB:
                    case PAL_PIX_FORMAT_RGBA:
                        bb = cL[0] << 16 | cL[1] << 8 | cL[2];
                        break;
                    case PAL_PIX_FORMAT_BGR:
                    case PAL_PIX_FORMAT_BGRA:
                        bb = cL[2] << 16 | cL[1] << 8 | cL[0];
                        break;
                    case PAL_PIX_FORMAT_ARGB:
                        bb = cL[1] << 16 | cL[2] << 8 | cL[3];
                        break;
                    case PAL_PIX_FORMAT_ABGR:
                        bb = cL[3] << 16 | cL[2] << 8 | cL[1];
                        break;
                    default:
                        bb = 0;
                        break;
                }

                /* blend with previous color there */
                bb = (((aa & 0xfefeff) >> 1) + ((bb & 0xfefeff) >> 1));
            } else {
                bb = (r << 16 | g << 8 | b);
            }

            switch (c->out_format) {
                case PAL_PIX_FORMAT_RGB:
                    cL[0] = bb >> 16 & 0xff;
                    cL[1] = bb >>  8 & 0xff;
                    cL[2] = bb >>  0 & 0xff;
                    break;

                case PAL_PIX_FORMAT_RGBA:
                    cL[0] = bb >> 16 & 0xff;
                    cL[1] = bb >>  8 & 0xff;
                    cL[2] = bb >>  0 & 0xff;
                    cL[3] = 0xff;
                    break;

                case PAL_PIX_FORMAT_BGR:
                    cL[0] = bb >>  0 & 0xff;
                    cL[1] = bb >>  8 & 0xff;
                    cL[2] = bb >> 16 & 0xff;
                    break;

                case PAL_PIX_FORMAT_BGRA:
                    cL[0] = bb >>  0 & 0xff;
                    cL[1] = bb >>  8 & 0xff;
                    cL[2] = bb >> 16 & 0xff;
                    cL[3] = 0xff;
                    break;

                case PAL_PIX_FORMAT_ARGB:
                    cL[0] = 0xff;
                    cL[1] = bb >> 16 & 0xff;
                    cL[2] = bb >>  8 & 0xff;
                    cL[3] = bb >>  0 & 0xff;
                    break;

                case PAL_PIX_FORMAT_ABGR:
                    cL[0] = 0xff;
                    cL[1] = bb >>  0 & 0xff;
                    cL[2] = bb >>  8 & 0xff;
                    cL[3] = bb >> 16 & 0xff;
                    break;

                default:
                    break;
            }

            cL += bpp;
        }

        /* duplicate extra lines */
        for (s = beg + 1; s < (end - c->scanlines); s++) {
            memcpy(c->out + s * pitch, c->out + (s - 1) * pitch, pitch);
        }
    }
    return hsync;
}

/* optional parallelizer */
static void (*pal_bands)(struct PAL_CRT *c, int noise, int field);

extern void
pal_demodulate(struct PAL_CRT *c, int noise)
{
    int i, j, line, rn;
    signed char *sig;
    int s = 0;
    int field, ratio;
    int bpp;

    bpp = pal_bpp4fmt(c->out_format);
    if (bpp == 0) {
        return;
    }

    rn = c->rn;
#if !PAL_DO_VSYNC
    /* determine field before we add noise,
     * otherwise it's not reliably recoverable
     */
    for (i = -VSYNC_WINDOW; i < VSYNC_WINDOW; i++) {
        line = POSMOD(c->vsync + i, PAL_VRES);
        sig = c->analog + line * PAL_HRES;
        s = 0;
        for (j = 0; j < PAL_HRES; j++) {
            s += sig[j];
            if (s <= (125 * PAL_HRES / PAL_HRES_STD * SYNC_LEVEL)) {
                goto found_field;
            }
        }
    }
found_field:
    /* if vsync signal was in second half of line, odd field */
    field = (j > (PAL_HRES / 2));
    c->vsync = -3;
#endif
    for (i = 0; i < PAL_INPUT_SIZE; i++) {
        rn = (int)(214019u * rn + 140327895u);

        /* signal + noise */
        s = c->analog[i] + (((((rn >> 16) & 0xff) - 0x7f) * noise) >> 8);
        if (s >  127) { s =  127; }
        if (s < -127) { s = -127; }
        c->inp[i] = s;
    }
    c->rn = rn;
#if PAL_DO_VSYNC
    /* Look for vertical sync.
     *
     * This is done by integrating the signal and
     * seeing if it exceeds a threshold. The threshold of
     * the vertical sync pulse is much higher because the
     * vsync pulse is a lot longer than the hsync pulse.
     * The signal needs to be integrated to lessen
     * the noise in the signal.
     */
    for (i = -VSYNC_WINDOW; i < VSYNC_WINDOW; i++) {
        line = POSMOD(c->vsync + i, PAL_VRES);
        sig = c->inp + line * PAL_HRES;
        s = 0;
        for (j = 0; j < PAL_HRES; j++) {
            s += sig[j];
            /* increase the multiplier to make the vsync
             * more stable when there is a lot of noise
             */
            if (s <= (125 * PAL_HRES / PAL_HRES_STD * SYNC_LEVEL)) {
                goto vsync_found;
            }
        }
    }
vsync_found:
    c->vsync = line; /* vsync found (or gave up) at this line */
    /* if vsync signal was in second half of line, odd field */
    field = (j > (PAL_HRES / 2));
#endif

    /* ratio of output height to active video lines in the signal */
    ratio = (c->outh << 16) / PAL_LINES;
    ratio = (ratio + 32768) >> 16;

    field = (field * (ratio / 2));

    if (pal_bands) {
        pal_bands(c, noise, field); /* host runs pal_demod_band() from many threads */
    } else {
        c->hsync = pal_demod_band(c, noise, field, PAL_TOP, PAL_BOT);
    }
}

#undef EXP_P
#undef EXP_ONE
#undef EXP_MASK
#undef EXP_PI
#undef EXP_MUL
#undef EXP_DIV
#undef HIPASS
#undef POSMOD
#undef HISTLEN
#undef HISTOLD
#undef HISTNEW
#undef EQ_P
#undef EQ_R
#undef kHz2L
#undef HSYNC_WINDOW
#undef VSYNC_WINDOW
#undef LINE_BEG
#undef FP_ns
#undef SYNC_ns
#undef BW_ns
#undef CB_ns
#undef BP_ns
#undef AV_ns
#undef HB_ns
#undef LINE_ns
#undef ns2pos
#undef FP_BEG
#undef SYNC_BEG
#undef BW_BEG
#undef CB_BEG
#undef BP_BEG
#undef AV_BEG
#undef AV_LEN
#undef AV_LEN_MAX
#undef CB_CYCLES
#undef L_FREQ
#undef Y_FREQ
#undef U_FREQ
#undef V_FREQ
#undef WHITE_LEVEL
#undef BURST_LEVEL
#undef BLACK_LEVEL
#undef BLANK_LEVEL
#undef SYNC_LEVEL
#undef USE_CONVOLUTION
#undef USE_7_SAMPLE
#undef USE_6_SAMPLE
#undef USE_5_SAMPLE
