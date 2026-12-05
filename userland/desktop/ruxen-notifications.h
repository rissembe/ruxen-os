#ifndef RUXEN_NOTIFICATIONS_H
#define RUXEN_NOTIFICATIONS_H

/* Session-local notification drawer. No history is persisted or forwarded. */
#include <gtk/gtk.h>
#include <gio/gio.h>

#define RX_NOTIF_BUS "org.freedesktop.Notifications"
#define RX_NOTIF_PATH "/org/freedesktop/Notifications"
#define RX_NOTIF_LIMIT 24

typedef struct {
  guint32 id;
  guint timer;
  char *sender, *app, *summary, *body;
  GDateTime *received;
} RxNotification;

static GQueue rx_notifications = G_QUEUE_INIT;
static guint32 rx_notification_next = 1;
static GDBusConnection *rx_notifications_bus;
static GDBusNodeInfo *rx_notifications_info;
static guint rx_notifications_registration;
static guint rx_notifications_owner;
static gboolean rx_notifications_owns_name;
static GtkWidget *rx_notifications_drawer;
static GtkWidget *rx_notifications_list;
static GtkWidget *rx_notifications_clear;
static GtkWidget *rx_notifications_status;
static guint rx_notifications_repaint;

static const char rx_notifications_xml[] =
  "<node><interface name='org.freedesktop.Notifications'>"
  "<method name='GetCapabilities'><arg type='as' direction='out'/></method>"
  "<method name='GetServerInformation'><arg type='s' direction='out'/>"
  "<arg type='s' direction='out'/><arg type='s' direction='out'/>"
  "<arg type='s' direction='out'/></method>"
  "<method name='Notify'>"
  "<arg type='s' direction='in'/><arg type='u' direction='in'/>"
  "<arg type='s' direction='in'/><arg type='s' direction='in'/>"
  "<arg type='s' direction='in'/><arg type='as' direction='in'/>"
  "<arg type='a{sv}' direction='in'/><arg type='i' direction='in'/>"
  "<arg type='u' direction='out'/></method>"
  "<method name='CloseNotification'><arg type='u' direction='in'/></method>"
  "<signal name='NotificationClosed'><arg type='u'/><arg type='u'/></signal>"
  "</interface></node>";

static guint rx_notifications_count(void) {
  return g_queue_get_length(&rx_notifications);
}

static void rx_notification_free(gpointer data) {
  RxNotification *n = data;
  if (n->timer) g_source_remove(n->timer);
  g_free(n->sender);
  g_free(n->app);
  g_free(n->summary);
  g_free(n->body);
  g_date_time_unref(n->received);
  g_free(n);
}

static char *rx_notification_plain(const char *text, gsize limit) {
  /* D-Bus guarantees UTF-8 for string arguments. Bound entries before dup. */
  const char *end = text;
  for (gsize i = 0; i < limit && *end; ++i) end = g_utf8_next_char(end);
  return g_strndup(text, (gsize)(end - text));
}

static RxNotification *rx_notification_find(guint32 id) {
  for (GList *l = rx_notifications.head; l; l = l->next) {
    RxNotification *n = l->data;
    if (n->id == id) return n;
  }
  return NULL;
}

static void rx_notifications_render(void);
static gboolean rx_notifications_render_idle(gpointer unused) {
  (void)unused;
  rx_notifications_repaint = 0;
  rx_notifications_render();
  return G_SOURCE_REMOVE;
}

static void rx_notifications_changed(void) {
  if (rx_notifications_status)
    gtk_widget_queue_draw(rx_notifications_status);
  /* Keep a button owned by the active signal alive until its callback ends. */
  if (rx_notifications_list && !rx_notifications_repaint)
    rx_notifications_repaint = g_idle_add(rx_notifications_render_idle, NULL);
}

static void rx_notification_remove(RxNotification *n, guint32 reason) {
  guint32 id = n->id;
  g_queue_remove(&rx_notifications, n);
  rx_notification_free(n);
  if (rx_notifications_owns_name && rx_notifications_bus)
    g_dbus_connection_emit_signal(rx_notifications_bus, NULL,
        RX_NOTIF_PATH, RX_NOTIF_BUS, "NotificationClosed",
        g_variant_new("(uu)", id, reason), NULL);
}

static gboolean rx_notification_expire(gpointer data) {
  RxNotification *n = data;
  n->timer = 0;
  rx_notification_remove(n, 1);
  rx_notifications_changed();
  return G_SOURCE_REMOVE;
}

