/* Ruxen OS — ancrage des fenêtres (« snap ») et assistant de partage d'écran.
 *
 * Démon de session (lancé par ruxen-session) :
 *   - on glisse une fenêtre contre le bord gauche ou droit de l'écran : un
 *     aperçu ambre montre la moitié visée ; au relâchement la fenêtre occupe
 *     exactement cette moitié de la zone utile (hors barre d'état et dock) ;
 *   - bord haut : plein écran (agrandie) ; coins : quart d'écran ;
 *   - après un ancrage à gauche/droite, l'assistant propose les autres
 *     fenêtres ouvertes pour remplir l'autre moitié (comme Windows) ;
 *   - une fenêtre ancrée qu'on décroche reprend sa taille d'avant.
 * Commande : ruxen-snap --left|--right|--top-left|--top-right|--bottom-left|
 *            --bottom-right|--max|--restore   (fenêtre active ; Super+flèches)
 *            ruxen-snap --capture [--window]   (Impr. écran → ~/Images/Captures)
 *
 * Openbox déplace lui-même les fenêtres (barre de titre externe ou
 * _NET_WM_MOVERESIZE des barres GTK) : on observe les événements bruts XI2
 * (reçus même pendant la saisie du pointeur par Openbox) et la position de
 * la fenêtre active pour savoir qu'un déplacement est en cours.
 * Préférences (~/.config/ruxen/desktop.ini, Paramètres > Multitâche) :
 *   snap-drag=1|0  snap-assist=1|0  snap-gap=0..16  clipboard-keep=1|0
 * Le démon garde aussi une copie du texte du presse-papiers : quand
 * l'application qui l'a copié se ferme, le texte reste disponible.
 */
#include <gtk/gtk.h>
#include <gdk/gdkx.h>
#include <X11/Xlib.h>
#include <X11/Xatom.h>
#include <X11/extensions/XInput2.h>
#include <string.h>
#include <stdlib.h>

typedef enum { Z_NONE, Z_LEFT, Z_RIGHT, Z_MAX, Z_TL, Z_TR, Z_BL, Z_BR } Zone;

static Display *dpy;
static Window root;
static int xi_opcode;
static GtkWidget *preview;          /* aperçu de la zone pendant le glissement */
static GtkWidget *assist;           /* assistant de partage */
static gboolean pressed, moving;
static Window drag_win;
static int drag_x0, drag_y0;        /* position du cadre au début de l'appui */
static Zone zone = Z_NONE;
static GdkRectangle zone_rect;

/* ---------- préférences ---------- */
static char *pref(const char *key, const char *def) {
  GKeyFile *kf = g_key_file_new();
  char *path = g_build_filename(g_get_user_config_dir(), "ruxen", "desktop.ini", NULL);
  char *v = NULL;
  if (g_key_file_load_from_file(kf, path, G_KEY_FILE_NONE, NULL))
    v = g_key_file_get_string(kf, "Desktop", key, NULL);
  g_free(path);
  g_key_file_free(kf);
  return v ? v : g_strdup(def);
}
static gboolean pref_on(const char *key) {
  char *v = pref(key, "on");
  gboolean on = strcmp(v, "off") != 0 && strcmp(v, "0") != 0;
  g_free(v);
  return on;
}
static int pref_gap(void) {
  char *v = pref("snap-gap", "0");
  int g = atoi(v);
  g_free(v);
  return CLAMP(g, 0, 16);
}

/* ---------- utilitaires X / EWMH ---------- */
static Atom A(const char *name) { return XInternAtom(dpy, name, False); }

static unsigned char *prop(Window w, const char *name, Atom type, unsigned long *n) {
  Atom rt; int rf; unsigned long items = 0, after; unsigned char *data = NULL;
  if (XGetWindowProperty(dpy, w, A(name), 0, 1 << 20, False, type, &rt, &rf,
                         &items, &after, &data) != Success || !data) {
    if (n) *n = 0;
    return NULL;
  }
  if (n) *n = items;
  return data;
}

static Window active_window(void) {
  unsigned long n;
  Window *w = (Window *)prop(root, "_NET_ACTIVE_WINDOW", XA_WINDOW, &n);
  Window r = (w && n) ? w[0] : None;
  if (w) XFree(w);
  return r;
}

static gboolean has_atom(Window w, const char *list, const char *atom) {
  unsigned long n;
  Atom *a = (Atom *)prop(w, list, XA_ATOM, &n);
  gboolean found = FALSE;
  Atom want = A(atom);
  for (unsigned long i = 0; a && i < n; i++)
    if (a[i] == want) found = TRUE;
  if (a) XFree(a);
  return found;
}

