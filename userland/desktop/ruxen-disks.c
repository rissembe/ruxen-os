/* Ruxen OS — « Utilitaire de disque » (application GTK3 autonome).
 * Style Utilitaire de disque de macOS : liste des disques et volumes à gauche,
 * carte de droite (capacité, type, système de fichiers, chiffré ou non) et boutons
 * d'action. Toutes les opérations passent par `/usr/bin/ruxen-admin disk …` en
 * asynchrone (g_spawn_async_with_pipes + g_child_watch_add) : aucune commande
 * bloquante dans le fil GTK. La progression (`progress=NN` sur stderr du moteur)
 * alimente la barre de progression. Textes grand public, français.
 * Compilation : gcc -O2 -Wall -Wextra ruxen-disks.c -o ruxen-disks $(pkg-config --cflags --libs gtk+-3.0 x11 xi)
 */
#include <gtk/gtk.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "ruxen-windowing.h"

#define ADMIN "/usr/bin/ruxen-admin"

typedef struct {
  char *dev, *taille, *modele, *type, *fs, *etiquette, *chiffre, *monte, *amovible, *parent;
} Disque;

typedef struct App {
  GtkWidget *win, *liste, *scroll_list;
  GtkWidget *icone, *titre, *sous_titre;
  GtkWidget *barre_cap, *lbl_cap;
  GtkWidget *lbl_type, *lbl_fs, *lbl_etiquette, *lbl_chiffre, *lbl_monte, *lbl_amovible;
  GtkWidget *details, *expander;
  GtkWidget *progression, *statut;
  GtkWidget *btn_check, *btn_effacer, *btn_chiffrer, *btn_monter, *btn_ejecter;
  GtkWidget *btn_renommer, *btn_verrou, *btn_fermer_coffre;
  GtkWidget *btn_coffre, *btn_ouvrir, *btn_image, *btn_rafraichir;
  GArray *disques;              /* éléments Disque */
  GHashTable *coffres;          /* nom de mapping -> fichier coffre */
  int courant;                  /* index dans disques, -1 si aucun */
  int busy;
} App;

/* ---- exécution asynchrone de ruxen-admin disk … ---------------------------- */

typedef void (*RunDone)(App *a, const char *out, const char *err, int status);

typedef struct {
  App *app;
  char **argv;
  GString *out, *err;
  RunDone done;
  GPid pid;
  GIOChannel *io_out, *io_err;
  guint watch_out, watch_err;
} Run;

static void set_boutons(App *a);

static gboolean run_io_stop(Run *r, GIOChannel *io) {
  /* La source se retire d'elle-même en renvoyant FALSE : oublier son id. */
  if (io == r->io_out) r->watch_out = 0;
  if (io == r->io_err) r->watch_err = 0;
  return FALSE;
}

static gboolean run_io(GIOChannel *io, GIOCondition cond, gpointer p) {
  Run *r = p;
  char *line = NULL;
  if ((cond & (G_IO_HUP | G_IO_ERR)) && !(cond & G_IO_IN))
    return run_io_stop(r, io);
  if (g_io_channel_read_line(io, &line, NULL, NULL, NULL) == G_IO_STATUS_NORMAL && line) {
    if (io == r->io_err && g_str_has_prefix(line, "progress=")) {
      int n = atoi(line + 9);
      if (n >= 0 && n <= 100)
        gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(r->app->progression), n / 100.0);
    } else if (io == r->io_err) {
      g_string_append(r->err, line);
    } else {
      g_string_append(r->out, line);
    }
    g_free(line);
    return TRUE;
  }
  g_free(line);
  return run_io_stop(r, io);
}

/* Lit ce qui reste dans un canal une fois le processus terminé. */
static void run_drain(Run *r, GIOChannel *io) {
  if (!io)
    return;
  while (run_io(io, G_IO_IN, r)) {}
}

static void run_child(GPid pid, gint status, gpointer p) {
  Run *r = p;
  /* Le processus est fini : retirer les surveillances (elles pointent vers r)
     puis lire la fin des sorties avant de rendre la main. */
  if (r->watch_out) g_source_remove(r->watch_out);
  if (r->watch_err) g_source_remove(r->watch_err);
  run_drain(r, r->io_out);
  run_drain(r, r->io_err);
  if (r->done)
    r->done(r->app, r->out->str, r->err->str, status);
  g_free(r->argv); /* les chaînes sont empruntées */
  g_string_free(r->out, TRUE);
  g_string_free(r->err, TRUE);
  g_io_channel_unref(r->io_out);
  if (r->io_err)
    g_io_channel_unref(r->io_err);
  g_spawn_close_pid(pid);
  r->app->busy = 0;
  set_boutons(r->app);
  g_free(r);
}

/* Lance `/usr/bin/ruxen-admin disk <sub> <args…>` ; stdin_text envoyé sur stdin. */
static void run_disk(App *a, const char *sub, const char *const *args,
                     const char *stdin_text, RunDone done) {
  int n = 0;
  while (args && args[n])
    n++;
  char **argv = g_new0(char *, n + 4);
  argv[0] = (char *)ADMIN;
  argv[1] = (char *)"disk";
  argv[2] = (char *)sub;
  for (int i = 0; i < n; i++)
    argv[3 + i] = (char *)args[i];
  GPid pid;
  int in_fd = -1, out_fd = -1, err_fd = -1;
  GError *err = NULL;
  GSpawnFlags flags = G_SPAWN_SEARCH_PATH | G_SPAWN_DO_NOT_REAP_CHILD;
  if (!g_spawn_async_with_pipes(NULL, argv, NULL, flags, NULL, NULL, &pid,
                                stdin_text ? &in_fd : NULL, &out_fd, &err_fd,
                                &err)) {
    gtk_label_set_text(GTK_LABEL(a->statut),
                       err ? err->message : "Lancement impossible");
    if (err)
      g_error_free(err);
    g_free(argv);
    return;
  }
  Run *r = g_new0(Run, 1);
  r->app = a;
  r->argv = argv;
  r->done = done;
  r->pid = pid;
  r->out = g_string_new(NULL);
  r->err = g_string_new(NULL);
  if (stdin_text) {
    const char *p = stdin_text;
    gsize left = strlen(stdin_text);
    while (left > 0) {
      gssize w = write(in_fd, p, left);
      if (w <= 0)
        break;
      p += w;
      left -= (gsize)w;
    }
    close(in_fd);
  }
  r->io_out = g_io_channel_unix_new(out_fd);
  g_io_channel_set_encoding(r->io_out, NULL, NULL);
  r->watch_out = g_io_add_watch(r->io_out, G_IO_IN | G_IO_HUP | G_IO_ERR, run_io, r);
  r->io_err = g_io_channel_unix_new(err_fd);
  g_io_channel_set_encoding(r->io_err, NULL, NULL);
  r->watch_err = g_io_add_watch(r->io_err, G_IO_IN | G_IO_HUP | G_IO_ERR, run_io, r);
  g_child_watch_add(pid, run_child, r);
  a->busy = 1;
  gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(a->progression), 0.0);
  gtk_label_set_text(GTK_LABEL(a->statut), "En cours…");
  set_boutons(a);
}

