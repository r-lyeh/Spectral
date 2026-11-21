// lobby: chat, people, invitations, rankings. talks to a Spectral server (net/server.c), or to any other IRC server
// (then, without rankings: see lobby.ours). no UI here: see app/lobby_ui.h
//
// there is a single channel per language: #spectral.en, #spectral.es...
// everybody enters as a guest, with a meaningless nick (zx7k2m9qa). a guest that does nothing sends nothing, and he is just a number for others.
// first time he does something (says hello, looks for a player...) his card goes to the channel before it: name, game and face.
// nobody is ever asked what he is doing. people who arrive later get his card next time that he does something.
//
// public IRC networks are shared with strangers. so lines are sent slowly (see: net/irc.h). some networks show the address of every user:
// ask their operators before pointing players to one of them
//
// how two players meet:
//   guest -> ZX ASK            (would you let me in?)
//   host  -> ZX YES <code>     host's user said yes. code: see uudp_token(). it holds his ip address, so it is never sent before that
//   guest -> ZX CODE <code>    both know each other now: both connect at the same time, so NATs let them in
//   host sends his machine, and game goes on for both. see: net/netplay.h
// codes can also be swapped by hand, with no server at all. see: lobby_invite()
//
// other messages: ZX HI <name> <zxdb-id> <flags> <title>    card. flags: 1 looking for somebody to play with, 2 has a face
//                 ZX FACE <text>                    goes after the card, when there is somebody who does not have it. see: avatar_encode()

enum { LOBBY_OFF, LOBBY_DIALING, LOBBY_LOGIN, LOBBY_ON };
enum { GAME_NONE, GAME_ASKED, GAME_OFFERED, GAME_CONNECTING, GAME_SYNC, GAME_ON }; // netplay session
enum { LOBBY_USERS = 1024, LOBBY_NAME = 25 /*20 bytes*/, LOBBY_LINES = 200, LOBBY_RANKS = 20 };
enum { ROOM_MAIN, ROOM_PRIVATE, LOBBY_ROOMS }; // last one is not a room, but a talk with somebody. name of the channel is his nick

typedef struct lobby_user { char nick[32], name[32], game[12], title[48]; uint8_t face[AVATAR_BYTES]; int has_face, card, looking, unread, met; } lobby_user; // name is empty in guests. met: he got our card. card: we got his one
typedef struct lobby_line { uint8_t room; char who[48], with[32]; char text[400]; } lobby_line; // who is empty in system messages. with: nick, in private talks
typedef struct lobby_rank { int rank; long long value; char id[24], title[64]; } lobby_rank;

static struct lobby {
    int state, open, room, unread, ours, looking, fails; uint64_t now, retry, since_on, announced; // ours: it is net/server.c
    int hi, changed, face_due; uint64_t hi_at, face_at; // hi: we are not a guest anymore. changed: our card is outdated. face_due: so is our face
    irc c; SDL_Thread *thread; volatile int dialed; uu_fd sock; char host[128]; int port;
    char rooms[LOBBY_ROOMS][33], names[LOBBY_ROOMS][48];
    lobby_user users[LOBBY_USERS];
    lobby_line lines[LOBBY_LINES]; int num_lines;
    char game[12], title[48]; // what we are playing
    uint8_t face[AVATAR_BYTES]; int has_face; avatar_photo photo; // photo: what face was made from
    // rankings
    char rank_name[16]; lobby_rank ranks[LOBBY_RANKS]; int num_ranks, ranks_done;
    // netplay
    int net, gstate, host_role, peer, manual; uint64_t since; char friend_[32], friend_name[48], code[32], sas[96], asking[32], asking_name[48]; // nicks, and how to show them
    uint8_t key[32]; int has_key;
    netplay np; int lost; uint64_t signature;
    // host program callbacks
    void (*on_ask)(const char *nick);       // somebody wants to join. answer with lobby_answer()
    void (*on_error)(const char *text);
} lobby = { .net = -1, .peer = -1 };

static uint64_t lobby_ms(void) { return SDL_GetTicks() + 1; }

