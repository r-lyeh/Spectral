#include <signal.h>
// -----------------------------------------------------------------------------
// video recording. first choice is ffmpeg, as its files are smaller. if it is not there, or it fails: our own encoder. see sys_mp4.h
// [src] http://blog.mmacklin.com/2013/06/11/real-time-video-capture-with-ffmpeg/

static FILE* rec_ffmpeg;
#include "video/sys_mp4.h"
static mp4* rec_mp4;

bool record_enabled();

int record_has_ffmpeg() {
#ifdef _WIN32
    // do not run anything to find it: a console window would flash, and steal the focus of a full screen window
    char found[MAX_PATH];
    if( !SearchPathA(NULL, "ffmpeg.exe", NULL, MAX_PATH, found, NULL) ) return 0;
    // try to avoid flashing console in win32 app
    // this does not happen if launched from cmd.exe
    // or, if entrypoint is main() instead of WinMain()
    do_once if( !GetConsoleWindow() ) {
        AllocConsole();
        ShowWindow(GetConsoleWindow(), SW_HIDE);
    }
    return 1;
#else
    // check if not installed or not in path or not executable or some other error
    static int has_ffmpeg;
    do_once has_ffmpeg = !system("which ffmpeg >/dev/null 2>&1");
    return has_ffmpeg;
#endif
}

// ffmpeg reads a single pipe, so video and audio travel inside a matroska stream: raw RGBA pictures and 16-bit stereo sound.
// each picture gets exactly 1/fps seconds of sound, so they stay together no matter how fast we run. see record_audio()

static byte  rec_mkv[256]; static int rec_mkv_len; // small headers are built in here
static void  mkv_put(const void *data, int len) { memcpy(rec_mkv + rec_mkv_len, data, len), rec_mkv_len += len; }
static void  mkv_num(uint64_t v, int bytes) { while( bytes-- > 0 ) rec_mkv[rec_mkv_len++] = (byte)(v >> (bytes * 8)); }
static void  mkv_id(unsigned id) { mkv_num(id, id > 0xFFFFFF ? 4 : id > 0xFFFF ? 3 : id > 0xFF ? 2 : 1); }
static void  mkv_size(uint64_t len) { mkv_num(len | 1ull << 56, 8); } // always 8 bytes
static void  mkv_uint(unsigned id, unsigned v) { mkv_id(id), mkv_num(0x84, 1), mkv_num(v, 4); }
static void  mkv_text(unsigned id, const char *t) { mkv_id(id), mkv_num(0x80 | strlen(t), 1), mkv_put(t, strlen(t)); }
static int   mkv_open(unsigned id) { mkv_id(id), mkv_size(0); return rec_mkv_len; }
static void  mkv_close(int from) { int end = rec_mkv_len; rec_mkv_len = from - 8, mkv_size(end - from), rec_mkv_len = end; }

static int mkv_header(FILE *fp, int w, int h) {
    union { float f; unsigned u; } hz = { AUDIO_FREQUENCY };
    rec_mkv_len = 0;
    int a = mkv_open(0x1A45DFA3); mkv_text(0x4282, "matroska"), mkv_uint(0x4287, 4), mkv_uint(0x4285, 2); mkv_close(a);
    mkv_id(0x18538067), mkv_num(0x01FFFFFFFFFFFFFFull, 8); // segment, of unknown size
    a = mkv_open(0x1549A966); mkv_uint(0x2AD7B1, 1000000), mkv_text(0x4D80, "Spectral"), mkv_text(0x5741, "Spectral"); mkv_close(a); // ms
    a = rec_mkv_len;
    if( fwrite(rec_mkv, a, 1, fp) != 1 ) return 0;

    rec_mkv_len = 0;
    a = mkv_open(0x1654AE6B);
        int b = mkv_open(0xAE); mkv_uint(0xD7, 1), mkv_uint(0x73C5, 1), mkv_uint(0x83, 1), mkv_text(0x86, "V_UNCOMPRESSED");
            int c = mkv_open(0xE0); mkv_uint(0xB0, w), mkv_uint(0xBA, h), mkv_text(0x2EB524, "RGBA"); mkv_close(c);
        mkv_close(b);
        b = mkv_open(0xAE); mkv_uint(0xD7, 2), mkv_uint(0x73C5, 2), mkv_uint(0x83, 2), mkv_text(0x86, "A_PCM/INT/LIT");
            c = mkv_open(0xE1); mkv_id(0xB5), mkv_num(0x84, 1), mkv_num(hz.u, 4), mkv_uint(0x9F, 2), mkv_uint(0x6264, 16); mkv_close(c);
        mkv_close(b);
    mkv_close(a);
    return fwrite(rec_mkv, rec_mkv_len, 1, fp) == 1;
}

