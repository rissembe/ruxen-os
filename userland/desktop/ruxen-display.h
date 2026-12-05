/* Page Affichage : définition (avec modes standard par format), mise à
   l'échelle HiDPI, confirmation avec retour automatique après 15 s. */
typedef struct { int w, h; } RxMode;
static const RxMode display_standard[] = {
    {1024, 768},  {1280, 960},  {1600, 1200}, /* 4:3 */
    {1280, 720},  {1600, 900},  {1920, 1080}, {2560, 1440}, {3840, 2160}, /* 16:9 */
    {1280, 800},  {1440, 900},  {1680, 1050}, {1920, 1200}, {2560, 1600}, /* 16:10 */
    {2560, 1080}, {3440, 1440},                                           /* 21:9 */
    {1280, 1024},                                                         /* 5:4 */
};
static GtkWidget *display_list, *display_status, *display_ratio_combo;
static char *display_previous;
static guint display_revert_id;
static GtkWidget *display_confirm;
static void (*display_ref_refresh)(void);
static int display_revert_left;
static const char *display_ratio_name(int w, int h) {
  int a = w, b = h;
  while (b) {
    int t = a % b;
    a = b;
    b = t;
  }
  int rw = w / a, rh = h / a;
  if (rw == 16 && rh == 9) return "16:9";
  if (rw == 8 && rh == 5) return "16:10";
  if (rw == 4 && rh == 3) return "4:3";
  if (rw == 5 && rh == 4) return "5:4";
  if ((rw == 64 && rh == 27) || (rw == 43 && rh == 18) || (rw == 12 && rh == 5))
    return "21:9";
  if (fabs((double)w / h - 16.0 / 9) < .02) return "16:9";
  return "autre";
}
static char *display_run(const char *arg1, const char *arg2, gboolean *ok) {
  char *argv[] = {"/usr/bin/ruxen-display", (char *)arg1, (char *)arg2, NULL};
  char *out = NULL, *err = NULL;
  gint status = 0;
  *ok = g_spawn_sync(NULL, argv, NULL, 0, NULL, NULL, &out, &err, &status,
                     NULL) &&
        g_spawn_check_wait_status(status, NULL);
  if (!*ok) {
    g_free(out);
    return err ? g_strstrip(err) : g_strdup("Échec de ruxen-display");
  }
  g_free(err);
  return out ? g_strstrip(out) : g_strdup("");
}
static GHashTable *display_driver_modes(void) {
  GHashTable *set = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);
  char *argv[] = {"/usr/bin/xrandr", "--query", NULL};
  gint status;
  char *out = capture_command(argv, &status, NULL);
  char **lines = out ? g_strsplit(out, "\n", -1) : NULL;
  for (int i = 0; lines && lines[i]; i++) {
    int w, h;
    if (g_ascii_isspace(lines[i][0]) && sscanf(lines[i], " %dx%d", &w, &h) == 2)
      g_hash_table_add(set, g_strdup_printf("%dx%d", w, h));
  }
  g_strfreev(lines);
  g_free(out);
  return set;
}
static void display_fill(void) {
  gboolean ok;
  char *cur = display_run("current", NULL, &ok);
  const char *filter =
      gtk_combo_box_get_active_id(GTK_COMBO_BOX(display_ratio_combo));
  GHashTable *driver = display_driver_modes();
  GPtrArray *modes = g_ptr_array_new_with_free_func(g_free);
  GHashTableIter it;
  gpointer key;
  g_hash_table_iter_init(&it, driver);
  while (g_hash_table_iter_next(&it, &key, NULL))
    g_ptr_array_add(modes, g_strdup(key));
  for (guint i = 0; i < G_N_ELEMENTS(display_standard); i++) {
    char *m = g_strdup_printf("%dx%d", display_standard[i].w,
                              display_standard[i].h);
    if (!g_hash_table_contains(driver, m))
      g_ptr_array_add(modes, m);
    else
      g_free(m);
  }
  /* Tri du plus grand au plus petit. */
  for (guint i = 0; i < modes->len; i++)
    for (guint j = i + 1; j < modes->len; j++) {
      int aw, ah, bw, bh;
      sscanf(g_ptr_array_index(modes, i), "%dx%d", &aw, &ah);
      sscanf(g_ptr_array_index(modes, j), "%dx%d", &bw, &bh);
      if ((long)bw * bh > (long)aw * ah) {
        gpointer t = modes->pdata[i];
        modes->pdata[i] = modes->pdata[j];
        modes->pdata[j] = t;
      }
    }
  gtk_combo_box_text_remove_all(GTK_COMBO_BOX_TEXT(display_list));
  int active = -1, n = 0;
  for (guint i = 0; i < modes->len; i++) {
    const char *m = g_ptr_array_index(modes, i);
    int w, h;
    sscanf(m, "%dx%d", &w, &h);
    const char *r = display_ratio_name(w, h);
    if (filter && strcmp(filter, "all") && strcmp(filter, r) && strcmp(m, cur))
      continue;
    const char *tag = w >= 3840 ? " · 4K" : (w == 1920 && h == 1080) ? " · Full HD"
                      : w >= 2560 ? " · QHD" : "";
    char *text = g_strdup_printf("%d × %d   (%s%s)%s", w, h, r, tag,
                                 g_hash_table_contains(driver, m) ? "" : " ✱");
    gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(display_list), m, text);
    g_free(text);
    if (!strcmp(m, cur))
      active = n;
    n++;
  }
  gtk_combo_box_set_active(GTK_COMBO_BOX(display_list), active >= 0 ? active : 0);
  char *msg = ok ? g_strdup_printf("Définition actuelle : %s · ✱ = mode calculé "
                                   "(CVT 60 Hz), à confirmer à l’écran.",
                                   cur)
                 : g_strdup("Le pilote graphique ne permet pas de lire la "
                            "définition.");
  gtk_label_set_text(GTK_LABEL(display_status), msg);
  g_free(msg);
  g_free(cur);
  g_ptr_array_unref(modes);
  g_hash_table_unref(driver);
}
static void display_ratio_changed(GtkComboBox *c, gpointer unused) {
  (void)c;
  (void)unused;
  display_fill();
}
static void display_keep(void) {
  if (display_revert_id)
    g_source_remove(display_revert_id);
  display_revert_id = 0;
  g_clear_pointer(&display_confirm, gtk_widget_destroy);
  const char *m = gtk_combo_box_get_active_id(GTK_COMBO_BOX(display_list));
  if (m)
    pref_set("display-mode", m);
  g_clear_pointer(&display_previous, g_free);
  if(display_ref_refresh)display_ref_refresh();
}
static void display_revert(void) {
  if (display_revert_id)
    g_source_remove(display_revert_id);
  display_revert_id = 0;
  g_clear_pointer(&display_confirm, gtk_widget_destroy);
  if (display_previous) {
    gboolean ok;
    g_free(display_run("apply", display_previous, &ok));
    g_clear_pointer(&display_previous, g_free);
  }
  if (display_ref_refresh) display_ref_refresh();
  else if (display_status) display_fill();
}
static gboolean display_tick(gpointer unused) {
  (void)unused;
  if (--display_revert_left <= 0) {
    display_revert_id = 0;
    display_revert();
    return G_SOURCE_REMOVE;
  }
  if (display_confirm) {
    char *t = g_strdup_printf("Retour à l’ancienne définition dans %d s.",
                              display_revert_left);
    gtk_message_dialog_format_secondary_text(GTK_MESSAGE_DIALOG(display_confirm),
                                             "%s", t);
    g_free(t);
  }
  return G_SOURCE_CONTINUE;
}
static void display_confirm_response(GtkDialog *d, int r, gpointer unused) {
  (void)d;
  (void)unused;
  if (r == GTK_RESPONSE_ACCEPT)
    display_keep();
  else
    display_revert();
}
static void display_apply_mode(GtkButton *b, gpointer unused) {
  (void)b;
  (void)unused;
  const char *m = gtk_combo_box_get_active_id(GTK_COMBO_BOX(display_list));
  if (!m)
    return;
  gboolean ok;
  char *prev = display_run("current", NULL, &ok);
  if (!strcmp(prev, m)) {
    g_free(prev);
    pref_set("display-mode", m);
    return;
  }
  char *err = display_run("apply", m, &ok);
  if (!ok) {
    gtk_label_set_text(GTK_LABEL(display_status), err);
    g_free(err);
    g_free(prev);
    return;
  }
  g_free(err);
  g_free(display_previous);
  display_previous = prev;
  display_revert_left = 15;
  display_confirm = gtk_message_dialog_new(
      GTK_WINDOW(window), GTK_DIALOG_MODAL | GTK_DIALOG_DESTROY_WITH_PARENT,
      GTK_MESSAGE_QUESTION, GTK_BUTTONS_NONE, "Garder cette définition ?");
  gtk_message_dialog_format_secondary_text(
      GTK_MESSAGE_DIALOG(display_confirm),
      "Retour à l’ancienne définition dans 15 s.");
  gtk_dialog_add_buttons(GTK_DIALOG(display_confirm), "Revenir",
                         GTK_RESPONSE_REJECT, "Garder", GTK_RESPONSE_ACCEPT,
                         NULL);
  gtk_dialog_set_default_response(GTK_DIALOG(display_confirm),
                                  GTK_RESPONSE_ACCEPT);
  g_signal_connect(display_confirm, "response",
                   G_CALLBACK(display_confirm_response), NULL);
  gtk_window_set_position(GTK_WINDOW(display_confirm),
                          GTK_WIN_POS_CENTER_ALWAYS);
  gtk_widget_show_all(display_confirm);
  display_revert_id = g_timeout_add_seconds(1, display_tick, NULL);
}
static void display_page_destroyed(GtkWidget *w, gpointer unused) {
  (void)w;
  (void)unused;
  display_status = NULL;
}
static void display_page(GtkWidget *parent) {
  GtkWidget *g = settings_group(parent, "Écran");
  display_status = label("Lecture de l’écran…", "muted");
  gtk_label_set_line_wrap(GTK_LABEL(display_status), TRUE);
  g_signal_connect(display_status, "destroy", G_CALLBACK(display_page_destroyed),
                   NULL);
  const char *ratios[] = {"all", "16:9", "16:10", "4:3", "21:9", "5:4"},
             *ratio_names[] = {"Tous les formats", "16:9 · large",
                               "16:10", "4:3 · classique", "21:9 · ultra-large",
                               "5:4"};
  display_ratio_combo = gtk_combo_box_text_new();
  for (int i = 0; i < 6; i++)
    gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(display_ratio_combo), ratios[i],
                              ratio_names[i]);
  gtk_combo_box_set_active(GTK_COMBO_BOX(display_ratio_combo), 0);
  setting_row(g, "Format d’écran", "Filtre la liste des définitions.",
              display_ratio_combo);
  display_list = gtk_combo_box_text_new();
  setting_row(g, "Définition", NULL, display_list);
  GtkWidget *apply = button("Appliquer", NULL);
  gtk_style_context_add_class(gtk_widget_get_style_context(apply),
                              "suggested-action");
  g_signal_connect(apply, "clicked", G_CALLBACK(display_apply_mode), NULL);
  setting_row(g, "Appliquer la définition",
              "Une confirmation est demandée ; sans réponse, retour en 15 s.",
              apply);
  GtkWidget *status_row = box(0, 0);
  gtk_style_context_add_class(gtk_widget_get_style_context(status_row),
                              "group-row");
  gtk_box_pack_start(GTK_BOX(status_row), display_status, TRUE, TRUE, 0);
  gtk_box_pack_start(GTK_BOX(g), status_row, FALSE, FALSE, 0);
  g_signal_connect(display_ratio_combo, "changed",
                   G_CALLBACK(display_ratio_changed), NULL);

  g = settings_group(parent, "Mise à l’échelle");
  const char *scales[] = {"1", "1.25", "1.5", "1.75", "2"},
             *scale_names[] = {"100 %", "125 %", "150 %", "175 %",
                               "200 % · écrans 4K"};
  setting_row(g, "Taille de l’interface",
              "Textes, icônes et curseur. Appliquée à la prochaine connexion.",
              choice("ui-scale", "1", scales, scale_names, 5));
  setting_row(g, "Taille du curseur", NULL,
              choice("cursor-size", "24", (const char *[]){"24", "32", "48", "64"},
                     (const char *[]){"Normale", "Grande", "Très grande",
                                      "Maximale"},
                     4));
  display_fill();
}