/* ---- utilitaires d'affichage ------------------------------------------------ */

static char *fmt_taille(const char *bytes) {
  double b = bytes ? g_ascii_strtod(bytes, NULL) : 0;
  const char *u[] = {"o", "Kio", "Mio", "Gio", "Tio"};
  int i = 0;
  while (b >= 1024 && i < 4) {
    b /= 1024;
    i++;
  }
  return g_strdup_printf("%.1f %s", b, u[i]);
}

/* Valeur d'une ligne « clé=valeur » ; chaîne vide allouée si absente. */
static char *kv(const char *out, const char *key) {
  size_t k = strlen(key);
  const char *p = out;
  while (p && *p) {
    const char *e = strchr(p, '\n');
    size_t len = e ? (size_t)(e - p) : strlen(p);
    if (len > k && !strncmp(p, key, k) && p[k] == '=')
      return g_strndup(p + k + 1, len - k - 1);
    p = e ? e + 1 : NULL;
  }
  return g_strdup("");
}

static const Disque *disque_courant(App *a) {
  if (a->courant < 0 || a->courant >= (int)a->disques->len)
    return NULL;
  return &g_array_index(a->disques, Disque, a->courant);
}

static void liberer_disques(App *a) {
  for (guint i = 0; i < a->disques->len; i++) {
    Disque *d = &g_array_index(a->disques, Disque, i);
    g_free(d->dev); g_free(d->taille); g_free(d->modele); g_free(d->type);
    g_free(d->fs); g_free(d->etiquette); g_free(d->chiffre); g_free(d->monte);
    g_free(d->amovible); g_free(d->parent);
  }
  g_array_set_size(a->disques, 0);
}

static const char *icone_pour(const Disque *d) {
  if (d->chiffre && *d->chiffre && strcmp(d->chiffre, "0"))
    return *d->monte ? "changes-allow-symbolic" : "changes-prevent-symbolic";
  if (!strcmp(d->type, "coffre"))
    return "changes-allow-symbolic";
  if (!strcmp(d->type, "disque"))
    return "drive-harddisk-symbolic";
  return !strcmp(d->amovible, "1") ? "media-removable-symbolic"
                                   : "drive-harddisk-symbolic";
}

/* ---- rafraîchissement de la liste ------------------------------------------- */

static void vider_liste(App *a) {
  GList *rows = gtk_container_get_children(GTK_CONTAINER(a->liste));
  for (GList *l = rows; l; l = l->next)
    gtk_widget_destroy(GTK_WIDGET(l->data));
  g_list_free(rows);
}

static void remplir_liste(App *a) {
  vider_liste(a);
  for (guint i = 0; i < a->disques->len; i++) {
    Disque *d = &g_array_index(a->disques, Disque, i);
    GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    gtk_widget_set_margin_start(row, 8);
    gtk_widget_set_margin_end(row, 8);
    gtk_widget_set_margin_top(row, 6);
    gtk_widget_set_margin_bottom(row, 6);
    GtkWidget *ic = gtk_image_new_from_icon_name(icone_pour(d), GTK_ICON_SIZE_LARGE_TOOLBAR);
    gtk_box_pack_start(GTK_BOX(row), ic, FALSE, FALSE, 0);
    GtkWidget *col = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
    char *t = fmt_taille(d->taille);
    char *titre = g_strdup_printf("%s%s%s", *d->etiquette ? d->etiquette : d->dev,
                                  *d->etiquette ? "  " : "", t);
    GtkWidget *l1 = gtk_label_new(titre);
    gtk_widget_set_halign(l1, GTK_ALIGN_START);
    PangoAttrList *attrs = pango_attr_list_new();
    pango_attr_list_insert(attrs, pango_attr_weight_new(PANGO_WEIGHT_BOLD));
    gtk_label_set_attributes(GTK_LABEL(l1), attrs);
    pango_attr_list_unref(attrs);
    char *sous = g_strdup_printf("%s · %s%s%s", d->modele,
                                 *d->fs ? d->fs : "—",
                                 d->chiffre && strcmp(d->chiffre, "0") ? " · chiffré" : "",
                                 *d->parent ? "" : "");
    GtkWidget *l2 = gtk_label_new(sous);
    gtk_widget_set_halign(l2, GTK_ALIGN_START);
    GtkStyleContext *sc = gtk_widget_get_style_context(l2);
    gtk_style_context_add_class(sc, "muted");
    gtk_box_pack_start(GTK_BOX(col), l1, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(col), l2, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(row), col, TRUE, TRUE, 0);
    g_free(t); g_free(titre); g_free(sous);
    g_object_set_data(G_OBJECT(row), "index", GINT_TO_POINTER((int)i));
    gtk_list_box_insert(GTK_LIST_BOX(a->liste), row, -1);
  }
  gtk_widget_show_all(a->liste);
}

static void parse_list(App *a, const char *out) {
  liberer_disques(a);
  char **lignes = g_strsplit(out, "\n", -1);
  for (int i = 0; lignes[i]; i++) {
    if (!*lignes[i])
      continue;
    char **c = g_strsplit(lignes[i], "\t", 10);
    int n = g_strv_length(c);
    if (n < 9) {
      g_strfreev(c);
      continue;
    }
    Disque d = {0};
    d.dev = g_strdup(c[0]);
    d.taille = g_strdup(c[1]);
    d.modele = g_strdup(n > 2 ? c[2] : "");
    d.type = g_strdup(n > 3 ? c[3] : "");
    d.fs = g_strdup(n > 4 ? c[4] : "");
    d.etiquette = g_strdup(n > 5 ? c[5] : "");
    d.chiffre = g_strdup(n > 6 ? c[6] : "0");
    d.monte = g_strdup(n > 7 ? c[7] : "");
    d.amovible = g_strdup(n > 8 ? c[8] : "0");
    d.parent = g_strdup(n > 9 ? c[9] : "");
    g_array_append_val(a->disques, d);
    g_strfreev(c);
  }
  g_strfreev(lignes);
  remplir_liste(a);
}

