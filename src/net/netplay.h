// netplay: two players, one machine. rollback based, on top of uudp (https://github.com/r-lyeh, net/uudp.h).
//
// - both peers run the same deterministic machine, and only exchange inputs. machine starts from the state of the host.
// - a peer never waits for the other one: missing inputs are guessed (same as last one). if a guess was wrong, machine
//   goes back to that frame, and replays everything up to now within the same video frame.
// - inputs travel in unreliable packets, but every packet repeats all the inputs that were not acknowledged yet.
// - clocks: peer that is ahead of the other one skips a frame from time to time.
// - machines compare a hash of themselves every second. if they ever differ, host sends its state again.
//
// this file knows nothing about the machine. see: struct netplay_machine, and app/netgame.h
//
//   netplay_start(&np, peer, is_host, machine, delay); // peer: a connected uudp peer
//   on every message received from peer: netplay_message(&np, data, len);
//   once per video frame:                if( netplay_frame(&np, &my_input) ) { /* a new frame was made */ }

#ifndef NETPLAY_H
#define NETPLAY_H

enum { NETPLAY_ROLLBACK = 10, NETPLAY_SLOTS = NETPLAY_ROLLBACK + 2, NETPLAY_RING = 128, NETPLAY_HASH_EVERY = 50 };
enum { NETPLAY_OFF, NETPLAY_SYNC, NETPLAY_PLAY }; // states
enum { NETPLAY_FAST = UUDP_UNRELIABLE | UUDP_CHANNEL(0), NETPLAY_CTRL = UUDP_RELIABLE | UUDP_CHANNEL(1), NETPLAY_BULK = UUDP_RELIABLE | UUDP_CHANNEL(2) };

typedef struct netplay_input { uint8_t b[11]; } netplay_input; // keyboard[8] kempston kempston2 fuller

struct netplay_machine {
    void     (*save)(int slot);                                   // slot: 0..NETPLAY_SLOTS-1
    void     (*load)(int slot);
    uint32_t (*hash)(int slot);
    void     (*step)(const netplay_input *mix, int frame, int visible); // runs a frame. not visible: no audio, no video
    uint8_t* (*pack)(int *len);                                   // whole state, for the other peer. to be free()d
    int      (*unpack)(const uint8_t *data, int len, int answer); // 0 on error. else, any other number, which is sent back to
                                                                  // host, as the answer it gets for its own unpack(). (0 for peer)
};

typedef struct netplay {
    int state, host, peer, delay, failed; // failed: peer cannot run our machine (different version?)
    uint8_t epoch;                  // increases on every sync, so old packets are ignored
    struct netplay_machine m;
    int frame;                      // next frame to be run
    int remote_last, acked;         // last input received from peer, last input of ours that he has got
    int rollback_to;                // first wrong frame, or -1
    int local_last;
    int remote_adv, skip_wait;      // clocks
    int checked;                    // next frame to be hashed
    netplay_input local[NETPLAY_RING], remote[NETPLAY_RING];
    uint8_t *pending; int pending_len, dirty; // state sent to peer. dirty: machine was changed again meanwhile
    struct { int frame; uint32_t hash; } mine[4], his[4];
    int stats_rollbacks, stats_replayed, stats_stalls, stats_skips, stats_resyncs, stats_max;
} netplay;

void netplay_start(netplay *n, int peer, int is_host, struct netplay_machine m, int delay);
void netplay_stop(netplay *n);
void netplay_message(netplay *n, const uint8_t *data, int len);
int  netplay_frame(netplay *n, const netplay_input *in); // returns 0 if machine did not advance (waiting for peer)

void netplay_resync(netplay *n); // machine was changed by something else (reset, load...). both will use the one from host

static void netplay_neutral(netplay_input *i) { memset(i->b, 0xFF, 8), i->b[8] = i->b[9] = 0, i->b[10] = 0xFF; }

#endif

#ifdef NETPLAY_C
#undef NETPLAY_C

static void netplay__w32(uint8_t *p, uint32_t v) { p[0] = v, p[1] = v >> 8, p[2] = v >> 16, p[3] = v >> 24; }
static uint32_t netplay__r32(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }

