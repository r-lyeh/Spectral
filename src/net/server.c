// Spectral community server: a small IRC server, plus rankings, plus a STUN responder. single file, no dependencies.
//
// build: cc src/net/server.c -o spectral-server       (windows: cl src\net\server.c)
// usage: spectral-server [port=6667] [database=spectral-server.db]
//
// - any IRC client can join and chat. Spectral uses a few extra commands. they are described below.
// - open the port for both TCP (chat) and UDP (stun: tells players which is their public address, so they can play together).
// - nicks belong to whoever used them first with a password (PASS). Spectral sends one automatically, made from user's key.
// - addresses are never shown to other users, logged or stored. database only holds nicks, password hashes, hearts and scores.
// - traffic is not encrypted (as any IRC server without TLS). games are: they go peer to peer. see: net/uudp.h
//
// extra commands:
//   NAME <name>                             people connect with meaningless nicks. this is how to show us in rankings
//   LOVE <game-id> <0..6> [:title]          half hearts given to a game (0..3 hearts)
//   SCORE <game-id> <points> [:title]       hi-score of a player. only his best one is kept. announced to every #spectral.* room
//   MATCH <nick>                            netplay session. counts when both players say so
//   TOP LOVE | TOP PLAYERS | TOP SCORE <game-id> | TOP CHALLENGES
//   -> :server 800 <nick> <list> <rank> <value> <nick or game-id> :<title>
//   -> :server 801 <nick> <list> :end

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <stdint.h>
#include <ctype.h>
#include <time.h>

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#pragma comment(lib, "ws2_32")
typedef SOCKET sock_t; typedef int socklen_t_;
#define poll WSAPoll
#define closesock closesocket
#define would_block() (WSAGetLastError() == WSAEWOULDBLOCK)
#define strcasecmp _stricmp
#define strncasecmp _strnicmp
#define NOSIGNAL 0
#else
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <fcntl.h>
#include <poll.h>
#include <errno.h>
#include <signal.h>
#include <strings.h>
typedef int sock_t; typedef socklen_t socklen_t_;
#define closesock close
#define would_block() (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)
#ifdef MSG_NOSIGNAL
#define NOSIGNAL MSG_NOSIGNAL
#else
#define NOSIGNAL 0
#endif
#endif

enum { MAX_CLIENTS = 1000, MAX_PER_IP = 8, MAX_ROOMS = 1000, MAX_JOINED = 16, NICK = 20, LINE = 512, OUT_SIZE = 64 * 1024, TOP_ROWS = 20 };
#define HOST "spectral"

typedef struct client {
    sock_t s; uint32_t ip; int used, registered, bye;
    char nick[NICK+1], want[NICK+1], pass[64+1]; int has_user;
    int room[MAX_JOINED], rooms;
    char in[LINE*2]; int inlen;
    char *out; int outlen;
    double credit; time_t seen, since; int pinged;
    char match[NICK+1]; time_t match_at;
} client;

static client clients[MAX_CLIENTS];
static struct { char name[33]; char topic[121]; int users; } rooms[MAX_ROOMS];
static time_t now;

// ---- database: a log of facts. last one wins. gets compacted on every launch

typedef struct { char nick[NICK+1], name[33]; uint64_t pass; int matches; } user_t; // name: to be shown in rankings
typedef struct { int user; unsigned game; int hearts; int64_t score; } fact_t;
typedef struct { unsigned id; char title[65]; } game_t;
static user_t *users; static int num_users;
static fact_t *facts; static int num_facts;
static game_t *games; static int num_games;
static FILE *db; static const char *dbname;

#define PUSH(list, num) ( ((num) & ((num) - 1)) == 0 ? (list = realloc(list, ((num) ? (num) * 2 : 1) * sizeof(list[0]))) : 0, memset(&list[num], 0, sizeof(list[0])), &list[(num)++] )

