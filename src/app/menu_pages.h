// menu pages: main one, and all the settings. menu_frame() is the entry point

static void menu_mode(int model) { cmdkey = 'MODE', cmdarg = va("%d", model); }

static const char *menu_models[] = { "16K", "48K", "128K", "+2", "+2A", "+3", "Pentagon" };
static const int menu_model_ids[] = { 16, 48, 128, 200, 210, 300, 129 };
static int menu_model_now() { int i = 0; while( i < 6 && menu_model_ids[i] != (ZX|ZX_PENTAGON) ) ++i; return i; }

static const char *menu_tvs[] = { "Flat", "CRT", "PAL", "Pulp", "Glossy", "Comic", "Shader" };
static const char *menu_tv_lines[] = { "Plain pixels.", "A tube: curved, dark edges, colour fringes.", "Same dots and false colours as this model.", "Printed in a cheap magazine.", "Printed in a good magazine.", "Printed in a comic: pure inks.", "Your own .fx file." };
static int menu_tv() { return ZX_SHADED ? 6 : CLAMP(ZX_CRT, 0, 5); }
static int menu_tv_exists(int tv) { return tv == 6 ? !!shader : tv < 3 || ZX_KONAMI; }
static const char *menu_chips[] = { "Off", "Fast AY", "Accurate YM" };
static const char *menu_speakers[] = { "Mono", "Stereo ABC", "Stereo ACB" };
static const char *menu_fires[] = { "Off", "Slow", "Fast", "Faster" };
static const char *menu_mice[] = { "Off", "Kempston", "Light gun" };
static const char *menu_lags[] = { "x1", "x2", "x3" };
static const char *menu_ulas[] = { "Classic", "ULA+", "ULA+ wide" };
static const char *menu_players[] = { "Keyboard", "Gamepad 1", "Gamepad 2", "Gamepad 3", "Gamepad 4" };

static struct { int bit; const char *name, *line; } menu_joys[] = {
    { 2, "Kempston",   "Port 31. Most games support it." },
    {32, "Kempston B", "Port 55, for a second player." },
    { 1, "Cursor",     "Protek, AGF: keys 5 6 7 8 0." },
    { 4, "Sinclair 1", "Interface 2: keys 6 to 0." },
    { 8, "Sinclair 2", "Interface 2: keys 1 to 5." },
    {16, "Fuller",     "Fuller Box. Rare." },
};
static const char *menu_joy_now(int player) {
    int v = ZX_JOYSTICKS[player], n = 0; const char *name = "None";
    for( int i = 0; i < countof(menu_joys); ++i ) if( v & menu_joys[i].bit ) if( !n++ ) name = menu_joys[i].name;
    return n > 1 ? va("%s +%d", name, n - 1) : name;
}

// ----------------------------------------------------------------------------
// function keys

static struct { unsigned cmd; const char *icon, *name; } menu_actions[] = { // whatever is not here gets its name from commands[]
    {'INST',IC_BOOK,"Instructions"},     {'TAPE',IC_PLAY,"Tape: play or stop"}, {'FLIP',IC_SIDES,"Turn over"},
    {'MAPS',IC_MAP,"Map"},               {'SAVE',IC_DOWN,"Save"},               {'RUN', IC_RUN,"Less input lag"},
    {'TV',  IC_TV,"TV look"},            {'MAX', IC_FF,"Fast forward"}     ,    {'LOAD',IC_UP,"Load"},
    {'REC', IC_REC,"Record a video"},    {'FULL',IC_FULL,"Full screen"},        {'PIC', SNAP_STR,"Take a picture"},
    {'SZX', IC_DOWN,"Save as .szx"},
    {'GAME',FOLDER_STR,"Library"},       {'SAVS',DISK_STR,"Save and load"},     {'TLST',IC_LIST,"Tape and disk"},
    {'PLAY',IC_PLAY,"Play tape"},        {'STOP',IC_STOP,"Stop tape"},          {'PREV',IC_REW,"Previous part"},
    {'NEXT',IC_FF,"Next part"},          {'INSE',FOLDER_STR,"Insert another"},  {'EJEC',EJECT_STR,"Eject"},
    {'FAST',IC_SPEED,"Loading speed"},   {'BOOT',IC_RESET,"Reset"},             {'MODE',IC_MACHINE,"Next model"},
    {'CPU', IC_SPEED,"Next speed"},      {'FPS', IC_CLOCK,"Speed counter"},      {'NMI', IC_WAND,"Magic NMI button"},   {'ULA', IC_U,"ULA graphics"},
    {'KEYB',IC_K,"Older keyboard"},      {'RF',  IC_STATIC,"Old RF signal"},         {'CRT', IC_TV,"CRT look"},
    {'PAL', IC_PALETTE,"Next palette"},  {'ZOOM',IC_SIZE,"Next picture size"}, {'ZOMU',IC_SIZE,"Next menu size"},          {'LENS',IC_LENS,"Lenslok helper"},
    {'AY',  IC_NOTE,"Music chip"},       {'WAVE',IC_WAVE,"Show the waves"},     {'JOY', JOYSTICK_STR,"Controls"},
    {'FIRE',IC_FIRE,"Autofire"},         {'MICE',MOUSE_STR,"Mouse"},            {'GUNS',GUN_STR,"Light gun"},
    {'PAD0',JOYSTICK_STR,"Gamepad buttons"},   {'KL',  IC_L,"Letters in 48 BASIC"},   {'CLIP',IC_DOWN,"Paste text"},
    {'TENG',IC_E,"Menus in English"},    {'CHAT',IC_LOBBY,"Play together"},     {'TURB',IC_SPEED,"TurboROM"},
    {'WIPE',IC_SKULL,"Forget all media"},{'SCAN',FOLDER_STR,"My games folder"}, {'DEV', IC_BUG,"Debugger"},
    {'MUTE',IC_NOTE,"Audio on or off"},  {'BEEP',IC_NOTE,"Beeper on or off"},   {'FCPU',IC_RUN,"Faster Z80"},
     {'DEVT',"d","Developer tools"},      {'HELP',"i","About Spectral"},         {'QUIT',IC_QUIT,"Quit"},
};
static const int menu_fn_defaults[13] = { 'GAME', 'INST','TAPE','FLIP','MAPS','SAVE','RUN','TV','MAX','LOAD','REC','FULL','PIC' };

static void menu_fn_init() { // to be called once .ini is loaded. keys that user has assigned are kept, and also the ones cleared later
    if( !ZX_FN[0] ) ZX_FN[0] = 'GAME';
    if( ZX_FNDEFAULTS ) return;
    ZX_FNDEFAULTS = 1;
    for( int i = 1; i <= 12; ++i ) if( !ZX_FN[i] ) {
        int used = 0; for( int j = 1; j <= 12; ++j ) used |= ZX_FN[j] == menu_fn_defaults[i];
        if( !used ) ZX_FN[i] = menu_fn_defaults[i];
    }
}
static int menu_action(unsigned cmd) { for( int i = 0; i < countof(menu_actions); ++i ) if( menu_actions[i].cmd == cmd ) return i; return -1; }
static const char *menu_action_name(unsigned cmd) {
    int i = menu_action(cmd); if( i >= 0 ) return menu_actions[i].name;
    if( !cmd ) return "Nothing";
    i = vk_find(cmd); if( i < 0 ) return "?";
    return va("%.*s", (int)strcspn(commands[i] + 5, "\n"), commands[i] + 5);
}
static const char *menu_fn_for(unsigned cmd) { for( int i = 1; i <= 12; ++i ) if( ZX_FN[i] == cmd ) return va("F%d", i); return NULL; }

