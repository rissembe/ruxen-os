/* Preferences live in the user's persistent home and are observed by the shell.
 */
static GKeyFile *preferences(void) {
  GKeyFile *k = g_key_file_new();
  char *p =
      g_build_filename(g_get_user_config_dir(), "ruxen", "desktop.ini", NULL);
  g_key_file_load_from_file(k, p, G_KEY_FILE_NONE, NULL);
  g_free(p);
  return k;
}
static void preference_save(GKeyFile *k) {
  char *d = g_build_filename(g_get_user_config_dir(), "ruxen", NULL);
  g_mkdir_with_parents(d, 0700);
  char *p = g_build_filename(d, "desktop.ini", NULL);
  gsize n;
  char *data = g_key_file_to_data(k, &n, NULL);
  GError *e = NULL;
  if (!g_file_set_contents(p, data, n, &e)) {
    g_warning("Préférences : %s", e->message);
    g_error_free(e);
  }
  g_free(data);
  g_free(p);
  g_free(d);
}
static char *pref_string(const char *key, const char *fallback) {
  GKeyFile *k = preferences();
  char *v = g_key_file_get_string(k, "Desktop", key, NULL);
  g_key_file_unref(k);
  return v ? v : g_strdup(fallback);
}
static void pref_set(const char *key, const char *value) {
  GKeyFile *k = preferences();
  g_key_file_set_string(k, "Desktop", key, value);
  preference_save(k);
  g_key_file_unref(k);
}
static void choice_changed(GtkComboBox *combo, gpointer key) {
  const char *id = gtk_combo_box_get_active_id(combo);
  if (id)
    pref_set(key, id);
}
static GtkWidget *choice(const char *key, const char *fallback,
                         const char **ids, const char **names, int n) {
  GtkWidget *c = gtk_combo_box_text_new();
  char *value = pref_string(key, fallback);
  for (int i = 0; i < n; i++)
    gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(c), ids[i], names[i]);
  gtk_combo_box_set_active_id(GTK_COMBO_BOX(c), value);
  g_free(value);
  g_signal_connect(c, "changed", G_CALLBACK(choice_changed), (gpointer)key);
  return c;
}
static void wallpaper_chosen(GtkButton *b, gpointer path) {
  (void)b;
  pref_set("wallpaper", path);
}
/* « Définir comme fond d’écran » depuis Photos ou Fichiers :
   ruxen-desktop --set-wallpaper <chemin>. L'image est copiée dans les
   préférences, pour rester valable si la source disparaît. */
