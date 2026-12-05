/* Ruxen OS — pages Paramètres du réseau : Wi-Fi, Réseau, VPN, Bluetooth, Pare-feu.
   Toutes les actions passent par /usr/bin/ruxen-admin (pont à arguments validés)
   et sont lancées en asynchrone : aucune commande bloquante dans le fil GTK.
   Le mot de passe Wi-Fi transite uniquement par le stdin du processus fils. */

typedef void (*NetDoneFn)(const char *output, gint status, gpointer data);

typedef struct {
  NetDoneFn done;
  gpointer data;
} NetCmd;

/* GLib collecte la sortie jusqu'à EOF avant le rappel : pas de course
   entre les sources de lecture et la libération lors de la fin du fils. */
static void net_finished(GObject *source, GAsyncResult *res, gpointer data) {
  NetCmd *c = data;
  GSubprocess *sub = G_SUBPROCESS(source);
  GBytes *out = NULL;
  GError *error = NULL;
  gboolean ok = g_subprocess_communicate_finish(sub, res, &out, NULL, &error);
  if (c->done) {
    gsize n = 0;
    const char *raw = out ? g_bytes_get_data(out, &n) : NULL;
    char *result = raw && n ? g_utf8_make_valid(raw, n) :
                   g_strdup(error ? error->message : "");
    c->done(result, ok ? g_subprocess_get_status(sub) : -1, c->data);
    g_free(result);
  }
  g_clear_pointer(&out, g_bytes_unref);
  g_clear_error(&error);
  g_free(c);
}
static void net_run(char **argv, const char *stdin_text, NetDoneFn done,
                    gpointer data) {
  GError *error = NULL;
  GSubprocessFlags flags = G_SUBPROCESS_FLAGS_STDOUT_PIPE | G_SUBPROCESS_FLAGS_STDERR_MERGE;
  if (stdin_text) flags |= G_SUBPROCESS_FLAGS_STDIN_PIPE;
  GSubprocess *sub = g_subprocess_newv((const gchar * const *)argv, flags, &error);
  if (!sub) {
    if (done) done(error ? error->message : "Lancement impossible.", -1, data);
    g_clear_error(&error);
    return;
  }
  NetCmd *cmd = g_new(NetCmd, 1);
  cmd->done = done; cmd->data = data;
  GBytes *in = stdin_text ? g_bytes_new(stdin_text, strlen(stdin_text)) : NULL;
  g_subprocess_communicate_async(sub, in, NULL, net_finished, cmd);
  g_clear_pointer(&in, g_bytes_unref);
  g_object_unref(sub);
}

/* Valeur d'une ligne « clé=valeur » ; NULL si absente. */
static char *net_value(const char *output, const char *key) {
  size_t k = strlen(key);
  const char *p = output;
  if (!output)
    return NULL;
  while (*p) {
    const char *eol = strchr(p, '\n');
    size_t len = eol ? (size_t)(eol - p) : strlen(p);
    if (len > k + 1 && !strncmp(p, key, k) && p[k] == '=')
      return g_strndup(p + k + 1, len - k - 1);
    if (!eol)
      break;
    p = eol + 1;
  }
  return NULL;
}
static void net_set_label(GtkWidget *caption, const char *output, const char *key,
                          const char *fallback) {
  char *v = net_value(output, key);
  gtk_label_set_text(GTK_LABEL(caption), (v && *v) ? v : fallback);
  g_free(v);
}
static const char *signal_icon(int pct) {
  if (pct >= 80)
    return "network-wireless-signal-excellent-symbolic";
  if (pct >= 60)
    return "network-wireless-signal-good-symbolic";
  if (pct >= 40)
    return "network-wireless-signal-ok-symbolic";
  if (pct >= 20)
    return "network-wireless-signal-weak-symbolic";
  return "network-wireless-signal-none-symbolic";
}

/* ---- page Wi-Fi ------------------------------------------------------------ */
typedef struct {
  GtkWidget *body;
  gboolean alive;
  guint timeout;
  GtkWidget *power;
  GtkWidget *msg;
  GtkWidget *cur_box;
  GtkWidget *list_box;
} WifiPage;
static WifiPage *g_wifi_page;

typedef struct {
  char *ssid;
  char *sec;
  gboolean known;
} WifiRow;

static void wifi_refresh(WifiPage *wp);
static void wifi_eye_clicked(GtkButton *b, gpointer unused);
static void wifi_refresh_clicked(GtkButton *b, gpointer p) {
  (void)b;
  wifi_refresh(p);
}

static void wifi_connect_done(const char *output, gint status, gpointer p) {
  WifiPage *wp = p;
  if (!wp || !wp->alive)
    return;
  if (status == 0)
    gtk_label_set_text(GTK_LABEL(wp->msg), "Connexion réussie.");
  else {
    char *t = g_strdup_printf("Échec de la connexion (code %d)%s%s", status,
                              output && *output ? " : " : "",
                              output && *output ? output : "");
    gtk_label_set_text(GTK_LABEL(wp->msg), t);
    g_free(t);
  }
  wifi_refresh(wp);
}

/* Envoie wifi-connect ; le mot de passe ne passe que par stdin. */
static void wifi_connect_run(const char *ssid, const char *password,
                             WifiPage *wp) {
  char *stdin_text = g_strconcat(password ? password : "", "\n", NULL);
  char *argv[] = {"/usr/bin/ruxen-admin", "network", "wifi-connect",
                  (char *)ssid, NULL};
  net_run(argv, stdin_text, wifi_connect_done, wp);
  explicit_bzero(stdin_text, strlen(stdin_text));
  g_free(stdin_text);
}

static void wifi_join_flow(const char *ssid, const char *sec, WifiPage *wp) {
  gboolean secured = sec && strcmp(sec, "open");
  if (!secured) {
    wifi_connect_run(ssid, "", wp);
    return;
  }
  GtkWidget *d = gtk_dialog_new_with_buttons(
      "Mot de passe Wi-Fi", GTK_WINDOW(window), GTK_DIALOG_MODAL, "Annuler",
      GTK_RESPONSE_CANCEL, "Se connecter", GTK_RESPONSE_ACCEPT, NULL);
  GtkWidget *content = gtk_dialog_get_content_area(GTK_DIALOG(d));
  char *t = g_strdup_printf("Réseau « %s » (%s)", ssid, sec);
  gtk_box_pack_start(GTK_BOX(content), label(t, NULL), FALSE, FALSE, 6);
  g_free(t);
  GtkWidget *pass = gtk_entry_new();
  gtk_entry_set_visibility(GTK_ENTRY(pass), FALSE);
  gtk_entry_set_placeholder_text(GTK_ENTRY(pass), "Mot de passe du réseau");
  gtk_widget_set_hexpand(pass, TRUE);
  GtkWidget *eye = gtk_button_new();
  GtkWidget *eye_img =
      gtk_image_new_from_icon_name("view-conceal-symbolic", GTK_ICON_SIZE_MENU);
  gtk_button_set_image(GTK_BUTTON(eye), eye_img);
  g_object_set_data(G_OBJECT(eye), "pass", pass);
  g_object_set_data(G_OBJECT(eye), "img", eye_img);
  g_signal_connect(eye, "clicked", G_CALLBACK(wifi_eye_clicked), NULL);
  GtkWidget *prow = box(0, 6);
  gtk_box_pack_start(GTK_BOX(prow), pass, TRUE, TRUE, 0);
  gtk_box_pack_start(GTK_BOX(prow), eye, FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(content), prow, FALSE, FALSE, 6);
  g_object_set_data(G_OBJECT(d), "pass", pass);
  gtk_widget_show_all(d);
  if (gtk_dialog_run(GTK_DIALOG(d)) == GTK_RESPONSE_ACCEPT) {
    const char *pw = gtk_entry_get_text(GTK_ENTRY(pass));
    wifi_connect_run(ssid, pw, wp);
  }
  gtk_widget_destroy(d);
}

static void wifi_eye_clicked(GtkButton *b, gpointer unused) {
  (void)unused;
  GtkEntry *pass = GTK_ENTRY(g_object_get_data(G_OBJECT(b), "pass"));
  GtkImage *img = GTK_IMAGE(g_object_get_data(G_OBJECT(b), "img"));
  gboolean visible = !gtk_entry_get_visibility(pass);
  gtk_entry_set_visibility(pass, visible);
  gtk_image_set_from_icon_name(img,
                               visible ? "view-reveal-symbolic"
                                       : "view-conceal-symbolic",
                               GTK_ICON_SIZE_MENU);
}

static void wifi_row_clicked(GtkButton *b, gpointer p) {
  (void)b;
  WifiRow *r = p;
  wifi_join_flow(r->ssid, r->sec, g_wifi_page);
}
static void net_gfree(gpointer data, GClosure *closure) {
  (void)closure;
  g_free(data);
}
static void wifi_row_free(gpointer p, GClosure *closure) {
  (void)closure;
  WifiRow *r = p;
  g_free(r->ssid);
  g_free(r->sec);
  g_free(r);
}