static void parse_coffres(App *a, const char *out) {
  g_hash_table_remove_all(a->coffres);
  char **lignes = g_strsplit(out, "\n", -1);
  for (int i = 0; lignes[i]; i++) {
    if (!*lignes[i])
      continue;
    char **c = g_strsplit(lignes[i], "\t", 6);
    if (g_strv_length(c) >= 2 && *c[0] && *c[1])
      g_hash_table_insert(a->coffres, g_strdup(c[1]), g_strdup(c[0]));
    g_strfreev(c);
  }
  g_strfreev(lignes);
}

static void apres_coffres(App *a, const char *out, const char *err, int status) {
  (void)err; (void)status;
  parse_coffres(a, out);
}

static void apres_list(App *a, const char *out, const char *err, int status) {
  (void)err; (void)status;
  parse_list(a, out);
  const char *args[] = {NULL};
  run_disk(a, "vault-list", args, NULL, apres_coffres);
}

static void rafraichir(App *a) {
  const char *args[] = {NULL};
  run_disk(a, "list", args, NULL, apres_list);
}

/* ---- panneau de droite ------------------------------------------------------ */

static void maj_panneau(App *a, const char *out) {
  char *nom = kv(out, "nom");
  char *modele = kv(out, "modele");
  char *type = kv(out, "type");
  char *fs = kv(out, "système_de_fichiers");
  char *etiquette = kv(out, "étiquette");
  char *chiffre = kv(out, "chiffré");
  char *monte = kv(out, "monté");
  char *amovible = kv(out, "amovible");
  char *taille = kv(out, "taille_humaine");
  char *utilise = kv(out, "utilisé");
  char *libre = kv(out, "libre");
  const Disque *d = disque_courant(a);

  gtk_label_set_text(GTK_LABEL(a->titre), *etiquette ? etiquette : nom);
  char *st = g_strdup_printf("%s%s%s", modele,
                             d ? " · " : "", d ? d->dev : "");
  gtk_label_set_text(GTK_LABEL(a->sous_titre), st);
  g_free(st);
  gtk_image_set_from_icon_name(GTK_IMAGE(a->icone), d ? icone_pour(d) : "drive-harddisk-symbolic",
                               GTK_ICON_SIZE_DIALOG);

  /* Barre de capacité */
  double frac = 0.0;
  char *cap = NULL;
  if (*utilise && *taille) {
    double u = g_ascii_strtod(utilise, NULL);
    char *taille_o = kv(out, "taille");
    double t = g_ascii_strtod(taille_o, NULL);
    g_free(taille_o);
    if (t > 0)
      frac = u / t;
    char *uh = fmt_taille(utilise);
    cap = g_strdup_printf("%s utilisés sur %s (%s libres)", uh, taille, libre);
    g_free(uh);
  } else {
    cap = g_strdup_printf("%s — non monté", taille);
  }
  gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(a->barre_cap), frac);
  gtk_progress_bar_set_text(GTK_PROGRESS_BAR(a->barre_cap), cap);
  gtk_label_set_text(GTK_LABEL(a->lbl_cap), cap);
  g_free(cap);

  gtk_label_set_text(GTK_LABEL(a->lbl_type),
                     !strcmp(type, "disque") ? "Disque interne/externe"
                     : !strcmp(type, "coffre") ? "Coffre-fort chiffré"
                                                : "Volume");
  gtk_label_set_text(GTK_LABEL(a->lbl_fs), *fs ? fs : "—");
  gtk_label_set_text(GTK_LABEL(a->lbl_etiquette), *etiquette ? etiquette : "—");
  gtk_label_set_text(GTK_LABEL(a->lbl_chiffre),
                     *chiffre && strcmp(chiffre, "0") ? "Oui (chiffré)" : "Non");
  gtk_label_set_text(GTK_LABEL(a->lbl_monte), *monte ? monte : "Non monté");
  gtk_label_set_text(GTK_LABEL(a->lbl_amovible), !strcmp(amovible, "1") ? "Oui" : "Non");

  /* Détails techniques repliés */
  gtk_label_set_text(GTK_LABEL(a->details), out);

  g_free(nom); g_free(modele); g_free(type); g_free(fs); g_free(etiquette);
  g_free(chiffre); g_free(monte); g_free(amovible); g_free(taille);
  g_free(utilise); g_free(libre);
  set_boutons(a);
}

static void apres_info(App *a, const char *out, const char *err, int status) {
  if (status != 0 && *err)
    gtk_label_set_text(GTK_LABEL(a->statut), err);
  else
    gtk_label_set_text(GTK_LABEL(a->statut), "À jour");
  maj_panneau(a, out);
}

static void on_select(GtkListBox *box, GtkListBoxRow *row, gpointer p) {
  App *a = p;
  (void)box;
  if (!row) {
    a->courant = -1;
    set_boutons(a);
    return;
  }
  a->courant = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(row), "index"));
  const Disque *d = disque_courant(a);
  if (!d)
    return;
  const char *args[] = {d->dev, NULL};
  run_disk(a, "info", args, NULL, apres_info);
}

/* ---- sensibilité des boutons ------------------------------------------------ */

static void set_boutons(App *a) {
  const Disque *d = disque_courant(a);
  int sel = d != NULL;
  int chiffre = d && *d->chiffre && strcmp(d->chiffre, "0");
  int monte = d && *d->monte;
  int disque = d && !strcmp(d->type, "disque");
  int coffre = d && !strcmp(d->type, "coffre");
  gtk_widget_set_sensitive(a->btn_check, sel && !a->busy);
  gtk_widget_set_sensitive(a->btn_effacer, sel && !a->busy && disque && !chiffre);
  gtk_widget_set_sensitive(a->btn_chiffrer, sel && !a->busy && !chiffre);
  gtk_widget_set_sensitive(a->btn_monter, sel && !a->busy && !disque);
  gtk_label_set_text(GTK_LABEL(gtk_bin_get_child(GTK_BIN(a->btn_monter))),
                     monte ? "Démonter" : "Monter");
  gtk_widget_set_sensitive(a->btn_ejecter, sel && !a->busy && d && !strcmp(d->amovible, "1"));
  gtk_widget_set_sensitive(a->btn_renommer, sel && !a->busy && !disque && !chiffre);
  gtk_widget_set_sensitive(a->btn_verrou, sel && !a->busy && chiffre);
  gtk_label_set_text(GTK_LABEL(gtk_bin_get_child(GTK_BIN(a->btn_verrou))),
                     monte ? "Verrouiller…" : "Déverrouiller…");
  gtk_widget_set_sensitive(a->btn_fermer_coffre, sel && !a->busy && coffre);
  gtk_widget_set_sensitive(a->btn_coffre, !a->busy);
  gtk_widget_set_sensitive(a->btn_ouvrir, !a->busy);
  gtk_widget_set_sensitive(a->btn_image, sel && !a->busy);
  gtk_widget_set_sensitive(a->btn_rafraichir, !a->busy);
}

