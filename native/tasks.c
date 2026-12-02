/* Native Xfce panel component, not a shell / Plank / Python animation loop.
 * Windows: one expanding, screen-centred task group + native right-hand tray.
 * Mac: content-sized independent dock, traffic lights belong to GTK / Xfwm.
 * Magnification paints a cached pixbuf inside a fixed slot; no panel reflow.
 */
#define _POSIX_C_SOURCE 200809L
#define WNCK_I_KNOW_THIS_IS_UNSTABLE
#include <gtk/gtk.h>
#include <gdk/gdkx.h>
#include <gio/gdesktopappinfo.h>
#include <libwnck/libwnck.h>
#include <libxfce4panel/libxfce4panel.h>
#include <xfconf/xfconf.h>
#include <json-glib/json-glib.h>
#include <X11/Xatom.h>
#include <sys/stat.h>
#include <unistd.h>
#include <math.h>
#include <string.h>

#ifndef OGUZDOWS_HUB
#define OGUZDOWS_HUB "/usr/local/bin/oguzdows-hub"
#endif

typedef struct Tasks Tasks;
typedef struct {
    Tasks *owner;
    gchar *id, *uri;
    GAppInfo *app;
    GPtrArray *windows;
    GtkWidget *button, *area, *menu, *drawer;
    GdkPixbuf *icon;
    gboolean start, active, hover, divider;
    double scale, from, target, bounce;
    gint64 began, bounce_began;
} Item;
struct Tasks {
    XfcePanelPlugin *plugin;
    GtkWidget *fixed, *top;
    XfconfChannel *channel;
    WnckHandle *handle;
    WnckScreen *screen;
    GPtrArray *items, *watched;
    GFileMonitor *pins_monitor, *downloads_monitor;
    gchar *style_key;
    guint refresh, animation;
    gint size;
    gboolean mac, motion, disposing;
};

/* GtkFixed normally includes absolute child offsets in its minimum width.
 * That would retain yesterday's centring offset after a monitor shrinks. */
typedef struct { GtkFixed parent; } TaskStrip;
typedef struct { GtkFixedClass parent; } TaskStripClass;
G_DEFINE_TYPE(TaskStrip, task_strip, GTK_TYPE_FIXED)
static gint dock_width(Tasks *tasks) {
    /* Compact fixed slots keep the original dock legible without the wide
     * blank shelf common to taskbar-shaped imitations. */
    gint width = (gint)tasks->items->len * 52 + 14;
    GdkDisplay *display = gdk_display_get_default();
    GdkMonitor *monitor = gdk_display_get_primary_monitor(display);
    if (gtk_widget_get_realized(tasks->fixed)) {
        GdkWindow *window = gtk_widget_get_window(tasks->fixed);
        if (window) monitor = gdk_display_get_monitor_at_window(display, window);
    }
    if (!monitor && gdk_display_get_n_monitors(display)) monitor = gdk_display_get_monitor(display, 0);
    if (monitor) { GdkRectangle area; gdk_monitor_get_workarea(monitor, &area); width = MIN(width, MAX(160, area.width - 24)); }
    return width;
}
static void preferred_width(GtkWidget *widget, gint *minimum, gint *natural) {
    Tasks *tasks = g_object_get_data(G_OBJECT(widget), "tasks");
    gint width = tasks && tasks->mac ? dock_width(tasks) : 80;
    *minimum = width; *natural = width;
}
static void task_strip_class_init(TaskStripClass *klass) { GTK_WIDGET_CLASS(klass)->get_preferred_width = preferred_width; }
static void task_strip_init(TaskStrip *strip) { (void)strip; }

static void queue_refresh(Tasks *tasks);
static void place(Tasks *tasks);

static gboolean motion_preference(void) {
    /* This reads only on construction or a desktop.json file event; the 16 ms
     * paint timer never polls preferences/filesystem. Missing config uses the
     * product default, while malformed data fails closed for custom motion. */
    gchar *path = g_build_filename(g_get_user_config_dir(), "oguzdows/desktop.json", NULL), *data = NULL;
    if (!g_file_get_contents(path, &data, NULL, NULL)) { g_free(path); return TRUE; }
    g_free(path);
    if (strlen(data) > 65536) { g_free(data); return FALSE; }
    JsonParser *parser = json_parser_new();
    gboolean valid = json_parser_load_from_data(parser, data, -1, NULL); g_free(data);
    JsonNode *root = valid ? json_parser_get_root(parser) : NULL;
    JsonObject *object = root && JSON_NODE_HOLDS_OBJECT(root) ? json_node_get_object(root) : NULL;
    JsonNode *motion = object ? json_object_get_member(object, "motion") : NULL;
    const gchar *mode = motion && JSON_NODE_HOLDS_VALUE(motion) && json_node_get_value_type(motion) == G_TYPE_STRING
        ? json_node_get_string(motion) : "";
    gboolean allowed = !g_strcmp0(mode, "smooth") || !g_strcmp0(mode, "spring");
    g_object_unref(parser);
    return allowed;
}
static gboolean animations(Tasks *tasks) {
    gboolean enabled = FALSE;
    g_object_get(gtk_settings_get_default(), "gtk-enable-animations", &enabled, NULL);
    return enabled && tasks->motion;
}

