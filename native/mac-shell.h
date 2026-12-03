/* SPDX-License-Identifier: GPL-3.0-or-later
 * Original OğuzDows GTK surfaces. No WacOS code, assets or Windows hooks.
 */
#ifndef OGUZDOWS_MAC_SHELL_H
#define OGUZDOWS_MAC_SHELL_H
#include <gtk/gtk.h>
GtkWidget *og_mac_surface(GtkApplication *application, gboolean controls);
#ifdef OGUZDOWS_HUB_TEST
void og_mac_smoke(GtkWidget *window, const gchar *directory);
#endif
#endif