static void rx_notifications_call(GDBusConnection *connection,
    const char *sender, const char *object_path, const char *interface_name,
    const char *method, GVariant *params, GDBusMethodInvocation *inv,
    gpointer data) {
  (void)connection; (void)object_path; (void)interface_name; (void)data;
  /* During name acquisition, our unique D-Bus name is not a public service. */
  if (!rx_notifications_owns_name) {
    g_dbus_method_invocation_return_error_literal(inv, G_DBUS_ERROR,
      G_DBUS_ERROR_FAILED, "Le serveur de notifications n’est pas actif.");
    return;
  }
  if (!strcmp(method, "GetServerInformation")) {
    g_dbus_method_invocation_return_value(inv,
        g_variant_new("(ssss)", "Ruxen", "Ruxen", "0.1", "1.3"));
  } else if (!strcmp(method, "GetCapabilities")) {
    const char *caps[] = {"body", NULL};
    g_dbus_method_invocation_return_value(inv, g_variant_new("(^as)", caps));
  } else if (!strcmp(method, "Notify")) {
    const char *app, *icon, *summary, *body;
    guint32 replaces;
    gint timeout;
    GVariant *actions, *hints;
    g_variant_get(params, "(&su&s&s&s@as@a{sv}i)",
        &app, &replaces, &icon, &summary, &body, &actions, &hints, &timeout);
    /* Ignore third-party icon paths, commands, actions, and unsupported hints. */
    (void)icon;
    g_variant_unref(actions);
    g_variant_unref(hints);
    RxNotification *old = replaces ? rx_notification_find(replaces) : NULL;
    if (old && strcmp(old->sender, sender)) old = NULL;
    RxNotification *n = g_new0(RxNotification, 1);
    n->sender = g_strdup(sender);
    n->app = rx_notification_plain(*app ? app : "Application", 48);
    n->summary = rx_notification_plain(*summary ? summary : "Notification", 120);
    n->body = rx_notification_plain(body, 500);
    n->received = g_date_time_new_now_local();
    if (old) {
      n->id = old->id;
      GList *node = g_queue_find(&rx_notifications, old);
      node->data = n;
      rx_notification_free(old);
    } else {
      do { n->id = rx_notification_next++; }
      while (!n->id || rx_notification_find(n->id));
      if (rx_notifications_count() >= RX_NOTIF_LIMIT)
        rx_notification_remove(g_queue_peek_tail(&rx_notifications), 4);
      g_queue_push_head(&rx_notifications, n);
    }
    if (timeout != 0)
      n->timer = g_timeout_add(timeout < 0 ? 300000 : CLAMP(timeout, 1, 604800000),
                               rx_notification_expire, n);
    g_dbus_method_invocation_return_value(inv, g_variant_new("(u)", n->id));
    rx_notifications_changed();
  } else if (!strcmp(method, "CloseNotification")) {
    guint32 id;
    g_variant_get(params, "(u)", &id);
    RxNotification *n = rx_notification_find(id);
    if (!n || strcmp(n->sender, sender)) {
      g_dbus_method_invocation_return_error_literal(inv, G_DBUS_ERROR,
          G_DBUS_ERROR_INVALID_ARGS, "Notification inconnue.");
      return;
    }
    rx_notification_remove(n, 3);
    g_dbus_method_invocation_return_value(inv, NULL);
    rx_notifications_changed();
  }
}

static const GDBusInterfaceVTable rx_notifications_vtable = {
  .method_call = rx_notifications_call
};

static void rx_notifications_bus_acquired(GDBusConnection *connection,
    const char *name, gpointer data) {
  (void)name; (void)data;
  rx_notifications_bus = g_object_ref(connection);
  rx_notifications_registration = g_dbus_connection_register_object(
      connection, RX_NOTIF_PATH, rx_notifications_info->interfaces[0],
      &rx_notifications_vtable, NULL, NULL, NULL);
}

static void rx_notifications_name_acquired(GDBusConnection *connection,
    const char *name, gpointer data) {
  (void)connection; (void)name; (void)data;
  rx_notifications_owns_name = rx_notifications_registration != 0;
  rx_notifications_changed();
}