static void item_free(gpointer pointer) {
    Item *item = pointer;
    if (item->menu) gtk_widget_destroy(item->menu);
    if (item->drawer) gtk_widget_destroy(item->drawer);
    g_clear_object(&item->app);
    g_clear_object(&item->icon);
    g_ptr_array_unref(item->windows);
    g_free(item->id); g_free(item->uri); g_free(item);
}

static gboolean draw_icon(GtkWidget *widget, cairo_t *cr, gpointer pointer) {
    Item *item = pointer;
    gint width = gtk_widget_get_allocated_width(widget), height = gtk_widget_get_allocated_height(widget);
    double base = MIN(item->owner->mac ? 36.0 : 30.0, width - 8.0);
    /* Bounce affects only the painted pixbuf inside a fixed slot. It never
     * changes GtkFixed positions, dock width or window minimize geometry. */
    double pixels = MIN(height - 12.0, base * item->scale * (1 + item->bounce * .045));
    gboolean pressed = (gtk_widget_get_state_flags(item->button) & GTK_STATE_FLAG_ACTIVE) != 0;
    double lift = (item->owner->mac ? 3 : (item->scale > 1 ? 2 * (item->scale - 1) / .06 : 0)) + item->bounce * 9;
    if (item->icon && pixels > 0) {
        cairo_save(cr);
        cairo_translate(cr, (width - pixels) / 2, (height - pixels) / 2 - lift + (pressed ? 1 : 0));
        cairo_scale(cr, pixels / gdk_pixbuf_get_width(item->icon), pixels / gdk_pixbuf_get_height(item->icon));
        gdk_cairo_set_source_pixbuf(cr, item->icon, 0, 0); cairo_paint(cr); cairo_restore(cr);
    }
    if (item->windows->len) {
        GdkRGBA color;
        GtkStyleContext *context = gtk_widget_get_style_context(item->button);
        if (!gtk_style_context_lookup_color(context, "theme_selected_bg_color", &color))
            gdk_rgba_parse(&color, "#287ab2");
        gdk_cairo_set_source_rgba(cr, &color);
        if (item->owner->mac) { cairo_arc(cr, width / 2.0, height - 5, item->active ? 2.5 : 1.8, 0, 2 * G_PI); cairo_fill(cr); }
        else { cairo_set_line_width(cr, 3); cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
            cairo_move_to(cr, width / 2.0 - (item->active ? 8 : 3), height - 4);
            cairo_line_to(cr, width / 2.0 + (item->active ? 8 : 3), height - 4); cairo_stroke(cr); }
    }
    if (item->divider) {
        GdkRGBA color; gtk_style_context_get_color(gtk_widget_get_style_context(item->button), GTK_STATE_FLAG_NORMAL, &color);
        color.alpha = .24; gdk_cairo_set_source_rgba(cr, &color); cairo_set_line_width(cr, 1);
        cairo_move_to(cr, 1, 16); cairo_line_to(cr, 1, MAX(17, height - 16)); cairo_stroke(cr);
    }
    return FALSE;
}

static gboolean animate(gpointer pointer) {
    Tasks *tasks = pointer;
    gboolean moving = FALSE;
    gint64 now = g_get_monotonic_time();
    for (guint i = 0; i < tasks->items->len; i++) {
        Item *item = g_ptr_array_index(tasks->items, i);
        double t = CLAMP((now - item->began) / 150000.0, 0.0, 1.0);
        gboolean motion = animations(tasks);
        if (!motion) { item->target = 1; t = 1; item->bounce = 0; }
        double ease = 1 - pow(1 - t, 3);
        item->scale = item->from + (item->target - item->from) * ease;
        if (motion && item->bounce_began) {
            double bounce_t = (now - item->bounce_began) / 620000.0;
            if (bounce_t < 1) {
                /* Two short, damped rises for download start/finish. */
                item->bounce = fabs(sin(bounce_t * 2 * G_PI)) * (1 - bounce_t);
                moving = TRUE;
            } else { item->bounce = 0; item->bounce_began = 0; }
        }
        gtk_widget_queue_draw(item->area);
        moving |= t < 1 && fabs(item->scale - item->target) > .001;
    }
    if (!moving) tasks->animation = 0;
    return moving ? G_SOURCE_CONTINUE : G_SOURCE_REMOVE;
}

static void retarget(Item *item) {
    Tasks *tasks = item->owner;
    if (tasks->disposing || gtk_widget_in_destruction(item->button)) return;
    gboolean pressed = (gtk_widget_get_state_flags(item->button) & GTK_STATE_FLAG_ACTIVE) != 0;
    item->from = item->scale;
    item->target = !animations(tasks) ? 1 : pressed ? .90 : item->hover ? (tasks->mac ? 1.18 : 1.06) : 1;
    item->began = g_get_monotonic_time();
    if (fabs(item->target - item->scale) < .001) { gtk_widget_queue_draw(item->area); return; }
    if (!tasks->animation) tasks->animation = g_timeout_add(16, animate, tasks);
}
static gboolean hover(GtkWidget *widget, GdkEventCrossing *event, gpointer pointer) {
    (void)widget; Item *item = pointer;
    item->hover = event->type == GDK_ENTER_NOTIFY; retarget(item); return FALSE;
}
static void button_state(GtkWidget *widget, GtkStateFlags previous, gpointer pointer) {
    (void)widget; (void)previous; retarget(pointer);
}

