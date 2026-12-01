/* SPDX-License-Identifier: GPL-3.0-or-later
 * TEST ONLY: exercise production MPRIS/audio modules on a disposable D-Bus
 * and private Pulse null sink. This is NOT an installed resource-gate bypass.
 */
#include "mac-media.h"
#include "mac-audio.h"
#include <json-glib/json-glib.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <locale.h>
static OgMedia *media;
static OgAudio *audio;
static GMainLoop *loop;
static gboolean waveform;
static void output(JsonBuilder *builder) {
    json_builder_end_object(builder); JsonNode *root = json_builder_get_root(builder);
    JsonGenerator *generator = json_generator_new(); json_generator_set_root(generator, root);
    gchar *text = json_generator_to_data(generator, NULL); g_print("%s\n", text);
    g_free(text); g_object_unref(generator); json_node_free(root); g_object_unref(builder);
}
static void bool_field(JsonBuilder *builder, const gchar *key, gboolean value) {
    json_builder_set_member_name(builder, key); json_builder_add_boolean_value(builder, value);
}
static void changed(gpointer unused) {
    (void)unused; const OgMediaState *state = og_media_state(media);
    JsonBuilder *builder = json_builder_new(); json_builder_begin_object(builder);
    json_builder_set_member_name(builder, "event"); json_builder_add_string_value(builder, "media");
    json_builder_set_member_name(builder, "title"); json_builder_add_string_value(builder, state->title);
    json_builder_set_member_name(builder, "artist"); json_builder_add_string_value(builder, state->artist);
    bool_field(builder, "available", state->available); bool_field(builder, "playing", state->playing);
    bool_field(builder, "can_toggle", state->can_toggle); bool_field(builder, "can_next", state->can_next);
    output(builder);
    og_audio_set_active(audio, waveform && state->playing);
}
static void audio_changed(gpointer unused) {
    (void)unused; const float *levels = og_audio_levels(audio); float peak = 0;
    for (guint i = 0; i < OG_WAVE_BARS; i++) peak = MAX(peak, levels[i]);
    JsonBuilder *builder = json_builder_new(); json_builder_begin_object(builder);
    json_builder_set_member_name(builder, "event"); json_builder_add_string_value(builder, "audio");
    bool_field(builder, "ready", og_audio_available(audio));
    json_builder_set_member_name(builder, "peak"); json_builder_add_double_value(builder, peak); output(builder);
}
static gboolean input(GIOChannel *channel, GIOCondition condition, gpointer unused) {
    (void)unused;
    if (condition & (G_IO_HUP | G_IO_ERR)) { g_main_loop_quit(loop); return G_SOURCE_REMOVE; }
    gchar *line = NULL;
    if (g_io_channel_read_line(channel, &line, NULL, NULL, NULL) == G_IO_STATUS_NORMAL) {
        g_strstrip(line);
        if (!strcmp(line, "quit")) g_main_loop_quit(loop);
        else if (!strcmp(line, "audio-on") || !strcmp(line, "audio-off")) {
            waveform = !strcmp(line, "audio-on"); og_audio_set_active(audio, waveform && og_media_state(media)->playing);
        } else if (!strcmp(line, "PlayPause") || !strcmp(line, "Next") || !strcmp(line, "Previous")) og_media_command(media, line);
        g_free(line);
    }
    return G_SOURCE_CONTINUE;
}
static gboolean timeout(gpointer unused) { (void)unused; g_main_loop_quit(loop); return G_SOURCE_REMOVE; }
int main(int argc, char **argv) {
    setlocale(LC_ALL, "");
    setvbuf(stdout, NULL, _IOLBF, 0);
    float silence[] = {0, 0, 0, 0}, measured[] = {.1f, -.1f, .1f, -.1f}, invalid[] = {NAN, INFINITY, -INFINITY};
    g_assert_cmpfloat(og_audio_rms(silence, 4), ==, 0);
    g_assert_cmpfloat(fabs(og_audio_rms(measured, 4) - .3), <, .0001);
    g_assert_cmpfloat(og_audio_rms(invalid, 3), ==, 0); g_assert_cmpfloat(og_audio_rms(NULL, 40), ==, 0);
    if (argc == 2 && !strcmp(argv[1], "--self-test")) { g_print("Native measured RMS self-test OK\n"); return 0; }
    if (argc != 1) return 2;
    audio = og_audio_new(audio_changed, NULL); media = og_media_new(changed, NULL); loop = g_main_loop_new(NULL, FALSE);
    GIOChannel *channel = g_io_channel_unix_new(0); guint source = g_io_add_watch(channel, G_IO_IN | G_IO_HUP | G_IO_ERR, input, NULL);
    guint deadline = g_timeout_add_seconds(90, timeout, NULL);
    g_main_loop_run(loop);
    g_source_remove(source); g_source_remove(deadline); g_io_channel_unref(channel);
    og_media_free(media); og_audio_free(audio); g_main_loop_unref(loop); return 0;
}