/* ---- boîtes de dialogue ------------------------------------------------------ */

static GtkWidget *dialog_new(App *a, const char *titre) {
  GtkWidget *d = gtk_dialog_new_with_buttons(titre, GTK_WINDOW(a->win),
                                              GTK_DIALOG_MODAL,
                                              "Annuler", GTK_RESPONSE_CANCEL,
                                              "OK", GTK_RESPONSE_OK, NULL);
  gtk_window_set_default_size(GTK_WINDOW(d), 420, -1);
  GtkWidget *zone = gtk_dialog_get_content_area(GTK_DIALOG(d));
  gtk_container_set_border_width(GTK_CONTAINER(zone), 16);
  return d;
}

/* Demande une phrase de passe (avec confirmation et PIM optionnel). */
static gboolean demander_phrase(App *a, const char *titre, const char *explication,
                                char **phrase, char **pim) {
  GtkWidget *d = dialog_new(a, titre);
  GtkWidget *zone = gtk_dialog_get_content_area(GTK_DIALOG(d));
  GtkWidget *lbl = gtk_label_new(explication);
  gtk_widget_set_halign(lbl, GTK_ALIGN_START);
  gtk_box_pack_start(GTK_BOX(zone), lbl, FALSE, FALSE, 6);
  GtkWidget *e1 = gtk_entry_new();
  gtk_entry_set_visibility(GTK_ENTRY(e1), FALSE);
  gtk_entry_set_placeholder_text(GTK_ENTRY(e1), "Phrase de passe");
  GtkWidget *e2 = gtk_entry_new();
  gtk_entry_set_visibility(GTK_ENTRY(e2), FALSE);
  gtk_entry_set_placeholder_text(GTK_ENTRY(e2), "Confirmer la phrase de passe");
  GtkWidget *ep = gtk_entry_new();
  gtk_entry_set_placeholder_text(GTK_ENTRY(ep), "PIM (nombre, laisser vide si inutile)");
  gtk_box_pack_start(GTK_BOX(zone), e1, FALSE, FALSE, 6);
  gtk_box_pack_start(GTK_BOX(zone), e2, FALSE, FALSE, 6);
  gtk_box_pack_start(GTK_BOX(zone), ep, FALSE, FALSE, 6);
  gtk_widget_show_all(d);
  gboolean ok = FALSE;
  if (gtk_dialog_run(GTK_DIALOG(d)) == GTK_RESPONSE_OK &&
      !strcmp(gtk_entry_get_text(GTK_ENTRY(e1)), gtk_entry_get_text(GTK_ENTRY(e2))) &&
      *gtk_entry_get_text(GTK_ENTRY(e1))) {
    *phrase = g_strdup(gtk_entry_get_text(GTK_ENTRY(e1)));
    const char *p = gtk_entry_get_text(GTK_ENTRY(ep));
    *pim = g_strdup(p && *p ? p : NULL);
    ok = TRUE;
  }
  gtk_widget_destroy(d);
  return ok;
}

static void message(App *a, const char *titre, const char *texte) {
  GtkWidget *d = gtk_message_dialog_new(GTK_WINDOW(a->win), GTK_DIALOG_MODAL,
                                        GTK_MESSAGE_INFO, GTK_BUTTONS_OK,
                                        "%s", titre);
  gtk_message_dialog_format_secondary_text(GTK_MESSAGE_DIALOG(d), "%s", texte);
  gtk_dialog_run(GTK_DIALOG(d));
  gtk_widget_destroy(d);
}

/* ---- actions ---------------------------------------------------------------- */

static void apres_action(App *a, const char *out, const char *err, int status) {
  if (status == 0) {
    gtk_label_set_text(GTK_LABEL(a->statut), "Terminé.");
  } else {
    char *msg = *err ? g_strdup(err) : g_strdup("Échec.");
    gtk_label_set_text(GTK_LABEL(a->statut), msg);
    g_free(msg);
  }
  (void)out;
  rafraichir(a);
}

static void on_check_reponse(App *aa, const char *out, int status) {
  char *res = kv(out, "résultat");
  if (status == 0) {
    message(aa, "Vérification terminée", "Le disque est en bon état.");
  } else if (!strcmp(res, "erreurs")) {
    GtkWidget *dlg = gtk_message_dialog_new(GTK_WINDOW(aa->win), GTK_DIALOG_MODAL,
                                            GTK_MESSAGE_QUESTION, GTK_BUTTONS_NONE,
                                            "Des erreurs ont été trouvées");
    gtk_message_dialog_format_secondary_text(GTK_MESSAGE_DIALOG(dlg),
                                             "Voulez-vous tenter une réparation ?");
    gtk_dialog_add_button(GTK_DIALOG(dlg), "Réparer", GTK_RESPONSE_YES);
    gtk_dialog_add_button(GTK_DIALOG(dlg), "Annuler", GTK_RESPONSE_CANCEL);
    if (gtk_dialog_run(GTK_DIALOG(dlg)) == GTK_RESPONSE_YES) {
      const Disque *dd = disque_courant(aa);
      if (dd) {
        const char *a2[] = {dd->dev, NULL};
        run_disk(aa, "repair", a2, NULL, apres_action);
      }
    }
    gtk_widget_destroy(dlg);
  } else {
    message(aa, "Vérification terminée", out);
  }
  g_free(res);
  rafraichir(aa);
}

static void apres_check(App *a, const char *out, const char *err, int status) {
  (void)err;
  on_check_reponse(a, out, status);
}

static void on_check(GtkButton *b, gpointer p) {
  App *a = p;
  (void)b;
  const Disque *d = disque_courant(a);
  if (!d)
    return;
  const char *args[] = {d->dev, NULL};
  run_disk(a, "check", args, NULL, apres_check);
}

