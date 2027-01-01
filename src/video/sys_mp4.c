// sys_mp4.c: an .mp4 written as it's played (see sys_mp4.h)
#include <math.h>
#include <stdlib.h>
#include <string.h>

// include this file last: minih264 defines __inline as nothing, which breaks any system header after it
#define H264E_MAX_THREADS 0
#define H264E_SVC_API 0
#define H264E_ENABLE_DENOISE 0
#define MINIH264_IMPLEMENTATION
#include "video/3rd_minih264e.h"

typedef struct vsample { int64_t at; int size, n; bool key; } vsample;   // (n: how many frames long)
typedef struct vtrack { vsample *s; int n, cap; } vtrack;
struct mp4 {
    SDL_IOStream *io;
    char path[1024];
    bool bad;
    int w, h, fps, rate;
    int64_t at, mdat;                     // where the next sample goes; where the samples start
    vtrack pic, snd;
    int64_t frames;                       // the pictures' length, in frames (one held: several)
    // the pictures
    H264E_persist_t *enc;
    H264E_scratch_t *scratch;
    void *enc_mem, *scratch_mem;
    uint8_t *yuv_mem, *yuv, *nal;         // (rows of stride bytes, aligned as the encoder wants)
    int stride;
    int nalcap;
    uint8_t sps[128], pps[64];
    int nsps, npps;
    // the sound
    float pend[2][2048];                  // the last 1024 pairs, then those coming
    int npend;
    int64_t pairs;
};

static void mp4_put32(uint8_t *p, uint32_t v) { p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)(v >> 16); p[2] = (uint8_t)(v >> 8); p[3] = (uint8_t)v; }
static bool vsample_put(mp4 *v, vtrack *t, const void *data, int size, bool key) {
    if (v->bad) return false;
    if (SDL_WriteIO(v->io, data, (size_t)size) != (size_t)size) { v->bad = true; return false; }
    if (t->n == t->cap) { t->cap = t->cap ? t->cap * 2 : 1024; t->s = (vsample *)realloc(t->s, sizeof *t->s * (size_t)t->cap); }
    t->s[t->n++] = (vsample){ v->at, size, 1, key };
    v->at += size;
    return true;
}

// ---- AAC-LC: a frame of 1024 pairs -> its bits. MDCT (2048, a sine window), every line divided by one step and kept as
// |x|^3/4, written with the standard's codebook 11 (any value); the step: the smallest whose bits fit the frame's share

enum { AAC_N = 2048, AAC_HALF = 1024, AAC_BANDS = 46, AAC_LINES = 832, AAC_BITS = 2100 };   // (a channel's share: about 97 kbps at 48 kHz; lines up to 19.5 kHz)
static const uint16_t aac_band[AAC_BANDS + 1] = { 0, 4, 8, 12, 16, 20, 24, 28, 32, 36, 40, 48, 56, 64, 72, 80, 88, 96, 108, 120, 132, 144, 160, 176, 196, 216, 240, 264, 292, 320, 352, 384,
    416, 448, 480, 512, 544, 576, 608, 640, 672, 704, 736, 768, 800, 832 };
