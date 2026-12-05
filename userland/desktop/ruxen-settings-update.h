/* Page « Mise à jour ». Inclure après les helpers des Paramètres.
 * Toutes les commandes administrateur sont fixes et asynchrones. */
#ifndef RUXEN_SETTINGS_UPDATE_H
#define RUXEN_SETTINGS_UPDATE_H

typedef struct {
    guint refs, timer;
    gboolean alive, status_busy, action_busy, syncing, notified, first_status;
    GtkWidget *title, *detail, *notes, *progress, *install, *now, *tonight;
    GtkWidget *error, *details, *history, *automatic, *download, *branch, *apps;
    GCancellable *cancel;
} RxUpdatePage;
typedef struct { RxUpdatePage *page; char *verb; } RxUpdateCall;

static RxUpdatePage *rx_update_ref(RxUpdatePage *p) { p->refs++; return p; }
static void rx_update_unref(RxUpdatePage *p) {
    if (--p->refs) return;
    g_object_unref(p->cancel); g_free(p);
}
static void rx_update_run(RxUpdatePage *p, const char *verb, const char *arg, const char *value);
static char *rx_update_value(const char *text, const char *key) {
    char **lines = g_strsplit(text ? text : "", "\n", -1), *result = NULL;
    gsize n = strlen(key);
    for (guint i = 0; lines[i]; i++) {
        if (!strncmp(lines[i], key, n) && lines[i][n] == '=') {
            result = g_strdup(lines[i] + n + 1); break;
        }
    }
    g_strfreev(lines); return result ? result : g_strdup("");
}
static void rx_update_status(RxUpdatePage *p, const char *text) {
    char *current = rx_update_value(text, "current"), *available = rx_update_value(text, "available");
    char *state = rx_update_value(text, "state"), *title = rx_update_value(text, "title");
    char *checked = rx_update_value(text, "checked"), *size = rx_update_value(text, "size_mb");
    char *error = rx_update_value(text, "error"), *pending = rx_update_value(text, "pending");
    char *progress = rx_update_value(text, "progress"), *automatic = rx_update_value(text, "auto_check");
    char *download = rx_update_value(text, "auto_download"), *branch = rx_update_value(text, "branch");
    gboolean newer = *available && strcmp(current, available), ready = !strcmp(pending, "1");
    const char *heading = ready ? "Votre mise à jour est installée" :
        !strcmp(state, "downloading") ? "Téléchargement de la mise à jour…" :
        !strcmp(state, "checking") ? "Recherche des mises à jour…" :
        !strcmp(state, "applying") ? "Installation de la mise à jour…" :
        newer ? title : "Ruxen est à jour";
    gtk_label_set_text(GTK_LABEL(p->title), heading);
    char *detail = g_strdup_printf("Ruxen %s · Dernière vérification : %s%s%s%s", current,
        *checked ? checked : "pas encore effectuée", newer ? " · " : "",
        newer ? size : "", newer ? " Mo" : "");
    gtk_label_set_text(GTK_LABEL(p->detail), detail); g_free(detail);
    if (*error) gtk_label_set_text(GTK_LABEL(p->error), error);
    double fraction = CLAMP(g_ascii_strtod(progress, NULL) / 100., 0., 1.);
    gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(p->progress), fraction);
    char *percent = g_strdup_printf("%.0f %%", fraction * 100);
    gtk_progress_bar_set_text(GTK_PROGRESS_BAR(p->progress), percent); g_free(percent);
    gtk_widget_set_sensitive(p->install, newer && !ready && !p->action_busy);
    gtk_widget_set_sensitive(p->automatic, !p->action_busy);
    gtk_widget_set_sensitive(p->download, !p->action_busy);
    gtk_widget_set_sensitive(p->branch, !p->action_busy);
    gtk_widget_set_visible(p->now, ready); gtk_widget_set_visible(p->tonight, ready);
    GString *notes = g_string_new(""), *history = g_string_new("");
    char **lines = g_strsplit(text, "\n", -1);
    for (guint i = 0; lines[i]; i++) {
        if (g_str_has_prefix(lines[i], "highlight=")) g_string_append_printf(notes, "• %s\n", lines[i]+10);
        if (g_str_has_prefix(lines[i], "history=")) g_string_append_printf(history, "%s\n", lines[i]+8);
    }
    gtk_label_set_text(GTK_LABEL(p->notes), newer ? notes->str : "");
    gtk_label_set_text(GTK_LABEL(p->history), history->len ? history->str : "Aucune mise à jour installée pour le moment.");
    g_string_free(notes, TRUE); g_string_free(history, TRUE); g_strfreev(lines);
    p->syncing = TRUE;
    gtk_switch_set_active(GTK_SWITCH(p->automatic), strcmp(automatic, "0") != 0);
    gtk_switch_set_active(GTK_SWITCH(p->download), !strcmp(download, "1"));
    gtk_combo_box_set_active(GTK_COMBO_BOX(p->branch), !strcmp(branch, "beta") ? 1 : 0);
    p->syncing = FALSE;
    if (ready && !p->notified) {
        const char *argv[] = {"notify-send", "Ruxen Update", "Votre mise à jour est prête. Redémarrez pour en profiter.", NULL};
        GSubprocess *notification = g_subprocess_newv(argv, G_SUBPROCESS_FLAGS_NONE, NULL);
        if (notification) g_object_unref(notification);
        p->notified = TRUE;
    }
    if (p->first_status) {
        p->first_status = FALSE;
        if (strcmp(automatic, "0") && !ready) rx_update_run(p, "check", NULL, NULL);
    } else if (newer && !ready && !strcmp(state, "idle") && !strcmp(download, "1") && !p->action_busy) {
        /* Le réglage automatise seulement le téléchargement ; l’installation
         * et le redémarrage restent des actions explicites. */
        rx_update_run(p, "download-auto", NULL, NULL);
    }
    g_free(current); g_free(available); g_free(state); g_free(title); g_free(checked);
    g_free(size); g_free(error); g_free(pending); g_free(progress); g_free(automatic);
    g_free(download); g_free(branch);
}
static void rx_update_done(GObject *source, GAsyncResult *result, gpointer data) {
    RxUpdateCall *call = data; RxUpdatePage *p = call->page;
    char *out = NULL, *err = NULL; GError *error = NULL;
    gboolean ok = g_subprocess_communicate_utf8_finish(G_SUBPROCESS(source), result, &out, &err, &error);
    if (ok) ok = g_subprocess_get_successful(G_SUBPROCESS(source));
    if (!strcmp(call->verb, "status")) p->status_busy = FALSE; else if (strcmp(call->verb, "cancel")) p->action_busy = FALSE;
    if (ok && !strcmp(call->verb, "download")) rx_update_run(p, "apply", NULL, NULL);
    if (p->alive) {
        if (!ok) {
            gtk_label_set_text(GTK_LABEL(p->error), "L’opération n’a pas abouti. Réessayez.");
            gtk_label_set_text(GTK_LABEL(p->details), error ? error->message : err && *err ? err : "Aucun détail disponible.");
        }
        else if (!strcmp(call->verb, "status")) rx_update_status(p, out ? out : "");
        else if (g_str_has_prefix(call->verb, "apps-")) gtk_label_set_text(GTK_LABEL(p->apps), out && *out ? out : "Vos applications sont à jour.");
        if (strcmp(call->verb, "status")) rx_update_run(p, "status", NULL, NULL);
    }
    g_clear_error(&error); g_free(out); g_free(err); g_free(call->verb);
    rx_update_unref(p); g_free(call);
}
static void rx_update_run(RxUpdatePage *p, const char *verb, const char *arg, const char *value) {
    gboolean status = !strcmp(verb, "status");
    if ((!p->alive && strcmp(verb, "apply")) || (status ? p->status_busy : p->action_busy && strcmp(verb, "cancel"))) return;
    const char *actual = !strcmp(verb, "download-auto") ? "download" : verb;
    const char *argv[] = {"/usr/bin/ruxen-admin", "update", actual, arg, value, NULL};
    GError *error = NULL;
    GSubprocess *proc = g_subprocess_newv(argv, G_SUBPROCESS_FLAGS_STDOUT_PIPE | G_SUBPROCESS_FLAGS_STDERR_PIPE, &error);
    if (!proc) {
        if (p->alive) {
            gtk_label_set_text(GTK_LABEL(p->error), "L’opération n’a pas pu démarrer.");
            gtk_label_set_text(GTK_LABEL(p->details), error->message);
        }
        g_clear_error(&error); return;
    }
    if (status) p->status_busy = TRUE; else if (strcmp(verb, "cancel")) p->action_busy = TRUE;
    RxUpdateCall *call = g_new0(RxUpdateCall, 1); call->page = rx_update_ref(p); call->verb = g_strdup(verb);
    g_subprocess_communicate_utf8_async(proc, NULL, status ? p->cancel : NULL, rx_update_done, call); g_object_unref(proc);
}
static gboolean rx_update_tick(gpointer data) {
    RxUpdatePage *p = data; rx_update_run(p, "status", NULL, NULL); return G_SOURCE_CONTINUE;
}
static void rx_update_destroy(GtkWidget *widget, gpointer data) {
    (void)widget; RxUpdatePage *p = data; p->alive = FALSE;
    if (p->timer) g_source_remove(p->timer);
    g_cancellable_cancel(p->cancel);
}
static void rx_update_rollback_response(GtkDialog *dialog, gint response, gpointer data) {
    RxUpdatePage *p = data;
    if (response == GTK_RESPONSE_ACCEPT && p->alive) rx_update_run(p, "rollback", NULL, NULL);
    gtk_widget_destroy(GTK_WIDGET(dialog));
}
static void rx_update_clicked(GtkButton *button_widget, gpointer data) {
    RxUpdatePage *p = data;
    const char *verb = g_object_get_data(G_OBJECT(button_widget), "rx-update-verb");
    const char *arg = g_object_get_data(G_OBJECT(button_widget), "rx-update-arg");
    if (!strcmp(verb, "rollback")) {
        GtkWidget *dialog = gtk_message_dialog_new(NULL, GTK_DIALOG_MODAL, GTK_MESSAGE_QUESTION,
            GTK_BUTTONS_NONE, "Revenir à la version précédente ?");
        gtk_message_dialog_format_secondary_text(GTK_MESSAGE_DIALOG(dialog), "Vos fichiers personnels seront conservés. Un redémarrage sera nécessaire.");
        gtk_dialog_add_buttons(GTK_DIALOG(dialog), "Annuler", GTK_RESPONSE_CANCEL, "Préparer le retour", GTK_RESPONSE_ACCEPT, NULL);
        g_object_set_data_full(G_OBJECT(dialog), "rx-page", rx_update_ref(p), (GDestroyNotify)rx_update_unref);
        g_signal_connect(dialog, "response", G_CALLBACK(rx_update_rollback_response), p);
        gtk_widget_show(dialog);
        return;
    }
    rx_update_run(p, verb, arg, NULL);
}
static GtkWidget *rx_update_button(RxUpdatePage *p, GtkWidget *parent, const char *text, const char *verb, const char *arg) {
    GtkWidget *b = gtk_button_new_with_label(text);
    g_object_set_data_full(G_OBJECT(b), "rx-update-verb", g_strdup(verb), g_free);
    g_object_set_data_full(G_OBJECT(b), "rx-update-arg", g_strdup(arg), g_free);
    g_signal_connect(b, "clicked", G_CALLBACK(rx_update_clicked), p);
    gtk_box_pack_start(GTK_BOX(parent), b, FALSE, FALSE, 0); return b;
}
static void rx_update_switch(GObject *widget, GParamSpec *spec, gpointer data) {
    (void)spec; RxUpdatePage *p = data; if (p->syncing) return;
    const char *key = GTK_WIDGET(widget) == p->automatic ? "auto-check" : "auto-download";
    rx_update_run(p, "preferences", key, gtk_switch_get_active(GTK_SWITCH(widget)) ? "1" : "0");
}
static void rx_update_branch(GtkComboBox *widget, gpointer data) {
    RxUpdatePage *p = data; if (!p->syncing) rx_update_run(p, "preferences", "branch", gtk_combo_box_get_active(widget) == 1 ? "beta" : "stable");
}
static gboolean update_settings_page(const char *page, GtkWidget *body) {
    if (strcmp(page, "Mise à jour") && strcmp(page, "Mises à jour")) return FALSE;
    RxUpdatePage *p = g_new0(RxUpdatePage, 1); p->refs = 1; p->alive = TRUE; p->first_status = TRUE;
    p->cancel = g_cancellable_new();
    GtkWidget *card = box(TRUE, 12); gtk_style_context_add_class(gtk_widget_get_style_context(card), "group");
    gtk_box_pack_start(GTK_BOX(body), card, FALSE, FALSE, 0);
    p->title = label("Recherche de l’état de Ruxen…", "section-title");
    p->detail = label("", "muted"); p->notes = label("", NULL); p->error = label("", "muted");
    GtkWidget *labels[] = {p->title, p->detail, p->notes, p->error};
    for (guint i = 0; i < G_N_ELEMENTS(labels); i++) {
        gtk_label_set_line_wrap(GTK_LABEL(labels[i]), TRUE);
        gtk_box_pack_start(GTK_BOX(card), labels[i], FALSE, FALSE, 0);
    }
    GtkWidget *details = gtk_expander_new("Détails"); p->details = label("", "muted");
    gtk_label_set_line_wrap(GTK_LABEL(p->details), TRUE); gtk_label_set_selectable(GTK_LABEL(p->details), TRUE);
    gtk_container_add(GTK_CONTAINER(details), p->details);
    gtk_box_pack_start(GTK_BOX(card), details, FALSE, FALSE, 0);
    p->progress = gtk_progress_bar_new(); gtk_progress_bar_set_show_text(GTK_PROGRESS_BAR(p->progress), TRUE);
    gtk_box_pack_start(GTK_BOX(card), p->progress, FALSE, FALSE, 0);
    rx_update_button(p, card, "Rechercher des mises à jour", "check", NULL);
    p->install = rx_update_button(p, card, "Télécharger et installer", "download", NULL);
    gtk_style_context_add_class(gtk_widget_get_style_context(p->install), "suggested-action");
    p->now = rx_update_button(p, card, "Redémarrer maintenant", "reboot", "now");
    p->tonight = rx_update_button(p, card, "Ce soir", "reboot", "tonight");
    rx_update_button(p, card, "Annuler", "cancel", NULL);
    p->automatic = gtk_switch_new(); p->download = gtk_switch_new();
    setting_row(body, "Rechercher automatiquement", "À l’ouverture de cette page", p->automatic);
    setting_row(body, "Télécharger automatiquement", "L’installation reste à votre initiative", p->download);
    p->branch = gtk_combo_box_text_new();
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(p->branch), "Stable");
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(p->branch), "Bêta");
    setting_row(body, "Canal", "La version Bêta permet d’essayer les nouveautés en avance", p->branch);
    g_signal_connect(p->automatic, "notify::active", G_CALLBACK(rx_update_switch), p);
    g_signal_connect(p->download, "notify::active", G_CALLBACK(rx_update_switch), p);
    g_signal_connect(p->branch, "changed", G_CALLBACK(rx_update_branch), p);
    GtkWidget *history = gtk_expander_new("Historique des mises à jour"); p->history = label("", "muted");
    gtk_label_set_line_wrap(GTK_LABEL(p->history), TRUE); gtk_container_add(GTK_CONTAINER(history), p->history);
    gtk_box_pack_start(GTK_BOX(body), history, FALSE, FALSE, 0);
    rx_update_button(p, body, "Revenir à la version précédente", "rollback", NULL);
    p->apps = label("Les applications possèdent leurs propres mises à jour.", "muted");
    gtk_label_set_line_wrap(GTK_LABEL(p->apps), TRUE); gtk_box_pack_start(GTK_BOX(body), p->apps, FALSE, FALSE, 0);
    rx_update_button(p, body, "Rechercher les mises à jour des applications", "apps-check", NULL);
    rx_update_button(p, body, "Mettre à jour les applications", "apps-update", NULL);
    g_object_set_data_full(G_OBJECT(body), "rx-update-page", p, (GDestroyNotify)rx_update_unref);
    g_signal_connect(body, "destroy", G_CALLBACK(rx_update_destroy), p);
    p->timer = g_timeout_add_seconds(1, rx_update_tick, p);
    gtk_widget_show_all(body); gtk_widget_hide(p->now); gtk_widget_hide(p->tonight);
    rx_update_run(p, "status", NULL, NULL); return TRUE;
}
#endif
