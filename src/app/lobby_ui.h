// menu pages to play together: chat, people, rankings, avatar editor, and invitations. see net/lobby.h
// commands start with L. they are listed in lobby_command()

#ifndef LOBBY_SERVER
#define LOBBY_SERVER "" // default server, "host" or "host:port". see net/server.c
#endif

static char lobby_text[380];   // line being typed
static int  lobby_scroll;
static char lobby_who[32];     // person being displayed

static void lobby_draw_face(Tigr *dst, int x, int y, const uint8_t *face, int num, int den) { // scaled by num/den
    for( int j = 0; j < AVATAR_H * num / den; ++j ) for( int i = 0; i < AVATAR_W * num / den; ++i ) {
        int rgb[3], sum[3] = {0}, n = den > num ? den / num : 1; // smaller ones are averaged: skipping pixels ruins dithering
        for( int k = 0; face && k < n * n; ++k ) avatar_color(avatar_pixel(face, i * den / num + k % n, j * den / num + k / n), rgb), sum[0] += rgb[0], sum[1] += rgb[1], sum[2] += rgb[2];
        for( int k = 0; k < 3; ++k ) rgb[k] = sum[k] / (n * n);
        if( x+i >= 0 && x+i < dst->w && y+j >= 0 && y+j < dst->h ) dst->pix[x+i + (y+j) * dst->w] = tigrRGB(rgb[0], rgb[1], rgb[2]);
    }
}
static int lobby_width(const char *text) { // pixels. ui_print(NULL) can only measure monospaced text
    int w = 0;
    while( *text ) {
        if( (byte)*text <= 7 || *text == '~' ) { ++text; continue; }
        if( *text == '\f' ) { ++w, ++text; continue; }
        unsigned glyph = 0; text = extract_utf32(text, &glyph); if( !glyph ) { ++text; continue; }
        w += theFontW - (((ui_widths_index(ui_find_index(glyph)) >> 8) & 255) + theFontPaddingW);
    }
    return w;
}
static int lobby_nick_color(const char *nick) { return 2 + fnv1a(nick, strlen(nick)) % 5; } // 1 is too dark
static const char *lobby_fit(const char *text, int w) { // truncates text to given width
    char b[256]; snprintf(b, sizeof(b), "%s", text);
    for( int n = strlen(b); n > 0 && lobby_width(b) > w; ) { do --n; while( n > 0 && (b[n] & 0xc0) == 0x80 ); b[n] = 0; }
    return va("%s", b);
}
static int lobby_wrap(Tigr *dst, int x, int y, int w, int indent, const char *text, int draw) { // returns number of rows
    int rows = 1, at = indent; rgba colors[2] = { ui_00.rgba, ui_ff.rgba };
    char word[260];
    while( *text ) {
        int n = strcspn(text, " "); n += text[n] == ' '; if( n > 256 ) n = 256;
        snprintf(word, sizeof(word), "%.*s", n, text);
        int ww = lobby_width(word);
        if( at + ww > w + 4 && at > 0 ) at = 0, ++rows;
        while( ww > w + 4 && n > 1 ) { do --n; while( n > 1 && (text[n] & 0xc0) == 0x80 ); word[n] = 0; ww = lobby_width(word); } // huge word
        if( draw ) ui_monospaced = 0, ui_print(dst, x + at, y + (rows-1) * 9, colors, word);
        at += ww, text += n;
    }
    return rows;
}

static int lobby_nameless() { // guests need no name until they do something. returns 1 if there is none yet, and asks for it
    if( lobby_me()[0] ) return 0;
    cmdkey = 'LNIK', cmdarg = 0; return 1;
}
static int lobby_type() { // keyboard. returns 1 if ENTER was used to send something
    int len = strlen(lobby_text), sent = 0;
    for( int i = 0; ; ++i ) {
        int c = key_char(i); if( !c ) break;
        if( key_pressed(TK_CONTROL) ) break;
        if( c == '\b' ) { while( len > 0 && (lobby_text[--len] & 0xc0) == 0x80 ) {} lobby_text[len] = 0; continue; }
        if( c < 32 ) continue;
        const char *utf8 = codepoint_to_utf8(c); int n = strlen(utf8);
        if( len + n < (int)sizeof(lobby_text) - 1 ) strcpy(lobby_text + len, utf8), len += n;
    }
    if( menu.enter && lobby_text[0] && lobby_nameless() ) menu.enter = 0;
    if( menu.enter && lobby_text[0] ) lobby_say(lobby_text), lobby_scroll = 0, lobby_text[0] = 0, menu.enter = 0, sent = 1;
    return sent;
}

static void lobby_ui_ask(const char *nick) { play('cam', 1); } // see: lobby_ui_question()
static void lobby_ui_error(const char *text) {
    if( menu_page() == PG_CODE ) menu_back();
    if( strlen(text) < 48 ) menu_tell(text); else ui_alert(va("%s\n", text));
}

static const uint8_t *lobby_face_of(lobby_user *u, int me) { return me ? lobby.has_face ? lobby.face : NULL : u->has_face ? u->face : NULL; }