static void wifi_forget_done(const char *output, gint status, gpointer p) {
  (void)output;
  (void)status;
  (void)p;
  if (g_wifi_page && g_wifi_page->alive)
    wifi_refresh(g_wifi_page);
}
static void wifi_forget_clicked(GtkButton *b, gpointer ssid) {
  (void)b;
  char *argv[] = {"/usr/bin/ruxen-admin", "network", "wifi-forget",
                  (char *)ssid, NULL};
  net_run(argv, NULL, wifi_forget_done, NULL);
}

static const char *wifi_scan_empty_text(const char *output, gint status) {
  char *reason = net_value(output, "scan_error");
  const char *message = status ? "La recherche Wi-Fi a échoué." : "Aucun autre réseau à portée.";
  if (!g_strcmp0(reason, "no-adapter")) message = "Aucun adaptateur Wi-Fi utilisable n’a été détecté.";
  else if (!g_strcmp0(reason, "hardware-blocked")) message = "Le Wi-Fi est bloqué par l’interrupteur sans fil du PC.";
  else if (!g_strcmp0(reason, "off")) message = "Le Wi-Fi est désactivé.";
  else if (!g_strcmp0(reason, "driver-unavailable")) message = "L’adaptateur est détecté, mais il n’a pas pu démarrer.";
  g_free(reason);
  return message;
}
static void wifi_list_done(const char *output, gint status, gpointer p) {
  WifiPage *wp = p;
  if (!wp || !wp->alive)
    return;
  (void)status;
  GList *children = gtk_container_get_children(GTK_CONTAINER(wp->list_box));
  for (GList *it = children; it; it = it->next)
    gtk_widget_destroy(GTK_WIDGET(it->data));
  g_list_free(children);
  int rows = 0;
  if (output) {
    char **lines = g_strsplit(output, "\n", -1);
    for (int i = 0; lines[i]; i++) {
      char **f = g_strsplit(lines[i], "\t", 5);
      if (f[0] && *f[0] && f[1] && f[2] && f[3] && f[4] && strcmp(f[3], "1")) {
        WifiRow *r = g_new0(WifiRow, 1);
        r->ssid = g_strdup(f[0]);
        r->sec = g_strdup(f[2]);
        r->known = !strcmp(f[4], "1");
        GtkWidget *row = gtk_button_new();
        GtkWidget *hb = box(0, 10);
        GtkWidget *ic = gtk_image_new_from_icon_name(signal_icon(atoi(f[1])),
                                                     GTK_ICON_SIZE_MENU);
        gtk_box_pack_start(GTK_BOX(hb), ic, FALSE, FALSE, 0);
        GtkWidget *nm = label(f[0], NULL);
        gtk_label_set_xalign(GTK_LABEL(nm), 0);
        gtk_widget_set_hexpand(nm, TRUE);
        gtk_box_pack_start(GTK_BOX(hb), nm, TRUE, TRUE, 0);
        if (strcmp(f[2], "open")) {
          GtkWidget *lock = gtk_image_new_from_icon_name(
              "changes-prevent-symbolic", GTK_ICON_SIZE_MENU);
          gtk_box_pack_start(GTK_BOX(hb), lock, FALSE, FALSE, 0);
        }
        if (r->known) {
          GtkWidget *check =
              gtk_image_new_from_icon_name("object-select-symbolic",
                                           GTK_ICON_SIZE_MENU);
          gtk_box_pack_start(GTK_BOX(hb), check, FALSE, FALSE, 0);
        }
        gtk_container_add(GTK_CONTAINER(row), hb);
        g_signal_connect_data(row, "clicked", G_CALLBACK(wifi_row_clicked), r,
                              (GClosureNotify)wifi_row_free, 0);
        gtk_box_pack_start(GTK_BOX(wp->list_box), row, FALSE, FALSE, 0);
        rows++;
      }
      g_strfreev(f);
    }
    g_strfreev(lines);
  }
  if (!rows) {
    GtkWidget *empty = label(wifi_scan_empty_text(output, status), "muted");
    gtk_label_set_line_wrap(GTK_LABEL(empty), TRUE);
    gtk_box_pack_start(GTK_BOX(wp->list_box), empty, FALSE, FALSE, 6);
  }
  gtk_widget_show_all(wp->list_box);
}

static void wifi_status_done(const char *output, gint status, gpointer p) {
  WifiPage *wp = p;
  if (!wp || !wp->alive)
    return;
  (void)status;
  char *wif = net_value(output, "wifi");
  if (wif)
    gtk_switch_set_active(GTK_SWITCH(wp->power), strcmp(wif, "off") != 0);
  g_free(wif);
  GList *children = gtk_container_get_children(GTK_CONTAINER(wp->cur_box));
  for (GList *it = children; it; it = it->next)
    gtk_widget_destroy(GTK_WIDGET(it->data));
  g_list_free(children);
  char *iface = net_value(output, "wifi_iface");
  char *ssid = net_value(output, "ssid");
  char *ip = net_value(output, "ip");
  char *sec = net_value(output, "security");
  if (!iface || !*iface) {
    gtk_box_pack_start(GTK_BOX(wp->cur_box),
                       label("Aucun adaptateur Wi-Fi", "section-title"), FALSE,
                       FALSE, 0);
    gtk_box_pack_start(GTK_BOX(wp->cur_box),
                       label("Aucune carte Wi-Fi n’est détectée. Dans une machine "
                             "virtuelle, la connexion de l’hôte est partagée par "
                             "Ethernet virtuel (voir la page Réseau).",
                             "muted"),
                       FALSE, FALSE, 0);
  } else if (!ssid || !*ssid) {
    gtk_box_pack_start(GTK_BOX(wp->cur_box),
                       label("Wi-Fi activé, non connecté", "section-title"),
                       FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(wp->cur_box),
                       label("Choisissez un réseau dans la liste ci-dessous.",
                             "muted"),
                       FALSE, FALSE, 0);
  } else {
    char *t = g_strdup_printf("Connecté à « %s »", ssid);
    gtk_box_pack_start(GTK_BOX(wp->cur_box), label(t, "section-title"), FALSE,
                       FALSE, 0);
    g_free(t);
    char *d = g_strdup_printf("Sécurité : %s · Adresse IP : %s",
                              (sec && *sec) ? sec : "—", (ip && *ip) ? ip : "—");
    gtk_box_pack_start(GTK_BOX(wp->cur_box), label(d, "muted"), FALSE, FALSE,
                       0);
    g_free(d);
    GtkWidget *forget = button("Oublier ce réseau", NULL);
    g_signal_connect_data(forget, "clicked", G_CALLBACK(wifi_forget_clicked),
                          g_strdup(ssid), net_gfree, 0);
    gtk_box_pack_start(GTK_BOX(wp->cur_box), forget, FALSE, FALSE, 0);
  }
  g_free(iface);
  g_free(ssid);
  g_free(ip);
  g_free(sec);
  gtk_widget_show_all(wp->cur_box);
}

static void wifi_refresh(WifiPage *wp) {
  if (!wp || !wp->alive)
    return;
  char *a1[] = {"/usr/bin/ruxen-admin", "network", "status", NULL};
  char *a2[] = {"/usr/bin/ruxen-admin", "network", "wifi-list", NULL};
  net_run(a1, NULL, wifi_status_done, wp);
  net_run(a2, NULL, wifi_list_done, wp);
}

