#ifndef RUXEN_SETTINGS_FOCUS_H
#define RUXEN_SETTINGS_FOCUS_H
#include "ruxen-focus-ui.h"
static gboolean focus_settings_page(const char *page, GtkWidget *body) {
    if (g_strcmp0(page,"Concentration")) return FALSE;
    rxf_page(body); return TRUE;
}
#endif
