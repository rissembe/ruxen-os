#define _GNU_SOURCE
#include <crypt.h>
#include <fcntl.h>
#include <grp.h>
#include <gtk/gtk.h>
#include <pwd.h>
#include <shadow.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include "ruxen-avatar.h"
static void login_set_secret_visibility(GtkEntry *e, gboolean show) {
  gtk_entry_set_visibility(e,show);
  const char *name=show?"view-conceal-symbolic":"view-reveal-symbolic";
  GtkIconTheme *theme=gtk_icon_theme_get_default();
  if (!gtk_icon_theme_has_icon(theme,name)) name=show?"changes-prevent-symbolic":"changes-allow-symbolic";
  gtk_entry_set_icon_from_icon_name(e,GTK_ENTRY_ICON_SECONDARY,name);
  gtk_entry_set_icon_tooltip_text(e,GTK_ENTRY_ICON_SECONDARY,show?"Masquer le mot de passe":"Afficher le mot de passe");
}
static void login_toggle_secret(GtkEntry *e,GtkEntryIconPosition where,GdkEvent *event,gpointer data) {
  (void)event;(void)data;
  if (where==GTK_ENTRY_ICON_SECONDARY) login_set_secret_visibility(e,!gtk_entry_get_visibility(e));
}
static gboolean login_hide_secret(GtkWidget *e,GdkEventFocus *event,gpointer data) {
  (void)event;(void)data;login_set_secret_visibility(GTK_ENTRY(e),FALSE);return FALSE;
}
static void input_progress(GtkEditable *editable, gpointer unused) {
  (void)unused;
  if (!getenv("RUXEN_LOGIN_DEBUG"))
    return;
  FILE *f = fopen("/run/ruxen-login-input-length", "w");
  if (f) {
    fprintf(f, "%zu\n", strlen(gtk_entry_get_text(GTK_ENTRY(editable))));
    fclose(f);
    chmod("/run/ruxen-login-input-length", 0644);
  }
}
static gboolean login_ready(gpointer unused) {
  (void)unused;
  FILE *f = fopen("/run/ruxen-login-ready", "w");
  if (f) {
    fputs("ready\n", f);
    fclose(f);
  }
  return G_SOURCE_REMOVE;
}
static GPid login_wm;
static void login_manager(void) {
  gint status = 0;
  GError *error = NULL;
  if (!g_spawn_command_line_sync("/usr/bin/xsetroot -solid '#dbeafe'", NULL,
                                 NULL, &status, &error) ||
      !WIFEXITED(status) || WEXITSTATUS(status) != 0) {
    fprintf(stderr, "login: fond d’écran indisponible%s%s\n", error ? ": " : "",
            error ? error->message : "");
    if (error)
      g_error_free(error);
  }
  char *argv[] = {"/usr/bin/openbox", "--config-file",
                  "/etc/xdg/openbox/login.xml", NULL};
  g_spawn_async(NULL, argv, NULL, G_SPAWN_DO_NOT_REAP_CHILD, NULL, NULL,
                &login_wm, NULL);
}
static GtkWidget *window, *user_entry, *password_entry, *notice, *submit;
static GdkPixbuf *login_wall, *login_avatar;
static char *login_name, *login_home;
static GtkWidget *login_canvas, *avatar_area, *name_label;
static const char login_css[] =
    "* {font-family:Inter,Sans;}"
    "window {background-color:#0e1018;}"
    ".login-name {color:#fbfaf7;font-size:22px;font-weight:600;"
    "text-shadow:0 1px 3px rgba(0,0,0,.35);}"
    ".login-entry {min-height:38px;min-width:260px;color:#fbfaf7;"
    "background-color:rgba(255,255,255,.16);border:1px solid "
    "rgba(255,255,255,.22);border-radius:19px;padding:0 16px;caret-color:#fff;"
    "box-shadow:none;}"
    ".login-entry:focus {border-color:rgba(227,155,45,.9);"
    "background-color:rgba(255,255,255,.22);}"
    ".login-entry image {color:rgba(255,255,255,.8);}"
    ".login-submit {background-image:none;min-height:38px;min-width:38px;"
    "padding:0;background-color:rgba(255,255,255,.16);color:#fff;border:1px "
    "solid rgba(255,255,255,.22);border-radius:19px;box-shadow:none;}"
    ".login-submit:hover {background-color:#e39b2d;color:#1b1406;"
    "border-color:#e39b2d;}"
    ".login-notice {font-size:12px;color:rgba(255,255,255,.78);}"
    ".login-power {background:transparent;border:0;box-shadow:none;"
    "color:#fbfaf7;border-radius:0;padding:8px 10px;}"
    ".login-power:hover {color:#ffd096;}";