static int mkv_frame(FILE *fp, unsigned ms, const void *video, int video_len, const void *audio, int audio_len) {
    rec_mkv_len = 0;
    mkv_id(0x1F43B675), mkv_size(6 + 2 * (1+8+4) + (uint64_t)video_len + audio_len); // cluster
    mkv_uint(0xE7, ms);
    mkv_id(0xA3), mkv_size(4 + video_len), mkv_num(0x81000080, 4);
    if( fwrite(rec_mkv, rec_mkv_len, 1, fp) != 1 || fwrite(video, video_len, 1, fp) != 1 ) return 0;
    rec_mkv_len = 0;
    mkv_id(0xA3), mkv_size(4 + audio_len), mkv_num(0x82000080, 4);
    return fwrite(rec_mkv, rec_mkv_len, 1, fp) == 1 && fwrite(audio, audio_len, 1, fp) == 1;
}

// sound of current frame, before any volume or mute. and effects (camera, disks, bonus tracks...), which are played on their own
enum { REC_AUDIO = 8192 };
static float rec_audio[REC_AUDIO][2], rec_voice[REC_AUDIO];
static int rec_audio_len, rec_voice_len;
static unsigned rec_frames, rec_fps;

void record_audio(float l, float r) {
    if( record_enabled() && rec_audio_len < REC_AUDIO ) rec_audio[rec_audio_len][0] = l, rec_audio[rec_audio_len][1] = r, ++rec_audio_len;
}
void record_voice(float v) {
    if( record_enabled() && rec_voice_len < REC_AUDIO ) rec_voice[rec_voice_len++] = v;
}
static int record_sound(int16_t (*out)[2]) { // sound for next picture. returns number of samples
    int n = AUDIO_FREQUENCY / rec_fps, have = rec_audio_len, from = 0;
    if( have > n * 3 / 2 ) from = have - n, have = n;        // fast forward: keep last part only
    int stretch = have > n * 3 / 4;                          // a frame of the machine is not exactly 1/50 s
    for( int i = 0; i < n; ++i ) {
        float s[2] = {0};
        if( stretch ) {
            float at = i * (have - 1) / (float)(n - 1); int j = (int)at; if( j > have - 2 ) j = have - 2; at -= j;
            for( int c = 0; c < 2; ++c ) s[c] = rec_audio[from+j][c] * (1 - at) + rec_audio[from+j+1][c] * at;
        }
        else if( i < have ) s[0] = rec_audio[from+i][0], s[1] = rec_audio[from+i][1]; // paused
        for( int c = 0; c < 2; ++c ) {
            float v = s[c] + (i < rec_voice_len ? rec_voice[i] : 0);
            out[i][c] = (int16_t)((v < -1 ? -1 : v > 1 ? 1 : v) * 32767);
        }
    }
    rec_audio_len = 0;
    int used = rec_voice_len < n ? rec_voice_len : n;
    if( rec_voice_len - used > n * 2 ) used = rec_voice_len - n; // do not lag behind
    memmove(rec_voice, rec_voice + used, (rec_voice_len -= used) * sizeof(rec_voice[0]));
    return n;
}

static int rec_zoom = 1; // videos store a colour every 2x2 pixels. so zx pictures are doubled, or they would look blurry

// our encoder runs in its own thread: big pictures (full window) take a whole frame to encode.
// if it cannot keep up, sound goes on and last picture lasts longer
enum { REC_QUEUE = 64, REC_PICTURES = 6 };
static struct rec_item { byte *pixels; int samples; float sound[AUDIO_FREQUENCY / 10][2]; } *rec_queue; // no pixels: same picture again
static int rec_head, rec_tail, rec_end, rec_failed; // all of these, under rec_lock
static byte *rec_free[REC_PICTURES]; static int rec_num_free;
static SDL_Mutex *rec_lock; static SDL_Condition *rec_wake; static SDL_Thread *rec_thread;

