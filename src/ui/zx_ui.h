// zx screens drawn by the host: palette editor, lenslok viewer.

int pick_palette_colors(Tigr *app, unsigned* pal16) {
    int changed = 0;

    int bottom = 0;
    int offx = 0, offy = bottom ? _240 - 16*2 : 2, offy_bak = offy;
    
    struct mouse m = mouse();
    int mx = m.x, my = m.y, lmb = m.lb, rmb = m.rb;
    if( bottom ) { int swap = rmb; rmb = lmb; lmb = swap; }

    static int selected1 = -1, selected2 = -1;

    // draw colors
    int _16 = _240 / countof(ZXPalettes); // ZX_ZOOM == 0 || ZX_ZOOM == 1 ? 16 : ZX_ZOOM == 1 ? 8 : 4; 
    int paloffx = _16 * 3;
    int inside = 0;
    int howmany = _240 / _16; if(howmany > countof(ZXPalettes)) howmany = countof(ZXPalettes);
    for( int h = 0; h < howmany; ++h ) {
        unsigned *pal16 = ZXPalettes[h];
        for( int c = 0; c < 16; ++c ) {
            if( c == 8 ) continue;
            int tbl[] = { 
                [0] = 0, [1] = 1, [2] = 3, [3] = 5, [4] = 7, [5] = 9, [6] = 11, [7] = 13, 
                [9] = 2, [10] = 4, [11] = 6, [12] = 8, [13] = 10, [14] = 12, [15] = 14, [8] = 15};
            int i = tbl[c];
            int offx = i*_16; offx += paloffx; // offx = _320/2-(16*_16)/2+offx;
            tigrFill(app, offx,offy+01,_16,_16, (TPixel){.rgba = pal16[(selected1 == c || selected2 == c  ) && ZXFlashFlag ? 15 : c  ]});
        }
        offy += _16;
    }

    // draw borders
    {
        int w = 15*_16;
        int offx = paloffx; ////int offx = _320/2-w/2+0*16;
        offy = ZX_PALETTE * _16 + _16 / 2 - 1;
        tigrLine(app, offx-1,offy+1,offx-1,offy+_16, (TPixel){.rgba = ui_colors[1]} );
        tigrLine(app, offx+w,offy+1,offx+w,offy+_16, (TPixel){.rgba = ui_colors[1]} );
        tigrLine(app, offx,offy+_16,offx+w,offy+_16, (TPixel){.rgba = ui_colors[1]} );
        tigrLine(app, offx,offy,offx+w,offy, (TPixel){.rgba = ui_colors[1]} );
    }

    // draw hovered color
    TPixel hovered = tigrGet(app,mx,my);
    if( mx >= paloffx && mx <= paloffx + _16*16 ) {
        // draw color rect
        tigrLine(app, mx-_16/2,my-_16/2,mx+_16/2,my-_16/2, (TPixel){.rgba = ui_colors[1]} );
        tigrLine(app, mx+_16/2,my-_16/2,mx+_16/2,my+_16/2, (TPixel){.rgba = ui_colors[1]} );
        tigrLine(app, mx+_16/2,my+_16/2,mx-_16/2,my+_16/2, (TPixel){.rgba = ui_colors[1]} );
        tigrLine(app, mx-_16/2,my+_16/2,mx-_16/2,my-_16/2, (TPixel){.rgba = ui_colors[1]} );

        if(lmb) {
            int tbl[] = { 
                [0] = 0, [1] = 1, [3] = 2, [5] = 3, [7] = 4, [9] = 5, [11] = 6, [13] = 7, 
                [2] = 9, [4] = 10, [6] = 11, [8] = 12, [10] = 13, [12] = 14, [14] = 15, [15] = 8 };

            int pal = (my-offy_bak)/_16;
            int col = (mx-paloffx)/_16; col = tbl[col];
            pal16[col] = ZXPalettes[pal][col];

            changed |= 1;
        }
    }

    if( bottom && tape_playing() ) offy -= 24;

    return changed;
}

