#include <gio/gdesktopappinfo.h>
typedef struct {
  const char *name, *description, *icon, *command, *category;
} LauncherApp;
static const LauncherApp launcher_apps[] = {
    {"Présenter", "Ruxen Studio · présentations", "os.ruxen.Presenter",
     "/usr/lib/ruxen/apps/Presenter.rxapp/bin/ruxen-presenter", "Studio"},
    {"Documents PDF", "Ruxen Studio · lecture et annotation PDF", "os.ruxen.DocumentsPDF",
     "/usr/lib/ruxen/apps/DocumentsPDF.rxapp/bin/ruxen-documents-pdf", "Studio"},
    {"Volumes", "Ruxen Studio · modélisation 3D", "os.ruxen.Volumes",
     "/usr/lib/ruxen/apps/Volumes.rxapp/bin/ruxen-volumes", "Studio"},
    {"Écrire", "Ruxen Studio · traitement de texte", "os.ruxen.Ecrire",
     "/usr/lib/ruxen/apps/Écrire.rxapp/bin/ruxen-ecrire", "Studio"},
    {"Calculer", "Ruxen Studio · tableur", "os.ruxen.Calculer",
     "/usr/lib/ruxen/apps/Calculer.rxapp/bin/ruxen-calculer", "Studio"},
    {"Météo","Prévisions et lieux enregistrés","weather-clear-symbolic","/usr/bin/ruxen-desktop --weather","Utilitaires"},
    {"Horloge","Horloges mondiales, alarmes, minuteur et chronomètre","preferences-system-time-symbolic","/usr/bin/ruxen-desktop --clock","Utilitaires"},
    {"Calendrier","Rendez-vous et notes du jour","x-office-calendar-symbolic","/usr/bin/ruxen-desktop --calendar","Utilitaires"},
#ifdef RX_HAS_APP_RECORDER
    {"Enregistreur d’écran","Enregistre et sauvegarde après un clic explicite","camera-video-symbolic","/usr/bin/ruxen-desktop --recorder","Utilitaires"},
#endif

    {"Navigateur", "Extensions, bloqueur, outils de développement", "ruxen-navigateur",
     "/usr/bin/ruxen-run /usr/bin/ruxen-navigateur", "Applications"},
    {"Navigateur léger", "Rapide et sobre", "ruxen-browser",
     "/usr/bin/ruxen-run /usr/bin/ruxen-browser", "Applications"},
    {"Courrier", "Vos e-mails dans Ruxen", "ruxen-mail", "/usr/bin/ruxen-mail",
     "Applications"},
    {"Cartes", "Plans, adresses et itinéraires", "ruxen-maps",
     "/usr/lib/ruxen/apps/Cartes.rxapp/bin/ruxen-maps", "Applications"},
    {"Terminal", "Ligne de commande", "ruxen-terminal",
     "/usr/bin/ruxen-desktop --terminal", "Applications"},
    {"Fichiers", "Vos fichiers et vos dossiers", "ruxen-files",
     "/usr/bin/ruxen-desktop --files", "Applications"},
    {"Notes", "Écrire une nouvelle note", "ruxen-notes",
     "/usr/bin/ruxen-desktop --editor", "Applications"},
    {"Boutique", "Découvrir des applications", "ruxen-store",
     "/usr/bin/ruxen-desktop --store", "Applications"},
    {"Calculatrice", "Calculer simplement", "accessories-calculator",
     "/usr/bin/ruxen-run /usr/bin/ruxen-calculator", "Applications"},
    {"Firefox", "Navigateur Firefox ESR", "firefox-esr", "/usr/bin/firefox-esr",
     "Applications"},
    {"LibreOffice Writer", "Documents et rédaction", "libreoffice-writer",
     "/usr/bin/libreoffice --writer", "Applications"},
    {"LibreOffice Calc", "Tableaux et calculs", "libreoffice-calc",
     "/usr/bin/libreoffice --calc", "Applications"},
    {"LibreOffice Impress", "Présentations", "libreoffice-impress",
     "/usr/bin/libreoffice --impress", "Applications"},
    {"Lecteur multimédia", "Musique, vidéos, sous-titres", "multimedia-video-player",
     "/usr/bin/ruxen-run /usr/bin/ruxen-media", "Applications"},
    {"Gestionnaire des tâches", "Processus, performances · Ctrl+Maj+Échap",
     "utilities-system-monitor", "/usr/bin/ruxen-run /usr/bin/ruxen-tasks",
     "Applications"},
    {"VLC", "Lecteur multimédia VLC", "vlc", "/usr/bin/vlc", "Applications"},
    {"Paramètres", "Configurer Ruxen", "ruxen-settings",
     "/usr/bin/ruxen-desktop --settings", "Paramètres"},
    {"Affichage", "Résolution et écrans", "video-display",
     "/usr/bin/ruxen-desktop --settings Affichage", "Paramètres"},
    {"Personnalisation", "Fond d’écran et apparence",
     "preferences-desktop-wallpaper",
     "/usr/bin/ruxen-desktop --settings Personnalisation", "Paramètres"},
    {"Wi-Fi", "Réseaux sans fil", "network-wireless",
     "/usr/bin/ruxen-desktop --settings Wi-Fi", "Paramètres"},
    {"Réseau", "Ethernet, DNS et proxy", "network-wired",
     "/usr/bin/ruxen-desktop --settings Réseau", "Paramètres"},
    {"VPN", "Réseau privé et navigation anonyme", "network-vpn",
     "/usr/bin/ruxen-desktop --settings VPN", "Paramètres"},
    {"Apparence", "Mode sombre, couleur d’accent", "applications-graphics",
     "/usr/bin/ruxen-desktop --settings Apparence", "Paramètres"},
    {"Polices", "Écriture du système", "font-x-generic",
     "/usr/bin/ruxen-desktop --settings Polices", "Paramètres"},
    {"Clavier", "AZERTY, QWERTY, raccourcis", "input-keyboard",
     "/usr/bin/ruxen-desktop --settings Clavier", "Paramètres"},
    {"Multitâche", "Ancrer et partager l’écran", "view-dual",
     "/usr/bin/ruxen-desktop --settings Multitâche", "Paramètres"},
    {"Capture d’écran", "Impr. écran · Alt+Impr. pour la fenêtre", "applets-screenshooter",
     "/usr/bin/ruxen-snap --capture", "Actions rapides"},
    {"Verrouiller", "Protéger votre session · Super+L", "system-lock-screen",
     "/usr/bin/ruxen-lock", "Actions rapides"},
    {"Redémarrer", "Redémarrer l’ordinateur", "view-refresh",
     "/usr/bin/ruxen-admin reboot", "Actions rapides"},
    {"Éteindre", "Fermer Ruxen et éteindre l’ordinateur", "system-shutdown",
     "/usr/bin/ruxen-admin poweroff", "Actions rapides"}};