static void on_effacer(GtkButton *b, gpointer p) {
  App *a = p;
  (void)b;
  const Disque *d = disque_courant(a);
  if (!d)
    return;
  GtkWidget *dlg = dialog_new(a, "Effacer le disque");
  GtkWidget *zone = gtk_dialog_get_content_area(GTK_DIALOG(dlg));
  GtkWidget *lbl = gtk_label_new("Effacer crée une nouvelle table de partitions et un seul volume. "
                                 "Toutes les données seront perdues.");
  gtk_widget_set_halign(lbl, GTK_ALIGN_START);
  gtk_label_set_line_wrap(GTK_LABEL(lbl), TRUE);
  gtk_box_pack_start(GTK_BOX(zone), lbl, FALSE, FALSE, 6);
  GtkWidget *nom = gtk_entry_new();
  gtk_entry_set_text(GTK_ENTRY(nom), *d->etiquette ? d->etiquette : "SANS TITRE");
  gtk_box_pack_start(GTK_BOX(zone), gtk_label_new("Nom du volume"), FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(zone), nom, FALSE, FALSE, 6);
  GtkWidget *fmt = gtk_combo_box_text_new();
  gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(fmt), "exfat", "Compatible avec la plupart des ordinateurs (exFAT)");
  gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(fmt), "ntfs", "Disques d’autres ordinateurs (NTFS)");
  gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(fmt), "ext4", "Ruxen uniquement (ext4)");
  gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(fmt), "fat32", "Le plus compatible, 4 Go max par fichier (FAT32)");
  gtk_combo_box_set_active(GTK_COMBO_BOX(fmt), 0);
  gtk_box_pack_start(GTK_BOX(zone), gtk_label_new("Format"), FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(zone), fmt, FALSE, FALSE, 6);
  char *conf_lbl = g_strdup_printf("Tapez « %s » pour confirmer l'effacement", d->dev);
  GtkWidget *conf = gtk_entry_new();
  gtk_box_pack_start(GTK_BOX(zone), gtk_label_new(conf_lbl), FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(zone), conf, FALSE, FALSE, 6);
  g_free(conf_lbl);
  gtk_widget_show_all(dlg);
  if (gtk_dialog_run(GTK_DIALOG(dlg)) == GTK_RESPONSE_OK &&
      !strcmp(gtk_entry_get_text(GTK_ENTRY(conf)), d->dev) &&
      *gtk_entry_get_text(GTK_ENTRY(nom))) {
    const char *id = gtk_combo_box_get_active_id(GTK_COMBO_BOX(fmt));
    const char *args[] = {d->dev, id ? id : "exfat", gtk_entry_get_text(GTK_ENTRY(nom)),
                          "--yes-erase", d->dev, NULL};
    run_disk(a, "erase", args, NULL, apres_action);
  }
  gtk_widget_destroy(dlg);
}

static void on_chiffrer(GtkButton *b, gpointer p) {
  App *a = p;
  (void)b;
  const Disque *d = disque_courant(a);
  if (!d)
    return;
  char *phrase = NULL, *pim = NULL;
  if (!demander_phrase(a, "Chiffrer le disque",
                       "Le disque sera protégé par un chiffrement : une phrase de passe "
                       "sera demandée à chaque connexion.", &phrase, &pim)) {
    message(a, "Phrase invalide", "Les deux phrases doivent être identiques et non vides.");
    return;
  }
  char *stdin_t = g_strdup_printf("%s\n", phrase);
  const char *args[] = {d->dev, "--yes-erase", d->dev, NULL};
  run_disk(a, "encrypt", args, stdin_t, apres_action);
  g_free(stdin_t);
  memset(phrase, 0, strlen(phrase));
  g_free(phrase);
  g_free(pim);
}

static void on_verrou(GtkButton *b, gpointer p) {
  App *a = p;
  (void)b;
  const Disque *d = disque_courant(a);
  if (!d)
    return;
  int monte = *d->monte;
  if (monte) {
    const char *args[] = {d->dev, NULL};
    run_disk(a, "lock", args, NULL, apres_action);
  } else {
    char *phrase = NULL, *pim = NULL;
    if (!demander_phrase(a, "Déverrouiller le disque",
                         "Entrez la phrase de passe du volume chiffré.", &phrase, &pim))
      return;
    char *stdin_t = g_strdup_printf("%s\n", phrase);
    const char *args[] = {d->dev, NULL};
    run_disk(a, "unlock", args, stdin_t, apres_action);
    g_free(stdin_t);
    memset(phrase, 0, strlen(phrase));
    g_free(phrase);
    g_free(pim);
  }
}

static void on_monter(GtkButton *b, gpointer p) {
  App *a = p;
  (void)b;
  const Disque *d = disque_courant(a);
  if (!d)
    return;
  const char *args[] = {d->dev, NULL};
  run_disk(a, *d->monte ? "unmount" : "mount", args, NULL, apres_action);
}

static void on_ejecter(GtkButton *b, gpointer p) {
  App *a = p;
  (void)b;
  const Disque *d = disque_courant(a);
  if (!d)
    return;
  const char *cible = *d->parent ? d->parent : d->dev;
  const char *args[] = {cible, NULL};
  run_disk(a, "eject", args, NULL, apres_action);
}

static void on_renommer(GtkButton *b, gpointer p) {
  App *a = p;
  (void)b;
  const Disque *d = disque_courant(a);
  if (!d)
    return;
  GtkWidget *dlg = dialog_new(a, "Renommer le volume");
  GtkWidget *zone = gtk_dialog_get_content_area(GTK_DIALOG(dlg));
  GtkWidget *e = gtk_entry_new();
  gtk_entry_set_text(GTK_ENTRY(e), d->etiquette);
  gtk_box_pack_start(GTK_BOX(zone), e, FALSE, FALSE, 6);
  gtk_widget_show_all(dlg);
  if (gtk_dialog_run(GTK_DIALOG(dlg)) == GTK_RESPONSE_OK &&
      *gtk_entry_get_text(GTK_ENTRY(e))) {
    const char *args[] = {d->dev, gtk_entry_get_text(GTK_ENTRY(e)), NULL};
    run_disk(a, "rename", args, NULL, apres_action);
  }
  gtk_widget_destroy(dlg);
}

static void on_fermer_coffre(GtkButton *b, gpointer p) {
  App *a = p;
  (void)b;
  const Disque *d = disque_courant(a);
  if (!d)
    return;
  const char *fichier = g_hash_table_lookup(a->coffres, d->dev);
  if (!fichier)
    fichier = d->dev;
  const char *args[] = {fichier, NULL};
  run_disk(a, "vault-close", args, NULL, apres_action);
}

