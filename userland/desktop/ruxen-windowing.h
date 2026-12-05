/* Ruxen OS — comportement commun des fenêtres d'applications GTK.
   - placement : centré dans la zone utile (hors barre d'état et dock) ;
   - boutons : réduire / agrandir / fermer, plats et rectangulaires
     (ergonomie type Firefox, fermeture rouge au survol) ;
   - ancrage : le survol du bouton Agrandir ouvre un choix de dispositions
     (moitiés gauche/droite, quatre quarts, plein écran).
   Les applications externes (LibreOffice, VLC, Firefox) obtiennent les mêmes
   dispositions par Openbox : clic droit sur Agrandir, ou Super+flèches. */
#ifndef RUXEN_WINDOWING_H
#define RUXEN_WINDOWING_H
#include <gtk/gtk.h>
#include <math.h>
#include "ruxen-window-effects.h"

#define RX_GAP 8

typedef enum {
  RX_ZONE_MAX, RX_ZONE_LEFT, RX_ZONE_RIGHT,
  RX_ZONE_TL, RX_ZONE_TR, RX_ZONE_BL, RX_ZONE_BR, RX_ZONE_FULLSCREEN
} RxZone;

static void rx_workarea(GtkWindow *w, GdkRectangle *r) {
  GdkDisplay *d = gdk_display_get_default();
  GdkWindow *g = gtk_widget_get_window(GTK_WIDGET(w));
  GdkMonitor *m = g ? gdk_display_get_monitor_at_window(d, g)
                    : gdk_display_get_primary_monitor(d);
  if (!m) m = gdk_display_get_monitor(d, 0);
  gdk_monitor_get_workarea(m, r);
  /* Sans réservation d'écran (struts) connue : barre d'état 40 px, dock 78 px. */
  GdkRectangle full;
  gdk_monitor_get_geometry(m, &full);
  if (r->height == full.height) {
    r->y += 40;
    r->height = MAX(1, r->height - 40 - 78);
  }
}

/* Taille demandée bornée à la zone utile, puis centrage. À appeler avant
   gtk_widget_show : Openbox respecte la position fournie par le programme. */
static void rx_window_place(GtkWindow *w, int width, int height) {
  GdkRectangle a;
  rx_workarea(w, &a);
  int mw = a.width - 2 * RX_GAP, mh = a.height - 2 * RX_GAP;
  if (width > mw) width = mw;
  if (height > mh) height = mh;
  if (width < 320) width = MIN(320, mw);
  if (height < 240) height = MIN(240, mh);
  gtk_window_set_default_size(w, width, height);
  gtk_window_move(w, a.x + (a.width - width) / 2, a.y + (a.height - height) / 2);
}

static void rx_zone_apply(GtkWindow *w, RxZone z) {
  if (z == RX_ZONE_FULLSCREEN) {
    GdkWindow *gw = gtk_widget_get_window(GTK_WIDGET(w));
    if (gw && (gdk_window_get_state(gw) & GDK_WINDOW_STATE_FULLSCREEN)) gtk_window_unfullscreen(w);
    else gtk_window_fullscreen(w);
    return;
  }
  if (z == RX_ZONE_MAX) {
    if (gtk_window_is_maximized(w)) gtk_window_unmaximize(w);
    else gtk_window_maximize(w);
    return;
  }
  GdkRectangle a;
  rx_workarea(w, &a);
  int hw = (a.width - 3 * RX_GAP) / 2, hh = (a.height - 3 * RX_GAP) / 2;
  int fx = a.x + RX_GAP, fy = a.y + RX_GAP, sx = fx + hw + RX_GAP,
      sy = fy + hh + RX_GAP, full = a.height - 2 * RX_GAP;
  int x = fx, y = fy, width = hw, height = hh;
  switch (z) {
  case RX_ZONE_LEFT: height = full; break;
  case RX_ZONE_RIGHT: x = sx; height = full; break;
  case RX_ZONE_TR: x = sx; break;
  case RX_ZONE_BL: y = sy; break;
  case RX_ZONE_BR: x = sx; y = sy; break;
  default: break;
  }
  gtk_window_unmaximize(w);
  gtk_window_move(w, x, y);
  gtk_window_resize(w, width, height);
}

/* --- Menu de dispositions ------------------------------------------------ */
typedef struct {
  GtkWindow *win;
  GtkWidget *button, *popover;
  guint hover;
} RxSnap;

