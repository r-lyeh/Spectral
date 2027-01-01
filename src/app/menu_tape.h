// tape and disk: menu page, loading options, and the strip that appears when mouse gets close to the bottom of the screen.
// media itself is in app/media.h

static void menu_insert() { // another tape or disk, while the machine keeps running
    const char *file = app_loadfile(ZX_FOLDER);
    if( !file ) return;
    char *copy = strdup(file);
    load_should_clear = 0;
    int ok = load(copy, ZX|ZX_PENTAGON);
    load_should_clear = 1;
    if( ok ) { if( ZX_MEDIA ) free(ZX_MEDIA); ZX_MEDIA = strdup(copy); titlebar(ZX_MEDIA); recent_add(ZX_MEDIA, games_file_title(ZX_MEDIA)); menu_tell("Inserted."); }
    else menu_tell("Cannot read that file.");
    free(copy);
}
static const char *tape_block_name(int i) { const struct tape_entry *t; tape_entries(&t); return va("%s %s", tape_kind(t[i].kind), menu_clean(t[i].name)); }
static const char *menu_media_status() { // short, for main menu
    const struct tape_entry *t; int n = tape_entries(&t), cur = tape_current();
    if( tape_loaded() ) return n ? va("%d/%d", cur < 0 ? 1 : (tape_is_payload(t, cur) ? cur - 1 : cur) + 1, n) : "";
    return disk_inserted() ? media_side_name() ? va("Side %s", media_side_name()) : "" : "Empty";
}

// ----------------------------------------------------------------------------
// strip

enum { STRIP_H = 19 };
static int strip_button(int *x, int y, const char *text, const char *line, int right) { // returns 1 if clicked. `right`: grows to the left
    int w = menu_width(text) + 7, at = right ? *x - w : *x;
    int hover = menu_inside(at, y, w, 15) && !num_options;
    *x = right ? at - 2 : at + w + 2;
    if( hover ) tigrFill(ui, at, y, w, 15, ui_ff), mouse_cursor(2), menu_line(va("%s%s", line, browser ? "" : "|ESC All options"));
    menu_print(at + 4, y + 4, hover ? menu_black() : menu_white(), text);
    return hover && menu.click;
}
static void tape_progress(int y, int h) { // blocks of the tape. click to seek
    const struct tape_entry *t; int n = tape_entries(&t), at = _320 * CLAMP(tape_tellf(), 0, 1);
    tigrFill(ui, 0, y, _320, h, ui_00);
    for( int i = 0; i < n && tape_time > 0; ++i ) {
        int a = _320 * t[i].time / tape_time, b = i + 1 < n ? _320 * t[i+1].time / tape_time - 1 : _320;
        if( b <= a ) b = a + 1;
        tigrFill(ui, a, y, b - a, h, menu_mix(42));
        if( a < at ) tigrFill(ui, a, y, (b < at ? b : at) - a, h, ui_ff);
    }
    if( !n ) tigrFill(ui, 0, y, at, h, ui_ff);
}
static void draw_strip(int y) {
    const struct tape_entry *t; int n = tape_entries(&t), cur = tape_current();
    int tape = tape_loaded(), left = MENU_X, right = _320 - 8;
    char side_[8]; const char *side = media_side_name(); if( side ) snprintf(side_, sizeof(side_), "%s", side), side = side_;
    tigrFill(ui, 0, y, _320, STRIP_H, ui_00);
    if( tape ) {
        tape_progress(y - 3, 3);
        int at = _320 * CLAMP(tape_tellf(), 0, 1); tigrFill(ui, at - 1, y - 6, 3, 7, ui_ff);
        static int seek; if( menu.press && menu.my >= y - 8 && menu.my < y + 1 ) seek = 1;
        if( menu_inside(0, y - 8, _320, 8) ) mouse_cursor(2), menu_line("Drag to go anywhere in the tape.");
        if( seek ) { tape_seekf(CLAMP(menu.mx / (float)_320, 0, 1)); if( !menu.lb ) seek = 0, cmdkey = 'PLAY', menu.click = 0; }
    }
    else tigrFill(ui, 0, y, _320, 1, ui_ff);
    y += 2;

    if( strip_button(&right, y, EJECT_STR, "Take it out.", 1) ) cmdkey = 'EJEC';
    if( side && strip_button(&right, y, va(IC_SIDES " Side %s", side), tape ? "Other side, or next tape." : "Other side, or next disk.", 1) ) cmdkey = 'FLIP';
    if( tape ) {
        int s = tape_seconds();
        if( strip_button(&right, y, ZX_AUTOPLAY ? IC_OK " Auto" : IC_BOX " Auto", "Starts and stops when the game wants.", 1) ) cmdkey = 'TAUT';
        const char *time = va("%d:%02d/%d:%02d", s/60, s%60, (int)tape_time/60, (int)tape_time%60);
        right -= menu_width(time) + 5; menu_print(right, y + 4, menu_white(), time);

        if( strip_button(&left, y, IC_REW, "Previous part. Twice: from the start.", 0) ) cmdkey = 'PREV';
        if( strip_button(&left, y, tape_playing() ? IC_STOP : IC_PLAY, tape_playing() ? "Stop the tape." : "Play the tape.", 0) ) cmdkey = tape_playing() ? 'STOP' : 'PLAY';
        if( strip_button(&left, y, IC_FF, "Next part.", 0) ) cmdkey = 'NEXT';
        int head = cur < 0 ? -1 : tape_is_payload(t, cur) ? cur - 1 : cur;
        if( strip_button(&left, y, menu_fit(head >= 0 ? va("%d/%d %s", head+1, n, tape_block_name(head)) : "Tape", right - left - 14), "All the parts of this tape.", 0) ) cmdkey = 'TLST';
    } else {
        if( strip_button(&right, y, FOLDER_STR " Swap", "Insert another disk. No reset.", 1) ) cmdkey = 'INSE';
        menu_print(left + 4, y + 4, menu_white(), va(DISK_STR " Disk, %d tracks%s", disk_inserted(), side ? "" : ZX != 300 && fdd[0].Sides > 1 ? ", two sides" : ""));
    }
}
static int media_strip; // is it visible?