static void netplay__send_state(netplay *n) { // host only
    int len = 0; uint8_t *data = n->m.pack(&len); if( !data ) return;
    uint8_t *msg = malloc(len + 3);
    msg[0] = 'S', msg[1] = ++n->epoch, msg[2] = n->delay; memcpy(msg + 3, data, len);
    if( uudp_send(n->peer, msg, len + 3, NETPLAY_BULK) >= 0 ) {
        free(n->pending); n->pending = data, n->pending_len = len; // host will start from same bytes, once peer is ready
        n->state = NETPLAY_SYNC, n->dirty = 0;
    } else free(data);
    free(msg);
}
void netplay_resync(netplay *n) {
    if( n->host && n->pending ) { n->dirty = 1; return; }
    if( n->state != NETPLAY_PLAY ) return;
    if( n->host ) { netplay__send_state(n); return; }
    uint8_t m[2] = { 'D', n->epoch };
    uudp_send(n->peer, m, 2, NETPLAY_CTRL);
    n->state = NETPLAY_SYNC;
}
static void netplay__reset(netplay *n) {
    n->frame = 0, n->local_last = -1, n->remote_last = -1, n->acked = -1, n->rollback_to = -1;
    n->remote_adv = 0, n->skip_wait = 50, n->checked = 0;
    memset(n->mine, -1, sizeof(n->mine)), memset(n->his, -1, sizeof(n->his));
    for( int i = 0; i < NETPLAY_RING; ++i ) netplay_neutral(&n->local[i]), netplay_neutral(&n->remote[i]);
    n->local_last = n->remote_last = n->acked = n->delay - 1; // first frames have no input at all
}
void netplay_start(netplay *n, int peer, int is_host, struct netplay_machine m, int delay) {
    memset(n, 0, sizeof(*n));
    n->peer = peer, n->host = is_host, n->m = m, n->delay = delay < 0 ? 0 : delay > 8 ? 8 : delay, n->state = NETPLAY_SYNC;
    if( is_host ) netplay__send_state(n);
}
void netplay_stop(netplay *n) { free(n->pending); memset(n, 0, sizeof(*n)); }

static void netplay__mix(netplay *n, int f, netplay_input *out) {
    const netplay_input *a = &n->local[f % NETPLAY_RING];
    const netplay_input *b = &n->remote[(f <= n->remote_last ? f : n->remote_last < 0 ? 0 : n->remote_last) % NETPLAY_RING];
    for( int i = 0; i < 11; ++i ) out->b[i] = i == 8 || i == 9 ? a->b[i] | b->b[i] : a->b[i] & b->b[i];
}
static void netplay__run(netplay *n, int f, int visible) {
    netplay_input mix; netplay__mix(n, f, &mix);
    n->m.save(f % NETPLAY_SLOTS);
    n->m.step(&mix, f, visible);
}
static void netplay__compare(netplay *n) {
    for( int i = 0; i < 4; ++i ) for( int j = 0; j < 4; ++j )
        if( n->mine[i].frame >= 0 && n->mine[i].frame == n->his[j].frame ) {
            int ok = n->mine[i].hash == n->his[j].hash;
            n->mine[i].frame = n->his[j].frame = -1;
            if( !ok ) {
                n->stats_resyncs++;
                if( n->host ) netplay__send_state(n);
                else { uint8_t m[2] = { 'D', n->epoch }; uudp_send(n->peer, m, 2, NETPLAY_CTRL); }
                return;
            }
        }
}
static void netplay__send_inputs(netplay *n) {
    uint8_t b[16 + NETPLAY_RING * 11];
    int first = n->acked + 1, num = n->local_last - first + 1;
    if( num < 0 ) num = 0; if( num > 64 ) num = 64;
    int adv = n->frame - (n->remote_last - n->delay); if( adv > 127 ) adv = 127; if( adv < -127 ) adv = -127;
    b[0] = 'I', b[1] = n->epoch, netplay__w32(b + 2, first), netplay__w32(b + 6, n->remote_last), b[10] = num, b[11] = (uint8_t)(int8_t)adv;
    for( int i = 0; i < num; ++i ) memcpy(b + 12 + i * 11, n->local[(first + i) % NETPLAY_RING].b, 11);
    uudp_send(n->peer, b, 12 + num * 11, NETPLAY_FAST);
}