static int rx_set_wallpaper_cli(const char *path) {
  GError *e = NULL;
  GdkPixbuf *pix = gdk_pixbuf_new_from_file_at_scale(path, 64, 64, TRUE, &e);
  if (!pix) {
    g_printerr("Image illisible : %s\n", e ? e->message : path);
    g_clear_error(&e);
    return 1;
  }
  g_object_unref(pix);
  char *dir = g_build_filename(g_get_user_config_dir(), "ruxen", "wallpapers", NULL);
  g_mkdir_with_parents(dir, 0700);
  char *base = g_path_get_basename(path), *dest = g_build_filename(dir, base, NULL);
  GFile *src = g_file_new_for_path(path), *dst = g_file_new_for_path(dest);
  gboolean ok = g_file_equal(src, dst) ||
                g_file_copy(src, dst, G_FILE_COPY_OVERWRITE, NULL, NULL, NULL, &e);
  if (ok)
    pref_set("wallpaper", dest);
  else {
    g_printerr("Copie impossible : %s\n", e->message);
    g_clear_error(&e);
  }
  g_object_unref(src);
  g_object_unref(dst);
  g_free(base);
  g_free(dest);
  g_free(dir);
  return ok ? 0 : 1;
}
static void wallpaper_import(GtkButton *b, gpointer unused) {
  (void)b;
  (void)unused;
  GtkWidget *d = gtk_file_chooser_dialog_new(
      "Choisir un fond d’écran", GTK_WINDOW(window),
      GTK_FILE_CHOOSER_ACTION_OPEN, "Annuler", GTK_RESPONSE_CANCEL,
      "Utiliser cette image", GTK_RESPONSE_ACCEPT, NULL);
  GtkFileFilter *filter = gtk_file_filter_new();
  gtk_file_filter_set_name(filter, "Images");
  gtk_file_filter_add_pixbuf_formats(filter);
  gtk_file_chooser_add_filter(GTK_FILE_CHOOSER(d), filter);
  if (gtk_dialog_run(GTK_DIALOG(d)) == GTK_RESPONSE_ACCEPT) {
    char *p = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(d));
    GError *e = NULL;
    GdkPixbuf *pix = gdk_pixbuf_new_from_file_at_scale(p, 320, 200, TRUE, &e);
    if (pix) { /* Copy the image into persistent preferences so a removable
                  source is safe. */
      char *dir = g_build_filename(g_get_user_config_dir(), "ruxen",
                                   "wallpapers", NULL);
      g_mkdir_with_parents(dir, 0700);
      char *base = g_path_get_basename(p),
           *dest = g_build_filename(dir, base, NULL);
      GFile *src = g_file_new_for_path(p), *dst = g_file_new_for_path(dest);
      if (g_file_copy(src, dst, G_FILE_COPY_OVERWRITE, NULL, NULL, NULL, &e))
        pref_set("wallpaper", dest);
      g_object_unref(src);
      g_object_unref(dst);
      g_free(base);
      g_free(dest);
      g_free(dir);
      g_object_unref(pix);
    }
    if (e) {
      GtkWidget *msg = gtk_message_dialog_new(
          GTK_WINDOW(d), GTK_DIALOG_MODAL, GTK_MESSAGE_ERROR, GTK_BUTTONS_CLOSE,
          "%s", e->message);
      gtk_dialog_run(GTK_DIALOG(msg));
      gtk_widget_destroy(msg);
      g_error_free(e);
    }
    g_free(p);
  }
  gtk_widget_destroy(d);
}
/* Une rangée dans un groupe (.group) : texte à gauche, contrôle à droite.
   Hors groupe, la rangée garde l'aspect carte. */