int draw_palette(Tigr *app, unsigned* pal16, const char *name) {
    extern bool browser;

    int changed = 0;

    int bottom = 0;
    int offx = 0, offy = bottom ? _240 - 16*2 : 2;
    
    struct mouse m = mouse();
    int mx = m.x, my = m.y, lmb = m.lb, rmb = m.rb;
    if( browser ) lmb = rmb = 0;
    if( bottom ) { int swap = rmb; rmb = lmb; lmb = swap; }

    // draw borders
    {
        int w = 8*16;
        int offx = _320/2-w/2+0*16;
        tigrLine(app, offx-1,offy+1,offx-1,offy+32, (TPixel){.rgba = ui_colors[1]} );
        tigrLine(app, offx+w,offy+1,offx+w,offy+32, (TPixel){.rgba = ui_colors[1]} );
        tigrLine(app, offx,offy+32,offx+w,offy+32, (TPixel){.rgba = ui_colors[1]} );
        tigrLine(app, offx,offy,offx+w,offy, (TPixel){.rgba = ui_colors[1]} );
    }

    static int selected1 = -1, selected2 = -1;
//        printf("%d,%d\n", selected1, selected2);
    static int prev = 0; int lmb_down = lmb && prev <= 0; prev = lmb;

    // draw colors
    int inside = 0;
    for( int i = 0; i < 8; ++i ) {
        int offx = _320/2-(8*16)/2+i*16;

        tigrFill(app, offx,offy+01,16,16, (TPixel){.rgba = pal16[(selected1 == i   || selected2 == i  ) && ZXFlashFlag ? 15 : i  ]}),
        tigrFill(app, offx,offy+16,16,16, (TPixel){.rgba = pal16[(selected1 == i+8 || selected2 == i+8) && ZXFlashFlag ? 15 : i+8]});
        if( (my >= offy && my < offy+16*2) && (mx >= offx && mx < offx+16) ) {
            int index = i + 8 * (my >= offy+16);
            if( lmb_down ) {
                inside = 1;
                if( selected1 < 0 ) selected1 = index;
                else selected2 = index;
            }
            if(!browser) {
                if( rmb ) {
                    extern int cmdkey;
                    cmdkey = 'PAL0';
                }
                mouse_cursor(2); // hand
            }
        }
    }

    if( lmb_down && selected1 >= 0 ) {
        if( !inside ) {
            ZXBorderColor = selected1 & 7;
            selected1 = selected2 = -1;
        }
        else if( selected2 >= 0 ) {
            if( selected1 == selected2 ) {
                byte *entry = (byte*)(&pal16[selected1]);
                pick_color(entry);
                changed = 1;
            }
            else {
                unsigned copy = pal16[selected1];
                pal16[selected1] = pal16[selected2];
                pal16[selected2] = copy;
                changed = 1;
            }
            selected1 = selected2 = -1;
        }
    }

    TPixel hovered = tigrGet(app,mx,my);

    if( bottom && tape_playing() ) offy -= 24;

    if( name ) {
        int dims = ui_print(NULL, 0,0, NULL, name);
        int w = dims & 0xFFFF;
        ui_print(app, _320/2-w/2+offx/2,offy+8, ui_colors, name);
        offy += theFontH;
    }

    if( 1 ) {
        char hex[64];
        snprintf(hex, sizeof(hex), "#%02x%02x%02x", hovered.r, hovered.g, hovered.b);

        int dims = ui_print(NULL, 0,0, NULL, hex);
        int w = dims & 0xFFFF;
        ui_print(app, _320/2-w/2+offx/2,offy+8, ui_colors, hex);
        offy += theFontH;
    }

    ui_at(app, _320/2+offx/2-16*4-8,offy-theFontH+theFontH/2);
    if(ui_click(NULL,"<")) changed = 1, ZX_PALETTE = (ZX_PALETTE+(countof(ZXPalettes)-1)) % countof(ZXPalettes);
    ui_at(app, _320/2+offx/2+16*4,offy-theFontH+theFontH/2);
    if(ui_click(NULL,">")) changed = 1, ZX_PALETTE = (ZX_PALETTE+1) % countof(ZXPalettes);

    if( lmb ) {
        if( name ) printf("// %s\n", name);
        for(int j = 0; j < 16; ++j ) {
            TPixel p = (TPixel){.rgba = pal16[j]};
            printf("rgb(%4d,%4d,%4d),%s", p.r, p.g, p.b, !((j+1) % 8) ? "\n" : "" );
        }
    }

    if( key_pressed(TK_SHIFT) )
        changed |= pick_palette_colors(app, pal16); 

    return changed;
}


int draw_palettes(Tigr *app) {
    int changed = 0;
    return changed;
}


// [ref] https://www.youtube.com/watch?v=GN_vPGQ4BNM (how to)