static int record_worker(void *arg) {
    for( ;; ) {
        SDL_LockMutex(rec_lock);
        while( rec_head == rec_tail && !rec_end ) SDL_WaitCondition(rec_wake, rec_lock);
        int over = rec_head == rec_tail;
        SDL_UnlockMutex(rec_lock);
        if( over ) return 0;
        struct rec_item *it = &rec_queue[rec_tail % REC_QUEUE]; // nobody writes here until rec_tail moves
        mp4_sound(rec_mp4, it->sound[0], it->samples);
        int ok = 1; if( it->pixels ) ok = mp4_picture(rec_mp4, it->pixels); else mp4_hold(rec_mp4, 1);
        SDL_LockMutex(rec_lock);
        if( it->pixels ) rec_free[rec_num_free++] = it->pixels;
        rec_failed |= !ok, ++rec_tail;
        SDL_UnlockMutex(rec_lock);
    }
}
static int record_push(const byte *pixels, int width, int height, int16_t (*sound)[2], int samples) { // returns 0 if disk is full
    int n = rec_zoom, w = (width*n+1) & ~1, h = (height*n+1) & ~1;
    SDL_LockMutex(rec_lock);
    int full = rec_head - rec_tail >= REC_QUEUE, failed = rec_failed;
    byte *to = !full && rec_num_free ? rec_free[--rec_num_free] : 0;
    SDL_UnlockMutex(rec_lock);
    if( failed || full ) return !failed;
    struct rec_item *it = &rec_queue[rec_head % REC_QUEUE];
    for( int i = 0; i < samples; ++i ) it->sound[i][0] = sound[i][0] / 32768.f, it->sound[i][1] = sound[i][1] / 32768.f;
    it->samples = samples, it->pixels = to;
    if( to ) for( int y = 0; y < h; ++y ) { // yuv420p needs even sizes: last column and last line are repeated
        const unsigned *src = (const unsigned*)pixels + (size_t)(y/n < height ? y/n : height-1) * width; unsigned *dst = (unsigned*)to + (size_t)y * w;
        if( y % n ) { memcpy(dst, dst - w, w*4); continue; }
        for( int x = 0; x < w; ++x ) dst[x] = src[x/n < width ? x/n : width-1];
    }
    SDL_LockMutex(rec_lock);
    ++rec_head; SDL_SignalCondition(rec_wake);
    SDL_UnlockMutex(rec_lock);
    return 1;
}

void record_stop(void) {
    if(rec_ffmpeg) ifdef(win32, _pclose, pclose)(rec_ffmpeg);
    rec_ffmpeg = 0;

    if(rec_thread) {
        SDL_LockMutex(rec_lock); rec_end = 1; SDL_SignalCondition(rec_wake); SDL_UnlockMutex(rec_lock);
        SDL_WaitThread(rec_thread, NULL), rec_thread = 0;
        while( rec_num_free ) free(rec_free[--rec_num_free]);
        free(rec_queue), rec_queue = 0;
    }
    if(rec_mp4) mp4_close(rec_mp4);
    rec_mp4 = 0;
}

bool record_enabled() {
    return rec_ffmpeg || rec_mp4;
}

static int rec_w, rec_h; // size of the video being recorded
static char *rec_path;

static int record_start_mp4() { // our own encoder
    char err[256];
    rec_mp4 = mp4_open(rec_path, (rec_w*rec_zoom+1) & ~1, (rec_h*rec_zoom+1) & ~1, rec_fps, AUDIO_FREQUENCY, err, sizeof(err)); // yuv420p needs even sizes
    if( !rec_mp4 ) printf("%s\n", err);
    rec_audio_len = rec_voice_len = rec_frames = 0;
    if( !rec_mp4 ) return 0;
    if( !rec_lock ) rec_lock = SDL_CreateMutex(), rec_wake = SDL_CreateCondition();
    rec_head = rec_tail = rec_end = rec_failed = 0;
    rec_queue = calloc(REC_QUEUE, sizeof(*rec_queue));
    for( rec_num_free = 0; rec_num_free < REC_PICTURES; ) rec_free[rec_num_free++] = malloc((size_t)((rec_w*rec_zoom+1) & ~1) * ((rec_h*rec_zoom+1) & ~1) * 4);
    rec_thread = SDL_CreateThread(record_worker, "video", NULL);
    if( !rec_thread ) record_stop();
    return !!rec_thread;
}

