// media loading, host side: resolves shaders, palettes and zxdb entries ("#id"), then hands plain data to zx_load().

struct zxdb ZXDB; // database entry for current media, if any

void app_media_ejected(void) { // zx_host.media_ejected
    ZXDB = zxdb_free(ZXDB);
}

int load(const char *filename, int model) { // `model`: explicit model to use, or 0 to autodetect
    if( strendi(filename, ".fx") ) {
        if( load_shader(filename) ) {
            if( ZX_SHADER ) free(ZX_SHADER), ZX_SHADER = 0;
            ZX_SHADER = strdup(filename), ZX_SHADED = 1, app_apply_shader();
            return 1;
        }
    }
    if( strendi(filename, ".pal") ) {
        if( pal_load(filename) ) { // .pal
            palette_use(ZX_PALETTE = countof(ZXPalettes) - 1, 0);
            return 1;
        }
    }

    eject(0);

    int len = 0, hint = 0;
    char *ptr = 0;

    // from zxdb
    const char *id = filename;
    for( zxdb z = zxdb_search(id, 0); z.tok; zxdb_free(z), z.tok = 0) { // no multiple results
        hint = zxdb_model(ZXDB = zxdb_dup(z));

        if( id[0] == '#' ) {
            guess_entry = strchr(id, '!') ? atoi(strchr(id, '!') + 1) : 0; // see: media_sides()
            const char *zxdb_url2(const char *id);
            char *zxdb_download2(const char *id_, int *len);
            ptr = zxdb_download2(id, &len);
            if( ptr ) filename = zxdb_url2(id);
        }
    }

    // from disk
    if( !ptr ) ptr = readfile(filename, &len);
    if( !ptr && strstri(filename, ".zip/") ) ptr = unzip(filename, &len); // specific file within a .zip. see: media_flip()

    int ok = zx_load(filename, ptr, len, hint, model);
    guess_entry = 0;
    return ok;
}

int reload(int model, int forced) {
    if( ZX_MEDIA ) if( load(ZX_MEDIA,model * !!forced) ) return 1;
    return 0;
}