void lenslok(Tigr *dest, Tigr *src, int offX, int offY) {
    // Based on LensKey - a Lenslok Emulator
    // (c) 2002-2008 Simon Owen <simon@simonowen.com>
    // https://simonowen.com/spectrum/lenskey/

    enum { COLUMNS = 16 }; // 16 vertical strips in the lens viewer

    // 16 strip values: 6 for each character, with a strip of padding around each character
    // The values indicate the position a strip is taken from, as a percentage of the selection width
    // Negative values are to the left of the selection, and positive to the right
    // Zero is a special case and will be drawn as background colour to leave a gap
    struct lenslok_t {
        const char *title;
        const double panDecode[COLUMNS];
    } game[] = {
        {"ACE (Air Combat Emulator)", { 0, -0.81, -0.31,  0.13, -0.62, -0.41,  0.22, 0,  0, -0.22,  0.39, 0.58, -0.12, 0.29, 0.70, 0 }},
        {"Art Studio",                { 0, -0.41, -0.30, -0.68, -0.52, -0.11, -0.20, 0,  0,  0.32,  0.60, 0.11,  0.22, 0.49, 0.71, 0 }},
        {"Elite",                     { 0, -0.41, -0.57, -0.77,  0.10, -0.28, -0.19, 0,  0,  0.43, -0.10, 0.22,  0.32, 0.77, 0.58, 0 }},
        {"Graphic Adventure Creator", { 0, -0.77, -0.28, -0.04, -0.19, -0.59, -0.39, 0,  0,  0.20,  0.51, 0.10,  0.10, 0.66, 0.28, 0 }},
        {"Jewels of Darkness",        { 0, -0.40, -0.57, -0.71,  0.14, -0.27, -0.21, 0,  0,  0.42, -0.12, 0.22,  0.27, 0.67, 0.53, 0 }},
        {"Mooncresta",                { 0, -0.79, -0.31, -0.07, -0.22, -0.61, -0.44, 0,  0,  0.18,  0.50, 0.07,  0.67, 0.39, 0.27, 0 }},
        {"Price of Magik",            { 0, -0.27, -0.39, -0.71, -0.06, -0.17, -0.48, 0,  0,  0.51,  0.64, 0.07,  0.40, 0.17, 0.79, 0 }},
        {"Tomahawk",                  { 0, -0.82, -0.31, -0.58, -0.20, -0.42,  0.10, 0,  0, -0.10,  0.32, 0.65,  0.20, 0.44, 0.80, 0 }},
        {"TT Racer",                  { 0, -0.20, -0.41, -0.69, -0.53,  0.06, -0.29, 0,  0, -0.09,  0.64, 0.20,  0.46, 0.33, 0.81, 0 }},
    };

    // Fixed rect dimensions: width is fixed, height can vary.
    static int _120 = 58; int _60 = _120/2, XSCALE = _120/COLUMNS;
#if DEV
    // calibration
    if( key_pressed(TK_RIGHT) )
        printf("%d\n", _120 = max((_120 + 1)%480, COLUMNS));
#endif

    // Positioning
    int orgX = mouse().x, orgY = mouse().y;
    int dstX = orgX, dstY = orgY, srcX = dstX + offX, srcY = dstY + offY;

    // Iterate all lenslok devices, arranged in 3x3 grid
    for( int i = 0; i < countof(game); ++i ) {
        const double *panDecode = game[i].panDecode;

        // Draw a marquee rect
        int ui_rect(window *ui_layer, int x, int y, int x2, int y2);
        ui_rect(dest, dstX-1, dstY-1, dstX-1 +_120+1, dstY-1 +_60+1);
        tigrFillRect(dest, dstX-1,dstY-1, 1+_120+1,1+_60+1, tigrRGB(0,0,0));

        // Decode the image by taking vertical COLUMNS at the appropriate positions
        for( int x = 0; x < COLUMNS; x++ ) {
            // If no spacing gap...
            if( panDecode[x] ) {
                // Work out the pixel offset
                int nOffset = _120 * panDecode[x];

                // Copy a slice to our memory bitmap
                tigrBlit(dest,src, dstX+x*XSCALE,dstY+0, srcX+nOffset,srcY, XSCALE,_60);
            }
        }

        // Arrange next item in 3x3 grid
        dstX += (i % 3)  < 2 ? _120 : _120 * -2;
        dstY += (i % 3) == 2 ? _60 : 0;
    }

    // Draw the source marquee rect
    orgX -= _120;
    int ui_rect(window *ui_layer, int x, int y, int x2, int y2);
    ui_rect(dest, orgX-1, orgY-1, orgX-1 +_120+1, orgY-1 +_60+1);
}