static gboolean login_draw(GtkWidget *w, cairo_t *cr, gpointer unused) {
  (void)unused;
  int width = gtk_widget_get_allocated_width(w),
      height = gtk_widget_get_allocated_height(w);
  rx_paint_backdrop(cr, login_wall, width, height, 14, .42);
  time_t now = time(NULL);
  struct tm tm;
  localtime_r(&now, &tm);
  char clock[16], date[80];
  strftime(clock, sizeof clock, "%H:%M", &tm);
  rx_date_fr(&tm, TRUE, date, sizeof date);
  double top = height * .12;
  rx_paint_text(cr, date, "Inter, Sans Medium 17", width / 2.0, top, .92);
  rx_paint_text(cr, clock, "Inter, Sans Semi-Bold 76", width / 2.0, top + 30, 1);
  return FALSE;
}
static gboolean avatar_draw(GtkWidget *w, cairo_t *cr, gpointer unused) {
  (void)unused;
  int s = gtk_widget_get_allocated_width(w);
  rx_paint_avatar(cr, login_avatar, login_name, s / 2.0, s / 2.0, s / 2.0 - 4);
  return FALSE;
}
static gboolean login_tick(gpointer unused) {
  (void)unused;
  gtk_widget_queue_draw(login_canvas);
  return G_SOURCE_CONTINUE;
}
static void login_profile(const char *user) {
  struct passwd *pw = user && *user ? getpwnam(user) : NULL;
  g_free(login_home);
  g_free(login_name);
  g_clear_object(&login_avatar);
  login_home = g_strdup(pw ? pw->pw_dir : "/nonexistent");
  login_name = pw ? rx_profile_display_name(login_home, pw->pw_name)
                  : g_strdup(user && *user ? user : "Ruxen");
  login_avatar = rx_profile_avatar(login_home, 256);
  if (!login_wall) {
    GdkScreen *sc = gdk_screen_get_default();
    login_wall = rx_profile_wallpaper(login_home, gdk_screen_get_width(sc),
                                      gdk_screen_get_height(sc));
  }
  if (name_label)
    gtk_label_set_text(GTK_LABEL(name_label), login_name);
  if (avatar_area)
    gtk_widget_queue_draw(avatar_area);
}
static void user_changed(GtkEditable *e, gpointer unused) {
  (void)unused;
  login_profile(gtk_entry_get_text(GTK_ENTRY(e)));
}
static void power_clicked(GtkButton *b, gpointer command) {
  (void)b;
  gboolean reboot=g_strcmp0(command,"/sbin/reboot")==0;
  GtkWidget *dialog=gtk_message_dialog_new(GTK_WINDOW(window),GTK_DIALOG_MODAL|GTK_DIALOG_DESTROY_WITH_PARENT,
      GTK_MESSAGE_QUESTION,GTK_BUTTONS_NONE,"%s",reboot?"Redémarrer Ruxen ?":"Éteindre l’ordinateur ?");
  gtk_window_set_title(GTK_WINDOW(dialog),reboot?"Redémarrer":"Éteindre");
  gtk_dialog_add_buttons(GTK_DIALOG(dialog),"Annuler",GTK_RESPONSE_CANCEL,reboot?"Redémarrer":"Éteindre",GTK_RESPONSE_ACCEPT,NULL);
  gtk_dialog_set_default_response(GTK_DIALOG(dialog),GTK_RESPONSE_CANCEL);
  int answer=gtk_dialog_run(GTK_DIALOG(dialog));
  gtk_widget_destroy(dialog);
  if (answer==GTK_RESPONSE_ACCEPT) g_spawn_command_line_async(command,NULL);
}
static gboolean enable(gpointer unused) {
  (void)unused;
  gtk_widget_set_sensitive(submit, TRUE);
  return G_SOURCE_REMOVE;
}
static void session_done(GPid pid, gint status, gpointer unused) {
  (void)status;
  (void)unused;
  kill(-pid, SIGTERM);
  g_spawn_close_pid(pid);
  gtk_main_quit();
}
static void start_session(struct passwd *pw);
static void login_click(GtkWidget *button, gpointer unused) {
  (void)button;
  (void)unused;
  if (!gtk_widget_get_sensitive(submit)) return;
  login_set_secret_visibility(GTK_ENTRY(password_entry),FALSE);
  const char *name = gtk_entry_get_text(GTK_ENTRY(user_entry));
  struct passwd *pw = getpwnam(name);
  struct spwd *sp =
      pw && pw->pw_uid >= 1000 && pw->pw_uid < 65534 ? getspnam(name) : NULL;
  char *secret = g_strdup(gtk_entry_get_text(GTK_ENTRY(password_entry)));
  const char *hash = sp ? sp->sp_pwdp : NULL;
  char *computed =
      hash && hash[0] != '!' && hash[0] != '*' ? crypt(secret, hash) : NULL;
  int ok = computed && hash && strlen(computed) == strlen(hash);
  if (ok) {
    unsigned char mismatch = 0;
    for (size_t i = 0; i < strlen(hash); i++)
      mismatch |= computed[i] ^ hash[i];
    ok = mismatch == 0;
  }
  if (getenv("RUXEN_LOGIN_DEBUG"))
    fprintf(stderr,
            "auth-debug uid=%u shadow=%d length=%zu crypt=%d equal=%d\n",
            pw ? (unsigned)pw->pw_uid : 0, sp != NULL, strlen(secret),
            computed != NULL, ok);
  explicit_bzero(secret, strlen(secret));
  g_free(secret);
  gtk_entry_set_text(GTK_ENTRY(password_entry), "");
  if (!ok) {
    gtk_label_set_text(GTK_LABEL(notice),
                       "Identifiant ou mot de passe incorrect.");
    gtk_widget_set_sensitive(submit, FALSE);
    g_timeout_add_seconds(2, enable, NULL);
    return;
  }
  start_session(pw);
}
/* Ouvre la session graphique de pw (déjà authentifié, ou connexion
   automatique choisie à l'installation). */
