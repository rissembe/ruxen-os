/* Barre de tâches Ruxen : rail ancré au bord, lanceur, groupes et applications.
   L'ordre, les groupes et la taille choisie sont enregistrés par utilisateur. */
#include "ruxen-taskbar-style.h"
typedef struct {
  const char *id, *title, *icon, *command, *match_class, *match_title;
} DockApp;
static const DockApp dock_catalog[] = {
    {"files", "Fichiers", "ruxen-files",
     "/usr/bin/ruxen-run /usr/bin/ruxen-desktop --files", NULL, "Fichiers"},
    {"browser", "Navigateur", "ruxen-navigateur",
     "/usr/bin/ruxen-run /usr/bin/ruxen-navigateur", "navigateur-ruxen", NULL},
    {"browser-lite", "Navigateur léger", "ruxen-browser",
     "/usr/bin/ruxen-run /usr/bin/ruxen-browser", "ruxen-browser", NULL},
    {"terminal", "Terminal", "ruxen-terminal",
     "/usr/bin/ruxen-run /usr/bin/ruxen-desktop --terminal", NULL, "Terminal"},
    {"editor", "Éditeur de texte", "ruxen-notes",
     "/usr/bin/ruxen-run /usr/bin/ruxen-desktop --editor", NULL,
     "Éditeur de texte"},
    {"settings", "Paramètres", "ruxen-settings",
     "/usr/bin/ruxen-run /usr/bin/ruxen-desktop --settings", NULL,
     "Paramètres"},
    {"store", "Boutique", "ruxen-store",
     "/usr/bin/ruxen-run /usr/bin/ruxen-desktop --store", NULL, "Boutique"},
    {"clock", "Horloge", "preferences-system-time-symbolic",
     "/usr/bin/ruxen-run /usr/bin/ruxen-desktop --clock", NULL, "Horloge"},
    {"calendar", "Calendrier", "x-office-calendar-symbolic",
     "/usr/bin/ruxen-run /usr/bin/ruxen-desktop --calendar", NULL, "Calendrier"},
    {"weather", "Météo", "weather-few-clouds-symbolic",
     "/usr/bin/ruxen-run /usr/bin/ruxen-desktop --weather", NULL, "Météo"},
    {"calculator", "Calculatrice", "accessories-calculator",
     "/usr/bin/ruxen-run /usr/bin/ruxen-desktop --calc", "ruxen-calculator", "Calculatrice"},
    {"video", "Lecteur multimédia", "multimedia-video-player",
     "/usr/bin/ruxen-run /usr/bin/ruxen-media", "ruxen-media", NULL},
    {"tasks", "Gestionnaire des tâches", "utilities-system-monitor",
     "/usr/bin/ruxen-run /usr/bin/ruxen-tasks", "ruxen-tasks", NULL},
    {"mail", "Courrier", "ruxen-mail", "/usr/bin/ruxen-run /usr/bin/ruxen-mail",
     "ruxen-mail", NULL},
    {"writer", "LibreOffice Writer", "libreoffice-writer",
     "/usr/bin/ruxen-run /usr/bin/libreoffice --writer", "libreoffice-writer",
     NULL},
    {"calc", "LibreOffice Calc", "libreoffice-calc",
     "/usr/bin/ruxen-run /usr/bin/libreoffice --calc", "libreoffice-calc",
     NULL},
    {"vlc", "VLC", "vlc", "/usr/bin/ruxen-run /usr/bin/vlc", "vlc", NULL},
};
static const char dock_default_pins[] =
    "files;browser;terminal;editor;settings;store";

typedef struct {
  char *key;          /* identifiant catalogue ou « class:<wmclass> » */
  char *title, *icon, *command;
  GdkPixbuf *pixbuf;  /* icône de la fenêtre si rien d'autre */
  gboolean pinned, active;
  GArray *windows;    /* Window */
} DockItem;
static GPtrArray *dock_items;
static GtkWidget *dock_box, *dock_row, *dock_scroll, *dock_frame, *dock_body;
static GtkWidget *dock_grip_cross, *dock_grip_first, *dock_grip_last;
static GtkWidget *dock_start_button, *dock_first_zone, *dock_last_zone, *dock_track;
static int dock_thickness, dock_min_span;
static char *dock_signature;
static int dock_pixels = 23;
static gboolean dock_menu_open, dock_geometry_drag;
static GtkWidget *dock_pressed, *dock_insert_target;
static gboolean dock_dragging_app, dock_insert_after;
static double dock_press_x, dock_press_y;


static const DockApp *dock_find(const char *id) {
  for (guint i = 0; i < G_N_ELEMENTS(dock_catalog); i++)
    if (!strcmp(dock_catalog[i].id, id))
      return &dock_catalog[i];
  return NULL;
}
static void dock_item_free(gpointer p) {
  DockItem *it = p;
  g_free(it->key);
  g_free(it->title);
  g_free(it->icon);
  g_free(it->command);
  g_clear_object(&it->pixbuf);
  g_array_unref(it->windows);
  g_free(it);
}
static char **dock_pins(void) {
  char *v = pref_string("dock-pinned", dock_default_pins);
  char **list = g_strsplit(v, ";", -1);
  g_free(v);
  return list;
}
static void dock_pins_save(char **list) {
  GString *s = g_string_new(NULL);
  for (int i = 0; list[i]; i++)
    if (*list[i]) {
      if (s->len)
        g_string_append_c(s, ';');
      g_string_append(s, list[i]);
    }
  pref_set("dock-pinned", s->str);
  g_string_free(s, TRUE);
}