static uint64_t hash(const char *s) { // fnv1a + stretching. passwords are 128-bit random numbers, so this is enough
    uint64_t h = 14695981039346656037ull;
    for( int i = 0; i < 1000; ++i ) { for( const char *p = s; *p; ++p ) h = (h ^ (unsigned char)*p) * 1099511628211ull; h ^= h >> 29; }
    return h ? h : 1;
}
static int find_user(const char *nick, int add) {
    for( int i = 0; i < num_users; ++i ) if( !strcasecmp(users[i].nick, nick) ) return i;
    if( !add ) return -1;
    user_t *u = PUSH(users, num_users); snprintf(u->nick, sizeof(u->nick), "%s", nick);
    return num_users - 1;
}
static const char *shown(int u) { return users[u].name[0] ? users[u].name : users[u].nick; }
static fact_t *find_fact(int user, unsigned game) {
    for( int i = 0; i < num_facts; ++i ) if( facts[i].user == user && facts[i].game == game ) return &facts[i];
    fact_t *f = PUSH(facts, num_facts); f->user = user, f->game = game;
    return f;
}
static const char *title(unsigned id, const char *set) {
    for( int i = 0; i < num_games; ++i ) if( games[i].id == id ) return games[i].title;
    if( !set || !set[0] ) return "";
    game_t *g = PUSH(games, num_games); g->id = id; snprintf(g->title, sizeof(g->title), "%s", set);
    return g->title;
}
static void db_write(FILE *f, int all, int user, fact_t *fact) {
    if( !f ) return;
    if( all ) for( int i = 0; i < num_games; ++i ) fprintf(f, "G %u %s\n", games[i].id, games[i].title);
    for( int i = all ? 0 : user; i >= 0 && i < (all ? num_users : user + 1); ++i ) fprintf(f, "U %s %016llx %d\n", users[i].nick, (unsigned long long)users[i].pass, users[i].matches), users[i].name[0] ? fprintf(f, "N %s %s\n", users[i].nick, users[i].name) : 0;
    for( int i = 0; i < (all ? num_facts : !!fact); ++i ) { fact_t *x = all ? &facts[i] : fact; fprintf(f, "F %s %u %d %lld\n", users[x->user].nick, x->game, x->hearts, (long long)x->score); }
    fflush(f);
}
static void db_open(const char *name) {
    char line[256]; dbname = name;
    for( FILE *f = fopen(name, "rb"); f; fclose(f), f = 0 )
        while( fgets(line, sizeof(line), f) ) {
            char nick[64]; unsigned game; int a, n = 0; long long score; unsigned long long pass;
            line[strcspn(line, "\r\n")] = 0;
            if( sscanf(line, "U %63s %llx %d", nick, &pass, &a) == 3 ) { int u = find_user(nick, 1); users[u].pass = pass, users[u].matches = a; }
            else if( sscanf(line, "N %63s %n", nick, &n) >= 1 && n ) snprintf(users[find_user(nick, 1)].name, sizeof(users[0].name), "%s", line + n);
            else if( sscanf(line, "F %63s %u %d %lld", nick, &game, &a, &score) == 4 ) { fact_t *x = find_fact(find_user(nick, 1), game); x->hearts = a, x->score = score; }
            else if( sscanf(line, "G %u %n", &game, &n) >= 1 && n ) title(game, line + n);
        }
    char tmp[1024]; snprintf(tmp, sizeof(tmp), "%s.tmp", name);
    FILE *f = fopen(tmp, "wb");
    if( f ) { db_write(f, 1, -1, 0); int bad = ferror(f); fclose(f); if( !bad ) {
#ifdef _WIN32
        remove(name);
#endif
        rename(tmp, name); } }
    db = fopen(name, "ab");
    printf("%d users, %d games, %d facts\n", num_users, num_games, num_facts);
}

// ---- output

static void drop(client *c, const char *why);
static void sendraw(client *c, const char *line, int len) {
    if( !c->used || c->bye ) return;
    if( c->outlen + len > OUT_SIZE ) { c->bye = 1; return; } // too slow
    if( !c->out ) c->out = malloc(OUT_SIZE);
    memcpy(c->out + c->outlen, line, len); c->outlen += len;
}
static void say(client *c, const char *fmt, ...) {
    char b[LINE+1]; va_list ap; va_start(ap, fmt); int n = vsnprintf(b, LINE-1, fmt, ap); va_end(ap);
    if( n > LINE-2 ) n = LINE-2;
    b[n++] = '\r', b[n++] = '\n';
    sendraw(c, b, n);
}
#define REPLY(c, num, fmt, ...) say(c, ":" HOST " %03d %s " fmt, num, (c)->nick[0] ? (c)->nick : "*", __VA_ARGS__)