static void setting_row(GtkWidget *parent, const char *title,
                        const char *subtitle, GtkWidget *control) {
  GtkWidget *row = box(0, 18), *text = box(1, 3);
  gboolean grouped = gtk_style_context_has_class(
      gtk_widget_get_style_context(parent), "group");
  gtk_style_context_add_class(gtk_widget_get_style_context(row),
                              grouped ? "group-row" : "card");
  gtk_widget_set_valign(text, GTK_ALIGN_CENTER);
  gtk_box_pack_start(GTK_BOX(text), label(title, NULL), FALSE, FALSE, 0);
  if (subtitle)
    gtk_box_pack_start(GTK_BOX(text), label(subtitle, "muted"), FALSE, FALSE,
                       0);
  gtk_box_pack_start(GTK_BOX(row), text, TRUE, TRUE, 0);
  gtk_widget_set_valign(control, GTK_ALIGN_CENTER);
  gtk_box_pack_end(GTK_BOX(row), control, FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(parent), row, FALSE, FALSE, 0);
}
static GtkWidget *settings_group(GtkWidget *parent, const char *title) {
  if (title)
    gtk_box_pack_start(GTK_BOX(parent), label(title, "section-title"), FALSE,
                       FALSE, 0);
  GtkWidget *g = box(1, 0);
  gtk_style_context_add_class(gtk_widget_get_style_context(g), "group");
  gtk_box_pack_start(GTK_BOX(parent), g, FALSE, FALSE, 0);
  return g;
}
static void toggle_changed(GObject *sw, GParamSpec *ps, gpointer key) {
  (void)ps;
  pref_set(key, gtk_switch_get_active(GTK_SWITCH(sw)) ? "1" : "0");
}
static GtkWidget *toggle(const char *key, gboolean fallback) {
  GtkWidget *sw = gtk_switch_new();
  char *v = pref_string(key, fallback ? "1" : "0");
  gtk_switch_set_active(GTK_SWITCH(sw), strcmp(v, "0") != 0);
  g_free(v);
  g_signal_connect(sw, "notify::active", G_CALLBACK(toggle_changed),
                   (gpointer)key);
  return sw;
}
static void text_pref_changed(GtkEditable *e, gpointer key) {
  pref_set(key, gtk_entry_get_text(GTK_ENTRY(e)));
}
/* Fonds fournis avec Ruxen (scripts/gen-wallpapers.py pour les SVG). */
typedef struct { const char *file, *title; } RxWallpaper;
static const RxWallpaper rx_wallpapers[] = {
  {"/usr/share/ruxen/wallpaper.png", "Horizon"},
  {"/usr/share/ruxen/wallpapers/crepuscule.svg", "Crépuscule"},
  {"/usr/share/ruxen/wallpapers/nuit-etoilee.svg", "Nuit étoilée"},
  {"/usr/share/ruxen/wallpapers/matin-brumeux.svg", "Matin brumeux"},
  {"/usr/share/ruxen/wallpapers/ambre.svg", "Ambre"},
  {"/usr/share/ruxen/wallpapers/ocean.svg", "Océan"},
  {"/usr/share/ruxen/wallpapers/foret.svg", "Forêt"},
  {"/usr/share/ruxen/wallpapers/lavande.svg", "Lavande"},
  {"/usr/share/ruxen/wallpapers/galets.svg", "Galets"},
  {"/usr/share/ruxen/wallpapers/nebuleuse.svg", "Nébuleuse"},
  {"/usr/share/ruxen/wallpapers/minuit.svg", "Minuit"},
  {"/usr/share/ruxen/aurore.svg", "Aurore boréale"},
  {"/usr/share/ruxen/dunes.svg", "Dunes de lumière"},
};
static const char *rx_wallpaper_title(const char *path) {
  for (guint i = 0; i < G_N_ELEMENTS(rx_wallpapers); i++)
    if (!strcmp(path, rx_wallpapers[i].file)) return rx_wallpapers[i].title;
  return NULL;
}
/* Miniature de fond d'écran : image arrondie, anneau ambre si active. */
static gboolean wall_thumb_draw(GtkWidget *w, cairo_t *cr, gpointer path) {
  GtkAllocation a;
  gtk_widget_get_allocation(w, &a);
  GdkPixbuf *pix = g_object_get_data(G_OBJECT(w), "pix");
  char *current = pref_string("wallpaper", "/usr/share/ruxen/wallpaper.png");
  gboolean selected = !g_strcmp0(current, path);
  g_free(current);
  double r = 12, x = 3, y = 3, wd = a.width - 6, h = a.height - 6;
  cairo_new_sub_path(cr);
  cairo_arc(cr, x + wd - r, y + r, r, -G_PI / 2, 0);
  cairo_arc(cr, x + wd - r, y + h - r, r, 0, G_PI / 2);
  cairo_arc(cr, x + r, y + h - r, r, G_PI / 2, G_PI);
  cairo_arc(cr, x + r, y + r, r, G_PI, 3 * G_PI / 2);
  cairo_close_path(cr);
  cairo_save(cr);
  cairo_clip_preserve(cr);
  if (pix) {
    double sc = fmax(wd / gdk_pixbuf_get_width(pix),
                     h / gdk_pixbuf_get_height(pix));
    cairo_translate(cr, x + (wd - gdk_pixbuf_get_width(pix) * sc) / 2,
                    y + (h - gdk_pixbuf_get_height(pix) * sc) / 2);
    cairo_scale(cr, sc, sc);
    gdk_cairo_set_source_pixbuf(cr, pix, 0, 0);
    cairo_paint(cr);
  }
  cairo_restore(cr);
  if (selected) {
    cairo_set_source_rgb(cr, .89, .61, .18);
    cairo_set_line_width(cr, 3);
  } else {
    cairo_set_source_rgba(cr, .08, .09, .12, .10);
    cairo_set_line_width(cr, 1);
  }
  cairo_stroke(cr);
  return FALSE;
}
static void wall_tile_clicked(GtkButton *b, gpointer path) {
  pref_set("wallpaper", path);
  GtkWidget *gallery = gtk_widget_get_parent(GTK_WIDGET(b));
  if (gallery)
    gtk_widget_queue_draw(gallery);
}
static void dock_reset(GtkButton *b, gpointer unused) {
  (void)b;
  (void)unused;
  pref_set("dock-pinned", "files;browser;terminal;editor;settings;store");
}
static void personalization(GtkWidget *parent) {
  GtkWidget *gallery = gtk_flow_box_new();
  gtk_flow_box_set_selection_mode(GTK_FLOW_BOX(gallery), GTK_SELECTION_NONE);
  gtk_flow_box_set_min_children_per_line(GTK_FLOW_BOX(gallery), 3);
  gtk_flow_box_set_max_children_per_line(GTK_FLOW_BOX(gallery), 4);
  gtk_flow_box_set_column_spacing(GTK_FLOW_BOX(gallery), 14);
  gtk_flow_box_set_row_spacing(GTK_FLOW_BOX(gallery), 14);
  gtk_flow_box_set_homogeneous(GTK_FLOW_BOX(gallery), TRUE);
  static GPtrArray *paths;
  if (!paths) {
    paths = g_ptr_array_new_with_free_func(g_free);
    for (guint i = 0; i < G_N_ELEMENTS(rx_wallpapers); i++)
      if (g_file_test(rx_wallpapers[i].file, G_FILE_TEST_EXISTS))
        g_ptr_array_add(paths, g_strdup(rx_wallpapers[i].file));
  }
  /* Les images importées apparaissent aussi dans la galerie. */
  char *mine =
      g_build_filename(g_get_user_config_dir(), "ruxen", "wallpapers", NULL);
  GDir *dir = g_dir_open(mine, 0, NULL);
  const char *n;
  while (dir && (n = g_dir_read_name(dir))) {
    char *full = g_build_filename(mine, n, NULL);
    gboolean seen = FALSE;
    for (guint i = 0; i < paths->len; i++)
      if (!strcmp(full, g_ptr_array_index(paths, i)))
        seen = TRUE;
    if (seen)
      g_free(full);
    else
      g_ptr_array_add(paths, full);
  }
  if (dir)
    g_dir_close(dir);
  g_free(mine);
  for (guint i = 0; i < paths->len; i++) {
    const char *path = g_ptr_array_index(paths, i);
    GtkWidget *tile = gtk_button_new(), *content = box(1, 7),
              *thumb = gtk_drawing_area_new();
    gtk_style_context_add_class(gtk_widget_get_style_context(tile),
                                "wall-tile");
    gtk_button_set_relief(GTK_BUTTON(tile), GTK_RELIEF_NONE);
    gtk_widget_set_size_request(thumb, 176, 104);
    GdkPixbuf *pix = gdk_pixbuf_new_from_file_at_scale(path, 360, 220, TRUE, NULL);
    if (pix)
      g_object_set_data_full(G_OBJECT(thumb), "pix", pix, g_object_unref);
    g_signal_connect(thumb, "draw", G_CALLBACK(wall_thumb_draw),
                     (gpointer)path);
    char *base = g_path_get_basename(path);
    const char *title = rx_wallpaper_title(path);
    gtk_box_pack_start(GTK_BOX(content), thumb, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(content),
                       gtk_label_new(title ? title : base), FALSE, FALSE, 0);
    g_free(base);
    gtk_container_add(GTK_CONTAINER(tile), content);
    g_signal_connect(tile, "clicked", G_CALLBACK(wall_tile_clicked),
                     (gpointer)path);
    gtk_container_add(GTK_CONTAINER(gallery), tile);
  }
  gtk_box_pack_start(GTK_BOX(parent), label("Fond d’écran", "section-title"),
                     FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(parent), gallery, FALSE, FALSE, 0);
  GtkWidget *g = settings_group(parent, NULL);
  GtkWidget *import = button("Importer…", NULL);
  g_signal_connect(import, "clicked", G_CALLBACK(wallpaper_import), NULL);
  setting_row(g, "Image personnelle",
              "Copiée dans vos préférences : la source peut être retirée.",
              import);
  const char *fit[] = {"cover", "contain", "stretch", "center"},
             *fit_names[] = {"Remplir et recadrer", "Ajuster sans couper",
                             "Étirer", "Centrer à taille réelle"};
  setting_row(g, "Disposition", NULL, choice("fit", "cover", fit, fit_names, 4));
  const char *ratio[] = {"screen", "16:9", "4:3", "1:1", "9:16"},
             *ratio_names[] = {"Tout l’écran", "16:9 · paysage",
                               "4:3 · classique", "1:1 · carré",
                               "9:16 · portrait"};
  setting_row(g, "Format de l’image", "Recadre le fond, pas l’écran.",
              choice("ratio", "screen", ratio, ratio_names, 5));
  const char *quality[] = {"best", "fast"},
             *quality_names[] = {"Haute qualité", "Rapide"};
  setting_row(g, "Qualité d’affichage", NULL,
              choice("quality", "best", quality, quality_names, 2));

  g = settings_group(parent, "Barre du haut");
  const char *bar[] = {"dark", "clear", "light"},
             *bar_names[] = {"Encre translucide", "Très transparente",
                             "Claire"};
  setting_row(g, "Apparence", NULL, choice("bar-style", "dark", bar, bar_names, 3));
  setting_row(g, "Bouton d’alimentation", "Verrouiller, redémarrer, éteindre.",
              toggle("bar-power", TRUE));
  setting_row(g, "État du réseau", NULL, toggle("bar-network", TRUE));
  setting_row(g, "Volume", NULL, toggle("bar-volume", TRUE));
  setting_row(g, "Verrouillage rapide", NULL, toggle("bar-lock", TRUE));
  GtkWidget *name = gtk_entry_new();
  char *label_text = pref_string("bar-label-text", "Ruxen OS");
  gtk_entry_set_text(GTK_ENTRY(name), label_text);
  g_free(label_text);
  gtk_entry_set_width_chars(GTK_ENTRY(name), 14);
  g_signal_connect(name, "changed", G_CALLBACK(text_pref_changed),
                   "bar-label-text");
  setting_row(g, "Texte du menu", "Ouvre les applications au clic.", name);
  setting_row(g, "Afficher le texte du menu", NULL, toggle("bar-label", TRUE));

  g = settings_group(parent, "Menu d’alimentation");
  setting_row(g, "Se déconnecter", NULL, toggle("power-logout", TRUE));
  setting_row(g, "Redémarrer", NULL, toggle("power-reboot", TRUE));

  g = settings_group(parent, "Horloge");
  const char *clock[] = {"24", "12"},
             *clock_names[] = {"24 heures", "12 heures"};
  setting_row(g, "Format", NULL, choice("clock", "24", clock, clock_names, 2));
  const char *pos[] = {"center", "right"},
             *pos_names[] = {"Au centre", "À droite"};
  setting_row(g, "Position", NULL,
              choice("clock-position", "center", pos, pos_names, 2));
  setting_row(g, "Afficher la date", NULL, toggle("clock-date", TRUE));
  setting_row(g, "Afficher les secondes", NULL, toggle("clock-seconds", FALSE));

  g = settings_group(parent, "Dock");
  const char *dock_positions[] = {"bottom", "left", "right", "top", "off"},
             *dock_position_labels[] = {"En bas", "À gauche", "À droite", "En haut", "Masqué"};
  setting_row(g, "Position de la barre des tâches", NULL,
              choice("dock-position", "bottom", dock_positions, dock_position_labels, 5));
  setting_row(g, "Masquer automatiquement", "Approche le pointeur du bord choisi pour réafficher le dock.",
              toggle("dock-auto-hide", FALSE));
  const char *sizes[] = {"small", "normal", "large"},
             *size_names[] = {"Compact", "Normal", "Grand"};
  setting_row(g, "Taille des icônes", NULL,
              choice("dock-size", "normal", sizes, size_names, 3));
  GtkWidget *reset = button("Rétablir", NULL);
  g_signal_connect(reset, "clicked", G_CALLBACK(dock_reset), NULL);
  setting_row(g, "Apps épinglées",
              "Clic droit sur une icône du dock : garder, retirer, déplacer.",
              reset);

  g = settings_group(parent, "Texte");
  const char *scale[] = {"1.0", "1.15", "1.3"},
             *scale_names[] = {"100 %", "115 %", "130 %"};
  setting_row(g, "Taille du texte", "Appliquée à la prochaine ouverture des apps.",
              choice("text-scale", "1.0", scale, scale_names, 3));
}