static void rx_notifications_name_lost(GDBusConnection *connection,
    const char *name, gpointer data) {
  (void)connection; (void)name; (void)data;
  rx_notifications_owns_name = FALSE;
  if (rx_notifications_bus && rx_notifications_registration)
    g_dbus_connection_unregister_object(rx_notifications_bus,
                                        rx_notifications_registration);
  rx_notifications_registration = 0;
  g_clear_object(&rx_notifications_bus);
  rx_notifications_changed();
}

static void rx_notifications_init(void) {
  if (rx_notifications_owner) return;
  rx_notifications_info = g_dbus_node_info_new_for_xml(rx_notifications_xml, NULL);
  if (!rx_notifications_info) return;
  rx_notifications_owner = g_bus_own_name(G_BUS_TYPE_SESSION,
      RX_NOTIF_BUS, G_BUS_NAME_OWNER_FLAGS_DO_NOT_QUEUE,
      rx_notifications_bus_acquired, rx_notifications_name_acquired,
      rx_notifications_name_lost, NULL, NULL);
}

static GtkWidget *rx_notification_label(const char *text, const char *cls) {
  GtkWidget *label = gtk_label_new(text);
  gtk_label_set_xalign(GTK_LABEL(label), 0);
  gtk_style_context_add_class(gtk_widget_get_style_context(label), cls);
  return label;
}

static GtkWidget *rx_notification_icon(const char *name, int size) {
  GtkWidget *glyph = gtk_image_new_from_icon_name(name, GTK_ICON_SIZE_BUTTON);
  gtk_image_set_pixel_size(GTK_IMAGE(glyph), size);
  return glyph;
}

static void rx_notification_dismiss(GtkButton *unused, gpointer data) {
  (void)unused;
  RxNotification *n = rx_notification_find(GPOINTER_TO_UINT(data));
  if (n) rx_notification_remove(n, 2);
  rx_notifications_changed();
}

static void rx_notifications_dismiss_all(GtkButton *unused, gpointer data) {
  (void)unused; (void)data;
  while (!g_queue_is_empty(&rx_notifications))
    rx_notification_remove(g_queue_peek_head(&rx_notifications), 2);
  rx_notifications_changed();
}

static void rx_notifications_render(void) {
  if (!rx_notifications_list) return;
  GList *children = gtk_container_get_children(GTK_CONTAINER(rx_notifications_list));
  for (GList *l = children; l; l = l->next) gtk_widget_destroy(l->data);
  g_list_free(children);
  gtk_widget_set_sensitive(rx_notifications_clear, rx_notifications_count() > 0);
  for (GList *l = rx_notifications.head; l; l = l->next) {
    RxNotification *n = l->data;
    GtkWidget *card = gtk_box_new(GTK_ORIENTATION_VERTICAL, 5);
    gtk_style_context_add_class(gtk_widget_get_style_context(card), "rx-notification-card");
    GtkWidget *meta = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    GtkWidget *app = rx_notification_label(n->app, "rx-notification-meta");
    gtk_label_set_ellipsize(GTK_LABEL(app), PANGO_ELLIPSIZE_END);
    gtk_box_pack_start(GTK_BOX(meta), app, TRUE, TRUE, 0);
    char *hour = g_date_time_format(n->received, "%H:%M");
    GtkWidget *time = rx_notification_label(hour, "rx-notification-meta");
    g_free(hour);
    gtk_box_pack_start(GTK_BOX(meta), time, FALSE, FALSE, 0);
    GtkWidget *close = gtk_button_new();
    gtk_button_set_image(GTK_BUTTON(close), rx_notification_icon("window-close-symbolic", 13));
    gtk_widget_set_tooltip_text(close, "Effacer cette notification");
    gtk_style_context_add_class(gtk_widget_get_style_context(close), "rx-notification-action");
    g_signal_connect(close, "clicked", G_CALLBACK(rx_notification_dismiss),
                     GUINT_TO_POINTER(n->id));
    gtk_box_pack_end(GTK_BOX(meta), close, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(card), meta, FALSE, FALSE, 0);
    GtkWidget *title = rx_notification_label(n->summary, "rx-notification-item-title");
    gtk_label_set_line_wrap(GTK_LABEL(title), TRUE);
    gtk_label_set_line_wrap_mode(GTK_LABEL(title), PANGO_WRAP_WORD_CHAR);
    gtk_label_set_max_width_chars(GTK_LABEL(title), 32);
    gtk_box_pack_start(GTK_BOX(card), title, FALSE, FALSE, 0);
    if (*n->body) {
      GtkWidget *body = rx_notification_label(n->body, "rx-notification-body");
      gtk_label_set_line_wrap(GTK_LABEL(body), TRUE);
      gtk_label_set_line_wrap_mode(GTK_LABEL(body), PANGO_WRAP_WORD_CHAR);
      gtk_label_set_max_width_chars(GTK_LABEL(body), 36);
      gtk_box_pack_start(GTK_BOX(card), body, FALSE, FALSE, 0);
    }
    gtk_box_pack_start(GTK_BOX(rx_notifications_list), card, FALSE, FALSE, 0);
  }
  if (!rx_notifications_count()) {
    GtkWidget *empty = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_style_context_add_class(gtk_widget_get_style_context(empty), "rx-notification-empty");
    GtkWidget *bell = rx_notification_icon("preferences-system-notifications-symbolic", 24);
    gtk_widget_set_halign(bell, GTK_ALIGN_CENTER);
    gtk_box_pack_start(GTK_BOX(empty), bell, FALSE, FALSE, 0);
    GtkWidget *title = rx_notification_label("Aucune notification", "rx-notification-item-title");
    gtk_widget_set_halign(title, GTK_ALIGN_CENTER);
    gtk_box_pack_start(GTK_BOX(empty), title, FALSE, FALSE, 0);
    const char *detail = rx_notifications_owns_name ?
      "Les alertes de cette session apparaîtront ici." :
      "Le centre n’a pas accès aux alertes de la session.";
    GtkWidget *message = rx_notification_label(detail, "rx-notification-body");
    gtk_label_set_line_wrap(GTK_LABEL(message), TRUE);
    gtk_label_set_justify(GTK_LABEL(message), GTK_JUSTIFY_CENTER);
    gtk_widget_set_halign(message, GTK_ALIGN_CENTER);
    gtk_box_pack_start(GTK_BOX(empty), message, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(rx_notifications_list), empty, FALSE, FALSE, 0);
  }
  gtk_widget_show_all(rx_notifications_list);
}