static int in_room(client *c, int r) { for( int i = 0; i < c->rooms; ++i ) if( c->room[i] == r ) return 1; return 0; }
static void room_say(int r, client *except, const char *fmt, ...) {
    char b[LINE+1]; va_list ap; va_start(ap, fmt); int n = vsnprintf(b, LINE-1, fmt, ap); va_end(ap);
    if( n > LINE-2 ) n = LINE-2;
    b[n++] = '\r', b[n++] = '\n';
    for( int i = 0; i < MAX_CLIENTS; ++i ) if( clients[i].used && &clients[i] != except && in_room(&clients[i], r) ) sendraw(&clients[i], b, n);
}
static void seen_say(client *c, const char *fmt, ...) { // to everybody that shares a room with c
    char b[LINE+1]; va_list ap; va_start(ap, fmt); vsnprintf(b, LINE-1, fmt, ap); va_end(ap);
    for( int i = 0; i < MAX_CLIENTS; ++i ) {
        if( !clients[i].used || &clients[i] == c ) continue;
        for( int r = 0; r < c->rooms; ++r ) if( in_room(&clients[i], c->room[r]) ) { say(&clients[i], "%s", b); break; }
    }
}
static int find_room(const char *name) { for( int i = 0; i < MAX_ROOMS; ++i ) if( rooms[i].name[0] && !strcasecmp(rooms[i].name, name) ) return i; return -1; }
static client *find_client(const char *nick) { for( int i = 0; i < MAX_CLIENTS; ++i ) if( clients[i].used && clients[i].registered && !strcasecmp(clients[i].nick, nick) ) return &clients[i]; return 0; }

static void leave(client *c, int r) {
    for( int i = 0; i < c->rooms; ++i ) if( c->room[i] == r ) {
        c->room[i] = c->room[--c->rooms];
        if( --rooms[r].users <= 0 ) memset(&rooms[r], 0, sizeof(rooms[r]));
        return;
    }
}
static void drop(client *c, const char *why) {
    if( !c->used ) return;
    if( c->registered ) seen_say(c, ":%s!zx@" HOST " QUIT :%s", c->nick, why);
    while( c->rooms ) leave(c, c->room[0]);
    closesock(c->s); free(c->out);
    memset(c, 0, sizeof(*c));
}

// ---- rankings

static int64_t rank_value(int kind, int i, unsigned game) {
    if( kind == 0 ) { int64_t sum = 0; for( int f = 0; f < num_facts; ++f ) if( facts[f].game == games[i].id ) sum += facts[f].hearts; return sum; }
    if( kind == 1 ) return users[i].matches;
    if( kind == 2 ) return facts[i].game == game ? facts[i].score : 0;
    int64_t players = 0; for( int f = 0; f < num_facts; ++f ) players += facts[f].game == games[i].id && facts[f].score > 0; // challenges: games with more scores
    return players;
}
static void top(client *c, const char *list, unsigned game) {
    int kind = !strcasecmp(list, "LOVE") ? 0 : !strcasecmp(list, "PLAYERS") ? 1 : !strcasecmp(list, "SCORE") ? 2 : !strcasecmp(list, "CHALLENGES") ? 3 : -1;
    if( kind < 0 ) return;
    static const char *names[] = { "LOVE","PLAYERS","SCORE","CHALLENGES" }; list = names[kind];
    int num = kind == 1 ? num_users : kind == 2 ? num_facts : num_games;
    int64_t last = INT64_MAX; int last_i = -1;
    for( int rank = 1; rank <= TOP_ROWS; ++rank ) { // selection: next best one after `last`
        int64_t best = 0; int at = -1;
        for( int i = 0; i < num; ++i ) {
            int64_t v = rank_value(kind, i, game);
            if( v <= best || v > last || (v == last && i <= last_i) ) continue;
            best = v, at = i;
        }
        if( at < 0 ) break;
        last = best, last_i = at;
        if( kind == 1 ) REPLY(c, 800, "%s %d %lld %s :", list, rank, (long long)best, shown(at));
        if( kind == 2 ) REPLY(c, 800, "%s %d %lld %s :%s", list, rank, (long long)best, shown(facts[at].user), title(game, 0));
        if( kind == 0 || kind == 3 ) REPLY(c, 800, "%s %d %lld %u :%s", list, rank, (long long)best, games[at].id, games[at].title);
    }
    REPLY(c, 801, "%s :end", list);
}