static gboolean wifi_tick(gpointer p) {
  WifiPage *wp = p;
  if (!wp->alive)
    return G_SOURCE_REMOVE;
  wifi_refresh(wp);
  return G_SOURCE_CONTINUE;
}
static void wifi_page_destroyed(GtkWidget *w, gpointer p) {
  (void)w;
  WifiPage *wp = p;
  wp->alive = FALSE;
  if (g_wifi_page == wp)
    g_wifi_page = NULL;
}
static void wifi_power_toggled(GtkSwitch *sw, GParamSpec *ps, gpointer p) {
  (void)ps;
  WifiPage *wp = p;
  char *argv[] = {"/usr/bin/ruxen-admin", "network", "wifi-power",
                  gtk_switch_get_active(sw) ? (char *)"on" : (char *)"off", NULL};
  net_run(argv, NULL, NULL, NULL);
  if (wp && wp->alive)
    wifi_refresh(wp);
}
static void wifi_other_dialog(GtkButton *b, gpointer p) {
  (void)b;
  WifiPage *wp = p;
  GtkWidget *d = gtk_dialog_new_with_buttons(
      "Autre réseau…", GTK_WINDOW(window), GTK_DIALOG_MODAL, "Annuler",
      GTK_RESPONSE_CANCEL, "Se connecter", GTK_RESPONSE_ACCEPT, NULL);
  GtkWidget *content = gtk_dialog_get_content_area(GTK_DIALOG(d));
  GtkWidget *ssid_e = gtk_entry_new();
  gtk_entry_set_placeholder_text(GTK_ENTRY(ssid_e),
                                 "Nom du réseau (SSID), même masqué");
  GtkWidget *pass_e = gtk_entry_new();
  gtk_entry_set_visibility(GTK_ENTRY(pass_e), FALSE);
  gtk_entry_set_placeholder_text(GTK_ENTRY(pass_e), "Mot de passe (vide si ouvert)");
  gtk_box_pack_start(GTK_BOX(content), ssid_e, FALSE, FALSE, 6);
  gtk_box_pack_start(GTK_BOX(content), pass_e, FALSE, FALSE, 6);
  g_object_set_data(G_OBJECT(d), "ssid", ssid_e);
  g_object_set_data(G_OBJECT(d), "pass", pass_e);
  gtk_widget_show_all(d);
  if (gtk_dialog_run(GTK_DIALOG(d)) == GTK_RESPONSE_ACCEPT) {
    const char *ssid = gtk_entry_get_text(GTK_ENTRY(ssid_e));
    const char *pw = gtk_entry_get_text(GTK_ENTRY(pass_e));
    if (ssid && *ssid)
      wifi_connect_run(ssid, pw, wp);
  }
  gtk_widget_destroy(d);
}
static void wifi_page(GtkWidget *body) {
  WifiPage *wp = g_new0(WifiPage, 1);
  wp->body = body;
  wp->alive = TRUE;
  g_wifi_page = wp;
  GtkWidget *g = settings_group(body, NULL);
  wp->power = gtk_switch_new();
  setting_row(g, "Wi-Fi", "Active ou désactive la carte Wi-Fi.", wp->power);
  g_signal_connect(wp->power, "notify::active", G_CALLBACK(wifi_power_toggled),
                   wp);
  wp->msg = label("Actualisation…", "muted");
  gtk_box_pack_start(GTK_BOX(body), wp->msg, FALSE, FALSE, 0);
  wp->cur_box = box(1, 6);
  gtk_style_context_add_class(gtk_widget_get_style_context(wp->cur_box), "card");
  gtk_box_pack_start(GTK_BOX(body), wp->cur_box, FALSE, FALSE, 0);
  wp->list_box = settings_group(body, "Autres réseaux");
  GtkWidget *actions = box(0, 8);
  GtkWidget *refresh = button("Actualiser", NULL);
  GtkWidget *other = button("Autre réseau…", NULL);
  g_signal_connect(refresh, "clicked", G_CALLBACK(wifi_refresh_clicked), wp);
  g_signal_connect(other, "clicked", G_CALLBACK(wifi_other_dialog), wp);
  gtk_box_pack_start(GTK_BOX(actions), refresh, FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(actions), other, FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(body), actions, FALSE, FALSE, 0);
  wifi_refresh(wp);
  wp->timeout = g_timeout_add_seconds(10, wifi_tick, wp);
  g_signal_connect(body, "destroy", G_CALLBACK(wifi_page_destroyed), wp);
}

/* ---- page Réseau (Ethernet, DNS, proxy, état) ------------------------------- */
typedef struct {
  gboolean alive;
  GtkWidget *iface_v, *type_v, *ip_v, *gw_v, *dns_v, *net_v;
} NetStateLabels;
static void net_state_done(const char *output, gint status, gpointer p) {
  NetStateLabels *ls = p;
  (void)status;
  if (!ls || !ls->alive)
    return;
  net_set_label(ls->iface_v, output, "iface", "—");
  net_set_label(ls->type_v, output, "type", "—");
  net_set_label(ls->ip_v, output, "ip", "—");
  net_set_label(ls->gw_v, output, "gateway", "—");
  net_set_label(ls->dns_v, output, "dns", "—");
  char *inet = net_value(output, "internet");
  gtk_label_set_text(GTK_LABEL(ls->net_v),
                     inet && !strcmp(inet, "1") ? "Oui (HTTPS vérifié)" : "Non");
  g_free(inet);
}
static void net_state_run(NetStateLabels *ls) {
  char *argv[] = {"/usr/bin/ruxen-admin", "network", "status", NULL};
  net_run(argv, NULL, net_state_done, ls);
}
static void net_refresh_clicked(GtkButton *b, gpointer p) {
  (void)b;
  net_state_run(p);
}
static void net_page_destroyed(GtkWidget *w, gpointer p) {
  (void)w;
  ((NetStateLabels *)p)->alive = FALSE;
}
static void proxy_changed(GtkEditable *e, gpointer key) {
  pref_set((const char *)key, gtk_entry_get_text(GTK_ENTRY(e)));
}
static void net_page(GtkWidget *body) {
  NetStateLabels *ls = g_new0(NetStateLabels, 1);
  ls->alive = TRUE;
  GtkWidget *g = settings_group(body, "État de la connexion");
  GtkWidget *rows[6];
  const char *titles[6] = {"Interface", "Type", "Adresse IP", "Passerelle",
                           "DNS", "Internet"};
  rows[0] = ls->iface_v = label("—", "muted");
  rows[1] = ls->type_v = label("—", "muted");
  rows[2] = ls->ip_v = label("—", "muted");
  rows[3] = ls->gw_v = label("—", "muted");
  rows[4] = ls->dns_v = label("—", "muted");
  rows[5] = ls->net_v = label("—", "muted");
  for (int i = 0; i < 6; i++)
    setting_row(g, titles[i], NULL, rows[i]);
  GtkWidget *refresh = button("Actualiser", NULL);
  g_signal_connect(refresh, "clicked", G_CALLBACK(net_refresh_clicked), ls);
  gtk_box_pack_start(GTK_BOX(body), refresh, FALSE, FALSE, 0);
  g = settings_group(body, "Ethernet");
  GtkWidget *eth = button("Configurer Ethernet…", NULL);
  g_signal_connect(eth, "clicked", G_CALLBACK(configure_ethernet), NULL);
  setting_row(g, "Adresse Ethernet",
              "DHCP automatique ou adresse, passerelle et DNS manuels, "
              "conservés dans /data/system/network.",
              eth);
  g = settings_group(body, "Proxy");
  GtkWidget *proxy = gtk_entry_new();
  char *pv = pref_string("proxy", "");
  gtk_entry_set_text(GTK_ENTRY(proxy), pv);
  g_free(pv);
  gtk_entry_set_placeholder_text(GTK_ENTRY(proxy),
                                 "http://proxy.exemple:8080 (optionnel)");
  g_signal_connect(proxy, "changed", G_CALLBACK(proxy_changed), "proxy");
  setting_row(g, "Serveur proxy",
              "Laissé vide par défaut ; appliqué aux applications qui lisent "
              "cette préférence.",
              proxy);
  net_state_run(ls);
  g_signal_connect(body, "destroy", G_CALLBACK(net_page_destroyed), ls);
}

/* ---- page VPN + Tor ---------------------------------------------------------- */
typedef struct {
  GtkWidget *body;
  gboolean alive;
  GtkWidget *list;
  GtkWidget *tor_sw;
  GtkWidget *tor_l;
  GtkWidget *msg;
} VpnPage;