static void menu_strip() { // while playing. see: menu_page_tape() for the other one
    struct mouse m = mouse();
    static float smooth = 0;
    static char *seen; static uint64_t until; // show it for a while when media is inserted, so user knows where it is
    int tape = tape_loaded(), disk = disk_inserted();
    const char *media = (tape || disk) && ZX_MEDIA ? ZX_MEDIA : "";
    if( !seen || strcmp(seen, media) ) { if( seen ) free(seen); seen = strdup(media); until = media[0] ? time_ns() + 5000000000ull : 0; }

    int hidden = browser || num_options || m.cursor == 0 || ZX_PLAYER || !(tape || disk);
    int hover = !hidden && m.x >= 0 && m.x < _320 && m.y < _240 + 4 && m.y >= _240 - (smooth > 0.5 ? MENU_FOOT + STRIP_H + 8 : 10);
    hover |= !hidden && time_ns() < until;
    smooth = hidden ? 0 : smooth * 0.75 + hover * 0.25;
    media_strip = smooth > 0.1;
    if( media_strip ) {
        int y = _240 - (int)((MENU_FOOT + STRIP_H) * smooth);
        if( !menu.line[0] ) menu_line(va("%s|ESC All options", menu_media_title()));
        draw_strip(y);
    }
    else if( !browser && tape_playing() && tape_tellf() <= 1 ) tape_progress(_240 - 2 - (ZX_CRT == 1 || ZX_CRT == 2 ? (_240 + 50) / 100 : 0), 2); // loading... last 1% is dark in CRT and PAL. see: crt.fx
}

// 3-digit counter, like a real deck. click on it to reset it
static void draw_tape_counter() {
    if( !ZX_TAPECOUNTER || browser || media_strip || !tape_inserted() || tape_tellf() > 1. || !mic_on ) return;
    int tapex = _320/2-(8+1)*1.5;
    int tapey = _240*13/14;
    // scale down so it advances a digit per second at 50hz approx. handle negatives too
    const double _1e3 = 2.8875*1e3;
    // reset button, like a real deck: 999 as long as it is held. then all digits roll to 000 once released, no matter if tape moves or not
    enum { ROLL_MS = 700 };
    static int held; static uint64_t released;
    if( held && !menu.lb ) held = 0, released = time_ns();
    double roll = held ? 1 : released ? 1 - (time_ns() - released) / (ROLL_MS * 1e6) : 0; // 1: 999, 0: 000
    if( held || released ) tape_counter = voc_pos + (roll > 0 ? roll : 0) * _1e3;
    if( roll <= 0 ) released = 0;

    // pilot tones are a single step in the tape, and pauses are a few tiny ones, but motor is still running
    static double pause; static int last; static uint64_t when;
    double secs = ticks > when ? (ticks - when) / 3.5e6 : 0; when = ticks; // time of the machine: it may be going faster
    if( voc_pos < last - 3 * _1e3 || !voc_pos ) pause = 0; else // rewound
        if( voc_pos < last ) pause += (last - voc_pos) / _1e3; else // tape goes back a bit when it stops. see: tape_mark
        if( voc_pos - last < secs * _1e3 && tape_playing() && secs < 2 ) pause += secs - (voc_pos - last) / _1e3; // at least a digit per second
    if( held || released ) pause = 0;
    last = voc_pos;

    double counter = fmod((voc_pos - tape_counter) / _1e3 + pause, 1000);
    if( counter < 0 ) counter += 1000;

    // print each digit separately in two rows, with vertical scroll. a digit moves only while all the ones at its right go from 9 to 0
    int x = tapex, tenths = (int)(counter * 10) % 10000; // 0..9999
    for( int place = 1000; place >= 10; place /= 10, x += 8 ) {
        int digit = tenths / place % 10, below = tenths % place, offset = below >= place - 10 ? (below % 10) * 8 / 10 : 0;
        menu_print(x, tapey - offset + 8, menu_white(), va("%d", (1+digit) % 10));
        menu_print(x, tapey - offset, menu_white(), va("%d", digit));
    }
    // clear upper and bottom rows
    int width = x - tapex + 1; TPixel none = {0};
    tigrFill(ui, tapex, tapey - 8, width, 8, none);
    tigrFill(ui, tapex, tapey + 8, width, 9, none);
    if( menu_inside(tapex, tapey, width, 8) ) {
        mouse_cursor(2); tigrFill(ui, tapex, tapey + 8, width, 1, ui_ff);
        if( menu.press ) held = 1, released = 0;
    }
}

