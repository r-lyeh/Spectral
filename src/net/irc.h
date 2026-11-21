// tiny non-blocking IRC client. no globals, no threads (but irc_dial() blocks: call it from one)
//
// servers kick anybody who talks too fast ("Excess Flood"), so lines wait in a queue: a few of them can go at once, then one every
// couple of seconds. there are two queues: irc_send() is for people, irc_later() is for anything that can wait (avatars...)

#ifndef IRC_H
#define IRC_H
typedef struct irc {
    uu_fd s; int up, registered; // up: 0 off, 1 connected
    char nick[32], pass[72]; int tries, login; uint64_t started;
    char in[4096]; int inlen;
    char out[16384], later[16384], wire[1024]; int outlen, laterlen, wirelen;
    float burst, rate, credit; uint64_t credited; // lines at once, lines per second
    uint64_t seen, pinged;
    void (*on_line)(struct irc *, const char *from, const char *cmd, char **arg, int args); // from: nick
} irc;

uu_fd irc_dial(const char *host, int port);  // blocks. UU_BADFD on error
void  irc_start(irc *c, uu_fd s, const char *nick, const char *pass);
int   irc_update(irc *c, uint64_t now_ms);   // 0 if connection is lost
void  irc_send(irc *c, const char *fmt, ...);
void  irc_later(irc *c, const char *fmt, ...); // same, after everything else
void  irc_close(irc *c);
#endif

#ifdef IRC_C
#undef IRC_C

uu_fd irc_dial(const char *host, int port) {
    char service[8]; snprintf(service, sizeof(service), "%d", port);
    struct addrinfo hint = {0}, *res = 0; hint.ai_family = AF_INET, hint.ai_socktype = SOCK_STREAM;
    if( getaddrinfo(host, service, &hint, &res) || !res ) return UU_BADFD;
    uu_fd s = socket(AF_INET, SOCK_STREAM, 0);
    if( s != UU_BADFD && connect(s, res->ai_addr, res->ai_addrlen) ) uu_closefd(s), s = UU_BADFD;
    freeaddrinfo(res);
    if( s != UU_BADFD ) {
        uu_nonblock(s);
        #ifdef SO_NOSIGPIPE
        uu_optint(s, SOL_SOCKET, SO_NOSIGPIPE, 1);
        #endif
    }
    return s;
}
void irc_start(irc *c, uu_fd s, const char *nick, const char *pass) {
    void *cb = c->on_line; memset(c, 0, sizeof(*c)); c->on_line = cb;
    c->s = s, c->up = 1, c->burst = c->credit = 6, c->rate = 0.5f; snprintf(c->nick, sizeof(c->nick), "%s", nick);
    snprintf(c->pass, sizeof(c->pass), "%s", pass ? pass : "");
    irc_send(c, "CAP LS"); // what can you do? password is for our own server only: others reject anybody who sends one
}
static void irc__login(irc *c, int ours) {
    if( c->login++ ) return;
    if( ours && c->pass[0] ) irc_send(c, "PASS %s", c->pass);
    irc_send(c, "NICK %s", c->nick);
    irc_send(c, "USER zx 0 * :Spectral");
    irc_send(c, "CAP END");
    memset(c->pass, 0, sizeof(c->pass));
}
void irc_close(irc *c) { if( c->up ) uu_closefd(c->s); c->up = c->registered = 0; }