static VpnPage *g_vpn_page;
static void vpn_list_done(const char *output, gint status, gpointer p);
static void vpn_refresh_real(VpnPage *vp) {
  char *argv[] = {"/usr/bin/ruxen-admin", "network", "vpn-list", NULL};
  net_run(argv, NULL, vpn_list_done, vp);
}
typedef struct {
  char *nom;
  VpnPage *vp;
} VpnRow;
static void vpn_row_toggled(GtkSwitch *sw, GParamSpec *ps, gpointer p) {
  (void)ps;
  VpnRow *r = p;
  char *argv[] = {"/usr/bin/ruxen-admin", "network",
                  gtk_switch_get_active(sw) ? (char *)"vpn-up"
                                             : (char *)"vpn-down",
                  r->nom, NULL};
  net_run(argv, NULL, NULL, NULL);
  if (r->vp && r->vp->alive)
    vpn_refresh_real(r->vp);
}
static void vpn_row_removed(GtkButton *b, gpointer p) {
  (void)b;
  VpnRow *r = p;
  char *argv[] = {"/usr/bin/ruxen-admin", "network", "vpn-remove", r->nom, NULL};
  net_run(argv, NULL, NULL, NULL);
  if (r->vp && r->vp->alive)
    vpn_refresh_real(r->vp);
}
static void vpn_row_free(gpointer p, GClosure *closure) {
  (void)closure;
  VpnRow *r = p;
  g_free(r->nom);
  g_free(r);
}
static void vpn_list_done(const char *output, gint status, gpointer p) {
  VpnPage *vp = p;
  if (!vp || !vp->alive)
    return;
  (void)status;
  GList *children = gtk_container_get_children(GTK_CONTAINER(vp->list));
  for (GList *it = children; it; it = it->next)
    gtk_widget_destroy(GTK_WIDGET(it->data));
  g_list_free(children);
  int rows = 0;
  if (output) {
    char **lines = g_strsplit(output, "\n", -1);
    for (int i = 0; lines[i]; i++) {
      char **f = g_strsplit(lines[i], "\t", 3);
      if (f[0] && *f[0] && f[1] && f[2]) {
        VpnRow *r = g_new0(VpnRow, 1);
        r->nom = g_strdup(f[0]);
        r->vp = vp;
        GtkWidget *row = box(0, 12);
        gtk_style_context_add_class(gtk_widget_get_style_context(row),
                                    "group-row");
        GtkWidget *text = box(1, 2);
        char *t = g_strdup_printf("%s (%s)", f[0], f[1]);
        gtk_box_pack_start(GTK_BOX(text), label(t, NULL), FALSE, FALSE, 0);
        g_free(t);
        gtk_box_pack_start(GTK_BOX(text),
                           label(!strcmp(f[2], "1") ? "Actif" : "Inactif",
                                 "muted"),
                           FALSE, FALSE, 0);
        gtk_box_pack_start(GTK_BOX(row), text, TRUE, TRUE, 0);
        GtkWidget *sw = gtk_switch_new();
        gtk_switch_set_active(GTK_SWITCH(sw), !strcmp(f[2], "1"));
        g_signal_connect_data(sw, "notify::active", G_CALLBACK(vpn_row_toggled),
                              r, (GClosureNotify)vpn_row_free, 0);
        gtk_box_pack_end(GTK_BOX(row), sw, FALSE, FALSE, 0);
        GtkWidget *del = button("Supprimer", NULL);
        /* del partage le même VpnRow : refait à la suppression du switch */
        g_signal_connect(del, "clicked", G_CALLBACK(vpn_row_removed), r);
        gtk_box_pack_end(GTK_BOX(row), del, FALSE, FALSE, 0);
        gtk_box_pack_start(GTK_BOX(vp->list), row, FALSE, FALSE, 0);
        rows++;
      }
      g_strfreev(f);
    }
    g_strfreev(lines);
  }
  if (!rows)
    gtk_box_pack_start(GTK_BOX(vp->list),
                       label("Aucun VPN importé.", "muted"), FALSE, FALSE, 6);
  gtk_widget_show_all(vp->list);
}
static void vpn_import_done(const char *output, gint status, gpointer p) {
  VpnPage *vp = p;
  if (!vp || !vp->alive)
    return;
  gtk_label_set_text(GTK_LABEL(vp->msg),
                     status == 0 ? "VPN importé." : (output && *output ? output : "Échec de l’import."));
  vpn_refresh_real(vp);
}
static void vpn_import_dialog(GtkButton *b, gpointer p) {
  (void)b;
  VpnPage *vp = p;
  GtkWidget *d = gtk_file_chooser_dialog_new(
      "Ajouter un VPN", GTK_WINDOW(window), GTK_FILE_CHOOSER_ACTION_OPEN,
      "Annuler", GTK_RESPONSE_CANCEL, "Importer", GTK_RESPONSE_ACCEPT, NULL);
  GtkFileFilter *filter = gtk_file_filter_new();
  gtk_file_filter_set_name(filter, "Configurations VPN (*.conf, *.ovpn)");
  gtk_file_filter_add_pattern(filter, "*.conf");
  gtk_file_filter_add_pattern(filter, "*.ovpn");
  gtk_file_chooser_add_filter(GTK_FILE_CHOOSER(d), filter);
  if (gtk_dialog_run(GTK_DIALOG(d)) == GTK_RESPONSE_ACCEPT) {
    char *path = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(d));
    char *argv[] = {"/usr/bin/ruxen-admin", "network", "vpn-import", path, NULL};
    net_run(argv, NULL, vpn_import_done, vp);
    g_free(path);
  }
  gtk_widget_destroy(d);
}
static void tor_status_done(const char *output, gint status, gpointer p) {
  VpnPage *vp = p;
  (void)status;
  if (!vp || !vp->alive)
    return;
  char *a = net_value(output, "actif");
  gtk_switch_set_active(GTK_SWITCH(vp->tor_sw), a && !strcmp(a, "1"));
  gtk_label_set_text(GTK_LABEL(vp->tor_l),
                     (a && !strcmp(a, "1")) ? "Actif — proxy SOCKS 127.0.0.1:9050"
                                            : "Inactif");
  g_free(a);
}
static void tor_toggled(GtkSwitch *sw, GParamSpec *ps, gpointer p) {
  (void)ps;
  VpnPage *vp = p;
  char *argv[] = {"/usr/bin/ruxen-admin", "network", "tor",
                  gtk_switch_get_active(sw) ? (char *)"on" : (char *)"off", NULL};
  net_run(argv, NULL, NULL, NULL);
  char *a2[] = {"/usr/bin/ruxen-admin", "network", "tor", "status", NULL};
  net_run(a2, NULL, tor_status_done, vp);
}
static void vpn_page_destroyed(GtkWidget *w, gpointer p) {
  (void)w;
  VpnPage *vp = p;
  vp->alive = FALSE;
  if (g_vpn_page == vp)
    g_vpn_page = NULL;
}
static void vpn_page(GtkWidget *body) {
  VpnPage *vp = g_new0(VpnPage, 1);
  vp->body = body;
  vp->alive = TRUE;
  g_vpn_page = vp;
  vp->msg = label("", "muted");
  gtk_box_pack_start(GTK_BOX(body), vp->msg, FALSE, FALSE, 0);
  vp->list = settings_group(body, "VPN");
  GtkWidget *add = button("Ajouter un VPN…", NULL);
  g_signal_connect(add, "clicked", G_CALLBACK(vpn_import_dialog), vp);
  gtk_box_pack_start(GTK_BOX(body), add, FALSE, FALSE, 0);
  GtkWidget *g = settings_group(body, "Navigation anonyme");
  vp->tor_sw = gtk_switch_new();
  setting_row(g, "Navigation anonyme",
              "Fait passer le Navigateur par un réseau qui masque "
              "votre adresse. Plus lent, plus discret.",
              vp->tor_sw);
  g_signal_connect(vp->tor_sw, "notify::active", G_CALLBACK(tor_toggled), vp);
  vp->tor_l = label("…", "muted");
  gtk_box_pack_start(GTK_BOX(g), vp->tor_l, FALSE, FALSE, 0);
  add_settings_card(body, "Ce qui est concerné",
                    "Seul le Navigateur Ruxen passe par la navigation anonyme. "
                    "Les autres applications se connectent normalement.");
  vpn_refresh_real(vp);
  {
    char *argv[] = {"/usr/bin/ruxen-admin", "network", "tor", "status", NULL};
    net_run(argv, NULL, tor_status_done, vp);
  }
  g_signal_connect(body, "destroy", G_CALLBACK(vpn_page_destroyed), vp);
}

/* ---- page Bluetooth ---------------------------------------------------------- */
typedef struct {
  GtkWidget *body;
  gboolean alive;
  GtkWidget *sw;
  GtkWidget *status_l;
  GtkWidget *list;
} BtPage;
static BtPage *g_bt_page;