// offline: how to start
static void menu_page_lobby_off() {
    int have = ZX_SERVER && ZX_SERVER[0], dialing = lobby.state != LOBBY_OFF, failed = !dialing && ZX_LOBBY;
    menu_begin("Together");
    if( ZX_LOBBY ) { if( menu_row(CLOSE_STR, "Disconnect", dialing ? "Wait..." : "No answer", failed ? "Server does not answer. Will try again.|ENTER Stop" : "Connecting...|ENTER Stop") ) cmdkey = 'LOFF'; }
    else if( menu_row(IC_WIFI, "Connect", NULL, "Meet other players.|ENTER Connect") ) cmdkey = 'LCON';
    menu_rule();
    if( lobby.gstate == GAME_NONE ) {
        if( menu_row(IC_MAN, "Invite a friend", NULL, "You host: they play on your machine.|ENTER Invite") ) cmdkey = 'LINV', cmdarg = "1";
        if( menu_row(IC_PLAY, "Join a friend", NULL, "They host: you play on theirs.|ENTER Join") ) cmdkey = 'LINV', cmdarg = "0";
    }
    else {
        if( lobby.manual && lobby.gstate < GAME_SYNC ) menu_link(IC_KEY, "By code", "Waiting", "Codes to swap with your friend.", PG_CODE);
        if( menu_row(CLOSE_STR, va("Leave %s", lobby.friend_name), NULL, "Stop playing together.|ENTER Leave") ) cmdkey = 'LBYE';
    }
    menu_rule();
    menu_link(IC_FACE, "My name and face", ZX_NICK && ZX_NICK[0] ? menu_fit(menu_clean(ZX_NICK), 60) : "None yet", "How others see you.", PG_FACE);
    if( menu_row(IC_GLOBE, "Server", have ? menu_fit(menu_clean(ZX_SERVER), 100) : "None yet", "Address of the community server.|ENTER Change") ) cmdkey = 'LSRV', cmdarg = 0;
    if( menu_row(IC_LOBBY, "Room", va("#spectral.%s", lobby_language()), "One for every language: en, es, pt...|ENTER Change") ) cmdkey = 'LROM', cmdarg = 0;
    menu_end();
    menu_side();
    menu_side_text(menu_white(), "Connect");
    menu_side_text(menu_gray(), "to chat, see who is here and join their games. You are a guest until you say something.\n\n");
    menu_side_text(menu_white(), "Invite or join");
    menu_side_text(menu_gray(), "works without a server: you swap a code with your friend.");
}

