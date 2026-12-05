#define _GNU_SOURCE
#include <dirent.h>
#include <glib/gstdio.h>
#include <gtk/gtk.h>
#include <math.h>
#include <pwd.h>
#include <stdio.h>
#include <string.h>
#include <sys/statvfs.h>
#include <sys/utsname.h>
#include <time.h>
#include <unistd.h>
#include <vte/vte.h>
#include "ruxen-windowing.h"
#include "ruxen-avatar.h"

/* Les données fictives ne sont accessibles que dans un binaire de test. */
static gboolean rx_test_demo(void) {
#ifdef RUXEN_TEST_FIXTURES
  return g_strcmp0(g_getenv("RUXEN_WIDGETS_DEMO"), "1") == 0;
#else
  return FALSE;
#endif
}

static GtkWidget *window, *file_view, *location, *editor, *info, *active_nav;
static GtkWidget *settings_root; /* conteneur fixe ; settings_body est recréé à chaque page */
static GtkWidget *settings_body, *launcher_empty,
    *launcher_search;
static GHashTable *settings_navs;
static char *current, *document;
static GtkWidget *file_list, *file_stack;
static GPtrArray *file_history;
static int history_index = -1;
static gboolean history_replay, show_hidden;
static const char *launcher_initial_query = "";
static const char *mode = "--panel";
static char *pref_string(const char *key, const char *fallback);
static const char css[] =
    "* {font-family:Inter,Sans; font-size:14px;}"
    "window {background-color:#f7f5f0;color:#1d1f27;}"
    ".solid-csd decoration {border:0;box-shadow:none;}"
    "button {border-radius:9px;border:1px solid #e4e1d9;background-image:none;background-color:#fff;padding:7px 12px;color:#1d1f27;box-shadow:none;}"
    "button:hover {background-color:#f4f2ed;} button:active {background-color:#ebe8e1;}"
    "button.suggested-action {background-color:#e39b2d;color:#1b1406;border-color:transparent;}"
    ".rail {background-color:#efece5;border:0;border-right:1px solid #e6e2d9;padding:18px 12px;}"
    ".nav-button {border:0;background-color:transparent;box-shadow:none;color:#2b2d36;padding:8px 12px;border-radius:9px;}"
    ".nav-button:hover {background-color:rgba(20,22,31,.05);}"
    ".nav-button.active {background-color:#fbefd9;color:#8a5a0b;font-weight:600;}"
    ".nav-button.active image {color:#c97f12;}"
    ".section-title {font-size:12px;font-weight:600;color:#8a877f;padding:6px 4px 2px;letter-spacing:.2px;}"
    ".rail .section-title {padding:0 12px 8px;}"
    ".card {background-color:#fff;border:0;border-radius:12px;padding:16px 18px;box-shadow:0 0 0 1px rgba(20,22,31,.06);}"
    ".group {background-color:#fff;border-radius:12px;box-shadow:0 0 0 1px rgba(20,22,31,.06);}"
    ".group > .group-row {padding:14px 18px;border-bottom:1px solid #f0ede6;}"
    ".group > .group-row:last-child {border-bottom:0;}"
    ".content-surface {background-color:#fff;border:0;border-radius:12px;}"
    ".settings-body {background-color:#f7f5f0;padding:28px 32px 32px;}"
    /* Fenêtres RGBA : un viewport non peint laisse voir du noir autour du
       contenu. Les pages défilantes le peignent de la couleur de la fenêtre. */
    ".page-scroll, .page-scroll viewport {background-color:#f7f5f0;}"
    ".row-title {font-weight:600;color:#1d1f27;}"
    "list.store-list {background-color:#fff;border-radius:12px;box-shadow:0 0 0 1px rgba(20,22,31,.06);}"
    "list.store-list > row {padding:0;border-bottom:1px solid #f0ede6;border-radius:0;}"
    "list.store-list > row:last-child {border-bottom:0;}"
    "list.store-list > row:hover {background-color:#fbfaf7;}"
    "list.store-list .group-row {padding:12px 18px;}"
    ".title {font-size:26px;font-weight:700;color:#14161f;} .muted {color:#77756e;}"
    "entry {background-color:#fff;border:1px solid #e4e1d9;border-radius:9px;padding:8px 10px;}"
    "entry:focus {border-color:#e39b2d;box-shadow:0 0 0 3px rgba(227,155,45,.18);}"
    "combobox button {background-color:#f4f2ed;border-color:transparent;}"
    "iconview {background-color:#fff;} iconview:selected {background-color:#fbefd9;color:#3d2a07;}"
    "scale highlight {background-color:#e39b2d;} scale slider {background-color:#fff;border:1px solid #d9d5cc;}"
    ".wall-tile {background:transparent;border:0;padding:0;box-shadow:none;}"
    ".wall-tile:hover {background:transparent;}"
    ".wall-tile label {color:#4a4943;font-size:12px;}"
    ".avatar-button {border-radius:999px;padding:0;border:0;background:transparent;}"
    "#panel {background-color:#20283f;color:#eef3ff;border:1px solid #44506b;border-radius:22px;}"
    ".panel-button {background-image:none;box-shadow:none;outline:none;background-color:transparent;border:0;color:#f3f6fc;padding:6px;border-radius:11px;min-width:42px;min-height:42px;}"
    ".panel-button:hover {background-color:rgba(255,255,255,.10);}"
    ".launcher-button {background-image:none;box-shadow:none;background-color:transparent;border:0;border-radius:11px;padding:7px;min-width:42px;min-height:42px;}"
    ".panel-search {background-color:rgba(255,255,255,.08);border:1px solid rgba(255,255,255,.12);border-radius:12px;color:#f3f6fc;padding:9px 14px;min-height:22px;}"
    ".panel-clock {color:#e8edf7;font-size:13px;font-weight:600;}"
    "#launcher {background-color:rgba(20,22,31,.94);color:#f4f2ed;border:1px solid rgba(255,255,255,.10);border-radius:12px;padding:12px;}"
    ".launcher-title {font-size:19px;font-weight:700;color:#fbfaf7;}"
    ".launcher-search {background-color:rgba(255,255,255,.08);border:1px solid rgba(255,255,255,.12);border-radius:14px;color:#fff;padding:12px 16px;}"
    ".launcher-search:focus {border-color:#e39b2d;}"
    ".launcher-card {background-color:rgba(255,255,255,.04);border:1px solid rgba(255,255,255,.07);border-radius:15px;padding:14px;}"
    ".launcher-card-title {font-size:15px;font-weight:700;color:#fbfaf7;padding:3px 4px 10px;}"
    ".launcher-app label,.launcher-action label {color:#f4f2ed;}"
    "button.launcher-app {background-image:none;box-shadow:none;background-color:transparent;border:0;border-radius:12px;color:#f4f2ed;padding:10px 6px;}"
    "button.launcher-app:hover {background-color:rgba(255,255,255,.08);}"
    "button.launcher-action {background-image:none;box-shadow:none;background-color:rgba(255,255,255,.05);border:0;border-radius:12px;color:#f4f2ed;padding:10px 12px;}"
    "button.launcher-action:hover {background-color:rgba(255,255,255,.10);}"
    "#statusbar, #panel {background-image:none;} #statusbar decoration, #panel decoration {box-shadow:none;border:0;margin:0;padding:0;}"
    "#statusbar {margin:0;padding:0;border:0;border-radius:0;}"
    "#statusbar .panel-button {min-width:24px;min-height:20px;padding:2px 6px;border-radius:6px;}"
    ".panel-button image {background-color:transparent;}"
    "#launcher list, #launcher list row {background:transparent;color:#f4f2ed;border:0;} #launcher list row {border-radius:10px;} #launcher list row:selected {background:rgba(227,155,45,.28);}"
    "#launcher .result-title {font-weight:600;color:#fbfaf7;} #launcher .result-subtitle {font-size:12px;color:#b9b5ac;}"
    "#launcher .launcher-detail {background:rgba(255,255,255,.05);border:1px solid rgba(255,255,255,.08);border-radius:18px;padding:22px;} #launcher .launcher-detail label {color:#e7e4dd;}"
    "popover, menu, .menu {background-color:#fbfaf7;border-radius:10px;}"
    "menuitem:hover {background-color:#fbefd9;color:#3d2a07;}"
    "tooltip {background-color:rgba(20,22,31,.92);color:#fbfaf7;border-radius:7px;}"
    "scrollbar slider {background-color:rgba(20,22,31,.22);border-radius:6px;min-width:6px;}";
/* Identité Ruxen : encre #14161f, surfaces chaudes, accent ambre #e39b2d. */
/* Fenêtre = un seul bloc : GTK ne dessine ni coins, ni ombre, ni marge ;
   picom arrondit et ombre la fenêtre entière, contenu compris (coins nets,
   aucun cadre). La barre de titre prend la couleur du corps, et la colonne
   latérale y monte jusqu'en haut (dégradé à sa largeur exacte). */