/* Fenêtre « normale » qu'on peut ancrer (pas dock, bureau, menu…). */
static gboolean snappable(Window w) {
  if (w == None || w == root) return FALSE;
  unsigned long n;
  Atom *t = (Atom *)prop(w, "_NET_WM_WINDOW_TYPE", XA_ATOM, &n);
  gboolean ok = TRUE;
  if (t && n) ok = t[0] == A("_NET_WM_WINDOW_TYPE_NORMAL");
  if (t) XFree(t);
  if (!ok) return FALSE;
  if (has_atom(w, "_NET_WM_STATE", "_NET_WM_STATE_FULLSCREEN")) return FALSE;
  return TRUE;
}

/* Position du cadre (décorations Openbox comprises) sur l'écran. */
static gboolean frame_geometry(Window w, int *x, int *y, int *width, int *height) {
  XWindowAttributes at;
  Window child;
  int cx, cy;
  if (!XGetWindowAttributes(dpy, w, &at)) return FALSE;
  XTranslateCoordinates(dpy, w, root, 0, 0, &cx, &cy, &child);
  unsigned long n;
  long *e = (long *)prop(w, "_NET_FRAME_EXTENTS", XA_CARDINAL, &n);
  long l = 0, r = 0, t = 0, b = 0;
  if (e && n == 4) { l = e[0]; r = e[1]; t = e[2]; b = e[3]; }
  if (e) XFree(e);
  if (x) *x = cx - l;
  if (y) *y = cy - t;
  if (width) *width = at.width + l + r;
  if (height) *height = at.height + t + b;
  return TRUE;
}

/* Zone utile : écran du pointeur moins les réservations (barre, dock). */
static GdkRectangle workarea_at(int px, int py) {
  GdkDisplay *d = gdk_display_get_default();
  GdkMonitor *m = gdk_display_get_monitor_at_point(d, px, py);
  GdkRectangle r;
  if (!m) m = gdk_display_get_primary_monitor(d);
  gdk_monitor_get_workarea(m, &r);
  return r;
}
static GdkRectangle monitor_at(int px, int py) {
  GdkDisplay *d = gdk_display_get_default();
  GdkMonitor *m = gdk_display_get_monitor_at_point(d, px, py);
  GdkRectangle r;
  if (!m) m = gdk_display_get_primary_monitor(d);
  gdk_monitor_get_geometry(m, &r);
  return r;
}

static GdkRectangle zone_geometry(Zone z, GdkRectangle wa) {
  int g = pref_gap();
  GdkRectangle r = wa;
  int hw = wa.width / 2, hh = wa.height / 2;
  switch (z) {
  case Z_LEFT:  r.width = hw; break;
  case Z_RIGHT: r.x += hw; r.width = wa.width - hw; break;
  case Z_TL:    r.width = hw; r.height = hh; break;
  case Z_TR:    r.x += hw; r.width = wa.width - hw; r.height = hh; break;
  case Z_BL:    r.y += hh; r.width = hw; r.height = wa.height - hh; break;
  case Z_BR:    r.x += hw; r.y += hh; r.width = wa.width - hw; r.height = wa.height - hh; break;
  default: break;
  }
  r.x += g; r.y += g; r.width -= 2 * g; r.height -= 2 * g;
  return r;
}

static void send_client_message(Window w, const char *type, long a0, long a1,
                                long a2, long a3, long a4) {
  XEvent e = {0};
  e.xclient.type = ClientMessage;
  e.xclient.window = w;
  e.xclient.message_type = A(type);
  e.xclient.format = 32;
  e.xclient.data.l[0] = a0; e.xclient.data.l[1] = a1; e.xclient.data.l[2] = a2;
  e.xclient.data.l[3] = a3; e.xclient.data.l[4] = a4;
  XSendEvent(dpy, root, False, SubstructureRedirectMask | SubstructureNotifyMask, &e);
}

static void set_maximized(Window w, gboolean on) {
  send_client_message(w, "_NET_WM_STATE", on ? 1 : 0, A("_NET_WM_STATE_MAXIMIZED_VERT"),
                      A("_NET_WM_STATE_MAXIMIZED_HORZ"), 2, 0);
}

static void activate(Window w) {
  send_client_message(w, "_NET_ACTIVE_WINDOW", 2, CurrentTime, 0, 0, 0);
}

/* Mémorise la taille « libre » d'une fenêtre avant son premier ancrage. */
static void remember_free_geometry(Window w) {
  unsigned long n;
  long *old = (long *)prop(w, "_RUXEN_SNAP_RESTORE", XA_CARDINAL, &n);
  if (old) { XFree(old); return; }  /* déjà ancrée : garder la taille d'origine */
  int x, y, fw, fh;
  if (!frame_geometry(w, &x, &y, &fw, &fh)) return;
  long v[4] = {x, y, fw, fh};
  XChangeProperty(dpy, w, A("_RUXEN_SNAP_RESTORE"), XA_CARDINAL, 32,
                  PropModeReplace, (unsigned char *)v, 4);
}