static void on_coffre_creer(GtkButton *b, gpointer p) {
  App *a = p;
  (void)b;
  GtkWidget *dlg = gtk_dialog_new_with_buttons("Créer un coffre-fort", GTK_WINDOW(a->win),
                                                GTK_DIALOG_MODAL,
                                                "Annuler", GTK_RESPONSE_CANCEL,
                                                "Créer", GTK_RESPONSE_OK, NULL);
  gtk_window_set_default_size(GTK_WINDOW(dlg), 440, -1);
  GtkWidget *zone = gtk_dialog_get_content_area(GTK_DIALOG(dlg));
  GtkWidget *choix = gtk_file_chooser_button_new("Choisir l'emplacement du coffre",
                                                 GTK_FILE_CHOOSER_ACTION_SAVE);
  gtk_file_chooser_set_current_name(GTK_FILE_CHOOSER(choix), "MonCoffre.coffre");
  gtk_box_pack_start(GTK_BOX(zone), choix, FALSE, FALSE, 6);
  GtkWidget *taille = gtk_spin_button_new_with_range(64, 1048576, 64);
  gtk_spin_button_set_value(GTK_SPIN_BUTTON(taille), 1024);
  gtk_box_pack_start(GTK_BOX(zone), gtk_label_new("Taille (Mo)"), FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(zone), taille, FALSE, FALSE, 6);
  GtkWidget *fmt = gtk_combo_box_text_new();
  gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(fmt), "ext4", "Ruxen uniquement (ext4)");
  gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(fmt), "exfat", "Compatible avec la plupart des ordinateurs (exFAT)");
  gtk_combo_box_set_active(GTK_COMBO_BOX(fmt), 1);
  gtk_box_pack_start(GTK_BOX(zone), fmt, FALSE, FALSE, 6);
  gtk_widget_show_all(dlg);
  if (gtk_dialog_run(GTK_DIALOG(dlg)) == GTK_RESPONSE_OK) {
    char *fichier = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(choix));
    char *t = g_strdup_printf("%d", gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(taille)));
    const char *id = gtk_combo_box_get_active_id(GTK_COMBO_BOX(fmt));
    char *phrase = NULL, *pim = NULL;
    gtk_widget_destroy(dlg);
    if (!fichier || !demander_phrase(a, "Protéger le coffre-fort",
                                      "Choisissez la phrase de passe du coffre.", &phrase, &pim)) {
      g_free(fichier); g_free(t);
      return;
    }
    char *stdin_t = g_strdup_printf("%s\n", phrase);
    const char *args[] = {fichier, t, id ? id : "exfat", NULL};
    run_disk(a, "vault-create", args, stdin_t, apres_action);
    g_free(stdin_t);
    memset(phrase, 0, strlen(phrase));
    g_free(phrase); g_free(pim);
    g_free(fichier); g_free(t);
  } else {
    gtk_widget_destroy(dlg);
  }
}

static void on_ouvrir(GtkButton *b, gpointer p) {
  App *a = p;
  (void)b;
  GtkWidget *dlg = gtk_dialog_new_with_buttons("Ouvrir un coffre ou un volume chiffré",
                                                GTK_WINDOW(a->win), GTK_DIALOG_MODAL,
                                                "Annuler", GTK_RESPONSE_CANCEL,
                                                "Ouvrir", GTK_RESPONSE_OK, NULL);
  gtk_window_set_default_size(GTK_WINDOW(dlg), 440, -1);
  GtkWidget *zone = gtk_dialog_get_content_area(GTK_DIALOG(dlg));
  GtkWidget *choix = gtk_file_chooser_button_new("Coffre-fort ou volume chiffré",
                                                 GTK_FILE_CHOOSER_ACTION_OPEN);
  gtk_box_pack_start(GTK_BOX(zone), choix, FALSE, FALSE, 6);
  gtk_widget_show_all(dlg);
  if (gtk_dialog_run(GTK_DIALOG(dlg)) == GTK_RESPONSE_OK) {
    char *fichier = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(choix));
    gtk_widget_destroy(dlg);
    if (!fichier)
      return;
    char *phrase = NULL, *pim = NULL;
    if (!demander_phrase(a, "Déverrouiller",
                         "Phrase de passe du volume (code PIM facultatif).",
                         &phrase, &pim)) {
      g_free(fichier);
      return;
    }
    char *stdin_t;
    if (pim && *pim)
      stdin_t = g_strdup_printf("%s\n%s\n", phrase, pim);
    else
      stdin_t = g_strdup_printf("%s\n", phrase);
    /* Un coffre Ruxen (.coffre) s'ouvre avec vault-open, sinon on tente VeraCrypt. */
    size_t fl = strlen(fichier);
    const char *sub = (fl > 7 && !strcmp(fichier + fl - 7, ".coffre")) ? "vault-open"
                                                                    : "veracrypt-open";
    const char *args[] = {fichier, NULL};
    run_disk(a, sub, args, stdin_t, apres_action);
    g_free(stdin_t);
    memset(phrase, 0, strlen(phrase));
    g_free(phrase); g_free(pim);
    g_free(fichier);
  } else {
    gtk_widget_destroy(dlg);
  }
}

static void on_image(GtkButton *b, gpointer p) {
  App *a = p;
  (void)b;
  const Disque *d = disque_courant(a);
  if (!d)
    return;
  GtkWidget *dlg = gtk_dialog_new_with_buttons("Créer une image disque", GTK_WINDOW(a->win),
                                                GTK_DIALOG_MODAL,
                                                "Annuler", GTK_RESPONSE_CANCEL,
                                                "Créer", GTK_RESPONSE_OK, NULL);
  gtk_window_set_default_size(GTK_WINDOW(dlg), 440, -1);
  GtkWidget *zone = gtk_dialog_get_content_area(GTK_DIALOG(dlg));
  GtkWidget *lbl = gtk_label_new("Sauvegarde brute du disque vers un fichier image (lecture seule).");
  gtk_widget_set_halign(lbl, GTK_ALIGN_START);
  gtk_box_pack_start(GTK_BOX(zone), lbl, FALSE, FALSE, 6);
  GtkWidget *choix = gtk_file_chooser_button_new("Fichier image de destination",
                                                 GTK_FILE_CHOOSER_ACTION_SAVE);
  gtk_file_chooser_set_current_name(GTK_FILE_CHOOSER(choix), "Sauvegarde.img");
  gtk_box_pack_start(GTK_BOX(zone), choix, FALSE, FALSE, 6);
  gtk_widget_show_all(dlg);
  if (gtk_dialog_run(GTK_DIALOG(dlg)) == GTK_RESPONSE_OK) {
    char *fichier = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(choix));
    gtk_widget_destroy(dlg);
    if (fichier) {
      const char *args[] = {d->dev, fichier, NULL};
      run_disk(a, "image-create", args, NULL, apres_action);
      g_free(fichier);
    }
  } else {
    gtk_widget_destroy(dlg);
  }
}