static void menu_page_lobby() {
    if( lobby.state != LOBBY_ON ) { menu_page_lobby_off(); return; }
    menu_full("Play together");
    int side = 126, px = _320 - side, H = menu_height(), bottom = H - 42, top = 52, cw = px - MENU_X - 14, *s = &menu.sel[PG_LOBBY];
    static int skip, at_people = 1;

    // rooms
    int x = MENU_X + 4;
    for( int i = 0; i < LOBBY_ROOMS; ++i ) if( lobby.rooms[i][0] ) {
        static const char *hints[] = { "Everybody here. Click again for other language.", "In private." };
        int private_ = i == ROOM_PRIVATE;
        const char *name = i == ROOM_MAIN ? va("%s", lobby.rooms[i]) : menu_fit(menu_clean(lobby.names[i]), 86); int w = menu_width(name) + 6;
        if( i == lobby.room ) tigrFill(ui, x - 3, 34, w, 13, ui_ff);
        menu_print(x, 37, i == lobby.room ? menu_black() : menu_white(), name);
        if( menu_inside(x - 3, 34, w, 13) ) { mouse_cursor(2); menu_line(hints[i]); if( menu.click ) { if( i == ROOM_MAIN && lobby.room == i ) cmdkey = 'LROM', cmdarg = 0; lobby.room = i, lobby_scroll = 0; } }
        x += w + 6;
        if( private_ ) { // close it
            menu_print(x - 4, 37, menu_gray(), CLOSE_STR);
            if( menu_inside(x - 6, 34, 13, 13) ) { mouse_cursor(2); menu_line("Close this talk."); if( menu.click ) lobby_talk("", lobby.room == ROOM_PRIVATE), menu.click = 0; }
        }
    }
    if( lobby.room == ROOM_PRIVATE && !menu.preview ) { lobby_user *u = lobby_find(lobby.rooms[ROOM_PRIVATE], 0); if( u ) u->unread = 0; }
    if( menu.tab ) { do lobby.room = (lobby.room + 1) % LOBBY_ROOMS; while( !lobby.rooms[lobby.room][0] ); lobby_scroll = 0; }
    tigrFill(ui, MENU_X, 48, px - MENU_X - 6, 1, ui_ff);

    // chat, from bottom to top
    if( menu.mx < px && menu.wheel ) lobby_scroll += menu.wheel > 0 ? 3 : -3;
    lobby_scroll += (menu.pgup - menu.pgdn) * 12; if( lobby_scroll < 0 ) lobby_scroll = 0;
    int y = bottom - 6, first = y, i = lobby.num_lines - 1; y += lobby_scroll * 9;
    for( ; i >= 0 && y > top; --i ) {
        lobby_line *l = &lobby.lines[i]; if( l->room != lobby.room || (l->room == ROOM_PRIVATE && strcmpi(l->with, lobby.rooms[ROOM_PRIVATE])) ) continue;
        int nw = l->who[0] ? lobby_width(l->who) + 6 : 0, rows = lobby_wrap(0, 0, 0, cw, nw, l->text, 0);
        y -= rows * 9;
        if( y >= top && y + rows * 9 <= first + 4 ) {
            rgba colors[2] = { ui_00.rgba, ui_ff.rgba };
            if( nw ) ui_monospaced = 0, ui_print(ui, MENU_X + 4, y, colors, va("%c%s", lobby_nick_color(l->who), l->who));
            lobby_wrap(ui, MENU_X + 4, y, cw, nw, l->text, 1);
        }
        y -= 2;
    }
    if( i < 0 && y >= top && lobby_scroll > 0 ) lobby_scroll -= 1; // end of history

    // what is being typed
    if( !num_options && !menu.preview ) lobby_type();
    ui_rect(ui, MENU_X, bottom, px - 8, bottom + 15);
    const char *t = lobby_text; while( lobby_width(t) > cw - 14 && *t ) { ++t; while( (*t & 0xc0) == 0x80 ) ++t; }
    rgba colors[2] = { ui_00.rgba, lobby_text[0] ? ui_ff.rgba : menu_gray() };
    ui_monospaced = 0; ui_print(ui, MENU_X + 5, bottom + 4, colors, lobby_text[0] ? va("%s%s", t, ZXFlashFlag ? "\xe2\x96\x81" : " ") : lobby.room == ROOM_PRIVATE ? "Only for them" : "Type here to say something");

    // people
    lobby_user *people[LOBBY_USERS]; int num = 0, fits = (H - 22 - 34) / 27, guests, users; lobby_people(&guests, &users);
    for( int k = 0; k < LOBBY_USERS; ++k ) if( lobby.users[k].name[0] && (lobby.room == ROOM_MAIN || !strcmpi(lobby.users[k].nick, lobby.rooms[ROOM_PRIVATE])) ) {
        lobby_user *u = &lobby.users[k]; int at = num++, rank = !!u->unread * 2 + u->looking; // who talked to us goes first, then who wants to play
        while( at > 0 && !!people[at-1]->unread * 2 + people[at-1]->looking < rank ) people[at] = people[at-1], --at;
        people[at] = u;
    }
    enum { B_LOOK, B_CODE, B_FACE, B_LEAVE, B_RANKS, BUTTONS_MAX }; const int BUTTONS = lobby.ours ? 5 : 4; // rankings need our own server
    const char *names[] = { lobby.looking ? "Looking..." : "Find player", "By code", "My face", "Leave", "Rankings" }, *icons[] = { IC_MAN, IC_KEY, IC_FACE, CLOSE_STR, IC_CROWN };
    const char *lines[] = { lobby.looking ? "You go first in their lists.|ENTER Stop" : "Tell others that you want to play.|ENTER Tell", "Play with a friend that is not here.|ENTER Open", "How others see you.|ENTER Open", "Leave the server.|ENTER Leave", "Most loved, most active, hi-scores.|ENTER Open" };
    *s += menu.down - menu.up; if( *s >= num ) *s += menu.right - menu.left;
    *s = CLAMP(*s, 0, num + BUTTONS - 1);
    if( menu.mx >= px && menu.wheel ) skip -= menu.wheel > 0 ? 1 : -1;
    if( (menu.up || menu.down) && *s < num ) { if( *s < skip ) skip = *s; if( *s >= skip + fits ) skip = *s - fits + 1; }
    skip = CLAMP(skip, 0, num > fits ? num - fits : 0);
    for( int k = skip; k < num && k < skip + fits; ++k ) {
        lobby_user *u = people[k]; int me = !strcmpi(u->nick, lobby.c.nick), py = 34 + (k - skip) * 27, on = menu_selected(k), chosen = 0;
        if( menu_inside(px, py, side - 8, 27) && !num_options ) { mouse_cursor(2); if( menu.moved || menu.click ) *s = k; if( menu.click ) chosen = 1; }
        if( on ) tigrFill(ui, px, py, side - 8, 26, ui_ff);
        const uint8_t *face = lobby_face_of(u, me);
        rgba ink = on ? menu_black() : menu_white();
        if( face ) lobby_draw_face(ui, px + 2, py + 1, face, 1, 2); else menu_print(px + 10, py + 9, ink, IC_FACE);
        const char *title = me ? lobby.title : u->title;
        menu_print(px + 30, py + 4, ink, menu_fit(menu_clean(lobby_name(u->nick)), side - 42));
        menu_print(px + 30, py + 14, on ? ink : menu_gray(), menu_fit(u->unread ? va("%d new", u->unread) : (me ? lobby.looking : u->looking) ? va("Join me! %s", title) : title[0] ? title : me || u->card ? "Browsing" : "Chatting", side - 42));
        if( on ) menu_line(me ? "That is you.|ENTER My face" : va("%s: talk, or play together.|ENTER Open", lobby_name(u->nick)));
        if( chosen || (on && menu.enter) ) {
            menu.enter = 0;
            if( me ) menu_push(PG_FACE); else snprintf(lobby_who, sizeof(lobby_who), "%s", u->nick), menu_push(PG_PERSON);
            return;
        }
    }
    menu_print_right(_320 - 10, 14, menu_gray(), va(guests == 1 ? "%d guest + %d user%s" : "%d guests + %d user%s", guests, users, users == 1 ? "" : "s"));
    if( !lobby.hi && lobby.room == ROOM_MAIN && num < fits - 1 ) { // still a guest
        int gy = 34 + num * 27 + 6; menu_print(px + 4, gy, menu_gray(), "You are a guest."); menu_print(px + 4, gy + 10, menu_gray(), "Say hello to be"); menu_print(px + 4, gy + 20, menu_gray(), "in this list.");
    }

    // buttons
    int total = 0, xs = MENU_X; for( int k = 0; k < BUTTONS; ++k ) total += menu_width(names[k]) + 21;
    int gap = (_320 - 2 * MENU_X - total) / (BUTTONS - 1); if( gap > 24 ) gap = 24;
    for( int k = 0; k < BUTTONS; ++k ) {
        int bx = xs, w = menu_width(names[k]) + 21; xs += w + gap; int by = H - 18, hover = menu_inside(bx, by, w, 15) && !num_options;
        if( hover ) { mouse_cursor(2); if( menu.moved || menu.click ) *s = num + k; }
        int on = menu_selected(num + k);
        if( on ) tigrFill(ui, bx, by, w, 15, ui_ff), menu_line(lines[k]);
        menu_print(bx + 4, by + 4, on ? menu_black() : menu_white(), icons[k]), menu_print(bx + 17, by + 4, on ? menu_black() : menu_white(), names[k]);
        if( (hover && menu.click) || (on && menu.enter) ) {
            menu.enter = menu.click = 0;
            if( k == B_LOOK && !lobby_nameless() ) lobby_look(!lobby.looking); if( k == B_CODE ) menu_push(PG_CODE); if( k == B_FACE ) menu_push(PG_FACE); if( k == B_LEAVE ) cmdkey = 'LOFF'; if( k == B_RANKS ) cmdkey = 'LTOP', cmdarg = "LOVE";
            return;
        }
    }
    if( lobby_text[0] ) menu_line(lobby.room == ROOM_PRIVATE ? "Not encrypted: who runs the server could read it.|ENTER Say" : lobby.hi ? "Everybody here will read it.|ENTER Say" : "Everybody here will know your name and game.|ENTER Say");
}