/* Place le cadre exactement sur r (la taille du client exclut le cadre). */
static void move_frame(Window w, GdkRectangle r) {
  unsigned long n;
  long *e = (long *)prop(w, "_NET_FRAME_EXTENTS", XA_CARDINAL, &n);
  long l = 0, rr = 0, t = 0, b = 0;
  if (e && n == 4) { l = e[0]; rr = e[1]; t = e[2]; b = e[3]; }
  if (e) XFree(e);
  /* Indicateurs : position + taille fournies, gravité NorthWest, source = outil. */
  long flags = 1 | (1 << 8) | (1 << 9) | (1 << 10) | (1 << 11) | (2 << 12);
  send_client_message(w, "_NET_MOVERESIZE_WINDOW", flags, r.x, r.y,
                      MAX(r.width - l - rr, 80), MAX(r.height - t - b, 60));
}

static void snap_window(Window w, Zone z, GdkRectangle wa) {
  if (!snappable(w) || z == Z_NONE) return;
  remember_free_geometry(w);
  if (z == Z_MAX) { set_maximized(w, TRUE); XFlush(dpy); return; }
  set_maximized(w, FALSE);
  move_frame(w, zone_geometry(z, wa));
  XFlush(dpy);
}

/* Décrochage : la fenêtre reprend sa taille libre là où on l'a lâchée. */
static void unsnap_window(Window w, gboolean keep_position) {
  unsigned long n;
  long *old = (long *)prop(w, "_RUXEN_SNAP_RESTORE", XA_CARDINAL, &n);
  if (!old || n != 4) { if (old) XFree(old); return; }
  GdkRectangle r = {old[0], old[1], old[2], old[3]};
  XFree(old);
  XDeleteProperty(dpy, w, A("_RUXEN_SNAP_RESTORE"));
  if (keep_position) {
    int x, y;
    if (frame_geometry(w, &x, &y, NULL, NULL)) { r.x = x; r.y = y; }
  }
  set_maximized(w, FALSE);
  move_frame(w, r);
  XFlush(dpy);
}

/* ---------- aperçu ---------- */
static gboolean preview_draw(GtkWidget *w, cairo_t *cr, gpointer unused) {
  (void)unused;
  int W = gtk_widget_get_allocated_width(w), H = gtk_widget_get_allocated_height(w);
  cairo_set_operator(cr, CAIRO_OPERATOR_SOURCE);
  cairo_set_source_rgba(cr, 0, 0, 0, 0);
  cairo_paint(cr);
  cairo_set_operator(cr, CAIRO_OPERATOR_OVER);
  double r = 14, x = 6, y = 6, ww = W - 12, hh = H - 12;
  cairo_new_sub_path(cr);
  cairo_arc(cr, x + ww - r, y + r, r, -G_PI / 2, 0);
  cairo_arc(cr, x + ww - r, y + hh - r, r, 0, G_PI / 2);
  cairo_arc(cr, x + r, y + hh - r, r, G_PI / 2, G_PI);
  cairo_arc(cr, x + r, y + r, r, G_PI, 3 * G_PI / 2);
  cairo_close_path(cr);
  cairo_set_source_rgba(cr, 0.89, 0.61, 0.18, 0.22);   /* ambre Ruxen */
  cairo_fill_preserve(cr);
  cairo_set_line_width(cr, 2);
  cairo_set_source_rgba(cr, 0.98, 0.83, 0.55, 0.85);
  cairo_stroke(cr);
  return TRUE;
}

static GtkWidget *rgba_popup(void) {
  GtkWidget *w = gtk_window_new(GTK_WINDOW_POPUP);
  GdkScreen *s = gtk_widget_get_screen(w);
  GdkVisual *v = gdk_screen_get_rgba_visual(s);
  if (v) gtk_widget_set_visual(w, v);
  gtk_widget_set_app_paintable(w, TRUE);
  return w;
}

static void preview_show(GdkRectangle r) {
  if (!preview) {
    preview = rgba_popup();
    gtk_window_set_title(GTK_WINDOW(preview), "Ruxen — aperçu d'ancrage");
    g_signal_connect(preview, "draw", G_CALLBACK(preview_draw), NULL);
  }
  gtk_window_move(GTK_WINDOW(preview), r.x, r.y);
  gtk_window_resize(GTK_WINDOW(preview), MAX(r.width, 40), MAX(r.height, 40));
  gtk_widget_show(preview);
  gdk_window_input_shape_combine_region(gtk_widget_get_window(preview),
                                        cairo_region_create(), 0, 0);
}
static void preview_hide(void) {
  if (preview) gtk_widget_hide(preview);
}

/* ---------- assistant de partage ---------- */
typedef struct { Window win; Zone zone; GdkRectangle wa; } AssistPick;

static void assist_close(void) {
  if (!assist) return;
  GtkWidget *w = assist;
  assist = NULL;
  gtk_widget_destroy(w);
}