static void download_bounce(Tasks *tasks) {
    if (tasks->disposing || !tasks->mac || !animations(tasks)) return;
    for (guint i = 0; i < tasks->items->len; i++) {
        Item *item = g_ptr_array_index(tasks->items, i);
        if (g_strcmp0(item->id, "oguzdows-downloads")) continue;
        item->bounce_began = g_get_monotonic_time();
        if (!tasks->animation) tasks->animation = g_timeout_add(16, animate, tasks);
        gtk_widget_queue_draw(item->area);
        break;
    }
}
static void downloads_changed(GFileMonitor *monitor, GFile *file, GFile *other, GFileMonitorEvent event, gpointer pointer) {
    (void)monitor; (void)file; (void)other;
    /* CREATED is the start cue; atomic rename / moved-in is the completion
     * cue used by browsers and download managers. Directory events only—no
     * scans, content reads or filename collection. */
    if (event == G_FILE_MONITOR_EVENT_CREATED || event == G_FILE_MONITOR_EVENT_MOVED_IN
            || event == G_FILE_MONITOR_EVENT_RENAMED || event == G_FILE_MONITOR_EVENT_CHANGES_DONE_HINT)
        download_bounce(pointer);
}
static void watch_downloads(Tasks *tasks) {
    if (tasks->downloads_monitor || !tasks->mac) return;
    const gchar *directory = g_get_user_special_dir(G_USER_DIRECTORY_DOWNLOAD);
    if (!directory || !g_file_test(directory, G_FILE_TEST_IS_DIR)) return;
    GFile *file = g_file_new_for_path(directory);
    tasks->downloads_monitor = g_file_monitor_directory(file, G_FILE_MONITOR_WATCH_MOVES, NULL, NULL);
    g_object_unref(file);
    if (tasks->downloads_monitor) g_signal_connect(tasks->downloads_monitor, "changed", G_CALLBACK(downloads_changed), tasks);
}

static void uri_opened(GObject *source, GAsyncResult *result, gpointer data) {
    (void)source; (void)data; GError *error = NULL;
    if (!g_app_info_launch_default_for_uri_finish(result, &error)) {
        g_warning("OğuzDows klasör başlatma: %s", error->message); g_clear_error(&error);
    }
}
static void launch(Item *item) {
    GError *error = NULL;
    if (item->uri) {
        GdkAppLaunchContext *context = gdk_display_get_app_launch_context(gdk_display_get_default());
        gdk_app_launch_context_set_timestamp(context, gtk_get_current_event_time());
        g_app_info_launch_default_for_uri_async(item->uri, G_APP_LAUNCH_CONTEXT(context), NULL, uri_opened, NULL);
        g_object_unref(context);
    } else if (item->start) {
        const gchar *args[] = {OGUZDOWS_HUB, "--toggle", NULL};
        g_spawn_async(NULL, (gchar **)args, NULL, G_SPAWN_DEFAULT, NULL, NULL, NULL, &error);
    } else if (item->app) {
        GdkAppLaunchContext *context = gdk_display_get_app_launch_context(gdk_display_get_default());
        gdk_app_launch_context_set_timestamp(context, gtk_get_current_event_time());
        g_app_info_launch(item->app, NULL, G_APP_LAUNCH_CONTEXT(context), &error);
        g_object_unref(context);
    }
    if (error) { g_warning("OğuzDows görev başlatma: %s", error->message); g_error_free(error); }
}

static void drawer_destroyed(GtkWidget *widget, gpointer pointer) {
    Item *item = pointer;
    if (item->drawer == widget) item->drawer = NULL;
}
static void drawer_open(GtkButton *button, gpointer pointer) {
    (void)button; Item *item = pointer; launch(item);
    if (item->drawer) gtk_widget_hide(item->drawer);
}
static GtkWidget *drawer_label(const gchar *text, const gchar *style) {
    gchar *safe = g_utf8_make_valid(text ? text : "", -1);
    GtkWidget *label = gtk_label_new(safe); g_free(safe);
    gtk_label_set_xalign(GTK_LABEL(label), 0); gtk_label_set_ellipsize(GTK_LABEL(label), PANGO_ELLIPSIZE_END);
    gtk_label_set_max_width_chars(GTK_LABEL(label), 28);
    if (style) gtk_style_context_add_class(gtk_widget_get_style_context(label), style);
    return label;
}
static void downloads_drawer(Item *item) {
    if (item->drawer) { gtk_widget_destroy(item->drawer); return; }
    GtkWidget *drawer = gtk_popover_new(item->button); item->drawer = drawer;
    gtk_popover_set_position(GTK_POPOVER(drawer), GTK_POS_TOP);
    gtk_style_context_add_class(gtk_widget_get_style_context(drawer), "oguzdows-download-drawer");
    GtkWidget *body = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6); gtk_container_set_border_width(GTK_CONTAINER(body), 10);
    gtk_box_pack_start(GTK_BOX(body), drawer_label("İndirilenler çekmecesi", "drawer-title"), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(body), drawer_label("Dosyalar yalnız bu tıklamada listelenir.", "drawer-note"), FALSE, FALSE, 0);
    gchar *directory = g_filename_from_uri(item->uri, NULL, NULL);
    GDir *folder = directory ? g_dir_open(directory, 0, NULL) : NULL; guint shown = 0;
    const gchar *name;
    while (folder && shown < 5 && (name = g_dir_read_name(folder))) {
        if (!strcmp(name, ".") || !strcmp(name, "..")) continue;
        GtkWidget *entry = drawer_label(name, "drawer-entry"); gtk_box_pack_start(GTK_BOX(body), entry, FALSE, FALSE, 0); shown++;
    }
    if (folder) g_dir_close(folder);
    g_free(directory);
    if (!shown) gtk_box_pack_start(GTK_BOX(body), drawer_label("Bu klasörde gösterilecek öğe yok.", "drawer-note"), FALSE, FALSE, 0);
    GtkWidget *open = gtk_button_new_with_label("İndirilenler klasörünü aç");
    gtk_widget_set_tooltip_text(open, "İndirilenler klasörünü Dosyalar ile aç");
    gtk_box_pack_start(GTK_BOX(body), open, FALSE, FALSE, 3); g_signal_connect(open, "clicked", G_CALLBACK(drawer_open), item);
    gtk_container_add(GTK_CONTAINER(drawer), body); g_signal_connect(drawer, "destroy", G_CALLBACK(drawer_destroyed), item);
    gtk_widget_show_all(drawer);
}
static void activate_window(GtkMenuItem *menu, gpointer pointer) {
    (void)menu;
    WnckWindow *window = pointer;
    if (wnck_window_is_minimized(window)) wnck_window_unminimize(window, gtk_get_current_event_time());
    wnck_window_activate(window, gtk_get_current_event_time());
}