// returns the encoder used: 0 none, 1 ours, 2 ffmpeg
int record_start(const char *outfile_mp4, int w, int h, int fps) {
    do_once atexit(record_stop);

    record_stop();
    rec_w = w, rec_h = h, rec_fps = fps, rec_zoom = w <= 640 ? 2 : 1;
    free(rec_path), rec_path = STRDUP(outfile_mp4);
    #if !defined _WIN32
    signal(SIGPIPE, SIG_IGN); // encoder may quit at any time
    #endif

    // first choice: external ffmpeg encoder
    if( !rec_ffmpeg ) {

        if (record_has_ffmpeg()) {
            char *cmd = va("ffmpeg%s "
                        "-hide_banner -loglevel error " // less verbose
                        "-f matroska -i - " // read frames and sound from stdin. see mkv_header()
                        "-r %d "
                        //"-draw_mouse 1 "
                        "-threads 0 "
                        //"-vsync vfr "
                        "-preset %s "        // collection of options that will provide a certain encoding speed [fast,ultrafast]
                        // "-tune zerolatency " // change settings based upon the specifics of your input
                        "-crf 18 "           // range of the CRF scale [0(lossless)..23(default)..51(worst quality)]
                        "-pix_fmt yuv420p "  // compatible with Windows Media Player and Quicktime
                        "-vf \"scale=iw*%d:ih*%d:flags=neighbor,pad=ceil(iw/2)*2:ceil(ih/2)*2\" " // yuv420p needs even sizes, and zx frames have 303 lines
                        "-c:a aac -b:a 192k "
                        "-y \"%s\"", ifdef(win32, ".exe", ""),
                        fps, rec_zoom > 1 ? "superfast" : "ultrafast", rec_zoom, rec_zoom, outfile_mp4);    // overwrite output file

            // -rtbufsize 100M (https://trac.ffmpeg.org/wiki/DirectShow#BufferingLatency) Prevent some frames in the buffer from being dropped.
            // -probesize 10M (https://www.ffmpeg.org/ffmpeg-formats.html#Format-Options) Set probing size in bytes, i.e. the size of the data to analyze to get stream information. A higher value will enable detecting more information in case it is dispersed into the stream, but will increase latency. Must be an integer not lesser than 32. It is 5000000 by default.
            // -c:v libx264 (https://www.ffmpeg.org/ffmpeg.html#Main-options) Select an encoder (when used before an output file) or a decoder (when used before an input file) for one or more streams. codec is the name of a decoder/encoder or a special value copy (output only) to indicate that the stream is not to be re-encoded.

            // open pipe to ffmpeg's stdin in binary write mode
            rec_ffmpeg = ifdef(win32, popen8(cmd, "wb"), popen(cmd, "w"));
            rec_audio_len = rec_voice_len = rec_frames = 0;
            if( rec_ffmpeg && !mkv_header(rec_ffmpeg, w, h) ) record_stop();
        }
    }

    return rec_ffmpeg ? 2 : record_start_mp4();
}

void record_frame(void *pixels, int width, int height) {
    if( record_enabled() ) {
        static int16_t sound[AUDIO_FREQUENCY / 10][2];
        if( width != rec_w || height != rec_h ) { record_stop(); return; } // window was resized
        int samples = record_sound(sound);
        if( rec_ffmpeg ) {
            unsigned ms = (unsigned)(rec_frames++ * 1000ull / rec_fps);
            if( mkv_frame(rec_ffmpeg, ms, pixels, 4 * width * height, sound, samples * 4) ) return;
            // ffmpeg is gone. it cannot encode if that was at the beginning: use ours then. otherwise, keep what is done
            int early = rec_frames < rec_fps * 2; record_stop();
            if( !early || !record_start_mp4() ) return;
        }
        if( rec_mp4 ) {
            if( !record_push(pixels, width, height, sound, samples) ) record_stop(); // disk is full
        }
    }
}

