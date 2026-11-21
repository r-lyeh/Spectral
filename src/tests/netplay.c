// netplay test: two whole machines (this process and a child) play together over a bad network, and must stay identical.
// build: cc src/tests/netplay.c -I src -o netplay -lm -lpthread   (posix only)
// usage: netplay model media frames loss_permille latency_ms [corrupt]

#define main harness_main
#include "tests/harness.c"
#undef main
#include <errno.h>
#include <sys/wait.h>
#define UUDP_IMPLEMENTATION
#include "net/uudp.h"
#include "net/monocypher.c"
#define NETPLAY_C
#include "net/netplay.h"
#include "app/netgame.h"

// real sockets, bad network
static struct late { struct late *next; uint64_t ms; uudp_addr to; int len; uint8_t data[UUDP_MTU]; } *lates;
static int sim_loss, sim_latency; static uint64_t ms();
static void *t_open(void *c, uint16_t p) { return uu_udp_open("127.0.0.1", va("%d", p), 0); }
static void  t_close(void *c, void *h) { uu_udp_close(h); }
static int   t_send(void *c, void *h, const uudp_addr *to, const void *p, int n) {
    for( int copies = 1 + (rand() % 1000 < sim_loss / 4); copies--; ) {
        if( rand() % 1000 < sim_loss ) continue;
        struct late *l = malloc(sizeof(*l)); l->ms = ms() + sim_latency + (sim_latency ? rand() % sim_latency / 2 : 0), l->to = *to, l->len = n; memcpy(l->data, p, n);
        l->next = lates, lates = l;
    }
    return n;
}
static int   t_recv(void *c, void *h, uudp_addr *from, void *p, int cap) {
    for( struct late **l = &lates; *l; ) { if( (*l)->ms > ms() ) { l = &(*l)->next; continue; } struct late *x = *l; *l = x->next; uu_udp_send(h, &x->to, x->data, x->len); free(x); }
    return uu_udp_recv(h, from, p, cap);
}

static uint64_t ms() { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1000ull + t.tv_nsec / 1000000; }

