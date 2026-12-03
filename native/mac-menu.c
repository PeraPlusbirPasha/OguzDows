/* SPDX-License-Identifier: GPL-3.0-or-later
 * Original OğuzDows Xfce menu-strip component. Uses Wnck events, not polling
 * or injected hooks. Active-app menu is a real window-action menu, NOT a
 * fabricated global File/Edit menu. Search/control surfaces run on demand.
 */
#define _POSIX_C_SOURCE 200809L
#define WNCK_I_KNOW_THIS_IS_UNSTABLE
#include <gtk/gtk.h>
#include <gdk/gdkx.h>
#include <libwnck/libwnck.h>
#include <libxfce4panel/libxfce4panel.h>
#include <xfconf/xfconf.h>
#include <X11/Xatom.h>
#include <string.h>
#include "mac-appmenu.h"
#ifndef OGUZDOWS_HUB
#define OGUZDOWS_HUB "/usr/local/bin/oguzdows-hub"
#endif

typedef struct {
    XfcePanelPlugin *plugin;
    GtkWidget *box, *active, *title, *menu;
    WnckHandle *handle;
    WnckScreen *screen;
    WnckWindow *window;
    OgAppMenu *appmenu;
} Menu;
/* Like the existing Dock bounds: read-only accessibility/integration metadata
 * on our OWN panel window. No root/client property writes or window polling. */