static const struct { RxZone z; double x, y, w, h; const char *tip; } rx_zones[] = {
  {RX_ZONE_LEFT, 0, 0, .5, 1, "Moitié gauche"},
  {RX_ZONE_RIGHT, .5, 0, .5, 1, "Moitié droite"},
  {RX_ZONE_TL, 0, 0, .5, .5, "Quart haut gauche"},
  {RX_ZONE_TR, .5, 0, .5, .5, "Quart haut droit"},
  {RX_ZONE_BL, 0, .5, .5, .5, "Quart bas gauche"},
  {RX_ZONE_BR, .5, .5, .5, .5, "Quart bas droit"},
  {RX_ZONE_FULLSCREEN, 0, 0, 1, 1, "Plein écran"},
};

static gboolean rx_zone_draw(GtkWidget *w, cairo_t *cr, gpointer data) {
  int i = GPOINTER_TO_INT(data);
  int W = gtk_widget_get_allocated_width(w), H = gtk_widget_get_allocated_height(w);
  gboolean hot = gtk_widget_get_state_flags(gtk_widget_get_parent(w)) & GTK_STATE_FLAG_PRELIGHT;
  double pad = 2, gw = W - 2 * pad, gh = H - 2 * pad;
  cairo_set_line_width(cr, 1);
  cairo_set_source_rgba(cr, .45, .44, .42, .55);
  cairo_rectangle(cr, pad + .5, pad + .5, gw - 1, gh - 1);
  cairo_stroke(cr);
  double g = 2;
  if (hot) cairo_set_source_rgb(cr, .89, .61, .18);
  else cairo_set_source_rgba(cr, .2, .22, .3, .55);
  cairo_rectangle(cr, pad + rx_zones[i].x * gw + g, pad + rx_zones[i].y * gh + g,
                  rx_zones[i].w * gw - 2 * g, rx_zones[i].h * gh - 2 * g);
  cairo_fill(cr);
  return FALSE;
}

static void rx_zone_clicked(GtkButton *b, gpointer data) {
  RxSnap *s = g_object_get_data(G_OBJECT(b), "rx-snap");
  gtk_popover_popdown(GTK_POPOVER(s->popover));
  rx_zone_apply(s->win, rx_zones[GPOINTER_TO_INT(data)].z);
}

static gboolean rx_snap_show(gpointer data) {
  RxSnap *s = data;
  s->hover = 0;
  gtk_popover_popup(GTK_POPOVER(s->popover));
  return G_SOURCE_REMOVE;
}
static gboolean rx_snap_enter(GtkWidget *w, GdkEvent *e, gpointer data) {
  (void)w; (void)e;
  RxSnap *s = data;
  if (!s->hover) s->hover = g_timeout_add(380, rx_snap_show, s);
  return FALSE;
}
static gboolean rx_snap_leave(GtkWidget *w, GdkEvent *e, gpointer data) {
  (void)w; (void)e;
  RxSnap *s = data;
  if (s->hover) { g_source_remove(s->hover); s->hover = 0; }
  return FALSE;
}
static void rx_snap_destroyed(GtkWidget *win, gpointer data) {
  (void)win;
  RxSnap *s = data;
  if (s->hover) { g_source_remove(s->hover); s->hover = 0; }
}
static void rx_max_clicked(GtkButton *b, gpointer data) {
  (void)b;
  RxSnap *s = data;
  if (s->hover) { g_source_remove(s->hover); s->hover = 0; }
  rx_zone_apply(s->win, RX_ZONE_MAX);
}
static gboolean rx_state_changed(GtkWidget *w, GdkEventWindowState *e, gpointer data) {
  (void)w;
  RxSnap *s = data;
  if (e->changed_mask & GDK_WINDOW_STATE_MAXIMIZED) {
    gboolean max = e->new_window_state & GDK_WINDOW_STATE_MAXIMIZED;
    gtk_button_set_image(GTK_BUTTON(s->button), gtk_image_new_from_icon_name(
        max ? "window-restore-symbolic" : "window-maximize-symbolic", GTK_ICON_SIZE_MENU));
    gtk_widget_set_tooltip_text(s->button, max ? "Restaurer" : "Agrandir");
  }
  return FALSE;
}

static GtkWidget *rx_title_button(const char *icon, const char *tip, const char *cls) {
  GtkWidget *b = gtk_button_new_from_icon_name(icon, GTK_ICON_SIZE_MENU);
  gtk_widget_set_tooltip_text(b, tip);
  gtk_widget_set_can_focus(b, FALSE);
  gtk_widget_set_valign(b, GTK_ALIGN_CENTER);
  GtkStyleContext *c = gtk_widget_get_style_context(b);
  gtk_style_context_add_class(c, "rx-wbutton");
  if (cls) gtk_style_context_add_class(c, cls);
  return b;
}