static void bt_status_done(const char *output, gint status, gpointer p);
static void bt_devices_done(const char *output, gint status, gpointer p);
static void bt_refresh_real(BtPage *bp) {
  char *a1[] = {"/usr/bin/ruxen-admin", "network", "bluetooth", "status", NULL};
  char *a2[] = {"/usr/bin/ruxen-admin", "network", "bluetooth", "devices", NULL};
  net_run(a1, NULL, bt_status_done, bp);
  net_run(a2, NULL, bt_devices_done, bp);
}
static void bt_power_toggled(GtkSwitch *sw, GParamSpec *ps, gpointer p) {
  (void)ps;
  BtPage *bp = p;
  char *argv[] = {"/usr/bin/ruxen-admin", "network", "bluetooth", "power",
                  gtk_switch_get_active(sw) ? (char *)"on" : (char *)"off", NULL};
  net_run(argv, NULL, NULL, NULL);
  if (bp && bp->alive)
    bt_refresh_real(bp);
}
static void bt_status_done(const char *output, gint status, gpointer p) {
  BtPage *bp = p;
  (void)status;
  if (!bp || !bp->alive)
    return;
  char *adapter = net_value(output, "adapter");
  char *power = net_value(output, "power");
  if (adapter && !strcmp(adapter, "non")) {
    gtk_label_set_text(GTK_LABEL(bp->status_l), "Aucun adaptateur Bluetooth détecté.");
    gtk_switch_set_active(GTK_SWITCH(bp->sw), FALSE);
  } else {
    char *t = g_strdup_printf("Adaptateur Bluetooth détecté · alimentation %s",
                              (power && !strcmp(power, "on")) ? "activée" : "désactivée");
    gtk_label_set_text(GTK_LABEL(bp->status_l), t);
    g_free(t);
    gtk_switch_set_active(GTK_SWITCH(bp->sw), power && !strcmp(power, "on"));
  }
  g_free(adapter);
  g_free(power);
}
typedef struct {
  char *mac;
  BtPage *bp;
} BtRow;
static void bt_row_free(gpointer p, GClosure *closure) {
  (void)closure;
  BtRow *r = p;
  g_free(r->mac);
  g_free(r);
}
static void bt_remove_clicked(GtkButton *b, gpointer p) {
  (void)b;
  BtRow *r = p;
  char *argv[] = {"/usr/bin/ruxen-admin", "network", "bluetooth", "remove",
                  r->mac, NULL};
  net_run(argv, NULL, NULL, NULL);
  if (r->bp && r->bp->alive)
    bt_refresh_real(r->bp);
}
static void bt_devices_done(const char *output, gint status, gpointer p) {
  BtPage *bp = p;
  if (!bp || !bp->alive)
    return;
  (void)status;
  GList *children = gtk_container_get_children(GTK_CONTAINER(bp->list));
  for (GList *it = children; it; it = it->next)
    gtk_widget_destroy(GTK_WIDGET(it->data));
  g_list_free(children);
  int rows = 0;
  if (output) {
    char **lines = g_strsplit(output, "\n", -1);
    for (int i = 0; lines[i]; i++) {
      char **f = g_strsplit(lines[i], "\t", 2);
      if (f[0] && *f[0] && f[1] && *f[1]) {
        BtRow *r = g_new0(BtRow, 1);
        r->mac = g_strdup(f[0]);
        r->bp = bp;
        GtkWidget *row = box(0, 12);
        gtk_style_context_add_class(gtk_widget_get_style_context(row),
                                    "group-row");
        GtkWidget *text = box(1, 2);
        gtk_box_pack_start(GTK_BOX(text), label(f[1], NULL), FALSE, FALSE, 0);
        gtk_box_pack_start(GTK_BOX(text), label(f[0], "muted"), FALSE, FALSE, 0);
        gtk_box_pack_start(GTK_BOX(row), text, TRUE, TRUE, 0);
        GtkWidget *del = button("Retirer", NULL);
        g_signal_connect_data(del, "clicked", G_CALLBACK(bt_remove_clicked), r,
                              (GClosureNotify)bt_row_free, 0);
        gtk_box_pack_end(GTK_BOX(row), del, FALSE, FALSE, 0);
        gtk_box_pack_start(GTK_BOX(bp->list), row, FALSE, FALSE, 0);
        rows++;
      }
      g_strfreev(f);
    }
    g_strfreev(lines);
  }
  if (!rows)
    gtk_box_pack_start(GTK_BOX(bp->list),
                       label("Aucun appareil appairé.", "muted"), FALSE, FALSE, 6);
  gtk_widget_show_all(bp->list);
}
static void bt_scan_clicked(GtkButton *b, gpointer p) {
  (void)b;
  BtPage *bp = p;
  char *argv[] = {"/usr/bin/ruxen-admin", "network", "bluetooth", "scan",
                  "on", NULL};
  net_run(argv, NULL, NULL, NULL);
  if (bp && bp->alive)
    bt_refresh_real(bp);
}
static void bt_pair_clicked(GtkButton *b, gpointer p) {
  (void)b;
  BtPage *bp = p;
  GtkWidget *d = gtk_dialog_new_with_buttons(
      "Appairer un appareil", GTK_WINDOW(window), GTK_DIALOG_MODAL, "Annuler",
      GTK_RESPONSE_CANCEL, "Appairer", GTK_RESPONSE_ACCEPT, NULL);
  GtkWidget *content = gtk_dialog_get_content_area(GTK_DIALOG(d));
  GtkWidget *mac_e = gtk_entry_new();
  gtk_entry_set_placeholder_text(GTK_ENTRY(mac_e), "Adresse MAC (AA:BB:CC:DD:EE:FF)");
  gtk_box_pack_start(GTK_BOX(content), mac_e, FALSE, FALSE, 6);
  gtk_widget_show_all(d);
  if (gtk_dialog_run(GTK_DIALOG(d)) == GTK_RESPONSE_ACCEPT) {
    const char *mac = gtk_entry_get_text(GTK_ENTRY(mac_e));
    if (mac && *mac) {
      char *argv[] = {"/usr/bin/ruxen-admin", "network", "bluetooth", "pair",
                      (char *)mac, NULL};
      net_run(argv, NULL, NULL, NULL);
      if (bp && bp->alive)
        bt_refresh_real(bp);
    }
  }
  gtk_widget_destroy(d);
}
static void bt_page_destroyed(GtkWidget *w, gpointer p) {
  (void)w;
  BtPage *bp = p;
  bp->alive = FALSE;
  if (g_bt_page == bp)
    g_bt_page = NULL;
}
static void bt_page(GtkWidget *body) {
  BtPage *bp = g_new0(BtPage, 1);
  bp->body = body;
  bp->alive = TRUE;
  g_bt_page = bp;
  GtkWidget *g = settings_group(body, NULL);
  bp->sw = gtk_switch_new();
  setting_row(g, "Bluetooth", "Active ou désactive l’adaptateur Bluetooth.",
              bp->sw);
  g_signal_connect(bp->sw, "notify::active", G_CALLBACK(bt_power_toggled), bp);
  bp->status_l = label("…", "muted");
  gtk_box_pack_start(GTK_BOX(body), bp->status_l, FALSE, FALSE, 0);
  bp->list = settings_group(body, "Appareils appairés");
  GtkWidget *actions = box(0, 8);
  GtkWidget *scan = button("Rechercher", NULL);
  GtkWidget *pair = button("Appairer…", NULL);
  g_signal_connect(scan, "clicked", G_CALLBACK(bt_scan_clicked), bp);
  g_signal_connect(pair, "clicked", G_CALLBACK(bt_pair_clicked), bp);
  gtk_box_pack_start(GTK_BOX(actions), scan, FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(actions), pair, FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(body), actions, FALSE, FALSE, 0);
  bt_refresh_real(bp);
  g_signal_connect(body, "destroy", G_CALLBACK(bt_page_destroyed), bp);
}

/* ---- page Pare-feu ----------------------------------------------------------- */
typedef struct {
  gboolean alive;
  GtkWidget *sw;
  GtkWidget *status_l;
} FwPage;
static void fw_status_done(const char *output, gint status, gpointer p) {
  FwPage *fp = p;
  (void)status;
  if (!fp || !fp->alive)
    return;
  gboolean on = output && strstr(output, "on");
  gtk_switch_set_active(GTK_SWITCH(fp->sw), on);
  gtk_label_set_text(GTK_LABEL(fp->status_l),
                     on ? "Actif : les connexions entrantes sont bloquées."
                        : "Inactif : toutes les connexions entrantes sont admises.");
}
static void fw_toggled(GtkSwitch *sw, GParamSpec *ps, gpointer p) {
  (void)ps;
  FwPage *fp = p;
  char *argv[] = {"/usr/bin/ruxen-admin", "network", "firewall",
                  gtk_switch_get_active(sw) ? (char *)"on" : (char *)"off", NULL};
  net_run(argv, NULL, NULL, NULL);
  char *a2[] = {"/usr/bin/ruxen-admin", "network", "firewall", "status", NULL};
  net_run(a2, NULL, fw_status_done, fp);
}
static void fw_page_destroyed(GtkWidget *w, gpointer p) {
  (void)w;
  ((FwPage *)p)->alive = FALSE;
}
static void fw_page(GtkWidget *body) {
  FwPage *fp = g_new0(FwPage, 1);
  fp->alive = TRUE;
  GtkWidget *g = settings_group(body, NULL);
  fp->sw = gtk_switch_new();
  setting_row(g, "Pare-feu",
              "Bloque les connexions entrantes que vous n’avez pas demandées.",
              fp->sw);
  g_signal_connect(fp->sw, "notify::active", G_CALLBACK(fw_toggled), fp);
  fp->status_l = label("…", "muted");
  gtk_box_pack_start(GTK_BOX(body), fp->status_l, FALSE, FALSE, 0);
  add_settings_card(body, "Règles par défaut",
                    "Entrant : bloqué, sauf loopback, connexions déjà établies, "
                    "DHCP (port 67/udp) et ICMP/ICMPv6 essentiels. Sortant et "
                    "forward : libres en sortie, bloqués en transit.");
  add_settings_card(body, "Attention",
                    "Désactiver le pare-feu expose la machine aux connexions "
                    "entrantes depuis le réseau local.");
  char *argv[] = {"/usr/bin/ruxen-admin", "network", "firewall", "status", NULL};
  net_run(argv, NULL, fw_status_done, fp);
  g_signal_connect(body, "destroy", G_CALLBACK(fw_page_destroyed), fp);
}

/* ---- popover rapide Wi-Fi (barre d’état) ------------------------------------- */
typedef struct {
  guint refs;
  gboolean alive, sync, busy, have_power;
  GtkWidget *pop, *sw, *list, *state, *spinner, *refresh;
  GtkWidget *join, *entry, *join_title;
  char *ssid;
} PopWifi;

static PopWifi *pop_wifi_ref(PopWifi *pw) { pw->refs++; return pw; }
static void pop_wifi_unref(PopWifi *pw) {
  if (--pw->refs == 0) { g_free(pw->ssid); g_free(pw); }
}
static void pop_css(GtkWidget *w, const char *name) {
  gtk_style_context_add_class(gtk_widget_get_style_context(w), name);
}
static GtkWidget *pop_icon(const char *name, int size) {
  GtkWidget *w = gtk_image_new_from_icon_name(name, GTK_ICON_SIZE_MENU);
  gtk_image_set_pixel_size(GTK_IMAGE(w), size);
  return w;
}
static void pop_wifi_message(PopWifi *pw, const char *message) {
  gtk_label_set_text(GTK_LABEL(pw->state), message);
}
static void pop_wifi_busy(PopWifi *pw, gboolean busy) {
  pw->busy = busy;
  gtk_widget_set_sensitive(pw->sw, !busy && pw->have_power);
  gtk_widget_set_sensitive(pw->list, !busy);
  gtk_widget_set_sensitive(pw->refresh, !busy);
  gtk_widget_set_sensitive(pw->join, !busy);
  if (busy) gtk_spinner_start(GTK_SPINNER(pw->spinner));
  else gtk_spinner_stop(GTK_SPINNER(pw->spinner));
  gtk_widget_set_opacity(pw->spinner, busy ? 1 : 0);
}
static void pop_wifi_refresh(PopWifi *pw);
static void pop_wifi_sync_power(PopWifi *pw);