static void assist_choose(GtkButton *b, gpointer data) {
  (void)b;
  AssistPick *p = data;
  Window w = p->win;
  Zone z = p->zone;
  GdkRectangle wa = p->wa;
  assist_close();
  snap_window(w, z, wa);
  activate(w);
  XFlush(dpy);
}

static gboolean assist_key(GtkWidget *w, GdkEventKey *e, gpointer u) {
  (void)w; (void)u;
  if (e->keyval == GDK_KEY_Escape) { assist_close(); return TRUE; }
  return FALSE;
}
static gboolean assist_close_idle(gpointer u) { (void)u; assist_close(); return G_SOURCE_REMOVE; }
static gboolean assist_focus_out(GtkWidget *w, GdkEventFocus *e, gpointer u) {
  (void)w; (void)e; (void)u;
  g_idle_add(assist_close_idle, NULL);
  return FALSE;
}
static gboolean assist_button(GtkWidget *w, GdkEventButton *e, gpointer u) {
  (void)u;
  int W = gtk_widget_get_allocated_width(w), H = gtk_widget_get_allocated_height(w);
  if (e->x < 0 || e->y < 0 || e->x > W || e->y > H) { assist_close(); return TRUE; }
  return FALSE;
}
static gboolean assist_draw(GtkWidget *w, cairo_t *cr, gpointer u) {
  (void)u;
  int W = gtk_widget_get_allocated_width(w), H = gtk_widget_get_allocated_height(w);
  cairo_set_operator(cr, CAIRO_OPERATOR_SOURCE);
  cairo_set_source_rgba(cr, 0, 0, 0, 0);
  cairo_paint(cr);
  cairo_set_operator(cr, CAIRO_OPERATOR_OVER);
  double r = 16, x = 8, y = 8, ww = W - 16, hh = H - 16;
  cairo_new_sub_path(cr);
  cairo_arc(cr, x + ww - r, y + r, r, -G_PI / 2, 0);
  cairo_arc(cr, x + ww - r, y + hh - r, r, 0, G_PI / 2);
  cairo_arc(cr, x + r, y + hh - r, r, G_PI / 2, G_PI);
  cairo_arc(cr, x + r, y + r, r, G_PI, 3 * G_PI / 2);
  cairo_close_path(cr);
  cairo_set_source_rgba(cr, 0.08, 0.09, 0.12, 0.93);   /* encre Ruxen */
  cairo_fill(cr);
  return FALSE;
}

static void free_pixels(guchar *px, gpointer u) { (void)u; g_free(px); }
static void free_pick(gpointer p, GClosure *c) { (void)c; g_free(p); }
static GdkPixbuf *window_icon(Window w, int size) {
  unsigned long n;
  unsigned long *d = (unsigned long *)prop(w, "_NET_WM_ICON", XA_CARDINAL, &n);
  GdkPixbuf *best = NULL;
  unsigned long bw = 0, bh = 0, at = 0;
  for (unsigned long i = 0; d && i + 2 < n;) {
    unsigned long iw = d[i], ih = d[i + 1];
    if (!iw || !ih || i + 2 + iw * ih > n) break;
    if (!bw || (iw >= (unsigned long)size && iw < bw) || (bw < (unsigned long)size && iw > bw)) {
      bw = iw; bh = ih; at = i + 2;
    }
    i += 2 + iw * ih;
  }
  if (bw) {
    guchar *px = g_malloc(bw * bh * 4);
    for (unsigned long k = 0; k < bw * bh; k++) {
      unsigned long c = d[at + k];
      px[k * 4] = (c >> 16) & 255; px[k * 4 + 1] = (c >> 8) & 255;
      px[k * 4 + 2] = c & 255;     px[k * 4 + 3] = (c >> 24) & 255;
    }
    GdkPixbuf *raw = gdk_pixbuf_new_from_data(px, GDK_COLORSPACE_RGB, TRUE, 8, bw, bh,
                                              bw * 4, free_pixels, NULL);
    best = gdk_pixbuf_scale_simple(raw, size, size, GDK_INTERP_BILINEAR);
    g_object_unref(raw);
  }
  if (d) XFree(d);
  if (!best)
    best = gtk_icon_theme_load_icon(gtk_icon_theme_get_default(), "application-x-executable",
                                    size, 0, NULL);
  return best;
}

static char *window_title(Window w) {
  unsigned long n;
  unsigned char *t = prop(w, "_NET_WM_NAME", A("UTF8_STRING"), &n);
  char *s = NULL;
  if (t && n) s = g_strndup((char *)t, n);
  if (t) XFree(t);
  if (!s) {
    char *name = NULL;
    if (XFetchName(dpy, w, &name) && name) { s = g_strdup(name); XFree(name); }
  }
  return s ? s : g_strdup("Fenêtre");
}

