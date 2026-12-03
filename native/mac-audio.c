/* SPDX-License-Identifier: GPL-3.0-or-later
 * Output-monitor envelope via PulseAudio (also PipeWire's Pulse protocol).
 * NEVER connects to a default source/microphone. Samples exist only in RAM,
 * only with explicit opt-in + actual playback + the caller's resource/motion
 * gate. No polling, network, recording file or audio-server autostart.
 */
#include "mac-audio.h"
#include <pulse/pulseaudio.h>
#include <pulse/glib-mainloop.h>
#include <math.h>
#include <string.h>
struct OgAudio {
    pa_glib_mainloop *loop;
    pa_context *context;
    pa_stream *stream;
    pa_operation *server_request, *sink_request;
    gboolean active, ready;
    gint64 drawn;
    float levels[OG_WAVE_BARS];
    OgAudioChanged changed;
    gpointer data;
};
float og_audio_rms(const float *samples, gsize count) {
    if (!samples || !count) return 0;
    double sum = 0;
    for (gsize i = 0; i < count; i++) {
        double value = isfinite(samples[i]) ? CLAMP(samples[i], -1.0f, 1.0f) : 0;
        sum += value * value;
    }
    /* Sqrt envelope with a bounded visual gain. Silence is exactly zero. */
    return (float)CLAMP(sqrt(sum / count) * 3.0, 0.0, 1.0);
}
static void emit(OgAudio *audio) { if (audio->changed) audio->changed(audio->data); }
static void stream_clear(OgAudio *audio) {
    if (audio->stream) {
        pa_stream_set_read_callback(audio->stream, NULL, NULL); pa_stream_set_state_callback(audio->stream, NULL, NULL);
        pa_stream_disconnect(audio->stream); pa_stream_unref(audio->stream); audio->stream = NULL;
    }
    audio->ready = FALSE; memset(audio->levels, 0, sizeof(audio->levels));
}
static void read_samples(pa_stream *stream, size_t bytes, void *data) {
    (void)bytes; OgAudio *audio = data;
    if (stream != audio->stream || !audio->active) return;
    const void *buffer = NULL; size_t length = 0;
    if (pa_stream_peek(stream, &buffer, &length) < 0) return;
    if (!length) return;
    size_t count = length / sizeof(float);
    /* Bounded work even if a broken server disregards the fragment size. */
    count = MIN(count, (size_t)4096);
    memmove(audio->levels, audio->levels + 1, sizeof(float) * (OG_WAVE_BARS - 1));
    audio->levels[OG_WAVE_BARS - 1] = og_audio_rms(buffer, count);
    pa_stream_drop(stream);
    gint64 now = g_get_monotonic_time();
    if (now - audio->drawn >= 50000) { audio->drawn = now; emit(audio); } /* <=20 Hz, only real samples */
}
static void stream_state(pa_stream *stream, void *data) {
    OgAudio *audio = data;
    if (stream != audio->stream) return;
    audio->ready = pa_stream_get_state(stream) == PA_STREAM_READY;
    if (!audio->ready) memset(audio->levels, 0, sizeof(audio->levels));
    emit(audio);
}
/* Outstanding operations are owned and cancelled BEFORE context teardown.
 * Same-mainloop cancellation also fences stale default-output replies. */
