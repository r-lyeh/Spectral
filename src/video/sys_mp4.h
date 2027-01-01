// sys_mp4.h: a video written as it's played: an .mp4 (H.264 pictures, AAC sound), what every player and site reads.
//
//   mp4 *v = mp4_open("run.mp4", 1280, 720, 60, 48000, err, sizeof err);
//   mp4_picture(v, rgba);                // w x h, RGBA, the top row first: one a frame
//   mp4_sound(v, stereo, n);             // n pairs of floats (-1..1), at the rate given: what's heard meanwhile
//   bool ok = mp4_close(v);              // the file finished (false: it couldn't be written)
//
// The pictures: video/3rd_minih264e.h (public domain), constant work a frame, no thread of its own. The sound: an
// encoder of our own (AAC-LC, long windows, one step for the whole spectrum, about 190 kbps): enough for a game's.
#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef struct mp4 mp4;
mp4 *mp4_open(const char *path, int w, int h, int fps, int rate, char *err, int errcap);   // (w, h: made even; rate: 48000 or 44100)
bool   mp4_picture(mp4 *, const uint8_t *rgba);
void   mp4_hold(mp4 *, int n);        // the last picture, n frames longer (nothing to encode)
void   mp4_sound(mp4 *, const float *stereo, int n);
bool   mp4_close(mp4 *);
double mp4_seconds(const mp4 *);      // how long it is so far
int64_t mp4_bytes(const mp4 *);
