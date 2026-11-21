#pragma once
// zx <-> outside world. zx/ depends on core/ only; anything else it needs goes through here.
//
// - zx_host:  callbacks into the program that embeds the emulator (app.c, tests/harness.c...). all of them have
//             silent defaults, so a headless program does not need to set any.
// - zx_input: pointer state, written by the host once per frame, before calling frame().
// - zx_fb:    where frame() draws to: _256 x _192 pixels (paper+border), 0xAABBGGRR. host-owned, NULL to skip drawing.

// 384x304 to fit border_break.trd resolution
enum { _256 = 384, _255 = _256-1, _257 = _256+1, _32 = (_256-256)/2 };
enum { _192 = 304-1, _191 = _192-1, _193 = _192+1, _24 = (_192-192)/2 }; //-1 to address partial bottom line in P128

rgba *zx_fb;

struct zx_input {
    int x, y;       // pointer, in paper coordinates: [0..255] x [0..191] when inside the paper area
    int mx, my;     // pointer, in window coordinates (kempston mouse deltas)
    int lb, rb, mb; // buttons
    int blocked;    // 1: host UI is on top, so do not pass the keyboard to the zx
} zx_input;

static int   zx_host_alert_(const char *msg) { return fprintf(stderr, "%s\n", msg), 1; }
static char *zx_host_prompt_(const char *title, const char *body, const char *defaults) { return (char*)defaults; }
static int   zx_host_play_(int sample, unsigned count) { return 0; }
static void  zx_host_audio_(float sample, float channels[7], int ays) {}
static void  zx_host_nop_(void) {}
static void  zx_host_capture_(int on) {}
static void  zx_host_cheats_(int count, char **names, char **pokes) {}

struct zx_host {
    const char *version;                                                        // "v1.02"
    int   (*alert)(const char *msg);                                            // modal message. returns 1
    char *(*prompt)(const char *title, const char *body, const char *defaults); // modal text input
    int   (*play)(int sample, unsigned count);                                  // mechanical sounds: 'seek','read','moto'. count=0 stops
    void  (*audio)(float sample, float channels[7], int ays);                   // one mixed sample @ AUDIO_FREQUENCY, plus its beeper+ay channels
    void  (*audio_reset)(void);                                                 // machine was reset: flush pending audio
    void  (*mouse_capture)(int on);                                             // 1: program is reading the kempston mouse, 0: release pointer
    void  (*media_ejected)(void);                                               // tapes and disks are gone
    void  (*cheats)(int count, char **names, char **pokes);                     // .pok file loaded: let the user pick; then call pok_apply()
} zx_host = {
    "v0.00", zx_host_alert_, zx_host_prompt_, zx_host_play_, zx_host_audio_,
    zx_host_nop_, zx_host_capture_, zx_host_nop_, zx_host_cheats_
};

#define zx_alert(msg) (zx_host.alert)(msg)
