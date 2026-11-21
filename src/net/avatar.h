// avatars: 48x48 pixels, as in a Spectrum screen: 288 bytes of bitmap + 36 attributes, two colors per block of 8x8. so 324 bytes.
// attributes have no flash: 7 bits each. everything fits in a single IRC message then. see: avatar_encode()

enum { AVATAR_W = 48, AVATAR_H = 48, AVATAR_BITMAP = AVATAR_W * AVATAR_H / 8, AVATAR_BYTES = AVATAR_BITMAP + AVATAR_W * AVATAR_H / 64, AVATAR_TEXT = 394 };
enum { AVATAR_NATURAL, AVATAR_VIVID, AVATAR_GREY, AVATAR_BW, AVATAR_INK, AVATAR_NEGATIVE, AVATAR_COLORS };
enum { AVATAR_NODITHER, AVATAR_DOTS, AVATAR_LINES, AVATAR_DIFFUSED, AVATAR_DITHERS };

typedef struct { int color, hue, light, contrast, dither, mirror; } avatar_filter; // hue: 0..11, turns of 30 degrees. light, contrast: 0..100, 50 is neutral
typedef uint8_t avatar_photo[AVATAR_H][AVATAR_W][3]; // rgb. it is kept, so filters can be changed later

static void avatar_color(int c, int rgb[3]) { int v = c & 8 ? 255 : 205; rgb[0] = c & 2 ? v : 0, rgb[1] = c & 4 ? v : 0, rgb[2] = c & 1 ? v : 0; } // bright << 3 | GRB
static int avatar_pixel(const uint8_t *a, int x, int y) { // color
    int attr = a[AVATAR_BITMAP + x / 8 + y / 8 * (AVATAR_W / 8)];
    return (a[x / 8 + y * (AVATAR_W / 8)] >> (7 - (x & 7)) & 1 ? attr & 7 : attr >> 3 & 7) | (attr >> 3 & 8);
}

// takes biggest centered square of any picture. rgba is 0xAABBGGRR, as everywhere
static void avatar_crop(avatar_photo img, const rgba *pix, int w, int h) {
    int side = w < h ? w : h, x0 = (w - side) / 2, y0 = (h - side) / 2;
    memset(img, 0, sizeof(avatar_photo)); if( side < 1 ) return;
    for( int y = 0; y < AVATAR_H; ++y ) for( int x = 0; x < AVATAR_W; ++x ) { // box filter
        int ax = x0 + x * side / AVATAR_W, bx = x0 + (x+1) * side / AVATAR_W, ay = y0 + y * side / AVATAR_H, by = y0 + (y+1) * side / AVATAR_H, n = 0;
        float s[3] = {0}; if( bx <= ax ) bx = ax + 1; if( by <= ay ) by = ay + 1;
        for( int j = ay; j < by && j < h; ++j ) for( int i = ax; i < bx && i < w; ++i, ++n ) { rgba p = pix[i + j * w]; s[0] += p & 255, s[1] += p >> 8 & 255, s[2] += p >> 16 & 255; }
        for( int k = 0; k < 3; ++k ) img[y][x][k] = s[k] / (n + !n);
    }
}
static float avatar_dot(const float *a, const float *b) { return a[0]*b[0]*0.299f + a[1]*b[1]*0.587f + a[2]*b[2]*0.114f; } // eyes prefer green