static void menu_page_person() {
    lobby_user *u = lobby_find(lobby_who, 0);
    menu_begin(va("%s", menu_clean(lobby_name(lobby_who))));
    if( !u ) { menu_note("Has left."); menu_end(); return; }
    int blocked = lobby_blocked(u->nick);
    if( blocked ) { if( menu_row(IC_OK, "Unblock", NULL, "Hear from them again.|ENTER Unblock") ) lobby_block(u->nick, 0); menu_end(); return; }
    if( u->card && lobby.gstate == GAME_NONE ) { if( menu_row(IC_PLAY, "Join their game", NULL, "They are asked first, and see your IP.|ENTER Ask") && !lobby_nameless() ) cmdkey = 'LASK', cmdarg = va("%s", u->nick); }
    if( menu_row(IC_LOBBY, "Talk in private", u->unread ? va("%d new", u->unread) : NULL, "Just you two.|ENTER Talk") && !lobby_nameless() ) { lobby_talk(u->nick, 1); menu_back(); return; }
    if( atoi(u->game) ) if( menu_row(IC_GHOST, "Same game, on my own", NULL, va("%s|ENTER Play", menu_fit(u->title, 260))) ) menu_play(va("#%d", atoi(u->game)), 0);
    menu_rule();
    if( menu_row(CLOSE_STR, "Block", NULL, "No messages, no invitations.|ENTER Block") ) { if( !strcmpi(lobby.rooms[ROOM_PRIVATE], u->nick) ) lobby_talk("", lobby.room == ROOM_PRIVATE); lobby_block(u->nick, 1); }
    menu_end();
    menu_side();
    const uint8_t *face = lobby_face_of(u, 0);
    if( face ) { lobby_draw_face(ui, MENU_W + 24, menu_side_y, face, 2, 1); menu_side_y += 106; }
    menu_side_text(menu_white(), menu_clean(lobby_name(u->nick)));
    menu_side_text(menu_gray(), !u->card ? "Uses other chat program" : u->title[0] ? va("Playing %s", u->title) : "Not playing anything known");
}