static void irc__queue(irc *c, char *out, int *outlen, int size, const char *fmt, va_list ap) {
    char b[512]; int n = vsnprintf(b, 510, fmt, ap);
    if( n < 0 || !c->up ) return; if( n > 509 ) n = 509;
    for( int i = 0; i < n; ++i ) if( b[i] == '\r' || b[i] == '\n' ) b[i] = ' '; // no way to inject commands
    b[n++] = '\r', b[n++] = '\n';
    if( *outlen + n > size ) return;
    memcpy(out + *outlen, b, n), *outlen += n;
}
void irc_send(irc *c, const char *fmt, ...) { va_list ap; va_start(ap, fmt); irc__queue(c, c->out, &c->outlen, sizeof(c->out), fmt, ap); va_end(ap); }
void irc_later(irc *c, const char *fmt, ...) { va_list ap; va_start(ap, fmt); irc__queue(c, c->later, &c->laterlen, sizeof(c->later), fmt, ap); va_end(ap); }
static int irc__take(irc *c, char *out, int *outlen) { // moves first line of a queue to the wire
    char *nl = *outlen ? memchr(out, '\n', *outlen) : 0; if( !nl ) return 0;
    int n = (int)(nl - out) + 1; if( c->wirelen + n > (int)sizeof(c->wire) ) return 0;
    memcpy(c->wire + c->wirelen, out, n), c->wirelen += n, c->credit -= 1;
    memmove(out, out + n, *outlen -= n);
    return 1;
}
static void irc__line(irc *c, char *line) {
    char from[40] = ""; char *arg[16]; int n = 0;
    if( *line == ':' ) { snprintf(from, sizeof(from), "%.*s", (int)strcspn(line + 1, "! "), line + 1); line += strcspn(line, " "); }
    while( *line && n < 15 ) {
        while( *line == ' ' ) ++line;
        if( !*line ) break;
        if( *line == ':' && n ) { arg[n++] = line + 1; break; }
        arg[n++] = line, line += strcspn(line, " "); if( *line ) *line++ = 0;
    }
    if( !n ) return;
    for( int i = n; i < 16; ++i ) arg[i] = "";
    if( !strcmp(arg[0], "PING") ) { irc_send(c, "PONG :%s", arg[1]); return; }
    if( !strcmp(arg[0], "CAP") && !strcmp(arg[2], "LS") ) irc__login(c, !!strstr(arg[n-1], "spectral"));
    if( !strcmp(arg[0], "421") || !strcmp(arg[0], "451") ) irc__login(c, 0); // it does not know what CAP is
    if( !strcmp(arg[0], "001") ) c->registered = 1, snprintf(c->nick, sizeof(c->nick), "%s", arg[1]);
    if( c->on_line ) c->on_line(c, from, arg[0], arg + 1, n - 1);
}
int irc_update(irc *c, uint64_t now) {
    if( !c->up ) return 0;
    if( !c->seen ) c->seen = c->started = now;
    if( !c->login && now - c->started > 5000 ) irc__login(c, 0); // or it says nothing about that
    for( int budget = 16; budget--; ) {
        int n = (int)recv(c->s, c->in + c->inlen, sizeof(c->in) - 1 - c->inlen, 0);
        if( n == 0 ) return irc_close(c), 0;
        if( n < 0 ) {
            #ifdef _WIN32
            if( WSAGetLastError() == WSAEWOULDBLOCK ) break;
            #else
            if( errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR ) break;
            #endif
            return irc_close(c), 0;
        }
        c->seen = now, c->pinged = 0, c->inlen += n;
        for( char *nl; c->up && (nl = memchr(c->in, '\n', c->inlen)); ) {
            char line[sizeof(c->in)]; int len = (int)(nl - c->in);
            memcpy(line, c->in, len); line[len] = 0; line[strcspn(line, "\r")] = 0;
            c->inlen -= len + 1; memmove(c->in, nl + 1, c->inlen);
            irc__line(c, line);
        }
        if( c->inlen >= (int)sizeof(c->in) - 1 ) c->inlen = 0; // absurd line
    }
    if( now - c->seen > 60000 && !c->pinged ) c->pinged = now, irc_send(c, "PING :zx");
    if( now - c->seen > 120000 ) return irc_close(c), 0;
    if( c->credited ) c->credit += (now - c->credited) * c->rate / 1000; c->credited = now; if( c->credit > c->burst ) c->credit = c->burst;
    while( c->credit >= 1 && (irc__take(c, c->out, &c->outlen) || irc__take(c, c->later, &c->laterlen)) ) {}
    if( c->wirelen ) {
        int flags = 0;
        #ifdef MSG_NOSIGNAL
        flags = MSG_NOSIGNAL;
        #endif
        int n = (int)send(c->s, c->wire, c->wirelen, flags);
        if( n > 0 ) memmove(c->wire, c->wire + n, c->wirelen -= n);
    }
    return 1;
}
#endif
