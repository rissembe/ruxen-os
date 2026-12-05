/* Ruxen OS — Paramètres : Apparence, Polices, Clavier, Souris et pavé
 * tactile, Multitâche, Applications par défaut, Stockage, Langue et région.
 * Inclus par ruxen-desktop.c après ruxen-personalization.h et ruxen-theme.h.
 * Aucune commande bloquante dans le fil GTK : les réglages système sont
 * appliqués par des processus lancés en asynchrone (argv, jamais de shell). */
#include <X11/extensions/XInput2.h>
#include <X11/Xatom.h>
#include <gdk/gdkx.h>
#include <gio/gdesktopappinfo.h>

static void settings_page(GtkButton *b, gpointer name);

static GtkCssProvider *rx_css_provider;
static const char settings_extra_css[] =
  ".settings-search {margin:14px 12px 6px;border-radius:10px;}"
  ".rail-scroll, .rail-scroll viewport {background:transparent;border:0;}"
  ".rail .rail-group {padding:14px 12px 4px;font-size:11px;}"
  "button.mode-tile {background:transparent;border:2px solid transparent;border-radius:14px;padding:6px;box-shadow:none;}"
  "button.mode-tile.selected {border-color:#e39b2d;}"
  "button.swatch {background:transparent;border:0;padding:2px;box-shadow:none;min-width:0;min-height:0;}"
  "levelbar block.filled {background-color:#e39b2d;border-radius:5px;} levelbar trough {border-radius:5px;}";
static void rx_load_css(void);

/* ---------- application immédiate ---------- */
static void spawn_argv(const char *const *argv) {
  g_spawn_async(NULL, (char **)argv, NULL, G_SPAWN_SEARCH_PATH | G_SPAWN_STDOUT_TO_DEV_NULL |
                G_SPAWN_STDERR_TO_DEV_NULL, NULL, NULL, NULL, NULL);
}

/* Après un changement d'apparence : thème des applications externes,
   CSS de cette fenêtre, et relance de la barre d'état et du dock (la
   session les relance d'elle-même). */
static void rx_appearance_changed(void) {
  rx_theme_apply_user();
  rx_load_css();
  const char *a[] = {"pkill", "-f", "ruxen-desktop --(panel|status)", NULL};
  spawn_argv(a);
}

/* Disposition « fr », « fr(bepo) », « us(intl) »… → layout et variante. */
static void kb_split(const char *code, GString *layouts, GString *variants) {
  const char *p = strchr(code, '(');
  if (layouts->len) { g_string_append_c(layouts, ','); g_string_append_c(variants, ','); }
  if (p) {
    g_string_append_len(layouts, code, p - code);
    const char *e = strchr(p, ')');
    g_string_append_len(variants, p + 1, e ? e - p - 1 : (gssize)strlen(p + 1));
  } else
    g_string_append(layouts, code);
}

/* Disposition par défaut : celle choisie à l'installation. */
static char *kb_system_default(void) {
  char *text = NULL, *layout = NULL, *variant = NULL;
  if (g_file_get_contents("/etc/default/keyboard", &text, NULL, NULL)) {
    char **lines = g_strsplit(text, "\n", -1);
    for (int i = 0; lines[i]; i++) {
      char *l = g_strstrip(lines[i]);
      if (g_str_has_prefix(l, "XKBLAYOUT=")) layout = g_strdup(l + 10);
      if (g_str_has_prefix(l, "XKBVARIANT=")) variant = g_strdup(l + 11);
    }
    g_strfreev(lines);
    g_free(text);
  }
  if (layout) g_strdelimit(layout, "\"", ' '), g_strstrip(layout);
  if (variant) g_strdelimit(variant, "\"", ' '), g_strstrip(variant);
  char *r;
  if (!layout || !*layout) r = g_strdup("fr");
  else {
    char *first = g_strdup(layout);
    char *comma = strchr(first, ',');
    if (comma) *comma = 0;
    r = (variant && *variant) ? g_strdup_printf("%s(%s)", first, variant) : g_strdup(first);
    g_free(first);
  }
  g_free(layout); g_free(variant);
  return r;
}

static void kb_apply(void) {
  char *def = kb_system_default();
  char *list = pref_string("kb-layouts", def);
  g_free(def);
  char **codes = g_strsplit(list, ",", -1);
  GString *layouts = g_string_new(NULL), *variants = g_string_new(NULL);
  int n = 0;
  for (int i = 0; codes[i]; i++)
    if (*g_strstrip(codes[i])) { kb_split(codes[i], layouts, variants); n++; }
  if (!n) kb_split("fr", layouts, variants);
  char *opt = pref_string("kb-switch", "grp:alt_shift_toggle");
  const char *a[12];
  int k = 0;
  a[k++] = "setxkbmap"; a[k++] = "-layout"; a[k++] = layouts->str;
  a[k++] = "-variant"; a[k++] = variants->str;
  a[k++] = "-option"; a[k++] = "";  /* efface les options précédentes */
  if (n > 1) { a[k++] = "-option"; a[k++] = opt; }
  char *compose = pref_string("kb-compose", "");
  if (*compose) { a[k++] = "-option"; a[k++] = compose; }
  a[k] = NULL;
  spawn_argv(a);
  char *delay = pref_string("kb-delay", "400"), *rate = pref_string("kb-rate", "30");
  const char *r[] = {"xset", "r", "rate", delay, rate, NULL};
  spawn_argv(r);
  g_free(delay); g_free(rate); g_free(compose); g_free(opt);
  g_string_free(layouts, TRUE); g_string_free(variants, TRUE);
  g_strfreev(codes); g_free(list);
}