static void menu_page_keys() {
    menu_full("Function keys");
    int cw = (_320 - 24) / 2;
    if( menu.sel[PG_KEYS] >= 12 ) { if( menu.up ) menu.sel[PG_KEYS] = 5; }
    else if( menu.left | menu.right ) menu.sel[PG_KEYS] = (menu.sel[PG_KEYS] + 6) % 12;
    else menu.sel[PG_KEYS] = CLAMP(menu.sel[PG_KEYS] + menu.down - menu.up, 0, 12);
    for( int i = 0; i < 12; ++i ) {
        int cmd = ZX_FN[i+1], a = menu_action(cmd), x = MENU_X + i / 6 * cw, y = 40 + i % 6 * 19;
        int rc = menu_button(i, x, y, cw - 4, 19, "", NULL), on = menu_selected(i); rgba ink = on ? menu_black() : cmd ? menu_white() : menu_gray();
        menu_print(x + 4, y + 6, on ? ink : menu_white(), va("F%d", i+1)); if( a >= 0 ) menu_print(x + 28, y + 6, ink, menu_actions[a].icon);
        menu_print(x + 42, y + 6, ink, menu_fit(menu_action_name(cmd), cw - 50));
        if( on ) menu_line(va("What F%d does.|ENTER Set  DEL Clear", i+1));
        if( on && menu.del ) ZX_FN[i+1] = 0;
        if( rc ) { menu.key = i+1; menu_push(PG_KEY); return; }
    }
    tigrFill(ui, MENU_X, 160, _320 - 20, 1, ui_ff);
    if( menu_button(12, MENU_X, 165, 200, 17, IC_BACK " Back to normal", NULL) ) memcpy(&ZX_FN[1], &menu_fn_defaults[1], sizeof(ZX_FN[0]) * 12);
    if( menu.sel[PG_KEYS] == 12 ) menu_line("Keys as they came.|ENTER Undo");
    menu_print(MENU_X + 4, 190, menu_gray(), "ESC is always the menu.");
}
static void menu_page_key() { // choose what a key does
    menu_begin(va("Key F%d", menu.key));
    if( !menu.count[PG_KEY] ) for( int i = 0; i < countof(menu_actions); ++i ) if( ZX_FN[menu.key] == menu_actions[i].cmd ) menu.sel[PG_KEY] = i + 1;
    if( menu_row(ZX_FN[menu.key] ? NULL : IC_OK, "Nothing", NULL, "This key does nothing.|ENTER Set") ) ZX_FN[menu.key] = 0, menu_back();
    for( int i = 0; i < countof(menu_actions); ++i ) {
        const char *used = menu_fn_for(menu_actions[i].cmd);
        if( menu_row(ZX_FN[menu.key] == menu_actions[i].cmd ? IC_OK : menu_actions[i].icon, menu_actions[i].name, used, va("%s|ENTER Set", used ? ZX_FN[menu.key] == menu_actions[i].cmd ? "What it does now." : va("%s does it already.", used) : "Put it on this key.")) ) ZX_FN[menu.key] = menu_actions[i].cmd, menu_back();
    }
    menu_end();
}

static void menu_report(unsigned cmd) { // function keys: tell what has changed
    const char *t = 0; int num = 0;
    switch( cmd ) {
        default: return;
        break; case 'RUN':  t = va("Less input lag: %s", menu_lags[CLAMP(ZX_RUNAHEAD,0,2)]);
        break; case 'TV': case 'CRT': case 'RF': t = va("TV: %s%s", menu_tvs[menu_tv()], ZX_RF ? ", old RF signal" : "");
        break; case 'MAX':  case 'FAST': t = va("Fast forward: %s", ZX_FASTCPU ? "On" : ZX_FASTTAPE ? "While loading" : "Off");
        break; case 'CPU':  t = va("Speed: %d%%", ZX_FPSMUL);
        break; case 'FPS':  t = va("Speed counter: %s", ZX_FPSCOUNTER ? "On" : "Off");
        break; case 'MODE': t = va("Machine: %s", menu_models[menu_model_now()]);
        break; case 'ULA':  t = va("ULA graphics: %s", menu_ulas[CLAMP(ZX_ULAPLUS,0,2)]);
        break; case 'KEYB': t = va("Older keyboard: %s", issue2 ? "On" : "Off");
        break; case 'PAL':  t = va("Palette: %.*s", (int)strcspn(2+ZXPaletteNames[ZX_PALETTE], "\n"), 2+ZXPaletteNames[ZX_PALETTE]);
        break; case 'AY':   t = va("Music chip: %s", menu_chips[CLAMP(ZX_AY,0,2)]);
        break; case 'FIRE': t = va("Autofire: %s", menu_fires[ZX_JOYSTICKS_AUTOFIRE[0] & 3]);
        break; case 'MICE': case 'GUNS': t = va("Mouse: %s", menu_mice[CLAMP(ZX_MOUSE,0,2)]);
        break; case 'KL':   t = va("Letters in 48 BASIC: %s", ZX_KLMODE ? "On" : "Off");
        break; case 'TURB': t = va("Turbo ROM: %s", ZX_TURBOROM ? "On" : "Off");
        break; case 'BEEP': t = ZX_BEEPER ? "Beeper: On" : "Beeper: Off";
        break; case 'FCPU': t = va("Faster Z80: %s", ZX_FASTZ80 == 3 ? "Auto" : ZX_FASTZ80 ? va("x%d", 1 << ZX_FASTZ80) : "Off");
        break; case 'MUTE': t = ZX_MUTE ? "Audio: Off" : "Audio: On";
        break; case 'LENS': t = ZX_LENSLOK ? NULL : "Lenslok helper: Off"; // if on, there is a text already
        break; case 'ZOOM': t = va("Size: %sx%d", ZX_SCALE ? "" : "Auto, ", os.scale_pic);
        break; case 'ZOMU': t = va("Menu size: %sx%d", ZX_SCALEUI ? "" : "Auto, ", os.scale);
        break; case 'PIC': t = "Picture taken.";
        break; case 'EJEC': t = "Ejected.";
        break; case 'TAPE': case 'PLAY': case 'STOP': t = !tape_loaded() ? "There is no tape." : tape_playing() ? "Tape: playing" : "Tape: stopped";
        break; case 'FLIP': t = media_side_name() ? va("Side %s", media_side_name()) : "There is no other side.";
        break; case 'PREV': case 'NEXT': num = tape_current(); if( tape_entries(0) && num >= 0 ) t = va("Tape: %s", tape_block_name(num));
    }
    if( t ) menu_tell(t);
}

// ----------------------------------------------------------------------------
// gamepad buttons

// a game can have its own ones. those are in .Spectral/Gamepads.ini, a line per game: "F/Firelord[1761]/=buttons of each gamepad"

static int pads_game[5][16], pads_own;  // buttons of current game, and if they are in use
static char pads_key[256];              // current game. see: save_dir()
#define PADS_INI ".Spectral/Gamepads.ini"