static void assist_show(Window snapped, Zone other, GdkRectangle wa) {
  if (!pref_on("snap-assist")) return;
  unsigned long n;
  Window *list = (Window *)prop(root, "_NET_CLIENT_LIST_STACKING", XA_WINDOW, &n);
  GPtrArray *cands = g_ptr_array_new();
  for (long i = (long)n - 1; list && i >= 0; i--) {  /* du dessus vers le dessous */
    Window w = list[i];
    if (w == snapped || !snappable(w)) continue;
    if (has_atom(w, "_NET_WM_STATE", "_NET_WM_STATE_HIDDEN")) continue;
    if (has_atom(w, "_NET_WM_STATE", "_NET_WM_STATE_SKIP_TASKBAR")) continue;
    g_ptr_array_add(cands, GSIZE_TO_POINTER(w));
  }
  if (list) XFree(list);
  if (!cands->len) { g_ptr_array_free(cands, TRUE); return; }

  GdkRectangle r = zone_geometry(other, wa);
  assist = gtk_window_new(GTK_WINDOW_TOPLEVEL);
  GdkVisual *visual = gdk_screen_get_rgba_visual(gtk_widget_get_screen(assist));
  if (visual) gtk_widget_set_visual(assist, visual);
  gtk_widget_set_app_paintable(assist, TRUE);
  gtk_window_set_decorated(GTK_WINDOW(assist), FALSE);
  gtk_window_set_keep_above(GTK_WINDOW(assist), TRUE);
  gtk_window_set_skip_taskbar_hint(GTK_WINDOW(assist), TRUE);
  gtk_window_set_skip_pager_hint(GTK_WINDOW(assist), TRUE);
  gtk_window_set_type_hint(GTK_WINDOW(assist), GDK_WINDOW_TYPE_HINT_DIALOG);
  g_signal_connect(assist, "focus-out-event", G_CALLBACK(assist_focus_out), NULL);
  gtk_window_set_title(GTK_WINDOW(assist), "Ruxen — partage d'écran");
  gtk_widget_set_name(assist, "snap-assist");
  g_signal_connect(assist, "draw", G_CALLBACK(assist_draw), NULL);
  g_signal_connect(assist, "key-press-event", G_CALLBACK(assist_key), NULL);
  g_signal_connect(assist, "button-press-event", G_CALLBACK(assist_button), NULL);
  gtk_widget_add_events(assist, GDK_BUTTON_PRESS_MASK | GDK_KEY_PRESS_MASK);
  gtk_window_move(GTK_WINDOW(assist), r.x, r.y);
  gtk_window_resize(GTK_WINDOW(assist), r.width, r.height);

  GtkWidget *outer = gtk_box_new(GTK_ORIENTATION_VERTICAL, 14);
  gtk_widget_set_margin_start(outer, 28); gtk_widget_set_margin_end(outer, 28);
  gtk_widget_set_margin_top(outer, 26);   gtk_widget_set_margin_bottom(outer, 26);
  GtkWidget *title = gtk_label_new("Que voulez-vous afficher à côté ?");
  gtk_widget_set_name(title, "snap-assist-title");
  gtk_label_set_xalign(GTK_LABEL(title), 0);
  GtkWidget *hint = gtk_label_new("Cliquez une fenêtre · Échap pour fermer");
  gtk_widget_set_name(hint, "snap-assist-hint");
  gtk_label_set_xalign(GTK_LABEL(hint), 0);
  GtkWidget *scroll = gtk_scrolled_window_new(NULL, NULL);
  gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll), GTK_POLICY_NEVER,
                                 GTK_POLICY_AUTOMATIC);
  GtkWidget *flow = gtk_flow_box_new();
  gtk_flow_box_set_selection_mode(GTK_FLOW_BOX(flow), GTK_SELECTION_NONE);
  gtk_flow_box_set_homogeneous(GTK_FLOW_BOX(flow), TRUE);
  gtk_widget_set_valign(flow, GTK_ALIGN_START);  /* cartes compactes, pas étirées */
  gtk_flow_box_set_max_children_per_line(GTK_FLOW_BOX(flow), r.width > 900 ? 3 : 2);
  gtk_flow_box_set_column_spacing(GTK_FLOW_BOX(flow), 12);
  gtk_flow_box_set_row_spacing(GTK_FLOW_BOX(flow), 12);
  for (guint i = 0; i < cands->len && i < 12; i++) {
    Window w = (Window)GPOINTER_TO_SIZE(cands->pdata[i]);
    GtkWidget *b = gtk_button_new();
    gtk_widget_set_name(b, "snap-assist-card");
    GtkWidget *col = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    GdkPixbuf *pix = window_icon(w, 56);
    GtkWidget *img = pix ? gtk_image_new_from_pixbuf(pix) : gtk_image_new();
    if (pix) g_object_unref(pix);
    char *t = window_title(w);
    GtkWidget *l = gtk_label_new(t);
    g_free(t);
    gtk_label_set_ellipsize(GTK_LABEL(l), PANGO_ELLIPSIZE_END);
    gtk_label_set_max_width_chars(GTK_LABEL(l), 22);
    gtk_box_pack_start(GTK_BOX(col), img, FALSE, FALSE, 6);
    gtk_box_pack_start(GTK_BOX(col), l, FALSE, FALSE, 0);
    gtk_container_add(GTK_CONTAINER(b), col);
    AssistPick *p = g_new0(AssistPick, 1);
    p->win = w; p->zone = other; p->wa = wa;
    g_signal_connect_data(b, "clicked", G_CALLBACK(assist_choose), p,
                          free_pick, 0);
    gtk_container_add(GTK_CONTAINER(flow), b);
  }
  g_ptr_array_free(cands, TRUE);
  gtk_container_add(GTK_CONTAINER(scroll), flow);
  gtk_box_pack_start(GTK_BOX(outer), title, FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(outer), hint, FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(outer), scroll, TRUE, TRUE, 0);
  gtk_container_add(GTK_CONTAINER(assist), outer);
  gtk_widget_show_all(assist);
  /* Pas de capture du clavier ni de la souris : les raccourcis globaux
     (Ctrl+Maj+Échap, Super+flèches…) restent actifs. L'assistant prend le
     focus (demande « pager », acceptée par Openbox) et se ferme dès que le
     focus part ailleurs : clic à côté, autre fenêtre, raccourci. */
  send_client_message(GDK_WINDOW_XID(gtk_widget_get_window(assist)),
                      "_NET_ACTIVE_WINDOW", 2, CurrentTime, 0, 0, 0);
  XFlush(dpy);
}