static void launch_menu(GtkMenuItem *menu, gpointer pointer) { (void)menu; launch(pointer); }

static void popup(Item *item, const GdkEvent *event) {
    if (item->menu) gtk_widget_destroy(item->menu);
    item->menu = gtk_menu_new();
    for (guint i = 0; i < item->windows->len; i++) {
        WnckWindow *window = g_ptr_array_index(item->windows, i);
        GtkWidget *row = gtk_menu_item_new_with_label(wnck_window_get_name(window));
        gtk_menu_shell_append(GTK_MENU_SHELL(item->menu), row);
        g_signal_connect(row, "activate", G_CALLBACK(activate_window), window);
    }
    if (item->app || item->start || item->uri) {
        GtkWidget *row = gtk_menu_item_new_with_label(item->start ? "Başlat menüsü" : item->uri ? "Klasörü görüntüle" : "Uygulamayı başlat");
        gtk_menu_shell_append(GTK_MENU_SHELL(item->menu), row);
        g_signal_connect(row, "activate", G_CALLBACK(launch_menu), item);
    }
    gtk_widget_show_all(item->menu);
    gtk_menu_popup_at_widget(GTK_MENU(item->menu), item->button, GDK_GRAVITY_NORTH, GDK_GRAVITY_SOUTH, event);
}

static gboolean press(GtkWidget *widget, GdkEventButton *event, gpointer pointer) {
    (void)widget;
    if (event->button != 3) return FALSE;
    popup(pointer, (GdkEvent *)event); return TRUE;
}

static void clicked(GtkButton *button, gpointer pointer) {
    (void)button;
    Item *item = pointer;
    if (item->windows->len > 1) { popup(item, NULL); return; }
    if (!item->windows->len) {
        if (!g_strcmp0(item->id, "oguzdows-downloads")) downloads_drawer(item); else launch(item);
        return;
    }
    WnckWindow *window = g_ptr_array_index(item->windows, 0);
    if (wnck_window_is_active(window) && !wnck_window_is_minimized(window)) wnck_window_minimize(window);
    else activate_window(NULL, window);
}

static gboolean keyboard_popup(GtkWidget *widget, gpointer pointer) {
    (void)widget; popup(pointer, NULL); return TRUE;
}

static Item *add_item(Tasks *tasks, const gchar *id, GAppInfo *app, WnckWindow *window, gboolean start) {
    Item *item = g_new0(Item, 1);
    item->owner = tasks; item->id = g_strdup(id); item->app = app ? g_object_ref(app) : NULL;
    item->start = start; item->scale = item->from = item->target = 1;
    item->windows = g_ptr_array_new_with_free_func(g_object_unref);
    item->button = gtk_button_new(); item->area = gtk_drawing_area_new();
    gtk_widget_set_can_focus(item->button, TRUE);
    gtk_widget_set_name(item->button, id);
    gtk_style_context_add_class(gtk_widget_get_style_context(item->button), "oguzdows-task");
    gtk_container_add(GTK_CONTAINER(item->button), item->area);
    gtk_fixed_put(GTK_FIXED(tasks->fixed), item->button, 0, 0);
    const gchar *title = start ? "Başlat" : app ? g_app_info_get_display_name(app) : window ? wnck_window_get_name(window) : id;
    gtk_widget_set_tooltip_text(item->button, title);
    atk_object_set_name(gtk_widget_get_accessible(item->button), title);
    GtkIconTheme *theme = gtk_icon_theme_get_default();
    GIcon *icon = app ? g_app_info_get_icon(app) : NULL;
    GtkIconInfo *info = icon ? gtk_icon_theme_lookup_by_gicon(theme, icon, 64, GTK_ICON_LOOKUP_FORCE_SIZE) : NULL;
    if (info) { item->icon = gtk_icon_info_load_icon(info, NULL); g_object_unref(info); }
    if (!item->icon && window && wnck_window_get_icon(window)) item->icon = g_object_ref(wnck_window_get_icon(window));
    if (!item->icon) item->icon = gtk_icon_theme_load_icon(theme, start ? "oguzdows-start" : "application-x-executable", 64, 0, NULL);
    g_signal_connect(item->area, "draw", G_CALLBACK(draw_icon), item);
    g_signal_connect(item->button, "clicked", G_CALLBACK(clicked), item);
    g_signal_connect(item->button, "state-flags-changed", G_CALLBACK(button_state), item);
    g_signal_connect(item->button, "button-press-event", G_CALLBACK(press), item);
    g_signal_connect(item->button, "enter-notify-event", G_CALLBACK(hover), item);
    g_signal_connect(item->button, "leave-notify-event", G_CALLBACK(hover), item);
    g_signal_connect(item->button, "popup-menu", G_CALLBACK(keyboard_popup), item);
    g_ptr_array_add(tasks->items, item); gtk_widget_show_all(item->button);
    return item;
}

