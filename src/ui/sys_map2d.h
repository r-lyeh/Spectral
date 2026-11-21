// viewer for big pictures (maps, covers...): zoom and drag.
// - picture is halved many times when opened (mipmaps). then any zoom level reads 4x4 pixels at most per pixel drawn, and only
//   as many rows as needed. thus it takes the same time for a small screen and for a huge map.
// - it is only drawn again when view changes.

extern TPixel ui_00, ui_ff; // see: ui/sys_ui.h

double tigrClamp(double v, double lo, double hi) { return v < lo ? lo : v > hi ? hi : v; }

static struct map2d {
    Tigr *mips[16]; int num; const Tigr *of;
    Tigr *cache; float drawn[3];        // last view: center and zoom
    float x, y, zoom, want, ax, ay;     // zoom: 1 is the whole picture. it moves towards `want`, and the pixel at ax,ay (screen) stays where it is
    int dragging, lx, ly; uint64_t last;
    float mx, my, mzoom;                // keyboard
} map2d = { .mzoom = 1 };

static Tigr *map2d_half(const Tigr *a) {
    Tigr *b = tigrBitmap(a->w / 2 + (a->w < 2), a->h / 2 + (a->h < 2));
    for( int y = 0; y < b->h; ++y ) {
        const TPixel *p = a->pix + (y * 2) * a->w, *q = y * 2 + 1 < a->h ? p + a->w : p; TPixel *d = b->pix + y * b->w;
        for( int x = 0; x < b->w; ++x, ++d ) {
            int i = x * 2, j = i + 1 < a->w ? i + 1 : i;
            d->r = (p[i].r + p[j].r + q[i].r + q[j].r + 2) >> 2, d->g = (p[i].g + p[j].g + q[i].g + q[j].g + 2) >> 2, d->b = (p[i].b + p[j].b + q[i].b + q[j].b + 2) >> 2, d->a = 255;
        }
    }
    return b;
}

static void map2d_weights(float f, short w[4]) { // catmull-rom, 1.0 is 1024
    w[0] = 1024 * (((-0.5f * f + 1.0f) * f - 0.5f) * f);
    w[1] = 1024 * ((1.5f * f - 2.5f) * f * f + 1.0f);
    w[3] = 1024 * ((0.5f * f - 0.5f) * f * f);
    w[2] = 1024 - w[0] - w[1] - w[3];
}

static void map2d_draw(Tigr *dst, float cx, float cy, float scale) { // scale: picture pixels per screen pixel
    int level = 0; while( scale >= 2 && level < map2d.num - 1 ) ++level, scale /= 2, cx /= 2, cy /= 2;
    const Tigr *src = map2d.mips[level];
    int W = dst->w, H = dst->h;

    static struct col { int at[4]; short w[4]; } *cols; static int *rows; static int cap; // rows: 4 source rows, already scaled horizontally
    if( cap < W ) cap = W, cols = realloc(cols, W * sizeof(*cols)), rows = realloc(rows, W * 4 * 3 * sizeof(int));
    int have[4] = { -9,-9,-9,-9 }, x0 = W, x1 = 0;
    for( int x = 0; x < W; ++x ) {
        float u = cx + (x + 0.5f - W * 0.5f) * scale; if( u < 0 || u >= src->w ) continue;
        if( x < x0 ) x0 = x; x1 = x + 1;
        float f = floorf(u - 0.5f); int i = (int)f;
        for( int k = 0; k < 4; ++k ) { int at = i - 1 + k; cols[x].at[k] = at < 0 ? 0 : at >= src->w ? src->w - 1 : at; }
        map2d_weights(u - 0.5f - f, cols[x].w);
    }

    for( int y = 0; y < H; ++y ) {
        float v = cy + (y + 0.5f - H * 0.5f) * scale; if( v < 0 || v >= src->h ) continue;
        float f = floorf(v - 0.5f); int i = (int)f; short w[4]; map2d_weights(v - 0.5f - f, w);
        const int *r[4];
        for( int k = 0; k < 4; ++k ) {
            int at = i - 1 + k; at = at < 0 ? 0 : at >= src->h ? src->h - 1 : at;
            int *row = rows + (at & 3) * W * 3; r[k] = row;
            if( have[at & 3] == at ) continue;
            have[at & 3] = at;
            const TPixel *s = src->pix + at * src->w;
            for( int x = x0; x < x1; ++x ) {
                const struct col *c = &cols[x]; TPixel p0 = s[c->at[0]], p1 = s[c->at[1]], p2 = s[c->at[2]], p3 = s[c->at[3]];
                row[x*3+0] = p0.r * c->w[0] + p1.r * c->w[1] + p2.r * c->w[2] + p3.r * c->w[3];
                row[x*3+1] = p0.g * c->w[0] + p1.g * c->w[1] + p2.g * c->w[2] + p3.g * c->w[3];
                row[x*3+2] = p0.b * c->w[0] + p1.b * c->w[1] + p2.b * c->w[2] + p3.b * c->w[3];
            }
        }
        TPixel *d = dst->pix + y * W;
        for( int x = x0; x < x1; ++x ) {
            int c[3]; for( int n = 0, j = x * 3; n < 3; ++n, ++j ) {
                int t = (r[0][j] * w[0] + r[1][j] * w[1] + r[2][j] * w[2] + r[3][j] * w[3] + (1<<19)) >> 20;
                c[n] = t < 0 ? 0 : t > 255 ? 255 : t;
            }
            d[x].r = c[0], d[x].g = c[1], d[x].b = c[2], d[x].a = 255;
        }
    }
}

