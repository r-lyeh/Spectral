#include "backend/sys_audio2.h"


// Audio system for a single-threaded ZX Spectrum emulator
// Implements a circular buffer with dynamic overrun prevention, framerate adaptation, and sample averaging

#define AUDIO_BUFFERLEN      8192 // 16384:~371.52ms at 44.1kHz, 4096:~93ms at 44.1kHz

#if AUDIO_CHANNELS==2
typedef struct { float l,r; } float2;
#else
typedef union { float l,r; } float2;
#endif

// Circular buffer for audio channels
float audio_buffer1[AUDIO_BUFFERLEN*2] = {0}; // beeper
float audio_buffer2[AUDIO_BUFFERLEN*2] = {0}; // AY1, ch0
float audio_buffer3[AUDIO_BUFFERLEN*2] = {0}; // AY1, ch1
float audio_buffer4[AUDIO_BUFFERLEN*2] = {0}; // AY1, ch2
float audio_buffer5[AUDIO_BUFFERLEN*2] = {0}; // AY2, ch0
float audio_buffer6[AUDIO_BUFFERLEN*2] = {0}; // AY2, ch1
float audio_buffer7[AUDIO_BUFFERLEN*2] = {0}; // AY2, ch2
float2 audio_mixed[AUDIO_BUFFERLEN*2] = {0};   // Mixed output

int audio_write = 0;         // Write position
int audio_read = 0;          // Read position

static SDL_AudioStream *audio_stream;
static float audio_ratio = 1;  // speed of playback

void record_audio(float l, float r); // see: video/sys_ffmpeg.h
void record_voice(float v);

// Number of samples that audio device would like to receive now. we try to stay ~46ms ahead of it
static int audio_expect() {
    enum { AUDIO_LATENCY = AUDIO_BUFFERLEN/4, AUDIO_PACKET = 64 };
    if( !audio_stream ) return 0;
    int queued = SDL_GetAudioStreamQueued(audio_stream) / (sizeof(float) * AUDIO_CHANNELS);
    int expected = AUDIO_LATENCY * audio_ratio - queued;
    if( expected > AUDIO_LATENCY ) expected = AUDIO_LATENCY; // rest of them in next call
    return expected >= AUDIO_PACKET ? expected : 0;
}

// Helper function to push audio to device
static void push_audio(int count) {
    float mix(float);  // External mixing function
    extern int ZX_MUTE; static int muted; if( muted != ZX_MUTE ) SDL_SetAudioStreamGain(audio_stream, (muted = ZX_MUTE) ? 0 : 1);

    if( (audio_read + count) <= AUDIO_BUFFERLEN ) {
        // 1-pass
        float *s = (float*)&audio_mixed[ audio_read ];
        for (int i = 0; i < count * AUDIO_CHANNELS; i += AUDIO_CHANNELS) {
            float m = mix(0.5f);
            record_voice(m);
#if AUDIO_CHANNELS == 2
            s[i+0] += m;
            s[i+1] += m;
#else
            s[ i ] += m;
#endif

#if 0
            // Normalize to prevent clipping
            if (s[i] > 1.0f) s[i] = 1.0f;
            else
            if (s[i] < -1.0f) s[i] = -1.0f;
#endif
        }
        if( count ) {
            SDL_PutAudioStreamData(audio_stream, s, count * AUDIO_CHANNELS * sizeof(float));
            audio_read += count;
        }
    } else {
        // 2-passes
        int avail = AUDIO_BUFFERLEN - audio_read;
        push_audio( avail );
        audio_read = 0;
        push_audio( count - avail );
    }
}

