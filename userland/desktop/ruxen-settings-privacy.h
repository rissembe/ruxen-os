/* Ruxen OS — Paramètres > Confidentialité.
 * Interrupteurs globaux (caméra, micro, localisation), applications qui les
 * utilisent en ce moment, et autorisations des applications Flatpak.
 * Moteur : /etc/ruxen-privacy, appelé par « ruxen-admin privacy … ».
 * Tout est asynchrone : aucune commande ne bloque l'interface. */

typedef struct {
  GtkWidget *widget;
  char *key;
} PrivacyCtx;

static void privacy_ctx_free(gpointer p) {
  PrivacyCtx *c = p;
  if (c->widget) g_object_unref(c->widget);
  g_free(c->key);
  g_free(c);
}

/* Lance ruxen-admin privacy … ; rappelle cb(sortie, ctx) dans le fil GTK. */
typedef void (*PrivacyDone)(const char *out, PrivacyCtx *ctx);
typedef struct { PrivacyDone cb; PrivacyCtx *ctx; } PrivacyCall;
static void privacy_call_done(GObject *src, GAsyncResult *res, gpointer data) {
  PrivacyCall *call = data;
  char *out = NULL;
  g_subprocess_communicate_utf8_finish(G_SUBPROCESS(src), res, &out, NULL, NULL);
  if (call->cb) call->cb(out ? out : "", call->ctx);
  privacy_ctx_free(call->ctx);
  g_free(out);
  g_free(call);
}
static void privacy_run(const char *const *args, PrivacyDone cb, PrivacyCtx *ctx) {
  const char *argv[10] = {"/usr/bin/ruxen-admin", "privacy"};
  int n = 2;
  for (int i = 0; args[i] && n < 9; i++) argv[n++] = args[i];
  argv[n] = NULL;
  GError *e = NULL;
  GSubprocess *p = g_subprocess_newv(argv, G_SUBPROCESS_FLAGS_STDOUT_PIPE | G_SUBPROCESS_FLAGS_STDERR_SILENCE, &e);
  PrivacyCall *call = g_new0(PrivacyCall, 1);
  call->cb = cb;
  call->ctx = ctx ? ctx : g_new0(PrivacyCtx, 1);
  if (!p) {
    g_clear_error(&e);
    if (cb) cb("", call->ctx);
    privacy_ctx_free(call->ctx);
    g_free(call);
    return;
  }
  g_subprocess_communicate_utf8_async(p, NULL, NULL, privacy_call_done, call);
  g_object_unref(p);
}
/* Lit « clé=0|1 » dans la sortie ; une clé absente vaut « autorisé ». */
static gboolean privacy_kv_on(const char *out, const char *key) {
  size_t n = strlen(key);
  for (const char *l = out; l && *l; l = strchr(l, '\n') ? strchr(l, '\n') + 1 : NULL)
    if (!strncmp(l, key, n) && l[n] == '=') return l[n + 1] != '0';
  return TRUE;
}

/* ---- Interrupteurs globaux ---- */
static void privacy_switch_state(const char *out, PrivacyCtx *c) {
  if (!c->widget) return;
  g_object_set_data(G_OBJECT(c->widget), "loading", GINT_TO_POINTER(1));
  gtk_switch_set_active(GTK_SWITCH(c->widget), privacy_kv_on(out, c->key));
  g_object_set_data(G_OBJECT(c->widget), "loading", NULL);
  gtk_widget_set_sensitive(c->widget, TRUE);
}
static void privacy_global_toggled(GObject *sw, GParamSpec *ps, gpointer key) {
  (void)ps;
  if (g_object_get_data(sw, "loading")) return;
  const char *args[] = {key, gtk_switch_get_active(GTK_SWITCH(sw)) ? "on" : "off", NULL};
  privacy_run(args, NULL, NULL);
}