static const uint16_t aac_book11[289] = {   // (ISO 14496-3's codebook 11: a pair of values 0..16, its code << 4 | its bits)
    0x0004, 0x0065, 0x0196, 0x03d7, 0x09c8, 0x0c68, 0x1a79, 0x390a, 0x3c2a, 0x3dfa, 0x7e6b, 0x7f3b, 0xffbc, 0x7ecb, 0xffac, 0xffec, 0x38ea,
    0x0055, 0x0014, 0x0085, 0x0146, 0x0377, 0x0427, 0x0928, 0x0af8, 0x1919, 0x1a59, 0x1b59, 0x39ea, 0x3c0a, 0x3a2a, 0x3cda, 0x7d6b, 0x0ae8,
    0x0176, 0x0075, 0x0095, 0x0186, 0x0397, 0x0407, 0x08e8, 0x0a38, 0x0b88, 0x1999, 0x1ac9, 0x1c19, 0x3b1a, 0x396a, 0x3bea, 0x3caa, 0x09d8,
    0x03c7, 0x0156, 0x0166, 0x01a6, 0x03b7, 0x0447, 0x0918, 0x0a58, 0x0be8, 0x1969, 0x1ae9, 0x1b99, 0x3a1a, 0x391a, 0x3a5a, 0x3d5a, 0x0948,
    0x09a8, 0x0367, 0x0387, 0x03a7, 0x0417, 0x08c8, 0x09b8, 0x0b08, 0x0c38, 0x19e9, 0x1ab9, 0x1bc9, 0x39fa, 0x38fa, 0x3a9a, 0x3cfa, 0x0938,
    0x0bf8, 0x03e7, 0x03f7, 0x0437, 0x0457, 0x09e8, 0x0a78, 0x0b98, 0x1949, 0x1a29, 0x1ba9, 0x1c39, 0x3a6a, 0x3a7a, 0x3bba, 0x3d4a, 0x09f8,
    0x1a09, 0x08f8, 0x08d8, 0x0908, 0x0988, 0x0a68, 0x0b68, 0x0c48, 0x19f9, 0x1af9, 0x1bf9, 0x399a, 0x3bfa, 0x3b4a, 0x3c9a, 0x3e7a, 0x0a88,
    0x1b69, 0x0ab8, 0x0a48, 0x0aa8, 0x0b28, 0x0c28, 0x0c58, 0x1989, 0x1a49, 0x1b89, 0x38ca, 0x3a4a, 0x3c4a, 0x3c6a, 0x3dda, 0x3e8a, 0x0ad8,
    0x3afa, 0x1929, 0x0bd8, 0x0bc8, 0x18e9, 0x1979, 0x19a9, 0x1a39, 0x1b19, 0x38da, 0x398a, 0x3b7a, 0x3d3a, 0x3d1a, 0x3dba, 0x7ddb, 0x0b48,
    0x3dea, 0x1a99, 0x19b9, 0x19c9, 0x1a19, 0x1aa9, 0x1ad9, 0x1b39, 0x38ba, 0x3b2a, 0x3b8a, 0x3cea, 0x3e1a, 0x3e0a, 0x7d2b, 0x7e5b, 0x0b78,
    0x7e3b, 0x1bb9, 0x1a89, 0x1a69, 0x1b09, 0x1b29, 0x1b79, 0x39ba, 0x39aa, 0x3baa, 0x3b5a, 0x3d6a, 0x7d7b, 0x3e4a, 0x7d8b, 0x7eab, 0x0ba8,
    0x7e8b, 0x3a0a, 0x1bd9, 0x1b49, 0x38aa, 0x1c49, 0x392a, 0x3aaa, 0x3b0a, 0x3bca, 0x3d7a, 0x7d4b, 0x7dcb, 0x7dbb, 0x7d5b, 0x7f0b, 0x0c18,
    0x7fbb, 0x3c8a, 0x3a3a, 0x395a, 0x39da, 0x3aca, 0x3aea, 0x3c5a, 0x3d8a, 0x3e2a, 0x3e6a, 0x7e4b, 0x7e7b, 0x7e0b, 0x7e9b, 0x7f7b, 0x1909,
    0x7f2b, 0x393a, 0x1be9, 0x1c09, 0x394a, 0x397a, 0x3ada, 0x3c3a, 0x3c1a, 0x3d2a, 0x7dab, 0x7d9b, 0x7dfb, 0x7ebb, 0x7f4b, 0x7fab, 0x1959,
    0x7f8b, 0x3bda, 0x39ca, 0x3aba, 0x3a8a, 0x3b3a, 0x3b9a, 0x3d0a, 0x3e3a, 0x3e5a, 0x7e2b, 0x7deb, 0x7edb, 0x7f1b, 0x7f9b, 0x7fcb, 0x1939,
    0xffdc, 0x3dca, 0x3b6a, 0x3c7a, 0x3cca, 0x3cba, 0x3d9a, 0x3daa, 0x7d3b, 0x7e1b, 0x7eeb, 0x7efb, 0x7f5b, 0x7f6b, 0xffcc, 0xfffc, 0x19d9,
    0x1c29, 0x0b58, 0x0a18, 0x0968, 0x0978, 0x0958, 0x0998, 0x0a08, 0x0a28, 0x0ac8, 0x0a98, 0x0b18, 0x0b38, 0x0bb8, 0x0c08, 0x18f9, 0x0045,};