static void menu_page_code() { // no server: users swap codes by hand
    menu_begin("By code");
    if( lobby.gstate >= GAME_SYNC ) { menu_end(); if( !menu.preview ) menu_close(); return; }
    if( lobby.gstate == GAME_NONE ) {
        if( menu_row(IC_MAN, "Invite a friend", NULL, "You host: they play on your machine.|ENTER Invite") ) cmdkey = 'LINV', cmdarg = "1";
        if( menu_row(IC_PLAY, "Join a friend", NULL, "They host: you play on theirs.|ENTER Join") ) cmdkey = 'LINV', cmdarg = "0";
    } else {
        menu_note(lobby.host_role ? "They will join your game." : "You will join their game.");
        menu_note("1. Send them this code:");
        if( lobby.code[0] ) { menu_note(va("%s", lobby.code)); menu_do(IC_UP, "Copy my code", NULL, "To the clipboard. Only for your friend.|ENTER Copy", 'LCPY', 0); }
        else menu_note("Wait a moment...");
        menu_note("\n2. Copy the code that they send you, and:");
        if( lobby.gstate == GAME_CONNECTING ) menu_note("Connecting..."); else menu_do(IC_DOWN, "Paste their code", NULL, "From the clipboard.|ENTER Paste", 'LPST', 0);
        menu_rule();
        if( menu_row(CLOSE_STR, "Cancel", NULL, "Forget it.|ENTER Cancel") ) cmdkey = 'LBYE', menu_back();
    }
    menu_end();
    menu_side();
    menu_side_text(menu_white(), "Send it only to your friend.");
    menu_side_text(menu_gray(), "The code holds your internet address. Use mail, phone, any chat.");
}

static uint8_t lobby_live[AVATAR_BYTES]; static avatar_photo lobby_live_photo; static int lobby_has_live, lobby_face_shown; static uint64_t lobby_camera_from;
static int lobby_face_begin() { // for pages that show our face. returns 1 if webcam is on
    const rgba *pix; int w, h, on = camera.cam != NULL;
    if( on && camera_state() < 0 ) { camera_close(); on = 0; ui_alert("Camera cannot be used.\nPlease check its permissions\n"); }
    if( !on ) lobby_has_live = 0;
    lobby_face_shown = 1; // see: lobby_face_frame()
    lobby_face_load();
    if( on && camera_frame(&pix, &w, &h) ) avatar_crop(lobby_live_photo, pix, w, h), lobby_has_live = 1;
    if( lobby_has_live ) { avatar_filter f = lobby_filter(); avatar_make(lobby_live, lobby_live_photo, &f); }
    return on;
}
static void lobby_face_end(int on) { // picture goes inside of the panel: these pages may be at the right of another one, and there is nothing else to see then
    menu.y += 8;
    const uint8_t *face = lobby_has_live ? lobby_live : !on && lobby.has_face ? lobby.face : NULL;
    int room = min(MENU_W - 20, menu_height() - menu.y - 22), zoom = room >= AVATAR_W * 3 ? 3 : room >= AVATAR_W * 2 ? 2 : 1, size = AVATAR_W * zoom, x = (MENU_W - size) / 2, y = menu.y;
    if( face ) lobby_draw_face(ui, x, y, face, zoom, 1);
    ui_rect(ui, x - 2, y - 2, x + size + 1, y + size + 1);
    if( !face ) {
        const char *t = !on ? IC_FACE : time_ns() - lobby_camera_from < 6000000000ull ? "Wait..." : "No picture";
        menu_print(x + (size - menu_width(t)) / 2, y + size / 2 - 4, menu_gray(), t);
        if( on && time_ns() - lobby_camera_from >= 6000000000ull ) menu_line("Webcam is on, but sends nothing. Is it in use?");
    }
    const char *t = face ? "This is how you look" : "Nobody"; menu_print((MENU_W - menu_width(t)) / 2, y + size + 7, menu_gray(), t);
    menu.y += size + 18;
    menu_end();
}
static void menu_page_filters() {
    static const char *colors[] = { "Natural", "Vivid", "Grey", "Black, white", "One ink", "Negative" }, *dithers[] = { "None", "Dots", "Lines", "Diffused" };
    int on = lobby_face_begin(), changed = 0, step;
    menu_begin("Filters");
    changed |= menu_pick(IC_PALETTE, "Colours", &ZX_FACE_COLORS, AVATAR_COLORS, colors, "Try them: your photo is not lost.");
    step = menu_step(IC_PALETTE, "Hue", va("%d\xc2\xb0", ZX_FACE_HUE * 30), "Turns all the colours."); if( step ) ZX_FACE_HUE = (ZX_FACE_HUE + 12 + step) % 12, changed = 1;
    changed |= menu_bar(IC_BOX, "Light", &ZX_FACE_LIGHT, "Darker or brighter.");
    changed |= menu_bar(IC_BOX, "Contrast", &ZX_FACE_CONTRAST, "Softer or harder.");
    changed |= menu_pick(IC_BOX, "Dither", &ZX_FACE_DITHER, AVATAR_DITHERS, dithers, "How to mix two colours.");
    changed |= menu_onoff(IC_BOX, "Mirror", &ZX_FACE_MIRROR, "Left is right.");
    if( changed && !on && lobby.has_face ) lobby_face_make(), lobby.changed = lobby.face_due = 1;
    lobby_face_end(on);
}
static void menu_page_face() {
    int on = lobby_face_begin();
    menu_begin("My face");
    if( menu_row(IC_MAN, "Name", ZX_NICK && ZX_NICK[0] ? menu_clean(ZX_NICK) : "None yet", "Others see it once you say something.|ENTER Change") ) cmdkey = 'LNIK', cmdarg = 0;
    menu_rule();
    if( on ) {
        if( menu_row(SNAP_STR, "Take the photo", lobby_has_live ? NULL : "Wait...", "Use this picture.|ENTER Take it") && lobby_has_live ) { memcpy(lobby.photo, lobby_live_photo, sizeof(lobby.photo)); camera_close(); cmdkey = 'LFAC', cmdarg = "save"; play('cam', 1); }
        menu_link(IC_PALETTE, "Filters", NULL, "Colours, light, dither...", PG_FILTERS);
        if( menu_row(CLOSE_STR, "Turn webcam off", NULL, "Keep the face as it was.|ENTER Cancel") ) camera_close();
    } else {
        if( menu_row(SNAP_STR, "Webcam", NULL, "Nothing is sent until you take the photo.|ENTER Turn on") ) { if( camera_open() ) lobby_camera_from = time_ns(); else menu_tell("No camera found."); }
        menu_do(FOLDER_STR, "Use a picture", NULL, "Any .png, .jpg, .gif or .bmp file.|ENTER Open", 'LPIC', 0);
        if( lobby.has_face ) menu_link(IC_PALETTE, "Filters", NULL, "Colours, light, dither...", PG_FILTERS);
        if( lobby.has_face ) menu_do(CLOSE_STR, "Remove my face", NULL, "Back to nobody.|ENTER Remove", 'LFAC', "none");
        if( lobby.has_face || (ZX_NICK && ZX_NICK[0]) ) if( menu_row(IC_BACK, "Back to normal", NULL, "No name and no face. Disconnects.|ENTER Undo") ) cmdkey = 'LRST', cmdarg = 0;
    }
    lobby_face_end(on);
}
static void lobby_face_frame() { // once per frame: webcam is never on if its page is not at sight
    if( camera.cam && !lobby_face_shown ) camera_close();
    lobby_face_shown = 0;
}

