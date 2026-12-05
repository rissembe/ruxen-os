/* Ruxen Navigateur (WebKitGTK) — onglets dans la barre de titre, barre
   d'outils compacte, adresse arrondie avec état de sécurité, page d'accueil
   aux couleurs de Ruxen. Mode --maps : OpenStreetMap dans une fenêtre dédiée. */
#define _GNU_SOURCE
#include <gtk/gtk.h>
#include <webkit2/webkit2.h>
#include "ruxen-windowing.h"

static GtkWidget *window, *tabs, *strip, *address, *progress, *back_b, *fwd_b,
    *reload_b;
static gboolean maps_mode;
static WebKitWebContext *browser_context;

static const char css[] =
    "#browser {background-color:#fbfaf7;}"
    "headerbar {background-image:none;background-color:#efede7;border:0;"
    "border-radius:14px 14px 0 0;min-height:42px;padding:0 6px 0 8px;box-shadow:none;}"
    "window.maximized headerbar {border-radius:0;}"
    "headerbar button {background-image:none;background-color:transparent;border:0;"
    "box-shadow:none;color:#2b2d36;border-radius:8px;min-width:28px;min-height:28px;}"
    "headerbar button:hover {background-color:rgba(20,22,31,.08);}"
    "headerbar button.rx-wbutton {min-width:40px;min-height:30px;padding:0;border-radius:6px;}"
    "headerbar button.rx-close:hover {background-color:#e0392b;}"
    "headerbar button.rx-close:hover image {color:#fff;}"
    ".rx-tab {background-color:transparent;border-radius:9px 9px 0 0;margin-top:6px;"
    "padding:0 2px 0 10px;min-height:34px;}"
    ".rx-tab:hover {background-color:rgba(20,22,31,.05);}"
    ".rx-tab.active {background-color:#fbfaf7;box-shadow:0 -1px 0 #e39b2d inset;}"
    ".rx-tab label {color:#55534d;font-size:12px;}"
    ".rx-tab.active label {color:#1d1f27;font-weight:600;}"
    ".rx-tab button.tab-title {padding:0 4px;min-height:30px;}"
    ".rx-tab button.tab-title:hover {background-color:transparent;}"
    ".rx-tab button.tab-close {min-width:20px;min-height:20px;padding:0;border-radius:6px;}"
    ".rx-tab button.tab-close image {color:#77746c;}"
    ".toolbar-row {background-color:#fbfaf7;border-bottom:1px solid #ebe8e1;padding:6px 10px;}"
    ".toolbar-row button {background-image:none;background-color:transparent;border:0;"
    "box-shadow:none;border-radius:9px;min-width:32px;min-height:32px;color:#2b2d36;}"
    ".toolbar-row button:hover {background-color:rgba(20,22,31,.07);}"
    ".toolbar-row button:disabled image {color:#c4c0b7;}"
    "entry.address {background-color:#f2f0eb;border:1px solid transparent;border-radius:18px;"
    "min-height:34px;padding:0 14px;color:#1d1f27;box-shadow:none;font-size:13px;}"
    "entry.address:focus {background-color:#fff;border-color:#e39b2d;"
    "box-shadow:0 0 0 3px rgba(227,155,45,.18);}"
    "entry.address image.left {color:#5c7a4a;margin-right:8px;}"
    "entry.address.insecure image.left {color:#a8452f;}"
    "progressbar.page-progress trough {min-height:2px;background:transparent;border:0;}"
    "progressbar.page-progress progress {min-height:2px;background-color:#e39b2d;border:0;border-radius:0;}";