static int pads_any() { return ZXDB.ids[0] || (ZX_MEDIA && ZX_MEDIA[0]); }
static void pads_use(int own) { pads_own = own, ZX_GAMEPAD_NOW = own ? pads_game : ZX_GAMEPAD; }
static int pads_mine(const char *line) { // is this line about current game? titles may change, ids do not
    const char *id = strrchr(pads_key, '['), *eq = strrchr(line, '='); int n = id ? strlen(id) : strlen(pads_key);
    return eq && eq - line >= n && !strncmp(eq - n, id ? id : pads_key, n) && (id || eq - line == n);
}
static void pads_save() { // all the other games stay as they were
    char *old = readfile(PADS_INI, NULL);
    for( FILE *fp = fopen(PADS_INI, "wb"); fp; fclose(fp), fp = 0 ) {
        for( char *s = old; s && *s; ) {
            int n = strcspn(s, "\r\n"); const char *line = va("%.*s", n, s);
            if( n && !pads_mine(line) ) fprintf(fp, "%s\n", line);
            s += n, s += strspn(s, "\r\n");
        }
        if( pads_own ) { fprintf(fp, "%s=", pads_key); for( int i = 0; i < 4*16; ++i ) fprintf(fp, "%d%c", pads_game[1+i/16][i%16], i < 63 ? ',' : '\n'); }
    }
    free(old);
}
void pads_frame() { // looks for the buttons of current game, when it changes
    if( ZX_PLAYER ) return;
    const char *key = pads_any() ? save_dir() : ""; if( !strcmp(key, pads_key) ) return;
    snprintf(pads_key, sizeof(pads_key), "%s", key);
    memcpy(pads_game, ZX_GAMEPAD, sizeof(pads_game)), pads_use(0);
    if( !key[0] ) return;
    char *ini = readfile(PADS_INI, NULL);
    for( char *s = ini; s && *s; ) {
        int n = strcspn(s, "\r\n"); const char *line = va("%.*s", n, s), *v = strrchr(line, '=');
        if( n && pads_mine(line) ) { for( int i = 0; i < 4*16 && v; ++i, v = strchr(v+1, ',') ) pads_game[1+i/16][i%16] = atoi(v+1) & 255; pads_use(1); break; }
        s += n, s += strspn(s, "\r\n");
    }
    free(ini);
}
void pads_swap(const char *file) { // exchanges usual buttons with those of this game, if it is the one being played. for standalone games
    if( pads_own && ZX_MEDIA && !strcmp(va("%s", abspath(file)), abspath(ZX_MEDIA)) )
        for( int i = 0; i < 4*16; ++i ) { int k = ZX_GAMEPAD[1+i/16][i%16]; ZX_GAMEPAD[1+i/16][i%16] = pads_game[1+i/16][i%16], pads_game[1+i/16][i%16] = k; }
}

static void menu_page_pad() {
    static int listen = -1; static const char *names[] = { "Left","Right","Up","Down","A","B","X","Y","LB","RB","LT","RT","LS","RS","Back","Start" };
    int G = CLAMP(ZX_PLAYERNUM, 1, 4), *pad = ZX_GAMEPAD_NOW[G], cw = (_320 - 24) / 2, *s = &menu.sel[PG_PAD];
    int changed = 0;
    menu_full(va("Gamepad %d", G));
    if( *s >= 16 ) listen = -1;

    if( listen >= 0 ) { // next key is for this button
        const char **icons = keyicons(); const char *now = keyboard();
        for( int i = 32; i < 256; ++i ) if( now[i] && !now[i+256] && icons[i] ) { pad[listen] = i, listen = -1, changed = 1; memset(key_char, 0, sizeof(key_char)); break; }
        menu.enter = menu.up = menu.down = menu.left = menu.right = menu.del = 0;
        if( menu.press ) listen = -1;
    }
    else if( *s >= 16 ) { if( menu.up ) *s = *s == 18 ? 15 : 7; else *s = CLAMP(*s + menu.right - menu.left, 16, 18); }
    else if( menu.left | menu.right ) *s = (*s + 8) % 16;
    else if( menu.down && *s % 8 == 7 ) *s = 16 + *s / 8 * 2;
    else *s = CLAMP(*s + menu.down - menu.up, 0, 18);

    unsigned held = gamepad(G) & 0xffff;
    for( int i = 0; i < 16; ++i ) {
        int x = MENU_X + i / 8 * cw, y = 38 + i % 8 * 18, vk = pad[i];
        const char *key = vk == TK_TAB ? "Fire" : vk == TK_SPACE ? "SPACE" : vk == TK_RETURN ? "ENTER" : vk == TK_LEFT ? "Left" : vk == TK_RIGHT ? "Right" : vk == TK_UP ? "Up" : vk == TK_DOWN ? "Down" : vk == TK_ESCAPE ? "Menu" : vk > 32 && vk < 128 ? va("%c", vk) : "None";
        int rc = menu_button(i, x, y, cw - 4, 18, "", listen == i ? "Press a key" : held >> i & 1 ? "Pressed" : NULL), on = menu_selected(i);
        rgba ink = on ? menu_black() : vk ? menu_white() : menu_gray();
        menu_print(x + 4, y + 5, on ? ink : menu_white(), names[i]); menu_print(x + 52, y + 5, ink, key);
        if( on ) menu_line(listen == i ? va("Press the key that %s should be. TAB is fire.|ESC Leave it", names[i]) : va("Button %s.|ENTER Change  DEL Clear", names[i]));
        if( on && menu.del ) pad[i] = 0, changed = 1;
        if( rc ) listen = i;
    }
    menu_pad_listening = listen >= 0;
    tigrFill(ui, MENU_X, 188, _320 - 20, 1, ui_ff);
    int bw = (cw * 2 - 4) / 4; // three buttons. middle one is larger
    if( menu_button(16, MENU_X, 193, bw - 4, 17, IC_BACK " Normal", NULL) ) {
        static const int normal[16] = {TK_LEFT,TK_RIGHT,TK_UP,TK_DOWN,TK_TAB,TK_UP,TK_TAB,TK_TAB,TK_SPACE,TK_RETURN,0,0,0,0,0,TK_ESCAPE};
        memcpy(pad, normal, sizeof(normal)), changed = 1;
    }
    if( menu_button(17, MENU_X + bw, 193, bw * 2 - 4, 17, "Only for this game", pads_own ? "Yes" : "No") ) {
        if( !pads_any() ) menu_tell("Load a game first.");
        else pads_use(!pads_own), pads_save();
    }
    if( changed && pads_own ) pads_save();
    int next = menu_button(18, MENU_X + bw * 3, 193, bw, 17, JOYSTICK_STR " Next", NULL) || (menu.tab && !menu_pad_listening);
    if( next ) ZX_PLAYERNUM = G % 4 + 1;
    if( *s == 16 ) menu_line("Buttons as they came.|ENTER Undo");
    if( *s == 17 ) menu_line(!pads_any() ? "Load a game first." : pads_own ? "Changes are only for this game.|ENTER All games" : "Changes are for all games.|ENTER Only this one");
    if( *s == 18 ) menu_line("Each one of the 4 has its own buttons.|ENTER Next");
    menu_print(MENU_X + 4, 220, menu_gray(), held ? "" : gamepad(G) ? "Press any button to try it." : "This gamepad is not connected.");
}

// ----------------------------------------------------------------------------
// settings