static void cancel_request(pa_operation **request) {
    if (*request) { pa_operation_cancel(*request); pa_operation_unref(*request); *request = NULL; }
}
static void sink_info(pa_context *context, const pa_sink_info *info, int end, void *data) {
    OgAudio *audio = data;
    if (end) {
        if (audio->sink_request) { pa_operation_unref(audio->sink_request); audio->sink_request = NULL; }
        return;
    }
    if (!audio->active || context != audio->context || !info
            || info->monitor_source == PA_INVALID_INDEX || !info->monitor_source_name || !*info->monitor_source_name) return;
    stream_clear(audio);
    pa_sample_spec spec = {.format = PA_SAMPLE_FLOAT32NE, .rate = 16000, .channels = 1};
    audio->stream = pa_stream_new(context, "OğuzDows · izinli ses çıkışı dalgası", &spec, NULL);
    if (!audio->stream) { emit(audio); return; }
    pa_stream_set_read_callback(audio->stream, read_samples, audio);
    pa_stream_set_state_callback(audio->stream, stream_state, audio);
    pa_buffer_attr attr = {.maxlength = 6400, .tlength = (uint32_t)-1, .prebuf = (uint32_t)-1,
        .minreq = (uint32_t)-1, .fragsize = 3200};
    if (pa_stream_connect_record(audio->stream, info->monitor_source_name, &attr,
            PA_STREAM_ADJUST_LATENCY | PA_STREAM_DONT_MOVE) < 0) { stream_clear(audio); emit(audio); }
}
static void server_info(pa_context *context, const pa_server_info *info, void *data) {
    OgAudio *audio = data;
    if (audio->server_request) { pa_operation_unref(audio->server_request); audio->server_request = NULL; }
    if (!audio->active || context != audio->context || !info || !info->default_sink_name) return;
    cancel_request(&audio->sink_request);
    audio->sink_request = pa_context_get_sink_info_by_name(context, info->default_sink_name, sink_info, audio);
}
static void inspect_server(OgAudio *audio) {
    cancel_request(&audio->server_request); cancel_request(&audio->sink_request);
    stream_clear(audio); emit(audio);
    audio->server_request = pa_context_get_server_info(audio->context, server_info, audio);
}
static void subscription(pa_context *context, pa_subscription_event_type_t type, uint32_t index, void *data) {
    (void)index; OgAudio *audio = data;
    if (context == audio->context && (type & PA_SUBSCRIPTION_EVENT_FACILITY_MASK) == PA_SUBSCRIPTION_EVENT_SERVER) inspect_server(audio);
}
static void context_state(pa_context *context, void *data) {
    OgAudio *audio = data;
    if (context != audio->context || !audio->active) return;
    pa_context_state_t state = pa_context_get_state(context);
    if (state == PA_CONTEXT_READY) {
        pa_context_set_subscribe_callback(context, subscription, audio);
        pa_operation *operation = pa_context_subscribe(context, PA_SUBSCRIPTION_MASK_SERVER, NULL, NULL);
        if (operation) pa_operation_unref(operation);
        inspect_server(audio);
    } else if (state == PA_CONTEXT_FAILED || state == PA_CONTEXT_TERMINATED) {
        stream_clear(audio); emit(audio); /* No reconnect loop; the next playback/setting change may retry. */
    }
}
OgAudio *og_audio_new(OgAudioChanged changed, gpointer data) {
    OgAudio *audio = g_new0(OgAudio, 1); audio->changed = changed; audio->data = data; return audio;
}
void og_audio_set_active(OgAudio *audio, gboolean active) {
    if (audio->active == active) return;
    audio->active = active;
    cancel_request(&audio->server_request); cancel_request(&audio->sink_request); stream_clear(audio);
    if (audio->context) {
        pa_context_set_state_callback(audio->context, NULL, NULL); pa_context_set_subscribe_callback(audio->context, NULL, NULL);
        pa_context_disconnect(audio->context); pa_context_unref(audio->context); audio->context = NULL;
    }
    if (audio->loop) { pa_glib_mainloop_free(audio->loop); audio->loop = NULL; }
    if (active) {
        audio->loop = pa_glib_mainloop_new(g_main_context_default());
        if (audio->loop) audio->context = pa_context_new(pa_glib_mainloop_get_api(audio->loop), "OğuzDows · müzik adası");
        if (audio->context) {
            pa_context_set_state_callback(audio->context, context_state, audio);
            const gchar *configured = g_getenv("PULSE_SERVER");
            gchar *server = configured ? g_strdup(configured) : g_strdup_printf("unix:%s/pulse/native", g_get_user_runtime_dir());
            gboolean local = g_str_has_prefix(server, "unix:/") && strlen(server) <= 4096;
            for (const gchar *p = server; local && *p; p++) if (g_ascii_isspace(*p) || *p == ';') local = FALSE;
            /* Output monitoring never opens a TCP audio server, even if a
             * user's generic Pulse client configuration selects one. */
            if (!local || pa_context_connect(audio->context, server, PA_CONTEXT_NOAUTOSPAWN, NULL) < 0) audio->ready = FALSE;
            g_free(server);
        }
    }
    emit(audio);
}
const float *og_audio_levels(OgAudio *audio) { return audio->levels; }
gboolean og_audio_available(OgAudio *audio) { return audio->ready; }
void og_audio_free(OgAudio *audio) {
    if (!audio) return;
    audio->changed = NULL; audio->data = NULL; og_audio_set_active(audio, FALSE); g_free(audio);
}
