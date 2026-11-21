/* uudp.h - UDP on top of UDP. Reliable, secure, peer-to-peer. Single header, C99.
 *
 * In exactly one .c file:      #define UUDP_IMPLEMENTATION
 *                              #include "uudp.h"
 * and compile monocypher.c (4.0.x) alongside it.
 * Link: Windows needs -lws2_32 -lbcrypt -liphlpapi. Unix needs nothing.
 *
 * No threads and no locks: use a socket from one thread only.
 * All timing comes from uudp_update(sock, now_ms).
 * See PROTOCOL.md for the wire format.
 */
#ifndef UUDP_H
#define UUDP_H

#if defined(UUDP_IMPLEMENTATION) && !defined(_WIN32) && !defined(__APPLE__) && !defined(_DEFAULT_SOURCE)
#define _DEFAULT_SOURCE 1
#endif

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define UUDP_VERSION      1
#ifndef UUDP_ARGON_PASSES
#define UUDP_ARGON_PASSES 3               /* fingerprint cost: 64 MiB x passes (~0.17 s at 3 on a desktop).
                                             Part of the token format: both peers must agree. */
#endif
#define UUDP_MTU          1200            /* largest datagram ever sent */
#define UUDP_FRAG         1100            /* message bytes per fragment */
#define UUDP_CHANNELS     8               /* 0..7, app visible */
#define UUDP_MAX_PEERS    32              /* per socket */
#define UUDP_MAX_SOCKETS  16
#define UUDP_LAN_PORT     47771
#define UUDP_INPUT_MAX    32              /* bytes per rollback input frame */
#define UUDP_INPUT_REDUND 8               /* frames repeated in every input packet */

/* uudp_send flags: one mode, optionally | UUDP_CHANNEL(n) */
#define UUDP_RELIABLE     0x000           /* reliable, ordered (default) */
#define UUDP_UNORDERED    0x100           /* reliable, delivered as soon as complete */
#define UUDP_UNRELIABLE   0x200           /* may be lost; older than newest is dropped */
#define UUDP_CHANNEL(n)   ((n) & 7)

/* return codes */
#define UUDP_OK           0
#define UUDP_ERR         (-1)
#define UUDP_AGAIN       (-2)             /* not ready yet / queue full, try again */
#define UUDP_TOOBIG      (-3)

enum { /* disconnect reasons */
    UUDP_BYE = 0,        /* peer closed */
    UUDP_TIMEOUT,        /* nothing heard */
    UUDP_REFUSED,
    UUDP_VERSION_MISMATCH,
    UUDP_BAD_KEY,        /* peer key does not match token / expected key */
    UUDP_KICKED,
    UUDP_UNREACHABLE,    /* NAT traversal failed; needs a relay */
    UUDP_PROTOCOL        /* peer broke a protocol limit */
};

enum { /* event types */
    UUDP_EV_NONE = 0,
    UUDP_EV_CONNECTED,     /* peer */
    UUDP_EV_DISCONNECTED,  /* peer, reason */
    UUDP_EV_SAS,           /* peer, text = four words to compare out loud */
    UUDP_EV_TOKEN,         /* text = invite token (again whenever it changes) */
    UUDP_EV_DESYNC,        /* peer, frame */
    UUDP_EV_PATH,          /* peer migrated to a new address */
    UUDP_EV_LAN_FOUND      /* text = "ip:port" of an endpoint on the LAN */
};

enum { /* which rung of the connection ladder succeeded */
    UUDP_PATH_UNKNOWN = 0, UUDP_PATH_LAN, UUDP_PATH_PORTMAP,
    UUDP_PATH_DIRECT, UUDP_PATH_PUNCHED, UUDP_PATH_BIRTHDAY
};

typedef struct {
    int      type;
    int      peer;
    int      reason;
    uint32_t frame;
    char     text[96];
} uudp_event_t;

typedef struct {
    float    rtt_ms, rttvar_ms, jitter_ms, loss;   /* loss is 0..1, recent */
    uint32_t cwnd_bytes;
    uint64_t bytes_sent, bytes_recv;
    float    send_kbps, recv_kbps;
    int64_t  clock_offset_ms;   /* peer now_ms - local now_ms */
    int      path;              /* UUDP_PATH_* */
    int      initiator;
    uint32_t queued_bytes;      /* reliable bytes not yet acknowledged */
} uudp_stats_t;

typedef struct {
    uint8_t  family;            /* 4 or 6 */
    uint8_t  ip[16];
    uint16_t port;
} uudp_addr;

/* Custom datagram transport (simulator, WebRTC, ...). All calls non-blocking. */
typedef struct {
    void  *ctx;
    void *(*open)(void *ctx, uint16_t port);                 /* port 0 = any */
    void  (*close)(void *ctx, void *h);
    int   (*send)(void *ctx, void *h, const uudp_addr *to, const void *p, int n);
    int   (*recv)(void *ctx, void *h, uudp_addr *from, void *p, int cap); /* <0: nothing */
} uudp_transport;

typedef struct {
    const char    *host;            /* bind address, NULL = any */
    const char    *port;            /* NULL or "0" = any */
    const uint8_t *seckey;          /* 32 bytes, NULL = fresh random identity */
    int            ipv6;            /* dual-stack socket */
    int            refuse_incoming; /* only make outgoing / swap-code connections */
    int            no_portmap;      /* skip UPnP / NAT-PMP / PCP */
    int            no_lan;          /* do not answer or send LAN broadcasts */
    const char    *stun[2];         /* "host:port"; NULL = public defaults, "" = off */
    uint32_t       max_message;     /* 0 = 4 MiB */
    uint32_t       timeout_ms;      /* idle timeout, 0 = 20000 */
    uint32_t       connect_ms;      /* 0 = 10000 by address, 60000 by token */
    uint32_t       rekey_packets;   /* 0 = 1<<20 */
    uint32_t       rekey_ms;        /* 0 = 10 minutes */
    const uudp_transport *transport;/* NULL = real UDP */
} uudp_config;

typedef void *(*uudp_alloc_fn)(void *ud, size_t n);
typedef void  (*uudp_free_fn)(void *ud, void *p);
typedef void  (*uudp_log_fn)(void *ud, const char *msg);
typedef void  (*uudp_record_fn)(void *ud, int peer, int outgoing, uint64_t now_ms,
                                const void *data, int len);

/* ---- library ------------------------------------------------------- */
void uudp_set_allocator(uudp_alloc_fn a, uudp_free_fn f, void *ud);  /* before init */
void uudp_set_log(uudp_log_fn fn, void *ud);
int  uudp_init(void);
void uudp_quit(void);

/* ---- identity ------------------------------------------------------ */
int  uudp_random(void *p, size_t n);
int  uudp_load_key(const char *path, uint8_t seckey[32]);   /* creates it if missing */
void uudp_pubkey(uint8_t pub[32], const uint8_t seckey[32]);

/* ---- sockets ------------------------------------------------------- */
int  uudp_socket(const char *host, const char *port, const uint8_t seckey[32]);
int  uudp_socket_ex(const uudp_config *cfg);
void uudp_close_socket(int sock);
int  uudp_port(int sock);
void uudp_update(int sock, uint64_t now_ms);
int  uudp_select(int sock, double timeout_s);
int  uudp_event(int sock, uudp_event_t *ev);                /* 1 = got one */
int  uudp_token(int sock, char *out, int cap);              /* UUDP_AGAIN until discovered */
void uudp_lan_scan(int sock);                               /* -> UUDP_EV_LAN_FOUND */
void uudp_set_record(int sock, uudp_record_fn fn, void *ud);

/* ---- peers --------------------------------------------------------- */
/* token, "ip:port", "[v6]:port" or "host:port". Returns a peer handle. */
int  uudp_connect(int sock, const char *token_or_addr, const uint8_t peer_pubkey[32]);
int  uudp_send(int peer, const void *msg, int len, int flags);
int  uudp_recv(int sock, int *peer, void *buf, int cap);    /* length, or UUDP_AGAIN */
int  uudp_recv_ex(int sock, int *peer, int *flags, void *buf, int cap);
void uudp_close(int peer);
void uudp_kick(int peer);
void uudp_priority(int peer, int channel, int priority);    /* higher goes first */
int  uudp_stats(int peer, uudp_stats_t *st);
int  uudp_peer_pubkey(int peer, uint8_t pub[32]);
int  uudp_peer_addr(int peer, char *out, int cap);

/* ---- netplay helpers ------------------------------------------------ */
int  uudp_input_send(int peer, uint32_t frame, const void *input, int len);
int  uudp_input_recv(int peer, uint32_t *frame, void *buf, int cap);
void uudp_state_hash(int peer, uint32_t frame, uint32_t hash);  /* -> UUDP_EV_DESYNC */

/* ---- replay of recorded sessions ----------------------------------- */
int  uudp_replay_open(int sock);                             /* offline peer */
int  uudp_replay_feed(int peer, const void *data, int len);  /* an incoming record */

#ifdef __cplusplus
}
#endif
#endif /* UUDP_H */

/* ===================================================================== */
#ifdef UUDP_IMPLEMENTATION
#ifndef UUDP_IMPL_ONCE
#define UUDP_IMPL_ONCE

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "monocypher.h"

#ifdef _WIN32
  #ifndef WIN32_LEAN_AND_MEAN
  #define WIN32_LEAN_AND_MEAN
  #endif
  #include <winsock2.h>
  #include <ws2tcpip.h>
  #include <windows.h>
  #include <bcrypt.h>
  #include <iphlpapi.h>
  typedef SOCKET uu_fd;
  #define UU_BADFD INVALID_SOCKET
  #define uu_closefd closesocket
#else
  #include <sys/types.h>
  #include <sys/socket.h>
  #include <sys/select.h>
  #include <sys/stat.h>
  #include <netinet/in.h>
  #include <arpa/inet.h>
  #include <netdb.h>
  #include <unistd.h>
  #include <fcntl.h>
  #include <errno.h>
  #if defined(__linux__)
    #include <sys/random.h>
  #endif
  #if defined(__APPLE__) || defined(__FreeBSD__) || defined(__OpenBSD__) || defined(__NetBSD__)
    #include <sys/sysctl.h>
    #include <net/route.h>
  #endif
  typedef int uu_fd;
  #define UU_BADFD (-1)
  #define uu_closefd close
#endif

/* ---- allocation, logging ------------------------------------------- */
static void *uu__dalloc(void *ud, size_t n) { (void)ud; return malloc(n); }
static void  uu__dfree(void *ud, void *p) { (void)ud; free(p); }
static struct {
    uudp_alloc_fn alloc; uudp_free_fn free; void *aud;
    uudp_log_fn log; void *lud;
} uu_g = { uu__dalloc, uu__dfree, 0, 0, 0 };

void uudp_set_allocator(uudp_alloc_fn a, uudp_free_fn f, void *ud) {
    uu_g.alloc = a ? a : uu__dalloc; uu_g.free = f ? f : uu__dfree; uu_g.aud = ud;
}
void uudp_set_log(uudp_log_fn fn, void *ud) { uu_g.log = fn; uu_g.lud = ud; }

static void *uu_alloc(size_t n) {
    void *p = uu_g.alloc(uu_g.aud, n ? n : 1);
    if (p) memset(p, 0, n);
    return p;
}
static void uu_free(void *p) { if (p) uu_g.free(uu_g.aud, p); }

static void uu_log(const char *fmt, ...) {
    char b[256]; va_list ap;
    if (!uu_g.log) return;
    va_start(ap, fmt); vsnprintf(b, sizeof b, fmt, ap); va_end(ap);
    uu_g.log(uu_g.lud, b);
}

/* ---- serialisation -------------------------------------------------- */
typedef struct { uint8_t *p, *end; int bad; } uu_wr;
typedef struct { const uint8_t *p, *end; int bad; } uu_rd;

static void uu_w(uu_wr *w, const void *d, size_t n) {
    if ((size_t)(w->end - w->p) < n) { w->bad = 1; return; }
    if (n) memcpy(w->p, d, n);
    w->p += n;
}
static void uu_wn(uu_wr *w, uint64_t v, int n) { /* little endian */
    uint8_t b[8]; int i;
    for (i = 0; i < n; i++) b[i] = (uint8_t)(v >> (8 * i));
    uu_w(w, b, (size_t)n);
}
static const uint8_t *uu_rp(uu_rd *r, size_t n) {
    const uint8_t *p = r->p;
    if (r->bad || (size_t)(r->end - r->p) < n) { r->bad = 1; return 0; }
    r->p += n;
    return p;
}
static uint64_t uu_rn(uu_rd *r, int n) {
    const uint8_t *p = uu_rp(r, (size_t)n); uint64_t v = 0; int i;
    if (!p) return 0;
    for (i = 0; i < n; i++) v |= (uint64_t)p[i] << (8 * i);
    return v;
}
static void uu_r(uu_rd *r, void *out, size_t n) {
    const uint8_t *p = uu_rp(r, n);
    if (p) memcpy(out, p, n); else memset(out, 0, n);
}

/* ---- randomness, keys ----------------------------------------------- */
int uudp_random(void *p, size_t n) {
#if defined(_WIN32)
    return BCryptGenRandom(NULL, (PUCHAR)p, (ULONG)n, BCRYPT_USE_SYSTEM_PREFERRED_RNG) ? UUDP_ERR : UUDP_OK;
#elif defined(__APPLE__) || defined(__FreeBSD__) || defined(__OpenBSD__) || defined(__NetBSD__)
    arc4random_buf(p, n); return UUDP_OK;
#else
    uint8_t *b = (uint8_t *)p;
    while (n) {
  #if defined(__linux__)
        ssize_t k = getrandom(b, n, 0);
        if (k < 0) { if (errno == EINTR) continue; break; }
  #else
        ssize_t k = -1;
        break;
  #endif
        b += k; n -= (size_t)k;
    }
    if (n) {
        FILE *f = fopen("/dev/urandom", "rb");
        if (!f) return UUDP_ERR;
        n -= fread(b, 1, n, f);
        fclose(f);
    }
    return n ? UUDP_ERR : UUDP_OK;
#endif
}

static uint32_t uu_rand32(void) { uint32_t v = 0; uudp_random(&v, 4); return v; }

int uudp_load_key(const char *path, uint8_t seckey[32]) {
    FILE *f = fopen(path, "rb");
    if (f) {
        size_t n = fread(seckey, 1, 32, f);
        fclose(f);
        return n == 32 ? UUDP_OK : UUDP_ERR;
    }
    if (uudp_random(seckey, 32)) return UUDP_ERR;
#ifdef _WIN32
    f = fopen(path, "wb");
#else
    {
        int fd = open(path, O_WRONLY | O_CREAT | O_EXCL, 0600);
        f = fd < 0 ? NULL : fdopen(fd, "wb");
    }
#endif
    if (!f) return UUDP_ERR;
    if (fwrite(seckey, 1, 32, f) != 32) { fclose(f); return UUDP_ERR; }
    return fclose(f) ? UUDP_ERR : UUDP_OK;
}

void uudp_pubkey(uint8_t pub[32], const uint8_t sk[32]) { crypto_x25519_public_key(pub, sk); }

/* 40-bit key fingerprint: Argon2id, 64 MiB, 3 passes. Part of the protocol. */
static int uu_fingerprint(uint8_t out[5], const uint8_t pub[32]) {
    crypto_argon2_config c = { CRYPTO_ARGON2_ID, 65536, UUDP_ARGON_PASSES, 1 };
    crypto_argon2_inputs in;
    void *work = uu_g.alloc(uu_g.aud, (size_t)65536 * 1024);
    if (!work) return UUDP_ERR;
    in.pass = pub; in.pass_size = 32;
    in.salt = (const uint8_t *)"uudp-id-v1"; in.salt_size = 10;
    crypto_argon2(out, 5, work, c, in, crypto_argon2_no_extras);
    uu_free(work);
    return UUDP_OK;
}

/* cleartext routing tag derived from a fingerprint */
static void uu_tag(uint8_t tag[8], const uint8_t fp[5]) {
    crypto_blake2b_keyed(tag, 8, (const uint8_t *)"uudp-tag", 8, fp, 5);
}

/* ---- Noise_{XX,IK}_25519_ChaChaPoly_BLAKE2b -------------------------- */
typedef struct {
    uint8_t  ck[64], h[64], k[32];
    uint64_t n;
    int      has_k, ik, initiator, step;
    uint8_t  s_sk[32], s_pk[32], e_sk[32], e_pk[32], rs[32], re[32];
} uu_hs;

static void uu_aead_nonce(uint8_t nonce[12], uint64_t n) {
    int i;
    memset(nonce, 0, 4);
    for (i = 0; i < 8; i++) nonce[4 + i] = (uint8_t)(n >> (8 * i));
}
/* RFC 8439 ChaCha20-Poly1305; out receives len + 16 bytes */
static void uu_seal(uint8_t *out, const uint8_t k[32], uint64_t n,
                    const uint8_t *ad, size_t adn, const uint8_t *in, size_t len) {
    crypto_aead_ctx c; uint8_t nonce[12];
    uu_aead_nonce(nonce, n);
    crypto_aead_init_ietf(&c, k, nonce);
    crypto_aead_write(&c, out, out + len, ad, adn, in, len);
    crypto_wipe(&c, sizeof c);
}
static int uu_open(uint8_t *out, const uint8_t k[32], uint64_t n,
                   const uint8_t *ad, size_t adn, const uint8_t *in, size_t len) {
    crypto_aead_ctx c; uint8_t nonce[12]; int r;
    if (len < 16) return -1;
    uu_aead_nonce(nonce, n);
    crypto_aead_init_ietf(&c, k, nonce);
    r = crypto_aead_read(&c, out, in + len - 16, ad, adn, in, len - 16);
    crypto_wipe(&c, sizeof c);
    return r ? -1 : (int)len - 16;
}