/* Souris et pavé tactile : propriétés libinput de chaque pointeur (XInput2). */
static gboolean xi_has_property(Display *d, int dev, Atom a) {
  if (a == None) return FALSE;
  int nprops = 0;
  Atom *props = XIListProperties(d, dev, &nprops);
  gboolean has = FALSE;
  for (int i = 0; i < nprops; i++) if (props[i] == a) has = TRUE;
  XFree(props);
  return has;
}
static void xi_set(Display *d, int dev, const char *prop, Atom type, int format,
                   const void *data, int n) {
  Atom a = XInternAtom(d, prop, True);
  if (xi_has_property(d, dev, a))
    XIChangeProperty(d, dev, a, type, format, PropModeReplace, (unsigned char *)data, n);
}
static void pointer_apply(void) {
  GdkDisplay *gd = gdk_display_get_default();
  if (!gd || !GDK_IS_X11_DISPLAY(gd)) return;
  Display *d = gdk_x11_display_get_xdisplay(gd);
  char *speed_s = pref_string("mouse-speed", "0"), *tspeed_s = pref_string("touchpad-speed", "0.2");
  char *nat_m = pref_string("mouse-natural", "0"), *nat_t = pref_string("touchpad-natural", "1");
  char *tap = pref_string("touchpad-tap", "1"), *left = pref_string("mouse-left-handed", "0");
  float mspeed = g_ascii_strtod(speed_s, NULL), tspeed = g_ascii_strtod(tspeed_s, NULL);
  Atom float_t = XInternAtom(d, "FLOAT", False);
  Atom tapping_prop = XInternAtom(d, "libinput Tapping Enabled", True);
  int ndev = 0;
  XIDeviceInfo *info = XIQueryDevice(d, XIAllDevices, &ndev);
  gdk_x11_display_error_trap_push(gd);
  for (int i = 0; i < ndev; i++) {
    if (info[i].use != XISlavePointer) continue;
    /* Les noms ELAN/Synaptics ne contiennent pas toujours « Touchpad ». */
    gboolean touchpad = xi_has_property(d, info[i].deviceid, tapping_prop);
    float sp = touchpad ? tspeed : mspeed;
    unsigned char natural = strcmp(touchpad ? nat_t : nat_m, "0") != 0;
    unsigned char tapping = strcmp(tap, "0") != 0, lh = strcmp(left, "0") != 0;
    xi_set(d, info[i].deviceid, "libinput Accel Speed", float_t, 32, &sp, 1);
    xi_set(d, info[i].deviceid, "libinput Natural Scrolling Enabled", XA_INTEGER, 8, &natural, 1);
    xi_set(d, info[i].deviceid, "libinput Left Handed Enabled", XA_INTEGER, 8, &lh, 1);
    if (touchpad) xi_set(d, info[i].deviceid, "libinput Tapping Enabled", XA_INTEGER, 8, &tapping, 1);
  }
  XIFreeDeviceInfo(info);
  XFlush(d);
  gdk_x11_display_error_trap_pop_ignored(gd);
  char *dc = pref_string("double-click", "400");
  g_object_set(gtk_settings_get_default(), "gtk-double-click-time", atoi(dc), NULL);
  g_free(dc);
  g_free(speed_s); g_free(tspeed_s); g_free(nat_m); g_free(nat_t); g_free(tap); g_free(left);
}

/* ---------- petits contrôles liés aux préférences ---------- */
typedef void (*RxApply)(void);
typedef struct { const char *key; RxApply apply; double scale; gboolean integer; } RxPrefBinding;

static void pref_toggle_applied(GObject *sw, GParamSpec *ps, gpointer data) {
  (void)ps;
  RxPrefBinding *b = data;
  pref_set(b->key, gtk_switch_get_active(GTK_SWITCH(sw)) ? "1" : "0");
  if (b->apply) b->apply();
}
static GtkWidget *toggle_applied(const char *key, gboolean def, RxApply apply) {
  GtkWidget *sw = gtk_switch_new();
  char *v = pref_string(key, def ? "1" : "0");
  gtk_switch_set_active(GTK_SWITCH(sw), strcmp(v, "0") && strcmp(v, "off"));
  g_free(v);
  RxPrefBinding *b = g_new0(RxPrefBinding, 1);
  b->key = key; b->apply = apply;
  g_signal_connect_data(sw, "notify::active", G_CALLBACK(pref_toggle_applied), b,
                        (GClosureNotify)(void (*)(void))g_free, 0);
  return sw;
}
static void pref_scale_applied(GtkRange *r, gpointer data) {
  RxPrefBinding *b = data;
  char buf[32];
  g_ascii_formatd(buf, sizeof buf, "%.2f", gtk_range_get_value(r) * b->scale);
  if (b->integer) g_snprintf(buf, sizeof buf, "%d", (int)(gtk_range_get_value(r) * b->scale + .5));
  pref_set(b->key, buf);
  if (b->apply) b->apply();
}
static GtkWidget *scale_applied(const char *key, const char *def, double min, double max,
                                double step, double scale, RxApply apply) {
  GtkWidget *s = gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, min, max, step);
  gtk_widget_set_size_request(s, 240, -1);
  gtk_scale_set_draw_value(GTK_SCALE(s), FALSE);
  char *v = pref_string(key, def);
  gtk_range_set_value(GTK_RANGE(s), g_ascii_strtod(v, NULL) / scale);
  g_free(v);
  RxPrefBinding *b = g_new0(RxPrefBinding, 1);
  b->key = key; b->apply = apply; b->scale = scale; b->integer = step >= 1;
  g_signal_connect_data(s, "value-changed", G_CALLBACK(pref_scale_applied), b,
                        (GClosureNotify)(void (*)(void))g_free, 0);
  return s;
}
static void pref_choice_applied(GtkComboBox *c, gpointer data) {
  RxPrefBinding *b = data;
  const char *id = gtk_combo_box_get_active_id(c);
  if (!id) return;
  pref_set(b->key, id);
  if (b->apply) b->apply();
}
static GtkWidget *choice_applied(const char *key, const char *def, const char *const *ids,
                                 const char *const *names, int n, RxApply apply) {
  GtkWidget *c = gtk_combo_box_text_new();
  for (int i = 0; i < n; i++) gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(c), ids[i], names[i]);
  char *v = pref_string(key, def);
  if (!gtk_combo_box_set_active_id(GTK_COMBO_BOX(c), v)) gtk_combo_box_set_active(GTK_COMBO_BOX(c), 0);
  g_free(v);
  RxPrefBinding *b = g_new0(RxPrefBinding, 1);
  b->key = key; b->apply = apply;
  g_signal_connect_data(c, "changed", G_CALLBACK(pref_choice_applied), b,
                        (GClosureNotify)(void (*)(void))g_free, 0);
  return c;
}