// remote text gets drawn by our UI, which has control codes. keep valid utf8 and printable stuff only
static char *lobby_clean(char *out, int size, const char *in) {
    char *o = out, *end = out + size - 5;
    for( const byte *s = (const byte*)in; *s && o < end; ) {
        int n = *s < 0x80 ? 1 : (*s & 0xe0) == 0xc0 && *s >= 0xc2 ? 2 : (*s & 0xf0) == 0xe0 ? 3 : (*s & 0xf8) == 0xf0 && *s <= 0xf4 ? 4 : 0, ok = n;
        for( int i = 1; i < n; ++i ) if( (s[i] & 0xc0) != 0x80 ) { ok = 0; break; }
        if( !ok ) { *o++ = '?'; ++s; continue; }
        if( n == 1 ) { *o++ = *s == '~' || *s == '`' ? '-' : *s < 32 || *s == 127 ? ' ' : *s; ++s; continue; }
        while( n-- ) *o++ = *s++;
    }
    return *o = 0, out;
}
static void lobby_print(int room, const char *who, const char *text) {
    if( lobby.num_lines == LOBBY_LINES ) memmove(lobby.lines, lobby.lines + 1, sizeof(lobby.lines[0]) * --lobby.num_lines);
    lobby_line *l = &lobby.lines[lobby.num_lines++];
    l->room = room; lobby_clean(l->who, sizeof(l->who), who); lobby_clean(l->text, sizeof(l->text), text);
    snprintf(l->with, sizeof(l->with), "%s", room == ROOM_PRIVATE ? lobby.rooms[ROOM_PRIVATE] : "");
    if( !lobby.open && who[0] ) lobby.unread++;
}
int lobby_blocked(const char *nick) { // ZX_BLOCKED is a list of nicks
    int n = strlen(nick);
    for( const char *s = ZX_BLOCKED ? ZX_BLOCKED : ""; *s; s += strspn(s, " ") ) { int len = (int)strcspn(s, " "); if( len == n && !strncasecmp(s, nick, n) ) return 1; s += len; }
    return 0;
}
void lobby_block(const char *nick, int on) {
    char b[4096] = ""; int n = 0, len;
    for( const char *s = ZX_BLOCKED ? ZX_BLOCKED : ""; *s; s += len, s += strspn(s, " ") ) {
        len = (int)strcspn(s, " "); if( len == (int)strlen(nick) && !strncasecmp(s, nick, len) ) continue;
        if( len && n + len < 4000 ) n += snprintf(b + n, sizeof(b) - n, "%s%.*s", n ? " " : "", len, s);
    }
    if( on ) snprintf(b + n, sizeof(b) - n, "%s%s", n ? " " : "", nick);
    if( ZX_BLOCKED ) free(ZX_BLOCKED); ZX_BLOCKED = strdup(b);
}
static lobby_user *lobby_find(const char *nick, int add) {
    lobby_user *empty = 0;
    for( int i = 0; i < LOBBY_USERS; ++i ) { lobby_user *u = &lobby.users[i]; if( !strcmpi(u->nick, nick) ) return u; if( !u->nick[0] && !empty ) empty = u; }
    if( !add || !empty || !nick[0] ) return 0;
    memset(empty, 0, sizeof(*empty)); snprintf(empty->nick, sizeof(empty->nick), "%s", nick);
    return empty;
}
static int lobby_room(const char *name) { return lobby.rooms[ROOM_MAIN][0] && !strcmpi(lobby.rooms[ROOM_MAIN], name) ? ROOM_MAIN : -1; }
static const char *lobby_me(void) { static char b[LOBBY_NAME]; lobby_clean(b, sizeof(b), ZX_NICK ? ZX_NICK : ""); for( char *p = b; *p; ++p ) if( *p == ' ' ) *p = '_'; return b; }
static const char *lobby_name(const char *nick) { // how to show somebody. anybody can choose any name, so repeated ones show the end of their nick too
    static char ring[8][48]; static int at; char *b = ring[at++ & 7];
    lobby_user *u = lobby_find(nick, 0); int me = !strcmpi(nick, lobby.c.nick), len = strlen(nick), same = 0;
    const char *name = me ? lobby_me() : u && u->name[0] ? u->name : nick;
    if( name != nick ) {
        same = !me && !strcmpi(name, lobby_me());
        for( int i = 0; i < LOBBY_USERS && !same; ++i ) same = lobby.users[i].name[0] && strcmpi(lobby.users[i].nick, nick) && !strcmpi(lobby.users[i].name, name);
    }
    snprintf(b, 48, same && !me ? "%s(%s)" : "%s", name, nick + (len > 3 ? len - 3 : 0));
    return b;
}
static const char *lobby_language(void) { // room to join. user's choice, or language of the system
    static char lang[4]; const char *s = ZX_ROOM && ZX_ROOM[0] ? ZX_ROOM : 0; int n = 0;
    if( !s ) { static char os[4]; if( !os[0] ) { strcpy(os, "en"); SDL_Locale **loc = SDL_GetPreferredLocales(&n); if( loc && n > 0 && loc[0]->language && strlen(loc[0]->language) > 1 ) snprintf(os, sizeof(os), "%s", loc[0]->language); SDL_free(loc); } s = os; }
    for( n = 0; n < 3 && isalpha((byte)s[n]); ++n ) lang[n] = tolower((byte)s[n]); lang[n] = 0;
    return n < 2 ? "en" : lang;
}
static void lobby_join(void) { // enters room of our language, as a guest
    char room[33], name[8]; snprintf(room, sizeof(room), "#spectral.%s", lobby_language()), snprintf(name, sizeof(name), "%s", lobby_language());
    if( !strcmp(lobby.rooms[ROOM_MAIN], room) ) return;
    if( lobby.rooms[ROOM_MAIN][0] && lobby.state == LOBBY_ON ) irc_send(&lobby.c, "PART %s", lobby.rooms[ROOM_MAIN]);
    memset(lobby.users, 0, sizeof(lobby.users)); lobby.hi = lobby.looking = 0, lobby.face_at = 0;
    int kept = 0; for( int i = 0; i < lobby.num_lines; ++i ) if( lobby.lines[i].room != ROOM_MAIN ) lobby.lines[kept++] = lobby.lines[i]; lobby.num_lines = kept;
    for( char *p = name; *p; ++p ) *p = toupper(*p);
    strcpy(lobby.rooms[ROOM_MAIN], room), strcpy(lobby.names[ROOM_MAIN], name);
    if( lobby.state == LOBBY_ON ) irc_send(&lobby.c, "JOIN %s", room);
}
static void lobby_people(int *guests, int *users) { *guests = *users = 0; for( int i = 0; i < LOBBY_USERS; ++i ) if( lobby.users[i].nick[0] ) ++*(lobby.users[i].name[0] ? users : guests); }