/* Opening Trash never empties it. Downloads uses the user's XDG location;
 * no directory is created and no file is indexed, moved or removed. */
static void add_place(Tasks *tasks, const gchar *id, const gchar *title, const gchar *icon, const gchar *uri, gboolean divider) {
    Item *item = add_item(tasks, id, NULL, NULL, FALSE);
    item->uri = g_strdup(uri); item->divider = divider;
    gtk_widget_set_tooltip_text(item->button, title); atk_object_set_name(gtk_widget_get_accessible(item->button), title);
    g_clear_object(&item->icon);
    item->icon = gtk_icon_theme_load_icon(gtk_icon_theme_get_default(), icon, 64, 0, NULL);
}

static gchar *window_id(WnckWindow *window) {
    const gchar *value = wnck_window_get_class_group_name(window);
    gchar *lower = g_utf8_strdown(value ? value : "application", -1);
    const gchar *known = NULL;
    if (strstr(lower, "thunar")) known = "oguzdows-files.desktop";
    else if (strstr(lower, "firefox") || strstr(lower, "chromium")) known = "oguzdows-browser.desktop";
    else if (strstr(lower, "xfce4-terminal")) known = "oguzdows-terminal.desktop";
    else if (strstr(lower, "oguzdows") && strstr(lower, "store")) known = "oguzdows-store.desktop";
    else if (strstr(lower, "oguzdows") && strstr(lower, "news")) known = "oguzdows-news.desktop";
    else if (strstr(lower, "oguzdows") && strstr(lower, "monitor")) known = "oguzdows-monitor.desktop";
    else if (strstr(lower, "oguzdows") && strstr(lower, "hub")) known = "oguzdows-hub.desktop";
    else if (strstr(lower, "oguzdows") && strstr(lower, "desktop")) known = "oguzdows-desktop.desktop";
    else if (strstr(lower, "welcome.py") || strstr(lower, "welcome_start.py") || strstr(lower, "org.oguzdows.rehber")) known = "oguzdows-welcome.desktop";
    else if (strstr(lower, "bridge.py") || strstr(lower, "org.oguzdows.bridge")) known = "oguzdows-bridge.desktop";
    else if (strstr(lower, "workbench.py") || strstr(lower, "org.oguzdows.workbench")) known = "oguzdows-workbench.desktop";
    if (known) { g_free(lower); return g_strdup(known); }
    return lower;
}

static Item *find_item(Tasks *tasks, const gchar *id, WnckWindow *window) {
    const gchar *wm = wnck_window_get_class_group_name(window);
    for (guint i = 0; i < tasks->items->len; i++) {
        Item *item = g_ptr_array_index(tasks->items, i);
        if (!g_strcmp0(item->id, id)) return item;
        const gchar *startup = item->app && G_IS_DESKTOP_APP_INFO(item->app)
            ? g_desktop_app_info_get_startup_wm_class(G_DESKTOP_APP_INFO(item->app)) : NULL;
        if (startup && wm && !g_ascii_strcasecmp(startup, wm)) return item;
    }
    return NULL;
}

static void window_changed(WnckWindow *window, gpointer pointer) { (void)window; queue_refresh(pointer); }
static void state_changed(WnckWindow *window, WnckWindowState old, WnckWindowState changed, gpointer pointer) {
    (void)old; (void)changed; window_changed(window, pointer);
}

static void clear_watches(Tasks *tasks) {
    for (guint i = 0; i < tasks->watched->len; i++) g_signal_handlers_disconnect_by_data(g_ptr_array_index(tasks->watched, i), tasks);
    g_ptr_array_set_size(tasks->watched, 0);
}

