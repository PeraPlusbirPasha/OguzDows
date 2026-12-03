/* SPDX-License-Identifier: GPL-3.0-or-later
 * Original OğuzDows native Mac desktop: optional centre music island and
 * desktop-layer date/calendar/world clocks. No Apple/WacOS assets or code.
 * Settings/profile/restore are event-driven; only visible clock cards have
 * a 30-second timer. The waveform is the measured OUTPUT mix, never a mic.
 */
#define _POSIX_C_SOURCE 200809L
#define WNCK_I_KNOW_THIS_IS_UNSTABLE
#include "ui.h"
#include "mac-media.h"
#include "mac-audio.h"
#include <json-glib/json-glib.h>
#include <gdk/gdkx.h>
#include <gdk/gdkkeysyms.h>
#include <libwnck/libwnck.h>
#include <glib-unix.h>
#include <X11/Xatom.h>
#include <X11/XKBlib.h>
#include <locale.h>
#include <math.h>
#include <signal.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <sys/file.h>
#include <sys/stat.h>
#ifndef OGUZDOWS_MAC_DESKTOP_CSS
#define OGUZDOWS_MAC_DESKTOP_CSS "/usr/share/oguzdows/ui/mac-desktop.css"
#endif
typedef struct {
    GtkApplication *app;
    GtkWidget *island, *button, *title, *wave, *popover, *tabs, *stack, *track, *artist, *previous, *toggle, *next, *sample_status;
    GtkWidget *island_mode, *cpu, *caps, *bridge, *shot, *shot_revealer, *timer_alert, *timer_revealer;
    GtkWidget *caps_notice, *caps_revealer, *timer_labels[6], *timer_buttons[6];
    GtkWidget *caps_hud, *caps_hud_revealer, *caps_hud_label, *shot_hud, *shot_hud_revealer, *shot_hud_label;
    GtkWidget *cards, *date, *day, *calendar, *clocks[3];
    OgMedia *media; OgAudio *audio;
    WnckHandle *handle; WnckScreen *screen; WnckWindow *active;
    GPtrArray *monitors, *panels;
    guint reload, clock_timer, status_timer, layout_idle, deferred;
    guint timer_active;
    gint64 timer_ends[6], screenshot_notice_until, timer_notice_until, caps_notice_until, screenshot_stamp;
    guint64 cpu_total, cpu_idle;
    gboolean caps_on, caps_known;
    gboolean closing, started, island_option, waveform_option, cards_option, motion, visible;
} Desktop;
static const gchar *zones[] = {"Europe/Istanbul", "Europe/London", "Asia/Tokyo"};
static const gchar *cities[] = {"İstanbul", "Londra", "Tokyo"};
static void layout(Desktop *desktop);
static void media_changed(gpointer pointer);
static gboolean queue_reload(gpointer pointer);
static void refresh_huds(Desktop *desktop, gint64 now);
static gboolean json_bool(JsonObject *object, const gchar *key) {
    JsonNode *node = object ? json_object_get_member(object, key) : NULL;
    return node && JSON_NODE_HOLDS_VALUE(node) && json_node_get_value_type(node) == G_TYPE_BOOLEAN && json_node_get_boolean(node);
}
static const gchar *json_string(JsonObject *object, const gchar *key) {
    JsonNode *node = object ? json_object_get_member(object, key) : NULL;
    return node && JSON_NODE_HOLDS_VALUE(node) && json_node_get_value_type(node) == G_TYPE_STRING ? json_node_get_string(node) : "";
}
static JsonObject *read_object(const gchar *path, JsonParser **parser) {
    *parser = json_parser_new(); gchar *text = NULL;
    if (!og_ui_read_file(path, 65536, &text)) return NULL;
    gboolean valid = json_parser_load_from_data(*parser, text, -1, NULL); g_free(text);
    JsonNode *node = valid ? json_parser_get_root(*parser) : NULL;
    return node && JSON_NODE_HOLDS_OBJECT(node) ? json_node_get_object(node) : NULL;
}
static gboolean preferences(Desktop *desktop) {
    gchar *path = g_build_filename(g_get_user_config_dir(), "oguzdows/desktop.json", NULL);
    JsonParser *parser; JsonObject *object = read_object(path, &parser); g_free(path);
    /* Missing/old/invalid config is fail-closed. The Python transaction is
     * the only writer/migrator and never enables audio during an upgrade. */
    JsonNode *schema = object ? json_object_get_member(object, "schema") : NULL;
    JsonNode *revision = object ? json_object_get_member(object, "revision") : NULL;
    gboolean valid = object && json_object_get_size(object) == 15 && schema && revision
        && JSON_NODE_HOLDS_VALUE(schema) && json_node_get_value_type(schema) == G_TYPE_INT64 && json_node_get_int(schema) == 2
        && JSON_NODE_HOLDS_VALUE(revision) && json_node_get_value_type(revision) == G_TYPE_INT64 && json_node_get_int(revision) >= 0;
    const gchar *strings[] = {"appearance", "effects", "motion", "accent", "accent_source", "wallpaper"};
    for (guint i = 0; valid && i < G_N_ELEMENTS(strings); i++) {
        JsonNode *node = json_object_get_member(object, strings[i]);
        valid = node && JSON_NODE_HOLDS_VALUE(node) && json_node_get_value_type(node) == G_TYPE_STRING
            && !strpbrk(json_node_get_string(node), "\r\n");
    }
    valid = valid && json_node_get_int(revision) < G_GINT64_CONSTANT(9007199254740992)
        && g_regex_match_simple("^(light|dark)$", json_string(object, "appearance"), 0, 0)
        && g_regex_match_simple("^(off|glass|aero)$", json_string(object, "effects"), 0, 0)
        && g_regex_match_simple("^(reduced|smooth|spring)$", json_string(object, "motion"), 0, 0)
        && g_regex_match_simple("^(theme|wallpaper)$", json_string(object, "accent_source"), 0, 0)
        && g_regex_match_simple("^#[0-9a-fA-F]{6}$", json_string(object, "accent"), 0, 0)
        && g_regex_match_simple("^[a-z0-9-]{0,80}$", json_string(object, "wallpaper"), 0, 0);
    const gchar *flags[] = {"dynamic_island", "island_waveform", "desktop_cards", "dock_minimize", "blur", "snap_animation", "feedback"};
    for (guint i = 0; valid && i < G_N_ELEMENTS(flags); i++) {
        JsonNode *node = json_object_get_member(object, flags[i]);
        valid = node && JSON_NODE_HOLDS_VALUE(node) && json_node_get_value_type(node) == G_TYPE_BOOLEAN;
    }
    desktop->island_option = valid && json_bool(object, "dynamic_island");
    desktop->waveform_option = valid && json_bool(object, "island_waveform");
    desktop->cards_option = valid && json_bool(object, "desktop_cards");
    desktop->motion = valid && (!strcmp(json_string(object, "motion"), "smooth") || !strcmp(json_string(object, "motion"), "spring"));
    gint64 version = valid ? json_node_get_int(revision) : -1;
    g_object_unref(parser);
    gchar *selected = NULL; path = g_build_filename(g_get_user_state_dir(), "oguzdows/profiles/selected", NULL);
    /* profiles.state_directory() is ~/.local/state/oguzdows/profiles, not a shell
     * command. Only a bounded, same-UID regular marker may activate us. */
    gboolean mac = og_ui_read_file(path, 32, &selected) && !strcmp(g_strstrip(selected), "mac");
    g_free(selected); g_free(path);
    path = g_build_filename(g_get_user_state_dir(), "oguzdows/desktop/xfce-applied.json", NULL);
    JsonObject *receipt = read_object(path, &parser); g_free(path);
    JsonNode *saved = receipt ? json_object_get_member(receipt, "revision") : NULL;
    gboolean restored = saved && JSON_NODE_HOLDS_VALUE(saved) && json_node_get_value_type(saved) == G_TYPE_INT64
        && json_node_get_int(saved) == version && json_bool(receipt, "restored");
    g_object_unref(parser);
    return valid && mac && !restored && (desktop->island_option || desktop->cards_option);
}
static void publish(Desktop *desktop) {
    GdkWindow *window = gtk_widget_get_window(desktop->island);
    if (!window || !GDK_IS_X11_WINDOW(window) || desktop->closing || !desktop->media) return;
    const OgMediaState *state = og_media_state(desktop->media); const float *levels = og_audio_levels(desktop->audio);
    float peak = 0; for (guint i = 0; i < OG_WAVE_BARS; i++) peak = MAX(peak, levels[i]);
    unsigned long status[] = {state->playing, og_audio_available(desktop->audio),
        desktop->visible && desktop->waveform_option && desktop->motion && og_ui_motion_enabled() && state->playing, (unsigned long)(peak * 1000)};
    Display *display = gdk_x11_display_get_xdisplay(gdk_window_get_display(window));
    XChangeProperty(display, GDK_WINDOW_XID(window), XInternAtom(display, "_OGUZDOWS_ISLAND_STATUS", False),
        XA_CARDINAL, 32, PropModeReplace, (unsigned char *)status, 4);
    /* Read-only integration metadata on OUR window; no captured audio is
     * written to disk or exposed, just the displayed envelope's maximum. */
}
static gboolean draw_wave(GtkWidget *widget, cairo_t *cr, gpointer pointer) {
    Desktop *desktop = pointer; const float *values = og_audio_levels(desktop->audio);
    double width = gtk_widget_get_allocated_width(widget), height = gtk_widget_get_allocated_height(widget);
    cairo_set_line_width(cr, 2.2); cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
    for (guint i = 0; i < OG_WAVE_BARS; i++) {
        double value = desktop->visible && desktop->motion && og_ui_motion_enabled() ? values[i] : 0;
        double amplitude = MAX(1.0, value * (height - 4));
        cairo_set_source_rgb(cr, .37 + .25 * i / OG_WAVE_BARS, .91, .79);
        double x = (i + .5) * width / OG_WAVE_BARS;
        cairo_move_to(cr, x, (height - amplitude) / 2); cairo_line_to(cr, x, (height + amplitude) / 2); cairo_stroke(cr);
    }
    return FALSE;
}
static void sample_status(Desktop *desktop) {
    if (!desktop->sample_status || desktop->closing || !desktop->media) return;
    const OgMediaState *state = og_media_state(desktop->media);
    const gchar *text = !desktop->waveform_option ? "Ses örnekleme kapalı" :
        !desktop->motion || !og_ui_motion_enabled() ? "Dalga kapalı · hareket / kaynak koruması" :
        !desktop->visible ? "Ada gizli · ses örneklenmiyor" :
        !state->playing ? "Duraklatıldı · ses örneklenmiyor" :
        !og_audio_available(desktop->audio) ? "Çıkış monitörü kullanılamıyor" :
        "Canlı çıkış karışımı · mikrofon kullanılmaz";
    gtk_label_set_text(GTK_LABEL(desktop->sample_status), text);
}
static void audio_changed(gpointer pointer) {
    Desktop *desktop = pointer;
    if (desktop->closing || !desktop->wave || !desktop->media) return;
    gtk_widget_queue_draw(desktop->wave); sample_status(desktop); publish(desktop);
}
static void capture(Desktop *desktop) {
    if (!desktop->media) {
        og_audio_set_active(desktop->audio, FALSE);
        return;
    }
    const OgMediaState *state = og_media_state(desktop->media);
    og_audio_set_active(desktop->audio, desktop->visible && desktop->waveform_option && desktop->motion
        && og_ui_motion_enabled() && state->playing);
    sample_status(desktop); publish(desktop);
}
static void control(GtkButton *button, gpointer pointer) {
    Desktop *desktop = pointer; og_media_command(desktop->media, g_object_get_data(G_OBJECT(button), "mpris-method"));
}
static GtkWidget *media_button(Desktop *desktop, const gchar *icon, const gchar *title, const gchar *method) {
    GtkWidget *button = gtk_button_new_from_icon_name(icon, GTK_ICON_SIZE_BUTTON);
    gtk_widget_set_tooltip_text(button, title); atk_object_set_name(gtk_widget_get_accessible(button), title);
    g_object_set_data_full(G_OBJECT(button), "mpris-method", g_strdup(method), g_free);
    g_signal_connect(button, "clicked", G_CALLBACK(control), desktop); return button;
}
static void publish_active_tab(Desktop *desktop) {
    if (desktop->closing || !desktop->island || !desktop->stack) return;
    GdkWindow *window = gtk_widget_get_window(desktop->island);
    const gchar *name = gtk_stack_get_visible_child_name(GTK_STACK(desktop->stack));
    if (!window || !GDK_IS_X11_WINDOW(window) || !name) return;
    Display *display = gdk_x11_display_get_xdisplay(gdk_window_get_display(window));
    XChangeProperty(display, GDK_WINDOW_XID(window), XInternAtom(display, "_OGUZDOWS_ISLAND_ACTIVE_TAB", False),
        XInternAtom(display, "UTF8_STRING", False), 8, PropModeReplace, (const unsigned char *)name, (gint)strlen(name));
}
static void active_tab_changed(GObject *object, GParamSpec *spec, gpointer pointer) {
    (void)object; (void)spec; publish_active_tab(pointer);
}
static void publish_controls(GtkWidget *widget, gpointer pointer) {
    (void)widget; Desktop *desktop = pointer;
    if (desktop->closing || !desktop->island) return;
    GdkWindow *window = gtk_widget_get_window(desktop->island);
    GdkWindow *native = desktop->popover ? gtk_widget_get_window(desktop->popover) : NULL;
    if (!window || !native || !GDK_IS_X11_WINDOW(window)) return;
    GtkWidget *buttons[] = {desktop->previous, desktop->toggle, desktop->next};
    unsigned long bounds[12] = {0}, tab_bounds[16] = {0};
    gint root_x = 0, root_y = 0; gdk_window_get_origin(native, &root_x, &root_y);
    for (guint i = 0; i < G_N_ELEMENTS(buttons); i++) {
        /* Stack pages are nested below the popup. Translate from the actual
         * child, not an allocation local to its immediate parent, before a
         * root-space XTEST hit is published. */
        gint x = 0, y = 0;
        if (!gtk_widget_translate_coordinates(buttons[i], desktop->popover, 0, 0, &x, &y)) continue;
        bounds[i * 4] = (unsigned long)MAX(0, root_x + x);
        bounds[i * 4 + 1] = (unsigned long)MAX(0, root_y + y);
        bounds[i * 4 + 2] = gtk_widget_get_allocated_width(buttons[i]); bounds[i * 4 + 3] = gtk_widget_get_allocated_height(buttons[i]);
    }
    GList *tabs = desktop->tabs ? gtk_container_get_children(GTK_CONTAINER(desktop->tabs)) : NULL;
    guint index = 0;
    for (GList *node = tabs; node && index < 4; node = node->next, index++) {
        GtkWidget *tab = node->data; gint x = 0, y = 0;
        if (!gtk_widget_translate_coordinates(tab, desktop->popover, 0, 0, &x, &y)) continue;
        tab_bounds[index * 4] = (unsigned long)MAX(0, root_x + x);
        tab_bounds[index * 4 + 1] = (unsigned long)MAX(0, root_y + y);
        tab_bounds[index * 4 + 2] = gtk_widget_get_allocated_width(tab); tab_bounds[index * 4 + 3] = gtk_widget_get_allocated_height(tab);
    }
    g_list_free(tabs);
    Display *display = gdk_x11_display_get_xdisplay(gdk_window_get_display(window));
    XChangeProperty(display, GDK_WINDOW_XID(window), XInternAtom(display, "_OGUZDOWS_ISLAND_CONTROL_BOUNDS", False),
        XA_CARDINAL, 32, PropModeReplace, (unsigned char *)bounds, 12);
    XChangeProperty(display, GDK_WINDOW_XID(window), XInternAtom(display, "_OGUZDOWS_ISLAND_TAB_BOUNDS", False),
        XA_CARDINAL, 32, PropModeReplace, (unsigned char *)tab_bounds, 16);
    publish_active_tab(desktop);
}
static gboolean publish_controls_later(gpointer pointer) {
    Desktop *desktop = pointer;
    if (!desktop->closing && desktop->popover && gtk_widget_get_mapped(desktop->popover))
        publish_controls(desktop->popover, desktop);
    return G_SOURCE_REMOVE;
}
static void controls_mapped(GtkWidget *widget, gpointer pointer) {
    (void)widget;
    /* The popup map signal can precede child allocation. Publish again after
     * this layout pass so external hit testing never sees 1×1 buttons. */
    g_idle_add(publish_controls_later, pointer);
}
static void controls_allocated(GtkWidget *widget, GtkAllocation *allocation, gpointer pointer) {
    (void)allocation;
    if (gtk_widget_get_mapped(widget)) publish_controls(widget, pointer);
}
static void controls_unmapped(GtkWidget *widget, gpointer pointer) {
    (void)widget; Desktop *desktop = pointer;
    GdkWindow *window = desktop->island ? gtk_widget_get_window(desktop->island) : NULL;
    if (window && !gdk_window_is_destroyed(window)) {
        gdk_property_delete(window, gdk_atom_intern_static_string("_OGUZDOWS_ISLAND_CONTROL_BOUNDS"));
        gdk_property_delete(window, gdk_atom_intern_static_string("_OGUZDOWS_ISLAND_TAB_BOUNDS"));
        gdk_property_delete(window, gdk_atom_intern_static_string("_OGUZDOWS_ISLAND_ACTIVE_TAB"));
    }
}
static void position_popover(Desktop *desktop) {
    if (!desktop->island || !desktop->popover) return;
    GdkWindow *surface = gtk_widget_get_window(desktop->island);
    if (!surface || gdk_window_is_destroyed(surface)) return;
    GtkAllocation island = {0}; GtkRequisition minimum = {0}, natural = {0}; gint root_x = 0, root_y = 0;
    gtk_widget_get_allocation(desktop->island, &island);
    gtk_widget_get_preferred_size(desktop->popover, &minimum, &natural);
    gint width = MAX(minimum.width, natural.width), height = MAX(minimum.height, natural.height);
    gdk_window_get_origin(surface, &root_x, &root_y);
    gtk_window_resize(GTK_WINDOW(desktop->popover), width, height);
    gtk_window_move(GTK_WINDOW(desktop->popover), root_x + (island.width - width) / 2, root_y + island.height + 4);
}
static void hide_popover(GtkWidget *widget, gpointer pointer) {
    (void)widget; Desktop *desktop = pointer;
    if (desktop->popover && gtk_widget_get_visible(desktop->popover)) {
        /* The short-lived keyboard grab belongs only to this visible popup.
         * A popup-menu hint is not focusable on every Xfce policy, yet Escape
         * must still be a dependable local dismissal route. */
        GdkSeat *seat = gdk_display_get_default_seat(gtk_widget_get_display(desktop->popover));
        if (seat) gdk_seat_ungrab(seat);
        gtk_widget_hide(desktop->popover);
    }
}
static gboolean popover_key(GtkWidget *widget, GdkEventKey *event, gpointer pointer) {
    if (event->keyval == GDK_KEY_Escape) { hide_popover(widget, pointer); return TRUE; }
    return FALSE;
}
static gboolean popover_focus_out(GtkWidget *widget, GdkEventFocus *event, gpointer pointer) {
    (void)event; hide_popover(widget, pointer); return FALSE;
}
static void toggle_popover(GtkButton *button, gpointer pointer) {
    (void)button; Desktop *desktop = pointer;
    if (gtk_widget_get_visible(desktop->popover)) gtk_widget_hide(desktop->popover);
    else {
        /* A slim dock window cannot expose a windowless GtkPopover below its
         * 24px surface. Use a dedicated GTK popup surface so its visible media
         * controls also receive their real X pointer events. */
        position_popover(desktop); gtk_widget_show_all(desktop->popover);
        gtk_window_present(GTK_WINDOW(desktop->popover));
        GdkWindow *surface = gtk_widget_get_window(desktop->popover);
        GdkSeat *seat = gdk_display_get_default_seat(gtk_widget_get_display(desktop->popover));
        if (surface && seat) gdk_seat_grab(seat, surface, GDK_SEAT_CAPABILITY_KEYBOARD, FALSE, NULL, NULL, NULL, NULL);
    }
}
static void media_changed(gpointer pointer) {
    Desktop *desktop = pointer;
    if (desktop->closing || !desktop->title || !desktop->media) return;
    const OgMediaState *state = og_media_state(desktop->media);
    const gchar *title = *state->title ? state->title : state->available ? "Medya oynatıcısı" : "Müzik adası";
    gtk_label_set_text(GTK_LABEL(desktop->title), state->available ? title : "OğuzDows");
    gtk_label_set_text(GTK_LABEL(desktop->track), title);
    gtk_label_set_text(GTK_LABEL(desktop->artist), *state->artist ? state->artist : state->available ? state->player : "MPRIS destekleyen bir oynatıcı açın");
    gtk_widget_set_sensitive(desktop->previous, state->can_previous); gtk_widget_set_sensitive(desktop->next, state->can_next);
    gtk_widget_set_sensitive(desktop->toggle, state->can_toggle);
    gtk_button_set_image(GTK_BUTTON(desktop->toggle), gtk_image_new_from_icon_name(state->playing ? "media-playback-pause-symbolic" : "media-playback-start-symbolic", GTK_ICON_SIZE_BUTTON));
    GdkWindow *native = gtk_widget_get_window(desktop->island);
    if (native && GDK_IS_X11_WINDOW(native)) {
        Display *display = gdk_x11_display_get_xdisplay(gdk_window_get_display(native));
        XChangeProperty(display, GDK_WINDOW_XID(native), XInternAtom(display, "_OGUZDOWS_ISLAND_TRACK", False),
            XInternAtom(display, "UTF8_STRING", False), 8, PropModeReplace, (const unsigned char *)title, (gint)strlen(title));
    }
    const gchar *verb = state->playing ? "Duraklat" : "Oynat";
    gtk_widget_set_tooltip_text(desktop->toggle, verb); atk_object_set_name(gtk_widget_get_accessible(desktop->toggle), verb);
    gchar *tip = g_strdup_printf("%s%s%s\n%s · %s", title, *state->artist ? " — " : "", state->artist,
        state->playing ? "Çalıyor" : state->available ? "Duraklatıldı / durdu" : "Oynatıcı yok",
        desktop->waveform_option ? "Dalga: izinli ses çıkışı karışımı; mikrofon değil" : "Ses örnekleme kapalı");
    gtk_widget_set_tooltip_text(desktop->button, tip); atk_object_set_name(gtk_widget_get_accessible(desktop->button), tip); g_free(tip);
    layout(desktop); capture(desktop);
}
static GtkWidget *label(const gchar *text, const gchar *style) {
    GtkWidget *widget = gtk_label_new(text); gtk_label_set_xalign(GTK_LABEL(widget), 0);
    if (style) gtk_style_context_add_class(gtk_widget_get_style_context(widget), style);
    return widget;
}
/* These island details are deliberately local: CPU comes from /proc, Caps Lock
 * is the X11 keyboard indicator and sharing is an opt-in OğuzKöprü summary.
 * There is no network query, key logging, microphone capture or background
 * indexer behind this surface. */