void tigrRenderInitMap(void) { map2d.of = 0; } // picture has changed

void tigrRenderMapMove(int dx, int dy, float zoom) { map2d.mx = dx, map2d.my = dy, map2d.mzoom = zoom; } // keyboard. to be called before tigrRenderMap()

void tigrRenderMap(Tigr *screen, Tigr *map, int mx, int my, int buttons, float wheel) {
    struct map2d *m = &map2d; int W = screen->w, H = screen->h;
    if( m->of != map ) {
        for( int i = 1; i < m->num; ++i ) tigrFree(m->mips[i]);
        m->mips[0] = map, m->num = 1, m->of = map;
        while( m->num < countof(m->mips) && (m->mips[m->num-1]->w > 64 || m->mips[m->num-1]->h > 64) ) m->mips[m->num] = map2d_half(m->mips[m->num-1]), ++m->num;
        m->x = map->w * 0.5f, m->y = map->h * 0.5f, m->zoom = m->want = 1, m->dragging = 0, m->drawn[2] = 0, m->last = time_ns();
    }
    float whole = (float)map->w / W > (float)map->h / H ? (float)map->w / W : (float)map->h / H, most = whole * 8 > 1 ? whole * 8 : 1; // 8x pixels at most
    uint64_t now = time_ns(); float dt = (now - m->last) / 1e9f; m->last = now; if( dt > 0.1f ) dt = 0.1f;

    // keyboard, and mouse
    m->x += m->mx * whole / m->zoom, m->y += m->my * whole / m->zoom;
    if( m->mzoom != 1 ) m->want *= m->mzoom, m->ax = W * 0.5f, m->ay = H * 0.5f;
    m->mx = m->my = 0, m->mzoom = 1;
    if( wheel ) m->want *= wheel > 0 ? 1.3f : 1 / 1.3f, m->ax = mx, m->ay = my;
    m->want = m->want < 1 ? 1 : m->want > most ? most : m->want;
    if( (buttons & 1) && m->dragging ) m->x -= (mx - m->lx) * whole / m->zoom, m->y -= (my - m->ly) * whole / m->zoom;
    m->dragging = buttons & 1, m->lx = mx, m->ly = my;

    // smooth zoom
    if( m->zoom != m->want ) {
        float old = whole / m->zoom;
        m->zoom += (m->want - m->zoom) * (1 - expf(-dt * 20));
        if( fabsf(m->zoom / m->want - 1) < 0.003f ) m->zoom = m->want;
        float scale = whole / m->zoom;
        m->x += (m->ax - W * 0.5f) * (old - scale), m->y += (m->ay - H * 0.5f) * (old - scale);
    }

    // do not leave the picture
    float scale = whole / m->zoom, hw = W * scale * 0.5f, hh = H * scale * 0.5f;
    m->x = hw * 2 >= map->w ? map->w * 0.5f : m->x < hw ? hw : m->x > map->w - hw ? map->w - hw : m->x;
    m->y = hh * 2 >= map->h ? map->h * 0.5f : m->y < hh ? hh : m->y > map->h - hh ? map->h - hh : m->y;

    if( !m->cache || m->cache->w != W || m->cache->h != H ) { if( m->cache ) tigrFree(m->cache); m->cache = tigrBitmap(W, H), m->drawn[2] = 0; }
    if( m->drawn[0] != m->x || m->drawn[1] != m->y || m->drawn[2] != m->zoom ) {
        m->drawn[0] = m->x, m->drawn[1] = m->y, m->drawn[2] = m->zoom;
        tigrClear(m->cache, ui_00);
        map2d_draw(m->cache, m->x, m->y, scale);
    }
    memcpy(screen->pix, m->cache->pix, W * H * sizeof(TPixel));

    // cross-hair
    tigrLine(screen, mx - 3, my, mx + 4, my, ui_ff);
    tigrLine(screen, mx, my - 3, mx, my + 4, ui_ff);
}
