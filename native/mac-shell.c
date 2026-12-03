/* SPDX-License-Identifier: GPL-3.0-or-later
 * Original, on-demand OğuzDows search / control surfaces for GTK3.
 * Local GAppInfo metadata + fixed actions only: no file crawl, HTTP, clipboard,
 * arbitrary shell, title-bar injection or persistent renderer process.
 */
#define _POSIX_C_SOURCE 200809L
#define G_LOG_DOMAIN "OguzDows-Hub"
#include "mac-shell.h"
#include "ui.h"
#include <gio/gdesktopappinfo.h>
#include <math.h>
#include <string.h>

#ifndef OGUZDOWS_DESKTOP
#define OGUZDOWS_DESKTOP "/usr/local/bin/oguzdows-desktop"
#endif

typedef struct { const gchar *title, *detail, *icon, *action; } Setting;
static const Setting settings[] = {
    {"Ağ bağlantıları", "Wi-Fi · Ethernet · bağlantı ayarları", "network-wireless-symbolic", "network"},
    {"Ses", "Çıkış ve giriş aygıtları", "audio-volume-high-symbolic", "audio"},
    {"Ekranlar", "Çözünürlük · ölçek · ekran yerleşimi", "video-display-symbolic", "display"},
    {"Görünüm", "Tema · vurgu · cam · azaltılmış hareket", "preferences-desktop-theme-symbolic", "appearance"},
    {"Pil ve güç", "Enerji ve uyku tercihleri", "battery-good-symbolic", "power"},
    {"Bildirimler", "Masaüstünün kendi bildirim ayarları", "preferences-system-notifications-symbolic", "notifications"},
    {"Klavye kısayolları", "Kişisel tuş atamaları", "input-keyboard-symbolic", "shortcuts"},
    {"Dosyalar", "Yerel dosya yöneticisi", "system-file-manager-symbolic", "files"},
    {"Sistem İzleyici", "Canlı CPU · bellek · ağ", "utilities-system-monitor-symbolic", "monitor"},
    {"Ekranı kilitle", "Mevcut oturumun kilidi", "system-lock-screen-symbolic", "lock"},
    {"Oturum seçenekleri", "Çıkış veya kapatma için yerel onay penceresi", "system-shutdown-symbolic", "session"},
    {"Sistem ayarları", "Masaüstünün yerel ayar yöneticisi", "preferences-system-symbolic", "settings"}
};
typedef struct {
    GAppInfo *app;
    const Setting *setting;
    gchar *title, *title_words, *detail, *words;
} Result;
typedef struct {
    GtkWidget *window, *entry, *list, *hint, *network, *battery, *volume, *volume_label;
    GtkWidget *filters[3];
    GPtrArray *results;
    guint filter, shown, focus_source, deadline, volume_source;
    GdkRectangle work;
    gboolean controls, closing, audio_write, volume_dirty, updating_filters;
    GCancellable *cancel;
    GDBusProxy *network_proxy, *battery_proxy;
    GSubprocess *audio;
} Surface;

