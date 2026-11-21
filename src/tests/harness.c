// Spectral headless regression harness.
// - no window, no audio device, no input. deterministic (fixed seed, visual noise off).
// - runs N frames of a model (+ optional media), then prints a hash of the screen and VRAM,
//   and optionally writes a PNG.
//
// - includes core/ and zx/ only: this also proves that the emulator builds without app, ui, net, backend or SDL.
//
// build (linux):   cc src/tests/harness.c -I src -o harness -O2 -DNDEBUG=3 -D_GNU_SOURCE -w -lm -lpthread
// build (windows): cl src\tests\harness.c -I src /O2 /MT /DNDEBUG=3 /Feharness.exe
//
// usage: harness [--model 16|48|128|129|200|210|300] [--frames N] [--png out.png] [--keys "N:K,N:K"] [media]
//   --model 129 is Pentagon. --keys presses key K (A..Z, 0..9, ENTER, SPACE, SHIFT, SYMBOL) at frame N for 3 frames.
//   key NMI plugs a Multiface, and presses its red button.
// output: one line "frames=N model=M screen=XXXXXXXXXXXXXXXX vram=XXXXXXXXXXXXXXXX pc=XXXX" on stdout.
//
// suite mode: harness --suite src/tests/suite.txt [--update] [--pngdir DIR]
//   each case runs in a fresh process. exit code is the number of failed cases.
//   --update rewrites the expected hashes in the suite file. --pngdir saves a screenshot per case.
//   suite line format (media last, may contain spaces; paths relative to the suite file):
//     <model> <frames> <keys|-> <screen-hash|?> <vram-hash|?> <media|->

#ifndef DEV
#define DEV 0
#endif
#define ifdef_DEV(t,...) __VA_ARGS__
#define ifndef_DEV(t,...) t

#include "core/core.h"

static int harness_quiet(const char *fmt, ...) { return 0; } // zx is chatty on stdout. keep our output parseable
#define printf harness_quiet
#define puts   harness_quiet
#include "zx/emu.h"
#include "zx/zx.h"
#undef printf
#undef puts

static uint64_t harness_fnv64(const void *data, size_t len) {
    const unsigned char *p = (const unsigned char *)data;
    uint64_t h = 0xcbf29ce484222325ULL;
    while( len-- ) h = (h ^ *p++) * 0x100000001b3ULL;
    return h;
}

// map a key name ("A".."Z", "0".."9", "ENTER", "SPACE", "SHIFT", "SYMBOL") to the SpecKeys enum. -1 if unknown.
static int harness_key(const char *name) {
    if( name[0] && !name[1] ) {
        if( name[0] >= '0' && name[0] <= '9' ) return ZX_0 + (name[0] - '0');
        if( name[0] >= 'A' && name[0] <= 'Z' ) return ZX_A + (name[0] - 'A');
    }
    if( !strcmp(name, "ENTER") ) return ZX_ENTER;
    if( !strcmp(name, "SPACE") ) return ZX_SPACE;
    if( !strcmp(name, "SHIFT") ) return ZX_SHIFT;
    if( !strcmp(name, "SYMBOL") ) return ZX_SYMB;
    return -1;
}

// ---------------------------------------------------------------------------- suite mode

#ifdef _WIN32
#define harness_popen _popen
#define harness_pclose _pclose
#else
#define harness_popen popen
#define harness_pclose pclose
#endif

