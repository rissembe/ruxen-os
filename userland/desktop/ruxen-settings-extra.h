static void volume_change(GtkRange *range, gpointer unused);
static void overview(GtkWidget *parent) {
  struct utsname u;
  uname(&u);
  struct statvfs disk = {0};
  statvfs(g_get_home_dir(), &disk);
  char *memory = read_file("/proc/meminfo");
  unsigned long kb = 0;
  sscanf(memory, "MemTotal: %lu", &kb);
  g_free(memory);
  GtkWidget *brand = box(1, 10), *identity = box(1, 4),
            *image = gtk_image_new_from_icon_name("ruxen-logo",
                                                  GTK_ICON_SIZE_DIALOG);
  gtk_image_set_pixel_size(GTK_IMAGE(image), 72);
  gtk_widget_set_halign(image, GTK_ALIGN_CENTER);
  gtk_widget_set_halign(identity, GTK_ALIGN_CENTER);
  gtk_box_pack_start(GTK_BOX(brand), image, FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(identity), label("Ruxen OS", "title"), FALSE,
                     FALSE, 0);
  /* Version lue dans /etc/os-release (mise à jour par Ruxen Update). */
  char *release = read_file("/etc/os-release"), *version = NULL;
  char **lines = g_strsplit(release ? release : "", "\n", -1);
  for (char **it = lines; *it; it++)
    if (g_str_has_prefix(*it, "VERSION=")) {
      g_free(version);
      version = g_strdup(*it + 8);
      g_strdelimit(version, "\"", ' ');
      g_strstrip(version);
    }
  g_strfreev(lines);
  char *version_text = g_strdup_printf("Version %s", version ? version : "0.3");
  gtk_box_pack_start(GTK_BOX(identity), label(version_text, "muted"), FALSE,
                     FALSE, 0);
  g_free(version_text); g_free(version); g_free(release);
  gtk_box_pack_start(GTK_BOX(brand), identity, FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(parent), brand, FALSE, FALSE, 18);
  GtkWidget *update = button("Vérifier les mises à jour",
                             "/usr/bin/ruxen-desktop --settings 'Mises à jour'");
  gtk_widget_set_halign(update, GTK_ALIGN_CENTER);
  gtk_box_pack_start(GTK_BOX(parent), update, FALSE, FALSE, 8);
  GtkWidget *grid = gtk_grid_new();
  gtk_grid_set_column_spacing(GTK_GRID(grid), 14);
  gtk_grid_set_row_spacing(GTK_GRID(grid), 14);
  const char *titles[] = {"Appareil", "Stockage", "Affichage", "Énergie"};
  char *device = g_strdup_printf("%s\nLinux %s\n%.1f Gio de RAM", u.machine,
                                 u.release, kb / 1048576.);
  double total = (double)disk.f_blocks * disk.f_frsize,
         free = (double)disk.f_bavail * disk.f_frsize;
  char *storage = g_strdup_printf("%.1f Gio disponibles\nsur %.1f Gio",
                                  free / 1073741824., total / 1073741824.);
  char *display =
      g_strdup_printf("%d × %d\nRésolution de la session",
                      gdk_screen_get_width(gdk_screen_get_default()),
                      gdk_screen_get_height(gdk_screen_get_default()));
  char *energy =
      g_strdup("Alimentation secteur\nMachine virtuelle ou appareil fixe");
  GDir *d = g_dir_open("/sys/class/power_supply", 0, NULL);
  if (d) {
    const char *name;
    while ((name = g_dir_read_name(d))) {
      char *type =
               g_build_filename("/sys/class/power_supply", name, "type", NULL),
           *t = read_file(type);
      if (g_str_has_prefix(t, "Battery")) {
        char *capacity = g_build_filename("/sys/class/power_supply", name,
                                          "capacity", NULL),
             *v = read_file(capacity);
        g_strstrip(v);
        g_free(energy);
        energy = g_strdup_printf("Batterie : %s %%", v);
        g_free(capacity);
        g_free(v);
      }
      g_free(t);
      g_free(type);
    }
    g_dir_close(d);
  }
  char *values[] = {device, storage, display, energy};
  for (int i = 0; i < 4; i++) {
    GtkWidget *card = box(1, 12);
    gtk_style_context_add_class(gtk_widget_get_style_context(card), "card");
    gtk_widget_set_hexpand(card, TRUE);
    gtk_box_pack_start(GTK_BOX(card), label(titles[i], "result-title"), FALSE,
                       FALSE, 0);
    gtk_box_pack_start(GTK_BOX(card), label(values[i], "muted"), FALSE, FALSE,
                       0);
    if (i == 1) {
      GtkWidget *bar = gtk_progress_bar_new();
      gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(bar),
                                    total ? 1 - free / total : 0);
      gtk_box_pack_start(GTK_BOX(card), bar, FALSE, FALSE, 0);
    }
    gtk_grid_attach(GTK_GRID(grid), card, i % 2, i / 2, 1, 1);
    g_free(values[i]);
  }
  gtk_box_pack_start(GTK_BOX(parent), grid, FALSE, FALSE, 0);
}
static void volume_change(GtkRange *range, gpointer unused) {
  (void)unused;
  int percent = (int)gtk_range_get_value(range);
  char *command =
      g_strdup_printf("/usr/bin/amixer -q sset Master %d%%", percent);
  launch(command);
  g_free(command);
}
/* ---- Profil local (aucun compte en ligne) ---- */
static GtkWidget *profile_avatar_area;
static gboolean profile_avatar_draw(GtkWidget *w, cairo_t *cr, gpointer unused) {
  (void)unused;
  int sz = gtk_widget_get_allocated_width(w);
  struct passwd *pw = getpwuid(getuid());
  char *name = rx_profile_display_name(g_get_home_dir(), pw ? pw->pw_name : "R");
  GdkPixbuf *a = rx_profile_avatar(g_get_home_dir(), 256);
  rx_paint_avatar(cr, a, name, sz / 2.0, sz / 2.0, sz / 2.0 - 4);
  if (a)
    g_object_unref(a);
  g_free(name);
  return FALSE;
}
static void profile_avatar_choose(GtkButton *b, gpointer unused) {
  (void)b;
  (void)unused;
  GtkWidget *d = gtk_file_chooser_dialog_new(
      "Choisir une photo de profil", GTK_WINDOW(window),
      GTK_FILE_CHOOSER_ACTION_OPEN, "Annuler", GTK_RESPONSE_CANCEL,
      "Utiliser cette photo", GTK_RESPONSE_ACCEPT, NULL);
  GtkFileFilter *filter = gtk_file_filter_new();
  gtk_file_filter_set_name(filter, "Images");
  gtk_file_filter_add_pixbuf_formats(filter);
  gtk_file_chooser_add_filter(GTK_FILE_CHOOSER(d), filter);
  char *pictures = g_build_filename(g_get_home_dir(), "Images", NULL);
  gtk_file_chooser_set_current_folder(GTK_FILE_CHOOSER(d), pictures);
  g_free(pictures);
  if (gtk_dialog_run(GTK_DIALOG(d)) == GTK_RESPONSE_ACCEPT) {
    char *path = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(d));
    GError *e = NULL;
    GdkPixbuf *src = gdk_pixbuf_new_from_file_at_scale(path, 1024, 1024, TRUE, &e);
    if (src) {
      /* Recadrage carré centré, 256 px, enregistré dans les préférences. */
      int w = gdk_pixbuf_get_width(src), h = gdk_pixbuf_get_height(src),
          side = MIN(w, h);
      GdkPixbuf *sq = gdk_pixbuf_new_subpixbuf(src, (w - side) / 2,
                                               (h - side) / 2, side, side);
      GdkPixbuf *small = gdk_pixbuf_scale_simple(sq, 256, 256, GDK_INTERP_HYPER);
      char *dir = g_build_filename(g_get_user_config_dir(), "ruxen", NULL);
      g_mkdir_with_parents(dir, 0700);
      char *dest = g_build_filename(dir, "avatar.png", NULL);
      gdk_pixbuf_save(small, dest, "png", &e, NULL);
      g_free(dest);
      g_free(dir);
      g_object_unref(small);
      g_object_unref(sq);
      g_object_unref(src);
    }
    if (e) {
      GtkWidget *m = gtk_message_dialog_new(GTK_WINDOW(d), GTK_DIALOG_MODAL,
                                            GTK_MESSAGE_ERROR, GTK_BUTTONS_CLOSE,
                                            "%s", e->message);
      gtk_dialog_run(GTK_DIALOG(m));
      gtk_widget_destroy(m);
      g_error_free(e);
    }
    g_free(path);
  }
  gtk_widget_destroy(d);
  if (profile_avatar_area)
    gtk_widget_queue_draw(profile_avatar_area);
}
static void profile_avatar_remove(GtkButton *b, gpointer unused) {
  (void)b;
  (void)unused;
  char *p = g_build_filename(g_get_user_config_dir(), "ruxen", "avatar.png", NULL);
  g_unlink(p);
  g_free(p);
  if (profile_avatar_area)
    gtk_widget_queue_draw(profile_avatar_area);
}
static void profile_entry_changed(GtkEditable *e, gpointer key) {
  pref_set(key, gtk_entry_get_text(GTK_ENTRY(e)));
  if (profile_avatar_area)
    gtk_widget_queue_draw(profile_avatar_area);
}
static GtkWidget *profile_entry(const char *key, const char *placeholder) {
  GtkWidget *e = gtk_entry_new();
  char *v = pref_string(key, "");
  gtk_entry_set_text(GTK_ENTRY(e), v);
  g_free(v);
  gtk_entry_set_placeholder_text(GTK_ENTRY(e), placeholder);
  gtk_entry_set_width_chars(GTK_ENTRY(e), 22);
  g_signal_connect(e, "changed", G_CALLBACK(profile_entry_changed), (gpointer)key);
  return e;
}
static void profile_avatar_destroyed(GtkWidget *w, gpointer unused) {
  (void)w;
  (void)unused;
  profile_avatar_area = NULL;
}
static void profile_page(GtkWidget *parent) {
  struct passwd *pw = getpwuid(getuid());
  GtkWidget *head = box(0, 22);
  profile_avatar_area = gtk_drawing_area_new();
  gtk_widget_set_size_request(profile_avatar_area, 104, 104);
  g_signal_connect(profile_avatar_area, "draw", G_CALLBACK(profile_avatar_draw), NULL);
  g_signal_connect(profile_avatar_area, "destroy",
                   G_CALLBACK(profile_avatar_destroyed), NULL);
  gtk_box_pack_start(GTK_BOX(head), profile_avatar_area, FALSE, FALSE, 0);
  GtkWidget *side = box(1, 8), *actions = box(0, 8);
  gtk_widget_set_valign(side, GTK_ALIGN_CENTER);
  gtk_box_pack_start(GTK_BOX(side),
                     label("Votre photo apparaît à la connexion et au verrouillage.",
                           "muted"),
                     FALSE, FALSE, 0);
  GtkWidget *choose = button("Choisir une photo…", NULL),
            *remove = button("Retirer", NULL);
  gtk_style_context_add_class(gtk_widget_get_style_context(choose),
                              "suggested-action");
  g_signal_connect(choose, "clicked", G_CALLBACK(profile_avatar_choose), NULL);
  g_signal_connect(remove, "clicked", G_CALLBACK(profile_avatar_remove), NULL);
  gtk_box_pack_start(GTK_BOX(actions), choose, FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(actions), remove, FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(side), actions, FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(head), side, TRUE, TRUE, 0);
  gtk_box_pack_start(GTK_BOX(parent), head, FALSE, FALSE, 6);

  GtkWidget *g = settings_group(parent, "Profil");
  setting_row(g, "Prénom", NULL, profile_entry("profile-first", "Prénom"));
  setting_row(g, "Nom", NULL, profile_entry("profile-last", "Nom"));
  setting_row(g, "Adresse e-mail", "Facultative, conservée sur cet ordinateur.",
              profile_entry("profile-email", "vous@exemple.fr"));
  const char *greet[] = {"full", "login"},
             *greet_names[] = {"Prénom et nom", "Identifiant"};
  setting_row(g, "Nom affiché", "À la connexion et sur l’écran verrouillé.",
              choice("profile-display", "full", greet, greet_names, 2));

  g = settings_group(parent, "Compte local");
  GtkWidget *login_name = label(pw ? pw->pw_name : "?", "muted");
  setting_row(g, "Identifiant", "Utilisé par le terminal et les fichiers.",
              login_name);
  char host[256] = "";
  gethostname(host, sizeof host - 1);
  GtkWidget *host_row = box(0, 6),
            *lock = gtk_image_new_from_icon_name("changes-prevent-symbolic",
                                                 GTK_ICON_SIZE_MENU);
  gtk_box_pack_start(GTK_BOX(host_row), lock, FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(host_row), label(host, "muted"), FALSE, FALSE, 0);
  setting_row(g, "Nom de l’ordinateur",
              "Verrouillé après l’installation : le terminal, sudo et le "
              "réseau en dépendent.",
              host_row);
  GtkWidget *pass = button("Ouvrir le terminal", "/usr/bin/ruxen-desktop --terminal");
  setting_row(g, "Mot de passe", "Commande passwd dans le terminal.", pass);
  GtkWidget *lockb = button("Verrouiller", "/usr/bin/ruxen-lock");
  setting_row(g, "Session", NULL, lockb);
  add_settings_card(parent, "Ruxen OS est libre",
                    "Aucun compte en ligne n’est demandé ni créé. Votre profil "
                    "reste sur cet ordinateur, dans ~/.config/ruxen.");
}
static void extra_page(const char *page, GtkWidget *parent) {
  if (!strcmp(page, "Comptes")) {
    profile_page(parent);
  } else if (!strcmp(page, "Énergie")) {
    GtkWidget *power = rx_power_content();
    gtk_style_context_add_class(gtk_widget_get_style_context(power), "card");
    gtk_box_pack_start(GTK_BOX(parent), power, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(parent),
                       button("Verrouiller maintenant", "/usr/bin/ruxen-lock"),
                       FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(parent),
                       button("Redémarrer", "/usr/bin/ruxen-admin reboot"),
                       FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(parent),
                       button("Éteindre", "/usr/bin/ruxen-admin poweroff"),
                       FALSE, FALSE, 0);
  } else if (!strcmp(page, "Accessibilité")) {
    const char *scale[] = {"1.0", "1.15", "1.3"},
               *names[] = {"100 %", "115 %", "130 %"};
    setting_row(parent, "Taille du texte",
                "Appliquée aux prochaines fenêtres Ruxen.",
                choice("text-scale", "1.0", scale, names, 3));
    add_settings_card(
        parent, "Raccourcis clavier",
        "Super+E : fichiers\nSuper+Entrée : terminal\nSuper+Espace : menu des "
        "applications\nSuper+L : verrouiller\nAlt+Tab : changer "
        "d’application\nAlt+F4 : fermer la fenêtre");
  } else if (!strcmp(page, "Date et heure")) {
    time_t now = time(NULL);
    struct tm t;
    localtime_r(&now, &t);
    char v[150];
    strftime(v, sizeof v, "%A %d %B %Y · %H:%M:%S %Z", &t);
    add_settings_card(parent, "Heure du système", v);
    const char *ids[] = {"24", "12"}, *names[] = {"24 heures", "12 heures"};
    setting_row(parent, "Format de l’horloge", NULL,
                choice("clock", "24", ids, names, 2));
    add_settings_card(
        parent, "Synchronisation",
        "L’horloge provient actuellement de l’appareil ou de la machine "
        "virtuelle. La synchronisation Internet automatique reste à intégrer.");
  }
}