static void avatar_make(uint8_t out[AVATAR_BYTES], const avatar_photo img, const avatar_filter *f) {
    // auto levels: webcams are dull. ignore 2% of outliers
    int hist[256] = {0}, lo = 0, hi = 255, total = AVATAR_W * AVATAR_H;
    for( int y = 0; y < AVATAR_H; ++y ) for( int x = 0; x < AVATAR_W; ++x ) hist[(int)(img[y][x][0] * 0.299f + img[y][x][1] * 0.587f + img[y][x][2] * 0.114f)]++;
    for( int n = 0; lo < 255 && (n += hist[lo]) < total / 50; ) ++lo;
    for( int n = 0; hi > 0 && (n += hist[hi]) < total / 50; ) --hi;
    if( hi - lo < 16 ) lo = 0, hi = 255; // flat picture

    // filters
    static float c[AVATAR_H][AVATAR_W][3];
    int mono = f->color == AVATAR_GREY || f->color == AVATAR_BW || f->color == AVATAR_INK;
    float light = (f->light - 50) * 2.f, contrast = powf(3, (f->contrast - 50) / 50.f), vivid = mono ? 0 : f->color == AVATAR_VIVID ? 2.6f : 1.4f;
    float an = f->hue * 3.14159265f / 6, cs = cosf(an), sn = sinf(an) / 1.7320508f, k0 = cs + (1 - cs) / 3, k1 = (1 - cs) / 3 - sn, k2 = (1 - cs) / 3 + sn; // turn around the grey axis
    for( int y = 0; y < AVATAR_H; ++y ) for( int x = 0; x < AVATAR_W; ++x ) {
        const uint8_t *px = img[y][f->mirror ? AVATAR_W - 1 - x : x]; float v[3], t[3];
        for( int k = 0; k < 3; ++k ) v[k] = ((px[k] - lo) * 255.f / (hi - lo) - 128) * contrast + 128 + light;
        for( int k = 0; k < 3; ++k ) t[k] = v[k] * k0 + v[(k+1)%3] * k1 + v[(k+2)%3] * k2;
        if( mono ) memcpy(t, v, sizeof(t));
        float gray = t[0] * 0.299f + t[1] * 0.587f + t[2] * 0.114f;
        for( int k = 0; k < 3; ++k ) { float q = gray + (t[k] - gray) * vivid; if( f->color == AVATAR_NEGATIVE ) q = 255 - q; c[y][x][k] = q < 0 ? 0 : q > 255 ? 255 : q; }
    }

    // two colors per block: the pair whose mixes are the closest ones to the picture. mixing very different colors is noisy, so it has a cost
    static const int bayer[4][4] = { {0,8,2,10},{12,4,14,6},{3,11,1,9},{15,7,13,5} }, inks[6] = { 2, 6, 4, 5, 1, 3 }; // by hue
    static float ink[AVATAR_H / 8][AVATAR_W / 8][3], paper[AVATAR_H / 8][AVATAR_W / 8][3];
    memset(out, 0, AVATAR_BYTES);
    for( int by = 0; by < AVATAR_H / 8; ++by ) for( int bx = 0; bx < AVATAR_W / 8; ++bx ) {
        float least = 1e30f; int attr = 0;
        for( int bright = 0; bright < 2; ++bright ) for( int a = 0; a < 8; ++a ) for( int b = a + 1; b < 8; ++b ) { // a: paper
            if( f->color == AVATAR_GREY && (a != 0 || b != 7) ) continue;
            if( f->color == AVATAR_BW   && (a != 0 || b != 7 || !bright) ) continue;
            if( f->color == AVATAR_INK  && (a != 0 || b != inks[f->hue / 2 % 6] || !bright) ) continue;
            int ia[3], ib[3]; avatar_color(a | bright << 3, ia), avatar_color(b | bright << 3, ib);
            float d[3] = { ib[0]-ia[0], ib[1]-ia[1], ib[2]-ia[2] }, len = avatar_dot(d, d), sum = 0;
            for( int i = 0; i < 64 && sum < least; ++i ) {
                const float *q = c[by * 8 + i / 8][bx * 8 + i % 8]; float e[3] = { q[0]-ia[0], q[1]-ia[1], q[2]-ia[2] };
                float t = avatar_dot(e, d) / len; t = t < 0 ? 0 : t > 1 ? 1 : t; if( !f->dither ) t = t >= 0.5f;
                for( int k = 0; k < 3; ++k ) e[k] -= d[k] * t;
                sum += avatar_dot(e, e) + len * t * (1 - t) * 0.12f;
            }
            if( sum < least ) { least = sum, attr = bright << 6 | a << 3 | b; for( int k = 0; k < 3; ++k ) paper[by][bx][k] = ia[k], ink[by][bx][k] = ib[k]; }
        }
        out[AVATAR_BITMAP + bx + by * (AVATAR_W / 8)] = attr;
    }

    // pixels
    for( int y = 0; y < AVATAR_H; ++y ) for( int x = 0; x < AVATAR_W; ++x ) {
        const float *a = paper[y / 8][x / 8], *b = ink[y / 8][x / 8]; float d[3], e[3];
        for( int k = 0; k < 3; ++k ) d[k] = b[k] - a[k], e[k] = c[y][x][k] - a[k];
        float t = avatar_dot(e, d) / avatar_dot(d, d), limit = f->dither == AVATAR_DOTS ? (bayer[y & 3][x & 3] + 0.5f) / 16 : f->dither == AVATAR_LINES ? ((y * 2 & 3) + (y >> 1 & 1) + 0.5f) / 4 : 0.5f;
        int on = t > limit;
        if( on ) out[x / 8 + y * (AVATAR_W / 8)] |= 128 >> (x & 7);
        if( f->dither == AVATAR_DIFFUSED ) for( int k = 0; k < 3; ++k ) { // floyd-steinberg. what blocks cannot show is not carried too far
            float r = c[y][x][k] - (on ? b[k] : a[k]); r = r < -128 ? -128 : r > 128 ? 128 : r;
            if( x + 1 < AVATAR_W ) c[y][x+1][k] += r * 7 / 16;
            if( y + 1 < AVATAR_H ) { if( x ) c[y+1][x-1][k] += r * 3 / 16; c[y+1][x][k] += r * 5 / 16; if( x + 1 < AVATAR_W ) c[y+1][x+1][k] += r / 16; }
        }
    }
}