static void menu_glitch() { // black snow, as long as reset is pressed
    if( lobby_playing_together() ) return;
    for( int i = 0; i < app->w*app->h; ++i ) { unsigned l = rand()&0xf; app->pix[i] = tigrRGBA(l,l,l,255); }
    // corrupt bytes in vram+basic and basic
    for( byte *p = &VRAM[ rand64() % (6912+768) ], *e = p + (rand64()&3)+1 ; p < e; ++p) *p |= rand64()&255;
    for( byte *p = &VRAM[ 6144 + rand64() % 768 ], *e = p + (rand64()&3)+1 ; p < e; ++p) *p |= *e&255;
}
static void menu_page_machine() {
    static const char *speeds[] = { "50%", "60%", "100%", "120%", "150%", "200%", "400%" }; static const int speed_ids[] = { 50, 60, 100, 120, 150, 200, 400 };
    static const char *fasts[] = { "Off", "x2", "x4", "Auto" };
    static int model = -1; if( !menu.lazy || model < 0 ) model = menu_model_now();
    menu_begin("Machine");
    int row = menu.row;
    if( menu_pick(IC_MACHINE, "Model", &model, 7, menu_models, "ZX Spectrum model. It restarts.") ) menu_later('MODE', va("%d", menu_model_ids[model]));
    int speed = 0; while( speed < 6 && speed_ids[speed] < ZX_FPSMUL ) ++speed;
    if( menu_pick(IC_SPEED, "Speed", &speed, 7, speeds, "Z80 clock and frame rate.") ) ZX_FPSMUL = speed_ids[speed];
    menu_pick(IC_RUN, "Faster Z80", &ZX_FASTZ80, 4, fasts, ZX_FASTZ80 == 3 ? "No slowdowns in busy screens." : "Some music gets faster too.");
    menu_forward_row();
    menu_onoff(IC_CLOCK, "Speed counter", &ZX_FPSCOUNTER, "Frames per second, at the top.");
    menu_pick(IC_RUN, "Less input lag", &ZX_RUNAHEAD, 3, menu_lags, "Run-Ahead: x2 and x3 need more CPU.");
    menu_rule();
    if( menu_onoff(IC_WAND, "Multiface", &ZX_MULTIFACE, "Romantic Robot, for each model.") ) app_plug_multiface();
    menu_rule();
    menu_pick(IC_U, "ULA graphics", &ZX_ULAPLUS, 3, menu_ulas, "ULA, ULAplus, or ULAplus ultrawide.");
    menu_onoff(IC_K, "Older keyboard", &issue2, "Issue 2, for a few old games.");
    menu_onoff(IC_CLOCK, "Warmed up", &ZX_LATE, "Late timings: screen is 1 T-state later.");
    menu_do(FOLDER_STR, "Use my own ROM", NULL, "For this model. Cancel: original one.|ENTER Open", 'ROM', 0);
    menu_rule();
    if( menu.lb && menu_inside(MENU_X, menu.y - menu.scroll[PG_MACHINE], MENU_W - MENU_X - 6, menu.pitch) ) menu_glitch();
    if( menu_do(IC_RESET, "Reset", NULL, "Restarts the machine.|ENTER Reset", 'BOOT', 0) ) menu_close();
    if( menu_do(IC_WAND, "Magic NMI button", menu_fn_for('NMI'), "Multiface, or DISCiPLE snapshots.|ENTER Press", 'NMI', 0) ) menu_close();
    menu_end();
    if( menu.sel[PG_MACHINE] != row ) return;
    menu_side();
    for( int i = 0; i < 7; ++i, menu_side_y += 17 ) {
        int hover = menu_inside(MENU_W + 8, menu_side_y - 4, 140, 17) && !num_options;
        if( hover ) { tigrFill(ui, MENU_W + 8, menu_side_y - 4, 140, 17, ui_ff); mouse_cursor(2); if( menu.click ) model = i, menu_later('MODE', va("%d", menu_model_ids[i])), menu_flush(); }
        if( i == model ) menu_print(MENU_W + 14, menu_side_y, hover ? menu_black() : menu_white(), IC_OK);
        menu_print(MENU_W + 30, menu_side_y, hover ? menu_black() : menu_white(), menu_models[i]);
    }
}
static void menu_page_picture() {
    static const char *sizes[] = { "Auto", "x1", "x2", "x3", "x4", "x5", "x6", "x7", "x8" }; static int size, size_ui; if( !menu.lazy ) size = CLAMP(ZX_SCALE, 0, 8), size_ui = CLAMP(ZX_SCALEUI, 0, 8);
    int tv = menu_tv(), full = ZX_FULLSCREEN; const char *key = menu_fn_for('FULL');
    menu_begin("Picture");
    const char *names[7]; int ids[7], num = 0, at = 0;
    for( int i = 0; i < 7; ++i ) if( menu_tv_exists(i) ) { if( i == tv ) at = num; ids[num] = i, names[num++] = menu_tvs[i]; }
    if( menu_pick(IC_TV, "TV", &at, num, names, menu_tv_lines[tv]) ) tv = ids[at], ZX_SHADED = tv == 6, ZX_CRT = tv == 6 ? 0 : tv, app_apply_shader();
    menu_onoff(IC_STATIC, "Old RF signal", &ZX_RF, "Noise and ghosts of a real 80s TV.");
    menu_bar(IC_BOX, "Blur", &ZX_BLUR, "Softens the pixels.");
    menu_bar(IC_BOX, "Glow", &ZX_BLOOM, "Bloom: bright colours shine.");
    menu_bar(IC_BOX, "Grain", &ZX_GRAIN, "Film noise.");
    menu_rule();
    menu_link(IC_PALETTE, "Palettes", va("%.*s", (int)strcspn(2+ZXPaletteNames[ZX_PALETTE], "\n"), 2+ZXPaletteNames[ZX_PALETTE]), "Many of them, and your own ones.", PG_COLOURS);
    if( menu_pick(IC_SIZE, "Size", &size, 9, sizes, va("Now x%d. Auto: as large as possible.", os.scale_pic)) ) menu_later('ZOOM', va("%d", size));
    if( menu_pick(IC_SIZE, "Menu size", &size_ui, 9, sizes, va("Now x%d. Auto: small, but easy to read.", os.scale)) ) menu_later('ZOMU', va("%d", size_ui));
    if( menu_row(IC_FULL, "Full screen", full ? "On" : key ? key : "Off", "Also with ALT+ENTER.|ENTER Change") ) cmdkey = 'FULL', cmdarg = 0;
    menu_rule();
    menu_do(FOLDER_STR, "Load a shader", NULL, "Any .fx file. Needs OpenGL.|ENTER Open", 'SHAD', 0);
    if( menu_row(IC_LENS, "Lenslok helper", ZX_LENSLOK ? "On" : "Off", "Reads codes of protected games.|ENTER Change") ) { ZX_LENSLOK ^= 1; if( ZX_LENSLOK ) menu_close(), menu_report('LENS'); }
    menu_do(IC_BACK, "Back to normal", NULL, "Picture settings as they came.|ENTER Undo", 'SETG', 0);
    menu_end();
}
static void menu_edit(int slot);
static void menu_page_colours() {
    int ext = countof(ZXPaletteNames) - 1, x = MENU_X + 4, y = MENU_TOP + 2, num = ext + 1, *s = &menu.sel[PG_COLOURS], old = ZX_PALETTE, pick = -1;
    int about = ZX_PALETTE, xs[countof(ZXPaletteNames)], ys[countof(ZXPaletteNames)];
    menu_begin("Palettes");
    menu.count[PG_COLOURS] = 0; // arrows are used in another way

    for( int i = 0; i < num; ++i ) { // flowing text
        if( i != ext && !ZXPalettes[i][1] ) { xs[i] = ys[i] = -1000; continue; } // empty
        const char *name = va("%.*s", (int)strcspn(2+ZXPaletteNames[i], "\n"), 2+ZXPaletteNames[i]); int w = menu_width(name) + 5;
        if( x + w > MENU_W - 4 ) x = MENU_X + 4, y += 10;
        int on = i == ZX_PALETTE && *s == 0, now = i == ZX_PALETTE, off = i == ext && !ZXPalettes[ext][1];
        if( on ) tigrFill(ui, x - 3, y - 1, w + 1, 10, ui_ff); else if( now ) ui_rect(ui, x - 3, y - 2, x - 3 + w, y + 8);
        menu_print(x, y, on ? menu_black() : off ? menu_gray() : menu_white(), name);
        if( menu_inside(x - 3, y - 1, w + 1, 10) && !num_options ) { mouse_cursor(2); about = i; if( menu.click ) pick = i, *s = 0; }
        xs[i] = x, ys[i] = y, x += w + 4;
    }
    y += 12;

    // keys: 0: palettes, 1..16: colors, 17: edit, 18: load, 19: copy
    if( *s == 0 ) {
        int line = 0; if( menu.up ) line = -1; if( menu.down ) line = 1;
        if( menu.left | menu.right ) { pick = ZX_PALETTE; do pick = (pick + num + menu.right - menu.left) % num; while( !ZXPalettes[pick][1] ); }
        if( line ) { // nearest one in other line
            int best = 1<<20, want = -1;
            for( int i = 0; i < num; ++i ) { int dy = (ys[i] - ys[ZX_PALETTE]) * line; if( dy <= 0 ) continue; int d = dy * 1000 + abs(xs[i] - xs[ZX_PALETTE]); if( d < best ) best = d, want = i; }
            if( want >= 0 ) pick = want; else if( line > 0 ) *s = 1;
        }
    }
    else if( *s <= 16 ) { int c = *s - 1; if( menu.left && c % 8 ) --c; if( menu.right && c % 8 < 7 ) ++c; if( menu.up ) c -= 8; if( menu.down ) c += 8; *s = c < 0 ? 0 : c > 15 ? 17 + c % 8 * 3 / 8 : c + 1; }
    else { *s = CLAMP(*s + menu.right - menu.left, 17, 19); if( menu.up ) *s = 9 + (*s - 17) * 3; }
    if( pick >= 0 ) { if( pick == ext && !ZXPalettes[ext][1] ) menu_edit(0); else if( pick != ZX_PALETTE ) palette_use(ZX_PALETTE = pick, 1); }

    // its 16 colors. any of them opens the editor
    int cw = MENU_W < MENU_PANEL ? (MENU_W - 20) / 8 : 24, bw = (MENU_W - MENU_X - 14) / 3; // there is less room as a preview
    tigrFill(ui, MENU_X, y, MENU_W - MENU_X - 6, 1, ui_ff); y += 6;
    unsigned *pal = ZXPalettes[ZX_PALETTE];
    for( int c = 0; c < 16; ++c ) {
        int cx = MENU_X + 4 + c % 8 * cw, cy = y + c / 8 * 16; TPixel p; p.rgba = pal[c] | 0xff000000;
        if( *s == c + 1 ) tigrFill(ui, cx - 2, cy - 2, cw + 2, 17, ui_ff);
        tigrFill(ui, cx, cy, cw - 2, 13, menu_mix(42)); tigrFill(ui, cx + 1, cy + 1, cw - 4, 11, p);
        if( menu_inside(cx, cy, cw, 16) && !num_options ) { mouse_cursor(2); if( menu.moved || menu.click ) *s = c + 1; if( menu.click ) { menu_edit(c); return; } }
    }
    if( *s >= 1 && *s <= 16 && menu.enter ) { menu_edit(*s - 1); return; }
    y += 33;
    int icons = bw > 60;
    if( menu_button(17, MENU_X, y, bw, 15, icons ? IC_PALETTE " Edit" : "Edit", NULL) ) { menu_edit(0); return; }
    if( menu_button(18, MENU_X + bw + 4, y, bw, 15, icons ? FOLDER_STR " Load" : "Load", NULL) ) cmdkey = 'PALB';
    if( menu_button(19, MENU_X + bw * 2 + 8, y, bw, 15, icons ? IC_WAND " Copy" : "Copy", NULL) ) { // to Custom, and tweak it
        static uint64_t asked; static int which;
        if( ZX_PALETTE == ext ) menu_edit(0);
        else if( ZXPalettes[ext][1] && memcmp(ZXPalettes[ext], pal, 64) && (which != ZX_PALETTE || time_ns() - asked > 4000000000ull) ) which = ZX_PALETTE, asked = time_ns(), menu_tell("Your Custom palette will be lost. Again to go on.");
        else {
            unsigned copy[16]; for( int c = 0; c < 16; ++c ) copy[c] = pal[c] | 0xff000000;
            asked = 0;
            if( pal_loadbin(copy, sizeof(copy)) ) { palette_use(ZX_PALETTE = ext, 0); menu_edit(0); menu_tell("Copied to Custom. Change whatever you like."); }
            else menu_tell("Cannot save it.");
        }
        return;
    }
    menu_wrap(MENU_X + 4, y + 18, MENU_W - MENU_X - 14, menu_gray(), ZXPalettesInfo[about], 1); // the one below the mouse, or current one
    menu_line(*s == 0 ? "Click a name to use it.|" IC_LEFT " \xe2\x86\x92 Next" : *s == 18 ? ".pal .gpl .hex, as your Custom one.|ENTER Open" : *s == 19 ? "Copies this one to Custom, to tweak it.|ENTER Copy" : "Make your own one.|ENTER Edit");
}

