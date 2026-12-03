/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef OGUZDOWS_MAC_APPMENU_H
#define OGUZDOWS_MAC_APPMENU_H
#include <gtk/gtk.h>
typedef struct OgAppMenu OgAppMenu;
OgAppMenu *og_appmenu_new(GtkWidget *box);
void og_appmenu_set_window(OgAppMenu *menu, gulong xid);
void og_appmenu_free(OgAppMenu *menu);
#endif