static const char modern_css[]=
    "window.csd, window.normal {border-radius:0;}"
    "decoration, .solid-csd decoration, .csd decoration {border-radius:0;border:0;box-shadow:none;margin:0;padding:0;}"
    "headerbar {background-image:none;background-color:#f7f5f0;border:0;border-radius:0;min-height:44px;padding:0 6px 0 14px;box-shadow:none;}"
    "headerbar .window-title {color:#1d1f27;font-size:14px;font-weight:600;}"
    "headerbar .window-subtitle {color:#8a877f;font-size:11px;}"
    "headerbar button {color:#2b2d36;background-image:none;background-color:transparent;border:0;border-radius:8px;box-shadow:none;min-width:28px;min-height:28px;}"
    "headerbar button:hover {background-color:rgba(20,22,31,.07);}"
    "headerbar button image {color:#2b2d36;}"
    ".rx-wcontrols {margin-left:8px;}"
    "headerbar button.rx-wbutton {min-width:40px;min-height:30px;padding:0;border-radius:6px;}"
    "headerbar button.rx-wbutton:hover {background-color:rgba(20,22,31,.09);}"
    "headerbar button.rx-wbutton:active {background-color:rgba(20,22,31,.16);}"
    "headerbar button.rx-close:hover {background-color:#e0392b;}"
    "headerbar button.rx-close:hover image {color:#fff;}"
    "headerbar button.rx-close:active {background-color:#b92a1e;}"
    "popover.rx-snap {background-color:#fbfaf7;border:1px solid #e4e1d9;border-radius:14px;padding:2px;}"
    ".rx-snap-title {color:#6b6a66;font-size:11px;font-weight:600;margin:0 10px;}"
    "button.rx-zone {background-image:none;background-color:#f2f0eb;border:1px solid #e4e1d9;border-radius:8px;padding:4px;box-shadow:none;}"
    "button.rx-zone:hover {background-color:#fbefd9;border-color:#e39b2d;}"
    "#panel, #statusbar {background-color:transparent;background-image:none;border:0;}"
    "#dock-pill {background-color:rgba(20,22,31,.78);border:1px solid rgba(255,255,255,.10);border-radius:22px;}"
    "#dock-pill .dock-start {border-right:1px solid rgba(255,255,255,.12);margin-right:6px;padding-right:6px;}"
    "#dock-pill.dock-vertical .dock-start {border-right:0;margin-right:0;padding-right:0;border-bottom:1px solid rgba(255,255,255,.12);margin-bottom:6px;padding-bottom:6px;}"
    ".dock-tip {color:#fbfaf7;background-color:rgba(20,22,31,.94);border-radius:7px;padding:5px 9px;}"
    "#dock-pill .panel-button {border-radius:14px;min-width:46px;min-height:46px;padding:5px;border:0;}"
    "#dock-pill .panel-button:hover {background-color:rgba(255,255,255,.10);}"
    "#dock-pill .panel-button.active-app {background-color:rgba(255,255,255,.08);border:0;}"
    "#dock-pill .dock-separator {background-color:rgba(255,255,255,.14);min-width:1px;margin:8px 2px;}"
    "#settings-window .rail {padding-top:6px;}"
    "#settings-window headerbar {background-image:linear-gradient(to right,#efece5 0px,#efece5 231px,#e6e2d9 231px,#e6e2d9 232px,transparent 232px);}"
    ".suggested-action {background-image:none;background-color:#e39b2d;border-color:transparent;color:#1b1406;}"
    ".suggested-action:hover {background-color:#ecab45;}"
    ".file-card-title {font-weight:600;font-size:17px;}"
    ".recent-tile {background-color:#f2f0eb;border:0;border-radius:14px;padding:12px;}"
    ".desktop-icon {background:transparent;border:1px solid transparent;border-radius:12px;}"
    ".desktop-icon.selected {background-color:rgba(227,155,45,.32);border-color:rgba(255,236,200,.7);}"
    ".desktop-icon label {color:#fff;font-size:13px;text-shadow:0 1px 3px #11131b;}"
    "#files-window, #files-window * {font-family:Manrope,Sans;color:#14161f;}"
    "#files-window headerbar#files-header {background-image:none;background-color:#e3e1da;border-bottom:1px solid #d6d3ca;min-height:51px;padding:0 14px;}"
    "#files-window headerbar button {font-size:13px;font-weight:700;min-height:0;}"
    "#files-window headerbar .files-tab {margin-top:10px;padding:9px 14px;border:0;border-radius:10px 10px 0 0;background-color:transparent;color:#4a4c57;}"
    "#files-window headerbar .files-tab.current {background-color:#fbfaf7;color:#14161f;}"
    "#files-window headerbar .files-new {min-height:0;min-width:0;background-color:#fbfaf7;border:1px solid #c9c5ba;padding:7px 12px;border-radius:10px;}"
    "#files-window headerbar entry {background:#fbfaf7;border:1px solid #d6d3ca;border-radius:12px;padding:0 12px;min-height:32px;font-size:13px;}"
    "#files-window .rail-column {background:#fbfaf7;border-right:1px solid #e2dfd6;}"
    "#files-window .rail-column viewport {padding:0;background:transparent;border:0;}"
    "#files-window .rail {padding:18px 14px;border:0;background:transparent;}"
    "#files-window .nav-button {padding:9px 12px;border:0;min-height:0;font-size:14px;background:transparent;}"
    "#files-window .nav-button.active {background:#ece9e1;color:#14161f;font-weight:700;}"
    "#files-window .section-title {font-size:12px;font-weight:800;color:#5c5e69;padding:16px 12px 6px;margin:0;}"
    "#files-window .files-brand {padding:4px 10px 14px;}"
    "#files-window .files-brand label {font-size:18px;font-weight:800;}"
    "#files-window .files-brand-mark {background:#e39b2d;border-radius:9px;}"
    "#files-window .files-add-location {background:transparent;border:0;color:#8a5200;font-weight:700;padding:9px 12px;min-height:0;}"
    "#files-window .files-add-location label {color:#8a5200;}"
    "#files-window .files-eject {background:transparent;border:0;padding:0;min-height:0;}"
    "#files-window .files-eject label {font-size:12px;color:#5c5e69;}"
    "#files-window .files-storage {background:#f1eee6;border:0;box-shadow:none;padding:12px;border-radius:14px;}"
    "#files-window .files-storage label {font-size:12px;font-weight:700;}"
    "#files-window .files-storage progressbar trough {background:#dcd8cd;border:0;min-height:6px;border-radius:9px;}"
    "#files-window .files-storage progressbar progress {background:#14161f;border:0;min-height:6px;border-radius:9px;}"
    "#files-window .files-home-card {background:#fff;border:1px solid #e8e5dc;box-shadow:none;border-radius:20px;padding:18px 20px;}"
    "#files-window .file-card-title {font-size:16px;font-weight:800;}"
    "#files-window .files-quick {background:transparent;border:0;box-shadow:none;padding:6px;min-width:0;min-height:0;}"
    "#files-window .files-quick label {font-size:13px;font-weight:600;}"
    "#files-window flowbox, #files-window flowboxchild {padding:0;background:transparent;}"
    "#files-window .files-action-icon {background:#f3f1eb;border-radius:18px;}"
    "#files-window .files-filter {background:#f3f1eb;border:0;border-radius:999px;padding:5px 12px;min-width:0;min-height:0;}"
    "#files-window .files-filter label {font-size:13px;font-weight:600;}"
    "#files-window .files-filter:checked {background:#14161f;color:#fff;}"
    "#files-window .files-filter:checked label {color:#fff;font-weight:700;}"
    "#files-window .files-recents {background:#fff;font-size:14px;-GtkTreeView-horizontal-separator:0;-GtkTreeView-vertical-separator:0;}"
    "#files-window .files-recents header button {background:#fff;border:0;padding:8px 10px 4px;box-shadow:none;min-height:0;}"
    "#files-window .files-recents header button label {font-size:12px;font-weight:700;color:#5c5e69;}"
    "#files-window .files-recents.view {border:0;}"
    "#files-window .files-recents.view.cell {border-top:1px solid #f0eee8;}"
    "#files-window scrolledwindow {border:0;}"
    "#files-window headerbar .files-tab label {color:#4a4c57;}"
    "#files-window headerbar .files-tab.current label {color:#14161f;}"
    "#files-window .files-recents.view {color:#4a4c57;}"
    "#files-window headerbar .files-menu {min-width:0;padding:8px;}"
    "#files-window headerbar .files-tab {font-weight:600;} #files-window headerbar .files-tab.current {font-weight:700;}"
    "#files-window iconview {background:transparent;} #files-window iconview:selected, #files-window treeview:selected {background:#ece9e1;color:#14161f;}";