void audio_queue(float sample, float samples[7], int ays) {
    // Current and cumulative errors count
    static int underruns = 0, total_underruns = 0;
    static int overruns = 0, total_overruns = 0;

    // Calculate num available samples
    int avail_samples = (audio_write - audio_read + AUDIO_BUFFERLEN) % AUDIO_BUFFERLEN;

    // Check if audio device needs samples
    int expected = audio_expect();
    if (expected > 0) {
        // Push available samples
        if( expected < avail_samples ) {
            push_audio( expected );
        } else {
            underruns++; // AUDIO_LOG_LIGHT("audio underrun: insufficient samples");
            total_underruns++;
        }
    }

    // Queue sample
    int next_pos = (audio_write + 1) % AUDIO_BUFFERLEN;
    if (next_pos != audio_read) {
        audio_mixed[audio_write].l =
        audio_mixed[audio_write].r = sample;
#if AUDIO_CHANNELS == 2
        extern int ZX_STEREO;
        if( ZX_STEREO )
        {
            float BUZZ = samples[0];
            float AY_A =(samples[1] + samples[4]) / ays;
            float AY_B =(samples[2] + samples[5]) / ays;
            float AY_C =(samples[3] + samples[6]) / ays;
            float AY_L = ZX_STEREO > 1 ? AY_A + AY_C * 0.50 : AY_A + AY_B * 0.50; AY_L /= 1.5;
            float AY_R = ZX_STEREO > 1 ? AY_B + AY_C * 0.50 : AY_C + AY_B * 0.50; AY_R /= 1.5;
            float master = 0.98f * !!sample; // * !!ZX_AY;

            // Store the samples in the circular buffer
            audio_mixed[audio_write].l = (BUZZ/*sample*/ * 0.50 + AY_L * 0.50) * master; // (BUZZ * 0.75 + AY_L * 0.25) * master;
            audio_mixed[audio_write].r = (BUZZ/*sample*/ * 0.50 + AY_R * 0.50) * master; // (BUZZ * 0.75 + AY_R * 0.25) * master;
        }
#endif

        record_audio(audio_mixed[audio_write].l, audio_mixed[audio_write].r);

        audio_buffer1[audio_write] = samples[0];
        audio_buffer2[audio_write] = samples[1];
        audio_buffer3[audio_write] = samples[2];
        audio_buffer4[audio_write] = samples[3];
        audio_buffer5[audio_write] = samples[4];
        audio_buffer6[audio_write] = samples[5];
        audio_buffer7[audio_write] = samples[6];
        // Advance write pointer
        audio_write = next_pos;
    } else {
        // drop sample. cannot queue
        overruns++; // AUDIO_LOG_LIGHT("audio overrun: buffer full, cannot queue");
        total_overruns++;
    }

    // Periodic logging with deduplication flush
    static uint64_t last_log_time = 0;
    for(uint64_t now = time_ns(); now - last_log_time > 1000000000; last_log_time = now) { // Log once per second

        extern float ZX_FPS;
        extern uint64_t ticks;
        lprintf("%c%5.1f need:%4d have:%4d from:(%5d-%5d)/%d overruns:%d/%d underruns:%d/%d [ns:%llu] [z80-ticks:%llu]\n",
               underruns || overruns ? 'N': 'Y', ZX_FPS,
               expected, avail_samples,audio_write,audio_read,AUDIO_BUFFERLEN,
               overruns,total_overruns,
               underruns,total_underruns,
               time_ns(), ticks);

        underruns = overruns = 0; // Reset counters after logging
    }
}

float audio_pace(void) { // 0.995..1.005: how fast machine should run, so buffer stays half full. clocks of both machine and audio device never match
    if( !audio_stream ) return 1;
    int avail_samples = (audio_write - audio_read + AUDIO_BUFFERLEN) % AUDIO_BUFFERLEN;
    return 1 + (AUDIO_BUFFERLEN / 2 - avail_samples) * 0.01f / AUDIO_BUFFERLEN;
}

void audio_speed(float speed) { // 1: normal. machine makes more or less samples per second at other speeds, so play them faster or slower. like a tape
    if( audio_stream && speed != audio_ratio ) SDL_SetAudioStreamFrequencyRatio(audio_stream, audio_ratio = speed);
}

void audio_idle(void) { // to be called while machine is paused: nobody queues samples then, but effects still have to be heard
    float mix(float); int play_any(void);
    int count = audio_expect();
    if( count <= 0 || !play_any() ) return;

    static float2 s[AUDIO_BUFFERLEN];
    for( int i = 0; i < count; ++i ) {
        float m = mix(0.5f);
        record_voice(m);
        s[i].l = s[i].r = m;
    }
    SDL_PutAudioStreamData(audio_stream, s, count * AUDIO_CHANNELS * sizeof(float));
}

void audio_reset(void) {
    memset(audio_buffer1, 0, sizeof(audio_buffer1));
    memset(audio_buffer2, 0, sizeof(audio_buffer2));
    memset(audio_buffer3, 0, sizeof(audio_buffer3));
    memset(audio_buffer4, 0, sizeof(audio_buffer4));
    memset(audio_buffer5, 0, sizeof(audio_buffer5));
    memset(audio_buffer6, 0, sizeof(audio_buffer6));
    memset(audio_buffer7, 0, sizeof(audio_buffer7));
    memset(audio_mixed, 0, sizeof(audio_mixed));

    // Start with 75% buffer fill
    audio_write = AUDIO_BUFFERLEN / 2; // (3 * AUDIO_BUFFERLEN) / 4;
    audio_read = 0;

    // Push initial silence to avoid immediate underruns
    if( audio_stream ) {
        static const float2 silence[1024] = {0};
        SDL_ClearAudioStream(audio_stream);
        SDL_PutAudioStreamData(audio_stream, silence, sizeof(silence));
    }
}

void audio_quit(void) {
    if( audio_stream ) SDL_DestroyAudioStream(audio_stream), audio_stream = NULL;
}

void audio_init(void) {
    // SDL converts from this format to whatever the device needs
    SDL_AudioSpec spec = { SDL_AUDIO_F32, AUDIO_CHANNELS, AUDIO_FREQUENCY };
    if( SDL_InitSubSystem(SDL_INIT_AUDIO) )
    audio_stream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, NULL, NULL);

    if( audio_stream ) SDL_ResumeAudioStreamDevice(audio_stream), atexit(audio_quit);
    else fprintf(stderr, "Cannot initialize audio: %s\n", SDL_GetError()); // keep going, muted

    audio_reset();
}