static void start_session(struct passwd *pw) {
  uid_t uid = pw->pw_uid;
  gid_t gid = pw->pw_gid;
  char *home = g_strdup(pw->pw_dir), *username = g_strdup(pw->pw_name);
  char runtime[128];
  snprintf(runtime, sizeof runtime, "/run/user/%u", uid);
  g_mkdir_with_parents(runtime, 0700);
  chown(runtime, uid, gid);
  chmod(runtime, 0700);
  chown("/run/ruxen/Xauthority", uid, gid);
  chmod("/run/ruxen/Xauthority", 0600);
  if (login_wm > 1) {
    kill(login_wm, SIGTERM);
    waitpid(login_wm, NULL, 0);
    login_wm = 0;
  }
  pid_t pid = fork();
  if (pid == 0) {
    setsid();
    if (initgroups(username, gid) || setgid(gid) || setuid(uid))
      _exit(126);
    clearenv();
    setenv("HOME", home, 1);
    setenv("USER", username, 1);
    setenv("LOGNAME", username, 1);
    setenv("SHELL", "/bin/sh", 1);
    setenv("PATH", "/usr/bin:/bin:/usr/sbin:/sbin", 1);
    setenv("DISPLAY", ":0", 1);
    setenv("XAUTHORITY", "/run/ruxen/Xauthority", 1);
    setenv("XDG_RUNTIME_DIR", runtime, 1);
    setenv("XDG_CURRENT_DESKTOP", "Ruxen", 1);
    char *data_dirs=g_strdup_printf("/usr/local/share:/usr/share:%s/.local/share/flatpak/exports/share:/var/lib/flatpak/exports/share",home);
    setenv("XDG_DATA_DIRS",data_dirs,1);g_free(data_dirs);
    char *services=g_build_filename(home,".local","share","flatpak","exports","share","dbus-1","services",NULL);
    g_mkdir_with_parents(services,0755);g_free(services);
    setenv("LANG", "C.UTF-8", 1);
    {
      FILE *lf = fopen("/etc/default/locale", "r");
      char line[128];
      while (lf && fgets(line, sizeof line, lf))
        if (!strncmp(line, "LANG=", 5)) {
          char *v = line + 5;
          v[strcspn(v, "\r\n")] = 0;
          if (*v == '"') { v++; v[strcspn(v, "\"")] = 0; }
          if (*v && strlen(v) < 40) setenv("LANG", v, 1);
        }
      if (lf) fclose(lf);
    }
    setenv("GDK_BACKEND", "x11", 1);
    chdir(home);
    execl("/usr/bin/dbus-run-session", "dbus-run-session", "/etc/ruxen-session",
          (char *)NULL);
    _exit(127);
  }
  g_free(home);
  g_free(username);
  if (pid < 0) {
    gtk_label_set_text(GTK_LABEL(notice), "Impossible de lancer la session.");
    return;
  }
  gtk_widget_hide(window);
  g_child_watch_add(pid, session_done, NULL);
}
/* Connexion automatique (option de l'installateur) : une seule fois par
   démarrage, pour que « Se déconnecter » ramène bien à cet écran. Le fichier
   doit appartenir à root et n'être modifiable que par lui. */