/* ---- Lecture des fenêtres X ---- */
static unsigned char *dock_prop(Display *d, Window w, const char *name,
                                Atom type, unsigned long *count) {
  Atom actual;
  int format;
  unsigned long left;
  unsigned char *data = NULL;
  *count = 0;
  if (XGetWindowProperty(d, w, XInternAtom(d, name, False), 0, 1 << 20, False,
                         type, &actual, &format, count, &left,
                         &data) != Success) {
    *count = 0;
    return NULL;
  }
  return data;
}
static gboolean dock_window_skipped(Display *d, Window w) {
  unsigned long n;
  Atom *types = (Atom *)dock_prop(d, w, "_NET_WM_WINDOW_TYPE", XA_ATOM, &n);
  gboolean skip = FALSE;
  for (unsigned long i = 0; types && i < n; i++) {
    char *t = XGetAtomName(d, types[i]);
    if (t && (strstr(t, "DOCK") || strstr(t, "DESKTOP") || strstr(t, "SPLASH") ||
              strstr(t, "MENU") || strstr(t, "TOOLTIP") ||
              strstr(t, "NOTIFICATION")))
      skip = TRUE;
    if (t)
      XFree(t);
  }
  if (types)
    XFree(types);
  Atom *state = (Atom *)dock_prop(d, w, "_NET_WM_STATE", XA_ATOM, &n);
  Atom skip_tb = XInternAtom(d, "_NET_WM_STATE_SKIP_TASKBAR", False);
  for (unsigned long i = 0; state && i < n; i++)
    if (state[i] == skip_tb)
      skip = TRUE;
  if (state)
    XFree(state);
  return skip;
}
static char *dock_window_title(Display *d, Window w) {
  unsigned long n;
  unsigned char *u = dock_prop(d, w, "_NET_WM_NAME",
                               XInternAtom(d, "UTF8_STRING", False), &n);
  char *title = NULL;
  if (u && n)
    title = g_strndup((char *)u, n);
  if (u)
    XFree(u);
  if (!title) {
    char *name = NULL;
    if (XFetchName(d, w, &name) && name) {
      title = g_strdup(name);
      XFree(name);
    }
  }
  return title ? title : g_strdup("");
}
static GdkPixbuf *dock_window_icon(Display *d, Window w, int size) {
  unsigned long n;
  unsigned long *data =
      (unsigned long *)dock_prop(d, w, "_NET_WM_ICON", XA_CARDINAL, &n);
  GdkPixbuf *best = NULL;
  unsigned long bw = 0, off = 0;
  while (data && off + 2 < n) {
    unsigned long iw = data[off], ih = data[off + 1];
    if (!iw || !ih || off + 2 + iw * ih > n)
      break;
    if (!best || (iw >= (unsigned long)size && (bw < (unsigned long)size || iw < bw)) ||
        (bw < (unsigned long)size && iw > bw)) {
      g_clear_object(&best);
      guchar *px = g_malloc(iw * ih * 4);
      for (unsigned long i = 0; i < iw * ih; i++) {
        unsigned long argb = data[off + 2 + i];
        px[i * 4] = (argb >> 16) & 255;
        px[i * 4 + 1] = (argb >> 8) & 255;
        px[i * 4 + 2] = argb & 255;
        px[i * 4 + 3] = (argb >> 24) & 255;
      }
      best = gdk_pixbuf_new_from_data(px, GDK_COLORSPACE_RGB, TRUE, 8, iw, ih,
                                      iw * 4, (GdkPixbufDestroyNotify)g_free,
                                      NULL);
      bw = iw;
    }
    off += 2 + iw * ih;
  }
  if (data)
    XFree(data);
  if (best && bw != (unsigned long)size) {
    GdkPixbuf *s =
        gdk_pixbuf_scale_simple(best, size, size, GDK_INTERP_BILINEAR);
    g_object_unref(best);
    best = s;
  }
  return best;
}
static DockItem *dock_item_new(const char *key, gboolean pinned) {
  DockItem *it = g_new0(DockItem, 1);
  it->key = g_strdup(key);
  it->pinned = pinned;
  it->windows = g_array_new(FALSE, FALSE, sizeof(Window));
  const DockApp *app = dock_find(key);
  if (app) {
    it->title = g_strdup(app->title);
    it->icon = g_strdup(app->icon);
    it->command = g_strdup(app->command);
  } else if (g_str_has_prefix(key, "class:")) {
    it->title = g_strdup(key + 6);
    /* Retrouver l'app installée (.desktop) pour l'icône et la commande. */
    char *lower = g_ascii_strdown(key + 6, -1);
    /* Sans gio-unix : on parcourt les apps installées et on compare l'id
       du .desktop ou le nom de l'exécutable à la classe de la fenêtre. */
    GAppInfo *info = NULL;
    GList *all = g_app_info_get_all();
    for (GList *l = all; l && !info; l = l->next) {
      const char *id = g_app_info_get_id(l->data),
                 *exe = g_app_info_get_executable(l->data);
      char *base = exe ? g_path_get_basename(exe) : NULL;
      char *idl = id ? g_ascii_strdown(id, -1) : NULL;
      if ((base && !g_ascii_strcasecmp(base, lower)) ||
          (idl && (g_str_has_prefix(idl, lower) || strstr(idl, lower))))
        info = g_object_ref(l->data);
      g_free(base);
      g_free(idl);
    }
    g_list_free_full(all, g_object_unref);
    if (info) {
      g_free(it->title);
      it->title = g_strdup(g_app_info_get_display_name(info));
      GIcon *gi = g_app_info_get_icon(info);
      if (G_IS_THEMED_ICON(gi))
        it->icon = g_strdup(g_themed_icon_get_names(G_THEMED_ICON(gi))[0]);
      const char *exe = g_app_info_get_executable(info);
      if (exe) {
        char *path = g_find_program_in_path(exe);
        if (path)
          it->command = g_strdup_printf("/usr/bin/ruxen-run %s", path);
        g_free(path);
      }
      g_object_unref(info);
    }
    g_free(lower);
  } else {
    it->title = g_strdup(key);
  }
  return it;
}
static gboolean dock_item_matches(DockItem *it, const char *klass,
                                  const char *title) {
  const DockApp *app = dock_find(it->key);
  if (app) {
    if (app->match_class && klass && !g_ascii_strcasecmp(klass, app->match_class))
      return TRUE;
    /* Les apps Ruxen intégrées partagent le binaire ruxen-desktop : le titre
       de la fenêtre les distingue. */
    if (app->match_title && title &&
        (!strcmp(title, app->match_title) ||
         g_str_has_suffix(title, app->match_title)))
      return TRUE;
    return FALSE;
  }
  return klass && g_str_has_prefix(it->key, "class:") &&
         !g_ascii_strcasecmp(it->key + 6, klass);
}

