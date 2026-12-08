// Speech playback: plays a short sequence of MP3 clips from /fs/audio, one at a time.
// Only plays when asked (the child's tap or the parent's "test speak"); never on its own.
#pragma once
#include <stdbool.h>

#define AUDIO_MAX_SEQ 3

void audio_init(int volume_percent);
void audio_set_volume(int volume_percent);

// paths relative to /fs/audio, e.g. "time/h07_m42.mp3". Returns false if already speaking.
bool audio_play(const char *const *paths, int n);
bool audio_busy(void);

// Smoothed output level 0..1 (RMS of the decoded PCM), for the talking mouth.
float audio_level(void);