/* ---------- Apparence ---------- */
static gboolean mode_tile_draw(GtkWidget *w, cairo_t *cr, gpointer dark) {
  int W = gtk_widget_get_allocated_width(w), H = gtk_widget_get_allocated_height(w);
  gboolean d = GPOINTER_TO_INT(dark);
  const RxAccent *a = rx_accent();
  GdkRGBA acc;
  gdk_rgba_parse(&acc, a->c[0]);
  double r = 10;
  cairo_new_sub_path(cr);
  cairo_arc(cr, W - r, r, r, -G_PI / 2, 0); cairo_arc(cr, W - r, H - r, r, 0, G_PI / 2);
  cairo_arc(cr, r, H - r, r, G_PI / 2, G_PI); cairo_arc(cr, r, r, r, G_PI, 3 * G_PI / 2);
  cairo_close_path(cr);
  cairo_set_source_rgb(cr, d ? .09 : .97, d ? .10 : .96, d ? .12 : .94);
  cairo_fill(cr);
  cairo_set_source_rgb(cr, d ? .12 : .94, d ? .13 : .93, d ? .16 : .90);   /* colonne */
  cairo_rectangle(cr, 8, 8, W * .28, H - 16); cairo_fill(cr);
  cairo_set_source_rgb(cr, d ? .14 : 1, d ? .15 : 1, d ? .18 : 1);          /* carte */
  cairo_rectangle(cr, W * .28 + 16, 16, W * .62 - 24, H * .34); cairo_fill(cr);
  cairo_rectangle(cr, W * .28 + 16, H * .34 + 24, W * .62 - 24, H * .30); cairo_fill(cr);
  gdk_cairo_set_source_rgba(cr, &acc);
  cairo_rectangle(cr, W * .28 + 24, H * .34 + 32, W * .22, 10); cairo_fill(cr);
  cairo_rectangle(cr, 14, 16, W * .28 - 12, 9); cairo_fill(cr);
  return FALSE;
}
static void mode_chosen(GtkButton *b, gpointer id) {
  pref_set("theme-mode", id);
  pref_set("theme-preset", "");
  GtkWidget *row = gtk_widget_get_parent(GTK_WIDGET(b));
  GList *kids = gtk_container_get_children(GTK_CONTAINER(row));
  for (GList *k = kids; k; k = k->next)
    gtk_style_context_remove_class(gtk_widget_get_style_context(k->data), "selected");
  g_list_free(kids);
  gtk_style_context_add_class(gtk_widget_get_style_context(GTK_WIDGET(b)), "selected");
  rx_appearance_changed();
}
static gboolean swatch_draw(GtkWidget *w, cairo_t *cr, gpointer data) {
  const RxAccent *a = data;
  int W = gtk_widget_get_allocated_width(w), H = gtk_widget_get_allocated_height(w);
  GdkRGBA c;
  gdk_rgba_parse(&c, a->c[0]);
  double cx = W / 2.0, cy = H / 2.0, r = MIN(W, H) / 2.0 - 4;
  if (a == rx_accent()) {
    cairo_arc(cr, cx, cy, r + 3, 0, 2 * G_PI);
    gdk_cairo_set_source_rgba(cr, &c);
    cairo_set_line_width(cr, 2);
    cairo_stroke(cr);
    r -= 3;
  }
  cairo_arc(cr, cx, cy, r, 0, 2 * G_PI);
  gdk_cairo_set_source_rgba(cr, &c);
  cairo_fill(cr);
  return FALSE;
}
static void accent_chosen(GtkButton *b, gpointer data) {
  const RxAccent *a = data;
  pref_set("accent", a->id);
  pref_set("theme-preset", "");
  gtk_widget_queue_draw(gtk_widget_get_parent(GTK_WIDGET(b)));
  rx_appearance_changed();
}
/* Thèmes complets : mode, accent, fond d'écran et barre en un clic. */
typedef struct { const char *id, *name, *mode, *accent, *wallpaper, *bar; } RxThemePreset;
static const RxThemePreset rx_presets[] = {
  {"ruxen", "Ruxen", "clair", "ambre", "/usr/share/ruxen/wallpaper.png", "dark"},
  {"crepuscule", "Crépuscule", "sombre", "violet", "/usr/share/ruxen/wallpapers/crepuscule.svg", "dark"},
  {"ocean", "Océan", "clair", "cyan", "/usr/share/ruxen/wallpapers/ocean.svg", "clear"},
  {"foret", "Forêt", "clair", "vert", "/usr/share/ruxen/wallpapers/foret.svg", "light"},
  {"nuit", "Nuit étoilée", "sombre", "bleu", "/usr/share/ruxen/wallpapers/nuit-etoilee.svg", "dark"},
  {"ambre", "Ambre", "sombre", "ambre", "/usr/share/ruxen/wallpapers/ambre.svg", "dark"},
  {"lavande", "Lavande", "clair", "violet", "/usr/share/ruxen/wallpapers/lavande.svg", "light"},
  {"galets", "Galets", "clair", "rose", "/usr/share/ruxen/wallpapers/galets.svg", "light"},
  {"graphite", "Graphite", "sombre", "graphite", "/usr/share/ruxen/wallpapers/minuit.svg", "dark"},
};
static gboolean preset_draw(GtkWidget *w, cairo_t *cr, gpointer data) {
  const RxThemePreset *t = data;
  int W = gtk_widget_get_allocated_width(w), H = gtk_widget_get_allocated_height(w);
  GdkPixbuf *pix = g_object_get_data(G_OBJECT(w), "pix");
  gboolean dark = !strcmp(t->mode, "sombre");
  char *cur = pref_string("theme-preset", "");
  gboolean sel = !strcmp(cur, t->id);
  g_free(cur);
  const char *accent = "#e39b2d";
  for (guint i = 0; i < G_N_ELEMENTS(rx_accents); i++)
    if (!strcmp(rx_accents[i].id, t->accent)) accent = rx_accents[i].c[0];
  GdkRGBA acc;
  gdk_rgba_parse(&acc, accent);
  double r = 12, x = 3, y = 3, wd = W - 6, h = H - 6;
  cairo_new_sub_path(cr);
  cairo_arc(cr, x + wd - r, y + r, r, -G_PI / 2, 0);
  cairo_arc(cr, x + wd - r, y + h - r, r, 0, G_PI / 2);
  cairo_arc(cr, x + r, y + h - r, r, G_PI / 2, G_PI);
  cairo_arc(cr, x + r, y + r, r, G_PI, 3 * G_PI / 2);
  cairo_close_path(cr);
  cairo_save(cr);
  cairo_clip_preserve(cr);
  if (pix) {
    double sc = fmax(wd / gdk_pixbuf_get_width(pix), h / gdk_pixbuf_get_height(pix));
    cairo_save(cr);
    cairo_translate(cr, x + (wd - gdk_pixbuf_get_width(pix) * sc) / 2, y + (h - gdk_pixbuf_get_height(pix) * sc) / 2);
    cairo_scale(cr, sc, sc);
    gdk_cairo_set_source_pixbuf(cr, pix, 0, 0);
    cairo_paint(cr);
    cairo_restore(cr);
  }
  /* Petite fenêtre aux couleurs du mode, avec l'accent. */
  double fx = x + wd * .18, fy = y + h * .2, fw = wd * .64, fh = h * .62;
  cairo_set_source_rgba(cr, dark ? .09 : .98, dark ? .10 : .97, dark ? .13 : .95, .96);
  cairo_rectangle(cr, fx, fy, fw, fh);
  cairo_fill(cr);
  cairo_set_source_rgba(cr, dark ? .15 : .92, dark ? .16 : .91, dark ? .20 : .88, 1);
  cairo_rectangle(cr, fx, fy, fw * .3, fh);
  cairo_fill(cr);
  gdk_cairo_set_source_rgba(cr, &acc);
  cairo_rectangle(cr, fx + fw * .38, fy + fh * .62, fw * .3, fh * .16);
  cairo_fill(cr);
  cairo_rectangle(cr, fx + fw * .05, fy + fh * .12, fw * .2, fh * .1);
  cairo_fill(cr);
  cairo_restore(cr);
  if (sel) {
    gdk_cairo_set_source_rgba(cr, &acc);
    cairo_set_line_width(cr, 3);
  } else {
    cairo_set_source_rgba(cr, .08, .09, .12, .12);
    cairo_set_line_width(cr, 1);
  }
  cairo_stroke(cr);
  return FALSE;
}
static void preset_chosen(GtkButton *b, gpointer data) {
  const RxThemePreset *t = data;
  pref_set("theme-preset", t->id);
  pref_set("theme-mode", t->mode);
  pref_set("accent", t->accent);
  pref_set("bar-style", t->bar);
  if (g_file_test(t->wallpaper, G_FILE_TEST_EXISTS)) pref_set("wallpaper", t->wallpaper);
  GtkWidget *grid = gtk_widget_get_parent(gtk_widget_get_parent(GTK_WIDGET(b)));
  if (grid) gtk_widget_queue_draw(grid);
  rx_appearance_changed();
}
static void presets_group(GtkWidget *body) {
  gtk_box_pack_start(GTK_BOX(body), label("Thèmes", "section-title"), FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(body),
                     label("Un clic change les couleurs, le mode et le fond d’écran. Vous pouvez ensuite tout ajuster ci-dessous.", "muted"),
                     FALSE, FALSE, 0);
  GtkWidget *grid = gtk_flow_box_new();
  gtk_flow_box_set_selection_mode(GTK_FLOW_BOX(grid), GTK_SELECTION_NONE);
  gtk_flow_box_set_min_children_per_line(GTK_FLOW_BOX(grid), 3);
  gtk_flow_box_set_max_children_per_line(GTK_FLOW_BOX(grid), 5);
  gtk_flow_box_set_column_spacing(GTK_FLOW_BOX(grid), 12);
  gtk_flow_box_set_row_spacing(GTK_FLOW_BOX(grid), 12);
  gtk_flow_box_set_homogeneous(GTK_FLOW_BOX(grid), TRUE);
  for (guint i = 0; i < G_N_ELEMENTS(rx_presets); i++) {
    const RxThemePreset *t = &rx_presets[i];
    GtkWidget *b = gtk_button_new(), *col = box(1, 6), *area = gtk_drawing_area_new();
    gtk_button_set_relief(GTK_BUTTON(b), GTK_RELIEF_NONE);
    gtk_style_context_add_class(gtk_widget_get_style_context(b), "wall-tile");
    gtk_widget_set_size_request(area, 150, 94);
    GdkPixbuf *pix = gdk_pixbuf_new_from_file_at_scale(t->wallpaper, 300, 190, TRUE, NULL);
    if (pix) g_object_set_data_full(G_OBJECT(area), "pix", pix, g_object_unref);
    g_signal_connect(area, "draw", G_CALLBACK(preset_draw), (gpointer)t);
    gtk_box_pack_start(GTK_BOX(col), area, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(col), label(t->name, NULL), FALSE, FALSE, 0);
    gtk_container_add(GTK_CONTAINER(b), col);
    g_signal_connect(b, "clicked", G_CALLBACK(preset_chosen), (gpointer)t);
    gtk_container_add(GTK_CONTAINER(grid), b);
  }
  gtk_box_pack_start(GTK_BOX(body), grid, FALSE, FALSE, 0);
}
static void appearance_page(GtkWidget *body) {
  presets_group(body);
  GtkWidget *g = settings_group(body, "Mode");
  GtkWidget *row = box(0, 16);
  gtk_style_context_add_class(gtk_widget_get_style_context(row), "group-row");
  const char *ids[] = {"clair", "sombre"}, *names[] = {"Clair", "Sombre"};
  char *mode_now = pref_string("theme-mode", "clair");
  for (int i = 0; i < 2; i++) {
    GtkWidget *b = gtk_button_new(), *col = box(1, 8), *area = gtk_drawing_area_new();
    gtk_style_context_add_class(gtk_widget_get_style_context(b), "mode-tile");
    if (!strcmp(mode_now, ids[i]))
      gtk_style_context_add_class(gtk_widget_get_style_context(b), "selected");
    gtk_widget_set_size_request(area, 170, 104);
    g_signal_connect(area, "draw", G_CALLBACK(mode_tile_draw), GINT_TO_POINTER(i));
    gtk_box_pack_start(GTK_BOX(col), area, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(col), label(names[i], NULL), FALSE, FALSE, 0);
    gtk_container_add(GTK_CONTAINER(b), col);
    g_signal_connect(b, "clicked", G_CALLBACK(mode_chosen), (gpointer)ids[i]);
    gtk_box_pack_start(GTK_BOX(row), b, FALSE, FALSE, 0);
  }
  g_free(mode_now);
  gtk_box_pack_start(GTK_BOX(g), row, FALSE, FALSE, 0);

  g = settings_group(body, "Couleur d’accent");
  GtkWidget *sw = box(0, 6);
  for (guint i = 0; i < G_N_ELEMENTS(rx_accents); i++) {
    GtkWidget *b = gtk_button_new(), *area = gtk_drawing_area_new();
    gtk_style_context_add_class(gtk_widget_get_style_context(b), "swatch");
    gtk_widget_set_tooltip_text(b, rx_accents[i].name);
    gtk_widget_set_size_request(area, 30, 30);
    g_signal_connect(area, "draw", G_CALLBACK(swatch_draw), (gpointer)&rx_accents[i]);
    gtk_container_add(GTK_CONTAINER(b), area);
    g_signal_connect(b, "clicked", G_CALLBACK(accent_chosen), (gpointer)&rx_accents[i]);
    gtk_box_pack_start(GTK_BOX(sw), b, FALSE, FALSE, 0);
  }
  setting_row(g, "Accent", "Boutons, sélections, interrupteurs et liens, dans toutes les applications.", sw);

  g = settings_group(body, "Effets");
  setting_row(g, "Coins arrondis et ombres", "Fenêtres arrondies (12 px) et ombre douce, dessinées par le compositeur.",
              toggle_applied("effects-shadows", TRUE, rx_appearance_changed));
  setting_row(g, "Animations", "Ouverture des fenêtres, aperçu d’ancrage et transitions.",
              toggle_applied("effects-animations", TRUE, NULL));
  add_settings_card(body, "Applications externes",
                    "Les applications installées suivent elles aussi le mode clair ou sombre "
                    "et la couleur d’accent, immédiatement.");
}