static gboolean rebuild(gpointer pointer) {
    Tasks *tasks = pointer; tasks->refresh = 0;
    if (tasks->animation) { g_source_remove(tasks->animation); tasks->animation = 0; }
    clear_watches(tasks);
    for (guint i = 0; i < tasks->items->len; i++) gtk_widget_destroy(((Item *)g_ptr_array_index(tasks->items, i))->button);
    g_ptr_array_set_size(tasks->items, 0);
    if (!tasks->mac) add_item(tasks, "oguzdows-start", NULL, NULL, TRUE);
    GKeyFile *pins = g_key_file_new();
    gchar *path = g_build_filename(g_get_user_config_dir(), "oguzdows", "pins.ini", NULL);
    struct stat details;
    if (!lstat(path, &details) && S_ISREG(details.st_mode) && details.st_uid == getuid() && details.st_size < 65536)
        g_key_file_load_from_file(pins, path, G_KEY_FILE_NONE, NULL);
    g_free(path);
    /* Rıfkı is the original OğuzDows dock identity; third-party browser and
     * file-manager icons stay their real applications, never surrogate logos. */
    const gchar *defaults[] = {"oguzdows-rifki.desktop", "oguzdows-browser.desktop", "oguzdows-files.desktop", "oguzdows-store.desktop", "oguzdows-terminal.desktop", NULL};
    GPtrArray *ids = g_ptr_array_new_with_free_func(g_free);
    for (guint i = 0; defaults[i]; i++)
        if (!g_key_file_has_key(pins, "Pins", defaults[i], NULL) || g_key_file_get_boolean(pins, "Pins", defaults[i], NULL))
            g_ptr_array_add(ids, g_strdup(defaults[i]));
    gsize count = 0; gchar **keys = g_key_file_get_keys(pins, "Pins", &count, NULL);
    for (gsize i = 0; keys && i < count && ids->len < 16; i++) {
        gboolean duplicate = FALSE;
        for (guint n = 0; n < ids->len; n++) duplicate |= !g_strcmp0(keys[i], g_ptr_array_index(ids, n));
        if (!duplicate && g_str_has_suffix(keys[i], ".desktop") && !strchr(keys[i], '/') && strlen(keys[i]) < 256
                && g_key_file_get_boolean(pins, "Pins", keys[i], NULL)) g_ptr_array_add(ids, g_strdup(keys[i]));
    }
    g_strfreev(keys); g_key_file_unref(pins);
    for (guint i = 0; i < ids->len; i++) {
        const gchar *id = g_ptr_array_index(ids, i);
        GDesktopAppInfo *app = g_desktop_app_info_new(id);
        if (app) { add_item(tasks, id, G_APP_INFO(app), NULL, FALSE); g_object_unref(app); }
    }
    g_ptr_array_unref(ids);
    for (GList *row = wnck_screen_get_windows(tasks->screen); row; row = row->next) {
        WnckWindow *window = row->data;
        if (wnck_window_is_skip_tasklist(window) || wnck_window_get_window_type(window) != WNCK_WINDOW_NORMAL) continue;
        g_ptr_array_add(tasks->watched, g_object_ref(window));
        g_signal_connect(window, "state-changed", G_CALLBACK(state_changed), tasks);
        g_signal_connect(window, "icon-changed", G_CALLBACK(window_changed), tasks);
        g_signal_connect(window, "name-changed", G_CALLBACK(window_changed), tasks);
        gchar *id = window_id(window);
        Item *item = find_item(tasks, id, window);
        if (!item) {
            gchar *desktop_id = g_strconcat(id, ".desktop", NULL);
            GDesktopAppInfo *app = g_desktop_app_info_new(desktop_id); g_free(desktop_id);
            item = add_item(tasks, id, app ? G_APP_INFO(app) : NULL, window, FALSE);
            g_clear_object(&app);
        }
        g_free(id); g_ptr_array_add(item->windows, g_object_ref(window));
        item->active |= wnck_window_is_active(window);
    }
    if (tasks->mac) {
        const gchar *downloads = g_get_user_special_dir(G_USER_DIRECTORY_DOWNLOAD);
        gchar *uri = g_filename_to_uri(downloads ? downloads : g_get_home_dir(), NULL, NULL);
        if (uri) add_place(tasks, "oguzdows-downloads", "İndirilenler", "folder-download", uri, TRUE);
        g_free(uri);
        watch_downloads(tasks);
        add_place(tasks, "oguzdows-trash", "Çöp · yalnız görüntüle", "user-trash", "trash:///", FALSE);
    }
    for (guint i = 0; i < tasks->items->len; i++) {
        Item *item = g_ptr_array_index(tasks->items, i);
        gtk_widget_set_state_flags(item->button, item->active ? GTK_STATE_FLAG_CHECKED : GTK_STATE_FLAG_NORMAL, TRUE);
    }
    gint width = tasks->mac ? dock_width(tasks) : 80;
    gtk_widget_set_size_request(tasks->fixed, width, tasks->size);
    place(tasks); gtk_widget_queue_resize(tasks->fixed);
    return G_SOURCE_REMOVE;
}

static void queue_refresh(Tasks *tasks) {
    if (!tasks->disposing && !tasks->refresh) tasks->refresh = g_idle_add(rebuild, tasks);
}

static void screen_changed(WnckScreen *screen, WnckWindow *window, gpointer pointer) {
    (void)screen; (void)window; queue_refresh(pointer);
}