// ---- commands

static int nick_ok(const char *n) {
    int len = (int)strlen(n); if( len < 2 || len > NICK || isdigit((unsigned char)n[0]) || n[0] == '-' ) return 0;
    for( ; *n; ++n ) if( !isalnum((unsigned char)*n) && !strchr("_-[]{}^`|\\", *n) ) return 0;
    return 1;
}
static void try_register(client *c) {
    if( c->registered || !c->has_user || !c->want[0] ) return;
    int u = find_user(c->want, 0);
    client *other = find_client(c->want);
    int mine = u >= 0 && users[u].pass && c->pass[0] && users[u].pass == hash(c->pass);
    if( (u >= 0 && users[u].pass && !mine) || (other && !mine) ) { REPLY(c, 433, "%s :Nickname belongs to somebody else", c->want); c->want[0] = 0; return; }
    if( other ) other->bye = 1, drop(other, "Connected from other place"); // our own ghost
    if( c->pass[0] && u < 0 ) { u = find_user(c->want, 1); users[u].pass = hash(c->pass); db_write(db, 0, u, 0); }
    snprintf(c->nick, sizeof(c->nick), "%s", u >= 0 ? users[u].nick : c->want);
    c->registered = 1; memset(c->pass, 0, sizeof(c->pass));
    REPLY(c, 1, ":Welcome to Spectral, %s", c->nick);
    REPLY(c, 2, ":Your host is %s", HOST);
    REPLY(c, 4, HOST " 2.0 %s", "o o");
    REPLY(c, 5, "NICKLEN=%d SPECTRAL=1 :are supported by this server", NICK);
    REPLY(c, 422, ":%s", "No MOTD");
}
static void names(client *c, int r) {
    char b[400]; int n = 0;
    for( int i = 0; i < MAX_CLIENTS; ++i ) if( clients[i].used && in_room(&clients[i], r) ) {
        n += snprintf(b + n, sizeof(b) - n, "%s%s", n ? " " : "", clients[i].nick);
        if( n > 360 ) REPLY(c, 353, "= %s :%s", rooms[r].name, b), n = 0;
    }
    if( n ) REPLY(c, 353, "= %s :%s", rooms[r].name, b);
    REPLY(c, 366, "%s :End of /NAMES list", rooms[r].name);
}
static void on_line(client *c, char *line) {
    char *arg[16] = {0}; int n = 0;
    if( *line == ':' ) { line = strchr(line, ' '); if( !line ) return; }
    while( *line && n < 15 ) { // cmd arg arg :last one
        while( *line == ' ' ) ++line;
        if( !*line ) break;
        if( *line == ':' && n ) { arg[n++] = line + 1; break; }
        arg[n++] = line;
        line += strcspn(line, " "); if( *line ) *line++ = 0;
    }
    if( !n ) return;
    for( int i = n; i < 16; ++i ) arg[i] = "";
    const char *cmd = arg[0];
    #define IS(x) !strcasecmp(cmd, x)

    if( IS("PASS") ) { snprintf(c->pass, sizeof(c->pass), "%s", arg[1]); return; }
    // clients send their password after seeing this
    if( IS("CAP") )  { if( !strcasecmp(arg[1], "LS") ) say(c, ":" HOST " CAP * LS :spectral"); return; }
    if( IS("PING") ) { say(c, ":" HOST " PONG " HOST " :%s", arg[1]); return; }
    if( IS("PONG") ) return;
    if( IS("QUIT") ) { drop(c, "Bye"); return; }
    if( IS("NICK") ) {
        if( !nick_ok(arg[1]) ) { REPLY(c, 432, "%.40s :Erroneous nickname", arg[1]); return; }
        if( c->registered ) { REPLY(c, 484, ":%s", "Reconnect to change your nickname"); return; }
        snprintf(c->want, sizeof(c->want), "%s", arg[1]);
        try_register(c); return;
    }
    if( IS("USER") ) { c->has_user = 1; try_register(c); return; }
    if( !c->registered ) { REPLY(c, 451, ":%s", "You have not registered"); return; }

    if( IS("JOIN") ) {
        for( char *name = strtok(arg[1], ","); name; name = strtok(0, ",") ) {
            int ok = name[0] == '#' && strlen(name) > 1 && strlen(name) <= 32;
            for( char *p = name; *p; ++p ) if( (unsigned char)*p <= 32 || *p == ',' || *p == ':' ) ok = 0;
            int r = find_room(name);
            if( r < 0 && ok ) for( int i = 0; i < MAX_ROOMS && r < 0; ++i ) if( !rooms[i].name[0] ) r = i;
            if( !ok || r < 0 || c->rooms >= MAX_JOINED ) { REPLY(c, 403, "%.40s :Cannot join", name); continue; }
            if( in_room(c, r) ) continue;
            if( !rooms[r].name[0] ) snprintf(rooms[r].name, sizeof(rooms[r].name), "%s", name);
            rooms[r].users++; c->room[c->rooms++] = r;
            room_say(r, 0, ":%s!zx@" HOST " JOIN %s", c->nick, rooms[r].name);
            if( rooms[r].topic[0] ) REPLY(c, 332, "%s :%s", rooms[r].name, rooms[r].topic);
            names(c, r);
        }
        return;
    }
    if( IS("PART") ) {
        int r = find_room(arg[1]); if( r < 0 || !in_room(c, r) ) return;
        room_say(r, 0, ":%s!zx@" HOST " PART %s", c->nick, rooms[r].name);
        leave(c, r); return;
    }
    if( IS("PRIVMSG") || IS("NOTICE") ) {
        const char *verb = IS("NOTICE") ? "NOTICE" : "PRIVMSG";
        if( !arg[2][0] ) return;
        if( arg[1][0] == '#' ) {
            int r = find_room(arg[1]);
            if( r >= 0 && in_room(c, r) ) room_say(r, c, ":%s!zx@" HOST " %s %s :%s", c->nick, verb, rooms[r].name, arg[2]);
            else REPLY(c, 404, "%.40s :Cannot send to channel", arg[1]);
        } else {
            client *to = find_client(arg[1]);
            if( to ) say(to, ":%s!zx@" HOST " %s %s :%s", c->nick, verb, to->nick, arg[2]);
            else REPLY(c, 401, "%.40s :No such nick", arg[1]);
        }
        return;
    }
    if( IS("NAMES") ) { int r = find_room(arg[1]); if( r >= 0 ) names(c, r); return; }
    if( IS("TOPIC") ) {
        int r = find_room(arg[1]); if( r < 0 || !in_room(c, r) ) return;
        if( n > 2 ) snprintf(rooms[r].topic, sizeof(rooms[r].topic), "%s", arg[2]), room_say(r, 0, ":%s!zx@" HOST " TOPIC %s :%s", c->nick, rooms[r].name, rooms[r].topic);
        else REPLY(c, rooms[r].topic[0] ? 332 : 331, "%s :%s", rooms[r].name, rooms[r].topic);
        return;
    }
    if( IS("LIST") ) {
        for( int i = 0, shown = 0; i < MAX_ROOMS && shown < 100; ++i ) if( rooms[i].name[0] ) REPLY(c, 322, "%s %d :%s", rooms[i].name, rooms[i].users, rooms[i].topic), ++shown;
        REPLY(c, 323, ":%s", "End of /LIST"); return;
    }
    if( IS("MODE") || IS("WHO") || IS("AWAY") || IS("USERHOST") ) return;

    if( IS("NAME") ) {
        int u = find_user(c->nick, 0); if( u < 0 || !users[u].pass || !arg[1][0] || strlen(arg[1]) > 32 || !strcmp(users[u].name, arg[1]) ) return;
        snprintf(users[u].name, sizeof(users[u].name), "%s", arg[1]); db_write(db, 0, u, 0); return;
    }
    if( IS("LOVE") || IS("SCORE") ) {
        int u = find_user(c->nick, 0); unsigned game = (unsigned)strtoul(arg[1], 0, 10); long long value = strtoll(arg[2], 0, 10);
        if( u < 0 || !users[u].pass ) { REPLY(c, 481, ":%s", "Rankings need a password"); return; }
        if( !game || game > 999999 || value < 0 || value > 999999999999ll ) return;
        int known = !!title(game, 0)[0]; const char *t = title(game, arg[3]);
        if( !known && t[0] && db ) fprintf(db, "G %u %s\n", game, t);
        fact_t *f = find_fact(u, game);
        if( IS("LOVE") ) { if( value > 6 ) value = 6; if( f->hearts == value ) return; f->hearts = (int)value; }
        else {
            int64_t record = 0; for( int i = 0; i < num_facts; ++i ) if( facts[i].game == game && facts[i].score > record ) record = facts[i].score;
            if( value <= f->score ) { REPLY(c, 802, "%u %lld :%s", game, (long long)f->score, "Your best score is still higher"); return; }
            f->score = value;
            for( int r = 0; r < MAX_ROOMS; ++r ) if( !strncmp(rooms[r].name, "#spectral.", 10) ) room_say(r, 0, ":" HOST " NOTICE %s :%s %s %lld points in %s", rooms[r].name, shown(u), value > record ? "sets a new record!" : "scores", value, t[0] ? t : arg[1]);
        }
        db_write(db, 0, -1, f);
        return;
    }
    if( IS("MATCH") ) {
        client *o = find_client(arg[1]); if( !o || o == c || o->ip == c->ip ) return; // same address: does not count
        snprintf(c->match, sizeof(c->match), "%s", o->nick); c->match_at = now;
        if( strcasecmp(o->match, c->nick) || now - o->match_at > 60 ) return;
        o->match[0] = c->match[0] = 0;
        int a = find_user(c->nick, 0), b = find_user(o->nick, 0);
        if( a >= 0 ) users[a].matches++, db_write(db, 0, a, 0);
        if( b >= 0 ) users[b].matches++, db_write(db, 0, b, 0);
        return;
    }
    if( IS("TOP") ) { top(c, arg[1], (unsigned)strtoul(arg[2], 0, 10)); return; }
    REPLY(c, 421, "%.40s :Unknown command", cmd);
}