/* ---------- Polices ---------- */
static GtkWidget *font_preview;
static void font_preview_update(void) {
  if (!font_preview) return;
  char *ui = pref_string("font-ui", "Inter"), *title = pref_string("font-title", "Manrope"),
       *mono = pref_string("font-mono", "JetBrains Mono");
  int size = rx_font_size();
  char *et = g_markup_escape_text(title, -1), *eu = g_markup_escape_text(ui, -1),
       *em = g_markup_escape_text(mono, -1);
  char *m = g_strdup_printf(
      "<span font_family='%s' size='%d' weight='bold'>Ruxen, l’écriture du système</span>\n"
      "<span font_family='%s' size='%d'>Portez ce vieux whisky au juge blond qui fume. 0123456789 — « À bientôt ! »</span>\n"
      "<span font_family='%s' size='%d'>ruxen$ apt install gimp   # → { 0O 1lI }</span>",
      et, (size + 8) * PANGO_SCALE, eu, size * PANGO_SCALE, em, size * PANGO_SCALE);
  gtk_label_set_markup(GTK_LABEL(font_preview), m);
  g_free(m); g_free(et); g_free(eu); g_free(em); g_free(ui); g_free(title); g_free(mono);
}
static void fonts_changed(void) {
  font_preview_update();
  rx_appearance_changed();
}
static void font_preview_destroyed(GtkWidget *w, gpointer u) { (void)w; (void)u; font_preview = NULL; }
/* Familles installées, triées, pour les listes. */
static GPtrArray *installed_families(gboolean mono_only) {
  PangoFontMap *map = pango_cairo_font_map_get_default();
  PangoFontFamily **fams = NULL;
  int n = 0;
  pango_font_map_list_families(map, &fams, &n);
  GPtrArray *names = g_ptr_array_new_with_free_func(g_free);
  for (int i = 0; i < n; i++) {
    const char *name = pango_font_family_get_name(fams[i]);
    if (mono_only && !pango_font_family_is_monospace(fams[i])) continue;
    if (!g_strcmp0(name, "Sans") || !g_strcmp0(name, "Serif") || !g_strcmp0(name, "Monospace") ||
        g_str_has_prefix(name, "Noto Color Emoji") || g_str_has_prefix(name, "System-ui")) continue;
    g_ptr_array_add(names, g_strdup(name));
  }
  g_free(fams);
  return names;
}
static int collate_ptr(gconstpointer a, gconstpointer b) {
  return g_utf8_collate(*(char *const *)a, *(char *const *)b);
}
static GtkWidget *font_choice(const char *key, const char *def, gboolean mono) {
  GPtrArray *f = installed_families(mono);
  g_ptr_array_sort(f, collate_ptr);
  const char **ids = g_new0(const char *, f->len + 1);
  for (guint i = 0; i < f->len; i++) ids[i] = f->pdata[i];
  GtkWidget *c = choice_applied(key, def, ids, ids, f->len, fonts_changed);
  g_object_set_data_full(G_OBJECT(c), "families", f, (GDestroyNotify)g_ptr_array_unref);
  g_object_set_data_full(G_OBJECT(c), "ids", ids, g_free);
  return c;
}
static void fonts_reset(GtkButton *b, gpointer u) {
  (void)b; (void)u;
  pref_set("font-ui", "Inter"); pref_set("font-title", "Manrope");
  pref_set("font-mono", "JetBrains Mono"); pref_set("font-size", "10");
  pref_set("font-aa", "gris"); pref_set("font-hinting", "leger");
  rx_appearance_changed();
  settings_page(NULL, "Polices");
}
static void fonts_page(GtkWidget *body) {
  font_preview = gtk_label_new(NULL);
  gtk_label_set_xalign(GTK_LABEL(font_preview), 0);
  gtk_label_set_line_wrap(GTK_LABEL(font_preview), TRUE);
  g_signal_connect(font_preview, "destroy", G_CALLBACK(font_preview_destroyed), NULL);
  GtkWidget *card = box(1, 0);
  gtk_style_context_add_class(gtk_widget_get_style_context(card), "card");
  gtk_box_pack_start(GTK_BOX(card), font_preview, FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(body), card, FALSE, FALSE, 0);
  font_preview_update();

  GtkWidget *g = settings_group(body, "Familles");
  setting_row(g, "Interface", "Menus, boutons, textes de toutes les applications.",
              font_choice("font-ui", "Inter", FALSE));
  setting_row(g, "Titres", "Grands titres des applications Ruxen.", font_choice("font-title", "Manrope", FALSE));
  setting_row(g, "Chasse fixe", "Terminal, code et éditeurs.", font_choice("font-mono", "JetBrains Mono", TRUE));
  g = settings_group(body, "Taille et rendu");
  setting_row(g, "Taille du texte", "8 à 16 points (10 par défaut).",
              scale_applied("font-size", "10", 8, 16, 1, 1, fonts_changed));
  const char *aa_ids[] = {"gris", "rgb", "aucun"},
             *aa_names[] = {"Niveaux de gris", "Sous-pixel (écrans LCD)", "Aucun"};
  setting_row(g, "Lissage", NULL, choice_applied("font-aa", "gris", aa_ids, aa_names, 3, fonts_changed));
  const char *h_ids[] = {"aucun", "leger", "moyen", "complet"},
             *h_names[] = {"Aucun", "Léger", "Moyen", "Complet"};
  setting_row(g, "Optimisation (hinting)", "Léger : formes fidèles ; Complet : texte plus net sur petits écrans.",
              choice_applied("font-hinting", "leger", h_ids, h_names, 4, fonts_changed));
  GtkWidget *reset = button("Rétablir les polices Ruxen", NULL);
  g_signal_connect(reset, "clicked", G_CALLBACK(fonts_reset), NULL);
  gtk_widget_set_halign(reset, GTK_ALIGN_START);
  gtk_box_pack_start(GTK_BOX(body), reset, FALSE, FALSE, 0);
}