// ----------------------------------------------------------------------------
// pages

static const char *menu_forward_names[] = { "On", "Loading", "Off" };
static int menu_forward() { return ZX_FASTCPU ? 0 : ZX_FASTTAPE ? 1 : 2; }
static void menu_forward_row() { // same one in two pages
    int v = menu_forward();
    if( menu_pick(IC_FF, "Fast forward", &v, 3, menu_forward_names, v == 0 ? "Always. Right SHIFT does it too." : v == 1 ? "Only while it loads." : "Real time, as in 1982.") ) ZX_FASTCPU = v == 0, ZX_FASTTAPE = v <= 1;
}

static void menu_page_tape() {
    int tape = tape_loaded(), disk = disk_inserted(), H = _240;
    const struct tape_entry *t; int n = tape ? tape_entries(&t) : 0, cur = tape ? tape_current() : -1;
    if( cur >= 0 && tape_is_payload(t, cur) ) --cur;

    menu_begin(tape ? "Tape" : disk ? "Disk" : "Tape and disk");
    static int first = 1; if( first != menu.depth * 1000 + 1 ) first = menu.depth * 1000 + 1;
    if( tape ) {
        if( tape_playing() ) menu_do(IC_STOP, "Stop", NULL, "The motor. Auto goes off.|ENTER Stop", 'STOP', 0);
        else                 menu_do(IC_PLAY, "Play", NULL, "The motor. Auto goes off.|ENTER Play", 'PLAY', 0);
        menu_do(IC_REW, "From the start", NULL, "Rewind.|ENTER Rewind", 'TSEL', "0");
    }
    const char *side = media_side_name();
    if( (tape || disk) && side ) menu_do(IC_SIDES, "Turn over", va("Side %s", side), "Other side, or next tape or disk.|ENTER Turn", 'FLIP', 0);
    menu_do(FOLDER_STR, tape || disk ? "Insert another" : "Insert", NULL, "Any file. No reset.|ENTER Insert", 'INSE', 0);
    if( tape || disk ) menu_do(EJECT_STR, "Eject", NULL, "Empties the drive or the player.|ENTER Eject", 'EJEC', 0);
    menu_link(IC_SPEED, "Loading", menu_forward() == 2 ? "Real time" : "Fast", "Speed, and what is automatic.", PG_LOADING);
    if( n ) menu_rule();
    for( int i = 0; i < n; ++i ) {
        if( tape_is_payload(t, i) ) continue;
        const char *num = i == cur ? IC_PLAY : va("%d", i+1);
        if( menu_row_(0, NULL, va("%s%s %s", i == cur ? "" : i < 9 ? " " : "", num, tape_block_name(i)), va("%d:%02d", (int)t[i].time / 60, (int)t[i].time % 60), -1, va("Plays from here. %d bytes.|ENTER Play", t[i].bytes)) & MENU_ENTER )
            cmdkey = 'TSEL', cmdarg = va("%d", i);
    }
    if( tape || disk ) menu.y += STRIP_H + 8; // room for the strip
    menu_end();
    if( tape || disk ) { char line[256], keys[128]; strcpy(line, menu.line), strcpy(keys, menu.keys); draw_strip(H - MENU_FOOT - STRIP_H); if( !menu.line[0] ) strcpy(menu.line, line), strcpy(menu.keys, keys); }
}
static void menu_page_loading() {
    menu_begin("Loading");
    menu_forward_row();
    menu_onoff(IC_SPEED, "Turbo ROM", &ZX_TURBOROM, "Quickest one. Some games fail.");
    menu_onoff(IC_RESET, "Instant .tap files", &ZX_FLASHLOAD, "FlashLoad: standard blocks only.");
    menu_onoff(IC_MACHINE, "Detect the machine", &ZX_AUTOLOAD, "AutoLoad: model, reset and LOAD.");
    menu_onoff(IC_PLAY, "Autoplay tape", &ZX_AUTOPLAY, "When a game wants tape.");
    menu_onoff(IC_STOP, "Autostop tape", &ZX_AUTOSTOP, "When it has had enough.");
    menu_onoff(IC_LIST, "Show the counter", &ZX_TAPECOUNTER, "3 digits, like a real deck.");
    menu_rule();
    menu_do(IC_SKULL, "Forget all media", NULL, "Clears tape, disk and title. Resets.|ENTER Forget", 'WIPE', 0);
    menu_end();
    menu_side();
    menu_side_text(menu_white(), "Fast forward");
    menu_side_text(menu_gray(), "On: always, games too.\nLoading: only while it loads. Safe for all games.\nOff: real time, as in 1982.\n\nHold right SHIFT to hurry anything up.");
}