static Zone opposite(Zone z) {
  return z == Z_LEFT ? Z_RIGHT : z == Z_RIGHT ? Z_LEFT : Z_NONE;
}

/* ---------- suivi du glissement ---------- */
static Zone zone_for_pointer(int px, int py) {
  GdkRectangle m = monitor_at(px, py);
  int edge = 3, corner = MAX(m.height / 8, 60);
  gboolean left = px <= m.x + edge, right = px >= m.x + m.width - 1 - edge;
  gboolean top = py <= m.y + edge, bottom = py >= m.y + m.height - 1 - edge;
  if (left)  return py < m.y + corner ? Z_TL : py > m.y + m.height - corner ? Z_BL : Z_LEFT;
  if (right) return py < m.y + corner ? Z_TR : py > m.y + m.height - corner ? Z_BR : Z_RIGHT;
  if (top) return Z_MAX;
  (void)bottom;
  return Z_NONE;
}

static void pointer_position(int *x, int *y) {
  Window r, c; int wx, wy; unsigned int mask;
  XQueryPointer(dpy, root, &r, &c, x, y, &wx, &wy, &mask);
}

static void on_press(void) {
  if (assist) return;
  pressed = TRUE;
  moving = FALSE;
  zone = Z_NONE;
  drag_win = active_window();
  if (!snappable(drag_win) || !frame_geometry(drag_win, &drag_x0, &drag_y0, NULL, NULL))
    drag_win = None;
}

static void on_motion(void) {
  if (!pressed || drag_win == None) return;
  int x, y;
  if (!moving) {
    /* La fenêtre active a bougé pendant l'appui : c'est un déplacement. */
    Window now = active_window();
    if (now != drag_win) { drag_win = now; if (!snappable(now)) { drag_win = None; return; } }
    if (!frame_geometry(drag_win, &x, &y, NULL, NULL)) return;
    if (ABS(x - drag_x0) + ABS(y - drag_y0) < 6) return;
    moving = TRUE;
  }
  int px, py;
  pointer_position(&px, &py);
  Zone z = zone_for_pointer(px, py);
  if (z == zone) return;
  zone = z;
  if (z == Z_NONE) { preview_hide(); return; }
  zone_rect = zone_geometry(z, workarea_at(px, py));
  preview_show(zone_rect);
}

static void on_release(void) {
  if (!pressed) return;
  pressed = FALSE;
  preview_hide();
  if (!moving || drag_win == None) return;
  int px, py;
  pointer_position(&px, &py);
  Window w = drag_win;
  drag_win = None;
  moving = FALSE;
  if (zone == Z_NONE) {
    unsnap_window(w, TRUE);  /* décrochée : reprend sa taille d'avant */
    return;
  }
  GdkRectangle wa = workarea_at(px, py);
  Zone z = zone;
  zone = Z_NONE;
  snap_window(w, z, wa);
  if (opposite(z) != Z_NONE) assist_show(w, opposite(z), wa);
}

