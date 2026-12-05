/* Inclure après les helpers des Paramètres. Aucun travail bloquant dans GTK. */
#ifndef RUXEN_SETTINGS_BACKUP_H
#define RUXEN_SETTINGS_BACKUP_H
#include <gio/gio.h>
#include <gtk/gtk.h>
#include <string.h>
typedef struct {
  GtkWidget *etat;
  char *action;
} RxBackupSettingsCall;
static void rx_backup_settings_done(GObject *source, GAsyncResult *result,
                                    gpointer data) {
  RxBackupSettingsCall *call = data;
  char *out = NULL, *err = NULL;
  GError *error = NULL;
  gboolean ok = g_subprocess_communicate_utf8_finish(
      G_SUBPROCESS(source), result, &out, &err, &error);
  if (ok)
    ok = g_subprocess_get_successful(G_SUBPROCESS(source));
  gtk_label_set_text(GTK_LABEL(call->etat),
                     ok ? (out && *out ? out : "Opération terminée.")
                        : (error ? error->message
                           : err ? err
                                 : "L’opération a échoué."));
  if (ok && !strcmp(call->action, "status")) {
    gint64 derniere = 0;
    gboolean active = FALSE;
    char **lignes = g_strsplit(out ? out : "", "\n", -1);
    for (guint i = 0; lignes[i]; i++) {
      if (g_str_has_prefix(lignes[i], "last="))
        derniere = g_ascii_strtoll(lignes[i] + 5, NULL, 10);
      if (!strcmp(lignes[i], "enabled=1"))
        active = TRUE;
    }
    char *texte =
        derniere
            ? g_strdup_printf(
                  "Sauvegardes automatiques %s. Dernière sauvegarde il y a "
                  "%" G_GINT64_FORMAT " min.",
                  active ? "activées" : "désactivées",
                  MAX((g_get_real_time() / G_USEC_PER_SEC - derniere) / 60, 0))
            : g_strdup_printf(
                  "Sauvegardes automatiques %s. Aucune sauvegarde enregistrée.",
                  active ? "activées" : "désactivées");
    gtk_label_set_text(GTK_LABEL(call->etat), texte);
    g_free(texte);
    g_strfreev(lignes);
  }
  g_clear_error(&error);
  g_free(out);
  g_free(err);
  g_free(call->action);
  g_object_unref(call->etat);
  g_free(call);
}
static void rx_backup_settings_action(GtkWidget *widget, gpointer data) {
  const char *verb = data;
  GtkWidget *etat = g_object_get_data(G_OBJECT(widget), "backup-etat");
  if (!strcmp(verb, "reset-settings") || !strcmp(verb, "rollback")) {
    GtkWidget *d = gtk_message_dialog_new(
        GTK_WINDOW(gtk_widget_get_toplevel(widget)), GTK_DIALOG_MODAL,
        GTK_MESSAGE_QUESTION, GTK_BUTTONS_OK_CANCEL, "%s",
        !strcmp(verb, "rollback")
            ? "Utiliser la version précédente de Ruxen au prochain démarrage ?"
            : "Mettre les réglages du bureau de côté ? Vos fichiers seront "
              "conservés. Fermez ensuite la session pour appliquer ce "
              "changement.");
    int result = gtk_dialog_run(GTK_DIALOG(d));
    gtk_widget_destroy(d);
    if (result != GTK_RESPONSE_OK)
      return;
  }
  const char *app[] = {"/usr/bin/ruxen-backup", NULL};
  const char *reset[] = {"/etc/ruxen-repair", "reset-settings", NULL};
  const char *admin[] = {"/usr/bin/ruxen-admin", "repair", verb, NULL};
  const char *status[] = {"/etc/ruxen-backup", "status", NULL};
  const char *enable[] = {"/etc/ruxen-backup", verb, NULL};
  const char *const *args =
      !strcmp(verb, "open")                                   ? app
      : !strcmp(verb, "reset-settings")                       ? reset
      : !strcmp(verb, "status")                               ? status
      : (!strcmp(verb, "enable") || !strcmp(verb, "disable")) ? enable
                                                              : admin;
  GError *error = NULL;
  GSubprocess *p = g_subprocess_newv(
      args, G_SUBPROCESS_FLAGS_STDOUT_PIPE | G_SUBPROCESS_FLAGS_STDERR_PIPE,
      &error);
  if (!p) {
    gtk_label_set_text(GTK_LABEL(etat), error->message);
    g_error_free(error);
    return;
  }
  RxBackupSettingsCall *call = g_new0(RxBackupSettingsCall, 1);
  call->etat = g_object_ref(etat);
  call->action = g_strdup(verb);
  gtk_label_set_text(GTK_LABEL(etat), "Opération en cours…");
  g_subprocess_communicate_utf8_async(p, NULL, NULL, rx_backup_settings_done,
                                      call);
  g_object_unref(p);
}
static gboolean backup_settings_page(const char *page, GtkWidget *body) {
  if (strcmp(page, "Sauvegarde") && strcmp(page, "Réparer"))
    return FALSE;
  GtkWidget *etat =
      gtk_label_new("Ruxen Temps garde des versions de vos fichiers. Une copie "
                    "sur un autre disque protège aussi contre une panne.");
  gtk_label_set_line_wrap(GTK_LABEL(etat), TRUE);
  gtk_label_set_xalign(GTK_LABEL(etat), 0);
  gtk_box_pack_start(GTK_BOX(body), etat, FALSE, FALSE, 12);
  const char *titres[] = {"Ouvrir Ruxen Temps",
                          "État des sauvegardes",
                          "Préparer les versions locales",
                          "Activer les sauvegardes automatiques",
                          "Désactiver les sauvegardes automatiques",
                          "Vérifier le système",
                          "Revenir à la version précédente",
                          "Réinitialiser les réglages du bureau",
                          "Vérifier le disque sans le modifier"};
  const char *verbes[] = {"open",     "status",         "prepare-backup",
                          "enable",   "disable",        "verify-system",
                          "rollback", "reset-settings", "check-data"};
  for (guint i = 0; i < G_N_ELEMENTS(verbes); i++) {
    GtkWidget *b = gtk_button_new_with_label(titres[i]);
    gtk_box_pack_start(GTK_BOX(body), b, FALSE, FALSE, 3);
    g_object_set_data_full(G_OBJECT(b), "backup-etat", g_object_ref(etat),
                           g_object_unref);
    g_signal_connect(b, "clicked", G_CALLBACK(rx_backup_settings_action),
                     (gpointer)verbes[i]);
  }
  return TRUE;
}
#endif