/* ---------- Clavier ---------- */
static const char *const kb_codes[] = {
  "fr", "fr(oss)", "fr(bepo)", "fr(mac)", "be", "ch(fr)", "ca(fr)", "ca(multix)", "us", "us(intl)",
  "us(mac)", "gb", "de", "ch", "es", "it", "pt", "br", "nl", "se", "no", "dk", "fi", "pl", "cz",
  "tr", "ru", "ua", "gr", "ara", "il", "jp", "kr", "cn", "in"};
static const char *const kb_names[] = {
  "Français (AZERTY)", "Français (AZERTY, variante sans touches mortes Sun)", "Français (Bépo)",
  "Français (Macintosh)", "Belge", "Suisse romand", "Canadien français", "Canadien multilingue",
  "Anglais américain (QWERTY)", "Anglais américain international", "Anglais américain (Macintosh)",
  "Anglais britannique", "Allemand (QWERTZ)", "Suisse alémanique", "Espagnol", "Italien", "Portugais",
  "Portugais brésilien", "Néerlandais", "Suédois", "Norvégien", "Danois", "Finnois", "Polonais", "Tchèque",
  "Turc", "Russe", "Ukrainien", "Grec", "Arabe", "Hébreu", "Japonais", "Coréen", "Chinois", "Indien"};