/* ---- Utilisation en cours ---- */
static void privacy_in_use_done(const char *out, PrivacyCtx *c) {
  if (!c->widget) return;
  GList *kids = gtk_container_get_children(GTK_CONTAINER(c->widget));
  for (GList *k = kids; k; k = k->next) gtk_widget_destroy(k->data);
  g_list_free(kids);
  int count = 0;
  char **lines = g_strsplit(out, "\n", -1);
  for (char **l = lines; *l; l++) {
    char **f = g_strsplit(*l, "\t", 3);
    if (g_strv_length(f) == 3) {
      gboolean cam = !strcmp(f[0], "camera");
      char *t = g_strdup_printf("%s utilise %s", f[2], cam ? "la caméra" : "le micro");
      GtkWidget *row = box(0, 10);
      gtk_style_context_add_class(gtk_widget_get_style_context(row), "group-row");
      gtk_box_pack_start(GTK_BOX(row), gtk_image_new_from_icon_name(cam ? "camera-web-symbolic" : "audio-input-microphone-symbolic", GTK_ICON_SIZE_BUTTON), FALSE, FALSE, 0);
      gtk_box_pack_start(GTK_BOX(row), label(t, NULL), FALSE, FALSE, 0);
      gtk_box_pack_start(GTK_BOX(c->widget), row, FALSE, FALSE, 0);
      g_free(t);
      count++;
    }
    g_strfreev(f);
  }
  g_strfreev(lines);
  if (!count) {
    GtkWidget *row = box(0, 10);
    gtk_style_context_add_class(gtk_widget_get_style_context(row), "group-row");
    gtk_box_pack_start(GTK_BOX(row), label("Aucune application n’utilise la caméra ou le micro en ce moment.", "muted"), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(c->widget), row, FALSE, FALSE, 0);
  }
  gtk_widget_show_all(c->widget);
}
static gboolean privacy_in_use_tick(gpointer w) {
  if (!gtk_widget_get_parent(w)) return G_SOURCE_REMOVE; /* page fermée */
  if (!gtk_widget_get_mapped(w)) return G_SOURCE_CONTINUE;
  PrivacyCtx *c = g_new0(PrivacyCtx, 1);
  c->widget = g_object_ref(w);
  const char *args[] = {"in-use", NULL};
  privacy_run(args, privacy_in_use_done, c);
  return G_SOURCE_CONTINUE;
}

/* ---- Autorisations par application (Flatpak) ---- */
static const char *privacy_perms[][3] = {
  {"camera", "Caméra", "camera-web-symbolic"},
  {"microphone", "Micro", "audio-input-microphone-symbolic"},
  {"files", "Vos fichiers", "folder-symbolic"},
  {"network", "Internet", "network-wireless-symbolic"},
  {"notifications", "Notifications", "preferences-system-notifications-symbolic"},
};
static void privacy_app_perm_toggled(GObject *sw, GParamSpec *ps, gpointer perm) {
  (void)ps;
  if (g_object_get_data(sw, "loading")) return;
  const char *app = g_object_get_data(sw, "app");
  const char *args[] = {"flatpak-set", app, perm, gtk_switch_get_active(GTK_SWITCH(sw)) ? "on" : "off", NULL};
  privacy_run(args, NULL, NULL);
}
/* Interrupteurs d'une application, rangés dans l'ordre de privacy_perms. */
static void privacy_app_state(const char *out, PrivacyCtx *c) {
  if (!c->widget) return;
  GPtrArray *sws = g_object_get_data(G_OBJECT(c->widget), "switches");
  for (guint i = 0; sws && i < sws->len; i++) {
    GtkWidget *sw = g_ptr_array_index(sws, i);
    g_object_set_data(G_OBJECT(sw), "loading", GINT_TO_POINTER(1));
    gtk_switch_set_active(GTK_SWITCH(sw), privacy_kv_on(out, privacy_perms[i][0]));
    g_object_set_data(G_OBJECT(sw), "loading", NULL);
    gtk_widget_set_sensitive(sw, TRUE);
  }
}
static void privacy_apps_done(GObject *src, GAsyncResult *res, gpointer data) {
  GtkWidget *list = data;
  char *out = NULL;
  g_subprocess_communicate_utf8_finish(G_SUBPROCESS(src), res, &out, NULL, NULL);
  int count = 0;
  char **lines = g_strsplit(out ? out : "", "\n", -1);
  for (char **l = lines; *l && count < 60; l++) {
    char **f = g_strsplit(*l, "\t", 2);
    if (f[0] && *f[0] && strchr(f[0], '.')) {
      const char *name = f[1] && *f[1] ? f[1] : f[0];
      GtkWidget *exp = gtk_expander_new(name), *switches = box(0, 14);
      gtk_style_context_add_class(gtk_widget_get_style_context(exp), "group-row");
      GPtrArray *sws = g_ptr_array_new();
      for (guint i = 0; i < G_N_ELEMENTS(privacy_perms); i++) {
        GtkWidget *cell = box(0, 6), *sw = gtk_switch_new();
        gtk_widget_set_sensitive(sw, FALSE);
        g_object_set_data_full(G_OBJECT(sw), "app", g_strdup(f[0]), g_free);
        g_signal_connect(sw, "notify::active", G_CALLBACK(privacy_app_perm_toggled), (gpointer)privacy_perms[i][0]);
        gtk_box_pack_start(GTK_BOX(cell), gtk_image_new_from_icon_name(privacy_perms[i][2], GTK_ICON_SIZE_BUTTON), FALSE, FALSE, 0);
        gtk_box_pack_start(GTK_BOX(cell), label(privacy_perms[i][1], NULL), FALSE, FALSE, 0);
        gtk_box_pack_start(GTK_BOX(cell), sw, FALSE, FALSE, 0);
        gtk_box_pack_start(GTK_BOX(switches), cell, FALSE, FALSE, 0);
        g_ptr_array_add(sws, sw);
      }
      g_object_set_data_full(G_OBJECT(exp), "switches", sws, (GDestroyNotify)g_ptr_array_unref);
      gtk_widget_set_margin_top(switches, 10);
      gtk_widget_set_margin_bottom(switches, 6);
      gtk_container_add(GTK_CONTAINER(exp), switches);
      gtk_box_pack_start(GTK_BOX(list), exp, FALSE, FALSE, 0);
      PrivacyCtx *c = g_new0(PrivacyCtx, 1);
      c->widget = g_object_ref(exp);
      const char *args[] = {"flatpak-list", f[0], NULL};
      privacy_run(args, privacy_app_state, c);
      count++;
    }
    g_strfreev(f);
  }
  g_strfreev(lines);
  if (!count) {
    GtkWidget *row = box(0, 10);
    gtk_style_context_add_class(gtk_widget_get_style_context(row), "group-row");
    gtk_box_pack_start(GTK_BOX(row), label("Aucune application de la Boutique n’est installée pour l’instant.", "muted"), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(list), row, FALSE, FALSE, 0);
  }
  gtk_widget_show_all(list);
  g_free(out);
  g_object_unref(list);
}

