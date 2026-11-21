// RF look: cheap CPU filters over the zx canvas. all of them work in place.

static inline rgba rgb_dim(rgba c, unsigned k) { // k: [0..256]
    return 0xFF000000 | (((c & 0xFF00FF) * k >> 8) & 0xFF00FF) | (((c & 0x00FF00) * k >> 8) & 0x00FF00);
}

void video_grain(window *win, int amount) { // [0..100]
    int GRAIN = amount * 0.63; // [0..63]
    if( GRAIN )
    for( int i = 0; i < win->w*win->h; ++i ) {
        unsigned l = rand() & GRAIN;
        win->pix[i].rgba |= RGB(l,l,l) & 0xFFFFFF;
    }
}

static void rf_misalign(window *win, int left, int top, int right, int bottom, int odds) {
    // horizontal sync glitches: 1 out of `odds` paper scanlines gets shifted 1px to the right
    for( int y = top; y < bottom; ++y ) {
        if( rand() >= RAND_MAX / odds ) continue;
        rgba *line = (rgba*)win->pix + y * win->w;
        memmove(line + left + 1, line + left, (right - left - 1) * sizeof(rgba));
        line[left] = line[left-1];
    }
}

static void rf_scanlines(window *win) {
    for( int y = 0; y < win->h; y += 2 )
    for( rgba *px = (rgba*)win->pix + y * win->w, *end = px + win->w; px < end; ++px ) *px = rgb_dim(*px, 251); // 98%
}

static void rf_aberrations(window *win, int left, int top, int right, int bottom) {
    // hue shift, jailbars and noise interferences.
    // @fixme: apply this effect to the upper and bottom border as well. restricted to paper area only for perf reasons.
    // note that very few games would write noticeable graphics in border area (eg, Sentinel48, DefendersOfTheEarth.dsk)
    static int j = 0;
    static byte jj = 0;

    // interesting tv effects (j): 13, 19, 23, 27, 29, 33, etc.
    // note: original RF effect (j==33) created a pattern that was way more
    // visible in 320x240 resolution with no CRT (bilinear smoothing) at all.
    // used to be 33 all the time, then 13 (since CRT), now 31 (since 384x304).
    enum { _33 = 31 };

    for( int y = top; y < bottom; ++y )
    for( int x = 0; x < (right-left)/8; ++x ) {
        rgba *texture = (rgba*)win->pix + left + x * 8 + y * win->w;
        texture += (++jj)&1; // @todo: move this to flag. it gives many interesting RF patterns

        // hue shift
        for( int i = 8-1; i >= 0; --i ) {
            unsigned r0,g0,b0; rgb_split(texture[i-0],r0,g0,b0);
            unsigned r1,g1,b1; rgb_split(texture[i-1],r1,g1,b1);
            unsigned r2,g2,b2; rgb_split(texture[i-2],r2,g2,b2);
            texture[i] = i&1 ? rgb(r0,g0,b2)                                                   // yellow left
                             : rgb((r0+r0+r0+r1)/4,(g0+g0+g0+g1)/4,(b1+b1+b1+b2)/4);           // blue left
        }

        // jailbars
        if( x%2 ) for( int i = 0; i < 8; ++i ) texture[i] = rgb_dim(texture[i], 253); // 99%

        // noise interferences
        for( int i = 0; i < 8; ++i ) if( (j = (j+1) % _33) < 2 ) texture[i] = rgb_dim(texture[i], 243); // 95%
    }
}

void video_rf(window *win, int enabled, int left, int top, int right, int bottom, int odds) { // left,top,right,bottom: paper area
    static window *blend = 0;

    // reset bitmap contents when re-enabling
    if( !enabled ) { if( blend ) tigrFree(blend), blend = 0; return; }
    if( !blend ) blend = tigrBitmap(win->w, win->h), tigrBlit(blend, win, 0,0, 0,0, win->w,win->h);

    rf_misalign(win, left, top, right, bottom, odds);

    // ghosting
    tigrBlitAlpha(blend, win, 0,0, 0,0, win->w,win->h, 0.5f); //0.15f);
    tigrBlit(win, blend, 0,0, 0,0, win->w,win->h);

    rf_scanlines(win);
    rf_aberrations(win, left, top, right, bottom);
}