static int harness_suite(const char *self, const char *suitefile, int update, const char *pngdir) {
    FILE *fp = fopen(suitefile, "rb");
    if( !fp ) { fprintf(stderr, "cannot open %s\n", suitefile); return 1; }

    // base folder of the suite file, so media paths are relative to it
    char base[1024] = {0};
    snprintf(base, sizeof(base), "%s", suitefile);
    char *slash = strrchr(base, '/'); if( !slash ) slash = strrchr(base, '\\');
    if( slash ) slash[1] = '\0'; else base[0] = '\0';

    char *out = 0; size_t outlen = 0; // rewritten suite (update mode)
    int cases = 0, failed = 0;
    char line[2048];
    while( fgets(line, sizeof(line), fp) ) {
        char keep[2048]; snprintf(keep, sizeof(keep), "%s", line);
        int model = 0, frames = 0, n = 0;
        char keys[512] = {0}, hs[32] = {0}, hv[32] = {0};
        if( line[0] == '#' || sscanf(line, "%d %d %511s %31s %31s %n", &model, &frames, keys, hs, hv, &n) < 5 ) {
            // comment or blank: copy verbatim
            size_t l = strlen(keep); out = realloc(out, outlen + l + 1); memcpy(out + outlen, keep, l + 1); outlen += l;
            continue;
        }
        char *media = line + n;
        while( *media && strchr("\r\n", media[strlen(media)-1]) ) media[strlen(media)-1] = '\0';
        if( !*media ) snprintf(media, 2, "-");

        char cmd[4096], png[1024] = {0};
        if( pngdir ) {
            char name[256]; snprintf(name, sizeof(name), "%03d-%d-%s", cases, model, strcmp(media,"-") ? (strrchr(media,'/') ? strrchr(media,'/')+1 : media) : "boot");
            for( char *c = name; *c; ++c ) if( strchr(" ()[]!,'&", *c) ) *c = '_';
            snprintf(png, sizeof(png), "--png \"%s/%s.png\"", pngdir, name);
        }
        snprintf(cmd, sizeof(cmd), "\"%s\" --model %d --frames %d %s%s%s %s %s%s%s%s",
            self, model, frames, strcmp(keys,"-") ? "--keys \"" : "", strcmp(keys,"-") ? keys : "", strcmp(keys,"-") ? "\"" : "",
            png, strcmp(media,"-") ? "\"" : "", strcmp(media,"-") ? base : "", strcmp(media,"-") ? media : "", strcmp(media,"-") ? "\"" : "");
#ifdef _WIN32
        { char wrapped[4200]; snprintf(wrapped, sizeof(wrapped), "\"%s\"", cmd); strcpy(cmd, wrapped); } // cmd.exe quoting
#endif

        char result[512] = {0}, got_s[32] = "error", got_v[32] = "error";
        for( FILE *p = harness_popen(cmd, "r"); p; harness_pclose(p), p = 0 )
            while( fgets(result, sizeof(result), p) )
                if( strstr(result, "frames=") ) {
                    char *a = strstr(result, "screen="), *b = strstr(result, "vram=");
                    if( a ) sscanf(a + 7, "%31s", got_s);
                    if( b ) sscanf(b + 5, "%31s", got_v);
                }

        int ok = !strcmp(hs, got_s) && !strcmp(hv, got_v);
        printf("%s  %3d %5d %-6s %s\n", ok ? "PASS" : update ? "UPDT" : "FAIL", model, frames, keys, media);
        if( !ok && !update ) printf("      expected %s %s\n      got      %s %s\n", hs, hv, got_s, got_v);
        failed += !ok; ++cases;

        char fresh[2600]; snprintf(fresh, sizeof(fresh), "%d %d %s %s %s %s\n", model, frames, keys, got_s, got_v, media);
        size_t l = strlen(fresh); out = realloc(out, outlen + l + 1); memcpy(out + outlen, fresh, l + 1); outlen += l;
    }
    fclose(fp);

    if( update ) {
        FILE *w = fopen(suitefile, "wb");
        if( w ) fwrite(out, 1, outlen, w), fclose(w);
        printf("%d cases, %d updated\n", cases, failed);
        failed = 0;
    } else {
        printf("%d cases, %d failed\n", cases, failed);
    }
    free(out);
    return failed;
}