static void launch(const char *command) {
  GError *error = NULL;
  if (!g_spawn_command_line_async(command, &error)) {
    GtkWidget *d = gtk_message_dialog_new(
        GTK_WINDOW(window), GTK_DIALOG_DESTROY_WITH_PARENT, GTK_MESSAGE_ERROR,
        GTK_BUTTONS_CLOSE, "%s", error->message);
    gtk_dialog_run(GTK_DIALOG(d));
    gtk_widget_destroy(d);
    g_error_free(error);
  }
}
static void clicked(GtkButton *button, gpointer command) {
  (void)button;
  launch(command);
}
static GtkWidget *label(const char *text, const char *style) {
  GtkWidget *w = gtk_label_new(text);
  gtk_widget_set_halign(w, GTK_ALIGN_START);
  if (style)
    gtk_style_context_add_class(gtk_widget_get_style_context(w), style);
  gtk_label_set_line_wrap(GTK_LABEL(w), TRUE);
  return w;
}
static GtkWidget *box(int vertical, int spacing) {
  return gtk_box_new(vertical ? GTK_ORIENTATION_VERTICAL
                              : GTK_ORIENTATION_HORIZONTAL,
                     spacing);
}
static GtkWidget *button(const char *text, const char *command) {
  GtkWidget *b = gtk_button_new_with_label(text);
  if (command)
    g_signal_connect(b, "clicked", G_CALLBACK(clicked), (gpointer)command);
  return b;
}
static GtkWidget *nav_button(const char *text,const char *icon) {
  GtkWidget *item=gtk_button_new(),*row=box(0,12),*image=gtk_image_new_from_icon_name(icon,GTK_ICON_SIZE_MENU),*caption=gtk_label_new(text);
  gtk_widget_set_size_request(image,22,22);gtk_label_set_xalign(GTK_LABEL(caption),0);gtk_label_set_ellipsize(GTK_LABEL(caption),PANGO_ELLIPSIZE_END);gtk_label_set_max_width_chars(GTK_LABEL(caption),22);gtk_widget_set_hexpand(caption,TRUE);
  gtk_box_pack_start(GTK_BOX(row),image,FALSE,FALSE,0);gtk_box_pack_start(GTK_BOX(row),caption,TRUE,TRUE,0);gtk_container_add(GTK_CONTAINER(item),row);
  gtk_button_set_relief(GTK_BUTTON(item),GTK_RELIEF_NONE);gtk_style_context_add_class(gtk_widget_get_style_context(item),"nav-button");gtk_widget_set_halign(item,GTK_ALIGN_FILL);return item;
}
static void nav_select(GtkWidget *b) {
  if (active_nav)
    gtk_style_context_remove_class(gtk_widget_get_style_context(active_nav),
                                   "active");
  active_nav = b;
  if (active_nav)
    gtk_style_context_add_class(gtk_widget_get_style_context(active_nav),
                                "active");
}
static GtkWidget *heading(const char *title, const char *subtitle) {
  GtkWidget *b = box(1, 5);
  gtk_box_pack_start(GTK_BOX(b), label(title, "title"), FALSE, FALSE, 0);
  if (subtitle)
    gtk_box_pack_start(GTK_BOX(b), label(subtitle, "muted"), FALSE, FALSE, 0);
  return b;
}
static GtkWidget *window_subtitle;
static void app_window(const char *name, int width, int height) {
  window = gtk_window_new(GTK_WINDOW_TOPLEVEL);
  GdkVisual *visual = gdk_screen_get_rgba_visual(gdk_screen_get_default());
  if (visual)
    gtk_widget_set_visual(window, visual);
  gtk_window_set_title(GTK_WINDOW(window), name);
  GtkWidget *h = gtk_header_bar_new(), *title = box(1, 1),
            *identity = box(0, 10);
  const char *icon = !strcmp(name, "Fichiers")     ? "system-file-manager"
                     : !strcmp(name, "Paramètres") ? "ruxen-settings"
                     : !strcmp(name, "Terminal")   ? "ruxen-terminal"
                                                   : "applications-other";
  GtkWidget *image = gtk_image_new_from_icon_name(icon, GTK_ICON_SIZE_DND);
  GtkWidget *main_title = label(name, "window-title"),
            *subtitle = label("Ruxen OS", "window-subtitle");
  gtk_widget_set_valign(image, GTK_ALIGN_CENTER);
  gtk_box_pack_start(GTK_BOX(title), main_title, FALSE, FALSE, 0);
  if (!strcmp(name, "Terminal")) {
    window_subtitle = subtitle;
    gtk_label_set_ellipsize(GTK_LABEL(subtitle), PANGO_ELLIPSIZE_END);
    gtk_label_set_max_width_chars(GTK_LABEL(subtitle), 30);
    gtk_box_pack_start(GTK_BOX(title), subtitle, FALSE, FALSE, 0);
  } else {
    window_subtitle = NULL;
    g_object_ref_sink(subtitle); g_object_unref(subtitle);
  }
  g_object_ref_sink(image);g_object_unref(image);
  gtk_box_pack_start(GTK_BOX(identity), title, FALSE, FALSE, 0);
  gtk_header_bar_set_title(GTK_HEADER_BAR(h), name);
  gtk_header_bar_set_custom_title(GTK_HEADER_BAR(h),
                                  gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0));
  gtk_widget_set_valign(identity, GTK_ALIGN_CENTER);
  if (strcmp(name, "Fichiers")) gtk_header_bar_pack_start(GTK_HEADER_BAR(h), identity);
  else { g_object_ref_sink(identity); g_object_unref(identity); gtk_widget_set_name(h,"files-header"); }
  gtk_window_set_titlebar(GTK_WINDOW(window), h);
  rx_window_setup(GTK_WINDOW(window), GTK_HEADER_BAR(h), width, height);
  gtk_window_set_title(GTK_WINDOW(window), name);
  g_signal_connect(window, "destroy", G_CALLBACK(gtk_main_quit), NULL);
}
static void rx_install_open(const char *path);
static void rx_existing_light(GtkWidget *w);
#include "ruxen-feedback.h"
#include "ruxen-files-actions.h"
#include "ruxen-storage.h"
#include "ruxen-files-view.h"
#include "ruxen-rux-installer.h"
static void terminal_spawned(VteTerminal *term, GPid pid, GError *error,
                             gpointer unused) {
  (void)pid;
  (void)unused;
  if (error) {
    char *message = g_strdup_printf(
        "\r\nImpossible d’ouvrir le terminal : %s\r\n", error->message);
    vte_terminal_feed(term, message, -1);
    g_free(message);
  }
}
/* Ctrl+C copie quand du texte est sélectionné (sinon le terminal reçoit
   l'interruption), Ctrl+V colle ; Ctrl+Maj+C/V marchent toujours.
   Désactivable : Paramètres > Clavier (term-ctrl-cv=0). */