static void menu_page_ranks() {
    static const char *lists[] = { "LOVE","PLAYERS","CHALLENGES","SCORE" }, *names[] = { "Most loved","Most active","Challenges","This game" };
    int tab = 0, tabs = 3 + !!lobby.game[0], *s = &menu.sel[PG_RANKS], *at = &menu.scroll[PG_RANKS], H = menu_height();
    for( int i = 0; i < 4; ++i ) if( !strcmp(lists[i], lobby.rank_name) ) tab = i;
    menu_full("Rankings");
    int x = MENU_X + 4, go = -1;
    for( int i = 0; i < tabs; ++i ) {
        int w = menu_width(names[i]) + 6;
        if( i == tab ) tigrFill(ui, x - 3, 34, w, 13, ui_ff);
        menu_print(x, 37, i == tab ? menu_black() : menu_white(), names[i]);
        if( menu_inside(x - 3, 34, w, 13) ) { mouse_cursor(2); if( menu.click ) go = i; }
        x += w + 10;
    }
    if( menu.right ) go = (tab + 1) % tabs; if( menu.left ) go = (tab + tabs - 1) % tabs;
    if( go >= 0 ) cmdkey = 'LTOP', cmdarg = lists[go], *s = *at = 0;
    tigrFill(ui, MENU_X, 48, _320 - 20, 1, ui_ff);

    int games = tab == 0 || tab == 2, num = lobby.ranks_done ? lobby.num_ranks : 0, extra = tab == 3, rows = (H - 56 - 24 * extra) / 14;
    *s = CLAMP(*s + menu.down - menu.up - (menu.wheel > 0) + (menu.wheel < 0), 0, num + extra - 1 < 0 ? 0 : num + extra - 1);
    if( *s < num ) { if( *s < *at ) *at = *s; if( *s >= *at + rows ) *at = *s - rows + 1; }
    if( !num ) menu_print(MENU_X + 4, 58, menu_gray(), !lobby.ranks_done ? "Wait a moment..." : lobby.state == LOBBY_ON ? "Nothing yet. Be the first one!" : "Not connected.");
    menu_line("|" IC_LEFT " \xe2\x86\x92 Next list");
    for( int i = *at; i < num && i < *at + rows; ++i ) {
        lobby_rank *k = &lobby.ranks[i]; int y = 54 + (i - *at) * 14, on = menu_selected(i), hover = menu_inside(MENU_X, y, _320 - 20, 14) && !num_options, chosen = on && menu.enter;
        if( hover ) { mouse_cursor(games ? 2 : 1); if( menu.moved || menu.click ) *s = i; if( menu.click ) chosen = 1; }
        if( on ) tigrFill(ui, MENU_X, y, _320 - 20, 14, ui_ff);
        rgba ink = on ? menu_black() : menu_white();
        menu_print(MENU_X + 4, y + 3, ink, va("%d", k->rank));
        menu_print(MENU_X + 26, y + 3, ink, menu_fit(menu_clean(games && k->title[0] ? k->title : k->id), 250));
        menu_print_right(_320 - 14, y + 3, on ? ink : menu_gray(), va("%lld%s%s", tab == 0 ? k->value / 2 : k->value, tab == 0 && (k->value & 1) ? ".5" : "", tab == 0 ? " " LOVE2_STR : tab == 1 ? " games" : tab == 2 ? " players" : ""));
        if( on && games ) menu_line("Play this game.|ENTER Play  " IC_LEFT " \xe2\x86\x92 Next list");
        if( chosen && games ) menu_play(va("#%s", k->id), 0), menu.enter = 0;
    }
    if( extra ) {
        if( menu_button(num, MENU_X, H - 21, 200, 17, IC_UP " Publish my score", NULL) ) cmdkey = 'LSCO';
        if( *s == num ) menu_line("Challenge everybody else.|ENTER Write it");
    }
}

