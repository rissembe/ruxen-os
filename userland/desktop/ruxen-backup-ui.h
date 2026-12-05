/* Outils d’interface partagés ; argv explicite, traitements asynchrones. */
#ifndef RUXEN_BACKUP_UI_H
#define RUXEN_BACKUP_UI_H
#include <gio/gio.h>
#include <gtk/gtk.h>
#include <string.h>
static inline GtkWidget *temps_label(GtkWidget *box, const char *s) {
  GtkWidget *w = gtk_label_new(s);
  gtk_label_set_line_wrap(GTK_LABEL(w), TRUE);
  gtk_label_set_max_width_chars(GTK_LABEL(w), 90);
  gtk_label_set_xalign(GTK_LABEL(w), 0);
  gtk_box_pack_start(GTK_BOX(box), w, FALSE, FALSE, 4);
  return w;
}
static inline GtkWidget *temps_button(GtkWidget *box, const char *s,
                                      GCallback cb, gpointer data) {
  GtkWidget *w = gtk_button_new_with_label(s);
  gtk_box_pack_start(GTK_BOX(box), w, FALSE, FALSE, 3);
  g_signal_connect(w, "clicked", cb, data);
  return w;
}
static inline gboolean temps_confirm(GtkWindow *parent, const char *s) {
  GtkWidget *d =
      gtk_message_dialog_new(parent, GTK_DIALOG_MODAL, GTK_MESSAGE_QUESTION,
                             GTK_BUTTONS_OK_CANCEL, "%s", s);
  gboolean yes = gtk_dialog_run(GTK_DIALOG(d)) == GTK_RESPONSE_OK;
  gtk_widget_destroy(d);
  return yes;
}
static inline void temps_style(void) {
  GtkCssProvider *p = gtk_css_provider_new();
  gtk_css_provider_load_from_data(
      p,
      "window {background:#fbfaf7;color:#14161f;font-family:Manrope;} button "
      "{border-radius:12px;padding:8px;} .titre {font-size:22px;font-weight:bold;} .suggested-action "
      "{background:#e39b2d;color:#14161f;}",
      -1, NULL);
  gtk_style_context_add_provider_for_screen(
      gdk_screen_get_default(), GTK_STYLE_PROVIDER(p),
      GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
  g_object_unref(p);
}
#endif