// editor: every color of every palette, in 8 columns: black, blue, red, magenta, green, cyan, yellow and white. each one goes to the
// column that it looks like, no matter which slot it comes from: some palettes are inverted, monochrome, or just weird.
// `editor.pal` is what user sees while editing. it goes to the Custom palette once saved, others are never changed.

static struct { unsigned pal[16], from[16]; int slot, saved; unsigned *cols[8]; int num[8]; } editor;

static int editor_by_luma(const void *a, const void *b) {
    TPixel x, y; x.rgba = *(const unsigned*)a, y.rgba = *(const unsigned*)b;
    int d = (x.r * 299 + x.g * 587 + x.b * 114) - (y.r * 299 + y.g * 587 + y.b * 114);
    return d ? d : (x.rgba > y.rgba) - (x.rgba < y.rgba);
}
static int editor_column(unsigned color) {
    TPixel c; c.rgba = color;
    int max = c.r > c.g ? c.r : c.g, min = c.r < c.g ? c.r : c.g; if( c.b > max ) max = c.b; if( c.b < min ) min = c.b;
    int d = max - min; if( max < 44 ) return 0; if( d < 28 || d * 100 / max < 14 ) return 7;
    float hue = max == c.r ? 60.f * (c.g - c.b) / d : max == c.g ? 120 + 60.f * (c.b - c.r) / d : 240 + 60.f * (c.r - c.g) / d; if( hue < 0 ) hue += 360;
    return hue < 20 || hue >= 335 ? 2 : hue < 70 ? 6 : hue < 160 ? 4 : hue < 200 ? 5 : hue < 262 ? 1 : 3;
}
static const char *editor_source(unsigned color) { // "Vivid, Skin +2": palettes that have this color
    char s[128] = ""; int more = 0;
    for( int p = 0; p < countof(ZXPalettes) - 1; ++p ) {
        int k = 0; while( k < 16 && (ZXPalettes[p][k] | 0xff000000) != color ) ++k;
        if( k == 16 || !ZXPalettes[p][1] ) continue;
        const char *name = 2 + ZXPaletteNames[p]; int n = strcspn(name, "\n"), len = strlen(s);
        if( len && len + n > (_320 < 500 ? 11 : 40) ) ++more; else snprintf(s + len, sizeof(s) - len, "%s%.*s", len ? ", " : "", n, name);
    }
    return !s[0] ? "Your own color" : more ? va("%s +%d", s, more) : va("%s", s);
}
static void menu_edit(int slot) { // opens the editor
    int ext = countof(ZXPalettes) - 1;
    for( int c = 0; c < 8; ++c ) editor.num[c] = 0, editor.cols[c] = realloc(editor.cols[c], ext * 16 * sizeof(unsigned));
    for( int p = 0; p < ext; ++p ) if( ZXPalettes[p][1] ) for( int k = 0; k < 16; ++k ) {
        unsigned color = ZXPalettes[p][k] | 0xff000000; int c = editor_column(color), i = 0;
        while( i < editor.num[c] && editor.cols[c][i] != color ) ++i;
        if( i == editor.num[c] ) editor.cols[c][editor.num[c]++] = color;
    }
    for( int c = 0; c < 8; ++c ) qsort(editor.cols[c], editor.num[c], sizeof(unsigned), editor_by_luma);
    for( int i = 0; i < 16; ++i ) editor.pal[i] = editor.from[i] = ZXPalettes[ZX_PALETTE][i] | 0xff000000;
    editor.slot = slot, editor.saved = 0;
    menu_push(PG_EDITOR);
}
static void menu_page_editor() {
    enum { CW = 6, CH = 5, PER = 4, SAVE = 5000, UNDO }; // colors are cells of a table, PER of them per line and column
    int *s = &menu.sel[PG_EDITOR], y = MENU_TOP + 2, rows = (menu_height() - y - 66) / CH, max = rows * PER;
    menu_begin("Editor");
    menu.count[PG_EDITOR] = 0; // arrows are used in another way
    if( menu.preview ) return;

    // keys: a cell is column * 512 + index
    int c = *s / 512, i = *s % 512, set = -1; unsigned color = 0;
    if( *s < SAVE ) {
        if( menu.left )  { if( i % PER ) --i; else if( c ) --c, i += PER - 1; }
        if( menu.right ) { if( i % PER < PER - 1 && i + 1 < editor.num[c] ) ++i; else if( c < 7 ) ++c, i -= i % PER; }
        if( menu.up && i >= PER ) i -= PER;
        if( menu.down ) { if( i / PER < (editor.num[c] - 1) / PER ) i += PER; else i = -1; }
        if( i >= 0 ) { if( i >= editor.num[c] ) i = editor.num[c] - 1; if( i >= max ) i = max - 1; *s = c * 512 + i; } else *s = c < 4 ? SAVE : UNDO;
    }
    else { if( menu.left ) *s = SAVE; if( menu.right ) *s = UNDO; if( menu.up ) *s = (*s == SAVE ? 0 : 4 * 512) + editor.num[*s == SAVE ? 0 : 4] - 1; }
    if( menu.tab ) editor.slot = (editor.slot + (key_held(TK_SHIFT) ? 15 : 1)) % 16;

    // all colors
    for( c = 0; c < 8; ++c ) for( i = 0; i < editor.num[c] && i < max; ++i ) {
        int x = MENU_X + 4 + c * 24 + i % PER * CW, cy = y + i / PER * CH, cell = c * 512 + i; TPixel p; p.rgba = editor.cols[c][i];
        tigrFill(ui, x, cy, CW - 1, CH - 1, p);
        if( menu_inside(x, cy, CW, CH) && !num_options ) { mouse_cursor(2); if( menu.moved || menu.press ) *s = cell; if( menu.lb && menu.press ) set = cell; }
    }
    if( *s < SAVE ) {
        int cc = *s / 512, ci = *s % 512, x = MENU_X + 4 + cc * 24 + ci % PER * CW, cy = y + ci / PER * CH;
        ui_rect(ui, x - 1, cy - 1, x + CW - 1, cy + CH - 1);
        if( menu.enter ) set = *s;
        color = editor.cols[cc][ci];
    }
    y += rows * CH + 3;
    tigrFill(ui, MENU_X, y, MENU_W - MENU_X - 6, 1, ui_ff); y += 6;

    // the palette. click one to choose it, again to type its value, or drag it to another one to swap them
    static int drag = -1; int over = -1, type = -1;
    for( c = 0; c < 16; ++c ) {
        int cx = MENU_X + 4 + c % 8 * 24, cy = y + c / 8 * 16; TPixel p; p.rgba = editor.pal[c];
        if( editor.slot == c ) tigrFill(ui, cx - 2, cy - 2, 26, 17, ui_ff);
        tigrFill(ui, cx, cy, 22, 13, menu_mix(42)); tigrFill(ui, cx + 1, cy + 1, 20, 11, p);
        if( menu_inside(cx, cy, 24, 16) && !num_options ) over = c, mouse_cursor(2);
    }
    if( menu.press ) drag = over;
    if( menu.click && drag >= 0 && over >= 0 ) {
        if( drag != over ) { unsigned t = editor.pal[drag]; editor.pal[drag] = editor.pal[over], editor.pal[over] = t; }
        else if( over == editor.slot ) type = over;
        editor.slot = over;
    }
    if( !menu.lb ) drag = -1;
    if( type >= 0 ) pick_color((byte*)&editor.pal[type]), editor.pal[type] |= 0xff000000;
    if( set >= 0 ) editor.pal[editor.slot] = editor.cols[set / 512][set % 512];
    memcpy(ZXPalette, editor.pal, sizeof(editor.pal)); // user sees it at once
    y += 33;

    if( menu_button(SAVE, MENU_X, y, 98, 15, DISK_STR " Save", NULL) ) {
        if( pal_loadbin(editor.pal, sizeof(editor.pal)) ) { editor.saved = 1; ZX_PALETTE = countof(ZXPalettes) - 1; menu_back(); menu_tell("Saved as Custom."); return; }
        menu_tell("Cannot save it.");
    }
    if( menu_button(UNDO, MENU_X + 104, y, 98, 15, IC_BACK " Undo", NULL) ) memcpy(editor.pal, editor.from, sizeof(editor.pal));

    if( menu.moved ) menu.told_until = 0; // colors tell where they come from
    TPixel p; p.rgba = color;
    menu_line(over >= 0 ? va("%s|Click %s  Drag Swap", editor_source(editor.pal[over]), over == editor.slot ? "Type it" : "Change it")
        : *s == SAVE ? "It replaces your Custom palette.|ENTER Save" : *s == UNDO ? "As it was.|ENTER Undo" : va("#%02x%02x%02x %s|ENTER Use  TAB Next", p.r, p.g, p.b, editor_source(color)));
}
static void menu_page_sound() {
    menu_begin("Sound");
    if( menu_row(IC_NOTE, "Audio", ZX_MUTE ? "Off" : "On", "Everything that is heard.|ENTER Change") ) ZX_MUTE = !ZX_MUTE;
    menu_rule();
    menu_onoff(IC_NOTE, "Beeper", &ZX_BEEPER, "Speaker of the Spectrum. Tapes too.");
    menu_pick(IC_MUSIC, "Music chip", &ZX_AY, 3, menu_chips, "AY core: off, AY fast, YM accurate.");
    menu_pick(IC_WAVE, "Speakers", &ZX_STEREO, 3, menu_speakers, "ABC is Western, ACB is Eastern.");
    menu_onoff(IC_MUSIC, "Two music chips", &ZX_TURBOSOUND, "TurboSound: 6 channels.");
    menu_onoff(IC_WAVE, "Show the waves", &ZX_WAVES, "Oscilloscope, while playing.");
    menu_end();
}
static void menu_page_controls() {
    menu_begin("Controls");
    for( int i = 0; i < countof(menu_joys); ++i ) { // who is plugged in each port. somebody may be in many of them
        int bit = menu_joys[i].bit, who = 0; for( int k = 0; k < 5; ++k ) if( ZX_JOYSTICKS[k] & bit ) { who = k + 1; break; }
        int step = menu_step(who ? IC_OK : IC_BOX, menu_joys[i].name, who ? menu_players[who-1] : menu_selected(menu.row) ? "None" : "", menu_joys[i].line);
        if( !step ) continue;
        who = (who + 6 + step) % 6;
        for( int k = 0; k < 5; ++k ) ZX_JOYSTICKS[k] = (ZX_JOYSTICKS[k] & ~bit) | (k + 1 == who ? bit : 0);
        if( ZX_JOYSTICKS[0] && ZX_GUNSTICK ) ZX_MOUSE = 0; // prevent gunstick/lightgun conflict
    }
    int fire = ZX_JOYSTICKS_AUTOFIRE[0];
    if( menu_pick(IC_FIRE, "Autofire", &fire, 4, menu_fires, "For all joysticks.") ) for( int k = 0; k < 5; ++k ) ZX_JOYSTICKS_AUTOFIRE[k] = fire;
    menu_rule();
    if( menu_pick(MOUSE_STR, "Mouse", &ZX_MOUSE, 3, menu_mice, "Kempston mouse, or Gunstick light gun.") ) if( ZX_GUNSTICK ) ZX_JOYSTICKS[0] = 0;
    menu_pick(IC_FIRE, "Mouse autofire", &ZX_MOUSE_AUTOFIRE, 4, menu_fires, "For the left button.");
    menu_link(JOYSTICK_STR, "Gamepad buttons", NULL, "Bindings for each button.", PG_PAD);
    menu_link(IC_F, "Function keys", NULL, "F1 to F12.", PG_KEYS);
    menu_link(IC_K, "Typing", NULL, "Letters, tokens and clipboard.", PG_TYPING);
    menu_onoff(IC_K, "Recreated Spectrum", &ZX_RECREATED, "Bluetooth keyboard in game mode (A)");
    if( menu_row(IC_BACK, "Back to normal", NULL, "Joysticks as they came.|ENTER Undo") ) {
        static const int normal[5] = { 1|2|16, 4, 8, 0, 0 };
        for( int k = 0; k < 5; ++k ) ZX_JOYSTICKS[k] = normal[k], ZX_JOYSTICKS_AUTOFIRE[k] = 0;
        if( ZX_GUNSTICK ) ZX_MOUSE = 0;
    }
    menu_end();
}
static void menu_page_typing() {
    menu_begin("Typing");
    if( menu_onoff(IC_L, "Letters in 48 BASIC", &ZX_KLMODE, "L mode: P types P, not PRINT.") ) ZX_KLMODE_PATCH_NEEDED = 1;
    if( menu_do(IC_DOWN, "Paste text", NULL, "Types your clipboard, in BASIC.|ENTER Paste", 'CLIP', 0) ) menu_close();
    menu_rule();
    menu_onoff(IC_K, "Older keyboard", &issue2, "Issue 2, for a few old games.");
    menu_end();
}
static void menu_page_more() {
    menu_begin("More");
    int games = !!ZX_BROWSER;
    if( menu_onoff(IC_GLOBE, "Online games", &games, "Games in ZXDB.") ) ZX_BROWSER = games, games_.dirty = 1;
    if( menu_onoff(IC_WAVE, "Online demos", &ZX_DEMOS, "Demoscene in ZXDB. Both off: only files on this PC.") ) games_.dirty = 1;
    menu_do(FOLDER_STR, "My games folder", NULL, menu_fit(ZX_FOLDER ? menu_clean(ZX_FOLDER) : "Not chosen yet.", 270), 'SCAN', 0);
    menu_onoff(IC_PAUSE, "Pause when I leave", &ZX_PAUSE, "Stops when the window has no focus.");
    menu_onoff(IC_PLAY, "Carry on next time", &ZX_RESUME, "Resumes your last session.");
    menu_rule();
    menu_do(IC_GHOST, "Make a game .exe", NULL, "Standalone player with one game in it.|ENTER Open", 'MAKE', 0);
    if( menu_row(IC_HORACE, "Horace on screen", ZX_HORACE ? "On" : "Off", "Keeps you company. Multiplayer for kids.|ENTER") ) ZX_HORACE = !ZX_HORACE;
    menu_rule();
    if( menu_onoff(IC_CONSOLE, "Console", &ZX_CONSOLE, "Log window.") ) loggers(ZX_CONSOLE);
    menu_onoff(IC_BUG, "Debugger", &ZX_DEBUG, "Z80 registers and disassembly.");
    menu_onoff("d", "Developer tools", &ZX_DEVTOOLS, "Keyboard is for the tools, not the game.");
    menu_rule();
    menu_link("i", "About Spectral", NULL, "Version, web and credits.", PG_ABOUT);
    menu_end();
}
static void menu_page_about() {
    int total = numok + numwarn + numerr;
    menu_begin("About");
    if( menu_row(LINK_STR, "Web page", NULL, "spectral.zxe.io|ENTER Open") ) visit("https://spectral.zxe.io");
    if( menu_row(LINK_STR, "Source code", NULL, "github.com/r-lyeh/Spectral|ENTER Open") ) visit("https://github.com/r-lyeh/Spectral");
    menu_rule();
    menu_note("Spectral " SPECTRAL "\nPublic Domain.");
    menu_note(va("Catalog: %s\n%d entries.", ZXDB_VERSION + countof("version"), zxdb_count()));
    if( numgames ) menu_note(va("Your folder: %d games%s", numgames - 1, total ? va(",\n%d%% of the tried ones work.", (total - numerr) * 100 / total) : "."));
    menu_end();
}