typedef struct vbits { uint8_t *p; int n; } vbits;   // (bits, the first the highest)
static void vbits_put(vbits *b, uint32_t v, int n) { for (int i = n - 1; i >= 0; i--, b->n++) if (v >> i & 1) b->p[b->n >> 3] |= (uint8_t)(0x80 >> (b->n & 7)); }

static void aac_mdct(const float *in, float *out) {   // 2048 samples (16-bit sized) -> 1024 lines
    static float re[AAC_N], im[AAC_N];
    static float win[AAC_N], twr[AAC_N], twi[AAC_N], pr[AAC_HALF], pi_[AAC_HALF], fr[AAC_HALF], fi[AAC_HALF];
    static uint16_t rev[AAC_N];
    static bool made;
    if (!made) {
        const double pi = 3.14159265358979323846, n0 = (AAC_N / 2 + 1) / 2.0;
        for (int i = 0; i < AAC_N; i++) {
            win[i] = (float)sin(pi * (i + 0.5) / AAC_N);
            twr[i] = (float)cos(-pi * i / AAC_N); twi[i] = (float)sin(-pi * i / AAC_N);
            int r = 0;
            for (int b = 0; b < 11; b++) if (i >> b & 1) r |= 1024 >> b;
            rev[i] = (uint16_t)r;
        }
        for (int k = 0; k < AAC_HALF; k++) {
            double a = -2 * pi * n0 * (k + 0.5) / AAC_N, f = -2 * pi * k / AAC_N;
            pr[k] = (float)cos(a); pi_[k] = (float)sin(a); fr[k] = (float)cos(f); fi[k] = (float)sin(f);
        }
        made = true;
    }
    for (int i = 0; i < AAC_N; i++) { float z = in[i] * win[i]; int r = rev[i]; re[r] = z * twr[i]; im[r] = z * twi[i]; }
    for (int len = 2; len <= AAC_N; len *= 2) {   // (a plain FFT)
        int half = len / 2, step = AAC_N / len;
        for (int i = 0; i < AAC_N; i += len)
            for (int j = 0; j < half; j++) {
                float cr = fr[j * step], ci = fi[j * step], ar = re[i + j + half], ai = im[i + j + half];
                float tr = ar * cr - ai * ci, ti = ar * ci + ai * cr;
                re[i + j + half] = re[i + j] - tr; im[i + j + half] = im[i + j] - ti;
                re[i + j] += tr; im[i + j] += ti;
            }
    }
    for (int k = 0; k < AAC_HALF; k++) out[k] = 2 * (re[k] * pr[k] - im[k] * pi_[k]);
}
static int aac_escape_bits(int a) { int n = 4; while (a >> (n + 1)) n++; return a < 16 ? 0 : 2 * n - 3; }
static int aac_quant(const float *root, int gain, int16_t *q, bool used[AAC_BANDS]) {   // the lines over that step (root: |x|^3/4, signed) -> bits; -1: a value too large
    float k = powf(2, -(float)(gain - 100) * 3 / 16);
    int bits = 0;
    for (int b = 0; b < AAC_BANDS; b++) {
        used[b] = false;
        for (int i = aac_band[b]; i < aac_band[b + 1]; i++) {
            float r = root[i] * k;
            int a = (int)(fabsf(r) + 0.4054f);
            if (a > 8191) return -1;
            q[i] = (int16_t)(r < 0 ? -a : a);
            used[b] |= a != 0;
        }
        if (!used[b]) continue;
        bits += 1;
        for (int i = aac_band[b]; i < aac_band[b + 1]; i += 2) {
            int x = abs(q[i]), y = abs(q[i + 1]);
            bits += (aac_book11[SDL_min(x, 16) * 17 + SDL_min(y, 16)] & 15) + (x != 0) + (y != 0) + aac_escape_bits(x) + aac_escape_bits(y);
        }
    }
    return bits;
}
static void aac_channel(const float *in, vbits *o) {   // one channel's stream (its own window, sections, lines)
    float line[AAC_HALF], root[AAC_LINES];
    int16_t q[AAC_LINES];
    bool used[AAC_BANDS];
    aac_mdct(in, line);
    for (int i = 0; i < AAC_LINES; i++) { float a = sqrtf(fabsf(line[i])); root[i] = (line[i] < 0 ? -1 : 1) * a * sqrtf(a); }
    int lo = 116, hi = 250;               // (lo: its noise under a 16-bit sample's own)
    while (lo < hi) { int mid = (lo + hi) / 2, n = aac_quant(root, mid, q, used); if (n < 0 || n > AAC_BITS) lo = mid + 1; else hi = mid; }
    aac_quant(root, lo, q, used);
    vbits_put(o, (uint32_t)lo, 8);        // (global_gain; then ics_info: a long window, a sine, how many bands, no prediction)
    vbits_put(o, 0, 4); vbits_put(o, AAC_BANDS, 6); vbits_put(o, 0, 1);
    for (int b = 0; b < AAC_BANDS; ) {    // the sections: bands in a row with something in them, or nothing
        int e = b;
        while (e < AAC_BANDS && used[e] == used[b]) e++;
        vbits_put(o, used[b] ? 11 : 0, 4);
        int n = e - b;
        while (n >= 31) { vbits_put(o, 31, 5); n -= 31; }
        vbits_put(o, (uint32_t)n, 5);
        b = e;
    }
    for (int b = 0; b < AAC_BANDS; b++) if (used[b]) vbits_put(o, 0, 1);   // (each band's step: the same as the one before)
    vbits_put(o, 0, 3);                   // (no pulses, no noise shaping, no gain control)
    for (int b = 0; b < AAC_BANDS; b++)
        for (int i = aac_band[b]; used[b] && i < aac_band[b + 1]; i += 2) {
            int v[2] = { q[i], q[i + 1] };
            uint16_t c = aac_book11[SDL_min(abs(v[0]), 16) * 17 + SDL_min(abs(v[1]), 16)];
            vbits_put(o, c >> 4, c & 15);
            for (int k = 0; k < 2; k++) if (v[k]) vbits_put(o, v[k] < 0, 1);
            for (int k = 0; k < 2; k++) {
                int a = abs(v[k]), n = 4;
                if (a < 16) continue;
                while (a >> (n + 1)) n++;
                for (int j = 4; j < n; j++) vbits_put(o, 1, 1);
                vbits_put(o, 0, 1);
                vbits_put(o, (uint32_t)(a - (1 << n)), n);
            }
        }
}
static void aac_frame(mp4 *v) {         // the 2048 pairs held -> a sample; the last 1024 kept for the next
    uint8_t buf[2048];
    memset(buf, 0, sizeof buf);
    vbits o = { buf, 0 };
    vbits_put(&o, 1, 3); vbits_put(&o, 0, 4); vbits_put(&o, 0, 1);   // (a pair of channels, each with its own window)
    aac_channel(v->pend[0], &o);
    aac_channel(v->pend[1], &o);
    vbits_put(&o, 7, 3);
    vsample_put(v, &v->snd, buf, (o.n + 7) / 8, true);
    for (int c = 0; c < 2; c++) memmove(v->pend[c], v->pend[c] + AAC_HALF, sizeof(float) * AAC_HALF);
    v->npend = AAC_HALF;
}
void mp4_sound(mp4 *v, const float *st, int n) {
    for (int i = 0; v && i < n; i++) {
        for (int c = 0; c < 2; c++) { float s = st[i * 2 + c]; v->pend[c][v->npend] = (s < -1 ? -1 : s > 1 ? 1 : s) * 32767; }
        v->pairs++;
        if (++v->npend == AAC_N) aac_frame(v);
    }
}