void lobby_talk(const char *nick, int show) { // private talk with somebody
    snprintf(lobby.rooms[ROOM_PRIVATE], sizeof(lobby.rooms[0]), "%s", nick), snprintf(lobby.names[ROOM_PRIVATE], sizeof(lobby.names[0]), "%s", nick[0] ? lobby_name(nick) : "");
    if( show ) lobby.room = nick[0] ? ROOM_PRIVATE : ROOM_MAIN;
}
static void lobby_heard(const char *from, const char *text) { // somebody says something in private
    char talk[32]; snprintf(talk, sizeof(talk), "%s", lobby.rooms[ROOM_PRIVATE]);
    int same = !strcmpi(talk, from), busy = lobby.open && lobby.room == ROOM_PRIVATE;
    lobby_talk(from, 0); lobby_print(ROOM_PRIVATE, lobby_name(from), text);
    if( !same && busy ) lobby_talk(talk, 0); // do not move him to other talk while he is typing
    lobby_user *u = lobby_find(from, 0); if( u && !(same && busy) ) u->unread++;
}
static void lobby_card(const char *to) { irc_send(&lobby.c, "PRIVMSG %s :\1ZX HI %s %s %d %s\1", to, lobby_me(), lobby.game[0] ? lobby.game : "0", lobby.looking | lobby.has_face << 1, lobby.title); }
static void lobby_send_face(const char *to) { char b[AVATAR_TEXT + 1]; avatar_encode(b, lobby.face); if( lobby.has_face ) irc_later(&lobby.c, "PRIVMSG %s :\1ZX FACE %s\1", to, b); }
static void lobby_hi(void) { // to be called before doing anything in the room: tells who we are, if somebody there does not know
    if( lobby.state != LOBBY_ON || !lobby_me()[0] ) return;
    int unmet = 0; for( int i = 0; i < LOBBY_USERS; ++i ) unmet += lobby.users[i].nick[0] && !lobby.users[i].met;
    if( lobby.hi && !lobby.changed && (!unmet || lobby.now - lobby.hi_at < 20000) ) return;
    lobby_card(lobby.rooms[ROOM_MAIN]);
    if( unmet || !lobby.hi ) lobby.face_due = 1; // see: lobby_update()
    lobby.hi = 1, lobby.changed = 0, lobby.hi_at = lobby.now;
    for( int i = 0; i < LOBBY_USERS; ++i ) lobby.users[i].met = 1;
    lobby_user *me = lobby_find(lobby.c.nick, 1); if( me ) snprintf(me->name, sizeof(me->name), "%s", lobby_me());
}
static void lobby_meet(const char *nick) { // same, but just for one person
    lobby_user *u = lobby_find(nick, 0); if( u && !u->met && lobby_me()[0] ) lobby_card(nick), lobby_send_face(nick), u->met = 1;
}
void lobby_changed(void) { lobby.changed = 1; } // guests keep silent. see: lobby_update()

void lobby_look(int on) { // looking for somebody to play with
    lobby.looking = on; lobby.changed = 1; lobby_hi();
    if( !on || lobby.state != LOBBY_ON || (lobby.announced && lobby.now - lobby.announced < 300000) ) return;
    lobby.announced = lobby.now;
    char t[96]; snprintf(t, sizeof(t), "wants to play %s with somebody", lobby.title[0] ? lobby.title : "something");
    irc_send(&lobby.c, "PRIVMSG %s :\1ACTION %s\1", lobby.rooms[ROOM_MAIN], t); lobby_print(ROOM_MAIN, lobby_me(), t); // anybody can read it, no matter what program they use
}