static int lobby_ui_question() { // somebody wants to join. keys belong to the running game, so it is answered with the mouse, or in the menu
    if( !lobby.asking[0] || browser ) return 0;
    lobby_user *u = lobby_find(lobby.asking, 0);
    int y = _240 - MENU_FOOT - 27;
    tigrFill(ui, 0, y, _320, 27, ui_00), tigrFill(ui, 0, y, _320, 1, ui_ff);
    const uint8_t *face = u ? lobby_face_of(u, 0) : NULL;
    if( face ) lobby_draw_face(ui, MENU_X, y + 2, face, 1, 2);
    menu_print(MENU_X + 30, y + 10, menu_white(), menu_fit(va("%s wants to join your game", lobby.asking_name), _320 - 120));
    int x = _320 - 8;
    menu_line("They will know your internet address.|ESC Answer");
    if( strip_button(&x, y + 6, "No", "Not now.", 1) ) cmdkey = 'LNO', cmdarg = va("%s", lobby.asking);
    if( strip_button(&x, y + 6, "Let in", "They will know your internet address.", 1) ) cmdkey = 'LYES', cmdarg = va("%s", lobby.asking);
    return 1;
}

static void lobby_ui_status() { // while playing
    static float smooth = 0; static int seen; static uint64_t when;
    if( lobby.num_lines && lobby.unread != seen ) when = lobby.now; seen = lobby.unread;

    ui_at(ui, 0, 3); ui_monospaced = 0;
    const char *text = NULL, *hint = NULL;
    if( lobby.gstate == GAME_ASKED ) text = va("Asking %s... " CLOSE_STR, lobby.friend_name), hint = "Cancel.";
    if( lobby.gstate == GAME_OFFERED || lobby.gstate == GAME_CONNECTING ) text = va("Connecting to %s... " CLOSE_STR, lobby.friend_name), hint = "Cancel.";
    if( lobby.gstate == GAME_SYNC || lobby.np.state == NETPLAY_SYNC ) text = "Synchronizing...", hint = "Leave this game.";
    else if( lobby.gstate == GAME_ON ) {
        uudp_stats_t st = {0}; uudp_stats(lobby.peer, &st);
        text = lobby.lost > 25 ? va("Waiting for %s... " CLOSE_STR, lobby.friend_name) : va("%s %dms " CLOSE_STR, lobby.friend_name, (int)st.rtt_ms);
        hint = va("Leave this game.%s", lobby.sas[0] ? va(" Private if they see: %s", lobby.sas) : "");
    }
    if( text ) {
        ui_x = ui_cr = (_320 - lobby_width(text)) / 2; ui_monospaced = 0;
        if( ui_click(NULL, "%s", text) ) cmdkey = 'LBYE';
        if( ui_hover ) menu_line(hint);
        ui_y += 11;
    }
    if( lobby.state == LOBBY_ON && !lobby.open && !browser && lobby.unread && lobby.now - when < 8000 ) { // last lines
        int y = 3 + 11 * !!text, shown = 0, idx[2];
        for( int i = lobby.num_lines; --i >= 0 && shown < 2; ) if( lobby.lines[i].who[0] ) idx[shown++] = i;
        while( shown-- > 0 ) {
            lobby_line *l = &lobby.lines[idx[shown]];
            ui_at(ui, 66, y); ui_monospaced = 0;
            if( ui_click(NULL, "%c%s\7 %s", lobby_nick_color(l->who), l->who, lobby_fit(l->text, _320 - 132 - lobby_width(l->who) - 8)) ) menu_open(PG_LOBBY);
            y += 9;
        }
    }
}