// ---- the pictures ------------------------------------------------------------------------------------------------

mp4 *mp4_open(const char *path, int w, int h, int fps, int rate, char *err, int errcap) {
    w &= ~1; h &= ~1;
    if (w < 16 || h < 16 || w > 4096 || h > 4096 || fps < 1 || fps > 240 || (rate != 48000 && rate != 44100)) { SDL_snprintf(err, (size_t)errcap, "a video of %dx%d at %d a second can't be made", w, h, fps); return NULL; }
    mp4 *v = (mp4 *)calloc(1, sizeof *v);
    SDL_strlcpy(v->path, path, sizeof v->path);
    v->w = w; v->h = h; v->fps = fps; v->rate = rate;
    H264E_create_param_t cp;
    memset(&cp, 0, sizeof cp);
    cp.width = w; cp.height = h; cp.gop = fps * 2; cp.const_input_flag = 1;
    int np = 0, ns = 0;
    int e = H264E_sizeof(&cp, &np, &ns);
    if (!e) {
        v->enc_mem = calloc(1, (size_t)np + 64); v->scratch_mem = calloc(1, (size_t)ns + 64);
        v->enc = (H264E_persist_t *)(((uintptr_t)v->enc_mem + 63) & ~(uintptr_t)63);
        v->scratch = (H264E_scratch_t *)(((uintptr_t)v->scratch_mem + 63) & ~(uintptr_t)63);
        e = H264E_init(v->enc, &cp);
    }
    v->stride = (w + 31) & ~31;
    v->yuv_mem = (uint8_t *)calloc(1, (size_t)v->stride * (size_t)(h + 15) * 3 / 2 + 64);
    v->yuv = (uint8_t *)(((uintptr_t)v->yuv_mem + 31) & ~(uintptr_t)31);
    v->io = e ? NULL : SDL_IOFromFile(path, "wb");
    static const uint8_t head[] = { 0, 0, 0, 32, 'f', 't', 'y', 'p', 'i', 's', 'o', 'm', 0, 0, 2, 0, 'i', 's', 'o', 'm', 'i', 's', 'o', '2', 'a', 'v', 'c', '1', 'm', 'p', '4', '1',
                                    0, 0, 0, 1, 'm', 'd', 'a', 't', 0, 0, 0, 0, 0, 0, 0, 0 };   // (mdat's size: 64 bits, written at the end)
    if (!v->io || SDL_WriteIO(v->io, head, sizeof head) != sizeof head) {
        if (e) SDL_snprintf(err, (size_t)errcap, "a video of %dx%d can't be made (%d)", w, h, e);
        else SDL_snprintf(err, (size_t)errcap, "%s: %s", path, SDL_GetError());
        v->bad = true;
        mp4_close(v);
        return NULL;
    }
    v->mdat = 32; v->at = sizeof head;
    v->npend = AAC_HALF;
    return v;
}
bool mp4_picture(mp4 *v, const uint8_t *px) {
    if (!v || v->bad) return false;
    int w = v->w, h = v->h, sw = v->stride;
    uint8_t *Y = v->yuv, *U_ = Y + sw * h, *V_ = U_ + sw / 2 * (h / 2);
    for (int y = 0; y < h; y += 2)        // (BT.709, 16..235; a colour every 2 x 2, their average)
        for (int x = 0; x < w; x += 2) {
            int r = 0, g = 0, b = 0;
            for (int k = 0; k < 4; k++) {
                int xx = x + (k & 1), yy = y + (k >> 1);
                const uint8_t *p = px + ((size_t)yy * (size_t)w + (size_t)xx) * 4;
                Y[yy * sw + xx] = (uint8_t)((11966 * p[0] + 40254 * p[1] + 4064 * p[2] + (16 << 16) + 32768) >> 16);
                r += p[0]; g += p[1]; b += p[2];
            }
            int at = (y / 2) * (sw / 2) + x / 2;
            U_[at] = (uint8_t)((-6596 * r - 22189 * g + 28784 * b + (512 << 16) + 131072) >> 18);
            V_[at] = (uint8_t)((28784 * r - 26145 * g - 2639 * b + (512 << 16) + 131072) >> 18);
        }
    H264E_run_param_t rp;
    memset(&rp, 0, sizeof rp);
    rp.encode_speed = H264E_SPEED_BALANCED;
    rp.qp_min = 14; rp.qp_max = 34;       // (sharp edges, flat colours: a game's pictures cost little, so quality first)
    rp.desired_frame_bytes = (int)((double)w * h * 0.13 / 8);   // (1280 x 720 at 60: about 7 Mbps when it moves a lot)
    H264E_io_yuv_t in = { { Y, U_, V_ }, { sw, sw / 2, sw / 2 } };
    uint8_t *data = NULL;
    int n = 0;
    if (H264E_encode(v->enc, v->scratch, &rp, &in, &data, &n)) { v->bad = true; return false; }
    if (v->nalcap < n + 64) { v->nalcap = n * 2 + 64; v->nal = (uint8_t *)realloc(v->nal, (size_t)v->nalcap); }
    int o = 0;
    bool key = false;
    for (int i = 0; i + 3 < n; ) {        // (start codes -> lengths; the parameter sets aside, for the file's header)
        int s = i;
        while (s + 3 < n && !(data[s] == 0 && data[s + 1] == 0 && data[s + 2] == 1)) s++;
        if (s + 3 >= n) break;
        s += 3;
        int e = s;
        while (e + 2 < n && !(data[e] == 0 && data[e + 1] == 0 && data[e + 2] <= 1)) e++;
        if (e + 2 >= n) e = n;
        int type = data[s] & 31, l = e - s;
        if (type == 7 && l <= (int)sizeof v->sps) { memcpy(v->sps, data + s, (size_t)l); v->nsps = l; }
        else if (type == 8 && l <= (int)sizeof v->pps) { memcpy(v->pps, data + s, (size_t)l); v->npps = l; }
        else if (type == 1 || type == 5) {
            key |= type == 5;
            if (v->nalcap < o + l + 64) { v->nalcap = (o + l) * 2 + 64; v->nal = (uint8_t *)realloc(v->nal, (size_t)v->nalcap); }
            mp4_put32(v->nal + o, (uint32_t)l); memcpy(v->nal + o + 4, data + s, (size_t)l); o += 4 + l;
        }
        i = e;
    }
    if (!vsample_put(v, &v->pic, v->nal, o, key)) return false;
    v->frames++;
    return true;
}
void mp4_hold(mp4 *v, int n) {
    if (!v || n < 1 || !v->pic.n) return;
    v->pic.s[v->pic.n - 1].n += n;
    v->frames += n;
}
double mp4_seconds(const mp4 *v) { return v ? (double)v->frames / v->fps : 0; }
int64_t mp4_bytes(const mp4 *v) { return v ? v->at : 0; }