static void rx_notifications_destroyed(GtkWidget *unused, gpointer data) {
  (void)unused; (void)data;
  rx_notifications_drawer = NULL;
  rx_notifications_list = NULL;
  rx_notifications_clear = NULL;
}

static void rx_notifications_open(void) {
  if (rx_notifications_drawer) {
    gtk_widget_destroy(rx_notifications_drawer);
    return;
  }
  GdkScreen *screen = gdk_screen_get_default();
  GdkDisplay *display = gdk_screen_get_display(screen);
  GdkMonitor *monitor = NULL;
  if (rx_notifications_status &&
      gtk_widget_get_window(rx_notifications_status))
    monitor = gdk_display_get_monitor_at_window(display,
        gtk_widget_get_window(rx_notifications_status));
  if (!monitor) monitor = gdk_display_get_primary_monitor(display);
  if (!monitor) monitor = gdk_display_get_monitor(display, 0);
  if (!monitor) return;
  GdkRectangle area;
  gdk_monitor_get_workarea(monitor, &area);
  int width = MAX(200, MIN(358, area.width - 24));
  int height = MAX(170, MIN(470, area.height - 24));
  GtkWidget *drawer = rx_dropdown_new(area.x + area.width - width - 12, width);
  rx_notifications_drawer = drawer;
  gtk_widget_set_name(drawer, "ruxen-notifications");
  gtk_window_set_title(GTK_WINDOW(drawer), "Ruxen — Notifications");
  gtk_window_move(GTK_WINDOW(drawer), area.x + area.width - width - 12, MAX(46, area.y + 8));
  static gboolean css_installed;
  if (!css_installed) {
    GtkCssProvider *css = gtk_css_provider_new();
    gtk_css_provider_load_from_data(css,
      "#ruxen-notifications {background:#0e1016;color:#f1f3f8;border:1px solid #2a2e3a;border-radius:17px;}"
      "#ruxen-notifications .rx-notification-heading {color:#f4f6fb;font-weight:700;font-size:20px;}"
      "#ruxen-notifications .rx-notification-card {background:#1b1e28;border:1px solid #2b3040;border-radius:12px;padding:12px;}"
      "#ruxen-notifications .rx-notification-empty {background:#151822;border-radius:12px;padding:22px 10px;}"
      "#ruxen-notifications .rx-notification-item-title {color:#f1f3fa;font-weight:700;}"
      "#ruxen-notifications .rx-notification-body {color:#cbd0df;}"
      "#ruxen-notifications .rx-notification-meta {color:#9ba6bf;font-size:11px;}"
      "#ruxen-notifications .rx-notification-action {background:none;border:0;box-shadow:none;color:#b1bad0;min-height:0;min-width:0;padding:4px;}"
      "#ruxen-notifications .rx-notification-action:hover {background:#272d3c;color:#fff;}"
      "#ruxen-notifications .rx-notification-action:disabled {color:#687189;}",
      -1, NULL);
    gtk_style_context_add_provider_for_screen(screen, GTK_STYLE_PROVIDER(css),
        GTK_STYLE_PROVIDER_PRIORITY_APPLICATION + 2);
    g_object_unref(css);
    css_installed = TRUE;
  }
  g_signal_connect(drawer, "destroy", G_CALLBACK(rx_notifications_destroyed), NULL);
  GtkWidget *root = gtk_box_new(GTK_ORIENTATION_VERTICAL, 14);
  gtk_container_set_border_width(GTK_CONTAINER(root), 16);
  GtkWidget *header = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
  GtkWidget *title=rx_notification_label("Notifications", "rx-notification-heading");
  title=rx_panel_grip(title,"notifications-position");
  gtk_box_pack_start(GTK_BOX(header),title,TRUE,TRUE,0);
  rx_notifications_clear = gtk_button_new_with_label("Tout effacer");
  gtk_style_context_add_class(gtk_widget_get_style_context(rx_notifications_clear),
                              "rx-notification-action");
  g_signal_connect(rx_notifications_clear, "clicked",
                   G_CALLBACK(rx_notifications_dismiss_all), NULL);
  gtk_box_pack_end(GTK_BOX(header), rx_notifications_clear, FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(root), header, FALSE, FALSE, 0);
  GtkWidget *scroll = gtk_scrolled_window_new(NULL, NULL);
  gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll),
      GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
  gtk_scrolled_window_set_max_content_height(GTK_SCROLLED_WINDOW(scroll), height - 60);
  gtk_scrolled_window_set_propagate_natural_height(GTK_SCROLLED_WINDOW(scroll), TRUE);
  rx_notifications_list = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
  gtk_container_add(GTK_CONTAINER(scroll), rx_notifications_list);
  gtk_box_pack_start(GTK_BOX(root), scroll, TRUE, TRUE, 0);
  gtk_container_add(GTK_CONTAINER(drawer), root);
  rx_notifications_render();
  gtk_widget_show_all(drawer);
  rx_panel_restore(drawer,"notifications-position");
}