static gboolean privacy_settings_page(const char *page, GtkWidget *body) {
  if (strcmp(page, "Confidentialité")) return FALSE;
  gtk_box_pack_start(GTK_BOX(body),
                     label("Choisissez ce que les applications peuvent utiliser. Quand un accès est coupé ici, "
                           "aucune application ne peut s’en servir, même si elle l’a déjà demandé.", "muted"),
                     FALSE, FALSE, 0);
  GtkWidget *g = settings_group(body, "Accès du système");
  const char *keys[] = {"camera", "microphone", "location"},
             *titles[] = {"Caméra", "Micro", "Localisation"},
             *subs[] = {"Visioconférences, application Caméra, sites Web.",
                        "Appels, dictée, enregistrements.",
                        "Cartes, météo et sites qui demandent votre position."};
  for (int i = 0; i < 3; i++) {
    GtkWidget *sw = gtk_switch_new();
    gtk_widget_set_sensitive(sw, FALSE);
    gtk_widget_set_valign(sw, GTK_ALIGN_CENTER);
    g_signal_connect(sw, "notify::active", G_CALLBACK(privacy_global_toggled), (gpointer)keys[i]);
    setting_row(g, titles[i], subs[i], sw);
    PrivacyCtx *c = g_new0(PrivacyCtx, 1);
    c->widget = g_object_ref(sw);
    c->key = g_strdup(keys[i]);
    const char *args[] = {"status", NULL};
    privacy_run(args, privacy_switch_state, c);
  }
  gtk_box_pack_start(GTK_BOX(body), label("En ce moment", "section-title"), FALSE, FALSE, 0);
  GtkWidget *in_use = box(1, 0);
  gtk_style_context_add_class(gtk_widget_get_style_context(in_use), "group");
  gtk_box_pack_start(GTK_BOX(body), in_use, FALSE, FALSE, 0);
  privacy_in_use_tick(in_use);
  g_timeout_add_seconds_full(G_PRIORITY_DEFAULT, 3, privacy_in_use_tick, g_object_ref(in_use), g_object_unref);

  gtk_box_pack_start(GTK_BOX(body), label("Autorisations des applications", "section-title"), FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(body),
                     label("Applications installées depuis la Boutique. Dépliez une application pour choisir ce qu’elle peut utiliser.", "muted"),
                     FALSE, FALSE, 0);
  GtkWidget *apps = box(1, 0);
  gtk_style_context_add_class(gtk_widget_get_style_context(apps), "group");
  gtk_box_pack_start(GTK_BOX(body), apps, FALSE, FALSE, 0);
  const char *argv[] = {"/usr/bin/flatpak", "list", "--app", "--columns=application,name", NULL};
  GSubprocess *p = g_subprocess_newv(argv, G_SUBPROCESS_FLAGS_STDOUT_PIPE | G_SUBPROCESS_FLAGS_STDERR_SILENCE, NULL);
  if (p) {
    g_subprocess_communicate_utf8_async(p, NULL, NULL, privacy_apps_done, g_object_ref(apps));
    g_object_unref(p);
  }
  add_settings_card(body, "Sites Web",
                    "Le Navigateur Ruxen demande votre accord site par site pour la caméra, le micro et la position. "
                    "Gérez ces choix dans le Navigateur, menu Paramètres > Confidentialité.");
  return TRUE;
}