static void place(Tasks *tasks) {
    if (!tasks->items->len || !gtk_widget_get_realized(tasks->fixed)) return;
    gint width = gtk_widget_get_allocated_width(tasks->fixed), height = gtk_widget_get_allocated_height(tasks->fixed);
    gint origin_x = 0, origin_y = 0, offset_x = 0, offset_y = 0;
    GtkWidget *top = gtk_widget_get_toplevel(tasks->fixed);
    GdkWindow *window = gtk_widget_get_window(top);
    if (!window) return;
    gdk_window_get_origin(window, &origin_x, &origin_y);
    if (gtk_widget_translate_coordinates(tasks->fixed, top, 0, 0, &offset_x, &offset_y)) { origin_x += offset_x; origin_y += offset_y; }
    gint cell = MIN(tasks->mac ? 58 : 44, MAX(16, (width - 12) / (gint)tasks->items->len));
    gint content = cell * (gint)tasks->items->len;
    gint left = (width - content) / 2;
    if (!tasks->mac) {
        GdkMonitor *monitor = gdk_display_get_monitor_at_point(gdk_display_get_default(), origin_x + width / 2, origin_y);
        if (monitor) { GdkRectangle rect; gdk_monitor_get_geometry(monitor, &rect);
            left = CLAMP(rect.x + rect.width / 2 - origin_x - content / 2, 0, MAX(0, width - content)); }
    }
    for (guint i = 0; i < tasks->items->len; i++) {
        Item *item = g_ptr_array_index(tasks->items, i);
        gtk_widget_set_size_request(item->button, cell, MAX(20, height - 2));
        gtk_fixed_move(GTK_FIXED(tasks->fixed), item->button, left + (gint)i * cell, 0);
        /* Standard EWMH task-provider hint, not a screenshot overlay. WMs
         * supporting per-icon minimize targets receive the REAL item slot. */
        gint scale = gdk_window_get_scale_factor(window);
        for (guint j = 0; j < item->windows->len; j++)
            wnck_window_set_icon_geometry(g_ptr_array_index(item->windows, j),
                (origin_x + left + (gint)i * cell) * scale, origin_y * scale,
                cell * scale, MAX(20, height - 2) * scale);
    }
    /* Read-only geometry for accessibility / integration diagnostics. The
     * property is on our own panel window, never an arbitrary client/root. */
    if (GDK_IS_X11_WINDOW(window)) {
        Display *display = gdk_x11_display_get_xdisplay(gdk_window_get_display(window));
        unsigned long bounds[] = {(unsigned long)MAX(0, origin_x + left), (unsigned long)MAX(0, origin_y),
                                  (unsigned long)content, (unsigned long)height, tasks->items->len};
        XChangeProperty(display, GDK_WINDOW_XID(window), XInternAtom(display, "_OGUZDOWS_TASK_BOUNDS", False),
                        XA_CARDINAL, 32, PropModeReplace, (unsigned char *)bounds, 5);
    }
}

static void allocated(GtkWidget *widget, GtkAllocation *allocation, gpointer pointer) { (void)widget; (void)allocation; place(pointer); }
static gboolean configured(GtkWidget *widget, GdkEventConfigure *event, gpointer pointer) {
    (void)widget; (void)event; place(pointer); return FALSE;
}

static gboolean size_changed(XfcePanelPlugin *plugin, gint size, gpointer pointer) {
    (void)plugin; Tasks *tasks = pointer; tasks->size = size; queue_refresh(tasks); return TRUE;
}

static void composited(GdkScreen *screen, gpointer pointer) {
    Tasks *tasks = pointer;
    if (!tasks->top || tasks->disposing) return;
    GtkStyleContext *context = gtk_widget_get_style_context(tasks->top);
    if (gdk_screen_is_composited(screen)) gtk_style_context_remove_class(context, "oguzdows-solid-dock");
    else gtk_style_context_add_class(context, "oguzdows-solid-dock");
}
static void motion_changed(GObject *settings, GParamSpec *spec, gpointer pointer) {
    (void)settings; (void)spec; Tasks *tasks = pointer;
    for (guint i = 0; i < tasks->items->len; i++) retarget(g_ptr_array_index(tasks->items, i));
}
static void set_style(Tasks *tasks) {
    gchar *mode = xfconf_channel_get_string(tasks->channel, tasks->style_key, "mac");
    tasks->mac = !g_strcmp0(mode, "mac"); g_free(mode);
    xfce_panel_plugin_set_expand(tasks->plugin, !tasks->mac);
    tasks->top = gtk_widget_get_toplevel(GTK_WIDGET(tasks->plugin));
    GtkStyleContext *context = gtk_widget_get_style_context(tasks->top);
    gtk_style_context_remove_class(context, tasks->mac ? "oguzdows-taskbar" : "oguzdows-dock");
    gtk_style_context_add_class(context, tasks->mac ? "oguzdows-dock" : "oguzdows-taskbar");
    composited(gtk_widget_get_screen(tasks->top), tasks);
    queue_refresh(tasks);
}

static void property_changed(XfconfChannel *channel, const gchar *property, const GValue *value, gpointer pointer) {
    (void)channel; (void)value; Tasks *tasks = pointer;
    if (!g_strcmp0(property, tasks->style_key)) set_style(tasks);
}
static void pins_changed(GFileMonitor *monitor, GFile *file, GFile *other, GFileMonitorEvent event, gpointer pointer) {
    (void)monitor; (void)event; Tasks *tasks = pointer;
    gchar *name = g_file_get_basename(file), *destination = other ? g_file_get_basename(other) : NULL;
    if (!g_strcmp0(name, "pins.ini") || !g_strcmp0(destination, "pins.ini")) queue_refresh(tasks);
    if (!g_strcmp0(name, "desktop.json") || !g_strcmp0(destination, "desktop.json")) {
        tasks->motion = motion_preference();
        for (guint i = 0; i < tasks->items->len; i++) {
            Item *item = g_ptr_array_index(tasks->items, i);
            if (!tasks->motion) { item->bounce = 0; item->bounce_began = 0; }
            retarget(item);
        }
    }
    g_free(name); g_free(destination);
}