static gboolean terminal_keys(GtkWidget *w, GdkEventKey *e, gpointer cv) {
  VteTerminal *t = VTE_TERMINAL(w);
  guint mods = e->state & gtk_accelerator_get_default_mod_mask();
  guint k = gdk_keyval_to_lower(e->keyval);
  gboolean ctrl = mods == GDK_CONTROL_MASK, ctrl_shift = mods == (GDK_CONTROL_MASK | GDK_SHIFT_MASK);
  if ((ctrl_shift || (ctrl && GPOINTER_TO_INT(cv))) && k == GDK_KEY_c) {
    if (vte_terminal_get_has_selection(t)) {
      vte_terminal_copy_clipboard_format(t, VTE_FORMAT_TEXT);
      vte_terminal_unselect_all(t);
      return TRUE;
    }
    return ctrl_shift;
  }
  if ((ctrl_shift || (ctrl && GPOINTER_TO_INT(cv))) && k == GDK_KEY_v) {
    vte_terminal_paste_clipboard(t);
    return TRUE;
  }
  if (ctrl_shift && k == GDK_KEY_a) { vte_terminal_select_all(t); return TRUE; }
  if (ctrl && (k == GDK_KEY_plus || k == GDK_KEY_equal || k == GDK_KEY_KP_Add)) {
    vte_terminal_set_font_scale(t, MIN(vte_terminal_get_font_scale(t) * 1.1, 4)); return TRUE;
  }
  if (ctrl && (k == GDK_KEY_minus || k == GDK_KEY_KP_Subtract)) {
    vte_terminal_set_font_scale(t, MAX(vte_terminal_get_font_scale(t) / 1.1, .4)); return TRUE;
  }
  if (ctrl && k == GDK_KEY_0) { vte_terminal_set_font_scale(t, 1); return TRUE; }
  if (ctrl_shift && k == GDK_KEY_n) { launch("/usr/bin/ruxen-desktop --terminal-new"); return TRUE; }
  return FALSE;
}
static void terminal_menu_copy(GtkMenuItem *i, gpointer t) { (void)i; vte_terminal_copy_clipboard_format(t, VTE_FORMAT_TEXT); }
static void terminal_menu_paste(GtkMenuItem *i, gpointer t) { (void)i; vte_terminal_paste_clipboard(t); }
static void terminal_menu_all(GtkMenuItem *i, gpointer t) { (void)i; vte_terminal_select_all(t); }
static gboolean terminal_button(GtkWidget *w, GdkEventButton *e, gpointer u) {
  (void)u;
  if (e->type != GDK_BUTTON_PRESS || e->button != 3) return FALSE;
  GtkWidget *m = gtk_menu_new();
  const char *names[] = {"Copier", "Coller", "Tout sélectionner"};
  GCallback cbs[] = {G_CALLBACK(terminal_menu_copy), G_CALLBACK(terminal_menu_paste), G_CALLBACK(terminal_menu_all)};
  for (int i = 0; i < 3; i++) {
    GtkWidget *it = gtk_menu_item_new_with_label(names[i]);
    if (i == 0) gtk_widget_set_sensitive(it, vte_terminal_get_has_selection(VTE_TERMINAL(w)));
    g_signal_connect(it, "activate", cbs[i], w);
    gtk_menu_shell_append(GTK_MENU_SHELL(m), it);
  }
  gtk_widget_show_all(m);
  gtk_menu_popup_at_pointer(GTK_MENU(m), (GdkEvent *)e);
  return TRUE;
}
static void terminal_title(VteTerminal *t, gpointer u) {
  (void)u;
  const char *title = vte_terminal_get_window_title(t);
  /* Le titre de la fenêtre reste « Terminal » (dock, gestionnaire de
     fenêtres) ; le titre envoyé par le shell va dans le sous-titre. */
  if (window_subtitle)
    gtk_label_set_text(GTK_LABEL(window_subtitle), title && *title ? title : "Ruxen OS");
}
static void terminal_exited(VteTerminal *t, int status, gpointer u) {
  (void)t; (void)status; (void)u;
  gtk_widget_destroy(window);
}
static void terminal(void) {
  app_window("Terminal", 860, 540);
  GtkWidget *t = vte_terminal_new();
  GdkRGBA bg = {.071, .078, .098, 1}, fg = {.91, .90, .87, 1};
  /* Palette Ruxen (16 couleurs) : lisible sur le fond encre. */
  const char *hex[16] = {"#1b1d24", "#e5604f", "#5cb87f", "#e9b25c", "#5b96f7", "#b197f9", "#2bb7c7", "#d9d6cf",
                         "#4a4e5c", "#f07a6a", "#7dd39c", "#f3c98a", "#86b2fa", "#cbb6fb", "#5fd0dc", "#fbfaf7"};
  GdkRGBA pal[16];
  for (int i = 0; i < 16; i++) gdk_rgba_parse(&pal[i], hex[i]);
  vte_terminal_set_colors(VTE_TERMINAL(t), &fg, &bg, pal, 16);
  GdkRGBA cursor;
  gdk_rgba_parse(&cursor, "#e39b2d");
  vte_terminal_set_color_cursor(VTE_TERMINAL(t), &cursor);
  vte_terminal_set_cursor_blink_mode(VTE_TERMINAL(t), VTE_CURSOR_BLINK_ON);
  char *mono = pref_string("font-mono", "JetBrains Mono"), *size = pref_string("font-size", "10");
  char *spec = g_strdup_printf("%s %d", mono, atoi(size) + 2);
  PangoFontDescription *font = pango_font_description_from_string(spec);
  vte_terminal_set_font(VTE_TERMINAL(t), font);
  pango_font_description_free(font);
  g_free(spec); g_free(mono); g_free(size);
  vte_terminal_set_scrollback_lines(VTE_TERMINAL(t), 20000);
  vte_terminal_set_mouse_autohide(VTE_TERMINAL(t), TRUE);
  vte_terminal_set_bold_is_bright(VTE_TERMINAL(t), TRUE);
  char *cv = pref_string("term-ctrl-cv", "1");
  g_signal_connect(t, "key-press-event", G_CALLBACK(terminal_keys), GINT_TO_POINTER(strcmp(cv, "0") != 0));
  g_free(cv);
  g_signal_connect(t, "button-press-event", G_CALLBACK(terminal_button), NULL);
  g_signal_connect(t, "window-title-changed", G_CALLBACK(terminal_title), NULL);
  g_signal_connect(t, "child-exited", G_CALLBACK(terminal_exited), NULL);
  GtkWidget *scroll = gtk_scrolled_window_new(NULL, gtk_scrollable_get_vadjustment(GTK_SCROLLABLE(t)));
  gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
  gtk_container_add(GTK_CONTAINER(scroll), t);
  gtk_container_add(GTK_CONTAINER(window), scroll);
  gtk_widget_grab_focus(t);
  const char *shell = g_file_test("/bin/bash", G_FILE_TEST_IS_EXECUTABLE) ? "/bin/bash" : "/bin/sh";
  /* Shell interactif sans connexion (comme GNOME Terminal) : lit
     /etc/bash.bashrc puis ~/.bashrc ; l'environnement est passé ci-dessous. */
  char *argv[] = {(char *)shell, NULL};
  char *home_bin = g_build_filename(g_get_home_dir(), ".local", "bin", NULL);
  char *env[] = {g_strdup_printf("PATH=%s:/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin", home_bin),
                 g_strdup_printf("HOME=%s", g_get_home_dir()),
                 g_strdup_printf("USER=%s", g_get_user_name()),
                 g_strdup_printf("LOGNAME=%s", g_get_user_name()),
                 g_strdup_printf("SHELL=%s", shell),
                 g_strdup("TERM=xterm-256color"),
                 g_strdup("COLORTERM=truecolor"),
                 g_strdup_printf("DISPLAY=%s", g_getenv("DISPLAY") ? g_getenv("DISPLAY") : ":0"),
                 g_strdup_printf("XAUTHORITY=%s", g_getenv("XAUTHORITY") ? g_getenv("XAUTHORITY") : ""),
                 g_strdup_printf("LANG=%s", g_getenv("LANG") ? g_getenv("LANG") : "C.UTF-8"), NULL};
  g_free(home_bin);
  vte_terminal_spawn_async(VTE_TERMINAL(t), VTE_PTY_DEFAULT, g_get_home_dir(),
                           argv, env, 0, NULL, NULL, NULL,
                           -1, NULL, terminal_spawned, NULL);
  for (int i = 0; env[i]; i++) g_free(env[i]);
}
static void save_note(GtkButton *b, gpointer unused) {
  (void)b;
  (void)unused;
  GtkTextBuffer *buffer = gtk_text_view_get_buffer(GTK_TEXT_VIEW(editor));
  GtkTextIter a, z;
  gtk_text_buffer_get_bounds(buffer, &a, &z);
  char *text = gtk_text_buffer_get_text(buffer, &a, &z, FALSE);
  GError *error = NULL;
  if (g_file_set_contents(document, text, -1, &error))
    gtk_label_set_text(GTK_LABEL(info), "Enregistré");
  else {
    gtk_label_set_text(GTK_LABEL(info), error->message);
    g_error_free(error);
  }
  g_free(text);
}
static void edit(const char *path) {
  app_window("Éditeur de texte", 740, 520);
  document =
      path ? g_strdup(path)
           : g_build_filename(g_get_home_dir(), "Documents", "Notes.txt", NULL);
  GtkWidget *main = box(1, 12);
  gtk_container_set_border_width(GTK_CONTAINER(main), 15);
  gtk_container_add(GTK_CONTAINER(window), main);
  gtk_box_pack_start(GTK_BOX(main), label(document, "muted"), FALSE, FALSE, 0);
  editor = gtk_text_view_new();
  gtk_text_view_set_wrap_mode(GTK_TEXT_VIEW(editor), GTK_WRAP_WORD_CHAR);
  char *data = NULL;
  if (g_file_get_contents(document, &data, NULL, NULL)) {
    gtk_text_buffer_set_text(gtk_text_view_get_buffer(GTK_TEXT_VIEW(editor)),
                             data, -1);
    g_free(data);
  }
  GtkWidget *scroll = gtk_scrolled_window_new(NULL, NULL);
  gtk_container_add(GTK_CONTAINER(scroll), editor);
  gtk_box_pack_start(GTK_BOX(main), scroll, TRUE, TRUE, 0);
  GtkWidget *b = button("Enregistrer", NULL);
  g_signal_connect(b, "clicked", G_CALLBACK(save_note), NULL);
  gtk_box_pack_start(GTK_BOX(main), b, FALSE, FALSE, 0);
  info = label("", "muted");
  gtk_box_pack_start(GTK_BOX(main), info, FALSE, FALSE, 0);
}
static void calc(GtkEntry *e, gpointer result) {
  const char *text = gtk_entry_get_text(e);
  char *end;
  double a = g_ascii_strtod(text, &end);
  while (*end == ' ')
    end++;
  if (!*end) {
    char *single = end == text ? g_strdup("Saisissez un calcul")
                               : g_strdup_printf("%.12g", a);
    gtk_label_set_text(GTK_LABEL(result), single);
    g_free(single);
    return;
  }
  char op = *end++;
  char *tail;
  double b = g_ascii_strtod(end, &tail), r = 0;
  int ok = tail != end;
  while (*tail == ' ')
    tail++;
  if (*tail)
    ok = 0;
  switch (op) {
  case '+':
    r = a + b;
    break;
  case '-':
    r = a - b;
    break;
  case '*':
    r = a * b;
    break;
  case '/':
    if (b)
      r = a / b;
    else
      ok = 0;
    break;
  default:
    ok = 0;
  }
  char *s = ok ? g_strdup_printf("%.12g", r)
               : g_strdup("Saisissez : nombre +, -, * ou / nombre");
  gtk_label_set_text(GTK_LABEL(result), s);
  g_free(s);
}
static void calculator(void) {
  app_window("Calculatrice", 420, 220);
  GtkWidget *main = box(1, 20);
  gtk_container_set_border_width(GTK_CONTAINER(main), 25);
  gtk_container_add(GTK_CONTAINER(window), main);
  GtkWidget *e = gtk_entry_new(), *result = label("Votre résultat", "title");
  gtk_entry_set_placeholder_text(GTK_ENTRY(e), "12 * 8 puis Entrée");
  g_signal_connect(e, "activate", G_CALLBACK(calc), result);
  gtk_box_pack_start(GTK_BOX(main), e, FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(main), result, FALSE, FALSE, 0);
}
static void command_done(GObject *object, GAsyncResult *res, gpointer output) {
  GError *error = NULL;
  char *stdout_text = NULL, *stderr_text = NULL;
  g_subprocess_communicate_utf8_finish(G_SUBPROCESS(object), res, &stdout_text,
                                       &stderr_text, &error);
  char *combined = g_strdup_printf("%s%s%s", stdout_text ? stdout_text : "",
                                   stderr_text ? stderr_text : "",
                                   error ? error->message : "");
  gtk_label_set_text(GTK_LABEL(output), combined);
  g_free(combined);
  g_free(stdout_text);
  g_free(stderr_text);
  if (error)
    g_error_free(error);
  g_object_unref(output);
  g_object_unref(object);
}
static void query(GtkButton *b, gpointer command) {
  (void)b;
  gtk_label_set_text(GTK_LABEL(info), "Recherche en cours…");
  GError *error = NULL;
  GSubprocess *p = g_subprocess_new(
      G_SUBPROCESS_FLAGS_STDOUT_PIPE | G_SUBPROCESS_FLAGS_STDERR_PIPE, &error,
      "/bin/sh", "-c", (char *)command, NULL);
  if (p)
    g_subprocess_communicate_utf8_async(p, NULL, NULL, command_done,
                                        g_object_ref(info));
  else {
    gtk_label_set_text(GTK_LABEL(info), error->message);
    g_error_free(error);
  }
}
static void configure_ethernet(GtkButton *b, gpointer unused) {
  (void)b; (void)unused;
  GtkWidget *d=gtk_dialog_new_with_buttons("Ethernet",GTK_WINDOW(window),GTK_DIALOG_MODAL,"Annuler",GTK_RESPONSE_CANCEL,"Appliquer",GTK_RESPONSE_ACCEPT,NULL);
  GtkWidget *body=gtk_dialog_get_content_area(GTK_DIALOG(d));
  const char *names[]={"Interface (ex. eth0)","Mode (dhcp ou manual)","Adresse/masque (ex. 192.168.1.20/24)","Passerelle","DNS"};
  GtkWidget *entry[5];
  for(int i=0;i<5;i++){gtk_box_pack_start(GTK_BOX(body),gtk_label_new(names[i]),FALSE,FALSE,3);entry[i]=gtk_entry_new();gtk_box_pack_start(GTK_BOX(body),entry[i],FALSE,FALSE,3);}
  gtk_entry_set_text(GTK_ENTRY(entry[1]),"dhcp");
  gtk_widget_show_all(d);
  if(gtk_dialog_run(GTK_DIALOG(d))==GTK_RESPONSE_ACCEPT){
    GError *error=NULL;
    GSubprocess *p=g_subprocess_new(G_SUBPROCESS_FLAGS_STDOUT_PIPE|G_SUBPROCESS_FLAGS_STDERR_PIPE,&error,
      "/usr/bin/ruxen-admin","network","ethernet",gtk_entry_get_text(GTK_ENTRY(entry[1])),
      gtk_entry_get_text(GTK_ENTRY(entry[0])),gtk_entry_get_text(GTK_ENTRY(entry[2])),
      gtk_entry_get_text(GTK_ENTRY(entry[3])),gtk_entry_get_text(GTK_ENTRY(entry[4])),NULL);
    if(p)g_subprocess_communicate_utf8_async(p,NULL,NULL,command_done,g_object_ref(info));
    else {gtk_label_set_text(GTK_LABEL(info),error->message);g_error_free(error);}
  }
  gtk_widget_destroy(d);
}
static void connect_wifi(GtkButton *b, gpointer unused) {
  (void)b;
  (void)unused;
  GtkWidget *d = gtk_dialog_new_with_buttons(
      "Connexion Wi-Fi", GTK_WINDOW(window), GTK_DIALOG_MODAL, "Annuler",
      GTK_RESPONSE_CANCEL, "Se connecter", GTK_RESPONSE_ACCEPT, NULL);
  GtkWidget *content = gtk_dialog_get_content_area(GTK_DIALOG(d));
  GtkWidget *ssid = gtk_entry_new(), *password = gtk_entry_new();
  gtk_entry_set_placeholder_text(GTK_ENTRY(ssid), "Nom du réseau (SSID)");
  gtk_entry_set_placeholder_text(GTK_ENTRY(password), "Mot de passe Wi-Fi");
  gtk_entry_set_visibility(GTK_ENTRY(password), FALSE);
  gtk_box_pack_start(GTK_BOX(content), ssid, FALSE, FALSE, 8);
  gtk_box_pack_start(GTK_BOX(content), password, FALSE, FALSE, 8);
  gtk_widget_show_all(d);
  if (gtk_dialog_run(GTK_DIALOG(d)) == GTK_RESPONSE_ACCEPT) {
    char *secret =
        g_strconcat(gtk_entry_get_text(GTK_ENTRY(password)), "\n", NULL);
    GError *error = NULL;
    GSubprocess *p = g_subprocess_new(
        G_SUBPROCESS_FLAGS_STDIN_PIPE | G_SUBPROCESS_FLAGS_STDOUT_PIPE |
            G_SUBPROCESS_FLAGS_STDERR_PIPE,
        &error, "/usr/bin/ruxen-admin", "network", "connect",
        gtk_entry_get_text(GTK_ENTRY(ssid)), NULL);
    if (p)
      g_subprocess_communicate_utf8_async(p, secret, NULL, command_done,
                                          g_object_ref(info));
    else {
      gtk_label_set_text(GTK_LABEL(info), error->message);
      g_error_free(error);
    }
    explicit_bzero(secret, strlen(secret));
    g_free(secret);
    gtk_entry_set_text(GTK_ENTRY(password), "");
  }
  gtk_widget_destroy(d);
}
static char *read_file(const char *path) {
  char *out = NULL;
  if (!g_file_get_contents(path, &out, NULL, NULL))
    return g_strdup("Information indisponible");
  return out;
}
static void add_settings_card(GtkWidget *parent, const char *title,
                              const char *description) {
  GtkWidget *card = box(1, 7);
  gtk_style_context_add_class(gtk_widget_get_style_context(card), "card");
  gtk_box_pack_start(GTK_BOX(card), label(title, "section-title"), FALSE, FALSE,
                     0);
  GtkWidget *detail = label(description, "muted");
  gtk_label_set_selectable(GTK_LABEL(detail), TRUE);
  gtk_box_pack_start(GTK_BOX(card), detail, FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(parent), card, FALSE, FALSE, 0);
}
static char *capture_command(char **argv, gint *status, GError **error) {
  char *output = NULL;
  if (!g_spawn_sync(NULL, argv, NULL, G_SPAWN_SEARCH_PATH, NULL, NULL, &output,
                    NULL, status, error))
    return NULL;
  return output;
}
#include "ruxen-personalization.h"
#include "ruxen-display.h"
#include "ruxen-power.h"
#include "ruxen-settings-extra.h"
#include "ruxen-settings-ilot.h"
#include "ruxen-theme.h"
#include "ruxen-settings-system.h"
/* Pages Wi-Fi, Réseau, VPN, Bluetooth, Pare-feu. */
#if __has_include("ruxen-settings-network.h")
#include "ruxen-settings-network.h"
#define RX_HAS_NETWORK_PAGES 1
#endif
#include "ruxen-settings-privacy.h"
/* Pages optionnelles, branchées dès que leur en-tête existe. */
#if __has_include("ruxen-settings-update.h")
#include "ruxen-settings-update.h"
#define RX_HAS_UPDATE_PAGE 1
#endif
#if __has_include("ruxen-settings-focus.h")
#include "ruxen-settings-focus.h"
#define RX_HAS_FOCUS_PAGE 1
#endif
#if __has_include("ruxen-settings-light.h")
#include "ruxen-settings-light.h"
#define RX_HAS_LIGHT_PAGE 1
#endif
#if __has_include("ruxen-settings-backup.h")
#include "ruxen-settings-backup.h"
#define RX_HAS_BACKUP_PAGE 1
#endif
#if __has_include("ruxen-settings-trust.h")
#include "ruxen-settings-trust.h"
#define RX_HAS_TRUST_PAGE 1
#endif
#if __has_include("ruxen-settings-ai.h")
#include "ruxen-settings-ai.h"
#define RX_HAS_AI_PAGE 1
#endif
static void rx_spawn_clicked(GtkButton *b, gpointer command) {
  (void)b;
  GError *error = NULL;
  if (!g_spawn_command_line_async(command, &error)) {
    g_printerr("%s\n", error->message);
    g_error_free(error);
  }
}
#include "ruxen-settings-reference.h"
#include "ruxen-feedback-settings.h"
#include "ruxen-display-reference.h"
static void settings_page(GtkButton *b, gpointer name) {
  if (b && g_object_get_data(G_OBJECT(b),"search-text"))
    nav_select(GTK_WIDGET(b));
  else if (settings_navs) {
    GtkWidget *target = g_hash_table_lookup(settings_navs, name);
    if (target)
      nav_select(target);
  }
  /* Chaque page reçoit un conteneur neuf, détruit au changement de page :
     les signaux « destroy » des pages arrêtent ainsi leurs minuteurs et
     tâches asynchrones avant que leurs widgets ne disparaissent. */
  GList *children = gtk_container_get_children(GTK_CONTAINER(settings_root));
  for (GList *it = children; it; it = it->next)
    gtk_widget_destroy(GTK_WIDGET(it->data));
  g_list_free(children);
  settings_body = box(1, 14);
  gtk_box_pack_start(GTK_BOX(settings_root), settings_body, TRUE, TRUE, 0);
  const char *page = name;
  if (!strcmp(page,"Affichage"))
    gtk_box_pack_start(GTK_BOX(settings_body),rx_prefs_display_title(),FALSE,FALSE,0);
  else
    gtk_box_pack_start(GTK_BOX(settings_body),heading(page,NULL),FALSE,FALSE,0);
  if (ilot_settings_page(page, settings_body)) {
  } else if (system_settings_page(page, settings_body)) {
#ifdef RX_HAS_NETWORK_PAGES
  } else if (network_settings_page(page, settings_body)) {
#endif
  } else if (privacy_settings_page(page, settings_body)) {
#ifdef RX_HAS_UPDATE_PAGE
  } else if (update_settings_page(page, settings_body)) {
#endif
#ifdef RX_HAS_AI_PAGE
  } else if (ai_settings_page(page, settings_body)) {
#endif
#ifdef RX_HAS_TRUST_PAGE
  } else if (trust_settings_page(page, settings_body)) {
#endif
#ifdef RX_HAS_BACKUP_PAGE
  } else if (backup_settings_page(page, settings_body)) {
#endif
#ifdef RX_HAS_FOCUS_PAGE
  } else if (focus_settings_page(page, settings_body)) {
#endif
#ifdef RX_HAS_LIGHT_PAGE
  } else if (light_settings_page(page, settings_body)) {
    GtkWidget *effects=settings_group(settings_body,"Effets visuels");
    setting_row(effects,"Animations","Coupe les transitions et la météo animée en mode performance.",rx_setting_pref_switch("effects-animations",TRUE));
#endif
  } else if (!strcmp(page, "Disques")) {
    add_settings_card(settings_body, "Utilitaire de disque",
        "Vérifier, réparer, effacer, formater et chiffrer vos disques et clés USB, "
        "ou créer un coffre chiffré pour vos fichiers sensibles.");
    GtkWidget *open = button("Ouvrir l’Utilitaire de disque", "suggested-action");
    g_signal_connect(open, "clicked", G_CALLBACK(rx_spawn_clicked), "/usr/bin/ruxen-run /usr/bin/ruxen-disks");
    gtk_box_pack_start(GTK_BOX(settings_body), open, FALSE, FALSE, 0);
  } else if (!strcmp(page, "Système")) {
    overview(settings_body);
  } else if (!strcmp(page, "Affichage")) {
    rx_screen_page(settings_body);
  } else if (!strcmp(page,"Périphériques")) {
    GtkWidget *group=settings_group(settings_body,"Périphériques");
    GtkWidget *camera=button("Ouvrir Caméra",NULL);
    g_signal_connect(camera,"clicked",G_CALLBACK(clicked),"/usr/bin/ruxen-camera");
    setting_row(group,"Caméra","Ruxen Caméra détecte les webcams accessibles et respecte la préférence de confidentialité.",camera);
    GtkWidget *micro=button("Voir l’entrée audio et sa confidentialité",NULL);
    g_signal_connect(micro,"clicked",G_CALLBACK(settings_page),"Son");
    setting_row(group,"Microphone",NULL,micro);
    const char *names[]={"Clavier","Souris et pavé tactile","Bluetooth","Énergie"};
    for (guint i=0;i<G_N_ELEMENTS(names);i++) {
      GtkWidget *open=button("Ouvrir",NULL);
      g_signal_connect(open,"clicked",G_CALLBACK(settings_page),(gpointer)names[i]);
      /* Page switch directly, instead of selecting the small group button as an active sidebar row. */
      setting_row(group,names[i],NULL,open);
    }
  } else if (!strcmp(page, "Personnalisation")) {
    personalization(settings_body);
  } else if (!strcmp(page, "Réseau")) {
    info = label("Cliquez sur Actualiser pour lire l’état réel du réseau.",
                 "muted");
    add_settings_card(settings_body, "Connexion Internet",
                      "État de la connexion, Ethernet et Wi-Fi si le matériel est disponible. CONFIG_WLAN est désactivé dans le noyau actuel.");
    gtk_box_pack_start(GTK_BOX(settings_body), info, FALSE, FALSE, 0);
    GtkWidget *actions = box(0, 8);
    GtkWidget *ethernet = button("Configurer Ethernet…", NULL);
    g_signal_connect(ethernet,"clicked",G_CALLBACK(configure_ethernet),NULL);
    gtk_box_pack_start(GTK_BOX(settings_body),ethernet,FALSE,FALSE,0);
    add_settings_card(settings_body,"Ethernet et DNS","DHCP ou adresse/masque, passerelle et DNS manuels. Les réglages sont conservés dans /data/system/network.");
    GtkWidget *refresh = button("Actualiser", NULL),
              *scan = button("Rechercher le Wi-Fi", NULL),
              *join = button("Se connecter…", NULL);
    g_signal_connect(refresh, "clicked", G_CALLBACK(query),
                     "/usr/bin/ruxen-admin network status");
    g_signal_connect(scan, "clicked", G_CALLBACK(query),
                     "/usr/bin/ruxen-admin network scan");
    g_signal_connect(join, "clicked", G_CALLBACK(connect_wifi), NULL);
    gtk_box_pack_start(GTK_BOX(actions), refresh, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(actions), scan, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(actions), join, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(settings_body), actions, FALSE, FALSE, 0);
    query(NULL, "/usr/bin/ruxen-admin network status");
  } else if (!strcmp(page, "Son")) {
    char *cards = read_file("/proc/asound/cards");
    const char *text =
        strstr(cards, "no soundcards") ? "Aucune carte audio détectée." : cards;
    add_settings_card(settings_body, "Périphériques audio", text);
    char *vol = NULL;
    gint code = 0;
    g_spawn_command_line_sync("/usr/bin/amixer sget Master", &vol, NULL, &code,
                              NULL);
    if (vol && g_spawn_check_wait_status(code, NULL)) {
      GtkWidget *slider =
          gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, 0, 100, 1);
      char *percent = strchr(vol, '[');
      int value = percent ? atoi(percent + 1) : 50;
      gtk_range_set_value(GTK_RANGE(slider), value);
      rx_feedback_level(GTK_RANGE(slider),NULL);
      g_signal_connect_after(slider,"value-changed",G_CALLBACK(rx_feedback_level),NULL);
      g_signal_connect(slider, "value-changed", G_CALLBACK(volume_change),
                       NULL);
      setting_row(settings_body, "Volume principal", NULL, slider);
    } else
      add_settings_card(
          settings_body, "Volume",
          "Aucune sortie audio réglable n’est exposée par cette machine.");
    rx_feedback_controls(settings_body,vol);
    GtkWidget *privacy=button("Confidentialité du microphone",NULL);
    g_signal_connect(privacy,"clicked",G_CALLBACK(settings_page),"Confidentialité");
    gtk_box_pack_start(GTK_BOX(settings_body),privacy,FALSE,FALSE,0);
    g_free(vol);
    g_free(cards);
  } else if (!strcmp(page, "Sécurité")) {
    struct passwd *user = getpwuid(getuid());
    const char *username = user ? user->pw_name : "inconnu";
    char *details =
        g_strdup_printf("Compte actif : %s\nIdentifiant utilisateur : "
                        "%u\nDossier personnel : %s",
                        username, (unsigned)getuid(), g_get_home_dir());
    add_settings_card(settings_body, "Compte et session", details);
    g_free(details);
    add_settings_card(
        settings_body, "Confidentialité",
        "Les mots de passe ne sont jamais affichés ici. Verrouillez la session "
        "avec Super+L ou depuis le menu des applications.");
    gtk_box_pack_start(GTK_BOX(settings_body),
                       button("Verrouiller maintenant", "/usr/bin/ruxen-lock"),
                       FALSE, FALSE, 0);
    add_settings_card(settings_body, "Réseaux Wi-Fi",
                      "Les identifiants réseau sont conservés dans le fichier "
                      "de configuration privé du système.");
  } else if (!strcmp(page, "Applications")) {
    char *manifest = read_file("/usr/share/ruxen/components.tsv");
    guint count = 0;
    for (char *p = manifest; *p; p++)
      if (*p == '\n')
        count++;
    g_free(manifest);
    char *details = g_strdup_printf(
        "%u composants logiciels inventoriés\nFichiers, Terminal, Paramètres, "
        "Photos, Documents, Montage vidéo, Caméra, Courrier, Navigateur, "
        "Calculatrice et Éditeur de texte Ruxen\nApplications utilisables "
        "hors ligne ; Internet est nécessaire au Navigateur et à la Boutique.",
        count);
    add_settings_card(settings_body, "Applications installées", details);
    g_free(details);
  } else if (!strcmp(page, "Mises à jour")) {
    info = label("Aucune recherche lancée.", "muted");
    add_settings_card(
        settings_body, "Mises à jour Ruxen",
        "Ruxen vérifie ses mises à jour signées et les installe à votre "
        "demande.");
    gtk_box_pack_start(GTK_BOX(settings_body), info, FALSE, FALSE, 0);
    GtkWidget *check = button("Vérifier les mises à jour", NULL);
    g_signal_connect(
        check, "clicked", G_CALLBACK(query),
        "/usr/bin/ruxen-admin kernel-check; /usr/bin/ruxen-admin updates");
    gtk_box_pack_start(GTK_BOX(settings_body), check, FALSE, FALSE, 0);
  } else
    extra_page(page, settings_body);
  gtk_widget_show_all(settings_root);
}
/* Rail des Paramètres : sections regroupées comme sous macOS/Windows, avec
   un champ de recherche qui filtre les entrées (titre et mots-clés). */
