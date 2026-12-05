/* Ruxen Temps : frise, exploration et copies de restauration. */
#include "ruxen-backup-ui.h"
#include <stdlib.h>
typedef struct {
  GtkWidget *window, *status, *last, *dates, *files, *folder, *detail, *actions,
      *timeline, *quota, *primary, *versions_box;
  char *relative;
  GPtrArray *versions;
  gboolean busy, initial, enabled;
  GSubprocess *process;
} Temps;
static Temps t;
static void run(const char *verb, const char *a, const char *b, const char *c);
static char *version(void) {
  int i = gtk_combo_box_get_active(GTK_COMBO_BOX(t.dates));
  return i >= 0 && (guint)i < t.versions->len
             ? g_strdup(g_ptr_array_index(t.versions, i))
             : NULL;
}
static void browse(void) {
  char *v = version();
  if (v)
    run("list-files", v, t.relative, NULL);
  g_free(v);
}
static void changed(GtkWidget *w, gpointer data) {
  (void)w;
  (void)data;
  int i = gtk_combo_box_get_active(GTK_COMBO_BOX(t.dates));
  if (i >= 0)
    gtk_range_set_value(GTK_RANGE(t.timeline), i);
  if (!t.busy)
    browse();
}
static void timeline_changed(GtkRange *range, gpointer data) {
  (void)data;
  if (t.busy)
    return;
  int i = (int)gtk_range_get_value(range);
  if (i >= 0 && (guint)i < t.versions->len)
    gtk_combo_box_set_active(GTK_COMBO_BOX(t.dates), i);
}
static void done(GObject *source, GAsyncResult *result, gpointer data) {
  char *out = NULL, *err = NULL;
  GError *error = NULL;
  char *verb = data;
  gboolean ok = g_subprocess_communicate_utf8_finish(
      G_SUBPROCESS(source), result, &out, &err, &error);
  if (ok)
    ok = g_subprocess_get_successful(G_SUBPROCESS(source));
  t.busy = FALSE;
  g_clear_object(&t.process);
  gtk_widget_set_sensitive(t.actions, TRUE);
  gtk_widget_set_sensitive(t.primary, TRUE);
  if (!ok && t.initial) {
    t.initial = FALSE;
    gtk_label_set_text(GTK_LABEL(t.status), "Les versions locales ne sont pas encore préparées. Ouvrez les réglages pour choisir une destination ou préparer leur dossier.");
    gtk_text_buffer_set_text(gtk_text_view_get_buffer(GTK_TEXT_VIEW(t.detail)), error ? error->message : err ? err : "", -1);
    gtk_widget_set_sensitive(t.versions_box, FALSE);
  } else if (!ok) {
    gtk_label_set_text(
        GTK_LABEL(t.status),
        "L’opération n’a pas abouti. Ouvrez Détails pour en savoir plus.");
    gtk_text_buffer_set_text(gtk_text_view_get_buffer(GTK_TEXT_VIEW(t.detail)),
                             error ? error->message
                             : err ? err
                                   : "Réessayez.",
                             -1);
  } else if (!strcmp(verb, "list")) {
    t.initial = FALSE;
    t.busy = TRUE;
    gtk_scale_clear_marks(GTK_SCALE(t.timeline));
    gtk_combo_box_text_remove_all(GTK_COMBO_BOX_TEXT(t.dates));
    g_ptr_array_set_size(t.versions, 0);
    char **lines = g_strsplit(out ? out : "", "\n", -1);
    guint nombre = g_strv_length(lines);
    if (nombre && !*lines[nombre - 1]) nombre--;
    for (guint i = 0; lines[i]; i++)
      if (*lines[i]) {
        GDateTime *date = g_date_time_new_from_unix_local(
            g_ascii_strtoll(lines[i], NULL, 10));
        char *s = date ? g_date_time_format(date, "%d %B %Y à %H:%M")
                       : g_strdup(lines[i]);
        g_ptr_array_add(t.versions, g_strdup(lines[i]));
        gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(t.dates), s);
        if (i == 0 || i + 1 == nombre || (nombre > 3 && i == nombre / 2)) {
          char *repere = date ? g_date_time_format(date, "%d/%m\n%H:%M") : g_strdup("Version");
          gtk_scale_add_mark(GTK_SCALE(t.timeline), t.versions->len - 1, GTK_POS_BOTTOM, repere);
          g_free(repere);
        }
        g_free(s);
        if (date)
          g_date_time_unref(date);
      }
    g_strfreev(lines);
    gtk_range_set_range(GTK_RANGE(t.timeline), 0,
                        MAX((int)t.versions->len - 1, 1));
    gtk_combo_box_set_active(GTK_COMBO_BOX(t.dates), (int)t.versions->len - 1);
    t.busy = FALSE;
    gtk_widget_set_visible(t.versions_box, t.versions->len > 0);
    gtk_widget_set_sensitive(t.versions_box, t.versions->len > 0);
    if (t.versions->len)
      browse();
    if (!t.versions->len)
      gtk_label_set_text(GTK_LABEL(t.status),
                         "Aucune sauvegarde pour le moment.");
  } else if (!strcmp(verb, "status")) {
    char **lines = g_strsplit(out ? out : "", "\n", -1);
    gint64 last = 0;
    for (guint i = 0; lines[i]; i++)
      if (g_str_has_prefix(lines[i], "last="))
        last = g_ascii_strtoll(lines[i] + 5, NULL, 10);
      else if (g_str_has_prefix(lines[i], "enabled="))
        t.enabled = !strcmp(lines[i] + 8, "1");
      else if (g_str_has_prefix(lines[i], "quota=") && lines[i][6])
        gtk_spin_button_set_value(GTK_SPIN_BUTTON(t.quota), CLAMP(g_ascii_strtoll(lines[i] + 6, NULL, 10), 1, 80));
    gtk_button_set_label(GTK_BUTTON(t.primary), t.enabled ? "Sauvegarder maintenant" : "Activer");
    char *s =
        last ? g_strdup_printf(
                   "Dernière sauvegarde : il y a %" G_GINT64_FORMAT " min",
                   MAX((g_get_real_time() / G_USEC_PER_SEC - last) / 60, 0))
             : g_strdup(t.enabled ? "Première sauvegarde à venir" : "Pas encore activé");
    gtk_label_set_text(GTK_LABEL(t.last), s);
    g_free(s);
    g_strfreev(lines);
    gtk_text_buffer_set_text(gtk_text_view_get_buffer(GTK_TEXT_VIEW(t.detail)),
                             out ? out : "", -1);
    if (t.initial) {
      run("list", NULL, NULL, NULL);
    }
  } else if (!strcmp(verb, "list-files")) {
    gtk_list_store_clear(
        GTK_LIST_STORE(gtk_tree_view_get_model(GTK_TREE_VIEW(t.files))));
    char **lines = g_strsplit(out ? out : "", "\n", -1);
    char *v = version();
    char *needle = g_strdup_printf("/%s/fichiers/", v ? v : "");
    for (guint i = 0; lines[i]; i++)
      if (*lines[i]) {
        char *start = strstr(lines[i], needle);
        if (!start)
          continue;
        start += strlen(needle);
        GtkTreeIter it;
        GtkListStore *store =
            GTK_LIST_STORE(gtk_tree_view_get_model(GTK_TREE_VIEW(t.files)));
        gtk_list_store_append(store, &it);
        gtk_list_store_set(store, &it, 0, start, 1, "text-x-generic-symbolic", -1);
      }
    g_free(needle);
    g_free(v);
    g_strfreev(lines);
    gtk_label_set_text(GTK_LABEL(t.status),
                       "Choisissez un fichier ou restaurez le dossier entier.");
  } else {
    gtk_text_buffer_set_text(gtk_text_view_get_buffer(GTK_TEXT_VIEW(t.detail)),
                             out ? out : "", -1);
    gtk_label_set_text(GTK_LABEL(t.status),
                       "Opération terminée. Consultez les détails ci-dessous.");
    if (!strcmp(verb, "enable") || !strcmp(verb, "disable")) {
      t.enabled = !strcmp(verb, "enable");
      gtk_button_set_label(GTK_BUTTON(t.primary), t.enabled ? "Sauvegarder maintenant" : "Activer");
      gtk_label_set_text(GTK_LABEL(t.last), t.enabled ? "Sauvegardes activées" : "Sauvegardes en pause");
    }
    if (!strcmp(verb, "snapshot")) {
      gtk_label_set_text(GTK_LABEL(t.last), "Dernière sauvegarde à l’instant.");
      run("list", NULL, NULL, NULL);
    }
  }
  g_clear_error(&error);
  g_free(out);
  g_free(err);
  g_free(verb);
}
static void run(const char *verb, const char *a, const char *b, const char *c) {
  if (t.busy)
    return;
  const char *normal[] = {"/etc/ruxen-backup", verb, a, b, c, NULL};
  const char *prepare[] = {"/usr/bin/ruxen-admin", "repair", "prepare-backup",
                           NULL};
  const char *const *args = !strcmp(verb, "prepare") ? prepare : normal;
  GError *error = NULL;
  t.process = g_subprocess_newv(
      args, G_SUBPROCESS_FLAGS_STDOUT_PIPE | G_SUBPROCESS_FLAGS_STDERR_PIPE,
      &error);
  if (!t.process) {
    gtk_label_set_text(GTK_LABEL(t.status), t.initial ? "Les sauvegardes ne sont pas encore disponibles. Consultez les réglages." : error->message);
    t.initial = FALSE;
    g_error_free(error);
    return;
  }
  t.busy = TRUE;
  gtk_widget_set_sensitive(t.actions, FALSE);
  gtk_widget_set_sensitive(t.primary, FALSE);
  gtk_label_set_text(GTK_LABEL(t.status), "Opération en cours…");
  g_subprocess_communicate_utf8_async(t.process, NULL, NULL, done,
                                      g_strdup(verb));
}
static void action(GtkWidget *w, gpointer data) {
  (void)w;
  const char *verb = data;
  if (!strcmp(verb, "primary")) verb = t.enabled ? "snapshot" : "enable";
  if (!strcmp(verb, "restore") || !strcmp(verb, "compare") ||
      !strcmp(verb, "restore-all")) {
    char *v = version(), *rel = NULL;
    GtkTreeIter it;
    GtkTreeModel *model = NULL;
    if (!strcmp(verb, "restore-all"))
      rel = g_strdup(t.relative);
    else if (gtk_tree_selection_get_selected(
                 gtk_tree_view_get_selection(GTK_TREE_VIEW(t.files)), &model,
                 &it))
      gtk_tree_model_get(model, &it, 0, &rel, -1);
    if (v && rel &&
        (!strcmp(verb, "compare") ||
         temps_confirm(GTK_WINDOW(t.window),
                       "Créer une copie de cette version dans votre dossier "
                       "personnel ? Les fichiers actuels seront conservés.")))
      run(!strcmp(verb, "compare") ? "compare" : "restore", v, rel, NULL);
    g_free(v);
    g_free(rel);
  } else
    run(verb, NULL, NULL, NULL);
}
static void choose_folder(GtkWidget *w, gpointer data) {
  (void)w;
  (void)data;
  GtkWidget *d = gtk_file_chooser_dialog_new(
      "Dossier à parcourir", GTK_WINDOW(t.window),
      GTK_FILE_CHOOSER_ACTION_SELECT_FOLDER, "Annuler", GTK_RESPONSE_CANCEL,
      "Choisir", GTK_RESPONSE_OK, NULL);
  if (gtk_dialog_run(GTK_DIALOG(d)) == GTK_RESPONSE_OK) {
    char *p = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(d));
    const char *home = g_get_home_dir();
    if (g_str_has_prefix(p, home) &&
        (p[strlen(home)] == '/' || !p[strlen(home)])) {
      g_free(t.relative);
      t.relative = g_strdup(p[strlen(home)] ? p + strlen(home) + 1 : ".");
      gtk_label_set_text(GTK_LABEL(t.folder), p);
      browse();
    } else
      gtk_label_set_text(GTK_LABEL(t.status),
                         "Choisissez un dossier de votre espace personnel.");
    g_free(p);
  }
  gtk_widget_destroy(d);
}
static void destination(GtkWidget *w, gpointer data) {
  (void)w;
  const char *mode = data;
  char quota[8];
  g_snprintf(quota, sizeof quota, "%d",
             gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(t.quota)));
  if (!strcmp(mode, "local")) {
    run("configure", "local", "-", quota);
    return;
  }
  GtkWidget *d = gtk_file_chooser_dialog_new(
      "Disque de sauvegarde ouvert dans Disques", GTK_WINDOW(t.window),
      GTK_FILE_CHOOSER_ACTION_SELECT_FOLDER, "Annuler", GTK_RESPONSE_CANCEL,
      "Choisir", GTK_RESPONSE_OK, NULL);
  if (gtk_dialog_run(GTK_DIALOG(d)) == GTK_RESPONSE_OK) {
    char *p = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(d));
    run("configure", mode, p, quota);
    g_free(p);
  }
  gtk_widget_destroy(d);
}
static void disks(GtkWidget *w, gpointer data) {
  (void)w;
  (void)data;
  const char *a[] = {"/usr/bin/ruxen-disks", NULL};
  GSubprocess *p = g_subprocess_newv(a, G_SUBPROCESS_FLAGS_NONE, NULL);
  if (p)
    g_object_unref(p);
}
static gboolean close_window(GtkWidget *w, GdkEvent *e, gpointer data) {
  (void)w;
  (void)e;
  (void)data;
  if (t.busy) {
    gtk_label_set_text(
        GTK_LABEL(t.status),
        "Attendez la fin de l’opération pour fermer cette fenêtre.");
    return TRUE;
  }
  gtk_main_quit();
  return FALSE;
}
/* La préférence du bureau est lue hors du fil de l’interface. */
static void apparence_lire(GTask *t, gpointer o, gpointer d, GCancellable *a) {
    (void)o; (void)d; (void)a;
    GKeyFile *f = g_key_file_new();
    char *p = g_build_filename(g_get_user_config_dir(), "ruxen", "desktop.ini", NULL);
    g_key_file_load_from_file(f, p, G_KEY_FILE_NONE, NULL);
    char *mode = g_key_file_get_string(f, "Desktop", "theme-mode", NULL);
    gboolean sombre = mode && (!strcmp(mode, "dark") || !strcmp(mode, "sombre") || !strcmp(mode, "1"));
    g_task_return_boolean(t, sombre);
    g_free(mode); g_free(p); g_key_file_unref(f);
}
static void apparence_fin(GObject *o, GAsyncResult *r, gpointer d) {
    (void)o; (void)d;
    gboolean sombre = g_task_propagate_boolean(G_TASK(r), NULL);
    g_object_set(gtk_settings_get_default(), "gtk-application-prefer-dark-theme", sombre, NULL);
    GtkCssProvider *css = gtk_css_provider_new();
    gtk_css_provider_load_from_data(css, sombre
        ? "window {background:#14161f;color:#fbfaf7;} .carte {background:#242630;border-radius:12px;padding:20px;}"
        : "window {background:#fbfaf7;color:#14161f;} .carte {background:#f1ede5;border-radius:12px;padding:20px;}", -1, NULL);
    gtk_style_context_add_provider_for_screen(gdk_screen_get_default(), GTK_STYLE_PROVIDER(css), GTK_STYLE_PROVIDER_PRIORITY_APPLICATION + 1);
    g_object_unref(css);
}
int main(int argc, char **argv) {
  gtk_init(&argc, &argv);
  temps_style();
    GTask *apparence = g_task_new(NULL, NULL, apparence_fin, NULL);
    g_task_run_in_thread(apparence, apparence_lire);
    g_object_unref(apparence);
  t.relative = g_strdup(".");
  t.versions = g_ptr_array_new_with_free_func(g_free);
  if (argc == 3 && !strcmp(argv[1], "--versions")) {
    char *p = g_canonicalize_filename(argv[2], NULL);
    const char *h = g_get_home_dir();
    if (g_str_has_prefix(p, h) && (p[strlen(h)] == '/' || !p[strlen(h)])) {
      g_free(t.relative);
      t.relative = g_strdup(p[strlen(h)] ? p + strlen(h) + 1 : ".");
    }
    g_free(p);
  }
  t.window = gtk_window_new(GTK_WINDOW_TOPLEVEL);
  gtk_window_set_title(GTK_WINDOW(t.window), "Ruxen Temps");
  gtk_window_set_default_size(GTK_WINDOW(t.window), 960, 650);
  g_signal_connect(t.window, "delete-event", G_CALLBACK(close_window), NULL);
  GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 5);
  gtk_container_set_border_width(GTK_CONTAINER(box), 18);
  GtkWidget *contenu = gtk_scrolled_window_new(NULL, NULL);
  gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(contenu),
                                 GTK_POLICY_AUTOMATIC, GTK_POLICY_AUTOMATIC);
  gtk_container_add(GTK_CONTAINER(contenu), box);
  gtk_container_add(GTK_CONTAINER(t.window), contenu);
  gtk_widget_set_margin_bottom(box, 84);
  GtkWidget *carte = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 20);
  gtk_style_context_add_class(gtk_widget_get_style_context(carte), "carte");
  gtk_box_pack_start(GTK_BOX(box), carte, FALSE, FALSE, 8);
  gtk_box_pack_start(GTK_BOX(carte), gtk_image_new_from_icon_name("document-open-recent-symbolic", GTK_ICON_SIZE_DIALOG), FALSE, FALSE, 8);
  GtkWidget *resume = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
  gtk_box_pack_start(GTK_BOX(carte), resume, TRUE, TRUE, 8);
  t.last = temps_label(resume, "Lecture de l’état des sauvegardes…");
  gtk_style_context_add_class(gtk_widget_get_style_context(t.last), "titre");
  temps_label(resume, "Retrouvez vos fichiers à une autre date.");
  t.primary = temps_button(carte, "Activer", G_CALLBACK(action), "primary");
  gtk_style_context_add_class(gtk_widget_get_style_context(t.primary), "suggested-action");
  t.status = temps_label(
      box, "Ruxen Temps — retrouvez vos fichiers à une autre date.");
  t.actions = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
  gtk_box_pack_start(GTK_BOX(box), t.actions, FALSE, FALSE, 0);
  GtkWidget *row;
  GtkWidget *reglages = gtk_expander_new("Réglages de sauvegarde");
  gtk_box_pack_start(GTK_BOX(t.actions), reglages, FALSE, FALSE, 0);
  GtkWidget *configuration = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
  gtk_container_add(GTK_CONTAINER(reglages), configuration);
  temps_button(configuration, "Mettre les sauvegardes en pause", G_CALLBACK(action), "disable");
  row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
  gtk_box_pack_start(GTK_BOX(configuration), row, FALSE, FALSE, 0);
  temps_button(row, "Versions locales", G_CALLBACK(destination), "local");
  temps_button(row, "Choisir un disque", G_CALLBACK(destination), "external");
  temps_button(row, "Disque chiffré", G_CALLBACK(destination), "encrypted");
  temps_button(row, "Ouvrir Disques", G_CALLBACK(disks), NULL);
  temps_button(configuration, "Préparer le dossier des versions locales",
               G_CALLBACK(action), "prepare");
  row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
  gtk_box_pack_start(GTK_BOX(configuration), row, FALSE, FALSE, 0);
  temps_label(row, "Part maximale du disque pour les versions locales (%) :");
  t.quota = gtk_spin_button_new_with_range(1, 80, 1);
  gtk_spin_button_set_value(GTK_SPIN_BUTTON(t.quota), 10);
  gtk_box_pack_start(GTK_BOX(row), t.quota, FALSE, FALSE, 0);
  temps_label(configuration, "Pour chiffrer : créez et ouvrez un coffre dans "
                         "Disques, puis choisissez son dossier. Une copie "
                         "locale ne protège pas contre une panne du disque.");
  temps_button(t.actions, "Choisir le dossier à parcourir",
               G_CALLBACK(choose_folder), NULL);
  t.folder = temps_label(t.actions, !strcmp(t.relative, ".") ? "Dossier personnel" : t.relative);
  GtkWidget *titre_versions = temps_label(t.actions, "Vos versions");
  gtk_style_context_add_class(gtk_widget_get_style_context(titre_versions), "titre");
  temps_button(t.actions, "Actualiser les versions", G_CALLBACK(action), "list");
  t.versions_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
  gtk_box_pack_start(GTK_BOX(t.actions), t.versions_box, FALSE, FALSE, 0);
  t.timeline = gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, 0, 1, 1);
  gtk_scale_set_draw_value(GTK_SCALE(t.timeline), FALSE);
  gtk_box_pack_start(GTK_BOX(t.versions_box), t.timeline, FALSE, FALSE, 0);
  g_signal_connect(t.timeline, "value-changed", G_CALLBACK(timeline_changed),
                   NULL);
  t.dates = gtk_combo_box_text_new();
  gtk_box_pack_start(GTK_BOX(t.versions_box), t.dates, FALSE, FALSE, 0);
  g_signal_connect(t.dates, "changed", G_CALLBACK(changed), NULL);
  row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
  gtk_box_pack_start(GTK_BOX(t.versions_box), row, FALSE, FALSE, 0);
  temps_button(row, "Restaurer le fichier", G_CALLBACK(action), "restore");
  temps_button(row, "Restaurer tout le dossier", G_CALLBACK(action),
               "restore-all");
  temps_button(row, "Comparer au fichier actuel", G_CALLBACK(action),
               "compare");
  GtkListStore *store = gtk_list_store_new(2, G_TYPE_STRING, G_TYPE_STRING);
  t.files = gtk_tree_view_new_with_model(GTK_TREE_MODEL(store));
  g_object_unref(store);
  gtk_tree_view_append_column(GTK_TREE_VIEW(t.files),
      gtk_tree_view_column_new_with_attributes("", gtk_cell_renderer_pixbuf_new(), "icon-name", 1, NULL));
  gtk_tree_view_append_column(
      GTK_TREE_VIEW(t.files),
      gtk_tree_view_column_new_with_attributes("Fichiers à cette date",
                                               gtk_cell_renderer_text_new(),
                                               "text", 0, NULL));
  GtkWidget *scroll = gtk_scrolled_window_new(NULL, NULL);
  gtk_scrolled_window_set_min_content_height(GTK_SCROLLED_WINDOW(scroll), 180);
  gtk_container_add(GTK_CONTAINER(scroll), t.files);
  gtk_box_pack_start(GTK_BOX(box), scroll, TRUE, TRUE, 0);
  t.detail = gtk_text_view_new();
  gtk_text_view_set_editable(GTK_TEXT_VIEW(t.detail), FALSE);
  scroll = gtk_scrolled_window_new(NULL, NULL);
  gtk_widget_set_size_request(scroll, -1, 120);
  gtk_container_add(GTK_CONTAINER(scroll), t.detail);
  GtkWidget *details = gtk_expander_new("Détails");
  gtk_container_add(GTK_CONTAINER(details), scroll);
  gtk_box_pack_start(GTK_BOX(box), details, FALSE, TRUE, 0);
  gtk_widget_show_all(t.window);
  gtk_widget_hide(t.versions_box);
  gtk_widget_set_sensitive(t.versions_box, FALSE);
  t.initial = TRUE;
  run("status", NULL, NULL, NULL);
  gtk_main();
  g_ptr_array_unref(t.versions);
  g_free(t.relative);
  return 0;
}