void draw_lobby() { // to be called once per frame
    lobby.on_ask = lobby_ui_ask, lobby.on_error = lobby_ui_error;
    int pg = menu_page(); lobby.open = pg == PG_LOBBY;
    if( pg == PG_CODE && lobby.gstate >= GAME_SYNC ) menu_close();
    if( key_held(TK_RSHIFT) && key_down(TK_RETURN) && !num_options ) { memset(key_char, 0, sizeof(key_char)); menu_toggle(PG_LOBBY); menu.enter = 0; } // shortcut
    if( lobby.open ) lobby.unread = 0;
    if( !browser ) lobby_ui_status();
}

int lobby_command(unsigned cmd, const char *arg) { // returns 1 if handled
    switch( cmd ) {
        default: return 0;
        break; case 'CHAT': menu_toggle(PG_LOBBY); if( arg && arg[0] ) ZX_LOBBY = atoi(arg);
        break; case 'LCON': // connect
            if( !ZX_SERVER || !ZX_SERVER[0] ) { cmdkey = 'LSRV', cmdarg = "+"; break; }
            ZX_LOBBY = 1, lobby.retry = 0;
        break; case 'LOFF': ZX_LOBBY = 0;
        break; case 'LSRV': { char *s = prompt("Server", "Address of the server, or of any IRC network. ie, my.server.com:6667", ZX_SERVER && ZX_SERVER[0] ? ZX_SERVER : LOBBY_SERVER);
                              if( s && s[0] ) { ZX_LOBBY = 0; ZX_SERVER = strdup(s); if( arg ) cmdkey = 'LCON'; } } // @leak
        break; case 'LNIK': { char *s = prompt("Nickname", "How do you want to be called? Others will see it once you say something", ZX_NICK ? ZX_NICK : "");
                              if( s && s[0] ) { ZX_NICK = strdup(s); lobby_changed(); lobby_user *me = lobby_find(lobby.c.nick, 0); if( me && me->name[0] ) snprintf(me->name, sizeof(me->name), "%s", lobby_me()); } } // @leak
        break; case 'LROM': { char *s = prompt("Room", "Language of the chat room: en, es, pt, pl, ru, cs, it, fr, de...", lobby_language());
                              if( s ) { ZX_ROOM = strdup(s); lobby_join(); lobby.room = ROOM_MAIN; } } // @leak
        break; case 'LASK': if( arg ) lobby_ask(arg), menu_close();
        break; case 'LYES': if( arg ) lobby_answer(arg, 1), menu_close();
        break; case 'LNO':  if( arg ) lobby_answer(arg, 0);
        break; case 'LBYE': lobby_leave();
        break; case 'LINV':
            if( lobby.gstate != GAME_NONE && !lobby.manual ) menu_tell("You are playing with somebody already.");
            else if( !arg || arg[0] == '?' || lobby.gstate != GAME_NONE ) menu_push(PG_CODE);
            else if( lobby_invite(arg[0] == '1') ) menu_push(PG_CODE);
            else ui_alert("Cannot open a network port\n");
        break; case 'LCPY': SDL_SetClipboardText(lobby.code); menu_tell("Copied.");
        break; case 'LPST': { char *s = window_clipboard(); if( !lobby_code(s) ) menu_tell("That is not a valid code."); free(s); }
        break; case 'LTOP': lobby_top(arg ? arg : "LOVE", lobby.game); menu_push(PG_RANKS);
        break; case 'LSCO': { char *s = prompt("Hi-score", va("Your score in %s", lobby.title), ""); long long v = s ? atoll(s) : 0; if( v > 0 ) lobby_score(atoi(lobby.game), v, lobby.title); }
        break; case 'LRST': ZX_LOBBY = 0; if( ZX_NICK ) free(ZX_NICK); ZX_NICK = strdup(""); cmdkey = 'LFAC', cmdarg = "none"; menu_tell("Your name and face are gone.");
        break; case 'LPIC': { const char *file = app_loadfile(ZX_FOLDER); int w, h, n; rgba *pix = file ? (rgba*)stbi_load(file, &w, &h, &n, 4) : 0;
                              if( pix ) avatar_crop(lobby.photo, pix, w, h), stbi_image_free(pix), cmdkey = 'LFAC', cmdarg = "save"; else if( file ) ui_alert("Cannot read that picture.\nUse .png .jpg .gif or .bmp\n"); }
        break; case 'LFAC': // avatar was changed
            lobby.has_face = arg && !strcmp(arg, "save");
            if( lobby.has_face ) lobby_face_make(), lobby.face_due = 1, writefile(".Spectral/Spectral.photo", lobby.photo, sizeof(lobby.photo));
            else unlink(".Spectral/Spectral.photo"), memset(lobby.photo, 0, sizeof(lobby.photo)), ZX_FACE_COLORS = ZX_FACE_HUE = ZX_FACE_MIRROR = 0, ZX_FACE_LIGHT = ZX_FACE_CONTRAST = 50, ZX_FACE_DITHER = AVATAR_DOTS;
            lobby_changed();
    }
    return 1;
}