static GdkFilterReturn xi_filter(GdkXEvent *xev, GdkEvent *ev, gpointer unused) {
  (void)ev; (void)unused;
  XEvent *e = xev;
  if (e->type != GenericEvent || e->xcookie.extension != xi_opcode) return GDK_FILTER_CONTINUE;
  /* GDK récupère déjà les données des GenericEvent avant les filtres :
     les réutiliser, et ne libérer que ce qu'on a soi-même récupéré. */
  gboolean fetched = FALSE;
  if (!e->xcookie.data) {
    if (!XGetEventData(dpy, &e->xcookie)) return GDK_FILTER_CONTINUE;
    fetched = TRUE;
  }
  XIRawEvent *raw = e->xcookie.data;
  switch (e->xcookie.evtype) {
  case XI_RawButtonPress:   if (raw->detail == 1) on_press(); break;
  case XI_RawButtonRelease: if (raw->detail == 1) on_release(); break;
  case XI_RawMotion:        on_motion(); break;
  }
  if (fetched) XFreeEventData(dpy, &e->xcookie);
  return GDK_FILTER_CONTINUE;
}

static const char css[] =
  "#snap-assist-title {color:#fbfaf7;font-size:18px;font-weight:600;}"
  "#snap-assist-hint {color:rgba(251,250,247,.6);font-size:12px;}"
  "#snap-assist-card {background-image:none;background-color:rgba(255,255,255,.07);"
  " border:1px solid rgba(255,255,255,.10);border-radius:14px;padding:14px 10px;"
  " color:#fbfaf7;box-shadow:none;min-width:150px;}"
  "#snap-assist-card:hover {background-color:rgba(227,155,45,.28);border-color:#e39b2d;}"
  "#snap-assist-card label {color:#fbfaf7;}"
  "#snap-toast {background-color:rgba(20,22,31,.92);border-radius:12px;padding:12px 18px;}"
  "#snap-toast label {color:#fbfaf7;font-weight:600;}";

/* ---------- presse-papiers persistant ---------- */
static char *kept_text;
static Window kept_owner, clipboard_self;
static guint64 clipboard_generation;
static Atom clipboard_atom;

static void clip_received(GtkClipboard *c, const char *text, gpointer u) {
  (void)c;
  guint64 generation = *(const guint64 *)u;
  g_free(u);
  if (generation != clipboard_generation ||
      XGetSelectionOwner(dpy, clipboard_atom) != kept_owner ||
      !text || strlen(text) > 1024 * 1024) return;
  g_free(kept_text);
  kept_text = g_strdup(text);
}

static void clip_owner_change(GtkClipboard *c, GdkEvent *ev, gpointer u) {
  (void)ev;
  (void)u;
  /* GDK's event owner may be NULL for an unknown foreign window. Query X11
   * directly, and never replace a selection while another client owns it. */
  Window owner = XGetSelectionOwner(dpy, clipboard_atom);
  if (owner != None && owner == clipboard_self) return;
  ++clipboard_generation;
  if (owner != None) {
    clipboard_self = None;
    kept_owner = owner;
    /* A copy of an image or file must never resurrect earlier text. */
    g_clear_pointer(&kept_text, g_free);
    guint64 *generation = g_new(guint64, 1);
    *generation = clipboard_generation;
    gtk_clipboard_request_text(c, clip_received, generation);
  } else {
    kept_owner = None;
    if (!kept_text) return;
    gtk_clipboard_set_text(c, kept_text, -1);
    clipboard_self = XGetSelectionOwner(dpy, clipboard_atom);
    g_clear_pointer(&kept_text, g_free);
  }
}

/* ---------- capture d'écran ---------- */
static gboolean toast_close(gpointer w) { gtk_main_quit(); (void)w; return G_SOURCE_REMOVE; }
static int capture(gboolean window_only) {
  GdkWindow *rootw = gdk_get_default_root_window();
  int x = 0, y = 0, w = gdk_window_get_width(rootw), h = gdk_window_get_height(rootw);
  if (window_only) {
    Window a = active_window();
    if (snappable(a)) frame_geometry(a, &x, &y, &w, &h);
  }
  GdkPixbuf *pix = gdk_pixbuf_get_from_window(rootw, x, y, w, h);
  if (!pix) return 1;
  const char *pictures = g_get_user_special_dir(G_USER_DIRECTORY_PICTURES);
  char *dir = g_build_filename(pictures ? pictures : g_get_home_dir(), "Captures", NULL);
  if (!pictures) { g_free(dir); dir = g_build_filename(g_get_home_dir(), "Images", "Captures", NULL); }
  g_mkdir_with_parents(dir, 0700);
  GDateTime *now = g_date_time_new_now_local();
  char *stamp = g_date_time_format(now, "%Y-%m-%d à %H.%M.%S");
  char *name = g_strdup_printf("Capture du %s.png", stamp);
  char *path = g_build_filename(dir, name, NULL);
  gboolean ok = gdk_pixbuf_save(pix, path, "png", NULL, NULL);
  /* Copie aussi l'image dans le presse-papiers (le démon garde le texte,
     l'image vit tant que ce petit processus affiche son message). */
  GtkClipboard *clip = gtk_clipboard_get(GDK_SELECTION_CLIPBOARD);
  gtk_clipboard_set_image(clip, pix);
  GtkWidget *toast = gtk_window_new(GTK_WINDOW_POPUP);
  gtk_widget_set_name(toast, "snap-toast");
  GtkWidget *l = gtk_label_new(ok ? "Capture enregistrée dans Images › Captures et copiée" : "Capture impossible");
  gtk_container_add(GTK_CONTAINER(toast), l);
  gtk_widget_show_all(toast);
  GdkRectangle m = monitor_at(w / 2, h / 2);
  int tw, th;
  gtk_window_get_size(GTK_WINDOW(toast), &tw, &th);
  gtk_window_move(GTK_WINDOW(toast), m.x + (m.width - tw) / 2, m.y + m.height - th - 110);
  g_timeout_add(2200, toast_close, NULL);
  gtk_main();
  gtk_clipboard_store(clip);
  g_free(path); g_free(name); g_free(stamp); g_free(dir);
  g_date_time_unref(now);
  g_object_unref(pix);
  return ok ? 0 : 1;
}