/* ---- Actions sur les fenêtres ---- */
static void dock_client_message(Window w, const char *type, long a0, long a1) {
  Display *d = GDK_DISPLAY_XDISPLAY(gdk_display_get_default());
  XEvent e = {0};
  e.xclient.type = ClientMessage;
  e.xclient.window = w;
  e.xclient.message_type = XInternAtom(d, type, False);
  e.xclient.format = 32;
  e.xclient.data.l[0] = a0;
  e.xclient.data.l[1] = a1;
  XSendEvent(d, DefaultRootWindow(d), False,
             SubstructureRedirectMask | SubstructureNotifyMask, &e);
  XFlush(d);
}
static void dock_activate(DockItem *it) {
  if (!it->windows->len) {
    if (it->command)
      launch(it->command);
    return;
  }
  Display *d = GDK_DISPLAY_XDISPLAY(gdk_display_get_default());
  if (it->active) {
    for (guint i = 0; i < it->windows->len; i++)
      XIconifyWindow(d, g_array_index(it->windows, Window, i),
                     DefaultScreen(d));
    XFlush(d);
    return;
  }
  for (guint i = 0; i < it->windows->len; i++)
    dock_client_message(g_array_index(it->windows, Window, i),
                        "_NET_ACTIVE_WINDOW", 2, CurrentTime);
}
static void dock_rebuild(void);
static gboolean dock_rebuild_later(gpointer unused) {
  (void)unused;
  g_clear_pointer(&dock_signature, g_free);
  dock_rebuild();
  return G_SOURCE_REMOVE;
}
static void dock_save_number(const char *key, int value) {
  char text[24];
  g_snprintf(text, sizeof text, "%d", value);
  pref_set(key, text);
}
static int dock_read_number(const char *key, int fallback, int low, int high) {
  char *text = pref_string(key, ""), *end = NULL;
  gint64 value = g_ascii_strtoll(text, &end, 10);
  int result = *text && end && !*end ? (int)CLAMP(value, low, high) : fallback;
  g_free(text);
  return result;
}
static void dock_group_toggle(GtkMenuItem *m, gpointer data) {
  (void)m;
  const char *key = data;
  char *previous = pref_string("dock-breaks", "");
  char **values = g_strsplit(previous, ";", -1);
  GString *result = g_string_new("");
  gboolean removed = FALSE;
  for (int i = 0; values[i]; i++) {
    if (!strcmp(values[i], key)) { removed = TRUE; continue; }
    if (!*values[i]) continue;
    if (result->len) g_string_append_c(result, ';');
    g_string_append(result, values[i]);
  }
  if (!removed) {
    if (result->len) g_string_append_c(result, ';');
    g_string_append(result, key);
  }
  pref_set("dock-breaks", result->str);
  g_string_free(result, TRUE);
  g_strfreev(values);
  g_free(previous);
}
static gboolean dock_group_exists(const char *key) {
  char *value = pref_string("dock-breaks", "");
  char **groups = g_strsplit(value, ";", -1);
  gboolean found = g_strv_contains((const gchar *const *)groups, key);
  g_strfreev(groups);
  g_free(value);
  return found;
}
static void dock_toggle_pin(GtkMenuItem *m, gpointer key) {
  (void)m;
  char **list = dock_pins();
  GPtrArray *out = g_ptr_array_new();
  gboolean found = FALSE;
  for (int i = 0; list[i]; i++)
    if (!strcmp(list[i], key))
      found = TRUE;
    else
      g_ptr_array_add(out, list[i]);
  if (!found)
    g_ptr_array_add(out, key);
  g_ptr_array_add(out, NULL);
  dock_pins_save((char **)out->pdata);
  g_ptr_array_free(out, TRUE);
  g_strfreev(list);
  g_idle_add(dock_rebuild_later, NULL);
}
static void dock_move(const char *key, int delta) {
  char **list = dock_pins();
  int n = g_strv_length(list);
  for (int i = 0; i < n; i++)
    if (!strcmp(list[i], key)) {
      int j = CLAMP(i + delta, 0, n - 1);
      char *t = list[i];
      list[i] = list[j];
      list[j] = t;
      break;
    }
  dock_pins_save(list);
  g_strfreev(list);
  g_idle_add(dock_rebuild_later, NULL);
}
static void dock_move_left(GtkMenuItem *m, gpointer key) {
  (void)m;
  dock_move(key, -1);
}
static void dock_move_right(GtkMenuItem *m, gpointer key) {
  (void)m;
  dock_move(key, 1);
}
static void dock_new_window(GtkMenuItem *m, gpointer item) {
  (void)m;
  DockItem *it = item;
  if (it->command)
    launch(it->command);
}
static void dock_close_all(GtkMenuItem *m, gpointer item) {
  (void)m;
  DockItem *it = item;
  for (guint i = 0; i < it->windows->len; i++)
    dock_client_message(g_array_index(it->windows, Window, i),
                        "_NET_CLOSE_WINDOW", CurrentTime, 2);
}
static void dock_menu_add(GtkWidget *menu, const char *text, GCallback cb,
                          gpointer data) {
  GtkWidget *mi = gtk_menu_item_new_with_label(text);
  g_signal_connect(mi, "activate", cb, data);
  gtk_menu_shell_append(GTK_MENU_SHELL(menu), mi);
}
static gboolean dock_menu_release(gpointer menu) {
  gtk_widget_destroy(menu);
  dock_menu_open = FALSE;
  return G_SOURCE_REMOVE;
}
static void dock_menu_closed(GtkWidget *menu, gpointer unused) {
  g_clear_pointer(&dock_signature, g_free);
  (void)unused;
  g_idle_add(dock_menu_release, menu);
}
static void dock_insertion_target(GtkWidget *target, gboolean after) {
  if (dock_insert_target) {
    GtkStyleContext *style = gtk_widget_get_style_context(dock_insert_target);
    gtk_style_context_remove_class(style, "rail-insert-before");
    gtk_style_context_remove_class(style, "rail-insert-after");
  }
  dock_insert_target = target;
  dock_insert_after = after;
  if (target)
    gtk_style_context_add_class(gtk_widget_get_style_context(target),
                                after ? "rail-insert-after" : "rail-insert-before");
}
static gboolean dock_app_motion(GtkWidget *w, GdkEventMotion *e, gpointer item) {
  DockItem *it = item;
  if (w != dock_pressed || !(e->state & GDK_BUTTON1_MASK)) return FALSE;
  if (!dock_dragging_app) {
    if (ABS(e->x_root-dock_press_x) + ABS(e->y_root-dock_press_y) < 7)
      return TRUE;
    dock_dragging_app = TRUE;
    gtk_widget_set_opacity(w, .62);
  }
  /* A running app can be pinned by drag only if there is a reusable launcher. */
  if (!it->pinned && !it->command) return TRUE;
  int root_x, root_y, scx, scy;
  gtk_window_get_position(GTK_WINDOW(window), &root_x, &root_y);
  if (!gtk_widget_translate_coordinates(dock_scroll, window, 0, 0, &scx, &scy))
    return TRUE;
  GtkAllocation vis;
  gtk_widget_get_allocation(dock_scroll, &vis);
  if (e->x_root < root_x+scx-10 || e->x_root > root_x+scx+vis.width+10 ||
      e->y_root < root_y+scy-14 || e->y_root > root_y+scy+vis.height+14) {
    dock_insertion_target(NULL, FALSE);
    return TRUE;
  }
  gboolean vertical = dock_vertical();
  double pointer = vertical ? e->y_root-root_y : e->x_root-root_x;
  GtkWidget *before = NULL, *last = NULL;
  GList *children = gtk_container_get_children(GTK_CONTAINER(dock_box));
  for (GList *row = children; row; row = row->next) {
    GtkWidget *child = row->data;
    DockItem *candidate = g_object_get_data(G_OBJECT(child), "rx-dock-item");
    if (!candidate || !candidate->pinned || child == w) continue;
    int x, y;
    GtkAllocation ca;
    if (!gtk_widget_translate_coordinates(child, window, 0, 0, &x, &y)) continue;
    gtk_widget_get_allocation(child, &ca);
    if (pointer < (vertical ? y+ca.height/2. : x+ca.width/2.)) {
      before = child;
      break;
    }
    last = child;
  }
  g_list_free(children);
  dock_insertion_target(before ? before : last, before == NULL);
  return TRUE;
}
static void dock_drop_pin(const DockItem *drag, const DockItem *target, gboolean after) {
  if (!target || !target->pinned || !strcmp(drag->key, target->key)) return;
  char **list = dock_pins();
  GPtrArray *out = g_ptr_array_new();
  for (int i = 0; list[i]; i++) {
    if (!strcmp(list[i], drag->key)) continue;
    gboolean match = !strcmp(list[i], target->key);
    if (match && !after) g_ptr_array_add(out, drag->key);
    g_ptr_array_add(out, list[i]);
    if (match && after) g_ptr_array_add(out, drag->key);
  }
  g_ptr_array_add(out, NULL);
  dock_pins_save((char **)out->pdata);
  g_ptr_array_free(out, TRUE);
  g_strfreev(list);
  g_idle_add(dock_rebuild_later, NULL);
}
static gboolean dock_app_release(GtkWidget *w, GdkEventButton *e, gpointer item) {
  if (e->button != 1 || w != dock_pressed) return FALSE;
  gboolean moved = dock_dragging_app;
  DockItem *dest = dock_insert_target ? g_object_get_data(G_OBJECT(dock_insert_target), "rx-dock-item") : NULL;
  gboolean after = dock_insert_after;
  dock_insertion_target(NULL, FALSE);
  dock_pressed = NULL;
  dock_dragging_app = FALSE;
  gtk_widget_set_opacity(w, 1);
  if (gtk_widget_has_grab(w)) gtk_grab_remove(w);
  if (moved) dock_drop_pin(item, dest, after);
  else dock_activate(item);
  return TRUE;
}
static gboolean dock_press(GtkWidget *w, GdkEventButton *e, gpointer item) {
  DockItem *it = item;
  if (e->type != GDK_BUTTON_PRESS)
    return TRUE;
  if (e->button == 1) {
    dock_pressed = w;
    dock_dragging_app = FALSE;
    dock_press_x = e->x_root;
    dock_press_y = e->y_root;
    gtk_grab_add(w);
    return TRUE;
  }
  if (e->button == 2 && it->command) {
    launch(it->command);
    return TRUE;
  }
  if (e->button != 3)
    return FALSE;
  GtkWidget *menu = gtk_menu_new();
  /* Le menu est détruit avant la prochaine reconstruction du dock : les
     pointeurs vers l'élément restent valides pendant son affichage. */
  char *key = g_strdup(it->key);
  g_object_set_data_full(G_OBJECT(menu), "key", key, g_free);
  GtkWidget *head = gtk_menu_item_new_with_label(it->title);
  gtk_widget_set_sensitive(head, FALSE);
  gtk_menu_shell_append(GTK_MENU_SHELL(menu), head);
  gtk_menu_shell_append(GTK_MENU_SHELL(menu), gtk_separator_menu_item_new());
  if (it->windows->len && it->command)
    dock_menu_add(menu, "Nouvelle fenêtre", G_CALLBACK(dock_new_window), it);
  dock_menu_add(menu, it->pinned ? "Retirer du dock" : "Garder dans le dock",
                G_CALLBACK(dock_toggle_pin), key);
  if (it->pinned) {
    dock_menu_add(menu, "Déplacer vers la gauche", G_CALLBACK(dock_move_left),
                  key);
    dock_menu_add(menu, "Déplacer vers la droite", G_CALLBACK(dock_move_right),
                  key);
    dock_menu_add(menu, dock_group_exists(key) ? "Enlever la séparation" : "Séparer avant cette app",
                  G_CALLBACK(dock_group_toggle), key);
  }
  if (it->windows->len) {
    gtk_menu_shell_append(GTK_MENU_SHELL(menu), gtk_separator_menu_item_new());
    dock_menu_add(menu,
                  it->windows->len > 1 ? "Fermer toutes les fenêtres"
                                       : "Fermer",
                  G_CALLBACK(dock_close_all), it);
  }
  /* « selection-done » arrive après l'activation de l'entrée choisie ; tant
     que le menu est ouvert, le dock ne se reconstruit pas (pointeurs sûrs). */
  dock_menu_open = TRUE;
  g_signal_connect(menu, "selection-done", G_CALLBACK(dock_menu_closed), NULL);
  gtk_widget_show_all(menu);
  GdkGravity anchor = dock_edge == DOCK_TOP ? GDK_GRAVITY_SOUTH :
                      dock_edge == DOCK_LEFT ? GDK_GRAVITY_EAST :
                      dock_edge == DOCK_RIGHT ? GDK_GRAVITY_WEST : GDK_GRAVITY_NORTH;
  GdkGravity gravity = dock_edge == DOCK_TOP ? GDK_GRAVITY_NORTH :
                       dock_edge == DOCK_LEFT ? GDK_GRAVITY_WEST :
                       dock_edge == DOCK_RIGHT ? GDK_GRAVITY_EAST : GDK_GRAVITY_SOUTH;
  gtk_menu_popup_at_widget(GTK_MENU(menu), w, anchor, gravity, (GdkEvent *)e);
  return TRUE;
}
/* Indicateur sous l'icône : point ambre (ouverte), trait (active). */
static gboolean dock_indicator(GtkWidget *w, cairo_t *cr, gpointer item) {
  DockItem *it = item;
  if (!it->windows->len)
    return FALSE;
  GtkAllocation a;
  gtk_widget_get_allocation(w, &a);
  cairo_set_source_rgba(cr, .47, .69, 1, it->active ? 1 : .73);
  double wd = it->active ? 14 : 5, x = (a.width - wd) / 2, y = a.height - 5,
         r = 2;
  cairo_new_sub_path(cr);
  cairo_arc(cr, x + wd - r, y + r, r, -G_PI / 2, G_PI / 2);
  cairo_arc(cr, x + r, y + r, r, G_PI / 2, 3 * G_PI / 2);
  cairo_close_path(cr);
  cairo_fill(cr);
  return FALSE;
}
typedef struct { GtkWidget *button, *popup; char *label; guint timer; } RxDockTip;
static void dock_tip_clear(RxDockTip *tip) {
  if (tip->timer) { g_source_remove(tip->timer); tip->timer = 0; }
  if (tip->popup) { gtk_widget_destroy(tip->popup); tip->popup = NULL; }
}
static void dock_tip_free(gpointer data) {
  RxDockTip *tip = data;
  dock_tip_clear(tip); g_free(tip->label); g_free(tip);
}
static void dock_tip_unmap(GtkWidget *w, gpointer data) {
  (void)w; dock_tip_clear(data);
}
static gboolean dock_tip_show(gpointer data) {
  RxDockTip *tip = data;
  tip->timer = 0;
  if (!gtk_widget_get_mapped(tip->button) || !dock_revealed || dock_menu_open ||
      dock_geometry_drag || dock_pressed) return G_SOURCE_REMOVE;
  GtkWidget *top = gtk_widget_get_toplevel(tip->button);
  int bx, by, tx, ty, tw, th;
  GtkAllocation a;
  if (!gtk_widget_translate_coordinates(tip->button, top, 0, 0, &bx, &by)) return G_SOURCE_REMOVE;
  gtk_window_get_position(GTK_WINDOW(top), &tx, &ty);
  gtk_widget_get_allocation(tip->button, &a);
  bx += tx; by += ty;
  GtkWidget *popup = gtk_window_new(GTK_WINDOW_POPUP);
  gtk_window_set_type_hint(GTK_WINDOW(popup), GDK_WINDOW_TYPE_HINT_TOOLTIP);
  gtk_window_set_accept_focus(GTK_WINDOW(popup), FALSE);
  GtkWidget *label = gtk_label_new(tip->label);
  gtk_label_set_max_width_chars(GTK_LABEL(label), 32);
  gtk_label_set_ellipsize(GTK_LABEL(label), PANGO_ELLIPSIZE_END);
  gtk_style_context_add_class(gtk_widget_get_style_context(label), "dock-tip");
  gtk_container_add(GTK_CONTAINER(popup), label);
  gtk_widget_show(label);
  gtk_widget_get_preferred_width(popup, NULL, &tw);
  gtk_widget_get_preferred_height(popup, NULL, &th);
  int x = bx + (a.width - tw) / 2, y = by - th - 8;
  if (dock_edge == DOCK_TOP) y = by + a.height + 8;
  if (dock_vertical()) {
    x = dock_edge == DOCK_LEFT ? bx + a.width + 8 : bx - tw - 8;
    y = by + (a.height - th) / 2;
  }
  GdkScreen *screen = gtk_widget_get_screen(tip->button);
  gtk_window_move(GTK_WINDOW(popup),
                  CLAMP(x, 0, MAX(0, gdk_screen_get_width(screen) - tw)),
                  CLAMP(y, RX_STATUS_HEIGHT, MAX(RX_STATUS_HEIGHT, gdk_screen_get_height(screen) - th)));
  tip->popup = popup;
  gtk_widget_show(popup);
  gdk_window_set_pass_through(gtk_widget_get_window(popup), TRUE);
  return G_SOURCE_REMOVE;
}
static gboolean dock_tip_event(GtkWidget *w, GdkEvent *event, gpointer data) {
  (void)w;
  RxDockTip *tip = data;
  dock_tip_clear(tip);
  if (event->type == GDK_ENTER_NOTIFY)
    tip->timer = g_timeout_add(360, dock_tip_show, tip);
  return FALSE;
}
static void dock_tip_connect(GtkWidget *w, const char *title) {
  RxDockTip *tip = g_new0(RxDockTip, 1);
  tip->button = w; tip->label = g_strdup(title);
  gtk_widget_set_has_tooltip(w, FALSE);
  gtk_widget_add_events(w, GDK_ENTER_NOTIFY_MASK | GDK_LEAVE_NOTIFY_MASK | GDK_BUTTON_PRESS_MASK);
  g_object_set_data_full(G_OBJECT(w), "ruxen-dock-tip", tip, dock_tip_free);
  g_signal_connect(w, "unmap", G_CALLBACK(dock_tip_unmap), tip);
  g_signal_connect(w, "enter-notify-event", G_CALLBACK(dock_tip_event), tip);
  g_signal_connect(w, "leave-notify-event", G_CALLBACK(dock_tip_event), tip);
  g_signal_connect(w, "button-press-event", G_CALLBACK(dock_tip_event), tip);
}
static void dock_keyboard_activate(GtkButton *button, gpointer it) {
  (void)button;
  dock_activate(it);
}
static GtkWidget *dock_button(DockItem *it) {
  GtkWidget *b = gtk_button_new(), *img;
  if (it->icon && gtk_icon_theme_has_icon(gtk_icon_theme_get_default(), icon_name(it->icon)))
    img = gtk_image_new_from_icon_name(icon_name(it->icon), GTK_ICON_SIZE_DIALOG);
  else if (it->pixbuf)
    img = gtk_image_new_from_pixbuf(it->pixbuf);
  else
    img = gtk_image_new_from_icon_name("application-x-executable", GTK_ICON_SIZE_DIALOG);
  g_object_set_data(G_OBJECT(b),"rx-dock-icon",img);
  gtk_image_set_pixel_size(GTK_IMAGE(img), dock_pixels);
  GtkWidget *mark = box(0, 7);
  gtk_widget_set_halign(mark, GTK_ALIGN_CENTER);
  gtk_box_pack_start(GTK_BOX(mark), img, FALSE, FALSE, 0);

  gtk_container_add(GTK_CONTAINER(b), mark);
  atk_object_set_name(gtk_widget_get_accessible(b), it->title);
  dock_tip_connect(b, it->title);
  GtkStyleContext *style = gtk_widget_get_style_context(b);
  gtk_style_context_add_class(style, "rail-app");
  if (it->windows->len) gtk_style_context_add_class(style, "rail-running");
  if (it->active) gtk_style_context_add_class(style, "rail-active");
  gtk_widget_add_events(b, GDK_BUTTON_RELEASE_MASK | GDK_POINTER_MOTION_MASK);
  g_object_set_data(G_OBJECT(b), "rx-dock-item", it);
  g_signal_connect(b, "clicked", G_CALLBACK(dock_keyboard_activate), it);
  g_signal_connect(b, "button-press-event", G_CALLBACK(dock_press), it);
  g_signal_connect(b, "button-release-event", G_CALLBACK(dock_app_release), it);
  g_signal_connect(b, "motion-notify-event", G_CALLBACK(dock_app_motion), it);
  g_signal_connect_after(b, "draw", G_CALLBACK(dock_indicator), it);
  return b;
}
static void dock_scan(GPtrArray *items) {
  Display *d = GDK_DISPLAY_XDISPLAY(gdk_display_get_default());
  Window root = DefaultRootWindow(d);
  Window active = xproperty_window(d, root, "_NET_ACTIVE_WINDOW");
  unsigned long n;
  Window *list = (Window *)dock_prop(d, root, "_NET_CLIENT_LIST", XA_WINDOW, &n);
  for (unsigned long i = 0; list && i < n; i++) {
    Window w = list[i];
    if (dock_window_skipped(d, w))
      continue;
    char *title = dock_window_title(d, w);
    XClassHint hint = {0};
    char *klass = NULL;
    if (XGetClassHint(d, w, &hint)) {
      klass = g_strdup(hint.res_name ? hint.res_name : hint.res_class);
      if (hint.res_name)
        XFree(hint.res_name);
      if (hint.res_class)
        XFree(hint.res_class);
    }
    /* Le dock, la barre et le bureau eux-mêmes sont typés DOCK/DESKTOP. */
    DockItem *owner = NULL;
    for (guint j = 0; j < items->len && !owner; j++)
      if (dock_item_matches(g_ptr_array_index(items, j), klass, title))
        owner = g_ptr_array_index(items, j);
    if (!owner) {
      for (guint j = 0; j < G_N_ELEMENTS(dock_catalog) && !owner; j++) {
        DockItem probe = {.key = (char *)dock_catalog[j].id};
        if (dock_item_matches(&probe, klass, title)) {
          owner = dock_item_new(dock_catalog[j].id, FALSE);
          g_ptr_array_add(items, owner);
        }
      }
    }
    if (!owner && klass && g_ascii_strcasecmp(klass, "ruxen-desktop")) {
      char *key = g_strdup_printf("class:%s", klass);
      owner = dock_item_new(key, FALSE);
      g_free(key);
      g_ptr_array_add(items, owner);
    }
    if (owner) {
      g_array_append_val(owner->windows, w);
      if (w == active)
        owner->active = TRUE;
      if (!owner->pixbuf && (!owner->icon ||
                             !gtk_icon_theme_has_icon(gtk_icon_theme_get_default(),
                                                      owner->icon)))
        owner->pixbuf = dock_window_icon(d, w, dock_pixels);
    }
    g_free(klass);
    g_free(title);
  }
  if (list)
    XFree(list);
}
static int dock_span_start_count, dock_live_span;
static int dock_start_span, dock_start_thickness;
static double dock_grip_at_x, dock_grip_at_y;
typedef enum { DOCK_GRIP_CROSS = 1, DOCK_GRIP_FIRST, DOCK_GRIP_LAST } DockGrip;
static DockGrip dock_active_grip;

