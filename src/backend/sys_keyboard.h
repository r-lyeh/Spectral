unsigned gamepad(int);
unsigned gamepad3(int,float,float);

char *app_clipboard;

static int key_char[16] = {0}, key_chars = 0; // characters typed in this frame. zero terminated
#define key_char(idx) (key_char[(idx) % countof(key_char)])
#define key_read() do {\
    memset(key_char,0,sizeof(key_char)); \
    for( key_chars = 0; key_chars < os.num_chars && key_chars < countof(key_char)-1; ++key_chars ) key_char[key_chars] = os.chars[key_chars]; \
} while(0)

// first 17 codes are gamepad buttons. see PADVK_* in sys_gamepad.h
int key_state(int vk)      { return vk <= 16 ? !!(gamepad( 1) & (1<<vk)) : os.keys[vk & 255]; }
int key_state_prev(int vk) { return vk <= 16 ? !!(gamepad(-1) & (1<<vk)) : os.prev[vk & 255]; }

#define key_held(keycode) (key_state(keycode))
#define key_down(keycode) (key_state(keycode) && !key_state_prev(keycode))
#define key_trigger(keycode) key_down(keycode) // @todo: deprecate me, use key_down() instead
#define key_pressed(keycode) (key_state(keycode))
#define key_released(keycode) (!key_state(keycode) && key_state_prev(keycode))

int key_repeat_(unsigned char vk, int table[256]) {
    table[vk] *= !!key_pressed(vk);
    table[vk] += !!key_pressed(vk);
    return table[vk] == 1 || table[vk] > 32;
}
int key_repeat(unsigned char vk) {
    static int table[256] = {0}; // @fixme: table[num_windows][256];
    return key_repeat_(vk, table);
}
int key_longpress(unsigned char vk) {
    static int table[256] = {0}; // @fixme: table[num_windows][256];
    table[vk] *= !!key_pressed(vk);
    table[vk] += !!key_pressed(vk);
    return table[vk] == 40; // 50==1.00s, 40==0.80s
}

char* keyboard() { // keys now[256] + old[256] + older[256] (2-frame delay)
    static char t[256*3] = {0};
    return t;
}
char* readkeys() { // reads whole keyboard. copies current into previous frame. updates current.
    char *kbd = keyboard();
    memcpy(kbd+512, kbd+256, 256);
    memcpy(kbd+256, kbd, 256);
    memcpy(kbd, os.keys, 256);
    return kbd;
}