static void uu_hash2(uint8_t out[64], const void *a, size_t an, const void *b, size_t bn) {
    crypto_blake2b_ctx c;
    crypto_blake2b_init(&c, 64);
    crypto_blake2b_update(&c, (const uint8_t *)a, an);
    crypto_blake2b_update(&c, (const uint8_t *)b, bn);
    crypto_blake2b_final(&c, out);
}
static void uu_hmac(uint8_t out[64], const uint8_t *key, size_t kn,
                    const uint8_t *data, size_t dn) { /* HMAC-BLAKE2b, kn <= 128 */
    uint8_t pad[128], inner[64]; size_t i;
    memset(pad, 0x36, sizeof pad);
    for (i = 0; i < kn; i++) pad[i] ^= key[i];
    uu_hash2(inner, pad, 128, data, dn);
    for (i = 0; i < 128; i++) pad[i] ^= 0x36 ^ 0x5c;
    uu_hash2(out, pad, 128, inner, 64);
    crypto_wipe(pad, sizeof pad); crypto_wipe(inner, sizeof inner);
}
static void uu_hkdf2(const uint8_t ck[64], const uint8_t *ikm, size_t n,
                     uint8_t o1[64], uint8_t o2[64]) {
    uint8_t tmp[64], b[65];
    uu_hmac(tmp, ck, 64, ikm, n);
    b[0] = 1; uu_hmac(o1, tmp, 64, b, 1);
    memcpy(b, o1, 64); b[64] = 2; uu_hmac(o2, tmp, 64, b, 65);
    crypto_wipe(tmp, 64); crypto_wipe(b, 65);
}
static void uu_mixhash(uu_hs *s, const void *d, size_t n) {
    uint8_t out[64];
    uu_hash2(out, s->h, 64, d, n);
    memcpy(s->h, out, 64);
}
static int uu_mixdh(uu_hs *s, const uint8_t sk[32], const uint8_t pk[32]) {
    uint8_t dh[32], ck[64], k[64], zero[32] = {0};
    int bad;
    crypto_x25519(dh, sk, pk);
    bad = !crypto_verify32(dh, zero);           /* low order point */
    uu_hkdf2(s->ck, dh, 32, ck, k);
    memcpy(s->ck, ck, 64); memcpy(s->k, k, 32);
    s->n = 0; s->has_k = 1;
    crypto_wipe(dh, 32); crypto_wipe(ck, 64); crypto_wipe(k, 64);
    return bad ? -1 : 0;
}
static void uu_enchash(uu_hs *s, uu_wr *w, const uint8_t *in, size_t n) {
    size_t out = n + (s->has_k ? 16 : 0);
    uint8_t *p = w->p;
    if ((size_t)(w->end - w->p) < out) { w->bad = 1; return; }
    if (s->has_k) uu_seal(p, s->k, s->n++, s->h, 64, in, n);
    else if (n) memcpy(p, in, n);
    uu_mixhash(s, p, out);
    w->p += out;
}
static int uu_dechash(uu_hs *s, uint8_t *out, const uint8_t *in, size_t n) {
    int len = (int)n;
    if (!in) return -1;
    if (s->has_k) {
        len = uu_open(out, s->k, s->n, s->h, 64, in, n);
        if (len < 0) return -1;
        s->n++;
    } else if (n) memcpy(out, in, n);
    uu_mixhash(s, in, n);
    return len;
}

/* rs is required for an IK initiator. prologue binds version and pattern. */
static void uu_hs_init(uu_hs *s, int ik, int initiator, const uint8_t sk[32],
                       const uint8_t pk[32], const uint8_t *rs,
                       const uint8_t *prologue, size_t pn) {
    const char *name = ik ? "Noise_IK_25519_ChaChaPoly_BLAKE2b"
                          : "Noise_XX_25519_ChaChaPoly_BLAKE2b";
    memset(s, 0, sizeof *s);
    s->ik = ik; s->initiator = initiator;
    memcpy(s->s_sk, sk, 32); memcpy(s->s_pk, pk, 32);
    memcpy(s->h, name, strlen(name));
    memcpy(s->ck, s->h, 64);
    uu_mixhash(s, prologue, pn);
    if (ik) {
        if (initiator) memcpy(s->rs, rs, 32);
        uu_mixhash(s, initiator ? s->rs : s->s_pk, 32);
    }
}
static void uu_tok_e(uu_hs *s, uu_wr *w) {
    uudp_random(s->e_sk, 32);
    crypto_x25519_public_key(s->e_pk, s->e_sk);
    uu_w(w, s->e_pk, 32);
    uu_mixhash(s, s->e_pk, 32);
}
static int uu_tok_re(uu_hs *s, uu_rd *r) {
    uu_r(r, s->re, 32);
    if (r->bad) return -1;
    uu_mixhash(s, s->re, 32);
    return 0;
}
static int uu_tok_rs(uu_hs *s, uu_rd *r) {
    size_t n = s->has_k ? 48 : 32;
    return uu_dechash(s, s->rs, uu_rp(r, n), n) == 32 ? 0 : -1;
}
/* write handshake message number s->step (0, 1, 2) */
static int uu_hs_write(uu_hs *s, uu_wr *w, const uint8_t *pl, size_t pn) {
    int bad = 0;
    if (s->step == 0) {                         /* -> e [, es, s, ss] */
        uu_tok_e(s, w);
        if (s->ik) {
            bad |= uu_mixdh(s, s->e_sk, s->rs);
            uu_enchash(s, w, s->s_pk, 32);
            bad |= uu_mixdh(s, s->s_sk, s->rs);
        }
    } else if (s->step == 1) {                  /* <- e, ee, (se | s, es) */
        uu_tok_e(s, w);
        bad |= uu_mixdh(s, s->e_sk, s->re);     /* ee */
        if (s->ik) {
            bad |= uu_mixdh(s, s->e_sk, s->rs); /* se (responder) */
        } else {
            uu_enchash(s, w, s->s_pk, 32);
            bad |= uu_mixdh(s, s->s_sk, s->re); /* es (responder) */
        }
    } else {                                    /* XX: -> s, se */
        uu_enchash(s, w, s->s_pk, 32);
        bad |= uu_mixdh(s, s->s_sk, s->re);
    }
    uu_enchash(s, w, pl, pn);
    s->step++;
    return (bad || w->bad) ? -1 : 0;
}
/* read message s->step; returns payload length or -1. pl must hold the message size */
static int uu_hs_read(uu_hs *s, const uint8_t *msg, size_t len, uint8_t *pl) {
    uu_rd r; int bad = 0, n;
    r.p = msg; r.end = msg + len; r.bad = 0;
    if (s->step == 0) {
        if (uu_tok_re(s, &r)) return -1;
        if (s->ik) {
            bad |= uu_mixdh(s, s->s_sk, s->re); /* es (responder) */
            if (uu_tok_rs(s, &r)) return -1;
            bad |= uu_mixdh(s, s->s_sk, s->rs); /* ss */
        }
    } else if (s->step == 1) {
        if (uu_tok_re(s, &r)) return -1;
        bad |= uu_mixdh(s, s->e_sk, s->re);     /* ee */
        if (s->ik) {
            bad |= uu_mixdh(s, s->s_sk, s->re); /* se (initiator) */
        } else {
            if (uu_tok_rs(s, &r)) return -1;
            bad |= uu_mixdh(s, s->e_sk, s->rs); /* es (initiator) */
        }
    } else {
        if (uu_tok_rs(s, &r)) return -1;
        bad |= uu_mixdh(s, s->e_sk, s->rs);     /* se (responder) */
    }
    if (bad) return -1;
    n = uu_dechash(s, pl, r.p, (size_t)(r.end - r.p));
    if (n >= 0) s->step++;
    return n;
}
static void uu_hs_split(const uu_hs *s, uint8_t send[32], uint8_t recv[32]) {
    uint8_t a[64], b[64];
    uu_hkdf2(s->ck, (const uint8_t *)"", 0, a, b);
    memcpy(send, s->initiator ? a : b, 32);
    memcpy(recv, s->initiator ? b : a, 32);
    crypto_wipe(a, 64); crypto_wipe(b, 64);
}
/* Noise REKEY(k) = first 32 bytes of ENCRYPT(k, 2^64-1, "", zeros) */
static void uu_rekey(uint8_t k[32]) {
    uint8_t zero[32] = {0}, out[48];
    uu_seal(out, k, ~(uint64_t)0, 0, 0, zero, 32);
    memcpy(k, out, 32);
    crypto_wipe(out, sizeof out);
}

/* ---- addresses ------------------------------------------------------- */
static int uu_addr_eq(const uudp_addr *a, const uudp_addr *b) {
    return a->family == b->family && a->port == b->port &&
           !memcmp(a->ip, b->ip, a->family == 6 ? 16 : 4);
}
static void uu_addr_v4(uudp_addr *a, const uint8_t ip[4], uint16_t port) {
    memset(a, 0, sizeof *a); a->family = 4; memcpy(a->ip, ip, 4); a->port = port;
}
static int uu_addr_private(const uudp_addr *a) {
    const uint8_t *p = a->ip;
    if (a->family == 6) return (p[0] & 0xfe) == 0xfc || (p[0] == 0xfe && (p[1] & 0xc0) == 0x80);
    return p[0] == 10 || p[0] == 127 || (p[0] == 172 && (p[1] & 0xf0) == 16) ||
           (p[0] == 192 && p[1] == 168) || (p[0] == 169 && p[1] == 254);
}
/* usable as a public address: not private, not CGNAT 100.64/10, not zero */
static int uu_addr_public(const uudp_addr *a) {
    return a->family == 4 && a->ip[0] && a->ip[0] < 224 && !uu_addr_private(a) &&
           !(a->ip[0] == 100 && (a->ip[1] & 0xc0) == 64);
}
static void uu_addr_str(const uudp_addr *a, char *out, int cap) {
    if (a->family == 4)
        snprintf(out, (size_t)cap, "%u.%u.%u.%u:%u", a->ip[0], a->ip[1], a->ip[2], a->ip[3], a->port);
    else {
        char h[64] = "?";
        inet_ntop(AF_INET6, (void *)a->ip, h, sizeof h);
        snprintf(out, (size_t)cap, "[%s]:%u", h, a->port);
    }
}
static socklen_t uu_to_sa(const uudp_addr *a, struct sockaddr_storage *ss, int v6sock) {
    memset(ss, 0, sizeof *ss);
    if (a->family == 4 && !v6sock) {
        struct sockaddr_in *s = (struct sockaddr_in *)ss;
        s->sin_family = AF_INET; s->sin_port = htons(a->port);
        memcpy(&s->sin_addr, a->ip, 4);
        return sizeof *s;
    } else {
        struct sockaddr_in6 *s = (struct sockaddr_in6 *)ss;
        uint8_t *d = (uint8_t *)&s->sin6_addr;
        s->sin6_family = AF_INET6; s->sin6_port = htons(a->port);
        if (a->family == 4) { d[10] = d[11] = 0xff; memcpy(d + 12, a->ip, 4); }
        else memcpy(d, a->ip, 16);
        return sizeof *s;
    }
}
static void uu_from_sa(const struct sockaddr_storage *ss, uudp_addr *a) {
    memset(a, 0, sizeof *a);
    if (ss->ss_family == AF_INET) {
        const struct sockaddr_in *s = (const struct sockaddr_in *)ss;
        a->family = 4; a->port = ntohs(s->sin_port); memcpy(a->ip, &s->sin_addr, 4);
    } else if (ss->ss_family == AF_INET6) {
        const struct sockaddr_in6 *s = (const struct sockaddr_in6 *)ss;
        const uint8_t *d = (const uint8_t *)&s->sin6_addr;
        static const uint8_t map[12] = {0,0,0,0,0,0,0,0,0,0,0xff,0xff};
        a->port = ntohs(s->sin6_port);
        if (!memcmp(d, map, 12)) { a->family = 4; memcpy(a->ip, d + 12, 4); }
        else { a->family = 6; memcpy(a->ip, d, 16); }
    }
}
/* "host:port" or "[v6]:port". DNS lookups block. */
static int uu_resolve(const char *s, uudp_addr *out, int allow_v6) {
    char host[256]; const char *colon; size_t n;
    struct addrinfo hint, *res = 0, *it;
    colon = strrchr(s, ':');
    if (!colon || colon == s) return UUDP_ERR;
    n = (size_t)(colon - s);
    if (s[0] == '[' && n >= 2 && s[n - 1] == ']') { s++; n -= 2; }
    if (n >= sizeof host) return UUDP_ERR;
    memcpy(host, s, n); host[n] = 0;
    memset(&hint, 0, sizeof hint);
    hint.ai_family = allow_v6 ? AF_UNSPEC : AF_INET;
    hint.ai_socktype = SOCK_DGRAM;
    if (getaddrinfo(host, colon + 1, &hint, &res)) return UUDP_ERR;
    for (it = res; it; it = it->ai_next) if (it->ai_family == AF_INET) break;
    if (!it) it = res;
    if (it) {
        struct sockaddr_storage ss;
        memset(&ss, 0, sizeof ss);
        memcpy(&ss, it->ai_addr, it->ai_addrlen);
        uu_from_sa(&ss, out);
    }
    freeaddrinfo(res);
    return (it && out->port) ? UUDP_OK : UUDP_ERR;
}

/* ---- real UDP transport ---------------------------------------------- */
typedef struct { uu_fd fd; int v6; } uu_udp;

static void uu_nonblock(uu_fd fd) {
#ifdef _WIN32
    u_long on = 1; ioctlsocket(fd, FIONBIO, &on);
#else
    fcntl(fd, F_SETFL, fcntl(fd, F_GETFL, 0) | O_NONBLOCK);
    fcntl(fd, F_SETFD, FD_CLOEXEC);
#endif
}
static void uu_optint(uu_fd fd, int level, int name, int v) {
    setsockopt(fd, level, name, (const char *)&v, sizeof v);
}
static void uu_udp_setup(uu_fd fd, int v6) {
    uu_nonblock(fd);
    uu_optint(fd, SOL_SOCKET, SO_RCVBUF, 1 << 20);
    uu_optint(fd, SOL_SOCKET, SO_SNDBUF, 1 << 20);
    /* never let routers fragment our packets */
#if defined(_WIN32)
  #ifndef IP_DONTFRAGMENT
  #define IP_DONTFRAGMENT 14
  #endif
    uu_optint(fd, IPPROTO_IP, IP_DONTFRAGMENT, 1);
    { BOOL off = FALSE; DWORD got = 0;       /* ignore ICMP port unreachable */
      WSAIoctl(fd, _WSAIOW(IOC_VENDOR, 12), &off, sizeof off, 0, 0, &got, 0, 0); }
#elif defined(IP_MTU_DISCOVER)
    uu_optint(fd, IPPROTO_IP, IP_MTU_DISCOVER, IP_PMTUDISC_DO);
  #ifdef IPV6_MTU_DISCOVER
    if (v6) uu_optint(fd, IPPROTO_IPV6, IPV6_MTU_DISCOVER, IPV6_PMTUDISC_DO);
  #endif
#elif defined(IP_DONTFRAG)
    uu_optint(fd, IPPROTO_IP, IP_DONTFRAG, 1);
#endif
    (void)v6;
}
static uu_udp *uu_udp_open(const char *host, const char *port, int v6) {
    struct addrinfo hint, *res = 0;
    uu_udp *u;
    uu_fd fd;
    memset(&hint, 0, sizeof hint);
    hint.ai_family = v6 ? AF_INET6 : AF_INET;
    hint.ai_socktype = SOCK_DGRAM;
    hint.ai_flags = AI_PASSIVE;
    if (getaddrinfo(host, port ? port : "0", &hint, &res) || !res) return 0;
    fd = socket(res->ai_family, res->ai_socktype, res->ai_protocol);
    if (fd == UU_BADFD) { freeaddrinfo(res); return 0; }
    if (v6) uu_optint(fd, IPPROTO_IPV6, IPV6_V6ONLY, 0);
    if (bind(fd, res->ai_addr, (socklen_t)res->ai_addrlen)) {
        freeaddrinfo(res); uu_closefd(fd); return 0;
    }
    freeaddrinfo(res);
    uu_udp_setup(fd, v6);
    u = (uu_udp *)uu_alloc(sizeof *u);
    if (!u) { uu_closefd(fd); return 0; }
    u->fd = fd; u->v6 = v6;
    return u;
}
static void uu_udp_close(uu_udp *u) { if (u) { uu_closefd(u->fd); uu_free(u); } }
static int uu_udp_send(uu_udp *u, const uudp_addr *to, const void *p, int n) {
    struct sockaddr_storage ss;
    socklen_t sl = uu_to_sa(to, &ss, u->v6);
    if (to->family == 6 && !u->v6) return -1;
    return (int)sendto(u->fd, (const char *)p, n, 0, (struct sockaddr *)&ss, sl);
}
static int uu_udp_recv(uu_udp *u, uudp_addr *from, void *p, int cap) {
    struct sockaddr_storage ss;
    socklen_t sl = sizeof ss;
    int n = (int)recvfrom(u->fd, (char *)p, cap, 0, (struct sockaddr *)&ss, &sl);
    if (n >= 0) uu_from_sa(&ss, from);
    return n;
}
static int uu_udp_port(uu_udp *u) {
    struct sockaddr_storage ss; socklen_t sl = sizeof ss; uudp_addr a;
    if (getsockname(u->fd, (struct sockaddr *)&ss, &sl)) return 0;
    uu_from_sa(&ss, &a);
    return a.port;
}
static void *uu_t_open(void *c, uint16_t port) {
    char s[8]; (void)c;
    snprintf(s, sizeof s, "%u", port);
    return uu_udp_open(0, s, 0);
}
static void uu_t_close(void *c, void *h) { (void)c; uu_udp_close((uu_udp *)h); }
static int uu_t_send(void *c, void *h, const uudp_addr *to, const void *p, int n) {
    (void)c; return uu_udp_send((uu_udp *)h, to, p, n);
}
static int uu_t_recv(void *c, void *h, uudp_addr *from, void *p, int cap) {
    (void)c; return uu_udp_recv((uu_udp *)h, from, p, cap);
}
static uudp_transport uu_udp_transport(void) {
    uudp_transport t;
    t.ctx = 0; t.open = uu_t_open; t.close = uu_t_close; t.send = uu_t_send; t.recv = uu_t_recv;
    return t;
}

/* local address used to reach `to`; connect() on UDP sends nothing */
static int uu_local_ip(const uudp_addr *to, uudp_addr *out) {
    struct sockaddr_storage ss; socklen_t sl;
    uu_fd fd = socket(AF_INET, SOCK_DGRAM, 0);
    int ok = 0;
    if (fd == UU_BADFD) return 0;
    sl = uu_to_sa(to, &ss, 0);
    if (!connect(fd, (struct sockaddr *)&ss, sl)) {
        sl = sizeof ss;
        if (!getsockname(fd, (struct sockaddr *)&ss, &sl)) { uu_from_sa(&ss, out); ok = 1; }
    }
    uu_closefd(fd);
    return ok;
}