void netplay_message(netplay *n, const uint8_t *d, int len) {
    if( n->state == NETPLAY_OFF || len < 2 ) return;
    if( d[0] == 'S' && !n->host && len > 3 ) { // state from host
        n->epoch = d[1], n->delay = d[2] > 8 ? 8 : d[2];
        int answer = n->m.unpack(d + 3, len - 3, 0);
        uint8_t m[3] = { answer ? 'R' : 'X', n->epoch, (uint8_t)answer };
        netplay__reset(n), n->state = NETPLAY_SYNC;
        uudp_send(n->peer, m, 3, NETPLAY_CTRL);
        return;
    }
    if( d[1] != n->epoch ) return;
    if( d[0] == 'X' && n->host ) { n->failed = 1; return; }
    if( d[0] == 'R' && n->host && n->pending && len >= 3 ) { // peer is ready
        if( n->dirty ) { netplay__send_state(n); return; }
        n->m.unpack(n->pending, n->pending_len, d[2]); // both start from exactly same bytes
        free(n->pending), n->pending = 0;
        netplay__reset(n), n->state = NETPLAY_PLAY;
        uint8_t m[2] = { 'G', n->epoch };
        uudp_send(n->peer, m, 2, NETPLAY_CTRL);
        return;
    }
    if( d[0] == 'G' && !n->host && n->state == NETPLAY_SYNC ) { n->state = NETPLAY_PLAY; return; }
    if( n->state != NETPLAY_PLAY ) {
        // inputs may arrive before 'G' does: they are repeated later
        return;
    }
    if( d[0] == 'D' && n->host ) { netplay__send_state(n); return; }
    if( d[0] == 'H' && len >= 10 ) {
        int slot = (int)(netplay__r32(d + 2) / NETPLAY_HASH_EVERY) & 3;
        n->his[slot].frame = (int)netplay__r32(d + 2), n->his[slot].hash = netplay__r32(d + 6);
        netplay__compare(n);
        return;
    }
    if( d[0] == 'I' && len >= 12 ) {
        int first = (int)netplay__r32(d + 2), ack = (int)netplay__r32(d + 6), num = d[10];
        if( len < 12 + num * 11 || first < 0 ) return;
        if( ack > n->acked && ack <= n->local_last ) n->acked = ack;
        n->remote_adv = (int8_t)d[11];
        for( int i = 0; i < num; ++i ) {
            int f = first + i;
            if( f != n->remote_last + 1 ) continue; // seen already, or gap
            if( f >= n->frame + NETPLAY_RING/2 ) break; // too far in the future
            const netplay_input *in = (const netplay_input*)(d + 12 + i * 11);
            // was it guessed right?
            if( f < n->frame && n->rollback_to < 0 ) {
                const netplay_input *guess = &n->remote[(n->remote_last < 0 ? 0 : n->remote_last) % NETPLAY_RING];
                if( memcmp(guess, in, sizeof(*in)) ) n->rollback_to = f;
            }
            n->remote[f % NETPLAY_RING] = *in;
            n->remote_last = f;
        }
    }
}

int netplay_frame(netplay *n, const netplay_input *in) {
    if( n->state != NETPLAY_PLAY ) return 0;

    // wrong guesses: go back and replay
    if( n->rollback_to >= 0 ) {
        int from = n->rollback_to; n->rollback_to = -1;
        if( from < n->frame ) {
            n->m.load(from % NETPLAY_SLOTS);
            for( int f = from; f < n->frame; ++f ) netplay__run(n, f, 0);
            n->stats_rollbacks++, n->stats_replayed += n->frame - from;
            if( n->frame - from > n->stats_max ) n->stats_max = n->frame - from;
        }
    }

    // hash frames that are final: inputs from both players are known up to them
    while( n->checked < n->frame && n->checked <= n->remote_last + 1 ) {
        if( n->checked % NETPLAY_HASH_EVERY == 0 && n->frame - n->checked < NETPLAY_SLOTS ) {
            int slot = (n->checked / NETPLAY_HASH_EVERY) & 3;
            n->mine[slot].frame = n->checked, n->mine[slot].hash = n->m.hash(n->checked % NETPLAY_SLOTS);
            uint8_t m[10] = { 'H', n->epoch }; netplay__w32(m + 2, n->checked), netplay__w32(m + 6, n->mine[slot].hash);
            uudp_send(n->peer, m, 10, NETPLAY_CTRL);
            netplay__compare(n);
            if( n->state != NETPLAY_PLAY ) return 0;
        }
        n->checked++;
    }

    // too far from peer: nothing to do but wait. keep on sending, as our packets may be the ones that got lost
    if( n->frame - n->remote_last > NETPLAY_ROLLBACK || n->local_last - n->acked >= 60 ) {
        n->stats_stalls++;
        netplay__send_inputs(n);
        return 0;
    }

    // we are ahead of peer: let him catch up
    int adv = n->frame - (n->remote_last - n->delay);
    if( n->skip_wait > 0 ) n->skip_wait--;
    else if( adv - n->remote_adv >= 3 ) {
        n->skip_wait = adv - n->remote_adv >= 8 ? 3 : 12, n->stats_skips++;
        netplay__send_inputs(n);
        return 0;
    }

    int f = n->frame + n->delay;
    if( f > n->local_last ) n->local[f % NETPLAY_RING] = *in, n->local_last = f;
    netplay__send_inputs(n);

    netplay__run(n, n->frame, 1);
    n->frame++;
    return 1;
}

#endif