typedef struct { const char *name, *icon, *keywords; } SettingsEntry;
static const struct { const char *group; SettingsEntry items[12]; } settings_tree[] = {
  {"Appareil", {{"Système","computer-symbolic","version processeur mémoire"},
               {"Affichage","video-display-symbolic","résolution moniteur luminosité échelle curseur"},
               {"Son","audio-volume-high-symbolic","volume haut-parleur micro"},
               {"Périphériques","input-mouse-symbolic","clavier souris bluetooth"},
               {"Stockage","drive-harddisk-symbolic","espace disque place"}}},
  {"Environnement", {{"Personnalisation","applications-graphics-symbolic","fond d’écran barre dock horloge"},
                    {"Comptes","avatar-default-symbolic","utilisateurs compte photo PIN"},
                    {"Applications","view-grid-symbolic","installées logiciels"},
                    {"Date et heure","preferences-system-time-symbolic","horloge fuseau"},
                    {"Langue et région","preferences-desktop-locale-symbolic","langue format date"}}},
  {"Protection", {{"Confidentialité","security-medium-symbolic","localisation autorisations vie privée"},
                 {"Sécurité","system-lock-screen-symbolic","verrouillage chiffrement"},
                 {"Mise à jour","software-update-available-symbolic","mises à jour système version redémarrer noyau paquets"}}},
  {"Réseau et Internet", {{"Wi-Fi","network-wireless-symbolic","radio réseau sans fil"},
                          {"Réseau","network-wired-symbolic","ethernet dns proxy"},
                          {"VPN","network-vpn-symbolic","wireguard openvpn tor"},
                          {"Bluetooth","bluetooth-active-symbolic","casque souris appairer"},
                          {"Pare-feu","security-medium-symbolic","ports protection connexions"}}},
  {"Autres réglages", {{"Apparence","applications-graphics-symbolic","sombre clair accent thème"},
                       {"Barre du haut","view-more-symbolic","îlot musique minuteur date horloge"},
                       {"Polices","font-x-generic-symbolic","écriture police taille lissage"},
                       {"Multitâche","view-dual-symbolic","fenêtres ancrer partage écran"},
                       {"Clavier","input-keyboard-symbolic","azerty qwerty raccourcis"},
                       {"Souris et pavé tactile","input-mouse-symbolic","pointeur vitesse défilement clic"},
                       {"Énergie","battery-symbolic","batterie veille éteindre"},
                       {"Accessibilité","preferences-desktop-accessibility-symbolic","texte taille contraste"},
                       {"Applications par défaut","emblem-default-symbolic","navigateur courrier ouvrir avec"},
                       {"Disques","drive-multidisk-symbolic","réparer chiffrer stockage"}},
  },
  {"Services et assistance",{
#ifdef RX_HAS_AI_PAGE
                {"Intelligence artificielle","starred-symbolic","ia assistant modèle"},
#endif
#ifdef RX_HAS_TRUST_PAGE
                {"Tableau de confiance","security-high-symbolic","connexions caméra micro"},
#endif
#ifdef RX_HAS_FOCUS_PAGE
                {"Concentration","alarm-symbolic","notifications distraction"},
#endif
#ifdef RX_HAS_LIGHT_PAGE
                {"Mode léger","power-profile-power-saver-symbolic","ordinateur performance"},
#endif
#ifdef RX_HAS_BACKUP_PAGE
                {"Sauvegarde","document-revert-symbolic","restaurer copie"},
                {"Réparer","applications-engineering-symbolic","réparer réinitialiser"},
#endif
               {NULL,NULL,NULL}}},
};
static GPtrArray *settings_rail_rows;   /* widgets à filtrer (titres et boutons) */
static void settings_search_changed(GtkSearchEntry *e, gpointer unused) {
  (void)unused;
  char *q = g_utf8_casefold(gtk_entry_get_text(GTK_ENTRY(e)), -1);
  GtkWidget *last_title = NULL;
  gboolean any_in_group = FALSE;
  for (guint i = 0; i < settings_rail_rows->len; i++) {
    GtkWidget *w = settings_rail_rows->pdata[i];
    const char *text = g_object_get_data(G_OBJECT(w), "search-text");
    if (!text) {                       /* titre de section */
      if (last_title) gtk_widget_set_visible(last_title, any_in_group || !*q);
      last_title = w;
      any_in_group = FALSE;
      continue;
    }
    gboolean show = !*q || strstr(text, q);
    gtk_widget_set_visible(w, show);
    any_in_group |= show;
  }
  if (last_title) gtk_widget_set_visible(last_title, any_in_group || !*q);
  g_free(q);
}
static void settings_search_activate(GtkEntry *e, gpointer unused) {
  (void)e; (void)unused;
  for (guint i = 0; i < settings_rail_rows->len; i++) {
    GtkWidget *w = settings_rail_rows->pdata[i];
    if (g_object_get_data(G_OBJECT(w), "search-text") && gtk_widget_get_visible(w)) {
      gtk_button_clicked(GTK_BUTTON(w));
      return;
    }
  }
}
static void settings(void) {
  app_window("Paramètres",1130,685);
  gtk_widget_set_name(window, "settings-window");
  rx_prefs_settings_style();
  GtkHeaderBar *header=GTK_HEADER_BAR(gtk_window_get_titlebar(GTK_WINDOW(window)));
  GList *old=gtk_container_get_children(GTK_CONTAINER(header));
  for (GList *l=old;l;l=l->next) {
    GtkWidget *w=l->data;
    if (w!=gtk_header_bar_get_custom_title(header) &&
        !gtk_style_context_has_class(gtk_widget_get_style_context(w),"rx-wcontrols"))
      gtk_widget_destroy(w);
  }
  g_list_free(old);
  GtkWidget *identity=box(0,14);
  gtk_box_pack_start(GTK_BOX(identity),rx_prefs_icon("emblem-system-symbolic",22),FALSE,FALSE,0);
  gtk_box_pack_start(GTK_BOX(identity),label("Paramètres","window-title"),FALSE,FALSE,0);
  gtk_header_bar_pack_start(header,identity);
  GtkWidget *outer = box(0, 0), *rail_column = box(1, 0), *rail = box(1, 2),
            *rail_scroll = gtk_scrolled_window_new(NULL, NULL),
            *scroll = gtk_scrolled_window_new(NULL, NULL);
  gtk_style_context_add_class(gtk_widget_get_style_context(rail), "rail");
  rx_prefs_class(rail_column,"rx-prefs-rail");
  gtk_widget_set_size_request(rail_column, 296, -1); /* = dégradé de la barre de titre */
  /* Le libellé des boutons de navigation est extensible (hexpand) : sans ce
     blocage, GTK propage l'extension à la colonne, qui prend la moitié de la
     fenêtre et décale le contenu vers la droite. */
  gtk_widget_set_hexpand(rail_column, FALSE);
  gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(rail_scroll), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
  gtk_style_context_add_class(gtk_widget_get_style_context(rail_scroll), "rail-scroll");
  gtk_style_context_add_class(gtk_widget_get_style_context(scroll),
                              "page-scroll");
  gtk_container_add(GTK_CONTAINER(window), outer);
  gtk_box_pack_start(GTK_BOX(outer), rail_column, FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(outer), scroll, TRUE, TRUE, 0);
  GtkWidget *search = gtk_search_entry_new();
  gtk_entry_set_placeholder_text(GTK_ENTRY(search), "Rechercher un paramètre…");
  gtk_widget_set_halign(search,GTK_ALIGN_FILL);gtk_widget_set_hexpand(search,TRUE);
  gtk_widget_set_margin_start(search,12);gtk_widget_set_margin_end(search,12);
  gtk_widget_set_margin_top(search,11);gtk_widget_set_margin_bottom(search,14);
  gtk_style_context_add_class(gtk_widget_get_style_context(search), "settings-search");
  g_signal_connect(search, "search-changed", G_CALLBACK(settings_search_changed), NULL);
  g_signal_connect(search, "activate", G_CALLBACK(settings_search_activate), NULL);
  gtk_box_pack_start(GTK_BOX(rail_column), search, FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(rail_column), rail_scroll, TRUE, TRUE, 0);
  gtk_container_add(GTK_CONTAINER(rail_scroll), rail);
  settings_root = box(1, 0);
  settings_body = box(1, 14);
  gtk_box_pack_start(GTK_BOX(settings_root), settings_body, TRUE, TRUE, 0);
  gtk_style_context_add_class(gtk_widget_get_style_context(settings_root),
                              "settings-body");
  /* Marge en padding CSS (peint) et non en border_width (zone non peinte,
     noire dans une fenêtre RGBA). */
  gtk_container_add(GTK_CONTAINER(scroll), settings_root);
  settings_navs = g_hash_table_new(g_str_hash, g_str_equal);
  settings_rail_rows = g_ptr_array_new();
  gboolean first = TRUE;
  for (guint g = 0; g < G_N_ELEMENTS(settings_tree); g++) {
    if (settings_tree[g].group) {
      GtkWidget *t = label(settings_tree[g].group, "section-title");
      gtk_style_context_add_class(gtk_widget_get_style_context(t), "rail-group");
      gtk_box_pack_start(GTK_BOX(rail), t, FALSE, FALSE, 0);
      g_ptr_array_add(settings_rail_rows, t);
    }
    for (int i = 0; i < 12 && settings_tree[g].items[i].name; i++) {
      const SettingsEntry *e = &settings_tree[g].items[i];
      const char *title=!strcmp(e->name,"Comptes")?"Utilisateurs et comptes":!strcmp(e->name,"Mise à jour")?"Mises à jour":e->name;
      GtkWidget *nav = nav_button(title, e->icon);
      char *text = g_strconcat(title, " ", e->keywords, NULL);
      g_object_set_data_full(G_OBJECT(nav), "search-text", g_utf8_casefold(text, -1), g_free);
      g_free(text);
      g_hash_table_insert(settings_navs, (gpointer)e->name, nav);
      if (first) nav_select(nav);
      first = FALSE;
      g_signal_connect(nav, "clicked", G_CALLBACK(settings_page), (gpointer)e->name);
      gtk_box_pack_start(GTK_BOX(rail), nav, FALSE, FALSE, 0);
      g_ptr_array_add(settings_rail_rows, nav);
    }
  }
  settings_page(NULL, "Système");
}
#include "ruxen-utility-style.h"
#include "ruxen-app-calculator.h"
#include "ruxen-app-clock.h"
#include "ruxen-app-calendar.h"
#include "ruxen-app-weather.h"
#if __has_include("ruxen-app-recorder.h")
#include "ruxen-app-recorder.h"
#define RX_HAS_APP_RECORDER 1
#endif
#include "ruxen-launcher.h"
static gboolean clock_tick(gpointer widget) {
  time_t now = time(NULL);
  struct tm tm;
  localtime_r(&now, &tm);
  char t[80];
  strftime(t, sizeof t, "%H:%M\n%d/%m/%Y", &tm);
  gtk_label_set_text(GTK_LABEL(widget), t);
  return TRUE;
}
static GtkWidget *panel_button(const char *icon, const char *tooltip,
                               const char *command) {
  GtkWidget *b = gtk_button_new(),
            *image = gtk_image_new_from_icon_name(icon_name(icon),
                                                  GTK_ICON_SIZE_LARGE_TOOLBAR);
  gtk_button_set_image(GTK_BUTTON(b), image);
  gtk_widget_set_tooltip_text(b, tooltip);
  gtk_style_context_add_class(gtk_widget_get_style_context(b), "panel-button");
  if (command)
    g_signal_connect(b, "clicked", G_CALLBACK(clicked), (gpointer)command);
  return b;
}
#include "ruxen-shell.h"
#include "ruxen-style.h"
#include "ruxen-lockscreen.h"
static const char *application_id(const char *app_mode) {
  if (!strcmp(app_mode, "--status"))
    return "org.ruxen.Desktop.Status";
  if (!strcmp(app_mode, "--store"))
    return "org.ruxen.Desktop.Store";
  if (!strcmp(app_mode, "--files"))
    return "org.ruxen.Desktop.Files";
  if (!strcmp(app_mode, "--settings"))
    return "org.ruxen.Desktop.Settings";
  if (!strcmp(app_mode, "--terminal"))
    return "org.ruxen.Desktop.Terminal";
  if (!strcmp(app_mode, "--terminal-new"))
    return "org.ruxen.Desktop.TerminalNew";
  if (!strcmp(app_mode,"--weather")) return "org.ruxen.Utility.Weather";
  if (!strcmp(app_mode,"--clock")) return "org.ruxen.Utility.Clock";
  if (!strcmp(app_mode,"--calendar")) return "org.ruxen.Utility.Calendar";
#ifdef RX_HAS_APP_RECORDER
  if (!strcmp(app_mode,"--recorder")) return "org.ruxen.Utility.Recorder";
#endif
  if (!strcmp(app_mode, "--calc"))
    return "org.ruxen.Desktop.Calculator";
  if (!strcmp(app_mode, "--launcher"))
    return "org.ruxen.Desktop.Launcher";
  if (!strcmp(app_mode, "--wallpaper"))
    return "org.ruxen.Desktop.Wallpaper";
  if (!strcmp(app_mode, "--editor"))
    return "org.ruxen.Desktop.Editor";
  return "org.ruxen.Desktop.Panel";
}
static void layout_dump(GtkWidget *widget, int depth) {
  GtkAllocation a;
  gtk_widget_get_allocation(widget, &a);
  fprintf(stderr, "layout %*s%s[%s] %dx%d at %d,%d\n", depth, "",
          G_OBJECT_TYPE_NAME(widget), gtk_widget_get_name(widget), a.width,
          a.height, a.x, a.y);
  if (GTK_IS_CONTAINER(widget)) {
    GList *children = gtk_container_get_children(GTK_CONTAINER(widget));
    for (GList *i = children; i; i = i->next)
      layout_dump(i->data, depth + 1);
    g_list_free(children);
  }
}
static gboolean layout_later(gpointer unused) {
  (void)unused;
  layout_dump(window, 0);
  return G_SOURCE_REMOVE;
}
static void page_action_activated(GSimpleAction *action, GVariant *parameter,
                                  gpointer unused) {
  (void)action;
  (void)unused;
  if (!window)
    return;
  const char *page = g_variant_get_string(parameter, NULL);
  if (!strcmp(mode, "--files") && g_file_test(page, G_FILE_TEST_IS_DIR))
    folder_load(page);
  else if (!strcmp(mode, "--files") && g_str_has_suffix(page, ".rux") &&
           g_file_test(page, G_FILE_TEST_IS_REGULAR))
    rx_install_open(page);
  else if (!strcmp(mode, "--settings"))
    settings_page(NULL, (gpointer)page);
  else if (!strcmp(mode, "--launcher"))
    gtk_entry_set_text(GTK_ENTRY(launcher_search), page);
}
static void present_window(GtkApplication *application, gpointer unused) {
  (void)application;
  (void)unused;
  if (window && !strcmp(mode, "--launcher")) {
    launcher_toggle();
    return;
  }
  if (window) {
    gtk_widget_show(window);
    gtk_window_present(GTK_WINDOW(window));
    /* Openbox refuse le « vol de focus » d'une seconde activation : la
       demande _NET_ACTIVE_WINDOW (source 2, comme le dock) ramène la
       fenêtre devant et la désiconifie. */
    GdkWindow *gw = gtk_widget_get_window(window);
    if (gw && GDK_IS_X11_WINDOW(gw))
      dock_client_message(GDK_WINDOW_XID(gw), "_NET_ACTIVE_WINDOW", 2, CurrentTime);
  }
}
/* CSS des applications Ruxen, transformé selon l'apparence choisie
   (accent, mode sombre, polices). Rechargé à chaud par Paramètres. */