/* ---- fenêtre principale ------------------------------------------------------ */

static const char *CSS =
    "*{font-family:Manrope,Sans;font-size:14px}"
    "window{background:#fbfaf7;color:#14161f}"
    "headerbar{background:#f4f2ed;color:#14161f;border-bottom:1px solid #e4e1d9}"
    ".muted{color:#77756e;font-size:12px}"
    ".titre{font-size:22px;font-weight:700;color:#14161f}"
    "list row{padding:2px} list row:selected{background:#fbefd9}"
    "button{background:#f4f2ed;border-radius:9px;border:1px solid #e4e1d9;padding:8px 12px}"
    "button:hover{background:#fbefd9}"
    "button.suggested-action{background:#e39b2d;border-color:#e39b2d;color:#14161f;font-weight:700}"
    "entry{background:white;border-radius:9px;padding:8px;border:1px solid #e4e1d9}"
    "progressbar.usage trough{background:#e4e1d9;border-radius:6px;min-height:10px}"
    "progressbar.usage progress{background:#e39b2d;border-radius:6px;min-height:10px}"
    ".statut{color:#77756e;font-size:12px}"
    ".details{font-family:JetBrains Mono,Monospace;font-size:11px;color:#55534c}"
    ".separateur{background:#e4e1d9;min-height:1px}";