// ---- the file's end: its tables (moov) ------------------------------------------------------------------------------

typedef struct vbuf { uint8_t *p; size_t n, cap; } vbuf;
static void vb(vbuf *b, const void *d, size_t n) {
    if (b->n + n > b->cap) { b->cap = (b->n + n) * 2 + 256; b->p = (uint8_t *)realloc(b->p, b->cap); }
    if (d) memcpy(b->p + b->n, d, n); else memset(b->p + b->n, 0, n);
    b->n += n;
}
static void vb8(vbuf *b, unsigned x) { uint8_t c = (uint8_t)x; vb(b, &c, 1); }
static void vb16(vbuf *b, unsigned x) { vb8(b, x >> 8); vb8(b, x); }
static void vb32(vbuf *b, uint32_t x) { uint8_t c[4]; mp4_put32(c, x); vb(b, c, 4); }
static void vb64(vbuf *b, uint64_t x) { vb32(b, (uint32_t)(x >> 32)); vb32(b, (uint32_t)x); }
static size_t vbox(vbuf *b, const char *name) { size_t at = b->n; vb32(b, 0); vb(b, name, 4); return at; }
static size_t vfull(vbuf *b, const char *name, uint32_t flags) { size_t at = vbox(b, name); vb32(b, flags); return at; }
static void vend(vbuf *b, size_t at) { mp4_put32(b->p + at, (uint32_t)(b->n - at)); }
static void vmatrix(vbuf *b) { static const uint32_t m[9] = { 0x10000, 0, 0, 0, 0x10000, 0, 0, 0, 0x40000000 }; for (int i = 0; i < 9; i++) vb32(b, m[i]); }