void lobby_playing(const char *id, const char *title) { // to be called often. tells others when it changes
    if( !strcmp(lobby.game, id) ) return;
    snprintf(lobby.game, sizeof(lobby.game), "%s", id), lobby_clean(lobby.title, sizeof(lobby.title), title);
    lobby_changed();
}
void lobby_say(const char *text) {
    if( lobby.state != LOBBY_ON || !text[0] ) return;
    char to[32]; int n = 0;
    if( sscanf(text, "/msg %31s %n", to, &n) == 1 && n && text[n] && to[0] != '#' ) { // "/msg NickServ help" too
        text += n;
        for( int i = 0; i < LOBBY_USERS; ++i ) if( lobby.users[i].name[0] && !strcmpi(lobby.users[i].name, to) ) { snprintf(to, sizeof(to), "%s", lobby.users[i].nick); break; }
        lobby_talk(to, 1), lobby_meet(to);
        int service = strlen(to) > 4 && !strcmpi(to + strlen(to) - 4, "serv"); // it may be a password
        irc_send(&lobby.c, "PRIVMSG %s :%.380s", to, text); lobby_print(ROOM_PRIVATE, lobby_me(), service ? "(sent)" : text); return;
    }
    if( text[0] == '/' && text[1] != '/' && strncmp(text, "/me ", 4) ) { lobby_print(lobby.room, "", "Commands: /me text, /msg name text"); return; }
    if( lobby.room == ROOM_MAIN ) lobby_hi(); else lobby_meet(lobby.rooms[lobby.room]);
    if( !strncmp(text, "/me ", 4) ) irc_send(&lobby.c, "PRIVMSG %s :\1ACTION %.380s\1", lobby.rooms[lobby.room], text + 4);
    else irc_send(&lobby.c, "PRIVMSG %s :%.380s", lobby.rooms[lobby.room], text);
    lobby_print(lobby.room, lobby_me(), text + (strncmp(text, "/me ", 4) ? 0 : 4));
}
void lobby_love(int id, int hearts, const char *title) { if( lobby.ours ) irc_later(&lobby.c, "LOVE %d %d :%.60s", id, hearts, title); }
void lobby_score(int id, long long points, const char *title) { if( lobby.ours && lobby_me()[0] ) irc_later(&lobby.c, "NAME %s", lobby_me()), irc_later(&lobby.c, "SCORE %d %lld :%.60s", id, points, title); }
void lobby_top(const char *list, const char *arg) {
    lobby.num_ranks = 0, lobby.ranks_done = lobby.state != LOBBY_ON;
    snprintf(lobby.rank_name, sizeof(lobby.rank_name), "%s", list);
    irc_send(&lobby.c, "TOP %s %s", list, arg);
}
// ---- netplay session

static void lobby_game_over(const char *why) {
    if( lobby.gstate >= GAME_SYNC ) netgame_restore();
    if( lobby.peer >= 0 ) uudp_close(lobby.peer);
    netplay_stop(&lobby.np);
    if( lobby.net >= 0 ) uudp_close_socket(lobby.net); // also removes port mappings from router
    int was = lobby.gstate;
    lobby.net = lobby.peer = -1, lobby.gstate = GAME_NONE, lobby.code[0] = lobby.sas[0] = 0, lobby.lost = 0;
    if( was != GAME_NONE && why ) lobby_print(lobby.room, "", why);
    if( was != GAME_NONE && why && lobby.on_error ) lobby.on_error(why);
}
static int lobby_net_open(void) { // opens a port, and finds out our public address
    if( lobby.net >= 0 ) return 1;
    static int once; if( !once++ ) uudp_init();
    if( !lobby.has_key ) lobby.has_key = uudp_load_key(".Spectral/Spectral.key", lobby.key) == UUDP_OK;
    static char stun[160]; uudp_config cfg = {0};
    if( lobby.ours ) snprintf(stun, sizeof(stun), "%s:%d", lobby.host, lobby.port), cfg.stun[0] = stun; // our server. second one is a public one
    cfg.seckey = lobby.has_key ? lobby.key : NULL;
    cfg.max_message = 1 << 20, cfg.timeout_ms = 10000;
    cfg.refuse_incoming = 1; // only the friend whose code we have can get in
    lobby.net = uudp_socket_ex(&cfg);
    if( lobby.net < 0 ) return 0;
    char tmp[32]; uudp_token(lobby.net, tmp, sizeof(tmp)); // starts discovery
    return 1;
}
static void lobby_session(int state, int host_role, const char *nick) {
    lobby.gstate = state, lobby.host_role = host_role, lobby.since = lobby.now ? lobby.now : lobby_ms();
    snprintf(lobby.friend_, sizeof(lobby.friend_), "%s", nick), snprintf(lobby.friend_name, sizeof(lobby.friend_name), "%s", lobby_name(nick));
}
void lobby_ask(const char *nick) { // guest: ask to join his game
    if( lobby.gstate != GAME_NONE || lobby.state != LOBBY_ON ) return;
    if( !lobby_net_open() ) { if( lobby.on_error ) lobby.on_error("Cannot open a network port"); return; }
    lobby.manual = 0; lobby_session(GAME_ASKED, 0, nick);
    lobby_meet(nick); irc_send(&lobby.c, "PRIVMSG %s :\1ZX ASK\1", nick);
}
void lobby_answer(const char *nick, int yes) { // host: let him in?
    lobby.asking[0] = 0;
    if( !yes || lobby.gstate != GAME_NONE || !lobby_net_open() ) { irc_send(&lobby.c, "PRIVMSG %s :\1ZX NO\1", nick); return; }
    lobby.manual = 0; lobby_session(GAME_OFFERED, 1, nick); // code is sent as soon as we get it. see lobby_update()
}
int lobby_invite(int host_role) { // no server: users swap codes by hand (mail, phone...). lobby.code gets filled when it is ready
    if( lobby.gstate != GAME_NONE ) return 0;
    if( !lobby_net_open() ) return 0;
    lobby.manual = 1; lobby_session(GAME_OFFERED, host_role, "your friend");
    return 1;
}
int lobby_code(const char *code) { // we got the code of our friend
    if( lobby.net < 0 || lobby.gstate == GAME_NONE || lobby.gstate >= GAME_CONNECTING ) return 0;
    char c[40]; int n = 0; for( ; *code && n < 39; ++code ) if( *code > 32 ) c[n++] = *code; c[n] = 0;
    if( n < 20 || strspn(c, "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz-") != n ) return 0; // addresses are not accepted here
    lobby.peer = uudp_connect(lobby.net, c, NULL);
    if( lobby.peer < 0 ) return lobby.peer = -1, 0;
    lobby.gstate = GAME_CONNECTING, lobby.since = lobby.now;
    return 1;
}
void lobby_leave(void) {
    if( lobby.gstate != GAME_NONE && lobby.gstate < GAME_CONNECTING && !lobby.manual ) irc_send(&lobby.c, "PRIVMSG %s :\1ZX NO\1", lobby.friend_);
    lobby_game_over(NULL);
}