static int uu_gateway(uudp_addr *out) {
#if defined(_WIN32)
    MIB_IPFORWARDROW row;
    if (GetBestRoute(inet_addr("1.1.1.1"), 0, &row) != NO_ERROR || !row.dwForwardNextHop) return 0;
    uu_addr_v4(out, (const uint8_t *)&row.dwForwardNextHop, 5351);
    return 1;
#elif defined(__linux__)
    FILE *f = fopen("/proc/net/route", "r");
    char line[256], ifn[64];
    unsigned long dst, gw, flags;
    int ok = 0;
    if (!f) return 0;
    while (!ok && fgets(line, sizeof line, f)) {
        if (sscanf(line, "%63s %lx %lx %lx", ifn, &dst, &gw, &flags) == 4 && !dst && gw) {
            uint32_t g = (uint32_t)gw;   /* already in network byte order */
            uu_addr_v4(out, (const uint8_t *)&g, 5351);
            ok = 1;
        }
    }
    fclose(f);
    return ok;
#elif defined(__APPLE__) || defined(__FreeBSD__) || defined(__OpenBSD__) || defined(__NetBSD__)
    int mib[6] = { CTL_NET, PF_ROUTE, 0, AF_INET, NET_RT_FLAGS, RTF_GATEWAY };
    size_t len = 0;
    char *buf, *p;
    int ok = 0;
    if (sysctl(mib, 6, 0, &len, 0, 0) || !len) return 0;
    buf = (char *)uu_alloc(len);
    if (!buf) return 0;
    if (!sysctl(mib, 6, buf, &len, 0, 0)) {
        for (p = buf; !ok && p < buf + len; p += ((struct rt_msghdr *)p)->rtm_msglen) {
            struct rt_msghdr *m = (struct rt_msghdr *)p;
            struct sockaddr_in *dst = (struct sockaddr_in *)(m + 1);
            struct sockaddr_in *gw = (struct sockaddr_in *)((char *)dst +
                (dst->sin_len ? ((dst->sin_len + 3) & ~3) : 4));
            if (!m->rtm_msglen) break;
            if (dst->sin_addr.s_addr == 0 && gw->sin_family == AF_INET) {
                uu_addr_v4(out, (const uint8_t *)&gw->sin_addr, 5351);
                ok = 1;
            }
        }
    }
    uu_free(buf);
    return ok;
#else
    (void)out; return 0;
#endif
}

/* ---- tunables --------------------------------------------------------- */
#define UU_NCH        (UUDP_CHANNELS + 1)   /* last one is internal */
#define UU_CH_INT     UUDP_CHANNELS
#define UU_SENT       1024                  /* tracked packets */
#define UU_OUT        1024                  /* unacked reliable messages */
#define UU_REFS       24                    /* message fragments per packet */
#define UU_WINDOW     1024                  /* receive window, message ids */
#define UU_REPLAY     2048
#define UU_CAND       8
#define UU_BDAY_SOCKS 256
#define UU_BDAY_PROBES 2048
#define UU_EVQ        128
#define UU_HDR        14                    /* data packet header */
#define UU_PLAIN      (UUDP_MTU - UU_HDR - 16)

enum { UU_HS1 = 0xC1, UU_HS2, UU_HS3, UU_COOKIE, UU_DATA, UU_PUNCH, UU_VERSION, UU_LAN, UU_REJECT };
enum { F_ACK = 0, F_PING, F_MSG, F_CLOSE, F_PATH_CH, F_PATH_RE, F_TS_REQ, F_TS_RESP };
enum { ST_CONNECTING = 1, ST_RESPONDING, ST_UP };
enum { IM_COMMIT = 1, IM_NONCE, IM_REVEAL, IM_HASH, IM_INPUT };

typedef struct uu_out {             /* outgoing message */
    struct uu_out *next;
    uint32_t serial, msgid, len;
    uint16_t count, acked, cursor;
    uint8_t  chmode;                /* channel | mode << 4 */
    uint8_t *state;                 /* 0 unsent, 1 in flight, 2 acked */
    uint8_t *data;
} uu_out;

typedef struct uu_part {            /* incoming message being assembled / held */
    struct uu_part *next;
    uint32_t msgid, len;
    uint16_t count, got;
    uint8_t  chmode, complete;
    uint64_t touched;
    uint8_t *have, *data;
} uu_part;

typedef struct uu_msg {             /* delivered, waiting for uudp_recv */
    struct uu_msg *next;
    int peer, flags;
    uint32_t len;
} uu_msg;                           /* data follows */

typedef struct { uint32_t serial; uint16_t frag; } uu_ref;
typedef struct {
    uint64_t counter, sent_at;
    uint16_t bytes;
    uint8_t  live, nrefs;
    uu_ref   refs[UU_REFS];
} uu_sentpkt;

typedef struct { uudp_addr a; void *h; int path; } uu_cand;

typedef struct uu_peer {
    int handle, state, initiator, replay;
    uint64_t born, last_recv, last_send, next_hs, hs_interval;
    int      born_set, hs_tries, fail_reason;

    /* handshake */
    uu_hs    hs;
    uint8_t  hsbuf[UUDP_MTU];
    int      hslen;
    uint8_t  re_seen[32];
    int      has_pk, has_fp, by_token, hard_token;
    uint8_t  expect_pk[32], expect_fp[5];
    uint8_t  rpk[32];
    uint8_t  hhash[64];

    /* addressing */
    uudp_addr addr;
    void     *h;                    /* NULL = socket's main handle */
    int      path;
    uu_cand  cand[UU_CAND];
    int      ncand;
    uudp_addr token_addr;
    void    **bday;                 /* extra sockets (symmetric side) */
    int      bday_mode, bday_sent;  /* 1 = probing, 2 = many sockets */
    uint64_t bday_next, lan_next;

    /* migration */
    uudp_addr path_new;
    uint8_t  path_data[8];
    int      path_pending;
    uint64_t path_sent;

    /* keys */
    uint32_t cid_local, cid_remote;
    uint8_t  tx_key[32], rx_key[32], rx_prev[32];
    uint8_t  tx_epoch, rx_epoch;
    int      has_prev;
    uint64_t tx_ctr, epoch_ctr, epoch_time;
    uint64_t rx_high;
    int      rx_any;
    uint64_t rx_bits[UU_REPLAY / 64];

    /* acks */
    uint64_t ack_high, ack_time;
    uint32_t ack_bits;
    int      ack_any, ack_pending;

    /* reliability */
    uu_sentpkt *sent;
    uint64_t  acked_high;
    int       acked_any;
    uu_out   *out[UU_OUT];
    uu_out   *q[UU_NCH], *qtail[UU_NCH];
    uu_out   *uq, *uqtail;          /* unreliable */
    int       uq_bytes;
    uint32_t  serial;
    uint32_t  next_id[UU_NCH][3];
    uint32_t  queued_bytes;
    int       prio[UU_NCH];
    float     srtt, rttvar, jitter;
    int       rtt_valid, rto_shift;
    float     cwnd, ssthresh, tokens;
    uint32_t  inflight;
    uint64_t  recovery_ctr, pace_time;
    float     loss;

    /* receive */
    uu_part  *parts;
    int       nparts;
    size_t    part_bytes, queued_in;
    uint32_t  rnext[UU_NCH];        /* ordered: next id to deliver */
    uint32_t  ubase[UU_NCH];        /* unordered: all ids below are done */
    uint64_t  udone[UU_NCH][UU_WINDOW / 64];
    uint32_t  seq_last[UU_NCH];
    int       seq_any[UU_NCH];

    /* control frames to send */
    int       want_ping, want_pathre, want_tsresp;
    uint8_t   pathre[8];
    uudp_addr pathre_to;
    uint64_t  ts_t0, ts_t1, ts_next;
    int       ts_count;
    int64_t   off[8];
    uint32_t  off_rtt[8];
    int       noff, offpos;

    /* SAS */
    uint8_t   sas_ni[32], sas_nr[32], sas_commit[32];
    int       sas_done;

    /* inputs and hashes */
    struct { uint32_t frame; uint8_t len, d[UUDP_INPUT_MAX]; } inh[UUDP_INPUT_REDUND], inq[128];
    int       inh_n, inh_pos, inq_head, inq_count, in_any;
    uint32_t  in_last;
    struct { uint32_t frame, hash; uint8_t mine, theirs; uint32_t rhash; } hashes[64];

    /* stats */
    uint64_t  bytes_sent, bytes_recv, rate_time, rate_s, rate_r;
    float     send_kbps, recv_kbps;
} uu_peer;

typedef struct {
    int       state;                /* see uu_pm_* */
    uudp_addr gw, mapped;
    int       have_mapped, proto;   /* 1 PCP, 2 NAT-PMP, 3 UPnP */
    uu_udp   *pmp, *ssdp;
    uint8_t   nonce[12];
    uint64_t  next, deadline, renew;
    int       tries;
    uint8_t   extip[4];
    int       have_extip;
    /* UPnP HTTP exchange */
    uu_fd     tcp;
    int       tcp_open, step, sent_off, req_len, resp_len;
    char      req[2048], resp[16384];
    char      ctl_path[256], service[128];
    uudp_addr igd, local;
} uu_portmap;

typedef struct uu_sock {
    uudp_config cfg;
    uudp_transport t;
    void     *h, *lan;
    uint16_t  port;
    uint8_t   sk[32], pk[32], fp[5], tag[8];
    int       has_fp, idx;
    uint64_t  now;
    int       have_now;
    uu_peer  *peers[UUDP_MAX_PEERS];
    uint16_t  gen[UUDP_MAX_PEERS];
    uudp_event_t ev[UU_EVQ];
    int       ev_head, ev_count;
    uu_msg   *mq, *mqtail;
    size_t    mq_bytes;
    uint8_t   cookie_key[2][32];
    uint64_t  cookie_time;
    /* discovery */
    int       disc;                 /* 0 off, 1 running */
    uudp_addr stun[2], mapped[2];
    int       nstun, got[2], tries[2];
    uint8_t   txid[2][12];
    uint64_t  stun_next[2], disc_start;
    int       disc_start_set;
    char      token[32];
    uu_portmap pm;
    int       scan_left;
    uint64_t  scan_next;
    uudp_record_fn record;
    void     *record_ud;
} uu_sock;

static uu_sock *uu_socks[UUDP_MAX_SOCKETS];
static int uu_inited;

static void uu_peer_drop(uu_sock *s, uu_peer *p, int reason, int notify);
static void uu_flush(uu_sock *s, uu_peer *p);

static uu_sock *uu_sk(int sock) {
    return (sock >= 0 && sock < UUDP_MAX_SOCKETS) ? uu_socks[sock] : 0;
}
static uu_peer *uu_pr(int handle, uu_sock **sp) {
    int si = (handle >> 16) - 1, slot = handle & 63;
    uu_sock *s = uu_sk(si);
    uu_peer *p;
    if (!s || slot >= UUDP_MAX_PEERS) return 0;
    p = s->peers[slot];
    if (!p || p->handle != handle) return 0;
    if (sp) *sp = s;
    return p;
}
static uu_peer *uu_peer_new(uu_sock *s) {
    int i;
    for (i = 0; i < UUDP_MAX_PEERS; i++) {
        uu_peer *p;
        if (s->peers[i]) continue;
        p = (uu_peer *)uu_alloc(sizeof *p);
        if (!p) return 0;
        p->sent = (uu_sentpkt *)uu_alloc(sizeof(uu_sentpkt) * UU_SENT);
        if (!p->sent) { uu_free(p); return 0; }
        s->gen[i] = (uint16_t)((s->gen[i] + 1) & 1023);
        p->handle = ((s->idx + 1) << 16) | (s->gen[i] << 6) | i;
        p->cwnd = 16 * UUDP_MTU; p->ssthresh = 1e9f;
        p->prio[UU_CH_INT] = 1000;
        do p->cid_local = uu_rand32(); while (!p->cid_local);
        s->peers[i] = p;
        return p;
    }
    return 0;
}

static void uu_event(uu_sock *s, int type, int peer, int reason, uint32_t frame, const char *text) {
    uudp_event_t *e;
    if (s->ev_count == UU_EVQ) { s->ev_head = (s->ev_head + 1) % UU_EVQ; s->ev_count--; }
    e = &s->ev[(s->ev_head + s->ev_count++) % UU_EVQ];
    memset(e, 0, sizeof *e);
    e->type = type; e->peer = peer; e->reason = reason; e->frame = frame;
    if (text) snprintf(e->text, sizeof e->text, "%s", text);
}

static void uu_rawsend(uu_sock *s, void *h, const uudp_addr *to, const void *p, int n) {
    s->t.send(s->t.ctx, h ? h : s->h, to, p, n);
}

static int uu_need_fp(uu_sock *s) {
    if (s->has_fp) return 1;
    if (uu_fingerprint(s->fp, s->pk)) return 0;
    uu_tag(s->tag, s->fp);
    s->has_fp = 1;
    return 1;
}

/* ---- outgoing queue --------------------------------------------------- */
static void uu_out_free(uu_out *m) { if (m) uu_free(m); }

static int uu_queue(uu_peer *p, const void *a, int an, const void *b, int bn,
                    int ch, int mode, uint32_t max_message) {
    uint32_t len = (uint32_t)(an + bn);
    uint32_t count = len ? (len + UUDP_FRAG - 1) / UUDP_FRAG : 1;
    uu_out *m;
    if (len > max_message || count > 65535) return UUDP_TOOBIG;
    if (mode != 2) {
        if (p->out[p->serial % UU_OUT]) return UUDP_AGAIN;
        if (p->queued_bytes && p->queued_bytes + len > 2 * max_message) return UUDP_AGAIN;
    } else if (p->uq_bytes && (uint32_t)p->uq_bytes + len > max_message) return UUDP_AGAIN;
    m = (uu_out *)uu_alloc(sizeof *m + count + len);
    if (!m) return UUDP_ERR;
    m->state = (uint8_t *)(m + 1);
    m->data = m->state + count;
    if (an) memcpy(m->data, a, (size_t)an);
    if (bn) memcpy(m->data + an, b, (size_t)bn);
    m->len = len; m->count = (uint16_t)count;
    m->chmode = (uint8_t)(ch | (mode << 4));
    m->msgid = p->next_id[ch][mode]++;
    if (mode == 2) {
        if (p->uqtail) p->uqtail->next = m; else p->uq = m;
        p->uqtail = m;
        p->uq_bytes += (int)len;
    } else {
        m->serial = p->serial++;
        p->out[m->serial % UU_OUT] = m;
        if (p->qtail[ch]) p->qtail[ch]->next = m; else p->q[ch] = m;
        p->qtail[ch] = m;
        p->queued_bytes += len;
    }
    return (int)len;
}

static uu_out *uu_out_find(uu_peer *p, uint32_t serial) {
    uu_out *m = p->out[serial % UU_OUT];
    return (m && m->serial == serial) ? m : 0;
}
static void uu_out_done(uu_peer *p, uu_out *m) {
    int ch = m->chmode & 15;
    uu_out **pp = &p->q[ch], *prev = 0;
    while (*pp && *pp != m) { prev = *pp; pp = &(*pp)->next; }
    if (*pp) *pp = m->next;
    if (p->qtail[ch] == m) p->qtail[ch] = prev;
    p->queued_bytes -= m->len;
    p->out[m->serial % UU_OUT] = 0;
    uu_out_free(m);
}

/* ---- delivery --------------------------------------------------------- */
static void uu_internal(uu_sock *s, uu_peer *p, const uint8_t *d, uint32_t n);

static void uu_deliver(uu_sock *s, uu_peer *p, int chmode, const uint8_t *d, uint32_t len) {
    uu_msg *m;
    int ch = chmode & 15, mode = chmode >> 4;
    if (ch == UU_CH_INT) { uu_internal(s, p, d, len); return; }
    m = (uu_msg *)uu_alloc(sizeof *m + len);
    if (!m) return;
    m->peer = p->handle; m->len = len;
    m->flags = (mode << 8) | ch;
    if (len) memcpy(m + 1, d, len);
    if (s->mqtail) s->mqtail->next = m; else s->mq = m;
    s->mqtail = m;
    s->mq_bytes += len;
}

static void uu_part_free(uu_peer *p, uu_part *x) {
    uu_part **pp = &p->parts;
    while (*pp && *pp != x) pp = &(*pp)->next;
    if (*pp) *pp = x->next;
    p->nparts--;
    p->part_bytes -= (size_t)x->count * UUDP_FRAG;
    uu_free(x);
}
static uu_part *uu_part_find(uu_peer *p, int chmode, uint32_t id) {
    uu_part *x;
    for (x = p->parts; x; x = x->next)
        if (x->chmode == chmode && x->msgid == id) return x;
    return 0;
}

/* returns 0 if the fragment cannot be taken now (so the packet must not be acked) */
static int uu_recv_frag(uu_sock *s, uu_peer *p, int chmode, uint32_t id,
                        uint16_t idx, uint16_t count, const uint8_t *d, uint16_t len) {
    int ch = chmode & 15, mode = chmode >> 4, head = 0;
    uu_part *x;
    if (ch >= UU_NCH || mode > 2 || !count || idx >= count || len > UUDP_FRAG) return 1;
    if (idx + 1 < count && len != UUDP_FRAG) return 1;
    if ((uint64_t)(count - 1) * UUDP_FRAG > s->cfg.max_message) return 1;

    if (mode == 0) {
        if ((int32_t)(id - p->rnext[ch]) < 0) return 1;              /* duplicate */
        if (id - p->rnext[ch] >= UU_WINDOW) return 0;
        head = id == p->rnext[ch];
    } else if (mode == 1) {
        if ((int32_t)(id - p->ubase[ch]) < 0) return 1;
        if (id - p->ubase[ch] >= UU_WINDOW) return 0;
        if (p->udone[ch][(id % UU_WINDOW) / 64] >> (id % 64) & 1) return 1;
        head = id == p->ubase[ch];
    } else {
        if (p->seq_any[ch] && (int32_t)(id - p->seq_last[ch]) <= 0) return 1;
    }
    if (mode != 2 && s->mq_bytes > 4u * s->cfg.max_message) return 0;  /* app not reading */

    x = uu_part_find(p, chmode, id);
    if (!x && count == 1 && (mode == 1 || (mode == 0 && head) || mode == 2)) {
        uu_deliver(s, p, chmode, d, len);                            /* fast path */
        goto delivered;
    }
    if (!x) {
        size_t cap = (size_t)count * UUDP_FRAG;
        if (!head && (p->nparts >= UU_WINDOW + 16 ||
            p->part_bytes + cap > 2u * (size_t)s->cfg.max_message + (size_t)UU_WINDOW * UUDP_FRAG))
            return mode == 2;                                        /* unreliable: just drop */
        x = (uu_part *)uu_alloc(sizeof *x + count + cap);
        if (!x) return mode == 2;
        x->have = (uint8_t *)(x + 1);
        x->data = x->have + count;
        x->chmode = (uint8_t)chmode; x->msgid = id; x->count = count;
        x->next = p->parts; p->parts = x;
        p->nparts++; p->part_bytes += cap;
    }
    if (x->count != count || x->complete || x->have[idx]) return 1;
    x->have[idx] = 1; x->got++;
    x->touched = s->now;
    if (len) memcpy(x->data + (size_t)idx * UUDP_FRAG, d, len);
    if (idx + 1 == count) x->len = (uint32_t)idx * UUDP_FRAG + len;
    if (x->got < count) return 1;
    x->complete = 1;
    if (x->len > s->cfg.max_message) { uu_part_free(p, x); return 1; }
    if (mode == 0 && !head) return 1;                                /* wait for order */
    uu_deliver(s, p, chmode, x->data, x->len);
    uu_part_free(p, x);
delivered:
    if (mode == 0) {
        p->rnext[ch]++;
        while ((x = uu_part_find(p, chmode, p->rnext[ch])) && x->complete) {
            uu_deliver(s, p, chmode, x->data, x->len);
            uu_part_free(p, x);
            p->rnext[ch]++;
        }
    } else if (mode == 1) {
        p->udone[ch][(id % UU_WINDOW) / 64] |= 1ull << (id % 64);
        while (p->udone[ch][(p->ubase[ch] % UU_WINDOW) / 64] >> (p->ubase[ch] % 64) & 1) {
            p->udone[ch][(p->ubase[ch] % UU_WINDOW) / 64] &= ~(1ull << (p->ubase[ch] % 64));
            p->ubase[ch]++;
        }
    } else {
        uu_part *n;
        p->seq_any[ch] = 1; p->seq_last[ch] = id;
        for (x = p->parts; x; x = n) {                               /* drop older */
            n = x->next;
            if (x->chmode == chmode && (int32_t)(x->msgid - id) <= 0) uu_part_free(p, x);
        }
    }
    return 1;
}

