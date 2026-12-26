// host services for the emulator. see zx/zx_host.h

static int host_mouse_captured; // running program reads the kempston mouse

static int  host_alert(const char *msg) { return alert(msg); }
static int  host_play(int sample, unsigned count) { return play(sample, count); }
static void host_audio_reset(void) { mixer_reset(); audio_reset(); }
static void host_mouse_capture(int on) { host_mouse_captured = on; } // called on every port read. for cursor see: app.c
static void menu_cheats(int count, char **names, char **pokes); // see: app/menu_games.h

void host_init(void) {
    zx_host.version = SPECTRAL;
    zx_host.alert = host_alert;
    zx_host.prompt = prompt;
    zx_host.play = host_play;
    zx_host.audio = audio_queue;
    zx_host.audio_reset = host_audio_reset;
    zx_host.mouse_capture = host_mouse_capture;
    zx_host.media_ejected = app_media_ejected;
    zx_host.cheats = menu_cheats;
}

void host_input(int blocked) { // to be called once per frame
    struct mouse m = mouse();
    zx_input.x = m.px - _32;
    zx_input.y = m.py - _24;
    zx_input.mx = (int)floorf((m.wx + mouse_wraps()[0]) / os.scale_pic);
    zx_input.my = (int)floorf((m.wy + mouse_wraps()[1]) / os.scale_pic);
    zx_input.lb = m.lb, zx_input.mb = m.mb, zx_input.rb = m.rb;
    zx_input.blocked = blocked;
    mouse_wrap(host_mouse_captured && !blocked);
}