static uint64_t lobby_signature(void) { // changes if machine is altered by anything but netplay (reset, load, quickload, tape...)
    uint64_t v[] = { ticks, PC(cpu), voc_pos, voc_len, mic_on, ZX | ZX_PENTAGON, driveA.flipped, driveA.tracks, issue2, ZX_MULTIFACE, multiface_active }; // plain integers
    return netgame_fnv(1469598103934665603ull, v, sizeof(v));
}
static void lobby_net_update(void) {
    if( lobby.net < 0 ) return;
    // did user reset, load other game, etc? host sends his new machine. guest gets machine back from host.
    // to be checked before reading any message, since they may replace our machine
    if( lobby.np.state != NETPLAY_OFF && lobby.signature != lobby_signature() ) netplay_resync(&lobby.np), lobby.signature = lobby_signature();
    uudp_update(lobby.net, lobby.now);
    for( uudp_event_t e; lobby.net >= 0 && uudp_event(lobby.net, &e); ) {
        if( e.type == UUDP_EV_TOKEN && strcmp(lobby.code, e.text) ) {
            int first = !lobby.code[0];
            snprintf(lobby.code, sizeof(lobby.code), "%s", e.text);
            if( first && !lobby.manual && lobby.gstate == GAME_OFFERED ) irc_send(&lobby.c, "PRIVMSG %s :\1ZX YES %s\1", lobby.friend_, lobby.code);
        }
        if( e.type == UUDP_EV_SAS ) snprintf(lobby.sas, sizeof(lobby.sas), "%s", e.text);
        if( e.type == UUDP_EV_CONNECTED && lobby.gstate == GAME_CONNECTING ) {
            lobby.peer = e.peer, lobby.gstate = GAME_SYNC, lobby.since = lobby.now;
            netgame_backup.active = 0; netgame_get_options(netgame_backup.options), netgame_backup.active = 1;
            netplay_start(&lobby.np, e.peer, lobby.host_role, netgame_machine(), 2);
            lobby.signature = lobby_signature();
            lobby.looking = 0;
            if( !lobby.manual && lobby.ours ) irc_later(&lobby.c, "NAME %s", lobby_me()), irc_later(&lobby.c, "MATCH %s", lobby.friend_);
        }
        if( e.type == UUDP_EV_DISCONNECTED ) {
            lobby_game_over(e.reason == UUDP_BYE ? "Your friend left the game" : e.reason == UUDP_UNREACHABLE ? "Routers do not let you two play together" :
                e.reason == UUDP_BAD_KEY ? "Somebody else answered! Code does not match" : e.reason == UUDP_VERSION_MISMATCH ? "Your friend uses other version of Spectral" :
                lobby.gstate == GAME_CONNECTING ? "Cannot reach your friend" : "Connection lost");
            return;
        }
    }
    static uint8_t msg[1 << 20];
    for( int from, n; lobby.net >= 0 && (n = uudp_recv(lobby.net, &from, msg, sizeof(msg))) != UUDP_AGAIN && n != UUDP_ERR; ) {
        if( n < 0 || from != lobby.peer ) break;
        netplay_message(&lobby.np, msg, n);
        if( lobby.np.state == NETPLAY_PLAY && lobby.gstate == GAME_SYNC ) lobby.gstate = GAME_ON;
        lobby.signature = lobby_signature();
    }
    if( lobby.np.failed ) { lobby_game_over("Your friend uses other version of Spectral"); return; }
    if( lobby.gstate != GAME_NONE && lobby.gstate < GAME_ON && lobby.now - lobby.since > (lobby.manual && lobby.gstate == GAME_OFFERED ? 900000u : 90000u) ) lobby_game_over("No answer");
}
int lobby_playing_together(void) { return lobby.gstate == GAME_SYNC || lobby.gstate == GAME_ON; }

int lobby_frame(int neutral) { // runs instead of frame() while playing together. neutral: user is busy with some menu. returns 0 if there is no new frame
    netplay_input in; netgame_read_input(&in); if( neutral ) netplay_neutral(&in);
    int ok = netplay_frame(&lobby.np, &in);
    lobby.signature = lobby_signature();
    lobby.lost = ok ? 0 : lobby.lost + 1;
    return ok;
}

// ---- irc