/* ---- SAS, state hashes, inputs ---------------------------------------- */
static const char *const uu_words =
"able acid acorn actor agent alarm album alley amber angel ankle apple apron arrow atlas attic "
"bacon badge bagel baker bamboo banjo barn basil beach beard beetle bell bench berry bike bird "
"bison blade blanket boat bolt bone book boot bottle bowl brain branch bread brick bridge broom "
"brush bubble bucket bugle bulb bunny burger butter cabin cable cactus cake camel camera candle candy "
"canoe canyon carrot castle cave cedar cello chain chair chalk cheese cherry chess chimney circle cliff "
"clock cloud clover coast cobra cocoa coconut coin comet compass cookie copper coral cork corn cotton "
"couch cow crab crane crater crayon cream crown cube cup curtain cushion daisy dance dart deer "
"denim desert desk diamond dice dinner disco doctor dog doll dolphin donkey door dove dragon drum "
"duck dune eagle ear earth easel echo eel egg elbow elephant elk ember engine envelope eye "
"fabric falcon fan farm feather fence fern ferry fiddle field fig finger fire fish flag flame "
"flask flute foam fog forest fork fossil fountain fox frame frog frost fruit galaxy garden garlic "
"gate gecko gem ghost giant ginger giraffe glacier glass globe glove goat gold goose grape grass "
"guitar hammer hamster harbor harp hat hawk hazel heart hedge helmet hen hero hill hippo honey "
"hood hook horn horse hotel house igloo ink insect iris iron island ivory ivy jacket jaguar "
"jam jar jazz jeans jelly jewel judge juice jungle kettle key kite kitten kiwi knee knight "
"koala ladder lake lamp lantern laser leaf lemon leopard letter lily lime lion lizard llama lobster";

static void uu_word(int idx, char *out, int cap) {
    const char *w = uu_words;
    int n = 0;
    while (idx--) { while (*w != ' ') w++; w++; }
    while (w[n] && w[n] != ' ' && n < cap - 1) { out[n] = w[n]; n++; }
    out[n] = 0;
}

static void uu_send_internal(uu_sock *s, uu_peer *p, int type, const uint8_t *d, int n) {
    uint8_t t = (uint8_t)type;
    uu_queue(p, &t, 1, d, n, UU_CH_INT, type == IM_HASH ? 1 : 0, s->cfg.max_message);
}
static void uu_sas_emit(uu_sock *s, uu_peer *p) {
    uint8_t out[4];
    char w[4][16], text[72];
    int i;
    crypto_blake2b_ctx c;
    crypto_blake2b_init(&c, 4);
    crypto_blake2b_update(&c, p->hhash, 64);
    crypto_blake2b_update(&c, p->sas_ni, 32);
    crypto_blake2b_update(&c, p->sas_nr, 32);
    crypto_blake2b_final(&c, out);
    for (i = 0; i < 4; i++) uu_word(out[i], w[i], 16);
    snprintf(text, sizeof text, "%s %s %s %s", w[0], w[1], w[2], w[3]);
    p->sas_done = 1;
    uu_event(s, UUDP_EV_SAS, p->handle, 0, 0, text);
}
static void uu_hash_check(uu_sock *s, uu_peer *p, int i) {
    if (p->hashes[i].mine && p->hashes[i].theirs) {
        if (p->hashes[i].hash != p->hashes[i].rhash)
            uu_event(s, UUDP_EV_DESYNC, p->handle, 0, p->hashes[i].frame, 0);
        p->hashes[i].mine = p->hashes[i].theirs = 0;
    }
}
static int uu_hash_slot(uu_peer *p, uint32_t frame) {
    int i = (int)(frame % 64);
    if (p->hashes[i].frame != frame) {
        p->hashes[i].frame = frame;
        p->hashes[i].mine = p->hashes[i].theirs = 0;
    }
    return i;
}

static void uu_internal(uu_sock *s, uu_peer *p, const uint8_t *d, uint32_t n) {
    uu_rd r;
    int type;
    r.p = d; r.end = d + n; r.bad = 0;
    type = (int)uu_rn(&r, 1);
    if (type == IM_COMMIT && !p->initiator && n == 33) {
        uu_r(&r, p->sas_commit, 32);
        uudp_random(p->sas_nr, 32);
        uu_send_internal(s, p, IM_NONCE, p->sas_nr, 32);
    } else if (type == IM_NONCE && p->initiator && n == 33 && !p->sas_done) {
        uu_r(&r, p->sas_nr, 32);
        uu_send_internal(s, p, IM_REVEAL, p->sas_ni, 32);
        uu_sas_emit(s, p);
    } else if (type == IM_REVEAL && !p->initiator && n == 33 && !p->sas_done) {
        uint8_t check[32];
        uu_r(&r, p->sas_ni, 32);
        crypto_blake2b(check, 32, p->sas_ni, 32);
        if (!crypto_verify32(check, p->sas_commit)) uu_sas_emit(s, p);
    } else if (type == IM_HASH && n == 9) {
        uint32_t frame = (uint32_t)uu_rn(&r, 4), hash = (uint32_t)uu_rn(&r, 4);
        int i = uu_hash_slot(p, frame);
        p->hashes[i].rhash = hash; p->hashes[i].theirs = 1;
        uu_hash_check(s, p, i);
    } else if (type == IM_INPUT) {
        int cnt = (int)uu_rn(&r, 1), i;
        for (i = 0; i < cnt && i < UUDP_INPUT_REDUND; i++) {
            uint32_t frame = (uint32_t)uu_rn(&r, 4);
            uint8_t len = (uint8_t)uu_rn(&r, 1);
            const uint8_t *q = uu_rp(&r, len);
            int slot;
            if (!q || len > UUDP_INPUT_MAX) return;
            if (p->in_any && (int32_t)(frame - p->in_last) <= 0) continue;
            if (p->inq_count == 128) return;          /* app not reading; resent later */
            slot = (p->inq_head + p->inq_count++) % 128;
            p->inq[slot].frame = frame; p->inq[slot].len = len;
            memcpy(p->inq[slot].d, q, len);
            p->in_any = 1; p->in_last = frame;
        }
    }
}

/* ---- keys, packet output ---------------------------------------------- */
static void uu_establish(uu_sock *s, uu_peer *p) {
    p->state = ST_UP;
    memcpy(p->hhash, p->hs.h, 64);
    p->epoch_time = s->now;
    p->last_recv = s->now;
    p->pace_time = s->now;
    p->rate_time = s->now;
    p->tokens = 16 * UUDP_MTU;
    p->want_ping = 1;
    p->ts_next = s->now;
    crypto_wipe(p->hs.s_sk, 32); crypto_wipe(p->hs.e_sk, 32);
    crypto_wipe(p->hs.ck, 64); crypto_wipe(p->hs.k, 32);
    if (p->bday) {                       /* keep only the socket that won */
        int i;
        for (i = 0; i < UU_BDAY_SOCKS; i++)
            if (p->bday[i] && p->bday[i] != p->h) s->t.close(s->t.ctx, p->bday[i]);
        uu_free(p->bday); p->bday = 0;
    }
    p->bday_mode = 0;
    if (p->initiator) {
        uint8_t c[32];
        uudp_random(p->sas_ni, 32);
        crypto_blake2b(c, 32, p->sas_ni, 32);
        uu_send_internal(s, p, IM_COMMIT, c, 32);
    }
    uu_event(s, UUDP_EV_CONNECTED, p->handle, 0, 0, 0);
}

/* encrypt `plain` as the next data packet and send it to `to` */
static uint64_t uu_emit(uu_sock *s, uu_peer *p, const uudp_addr *to, const uint8_t *plain, int n) {
    uint8_t pkt[UUDP_MTU];
    uu_wr w;
    uint64_t ctr;
    if ((p->tx_ctr - p->epoch_ctr >= s->cfg.rekey_packets || s->now - p->epoch_time >= s->cfg.rekey_ms)
        && p->acked_any && p->acked_high >= p->epoch_ctr) {
        uu_rekey(p->tx_key);
        p->tx_epoch++;
        p->epoch_ctr = p->tx_ctr; p->epoch_time = s->now;
    }
    ctr = p->tx_ctr++;
    w.p = pkt; w.end = pkt + sizeof pkt; w.bad = 0;
    uu_wn(&w, UU_DATA, 1);
    uu_wn(&w, p->tx_epoch, 1);
    uu_wn(&w, p->cid_remote, 4);
    uu_wn(&w, ctr, 8);
    uu_seal(w.p, p->tx_key, ctr, pkt, UU_HDR, plain, (size_t)n);
    if (s->record) s->record(s->record_ud, p->handle, 1, s->now, plain, n);
    uu_rawsend(s, p->h, to, pkt, UU_HDR + n + 16);
    p->bytes_sent += (uint64_t)(UU_HDR + n + 16);
    p->last_send = s->now;
    return ctr;
}

static void uu_lost(uu_peer *p, uu_sentpkt *sp) {
    int i;
    for (i = 0; i < sp->nrefs; i++) {
        uu_out *m = uu_out_find(p, sp->refs[i].serial);
        uint16_t f = sp->refs[i].frag;
        if (m && m->state[f] == 1) {
            m->state[f] = 0;
            if (f < m->cursor) m->cursor = f;
        }
    }
    sp->live = 0;
    p->inflight -= sp->bytes <= p->inflight ? sp->bytes : p->inflight;
    p->loss += (1.0f - p->loss) * 0.02f;
}
static void uu_congestion(uu_peer *p, uint64_t ctr) {
    if (ctr < p->recovery_ctr) return;          /* one cut per round trip */
    p->recovery_ctr = p->tx_ctr;
    p->cwnd *= 0.7f;
    if (p->cwnd < 4 * UUDP_MTU) p->cwnd = 4 * UUDP_MTU;
    p->ssthresh = p->cwnd;
}

/* does any reliable fragment wait to be sent? */
static uu_out *uu_next_reliable(uu_peer *p) {
    int ch, best = -1;
    uu_out *found = 0;
    for (ch = 0; ch < UU_NCH; ch++) {
        uu_out *m;
        if (best >= 0 && p->prio[ch] <= p->prio[best]) continue;
        for (m = p->q[ch]; m; m = m->next) {
            while (m->cursor < m->count && m->state[m->cursor]) m->cursor++;
            if (m->cursor < m->count) { found = m; best = ch; break; }
        }
    }
    return found;
}

static int uu_msg_frame(uu_wr *w, const uu_out *m, uint16_t f) {
    uint32_t off = (uint32_t)f * UUDP_FRAG;
    uint32_t len = m->len - off > UUDP_FRAG ? UUDP_FRAG : m->len - off;
    if ((size_t)(w->end - w->p) < 12 + len) return 0;
    uu_wn(w, F_MSG, 1);
    uu_wn(w, m->chmode, 1);
    uu_wn(w, m->msgid, 4);
    uu_wn(w, f, 2);
    uu_wn(w, m->count, 2);
    uu_wn(w, len, 2);
    uu_w(w, m->data + off, len);
    return 1;
}

static void uu_ack_frame(uu_sock *s, uu_peer *p, uu_wr *w) {
    uint64_t delay = s->now - p->ack_time;
    if (!p->ack_any) return;
    uu_wn(w, F_ACK, 1);
    uu_wn(w, p->ack_high, 8);
    uu_wn(w, p->ack_bits, 4);
    uu_wn(w, delay > 65535 ? 65535 : delay, 2);
}

static void uu_flush(uu_sock *s, uu_peer *p) {
    int packets = 0;
    if (p->state != ST_UP || p->replay || !s->have_now) return;

    /* pacing: refill at 1.25 * cwnd per rtt */
    if (p->rtt_valid) {
        float rate = 1.25f * p->cwnd / (p->srtt < 1 ? 1 : p->srtt);
        float cap = rate * 20 > 10 * UUDP_MTU ? rate * 20 : 10 * UUDP_MTU;
        p->tokens += rate * (float)(s->now - p->pace_time);
        if (p->tokens > cap) p->tokens = cap;
    } else p->tokens = 16 * UUDP_MTU;
    p->pace_time = s->now;

    while (packets < 256) {
        uint8_t plain[UU_PLAIN];
        uu_wr w;
        uu_ref refs[UU_REFS];
        int nrefs = 0, eliciting = 0;
        uu_out *m;
        uint64_t ctr;

        w.p = plain; w.end = plain + sizeof plain; w.bad = 0;
        uu_ack_frame(s, p, &w);

        if (p->want_ping) { uu_wn(&w, F_PING, 1); p->want_ping = 0; eliciting = 1; }
        if (p->want_tsresp) {
            uu_wn(&w, F_TS_RESP, 1);
            uu_wn(&w, p->ts_t0, 8); uu_wn(&w, p->ts_t1, 8); uu_wn(&w, s->now, 8);
            p->want_tsresp = 0;
        }
        if (s->now >= p->ts_next) {
            uu_wn(&w, F_TS_REQ, 1); uu_wn(&w, s->now, 8);
            p->ts_next = s->now + (p->ts_count < 8 ? 250 : 2000);
            p->ts_count++;
            eliciting = 1;
        }
        while ((m = p->uq) != 0 && nrefs < UU_REFS) {      /* unreliable first */
            while (m->cursor < m->count && uu_msg_frame(&w, m, m->cursor)) { m->cursor++; eliciting = 1; }
            if (m->cursor < m->count) break;
            p->uq = m->next;
            if (!p->uq) p->uqtail = 0;
            p->uq_bytes -= (int)m->len;
            uu_out_free(m);
        }
        while (nrefs < UU_REFS && (float)p->inflight < p->cwnd && p->tokens > 0 &&
               (m = uu_next_reliable(p)) != 0) {
            if (!uu_msg_frame(&w, m, m->cursor)) break;
            m->state[m->cursor] = 1;
            refs[nrefs].serial = m->serial; refs[nrefs].frag = m->cursor;
            nrefs++; eliciting = 1;
            m->cursor++;
        }
        if (!eliciting && !(p->ack_pending && (p->ack_pending >= 8 || s->now - p->ack_time >= 10)))
            break;
        if (w.p == plain) break;
        {
            int n = (int)(w.p - plain);
            uu_sentpkt *sp;
            ctr = uu_emit(s, p, &p->addr, plain, n);
            sp = &p->sent[ctr % UU_SENT];
            if (sp->live) uu_lost(p, sp);
            sp->counter = ctr; sp->sent_at = s->now; sp->live = (uint8_t)eliciting;
            sp->nrefs = (uint8_t)nrefs;
            sp->bytes = nrefs ? (uint16_t)(n + UU_HDR + 16) : 0;
            memcpy(sp->refs, refs, sizeof(uu_ref) * (size_t)nrefs);
            if (nrefs) { p->inflight += sp->bytes; p->tokens -= (float)sp->bytes; }
        }
        p->ack_pending = 0;
        packets++;
    }
}

static void uu_rtt_sample(uu_peer *p, float r) {
    if (!p->rtt_valid) {
        p->srtt = r; p->rttvar = r / 2; p->rtt_valid = 1;
    } else {                                                  /* RFC 6298 */
        float d = p->srtt - r; if (d < 0) d = -d;
        p->jitter += (d - p->jitter) / 16;
        p->rttvar += (d - p->rttvar) / 4;
        p->srtt += (r - p->srtt) / 8;
    }
}
/* RFC 6298 shape, but with a game-friendly floor instead of 1 s */
static uint64_t uu_rto(const uu_peer *p) {
    float v = p->rtt_valid ? p->srtt + (4 * p->rttvar > 10 ? 4 * p->rttvar : 10) + 15 : 300;
    uint64_t r;
    if (v < 50) v = 50;
    r = (uint64_t)v << p->rto_shift;
    return r > 3000 ? 3000 : r;
}

static void uu_on_ack(uu_sock *s, uu_peer *p, uint64_t high, uint32_t bits, uint32_t delay) {
    int i;
    uint64_t c, lo;
    if (high >= p->tx_ctr) return;
    for (i = 0; i <= 32; i++) {
        uu_sentpkt *sp;
        int k;
        if (i && !(bits >> (i - 1) & 1)) continue;
        if ((uint64_t)i > high) break;
        c = high - (uint64_t)i;
        sp = &p->sent[c % UU_SENT];
        if (!sp->live || sp->counter != c) continue;
        sp->live = 0;
        if (i == 0) {
            float r = (float)(s->now - sp->sent_at) - (float)delay;
            uu_rtt_sample(p, r < 0 ? 0 : r);
        }
        p->rto_shift = 0;
        p->loss -= p->loss * 0.02f;
        if (sp->bytes) {
            p->inflight -= sp->bytes <= p->inflight ? sp->bytes : p->inflight;
            if (p->cwnd < p->ssthresh) p->cwnd += sp->bytes;
            else p->cwnd += (float)UUDP_MTU * sp->bytes / p->cwnd;
            if (p->cwnd > 4e6f) p->cwnd = 4e6f;
        }
        for (k = 0; k < sp->nrefs; k++) {
            uu_out *m = uu_out_find(p, sp->refs[k].serial);
            uint16_t f = sp->refs[k].frag;
            if (m && m->state[f] != 2) {
                m->state[f] = 2;
                if (++m->acked == m->count) uu_out_done(p, m);
            }
        }
    }
    if (!p->acked_any || high > p->acked_high) p->acked_high = high;
    p->acked_any = 1;
    /* three or more packets newer than this one arrived: it is gone */
    if (p->acked_high < 3) return;
    lo = p->tx_ctr > UU_SENT ? p->tx_ctr - UU_SENT : 0;
    for (c = lo; c <= p->acked_high - 3; c++) {
        uu_sentpkt *sp = &p->sent[c % UU_SENT];
        if (sp->live && sp->counter == c) {
            if (sp->nrefs) uu_congestion(p, c);
            uu_lost(p, sp);
        }
    }
}