static const char start_page[] =
    "<!doctype html><html lang='fr'><meta charset='utf-8'><title>Nouvel onglet</title><style>"
    ":root{color-scheme:light}*{box-sizing:border-box}"
    "body{margin:0;min-height:100vh;display:grid;place-items:center;"
    "font:16px Inter,system-ui,sans-serif;color:#1d1f27;"
    "background:radial-gradient(1200px 600px at 50% -10%,#fbefd9 0,#fbfaf7 55%)}"
    "main{width:min(640px,88vw);text-align:center;margin-top:-6vh}"
    ".mark{font-weight:800;letter-spacing:.32em;font-size:13px;color:#c97f12;margin-bottom:18px}"
    "h1{font-size:40px;letter-spacing:-.02em;margin:0 0 28px;font-weight:700}"
    "form{display:flex;background:#fff;border:1px solid #e4e1d9;border-radius:28px;"
    "padding:6px 6px 6px 22px;box-shadow:0 12px 32px rgba(20,22,31,.08)}"
    "input{flex:1;border:0;outline:0;font:inherit;background:transparent;color:inherit}"
    "button{border:0;border-radius:22px;padding:12px 22px;font:600 14px Inter,sans-serif;"
    "background:#e39b2d;color:#1b1406;cursor:pointer}"
    "nav{display:flex;gap:14px;justify-content:center;margin-top:34px;flex-wrap:wrap}"
    "nav a{display:block;width:104px;padding:16px 8px;border-radius:16px;background:#fff;"
    "border:1px solid #ebe8e1;color:#1d1f27;text-decoration:none;font-size:13px}"
    "nav a:hover{border-color:#e39b2d}nav b{display:block;font-size:22px;margin-bottom:6px;color:#c97f12}"
    "</style><main><div class='mark'>RUXEN</div><h1>Où allons-nous ?</h1>"
    "<form action='https://duckduckgo.com/'><input name='q' autofocus "
    "placeholder='Rechercher sur le Web ou saisir une adresse'><button>Rechercher</button></form>"
    "<nav><a href='https://fr.wikipedia.org/'><b>W</b>Wikipédia</a>"
    "<a href='https://www.openstreetmap.org/'><b>◎</b>Cartes</a>"
    "<a href='https://www.kernel.org/'><b>λ</b>Noyau Linux</a>"
    "<a href='https://duckduckgo.com/'><b>?</b>DuckDuckGo</a></nav></main></html>";

static WebKitWebView *view(void) {
  GtkWidget *page = gtk_notebook_get_nth_page(
      GTK_NOTEBOOK(tabs), gtk_notebook_get_current_page(GTK_NOTEBOOK(tabs)));
  return page ? WEBKIT_WEB_VIEW(page) : NULL;
}

static void mark_active(void) {
  WebKitWebView *cur = view();
  int n = gtk_notebook_get_n_pages(GTK_NOTEBOOK(tabs));
  for (int i = 0; i < n; i++) {
    GtkWidget *p = gtk_notebook_get_nth_page(GTK_NOTEBOOK(tabs), i);
    GtkWidget *t = g_object_get_data(G_OBJECT(p), "rx-tab");
    if (!t) continue;
    GtkStyleContext *c = gtk_widget_get_style_context(t);
    if (p == GTK_WIDGET(cur)) gtk_style_context_add_class(c, "active");
    else gtk_style_context_remove_class(c, "active");
  }
}

static void sync_address(WebKitWebView *v, GParamSpec *spec, gpointer unused) {
  (void)spec;
  (void)unused;
  const char *title = webkit_web_view_get_title(v);
  GtkWidget *label = g_object_get_data(G_OBJECT(v), "rx-tab-label");
  if (label)
    gtk_label_set_text(GTK_LABEL(label), title && *title ? title : "Nouvel onglet");
  if (v != view())
    return;
  const char *uri = webkit_web_view_get_uri(v);
  gboolean blank = !uri || g_str_has_prefix(uri, "about:");
  if (!gtk_widget_has_focus(address))
    gtk_entry_set_text(GTK_ENTRY(address), blank ? "" : uri);
  gboolean secure = uri && g_str_has_prefix(uri, "https://");
  gtk_entry_set_icon_from_icon_name(
      GTK_ENTRY(address), GTK_ENTRY_ICON_PRIMARY,
      blank ? "edit-find-symbolic"
            : secure ? "channel-secure-symbolic" : "channel-insecure-symbolic");
  gtk_entry_set_icon_tooltip_text(
      GTK_ENTRY(address), GTK_ENTRY_ICON_PRIMARY,
      blank ? NULL : secure ? "Connexion chiffrée" : "Connexion non chiffrée");
  GtkStyleContext *ac = gtk_widget_get_style_context(address);
  if (!blank && !secure) gtk_style_context_add_class(ac, "insecure");
  else gtk_style_context_remove_class(ac, "insecure");
  double f = webkit_web_view_get_estimated_load_progress(v);
  gboolean loading = webkit_web_view_is_loading(v);
  gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(progress), loading ? f : 0);
  gtk_widget_set_opacity(progress, loading ? 1 : 0);
  gtk_widget_set_sensitive(back_b, webkit_web_view_can_go_back(v));
  gtk_widget_set_sensitive(fwd_b, webkit_web_view_can_go_forward(v));
  gtk_button_set_image(GTK_BUTTON(reload_b), gtk_image_new_from_icon_name(
      loading ? "process-stop-symbolic" : "view-refresh-symbolic", GTK_ICON_SIZE_MENU));
  gtk_widget_set_tooltip_text(reload_b, loading ? "Arrêter" : "Actualiser");
  char *wt = g_strdup_printf("%s — %s", title && *title ? title : "Nouvel onglet",
                             maps_mode ? "Cartes" : "Navigateur");
  gtk_window_set_title(GTK_WINDOW(window), wt);
  g_free(wt);
}