static void pop_wifi_join_done(const char *output, gint status, gpointer p) {
  (void)output;
  PopWifi *pw = p;
  if (pw->alive) {
    pop_wifi_busy(pw, FALSE);
    if (!status) {
      gtk_widget_hide(pw->join);
      pop_wifi_refresh(pw);
    } else {
      pop_wifi_message(pw, "Connexion impossible. Réessaie ou ouvre les réglages.");
      if (gtk_widget_get_visible(pw->join)) gtk_widget_grab_focus(pw->entry);
    }
  }
  pop_wifi_unref(pw);
}
static void pop_wifi_connect(PopWifi *pw, const char *ssid, const char *password) {
  if (!pw->alive || pw->busy || !ssid) return;
  char *stdin_text = g_strconcat(password, "\n", NULL);
  char *argv[] = {"/usr/bin/ruxen-admin", "network", "wifi-connect", (char *)ssid, NULL};
  pop_wifi_message(pw, "Connexion en cours…");
  pop_wifi_busy(pw, TRUE);
  net_run(argv, stdin_text, pop_wifi_join_done, pop_wifi_ref(pw));
  explicit_bzero(stdin_text, strlen(stdin_text));
  g_free(stdin_text);
}
static void pop_wifi_submit(GtkWidget *w, gpointer data) {
  (void)w;
  PopWifi *pw = data;
  const char *secret = gtk_entry_get_text(GTK_ENTRY(pw->entry));
  if (!*secret) { pop_wifi_message(pw, "Saisis le mot de passe du réseau."); return; }
  pop_wifi_connect(pw, pw->ssid, secret);
  gtk_entry_set_text(GTK_ENTRY(pw->entry), "");
}
static void pop_wifi_cancel(GtkButton *w, gpointer data) {
  (void)w;
  PopWifi *pw = data;
  gtk_widget_hide(pw->join);
  gtk_entry_set_text(GTK_ENTRY(pw->entry), "");
  g_clear_pointer(&pw->ssid, g_free);
  pop_wifi_message(pw, "Sélectionne un réseau pour te connecter.");
}
static void pop_row_clicked(GtkButton *b, gpointer p) {
  WifiRow *r = p;
  PopWifi *pw = g_object_get_data(G_OBJECT(b), "wifi-popup");
  if (!pw->alive || pw->busy) return;
  if (!strcmp(r->sec, "open")) {
    gtk_widget_hide(pw->join);
    gtk_entry_set_text(GTK_ENTRY(pw->entry), "");
    g_clear_pointer(&pw->ssid, g_free);
    pop_wifi_connect(pw, r->ssid, "");
    return;
  }
  g_free(pw->ssid);
  pw->ssid = g_strdup(r->ssid);
  gtk_label_set_text(GTK_LABEL(pw->join_title), r->ssid);
  gtk_entry_set_text(GTK_ENTRY(pw->entry), "");
  gtk_widget_show(pw->join);
  gtk_widget_grab_focus(pw->entry);
}
static void pop_wifi_add(PopWifi *pw, char **f, gboolean current) {
  WifiRow *item = g_new0(WifiRow, 1);
  item->ssid = g_strdup(f[0]); item->sec = g_strdup(f[2]); item->known = !strcmp(f[4], "1");
  GtkWidget *row = current ? box(0, 0) : gtk_button_new();
  pop_css(row, "shell-net-row");
  if (current) pop_css(row, "shell-net-current");
  GtkWidget *hb = box(0, 10), *names = box(1, 2);
  GtkWidget *signal = pop_icon(signal_icon(atoi(f[1])), 17);
  pop_css(signal, "shell-net-signal");
  gtk_box_pack_start(GTK_BOX(hb), signal, FALSE, FALSE, 0);
  GtkWidget *nm = label(f[0], "shell-net-name");
  gtk_label_set_line_wrap(GTK_LABEL(nm), FALSE);
  gtk_label_set_ellipsize(GTK_LABEL(nm), PANGO_ELLIPSIZE_END);
  gtk_label_set_max_width_chars(GTK_LABEL(nm), 24);
  gtk_box_pack_start(GTK_BOX(names), nm, FALSE, FALSE, 0);
  if (current || item->known)
    gtk_box_pack_start(GTK_BOX(names), label(current ? "Connecté" : "Réseau connu", "shell-quick-subtitle"), FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(hb), names, TRUE, TRUE, 0);
  if (strcmp(f[2], "open")) {
    GtkWidget *lock = pop_icon("changes-prevent-symbolic", 13);
    pop_css(lock, "shell-quick-subtitle");
    gtk_widget_set_tooltip_text(lock, "Réseau protégé");
    gtk_box_pack_start(GTK_BOX(hb), lock, FALSE, FALSE, 0);
  }
  if (current) {
    GtkWidget *check = pop_icon("object-select-symbolic", 16);
    pop_css(check, "shell-net-signal");
    gtk_box_pack_start(GTK_BOX(hb), check, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(row), hb, TRUE, TRUE, 0);
    wifi_row_free(item, NULL);
  } else {
    gtk_container_add(GTK_CONTAINER(row), hb);
    AtkObject *accessible = gtk_widget_get_accessible(row);
    atk_object_set_name(accessible, item->ssid);
    g_object_set_data(G_OBJECT(row), "wifi-popup", pw);
    g_signal_connect_data(row, "clicked", G_CALLBACK(pop_row_clicked), item, wifi_row_free, 0);
  }
  gtk_box_pack_start(GTK_BOX(pw->list), row, FALSE, FALSE, 0);
}
static void pop_list_done(const char *output, gint status, gpointer p) {
  PopWifi *pw = p;
  if (pw->alive) {
    GList *children = gtk_container_get_children(GTK_CONTAINER(pw->list));
    for (GList *it = children; it; it = it->next) gtk_widget_destroy(GTK_WIDGET(it->data));
    g_list_free(children);
    int rows = 0;
    char **lines = g_strsplit(output ? output : "", "\n", -1);
    /* Deux passages pour montrer le réseau actif avant les autres. */
    for (int pass = 0; pass < 2; pass++) {
      for (int i = 0; lines[i] && rows < 24; i++) {
        char **f = g_strsplit(lines[i], "\t", 5);
        if (g_strv_length(f) == 5 && *f[0] && (!strcmp(f[3], "1") == (pass == 0))) {
          pop_wifi_add(pw, f, pass == 0);
          rows++;
        }
        g_strfreev(f);
      }
    }
    g_strfreev(lines);
    if (rows) pop_wifi_message(pw, "RÉSEAUX À PROXIMITÉ");
    else {
      pop_wifi_message(pw, "ÉTAT DU WI-FI");
      GtkWidget *empty = label(wifi_scan_empty_text(output, status), "shell-net-empty");
      gtk_label_set_max_width_chars(GTK_LABEL(empty), 38);
      gtk_box_pack_start(GTK_BOX(pw->list), empty, FALSE, FALSE, 0);
    }
    gtk_widget_show_all(pw->list);
    pop_wifi_busy(pw, FALSE);
  }
  pop_wifi_unref(pw);
}
static void pop_wifi_refresh(PopWifi *pw) {
  if (!pw->alive || pw->busy) return;
  pop_wifi_message(pw, "Recherche des réseaux…");
  pop_wifi_busy(pw, TRUE);
  char *argv[] = {"/usr/bin/ruxen-admin", "network", "wifi-list", NULL};
  net_run(argv, NULL, pop_list_done, pop_wifi_ref(pw));
}
static void pop_wifi_refresh_click(GtkButton *b, gpointer p) {
  (void)b; pop_wifi_refresh(p);
}
static void pop_status_done(const char *output, gint status, gpointer p) {
  PopWifi *pw = p;
  if (pw->alive) {
    char *value = g_strdup(output ? output : "");
    g_strstrip(value);
    pw->have_power = !status && (!strcmp(value, "on") || !strcmp(value, "off"));
    pw->sync = TRUE;
    gtk_switch_set_active(GTK_SWITCH(pw->sw), pw->have_power && !strcmp(value, "on"));
    pw->sync = FALSE;
    g_free(value);
    pop_wifi_busy(pw, FALSE);
    pop_wifi_refresh(pw);
  }
  pop_wifi_unref(pw);
}
static void pop_wifi_sync_power(PopWifi *pw) {
  if (!pw->alive) return;
  char *argv[] = {"/usr/bin/ruxen-admin", "network", "wifi-power", "status", NULL};
  net_run(argv, NULL, pop_status_done, pop_wifi_ref(pw));
}
static void pop_power_done(const char *output, gint status, gpointer p) {
  (void)output;
  PopWifi *pw = p;
  if (pw->alive) {
    if (!status) pop_wifi_sync_power(pw);
    else {
      pop_wifi_busy(pw, FALSE);
      pw->sync = TRUE;
      gtk_switch_set_active(GTK_SWITCH(pw->sw), !gtk_switch_get_active(GTK_SWITCH(pw->sw)));
      pw->sync = FALSE;
      pop_wifi_message(pw, "Impossible de changer l’état du Wi-Fi.");
    }
  }
  pop_wifi_unref(pw);
}
static void pop_power_toggled(GtkSwitch *sw, GParamSpec *ps, gpointer p) {
  (void)ps;
  PopWifi *pw = p;
  if (pw->sync || pw->busy || !pw->have_power) return;
  gtk_widget_hide(pw->join);
  gtk_entry_set_text(GTK_ENTRY(pw->entry), "");
  g_clear_pointer(&pw->ssid, g_free);
  pop_wifi_message(pw, "Mise à jour du Wi-Fi…");
  pop_wifi_busy(pw, TRUE);
  char *argv[] = {"/usr/bin/ruxen-admin", "network", "wifi-power",
                  gtk_switch_get_active(sw) ? "on" : "off", NULL};
  net_run(argv, NULL, pop_power_done, pop_wifi_ref(pw));
}
static void pop_destroyed(GtkWidget *w, gpointer p) {
  (void)w;
  PopWifi *pw = p;
  pw->alive = FALSE;
  pop_wifi_unref(pw);
}
/* Zone visée (barre d'état : l'icône réseau), facultative. */
static GdkRectangle network_pop_point;
/* Menu déroulant de la barre d'état : une vraie fenêtre (un GtkPopover ne
   peut pas sortir de la barre, haute de 34 px). Placée sous l'icône, elle se
   ferme dès qu'elle perd le focus (clic ailleurs, Échap, autre fenêtre). */