static const char *kb_name(const char *code) {
  for (guint i = 0; i < G_N_ELEMENTS(kb_codes); i++)
    if (!strcmp(code, kb_codes[i])) return kb_names[i];
  return code;
}
static GPtrArray *kb_current(void) {
  char *def = kb_system_default();
  char *list = pref_string("kb-layouts", def);
  g_free(def);
  char **codes = g_strsplit(list, ",", -1);
  GPtrArray *a = g_ptr_array_new_with_free_func(g_free);
  for (int i = 0; codes[i]; i++) if (*g_strstrip(codes[i])) g_ptr_array_add(a, g_strdup(codes[i]));
  g_strfreev(codes);
  g_free(list);
  return a;
}
static void kb_save(GPtrArray *a) {
  GString *s = g_string_new(NULL);
  for (guint i = 0; i < a->len; i++) {
    if (i) g_string_append_c(s, ',');
    g_string_append(s, a->pdata[i]);
  }
  pref_set("kb-layouts", s->str);
  g_string_free(s, TRUE);
  kb_apply();
}
static void kb_action(GtkButton *b, gpointer data) {
  int action = GPOINTER_TO_INT(data);       /* 0 retirer, 1 monter */
  int idx = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(b), "idx"));
  GPtrArray *a = kb_current();
  if (action == 0 && a->len > 1) g_ptr_array_remove_index(a, idx);
  else if (action == 1 && idx > 0) {
    gpointer t = a->pdata[idx]; a->pdata[idx] = a->pdata[idx - 1]; a->pdata[idx - 1] = t;
  }
  kb_save(a);
  g_ptr_array_unref(a);
  settings_page(NULL, "Clavier");
}
static void kb_add(GtkComboBox *c, gpointer u) {
  (void)u;
  const char *id = gtk_combo_box_get_active_id(c);
  if (!id) return;
  GPtrArray *a = kb_current();
  gboolean present = FALSE;
  for (guint i = 0; i < a->len; i++) if (!strcmp(a->pdata[i], id)) present = TRUE;
  if (!present) g_ptr_array_add(a, g_strdup(id));
  kb_save(a);
  g_ptr_array_unref(a);
  settings_page(NULL, "Clavier");
}
static void keyboard_page(GtkWidget *body) {
  GtkWidget *g = settings_group(body, "Dispositions");
  GPtrArray *a = kb_current();
  for (guint i = 0; i < a->len; i++) {
    GtkWidget *actions = box(0, 6);
    if (i > 0) {
      GtkWidget *up = button("Monter", NULL);
      g_object_set_data(G_OBJECT(up), "idx", GINT_TO_POINTER(i));
      g_signal_connect(up, "clicked", G_CALLBACK(kb_action), GINT_TO_POINTER(1));
      gtk_box_pack_start(GTK_BOX(actions), up, FALSE, FALSE, 0);
    }
    if (a->len > 1) {
      GtkWidget *rm = button("Retirer", NULL);
      g_object_set_data(G_OBJECT(rm), "idx", GINT_TO_POINTER(i));
      g_signal_connect(rm, "clicked", G_CALLBACK(kb_action), GINT_TO_POINTER(0));
      gtk_box_pack_start(GTK_BOX(actions), rm, FALSE, FALSE, 0);
    }
    setting_row(g, kb_name(a->pdata[i]), i == 0 ? "Disposition principale" : NULL, actions);
  }
  g_ptr_array_unref(a);
  GtkWidget *add = gtk_combo_box_text_new();
  gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(add), "", "Ajouter une disposition…");
  for (guint i = 0; i < G_N_ELEMENTS(kb_codes); i++)
    gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(add), kb_codes[i], kb_names[i]);
  gtk_combo_box_set_active(GTK_COMBO_BOX(add), 0);
  g_signal_connect(add, "changed", G_CALLBACK(kb_add), NULL);
  setting_row(g, "Autre disposition", NULL, add);
  const char *sw_ids[] = {"grp:alt_shift_toggle", "grp:win_space_toggle", "grp:ctrl_shift_toggle", "grp:caps_toggle"},
             *sw_names[] = {"Alt+Maj", "Super+Espace", "Ctrl+Maj", "Verr. Maj"};
  setting_row(g, "Changer de disposition", "Raccourci actif quand plusieurs dispositions sont listées.",
              choice_applied("kb-switch", "grp:alt_shift_toggle", sw_ids, sw_names, 4, kb_apply));
  const char *c_ids[] = {"", "compose:ralt", "compose:rwin", "compose:menu", "compose:caps"},
             *c_names[] = {"Aucune", "Alt Gr droite", "Super droite", "Menu", "Verr. Maj"};
  setting_row(g, "Touche de composition", "Pour écrire œ, ß, ñ… en enchaînant deux touches.",
              choice_applied("kb-compose", "", c_ids, c_names, 5, kb_apply));

  GtkWidget *test = gtk_entry_new();
  gtk_entry_set_placeholder_text(GTK_ENTRY(test), "Tapez ici pour essayer le clavier : àéèçù € @ # ~");
  gtk_widget_set_hexpand(test, TRUE);
  g = settings_group(body, "Essai");
  GtkWidget *row = box(0, 0);
  gtk_style_context_add_class(gtk_widget_get_style_context(row), "group-row");
  gtk_box_pack_start(GTK_BOX(row), test, TRUE, TRUE, 0);
  gtk_box_pack_start(GTK_BOX(g), row, FALSE, FALSE, 0);

  g = settings_group(body, "Répétition des touches");
  setting_row(g, "Délai avant répétition", "150 ms (rapide) à 1 s.",
              scale_applied("kb-delay", "400", 150, 1000, 10, 1, kb_apply));
  setting_row(g, "Vitesse de répétition", "5 à 60 caractères par seconde.",
              scale_applied("kb-rate", "30", 5, 60, 1, 1, kb_apply));

  g = settings_group(body, "Copier et coller");
  setting_row(g, "Ctrl+C et Ctrl+V dans le Terminal",
              "Ctrl+C copie si du texte est sélectionné, sinon interrompt la commande. Ctrl+Maj+C/V marchent toujours.",
              toggle_applied("term-ctrl-cv", TRUE, NULL));
  setting_row(g, "Garder le presse-papiers", "Le texte copié reste disponible après la fermeture de l’application.",
              toggle_applied("clipboard-keep", TRUE, NULL));

  add_settings_card(body, "Raccourcis du système",
      "Super+Espace : rechercher et lancer · Super+E : Fichiers · Super+Entrée : Terminal · Super+I : Paramètres\n"
      "Super+← / → : moitié d’écran · Super+↑ : agrandir · Super+↓ : restaurer · Super+D : bureau\n"
      "Ctrl+Maj+Échap : Gestionnaire des tâches · Alt+Tab : changer de fenêtre · Alt+F4 : fermer\n"
      "Super+L : verrouiller · Impr. écran : capture · Alt+Maj : disposition suivante");
}