static const char *lobby_nick(int attempt) { // 9 letters fit everywhere. it is always the same one in a given server (so people can block it), and tells nothing about us
    static char nick[10]; uint8_t h[8]; char salt[160]; snprintf(salt, sizeof(salt), "nick %s %d", lobby.host, attempt);
    if( lobby.has_key ) crypto_blake2b_keyed(h, 8, lobby.key, 32, (const uint8_t*)salt, strlen(salt)); else for( int i = 0; i < 8; ++i ) h[i] = rand() >> 4 ^ (int)(lobby.now >> i);
    strcpy(nick, "zx"); for( int i = 0; i < 7; ++i ) nick[2+i] = "abcdefghjkmnpqrstuvwxyz023456789"[h[i] & 31]; nick[9] = 0;
    return nick;
}
static void lobby_on_line(irc *c, const char *from, const char *cmd, char **a, int n) {
    int num = atoi(cmd);
    if( num == 1 ) {
        lobby.state = LOBBY_ON, lobby.since_on = lobby.now, lobby.hi = lobby.changed = lobby.face_due = 0, lobby.face_at = 0; lobby_print(ROOM_MAIN, "", "Connected");
        irc_send(c, "JOIN %s", lobby.rooms[ROOM_MAIN]);
    }
    else if( num == 5 ) { for( int i = 1; i < n; ++i ) if( !strcmp(a[i], "SPECTRAL=1") ) lobby.ours = 1, c->burst = 12, c->rate = 1.8f; } // it is less strict
    else if( num == 433 && !c->registered && ++c->tries <= 5 ) irc_send(c, "NICK %s", lobby_nick(c->tries));
    else if( (num == 433 || num == 432) && !c->registered ) { irc_close(c); lobby.state = LOBBY_OFF, ZX_LOBBY = 0; if( lobby.on_error ) lobby.on_error("Server does not let us in"); }
    else if( num == 353 ) {
        if( lobby_room(a[2]) < 0 ) return;
        for( char *nick = strtok(a[3], " "); nick; nick = strtok(0, " ") ) lobby_find(nick + strspn(nick, "~&@%+!"), 1);
    }
    else if( num == 403 || num == 405 || num == 471 || num == 473 || num == 474 || num == 475 || num == 477 ) lobby_print(ROOM_MAIN, "", va("Cannot enter %s: %s", a[1], a[n-1]));
    else if( num == 404 || num == 531 ) lobby_print(lobby.room, "", va("Not sent: %s", a[n-1]));
    else if( !strcmp(cmd, "ERROR") ) lobby_print(ROOM_MAIN, "", a[0]);
    else if( !strcmp(cmd, "JOIN") ) {
        if( lobby_room(a[0]) >= 0 ) lobby_find(from, 1);
    }
    else if( !strcmp(cmd, "PART") || !strcmp(cmd, "KICK") ) {
        const char *who = cmd[0] == 'P' ? from : a[1];
        int r = lobby_room(a[0]); lobby_user *u = lobby_find(who, 0); if( r >= 0 && u ) memset(u, 0, sizeof(*u));
        if( cmd[0] == 'K' && r >= 0 && !strcmpi(who, c->nick) ) lobby.hi = 0, lobby_print(r, "", va("%s takes you out of this room: %s", from, a[2]));
    }
    else if( !strcmp(cmd, "QUIT") ) { lobby_user *u = lobby_find(from, 0); if( u ) memset(u, 0, sizeof(*u)); }
    else if( !strcmp(cmd, "NICK") ) {
        lobby_user *u = lobby_find(from, 0);
        if( !strcmpi(from, c->nick) ) snprintf(c->nick, sizeof(c->nick), "%s", a[0]); // services do this
        if( u ) snprintf(u->nick, sizeof(u->nick), "%s", a[0]);
        if( !strcmpi(from, lobby.rooms[ROOM_PRIVATE]) ) { for( int i = 0; i < lobby.num_lines; ++i ) if( !strcmpi(lobby.lines[i].with, from) ) snprintf(lobby.lines[i].with, sizeof(lobby.lines[i].with), "%s", a[0]); lobby_talk(a[0], 0); }
        if( !strcmpi(from, lobby.friend_) ) snprintf(lobby.friend_, sizeof(lobby.friend_), "%s", a[0]);
        if( !strcmpi(from, lobby.asking) ) snprintf(lobby.asking, sizeof(lobby.asking), "%s", a[0]);
    }
    else if( num == 800 && n >= 5 ) {
        if( strcmp(a[1], lobby.rank_name) || lobby.num_ranks >= LOBBY_RANKS ) return;
        lobby_rank *k = &lobby.ranks[lobby.num_ranks++]; k->rank = atoi(a[2]), k->value = atoll(a[3]);
        lobby_clean(k->id, sizeof(k->id), a[4]), lobby_clean(k->title, sizeof(k->title), a[5]);
    }
    else if( num == 801 ) lobby.ranks_done = 1;
    else if( num == 802 || num == 481 ) lobby_print(lobby.room, "", a[n-1]);
    else if( num == 421 && lobby.rank_name[0] ) lobby.ranks_done = 1;
    else if( num == 439 ) { // too many different people in a short time. some networks do not allow that
        if( !strcmpi(a[1], lobby.rooms[ROOM_PRIVATE]) ) lobby_print(ROOM_PRIVATE, "", "Not sent. Try again in two minutes");
        if( lobby.gstate == GAME_ASKED && !strcmpi(a[1], lobby.friend_) ) lobby_game_over("Server is busy. Try again in two minutes");
    }
    else if( num == 401 && lobby.gstate == GAME_ASKED ) lobby_game_over("Your friend is gone");
    else if( num == 401 && !strcmpi(a[1], lobby.rooms[ROOM_PRIVATE]) ) lobby_print(ROOM_PRIVATE, "", "Is not here");
    else if( !strcmp(cmd, "NOTICE") && a[0][0] == '#' ) { if( lobby.ours && !strcmp(from, "spectral") ) lobby_print(ROOM_MAIN, "", a[1]); }
    else if( !strcmp(cmd, "NOTICE") ) { if( c->registered && !strchr(from, '.') && a[1][0] != 1 && !lobby_blocked(from) && (lobby_find(from, 0) || !strcmpi(from, lobby.rooms[ROOM_PRIVATE]) || !strcmpi(from, "NickServ")) ) lobby_heard(from, a[1]); } // services talk like this
    else if( !strcmp(cmd, "PRIVMSG") && n >= 2 ) {
        int r = lobby_room(a[0]); char *t = a[1];
        if( lobby_blocked(from) ) return;
        if( r >= 0 && strncmp(t, "\1", 1) ) { lobby_user *u = lobby_find(from, 1); if( u && !u->name[0] ) lobby_clean(u->name, sizeof(u->name), from); } // he uses other program, so he has no card
        int known = lobby_find(from, 0) || !strcmpi(from, lobby.rooms[ROOM_PRIVATE]); // private messages from people that share no room with us are ignored
        if( !strncmp(t, "\1VERSION", 8) && r < 0 ) { static uint64_t when; if( !when || lobby.now - when > 10000 ) when = lobby.now, irc_later(c, "NOTICE %s :\1VERSION Spectral " SPECTRAL "\1", from); return; } // networks ask for it
        if( !strncmp(t, "\1ACTION ", 8) ) { t += 8; t[strcspn(t, "\1")] = 0; if( r >= 0 ) lobby_print(r, lobby_name(from), t); else if( known ) lobby_heard(from, t); return; }
        if( strncmp(t, "\1ZX ", 4) ) { if( t[0] == 1 ) return; if( r >= 0 ) lobby_print(r, lobby_name(from), t); else if( known ) lobby_heard(from, t); return; }
        t += 4; t[strcspn(t, "\1")] = 0;
        lobby_user *u = lobby_find(from, 0); if( !u ) return; // we share no room
        int mate = !strcmpi(from, lobby.friend_) && !lobby.manual;
        if( !strncmp(t, "HI ", 3) ) {
            char name[32], game[12]; int flags = 0, at = 0;
            if( sscanf(t, "HI %31s %11s %d%n", name, game, &flags, &at) != 3 || !at ) return;
            lobby_clean(u->name, LOBBY_NAME, name), snprintf(u->game, sizeof(u->game), "%s", game), lobby_clean(u->title, sizeof(u->title), t[at] ? t + at + 1 : "");
            u->card = 1, u->looking = flags & 1; if( !(flags & 2) ) u->has_face = 0;
            if( !strcmpi(from, lobby.rooms[ROOM_PRIVATE]) ) lobby_talk(from, 0); // updates his name
        }
        else if( !strncmp(t, "FACE ", 5) ) { if( avatar_decode(u->face, t + 5) ) u->has_face = 1; }
        else if( !strcmp(t, "ASK") ) {
            if( lobby.gstate != GAME_NONE || lobby.asking[0] ) irc_send(c, "PRIVMSG %s :\1ZX NO\1", from); // busy
            else snprintf(lobby.asking, sizeof(lobby.asking), "%s", u->nick), snprintf(lobby.asking_name, sizeof(lobby.asking_name), "%s", lobby_name(from)), lobby.on_ask ? lobby.on_ask(lobby.asking) : (void)0;
        }
        else if( !strcmp(t, "NO") && mate ) { if( lobby.gstate == GAME_ASKED ) lobby_game_over("Your friend cannot play right now"); else if( lobby.gstate == GAME_OFFERED ) lobby_game_over("Your friend changed his mind"); }
        else if( !strncmp(t, "YES ", 4) && mate && lobby.gstate == GAME_ASKED ) {
            if( lobby.code[0] ) { irc_send(c, "PRIVMSG %s :\1ZX CODE %s\1", from, lobby.code); if( !lobby_code(t + 4) ) lobby_game_over("Bad code"); }
            else lobby_game_over("Cannot find out your public address"); // discovery takes ~1 second, and people are slower than that
        }
        else if( !strncmp(t, "CODE ", 5) && mate && lobby.gstate == GAME_OFFERED && lobby.host_role ) { if( !lobby_code(t + 5) ) lobby_game_over("Bad code"); }
    }
}