/* ---- frames ----------------------------------------------------------- */
/* returns 0 if the peer was dropped. *ackable cleared if a fragment was refused */
static int uu_frames(uu_sock *s, uu_peer *p, const uint8_t *d, int n, const uudp_addr *from,
                     int *eliciting, int *ackable) {
    uu_rd r;
    r.p = d; r.end = d + n; r.bad = 0;
    while (r.p < r.end && !r.bad) {
        int type = (int)uu_rn(&r, 1);
        if (type != F_ACK) *eliciting = 1;
        if (type == F_ACK) {
            uint64_t high = uu_rn(&r, 8);
            uint32_t bits = (uint32_t)uu_rn(&r, 4), delay = (uint32_t)uu_rn(&r, 2);
            if (!r.bad && !p->replay) uu_on_ack(s, p, high, bits, delay);
        } else if (type == F_PING) {
        } else if (type == F_MSG) {
            int chmode = (int)uu_rn(&r, 1);
            uint32_t id = (uint32_t)uu_rn(&r, 4);
            uint16_t idx = (uint16_t)uu_rn(&r, 2), count = (uint16_t)uu_rn(&r, 2);
            uint16_t len = (uint16_t)uu_rn(&r, 2);
            const uint8_t *q = uu_rp(&r, len);
            if (q && !uu_recv_frag(s, p, chmode, id, idx, count, q, len)) *ackable = 0;
        } else if (type == F_CLOSE) {
            int reason = (int)uu_rn(&r, 1);
            uu_peer_drop(s, p, reason == UUDP_KICKED ? UUDP_KICKED : UUDP_BYE, 1);
            return 0;
        } else if (type == F_PATH_CH) {
            uu_r(&r, p->pathre, 8);
            if (!r.bad && from) { p->want_pathre = 1; p->pathre_to = *from; }
        } else if (type == F_PATH_RE) {
            uint8_t data[8];
            uu_r(&r, data, 8);
            if (!r.bad && from && p->path_pending && uu_addr_eq(from, &p->path_new) &&
                !memcmp(data, p->path_data, 8)) {
                char text[64];
                p->addr = *from; p->path_pending = 0;
                p->rtt_valid = 0; p->cwnd = 16 * UUDP_MTU; p->ssthresh = 1e9f;
                uu_addr_str(from, text, sizeof text);
                uu_event(s, UUDP_EV_PATH, p->handle, 0, 0, text);
            }
        } else if (type == F_TS_REQ) {
            p->ts_t0 = uu_rn(&r, 8); p->ts_t1 = s->now; p->want_tsresp = !r.bad;
        } else if (type == F_TS_RESP) {
            uint64_t t0 = uu_rn(&r, 8), t1 = uu_rn(&r, 8), t2 = uu_rn(&r, 8), t3 = s->now;
            if (!r.bad && !p->replay && t3 >= t0) {
                p->off[p->offpos] = ((int64_t)(t1 - t0) + (int64_t)(t2 - t3)) / 2;
                p->off_rtt[p->offpos] = (uint32_t)((t3 - t0) - (t2 - t1));
                p->offpos = (p->offpos + 1) % 8;
                if (p->noff < 8) p->noff++;
            }
        } else break;
    }
    return 1;
}

static int uu_replay_seen(const uu_peer *p, uint64_t c) {
    if (!p->rx_any || c > p->rx_high) return 0;
    if (p->rx_high - c >= UU_REPLAY - 64) return 1;
    return (int)(p->rx_bits[(c / 64) % (UU_REPLAY / 64)] >> (c % 64) & 1);
}
static void uu_replay_mark(uu_peer *p, uint64_t c) {   /* RFC 6479 ring */
    if (!p->rx_any || c > p->rx_high) {
        uint64_t cur = p->rx_any ? p->rx_high / 64 : 0, top = c / 64, i, diff = top - cur;
        if (diff > UU_REPLAY / 64) diff = UU_REPLAY / 64;
        for (i = 1; i <= diff; i++) p->rx_bits[(cur + i) % (UU_REPLAY / 64)] = 0;
        p->rx_high = c; p->rx_any = 1;
    }
    p->rx_bits[(c / 64) % (UU_REPLAY / 64)] |= 1ull << (c % 64);
}
static void uu_ack_mark(uu_sock *s, uu_peer *p, uint64_t c, int eliciting) {
    if (!p->ack_any) { p->ack_any = 1; p->ack_high = c; p->ack_bits = 0; p->ack_time = s->now; }
    else if (c > p->ack_high) {
        uint64_t d = c - p->ack_high;
        p->ack_bits = d > 32 ? 0 : (uint32_t)((((uint64_t)p->ack_bits << 1 | 1) << (d - 1)) & 0xffffffffu);
        p->ack_high = c; p->ack_time = s->now;
    } else if (c < p->ack_high && p->ack_high - c <= 32) {
        p->ack_bits |= 1u << (p->ack_high - c - 1);
    }
    if (eliciting) p->ack_pending++;
}

static void uu_on_data(uu_sock *s, void *h, const uudp_addr *from, const uint8_t *pkt, int len) {
    uint8_t plain[UUDP_MTU], key[32];
    uu_rd r;
    uu_peer *p = 0;
    uint32_t cid;
    uint64_t ctr;
    uint8_t epoch;
    int i, n, which, eliciting = 0, ackable = 1, moved, newest;

    if (len < UU_HDR + 16 || len > UUDP_MTU) return;
    r.p = pkt + 1; r.end = pkt + len; r.bad = 0;
    epoch = (uint8_t)uu_rn(&r, 1);
    cid = (uint32_t)uu_rn(&r, 4);
    ctr = uu_rn(&r, 8);
    for (i = 0; i < UUDP_MAX_PEERS; i++) {
        uu_peer *q = s->peers[i];
        if (q && !q->replay && q->cid_local == cid &&
            (q->state == ST_UP || (q->state == ST_RESPONDING && q->hs.ik))) { p = q; break; }
    }
    if (!p || uu_replay_seen(p, ctr)) return;

    if (epoch == p->rx_epoch) { memcpy(key, p->rx_key, 32); which = 0; }
    else if (epoch == (uint8_t)(p->rx_epoch + 1)) { memcpy(key, p->rx_key, 32); uu_rekey(key); which = 1; }
    else if (p->has_prev && epoch == (uint8_t)(p->rx_epoch - 1)) { memcpy(key, p->rx_prev, 32); which = 2; }
    else return;
    n = uu_open(plain, key, ctr, pkt, UU_HDR, pkt + UU_HDR, (size_t)(len - UU_HDR));
    if (n < 0) { crypto_wipe(key, 32); return; }
    if (which == 1) {
        memcpy(p->rx_prev, p->rx_key, 32); memcpy(p->rx_key, key, 32);
        p->rx_epoch = epoch; p->has_prev = 1;
    }
    crypto_wipe(key, 32);

    newest = !p->rx_any || ctr > p->rx_high;
    uu_replay_mark(p, ctr);
    p->bytes_recv += (uint64_t)len;
    p->last_recv = s->now;

    if (p->state == ST_RESPONDING) {          /* IK: key confirmation */
        p->addr = *from; p->h = h == s->h ? 0 : h;
        uu_establish(s, p);
    }
    moved = !uu_addr_eq(from, &p->addr);
    if (moved && newest) {                    /* validate before switching */
        if (!p->path_pending || !uu_addr_eq(from, &p->path_new)) {
            p->path_new = *from; uudp_random(p->path_data, 8);
            p->path_pending = 1; p->path_sent = 0;
        }
        if (!p->path_sent || s->now - p->path_sent >= 200) {
            uint8_t ch[9];
            ch[0] = F_PATH_CH; memcpy(ch + 1, p->path_data, 8);
            uu_emit(s, p, from, ch, 9);
            p->path_sent = s->now;
        }
    }
    if (s->record) s->record(s->record_ud, p->handle, 0, s->now, plain, n);
    if (!uu_frames(s, p, plain, n, from, &eliciting, &ackable)) return;
    if (ackable) uu_ack_mark(s, p, ctr, eliciting);
    if (p->want_pathre) {
        uint8_t re[9];
        re[0] = F_PATH_RE; memcpy(re + 1, p->pathre, 8);
        uu_emit(s, p, &p->pathre_to, re, 9);
        p->want_pathre = 0;
    }
    if (p->ack_pending >= 16) uu_flush(s, p);
}

static void uu_peer_drop(uu_sock *s, uu_peer *p, int reason, int notify) {
    int i, slot = p->handle & 63;
    if (notify) uu_event(s, UUDP_EV_DISCONNECTED, p->handle, reason, 0, 0);
    for (i = 0; i < UU_OUT; i++) uu_out_free(p->out[i]);
    while (p->uq) { uu_out *m = p->uq; p->uq = m->next; uu_out_free(m); }
    while (p->parts) uu_part_free(p, p->parts);
    if (p->bday) {
        for (i = 0; i < UU_BDAY_SOCKS; i++)
            if (p->bday[i]) {
                if (p->bday[i] == p->h) p->h = 0;
                s->t.close(s->t.ctx, p->bday[i]);
            }
        uu_free(p->bday);
    }
    if (p->h) s->t.close(s->t.ctx, p->h);
    uu_free(p->sent);
    crypto_wipe(p, sizeof *p);
    uu_free(p);
    s->peers[slot] = 0;
}

/* ---- invite tokens: ver 4 | ip 32 | port 16 | key 40 | chk 8 = 100 bits */
static const char uu_b32[] = "0123456789ABCDEFGHJKMNPQRSTVWXYZ";
#define UU_TOK_DIRECT 0
#define UU_TOK_HARD   2

static void uu_putbits(uint8_t *b, int *pos, uint64_t v, int n) {
    while (n--) {
        if (v >> n & 1) b[*pos / 8] |= (uint8_t)(0x80 >> (*pos % 8));
        (*pos)++;
    }
}
static uint64_t uu_getbits(const uint8_t *b, int *pos, int n) {
    uint64_t v = 0;
    while (n--) { v = v << 1 | (uint64_t)(b[*pos / 8] >> (7 - *pos % 8) & 1); (*pos)++; }
    return v;
}
static void uu_token_make(char out[25], int ver, const uudp_addr *a, const uint8_t fp[5]) {
    uint8_t b[13] = {0}, chk;
    int pos = 0, i, o = 0;
    uu_putbits(b, &pos, (uint64_t)ver, 4);
    for (i = 0; i < 4; i++) uu_putbits(b, &pos, a->ip[i], 8);
    uu_putbits(b, &pos, a->port, 16);
    for (i = 0; i < 5; i++) uu_putbits(b, &pos, fp[i], 8);
    crypto_blake2b(&chk, 1, b, 12);
    uu_putbits(b, &pos, chk, 8);
    for (pos = 0, i = 0; i < 20; i++) {
        if (i && i % 4 == 0) out[o++] = '-';
        out[o++] = uu_b32[uu_getbits(b, &pos, 5)];
    }
    out[o] = 0;
}
static int uu_token_parse(const char *s, int *ver, uudp_addr *a, uint8_t fp[5]) {
    uint8_t b[13] = {0}, chk, got, ip[4];
    int pos = 0, n = 0, i, port;
    for (; *s; s++) {
        int c = (unsigned char)*s, v;
        const char *q;
        if (c == '-' || c == ' ' || c == '\n' || c == '\r' || c == '\t') continue;
        if (c >= 'a' && c <= 'z') c -= 32;
        if (c == 'O') c = '0';
        if (c == 'I' || c == 'L') c = '1';
        q = c ? strchr(uu_b32, c) : 0;
        if (!q || n >= 20) return UUDP_ERR;
        v = (int)(q - uu_b32);
        uu_putbits(b, &pos, (uint64_t)v, 5);
        n++;
    }
    if (n != 20) return UUDP_ERR;
    pos = 92; got = (uint8_t)uu_getbits(b, &pos, 8);
    { uint8_t t[13]; memcpy(t, b, 13); t[11] &= 0xF0; t[12] = 0; crypto_blake2b(&chk, 1, t, 12); }
    if (chk != got) return UUDP_ERR;
    pos = 0;
    *ver = (int)uu_getbits(b, &pos, 4);
    for (i = 0; i < 4; i++) ip[i] = (uint8_t)uu_getbits(b, &pos, 8);
    port = (int)uu_getbits(b, &pos, 16);
    for (i = 0; i < 5; i++) fp[i] = (uint8_t)uu_getbits(b, &pos, 8);
    uu_addr_v4(a, ip, (uint16_t)port);
    return (*ver == UU_TOK_DIRECT || *ver == UU_TOK_HARD) ? UUDP_OK : UUDP_ERR;
}

/* ---- port mapping: PCP, NAT-PMP, UPnP-IGD ------------------------------ */
enum { PM_IDLE = 0, PM_PMP, PM_SSDP, PM_HTTP, PM_DONE, PM_FAILED };

static void uu_pm_close_tcp(uu_portmap *m) {
    if (m->tcp_open) { uu_closefd(m->tcp); m->tcp_open = 0; }
}
static void uu_pm_send_pmp(uu_sock *s, uint32_t lifetime) {
    uu_portmap *m = &s->pm;
    uint8_t pcp[60] = {0}, pmp[12] = {0}, ext[2] = {0, 0};
    uudp_addr local;
    int i;
    if (!m->pmp || !uu_local_ip(&m->gw, &local)) return;
    pcp[0] = 2; pcp[1] = 1;                       /* version 2, MAP */
    for (i = 0; i < 4; i++) pcp[4 + i] = (uint8_t)(lifetime >> (24 - 8 * i));
    pcp[18] = pcp[19] = 0xff; memcpy(pcp + 20, local.ip, 4);
    memcpy(pcp + 24, m->nonce, 12);
    pcp[36] = 17;                                 /* UDP */
    pcp[40] = (uint8_t)(s->port >> 8); pcp[41] = (uint8_t)s->port;
    pcp[42] = pcp[40]; pcp[43] = pcp[41];
    pcp[54] = pcp[55] = 0xff;
    if (m->proto != 2) uu_udp_send(m->pmp, &m->gw, pcp, 60);
    pmp[1] = 1;                                   /* NAT-PMP map UDP */
    pmp[4] = (uint8_t)(s->port >> 8); pmp[5] = (uint8_t)s->port;
    if (lifetime) { pmp[6] = pmp[4]; pmp[7] = pmp[5]; }
    for (i = 0; i < 4; i++) pmp[8 + i] = (uint8_t)(lifetime >> (24 - 8 * i));
    if (m->proto != 1) {
        uu_udp_send(m->pmp, &m->gw, ext, 2);
        uu_udp_send(m->pmp, &m->gw, pmp, 12);
    }
}
static void uu_pm_success(uu_sock *s, const uint8_t ip[4], uint16_t port, int proto, uint32_t life) {
    uu_portmap *m = &s->pm;
    if (m->have_mapped && m->proto != proto) return;       /* first protocol to answer wins */
    uu_addr_v4(&m->mapped, ip, port);
    m->have_mapped = 1; m->proto = proto; m->state = PM_DONE;
    if (life < 120) life = 120;
    m->renew = s->now + (uint64_t)life * 500;
    uu_log("uudp: port mapping via %s, external port %u",
           proto == 1 ? "PCP" : proto == 2 ? "NAT-PMP" : "UPnP", port);
}
static void uu_pm_recv_pmp(uu_sock *s) {
    uu_portmap *m = &s->pm;
    uint8_t b[128];
    uudp_addr from;
    int n;
    while (m->pmp && (n = uu_udp_recv(m->pmp, &from, b, sizeof b)) >= 0) {
        if (!uu_addr_eq(&from, &m->gw)) continue;
        if (n >= 60 && b[0] == 2 && b[1] == 0x81 && !b[3] && !memcmp(b + 24, m->nonce, 12)) {
            uint32_t life = (uint32_t)b[4] << 24 | (uint32_t)b[5] << 16 | (uint32_t)b[6] << 8 | b[7];
            if (life) uu_pm_success(s, b + 56, (uint16_t)(b[42] << 8 | b[43]), 1, life);
        } else if (n >= 12 && b[0] == 0 && b[1] == 128 && !b[2] && !b[3]) {
            memcpy(m->extip, b + 8, 4); m->have_extip = 1;
        } else if (n >= 16 && b[0] == 0 && b[1] == 129 && !b[2] && !b[3] && m->have_extip) {
            uint32_t life = (uint32_t)b[12] << 24 | (uint32_t)b[13] << 16 | (uint32_t)b[14] << 8 | b[15];
            if (life) uu_pm_success(s, m->extip, (uint16_t)(b[10] << 8 | b[11]), 2, life);
        }
    }
}