static const char *icon_name(const char *name) {
  if (!strcmp(name, "firefox-esr") &&
      !gtk_icon_theme_has_icon(gtk_icon_theme_get_default(), name))
    return "web-browser";
  return name;
}
static GtkWidget *launcher_list, *detail_icon, *detail_name,
    *detail_description, *detail_category, *detail_open;
static char *selected_command;
static GAppInfo *selected_app;
static void launcher_run(GtkButton *b, gpointer unused) {
  (void)b;
  (void)unused;
  if (selected_app) {
    GError *error=NULL;
    if (!g_app_info_launch(selected_app,NULL,NULL,&error)) {
      GtkWidget *dialog=gtk_message_dialog_new(GTK_WINDOW(window),GTK_DIALOG_MODAL,GTK_MESSAGE_ERROR,GTK_BUTTONS_CLOSE,"%s",error->message);
      gtk_dialog_run(GTK_DIALOG(dialog));gtk_widget_destroy(dialog);g_error_free(error);return;
    }
    gtk_widget_destroy(window);
  } else if (selected_command) {
    launch(selected_command);
    gtk_widget_destroy(window);
  }
}
static void launcher_select(GtkListBox *list, GtkListBoxRow *row,
                            gpointer unused) {
  (void)list;
  (void)unused;
  if (!row)
    return;
  const char *name = g_object_get_data(G_OBJECT(row), "name"),
             *description = g_object_get_data(G_OBJECT(row), "description"),
             *icon = g_object_get_data(G_OBJECT(row), "icon"),
             *command = g_object_get_data(G_OBJECT(row), "command"),
             *category = g_object_get_data(G_OBJECT(row), "category");
  gtk_image_set_from_icon_name(GTK_IMAGE(detail_icon), icon_name(icon),
                               GTK_ICON_SIZE_DIALOG);
  gtk_image_set_pixel_size(GTK_IMAGE(detail_icon), 76);
  gtk_label_set_text(GTK_LABEL(detail_name), name);
  gtk_label_set_text(GTK_LABEL(detail_description), description);
  gtk_label_set_text(GTK_LABEL(detail_category), category);
  g_free(selected_command);
  selected_command = g_strdup(command);
  g_clear_object(&selected_app);
  GAppInfo *app=g_object_get_data(G_OBJECT(row),"desktop-app");
  if(app)selected_app=g_object_ref(app);
}
static void launcher_activate(GtkListBox *list, GtkListBoxRow *row,
                              gpointer unused) {
  launcher_select(list, row, unused);
  launcher_run(NULL, NULL);
}
static gboolean launcher_match(GtkListBoxRow *row, gpointer unused) {
  (void)unused;
  char *q = g_utf8_casefold(gtk_entry_get_text(GTK_ENTRY(launcher_search)), -1),
       *name = g_utf8_casefold(g_object_get_data(G_OBJECT(row), "name"), -1),
       *desc =
           g_utf8_casefold(g_object_get_data(G_OBJECT(row), "description"), -1);
  gboolean show = !q[0] || strstr(name, q) || strstr(desc, q);
  g_free(q);
  g_free(name);
  g_free(desc);
  return show;
}
static void launcher_filter(GtkEditable *entry, gpointer unused) {
  (void)entry;
  (void)unused;
  gtk_list_box_invalidate_filter(GTK_LIST_BOX(launcher_list));
  GList *rows = gtk_container_get_children(GTK_CONTAINER(launcher_list));
  gboolean selected = FALSE;
  for (GList *i = rows; i; i = i->next)
    if (launcher_match(i->data, NULL)) {
      gtk_list_box_select_row(GTK_LIST_BOX(launcher_list), i->data);
      selected = TRUE;
      break;
    }
  gtk_widget_set_visible(launcher_empty, !selected);
  gtk_widget_set_sensitive(detail_open, selected);
  if(!selected){g_clear_pointer(&selected_command,g_free);g_clear_object(&selected_app);gtk_label_set_text(GTK_LABEL(detail_name),"Aucun résultat");gtk_label_set_text(GTK_LABEL(detail_description),"Essayez un autre terme.");gtk_label_set_text(GTK_LABEL(detail_category),"");}
  g_list_free(rows);
}
static void launcher_header(GtkListBoxRow *row, GtkListBoxRow *before,
                            gpointer unused) {
  (void)unused;
  const char *cat = g_object_get_data(G_OBJECT(row), "category"),
             *prev = before ? g_object_get_data(G_OBJECT(before), "category")
                            : NULL;
  if (!prev || strcmp(cat, prev)) {
    GtkWidget *h = label(cat, "launcher-card-title");
    gtk_widget_set_margin_top(h, 16);
    gtk_widget_set_margin_bottom(h, 8);
    gtk_list_box_row_set_header(row, h);
  } else
    gtk_list_box_row_set_header(row, NULL);
}
static GtkWidget *launcher_add(const char *name, const char *description,
                         const char *icon, const char *command,
                         const char *category) {
  GtkWidget *row = gtk_list_box_row_new(), *content = box(0, 14),
            *text = box(1, 3),
            *image = gtk_image_new_from_icon_name(icon_name(icon),
                                                  GTK_ICON_SIZE_LARGE_TOOLBAR);
  gtk_image_set_pixel_size(GTK_IMAGE(image), 30);
  gtk_container_set_border_width(GTK_CONTAINER(content), 10);
  gtk_box_pack_start(GTK_BOX(content), image, FALSE, FALSE, 2);
  gtk_box_pack_start(GTK_BOX(text), label(name, "result-title"), FALSE, FALSE,
                     0);
  gtk_box_pack_start(GTK_BOX(text), label(description, "result-subtitle"),
                     FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(content), text, TRUE, TRUE, 0);
  gtk_container_add(GTK_CONTAINER(row), content);
  const char *keys[] = {"name", "description", "icon", "command", "category"},
             *values[] = {name, description, icon, command, category};
  for (int i = 0; i < 5; i++)
    g_object_set_data_full(G_OBJECT(row), keys[i], g_strdup(values[i]), g_free);
  gtk_container_add(GTK_CONTAINER(launcher_list), row);
  return row;
}
static void search_activate(GtkEntry *entry, gpointer unused) {
  (void)entry;
  (void)unused;
  launcher_run(NULL, NULL);
}
static gboolean launcher_keys(GtkWidget *w, GdkEventKey *e, gpointer unused) {
  (void)w;
  (void)unused;
  if (e->keyval == GDK_KEY_Escape) {
    gtk_widget_destroy(window);
    return TRUE;
  }
  return FALSE;
}
/* Clic en dehors : la fenêtre disparaît tout de suite mais le processus
   attend un court instant. Si ce clic était sur le bouton du dock, son
   activation arrive pendant ce délai et doit fermer, pas rouvrir. */