// ----------------------------------------------------------------------------
// main menu

static void menu_open_any() { // file dialog
    const char *file = app_loadfile(ZX_FOLDER); static char *copy;
    if( file ) { if( copy ) free(copy); menu_open_file = copy = strdup(file), menu_open_model = 0; }
}
static void menu_page_root() { // it is always the same one, no matter what is loaded
    int together = lobby_playing_together(), guest = together && !lobby.host_role, media = ZX_MEDIA && ZX_MEDIA[0];
    menu_begin("Spectral");
    if( !menu.preview ) { // way out, for whoever does not look at the keyboard
        const char *t = "ESC Resume"; int x = MENU_W - 10 - menu_width(t), hover = menu_inside(x - 4, 8, MENU_W - x, 18) && !num_options;
        if( hover ) { tigrFill(ui, x - 4, 10, menu_width(t) + 7, 14, ui_ff); mouse_cursor(2); if( menu.click ) { menu_close(); return; } }
        menu_print(x, 13, hover ? menu_black() : menu_gray(), t);
    }

    if( lobby.asking[0] ) {
        if( menu_row(IC_MAN, va("Let %s in", lobby.asking_name), NULL, "They play here, and see your IP address.|ENTER Yes") ) cmdkey = 'LYES', cmdarg = va("%s", lobby.asking);
        if( menu_row(CLOSE_STR, "No, thanks", NULL, "Not now.|ENTER No") ) cmdkey = 'LNO', cmdarg = va("%s", lobby.asking);
        menu_rule();
    }
    if( !guest ) {
        int catalog = games_online();
        if( menu_row(FOLDER_STR, "Library", catalog ? "Search all" : NULL, catalog ? "ZXDB catalog and your own files.|ENTER Open" : "Your own files.|ENTER Open") ) games_.fresh = 1, menu_push(PG_GAMES);
        menu_next(PG_GAMES);
        if( menu_row(IC_DOWN, "Open a file", "Or drop it", "TAP TZX PZX CSW DSK MGT TRD SNA Z80...|ENTER Open") ) menu_open_any();
        if( menu_row(IC_CONSOLE, "Start BASIC", menu_models[menu_model_now()], "Ejects everything, and restarts.|ENTER Start") ) cmdkey = 'BASI', menu_close();
        menu_rule();
    }
    if( media ) if( menu_row(IC_BOOK, menu_media_title(), NULL, ZXDB.ids[0] ? "Map, cheats, versions, facts.|ENTER Open" : "Cheats and menus in English.|ENTER Open") ) { menu_game_loaded(); menu_push(PG_GAME); }
    if( media ) { menu_next(PG_GAME); if( menu.next == PG_GAME && !menu.preview ) menu_game_loaded(); }
    { const char *f1 = menu_fn_for('SAVE'), *f2 = menu_fn_for('LOAD'); menu_link(SNAP_STR, guest ? "Save" : "Save and load", va("%s%s%s", f1 ? f1 : "", f1 && f2 ? " " : "", f2 && !guest ? f2 : ""), "Savestates, pictures and video.", PG_SAVES); }
    if( !guest ) menu_link(disk_inserted() && !tape_loaded() ? DISK_STR : IC_FF, tape_loaded() ? "Tape" : disk_inserted() ? "Disk" : "Tape and disk", menu_media_status(), "Play, turn over, insert, eject.", PG_TAPE);
    menu_rule();
    if( !guest ) menu_link(IC_MACHINE, "Machine", menu_models[menu_model_now()], "Model, speed, input lag, Multiface.", PG_MACHINE);
    menu_link(IC_TV, "Picture", va("%s%s", menu_tvs[menu_tv()], ZX_RF ? ", RF" : ""), "TV, palettes, size, full screen.", PG_PICTURE);
    menu_link(IC_NOTE, "Sound", ZX_MUTE ? "Off" : !ZX_AY && !ZX_BEEPER ? "Off" : !ZX_AY ? "Beeper" : ZX_STEREO ? "Stereo" : "Mono", "Music chip and speakers.", PG_SOUND);
    menu_link(JOYSTICK_STR, "Controls", menu_joy_now(0), "Joysticks, mouse, gamepads, keys.", PG_CONTROLS);
    menu_link(LOBBY_STR2(lobby.unread && ZXFlashFlag), "Play together", together ? va("%s", menu_fit(lobby.friend_name, 70)) : lobby.state == LOBBY_ON ? lobby.unread ? va("%d new", lobby.unread) : "Online" : "Offline", "Chat, invite, join, rankings.", PG_LOBBY);
    menu_link(IC_MORE, "More", NULL, "Catalog, folder, tools, about.", PG_MORE);
    if( together ) if( menu_row(CLOSE_STR, va("Leave %s", lobby.friend_name), NULL, "Stop playing together.|ENTER Leave") ) cmdkey = 'LBYE', menu_close();
    if( guest ) { menu_rule(); menu_note(va("Games, tape, machine and reset belong to %s, the host. A host sees the whole menu.", lobby.friend_name)); }
    else if( menu_row(IC_QUIT, "Quit", NULL, ZX_RESUME ? "Your session is saved.|ENTER Quit" : "See you soon.|ENTER Quit") ) cmdkey = 'QUIT';
    menu_end();

}