/* UPnP: one small HTTP/1.1 exchange at a time, non-blocking */
static void uu_http_start(uu_sock *s, const char *method, const char *path,
                          const char *action, const char *body) {
    uu_portmap *m = &s->pm;
    char host[64], soap[256] = "";
    struct sockaddr_storage ss;
    socklen_t sl;
    uu_pm_close_tcp(m);
    uu_addr_str(&m->igd, host, sizeof host);
    if (action) snprintf(soap, sizeof soap, "SOAPAction: \"%s#%s\"\r\n", m->service, action);
    m->req_len = snprintf(m->req, sizeof m->req,
        "%s %s HTTP/1.1\r\nHost: %s\r\nConnection: close\r\n"
        "Content-Type: text/xml; charset=\"utf-8\"\r\n%sContent-Length: %u\r\n\r\n%s",
        method, path, host, soap, (unsigned)strlen(body), body);
    if (m->req_len <= 0 || m->req_len >= (int)sizeof m->req) { m->state = PM_FAILED; return; }
    m->tcp = socket(AF_INET, SOCK_STREAM, 0);
    if (m->tcp == UU_BADFD) { m->state = PM_FAILED; return; }
#ifndef _WIN32
    if (m->tcp >= FD_SETSIZE) { uu_closefd(m->tcp); m->state = PM_FAILED; return; }
#endif
    m->tcp_open = 1;
    uu_nonblock(m->tcp);
    sl = uu_to_sa(&m->igd, &ss, 0);
    connect(m->tcp, (struct sockaddr *)&ss, sl);
    m->sent_off = 0; m->resp_len = 0;
    m->deadline = s->now + 3000;
    m->state = PM_HTTP;
}
static void uu_soap(uu_sock *s, const char *action, const char *args) {
    char body[1200];
    snprintf(body, sizeof body,
        "<?xml version=\"1.0\"?><s:Envelope xmlns:s=\"http://schemas.xmlsoap.org/soap/envelope/\" "
        "s:encodingStyle=\"http://schemas.xmlsoap.org/soap/encoding/\"><s:Body>"
        "<u:%s xmlns:u=\"%s\">%s</u:%s></s:Body></s:Envelope>",
        action, s->pm.service, args, action);
    uu_http_start(s, "POST", s->pm.ctl_path, action, body);
}
static void uu_upnp_map(uu_sock *s) {
    char args[600], ip[32];
    uu_addr_str(&s->pm.local, ip, sizeof ip);
    *strchr(ip, ':') = 0;
    snprintf(args, sizeof args,
        "<NewRemoteHost></NewRemoteHost><NewExternalPort>%u</NewExternalPort>"
        "<NewProtocol>UDP</NewProtocol><NewInternalPort>%u</NewInternalPort>"
        "<NewInternalClient>%s</NewInternalClient><NewEnabled>1</NewEnabled>"
        "<NewPortMappingDescription>uudp</NewPortMappingDescription>"
        "<NewLeaseDuration>7200</NewLeaseDuration>", s->port, s->port, ip);
    uu_soap(s, "AddPortMapping", args);
}
static int uu_xml_value(const char *xml, const char *tag, char *out, int cap) {
    char open[64];
    const char *a, *b;
    snprintf(open, sizeof open, "<%s>", tag);
    a = strstr(xml, open);
    if (!a) return 0;
    a += strlen(open);
    b = strchr(a, '<');
    if (!b || b - a >= cap) return 0;
    memcpy(out, a, (size_t)(b - a)); out[b - a] = 0;
    return 1;
}
static void uu_http_done(uu_sock *s) {
    uu_portmap *m = &s->pm;
    int ok;
    uu_pm_close_tcp(m);
    m->resp[m->resp_len] = 0;
    ok = !strncmp(m->resp, "HTTP/1.", 7) && !strncmp(m->resp + 9, "200", 3);
    if (!ok) { m->state = PM_FAILED; return; }
    if (m->step == 0) {                                     /* device description */
        const char *p = strstr(m->resp, "WANIPConnection:1");
        if (!p) p = strstr(m->resp, "WANIPConnection:2");
        if (!p) p = strstr(m->resp, "WANPPPConnection:1");
        if (!p) { m->state = PM_FAILED; return; }
        {
            const char *a = p;
            int n = 0;
            while (a > m->resp && a[-1] != '>') a--;
            while (a[n] && a[n] != '<' && n < (int)sizeof m->service - 1) n++;
            memcpy(m->service, a, (size_t)n); m->service[n] = 0;
        }
        {
            char url[256];
            const char *path = url;
            if (!uu_xml_value(p, "controlURL", url, sizeof url)) { m->state = PM_FAILED; return; }
            if (!strncmp(url, "http://", 7)) { path = strchr(url + 7, '/'); if (!path) { m->state = PM_FAILED; return; } }
            snprintf(m->ctl_path, sizeof m->ctl_path, "%s%.250s", *path == '/' ? "" : "/", path);
        }
        m->step = 1; uu_soap(s, "GetExternalIPAddress", "");
    } else if (m->step == 1) {
        char ip[64];
        unsigned a, b, c, d;
        if (!uu_xml_value(m->resp, "NewExternalIPAddress", ip, sizeof ip) ||
            sscanf(ip, "%u.%u.%u.%u", &a, &b, &c, &d) != 4) { m->state = PM_FAILED; return; }
        m->extip[0] = (uint8_t)a; m->extip[1] = (uint8_t)b;
        m->extip[2] = (uint8_t)c; m->extip[3] = (uint8_t)d;
        m->step = 2; uu_upnp_map(s);
    } else {
        uu_pm_success(s, m->extip, s->port, 3, 7200);
    }
}
static void uu_http_pump(uu_sock *s) {
    uu_portmap *m = &s->pm;
    fd_set rd, wr;
    struct timeval tv = {0, 0};
    if (s->now > m->deadline) { uu_pm_close_tcp(m); m->state = PM_FAILED; return; }
    FD_ZERO(&rd); FD_ZERO(&wr); FD_SET(m->tcp, &rd);
    if (m->sent_off < m->req_len) FD_SET(m->tcp, &wr);
    if (select((int)m->tcp + 1, &rd, &wr, 0, &tv) <= 0) return;
    if (m->sent_off < m->req_len && FD_ISSET(m->tcp, &wr)) {
        int k = (int)send(m->tcp, m->req + m->sent_off, m->req_len - m->sent_off,
#ifdef MSG_NOSIGNAL
                          MSG_NOSIGNAL
#else
                          0
#endif
                          );
        if (k <= 0) { uu_pm_close_tcp(m); m->state = PM_FAILED; return; }
        m->sent_off += k;
    }
    if (FD_ISSET(m->tcp, &rd)) {
        int room = (int)sizeof m->resp - 1 - m->resp_len;
        int k = room ? (int)recv(m->tcp, m->resp + m->resp_len, room, 0) : 0;
        if (k > 0) {
            char *body, *cl;
            m->resp_len += k; m->resp[m->resp_len] = 0;
            body = strstr(m->resp, "\r\n\r\n");
            cl = strstr(m->resp, "Content-Length:");
            if (!cl) cl = strstr(m->resp, "CONTENT-LENGTH:");
            if (!cl) cl = strstr(m->resp, "content-length:");
            if (body && cl && cl < body && (int)strtol(cl + 15, 0, 10) <= m->resp_len - (int)(body + 4 - m->resp))
                uu_http_done(s);
        } else uu_http_done(s);
    }
}
static void uu_ssdp_start(uu_sock *s) {
    uu_portmap *m = &s->pm;
    static const char q[] =
        "M-SEARCH * HTTP/1.1\r\nHOST: 239.255.255.250:1900\r\nMAN: \"ssdp:discover\"\r\nMX: 1\r\n"
        "ST: urn:schemas-upnp-org:device:InternetGatewayDevice:1\r\n\r\n";
    uudp_addr mc;
    static const uint8_t ip[4] = {239, 255, 255, 250};
    uu_addr_v4(&mc, ip, 1900);
    if (!m->ssdp) m->ssdp = uu_udp_open(0, "0", 0);
    if (!m->ssdp) { m->state = PM_FAILED; return; }
    uu_udp_send(m->ssdp, &mc, q, (int)sizeof q - 1);
    m->state = PM_SSDP; m->deadline = s->now + 2500;
}
static void uu_ssdp_pump(uu_sock *s) {
    uu_portmap *m = &s->pm;
    char b[1500], *loc, *p;
    uudp_addr from;
    int n;
    while ((n = uu_udp_recv(m->ssdp, &from, b, sizeof b - 1)) >= 0) {
        unsigned a, bb, c, d, port = 80;
        uudp_addr igd;
        uint8_t ip[4];
        char path[256] = "/";
        b[n] = 0;
        for (p = b; *p && p < b + n; p++)
            if ((p[0] | 32) == 'l' && (p == b || p[-1] == '\n')) break;
        if (!*p) continue;
        loc = strstr(p, "http://");
        if (!loc) continue;
        loc += 7;
        if (sscanf(loc, "%u.%u.%u.%u:%u", &a, &bb, &c, &d, &port) < 4) continue;
        ip[0] = (uint8_t)a; ip[1] = (uint8_t)bb; ip[2] = (uint8_t)c; ip[3] = (uint8_t)d;
        uu_addr_v4(&igd, ip, (uint16_t)port);
        /* only talk to the LAN device that answered, never a third party */
        if (!uu_addr_private(&from) || memcmp(from.ip, ip, 4)) continue;
        p = strchr(loc, '/');
        if (p) sscanf(p, "%255[^\r\n ]", path);
        m->igd = igd;
        if (!uu_local_ip(&igd, &m->local)) continue;
        m->step = 0;
        uu_http_start(s, "GET", path, 0, "");
        return;
    }
    if (s->now > m->deadline) m->state = PM_FAILED;
}
static void uu_pm_start(uu_sock *s) {
    uu_portmap *m = &s->pm;
    if (s->cfg.no_portmap || s->cfg.transport || s->cfg.ipv6) { m->state = PM_FAILED; return; }
    uudp_random(m->nonce, 12);
    m->state = PM_PMP; m->tries = 0; m->next = s->now; m->proto = 0;
    if (uu_gateway(&m->gw)) m->pmp = uu_udp_open(0, "0", 0);
    if (!m->pmp) uu_ssdp_start(s);
}
static void uu_pm_update(uu_sock *s) {
    uu_portmap *m = &s->pm;
    if (m->state == PM_PMP || m->state == PM_DONE) uu_pm_recv_pmp(s);
    if (m->state == PM_PMP && s->now >= m->next) {
        if (m->tries++ >= 3) uu_ssdp_start(s);
        else { uu_pm_send_pmp(s, 7200); m->next = s->now + (250u << m->tries); }
    } else if (m->state == PM_SSDP) uu_ssdp_pump(s);
    else if (m->state == PM_HTTP) uu_http_pump(s);
    else if (m->state == PM_DONE && s->now >= m->renew) {
        m->renew = s->now + 60000;
        if (m->proto == 3) { m->step = 2; uu_upnp_map(s); }
        else uu_pm_send_pmp(s, 7200);
    }
}
static void uu_pm_stop(uu_sock *s) {           /* best effort removal, may wait 0.5 s */
    uu_portmap *m = &s->pm;
    if (m->have_mapped && (m->proto == 1 || m->proto == 2)) uu_pm_send_pmp(s, 0);
    if (m->have_mapped && m->proto == 3) {
        char args[256];
        int i;
        snprintf(args, sizeof args, "<NewRemoteHost></NewRemoteHost><NewExternalPort>%u</NewExternalPort>"
                 "<NewProtocol>UDP</NewProtocol>", s->port);
        m->step = 2;
        uu_soap(s, "DeletePortMapping", args);
        for (i = 0; i < 50 && m->state == PM_HTTP && m->sent_off < m->req_len; i++) {
            struct timeval tv = {0, 10000};
            fd_set wr;
            FD_ZERO(&wr); FD_SET(m->tcp, &wr);
            select((int)m->tcp + 1, 0, &wr, 0, &tv);
            uu_http_pump(s);
        }
    }
    uu_pm_close_tcp(m);
    uu_udp_close(m->pmp); uu_udp_close(m->ssdp);
    m->pmp = m->ssdp = 0;
}

/* ---- STUN discovery (RFC 8489 binding) --------------------------------- */
static void uu_stun_send(uu_sock *s, int i) {
    uint8_t q[20] = {0, 1, 0, 0, 0x21, 0x12, 0xA4, 0x42};
    memcpy(q + 8, s->txid[i], 12);
    uu_rawsend(s, 0, &s->stun[i], q, 20);
}
static void uu_stun_recv(uu_sock *s, const uudp_addr *from, const uint8_t *b, int n) {
    int i, off = 20;
    if (n < 20 || b[0] != 1 || b[1] != 1) return;
    for (i = 0; i < s->nstun; i++)
        if (uu_addr_eq(from, &s->stun[i]) && !memcmp(b + 8, s->txid[i], 12)) break;
    if (i == s->nstun) return;
    while (off + 4 <= n) {
        int type = b[off] << 8 | b[off + 1], len = b[off + 2] << 8 | b[off + 3];
        if (off + 4 + len > n) break;
        if (type == 0x0020 && len >= 8 && b[off + 5] == 1) {
            uint8_t ip[4];
            uint16_t port = (uint16_t)((b[off + 6] << 8 | b[off + 7]) ^ 0x2112);
            int k;
            static const uint8_t magic[4] = {0x21, 0x12, 0xA4, 0x42};
            for (k = 0; k < 4; k++) ip[k] = b[off + 8 + k] ^ magic[k];
            uu_addr_v4(&s->mapped[i], ip, port);
            s->got[i] = 1; s->tries[i] = 0;
            s->stun_next[i] = s->now + 15000;            /* keepalive */
            uudp_random(s->txid[i], 12);
            return;
        }
        off += 4 + ((len + 3) & ~3);
    }
}
static void uu_discover(uu_sock *s) {
    static const char *def[2] = { "stun.l.google.com:19302", "stun.cloudflare.com:3478" };
    int i;
    if (s->disc) return;
    s->disc = 1; s->disc_start_set = 0;
    for (i = 0; i < 2; i++) {
        const char *h = s->cfg.stun[i] ? s->cfg.stun[i] : def[i];
        if (*h && uu_resolve(h, &s->stun[s->nstun], 0) == UUDP_OK) {
            uudp_random(s->txid[s->nstun], 12);
            s->nstun++;
        }
    }
}
static int uu_is_hard(const uu_sock *s) {
    return s->got[0] && s->got[1] && s->mapped[0].port != s->mapped[1].port &&
           !uu_addr_eq(&s->stun[0], &s->stun[1]);
}
static void uu_disc_update(uu_sock *s) {
    int i, pending = 0;
    uint64_t age;
    if (!s->disc) return;
    if (!s->disc_start_set) { s->disc_start = s->now; s->disc_start_set = 1; uu_pm_start(s); }
    uu_pm_update(s);
    for (i = 0; i < s->nstun; i++) {
        if (s->now >= s->stun_next[i]) {
            uu_stun_send(s, i);
            s->tries[i]++;
            s->stun_next[i] = s->now + (s->tries[i] < 6 ? 250u << s->tries[i] : 15000u);
        }
        if (!s->got[i]) pending++;
    }
    age = s->now - s->disc_start;
    if (!s->has_fp || !s->disc) return;
    {   /* (re)build the token once we know enough */
        uudp_addr a;
        char tok[25];
        int hard = uu_is_hard(s), have = 0;
        int pm_busy = s->pm.state != PM_DONE && s->pm.state != PM_FAILED;
        if ((pending || pm_busy) && age < 3000) return;
        if (s->pm.have_mapped && uu_addr_public(&s->pm.mapped) &&
            (!(s->got[0] || s->got[1]) || !memcmp(s->pm.mapped.ip, s->mapped[s->got[0] ? 0 : 1].ip, 4))) {
            a = s->pm.mapped; have = 1; hard = 0;       /* router opened a port for us */
        } else if (s->got[0] || s->got[1]) {
            a = s->mapped[s->got[0] ? 0 : 1]; have = 1;
        } else if (age >= 5000 || !s->nstun) {          /* LAN only */
            uudp_addr probe;
            static const uint8_t ip[4] = {192, 0, 2, 1};
            uu_addr_v4(&probe, ip, 9);
            if (s->cfg.transport || !uu_local_ip(&probe, &a)) {
                static const uint8_t lo[4] = {127, 0, 0, 1};
                uu_addr_v4(&a, lo, 0);
            }
            a.port = s->port; have = 1;
        }
        if (!have) return;
        uu_token_make(tok, hard ? UU_TOK_HARD : UU_TOK_DIRECT, &a, s->fp);
        if (strcmp(tok, s->token)) {
            memcpy(s->token, tok, sizeof tok);
            uu_event(s, UUDP_EV_TOKEN, 0, 0, 0, tok);
        }
    }
}

/* ---- handshake --------------------------------------------------------- */
#define UU_HS1_HDR 38