static gboolean rx_dropdown_close_idle(gpointer w) { gtk_widget_destroy(GTK_WIDGET(w)); g_object_unref(w); return G_SOURCE_REMOVE; }
static gboolean rx_dropdown_focus_out(GtkWidget *w, GdkEventFocus *e, gpointer u) {
  (void)e; (void)u;
  g_idle_add(rx_dropdown_close_idle, g_object_ref(w));
  return FALSE;
}
static gboolean rx_dropdown_key(GtkWidget *w, GdkEventKey *e, gpointer u) {
  (void)u;
  if (e->keyval == GDK_KEY_Escape) { gtk_widget_destroy(w); return TRUE; }
  return FALSE;
}
static void rx_dropdown_hidden(GtkWidget *w, gpointer u) { (void)u; g_idle_add(rx_dropdown_close_idle, g_object_ref(w)); }
static void rx_dropdown_mapped(GtkWidget *w, gpointer u) {
  (void)u;
  GdkWindow *gw = gtk_widget_get_window(w);
  if (!gw) return;
  Display *d = GDK_WINDOW_XDISPLAY(gw);
  XEvent e = {0};
  e.xclient.type = ClientMessage;
  e.xclient.window = GDK_WINDOW_XID(gw);
  e.xclient.message_type = XInternAtom(d, "_NET_ACTIVE_WINDOW", False);
  e.xclient.format = 32;
  e.xclient.data.l[0] = 2;
  e.xclient.data.l[1] = CurrentTime;
  XSendEvent(d, DefaultRootWindow(d), False, SubstructureRedirectMask | SubstructureNotifyMask, &e);
  XFlush(d);
}
static GtkWidget *rx_dropdown_new(int x, int width) {
  GtkWidget *w = gtk_window_new(GTK_WINDOW_TOPLEVEL);
  gtk_widget_set_name(w, "rx-dropdown");
  gtk_window_set_title(GTK_WINDOW(w), "Ruxen — menu");
  gtk_window_set_decorated(GTK_WINDOW(w), FALSE);
  gtk_window_set_resizable(GTK_WINDOW(w), FALSE);
  gtk_window_set_keep_above(GTK_WINDOW(w), TRUE);
  gtk_window_set_skip_taskbar_hint(GTK_WINDOW(w), TRUE);
  gtk_window_set_skip_pager_hint(GTK_WINDOW(w), TRUE);
  gtk_window_set_type_hint(GTK_WINDOW(w), GDK_WINDOW_TYPE_HINT_DIALOG);
  rx_round_window(w, 16);
  gtk_widget_set_size_request(w, width, -1);
  int sw = gdk_screen_get_width(gdk_screen_get_default());
  gtk_window_move(GTK_WINDOW(w), CLAMP(x, 8, MAX(8, sw - width - 8)), 40);
  g_signal_connect(w, "focus-out-event", G_CALLBACK(rx_dropdown_focus_out), NULL);
  g_signal_connect(w, "key-press-event", G_CALLBACK(rx_dropdown_key), NULL);
  g_signal_connect(w, "hide", G_CALLBACK(rx_dropdown_hidden), NULL);
  g_signal_connect(w, "map", G_CALLBACK(rx_dropdown_mapped), NULL);
  return w;
}
typedef struct { const char *pref; gboolean drag, moved; int x, y; } RxPanelGrip;
static void rx_panel_move(GtkWindow *w,int x,int y,GdkMonitor *m) {
  if (!m) return;
  GdkRectangle area;gdk_monitor_get_workarea(m,&area);
  int width,height;gtk_window_get_size(w,&width,&height);
  gtk_window_move(w,CLAMP(x,area.x,MAX(area.x,area.x+area.width-width)),
                    CLAMP(y,area.y,MAX(area.y,area.y+area.height-height)));
}
static void rx_panel_restore(GtkWidget *w,const char *pref) {
  char *stored=pref_string(pref,"");int x,y;char extra;
  GdkDisplay *display=gtk_widget_get_display(w);
  if (sscanf(stored,"%d,%d%c",&x,&y,&extra)==2)
    rx_panel_move(GTK_WINDOW(w),x,y,gdk_display_get_monitor_at_point(display,x,y));
  g_free(stored);
}
static gboolean rx_panel_press(GtkWidget *widget,GdkEventButton *e,gpointer u) {
  if (e->button!=1 || e->type!=GDK_BUTTON_PRESS) return FALSE;
  RxPanelGrip *g=u;int x,y;
  gtk_window_get_position(GTK_WINDOW(gtk_widget_get_toplevel(widget)),&x,&y);
  g->x=(int)e->x_root-x;g->y=(int)e->y_root-y;g->drag=TRUE;g->moved=FALSE;return TRUE;
}
static gboolean rx_panel_motion(GtkWidget *widget,GdkEventMotion *e,gpointer u) {
  RxPanelGrip *g=u;
  if (!g->drag || !(e->state&GDK_BUTTON1_MASK)) return FALSE;
  GdkMonitor *m=gdk_display_get_monitor_at_point(gtk_widget_get_display(widget),e->x_root,e->y_root);
  rx_panel_move(GTK_WINDOW(gtk_widget_get_toplevel(widget)),e->x_root-g->x,e->y_root-g->y,m);
  g->moved=TRUE;return TRUE;
}
static gboolean rx_panel_release(GtkWidget *widget,GdkEventButton *e,gpointer u) {
  RxPanelGrip *g=u;
  if (e->button!=1 || !g->drag) return FALSE;
  g->drag=FALSE;
  if (g->moved) {
    int x,y;gtk_window_get_position(GTK_WINDOW(gtk_widget_get_toplevel(widget)),&x,&y);
    char *value=g_strdup_printf("%d,%d",x,y);pref_set(g->pref,value);g_free(value);
  }
  return TRUE;
}
static gboolean rx_panel_reset(GtkWidget *widget,GdkEventButton *e,gpointer u) {
  if (e->button!=3) return FALSE;
  RxPanelGrip *g=u;pref_set(g->pref,"");gtk_widget_destroy(gtk_widget_get_toplevel(widget));return TRUE;
}
static GtkWidget *rx_panel_grip(GtkWidget *title,const char *pref) {
  GtkWidget *w=gtk_event_box_new();
  gtk_event_box_set_visible_window(GTK_EVENT_BOX(w),FALSE);gtk_container_add(GTK_CONTAINER(w),title);
  gtk_widget_set_tooltip_text(w,"Glisser pour déplacer · Clic droit pour réancrer");
  gtk_widget_add_events(w,GDK_BUTTON_PRESS_MASK|GDK_BUTTON_RELEASE_MASK|GDK_POINTER_MOTION_MASK);
  RxPanelGrip *g=g_new0(RxPanelGrip,1);g->pref=pref;
  g_object_set_data_full(G_OBJECT(w),"rx-panel-grip",g,g_free);
  g_signal_connect(w,"button-press-event",G_CALLBACK(rx_panel_press),g);
  g_signal_connect(w,"button-press-event",G_CALLBACK(rx_panel_reset),g);
  g_signal_connect(w,"motion-notify-event",G_CALLBACK(rx_panel_motion),g);
  g_signal_connect(w,"button-release-event",G_CALLBACK(rx_panel_release),g);
  return w;
}
static void pop_wifi_style(void) {
  static gboolean installed;
  if (installed) return;
  installed = TRUE;
  GtkCssProvider *p = gtk_css_provider_new();
  gtk_css_provider_load_from_data(p,
    "#network-popover {background:#12151d;color:#eef2f8;border-radius:16px;border:1px solid rgba(255,255,255,.16);}"
    "#network-popover popover, #network-popover contents {background:#12151d;color:#eef2f8;}"
    "#network-popover .shell-net-title {font-size:20px;font-weight:800;color:#f5f7fb;}"
    "#network-popover .shell-quick-subtitle {font-size:12px;color:#a8b3c5;}"
    "#network-popover .shell-net-section {font-size:10px;font-weight:700;color:#a8b3c5;}"
    "#network-popover .shell-net-name {font-size:13px;font-weight:600;color:#eff3f9;}"
    "#network-popover .shell-net-signal {color:#81d9c8;}"
    "#network-popover .shell-net-row {background:#1b202b;color:#eff3f9;border:1px solid transparent;border-radius:10px;padding:8px 11px;}"
    "#network-popover button.shell-net-row:hover,#network-popover button.shell-net-row:focus {background:#273343;border-color:#51637a;}"
    "#network-popover .shell-net-current {background:#192d2c;border-color:#32544e;}"
    "#network-popover .shell-net-empty {background:#1a1e28;color:#bac4d3;border-radius:10px;padding:12px;}"
    "#network-popover button.shell-net-action {background:#242b38;color:#eef2f8;border:1px solid #394658;border-radius:9px;min-height:0;padding:7px 10px;}"
    "#network-popover button.shell-net-action:hover,#network-popover button.shell-net-action:focus {background:#334154;border-color:#738296;}"
    "#network-popover entry {background:#1e2733;color:#f4f7fb;border:1px solid #46546a;border-radius:8px;}"
    "#network-popover switch {background:#394252;min-width:34px;min-height:18px;}"
    "#network-popover switch:checked {background:#457d73;}"
    "#network-popover switch slider {background:#e5edf1;}"
    "#network-popover separator {background:#363e4c;min-height:1px;}", -1, NULL);
  gtk_style_context_add_provider_for_screen(gdk_screen_get_default(), GTK_STYLE_PROVIDER(p),
      GTK_STYLE_PROVIDER_PRIORITY_APPLICATION + 2);
  g_object_unref(p);
}
static void network_quick_popover(GtkWidget *relative_to) {
  GtkWidget *pop;
  static GtkWidget *current;
  if (current) { gtk_widget_destroy(current); return; }
  pop_wifi_style();
  if (network_pop_point.width > 0) {
    int sw = MAX(1, gtk_widget_get_allocated_width(relative_to));
    if (sw < 100) sw = gdk_screen_get_width(gdk_screen_get_default());
    int width = MIN(344, MAX(220, sw - 16));
    pop = rx_dropdown_new(network_pop_point.x + network_pop_point.width - width + 6, width);
    gtk_window_set_title(GTK_WINDOW(pop), "Ruxen — Wi-Fi");
  } else {
    pop = gtk_popover_new(relative_to);
  }
  current = pop;
  g_object_add_weak_pointer(G_OBJECT(pop), (gpointer *)&current);
  gtk_widget_set_name(pop, "network-popover");
  PopWifi *pw = g_new0(PopWifi, 1);
  pw->refs = 1;
  pw->alive = TRUE;
  pw->pop = pop;
  g_signal_connect(pop, "destroy", G_CALLBACK(pop_destroyed), pw);
  GtkWidget *v = box(1, 10);
  pop_css(v, "shell-quick");
  gtk_container_set_border_width(GTK_CONTAINER(v), 14);
  GtkWidget *heading = box(0, 10), *titles = box(1, 1);
  GtkWidget *wifi = pop_icon("network-wireless-symbolic", 19);
  pop_css(wifi, "shell-net-signal");
  gtk_box_pack_start(GTK_BOX(heading), wifi, FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(titles), label("Wi-Fi", "shell-net-title"), FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(titles), label("Réseau sans fil", "shell-quick-subtitle"), FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(heading), titles, TRUE, TRUE, 0);
  pw->sw = gtk_switch_new();
  gtk_widget_set_valign(pw->sw, GTK_ALIGN_CENTER);
  atk_object_set_name(gtk_widget_get_accessible(pw->sw), "Activer le Wi-Fi");
  gtk_box_pack_end(GTK_BOX(heading), pw->sw, FALSE, FALSE, 0);
  g_signal_connect(pw->sw, "notify::active", G_CALLBACK(pop_power_toggled), pw);
  gtk_box_pack_start(GTK_BOX(v), heading, FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(v), gtk_separator_new(GTK_ORIENTATION_HORIZONTAL), FALSE, FALSE, 0);
  GtkWidget *legend = box(0, 8);
  pw->state = label("Recherche des réseaux…", "shell-net-section");
  gtk_box_pack_start(GTK_BOX(legend), pw->state, TRUE, TRUE, 0);
  pw->spinner = gtk_spinner_new();
  gtk_box_pack_end(GTK_BOX(legend), pw->spinner, FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(v), legend, FALSE, FALSE, 0);
  GtkWidget *scroll = gtk_scrolled_window_new(NULL, NULL);
  gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
  gtk_scrolled_window_set_propagate_natural_height(GTK_SCROLLED_WINDOW(scroll), TRUE);
  gtk_scrolled_window_set_max_content_height(GTK_SCROLLED_WINDOW(scroll), 232);
  pw->list = box(1, 5);
  gtk_container_add(GTK_CONTAINER(scroll), pw->list);
  gtk_box_pack_start(GTK_BOX(v), scroll, FALSE, FALSE, 0);
  pw->join = box(1, 7);
  pw->join_title = label("", "shell-net-name");
  gtk_box_pack_start(GTK_BOX(pw->join), pw->join_title, FALSE, FALSE, 0);
  pw->entry = gtk_entry_new();
  gtk_entry_set_visibility(GTK_ENTRY(pw->entry), FALSE);
  gtk_entry_set_input_purpose(GTK_ENTRY(pw->entry), GTK_INPUT_PURPOSE_PASSWORD);
  gtk_entry_set_placeholder_text(GTK_ENTRY(pw->entry), "Mot de passe du réseau");
  gtk_entry_set_max_length(GTK_ENTRY(pw->entry), 64);
  gtk_box_pack_start(GTK_BOX(pw->join), pw->entry, FALSE, FALSE, 0);
  GtkWidget *actions = box(0, 7), *cancel = button("Annuler", NULL), *join = button("Se connecter", NULL);
  pop_css(cancel, "shell-net-action"); pop_css(join, "shell-net-action");
  gtk_box_pack_end(GTK_BOX(actions), join, FALSE, FALSE, 0);
  gtk_box_pack_end(GTK_BOX(actions), cancel, FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(pw->join), actions, FALSE, FALSE, 0);
  g_signal_connect(pw->entry, "activate", G_CALLBACK(pop_wifi_submit), pw);
  g_signal_connect(join, "clicked", G_CALLBACK(pop_wifi_submit), pw);
  g_signal_connect(cancel, "clicked", G_CALLBACK(pop_wifi_cancel), pw);
  gtk_widget_show_all(pw->join);
  gtk_widget_set_no_show_all(pw->join, TRUE);
  gtk_widget_hide(pw->join);
  gtk_box_pack_start(GTK_BOX(v), pw->join, FALSE, FALSE, 0);
  GtkWidget *footer = box(0, 8);
  GtkWidget *open = button("Réglages Wi-Fi  ›", "/usr/bin/ruxen-desktop --settings Wi-Fi");
  pop_css(open, "shell-net-action");
  gtk_box_pack_start(GTK_BOX(footer), open, TRUE, TRUE, 0);
  pw->refresh = gtk_button_new();
  gtk_button_set_image(GTK_BUTTON(pw->refresh), pop_icon("view-refresh-symbolic", 15));
  atk_object_set_name(gtk_widget_get_accessible(pw->refresh), "Rechercher à nouveau");
  gtk_widget_set_tooltip_text(pw->refresh, "Rechercher à nouveau");
  pop_css(pw->refresh, "shell-net-action");
  g_signal_connect(pw->refresh, "clicked", G_CALLBACK(pop_wifi_refresh_click), pw);
  gtk_box_pack_end(GTK_BOX(footer), pw->refresh, FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(v), footer, FALSE, FALSE, 0);
  gtk_container_add(GTK_CONTAINER(pop), v);
  gtk_widget_show_all(pop);
  pop_wifi_busy(pw, TRUE);
  pop_wifi_sync_power(pw);
}

/* ---- dispatch des pages ------------------------------------------------------ */
static gboolean network_settings_page(const char *page, GtkWidget *body) {
  if (!strcmp(page, "Wi-Fi")) {
    wifi_page(body);
    return TRUE;
  }
  if (!strcmp(page, "Réseau")) {
    net_page(body);
    return TRUE;
  }
  if (!strcmp(page, "VPN")) {
    vpn_page(body);
    return TRUE;
  }
  if (!strcmp(page, "Bluetooth")) {
    bt_page(body);
    return TRUE;
  }
  if (!strcmp(page, "Pare-feu")) {
    fw_page(body);
    return TRUE;
  }
  return FALSE;
}