// ---- network

static void nonblock(sock_t s) {
#ifdef _WIN32
    u_long on = 1; ioctlsocket(s, FIONBIO, &on);
#else
    fcntl(s, F_SETFL, fcntl(s, F_GETFL, 0) | O_NONBLOCK);
#endif
}
static void on_read(client *c) {
    int n = (int)recv(c->s, c->in + c->inlen, sizeof(c->in) - 1 - c->inlen, 0);
    if( n == 0 || (n < 0 && !would_block()) ) { drop(c, "Connection lost"); return; }
    if( n < 0 ) return;
    c->seen = now, c->pinged = 0; c->inlen += n;
    for( char *nl; c->used && (nl = memchr(c->in, '\n', c->inlen)); ) {
        char line[sizeof(c->in)]; int len = (int)(nl - c->in);
        memcpy(line, c->in, len); line[len] = 0;
        c->inlen -= len + 1; memmove(c->in, nl + 1, c->inlen);
        for( int i = 0; i < len; ++i ) if( (unsigned char)line[i] < 32 && line[i] != 1 && line[i] != 2 && line[i] != 3 ) line[i] = line[i] == '\r' ? 0 : ' ';
        if( (c->credit -= 1) < 0 ) { drop(c, "Excess flood"); return; }
        on_line(c, line);
    }
    if( c->used && c->inlen >= LINE ) drop(c, "Line is too long");
}
static void on_write(client *c) {
    int n = (int)send(c->s, c->out, c->outlen, NOSIGNAL);
    if( n < 0 ) { if( !would_block() ) drop(c, "Connection lost"); return; }
    memmove(c->out, c->out + n, c->outlen -= n);
}
static void on_stun(sock_t s) { // rfc5389 binding request. reply is 12 bytes larger only, so it cannot be used to amplify attacks
    unsigned char b[600]; struct sockaddr_in a; socklen_t_ al = sizeof(a);
    int n = (int)recvfrom(s, (char*)b, sizeof(b), 0, (struct sockaddr*)&a, &al);
    if( n < 20 || b[0] != 0 || b[1] != 1 || b[4] != 0x21 || b[5] != 0x12 || b[6] != 0xA4 || b[7] != 0x42 ) return;
    unsigned char r[32]; memcpy(r, b, 20); r[0] = 1, r[1] = 1, r[2] = 0, r[3] = 12;
    r[20] = 0, r[21] = 0x20, r[22] = 0, r[23] = 8, r[24] = 0, r[25] = 1;
    unsigned char *port = (unsigned char*)&a.sin_port, *ip = (unsigned char*)&a.sin_addr;
    r[26] = port[0] ^ 0x21, r[27] = port[1] ^ 0x12;
    for( int i = 0; i < 4; ++i ) r[28+i] = ip[i] ^ b[4+i];
    sendto(s, (char*)r, 32, 0, (struct sockaddr*)&a, al);
}
static void on_accept(sock_t listener) {
    struct sockaddr_in a; socklen_t_ al = sizeof(a);
    sock_t s = accept(listener, (struct sockaddr*)&a, &al);
    if( s == (sock_t)-1 ) return;
    uint32_t ip = ntohl(a.sin_addr.s_addr); int same = 0; client *c = 0;
    for( int i = 0; i < MAX_CLIENTS; ++i ) if( clients[i].used ) same += clients[i].ip == ip; else if( !c ) c = &clients[i];
    if( !c || (same >= MAX_PER_IP && (ip >> 24) != 127) ) { closesock(s); return; }
    nonblock(s);
    memset(c, 0, sizeof(*c));
    c->s = s, c->ip = ip, c->used = 1, c->credit = 20, c->seen = c->since = now;
}