static void free_tasks(XfcePanelPlugin *plugin, gpointer pointer) {
    (void)plugin; Tasks *tasks = pointer; tasks->disposing = TRUE;
    if (tasks->refresh) g_source_remove(tasks->refresh);
    if (tasks->animation) g_source_remove(tasks->animation);
    clear_watches(tasks);
    g_signal_handlers_disconnect_by_data(tasks->screen, tasks);
    g_signal_handlers_disconnect_by_data(tasks->channel, tasks);
    g_signal_handlers_disconnect_by_data(gtk_settings_get_default(), tasks);
    g_signal_handlers_disconnect_by_data(gtk_widget_get_screen(GTK_WIDGET(tasks->plugin)), tasks);
    if (tasks->top) {
        g_signal_handlers_disconnect_by_data(tasks->top, tasks);
        GtkStyleContext *context = gtk_widget_get_style_context(tasks->top);
        gtk_style_context_remove_class(context, "oguzdows-dock"); gtk_style_context_remove_class(context, "oguzdows-taskbar");
        gtk_style_context_remove_class(context, "oguzdows-solid-dock");
    }
    g_signal_handlers_disconnect_by_data(tasks->fixed, tasks);
    gtk_widget_destroy(tasks->fixed);
    if (tasks->downloads_monitor) g_file_monitor_cancel(tasks->downloads_monitor);
    g_clear_object(&tasks->downloads_monitor);
    g_clear_object(&tasks->pins_monitor);
    g_ptr_array_unref(tasks->items); g_ptr_array_unref(tasks->watched);
    g_object_unref(tasks->handle); g_object_unref(tasks->channel);
    g_free(tasks->style_key); g_free(tasks);
}

static void construct(XfcePanelPlugin *plugin) {
    if (!GDK_IS_X11_DISPLAY(gdk_display_get_default())) {
        GtkWidget *label = gtk_label_new("Görev grubu X11 gerektirir");
        gtk_container_add(GTK_CONTAINER(plugin), label); gtk_widget_show(label); return;
    }
    Tasks *tasks = g_new0(Tasks, 1); tasks->plugin = plugin;
    tasks->size = xfce_panel_plugin_get_size(plugin); tasks->motion = motion_preference();
    tasks->items = g_ptr_array_new_with_free_func(item_free);
    tasks->watched = g_ptr_array_new_with_free_func(g_object_unref);
    tasks->channel = g_object_ref(xfconf_channel_get("xfce4-panel"));
    tasks->style_key = g_strdup_printf("%s/style", xfce_panel_plugin_get_property_base(plugin));
    tasks->handle = wnck_handle_new(WNCK_CLIENT_TYPE_PAGER);
    tasks->screen = wnck_handle_get_default_screen(tasks->handle);
    wnck_screen_force_update(tasks->screen);
    tasks->fixed = g_object_new(task_strip_get_type(), NULL);
    g_object_set_data(G_OBJECT(tasks->fixed), "tasks", tasks);
    gtk_container_add(GTK_CONTAINER(plugin), tasks->fixed);
    gtk_widget_show(tasks->fixed);
    g_signal_connect(tasks->fixed, "size-allocate", G_CALLBACK(allocated), tasks);
    g_signal_connect(plugin, "size-changed", G_CALLBACK(size_changed), tasks);
    g_signal_connect(plugin, "free-data", G_CALLBACK(free_tasks), tasks);
    g_signal_connect(tasks->channel, "property-changed", G_CALLBACK(property_changed), tasks);
    g_signal_connect(tasks->screen, "window-opened", G_CALLBACK(screen_changed), tasks);
    g_signal_connect(tasks->screen, "window-closed", G_CALLBACK(screen_changed), tasks);
    g_signal_connect(tasks->screen, "active-window-changed", G_CALLBACK(screen_changed), tasks);
    set_style(tasks);
    g_signal_connect(gtk_widget_get_screen(GTK_WIDGET(plugin)), "composited-changed", G_CALLBACK(composited), tasks);
    g_signal_connect(gtk_settings_get_default(), "notify::gtk-enable-animations", G_CALLBACK(motion_changed), tasks);
    g_signal_connect(tasks->top, "configure-event", G_CALLBACK(configured), tasks);
    gchar *directory = g_build_filename(g_get_user_config_dir(), "oguzdows", NULL);
    g_mkdir_with_parents(directory, 0700);
    GFile *file = g_file_new_for_path(directory); g_free(directory);
    tasks->pins_monitor = g_file_monitor_directory(file, G_FILE_MONITOR_WATCH_MOVES, NULL, NULL); g_object_unref(file);
    if (tasks->pins_monitor) g_signal_connect(tasks->pins_monitor, "changed", G_CALLBACK(pins_changed), tasks);
}

XFCE_PANEL_PLUGIN_REGISTER(construct)