static void result_free(gpointer pointer) {
    Result *result = pointer;
    g_clear_object(&result->app); g_free(result->title); g_free(result->title_words);
    g_free(result->detail); g_free(result->words); g_free(result);
}
static gchar *normalize(const gchar *text) {
    gchar *fold = g_utf8_casefold(text ? text : "", -1);
    gchar *decomposed = g_utf8_normalize(fold, -1, G_NORMALIZE_NFKD); g_free(fold);
    GString *words = g_string_new(NULL);
    for (const gchar *p = decomposed; p && *p; p = g_utf8_next_char(p)) {
        gunichar ch = g_utf8_get_char(p);
        if (g_unichar_type(ch) != G_UNICODE_NON_SPACING_MARK) g_string_append_unichar(words, ch == 0x131 ? 'i' : ch);
    }
    g_free(decomposed); return g_string_free(words, FALSE);
}
static gint compare_results(gconstpointer left, gconstpointer right) {
    const Result *a = *(Result * const *)left, *b = *(Result * const *)right;
    return g_utf8_collate(a->title, b->title);
}
static void index_results(Surface *surface) {
    surface->results = g_ptr_array_new_with_free_func(result_free);
    for (guint i = 0; i < G_N_ELEMENTS(settings); i++) {
        Result *result = g_new0(Result, 1);
        result->setting = &settings[i]; result->title = g_strdup(settings[i].title);
        result->title_words = normalize(result->title); result->detail = g_strdup(settings[i].detail);
        gchar *text = g_strjoin(" ", settings[i].title, settings[i].detail, NULL);
        result->words = normalize(text); g_free(text); g_ptr_array_add(surface->results, result);
    }
    GList *apps = g_app_info_get_all();
    for (GList *row = apps; row && surface->results->len < 4096; row = row->next) {
        GAppInfo *app = row->data;
        const gchar *id = g_app_info_get_id(app), *name = g_app_info_get_display_name(app);
        if (!id || !name || !g_app_info_should_show(app) || strlen(id) > 256 || strlen(name) > 2048) continue;
        Result *result = g_new0(Result, 1);
        result->app = g_object_ref(app); result->title = g_strdup(name); result->title_words = normalize(name);
        const gchar *detail = g_app_info_get_description(app);
        result->detail = g_strdup(detail && strlen(detail) <= 8192 ? detail : "");
        gchar *text = g_strjoin(" ", name, id, result->detail, NULL);
        result->words = normalize(text); g_free(text); g_ptr_array_add(surface->results, result);
    }
    g_list_free_full(apps, g_object_unref); g_ptr_array_sort(surface->results, compare_results);
}
static GtkWidget *label(const gchar *text, const gchar *style) {
    GtkWidget *widget = gtk_label_new(text);
    gtk_label_set_xalign(GTK_LABEL(widget), 0);
    gtk_label_set_single_line_mode(GTK_LABEL(widget), TRUE);
    gtk_label_set_ellipsize(GTK_LABEL(widget), PANGO_ELLIPSIZE_END);
    gtk_label_set_max_width_chars(GTK_LABEL(widget), 44);
    if (style) gtk_style_context_add_class(gtk_widget_get_style_context(widget), style);
    return widget;
}
static void open_setting(const Setting *setting, Surface *surface) {
    GError *error = NULL;
    /* Appearance opens our common preferences, not a different theme chooser. */
    if (!strcmp(setting->action, "appearance")) {
        gchar *argv[] = {OGUZDOWS_DESKTOP, NULL};
        if (!g_spawn_async(NULL, argv, NULL, G_SPAWN_DEFAULT, NULL, NULL, NULL, &error)) goto failed;
    } else if (!og_ui_launch_control(setting->action, &error)) goto failed;
    og_ui_feedback(); gtk_widget_destroy(surface->window); return;
failed:
    gtk_label_set_text(GTK_LABEL(surface->hint), error ? error->message : "Yerel araç açılamadı."); g_clear_error(&error);
}
static void activate_result(GtkListBox *list, GtkListBoxRow *row, gpointer pointer) {
    (void)list; Surface *surface = pointer;
    Result *result = g_object_get_data(G_OBJECT(row), "result");
    if (!result) return;
    if (result->setting) { open_setting(result->setting, surface); return; }
    GError *error = NULL;
    GdkAppLaunchContext *context = gdk_display_get_app_launch_context(gtk_widget_get_display(surface->window));
    gdk_app_launch_context_set_timestamp(context, gtk_get_current_event_time());
    if (g_app_info_launch(result->app, NULL, G_APP_LAUNCH_CONTEXT(context), &error)) {
        og_ui_feedback(); gtk_widget_destroy(surface->window);
    } else {
        gtk_label_set_text(GTK_LABEL(surface->hint), error ? error->message : "Uygulama açılamadı."); g_clear_error(&error);
    }
    g_object_unref(context);
}
static gboolean matches(Result *result, gchar **words) {
    for (guint i = 0; words[i]; i++) if (*words[i] && !strstr(result->words, words[i])) return FALSE;
    return TRUE;
}
static void populate(Surface *surface) {
    GList *children = gtk_container_get_children(GTK_CONTAINER(surface->list));
    for (GList *row = children; row; row = row->next) gtk_widget_destroy(row->data);
    g_list_free(children); surface->shown = 0;
    gchar *query = normalize(gtk_entry_get_text(GTK_ENTRY(surface->entry)));
    gchar **terms = g_strsplit_set(query, " \t", -1);
    /* Exact/prefix title hits first, then other local metadata. Bounded UI. */
    for (guint pass = 0; pass < 2; pass++) for (guint i = 0; i < surface->results->len && surface->shown < 24; i++) {
        Result *result = g_ptr_array_index(surface->results, i);
        if ((surface->filter == 1 && !result->app) || (surface->filter == 2 && !result->setting)) continue;
        gboolean prefix = !*query || g_str_has_prefix(result->title_words, query);
        if (prefix != (pass == 0) || !matches(result, terms)) continue;
        GtkWidget *row = gtk_list_box_row_new(), *line = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
        GtkWidget *words = gtk_box_new(GTK_ORIENTATION_VERTICAL, 3), *icon;
        if (result->app && g_app_info_get_icon(result->app))
            icon = gtk_image_new_from_gicon(g_app_info_get_icon(result->app), GTK_ICON_SIZE_LARGE_TOOLBAR);
        else icon = gtk_image_new_from_icon_name(result->setting ? result->setting->icon : "application-x-executable", GTK_ICON_SIZE_LARGE_TOOLBAR);
        gtk_image_set_pixel_size(GTK_IMAGE(icon), 30);
        gtk_box_pack_start(GTK_BOX(line), icon, FALSE, FALSE, 0);
        gtk_box_pack_start(GTK_BOX(words), label(result->title, "mac-result-title"), FALSE, FALSE, 0);
        const gchar *detail = result->detail;
        gtk_box_pack_start(GTK_BOX(words), label(detail && *detail ? detail : "Kurulu uygulama", "dim-label"), FALSE, FALSE, 0);
        gtk_box_pack_start(GTK_BOX(line), words, TRUE, TRUE, 0);
        gtk_box_pack_end(GTK_BOX(line), label(result->setting ? "Ayar" : "Uygulama", "mac-result-kind"), FALSE, FALSE, 0);
        gtk_container_add(GTK_CONTAINER(row), line); gtk_container_add(GTK_CONTAINER(surface->list), row);
        g_object_set_data(G_OBJECT(row), "result", result); surface->shown++;
    }
    g_strfreev(terms); g_free(query);
    gtk_widget_show_all(surface->list);
    gtk_list_box_select_row(GTK_LIST_BOX(surface->list), gtk_list_box_get_row_at_index(GTK_LIST_BOX(surface->list), 0));
    gtk_label_set_text(GTK_LABEL(surface->hint), surface->shown ? "↑ ↓ seç   ↵ aç   Esc kapat  ·  Yalnız yerel uygulamalar ve ayarlar" : "Sonuç bulunamadı. Bir uygulama veya ayar adı dene.");
}
static void search_changed(GtkSearchEntry *entry, gpointer pointer) { (void)entry; populate(pointer); }
static void entry_activate(GtkEntry *entry, gpointer pointer) {
    (void)entry; Surface *surface = pointer;
    GtkListBoxRow *row = gtk_list_box_get_selected_row(GTK_LIST_BOX(surface->list));
    if (row) activate_result(GTK_LIST_BOX(surface->list), row, surface);
}
static gboolean entry_key(GtkWidget *widget, GdkEventKey *event, gpointer pointer) {
    (void)widget; Surface *surface = pointer;
    if (event->keyval != GDK_KEY_Down && event->keyval != GDK_KEY_Up) return FALSE;
    GtkListBoxRow *row = gtk_list_box_get_selected_row(GTK_LIST_BOX(surface->list));
    gint index = row ? gtk_list_box_row_get_index(row) : -1;
    gint next = CLAMP(index + (event->keyval == GDK_KEY_Down ? 1 : -1), 0, MAX(0, (gint)surface->shown - 1));
    row = gtk_list_box_get_row_at_index(GTK_LIST_BOX(surface->list), next);
    if (row) {
        gtk_list_box_select_row(GTK_LIST_BOX(surface->list), row);
        GtkWidget *scroll = gtk_widget_get_ancestor(surface->list, GTK_TYPE_SCROLLED_WINDOW);
        gint x, y;
        if (scroll && gtk_widget_translate_coordinates(GTK_WIDGET(row), surface->list, 0, 0, &x, &y)) {
            GtkAdjustment *adjustment = gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(scroll));
            gtk_adjustment_clamp_page(adjustment, y, y + gtk_widget_get_allocated_height(GTK_WIDGET(row)));
        }
    }
    /* Keep typing in the entry after navigation; Enter activates selection. */
    return TRUE;
}
static void filter_clicked(GtkButton *button, gpointer pointer) {
    Surface *surface = pointer;
    if (surface->updating_filters) return;
    surface->filter = GPOINTER_TO_UINT(g_object_get_data(G_OBJECT(button), "filter"));
    surface->updating_filters = TRUE;
    for (guint i = 0; i < 3; i++) gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(surface->filters[i]), i == surface->filter);
    surface->updating_filters = FALSE;
    populate(surface);
}
static GtkWidget *search_content(Surface *surface) {
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    surface->entry = gtk_search_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(surface->entry), "Uygulama veya ayar ara…");
    gtk_entry_set_max_length(GTK_ENTRY(surface->entry), 256);
    atk_object_set_name(gtk_widget_get_accessible(surface->entry), "Yerel hızlı arama");
    gtk_style_context_add_class(gtk_widget_get_style_context(surface->entry), "mac-search-entry");
    gtk_box_pack_start(GTK_BOX(box), surface->entry, FALSE, FALSE, 0);
    GtkWidget *filters = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    const gchar *names[] = {"Tümü", "Uygulamalar", "Ayarlar"};
    for (guint i = 0; i < 3; i++) {
        surface->filters[i] = gtk_toggle_button_new_with_label(names[i]);
        gtk_style_context_add_class(gtk_widget_get_style_context(surface->filters[i]), "mac-filter");
        g_object_set_data(G_OBJECT(surface->filters[i]), "filter", GUINT_TO_POINTER(i));
        gtk_box_pack_start(GTK_BOX(filters), surface->filters[i], FALSE, FALSE, 0);
    }
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(surface->filters[0]), TRUE);
    gtk_box_pack_start(GTK_BOX(box), filters, FALSE, FALSE, 0);
    GtkWidget *scroll = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    surface->list = gtk_list_box_new();
    gtk_list_box_set_selection_mode(GTK_LIST_BOX(surface->list), GTK_SELECTION_SINGLE);
    gtk_list_box_set_activate_on_single_click(GTK_LIST_BOX(surface->list), TRUE);
    gtk_style_context_add_class(gtk_widget_get_style_context(surface->list), "mac-search-results");
    gtk_container_add(GTK_CONTAINER(scroll), surface->list); gtk_box_pack_start(GTK_BOX(box), scroll, TRUE, TRUE, 0);
    surface->hint = label("", "mac-hint");
    gtk_label_set_line_wrap(GTK_LABEL(surface->hint), TRUE);
    gtk_label_set_ellipsize(GTK_LABEL(surface->hint), PANGO_ELLIPSIZE_NONE);
    gtk_box_pack_end(GTK_BOX(box), surface->hint, FALSE, FALSE, 0);
    index_results(surface); populate(surface);
    for (guint i = 0; i < 3; i++) g_signal_connect(surface->filters[i], "clicked", G_CALLBACK(filter_clicked), surface);
    g_signal_connect(surface->entry, "search-changed", G_CALLBACK(search_changed), surface);
    g_signal_connect(surface->entry, "activate", G_CALLBACK(entry_activate), surface);
    g_signal_connect(surface->entry, "key-press-event", G_CALLBACK(entry_key), surface);
    g_signal_connect(surface->list, "row-activated", G_CALLBACK(activate_result), surface);
    return box;
}
static void setting_clicked(GtkButton *button, gpointer pointer) {
    open_setting(g_object_get_data(G_OBJECT(button), "setting"), pointer);
}
static GtkWidget *setting_button(const Setting *setting, Surface *surface) {
    GtkWidget *button = gtk_button_new(), *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 7);
    GtkWidget *image = gtk_image_new_from_icon_name(setting->icon, GTK_ICON_SIZE_LARGE_TOOLBAR);
    gtk_image_set_pixel_size(GTK_IMAGE(image), 24); gtk_widget_set_halign(image, GTK_ALIGN_START);
    gtk_box_pack_start(GTK_BOX(box), image, FALSE, FALSE, 0);
    GtkWidget *title = label(setting->title, "mac-tile-title");
    gtk_box_pack_start(GTK_BOX(box), title, FALSE, FALSE, 0);
    if (!strcmp(setting->action, "network")) {
        surface->network = label("Durum okunuyor…", "dim-label");
        gtk_box_pack_start(GTK_BOX(box), surface->network, FALSE, FALSE, 0);
    }
    gtk_container_add(GTK_CONTAINER(button), box);
    gtk_widget_set_tooltip_text(button, setting->detail);
    atk_object_set_name(gtk_widget_get_accessible(button), setting->title);
    gtk_style_context_add_class(gtk_widget_get_style_context(button), "mac-control-tile");
    g_object_set_data(G_OBJECT(button), "setting", (gpointer)setting);
    g_signal_connect(button, "clicked", G_CALLBACK(setting_clicked), surface);
    return button;
}
static gboolean audio_timeout(gpointer pointer) {
    Surface *surface = pointer; surface->deadline = 0;
    if (surface->audio) g_subprocess_force_exit(surface->audio);
    return G_SOURCE_REMOVE;
}
static void audio_ready(GObject *source, GAsyncResult *result, gpointer pointer) {
    GtkWidget *window = pointer;
    Surface *surface = g_object_get_data(G_OBJECT(window), "mac-surface");
    gchar *output = NULL;
    gboolean okay = g_subprocess_communicate_utf8_finish(G_SUBPROCESS(source), result, &output, NULL, NULL);
    if (surface->deadline) { g_source_remove(surface->deadline); surface->deadline = 0; }
    okay = okay && g_subprocess_get_successful(G_SUBPROCESS(source));
    if (!surface->closing) {
        if (okay && !surface->audio_write) {
            GRegex *expression = g_regex_new("([0-9]{1,3})%", 0, 0, NULL); GMatchInfo *match = NULL;
            okay = output && strlen(output) < 4096 && g_regex_match(expression, output, 0, &match);
            if (okay) {
                gchar *number = g_match_info_fetch(match, 1);
                gtk_range_set_value(GTK_RANGE(surface->volume), CLAMP(g_ascii_strtod(number, NULL), 0, 100)); g_free(number);
            }
            if (match) g_match_info_free(match);
            g_regex_unref(expression);
        }
        gtk_widget_set_sensitive(surface->volume, okay);
        gchar *text = okay ? g_strdup_printf("Çıkış sesi · %.0f %%", gtk_range_get_value(GTK_RANGE(surface->volume))) : g_strdup("Ses aygıtı okunamadı · Ses ayarlarını aç");
        gtk_label_set_text(GTK_LABEL(surface->volume_label), text); g_free(text);
    }
    g_free(output); g_clear_object(&surface->audio); g_object_unref(window);
}
static void audio_command(Surface *surface, gboolean write) {
    if (surface->closing || surface->audio) return;
    surface->audio_write = write;
    gchar *percent = g_strdup_printf("%.0f%%", gtk_range_get_value(GTK_RANGE(surface->volume)));
    const gchar *get[] = {"/usr/bin/pactl", "get-sink-volume", "@DEFAULT_SINK@", NULL};
    const gchar *set[] = {"/usr/bin/pactl", "set-sink-volume", "@DEFAULT_SINK@", percent, NULL};
    surface->audio = g_subprocess_newv(write ? set : get, G_SUBPROCESS_FLAGS_STDOUT_PIPE | G_SUBPROCESS_FLAGS_STDERR_SILENCE, NULL);
    g_free(percent);
    if (!surface->audio) { gtk_label_set_text(GTK_LABEL(surface->volume_label), "Ses aracı yok · Ses ayarlarını aç"); return; }
    gtk_widget_set_sensitive(surface->volume, FALSE);
    g_subprocess_communicate_utf8_async(surface->audio, NULL, surface->cancel, audio_ready, g_object_ref(surface->window));
    surface->deadline = g_timeout_add(1500, audio_timeout, surface);
}
static gboolean commit_volume(gpointer pointer) {
    Surface *surface = pointer; surface->volume_source = 0;
    if (surface->volume_dirty) { surface->volume_dirty = FALSE; audio_command(surface, TRUE); }
    return G_SOURCE_REMOVE;
}
static gboolean volume_released(GtkWidget *widget, GdkEvent *event, gpointer pointer) {
    (void)widget; (void)event; Surface *surface = pointer;
    if (surface->volume_source) { g_source_remove(surface->volume_source); surface->volume_source = 0; }
    commit_volume(surface); return FALSE;
}
static gboolean volume_scrolled(GtkWidget *widget, GdkEventScroll *event, gpointer pointer) {
    (void)widget; (void)event; Surface *surface = pointer;
    if (surface->volume_source) g_source_remove(surface->volume_source);
    /* One bounded debounce after an actual scroll, never idle polling. */
    surface->volume_source = g_timeout_add(180, commit_volume, surface);
    return FALSE;
}
static void volume_changed(GtkRange *range, gpointer pointer) {
    Surface *surface = pointer;
    if (gtk_widget_get_sensitive(surface->volume)) surface->volume_dirty = TRUE;
    gchar *text = g_strdup_printf("Çıkış sesi · %.0f %%", gtk_range_get_value(range));
    gtk_label_set_text(GTK_LABEL(surface->volume_label), text); g_free(text);
}
static void properties_changed(GDBusProxy *proxy, GVariant *changed, const gchar * const *invalidated, gpointer pointer) {
    (void)changed; (void)invalidated; Surface *surface = pointer;
    if (surface->closing) return;
    if (proxy == surface->network_proxy) {
        GVariant *value = g_dbus_proxy_get_cached_property(proxy, "State");
        const gchar *text = "Ağ durumu kullanılamıyor";
        if (value && g_variant_is_of_type(value, G_VARIANT_TYPE_UINT32)) {
            guint32 state = g_variant_get_uint32(value);
            text = state >= 70 ? "İnternete bağlı" : state >= 50 ? "Yerel ağa bağlı" : state >= 40 ? "Bağlanıyor…" : "Çevrimdışı";
        }
        gtk_label_set_text(GTK_LABEL(surface->network), text);
        if (value) g_variant_unref(value);
    } else {
        GVariant *present = g_dbus_proxy_get_cached_property(proxy, "IsPresent");
        GVariant *percent = g_dbus_proxy_get_cached_property(proxy, "Percentage");
        gchar *text = NULL;
        if (present && percent && g_variant_is_of_type(present, G_VARIANT_TYPE_BOOLEAN) && g_variant_get_boolean(present)
                && g_variant_is_of_type(percent, G_VARIANT_TYPE_DOUBLE) && isfinite(g_variant_get_double(percent)))
            text = g_strdup_printf("Pil · %.0f %%", CLAMP(g_variant_get_double(percent), 0, 100));
        gtk_label_set_text(GTK_LABEL(surface->battery), text ? text : "Pil bilgisi yok");
        g_free(text); if (present) g_variant_unref(present); if (percent) g_variant_unref(percent);
    }
}
typedef struct { GtkWidget *window; gboolean network; } StatusRequest;
static void proxy_ready(GObject *source, GAsyncResult *result, gpointer pointer) {
    (void)source; StatusRequest *request = pointer;
    Surface *surface = g_object_get_data(G_OBJECT(request->window), "mac-surface");
    GDBusProxy *proxy = g_dbus_proxy_new_for_bus_finish(result, NULL);
    if (proxy && !surface->closing) {
        if (request->network) surface->network_proxy = proxy; else surface->battery_proxy = proxy;
        g_signal_connect(proxy, "g-properties-changed", G_CALLBACK(properties_changed), surface);
        properties_changed(proxy, NULL, NULL, surface);
    } else {
        if (!surface->closing && request->network) gtk_label_set_text(GTK_LABEL(surface->network), "Ağ durumu kullanılamıyor");
        g_clear_object(&proxy);
    }
    g_object_unref(request->window); g_free(request);
}
static void subscribe_status(Surface *surface, gboolean network) {
    StatusRequest *request = g_new0(StatusRequest, 1);
    request->window = g_object_ref(surface->window); request->network = network;
    g_dbus_proxy_new_for_bus(G_BUS_TYPE_SYSTEM, G_DBUS_PROXY_FLAGS_DO_NOT_AUTO_START, NULL,
        network ? "org.freedesktop.NetworkManager" : "org.freedesktop.UPower",
        network ? "/org/freedesktop/NetworkManager" : "/org/freedesktop/UPower/devices/DisplayDevice",
        network ? "org.freedesktop.NetworkManager" : "org.freedesktop.UPower.Device",
        surface->cancel, proxy_ready, request);
}
static void services(Surface *surface) {
    /* No auto-start, no polling. These are local system-bus subscriptions. */
    subscribe_status(surface, TRUE); subscribe_status(surface, FALSE);
    audio_command(surface, FALSE);
}
static GtkWidget *controls_content(Surface *surface) {
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    GtkWidget *heading = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_box_pack_start(GTK_BOX(heading), label("Denetim Merkezi", "mac-palette-title"), TRUE, TRUE, 0);
    surface->battery = label("Pil bilgisi yok", "mac-hint");
    gtk_box_pack_end(GTK_BOX(heading), surface->battery, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box), heading, FALSE, FALSE, 0);
    GtkWidget *scroll = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    GtkWidget *body = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    gtk_container_add(GTK_CONTAINER(scroll), body); gtk_box_pack_start(GTK_BOX(box), scroll, TRUE, TRUE, 0);
    GtkWidget *grid = gtk_grid_new(); gtk_grid_set_row_spacing(GTK_GRID(grid), 10); gtk_grid_set_column_spacing(GTK_GRID(grid), 10);
    gtk_grid_set_column_homogeneous(GTK_GRID(grid), TRUE);
    for (guint i = 0; i < 6; i++) gtk_grid_attach(GTK_GRID(grid), setting_button(&settings[i], surface), i % 2, i / 2, 1, 1);
    gtk_box_pack_start(GTK_BOX(body), grid, FALSE, FALSE, 0);
    GtkWidget *sound = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_style_context_add_class(gtk_widget_get_style_context(sound), "mac-volume-card");
    surface->volume_label = label("Çıkış sesi okunuyor…", "mac-tile-title");
    gtk_box_pack_start(GTK_BOX(sound), surface->volume_label, FALSE, FALSE, 0);
    surface->volume = gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, 0, 100, 1);
    gtk_scale_set_draw_value(GTK_SCALE(surface->volume), FALSE); gtk_widget_set_sensitive(surface->volume, FALSE);
    atk_object_set_name(gtk_widget_get_accessible(surface->volume), "Çıkış sesi yüzde 0 ile 100");
    gtk_box_pack_start(GTK_BOX(sound), surface->volume, FALSE, FALSE, 0);
    gtk_widget_add_events(surface->volume, GDK_BUTTON_RELEASE_MASK | GDK_KEY_RELEASE_MASK);
    g_signal_connect(surface->volume, "button-release-event", G_CALLBACK(volume_released), surface);
    g_signal_connect(surface->volume, "key-release-event", G_CALLBACK(volume_released), surface);
    g_signal_connect(surface->volume, "scroll-event", G_CALLBACK(volume_scrolled), surface);
    g_signal_connect(surface->volume, "value-changed", G_CALLBACK(volume_changed), surface);
    gtk_box_pack_start(GTK_BOX(body), sound, FALSE, FALSE, 0);
    GtkWidget *bottom = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_box_pack_start(GTK_BOX(bottom), setting_button(&settings[9], surface), TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(bottom), setting_button(&settings[11], surface), TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(body), bottom, FALSE, FALSE, 0);
    surface->hint = label("Kutular yerel ayarları açar · Esc kapatır", "mac-hint");
    gtk_label_set_line_wrap(GTK_LABEL(surface->hint), TRUE);
    gtk_label_set_ellipsize(GTK_LABEL(surface->hint), PANGO_ELLIPSIZE_NONE);
    gtk_box_pack_end(GTK_BOX(box), surface->hint, FALSE, FALSE, 0);
    return box;
}
static gboolean check_focus(gpointer pointer) {
    Surface *surface = pointer; surface->focus_source = 0;
    g_debug("surface focus check: controls=%d active=%d closing=%d", surface->controls,
        gtk_window_is_active(GTK_WINDOW(surface->window)), surface->closing);
    if (!surface->closing && !gtk_window_is_active(GTK_WINDOW(surface->window)) && !gtk_grab_get_current()) gtk_widget_destroy(surface->window);
    return G_SOURCE_REMOVE;
}
static gboolean focus_out(GtkWidget *widget, GdkEventFocus *event, gpointer pointer) {
    (void)widget; (void)event; Surface *surface = pointer;
    if (!surface->focus_source) surface->focus_source = g_timeout_add(140, check_focus, surface);
    return FALSE;
}
static gboolean key_press(GtkWidget *widget, GdkEventKey *event, gpointer pointer) {
    (void)widget; Surface *surface = pointer;
    if (event->keyval != GDK_KEY_Escape) return FALSE;
    gtk_widget_destroy(surface->window); return TRUE;
}
static void place(GtkWidget *window, gpointer pointer) {
    Surface *surface = pointer; gint width, height;
    gtk_window_get_size(GTK_WINDOW(window), &width, &height);
    gint x = surface->controls ? surface->work.width - width - 12 : (surface->work.width - width) / 2;
    gint y = surface->controls ? 12 : MIN(100, MAX(12, (surface->work.height - height) / 3));
    gtk_window_move(GTK_WINDOW(window), surface->work.x + MAX(0, x), surface->work.y + MAX(0, y));
}
static void destroy(GtkWidget *window, gpointer pointer) {
    (void)window; Surface *surface = pointer;
    if (surface->closing) return;
    surface->closing = TRUE; g_debug("surface closed: controls=%d", surface->controls);
    if (surface->focus_source) { g_source_remove(surface->focus_source); surface->focus_source = 0; }
    if (surface->deadline) { g_source_remove(surface->deadline); surface->deadline = 0; }
    if (surface->volume_source) { g_source_remove(surface->volume_source); surface->volume_source = 0; }
    g_cancellable_cancel(surface->cancel);
    if (surface->audio) g_subprocess_force_exit(surface->audio);
    /* A queued bus delivery can own a final proxy reference after the widget
     * is gone. Disconnect raw Surface callbacks before releasing our refs. */
    if (surface->network_proxy) g_signal_handlers_disconnect_by_data(surface->network_proxy, surface);
    if (surface->battery_proxy) g_signal_handlers_disconnect_by_data(surface->battery_proxy, surface);
    g_clear_object(&surface->network_proxy); g_clear_object(&surface->battery_proxy);
}
static void free_surface(gpointer pointer) {
    Surface *surface = pointer;
    if (surface->results) g_ptr_array_unref(surface->results);
    g_clear_object(&surface->cancel); g_clear_object(&surface->audio); g_free(surface);
}
GtkWidget *og_mac_surface(GtkApplication *application, gboolean controls) {
    Surface *surface = g_new0(Surface, 1); surface->controls = controls;
    surface->cancel = g_cancellable_new();
    surface->window = gtk_application_window_new(application);
    GtkWidget *window = surface->window;
    g_object_set_data_full(G_OBJECT(window), "mac-surface", surface, free_surface);
    g_object_set_data(G_OBJECT(window), "mac-controls", GINT_TO_POINTER(controls));
    gtk_window_set_title(GTK_WINDOW(window), controls ? "OğuzDows · Denetim Merkezi" : "OğuzDows · Hızlı Arama");
    gtk_window_set_icon_name(GTK_WINDOW(window), "oguzdows-desktop");
    gtk_window_set_decorated(GTK_WINDOW(window), FALSE); gtk_window_set_resizable(GTK_WINDOW(window), FALSE);
    gtk_window_set_skip_taskbar_hint(GTK_WINDOW(window), TRUE); gtk_window_set_skip_pager_hint(GTK_WINDOW(window), TRUE);
    gtk_window_set_keep_above(GTK_WINDOW(window), TRUE);
    og_ui_setup(window);
    gtk_style_context_add_class(gtk_widget_get_style_context(window), "mac-palette");
    gtk_style_context_add_class(gtk_widget_get_style_context(window), controls ? "mac-controls" : "mac-search");
    GdkDisplay *display = gtk_widget_get_display(window); GdkSeat *seat = gdk_display_get_default_seat(display);
    gint x = 0, y = 0;
    if (seat && gdk_seat_get_pointer(seat)) gdk_device_get_position(gdk_seat_get_pointer(seat), NULL, &x, &y);
    GdkMonitor *monitor = gdk_display_get_monitor_at_point(display, x, y);
    surface->work = (GdkRectangle){0, 0, 1024, 768};
    if (monitor) gdk_monitor_get_workarea(monitor, &surface->work);
    gint width = MIN(controls ? 380 : 640, MAX(280, surface->work.width - 24));
    gint height = MIN(controls ? 590 : 510, MAX(240, surface->work.height - 24));
    gtk_window_set_default_size(GTK_WINDOW(window), width, height);
    GtkWidget *content = controls ? controls_content(surface) : search_content(surface);
    gtk_container_set_border_width(GTK_CONTAINER(content), width < 380 ? 14 : 20);
    gtk_container_add(GTK_CONTAINER(window), content);
    g_signal_connect(window, "destroy", G_CALLBACK(destroy), surface);
    g_signal_connect(window, "key-press-event", G_CALLBACK(key_press), surface);
    g_signal_connect(window, "focus-out-event", G_CALLBACK(focus_out), surface);
    g_signal_connect(window, "map", G_CALLBACK(place), surface);
    gtk_widget_show_all(window);
    if (surface->entry) gtk_widget_grab_focus(surface->entry);
    place(window, surface);
#ifdef OGUZDOWS_HUB_TEST
    if (controls && !g_object_get_data(G_OBJECT(application), "mac-smoke")) services(surface);
#else
    if (controls) services(surface);
#endif
    return window;
}
#ifdef OGUZDOWS_HUB_TEST
static gboolean smoke_capture(gpointer pointer) {
    GtkWidget *window = pointer; Surface *surface = g_object_get_data(G_OBJECT(window), "mac-surface");
    const gchar *directory = g_object_get_data(G_OBJECT(window), "mac-smoke-directory");
    g_assert_false(surface->closing);
    gint width, height; gtk_window_get_size(GTK_WINDOW(window), &width, &height);
    g_assert_cmpint(width, <=, surface->work.width); g_assert_cmpint(height, <=, surface->work.height);
    const gchar *name = surface->controls ? "mac-controls" : "mac-search";
    gchar *path = g_strdup_printf("%s/%s.png", directory, name);
    GdkWindow *native = gtk_widget_get_window(window);
    GdkPixbuf *image = gdk_pixbuf_get_from_window(native, 0, 0, gdk_window_get_width(native), gdk_window_get_height(native));
    g_assert_nonnull(image); g_assert_true(gdk_pixbuf_save(image, path, "png", NULL, NULL)); g_object_unref(image); g_free(path);
    path = g_strdup_printf("%s/%s.json", directory, name);
    gchar *json = g_strdup_printf("{\"schema\":1,\"native\":true,\"mode\":\"%s\",\"window_width\":%d,\"window_height\":%d,\"local_metadata_only\":true,\"arbitrary_shell_input\":false,\"services_disabled_in_this_test\":true,\"physical_gpu_verified\":false}\n", name, width, height);
    g_assert_true(g_file_set_contents(path, json, -1, NULL)); g_free(path); g_free(json);
    gtk_widget_destroy(window); return G_SOURCE_REMOVE;
}
static gboolean smoke(gpointer pointer) {
    GtkWidget *window = pointer; Surface *surface = g_object_get_data(G_OBJECT(window), "mac-surface");
    if (!surface->controls) {
        gchar *words = normalize("İŞLEMCI Çay GÖRÜNÜM"); g_assert_cmpstr(words, ==, "islemci cay gorunum"); g_free(words);
        gtk_entry_set_text(GTK_ENTRY(surface->entry), "__import__('os')"); populate(surface); g_assert_cmpuint(surface->shown, ==, 0);
        gtk_entry_set_text(GTK_ENTRY(surface->entry), "gorunum"); populate(surface); g_assert_cmpuint(surface->shown, >, 0);
        gtk_button_clicked(GTK_BUTTON(surface->filters[2]));
        g_assert_cmpuint(surface->filter, ==, 2); g_assert_cmpuint(surface->shown, ==, 1);
        gtk_entry_set_text(GTK_ENTRY(surface->entry), ""); populate(surface);
        gtk_button_clicked(GTK_BUTTON(surface->filters[0])); g_assert_cmpuint(surface->filter, ==, 0);
        g_assert_true(gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(surface->filters[0])));
        g_assert_false(gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(surface->filters[2])));
        GdkEventKey event = {0}; event.keyval = GDK_KEY_Down;
        g_assert_true(entry_key(surface->entry, &event, surface));
        g_assert_true(gtk_window_get_focus(GTK_WINDOW(window)) == surface->entry);
        g_assert_cmpint(gtk_list_box_row_get_index(gtk_list_box_get_selected_row(GTK_LIST_BOX(surface->list))), ==, 1);
    } else {
        g_assert_null(surface->network_proxy); g_assert_null(surface->battery_proxy); g_assert_null(surface->audio);
        g_assert_false(gtk_widget_get_sensitive(surface->volume));
        gtk_label_set_text(GTK_LABEL(surface->network), "Test · sistem hizmeti sorgulanmadı");
        gtk_label_set_text(GTK_LABEL(surface->volume_label), "Test · ses aygıtına dokunulmadı");
    }
    gtk_widget_queue_draw(window);
    g_timeout_add_full(G_PRIORITY_DEFAULT, 160, smoke_capture, g_object_ref(window), g_object_unref);
    return G_SOURCE_REMOVE;
}
void og_mac_smoke(GtkWidget *window, const gchar *directory) {
    g_object_set_data_full(G_OBJECT(window), "mac-smoke-directory", g_strdup(directory), g_free);
    g_timeout_add_full(G_PRIORITY_DEFAULT, 600, smoke, g_object_ref(window), g_object_unref);
}
#endif