static int dock_span_limit(void) {
  GdkScreen *screen = gtk_widget_get_screen(window);
  int size = dock_vertical() ? gdk_screen_get_height(screen)-RX_STATUS_HEIGHT :
                              gdk_screen_get_width(screen);
  return MAX(72,size-2*DOCK_GAP);
}
static int dock_span_floor(void) { return MIN(dock_span_limit(), dock_vertical() ? 160 : 245); }
static void dock_layout_geometry(void) {
  if (!dock_frame || dock_edge == DOCK_OFF) return;
  int count = dock_items ? (int)dock_items->len : 6;
  int span, limit = dock_span_limit();
  if (dock_live_span) span = dock_live_span;
  else if (dock_min_span > 0)
    span = dock_min_span + MAX(0,count-dock_span_start_count) * (dock_vertical()?29:35);
  else if (dock_vertical()) span = MAX(210, count * 30 + 68);
  else span = MAX((int)(limit*.84) + MAX(0,count-6)*31, 82 + count * 34);
  span = CLAMP(span, dock_span_floor(), limit);
  int thickness = CLAMP(dock_thickness, 27, 74);
  int width = dock_vertical() ? thickness : span;
  int height = dock_vertical() ? span : thickness;
  gtk_widget_set_size_request(window, width, height);
  if (gtk_widget_get_allocated_width(window) != width ||
      gtk_widget_get_allocated_height(window) != height)
    gtk_window_resize(GTK_WINDOW(window), width, height);
  else
    dock_place_now(window);
}
static void dock_layout_orientation(void) {
  gboolean vertical = dock_vertical();
  GtkOrientation row = vertical ? GTK_ORIENTATION_VERTICAL : GTK_ORIENTATION_HORIZONTAL;
  GtkOrientation frame = vertical ? GTK_ORIENTATION_HORIZONTAL : GTK_ORIENTATION_VERTICAL;
  gtk_orientable_set_orientation(GTK_ORIENTABLE(dock_row), row);
  gtk_orientable_set_orientation(GTK_ORIENTABLE(dock_box), row);
  gtk_orientable_set_orientation(GTK_ORIENTABLE(dock_track), row);
  gtk_orientable_set_orientation(GTK_ORIENTABLE(dock_frame), frame);
  gtk_box_reorder_child(GTK_BOX(dock_frame), dock_grip_cross,
                         (dock_edge == DOCK_TOP || dock_edge == DOCK_LEFT) ? 1 : 0);
  gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(dock_scroll),
      vertical ? GTK_POLICY_NEVER : GTK_POLICY_AUTOMATIC,
      vertical ? GTK_POLICY_AUTOMATIC : GTK_POLICY_NEVER);
  gtk_widget_set_size_request(dock_grip_cross, vertical ? 6 : -1, vertical ? -1 : 6);
  gtk_widget_set_size_request(dock_grip_first, vertical ? -1 : 8, vertical ? 8 : -1);
  gtk_widget_set_size_request(dock_grip_last, vertical ? -1 : 8, vertical ? 8 : -1);
  gtk_widget_set_size_request(dock_first_zone, vertical ? -1 : 24, vertical ? 24 : -1);
  gtk_widget_set_size_request(dock_last_zone, vertical ? -1 : 24, vertical ? 24 : -1);
  GtkStyleContext *style = gtk_widget_get_style_context(dock_row);
  if (vertical) gtk_style_context_add_class(style, "rail-vertical");
  else gtk_style_context_remove_class(style, "rail-vertical");
  gtk_widget_set_margin_top(dock_body,dock_edge==DOCK_TOP?4:0);
  gtk_widget_set_margin_bottom(dock_body,dock_edge==DOCK_BOTTOM?4:0);
  gtk_widget_set_margin_start(dock_body,dock_edge==DOCK_LEFT?4:0);
  gtk_widget_set_margin_end(dock_body,dock_edge==DOCK_RIGHT?4:0);
  dock_layout_geometry();
}
static gboolean dock_grip_hover(GtkWidget *w, GdkEventCrossing *event, gpointer data) {
  DockGrip kind = GPOINTER_TO_INT(data);
  gboolean main_axis = kind == DOCK_GRIP_FIRST || kind == DOCK_GRIP_LAST;
  gboolean horizontal = main_axis != dock_vertical();
  GdkWindow *g = gtk_widget_get_window(w);
  if (event->type == GDK_ENTER_NOTIFY) {
    GdkCursor *cursor = gdk_cursor_new_from_name(gtk_widget_get_display(w),
                                                 horizontal ? "ew-resize" : "ns-resize");
    if (g) gdk_window_set_cursor(g, cursor);
    g_clear_object(&cursor);
    gtk_widget_set_state_flags(w, GTK_STATE_FLAG_PRELIGHT, FALSE);
  } else {
    if (g) gdk_window_set_cursor(g, NULL);
    gtk_widget_unset_state_flags(w, GTK_STATE_FLAG_PRELIGHT);
  }
  gtk_widget_queue_draw(w);
  return FALSE;
}
static gboolean dock_grip_press(GtkWidget *w, GdkEventButton *e, gpointer data) {
  if (e->button != 1 || e->type != GDK_BUTTON_PRESS) return FALSE;
  dock_active_grip = GPOINTER_TO_INT(data);
  dock_geometry_drag = TRUE;
  dock_revealed = TRUE;
  dock_grip_at_x = e->x_root; dock_grip_at_y = e->y_root;
  dock_start_thickness = dock_thickness;
  dock_start_span = dock_vertical() ? dock_rect.height : dock_rect.width;
  gtk_grab_add(w);
  gtk_widget_queue_draw(w);
  return TRUE;
}
static gboolean dock_grip_motion(GtkWidget *w, GdkEventMotion *e, gpointer data) {
  (void)w;
  DockGrip grip = GPOINTER_TO_INT(data);
  if (!dock_geometry_drag || dock_active_grip != grip) return FALSE;
  int dx = (int)(e->x_root-dock_grip_at_x), dy = (int)(e->y_root-dock_grip_at_y);
  if (grip == DOCK_GRIP_CROSS) {
    int delta = dock_edge == DOCK_BOTTOM ? -dy : dock_edge == DOCK_RIGHT ? -dx :
                dock_vertical() ? dx : dy;
    dock_thickness = CLAMP(dock_start_thickness+delta,27,74);
  } else {
    int delta = dock_vertical() ? dy : dx;
    if (grip == DOCK_GRIP_FIRST) delta = -delta;
    dock_live_span = CLAMP(dock_start_span+2*delta,dock_span_floor(),dock_span_limit());
  }
  dock_layout_geometry();
  return TRUE;
}
static gboolean dock_grip_release(GtkWidget *w, GdkEventButton *e, gpointer data) {
  (void)data;
  if (e->button != 1 || !dock_geometry_drag) return FALSE;
  if (gtk_widget_has_grab(w)) gtk_grab_remove(w);
  if (dock_live_span) {
    dock_min_span = dock_live_span;
    dock_span_start_count = dock_items ? dock_items->len : 0;
    dock_save_number("dock-span-orbis",dock_min_span);
    dock_save_number("dock-span-count",dock_span_start_count);
  }
  dock_save_number("dock-thickness-orbis",dock_thickness);
  dock_live_span = 0;
  dock_active_grip = 0;
  dock_geometry_drag = FALSE;
  gtk_widget_queue_draw(w);
  g_idle_add(dock_rebuild_later, NULL);
  return TRUE;
}
static GtkWidget *dock_grip(DockGrip kind, const char *description) {
  GtkWidget *w = gtk_event_box_new();
  gtk_event_box_set_visible_window(GTK_EVENT_BOX(w), FALSE);
  gtk_event_box_set_above_child(GTK_EVENT_BOX(w), TRUE);
  gtk_widget_add_events(w, GDK_ENTER_NOTIFY_MASK | GDK_LEAVE_NOTIFY_MASK |
                           GDK_BUTTON_PRESS_MASK | GDK_BUTTON_RELEASE_MASK |
                           GDK_POINTER_MOTION_MASK);
  atk_object_set_name(gtk_widget_get_accessible(w),description);
  gtk_widget_set_tooltip_text(w,description);
  g_signal_connect(w,"enter-notify-event",G_CALLBACK(dock_grip_hover),GINT_TO_POINTER(kind));
  g_signal_connect(w,"leave-notify-event",G_CALLBACK(dock_grip_hover),GINT_TO_POINTER(kind));
  g_signal_connect(w,"button-press-event",G_CALLBACK(dock_grip_press),GINT_TO_POINTER(kind));
  g_signal_connect(w,"button-release-event",G_CALLBACK(dock_grip_release),GINT_TO_POINTER(kind));
  g_signal_connect(w,"motion-notify-event",G_CALLBACK(dock_grip_motion),GINT_TO_POINTER(kind));
  return w;
}
static void dock_rebuild(void) {
  if (dock_menu_open || dock_geometry_drag || dock_pressed) return;
  char *size = pref_string("dock-size", "normal");
  int adjustment = !strcmp(size,"small") ? -4 : !strcmp(size,"large") ? 4 : 0;
  dock_pixels = CLAMP(dock_thickness-15+adjustment,14,39);
  g_free(size);
  GPtrArray *items = g_ptr_array_new_with_free_func(dock_item_free);
  char **pins = dock_pins();
  for (int i = 0; pins[i]; i++)
    if (*pins[i])
      g_ptr_array_add(items, dock_item_new(pins[i], TRUE));
  g_strfreev(pins);
  dock_scan(items);
  char *groups = pref_string("dock-breaks","");
  char **group_keys = g_strsplit(groups,";",-1);
  GString *sig = g_string_new(NULL);
  g_string_append_printf(sig,"%d|%d|%s|",dock_pixels,dock_edge,groups);
  g_free(groups);
  for (guint i = 0; i < items->len; i++) {
    DockItem *it = g_ptr_array_index(items, i);
    g_string_append_printf(sig, "%s:%d:%u:%d;", it->key, it->pinned,
                           it->windows->len, it->active);
  }
  if (!g_strcmp0(sig->str, dock_signature)) {
    for (guint i = 0; dock_items && i < dock_items->len && i < items->len; i++) {
      DockItem *old = g_ptr_array_index(dock_items, i),
               *now = g_ptr_array_index(items, i);
      GArray *t = old->windows;
      old->windows = now->windows;
      now->windows = t;
    }
    g_string_free(sig, TRUE);
    g_ptr_array_unref(items);
    g_strfreev(group_keys);
    return;
  }
  g_free(dock_signature);
  dock_signature = g_string_free(sig, FALSE);
  GList *children = gtk_container_get_children(GTK_CONTAINER(dock_box));
  for (GList *c = children; c; c = c->next)
    gtk_widget_destroy(c->data);
  g_list_free(children);
  gboolean separated = FALSE;
  for (guint i = 0; i < items->len; i++) {
    DockItem *it = g_ptr_array_index(items, i);
    gboolean boundary = i>0 && ((!it->pinned && !separated) ||
                       (it->pinned && g_strv_contains((const gchar*const*)group_keys,it->key)));
    if (!it->pinned) separated = TRUE;
    if (boundary) {
      GtkWidget *sep = gtk_separator_new(dock_vertical() ? GTK_ORIENTATION_HORIZONTAL : GTK_ORIENTATION_VERTICAL);
      gtk_style_context_add_class(gtk_widget_get_style_context(sep),"rail-dash");
      gtk_widget_set_size_request(sep,dock_vertical() ? 20 : 1,dock_vertical() ? 1 : 18);
      gtk_widget_set_valign(sep,dock_vertical()?GTK_ALIGN_FILL:GTK_ALIGN_CENTER);
      gtk_widget_set_halign(sep,dock_vertical()?GTK_ALIGN_CENTER:GTK_ALIGN_FILL);
      gtk_box_pack_start(GTK_BOX(dock_box),sep,FALSE,FALSE,5);
    }
    gtk_box_pack_start(GTK_BOX(dock_box),dock_button(it),FALSE,FALSE,0);
  }
  if (dock_items) g_ptr_array_unref(dock_items);
  dock_items = items;
  g_strfreev(group_keys);
  gtk_widget_show_all(dock_box);
  dock_layout_geometry();
}
/* EWMH icon geometry is expressed in X11 root pixels. Advertise only icons
 * that are actually visible in the viewport, including when autohide is on. */