int main(int argc, char **argv) {
    int port = argc > 1 ? atoi(argv[1]) : 6667;
#ifdef _WIN32
    WSADATA wsa; WSAStartup(MAKEWORD(2,2), &wsa);
#else
    signal(SIGPIPE, SIG_IGN);
#endif
    setvbuf(stdout, 0, _IONBF, 0);
    db_open(argc > 2 ? argv[2] : "spectral-server.db");
    struct sockaddr_in a; memset(&a, 0, sizeof(a)); a.sin_family = AF_INET, a.sin_port = htons((unsigned short)port), a.sin_addr.s_addr = htonl(INADDR_ANY);
    sock_t tcp = socket(AF_INET, SOCK_STREAM, 0), udp = socket(AF_INET, SOCK_DGRAM, 0);
#ifndef _WIN32
    int on = 1; setsockopt(tcp, SOL_SOCKET, SO_REUSEADDR, (char*)&on, sizeof(on));
#endif
    if( bind(tcp, (struct sockaddr*)&a, sizeof(a)) || listen(tcp, 64) || bind(udp, (struct sockaddr*)&a, sizeof(a)) ) return printf("cannot open port %d\n", port), 1;
    nonblock(tcp), nonblock(udp);
    printf("listening on port %d (tcp+udp)\n", port);

    static struct pollfd p[MAX_CLIENTS + 2]; static int who[MAX_CLIENTS + 2];
    for( time_t last = 0;; ) {
        int n = 0;
        p[n].fd = tcp, p[n++].events = POLLIN; p[n].fd = udp, p[n++].events = POLLIN;
        for( int i = 0; i < MAX_CLIENTS; ++i ) if( clients[i].used ) who[n] = i, p[n].fd = clients[i].s, p[n].revents = 0, p[n++].events = POLLIN | (clients[i].outlen ? POLLOUT : 0);
        poll(p, n, 1000);
        now = time(0);
        if( p[0].revents ) on_accept(tcp);
        if( p[1].revents ) on_stun(udp);
        for( int i = 2; i < n; ++i ) {
            client *c = &clients[who[i]];
            if( c->used && c->s == (sock_t)p[i].fd && (p[i].revents & (POLLIN|POLLHUP|POLLERR)) ) on_read(c);
            if( c->used && c->s == (sock_t)p[i].fd && c->outlen ) on_write(c);
        }
        if( now != last ) {
            for( int i = 0; i < MAX_CLIENTS; ++i ) {
                client *c = &clients[i]; if( !c->used ) continue;
                c->credit += 2.0 * (last ? (double)(now - last) : 0); if( c->credit > 20 ) c->credit = 20;
                if( c->bye ) drop(c, "Too slow");
                else if( !c->registered && now - c->since > 30 ) drop(c, "Registration timeout");
                else if( now - c->seen > 150 ) drop(c, "Ping timeout");
                else if( now - c->seen > 90 && !c->pinged ) c->pinged = 1, say(c, "PING :" HOST);
            }
            last = now;
        }
    }
}