/* ---------- Souris et pavé tactile ---------- */
static void pointer_page(GtkWidget *body) {
  GtkWidget *g = settings_group(body, "Souris");
  setting_row(g, "Vitesse du pointeur", NULL,
              scale_applied("mouse-speed", "0", -1, 1, .05, 1, pointer_apply));
  setting_row(g, "Défilement naturel", "Le contenu suit le mouvement des doigts ou de la molette.",
              toggle_applied("mouse-natural", FALSE, pointer_apply));
  setting_row(g, "Souris pour gaucher", "Inverse les boutons gauche et droit.",
              toggle_applied("mouse-left-handed", FALSE, pointer_apply));
  setting_row(g, "Double-clic", "Délai maximal entre deux clics (200 à 800 ms).",
              scale_applied("double-click", "400", 200, 800, 10, 1, pointer_apply));
  g = settings_group(body, "Pavé tactile");
  setting_row(g, "Vitesse", NULL, scale_applied("touchpad-speed", "0.2", -1, 1, .05, 1, pointer_apply));
  setting_row(g, "Toucher pour cliquer", NULL, toggle_applied("touchpad-tap", TRUE, pointer_apply));
  setting_row(g, "Défilement naturel", NULL, toggle_applied("touchpad-natural", TRUE, pointer_apply));
  add_settings_card(body, "Curseur", "La taille du curseur se règle dans Affichage.");
}

/* ---------- Multitâche ---------- */
static void snap_restart(void) {
  const char *k[] = {"pkill", "-x", "ruxen-snap", NULL};
  spawn_argv(k);
}
static void multitask_page(GtkWidget *body) {
  GtkWidget *g = settings_group(body, "Ancrer les fenêtres");
  setting_row(g, "Glisser vers un bord", "Gauche ou droite : moitié d’écran · haut : agrandir · coins : quart.",
              toggle_applied("snap-drag", TRUE, snap_restart));
  setting_row(g, "Assistant de partage d’écran", "Après un ancrage, proposer une autre fenêtre pour l’autre moitié.",
              toggle_applied("snap-assist", TRUE, NULL));
  setting_row(g, "Espace entre les fenêtres ancrées", "0 à 16 pixels.",
              scale_applied("snap-gap", "0", 0, 16, 1, 1, NULL));
  add_settings_card(body, "Au clavier",
      "Super+← / Super+→ : moitié gauche / droite · Super+↑ : agrandir · Super+↓ : taille d’origine\n"
      "Super+pavé 7, 9, 1, 3 : quarts d’écran · survol du bouton Agrandir : choix de la disposition\n"
      "Alt+Tab : passer d’une fenêtre à l’autre · Super+D : afficher le bureau");
}

/* ---------- Applications par défaut ---------- */
typedef struct { const char *title, *mime; } DefaultKind;
static const DefaultKind default_kinds[] = {
  {"Navigateur Web", "x-scheme-handler/https"}, {"Courrier", "x-scheme-handler/mailto"},
  {"Musique", "audio/mpeg"}, {"Vidéos", "video/mp4"}, {"Images", "image/png"},
  {"Documents PDF", "application/pdf"}, {"Texte", "text/plain"},
  {"Traitement de texte", "application/vnd.oasis.opendocument.text"},
  {"Archives", "application/zip"}};
static const char *const default_family[][6] = {
  {"x-scheme-handler/http", "text/html", NULL},
  {NULL}, {"audio/ogg", "audio/flac", "audio/x-wav", "audio/mp4", NULL},
  {"video/x-matroska", "video/webm", "video/quicktime", "video/x-msvideo", NULL},
  {"image/jpeg", "image/gif", "image/webp", "image/svg+xml", NULL},
  {NULL}, {"text/markdown", "text/x-csrc", NULL},
  {"application/vnd.openxmlformats-officedocument.wordprocessingml.document", "application/msword", NULL},
  {"application/x-tar", "application/x-7z-compressed", NULL}};
static void default_changed(GtkComboBox *c, gpointer data) {
  int k = GPOINTER_TO_INT(data);
  const char *id = gtk_combo_box_get_active_id(c);
  if (!id) return;
  GDesktopAppInfo *info = g_desktop_app_info_new(id);
  if (!info) return;
  g_app_info_set_as_default_for_type(G_APP_INFO(info), default_kinds[k].mime, NULL);
  for (int i = 0; default_family[k][i]; i++)
    g_app_info_set_as_default_for_type(G_APP_INFO(info), default_family[k][i], NULL);
  g_object_unref(info);
}
static void default_apps_page(GtkWidget *body) {
  GtkWidget *g = settings_group(body, NULL);
  for (guint k = 0; k < G_N_ELEMENTS(default_kinds); k++) {
    GList *apps = g_app_info_get_all_for_type(default_kinds[k].mime);
    GAppInfo *def = g_app_info_get_default_for_type(default_kinds[k].mime, FALSE);
    GtkWidget *c = gtk_combo_box_text_new();
    int n = 0;
    for (GList *l = apps; l; l = l->next) {
      const char *id = g_app_info_get_id(l->data);
      if (!id) continue;
      gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(c), id, g_app_info_get_display_name(l->data));
      n++;
    }
    if (def && g_app_info_get_id(def)) gtk_combo_box_set_active_id(GTK_COMBO_BOX(c), g_app_info_get_id(def));
    if (!n) {
      gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(c), "", "Aucune application installée");
      gtk_combo_box_set_active(GTK_COMBO_BOX(c), 0);
      gtk_widget_set_sensitive(c, FALSE);
    }
    g_signal_connect(c, "changed", G_CALLBACK(default_changed), GINT_TO_POINTER(k));
    setting_row(g, default_kinds[k].title, NULL, c);
    if (def) g_object_unref(def);
    g_list_free_full(apps, g_object_unref);
  }
  add_settings_card(body, "Où est-ce enregistré ?",
                    "Dans ~/.config/mimeapps.list : seul votre compte est concerné. "
                    "Les applications installées depuis la Boutique ou avec apt apparaissent ici automatiquement.");
}