static void navigate(GtkEntry *entry, gpointer unused) {
  (void)unused;
  const char *raw = gtk_entry_get_text(entry);
  if (!*raw) return;
  char *uri;
  if (strstr(raw, "://") || g_str_has_prefix(raw, "about:"))
    uri = g_strdup(raw);
  else if (strchr(raw, '.') && !strchr(raw, ' '))
    uri = g_strconcat("https://", raw, NULL);
  else {
    char *q = g_uri_escape_string(raw, NULL, FALSE);
    uri = g_strconcat("https://duckduckgo.com/?q=", q, NULL);
    g_free(q);
  }
  webkit_web_view_load_uri(view(), uri);
  gtk_widget_grab_focus(GTK_WIDGET(view()));
  g_free(uri);
}
static void back(GtkButton *b, gpointer u) { (void)b; (void)u; webkit_web_view_go_back(view()); }
static void forward(GtkButton *b, gpointer u) { (void)b; (void)u; webkit_web_view_go_forward(view()); }
static void reload(GtkButton *b, gpointer u) {
  (void)b; (void)u;
  if (webkit_web_view_is_loading(view())) webkit_web_view_stop_loading(view());
  else webkit_web_view_reload(view());
}
static void go_home(GtkButton *b, gpointer u) {
  (void)b; (void)u;
  webkit_web_view_load_html(view(), start_page, "about:blank");
}

static gboolean failed(WebKitWebView *v, WebKitLoadEvent event, const char *uri,
                       GError *e, gpointer unused) {
  (void)event; (void)unused;
  if (e->domain == WEBKIT_NETWORK_ERROR && e->code == WEBKIT_NETWORK_ERROR_CANCELLED)
    return FALSE;
  if (e->domain == WEBKIT_POLICY_ERROR &&
      e->code == WEBKIT_POLICY_ERROR_FRAME_LOAD_INTERRUPTED_BY_POLICY_CHANGE)
    return FALSE;
  char *message = g_markup_escape_text(e->message, -1);
  char *where = g_markup_escape_text(uri ? uri : "", -1);
  char *html = g_strdup_printf(
      "<!doctype html><html lang='fr'><meta charset='utf-8'><style>"
      "body{margin:0;min-height:100vh;display:grid;place-items:center;font:16px Inter,sans-serif;"
      "background:#fbfaf7;color:#1d1f27}main{max-width:560px;padding:32px}"
      ".k{color:#c97f12;font-weight:800;letter-spacing:.3em;font-size:12px}"
      "h1{font-size:30px;margin:12px 0}p{color:#6b6a66;line-height:1.7}"
      "code{background:#f2f0eb;padding:2px 6px;border-radius:6px;color:#1d1f27;word-break:break-all}"
      "</style><main><div class='k'>CONNEXION</div><h1>Impossible d'atteindre la page</h1>"
      "<p><code>%s</code></p><p>%s</p><p>Vérifiez la connexion dans Paramètres → Réseau, "
      "puis actualisez.</p></main></html>",
      where, message);
  webkit_web_view_load_alternate_html(v, html, uri, NULL);
  g_free(message);
  g_free(where);
  g_free(html);
  return TRUE;
}

static void close_tab(WebKitWebView *v) {
  GtkWidget *t = g_object_get_data(G_OBJECT(v), "rx-tab");
  int i = gtk_notebook_page_num(GTK_NOTEBOOK(tabs), GTK_WIDGET(v));
  if (t) gtk_widget_destroy(t);
  if (i >= 0) gtk_notebook_remove_page(GTK_NOTEBOOK(tabs), i);
  if (!gtk_notebook_get_n_pages(GTK_NOTEBOOK(tabs))) gtk_widget_destroy(window);
  else mark_active();
}
static void tab_close_clicked(GtkButton *b, gpointer v) { (void)b; close_tab(WEBKIT_WEB_VIEW(v)); }
static void tab_select(GtkButton *b, gpointer v) {
  (void)b;
  int i = gtk_notebook_page_num(GTK_NOTEBOOK(tabs), GTK_WIDGET(v));
  if (i >= 0) gtk_notebook_set_current_page(GTK_NOTEBOOK(tabs), i);
}
static gboolean tab_middle(GtkWidget *w, GdkEventButton *e, gpointer v) {
  (void)w;
  if (e->button == 2) { close_tab(WEBKIT_WEB_VIEW(v)); return TRUE; }
  return FALSE;
}

