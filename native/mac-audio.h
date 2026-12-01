/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef OGUZDOWS_MAC_AUDIO_H
#define OGUZDOWS_MAC_AUDIO_H
#include <glib.h>
#define OG_WAVE_BARS 12
typedef struct OgAudio OgAudio;
typedef void (*OgAudioChanged)(gpointer data);
OgAudio *og_audio_new(OgAudioChanged changed, gpointer data);
void og_audio_set_active(OgAudio *audio, gboolean active);
const float *og_audio_levels(OgAudio *audio);
gboolean og_audio_available(OgAudio *audio);
void og_audio_free(OgAudio *audio);
/* Deterministic measured-envelope transform; no oscillator / random source. */
float og_audio_rms(const float *samples, gsize count);
#endif