static void publish(Menu *menu) {
    GtkWidget *top = gtk_widget_get_toplevel(menu->box);
    GdkWindow *native = gtk_widget_get_window(top);
    gint x, y, root_x, root_y;
    if (!native || !GDK_IS_X11_WINDOW(native) ||
            !gtk_widget_translate_coordinates(menu->box, top, 0, 0, &x, &y)) return;
    gdk_window_get_origin(native, &root_x, &root_y);
    Display *display = gdk_x11_display_get_xdisplay(gdk_window_get_display(native));
    unsigned long bounds[] = {(unsigned long)MAX(0, root_x + x), (unsigned long)MAX(0, root_y + y),
        (unsigned long)gtk_widget_get_allocated_width(menu->box), (unsigned long)gtk_widget_get_allocated_height(menu->box)};
    XChangeProperty(display, GDK_WINDOW_XID(native), XInternAtom(display,
        menu->active ? "_OGUZDOWS_MAC_ACTIVE_BOUNDS" : "_OGUZDOWS_MAC_CONTROL_BOUNDS", False),
        XA_CARDINAL, 32, PropModeReplace, (unsigned char *)bounds, 4);
    if (menu->active) {
        const gchar *name = gtk_label_get_text(GTK_LABEL(menu->title));
        gchar *limited = g_utf8_substring(name, 0, MIN(128, g_utf8_strlen(name, -1)));
        XChangeProperty(display, GDK_WINDOW_XID(native), XInternAtom(display, "_OGUZDOWS_MAC_ACTIVE_APP", False),
            XInternAtom(display, "UTF8_STRING", False), 8, PropModeReplace, (unsigned char *)limited, (gint)strlen(limited));
        g_free(limited);
    }
}
static void allocated(GtkWidget *widget, GtkAllocation *allocation, gpointer pointer) {
    (void)widget; (void)allocation; publish(pointer);
}
static void mapped(GtkWidget *widget, gpointer pointer) { (void)widget; publish(pointer); }
static void launch(GtkButton *button, gpointer pointer) {
    (void)pointer;
    const gchar *mode = g_object_get_data(G_OBJECT(button), "mode");
    gchar *argv[] = {OGUZDOWS_HUB, (gchar *)mode, NULL}; GError *error = NULL;
    if (!g_spawn_async(NULL, argv, NULL, G_SPAWN_DEFAULT, NULL, NULL, NULL, &error)) {
        GtkWidget *dialog = gtk_message_dialog_new(NULL, 0, GTK_MESSAGE_INFO, GTK_BUTTONS_CLOSE,
            "OğuzDows yerel paneli açılamadı");
        gtk_message_dialog_format_secondary_text(GTK_MESSAGE_DIALOG(dialog), "%s", error->message);
        g_signal_connect_swapped(dialog, "response", G_CALLBACK(gtk_widget_destroy), dialog);
        gtk_widget_show(dialog); g_clear_error(&error);
    }
}
static GtkWidget *launch_button(Menu *menu, const gchar *icon, const gchar *title, const gchar *mode) {
    GtkWidget *button = gtk_button_new_from_icon_name(icon, GTK_ICON_SIZE_MENU);
    gtk_style_context_add_class(gtk_widget_get_style_context(button), "oguzdows-menu-control");
    gtk_widget_set_tooltip_text(button, title); atk_object_set_name(gtk_widget_get_accessible(button), title);
    g_object_set_data_full(G_OBJECT(button), "mode", g_strdup(mode), g_free);
    gtk_box_pack_start(GTK_BOX(menu->box), button, FALSE, FALSE, 0);
    xfce_panel_plugin_add_action_widget(menu->plugin, button);
    g_signal_connect(button, "clicked", G_CALLBACK(launch), NULL);
    return button;
}
static const gchar *human_app_name(WnckWindow *window) {
    const gchar *group = window ? wnck_window_get_class_group_name(window) : NULL;
    const gchar *title = window ? wnck_window_get_name(window) : NULL;
    if (!group || !*group) return title && *title ? title : "Uygulama";
    gchar *lower = g_ascii_strdown(group, -1); const gchar *name = NULL;
    if (strstr(lower, "thunar")) name = "Dosyalar";
    else if (strstr(lower, "firefox")) name = "Firefox";
    else if (strstr(lower, "xfce4-terminal")) name = "Uçbirim";
    else if (strstr(lower, "welcome.py") || strstr(lower, "welcome_start.py") || strstr(lower, "org.oguzdows.rehber")) name = "OğuzDows Rehber";
    else if (strstr(lower, "desktop_center.py") || strstr(lower, "org.oguzdows.desktopcenter")) name = "OğuzDows Masaüstü Merkezi";
    else if (strstr(lower, "workbench.py") || strstr(lower, "org.oguzdows.workbench")) name = "OğuzDows Atölye";
    else if (strstr(lower, "bridge.py") || strstr(lower, "org.oguzdows.bridge")) name = "OğuzKöprü · Yakındaki Cihazlar";
    else if (strstr(lower, "store.py") || strstr(lower, "org.oguzdows.magaza")) name = "OğuzDows Mağaza";
    else if (strstr(lower, "updater.py") || strstr(lower, "org.oguzdows.guncelleyici")) name = "OğuzDows Güncelleyici";
    else if (strstr(lower, "devices.py") || strstr(lower, "org.oguzdows.cihazlar")) name = "OğuzDows Cihaz Merkezi";
    else if (strstr(lower, "compatibility.py") || strstr(lower, "org.oguzdows.uyumluluk")) name = "OğuzDows Uyumluluk";
    else if (strstr(lower, "culture.py") || strstr(lower, "org.oguzdows.imece")) name = "İmece · OğuzDows Araçları";
    /* Python's WM_CLASS can be generic. A supplied, branded window title is
     * a better human-facing name than the interpreter or a .py filename. */
    else if (title && g_str_has_prefix(title, "OğuzDows")) name = title;
    g_free(lower); return name ? name : group;
}
static void update_active(Menu *menu) {
    WnckWindow *window = wnck_screen_get_active_window(menu->screen);
    if (window && (wnck_window_is_skip_tasklist(window) || wnck_window_get_window_type(window) != WNCK_WINDOW_NORMAL)) window = NULL;
    if (menu->window != window) {
        if (menu->menu) gtk_widget_destroy(menu->menu);
        if (menu->window) g_signal_handlers_disconnect_by_data(menu->window, menu);
        g_set_object(&menu->window, window);
    }
    const gchar *name = window ? human_app_name(window) : "Masaüstü";
    gtk_label_set_text(GTK_LABEL(menu->title), name);
    og_appmenu_set_window(menu->appmenu, window ? wnck_window_get_xid(window) : 0);
    gtk_widget_set_tooltip_text(menu->active, window ? "Etkin uygulama · pencere işlemleri (global uygulama menüsü değil)" : "Masaüstü · hızlı arama");
    atk_object_set_name(gtk_widget_get_accessible(menu->active), name);
    publish(menu);
}
static void active_changed(WnckScreen *screen, WnckWindow *previous, gpointer pointer) {
    (void)screen; (void)previous; update_active(pointer);
}
static void menu_destroyed(GtkWidget *closed, gpointer pointer) {
    Menu *menu = pointer;
    if (menu->menu == closed) menu->menu = NULL;
    /* A widget can be disposed after the panel plugin has already gone. */
    g_signal_handlers_disconnect_by_data(closed, menu);
}
static void active_clicked(GtkButton *button, gpointer pointer) {
    Menu *menu = pointer;
    if (!menu->window) {
        g_object_set_data(G_OBJECT(button), "mode", "--search"); launch(button, NULL); return;
    }
    if (menu->menu) gtk_widget_destroy(menu->menu);
    menu->menu = wnck_action_menu_new(menu->window);
    g_signal_connect(menu->menu, "destroy", G_CALLBACK(menu_destroyed), menu);
    gtk_widget_show_all(menu->menu);
    gtk_menu_popup_at_widget(GTK_MENU(menu->menu), GTK_WIDGET(button), GDK_GRAVITY_SOUTH_WEST, GDK_GRAVITY_NORTH_WEST, NULL);
}
static void free_menu(XfcePanelPlugin *plugin, gpointer pointer) {
    (void)plugin; Menu *menu = pointer;
    GdkWindow *native = gtk_widget_get_window(gtk_widget_get_toplevel(menu->box));
    if (native && !gdk_window_is_destroyed(native)) {
        gdk_property_delete(native, gdk_atom_intern_static_string(menu->active ?
            "_OGUZDOWS_MAC_ACTIVE_BOUNDS" : "_OGUZDOWS_MAC_CONTROL_BOUNDS"));
        if (menu->active) gdk_property_delete(native, gdk_atom_intern_static_string("_OGUZDOWS_MAC_ACTIVE_APP"));
    }
    if (menu->menu) gtk_widget_destroy(menu->menu);
    if (menu->window) g_signal_handlers_disconnect_by_data(menu->window, menu);
    if (menu->screen) g_signal_handlers_disconnect_by_data(menu->screen, menu);
    og_appmenu_free(menu->appmenu);
    g_clear_object(&menu->window); g_clear_object(&menu->handle);
    gtk_widget_destroy(menu->box); g_free(menu);
}
static void construct(XfcePanelPlugin *plugin) {
    Menu *menu = g_new0(Menu, 1); menu->plugin = plugin;
    menu->box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 2);
    gtk_container_add(GTK_CONTAINER(plugin), menu->box);
    XfconfChannel *channel = xfconf_channel_get("xfce4-panel");
    gchar *key = g_strconcat(xfce_panel_plugin_get_property_base(plugin), "/role", NULL);
    gchar *role = xfconf_channel_get_string(channel, key, "active"); g_free(key);
    if (!strcmp(role, "controls")) {
        launch_button(menu, "system-search-symbolic", "Hızlı Arama · Super + Boşluk", "--search");
        launch_button(menu, "preferences-system-symbolic", "Denetim Merkezi · Super + virgül", "--controls");
    } else if (GDK_IS_X11_DISPLAY(gdk_display_get_default())) {
        menu->handle = wnck_handle_new(WNCK_CLIENT_TYPE_PAGER);
        menu->screen = wnck_handle_get_default_screen(menu->handle);
        menu->active = gtk_button_new(); menu->title = gtk_label_new("Masaüstü");
        gtk_label_set_max_width_chars(GTK_LABEL(menu->title), 18);
        gtk_label_set_ellipsize(GTK_LABEL(menu->title), PANGO_ELLIPSIZE_END);
        gtk_container_add(GTK_CONTAINER(menu->active), menu->title);
        gtk_style_context_add_class(gtk_widget_get_style_context(menu->active), "oguzdows-active-app");
        gtk_box_pack_start(GTK_BOX(menu->box), menu->active, FALSE, FALSE, 0);
        xfce_panel_plugin_add_action_widget(plugin, menu->active);
        g_signal_connect(menu->active, "clicked", G_CALLBACK(active_clicked), menu);
        g_signal_connect(menu->screen, "active-window-changed", G_CALLBACK(active_changed), menu);
        menu->appmenu = og_appmenu_new(menu->box);
        wnck_screen_force_update(menu->screen); update_active(menu);
    } else gtk_box_pack_start(GTK_BOX(menu->box), gtk_label_new("OğuzDows"), FALSE, FALSE, 0);
    g_free(role);
    g_signal_connect(plugin, "free-data", G_CALLBACK(free_menu), menu);
    g_signal_connect(menu->box, "size-allocate", G_CALLBACK(allocated), menu);
    g_signal_connect(menu->box, "map", G_CALLBACK(mapped), menu);
    gtk_widget_show_all(menu->box);
}
XFCE_PANEL_PLUGIN_REGISTER(construct)