// as text: 13 bits in every two letters, since 91 * 91 > 8192. 288 * 8 + 36 * 7 = 2556 bits, 394 letters. base64 would need two messages.
// letters are the printable ones but \\ " ` (first one has a meaning in CTCP)
static int avatar_bit(const uint8_t *a, int i) { return i < AVATAR_BITMAP * 8 ? a[i / 8] >> (7 - i % 8) & 1 : i < AVATAR_BITMAP * 8 + 36 * 7 ? a[AVATAR_BITMAP + (i - AVATAR_BITMAP * 8) / 7] >> (6 - (i - AVATAR_BITMAP * 8) % 7) & 1 : 0; }
static const char *avatar_letters(void) { static char b[92]; if( !b[0] ) for( int c = 33, n = 0; c < 127; ++c ) if( c != '\\' && c != '"' && c != '`' ) b[n++] = c; return b; }
static void avatar_encode(char out[AVATAR_TEXT + 1], const uint8_t in[AVATAR_BYTES]) {
    for( int i = 0; i < AVATAR_TEXT; i += 2 ) {
        int v = 0; for( int k = 0; k < 13; ++k ) v = v << 1 | avatar_bit(in, i / 2 * 13 + k);
        out[i] = avatar_letters()[v / 91], out[i+1] = avatar_letters()[v % 91];
    }
    out[AVATAR_TEXT] = 0;
}
static int avatar_decode(uint8_t out[AVATAR_BYTES], const char *in) { // 0 on error, and out is not changed
    uint8_t a[AVATAR_BYTES] = {0}; const char *letters = avatar_letters();
    if( strlen(in) != AVATAR_TEXT || strspn(in, letters) != AVATAR_TEXT ) return 0;
    for( int i = 0; i < AVATAR_TEXT; i += 2 ) {
        int v = (int)(strchr(letters, in[i]) - letters) * 91 + (int)(strchr(letters, in[i+1]) - letters); if( v > 8191 ) return 0;
        for( int k = 0; k < 13; ++k ) {
            int at = i / 2 * 13 + k - AVATAR_BITMAP * 8, bit = v >> (12 - k) & 1;
            if( at < 0 ) at += AVATAR_BITMAP * 8, a[at / 8] |= bit << (7 - at % 8); else if( at < 36 * 7 ) a[AVATAR_BITMAP + at / 7] |= bit << (6 - at % 7);
        }
    }
    memcpy(out, a, sizeof(a));
    return 1;
}