int main(int argc, char **argv) {
  gtk_init(&argc, &argv);
  App a;
  memset(&a, 0, sizeof a);
  a.courant = -1;
  a.disques = g_array_new(FALSE, TRUE, sizeof(Disque));
  a.coffres = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, g_free);

  GtkCssProvider *css = gtk_css_provider_new();
  gtk_css_provider_load_from_data(css, CSS, -1, NULL);
  gtk_style_context_add_provider_for_screen(gdk_screen_get_default(),
                                            GTK_STYLE_PROVIDER(css),
                                            GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);

  a.win = gtk_window_new(GTK_WINDOW_TOPLEVEL);
  gtk_window_set_title(GTK_WINDOW(a.win), "Disques");
  gtk_window_set_icon_name(GTK_WINDOW(a.win), "drive-multidisk");
  GtkWidget *bar = gtk_header_bar_new();
  gtk_header_bar_set_title(GTK_HEADER_BAR(bar), "Disques");
  gtk_header_bar_set_show_close_button(GTK_HEADER_BAR(bar), TRUE);
  rx_window_setup(GTK_WINDOW(a.win), GTK_HEADER_BAR(bar), 980, 620);

  GtkWidget *global = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
  gtk_container_add(GTK_CONTAINER(a.win), global);

  GtkWidget *paned = gtk_paned_new(GTK_ORIENTATION_HORIZONTAL);
  gtk_box_pack_start(GTK_BOX(global), paned, TRUE, TRUE, 0);

  /* Colonne de gauche : liste des disques et volumes */
  GtkWidget *gauche = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
  gtk_paned_pack1(GTK_PANED(paned), gauche, FALSE, FALSE);
  gtk_widget_set_size_request(gauche, 300, -1);
  a.scroll_list = gtk_scrolled_window_new(NULL, NULL);
  gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(a.scroll_list),
                                 GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
  gtk_box_pack_start(GTK_BOX(gauche), a.scroll_list, TRUE, TRUE, 0);
  a.liste = gtk_list_box_new();
  gtk_list_box_set_selection_mode(GTK_LIST_BOX(a.liste), GTK_SELECTION_SINGLE);
  g_signal_connect(a.liste, "row-selected", G_CALLBACK(on_select), &a);
  gtk_container_add(GTK_CONTAINER(a.scroll_list), a.liste);
  a.btn_rafraichir = gtk_button_new_with_label("Actualiser");
  g_signal_connect(a.btn_rafraichir, "clicked", G_CALLBACK(rafraichir), &a);
  gtk_box_pack_start(GTK_BOX(gauche), a.btn_rafraichir, FALSE, FALSE, 0);

  /* Colonne de droite : carte du disque sélectionné */
  GtkWidget *droite = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
  gtk_container_set_border_width(GTK_CONTAINER(droite), 18);
  gtk_paned_pack2(GTK_PANED(paned), droite, TRUE, FALSE);

  GtkWidget *haut = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 14);
  a.icone = gtk_image_new_from_icon_name("drive-harddisk-symbolic", GTK_ICON_SIZE_DIALOG);
  gtk_box_pack_start(GTK_BOX(haut), a.icone, FALSE, FALSE, 0);
  GtkWidget *titres = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
  a.titre = gtk_label_new("Aucun disque sélectionné");
  gtk_widget_set_halign(a.titre, GTK_ALIGN_START);
  gtk_style_context_add_class(gtk_widget_get_style_context(a.titre), "titre");
  a.sous_titre = gtk_label_new("");
  gtk_widget_set_halign(a.sous_titre, GTK_ALIGN_START);
  gtk_style_context_add_class(gtk_widget_get_style_context(a.sous_titre), "muted");
  gtk_box_pack_start(GTK_BOX(titres), a.titre, FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(titres), a.sous_titre, FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(haut), titres, TRUE, TRUE, 0);
  gtk_box_pack_start(GTK_BOX(droite), haut, FALSE, FALSE, 0);

  a.barre_cap = gtk_progress_bar_new();
  gtk_style_context_add_class(gtk_widget_get_style_context(a.barre_cap), "usage");
  gtk_progress_bar_set_show_text(GTK_PROGRESS_BAR(a.barre_cap), TRUE);
  gtk_box_pack_start(GTK_BOX(droite), a.barre_cap, FALSE, FALSE, 0);
  a.lbl_cap = gtk_label_new("");
  gtk_widget_set_halign(a.lbl_cap, GTK_ALIGN_START);
  gtk_style_context_add_class(gtk_widget_get_style_context(a.lbl_cap), "muted");
  gtk_box_pack_start(GTK_BOX(droite), a.lbl_cap, FALSE, FALSE, 0);

  GtkWidget *grille = gtk_grid_new();
  gtk_grid_set_row_spacing(GTK_GRID(grille), 6);
  gtk_grid_set_column_spacing(GTK_GRID(grille), 18);
  gtk_box_pack_start(GTK_BOX(droite), grille, FALSE, FALSE, 6);
  const char *noms[] = {"Type", "Système de fichiers", "Nom", "Chiffré", "Monté", "Amovible"};
  GtkWidget **vals;
  vals = g_new0(GtkWidget *, 6);
  vals[0] = a.lbl_type = gtk_label_new("—");
  vals[1] = a.lbl_fs = gtk_label_new("—");
  vals[2] = a.lbl_etiquette = gtk_label_new("—");
  vals[3] = a.lbl_chiffre = gtk_label_new("—");
  vals[4] = a.lbl_monte = gtk_label_new("—");
  vals[5] = a.lbl_amovible = gtk_label_new("—");
  for (int i = 0; i < 6; i++) {
    GtkWidget *l = gtk_label_new(noms[i]);
    gtk_widget_set_halign(l, GTK_ALIGN_START);
    gtk_style_context_add_class(gtk_widget_get_style_context(l), "muted");
    gtk_grid_attach(GTK_GRID(grille), l, 0, i, 1, 1);
    gtk_widget_set_halign(vals[i], GTK_ALIGN_START);
    gtk_grid_attach(GTK_GRID(grille), vals[i], 1, i, 1, 1);
  }
  g_free(vals);

  /* Boutons d'action */
  GtkWidget *actions = gtk_flow_box_new();
  gtk_flow_box_set_selection_mode(GTK_FLOW_BOX(actions), GTK_SELECTION_NONE);
  gtk_flow_box_set_max_children_per_line(GTK_FLOW_BOX(actions), 4);
  gtk_box_pack_start(GTK_BOX(droite), actions, FALSE, FALSE, 6);
  a.btn_check = gtk_button_new_with_label("S'assurer du bon fonctionnement…");
  a.btn_effacer = gtk_button_new_with_label("Effacer…");
  a.btn_chiffrer = gtk_button_new_with_label("Chiffrer…");
  a.btn_monter = gtk_button_new_with_label("Monter");
  a.btn_ejecter = gtk_button_new_with_label("Éjecter");
  a.btn_renommer = gtk_button_new_with_label("Renommer…");
  a.btn_verrou = gtk_button_new_with_label("Verrouiller…");
  a.btn_fermer_coffre = gtk_button_new_with_label("Fermer le coffre…");
  gtk_flow_box_insert(GTK_FLOW_BOX(actions), a.btn_check, -1);
  gtk_flow_box_insert(GTK_FLOW_BOX(actions), a.btn_effacer, -1);
  gtk_flow_box_insert(GTK_FLOW_BOX(actions), a.btn_chiffrer, -1);
  gtk_flow_box_insert(GTK_FLOW_BOX(actions), a.btn_monter, -1);
  gtk_flow_box_insert(GTK_FLOW_BOX(actions), a.btn_ejecter, -1);
  gtk_flow_box_insert(GTK_FLOW_BOX(actions), a.btn_renommer, -1);
  gtk_flow_box_insert(GTK_FLOW_BOX(actions), a.btn_verrou, -1);
  gtk_flow_box_insert(GTK_FLOW_BOX(actions), a.btn_fermer_coffre, -1);
  g_signal_connect(a.btn_check, "clicked", G_CALLBACK(on_check), &a);
  g_signal_connect(a.btn_effacer, "clicked", G_CALLBACK(on_effacer), &a);
  g_signal_connect(a.btn_chiffrer, "clicked", G_CALLBACK(on_chiffrer), &a);
  g_signal_connect(a.btn_monter, "clicked", G_CALLBACK(on_monter), &a);
  g_signal_connect(a.btn_ejecter, "clicked", G_CALLBACK(on_ejecter), &a);
  g_signal_connect(a.btn_renommer, "clicked", G_CALLBACK(on_renommer), &a);
  g_signal_connect(a.btn_verrou, "clicked", G_CALLBACK(on_verrou), &a);
  g_signal_connect(a.btn_fermer_coffre, "clicked", G_CALLBACK(on_fermer_coffre), &a);

  GtkWidget *sep = gtk_separator_new(GTK_ORIENTATION_HORIZONTAL);
  gtk_style_context_add_class(gtk_widget_get_style_context(sep), "separateur");
  gtk_box_pack_start(GTK_BOX(droite), sep, FALSE, FALSE, 6);

  GtkWidget *coffres = gtk_flow_box_new();
  gtk_flow_box_set_selection_mode(GTK_FLOW_BOX(coffres), GTK_SELECTION_NONE);
  gtk_flow_box_set_max_children_per_line(GTK_FLOW_BOX(coffres), 3);
  gtk_box_pack_start(GTK_BOX(droite), coffres, FALSE, FALSE, 0);
  a.btn_coffre = gtk_button_new_with_label("Créer un coffre-fort…");
  a.btn_ouvrir = gtk_button_new_with_label("Ouvrir un coffre ou un volume chiffré…");
  a.btn_image = gtk_button_new_with_label("Créer une image disque…");
  gtk_flow_box_insert(GTK_FLOW_BOX(coffres), a.btn_coffre, -1);
  gtk_flow_box_insert(GTK_FLOW_BOX(coffres), a.btn_ouvrir, -1);
  gtk_flow_box_insert(GTK_FLOW_BOX(coffres), a.btn_image, -1);
  g_signal_connect(a.btn_coffre, "clicked", G_CALLBACK(on_coffre_creer), &a);
  g_signal_connect(a.btn_ouvrir, "clicked", G_CALLBACK(on_ouvrir), &a);
  g_signal_connect(a.btn_image, "clicked", G_CALLBACK(on_image), &a);

  a.expander = gtk_expander_new("Détails");
  a.details = gtk_label_new("");
  gtk_widget_set_halign(a.details, GTK_ALIGN_START);
  gtk_style_context_add_class(gtk_widget_get_style_context(a.details), "details");
  gtk_container_add(GTK_CONTAINER(a.expander), a.details);
  gtk_box_pack_start(GTK_BOX(droite), a.expander, FALSE, FALSE, 0);

  a.progression = gtk_progress_bar_new();
  gtk_box_pack_start(GTK_BOX(droite), a.progression, FALSE, FALSE, 0);
  a.statut = gtk_label_new("");
  gtk_widget_set_halign(a.statut, GTK_ALIGN_START);
  gtk_style_context_add_class(gtk_widget_get_style_context(a.statut), "statut");
  gtk_box_pack_start(GTK_BOX(droite), a.statut, FALSE, FALSE, 0);

  g_signal_connect(a.win, "destroy", G_CALLBACK(gtk_main_quit), NULL);
  gtk_widget_show_all(a.win);
  set_boutons(&a);
  rafraichir(&a);
  gtk_main();
  liberer_disques(&a);
  g_array_free(a.disques, TRUE);
  g_hash_table_destroy(a.coffres);
  g_object_unref(css);
  return 0;
}