int main(int argc, char **argv) {
    int model = atoi(argv[1]), frames = atoi(argv[3]), loss = atoi(argv[4]), latency = atoi(argv[5]), corrupt = argc > 6;
    static char media[4096]; if( strcmp(argv[2], "-") ) realpath(argv[2], media);
    int up[2], down[2]; pipe(up), pipe(down);
    int guest = fork() == 0;
    int rd = guest ? down[0] : up[0], wr = guest ? up[1] : down[1];

    chdir("/tmp"); sys_mkdir(".Spectral", 0777); printer = stderr;
    Tigr *canvas = tigrBitmap(_256, _192); zx_fb = (rgba*)canvas->pix; do_audio = 1; ZX_TURBOROM = 0;
    // guest has a different past: other model, other options
    ZX = guest ? 300 : model & ~1; ZX_PENTAGON = guest ? 0 : model & 1; if( guest ) ZX_ULAPLUS = 0, ZX_MOUSE = 1, issue2 = 1;
    boot(ZX|ZX_PENTAGON, 0);
    if( media[0] ) { int size; char *d = readfile(media, &size); eject(0); zx_load(media, d, size, 0, guest ? 0 : model); }
    for( int i = 0; i < (guest ? 77 : 300); ++i ) { ZXKeyboardClear(); ZXJoysticksClear(); frame(1,1); }

    if( !guest && model == 128 && !media[0] ) outport(0x7ffd, 0x30), PC(cpu) = 0; // paging is locked in 48K mode: a hard case

    srand(guest * 77 + 5);
    uudp_init(); sim_loss = loss, sim_latency = latency;
    uudp_transport bad = { 0, t_open, t_close, t_send, t_recv };
    uudp_config cfg = {0}; cfg.no_lan = cfg.no_portmap = 1; cfg.stun[0] = cfg.stun[1] = ""; cfg.transport = &bad;
    char port_[8]; int port = 20000 + getpid() % 30000; snprintf(port_, sizeof(port_), "%d", port); cfg.port = port_;
    int sock = uudp_socket_ex(&cfg), peer = -1, his = 0;
    write(wr, &port, sizeof(port)); read(rd, &his, sizeof(his));
    uudp_update(sock, ms());
    if( guest ) peer = uudp_connect(sock, va("127.0.0.1:%d", his), NULL);

    static netplay np; static uint8_t msg[1 << 20];
    netplay_input in; netplay_neutral(&in);
    uint64_t next = ms() + (guest ? 7 : 0), t0 = ms(); double worst = 0; int done = 0; uint64_t drain = 0;
    while( ms() - t0 < 60000 ) {
        while( ms() < next ) usleep(500);
        next += 20 - (guest && 0);
        uudp_update(sock, ms());
        for( uudp_event_t e; uudp_event(sock, &e); ) {
            if( e.type == UUDP_EV_CONNECTED ) netplay_start(&np, peer = e.peer, !guest, netgame_machine(), 2);
            if( e.type == UUDP_EV_DISCONNECTED ) { fprintf(stderr, "%s: gone %d\n", guest ? "guest" : "host", e.reason); goto end; }
        }
        for( int from, n; (n = uudp_recv(sock, &from, msg, sizeof(msg))) >= 0; ) netplay_message(&np, msg, n);
        if( np.failed ) { fprintf(stderr, "failed\n"); return 1; }
        if( done ) { netplay__send_inputs(&np); if( ms() > drain ) break; continue; }
        // random keys + kempston + changes every few frames
        if( rand() % 6 == 0 ) { netplay_neutral(&in); if( rand() & 1 ) in.b[rand() & 7] &= ~(1 << rand() % 5); if( rand() & 1 ) in.b[8] = rand() & 31; }
        if( np.frame >= frames - 30 ) netplay_neutral(&in); // let it settle, so both have all inputs
        { static int once; if( corrupt && guest && np.frame == frames / 2 && !once++ ) mem[0x4000 * 5 + 100] ^= 0xFF; } // force a desync
        uint64_t c0 = time_ns(); netplay_frame(&np, &in); double cost = (time_ns() - c0) / 1e6; if( cost > worst ) worst = cost;
        if( np.state == NETPLAY_PLAY && np.frame == frames ) done = 1, drain = ms() + 1500;
    }
end:;
    // apply whatever arrived late, then compare
    if( np.rollback_to >= 0 && np.rollback_to < np.frame ) { netgame_load(np.rollback_to % NETPLAY_SLOTS); for( int f = np.rollback_to; f < np.frame; ++f ) netplay__run(&np, f, 0); }
    netgame_save(0);
    uint64_t result[2] = { (uint64_t)np.frame << 32 | netgame_hash(0), ticks }, other[2] = {0};
    uudp_stats_t st = {0}; uudp_stats(peer, &st);
    fprintf(stderr, "%s: ZX=%d frame %d hash %08x media %d | %d rollbacks (%d frames, max %d) %d stalls %d skips %d resyncs | rtt %dms %.1f KB/s | worst frame %.1fms\n", guest ? "guest" : "host ", ZX, np.frame, (unsigned)result[0], netgame_same_media,
        np.stats_rollbacks, np.stats_replayed, np.stats_max, np.stats_stalls, np.stats_skips, np.stats_resyncs, (int)st.rtt_ms, st.bytes_sent / 1024.0 / ((ms() - t0) / 1000.0), worst);
    if( guest ) { write(wr, result, sizeof(result)); _exit(0); }
    read(rd, other, sizeof(other)); wait(0);
    int ok = np.frame == frames && !memcmp(result, other, sizeof(result)) && np.stats_resyncs == corrupt;
    fprintf(stderr, "%s\n", ok ? "PASS: identical machines" : "FAIL");
    return !ok;
}