/* Opt-in only on the last logical pixels of the top system bar. No grabs,
   background polling, or interception of application scroll events. */
static gboolean rx_notifications_edge_scroll(GtkWidget *w, GdkEventScroll *e,
                                                  gpointer desktop) {
  static guint32 last_scroll;
  static double accumulated;
  int width = gtk_widget_get_allocated_width(w);
  GdkDevice *source = gdk_event_get_source_device((GdkEvent *)e);
  if (!source || gdk_device_get_source(source) != GDK_SOURCE_TOUCHPAD ||
      e->x < width - 64 || e->direction != GDK_SCROLL_SMOOTH ||
      ABS(e->delta_x) <= 1.4 * ABS(e->delta_y) || e->is_stop) {
    accumulated = 0;
    return FALSE;
  }
  if ((guint32)(e->time - last_scroll) > 250 ||
      accumulated * e->delta_x < 0)
    accumulated = 0;
  last_scroll = e->time;
  accumulated += e->delta_x;
  if (ABS(accumulated) >= 1.6) {
    if (desktop) launch("/usr/bin/ruxen-desktop --notifications");
    else if (!rx_notifications_drawer) rx_notifications_open();
    accumulated = 0;
  }
  return TRUE;
}

static void rx_notifications_edge_init(GtkWidget *status) {
  rx_notifications_status = status;
  g_object_add_weak_pointer(G_OBJECT(status), (gpointer *)&rx_notifications_status);
  gtk_widget_add_events(status, GDK_SCROLL_MASK | GDK_SMOOTH_SCROLL_MASK);
  g_signal_connect(status, "scroll-event", G_CALLBACK(rx_notifications_edge_scroll), NULL);
}
#endif