static GtkWidget *popup(WebKitWebView *source, WebKitNavigationAction *action,
                        gpointer unused) {
  (void)action;
  (void)unused;
  WebKitWebView *v = WEBKIT_WEB_VIEW(
      source ? webkit_web_view_new_with_related_view(source)
             : webkit_web_view_new_with_context(browser_context));
  /* Onglet dessiné dans la barre de titre. */
  GtkWidget *tab = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 2),
            *title_b = gtk_button_new(), *title = gtk_label_new("Nouvel onglet"),
            *close = gtk_button_new_from_icon_name("window-close-symbolic", GTK_ICON_SIZE_MENU);
  gtk_style_context_add_class(gtk_widget_get_style_context(tab), "rx-tab");
  gtk_style_context_add_class(gtk_widget_get_style_context(title_b), "tab-title");
  gtk_style_context_add_class(gtk_widget_get_style_context(close), "tab-close");
  gtk_label_set_ellipsize(GTK_LABEL(title), PANGO_ELLIPSIZE_END);
  gtk_label_set_xalign(GTK_LABEL(title), 0);
  gtk_label_set_width_chars(GTK_LABEL(title), 18);
  gtk_label_set_max_width_chars(GTK_LABEL(title), 18);
  gtk_container_add(GTK_CONTAINER(title_b), title);
  gtk_widget_set_tooltip_text(close, "Fermer l'onglet (Ctrl+W)");
  gtk_widget_set_valign(close, GTK_ALIGN_CENTER);
  gtk_box_pack_start(GTK_BOX(tab), title_b, TRUE, TRUE, 0);
  gtk_box_pack_start(GTK_BOX(tab), close, FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(strip), tab, FALSE, FALSE, 0);
  g_object_set_data(G_OBJECT(v), "rx-tab", tab);
  g_object_set_data(G_OBJECT(v), "rx-tab-label", title);
  g_signal_connect(title_b, "clicked", G_CALLBACK(tab_select), v);
  g_signal_connect(title_b, "button-press-event", G_CALLBACK(tab_middle), v);
  g_signal_connect(close, "clicked", G_CALLBACK(tab_close_clicked), v);

  int n = gtk_notebook_append_page(GTK_NOTEBOOK(tabs), GTK_WIDGET(v), NULL);
  g_signal_connect(v, "notify::uri", G_CALLBACK(sync_address), NULL);
  g_signal_connect(v, "notify::title", G_CALLBACK(sync_address), NULL);
  g_signal_connect(v, "notify::estimated-load-progress", G_CALLBACK(sync_address), NULL);
  g_signal_connect(v, "notify::is-loading", G_CALLBACK(sync_address), NULL);
  g_signal_connect(v, "load-failed", G_CALLBACK(failed), NULL);
  g_signal_connect(v, "create", G_CALLBACK(popup), NULL);
  gtk_widget_show_all(tab);
  gtk_widget_show(GTK_WIDGET(v));
  gtk_notebook_set_current_page(GTK_NOTEBOOK(tabs), n);
  mark_active();
  return GTK_WIDGET(v);
}
static WebKitWebView *new_tab(const char *uri) {
  WebKitWebView *v = WEBKIT_WEB_VIEW(popup(NULL, NULL, NULL));
  if (uri)
    webkit_web_view_load_uri(v, uri);
  else
    webkit_web_view_load_html(v, start_page, "about:blank");
  return v;
}
static void add_tab(GtkButton *b, gpointer unused) {
  (void)b;
  (void)unused;
  new_tab(NULL);
  gtk_widget_grab_focus(address);
}
static gboolean after_switch(gpointer unused) {
  (void)unused;
  mark_active();
  if (view()) sync_address(view(), NULL, NULL);
  return G_SOURCE_REMOVE;
}
static void switched(GtkNotebook *n, GtkWidget *page, guint i, gpointer unused) {
  (void)n; (void)i; (void)unused;
  (void)page;
  /* La page courante n'est mise à jour qu'après ce signal. */
  g_idle_add(after_switch, NULL);
}
static gboolean keys(GtkWidget *w, GdkEventKey *e, gpointer unused) {
  (void)w;
  (void)unused;
  if (e->keyval == GDK_KEY_F5) { reload(NULL, NULL); return TRUE; }
  if ((e->state & GDK_MOD1_MASK) && e->keyval == GDK_KEY_Left) { back(NULL, NULL); return TRUE; }
  if ((e->state & GDK_MOD1_MASK) && e->keyval == GDK_KEY_Right) { forward(NULL, NULL); return TRUE; }
  if (!(e->state & GDK_CONTROL_MASK))
    return FALSE;
  switch (e->keyval) {
  case GDK_KEY_l:
    gtk_widget_grab_focus(address);
    gtk_editable_select_region(GTK_EDITABLE(address), 0, -1);
    return TRUE;
  case GDK_KEY_t: add_tab(NULL, NULL); return TRUE;
  case GDK_KEY_w: close_tab(view()); return TRUE;
  case GDK_KEY_r: reload(NULL, NULL); return TRUE;
  case GDK_KEY_Tab: {
    int n = gtk_notebook_get_n_pages(GTK_NOTEBOOK(tabs)),
        i = gtk_notebook_get_current_page(GTK_NOTEBOOK(tabs));
    gtk_notebook_set_current_page(GTK_NOTEBOOK(tabs),
                                  (i + ((e->state & GDK_SHIFT_MASK) ? n - 1 : 1)) % n);
    return TRUE;
  }
  default: return FALSE;
  }
}
static gboolean download_destination(WebKitDownload *d, const char *name,
                                     gpointer unused) {
  (void)unused;
  char *dir = g_build_filename(g_get_home_dir(), "Téléchargements", NULL);
  g_mkdir_with_parents(dir, 0700);
  char *base = g_path_get_basename(name),
       *path = g_build_filename(dir, base, NULL);
  for (int i = 1; g_file_test(path, G_FILE_TEST_EXISTS) && i < 10000; i++) {
    g_free(path);
    char *number = g_strdup_printf("%d-%s", i, base);
    path = g_build_filename(dir, number, NULL);
    g_free(number);
  }
  char *uri = g_filename_to_uri(path, NULL, NULL);
  webkit_download_set_destination(d, uri);
  g_free(uri);
  g_free(path);
  g_free(base);
  g_free(dir);
  return TRUE;
}
static void download(WebKitWebContext *c, WebKitDownload *d, gpointer unused) {
  (void)c;
  (void)unused;
  g_signal_connect(d, "decide-destination", G_CALLBACK(download_destination), NULL);
}
static GtkWidget *tool(const char *icon, const char *tip, GCallback cb) {
  GtkWidget *b = gtk_button_new_from_icon_name(icon, GTK_ICON_SIZE_MENU);
  gtk_widget_set_tooltip_text(b, tip);
  gtk_widget_set_can_focus(b, FALSE);
  g_signal_connect(b, "clicked", cb, NULL);
  return b;
}
int main(int argc, char **argv) {
  gtk_init(&argc, &argv);
  maps_mode = argc > 1 && !strcmp(argv[1], "--maps");
  char *data_dir = g_build_filename(g_get_user_data_dir(), "ruxen",
                                    maps_mode ? "maps" : "browser", NULL),
       *cache_dir = g_build_filename(g_get_user_cache_dir(), "ruxen",
                                     maps_mode ? "maps" : "browser", NULL);
  WebKitWebsiteDataManager *manager = webkit_website_data_manager_new(
      "base-data-directory", data_dir, "base-cache-directory", cache_dir, NULL);
  browser_context = webkit_web_context_new_with_website_data_manager(manager);
  webkit_web_context_set_sandbox_enabled(browser_context, TRUE);
  g_object_unref(manager);
  g_free(data_dir);
  g_free(cache_dir);

  GtkCssProvider *provider = gtk_css_provider_new();
  gtk_css_provider_load_from_data(provider, css, -1, NULL);
  gtk_style_context_add_provider_for_screen(gdk_screen_get_default(),
                                            GTK_STYLE_PROVIDER(provider),
                                            GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
  window = gtk_window_new(GTK_WINDOW_TOPLEVEL);
  gtk_widget_set_name(window, "browser");
  gtk_window_set_title(GTK_WINDOW(window), maps_mode ? "Cartes" : "Navigateur");
  GdkVisual *visual = gdk_screen_get_rgba_visual(gdk_screen_get_default());
  if (visual) gtk_widget_set_visual(window, visual);

  /* Barre de titre : onglets + bouton nouvel onglet ; boutons de fenêtre Ruxen. */
  GtkWidget *bar = gtk_header_bar_new();
  strip = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 2);
  gtk_widget_set_valign(strip, GTK_ALIGN_END);
  GtkWidget *tabs_row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
  gtk_box_pack_start(GTK_BOX(tabs_row), strip, FALSE, FALSE, 0);
  GtkWidget *plus = tool("list-add-symbolic", "Nouvel onglet (Ctrl+T)", G_CALLBACK(add_tab));
  gtk_widget_set_valign(plus, GTK_ALIGN_CENTER);
  gtk_box_pack_start(GTK_BOX(tabs_row), plus, FALSE, FALSE, 0);
  gtk_header_bar_pack_start(GTK_HEADER_BAR(bar), tabs_row);
  gtk_header_bar_set_custom_title(GTK_HEADER_BAR(bar), gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0));
  gtk_window_set_titlebar(GTK_WINDOW(window), bar);
  rx_window_setup(GTK_WINDOW(window), GTK_HEADER_BAR(bar), 1180, 760);

  /* Barre d'outils : navigation + adresse. */
  GtkWidget *outer = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0),
            *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
  gtk_style_context_add_class(gtk_widget_get_style_context(row), "toolbar-row");
  back_b = tool("go-previous-symbolic", "Précédent (Alt+←)", G_CALLBACK(back));
  fwd_b = tool("go-next-symbolic", "Suivant (Alt+→)", G_CALLBACK(forward));
  reload_b = tool("view-refresh-symbolic", "Actualiser", G_CALLBACK(reload));
  GtkWidget *home = tool("go-home-symbolic", "Accueil", G_CALLBACK(go_home));
  gtk_box_pack_start(GTK_BOX(row), back_b, FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(row), fwd_b, FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(row), reload_b, FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(row), home, FALSE, FALSE, 0);
  address = gtk_entry_new();
  gtk_style_context_add_class(gtk_widget_get_style_context(address), "address");
  gtk_entry_set_placeholder_text(GTK_ENTRY(address), "Rechercher ou saisir une adresse");
  gtk_entry_set_icon_from_icon_name(GTK_ENTRY(address), GTK_ENTRY_ICON_PRIMARY,
                                    "edit-find-symbolic");
  gtk_widget_set_margin_start(address, 6);
  gtk_widget_set_margin_end(address, 6);
  gtk_box_pack_start(GTK_BOX(row), address, TRUE, TRUE, 0);
  g_signal_connect(address, "activate", G_CALLBACK(navigate), NULL);
  gtk_box_pack_start(GTK_BOX(outer), row, FALSE, FALSE, 0);
  progress = gtk_progress_bar_new();
  gtk_style_context_add_class(gtk_widget_get_style_context(progress), "page-progress");
  gtk_box_pack_start(GTK_BOX(outer), progress, FALSE, FALSE, 0);
  tabs = gtk_notebook_new();
  gtk_notebook_set_show_tabs(GTK_NOTEBOOK(tabs), FALSE);
  gtk_notebook_set_show_border(GTK_NOTEBOOK(tabs), FALSE);
  gtk_box_pack_start(GTK_BOX(outer), tabs, TRUE, TRUE, 0);
  gtk_container_add(GTK_CONTAINER(window), outer);

  g_signal_connect(tabs, "switch-page", G_CALLBACK(switched), NULL);
  g_signal_connect(window, "key-press-event", G_CALLBACK(keys), NULL);
  g_signal_connect(window, "destroy", G_CALLBACK(gtk_main_quit), NULL);
  g_signal_connect(browser_context, "download-started", G_CALLBACK(download), NULL);
  gtk_window_set_icon_from_file(GTK_WINDOW(window),
                                maps_mode ? "/usr/share/ruxen/ruxen-maps.svg"
                                          : "/usr/share/ruxen/ruxen-browser.svg",
                                NULL);
  gtk_widget_show_all(window);
  new_tab(maps_mode  ? "https://www.openstreetmap.org/"
          : argc > 1 ? argv[1]
                     : NULL);
  gtk_main();
  return 0;
}