static void uu_prologue(uint8_t pro[6], int ik) {
    memcpy(pro, "UUDP", 4); pro[4] = UUDP_VERSION; pro[5] = (uint8_t)ik;
}
static void uu_hs_payload(uint8_t pl[8], uint32_t cid) {
    int i;
    for (i = 0; i < 4; i++) { pl[i] = (uint8_t)(cid >> (8 * i)); pl[4 + i] = 0; /* caps */ }
}
static uint32_t uu_le32(const uint8_t *p) {
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static int uu_build_hs1(uu_sock *s, uu_peer *p) {
    uu_wr w;
    uint8_t pro[6], pl[8], zero[8] = {0}, ttag[8] = {0};
    uint8_t *lenp, *start;
    int ik = p->has_pk;
    uu_prologue(pro, ik);
    uu_hs_init(&p->hs, ik, 1, s->sk, s->pk, p->expect_pk, pro, 6);
    memset(p->hsbuf, 0, sizeof p->hsbuf);
    w.p = p->hsbuf; w.end = p->hsbuf + UUDP_MTU; w.bad = 0;
    uu_wn(&w, UU_HS1, 1); uu_wn(&w, UUDP_VERSION, 1); uu_wn(&w, (uint64_t)ik, 1); uu_wn(&w, 0, 1);
    if (p->has_fp) uu_tag(ttag, p->expect_fp);
    uu_w(&w, ttag, 8);
    uu_w(&w, p->by_token && uu_need_fp(s) ? s->tag : zero, 8);
    uu_w(&w, zero, 8); uu_w(&w, zero, 8);       /* cookie */
    lenp = w.p; uu_wn(&w, 0, 2);
    start = w.p;
    uu_hs_payload(pl, p->cid_local);
    if (uu_hs_write(&p->hs, &w, pl, 8)) return -1;
    lenp[0] = (uint8_t)(w.p - start); lenp[1] = (uint8_t)((w.p - start) >> 8);
    p->hslen = UUDP_MTU;                        /* padded: anti-amplification */
    return 0;
}

/* 1 = key acceptable */
static int uu_key_ok(uu_peer *p, const uint8_t rs[32]) {
    if (p->has_pk) return !memcmp(rs, p->expect_pk, 32);
    if (p->has_fp) {
        uint8_t fp[5];
        if (uu_fingerprint(fp, rs)) return 0;
        return !memcmp(fp, p->expect_fp, 5);
    }
    return 1;
}

static void uu_cookie(uu_sock *s, int which, const uudp_addr *a, const uint8_t *e, uint8_t out[16]) {
    uint8_t in[64] = {0};
    in[0] = a->family; in[1] = (uint8_t)a->port; in[2] = (uint8_t)(a->port >> 8);
    memcpy(in + 3, a->ip, 16); memcpy(in + 19, e, 32);
    crypto_blake2b_keyed(out, 16, s->cookie_key[which], 32, in, 51);
}
static void uu_hs_note(uu_sock *s, void *h, const uudp_addr *to, int type, int arg,
                       const uint8_t *e, const uint8_t *cookie) {
    uint8_t b[28] = {0};
    b[0] = (uint8_t)type; b[1] = UUDP_VERSION; b[2] = (uint8_t)arg;
    memcpy(b + 4, e, 8);
    if (cookie) memcpy(b + 12, cookie, 16);
    uu_rawsend(s, h, to, b, cookie ? 28 : 12);
}

static void uu_on_hs1(uu_sock *s, void *h, const uudp_addr *from, const uint8_t *b, int n) {
    const uint8_t *msg, *e, *ttag, *stag;
    static const uint8_t zero[8] = {0};
    uu_peer *p = 0, *attempt = 0;
    uu_hs hs;
    uint8_t pl[UUDP_MTU], out[256], pro[6];
    uu_wr w;
    int mlen, ik, i, half = 0, plen;
    void *ph = h == s->h ? 0 : h;

    if (n < UUDP_MTU) return;                           /* must be padded */
    mlen = b[36] | b[37] << 8;
    if (mlen < 32 || mlen > n - UU_HS1_HDR) return;
    msg = b + UU_HS1_HDR; e = msg;
    if (b[1] != UUDP_VERSION) { uu_hs_note(s, h, from, UU_VERSION, 0, e, 0); return; }
    ik = b[2];
    if (ik > 1) return;
    ttag = b + 4; stag = b + 12;
    if (memcmp(ttag, zero, 8) && (!uu_need_fp(s) || memcmp(ttag, s->tag, 8))) return;

    for (i = 0; i < UUDP_MAX_PEERS; i++) {
        uu_peer *q = s->peers[i];
        if (!q) continue;
        if (q->state != ST_CONNECTING && !q->replay && !memcmp(q->re_seen, e, 32)) {
            if (!q->initiator && q->hslen) uu_rawsend(s, ph, from, q->hsbuf, q->hslen);  /* retransmit */
            return;
        }
        if (q->state == ST_RESPONDING) half++;
        if (q->state == ST_CONNECTING) {
            uint8_t t[8];
            int match = 0;
            if (q->has_fp && memcmp(stag, zero, 8)) { uu_tag(t, q->expect_fp); match = !memcmp(t, stag, 8); }
            else { int k; for (k = 0; k < q->ncand; k++) match |= uu_addr_eq(&q->cand[k].a, from); }
            if (match) attempt = q;
        }
    }

    if (half >= 4) {                                    /* under load: demand a cookie */
        uint8_t c0[16], c1[16];
        uu_cookie(s, 0, from, e, c0); uu_cookie(s, 1, from, e, c1);
        if (memcmp(b + 20, c0, 16) && memcmp(b + 20, c1, 16)) {
            uu_hs_note(s, h, from, UU_COOKIE, 0, e, c0);
            return;
        }
    }
    if (attempt) {
        /* both sides dialled: the smaller ephemeral key stays initiator */
        if (memcmp(attempt->hsbuf + UU_HS1_HDR, e, 32) < 0) return;
        p = attempt;
    } else {
        if (s->cfg.refuse_incoming) { uu_hs_note(s, h, from, UU_REJECT, UUDP_REFUSED, e, 0); return; }
        if (half >= 16) return;
    }

    uu_prologue(pro, ik);
    uu_hs_init(&hs, ik, 0, s->sk, s->pk, 0, pro, 6);
    plen = uu_hs_read(&hs, msg, (size_t)mlen, pl);
    if (plen < 8) return;
    if (p && ik && !uu_key_ok(p, hs.rs)) { p->fail_reason = UUDP_BAD_KEY; return; }
    if (!p) {
        p = uu_peer_new(s);
        if (!p) { uu_hs_note(s, h, from, UU_REJECT, UUDP_REFUSED, e, 0); return; }
        p->born = s->now; p->born_set = 1;
    }
    p->hs = hs;
    p->initiator = 0; p->state = ST_RESPONDING;
    memcpy(p->re_seen, e, 32);
    p->cid_remote = uu_le32(pl);

    w.p = out; w.end = out + sizeof out; w.bad = 0;
    uu_wn(&w, UU_HS2, 1); uu_wn(&w, UUDP_VERSION, 1); uu_wn(&w, 0, 2);
    uu_wn(&w, p->cid_remote, 4);
    { uint8_t mine[8]; uu_hs_payload(mine, p->cid_local); uu_hs_write(&p->hs, &w, mine, 8); }
    p->hslen = (int)(w.p - out);
    memcpy(p->hsbuf, out, (size_t)p->hslen);
    if (ik) {
        memcpy(p->rpk, p->hs.rs, 32);
        uu_hs_split(&p->hs, p->tx_key, p->rx_key);
    }
    p->addr = *from; p->h = ph;
    p->path = uu_addr_private(from) ? UUDP_PATH_LAN :
              s->pm.have_mapped ? UUDP_PATH_PORTMAP :
              p->by_token || memcmp(ttag, zero, 8) ? UUDP_PATH_PUNCHED : UUDP_PATH_DIRECT;
    if (p->bday_mode == 1 || p->bday_mode == 2) p->path = UUDP_PATH_BIRTHDAY;
    p->next_hs = s->now + 500; p->hs_tries = 0;
    uu_rawsend(s, ph, from, p->hsbuf, p->hslen);
}

static uu_peer *uu_by_cid(uu_sock *s, uint32_t cid) {
    int i;
    for (i = 0; i < UUDP_MAX_PEERS; i++)
        if (s->peers[i] && s->peers[i]->cid_local == cid && !s->peers[i]->replay) return s->peers[i];
    return 0;
}

static void uu_on_hs2(uu_sock *s, void *h, const uudp_addr *from, const uint8_t *b, int n) {
    uu_peer *p;
    uu_hs hs;
    uint8_t pl[UUDP_MTU];
    int plen;
    if (n < 8 + 48 || b[1] != UUDP_VERSION) return;
    p = uu_by_cid(s, uu_le32(b + 4));
    if (!p || !p->initiator) return;
    if (p->state == ST_UP) {                            /* our HS3 got lost */
        if (!p->hs.ik && p->hslen && !memcmp(b + 8, p->re_seen, 32))
            uu_rawsend(s, p->h, from, p->hsbuf, p->hslen);
        return;
    }
    if (p->state != ST_CONNECTING) return;
    hs = p->hs;                                         /* forged packets must not damage state */
    plen = uu_hs_read(&hs, b + 8, (size_t)(n - 8), pl);
    if (plen < 8) return;
    if (!uu_key_ok(p, hs.rs)) { p->fail_reason = UUDP_BAD_KEY; return; }
    p->hs = hs;
    memcpy(p->re_seen, p->hs.re, 32);
    memcpy(p->rpk, p->hs.rs, 32);
    p->cid_remote = uu_le32(pl);
    p->hslen = 0;
    if (!p->hs.ik) {
        uu_wr w;
        uint8_t mine[8];
        w.p = p->hsbuf; w.end = p->hsbuf + 256; w.bad = 0;
        uu_wn(&w, UU_HS3, 1); uu_wn(&w, UUDP_VERSION, 1); uu_wn(&w, 0, 2);
        uu_wn(&w, p->cid_remote, 4);
        uu_hs_payload(mine, p->cid_local);
        if (uu_hs_write(&p->hs, &w, mine, 8)) return;
        p->hslen = (int)(w.p - p->hsbuf);
    }
    uu_hs_split(&p->hs, p->tx_key, p->rx_key);
    p->addr = *from; p->h = h == s->h ? 0 : h;
    {
        int i;
        p->path = uu_addr_private(from) ? UUDP_PATH_LAN :
                  s->pm.have_mapped ? UUDP_PATH_PORTMAP :
                  p->by_token ? UUDP_PATH_PUNCHED : UUDP_PATH_DIRECT;
        for (i = 0; i < p->ncand; i++)
            if (uu_addr_eq(&p->cand[i].a, from) && p->cand[i].path) p->path = p->cand[i].path;
        if (p->bday_mode == 1 || p->bday_mode == 2) p->path = UUDP_PATH_BIRTHDAY;
    }
    if (p->hslen) uu_rawsend(s, p->h, from, p->hsbuf, p->hslen);
    uu_establish(s, p);
    uu_flush(s, p);
}

static void uu_on_hs3(uu_sock *s, void *h, const uudp_addr *from, const uint8_t *b, int n) {
    uu_peer *p;
    uu_hs hs;
    uint8_t pl[UUDP_MTU];
    if (n < 8 + 64 || b[1] != UUDP_VERSION) return;
    p = uu_by_cid(s, uu_le32(b + 4));
    if (!p || p->initiator || p->state != ST_RESPONDING || p->hs.ik) return;
    hs = p->hs;
    if (uu_hs_read(&hs, b + 8, (size_t)(n - 8), pl) < 8) return;
    if (!uu_key_ok(p, hs.rs)) { uu_peer_drop(s, p, UUDP_BAD_KEY, p->by_token); return; }
    p->hs = hs;
    memcpy(p->rpk, p->hs.rs, 32);
    uu_hs_split(&p->hs, p->tx_key, p->rx_key);
    p->addr = *from; p->h = h == s->h ? 0 : h;
    p->hslen = 0;
    uu_establish(s, p);
    uu_flush(s, p);
}

static void uu_on_hsnote(uu_sock *s, const uudp_addr *from, const uint8_t *b, int n) {
    int i;
    if (n < 12) return;
    for (i = 0; i < UUDP_MAX_PEERS; i++) {
        uu_peer *p = s->peers[i];
        if (!p || p->state != ST_CONNECTING || p->replay || memcmp(p->hsbuf + UU_HS1_HDR, b + 4, 8)) continue;
        if (b[0] == UU_COOKIE && n >= 28) {
            memcpy(p->hsbuf + 20, b + 12, 16);
            uu_rawsend(s, 0, from, p->hsbuf, p->hslen);
        } else if (b[0] == UU_VERSION) uu_peer_drop(s, p, UUDP_VERSION_MISMATCH, 1);
        else if (b[0] == UU_REJECT) {
            /* a swap-code peer may simply not have pasted our code yet */
            if (!p->by_token) uu_peer_drop(s, p, UUDP_REFUSED, 1);
        }
        return;
    }
}

/* ---- punching and LAN --------------------------------------------------- */
static void uu_add_cand(uu_peer *p, const uudp_addr *a, void *h, int path) {
    int i;
    for (i = 0; i < p->ncand; i++)
        if (uu_addr_eq(&p->cand[i].a, a) && p->cand[i].h == h) return;
    if (p->ncand == UU_CAND) return;
    p->cand[p->ncand].a = *a; p->cand[p->ncand].h = h; p->cand[p->ncand].path = path;
    p->ncand++;
}
static void uu_send_punch(uu_sock *s, void *h, const uudp_addr *to, int ack, const uint8_t tag[8]) {
    uint8_t b[12] = {UU_PUNCH, UUDP_VERSION, 0, 0};
    b[2] = (uint8_t)ack;
    memcpy(b + 4, tag, 8);
    uu_rawsend(s, h, to, b, 12);
}
static void uu_on_punch(uu_sock *s, void *h, const uudp_addr *from, const uint8_t *b, int n) {
    int i, ack;
    if (n != 12 || b[1] != UUDP_VERSION) return;
    ack = b[2] & 1;
    for (i = 0; i < UUDP_MAX_PEERS; i++) {
        uu_peer *p = s->peers[i];
        uint8_t t[8];
        if (!p || p->state != ST_CONNECTING || !p->has_fp) continue;
        uu_tag(t, p->expect_fp);
        if (ack && !memcmp(b + 4, t, 8)) {                   /* our probe got through */
            uu_add_cand(p, from, h == s->h ? 0 : h, UUDP_PATH_BIRTHDAY);
            p->next_hs = s->now;
        } else if (!ack && p->bday_mode == 2 && uu_need_fp(s) && !memcmp(b + 4, s->tag, 8) &&
                   !memcmp(from->ip, p->token_addr.ip, 4)) {  /* their probe found a socket */
            uu_add_cand(p, from, h == s->h ? 0 : h, UUDP_PATH_BIRTHDAY);
            p->next_hs = s->now;
        }
    }
    if (!ack && s->has_fp && !memcmp(b + 4, s->tag, 8))
        uu_send_punch(s, h, from, 1, s->tag);
}
static void uu_lan_query(uu_sock *s, const uint8_t tag[8]) {
    uint8_t q[32] = {UU_LAN, UUDP_VERSION, 0, 0};
    uudp_addr bc;
    static const uint8_t ip[4] = {255, 255, 255, 255};
    if (tag) memcpy(q + 4, tag, 8);
    uu_addr_v4(&bc, ip, UUDP_LAN_PORT);
    uu_rawsend(s, 0, &bc, q, 32);
}
static void uu_on_lan(uu_sock *s, const uudp_addr *from, const uint8_t *b, int n) {
    static const uint8_t zero[8] = {0};
    int i;
    if (n < 12 || b[1] != UUDP_VERSION || !uu_addr_private(from) || s->cfg.no_lan) return;
    if (!(b[2] & 1)) {                                       /* query */
        uint8_t r[12] = {UU_LAN, UUDP_VERSION, 1, 0};
        if (n < 32) return;
        if (memcmp(b + 4, zero, 8)) {
            if (!uu_need_fp(s) || memcmp(b + 4, s->tag, 8)) return;
            memcpy(r + 4, s->tag, 8);
        } else if (s->cfg.refuse_incoming) return;
        uu_rawsend(s, 0, from, r, 12);
        return;
    }
    if (!memcmp(b + 4, zero, 8)) {
        char text[64];
        if (!s->scan_left && !s->scan_next) return;
        uu_addr_str(from, text, sizeof text);
        uu_event(s, UUDP_EV_LAN_FOUND, 0, 0, 0, text);
        return;
    }
    for (i = 0; i < UUDP_MAX_PEERS; i++) {
        uu_peer *p = s->peers[i];
        uint8_t t[8];
        if (!p || p->state != ST_CONNECTING || !p->has_fp) continue;
        uu_tag(t, p->expect_fp);
        if (!memcmp(b + 4, t, 8)) { uu_add_cand(p, from, 0, UUDP_PATH_LAN); p->next_hs = s->now; }
    }
}

static void uu_connecting(uu_sock *s, uu_peer *p) {
    int i;
    if (p->by_token && p->has_fp) {
        uint8_t tag[8];
        uu_tag(tag, p->expect_fp);
        if (!s->cfg.no_lan && s->now >= p->lan_next) { uu_lan_query(s, tag); p->lan_next = s->now + 500; }
        /* decide on birthday punching once we know our own NAT type */
        if (!p->bday_mode && s->disc && ((s->got[0] && s->got[1]) || s->now - p->born > 2000)) {
            int me = uu_is_hard(s) && !s->pm.have_mapped;
            if (p->hard_token && !me) p->bday_mode = 1;
            else if (!p->hard_token && me && !uu_addr_private(&p->token_addr)) {
                p->bday = (void **)uu_alloc(sizeof(void *) * UU_BDAY_SOCKS);
                p->bday_mode = p->bday ? 2 : 3;
            } else p->bday_mode = 3;                         /* not needed, or hopeless */
            p->bday_next = s->now;
            if (p->hard_token && me) p->fail_reason = UUDP_UNREACHABLE;
        }
        /* 100 probes per second; catch up at most 8 per update */
        for (i = 0; i < 8 && p->bday_mode == 1 && p->bday_sent < UU_BDAY_PROBES && s->now >= p->bday_next; i++) {
            uudp_addr a = p->token_addr;
            a.port = (uint16_t)(1024 + uu_rand32() % (65536 - 1024));
            uu_send_punch(s, 0, &a, 0, tag);
            p->bday_sent++; p->bday_next += 10;
        }
        for (i = 0; i < 8 && p->bday_mode == 2 && s->now >= p->bday_next; i++) {
            int k = p->bday_sent % UU_BDAY_SOCKS;
            if (!p->bday[k]) p->bday[k] = s->t.open(s->t.ctx, 0);
            if (p->bday[k]) uu_send_punch(s, p->bday[k], &p->token_addr, 0, tag);
            p->bday_sent++; p->bday_next += 10;
        }
    }
    if (s->now >= p->next_hs) {
        for (i = 0; i < p->ncand; i++) uu_rawsend(s, p->cand[i].h, &p->cand[i].a, p->hsbuf, p->hslen);
        p->next_hs = s->now + p->hs_interval;
        if (!p->by_token && p->hs_interval < 1000) p->hs_interval += p->hs_interval / 2;
    }
}

/* ---- socket API --------------------------------------------------------- */
int uudp_init(void) {
#ifdef _WIN32
    WSADATA w;
    if (!uu_inited && WSAStartup(MAKEWORD(2, 2), &w)) return UUDP_ERR;
#endif
    uu_inited = 1;
    return UUDP_OK;
}
void uudp_quit(void) {
    int i;
    for (i = 0; i < UUDP_MAX_SOCKETS; i++) uudp_close_socket(i);
#ifdef _WIN32
    if (uu_inited) WSACleanup();
#endif
    uu_inited = 0;
}

int uudp_socket_ex(const uudp_config *cfg) {
    uu_sock *s;
    int i;
    if (!uu_inited && uudp_init()) return UUDP_ERR;
    for (i = 0; i < UUDP_MAX_SOCKETS && uu_socks[i]; i++) {}
    if (i == UUDP_MAX_SOCKETS) return UUDP_ERR;
    s = (uu_sock *)uu_alloc(sizeof *s);
    if (!s) return UUDP_ERR;
    s->idx = i;
    if (cfg) s->cfg = *cfg;
    if (!s->cfg.max_message) s->cfg.max_message = 4u << 20;
    if (s->cfg.max_message > 64u << 20) s->cfg.max_message = 64u << 20;
    if (!s->cfg.timeout_ms) s->cfg.timeout_ms = 20000;
    if (!s->cfg.rekey_packets) s->cfg.rekey_packets = 1u << 20;
    if (!s->cfg.rekey_ms) s->cfg.rekey_ms = 600000;
    if (s->cfg.seckey) memcpy(s->sk, s->cfg.seckey, 32);
    else if (uudp_random(s->sk, 32)) goto fail;
    s->cfg.seckey = 0;
    uudp_pubkey(s->pk, s->sk);
    if (uudp_random(s->cookie_key, sizeof s->cookie_key)) goto fail;

    if (s->cfg.transport) {
        uint16_t port = (uint16_t)(s->cfg.port ? atoi(s->cfg.port) : 0);
        s->t = *s->cfg.transport;
        s->h = s->t.open(s->t.ctx, port);
        if (!s->h) goto fail;
        s->port = port;
        if (!s->cfg.no_lan) s->lan = s->t.open(s->t.ctx, UUDP_LAN_PORT);
    } else {
        uu_udp *u = uu_udp_open(s->cfg.host, s->cfg.port, s->cfg.ipv6);
        if (!u) goto fail;
        s->t = uu_udp_transport();
        s->h = u;
        s->port = (uint16_t)uu_udp_port(u);
        uu_optint(u->fd, SOL_SOCKET, SO_BROADCAST, 1);
        if (!s->cfg.no_lan) {                /* shared by every uudp process on this host */
            uu_udp *l = (uu_udp *)uu_alloc(sizeof *l);
            struct sockaddr_in a;
            if (l) {
                l->fd = socket(AF_INET, SOCK_DGRAM, 0);
                if (l->fd != UU_BADFD) {
                    uu_optint(l->fd, SOL_SOCKET, SO_REUSEADDR, 1);
#if defined(SO_REUSEPORT) && !defined(__linux__)
                    uu_optint(l->fd, SOL_SOCKET, SO_REUSEPORT, 1);
#endif
                    memset(&a, 0, sizeof a);
                    a.sin_family = AF_INET; a.sin_port = htons(UUDP_LAN_PORT);
                    if (!bind(l->fd, (struct sockaddr *)&a, sizeof a)) { uu_nonblock(l->fd); s->lan = l; }
                    else uu_closefd(l->fd);
                }
                if (!s->lan) uu_free(l);
            }
        }
    }
    s->cfg.host = s->cfg.port = 0;
    uu_socks[i] = s;
    return i;
fail:
    crypto_wipe(s, sizeof *s);
    uu_free(s);
    return UUDP_ERR;
}

int uudp_socket(const char *host, const char *port, const uint8_t seckey[32]) {
    uudp_config c;
    memset(&c, 0, sizeof c);
    c.host = host; c.port = port; c.seckey = seckey;
    return uudp_socket_ex(&c);
}

void uudp_close_socket(int sock) {
    uu_sock *s = uu_sk(sock);
    int i;
    if (!s) return;
    for (i = 0; i < UUDP_MAX_PEERS; i++)
        if (s->peers[i]) uudp_close(s->peers[i]->handle);
    uu_pm_stop(s);
    if (s->lan) s->t.close(s->t.ctx, s->lan);
    s->t.close(s->t.ctx, s->h);
    while (s->mq) { uu_msg *m = s->mq; s->mq = m->next; uu_free(m); }
    crypto_wipe(s, sizeof *s);
    uu_free(s);
    uu_socks[sock] = 0;
}

int uudp_port(int sock) { uu_sock *s = uu_sk(sock); return s ? s->port : UUDP_ERR; }
void uudp_set_record(int sock, uudp_record_fn fn, void *ud) {
    uu_sock *s = uu_sk(sock);
    if (s) { s->record = fn; s->record_ud = ud; }
}
void uudp_lan_scan(int sock) {
    uu_sock *s = uu_sk(sock);
    if (s) { s->scan_left = 3; s->scan_next = 1; }
}
int uudp_token(int sock, char *out, int cap) {
    uu_sock *s = uu_sk(sock);
    if (!s || !uu_need_fp(s)) return UUDP_ERR;
    uu_discover(s);
    if (!s->token[0]) return UUDP_AGAIN;
    if ((int)strlen(s->token) >= cap) return UUDP_TOOBIG;
    strcpy(out, s->token);
    return UUDP_OK;
}

int uudp_connect(int sock, const char *target, const uint8_t peer_pubkey[32]) {
    uu_sock *s = uu_sk(sock);
    uu_peer *p;
    uudp_addr a;
    uint8_t fp[5];
    int ver = 0, token;
    if (!s || !target) return UUDP_ERR;
    token = uu_token_parse(target, &ver, &a, fp) == UUDP_OK;
    if (!token && uu_resolve(target, &a, s->cfg.ipv6) != UUDP_OK) return UUDP_ERR;
    if (token && !uu_need_fp(s)) return UUDP_ERR;
    p = uu_peer_new(s);
    if (!p) return UUDP_ERR;
    p->state = ST_CONNECTING; p->initiator = 1;
    p->born = s->now; p->born_set = s->have_now;
    p->hs_interval = token ? 500 : 250;
    if (peer_pubkey) { p->has_pk = 1; memcpy(p->expect_pk, peer_pubkey, 32); }
    if (token) {
        p->by_token = 1; p->has_fp = 1; memcpy(p->expect_fp, fp, 5);
        p->hard_token = ver == UU_TOK_HARD;
        p->token_addr = a;
        uu_discover(s);              /* learn our own NAT type, keep the mapping alive */
    }
    uu_add_cand(p, &a, 0, 0);
    p->next_hs = 0;
    if (uu_build_hs1(s, p)) { uu_peer_drop(s, p, 0, 0); return UUDP_ERR; }
    return p->handle;
}

static void uu_close_reason(int peer, int reason) {
    uu_sock *s;
    uu_peer *p = uu_pr(peer, &s);
    if (!p) return;
    if (p->state == ST_UP && !p->replay) {
        uint8_t f[2];
        int i;
        f[0] = F_CLOSE; f[1] = (uint8_t)reason;
        for (i = 0; i < 3; i++) uu_emit(s, p, &p->addr, f, 2);
    }
    uu_peer_drop(s, p, reason, 0);
}
void uudp_close(int peer) { uu_close_reason(peer, UUDP_BYE); }
void uudp_kick(int peer) { uu_close_reason(peer, UUDP_KICKED); }

int uudp_send(int peer, const void *msg, int len, int flags) {
    uu_sock *s;
    uu_peer *p = uu_pr(peer, &s);
    int mode = flags >> 8, ch = flags & 0xff, r;
    if (!p || p->replay || len < 0 || mode > 2 || ch >= UUDP_CHANNELS || (len && !msg)) return UUDP_ERR;
    if (mode == 2 && p->state != ST_UP) return UUDP_AGAIN;
    r = uu_queue(p, msg, len, 0, 0, ch, mode, s->cfg.max_message);
    if (r >= 0 && mode == 2) uu_flush(s, p);       /* don't wait a frame for inputs */
    return r;
}
int uudp_recv_ex(int sock, int *peer, int *flags, void *buf, int cap) {
    uu_sock *s = uu_sk(sock);
    uu_msg *m;
    int n;
    if (!s) return UUDP_ERR;
    m = s->mq;
    if (!m) return UUDP_AGAIN;
    if ((int)m->len > cap) return UUDP_TOOBIG;
    n = (int)m->len;
    if (n) memcpy(buf, m + 1, (size_t)n);
    if (peer) *peer = m->peer;
    if (flags) *flags = m->flags;
    s->mq = m->next;
    if (!s->mq) s->mqtail = 0;
    s->mq_bytes -= m->len;
    uu_free(m);
    return n;
}
int uudp_recv(int sock, int *peer, void *buf, int cap) { return uudp_recv_ex(sock, peer, 0, buf, cap); }

int uudp_event(int sock, uudp_event_t *ev) {
    uu_sock *s = uu_sk(sock);
    if (!s || !s->ev_count) return 0;
    *ev = s->ev[s->ev_head];
    s->ev_head = (s->ev_head + 1) % UU_EVQ;
    s->ev_count--;
    return 1;
}

static void uu_pump(uu_sock *s, void *h) {
    uint8_t b[2048];
    uudp_addr from;
    int n, k;
    for (k = 0; k < 1024; k++) {
        n = s->t.recv(s->t.ctx, h, &from, b, sizeof b);
        if (n < 0) break;
        if (h == s->lan) {
            if (n > 0 && b[0] == UU_LAN) uu_on_lan(s, &from, b, n);
            continue;
        }
        if (n < 2) continue;
        switch (b[0]) {
        case UU_DATA:    uu_on_data(s, h, &from, b, n); break;
        case UU_HS1:     uu_on_hs1(s, h, &from, b, n); break;
        case UU_HS2:     uu_on_hs2(s, h, &from, b, n); break;
        case UU_HS3:     uu_on_hs3(s, h, &from, b, n); break;
        case UU_PUNCH:   uu_on_punch(s, h, &from, b, n); break;
        case UU_LAN:     uu_on_lan(s, &from, b, n); break;
        case UU_COOKIE: case UU_VERSION: case UU_REJECT: uu_on_hsnote(s, &from, b, n); break;
        case 0x01:       uu_stun_recv(s, &from, b, n); break;
        default: break;
        }
    }
}

static void uu_peer_update(uu_sock *s, uu_peer *p) {
    uint64_t c;
    if (p->replay) return;
    if (!p->born_set) { p->born = s->now; p->born_set = 1; }
    if (p->state != ST_UP) {
        uint64_t limit = s->cfg.connect_ms ? s->cfg.connect_ms : p->by_token ? 60000 : 10000;
        if (s->now - p->born > limit) {
            uu_peer_drop(s, p, p->fail_reason ? p->fail_reason : p->by_token ? UUDP_UNREACHABLE : UUDP_TIMEOUT,
                         p->initiator || p->by_token);
            return;
        }
        if (p->state == ST_CONNECTING) uu_connecting(s, p);
        else if (s->now >= p->next_hs && p->hs_tries < 10) {
            uu_rawsend(s, p->h, &p->addr, p->hsbuf, p->hslen);
            p->next_hs = s->now + 500; p->hs_tries++;
        }
        return;
    }
    if (s->now - p->last_recv > s->cfg.timeout_ms) { uu_peer_drop(s, p, UUDP_TIMEOUT, 1); return; }
    /* retransmission timeout */
    c = p->tx_ctr > UU_SENT ? p->tx_ctr - UU_SENT : 0;
    for (; c < p->tx_ctr; c++) {
        uu_sentpkt *sp = &p->sent[c % UU_SENT];
        if (!sp->live || sp->counter != c) continue;
        if (s->now - sp->sent_at < uu_rto(p)) break;       /* sent in order */
        if (sp->nrefs) {
            uu_congestion(p, c);
            if (p->rto_shift < 4 && c + 1 >= p->recovery_ctr) p->rto_shift++;
        }
        uu_lost(p, sp);
    }
    if (s->now - p->last_send >= 5000) p->want_ping = 1;
    {
        uu_part *x, *n;
        for (x = p->parts; x; x = n) {                     /* reassembly timeouts */
            n = x->next;
            if (x->complete) continue;
            if ((x->chmode >> 4) == 2) { if (s->now - x->touched > 1000) uu_part_free(p, x); }
            else if (s->now - x->touched > 120000) { uu_peer_drop(s, p, UUDP_PROTOCOL, 1); return; }
        }
    }
    if (s->now - p->rate_time >= 1000) {
        float ms = (float)(s->now - p->rate_time);
        p->send_kbps = (float)(p->bytes_sent - p->rate_s) * 8 / ms;
        p->recv_kbps = (float)(p->bytes_recv - p->rate_r) * 8 / ms;
        p->rate_s = p->bytes_sent; p->rate_r = p->bytes_recv; p->rate_time = s->now;
    }
    uu_flush(s, p);
}

void uudp_update(int sock, uint64_t now_ms) {
    uu_sock *s = uu_sk(sock);
    int i, k;
    if (!s) return;
    s->now = now_ms;
    if (!s->have_now) { s->have_now = 1; s->cookie_time = now_ms; }
    if (now_ms - s->cookie_time > 120000) {
        memcpy(s->cookie_key[1], s->cookie_key[0], 32);
        uudp_random(s->cookie_key[0], 32);
        s->cookie_time = now_ms;
    }
    uu_pump(s, s->h);
    if (s->lan) uu_pump(s, s->lan);
    for (i = 0; i < UUDP_MAX_PEERS; i++) {
        uu_peer *p = s->peers[i];
        if (!p) continue;
        if (p->bday) {
            for (k = 0; k < UU_BDAY_SOCKS && s->peers[i] == p && p->bday; k++)
                if (p->bday[k]) uu_pump(s, p->bday[k]);
        } else if (p->h) uu_pump(s, p->h);
    }
    uu_disc_update(s);
    if (s->scan_left && now_ms >= s->scan_next) {
        uu_lan_query(s, 0);
        s->scan_left--; s->scan_next = now_ms + 500;
    }
    for (i = 0; i < UUDP_MAX_PEERS; i++)
        if (s->peers[i]) uu_peer_update(s, s->peers[i]);
}

int uudp_select(int sock, double timeout) {
    uu_sock *s = uu_sk(sock);
    fd_set set;
    struct timeval tv;
    uu_udp *u;
    if (!s) return UUDP_ERR;
    if (s->mq || s->ev_count) return 1;
    if (s->cfg.transport) return 0;
    u = (uu_udp *)s->h;
#ifndef _WIN32
    if (u->fd >= FD_SETSIZE) return UUDP_ERR;
#endif
    FD_ZERO(&set); FD_SET(u->fd, &set);
    tv.tv_sec = (long)timeout;
    tv.tv_usec = (long)((timeout - (double)tv.tv_sec) * 1e6);
    return select((int)u->fd + 1, &set, 0, 0, &tv);
}

void uudp_priority(int peer, int channel, int priority) {
    uu_peer *p = uu_pr(peer, 0);
    if (p && channel >= 0 && channel < UUDP_CHANNELS) p->prio[channel] = priority;
}
int uudp_stats(int peer, uudp_stats_t *st) {
    uu_peer *p = uu_pr(peer, 0);
    int i, best = -1;
    if (!p) return UUDP_ERR;
    memset(st, 0, sizeof *st);
    st->rtt_ms = p->srtt; st->rttvar_ms = p->rttvar; st->jitter_ms = p->jitter;
    st->loss = p->loss; st->cwnd_bytes = (uint32_t)p->cwnd;
    st->bytes_sent = p->bytes_sent; st->bytes_recv = p->bytes_recv;
    st->send_kbps = p->send_kbps; st->recv_kbps = p->recv_kbps;
    st->path = p->path; st->initiator = p->initiator; st->queued_bytes = p->queued_bytes;
    for (i = 0; i < p->noff; i++)
        if (best < 0 || p->off_rtt[i] < p->off_rtt[best]) best = i;
    if (best >= 0) st->clock_offset_ms = p->off[best];
    return p->state == ST_UP ? UUDP_OK : UUDP_AGAIN;
}
int uudp_peer_pubkey(int peer, uint8_t pub[32]) {
    uu_peer *p = uu_pr(peer, 0);
    if (!p || p->state != ST_UP) return UUDP_ERR;
    memcpy(pub, p->rpk, 32);
    return UUDP_OK;
}
int uudp_peer_addr(int peer, char *out, int cap) {
    uu_peer *p = uu_pr(peer, 0);
    if (!p || p->state != ST_UP) return UUDP_ERR;
    uu_addr_str(&p->addr, out, cap);
    return UUDP_OK;
}

int uudp_input_send(int peer, uint32_t frame, const void *input, int len) {
    uu_sock *s;
    uu_peer *p = uu_pr(peer, &s);
    uint8_t b[2 + UUDP_INPUT_REDUND * (5 + UUDP_INPUT_MAX)];
    uu_wr w;
    int i, start;
    if (!p || p->replay || len < 0 || len > UUDP_INPUT_MAX) return UUDP_ERR;
    if (p->state != ST_UP) return UUDP_AGAIN;
    p->inh[p->inh_pos].frame = frame; p->inh[p->inh_pos].len = (uint8_t)len;
    if (len) memcpy(p->inh[p->inh_pos].d, input, (size_t)len);
    p->inh_pos = (p->inh_pos + 1) % UUDP_INPUT_REDUND;
    if (p->inh_n < UUDP_INPUT_REDUND) p->inh_n++;
    w.p = b; w.end = b + sizeof b; w.bad = 0;
    uu_wn(&w, IM_INPUT, 1); uu_wn(&w, (uint64_t)p->inh_n, 1);
    start = (p->inh_pos - p->inh_n + UUDP_INPUT_REDUND) % UUDP_INPUT_REDUND;
    for (i = 0; i < p->inh_n; i++) {
        int k = (start + i) % UUDP_INPUT_REDUND;          /* oldest first */
        uu_wn(&w, p->inh[k].frame, 4); uu_wn(&w, p->inh[k].len, 1);
        uu_w(&w, p->inh[k].d, p->inh[k].len);
    }
    i = uu_queue(p, b, (int)(w.p - b), 0, 0, UU_CH_INT, 2, s->cfg.max_message);
    if (i < 0) return i;
    uu_flush(s, p);
    return UUDP_OK;
}
int uudp_input_recv(int peer, uint32_t *frame, void *buf, int cap) {
    uu_peer *p = uu_pr(peer, 0);
    int n;
    if (!p) return UUDP_ERR;
    if (!p->inq_count) return UUDP_AGAIN;
    n = p->inq[p->inq_head].len;
    if (n > cap) return UUDP_TOOBIG;
    if (n) memcpy(buf, p->inq[p->inq_head].d, (size_t)n);
    if (frame) *frame = p->inq[p->inq_head].frame;
    p->inq_head = (p->inq_head + 1) % 128;
    p->inq_count--;
    return n;
}
void uudp_state_hash(int peer, uint32_t frame, uint32_t hash) {
    uu_sock *s;
    uu_peer *p = uu_pr(peer, &s);
    uint8_t b[8];
    uu_wr w;
    int i;
    if (!p) return;
    w.p = b; w.end = b + 8; w.bad = 0;
    uu_wn(&w, frame, 4); uu_wn(&w, hash, 4);
    uu_send_internal(s, p, IM_HASH, b, 8);
    i = uu_hash_slot(p, frame);
    p->hashes[i].hash = hash; p->hashes[i].mine = 1;
    uu_hash_check(s, p, i);
}

int uudp_replay_open(int sock) {
    uu_sock *s = uu_sk(sock);
    uu_peer *p;
    if (!s) return UUDP_ERR;
    p = uu_peer_new(s);
    if (!p) return UUDP_ERR;
    p->state = ST_UP; p->replay = 1;
    return p->handle;
}
int uudp_replay_feed(int peer, const void *data, int len) {
    uu_sock *s;
    uu_peer *p = uu_pr(peer, &s);
    int e = 0, a = 1;
    if (!p || !p->replay || len < 0) return UUDP_ERR;
    uu_frames(s, p, (const uint8_t *)data, len, 0, &e, &a);
    return UUDP_OK;
}

#endif /* UUDP_IMPL_ONCE */
#endif /* UUDP_IMPLEMENTATION */