static void vtrack_box(vbuf *b, mp4 *v, bool pic, uint32_t movie_dur) {
    vtrack *t = pic ? &v->pic : &v->snd;
    uint32_t scale = pic ? (uint32_t)v->fps * 1000 : (uint32_t)v->rate, each = pic ? 1000 : AAC_HALF;
    size_t trak = vbox(b, "trak"), x = vfull(b, "tkhd", 3);
    vb32(b, 0); vb32(b, 0); vb32(b, pic ? 1 : 2); vb32(b, 0); vb32(b, movie_dur); vb(b, NULL, 8);
    vb16(b, 0); vb16(b, 0); vb16(b, pic ? 0 : 0x100); vb16(b, 0); vmatrix(b);
    vb32(b, pic ? (uint32_t)v->w << 16 : 0); vb32(b, pic ? (uint32_t)v->h << 16 : 0);
    vend(b, x);
    if (!pic) {                           // (the sound starts at its first sample: the 1024 of the encoder's lead skipped)
        size_t ed = vbox(b, "edts"), el = vfull(b, "elst", 0);
        vb32(b, 1); vb32(b, movie_dur); vb32(b, AAC_HALF); vb32(b, 0x10000);
        vend(b, el); vend(b, ed);
    }
    size_t mdia = vbox(b, "mdia");
    x = vfull(b, "mdhd", 0); vb32(b, 0); vb32(b, 0); vb32(b, scale); vb32(b, (uint32_t)(pic ? v->frames : t->n) * each); vb16(b, 0x55c4); vb16(b, 0); vend(b, x);
    x = vfull(b, "hdlr", 0); vb32(b, 0); vb(b, pic ? "vide" : "soun", 4); vb(b, NULL, 12); vb(b, pic ? "pictures" : "sound", pic ? 9 : 6); vend(b, x);
    size_t minf = vbox(b, "minf");
    if (pic) { x = vfull(b, "vmhd", 1); vb(b, NULL, 8); vend(b, x); } else { x = vfull(b, "smhd", 0); vb32(b, 0); vend(b, x); }
    size_t dinf = vbox(b, "dinf"), dref = vfull(b, "dref", 0);
    vb32(b, 1); x = vfull(b, "url ", 1); vend(b, x); vend(b, dref); vend(b, dinf);
    size_t stbl = vbox(b, "stbl"), stsd = vfull(b, "stsd", 0);
    vb32(b, 1);
    if (pic) {
        size_t avc = vbox(b, "avc1");
        vb(b, NULL, 6); vb16(b, 1); vb(b, NULL, 16); vb16(b, (unsigned)v->w); vb16(b, (unsigned)v->h); vb32(b, 0x480000); vb32(b, 0x480000); vb32(b, 0); vb16(b, 1); vb(b, NULL, 32); vb16(b, 24); vb16(b, 0xffff);
        x = vbox(b, "avcC");
        vb8(b, 1); vb8(b, v->sps[1]); vb8(b, v->sps[2]); vb8(b, v->sps[3]); vb8(b, 0xff); vb8(b, 0xe1); vb16(b, (unsigned)v->nsps); vb(b, v->sps, (size_t)v->nsps);
        vb8(b, 1); vb16(b, (unsigned)v->npps); vb(b, v->pps, (size_t)v->npps);
        vend(b, x);
        x = vbox(b, "colr"); vb(b, "nclx", 4); vb16(b, 1); vb16(b, 1); vb16(b, 1); vb8(b, 0); vend(b, x);
        vend(b, avc);
    } else {
        size_t mp4a = vbox(b, "mp4a");
        vb(b, NULL, 6); vb16(b, 1); vb(b, NULL, 8); vb16(b, 2); vb16(b, 16); vb32(b, 0); vb32(b, (uint32_t)v->rate << 16);
        x = vfull(b, "esds", 0);
        unsigned asc = 2u << 11 | (v->rate == 48000 ? 3u : 4u) << 7 | 2u << 3;
        vb8(b, 3); vb8(b, 25); vb16(b, 0); vb8(b, 0);
        vb8(b, 4); vb8(b, 17); vb8(b, 0x40); vb8(b, 0x15); vb(b, NULL, 3); vb32(b, 200000); vb32(b, 200000);
        vb8(b, 5); vb8(b, 2); vb16(b, asc);
        vb8(b, 6); vb8(b, 1); vb8(b, 2);
        vend(b, x); vend(b, mp4a);
    }
    vend(b, stsd);
    x = vfull(b, "stts", 0);              // (how long each lasts: runs of the same)
    size_t runs = b->n; uint32_t nr = 0;
    vb32(b, 0);
    for (int i = 0, j; i < t->n; i = j, nr++) {
        for (j = i + 1; j < t->n && t->s[j].n == t->s[i].n; ) j++;
        vb32(b, (uint32_t)(j - i)); vb32(b, (uint32_t)t->s[i].n * each);
    }
    mp4_put32(b->p + runs, nr);
    vend(b, x);
    if (pic) {
        x = vfull(b, "stss", 0);
        size_t cnt = b->n; uint32_t k = 0;
        vb32(b, 0);
        for (int i = 0; i < t->n; i++) if (t->s[i].key) { vb32(b, (uint32_t)i + 1); k++; }
        mp4_put32(b->p + cnt, k);
        vend(b, x);
    }
    x = vfull(b, "stsc", 0); vb32(b, 1); vb32(b, 1); vb32(b, 1); vb32(b, 1); vend(b, x);   // (a sample a chunk)
    x = vfull(b, "stsz", 0); vb32(b, 0); vb32(b, (uint32_t)t->n); for (int i = 0; i < t->n; i++) vb32(b, (uint32_t)t->s[i].size); vend(b, x);
    x = vfull(b, "co64", 0); vb32(b, (uint32_t)t->n); for (int i = 0; i < t->n; i++) vb64(b, (uint64_t)t->s[i].at); vend(b, x);
    vend(b, stbl); vend(b, minf); vend(b, mdia); vend(b, trak);
}
bool mp4_close(mp4 *v) {
    if (!v) return false;
    bool ok = v->io && !v->bad && v->pic.n > 0;
    if (ok) {
        static const float none[2 * 256];
        for (int64_t want = v->pairs + AAC_N; v->pairs < want; ) mp4_sound(v, none, (int)SDL_min(want - v->pairs, 256));   // (the sound's tail out)
        vbuf b = { 0 };
        uint32_t dur = (uint32_t)(v->frames * 1000 / v->fps);
        size_t moov = vbox(&b, "moov"), x = vfull(&b, "mvhd", 0);
        vb32(&b, 0); vb32(&b, 0); vb32(&b, 1000); vb32(&b, dur); vb32(&b, 0x10000); vb16(&b, 0x100); vb(&b, NULL, 10); vmatrix(&b); vb(&b, NULL, 24); vb32(&b, 3);
        vend(&b, x);
        vtrack_box(&b, v, true, dur);
        vtrack_box(&b, v, false, dur);
        vend(&b, moov);
        uint8_t size[8];
        mp4_put32(size, (uint32_t)((uint64_t)(v->at - v->mdat) >> 32)); mp4_put32(size + 4, (uint32_t)(v->at - v->mdat));
        ok = !v->bad && SDL_WriteIO(v->io, b.p, b.n) == b.n && SDL_SeekIO(v->io, v->mdat + 8, SDL_IO_SEEK_SET) >= 0 && SDL_WriteIO(v->io, size, 8) == 8;
        free(b.p);
    }
    if (v->io && !SDL_CloseIO(v->io)) ok = false;
    if (v->io && !ok) SDL_RemovePath(v->path);   // (half a file: not left)
    free(v->pic.s); free(v->snd.s); free(v->enc_mem); free(v->scratch_mem); free(v->yuv_mem); free(v->nal);
    free(v);
    return ok;
}