static void menu_leave(int page) {
    if( page == PG_PAD ) menu_pad_listening = 0;
    if( page == PG_GAMES ) games_.typing = 0;
    if( page == PG_EDITOR ) palette_use(ZX_PALETTE, 0); // forget whatever was not saved
}

// ----------------------------------------------------------------------------

static void menu_draw(int page) {
    static void (*pages[PG_COUNT])() = {
        [PG_ROOT] = menu_page_root, [PG_GAME] = menu_page_game, [PG_TEXT] = menu_page_text, [PG_IMAGE] = menu_page_image, [PG_CHEATS] = menu_page_cheats,
        [PG_TRACKS] = menu_page_tracks, [PG_GAMES] = menu_page_games, [PG_VERSIONS] = menu_page_versions, [PG_REPLAYS] = menu_page_replays, [PG_SAVES] = menu_page_saves, [PG_TAPE] = menu_page_tape,
        [PG_LOADING] = menu_page_loading, [PG_MACHINE] = menu_page_machine, [PG_PICTURE] = menu_page_picture, [PG_COLOURS] = menu_page_colours, [PG_EDITOR] = menu_page_editor, [PG_SOUND] = menu_page_sound,
        [PG_CONTROLS] = menu_page_controls, [PG_PAD] = menu_page_pad, [PG_KEYS] = menu_page_keys, [PG_KEY] = menu_page_key, [PG_TYPING] = menu_page_typing,
        [PG_MORE] = menu_page_more, [PG_ABOUT] = menu_page_about, [PG_LOBBY] = menu_page_lobby, [PG_PERSON] = menu_page_person, [PG_CODE] = menu_page_code,
        [PG_FACE] = menu_page_face, [PG_FILTERS] = menu_page_filters, [PG_RANKS] = menu_page_ranks, [PG_CHOOSE] = menu_page_choose,
    };
    pages[page]();
}
#include "app/menu_slide.h"