static Zone zone_from_arg(const char *a) {
  if (!strcmp(a, "--left")) return Z_LEFT;
  if (!strcmp(a, "--right")) return Z_RIGHT;
  if (!strcmp(a, "--max")) return Z_MAX;
  if (!strcmp(a, "--top-left")) return Z_TL;
  if (!strcmp(a, "--top-right")) return Z_TR;
  if (!strcmp(a, "--bottom-left")) return Z_BL;
  if (!strcmp(a, "--bottom-right")) return Z_BR;
  return Z_NONE;
}

int main(int argc, char **argv) {
  gtk_init(&argc, &argv);
  GdkDisplay *gd = gdk_display_get_default();
  if (!GDK_IS_X11_DISPLAY(gd)) { g_printerr("ruxen-snap : X11 requis\n"); return 1; }
  dpy = gdk_x11_display_get_xdisplay(gd);
  root = DefaultRootWindow(dpy);
  GtkCssProvider *p = gtk_css_provider_new();
  gtk_css_provider_load_from_data(p, css, -1, NULL);
  gtk_style_context_add_provider_for_screen(gdk_screen_get_default(), GTK_STYLE_PROVIDER(p),
                                            GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);

  /* Mode commande : ancrer la fenêtre active (raccourcis Super+flèches). */
  if (argc > 1 && !strcmp(argv[1], "--capture"))
    return capture(argc > 2 && !strcmp(argv[2], "--window"));
  if (argc > 1) {
    Window w = active_window();
    int px, py, x, y, fw, fh;
    if (!snappable(w)) return 0;
    if (!strcmp(argv[1], "--restore")) { unsnap_window(w, FALSE); return 0; }
    Zone z = zone_from_arg(argv[1]);
    if (z == Z_NONE) { g_printerr("Usage : ruxen-snap [--left|--right|--max|--restore|…]\n"); return 2; }
    frame_geometry(w, &x, &y, &fw, &fh);
    px = x + fw / 2; py = y + fh / 2;
    GdkRectangle wa = workarea_at(px, py);
    snap_window(w, z, wa);
    if (opposite(z) != Z_NONE) {
      assist_show(w, opposite(z), wa);
      if (assist) {
        g_signal_connect(assist, "destroy", G_CALLBACK(gtk_main_quit), NULL);
        gtk_main();
      }
    }
    return 0;
  }

  if (pref_on("clipboard-keep")) {
    GtkClipboard *clip = gtk_clipboard_get(GDK_SELECTION_CLIPBOARD);
    clipboard_atom = A("CLIPBOARD");
    g_signal_connect(clip, "owner-change", G_CALLBACK(clip_owner_change), NULL);
    clip_owner_change(clip, NULL, NULL);
  }
  if (!pref_on("snap-drag")) { gtk_main(); return 0; }
  int ev, err, major = 2, minor = 2;
  if (!XQueryExtension(dpy, "XInputExtension", &xi_opcode, &ev, &err) ||
      XIQueryVersion(dpy, &major, &minor) != Success) {
    g_printerr("ruxen-snap : XInput 2 indisponible\n");
    return 1;
  }
  unsigned char mask[XIMaskLen(XI_LASTEVENT)] = {0};
  XISetMask(mask, XI_RawButtonPress);
  XISetMask(mask, XI_RawButtonRelease);
  XISetMask(mask, XI_RawMotion);
  XIEventMask em = {XIAllMasterDevices, sizeof mask, mask};
  XISelectEvents(dpy, root, &em, 1);
  XFlush(dpy);
  gdk_window_add_filter(NULL, xi_filter, NULL);
  gtk_main();
  return 0;
}