static void dock_publish_icon_bounds(void) {
  if (!window || !gtk_widget_get_realized(window)) return;
  static GHashTable *old;
  if (!old) old=g_hash_table_new_full(g_direct_hash,g_direct_equal,NULL,g_free);
  GHashTable *next=g_hash_table_new_full(g_direct_hash,g_direct_equal,NULL,g_free);
  GdkDisplay *display=gtk_widget_get_display(window);
  if (!GDK_IS_X11_DISPLAY(display)) {g_hash_table_unref(next);return;}
  Display *x=gdk_x11_display_get_xdisplay(display);
  GdkWindow *native=gtk_widget_get_window(window);
  gint ox,oy,vx,vy;
  gdk_window_get_origin(native,&ox,&oy);
  int scale=MAX(1,gdk_window_get_scale_factor(native));
  if (dock_edge!=DOCK_OFF && (!dock_auto_hide || dock_revealed) &&
      gtk_widget_get_mapped(window) && gtk_widget_translate_coordinates(dock_scroll,window,0,0,&vx,&vy)) {
    GtkAllocation clip;
    gtk_widget_get_allocation(dock_scroll,&clip);
    GdkRectangle viewport={vx,vy,clip.width,clip.height};
    GList *children=gtk_container_get_children(GTK_CONTAINER(dock_box));
    for (GList *row=children;row;row=row->next) {
      GtkWidget *button=row->data;
      DockItem *it=g_object_get_data(G_OBJECT(button),"rx-dock-item");
      GtkWidget *icon=g_object_get_data(G_OBJECT(button),"rx-dock-icon");
      gint ix,iy;
      if (!it || !it->windows->len || !icon || !gtk_widget_get_mapped(icon) ||
          !gtk_widget_translate_coordinates(icon,window,0,0,&ix,&iy)) continue;
      GdkRectangle bounds={ix,iy,gtk_widget_get_allocated_width(icon),gtk_widget_get_allocated_height(icon)};
      GdkRectangle visible;
      if (bounds.width<2 || bounds.height<2 || !gdk_rectangle_intersect(&bounds,&viewport,&visible) ||
          bounds.width!=visible.width || bounds.height!=visible.height) continue;
      GdkRectangle root={(ix+ox)*scale,(iy+oy)*scale,bounds.width*scale,bounds.height*scale};
      for (guint i=0;i<it->windows->len;i++) {
        Window client=g_array_index(it->windows,Window,i);
        GdkRectangle *rect=g_new(GdkRectangle,1);*rect=root;
        g_hash_table_replace(next,GSIZE_TO_POINTER((gsize)client),rect);
      }
    }
    g_list_free(children);
  }
  GHashTableIter iter;
  gpointer key,value;
  gboolean changed=FALSE;
  Atom prop=XInternAtom(x,"_NET_WM_ICON_GEOMETRY",False);
  gdk_x11_display_error_trap_push(display);
  g_hash_table_iter_init(&iter,next);
  while (g_hash_table_iter_next(&iter,&key,&value)) {
    GdkRectangle *b=value,*a=g_hash_table_lookup(old,key);
    if (a&&a->x==b->x&&a->y==b->y&&a->width==b->width&&a->height==b->height) continue;
    long coords[4]={b->x,b->y,b->width,b->height};
    XChangeProperty(x,(Window)GPOINTER_TO_SIZE(key),prop,XA_CARDINAL,32,PropModeReplace,
                    (unsigned char *)coords,4);
    changed=TRUE;
  }
  g_hash_table_iter_init(&iter,old);
  while (g_hash_table_iter_next(&iter,&key,NULL)) if (!g_hash_table_contains(next,key)) {
    XDeleteProperty(x,(Window)GPOINTER_TO_SIZE(key),prop);
    changed=TRUE;
  }
  if (changed) XFlush(x);
  gdk_x11_display_error_trap_pop_ignored(display);
  g_hash_table_unref(old);old=next;
}
static gboolean dock_update(gpointer unused) {
  (void)unused;
  if (dock_geometry_drag || dock_pressed || dock_menu_open) return G_SOURCE_CONTINUE;
  char *position = pref_string("dock-position","bottom");
  char *automatic = pref_string("dock-auto-hide","0");
  RxDockEdge edge = !strcmp(position,"left") ? DOCK_LEFT :
                    !strcmp(position,"right") ? DOCK_RIGHT :
                    !strcmp(position,"top") ? DOCK_TOP :
                    !strcmp(position,"off") ? DOCK_OFF : DOCK_BOTTOM;
  gboolean hide = strcmp(automatic,"0") != 0;
  g_free(position); g_free(automatic);
  if (edge != dock_edge || hide != dock_auto_hide) {
    dock_edge=edge; dock_auto_hide=hide; dock_revealed=!hide;
    if (edge==DOCK_OFF) { dock_place_now(window); gtk_widget_hide(window); }
    else { gtk_widget_show(window); dock_layout_orientation(); }
  }
  if (edge != DOCK_OFF) dock_rebuild();
  dock_publish_icon_bounds();
  return G_SOURCE_CONTINUE;
}
static gboolean dock_peek(gpointer unused) {
  (void)unused;
  if (!dock_auto_hide || dock_edge==DOCK_OFF || dock_menu_open || dock_geometry_drag ||
      dock_pressed) return G_SOURCE_CONTINUE;
  GdkDisplay *display = gtk_widget_get_display(window);
  GdkDevice *pointer = gdk_seat_get_pointer(gdk_display_get_default_seat(display));
  int x,y;
  if (!pointer) return G_SOURCE_CONTINUE;
  gdk_device_get_position(pointer,NULL,&x,&y);
  const int margin=dock_revealed ? 12 : 3;
  const int sw=gdk_screen_get_width(gtk_widget_get_screen(window)),
            sh=gdk_screen_get_height(gtk_widget_get_screen(window));
  gboolean within_x=x>=dock_rect.x-margin && x<=dock_rect.x+dock_rect.width+margin;
  gboolean within_y=y>=dock_rect.y-margin && y<=dock_rect.y+dock_rect.height+margin;
  gboolean at_edge=dock_edge==DOCK_LEFT ? x<=margin && within_y :
                   dock_edge==DOCK_RIGHT ? x>=sw-1-margin && within_y :
                   dock_edge==DOCK_TOP ? ABS(y-RX_STATUS_HEIGHT)<=margin && within_x :
                   y>=sh-1-margin && within_x;
  gboolean show=at_edge || (dock_revealed && within_x && within_y);
  if (show!=dock_revealed) {
    dock_revealed=show; dock_place_now(window);
    dock_publish_icon_bounds();
  }
  return G_SOURCE_CONTINUE;
}
static void dock_open_trash(GtkButton *button, gpointer unused) {
  (void)button;(void)unused;
  char *path=g_build_filename(g_get_user_data_dir(),"Trash","files",NULL);
  if (g_mkdir_with_parents(path,0700)==0) {
    char *arg=g_shell_quote(path);
    char *command=g_strdup_printf("/usr/bin/ruxen-desktop --files %s",arg);
    launch(command);g_free(arg);g_free(command);
  }
  g_free(path);
}
/* Géométrie du vrai bouton, communiquée au lanceur (processus distinct). */
static void dock_publish_anchor(void) {
  if (!dock_start_button || !gtk_widget_get_mapped(dock_start_button) ||
      dock_edge == DOCK_OFF) return;
  int dx,dy;
  if (!gtk_widget_translate_coordinates(dock_start_button,window,0,0,&dx,&dy)) return;
  GdkDisplay *display=gtk_widget_get_display(window);
  if (!GDK_IS_X11_DISPLAY(display)) return;
  Display *x=gdk_x11_display_get_xdisplay(display);
  long rect[5]={dock_rect.x+dx,dock_rect.y+dy,
      gtk_widget_get_allocated_width(dock_start_button),
      gtk_widget_get_allocated_height(dock_start_button), dock_edge};
  if (dock_edge==DOCK_BOTTOM) rect[1]=dock_rect.y;
  if (dock_edge==DOCK_TOP) rect[1]=dock_rect.y+dock_rect.height;
  if (dock_edge==DOCK_LEFT) rect[0]=dock_rect.x+dock_rect.width;
  if (dock_edge==DOCK_RIGHT) rect[0]=dock_rect.x;
  XChangeProperty(x,DefaultRootWindow(x),XInternAtom(x,"_RUXEN_LAUNCHER_ANCHOR",False),
                  XA_CARDINAL,32,PropModeReplace,(unsigned char*)rect,5);
  XFlush(x);
}
static void dock_anchor_on_size(GtkWidget *w,GtkAllocation *a,gpointer unused) {
  (void)w; (void)a; (void)unused;
  dock_publish_anchor();
}
static void dock_start_clicked(GtkButton *b, gpointer unused) {
  (void)b; (void)unused;
  dock_publish_anchor();
  launch("/usr/bin/ruxen-desktop --launcher");
}
static void dock(void) {
  GdkScreen *screen = gdk_screen_get_default();
  dock_install_rail_style();
  dock_thickness=dock_read_number("dock-thickness-orbis",31,27,74);
  dock_min_span=dock_read_number("dock-span-orbis",0,0,8192);
  dock_span_start_count=dock_read_number("dock-span-count",6,0,2048);
  window = gtk_window_new(GTK_WINDOW_TOPLEVEL);
  gtk_widget_set_name(window,"panel");
  GdkVisual *visual = gdk_screen_get_rgba_visual(screen);
  if (visual) gtk_widget_set_visual(window,visual);
  gtk_widget_set_app_paintable(window,TRUE);
  gtk_window_set_title(GTK_WINDOW(window),"Ruxen — dock");
  shell_surface(window);
  gtk_window_set_resizable(GTK_WINDOW(window),TRUE);
  g_signal_connect(window,"size-allocate",G_CALLBACK(dock_place),NULL);
  g_signal_connect(window,"realize",G_CALLBACK(dock_realized),NULL);
  dock_frame=box(1,0);
  gtk_widget_set_name(dock_frame,"rx-taskbar-rail");
  gtk_container_add(GTK_CONTAINER(window),dock_frame);
  dock_body=dock_row=box(0,0);
  dock_box=box(0,3);
  dock_track=box(0,0);
  gtk_box_set_center_widget(GTK_BOX(dock_track),dock_box);
  dock_scroll=gtk_scrolled_window_new(NULL,NULL);
  gtk_scrolled_window_set_overlay_scrolling(GTK_SCROLLED_WINDOW(dock_scroll),TRUE);
  gtk_scrolled_window_set_propagate_natural_width(GTK_SCROLLED_WINDOW(dock_scroll),FALSE);
  gtk_scrolled_window_set_propagate_natural_height(GTK_SCROLLED_WINDOW(dock_scroll),FALSE);
  gtk_container_add(GTK_CONTAINER(dock_scroll),dock_track);
  dock_grip_cross=dock_grip(DOCK_GRIP_CROSS,"Tirer ce bord pour régler l’épaisseur");
  dock_grip_first=dock_grip(DOCK_GRIP_FIRST,"Tirer pour ajuster le début de la barre");
  dock_grip_last=dock_grip(DOCK_GRIP_LAST,"Tirer pour ajuster la fin de la barre");
  gtk_box_pack_start(GTK_BOX(dock_frame),dock_grip_cross,FALSE,FALSE,0);
  gtk_box_pack_start(GTK_BOX(dock_frame),dock_body,TRUE,TRUE,0);
  gtk_box_pack_start(GTK_BOX(dock_row),dock_grip_first,FALSE,FALSE,0);
  dock_first_zone=box(0,0);
  dock_start_button=gtk_button_new_from_icon_name("view-grid-symbolic",GTK_ICON_SIZE_MENU);
  GtkWidget *grid=gtk_button_get_image(GTK_BUTTON(dock_start_button));
  gtk_image_set_pixel_size(GTK_IMAGE(grid),15);
  gtk_widget_set_halign(dock_start_button,GTK_ALIGN_CENTER);
  gtk_widget_set_valign(dock_start_button,GTK_ALIGN_CENTER);
  gtk_style_context_add_class(gtk_widget_get_style_context(dock_start_button),"rail-launcher");
  atk_object_set_name(gtk_widget_get_accessible(dock_start_button),"Applications");
  g_signal_connect(dock_start_button,"clicked",G_CALLBACK(dock_start_clicked),NULL);
  g_signal_connect_after(window,"size-allocate",G_CALLBACK(dock_anchor_on_size),NULL);
  dock_tip_connect(dock_start_button,"Applications");
  gtk_box_set_center_widget(GTK_BOX(dock_first_zone),dock_start_button);
  gtk_box_pack_start(GTK_BOX(dock_row),dock_first_zone,FALSE,FALSE,0);
  gtk_box_pack_start(GTK_BOX(dock_row),dock_scroll,TRUE,TRUE,0);
  GtkWidget *options=gtk_button_new_from_icon_name("user-trash-symbolic",GTK_ICON_SIZE_MENU);
  gtk_style_context_add_class(gtk_widget_get_style_context(options),"rail-options");
  atk_object_set_name(gtk_widget_get_accessible(options),"Corbeille");
  gtk_widget_set_valign(options,GTK_ALIGN_CENTER);
  g_signal_connect(options,"clicked",G_CALLBACK(dock_open_trash),NULL);
  dock_tip_connect(options,"Corbeille");
  gtk_box_pack_end(GTK_BOX(dock_row),dock_grip_last,FALSE,FALSE,0);
  dock_last_zone=box(0,0);
  gtk_box_set_center_widget(GTK_BOX(dock_last_zone),options);
  gtk_box_pack_end(GTK_BOX(dock_row),dock_last_zone,FALSE,FALSE,0);
  dock_layout_orientation();
  dock_rebuild();
  g_timeout_add(350,dock_update,NULL);
  g_timeout_add(100,dock_peek,NULL);
  g_signal_connect(window,"destroy",G_CALLBACK(gtk_main_quit),NULL);
}