static void rx_load_css(void) {
  if (!rx_css_provider) {
    rx_css_provider = gtk_css_provider_new();
    gtk_style_context_add_provider_for_screen(gdk_screen_get_default(), GTK_STYLE_PROVIDER(rx_css_provider),
                                              GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
  }
  char *combined = g_strconcat(css, modern_css, settings_extra_css, NULL);
  char *themed = rx_theme_transform(combined);
  gtk_css_provider_load_from_data(rx_css_provider, themed, -1, NULL);
  g_free(themed);
  g_free(combined);
  if (!strcmp(mode, "--settings") || !strcmp(mode, "--files")) {
    char *ui = pref_string("font-ui", "Inter");
    char *font_name = g_strdup_printf("%s %d", ui, rx_font_size());
    g_object_set(gtk_settings_get_default(), "gtk-font-name", font_name, NULL);
    g_free(font_name); g_free(ui);
  }
}
#ifdef RX_NOTIFICATIONS
static gboolean rx_open_notifications_idle(gpointer unused) {
  (void)unused;
  rx_notifications_open();
  return G_SOURCE_REMOVE;
}
static void rx_notifications_action(GSimpleAction *action, GVariant *parameter, gpointer data) {
  (void)action; (void)parameter; (void)data;
  if (status_canvas) rx_notifications_open();
}
#endif
int main(int argc, char **argv) {
  if (argc > 1)
    mode = argv[1];
#ifdef RX_NOTIFICATIONS
  gboolean notifications_requested = !strcmp(mode, "--notifications");
  if (notifications_requested) mode = "--status";
#endif
  if (!strcmp(mode, "--launcher") && argc > 2)
    launcher_initial_query = argv[2];
  gtk_init(&argc, &argv);
  if (!strcmp(mode, "--lock-image"))
    return argc > 2 ? lock_image(argv[2]) : 2;
  /* Ouverture de session et Paramètres : thème, polices, clavier, souris. */
  if (!strcmp(mode, "--set-wallpaper"))
    return argc > 2 ? rx_set_wallpaper_cli(argv[2]) : 2;
  if (!strcmp(mode, "--apply-theme")) {
    rx_theme_apply_user();
    return 0;
  }
  if (!strcmp(mode, "--apply-input")) {
    kb_apply();
    pointer_apply();
    return 0;
  }
  {
    char *ui_font = pref_string("font-ui", "Inter");
    char *font_name = g_strdup_printf("%s %d", ui_font, rx_font_size());
    char *user_theme = g_build_filename(g_get_user_data_dir(), "themes", "Ruxen-perso", NULL);
    g_object_set(gtk_settings_get_default(), "gtk-theme-name",
                 g_file_test(user_theme, G_FILE_TEST_IS_DIR) ? "Ruxen-perso"
                 : rx_dark() ? "Ruxen-sombre" : "Ruxen",
                 "gtk-icon-theme-name", "Ruxen", "gtk-font-name", font_name, NULL);
    g_free(user_theme); g_free(font_name); g_free(ui_font);
  }
  char *text_scale = pref_string("text-scale", "1.0");
  double factor = g_ascii_strtod(text_scale, NULL);
  g_free(text_scale);
  /* La base vient de XSETTINGS (échelle d'affichage) ; la taille du texte
     s'y multiplie. */
  if (factor > 1 && factor <= 1.5) {
    gint dpi = 0;
    g_object_get(gtk_settings_get_default(), "gtk-xft-dpi", &dpi, NULL);
    if (dpi <= 0)
      dpi = 96 * 1024;
    g_object_set(gtk_settings_get_default(), "gtk-xft-dpi",
                 (int)(dpi * factor), NULL);
  }
  const char *icon_files[] = {"ruxen-browser",  "ruxen-mail",  "ruxen-maps",
                              "ruxen-logo",     "ruxen-files", "ruxen-terminal",
                              "ruxen-settings", "ruxen-notes", "ruxen-store"};
  for (int i = 0; i < 9; i++) {
    /* PNG d'abord (logo félin), sinon SVG. */
    char *path = g_strdup_printf("/usr/share/ruxen/%s.png", icon_files[i]);
    if (!g_file_test(path, G_FILE_TEST_EXISTS)) {
      g_free(path);
      path = g_strdup_printf("/usr/share/ruxen/%s.svg", icon_files[i]);
    }
    GdkPixbuf *pix =
        gdk_pixbuf_new_from_file_at_scale(path, 96, 96, TRUE, NULL);
    if (pix) {
      gtk_icon_theme_add_builtin_icon(icon_files[i], 96, pix);
      g_object_unref(pix);
    }
    g_free(path);
  }
  GtkApplication *application = gtk_application_new(
      application_id(mode), !strcmp(mode, "--editor") || !strcmp(mode, "--terminal-new")
                                ? G_APPLICATION_NON_UNIQUE
                                : G_APPLICATION_DEFAULT_FLAGS);
  g_signal_connect(application, "activate", G_CALLBACK(present_window), NULL);
  GSimpleAction *page_action =
      g_simple_action_new("page", G_VARIANT_TYPE_STRING);
  g_signal_connect(page_action, "activate", G_CALLBACK(page_action_activated),
                   NULL);
  g_action_map_add_action(G_ACTION_MAP(application), G_ACTION(page_action));
  g_object_unref(page_action);
#ifdef RX_NOTIFICATIONS
  if (!strcmp(mode, "--status")) {
    GSimpleAction *notification_action = g_simple_action_new("notifications", NULL);
    g_signal_connect(notification_action, "activate", G_CALLBACK(rx_notifications_action), NULL);
    g_action_map_add_action(G_ACTION_MAP(application), G_ACTION(notification_action));
    g_object_unref(notification_action);
  }
#endif
  GError *error = NULL;
  if (!g_application_register(G_APPLICATION(application), NULL, &error)) {
    g_printerr("Impossible d’enregistrer l’application Ruxen : %s\n",
               error->message);
    g_error_free(error);
    g_object_unref(application);
    return 1;
  }
  if (g_application_get_is_remote(G_APPLICATION(application))) {
#ifdef RX_NOTIFICATIONS
    if (notifications_requested) {
      g_action_group_activate_action(G_ACTION_GROUP(application), "notifications", NULL);
      g_object_unref(application);
      return 0;
    }
#endif
    if (argc > 2 && (!strcmp(mode, "--files") || !strcmp(mode, "--settings") ||
                     !strcmp(mode, "--launcher")))
      g_action_group_activate_action(G_ACTION_GROUP(application), "page",
                                     g_variant_new_string(argv[2]));
    /* Lanceur déjà ouvert : sans texte à chercher, l'activation le ferme
       (bouton du dock = interrupteur) ; avec un texte, il reste ouvert. */
    if (!(argc > 2 && !strcmp(mode, "--launcher")))
      g_application_activate(G_APPLICATION(application));
    g_object_unref(application);
    return 0;
  }
  rx_load_css();
  rx_style_install();
  if (!strcmp(mode, "--files")) {
    files();
  } else if (!strcmp(mode, "--settings")) {
    settings();
    if (argc > 2)
      settings_page(NULL, argv[2]);
  } else if (!strcmp(mode, "--terminal") || !strcmp(mode, "--terminal-new"))
    terminal();
  else if (!strcmp(mode, "--editor"))
    edit(argc > 2 ? argv[2] : NULL);
  else if (!strcmp(mode,"--calc")) rx_app_calculator();
  else if (!strcmp(mode,"--weather")) rx_app_weather();
  else if (!strcmp(mode,"--clock")) rx_app_clock();
  else if (!strcmp(mode,"--calendar")) rx_app_calendar();
#ifdef RX_HAS_APP_RECORDER
  else if (!strcmp(mode,"--recorder")) rx_app_recorder();
#endif
  else if (!strcmp(mode, "--launcher"))
    launcher();
  else if (!strcmp(mode, "--wallpaper"))
    wallpaper();
  else if (!strcmp(mode, "--status"))
    status_bar();
  else if (!strcmp(mode, "--store"))
    store();
  else
    dock();
  if(!strcmp(mode,"--settings")||!strcmp(mode,"--files"))rx_existing_light(window);
  gtk_widget_show_all(window);
  if (!strcmp(mode,"--settings")) gtk_window_set_focus(GTK_WINDOW(window),NULL);
  /* A GtkStack cannot select a page not yet made visible on the first launch. */
  if (!strcmp(mode,"--files") && argc > 2 && g_file_test(argv[2],G_FILE_TEST_IS_DIR))
    folder_load(argv[2]);
  /* Paquet .rux ouvert depuis une autre app : l'installateur s'ouvre directement. */
  else if (!strcmp(mode,"--files") && argc > 2 && g_str_has_suffix(argv[2],".rux") &&
           g_file_test(argv[2],G_FILE_TEST_IS_REGULAR))
    rx_install_open(argv[2]);
#ifdef RX_NOTIFICATIONS
  if (notifications_requested) g_idle_add(rx_open_notifications_idle, NULL);
#endif
  if(!strcmp(mode,"--panel")||!strcmp(mode,"--status")||!strcmp(mode,"--wallpaper"))g_signal_connect(gdk_screen_get_default(),"size-changed",G_CALLBACK(shell_screen_changed),NULL);
  if (getenv("RUXEN_LAYOUT_DEBUG"))
    g_timeout_add_seconds(1, layout_later, NULL);
  if (!strcmp(mode, "--launcher")) {
    launcher_filter(GTK_EDITABLE(launcher_search), NULL);
    gtk_widget_grab_focus(launcher_search);
  }
  gtk_main();
  g_object_unref(application);
  return 0;
}