static guint launcher_quit_source;
static gint64 launcher_hidden_at;
static gboolean launcher_quit_later(gpointer unused) {
  (void)unused;
  launcher_quit_source = 0;
  gtk_widget_destroy(window);
  return G_SOURCE_REMOVE;
}
static gboolean launcher_focus_out(GtkWidget *w, GdkEventFocus *e,
                                   gpointer unused) {
  (void)e;
  (void)unused;
  if (getenv("RUXEN_LAUNCHER_STICKY") || !gtk_widget_get_visible(w))
    return FALSE;
  gtk_widget_hide(w);
  launcher_hidden_at = g_get_monotonic_time();
  if (!launcher_quit_source)
    launcher_quit_source = g_timeout_add(700, launcher_quit_later, NULL);
  return FALSE;
}
/* Appelé quand le bouton du dock (ou Super) relance le lanceur déjà
   ouvert : il se ferme. */
static void launcher_toggle(void) {
  if (launcher_hidden_at &&
      g_get_monotonic_time() - launcher_hidden_at < 700 * 1000) {
    if (launcher_quit_source)
      g_source_remove(launcher_quit_source);
    launcher_quit_source = 0;
    gtk_widget_destroy(window);
    return;
  }
  if (gtk_widget_get_visible(window))
    gtk_widget_destroy(window);
}
/* Le lanceur est un processus séparé : le dock publie son bouton sur la racine X11. */
#include "ruxen-taskbar-style.h"
static gboolean launcher_dragged;
static guint launcher_settle_source;
static gboolean launcher_anchor(long *rect) {
  GdkDisplay *display=gdk_display_get_default();
  if (!GDK_IS_X11_DISPLAY(display)) return FALSE;
  Display *x=gdk_x11_display_get_xdisplay(display);
  Atom type=None;
  int format=0;
  unsigned long n=0, extra=0;
  unsigned char *data=NULL;
  gboolean ok=XGetWindowProperty(x,DefaultRootWindow(x),
      XInternAtom(x,"_RUXEN_LAUNCHER_ANCHOR",False),0,5,False,XA_CARDINAL,
      &type,&format,&n,&extra,&data)==Success &&
      type==XA_CARDINAL && format==32 && n==5 && data;
  if (ok) memcpy(rect,data,5*sizeof(long));
  if (data) XFree(data);
  return ok && rect[4]>=0 && rect[4]<=3;
}
static void launcher_set_position(gboolean force_anchor) {
  GtkWindow *win=GTK_WINDOW(window);
  GdkRectangle area;
  rx_workarea(win,&area);
  int width=MAX(160,MIN(488,area.width-22)),height=MAX(180,MIN(406,area.height-22));
  if (!gtk_widget_get_mapped(window)) gtk_window_set_default_size(win,width,height);
  else gtk_window_get_size(win,&width,&height);
  long rect[5];
  int x=area.x+MAX(8,area.width*8/100), y=area.y+area.height-height-8;
  if (launcher_anchor(rect)) {
    if (rect[4]==0) { x=(int)rect[0]-4; y=(int)rect[1]-height-5; }
    else if (rect[4]==1) { x=(int)rect[0]+5; y=(int)rect[1]; }
    else if (rect[4]==2) { x=(int)rect[0]-width-5; y=(int)rect[1]; }
    else { x=(int)rect[0]-4; y=(int)rect[1]+5; }
  }
  char *stored=pref_string("launcher-free-position","");
  int px,py;
  if (!force_anchor && sscanf(stored,"%d,%d",&px,&py)==2) { x=px; y=py; }
  g_free(stored);
  gtk_window_move(win,CLAMP(x,area.x+5,MAX(area.x+5,area.x+area.width-width-5)),
                      CLAMP(y,area.y+5,MAX(area.y+5,area.y+area.height-height-5)));
}
static gboolean launcher_save_drag(gpointer w) {
  launcher_settle_source=0;
  if (!launcher_dragged) return G_SOURCE_REMOVE;
  int x,y;
  gtk_window_get_position(GTK_WINDOW(w),&x,&y);
  char value[64]; g_snprintf(value,sizeof(value),"%d,%d",x,y);
  pref_set("launcher-free-position",value);
  return G_SOURCE_REMOVE;
}
static gboolean launcher_configure_anchor(GtkWidget *w,GdkEventConfigure *e,gpointer data) {
  (void)e; (void)data;
  if (launcher_dragged) {
    if (launcher_settle_source) g_source_remove(launcher_settle_source);
    launcher_settle_source=g_timeout_add(330,launcher_save_drag,w);
  }
  return FALSE;
}
static gboolean launcher_handle_press(GtkWidget *w,GdkEventButton *e,gpointer data) {
  (void)w; (void)data;
  if (e->button!=1 && e->button!=3) return FALSE;
  if (e->button==3 || e->type==GDK_2BUTTON_PRESS) {
    launcher_dragged=FALSE;
    if (launcher_settle_source) {g_source_remove(launcher_settle_source);launcher_settle_source=0;}
    pref_set("launcher-free-position","");
    launcher_set_position(TRUE);
  } else {
    launcher_dragged=TRUE;
    gtk_window_begin_move_drag(GTK_WINDOW(window),1,(gint)e->x_root,(gint)e->y_root,e->time);
  }
  return TRUE;
}
static void launcher(void) {
  window = gtk_window_new(GTK_WINDOW_TOPLEVEL);
  gtk_widget_set_name(window, "launcher");
  dock_install_rail_style();
  gtk_style_context_add_class(gtk_widget_get_style_context(window),"orbis-launcher");
  gtk_window_set_title(GTK_WINDOW(window), "Ruxen — Recherche");
  gtk_window_set_decorated(GTK_WINDOW(window), FALSE);
  GdkScreen *screen = gtk_widget_get_screen(window);
  if (gdk_screen_is_composited(screen))
    gtk_style_context_add_class(gtk_widget_get_style_context(window),"shell-glass");
  rx_round_window(window, 14);
  launcher_set_position(FALSE);
  g_signal_connect(window,"configure-event",G_CALLBACK(launcher_configure_anchor),NULL);
  GdkRectangle area;
  rx_workarea(GTK_WINDOW(window), &area);
  GtkWidget *outer = box(1, 8), *top = box(0, 8), *content = box(0, 10),
            *left = box(1, 6), *detail = box(1, 8);
  gtk_style_context_add_class(gtk_widget_get_style_context(outer),"orbis-launch-wrap");
  gtk_container_set_border_width(GTK_CONTAINER(outer), 10);
  GtkWidget *handle=gtk_event_box_new(), *mark=gtk_label_new("···");
  gtk_style_context_add_class(gtk_widget_get_style_context(mark),"orbis-launch-handle");
  gtk_widget_set_size_request(mark,54,10);
  gtk_widget_set_halign(handle,GTK_ALIGN_CENTER);
  gtk_widget_add_events(handle,GDK_BUTTON_PRESS_MASK);
  gtk_widget_set_tooltip_text(handle,"Glisser pour déplacer · clic droit pour réancrer");
  gtk_container_add(GTK_CONTAINER(handle),mark);
  g_signal_connect(handle,"button-press-event",G_CALLBACK(launcher_handle_press),NULL);
  gtk_box_pack_start(GTK_BOX(outer),handle,FALSE,FALSE,0);
  gtk_container_add(GTK_CONTAINER(window), outer);
  launcher_search = gtk_search_entry_new();
  gtk_entry_set_placeholder_text(
      GTK_ENTRY(launcher_search),
      "Applications, fichiers, paramètres…");
  gtk_style_context_add_class(gtk_widget_get_style_context(launcher_search),
                              "launcher-search");
  gtk_box_pack_start(GTK_BOX(top), launcher_search, TRUE, TRUE, 0);
  /* Pas de bouton de fermeture : le bouton du dock ouvre et ferme le
     lanceur, comme Échap ou un clic en dehors. */
  g_signal_connect(window, "focus-out-event", G_CALLBACK(launcher_focus_out),
                   NULL);
  gtk_box_pack_start(GTK_BOX(outer), top, FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(outer), content, TRUE, TRUE, 0);
  gtk_box_pack_start(GTK_BOX(content), left, TRUE, TRUE, 0);
  gtk_widget_set_size_request(detail, 140, -1);
  if (area.width < 515) gtk_widget_set_no_show_all(detail, TRUE);
  gtk_style_context_add_class(gtk_widget_get_style_context(detail),
                              "launcher-detail");
  gtk_box_pack_end(GTK_BOX(content), detail, FALSE, FALSE, 0);
  GtkWidget *scroll = gtk_scrolled_window_new(NULL, NULL);
  gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll), GTK_POLICY_NEVER,
                                 GTK_POLICY_AUTOMATIC);
  launcher_list = gtk_list_box_new();
  gtk_list_box_set_filter_func(GTK_LIST_BOX(launcher_list), launcher_match,
                               NULL, NULL);
  gtk_list_box_set_header_func(GTK_LIST_BOX(launcher_list), launcher_header,
                               NULL, NULL);
  gtk_container_add(GTK_CONTAINER(scroll), launcher_list);
  gtk_box_pack_start(GTK_BOX(left), scroll, TRUE, TRUE, 0);
  launcher_empty = label("Aucun résultat.", "muted");
  gtk_box_pack_start(GTK_BOX(left), launcher_empty, FALSE, FALSE, 0);
  for (guint i = 0; i < G_N_ELEMENTS(launcher_apps); i++) {
    const LauncherApp *a = &launcher_apps[i];
    /* Masque les applications optionnelles absentes (Firefox, VLC,
       LibreOffice s'installent depuis la Boutique). */
    char **argv = NULL;
    gboolean present = TRUE;
    if (g_shell_parse_argv(a->command, NULL, &argv, NULL))
      for (int k = 0; argv[k] && k < 2; k++)
        if (argv[k][0] == '/' && !g_file_test(argv[k], G_FILE_TEST_IS_EXECUTABLE))
          present = FALSE;
    g_strfreev(argv);
    if (present)
      launcher_add(a->name, a->description, a->icon, a->command, a->category);
  }
  GList *installed=g_app_info_get_all();
  for(GList *it=installed;it;it=it->next){
    GAppInfo *app=it->data;
    if(!G_IS_DESKTOP_APP_INFO(app)||!g_app_info_should_show(app))continue;
    char *flatpak_id=g_desktop_app_info_get_string(G_DESKTOP_APP_INFO(app),"X-Flatpak");
    GDesktopAppInfo *desktop=G_DESKTOP_APP_INFO(app);
    const char *entry=g_desktop_app_info_get_filename(desktop);
    const char *executable=g_app_info_get_executable(app);
    gboolean studio=entry&&g_str_has_prefix(entry,"/usr/share/applications/os.ruxen.studio.")&&
      executable&&g_str_has_prefix(executable,"/usr/lib/ruxen/apps/")&&
      !strstr(executable,"/../")&&g_file_test(executable,G_FILE_TEST_IS_EXECUTABLE)&&
      g_desktop_app_info_get_boolean(desktop,"X-Ruxen-Studio");
    if(!flatpak_id&&!studio)continue;
    g_free(flatpak_id);
    GIcon *icon=g_app_info_get_icon(app);const char *name="application-x-executable";
    if(icon&&G_IS_THEMED_ICON(icon)){const char *const *names=g_themed_icon_get_names(G_THEMED_ICON(icon));if(names&&names[0])name=names[0];}
    const char *details=studio?g_app_info_get_description(app):"Application installée · Flatpak";
    GtkWidget *row=launcher_add(g_app_info_get_display_name(app),details?details:"Ruxen Studio",name,"",studio?"Studio":"Applications installées");
    g_object_set_data_full(G_OBJECT(row),"desktop-app",g_object_ref(app),g_object_unref);
  }
  g_list_free_full(installed,g_object_unref);
  /* Search actual files, bounded to avoid blocking on a large home directory.
   */
  char *documents = g_build_filename(g_get_home_dir(), "Documents", NULL);
  GDir *dir = g_dir_open(documents, 0, NULL);
  if (dir) {
    const char *name;
    int count = 0;
    while (count < 80 && (name = g_dir_read_name(dir))) {
      if (name[0] == '.')
        continue;
      char *path = g_build_filename(documents, name, NULL);
      if (g_file_test(path, G_FILE_TEST_IS_REGULAR)) {
        char *quoted = g_shell_quote(path),
             *cmd = g_strconcat("/usr/bin/xdg-open ", quoted, NULL);
        launcher_add(name, "Documents", "text-x-generic", cmd, "Documents");
        g_free(cmd);
        g_free(quoted);
        count++;
      }
      g_free(path);
    }
    g_dir_close(dir);
  }
  g_free(documents);
  detail_icon = gtk_image_new();
  detail_name = gtk_label_new("");
  gtk_style_context_add_class(gtk_widget_get_style_context(detail_name),
                              "launcher-title");
  detail_description = gtk_label_new("");
  gtk_label_set_line_wrap(GTK_LABEL(detail_description), TRUE);
  detail_category = gtk_label_new("");
  gtk_box_pack_start(GTK_BOX(detail), detail_icon, FALSE, FALSE, 8);
  gtk_box_pack_start(GTK_BOX(detail), detail_name, FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(detail), detail_description, FALSE, FALSE, 0);
  detail_open = button("Ouvrir  ↗", NULL);
  gtk_style_context_add_class(gtk_widget_get_style_context(detail_open),
                              "suggested-action");
  g_signal_connect(detail_open, "clicked", G_CALLBACK(launcher_run), NULL);
  gtk_box_pack_start(GTK_BOX(detail), detail_open, FALSE, FALSE, 2);
  gtk_box_pack_start(GTK_BOX(detail),
                     gtk_separator_new(GTK_ORIENTATION_HORIZONTAL), FALSE,
                     FALSE, 8);
  gtk_box_pack_start(GTK_BOX(detail), detail_category, FALSE, FALSE, 0);
  gtk_box_pack_end(GTK_BOX(detail),
                   gtk_label_new("Échap pour fermer"),
                   FALSE, FALSE, 12);
  g_signal_connect(launcher_search, "changed", G_CALLBACK(launcher_filter),
                   NULL);
  g_signal_connect(launcher_search, "activate", G_CALLBACK(search_activate),
                   NULL);
  g_signal_connect(launcher_list, "row-selected", G_CALLBACK(launcher_select),
                   NULL);
  g_signal_connect(launcher_list, "row-activated",
                   G_CALLBACK(launcher_activate), NULL);
  g_signal_connect(window, "key-press-event", G_CALLBACK(launcher_keys), NULL);
  g_signal_connect(window, "destroy", G_CALLBACK(gtk_main_quit), NULL);
  if (launcher_initial_query[0])
    gtk_entry_set_text(GTK_ENTRY(launcher_search), launcher_initial_query);
}