/* ---------- Stockage ---------- */
typedef struct { GtkWidget *label; char *path; } SizeJob;
static guint64 tree_size(const char *path, int depth) {
  GStatBuf st;
  if (g_lstat(path, &st) != 0) return 0;
  if (!S_ISDIR(st.st_mode)) return (guint64)st.st_blocks * 512;
  if (depth > 64) return 0;
  guint64 total = 0;
  GDir *d = g_dir_open(path, 0, NULL);
  if (!d) return 0;
  const char *n;
  while ((n = g_dir_read_name(d))) {
    char *p = g_build_filename(path, n, NULL);
    total += tree_size(p, depth + 1);
    g_free(p);
  }
  g_dir_close(d);
  return total;
}
static void size_thread(GTask *t, gpointer src, gpointer data, GCancellable *c) {
  (void)src; (void)c;
  SizeJob *j = data;
  guint64 *v = g_new(guint64, 1);
  *v = tree_size(j->path, 0);
  g_task_return_pointer(t, v, g_free);
}
static void size_done(GObject *src, GAsyncResult *res, gpointer data) {
  (void)src;
  SizeJob *j = data;
  guint64 *v = g_task_propagate_pointer(G_TASK(res), NULL);
  if (v && GTK_IS_LABEL(j->label)) {
    char *s = g_format_size(*v);
    gtk_label_set_text(GTK_LABEL(j->label), s);
    g_free(s);
  }
  g_free(v);
  if (j->label) g_object_remove_weak_pointer(G_OBJECT(j->label), (gpointer *)&j->label);
  g_free(j->path);
  g_free(j);
}
static void size_async(const char *path, GtkWidget *label_w) {
  SizeJob *j = g_new0(SizeJob, 1);
  j->label = label_w;
  j->path = g_strdup(path);
  g_object_add_weak_pointer(G_OBJECT(label_w), (gpointer *)&j->label);
  GTask *t = g_task_new(NULL, NULL, size_done, j);
  g_task_set_task_data(t, j, NULL);
  g_task_run_in_thread(t, size_thread);
  g_object_unref(t);
}
static void volume_row(GtkWidget *g, const char *title, const char *path) {
  struct statvfs s;
  if (statvfs(path, &s) != 0) return;
  guint64 total = (guint64)s.f_blocks * s.f_frsize, avail = (guint64)s.f_bavail * s.f_frsize;
  guint64 used = total > avail ? total - avail : 0;
  char *u = g_format_size(used), *t = g_format_size(total), *a = g_format_size(avail);
  char *sub = g_strdup_printf("%s utilisés sur %s · %s disponibles", u, t, a);
  GtkWidget *bar = gtk_level_bar_new_for_interval(0, 1);
  gtk_level_bar_set_value(GTK_LEVEL_BAR(bar), total ? (double)used / total : 0);
  gtk_widget_set_size_request(bar, 220, 10);
  setting_row(g, title, sub, bar);
  g_free(u); g_free(t); g_free(a); g_free(sub);
}
static void settings_storage_page(GtkWidget *body) {
  GtkWidget *g = settings_group(body, "Volumes");
  volume_row(g, "Système (lecture seule)", "/");
  volume_row(g, "Données et dossiers personnels", g_file_test("/data", G_FILE_TEST_IS_DIR) ? "/data" : g_get_home_dir());
  g = settings_group(body, "Votre dossier personnel");
  const char *dirs[] = {"Documents", "Images", "Vidéos", "Musique", "Téléchargements", "Bureau", ".cache", ".local/share/flatpak"};
  const char *names[] = {"Documents", "Images", "Vidéos", "Musique", "Téléchargements", "Bureau",
                         "Caches des applications", "Applications de la Boutique"};
  for (guint i = 0; i < G_N_ELEMENTS(dirs); i++) {
    char *p = g_build_filename(g_get_home_dir(), dirs[i], NULL);
    if (g_file_test(p, G_FILE_TEST_IS_DIR)) {
      GtkWidget *l = label("calcul…", "muted");
      setting_row(g, names[i], NULL, l);
      size_async(p, l);
    }
    g_free(p);
  }
  if (g_file_test("/data/compat/debian", G_FILE_TEST_IS_DIR)) {
    GtkWidget *l = label("calcul…", "muted");
    setting_row(g, "Compatibilité des logiciels en ligne de commande", NULL, l);
    size_async("/data/compat/debian", l);
  }
  GtkWidget *open = button("Ouvrir Fichiers", "/usr/bin/ruxen-desktop --files");
  gtk_widget_set_halign(open, GTK_ALIGN_START);
  gtk_box_pack_start(GTK_BOX(body), open, FALSE, FALSE, 0);
}

/* ---------- Langue et région ---------- */
static void language_page(GtkWidget *body) {
  const char *ids[] = {"fr_FR.UTF-8", "fr_BE.UTF-8", "fr_CH.UTF-8", "fr_CA.UTF-8", "en_US.UTF-8",
                       "en_GB.UTF-8", "de_DE.UTF-8", "es_ES.UTF-8", "it_IT.UTF-8", "pt_PT.UTF-8",
                       "pt_BR.UTF-8", "nl_NL.UTF-8", "ar_MA.UTF-8"};
  const char *names[] = {"Français (France)", "Français (Belgique)", "Français (Suisse)", "Français (Canada)",
                         "English (United States)", "English (United Kingdom)", "Deutsch", "Español",
                         "Italiano", "Português", "Português (Brasil)", "Nederlands", "العربية (المغرب)"};
  GtkWidget *g = settings_group(body, NULL);
  setting_row(g, "Langue et formats", "Dates, nombres et langue des applications. Appliqué à la prochaine ouverture de session.",
              choice_applied("lang", "fr_FR.UTF-8", ids, names, G_N_ELEMENTS(ids), NULL));
  const char *w_ids[] = {"lundi", "dimanche"}, *w_names[] = {"Lundi", "Dimanche"};
  setting_row(g, "Premier jour de la semaine", NULL,
              choice_applied("week-start", "lundi", w_ids, w_names, 2, NULL));
  time_t now = time(NULL);
  struct tm tm;
  localtime_r(&now, &tm);
  char ex[128];
  strftime(ex, sizeof ex, "%A %e %B %Y · %H:%M", &tm);
  char *sample = g_strdup_printf("%s · 1 234 567,89 € · 21,5 °C", ex);
  add_settings_card(body, "Aperçu des formats", sample);
  g_free(sample);
}

/* ---------- Rail : entrée unique ---------- */
static gboolean system_settings_page(const char *page, GtkWidget *body) {
  if (!strcmp(page, "Apparence")) appearance_page(body);
  else if (!strcmp(page, "Polices")) fonts_page(body);
  else if (!strcmp(page, "Clavier")) keyboard_page(body);
  else if (!strcmp(page, "Souris et pavé tactile")) pointer_page(body);
  else if (!strcmp(page, "Multitâche")) multitask_page(body);
  else if (!strcmp(page, "Applications par défaut")) default_apps_page(body);
  else if (!strcmp(page, "Stockage")) settings_storage_page(body);
  else if (!strcmp(page, "Langue et région")) language_page(body);
  else return FALSE;
  return TRUE;
}