void menu_frame() { // everything that is drawn on top of the machine

    menu.pitch = 17;
    menu_theme();
    menu.line[0] = menu.keys[0] = 0;
    menu_input();
    draw_lobby();

    if( browser && !menu.depth ) menu_open(PG_ROOT);
    if( browser ) {
        int page = menu_page();
        static int prev; if( prev != page ) { prev = page; if( page == PG_GAMES ) games_start(); }
        menu_panels(page);
        if( lobby.asking[0] && browser && page != PG_ROOT ) menu_line(va("%s wants to join you!|ESC Answer", menu_fit(lobby.asking_name, 80)));
        if( browser ) menu_foot(255);
        if( browser && menu.lazy && time_ns() > menu.lazy_at ) menu_flush();
    } else {
        menu_strip();
        if( ZX_FPSCOUNTER ) { // real speed, and how many times faster than a real one. other corner is for rec and replay icons
            const char *t = va("%d fps  x%.1f", (int)(ZX_FPS + 0.5f), ZX_FPS / 50);
            int w = menu_width(t); tigrFill(ui, 3, 3, w + 7, 13, ui_00);
            menu_print(7, 6, menu_white(), t);
        }
        draw_tape_counter();
        if( ZX_LENSLOK ) menu_line("Point at the code.|Right-click to close");
        int asked = lobby_ui_question(), told = menu.told[0] && time_ns() < menu.told_until;
        if( !menu.line[0] && !menu.keys[0] && time_ns() < menu.hint_until && !ZX_PLAYER ) { // first seconds
            const char *save = menu_fn_for('SAVE'), *load = menu_fn_for('LOAD'), *full = menu_fn_for('FULL');
            menu_line(va("ESC Menu|%s%s%s%s%s%s", save ? save : "", save ? " Save  " : "", load ? load : "", load ? " Load  " : "", full ? full : "", full ? " Full" : ""));
        }
        if( asked || told || menu.line[0] || menu.keys[0] ) menu_foot(255);
    }

    menu_fetch_frame();
    menu_ghost_frame();
    lobby_face_frame();
}
void menu_loaded(const char *title) { // some media was loaded: play it
    recent_add(ZX_MEDIA, title);
    cheats_forget();
    menu_close();
    menu.told[0] = 0, menu.hint_until = time_ns() + 6000000000ull;
}
