/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef OGUZDOWS_MAC_MEDIA_H
#define OGUZDOWS_MAC_MEDIA_H
#include <gio/gio.h>
typedef struct OgMedia OgMedia;
typedef struct {
    const gchar *title, *artist, *player;
    gboolean available, playing, can_control, can_previous, can_next, can_toggle;
} OgMediaState;
typedef void (*OgMediaChanged)(gpointer data);
OgMedia *og_media_new(OgMediaChanged changed, gpointer data);
const OgMediaState *og_media_state(OgMedia *media);
void og_media_command(OgMedia *media, const gchar *method);
void og_media_free(OgMedia *media);
#endif