static gboolean autologin(gpointer unused) {
  (void)unused;
  struct stat st;
  if (stat("/etc/ruxen/autologin", &st) || st.st_uid != 0 || (st.st_mode & 022) ||
      !access("/run/ruxen/autologin-done", F_OK))
    return G_SOURCE_REMOVE;
  char *name = NULL;
  if (!g_file_get_contents("/etc/ruxen/autologin", &name, NULL, NULL)) return G_SOURCE_REMOVE;
  g_strstrip(name);
  struct passwd *pw = *name ? getpwnam(name) : NULL;
  g_free(name);
  if (!pw || pw->pw_uid < 1000 || pw->pw_uid >= 65534) return G_SOURCE_REMOVE;
  int fd = open("/run/ruxen/autologin-done", O_CREAT | O_WRONLY, 0600);
  if (fd >= 0) close(fd);
  start_session(pw);
  return G_SOURCE_REMOVE;
}
int main(int argc, char **argv) {
  gtk_init(&argc, &argv);
  GtkCssProvider *provider = gtk_css_provider_new();
  gtk_css_provider_load_from_data(provider, login_css, -1, NULL);
  gtk_style_context_add_provider_for_screen(
      gdk_screen_get_default(), GTK_STYLE_PROVIDER(provider),
      GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
  login_manager();
  window = gtk_window_new(GTK_WINDOW_TOPLEVEL);
  gtk_window_set_title(GTK_WINDOW(window), "Bienvenue sur Ruxen");
  GdkScreen *screen = gdk_screen_get_default();
  gtk_window_set_default_size(GTK_WINDOW(window), gdk_screen_get_width(screen),
                              gdk_screen_get_height(screen));
  gtk_window_move(GTK_WINDOW(window), 0, 0);
  gtk_window_set_decorated(GTK_WINDOW(window), FALSE);
  g_signal_connect(window, "destroy", G_CALLBACK(gtk_main_quit), NULL);
  GtkWidget *overlay = gtk_overlay_new();
  gtk_container_add(GTK_CONTAINER(window), overlay);
  login_canvas = gtk_drawing_area_new();
  g_signal_connect(login_canvas, "draw", G_CALLBACK(login_draw), NULL);
  gtk_container_add(GTK_CONTAINER(overlay), login_canvas);
  GtkWidget *main = gtk_box_new(GTK_ORIENTATION_VERTICAL, 14);
  gtk_widget_set_halign(main, GTK_ALIGN_CENTER);
  gtk_widget_set_valign(main, GTK_ALIGN_CENTER);
  gtk_widget_set_margin_top(main, 120);
  gtk_overlay_add_overlay(GTK_OVERLAY(overlay), main);
  char saved[64] = "";
  FILE *f = fopen("/etc/ruxen/desktop-user", "r");
  if (f) {
    if (fgets(saved, sizeof saved, f))
      saved[strcspn(saved, "\r\n")] = 0;
    fclose(f);
  }
  login_profile(saved);
  avatar_area = gtk_drawing_area_new();
  gtk_widget_set_size_request(avatar_area, 128, 128);
  gtk_widget_set_halign(avatar_area, GTK_ALIGN_CENTER);
  g_signal_connect(avatar_area, "draw", G_CALLBACK(avatar_draw), NULL);
  gtk_box_pack_start(GTK_BOX(main), avatar_area, FALSE, FALSE, 0);
  name_label = gtk_label_new(login_name);
  gtk_style_context_add_class(gtk_widget_get_style_context(name_label),
                              "login-name");
  gtk_box_pack_start(GTK_BOX(main), name_label, FALSE, FALSE, 0);
  user_entry = gtk_entry_new();
  gtk_style_context_add_class(gtk_widget_get_style_context(user_entry),
                              "login-entry");
  gtk_entry_set_placeholder_text(GTK_ENTRY(user_entry), "Nom d'utilisateur");
  gtk_entry_set_text(GTK_ENTRY(user_entry), saved);
  g_signal_connect(user_entry, "changed", G_CALLBACK(user_changed), NULL);
  gtk_widget_set_no_show_all(user_entry, *saved != 0);
  gtk_box_pack_start(GTK_BOX(main), user_entry, FALSE, FALSE, 0);
  GtkWidget *row = gtk_grid_new();
  gtk_grid_set_column_spacing(GTK_GRID(row),8);
  gtk_grid_set_row_spacing(GTK_GRID(row),10);
  gtk_widget_set_halign(row, GTK_ALIGN_CENTER);
  password_entry = gtk_entry_new();
  gtk_style_context_add_class(gtk_widget_get_style_context(password_entry),
                              "login-entry");
  login_set_secret_visibility(GTK_ENTRY(password_entry),FALSE);
  gtk_entry_set_icon_activatable(GTK_ENTRY(password_entry),GTK_ENTRY_ICON_SECONDARY,TRUE);
  g_signal_connect(password_entry,"icon-release",G_CALLBACK(login_toggle_secret),NULL);
  g_signal_connect(password_entry,"focus-out-event",G_CALLBACK(login_hide_secret),NULL);
  g_signal_connect(password_entry, "changed", G_CALLBACK(input_progress), NULL);
  input_progress(GTK_EDITABLE(password_entry), NULL);
  gtk_entry_set_placeholder_text(GTK_ENTRY(password_entry), "Mot de passe");
  g_signal_connect(password_entry, "activate", G_CALLBACK(login_click), NULL);
  gtk_grid_attach(GTK_GRID(row),password_entry,1,0,1,1);
  submit = gtk_button_new_from_icon_name("go-next-symbolic", GTK_ICON_SIZE_BUTTON);
  gtk_widget_set_tooltip_text(submit, "Ouvrir ma session");
  gtk_style_context_add_class(gtk_widget_get_style_context(submit),
                              "login-submit");
  g_signal_connect(submit, "clicked", G_CALLBACK(login_click), NULL);
  GtkWidget *balance=gtk_box_new(GTK_ORIENTATION_HORIZONTAL,0);
  GtkSizeGroup *sides=gtk_size_group_new(GTK_SIZE_GROUP_HORIZONTAL);
  gtk_size_group_add_widget(sides,balance);
  gtk_size_group_add_widget(sides,submit);
  g_object_unref(sides);
  gtk_grid_attach(GTK_GRID(row),balance,0,0,1,1);
  gtk_grid_attach(GTK_GRID(row),submit,2,0,1,1);
  gtk_box_pack_start(GTK_BOX(main), row, FALSE, FALSE, 0);
  notice = gtk_label_new("Saisissez votre mot de passe");
  gtk_widget_set_halign(notice,GTK_ALIGN_CENTER);
  gtk_label_set_justify(GTK_LABEL(notice),GTK_JUSTIFY_CENTER);
  gtk_style_context_add_class(gtk_widget_get_style_context(notice),
                              "login-notice");
  gtk_label_set_line_wrap(GTK_LABEL(notice), TRUE);
  gtk_box_pack_start(GTK_BOX(main), notice, FALSE, FALSE, 0);
  /* Redémarrer / éteindre, en bas à droite (la connexion tourne en root). */
  GtkWidget *power = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
  gtk_widget_set_halign(power, GTK_ALIGN_END);
  gtk_widget_set_valign(power, GTK_ALIGN_END);
  gtk_widget_set_margin_end(power, 24);
  gtk_widget_set_margin_bottom(power, 20);
  const char *picons[] = {"system-reboot-symbolic", "system-shutdown-symbolic"},
             *ptips[] = {"Redémarrer", "Éteindre"},
             *pcmds[] = {"/sbin/reboot", "/sbin/poweroff"};
  for (int i = 0; i < 2; i++) {
    GtkWidget *pb = gtk_button_new_with_label(ptips[i]);
    gtk_button_set_image(GTK_BUTTON(pb),gtk_image_new_from_icon_name(picons[i],GTK_ICON_SIZE_BUTTON));
    gtk_button_set_always_show_image(GTK_BUTTON(pb),TRUE);
    gtk_widget_set_tooltip_text(pb,ptips[i]);
    gtk_style_context_add_class(gtk_widget_get_style_context(pb), "login-power");
    g_signal_connect(pb, "clicked", G_CALLBACK(power_clicked), (gpointer)pcmds[i]);
    gtk_box_pack_start(GTK_BOX(power), pb, FALSE, FALSE, 0);
  }
  gtk_overlay_add_overlay(GTK_OVERLAY(overlay), power);
  g_timeout_add_seconds(1, login_tick, NULL);
  gtk_widget_show_all(window);
  gtk_window_present(GTK_WINDOW(window));
  gtk_widget_grab_focus(password_entry);
  g_idle_add(login_ready, NULL);
  g_timeout_add(400, autologin, NULL);
  gtk_main();
  return 0;
}