static int lobby_dial(void *arg) { lobby.sock = irc_dial(lobby.host, lobby.port); SDL_MemoryBarrierRelease(); lobby.dialed = 1; return 0; }

static avatar_filter lobby_filter(void) { avatar_filter f = { CLAMP(ZX_FACE_COLORS, 0, AVATAR_COLORS-1), CLAMP(ZX_FACE_HUE, 0, 11), CLAMP(ZX_FACE_LIGHT, 0, 100), CLAMP(ZX_FACE_CONTRAST, 0, 100), CLAMP(ZX_FACE_DITHER, 0, AVATAR_DITHERS-1), !!ZX_FACE_MIRROR }; return f; }
static void lobby_face_make(void) { avatar_filter f = lobby_filter(); avatar_make(lobby.face, lobby.photo, &f); lobby.has_face = 1; }
static void lobby_face_load(void) { // from last session. just once: it may have been changed since then
    static int loaded; if( loaded ) return; loaded = 1;
    int ok = 0; for( FILE *f = fopen(".Spectral/Spectral.photo", "rb"); f; fclose(f), f = 0 ) ok = fread(lobby.photo, 1, sizeof(lobby.photo), f) == sizeof(lobby.photo);
    if( ok ) lobby_face_make();
}
void lobby_update(void) { // once per frame
    lobby.now = lobby_ms();
    lobby.c.on_line = lobby_on_line;

    if( !ZX_LOBBY && lobby.state != LOBBY_OFF && lobby.state != LOBBY_DIALING ) {
        irc_send(&lobby.c, "QUIT"); irc_update(&lobby.c, lobby.now); irc_close(&lobby.c);
        lobby.state = LOBBY_OFF, lobby.ours = lobby.looking = 0; memset(lobby.users, 0, sizeof(lobby.users));
    }
    if( lobby.state == LOBBY_OFF && ZX_LOBBY && ZX_SERVER && ZX_SERVER[0] && lobby.now >= lobby.retry ) {
        static int once; if( !once++ ) uudp_init(); // winsock
        if( !lobby.has_key ) lobby.has_key = uudp_load_key(".Spectral/Spectral.key", lobby.key) == UUDP_OK;
        snprintf(lobby.host, sizeof(lobby.host), "%s", ZX_SERVER); lobby.port = 6667;
        if( strrchr(lobby.host, ':') ) lobby.port = atoi(strrchr(lobby.host, ':') + 1), *strrchr(lobby.host, ':') = 0;
        lobby_join();
        lobby_face_load();
        lobby.dialed = 0, lobby.state = LOBBY_DIALING;
        lobby.thread = SDL_CreateThread(lobby_dial, "lobby", NULL);
        if( !lobby.thread ) lobby.state = LOBBY_OFF, lobby.retry = lobby.now + 30000;
    }
    if( lobby.state == LOBBY_DIALING && lobby.dialed ) {
        SDL_WaitThread(lobby.thread, NULL); lobby.thread = 0;
        lobby.state = LOBBY_OFF;
        if( lobby.sock == UU_BADFD ) { lobby.retry = lobby.now + 30000; if( ZX_LOBBY ) lobby_print(ROOM_MAIN, "", "Cannot connect to server. Trying again soon..."); }
        else if( !ZX_LOBBY ) uu_closefd(lobby.sock);
        else {
            // password is made from user's key, and it is different in every server
            char pass[40] = ""; uint8_t h[16];
            if( lobby.has_key ) { crypto_blake2b_keyed(h, 16, lobby.key, 32, (const uint8_t*)lobby.host, strlen(lobby.host)); for( int i = 0; i < 16; ++i ) sprintf(pass + i * 2, "%02x", h[i]); }
            irc_start(&lobby.c, lobby.sock, lobby_nick(0), pass); lobby.state = LOBBY_LOGIN;
        }
    }
    if( lobby.state == LOBBY_LOGIN || lobby.state == LOBBY_ON ) if( !irc_update(&lobby.c, lobby.now) && lobby.state != LOBBY_OFF ) {
        if( lobby.state == LOBBY_ON && lobby.now - lobby.since_on > 60000 ) lobby.fails = 0; // if we get rejected, do not insist
        lobby.state = LOBBY_OFF, lobby.ours = 0, lobby.retry = lobby.now + (lobby.fails < 5 ? 10000 << lobby.fails++ : 300000); memset(lobby.users, 0, sizeof(lobby.users));
        lobby_print(ROOM_MAIN, "", "Connection to server is lost. Trying again...");
    }
    if( lobby.hi && lobby.changed && lobby.now - lobby.hi_at > 30000 ) lobby_hi(); // other game, name or face. once in a while
    if( lobby.state == LOBBY_ON && lobby.hi && lobby.face_due && (!lobby.face_at || lobby.now - lobby.face_at > 60000) ) lobby.face_due = 0, lobby.face_at = lobby.now, lobby_send_face(lobby.rooms[ROOM_MAIN]);
    lobby_net_update();
}
void lobby_quit(void) { // on exit
    lobby_leave(); if( lobby.state == LOBBY_ON ) irc_send(&lobby.c, "QUIT"), irc_update(&lobby.c, lobby.now); irc_close(&lobby.c); lobby.state = LOBBY_OFF;
}
