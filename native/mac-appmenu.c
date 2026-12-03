/* SPDX-License-Identifier: GPL-3.0-or-later
 * Independent GTK exported-GMenu consumer. Uses the active X11 window's
 * standard _GTK_* endpoints and unique SESSION bus owner, never a fabricated
 * File/Edit strip or arbitrary command. Unsupported apps keep local menus.
 * app/win/unity action groups are invoked by GTK only on a user's action.
 */
#include "mac-appmenu.h"
#include <gdk/gdkx.h>
#include <X11/Xatom.h>
#include <string.h>
struct OgAppMenu {
    guint refs, idle;
    gboolean closing;
    gulong xid;
    GtkWidget *slot, *bar;
    GDBusConnection *bus;
    GCancellable *cancel;
    GDBusMenuModel *model;
    GdkWindow *foreign;
};
static void refresh(OgAppMenu *menu);
static void publish(OgAppMenu *menu) {
    GtkWidget *top = gtk_widget_get_toplevel(menu->slot); GdkWindow *window = gtk_widget_get_window(top);
    gint x, y, root_x, root_y;
    if (!window || !GDK_IS_X11_WINDOW(window) || !gtk_widget_translate_coordinates(menu->slot, top, 0, 0, &x, &y)) return;
    gdk_window_get_origin(window, &root_x, &root_y);
    unsigned long bounds[] = {(unsigned long)MAX(0, root_x + x), (unsigned long)MAX(0, root_y + y),
        (unsigned long)(gtk_widget_get_visible(menu->slot) ? gtk_widget_get_allocated_width(menu->slot) : 0),
        (unsigned long)gtk_widget_get_allocated_height(menu->slot), menu->xid};
    Display *display = gdk_x11_display_get_xdisplay(gdk_window_get_display(window));
    XChangeProperty(display, GDK_WINDOW_XID(window), XInternAtom(display, "_OGUZDOWS_APP_MENU_BOUNDS", False),
        XA_CARDINAL, 32, PropModeReplace, (unsigned char *)bounds, 5);
}
static void allocated(GtkWidget *widget, GtkAllocation *allocation, gpointer pointer) { (void)widget; (void)allocation; publish(pointer); }
static void mapped(GtkWidget *widget, gpointer pointer) { (void)widget; publish(pointer); }
static OgAppMenu *ref_menu(OgAppMenu *menu) { menu->refs++; return menu; }
static void unref_menu(OgAppMenu *menu) {
    if (--menu->refs) return;
    g_clear_object(&menu->bus); g_clear_object(&menu->cancel); g_free(menu);
}
static gchar *property(OgAppMenu *menu, const gchar *key) {
    GdkDisplay *gdk = gdk_display_get_default(); Display *display = gdk_x11_display_get_xdisplay(gdk);
    Atom actual; int format; unsigned long count, extra; unsigned char *data = NULL;
    gdk_x11_display_error_trap_push(gdk);
    int result = XGetWindowProperty(display, menu->xid, XInternAtom(display, key, False), 0, 256, False,
        AnyPropertyType, &actual, &format, &count, &extra, &data);
    int error = gdk_x11_display_error_trap_pop(gdk);
    gchar *value = NULL;
    if (!error && result == Success && format == 8 && count && count <= 1024 && !extra && data
            && (actual == XA_STRING || actual == XInternAtom(display, "UTF8_STRING", False))
            && !memchr(data, '\0', count) && g_utf8_validate((const gchar *)data, (gssize)count, NULL))
        value = g_strndup((const gchar *)data, count);
    if (data) XFree(data);
    return value;
}
static void clear_model(OgAppMenu *menu) {
    if (menu->model) g_signal_handlers_disconnect_by_data(menu->model, menu);
    g_clear_object(&menu->model);
    GtkWidget *child = gtk_bin_get_child(GTK_BIN(menu->slot));
    if (child) gtk_widget_destroy(child); /* also remove ScrolledWindow's viewport */
    menu->bar = NULL; gtk_widget_hide(menu->slot); publish(menu);
}
static void populate(GMenuModel *model, gint position, gint removed, gint added, gpointer pointer) {
    (void)position; (void)removed; (void)added; OgAppMenu *menu = pointer;
    if (menu->closing || model != G_MENU_MODEL(menu->model)) return;
    /* Bound the exported top level and our panel footprint. Overflow is a
     * grouping of REAL model items, not an inert decorative menu label. */
    gint count = g_menu_model_get_n_items(model);
    if (menu->bar) gtk_menu_shell_bind_model(GTK_MENU_SHELL(menu->bar), NULL, NULL, FALSE);
    if (count < 1 || count > 16) { gtk_widget_hide(menu->slot); return; }
    GMenu *visible = g_menu_new(), *rest = g_menu_new();
    for (gint i = 0; i < count; i++) {
        GMenuItem *item = g_menu_item_new_from_model(model, i);
        g_menu_append_item(i < 3 ? visible : rest, item); g_object_unref(item);
    }
    if (count > 3) g_menu_append_submenu(visible, "Diğer", G_MENU_MODEL(rest));
    gtk_menu_shell_bind_model(GTK_MENU_SHELL(menu->bar), G_MENU_MODEL(visible), NULL, FALSE);
    gtk_widget_show_all(menu->bar);
    gtk_widget_show(gtk_bin_get_child(GTK_BIN(menu->slot))); gtk_widget_show(menu->slot);
    g_object_unref(visible); g_object_unref(rest);
}
static void actions(OgAppMenu *menu, const gchar *owner, const gchar *key, const gchar *prefix) {
    gchar *path = property(menu, key);
    if (path && g_variant_is_object_path(path)) {
        GDBusActionGroup *group = g_dbus_action_group_get(menu->bus, owner, path);
        gtk_widget_insert_action_group(menu->bar, prefix, G_ACTION_GROUP(group)); g_object_unref(group);
    }
    g_free(path);
}
static void refresh(OgAppMenu *menu) {
    clear_model(menu);
    if (menu->closing || !menu->xid || !menu->bus) return;
    gchar *owner = property(menu, "_GTK_UNIQUE_BUS_NAME"), *path = property(menu, "_GTK_MENUBAR_OBJECT_PATH");
    if (owner && g_dbus_is_unique_name(owner) && path && g_variant_is_object_path(path)) {
        menu->bar = gtk_menu_bar_new();
        gtk_style_context_add_class(gtk_widget_get_style_context(menu->bar), "oguzdows-app-menubar");
        gtk_container_add(GTK_CONTAINER(menu->slot), menu->bar);
        actions(menu, owner, "_GTK_APPLICATION_OBJECT_PATH", "app");
        actions(menu, owner, "_GTK_WINDOW_OBJECT_PATH", "win");
        actions(menu, owner, "_UNITY_OBJECT_PATH", "unity");
        menu->model = g_dbus_menu_model_get(menu->bus, owner, path);
        g_signal_connect(menu->model, "items-changed", G_CALLBACK(populate), menu);
        populate(G_MENU_MODEL(menu->model), 0, 0, 0, menu);
    }
    g_free(owner); g_free(path);
}
static gboolean refresh_idle(gpointer pointer) {
    OgAppMenu *menu = pointer; menu->idle = 0; refresh(menu); return G_SOURCE_REMOVE;
}
static GdkFilterReturn event(GdkXEvent *raw, GdkEvent *gdk_event, gpointer pointer) {
    (void)gdk_event; OgAppMenu *menu = pointer; XEvent *xevent = raw;
    if (!menu->closing && xevent->type == PropertyNotify && xevent->xproperty.window == menu->xid) {
        const gchar *keys[] = {"_GTK_UNIQUE_BUS_NAME", "_GTK_MENUBAR_OBJECT_PATH", "_GTK_APPLICATION_OBJECT_PATH", "_GTK_WINDOW_OBJECT_PATH", "_UNITY_OBJECT_PATH"};
        for (guint i = 0; i < G_N_ELEMENTS(keys); i++) if (xevent->xproperty.atom == XInternAtom(xevent->xproperty.display, keys[i], False)) {
            if (!menu->idle) menu->idle = g_idle_add(refresh_idle, menu);
            break;
        }
    }
    return GDK_FILTER_CONTINUE;
}
static void connected(GObject *source, GAsyncResult *result, gpointer pointer) {
    (void)source; OgAppMenu *menu = pointer; GDBusConnection *bus = g_bus_get_finish(result, NULL);
    if (!menu->closing && bus) { menu->bus = g_object_ref(bus); refresh(menu); }
    g_clear_object(&bus); unref_menu(menu);
}
OgAppMenu *og_appmenu_new(GtkWidget *box) {
    OgAppMenu *menu = g_new0(OgAppMenu, 1); menu->refs = 1; menu->cancel = g_cancellable_new();
    menu->slot = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(menu->slot), GTK_POLICY_NEVER, GTK_POLICY_NEVER);
    gtk_scrolled_window_set_propagate_natural_width(GTK_SCROLLED_WINDOW(menu->slot), TRUE);
    gtk_scrolled_window_set_max_content_width(GTK_SCROLLED_WINDOW(menu->slot), 280);
    gtk_scrolled_window_set_shadow_type(GTK_SCROLLED_WINDOW(menu->slot), GTK_SHADOW_NONE);
    gtk_widget_set_no_show_all(menu->slot, TRUE);
    gtk_box_pack_start(GTK_BOX(box), menu->slot, FALSE, FALSE, 0);
    g_signal_connect(menu->slot, "size-allocate", G_CALLBACK(allocated), menu);
    g_signal_connect(menu->slot, "map", G_CALLBACK(mapped), menu);
    gdk_window_add_filter(NULL, event, menu);
    g_bus_get(G_BUS_TYPE_SESSION, menu->cancel, connected, ref_menu(menu)); return menu;
}
void og_appmenu_set_window(OgAppMenu *menu, gulong xid) {
    if (!menu || menu->closing || xid == menu->xid) return;
    if (menu->foreign) g_clear_object(&menu->foreign);
    menu->xid = xid;
    if (xid) {
        menu->foreign = gdk_x11_window_foreign_new_for_display(gdk_display_get_default(), xid);
        if (menu->foreign) gdk_window_set_events(menu->foreign, gdk_window_get_events(menu->foreign) | GDK_PROPERTY_CHANGE_MASK);
    }
    refresh(menu);
}
void og_appmenu_free(OgAppMenu *menu) {
    if (!menu || menu->closing) return;
    menu->closing = TRUE; g_cancellable_cancel(menu->cancel);
    if (menu->idle) g_source_remove(menu->idle);
    gdk_window_remove_filter(NULL, event, menu); clear_model(menu); g_clear_object(&menu->foreign);
    g_signal_handlers_disconnect_by_data(menu->slot, menu);
    gtk_widget_destroy(menu->slot); menu->slot = NULL; unref_menu(menu);
}