int main(int argc, char **argv) {
    int model = 48, frames = 250;
    const char *png = 0, *media = 0, *keys = "", *suite = 0, *pngdir = 0;
    int update = 0;

    for( int i = 1; i < argc; ++i ) {
        /**/ if( !strcmp(argv[i], "--model") && i+1 < argc ) model = atoi(argv[++i]);
        else if( !strcmp(argv[i], "--frames") && i+1 < argc ) frames = atoi(argv[++i]);
        else if( !strcmp(argv[i], "--png") && i+1 < argc ) png = argv[++i];
        else if( !strcmp(argv[i], "--keys") && i+1 < argc ) keys = argv[++i];
        else if( !strcmp(argv[i], "--suite") && i+1 < argc ) suite = argv[++i];
        else if( !strcmp(argv[i], "--pngdir") && i+1 < argc ) pngdir = argv[++i];
        else if( !strcmp(argv[i], "--update") ) update = 1;
        else media = argv[i];
    }

    if( suite ) {
        static char self[4096];
        if( !realpath(argv[0], self) ) snprintf(self, sizeof(self), "%s", argv[0]);
        return harness_suite(self, suite, update, pngdir);
    }

    // media path must survive cwdexe() relocation
    static char fullmedia[4096];
    if( media ) { if( !realpath(media, fullmedia) ) { fprintf(stderr, "cannot find %s\n", media); return 2; } media = fullmedia; }

    // determinism: fixed seed, no visual noise, no ghosting/blending, default palette, no turbo patches
    srand(1);
    printer = stdout;
    ZX_TURBOROM = 0; ZX_RUNAHEAD = 0;
    do_audio = 0;

    // off-screen surface
    Tigr *canvas = tigrBitmap(_256, _192);
    zx_fb = (rgba*)canvas->pix;

    sys_mkdir(".Spectral", 0777); // temp folder used by disk loaders

    ZX = model & ~1; ZX_PENTAGON = model & 1;
    ZX_MULTIFACE = !!strstr(keys, "NMI");
    boot(ZX|ZX_PENTAGON, 0);
    int size = 0;
    char *data = media ? readfile(media, &size) : 0;
    if( media ) eject(0);
    if( media && !zx_load(media, data, size, 0, model) ) { fprintf(stderr, "cannot load %s\n", media); return 3; }

    if( getenv("TAPELIST") ) {
        const struct tape_entry *t; int n = tape_entries(&t);
        printf("%d blocks, %.1fs\n", n, tape_time);
        for( int i = 0; i < n; ++i ) printf("%3d %c %-10s %6d bytes @%.1fs\n", i, t[i].kind, t[i].name, t[i].bytes, t[i].time);
    }

    for( int f = 0; f < frames; ++f ) {
        // scripted keys: "frame:KEY,frame:KEY". each key is held for 3 frames
        ZXKeyboardClear();
        for( const char *k = keys; k && *k; ) {
            int at = 0; char name[16] = {0};
            if( sscanf(k, "%d:%15[^,]", &at, name) == 2 && f >= at && f < at + 3 ) {
                if( !strcmp(name, "NMI") ) { if( f == at ) zx_nmi(); k = strchr(k, ','); if( k ) ++k; continue; }
                if( !strncmp(name, "CUE", 3) ) { if( f == at ) tape_select(atoi(name + 3)); k = strchr(k, ','); if( k ) ++k; continue; }
                int id = harness_key(name);
                if( id >= 0 ) ZXKey(id);
            }
            k = strchr(k, ','); if( k ) ++k;
        }

        static unsigned counter = 0; // flash flips every 16 frames, as in app.c
        if( !((++counter) & 15) ) ZXFlashFlag ^= 1;

        frame(1, 1);
    }

    uint64_t hs = harness_fnv64(canvas->pix, sizeof(canvas->pix[0]) * canvas->w * canvas->h);
    uint64_t hv = harness_fnv64(VRAM, 6912);
    printf("frames=%d model=%d screen=%016llx vram=%016llx pc=%04x\n", frames, model,
        (unsigned long long)hs, (unsigned long long)hv, (unsigned)PC(cpu));

    if( png ) tigrSaveImage(png, canvas);
    return 0;
}