/* Remplace les boutons standard de la barre de titre par ceux de Ruxen. */
static void rx_window_controls(GtkWindow *win, GtkHeaderBar *bar) {
  gtk_header_bar_set_show_close_button(bar, FALSE);
  RxSnap *s = g_new0(RxSnap, 1);
  s->win = win;
  GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 2);
  gtk_style_context_add_class(gtk_widget_get_style_context(row), "rx-wcontrols");
  GtkWidget *min = rx_title_button("window-minimize-symbolic", "Réduire", "rx-min");
  s->button = rx_title_button("window-maximize-symbolic", "Agrandir", "rx-max");
  GtkWidget *close = rx_title_button("window-close-symbolic", "Fermer", "rx-close");
  g_signal_connect(min, "clicked", G_CALLBACK(rx_effect_minimize), win);
  g_signal_connect_after(win, "delete-event", G_CALLBACK(rx_effect_delete), NULL);
  g_signal_connect_swapped(close, "clicked", G_CALLBACK(gtk_window_close), win);
  g_signal_connect(s->button, "clicked", G_CALLBACK(rx_max_clicked), s);
  g_signal_connect(s->button, "enter-notify-event", G_CALLBACK(rx_snap_enter), s);
  g_signal_connect(s->button, "leave-notify-event", G_CALLBACK(rx_snap_leave), s);
  g_signal_connect(win, "window-state-event", G_CALLBACK(rx_state_changed), s);
  g_object_set_data_full(G_OBJECT(win), "ruxen-snap-controls", s, g_free);
  g_signal_connect(win, "destroy", G_CALLBACK(rx_snap_destroyed), s);

  s->popover = gtk_popover_new(s->button);
  gtk_popover_set_position(GTK_POPOVER(s->popover), GTK_POS_BOTTOM);
  gtk_style_context_add_class(gtk_widget_get_style_context(s->popover), "rx-snap");
  GtkWidget *grid = gtk_grid_new();
  gtk_grid_set_column_spacing(GTK_GRID(grid), 8);
  gtk_grid_set_row_spacing(GTK_GRID(grid), 8);
  gtk_container_set_border_width(GTK_CONTAINER(grid), 10);
  for (int i = 0; i < (int)G_N_ELEMENTS(rx_zones); i++) {
    GtkWidget *b = gtk_button_new(), *area = gtk_drawing_area_new();
    gtk_widget_set_size_request(area, 54, 34);
    g_signal_connect(area, "draw", G_CALLBACK(rx_zone_draw), GINT_TO_POINTER(i));
    gtk_container_add(GTK_CONTAINER(b), area);
    gtk_widget_set_tooltip_text(b, rx_zones[i].tip);
    gtk_style_context_add_class(gtk_widget_get_style_context(b), "rx-zone");
    g_object_set_data(G_OBJECT(b), "rx-snap", s);
    g_signal_connect(b, "clicked", G_CALLBACK(rx_zone_clicked), GINT_TO_POINTER(i));
    /* ligne 1 : moitiés + plein écran ; ligne 2 : quatre quarts */
    int col = i < 2 ? i : i == 6 ? 2 : i - 2, line = (i < 2 || i == 6) ? 0 : 1;
    gtk_grid_attach(GTK_GRID(grid), b, col, line, 1, 1);
  }
  GtkWidget *head = gtk_label_new("Disposer la fenêtre");
  gtk_style_context_add_class(gtk_widget_get_style_context(head), "rx-snap-title");
  gtk_widget_set_halign(head, GTK_ALIGN_START);
  GtkWidget *col = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
  gtk_container_set_border_width(GTK_CONTAINER(col), 4);
  gtk_box_pack_start(GTK_BOX(col), head, FALSE, FALSE, 4);
  gtk_box_pack_start(GTK_BOX(col), grid, FALSE, FALSE, 0);
  gtk_container_add(GTK_CONTAINER(s->popover), col);
  gtk_widget_show_all(col);

  gtk_box_pack_start(GTK_BOX(row), min, FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(row), s->button, FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(row), close, FALSE, FALSE, 0);
  gtk_header_bar_pack_end(bar, row);
}

/* Raccourcis Super+flèches dans nos propres fenêtres (Openbox les gère pour
   les autres applications). */
static gboolean rx_window_keys(GtkWidget *w, GdkEventKey *e, gpointer unused) {
  (void)unused;
  if (!(e->state & GDK_SUPER_MASK)) return FALSE;
  GtkWindow *win = GTK_WINDOW(w);
  switch (e->keyval) {
  case GDK_KEY_Left: rx_zone_apply(win, RX_ZONE_LEFT); return TRUE;
  case GDK_KEY_Right: rx_zone_apply(win, RX_ZONE_RIGHT); return TRUE;
  case GDK_KEY_Up: rx_zone_apply(win, RX_ZONE_MAX); return TRUE;
  case GDK_KEY_F11: rx_zone_apply(win, RX_ZONE_FULLSCREEN); return TRUE;
  default: return FALSE;
  }
}