static guint cpu_percent(Desktop *desktop) {
    gchar *contents = NULL;
    if (!g_file_get_contents("/proc/stat", &contents, NULL, NULL)) return 0;
    gchar **line = g_strsplit(contents, "\n", 2), **parts = g_strsplit(line[0], " ", -1);
    guint64 values[8] = {0}, total = 0; guint count = 0;
    for (guint i = 1; parts[i] && count < G_N_ELEMENTS(values); i++) {
        if (!*parts[i]) continue;
        gchar *end = NULL; guint64 value = g_ascii_strtoull(parts[i], &end, 10);
        if (!end || *end) { count = 0; break; }
        values[count++] = value; total += value;
    }
    g_strfreev(parts); g_strfreev(line); g_free(contents);
    if (count < 4 || total <= desktop->cpu_total) {
        desktop->cpu_total = total; desktop->cpu_idle = values[3] + (count > 4 ? values[4] : 0); return 0;
    }
    guint64 idle = values[3] + (count > 4 ? values[4] : 0), elapsed = total - desktop->cpu_total;
    guint result = elapsed ? (guint)MIN(100, ((total - desktop->cpu_total - (idle - desktop->cpu_idle)) * 100) / elapsed) : 0;
    desktop->cpu_total = total; desktop->cpu_idle = idle; return result;
}
static gboolean caps_lock(Desktop *desktop) {
    (void)desktop; GdkDisplay *gdk = gdk_display_get_default();
    if (!GDK_IS_X11_DISPLAY(gdk)) return FALSE;
    unsigned int state = 0;
    return XkbGetIndicatorState(gdk_x11_display_get_xdisplay(gdk), XkbUseCoreKbd, &state) && (state & 1);
}
static void bridge_summary(Desktop *desktop) {
    gchar *path = g_build_filename(g_get_user_state_dir(), "oguzdows/bridge-island.json", NULL);
    JsonParser *parser; JsonObject *object = read_object(path, &parser); g_free(path);
    JsonNode *active = object ? json_object_get_member(object, "active") : NULL;
    JsonNode *progress = object ? json_object_get_member(object, "progress") : NULL;
    guint count = active && JSON_NODE_HOLDS_VALUE(active) && json_node_get_value_type(active) == G_TYPE_INT64
        ? (guint)CLAMP(json_node_get_int(active), 0, 8) : 0;
    double percent = 0;
    if (progress && JSON_NODE_HOLDS_VALUE(progress) && json_node_get_value_type(progress) == G_TYPE_DOUBLE)
        percent = CLAMP(json_node_get_double(progress), 0, 1);
    else if (progress && JSON_NODE_HOLDS_VALUE(progress) && json_node_get_value_type(progress) == G_TYPE_INT64)
        percent = CLAMP(json_node_get_int(progress), 0, 1);
    gchar *text = count ? g_strdup_printf("%u etkin aktarım · %u%%", count, (guint)round(percent * 100))
                        : g_strdup("Paylaşım beklemede · yalnız yerel ağ");
    gtk_label_set_text(GTK_LABEL(desktop->bridge), text); g_free(text); g_object_unref(parser);
}
static void launch_bridge(GtkButton *button, gpointer pointer) {
    (void)button; Desktop *desktop = pointer; GError *error = NULL;
    gchar *argv[] = {"/usr/local/bin/oguzdows-bridge", NULL};
    if (!g_spawn_async(NULL, argv, NULL, G_SPAWN_DEFAULT, NULL, NULL, NULL, &error)) {
        gtk_label_set_text(GTK_LABEL(desktop->bridge), "OğuzKöprü başlatılamadı"); g_clear_error(&error);
    }
}
static void timer_clicked(GtkButton *button, gpointer pointer) {
    Desktop *desktop = pointer; guint slot = GPOINTER_TO_UINT(g_object_get_data(G_OBJECT(button), "timer-slot"));
    static const guint seconds[] = {60, 5 * 60, 10 * 60, 25 * 60, 45 * 60, 60 * 60};
    if (!slot || slot > G_N_ELEMENTS(seconds)) return;
    guint index = slot - 1; gint64 now = g_get_monotonic_time();
    gboolean cancel = desktop->timer_active == slot && desktop->timer_ends[index] > now;
    /* This is one deliberate focus timer, not six hidden concurrent alarms.
     * Selecting another duration replaces the prior countdown predictably. */
    memset(desktop->timer_ends, 0, sizeof(desktop->timer_ends));
    desktop->timer_active = 0; desktop->timer_notice_until = 0;
    if (!cancel) {
        desktop->timer_ends[index] = now + (gint64)seconds[index] * G_USEC_PER_SEC;
        desktop->timer_active = slot;
    }
}
static void screenshot_notice(Desktop *desktop, gint64 now) {
    gchar *path = g_build_filename(g_get_user_state_dir(), "oguzdows/screenshot-launch.json", NULL);
    JsonParser *parser; JsonObject *object = read_object(path, &parser); g_free(path);
    JsonNode *created = object ? json_object_get_member(object, "created") : NULL;
    if (created && JSON_NODE_HOLDS_VALUE(created) && json_node_get_value_type(created) == G_TYPE_INT64) {
        gint64 stamp = json_node_get_int(created), wall = g_get_real_time() / 1000;
        if (stamp != desktop->screenshot_stamp && stamp <= wall && wall - stamp < 8000) {
            desktop->screenshot_stamp = stamp; desktop->screenshot_notice_until = now + 3 * G_USEC_PER_SEC;
            gtk_label_set_text(GTK_LABEL(desktop->shot_hud_label), "Ekran yakalama penceresi açıldı");
            og_ui_feedback();
        }
    }
    g_object_unref(parser);
}
static gboolean update_status(gpointer pointer) {
    Desktop *desktop = pointer;
    if (desktop->closing || !desktop->island_option || !desktop->island_mode) return G_SOURCE_REMOVE;
    gint64 now = g_get_monotonic_time(); guint cpu = cpu_percent(desktop);
    gchar *cpu_text = g_strdup_printf("CPU · %u%%", cpu); gtk_label_set_text(GTK_LABEL(desktop->cpu), cpu_text); g_free(cpu_text);

    gboolean caps_now = caps_lock(desktop);
    if (desktop->caps_known && caps_now != desktop->caps_on) {
        desktop->caps_notice_until = now + 3 * G_USEC_PER_SEC;
        gtk_label_set_text(GTK_LABEL(desktop->caps_notice), caps_now ? "Caps Lock açıldı" : "Caps Lock kapandı");
        gtk_label_set_text(GTK_LABEL(desktop->caps_hud_label), caps_now ? "Caps Lock açıldı" : "Caps Lock kapandı");
        /* ui.c honours the explicit feedback preference and silently skips
         * playback when PulseAudio/PipeWire is unavailable. */
        og_ui_feedback();
    }
    desktop->caps_on = caps_now; desktop->caps_known = TRUE;
    gtk_label_set_text(GTK_LABEL(desktop->caps), desktop->caps_on ? "Caps Lock · açık" : "Caps Lock · kapalı");
    GtkStyleContext *caps = gtk_widget_get_style_context(desktop->caps);
    GtkStyleContext *caps_notice = gtk_widget_get_style_context(desktop->caps_notice);
    gtk_style_context_remove_class(caps_notice, "caps-notice-on");
    gtk_style_context_remove_class(caps_notice, "caps-notice-off");
    if (desktop->caps_on) {
        gtk_style_context_add_class(caps, "caps-on");
        gtk_style_context_add_class(caps_notice, "caps-notice-on");
    } else {
        gtk_style_context_remove_class(caps, "caps-on");
        gtk_style_context_add_class(caps_notice, "caps-notice-off");
    }

    bridge_summary(desktop); screenshot_notice(desktop, now);
    guint remaining = 0;
    if (desktop->timer_active) {
        guint index = desktop->timer_active - 1;
        if (desktop->timer_ends[index] <= now) {
            desktop->timer_active = 0; desktop->timer_ends[index] = 0;
            desktop->timer_notice_until = now + 6 * G_USEC_PER_SEC;
            gtk_label_set_text(GTK_LABEL(desktop->timer_alert), "Süre bitti · odak zamanlayıcısı tamamlandı");
            /* A short system bell is bounded to this one explicit timer event;
             * it is not a recorder, a looping alarm, or a background worker. */
            gdk_display_beep(gdk_display_get_default());
        } else remaining = (guint)((desktop->timer_ends[index] - now + G_USEC_PER_SEC - 1) / G_USEC_PER_SEC);
    }
    for (guint i = 0; i < G_N_ELEMENTS(desktop->timer_labels); i++) {
        guint left = desktop->timer_ends[i] > now ? (guint)((desktop->timer_ends[i] - now + G_USEC_PER_SEC - 1) / G_USEC_PER_SEC) : 0;
        gchar *value = left ? g_strdup_printf("%u:%02u", left / 60, left % 60) : NULL;
        gtk_label_set_text(GTK_LABEL(desktop->timer_labels[i]), value ? value : "Başlat"); g_free(value);
        GtkStyleContext *context = gtk_widget_get_style_context(desktop->timer_buttons[i]);
        if (desktop->timer_active == i + 1 && left) gtk_style_context_add_class(context, "timer-running"); else gtk_style_context_remove_class(context, "timer-running");
    }

    guint animation = desktop->motion && og_ui_motion_enabled() ? 260 : 0;
    gtk_revealer_set_transition_duration(GTK_REVEALER(desktop->shot_revealer), animation);
    gtk_revealer_set_transition_duration(GTK_REVEALER(desktop->timer_revealer), animation);
    gtk_revealer_set_transition_duration(GTK_REVEALER(desktop->caps_revealer), animation);
    gtk_revealer_set_reveal_child(GTK_REVEALER(desktop->shot_revealer), desktop->screenshot_notice_until > now);
    gtk_revealer_set_reveal_child(GTK_REVEALER(desktop->timer_revealer), desktop->timer_notice_until > now);
    gtk_revealer_set_reveal_child(GTK_REVEALER(desktop->caps_revealer), desktop->caps_notice_until > now);
    refresh_huds(desktop, now);
    /* The compact capsule deliberately never exposes CPU. CPU remains useful,
     * but is opt-in inside the Sistem tab when the user opens the island. */
    if (desktop->screenshot_notice_until > now) {
        gtk_label_set_text(GTK_LABEL(desktop->island_mode), "Ekran aracı açıldı");
    } else if (desktop->timer_notice_until > now) {
        gtk_label_set_text(GTK_LABEL(desktop->island_mode), "Süre bitti · uyarı");
    } else if (desktop->caps_notice_until > now) {
        gtk_label_set_text(GTK_LABEL(desktop->island_mode), desktop->caps_on ? "Caps Lock açıldı" : "Caps Lock kapandı");
    } else if (remaining) {
        gchar *text = g_strdup_printf("Odak · %u:%02u", remaining / 60, remaining % 60);
        gtk_label_set_text(GTK_LABEL(desktop->island_mode), text); g_free(text);
    } else {
        gtk_label_set_text(GTK_LABEL(desktop->island_mode), "Denetimler");
    }
    return G_SOURCE_CONTINUE;
}
static gboolean update_time(gpointer pointer) {
    Desktop *desktop = pointer;
    if (desktop->closing || !desktop->cards_option) return G_SOURCE_REMOVE;
    GDateTime *now = g_date_time_new_now_local();
    gchar *date = g_date_time_format(now, "%A, %B %Y"), *day = g_date_time_format(now, "%e");
    gtk_label_set_text(GTK_LABEL(desktop->date), date); gtk_label_set_text(GTK_LABEL(desktop->day), g_strstrip(day));
    guint year, month, selected; gtk_calendar_get_date(GTK_CALENDAR(desktop->calendar), &year, &month, &selected);
    (void)selected;
    if (year != (guint)g_date_time_get_year(now) || month != (guint)g_date_time_get_month(now) - 1)
        gtk_calendar_select_month(GTK_CALENDAR(desktop->calendar), g_date_time_get_month(now) - 1, g_date_time_get_year(now));
    gtk_calendar_select_day(GTK_CALENDAR(desktop->calendar), g_date_time_get_day_of_month(now));
    for (guint i = 0; i < G_N_ELEMENTS(zones); i++) {
        GTimeZone *zone = g_time_zone_new_identifier(zones[i]); GDateTime *there = g_date_time_to_timezone(now, zone);
        gchar *time = g_date_time_format(there, "%H:%M"); gtk_label_set_text(GTK_LABEL(desktop->clocks[i]), time);
        g_free(time); g_date_time_unref(there); g_time_zone_unref(zone);
    }
    g_free(date); g_free(day); g_date_time_unref(now); return G_SOURCE_CONTINUE;
}
static void style_window(GtkWidget *window, const gchar *name) {
    gtk_widget_set_name(window, name); gtk_window_set_decorated(GTK_WINDOW(window), FALSE);
    gtk_window_set_resizable(GTK_WINDOW(window), FALSE); gtk_window_set_skip_taskbar_hint(GTK_WINDOW(window), TRUE);
    gtk_window_set_skip_pager_hint(GTK_WINDOW(window), TRUE); gtk_window_set_focus_on_map(GTK_WINDOW(window), FALSE);
    GdkVisual *visual = gdk_screen_get_rgba_visual(gtk_widget_get_screen(window));
    if (visual) gtk_widget_set_visual(window, visual);
    og_ui_setup(window);
}
static void place_hud(GtkWidget *widget, gboolean screenshot) {
    if (!widget) return;
    GdkDisplay *display = gtk_widget_get_display(widget); GdkMonitor *monitor = gdk_display_get_primary_monitor(display);
    if (!monitor && gdk_display_get_n_monitors(display)) monitor = gdk_display_get_monitor(display, 0);
    if (!monitor) return;
    GdkRectangle area; gdk_monitor_get_workarea(monitor, &area);
    /* A hidden GtkRevealer may report its collapsed size. Position from its
     * actual child so the first edge animation never flashes at 1×1 pixels. */
    GtkWidget *revealer = gtk_bin_get_child(GTK_BIN(widget));
    GtkWidget *content = revealer && GTK_IS_BIN(revealer) ? gtk_bin_get_child(GTK_BIN(revealer)) : widget;
    GtkRequisition minimum, natural; gtk_widget_get_preferred_size(content, &minimum, &natural);
    gint width = MAX(minimum.width, natural.width), height = MAX(minimum.height, natural.height);
    gtk_window_resize(GTK_WINDOW(widget), width, height);
    gint x = screenshot ? area.x + area.width - width - 24 : area.x + (area.width - width) / 2;
    gint y = screenshot ? area.y + area.height - height - 24 : area.y + 40;
    gtk_window_move(GTK_WINDOW(widget), x, y);
}
static void refresh_huds(Desktop *desktop, gint64 now) {
    gboolean surface = desktop->visible;
    guint duration = desktop->motion && og_ui_motion_enabled() ? 220 : 0;
    if (desktop->caps_hud && surface && desktop->caps_notice_until > now) {
        gtk_revealer_set_transition_duration(GTK_REVEALER(desktop->caps_hud_revealer), duration);
        gtk_widget_show_all(desktop->caps_hud); place_hud(desktop->caps_hud, FALSE);
        gtk_revealer_set_reveal_child(GTK_REVEALER(desktop->caps_hud_revealer), TRUE);
    } else if (desktop->caps_hud) {
        gtk_revealer_set_reveal_child(GTK_REVEALER(desktop->caps_hud_revealer), FALSE); gtk_widget_hide(desktop->caps_hud);
    }
    if (desktop->shot_hud && surface && desktop->screenshot_notice_until > now) {
        gtk_revealer_set_transition_duration(GTK_REVEALER(desktop->shot_hud_revealer), duration);
        gtk_widget_show_all(desktop->shot_hud); place_hud(desktop->shot_hud, TRUE);
        gtk_revealer_set_reveal_child(GTK_REVEALER(desktop->shot_hud_revealer), TRUE);
    } else if (desktop->shot_hud) {
        gtk_revealer_set_reveal_child(GTK_REVEALER(desktop->shot_hud_revealer), FALSE); gtk_widget_hide(desktop->shot_hud);
    }
}
static void island_allocated(GtkWidget *widget, GtkAllocation *allocation, gpointer pointer) {
    Desktop *desktop = pointer;
    if (desktop->closing || !desktop->visible || allocation->width <= 0) return;
    GdkDisplay *display = gtk_widget_get_display(widget);
    GdkMonitor *monitor = gdk_display_get_primary_monitor(display);
    if (!monitor && gdk_display_get_n_monitors(display)) monitor = gdk_display_get_monitor(display, 0);
    if (!monitor) return;
    GdkRectangle geometry; gdk_monitor_get_geometry(monitor, &geometry);
    /* GTK applies CSS minimums after mapping. Centre again from the definitive
     * allocation so the X11 client bounds, not merely its request, stay true. */
    gtk_window_move(GTK_WINDOW(widget), geometry.x + (geometry.width - allocation->width) / 2, geometry.y + 3);
}
static void destroyed(GtkWidget *widget, gpointer pointer) {
    Desktop *desktop = pointer;
    if (widget == desktop->popover) { desktop->popover = NULL; return; }
    if (widget == desktop->caps_hud) { desktop->caps_hud = NULL; return; }
    if (widget == desktop->shot_hud) { desktop->shot_hud = NULL; return; }
    if (widget == desktop->island) desktop->island = NULL;
    if (widget == desktop->cards) desktop->cards = NULL;
    desktop->closing = TRUE; g_application_quit(G_APPLICATION(desktop->app));
}
static void make_windows(Desktop *desktop) {
    desktop->island = gtk_application_window_new(desktop->app); style_window(desktop->island, "oguzdows-music-island");
    gtk_window_set_title(GTK_WINDOW(desktop->island), "OğuzDows · Müzik adası");
    gtk_window_set_type_hint(GTK_WINDOW(desktop->island), GDK_WINDOW_TYPE_HINT_DOCK);
    gtk_window_set_keep_above(GTK_WINDOW(desktop->island), TRUE);
    desktop->button = gtk_button_new(); GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    GtkWidget *icon = gtk_image_new_from_icon_name("audio-x-generic-symbolic", GTK_ICON_SIZE_MENU);
    desktop->title = label("OğuzDows", NULL); gtk_label_set_ellipsize(GTK_LABEL(desktop->title), PANGO_ELLIPSIZE_END);
    desktop->island_mode = label("Denetimler", "island-mode"); gtk_label_set_ellipsize(GTK_LABEL(desktop->island_mode), PANGO_ELLIPSIZE_END);
    desktop->wave = gtk_drawing_area_new(); gtk_widget_set_size_request(desktop->wave, 40, 18);
    gtk_box_pack_start(GTK_BOX(row), icon, FALSE, FALSE, 0); gtk_box_pack_start(GTK_BOX(row), desktop->title, TRUE, TRUE, 0);
    gtk_box_pack_end(GTK_BOX(row), desktop->wave, FALSE, FALSE, 0); gtk_box_pack_end(GTK_BOX(row), desktop->island_mode, FALSE, FALSE, 0);
    gtk_container_add(GTK_CONTAINER(desktop->button), row);
    gtk_container_add(GTK_CONTAINER(desktop->island), desktop->button);
    g_signal_connect_after(desktop->island, "size-allocate", G_CALLBACK(island_allocated), desktop);
    g_signal_connect(desktop->wave, "draw", G_CALLBACK(draw_wave), desktop);
    /* Short, non-focusable desktop feedback surfaces. They do not capture a
     * screen image: the screenshot message truthfully says only that Xfce's
     * save/copy dialog opened. The thumbnail is an original neutral glyph. */
    desktop->caps_hud = gtk_window_new(GTK_WINDOW_POPUP); style_window(desktop->caps_hud, "oguzdows-caps-hud");
    gtk_window_set_type_hint(GTK_WINDOW(desktop->caps_hud), GDK_WINDOW_TYPE_HINT_NOTIFICATION);
    gtk_window_set_keep_above(GTK_WINDOW(desktop->caps_hud), TRUE); gtk_window_set_accept_focus(GTK_WINDOW(desktop->caps_hud), FALSE);
    GtkWidget *caps_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 9); gtk_container_set_border_width(GTK_CONTAINER(caps_box), 10);
    gtk_style_context_add_class(gtk_widget_get_style_context(caps_box), "desktop-hud");
    GtkWidget *caps_icon = gtk_image_new_from_icon_name("input-keyboard-symbolic", GTK_ICON_SIZE_BUTTON);
    desktop->caps_hud_label = label("Caps Lock", "desktop-hud-title");
    gtk_box_pack_start(GTK_BOX(caps_box), caps_icon, FALSE, FALSE, 0); gtk_box_pack_start(GTK_BOX(caps_box), desktop->caps_hud_label, FALSE, FALSE, 0);
    desktop->caps_hud_revealer = gtk_revealer_new(); gtk_revealer_set_transition_type(GTK_REVEALER(desktop->caps_hud_revealer), GTK_REVEALER_TRANSITION_TYPE_SLIDE_DOWN);
    gtk_revealer_set_reveal_child(GTK_REVEALER(desktop->caps_hud_revealer), FALSE); gtk_container_add(GTK_CONTAINER(desktop->caps_hud_revealer), caps_box);
    gtk_container_add(GTK_CONTAINER(desktop->caps_hud), desktop->caps_hud_revealer); g_signal_connect(desktop->caps_hud, "destroy", G_CALLBACK(destroyed), desktop);
    desktop->shot_hud = gtk_window_new(GTK_WINDOW_POPUP); style_window(desktop->shot_hud, "oguzdows-screenshot-hud");
    gtk_window_set_type_hint(GTK_WINDOW(desktop->shot_hud), GDK_WINDOW_TYPE_HINT_NOTIFICATION);
    gtk_window_set_keep_above(GTK_WINDOW(desktop->shot_hud), TRUE); gtk_window_set_accept_focus(GTK_WINDOW(desktop->shot_hud), FALSE);
    GtkWidget *shot_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10); gtk_container_set_border_width(GTK_CONTAINER(shot_box), 10);
    gtk_style_context_add_class(gtk_widget_get_style_context(shot_box), "screenshot-hud");
    GtkWidget *thumbnail = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0); gtk_widget_set_size_request(thumbnail, 54, 38);
    gtk_style_context_add_class(gtk_widget_get_style_context(thumbnail), "screenshot-thumbnail");
    GtkWidget *shot_icon = gtk_image_new_from_icon_name("camera-photo-symbolic", GTK_ICON_SIZE_MENU);
    gtk_widget_set_halign(shot_icon, GTK_ALIGN_CENTER); gtk_widget_set_valign(shot_icon, GTK_ALIGN_CENTER); gtk_box_pack_start(GTK_BOX(thumbnail), shot_icon, TRUE, TRUE, 0);
    desktop->shot_hud_label = label("Ekran yakalama penceresi açıldı", "desktop-hud-title");
    gtk_box_pack_start(GTK_BOX(shot_box), thumbnail, FALSE, FALSE, 0); gtk_box_pack_start(GTK_BOX(shot_box), desktop->shot_hud_label, FALSE, FALSE, 0);
    desktop->shot_hud_revealer = gtk_revealer_new(); gtk_revealer_set_transition_type(GTK_REVEALER(desktop->shot_hud_revealer), GTK_REVEALER_TRANSITION_TYPE_SLIDE_LEFT);
    gtk_revealer_set_reveal_child(GTK_REVEALER(desktop->shot_hud_revealer), FALSE); gtk_container_add(GTK_CONTAINER(desktop->shot_hud_revealer), shot_box);
    gtk_container_add(GTK_CONTAINER(desktop->shot_hud), desktop->shot_hud_revealer); g_signal_connect(desktop->shot_hud, "destroy", G_CALLBACK(destroyed), desktop);
    desktop->popover = gtk_window_new(GTK_WINDOW_POPUP); style_window(desktop->popover, "oguzdows-music-popover");
    gtk_window_set_type_hint(GTK_WINDOW(desktop->popover), GDK_WINDOW_TYPE_HINT_POPUP_MENU);
    gtk_window_set_transient_for(GTK_WINDOW(desktop->popover), GTK_WINDOW(desktop->island));
    gtk_window_set_keep_above(GTK_WINDOW(desktop->popover), TRUE);
    /* The capsule stays compact. Opening it exposes independent local pages,
     * so CPU is useful without being permanently imposed on the desktop. */
    gtk_window_set_accept_focus(GTK_WINDOW(desktop->popover), TRUE);
    gtk_window_set_focus_on_map(GTK_WINDOW(desktop->popover), TRUE);
    GtkWidget *body = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8); gtk_container_set_border_width(GTK_CONTAINER(body), 16);
    GtkWidget *header = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_box_pack_start(GTK_BOX(header), label("OĞUZDOWS ADA", "island-section"), TRUE, TRUE, 0);
    GtkWidget *close = gtk_button_new_with_label("Kapat");
    gtk_style_context_add_class(gtk_widget_get_style_context(close), "island-close");
    gtk_widget_set_tooltip_text(close, "Adayı kapat · Esc ile de kapatılır");
    atk_object_set_name(gtk_widget_get_accessible(close), "Adayı kapat");
    gtk_box_pack_end(GTK_BOX(header), close, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(body), header, FALSE, FALSE, 0);

    desktop->tabs = gtk_stack_switcher_new(); desktop->stack = gtk_stack_new();
    gtk_style_context_add_class(gtk_widget_get_style_context(desktop->tabs), "island-tabs");
    gtk_stack_switcher_set_stack(GTK_STACK_SWITCHER(desktop->tabs), GTK_STACK(desktop->stack));
    gtk_stack_set_transition_type(GTK_STACK(desktop->stack), GTK_STACK_TRANSITION_TYPE_SLIDE_LEFT_RIGHT);
    gtk_stack_set_transition_duration(GTK_STACK(desktop->stack), desktop->motion && og_ui_motion_enabled() ? 180 : 0);
    gtk_box_pack_start(GTK_BOX(body), desktop->tabs, FALSE, FALSE, 0);

    GtkWidget *player = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    desktop->track = label("Müzik adası", "island-track"); desktop->artist = label("Oynatıcı bekleniyor", "card-muted");
    for (guint i = 0; i < 2; i++) {
        GtkWidget *text = i ? desktop->artist : desktop->track;
        gtk_label_set_max_width_chars(GTK_LABEL(text), 32); gtk_label_set_ellipsize(GTK_LABEL(text), PANGO_ELLIPSIZE_END);
        gtk_box_pack_start(GTK_BOX(player), text, FALSE, FALSE, 0);
    }
    row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12); gtk_widget_set_halign(row, GTK_ALIGN_CENTER);
    desktop->previous = media_button(desktop, "media-skip-backward-symbolic", "Önceki parça", "Previous");
    desktop->toggle = media_button(desktop, "media-playback-start-symbolic", "Oynat", "PlayPause");
    desktop->next = media_button(desktop, "media-skip-forward-symbolic", "Sonraki parça", "Next");
    gtk_box_pack_start(GTK_BOX(row), desktop->previous, FALSE, FALSE, 0); gtk_box_pack_start(GTK_BOX(row), desktop->toggle, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(row), desktop->next, FALSE, FALSE, 0); gtk_box_pack_start(GTK_BOX(player), row, FALSE, FALSE, 4);
    desktop->sample_status = label("Ses örnekleme kapalı", "card-muted");
    gtk_label_set_line_wrap(GTK_LABEL(desktop->sample_status), TRUE);
    gtk_label_set_max_width_chars(GTK_LABEL(desktop->sample_status), 36);
    gtk_box_pack_start(GTK_BOX(player), desktop->sample_status, FALSE, FALSE, 0);
    gtk_stack_add_titled(GTK_STACK(desktop->stack), player, "player", "Oynatıcı");

    GtkWidget *system = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_box_pack_start(GTK_BOX(system), label("SİSTEM DURUMU", "island-section"), FALSE, FALSE, 0);
    GtkWidget *signals = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_style_context_add_class(gtk_widget_get_style_context(signals), "island-signals");
    desktop->cpu = label("CPU · ölçülüyor", "island-signal"); desktop->caps = label("Caps Lock · kapalı", "island-signal");
    gtk_box_pack_start(GTK_BOX(signals), desktop->cpu, TRUE, TRUE, 0); gtk_box_pack_start(GTK_BOX(signals), desktop->caps, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(system), signals, FALSE, FALSE, 0);
    desktop->caps_notice = label("Caps Lock durumu", "caps-notice");
    desktop->caps_revealer = gtk_revealer_new(); gtk_revealer_set_transition_type(GTK_REVEALER(desktop->caps_revealer), GTK_REVEALER_TRANSITION_TYPE_SLIDE_DOWN);
    gtk_revealer_set_reveal_child(GTK_REVEALER(desktop->caps_revealer), FALSE); gtk_container_add(GTK_CONTAINER(desktop->caps_revealer), desktop->caps_notice);
    gtk_box_pack_start(GTK_BOX(system), desktop->caps_revealer, FALSE, FALSE, 0);
    desktop->shot = label("Ekran yakalama aracı açıldı · kaydetmeyi sen onaylarsın", "island-shot");
    gtk_label_set_line_wrap(GTK_LABEL(desktop->shot), TRUE);
    desktop->shot_revealer = gtk_revealer_new(); gtk_revealer_set_transition_type(GTK_REVEALER(desktop->shot_revealer), GTK_REVEALER_TRANSITION_TYPE_SLIDE_DOWN);
    gtk_revealer_set_reveal_child(GTK_REVEALER(desktop->shot_revealer), FALSE); gtk_container_add(GTK_CONTAINER(desktop->shot_revealer), desktop->shot);
    gtk_box_pack_start(GTK_BOX(system), desktop->shot_revealer, FALSE, FALSE, 0);
    gtk_stack_add_titled(GTK_STACK(desktop->stack), system, "system", "Sistem");

    GtkWidget *focus = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    desktop->timer_alert = label("Süre bitti · odak zamanlayıcısı tamamlandı", "timer-alert");
    gtk_label_set_line_wrap(GTK_LABEL(desktop->timer_alert), TRUE);
    desktop->timer_revealer = gtk_revealer_new(); gtk_revealer_set_transition_type(GTK_REVEALER(desktop->timer_revealer), GTK_REVEALER_TRANSITION_TYPE_SLIDE_DOWN);
    gtk_revealer_set_reveal_child(GTK_REVEALER(desktop->timer_revealer), FALSE); gtk_container_add(GTK_CONTAINER(desktop->timer_revealer), desktop->timer_alert);
    gtk_box_pack_start(GTK_BOX(focus), desktop->timer_revealer, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(focus), label("ALTILI ODAK SAYACI", "island-section"), FALSE, FALSE, 2);
    GtkWidget *timers = gtk_grid_new(); gtk_grid_set_row_spacing(GTK_GRID(timers), 6); gtk_grid_set_column_spacing(GTK_GRID(timers), 6);
    static const gchar *timer_names[] = {"1 dk", "5 dk", "10 dk", "25 dk", "45 dk", "60 dk"};
    for (guint i = 0; i < G_N_ELEMENTS(timer_names); i++) {
        GtkWidget *button = gtk_button_new(), *inside = gtk_box_new(GTK_ORIENTATION_VERTICAL, 1);
        gtk_style_context_add_class(gtk_widget_get_style_context(button), "island-timer");
        gtk_box_pack_start(GTK_BOX(inside), label(timer_names[i], "timer-name"), FALSE, FALSE, 0);
        desktop->timer_labels[i] = label("Başlat", "timer-value"); gtk_box_pack_start(GTK_BOX(inside), desktop->timer_labels[i], FALSE, FALSE, 0);
        gtk_container_add(GTK_CONTAINER(button), inside); gtk_widget_set_tooltip_text(button, "Tek odak sayacını başlat veya iptal et");
        atk_object_set_name(gtk_widget_get_accessible(button), timer_names[i]); g_object_set_data(G_OBJECT(button), "timer-slot", GUINT_TO_POINTER(i + 1));
        g_signal_connect(button, "clicked", G_CALLBACK(timer_clicked), desktop); desktop->timer_buttons[i] = button;
        gtk_grid_attach(GTK_GRID(timers), button, i % 3, i / 3, 1, 1);
    }
    gtk_box_pack_start(GTK_BOX(focus), timers, FALSE, FALSE, 0);
    gtk_stack_add_titled(GTK_STACK(desktop->stack), focus, "focus", "Odak");

    GtkWidget *share = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4); gtk_style_context_add_class(gtk_widget_get_style_context(share), "island-bridge");
    gtk_box_pack_start(GTK_BOX(share), label("OĞUZKÖPRÜ · YEREL PAYLAŞIM", "island-section"), FALSE, FALSE, 0);
    desktop->bridge = label("Paylaşım beklemede · yalnız yerel ağ", "card-muted"); gtk_box_pack_start(GTK_BOX(share), desktop->bridge, FALSE, FALSE, 0);
    GtkWidget *bridge_open = gtk_button_new_with_label("Aktarımları yönet"); gtk_widget_set_tooltip_text(bridge_open, "OğuzKöprü'yü aç");
    gtk_box_pack_start(GTK_BOX(share), bridge_open, FALSE, FALSE, 0); g_signal_connect(bridge_open, "clicked", G_CALLBACK(launch_bridge), desktop);
    gtk_stack_add_titled(GTK_STACK(desktop->stack), share, "share", "Paylaş");

    gtk_box_pack_start(GTK_BOX(body), desktop->stack, FALSE, FALSE, 0);
    gtk_container_add(GTK_CONTAINER(desktop->popover), body); gtk_widget_show_all(body);
    g_signal_connect(desktop->stack, "notify::visible-child-name", G_CALLBACK(active_tab_changed), desktop);
    g_signal_connect(close, "clicked", G_CALLBACK(hide_popover), desktop);
    g_signal_connect(desktop->popover, "destroy", G_CALLBACK(destroyed), desktop);
    g_signal_connect(desktop->popover, "map", G_CALLBACK(controls_mapped), desktop);
    g_signal_connect(desktop->popover, "unmap", G_CALLBACK(controls_unmapped), desktop);
    g_signal_connect(desktop->popover, "key-press-event", G_CALLBACK(popover_key), desktop);
    g_signal_connect(desktop->popover, "focus-out-event", G_CALLBACK(popover_focus_out), desktop);
    g_signal_connect_after(desktop->popover, "size-allocate", G_CALLBACK(controls_allocated), desktop);
    g_signal_connect(desktop->island, "destroy", G_CALLBACK(destroyed), desktop);
    g_signal_connect(desktop->button, "clicked", G_CALLBACK(toggle_popover), desktop);
    desktop->cards = gtk_application_window_new(desktop->app); style_window(desktop->cards, "oguzdows-desktop-cards");
    gtk_window_set_title(GTK_WINDOW(desktop->cards), "OğuzDows · Masaüstü kartları");
    gtk_window_set_type_hint(GTK_WINDOW(desktop->cards), GDK_WINDOW_TYPE_HINT_DESKTOP);
    gtk_window_set_keep_below(GTK_WINDOW(desktop->cards), TRUE);
    g_signal_connect(desktop->cards, "destroy", G_CALLBACK(destroyed), desktop);
    /* Read-only cards never take keyboard focus from an application. */
    gtk_window_set_accept_focus(GTK_WINDOW(desktop->cards), FALSE);
    GtkWidget *column = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10); gtk_container_add(GTK_CONTAINER(desktop->cards), column);
    GtkWidget *today = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
    gtk_style_context_add_class(gtk_widget_get_style_context(today), "desktop-card");
    gtk_box_pack_start(GTK_BOX(today), label("BUGÜN", "card-eyebrow"), FALSE, FALSE, 0);
    desktop->day = label("", "card-day"); desktop->date = label("", "card-muted");
    gtk_box_pack_start(GTK_BOX(today), desktop->day, FALSE, FALSE, 0); gtk_box_pack_start(GTK_BOX(today), desktop->date, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(column), today, FALSE, FALSE, 0);
    GtkWidget *world = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    gtk_style_context_add_class(gtk_widget_get_style_context(world), "desktop-card");
    gtk_box_pack_start(GTK_BOX(world), label("DÜNYA SAATLERİ", "card-eyebrow"), FALSE, FALSE, 0);
    row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12); gtk_box_set_homogeneous(GTK_BOX(row), TRUE);
    for (guint i = 0; i < G_N_ELEMENTS(zones); i++) {
        GtkWidget *city = gtk_box_new(GTK_ORIENTATION_VERTICAL, 5);
        desktop->clocks[i] = label("", "card-time"); gtk_box_pack_start(GTK_BOX(city), desktop->clocks[i], FALSE, FALSE, 0);
        gtk_box_pack_start(GTK_BOX(city), label(cities[i], "card-muted"), FALSE, FALSE, 0);
        gtk_box_pack_start(GTK_BOX(row), city, TRUE, TRUE, 0);
    }
    gtk_box_pack_start(GTK_BOX(world), row, FALSE, FALSE, 0); gtk_box_pack_start(GTK_BOX(column), world, FALSE, FALSE, 0);
    desktop->calendar = gtk_calendar_new();
    gtk_calendar_set_display_options(GTK_CALENDAR(desktop->calendar), GTK_CALENDAR_SHOW_HEADING | GTK_CALENDAR_SHOW_DAY_NAMES);
    gtk_widget_set_can_focus(desktop->calendar, FALSE);
    gtk_style_context_add_class(gtk_widget_get_style_context(desktop->calendar), "desktop-card");
    gtk_box_pack_start(GTK_BOX(column), desktop->calendar, FALSE, FALSE, 0);
    GtkCssProvider *css = gtk_css_provider_new();
    if (gtk_css_provider_load_from_path(css, OGUZDOWS_MAC_DESKTOP_CSS, NULL))
        gtk_style_context_add_provider_for_screen(gdk_screen_get_default(), GTK_STYLE_PROVIDER(css), GTK_STYLE_PROVIDER_PRIORITY_APPLICATION + 2);
    g_object_unref(css);
}
static gboolean read_bounds(GdkDisplay *gdk, Window xid, unsigned long bounds[4]) {
    Display *display = gdk_x11_display_get_xdisplay(gdk); Atom actual; int format; unsigned long count, extra; unsigned char *data = NULL;
    gdk_x11_display_error_trap_push(gdk);
    int result = XGetWindowProperty(display, xid, XInternAtom(display, "_OGUZDOWS_MAC_ACTIVE_BOUNDS", False), 0, 4, False,
        XA_CARDINAL, &actual, &format, &count, &extra, &data);
    int error = gdk_x11_display_error_trap_pop(gdk);
    gboolean valid = !error && result == Success && actual == XA_CARDINAL && format == 32 && count == 4 && !extra && data;
    if (valid) memcpy(bounds, data, 4 * sizeof(unsigned long));
    if (data) XFree(data);
    return valid;
}
static gboolean layout_later(gpointer pointer) {
    Desktop *desktop = pointer; desktop->layout_idle = 0;
    if (!desktop->closing) layout(desktop);
    return G_SOURCE_REMOVE;
}
static GdkFilterReturn property_event(GdkXEvent *event, GdkEvent *unused, gpointer pointer) {
    (void)unused; Desktop *desktop = pointer; XEvent *xevent = event;
    if (!desktop->closing && xevent->type == PropertyNotify && xevent->xproperty.atom == XInternAtom(xevent->xproperty.display, "_OGUZDOWS_MAC_ACTIVE_BOUNDS", False)
            && !desktop->layout_idle) desktop->layout_idle = g_idle_add(layout_later, desktop);
    return GDK_FILTER_CONTINUE;
}
static void watch_panel(Desktop *desktop, Window xid) {
    GdkDisplay *display = gdk_display_get_default();
    for (guint i = 0; i < desktop->panels->len; i++)
        if (GDK_WINDOW_XID(g_ptr_array_index(desktop->panels, i)) == xid) return;
    if (desktop->panels->len >= 8) return;
    GdkWindow *window = gdk_x11_window_foreign_new_for_display(display, xid);
    if (window) {
        gdk_window_set_events(window, gdk_window_get_events(window) | GDK_PROPERTY_CHANGE_MASK);
        g_ptr_array_add(desktop->panels, window);
    }
}
static void layout(Desktop *desktop) {
    if (desktop->closing || !desktop->island) return;
    GdkDisplay *display = gdk_display_get_default(); GdkMonitor *monitor = gdk_display_get_primary_monitor(display);
    if (!monitor && gdk_display_get_n_monitors(display)) monitor = gdk_display_get_monitor(display, 0);
    if (!monitor) return;
    GdkRectangle geometry, area; gdk_monitor_get_geometry(monitor, &geometry); gdk_monitor_get_workarea(monitor, &area);
    gboolean fullscreen = desktop->active && wnck_window_is_fullscreen(desktop->active);
    if (fullscreen) {
        gint x, y, width, height; wnck_window_get_geometry(desktop->active, &x, &y, &width, &height);
        GdkRectangle client = {x, y, width, height}, overlap;
        fullscreen = gdk_rectangle_intersect(&geometry, &client, &overlap);
    }
    const OgMediaState *state = desktop->media ? og_media_state(desktop->media) : NULL;
    /* CPU/timer state adds a compact second label even with no player. Honour
     * GTK's real minimum width before calculating X root coordinates: otherwise
     * an unthemed/fallback GTK surface can widen after centring. */
    gint requested = state && state->playing && geometry.width >= 1280 ? 268 : 210;
    gtk_label_set_max_width_chars(GTK_LABEL(desktop->title), requested > 200 ? 18 : 6);
    GtkRequisition minimum, natural; gtk_widget_get_preferred_size(desktop->button, &minimum, &natural);
    gint width = MAX(requested, minimum.width);
    gint x = geometry.x + (geometry.width - width) / 2;
    gboolean fits = geometry.width >= 1000; /* Don't cover narrow-screen status icons. */
    for (GList *row = wnck_screen_get_windows(desktop->screen); row; row = row->next) {
        WnckWindow *window = row->data; if (wnck_window_get_window_type(window) != WNCK_WINDOW_DOCK) continue;
        unsigned long bounds[4];
        if (read_bounds(display, wnck_window_get_xid(window), bounds)) {
            watch_panel(desktop, wnck_window_get_xid(window));
            if ((guint64)bounds[0] + bounds[2] > (guint64)MAX(0, x - 16) && bounds[1] < (guint64)MAX(0, geometry.y + 32)) fits = FALSE;
        }
    }
    desktop->visible = desktop->island_option && fits && !fullscreen;
    if (desktop->visible) {
        if (!desktop->status_timer) desktop->status_timer = g_timeout_add_seconds(1, update_status, desktop);
        update_status(desktop);
        gtk_widget_set_size_request(desktop->island, width, 24);
        gtk_window_resize(GTK_WINDOW(desktop->island), width, 24);
        gtk_widget_show_all(desktop->island);
        /* A dock-type GTK window can be allocated wider by the active theme
         * only after it maps. Re-read its actual outer size, then centre that
         * exact X11 surface rather than the requested size. */
        gint actual_width = width;
        gtk_window_get_size(GTK_WINDOW(desktop->island), &actual_width, NULL);
        if (actual_width > 0) x = geometry.x + (geometry.width - actual_width) / 2;
        gtk_window_move(GTK_WINDOW(desktop->island), x, geometry.y + 3);
        if (gtk_widget_get_visible(desktop->popover)) position_popover(desktop);
    } else {
        gtk_widget_hide(desktop->popover); gtk_widget_hide(desktop->island);
        /* Fullscreen / narrow layouts also dismiss transient feedback rather
         * than leaving a HUD over another application's content. */
        refresh_huds(desktop, g_get_monotonic_time());
        if (desktop->status_timer) { g_source_remove(desktop->status_timer); desktop->status_timer = 0; }
    }
    if (desktop->cards_option && area.width >= 720 && area.height >= 580) {
        gtk_widget_show_all(desktop->cards);
        GtkRequisition minimum, natural; gtk_widget_get_preferred_size(desktop->cards, &minimum, &natural);
        gint card_width = MAX(292, natural.width), card_height = natural.height;
        if (card_height + 40 <= area.height && card_width + 32 <= area.width) {
            gtk_window_move(GTK_WINDOW(desktop->cards), area.x + area.width - card_width - 20, area.y + 20);
            gtk_window_resize(GTK_WINDOW(desktop->cards), card_width, card_height);
        } else gtk_widget_hide(desktop->cards);
    } else gtk_widget_hide(desktop->cards);
    if (gtk_widget_get_visible(desktop->cards)) {
        if (!desktop->clock_timer) desktop->clock_timer = g_timeout_add_seconds(30, update_time, desktop);
    } else if (desktop->clock_timer) { g_source_remove(desktop->clock_timer); desktop->clock_timer = 0; }
    capture(desktop);
}
static void window_state(WnckWindow *window, WnckWindowState changed, WnckWindowState state, gpointer pointer) {
    (void)window; (void)changed; (void)state; layout(pointer);
}
static void active_changed(WnckScreen *screen, WnckWindow *previous, gpointer pointer) {
    (void)previous; Desktop *desktop = pointer;
    if (desktop->active) g_signal_handlers_disconnect_by_data(desktop->active, desktop);
    g_set_object(&desktop->active, wnck_screen_get_active_window(screen));
    if (desktop->active) g_signal_connect(desktop->active, "state-changed", G_CALLBACK(window_state), desktop);
    layout(desktop);
}
static void window_changed(WnckScreen *screen, WnckWindow *window, gpointer pointer) { (void)screen; (void)window; layout(pointer); }
static void display_changed(GdkScreen *screen, gpointer pointer) { (void)screen; layout(pointer); }
static void settings_changed(GObject *settings, GParamSpec *spec, gpointer pointer) { (void)settings; (void)spec; capture(pointer); }
static void file_changed(GFileMonitor *monitor, GFile *file, GFile *other, GFileMonitorEvent event, gpointer pointer) {
    (void)monitor; (void)file; (void)other; (void)event; Desktop *desktop = pointer;
    if (!desktop->closing && !desktop->reload) desktop->reload = g_idle_add(queue_reload, desktop);
}
static void watch(Desktop *desktop, const gchar *base, const gchar *relative) {
    gchar *path = g_build_filename(base, relative, NULL); GFile *file = g_file_new_for_path(path);
    GFileMonitor *monitor = g_file_monitor_directory(file, G_FILE_MONITOR_WATCH_MOVES, NULL, NULL);
    if (monitor) { g_signal_connect(monitor, "changed", G_CALLBACK(file_changed), desktop); g_ptr_array_add(desktop->monitors, monitor); }
    g_object_unref(file); g_free(path);
}
static gboolean transaction_busy(void) {
    const gchar *locks[] = {"oguzdows/desktop/.lock", "oguzdows/profiles/.lock"};
    for (guint i = 0; i < G_N_ELEMENTS(locks); i++) {
        gchar *path = g_build_filename(g_get_user_state_dir(), locks[i], NULL);
        int fd = open(path, O_RDONLY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC); g_free(path);
        if (fd < 0) continue;
        struct stat info; gboolean busy = FALSE;
        if (!fstat(fd, &info) && S_ISREG(info.st_mode) && info.st_uid == getuid())
            busy = flock(fd, LOCK_SH | LOCK_NB) < 0 && (errno == EWOULDBLOCK || errno == EAGAIN);
        close(fd); if (busy) return TRUE;
    }
    return FALSE;
}
static gboolean queue_reload(gpointer pointer) {
    Desktop *desktop = pointer; desktop->reload = 0;
    if (desktop->closing) return G_SOURCE_REMOVE;
    if (transaction_busy()) {
        /* A file notification can precede commit/rollback. Wait only for an
         * in-flight transaction, bounded to 30 seconds; no idle polling. */
        if (++desktop->deferred <= 300) desktop->reload = g_timeout_add(100, queue_reload, desktop);
        return G_SOURCE_REMOVE;
    }
    desktop->deferred = 0;
    if (!preferences(desktop)) { g_application_quit(G_APPLICATION(desktop->app)); return G_SOURCE_REMOVE; }
    if (desktop->island_option && !desktop->media) desktop->media = og_media_new(media_changed, desktop);
    else if (!desktop->island_option && desktop->media) { og_media_free(desktop->media); desktop->media = NULL; }
    if (desktop->cards_option) update_time(desktop);
    if (desktop->media) media_changed(desktop); else layout(desktop);
    return G_SOURCE_REMOVE;
}
static int command_line(GApplication *app, GApplicationCommandLine *command, gpointer pointer) {
    Desktop *desktop = pointer; gint count; gchar **args = g_application_command_line_get_arguments(command, &count);
    gboolean quit = count == 2 && !strcmp(args[1], "--quit");
    gboolean valid = count == 1 || (count == 2 && (!strcmp(args[1], "--reload") || quit));
    g_strfreev(args);
    if (!valid) { g_application_command_line_printerr(command, "Kullanım: oguzdows-mac-desktop-native [--reload|--quit|--version]\n"); return 2; }
    if (quit) { g_application_quit(app); return 0; }
    if (!desktop->started) {
        if (!preferences(desktop)) { g_application_quit(app); return 0; }
        desktop->started = TRUE; g_application_hold(app);
        desktop->audio = og_audio_new(audio_changed, desktop);
        make_windows(desktop);
        desktop->handle = wnck_handle_new(WNCK_CLIENT_TYPE_PAGER); desktop->screen = wnck_handle_get_default_screen(desktop->handle);
        g_signal_connect(desktop->screen, "active-window-changed", G_CALLBACK(active_changed), desktop);
        g_signal_connect(desktop->screen, "window-opened", G_CALLBACK(window_changed), desktop);
        g_signal_connect(desktop->screen, "window-closed", G_CALLBACK(window_changed), desktop);
        g_signal_connect(gdk_screen_get_default(), "monitors-changed", G_CALLBACK(display_changed), desktop);
        g_signal_connect(gtk_settings_get_default(), "notify::gtk-enable-animations", G_CALLBACK(settings_changed), desktop);
        wnck_screen_force_update(desktop->screen);
        watch(desktop, g_get_user_config_dir(), "oguzdows"); watch(desktop, g_get_user_state_dir(), "oguzdows/profiles");
        watch(desktop, g_get_user_state_dir(), "oguzdows/desktop");
        gdk_window_add_filter(NULL, property_event, desktop); active_changed(desktop->screen, NULL, desktop);
    }
    if (desktop->reload) { g_source_remove(desktop->reload); desktop->reload = 0; }
    desktop->deferred = 0; queue_reload(desktop); return 0;
}
static gboolean stop(gpointer pointer) { g_application_quit(G_APPLICATION(pointer)); return G_SOURCE_CONTINUE; }
int main(int argc, char **argv) {
    setlocale(LC_ALL, ""); /* Also before --version in headless 32-bit ABI probes. */
    if (argc == 2 && !strcmp(argv[1], "--version")) { g_print("OğuzDows Mac Masaüstü · native 2 · GTK %u.%u.%u\n", gtk_get_major_version(), gtk_get_minor_version(), gtk_get_micro_version()); return 0; }
    const gchar *current = g_getenv("XDG_CURRENT_DESKTOP");
    gchar *upper = g_ascii_strup(current ? current : "", -1); gchar **desktops = g_strsplit(upper, ":", 0);
    gboolean xfce = g_strv_contains((const gchar *const *)desktops, "XFCE")
        && !g_strv_contains((const gchar *const *)desktops, "GNOME")
        && !g_strv_contains((const gchar *const *)desktops, "GNOME-CLASSIC")
        && !g_strv_contains((const gchar *const *)desktops, "UBUNTU")
        && !g_strv_contains((const gchar *const *)desktops, "KDE") && !g_strv_contains((const gchar *const *)desktops, "PLASMA");
    g_strfreev(desktops); g_free(upper);
    if (getuid() == 0 || !xfce || g_strcmp0(g_getenv("XDG_SESSION_TYPE"), "x11") || !g_getenv("DISPLAY")) {
        g_printerr("Yalnız normal kullanıcı Xfce/X11 oturumu; diğer kabuklar korunur.\n"); return 1;
    }
    Desktop desktop = {0};
    desktop.monitors = g_ptr_array_new_with_free_func(g_object_unref); desktop.panels = g_ptr_array_new_with_free_func(g_object_unref);
    gchar *key = g_compute_checksum_for_string(G_CHECKSUM_SHA256, g_getenv("DISPLAY"), -1); key[16] = '\0';
    gchar *id = g_strconcat("org.oguzdows.MacDesktop.d", key, NULL); g_free(key);
    desktop.app = gtk_application_new(id, G_APPLICATION_HANDLES_COMMAND_LINE); g_free(id);
    g_signal_connect(desktop.app, "command-line", G_CALLBACK(command_line), &desktop);
    guint term = g_unix_signal_add(SIGTERM, stop, desktop.app), interrupt = g_unix_signal_add(SIGINT, stop, desktop.app);
    int result = g_application_run(G_APPLICATION(desktop.app), argc, argv);
    desktop.closing = TRUE;
    g_source_remove(term); g_source_remove(interrupt);
    if (desktop.reload) g_source_remove(desktop.reload);
    if (desktop.layout_idle) g_source_remove(desktop.layout_idle);
    if (desktop.clock_timer) g_source_remove(desktop.clock_timer);
    if (desktop.status_timer) g_source_remove(desktop.status_timer);
    for (guint i = 0; i < desktop.monitors->len; i++) g_file_monitor_cancel(g_ptr_array_index(desktop.monitors, i));
    g_ptr_array_unref(desktop.monitors);
    if (desktop.started) {
        gdk_window_remove_filter(NULL, property_event, &desktop);
        g_signal_handlers_disconnect_by_data(gdk_screen_get_default(), &desktop);
        g_signal_handlers_disconnect_by_data(gtk_settings_get_default(), &desktop);
        g_signal_handlers_disconnect_by_data(desktop.screen, &desktop);
        if (desktop.active) g_signal_handlers_disconnect_by_data(desktop.active, &desktop);
    }
    og_audio_free(desktop.audio); og_media_free(desktop.media);
    if (desktop.popover) gtk_widget_destroy(desktop.popover);
    if (desktop.caps_hud) gtk_widget_destroy(desktop.caps_hud);
    if (desktop.shot_hud) gtk_widget_destroy(desktop.shot_hud);
    if (desktop.island) gtk_widget_destroy(desktop.island);
    if (desktop.cards) gtk_widget_destroy(desktop.cards);
    g_ptr_array_unref(desktop.panels); g_clear_object(&desktop.active); g_clear_object(&desktop.handle); g_object_unref(desktop.app);
    return result;
}
