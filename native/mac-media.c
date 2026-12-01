/* SPDX-License-Identifier: GPL-3.0-or-later
 * Original event-driven MPRIS consumer. No player autostart, shell, artwork
 * download, playback polling or invented metadata. Async requests own refs;
 * cancelled/old player replies cannot resurrect a destroyed desktop surface.
 */
#include "mac-media.h"
#include <string.h>
#define PLAYER_PREFIX "org.mpris.MediaPlayer2."
#define PLAYER_IFACE "org.mpris.MediaPlayer2.Player"
#define PLAYER_PATH "/org/mpris/MediaPlayer2"
#define MAX_PLAYERS 16
struct OgMedia {
    guint refs, subscription;
    gboolean closing;
    GCancellable *cancel;
    GDBusConnection *bus;
    GHashTable *players, *pending;
    gchar *selected, *title, *artist, *player;
    OgMediaState state;
    OgMediaChanged changed;
    gpointer data;
};
typedef struct { OgMedia *media; gchar *name; } Request;
static void refresh(OgMedia *media);
static OgMedia *media_ref(OgMedia *media) { media->refs++; return media; }
static void media_unref(OgMedia *media) {
    if (--media->refs) return;
    g_clear_object(&media->cancel); g_clear_object(&media->bus);
    g_hash_table_unref(media->players); g_hash_table_unref(media->pending);
    g_free(media->selected); g_free(media->title); g_free(media->artist); g_free(media->player); g_free(media);
}
static gchar *bounded(const gchar *text, gint maximum) {
    if (!text || !g_utf8_validate(text, -1, NULL)) return g_strdup("");
    gchar *result = g_utf8_substring(text, 0, MIN(maximum, g_utf8_strlen(text, -1)));
    for (gchar *p = result; *p; p++) if ((guchar)*p < 32 || *p == 127) *p = ' ';
    return result;
}
static gboolean boolean(GDBusProxy *proxy, const gchar *name) {
    GVariant *value = g_dbus_proxy_get_cached_property(proxy, name);
    gboolean result = value && g_variant_is_of_type(value, G_VARIANT_TYPE_BOOLEAN) && g_variant_get_boolean(value);
    if (value) g_variant_unref(value);
    return result;
}
static gboolean playing(GDBusProxy *proxy) {
    GVariant *value = g_dbus_proxy_get_cached_property(proxy, "PlaybackStatus");
    gboolean result = value && g_variant_is_of_type(value, G_VARIANT_TYPE_STRING) && !strcmp(g_variant_get_string(value, NULL), "Playing");
    if (value) g_variant_unref(value);
    return result;
}
static gboolean alive(GDBusProxy *proxy) {
    gchar *owner = g_dbus_proxy_get_name_owner(proxy);
    gboolean result = owner != NULL; g_free(owner); return result;
}
static void refresh(OgMedia *media) {
    if (media->closing) return;
    GDBusProxy *chosen = media->selected ? g_hash_table_lookup(media->players, media->selected) : NULL;
    const gchar *name = media->selected;
    /* Stable current playing player; otherwise deterministic name order.
     * A paused app must not displace the one that actually started playing. */
    if (!chosen || !alive(chosen) || !playing(chosen)) {
        GList *names = g_list_sort(g_hash_table_get_keys(media->players), (GCompareFunc)g_strcmp0);
        GDBusProxy *fallback = chosen && alive(chosen) ? chosen : NULL;
        const gchar *fallback_name = fallback ? name : NULL;
        chosen = NULL;
        for (GList *row = names; row; row = row->next) {
            GDBusProxy *proxy = g_hash_table_lookup(media->players, row->data);
            if (!alive(proxy)) continue;
            if (!fallback) { fallback = proxy; fallback_name = row->data; }
            if (playing(proxy)) { chosen = proxy; name = row->data; break; }
        }
        if (!chosen) { chosen = fallback; name = fallback_name; }
        gchar *copy = g_strdup(name); g_free(media->selected); media->selected = copy;
        g_list_free(names);
    }
    g_clear_pointer(&media->title, g_free); g_clear_pointer(&media->artist, g_free); g_clear_pointer(&media->player, g_free);
    media->title = g_strdup(""); media->artist = g_strdup("");
    media->player = bounded(media->selected ? media->selected + strlen(PLAYER_PREFIX) : "", 64);
    media->state = (OgMediaState){.available = chosen != NULL};
    if (chosen) {
        GVariant *metadata = g_dbus_proxy_get_cached_property(chosen, "Metadata");
        if (metadata && g_variant_is_of_type(metadata, G_VARIANT_TYPE_VARDICT)) {
            const gchar *title = NULL;
            if (g_variant_lookup(metadata, "xesam:title", "&s", &title)) {
                g_free(media->title); media->title = bounded(title, 256);
            }
            GVariant *artists = g_variant_lookup_value(metadata, "xesam:artist", G_VARIANT_TYPE_STRING_ARRAY);
            if (artists) {
                GString *joined = g_string_new(NULL);
                for (gsize i = 0; i < MIN((gsize)4, g_variant_n_children(artists)); i++) {
                    const gchar *artist = NULL; g_variant_get_child(artists, i, "&s", &artist);
                    gchar *part = bounded(artist, 64);
                    if (joined->len && *part) g_string_append(joined, ", ");
                    g_string_append(joined, part); g_free(part);
                }
                g_free(media->artist); media->artist = g_string_free(joined, FALSE); g_variant_unref(artists);
            }
        }
        if (metadata) g_variant_unref(metadata);
        media->state.playing = playing(chosen);
        media->state.can_control = boolean(chosen, "CanControl");
        media->state.can_previous = media->state.can_control && boolean(chosen, "CanGoPrevious");
        media->state.can_next = media->state.can_control && boolean(chosen, "CanGoNext");
        media->state.can_toggle = media->state.can_control && boolean(chosen, media->state.playing ? "CanPause" : "CanPlay");
    }
    media->state.title = media->title; media->state.artist = media->artist; media->state.player = media->player;
    if (media->changed) media->changed(media->data);
}
static void properties_changed(GDBusProxy *proxy, GVariant *values, const gchar *const *invalidated, gpointer data) {
    (void)proxy; (void)values; (void)invalidated; refresh(data);
}
static void owner_changed(GObject *proxy, GParamSpec *spec, gpointer data) { (void)proxy; (void)spec; refresh(data); }
static void proxy_ready(GObject *source, GAsyncResult *result, gpointer data) {
    (void)source; Request *request = data; OgMedia *media = request->media;
    GDBusProxy *proxy = g_dbus_proxy_new_finish(result, NULL);
    gboolean current = g_hash_table_lookup(media->pending, request->name) == request;
    if (current) g_hash_table_remove(media->pending, request->name);
    if (!media->closing && current && proxy) {
        g_dbus_proxy_set_default_timeout(proxy, 1800);
        g_signal_connect(proxy, "g-properties-changed", G_CALLBACK(properties_changed), media);
        g_signal_connect(proxy, "notify::g-name-owner", G_CALLBACK(owner_changed), media);
        g_hash_table_replace(media->players, g_strdup(request->name), proxy); proxy = NULL;
        refresh(media);
    }
    g_clear_object(&proxy); g_free(request->name); g_free(request); media_unref(media);
}
static void add_player(OgMedia *media, const gchar *name) {
    if (media->closing || !g_str_has_prefix(name, PLAYER_PREFIX) || strlen(name) > 255 || !g_dbus_is_name(name)
            || g_hash_table_contains(media->players, name) || g_hash_table_contains(media->pending, name)
            || g_hash_table_size(media->players) + g_hash_table_size(media->pending) >= MAX_PLAYERS) return;
    Request *request = g_new0(Request, 1); request->media = media_ref(media); request->name = g_strdup(name);
    g_hash_table_insert(media->pending, g_strdup(name), request);
    g_dbus_proxy_new(media->bus, G_DBUS_PROXY_FLAGS_DO_NOT_AUTO_START | G_DBUS_PROXY_FLAGS_GET_INVALIDATED_PROPERTIES,
        NULL, name, PLAYER_PATH, PLAYER_IFACE, media->cancel, proxy_ready, request);
}
static void names_changed(GDBusConnection *bus, const gchar *sender, const gchar *path, const gchar *iface,
        const gchar *signal, GVariant *parameters, gpointer data) {
    (void)bus; (void)sender; (void)path; (void)iface; (void)signal; OgMedia *media = data;
    const gchar *name, *before, *after; g_variant_get(parameters, "(&s&s&s)", &name, &before, &after); (void)before;
    if (!g_str_has_prefix(name, PLAYER_PREFIX)) return;
    GDBusProxy *proxy = g_hash_table_lookup(media->players, name);
    if (proxy) g_signal_handlers_disconnect_by_data(proxy, media);
    g_hash_table_remove(media->players, name); g_hash_table_remove(media->pending, name);
    if (*after) add_player(media, name);
    refresh(media);
}
static void listed(GObject *source, GAsyncResult *result, gpointer data) {
    OgMedia *media = data; GVariant *reply = g_dbus_connection_call_finish(G_DBUS_CONNECTION(source), result, NULL);
    if (!media->closing && reply && g_variant_is_of_type(reply, G_VARIANT_TYPE("(as)"))) {
        GVariantIter *iter; const gchar *name; g_variant_get(reply, "(as)", &iter);
        while (g_variant_iter_next(iter, "&s", &name)) add_player(media, name);
        g_variant_iter_free(iter);
    }
    if (reply) g_variant_unref(reply);
    media_unref(media);
}
static void connected(GObject *source, GAsyncResult *result, gpointer data) {
    (void)source; OgMedia *media = data; GDBusConnection *bus = g_bus_get_finish(result, NULL);
    if (!media->closing && bus) {
        media->bus = g_object_ref(bus);
        media->subscription = g_dbus_connection_signal_subscribe(bus, "org.freedesktop.DBus", "org.freedesktop.DBus",
            "NameOwnerChanged", "/org/freedesktop/DBus", "org.mpris.MediaPlayer2", G_DBUS_SIGNAL_FLAGS_MATCH_ARG0_NAMESPACE,
            names_changed, media, NULL);
        g_dbus_connection_call(bus, "org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus", "ListNames",
            NULL, G_VARIANT_TYPE("(as)"), G_DBUS_CALL_FLAGS_NO_AUTO_START, 1800, media->cancel, listed, media_ref(media));
    }
    g_clear_object(&bus); media_unref(media);
}
OgMedia *og_media_new(OgMediaChanged changed, gpointer data) {
    OgMedia *media = g_new0(OgMedia, 1); media->refs = 1; media->changed = changed; media->data = data;
    media->players = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, g_object_unref);
    media->pending = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);
    media->cancel = g_cancellable_new();
    media->title = g_strdup(""); media->artist = g_strdup(""); media->player = g_strdup("");
    media->state.title = media->title; media->state.artist = media->artist; media->state.player = media->player;
    g_bus_get(G_BUS_TYPE_SESSION, media->cancel, connected, media_ref(media)); return media;
}
const OgMediaState *og_media_state(OgMedia *media) {
    static const OgMediaState idle = {.title = "", .artist = "", .player = ""};
    return media ? &media->state : &idle;
}
static void command_done(GObject *source, GAsyncResult *result, gpointer data) {
    OgMedia *media = data; GVariant *reply = g_dbus_proxy_call_finish(G_DBUS_PROXY(source), result, NULL);
    if (reply) g_variant_unref(reply);
    media_unref(media);
}
void og_media_command(OgMedia *media, const gchar *method) {
    if (!media || media->closing || !media->selected) return;
    gboolean allowed = (!strcmp(method, "Previous") && media->state.can_previous)
        || (!strcmp(method, "Next") && media->state.can_next) || (!strcmp(method, "PlayPause") && media->state.can_toggle);
    GDBusProxy *proxy = g_hash_table_lookup(media->players, media->selected);
    if (allowed && proxy && alive(proxy)) g_dbus_proxy_call(proxy, method, NULL, G_DBUS_CALL_FLAGS_NO_AUTO_START,
        1800, media->cancel, command_done, media_ref(media));
}
void og_media_free(OgMedia *media) {
    if (!media || media->closing) return;
    media->closing = TRUE; media->changed = NULL; media->data = NULL;
    g_cancellable_cancel(media->cancel);
    if (media->bus && media->subscription) g_dbus_connection_signal_unsubscribe(media->bus, media->subscription);
    GHashTableIter iter; gpointer proxy; g_hash_table_iter_init(&iter, media->players);
    while (g_hash_table_iter_next(&iter, NULL, &proxy)) g_signal_handlers_disconnect_by_data(proxy, media);
    g_hash_table_remove_all(media->players); g_hash_table_remove_all(media->pending); media_unref(media);
}