/* Diagnostic de mise en page : RUXEN_DUMP_ALLOC=1 affiche sur stderr l'arbre
   des widgets avec allocation et taille minimale, 2 s après l'ouverture. */
static void rx_dump(GtkWidget *w, int depth) {
  GtkAllocation a;
  gtk_widget_get_allocation(w, &a);
  int minw = 0, natw = 0;
  gtk_widget_get_preferred_width(w, &minw, &natw);
  fprintf(stderr, "%*s%s x=%d y=%d w=%d h=%d min=%d nat=%d halign=%d\n", depth * 2, "",
          G_OBJECT_TYPE_NAME(w), a.x, a.y, a.width, a.height, minw, natw,
          gtk_widget_get_halign(w));
  if (GTK_IS_CONTAINER(w) && depth < 9) {
    GList *c = gtk_container_get_children(GTK_CONTAINER(w));
    for (GList *i = c; i; i = i->next) rx_dump(i->data, depth + 1);
    g_list_free(c);
  }
}
static gboolean rx_dump_later(gpointer w) {
  rx_dump(GTK_WIDGET(w), 0);
  return G_SOURCE_REMOVE;
}

/* Contour réel X11 : même en mode léger, aucun rectangle noir dans les coins.
   Avec composition, le CSS RGBA ajoute le bord doux ; la forme reste un filet
   de sécurité. Restaurer un rectangle pour la maximisation ou le plein écran. */
static void rx_round_apply(GtkWidget *widget, int width, int height, int requested) {
  GdkWindow *gw = gtk_widget_get_window(widget);
  if (!gw || width < 2 || height < 2) return;
  if (gdk_window_get_state(gw) & (GDK_WINDOW_STATE_FULLSCREEN | GDK_WINDOW_STATE_MAXIMIZED)) {
    gdk_window_shape_combine_region(gw, NULL, 0, 0);
    return;
  }
  int r = MIN(requested, MIN(width / 2, height / 2));
  if (r < 2) return;
  cairo_region_t *region = cairo_region_create();
  cairo_rectangle_int_t rect = {0, r, width, height - 2*r};
  if (rect.height > 0) cairo_region_union_rectangle(region, &rect);
  for (int row = 0; row < r; row++) {
    double y=r-(row+.5);
    int inset=(int)ceil(r-sqrt(MAX(0.,r*r-y*y))-.5);
    rect=(cairo_rectangle_int_t){inset,row,width-2*inset,1};
    cairo_region_union_rectangle(region,&rect);
    rect.y=height-1-row;
    cairo_region_union_rectangle(region,&rect);
  }
  gdk_window_shape_combine_region(gw,region,0,0);
  cairo_region_destroy(region);
}
static void rx_round_size(GtkWidget *w,GtkAllocation *a,gpointer data) {
  rx_round_apply(w,a->width,a->height,GPOINTER_TO_INT(data));
}
static void rx_round_realized(GtkWidget *w,gpointer data) {
  rx_round_apply(w,gtk_widget_get_allocated_width(w),gtk_widget_get_allocated_height(w),GPOINTER_TO_INT(data));
}
static gboolean rx_round_state(GtkWidget *w,GdkEventWindowState *event,gpointer data) {
  if (event->changed_mask & (GDK_WINDOW_STATE_FULLSCREEN|GDK_WINDOW_STATE_MAXIMIZED))
    rx_round_realized(w,data);
  return FALSE;
}
static void rx_round_window(GtkWidget *w,int radius) {
  GdkScreen *screen=gtk_widget_get_screen(w);
  GdkVisual *rgba=gdk_screen_get_rgba_visual(screen);
  if (!gtk_widget_get_realized(w) && rgba && gdk_screen_is_composited(screen))
    gtk_widget_set_visual(w,rgba);
  gpointer data=GINT_TO_POINTER(radius);
  g_signal_connect(w,"realize",G_CALLBACK(rx_round_realized),data);
  g_signal_connect(w,"size-allocate",G_CALLBACK(rx_round_size),data);
  g_signal_connect(w,"window-state-event",G_CALLBACK(rx_round_state),data);
}

/* Point d'entrée unique pour une fenêtre d'application Ruxen. */
static void rx_window_setup(GtkWindow *win, GtkHeaderBar *bar, int width, int height) {
  if (g_getenv("RUXEN_DUMP_ALLOC")) g_timeout_add_seconds(2, rx_dump_later, win);
  rx_window_place(win, width, height);
  rx_round_window(GTK_WIDGET(win), 12);
  if (bar) rx_window_controls(win, bar);
  g_signal_connect(win, "key-press-event", G_CALLBACK(rx_window_keys), NULL);
}
#endif
