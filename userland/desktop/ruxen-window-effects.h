#ifndef RUXEN_WINDOW_EFFECTS_H
#define RUXEN_WINDOW_EFFECTS_H
/* Ruxen desktop, X11. The silhouette contains no application/screen pixels. */
#include <gdk/gdkx.h>
#include <X11/Xatom.h>

static gboolean rx_effect_preference_enabled(void) {
  char *path=g_build_filename(g_get_user_config_dir(),"ruxen","desktop.ini",NULL);
  GKeyFile *pref=g_key_file_new();
  char *value=NULL;
  if (g_key_file_load_from_file(pref,path,G_KEY_FILE_NONE,NULL))
    value=g_key_file_get_string(pref,"Desktop","effects-animations",NULL);
  gboolean on=g_strcmp0(value,"0")!=0;
  g_free(value);g_free(path);g_key_file_unref(pref);
  return on;
}

typedef struct {
  GtkWidget *overlay;
  GtkWidget *closing;
  GdkRectangle from,to;
  gint64 start;
  gboolean composited;
  double fade;
} RxWindowEffect;

static gboolean rx_effect_eligible(GtkWidget *w,GdkRectangle *start,GdkRectangle *end) {
  if (!gtk_widget_get_mapped(w) || !gtk_widget_get_window(w) ||
      g_object_get_data(G_OBJECT(w),"rx-effect-closing")) return FALSE;
  gboolean animations=TRUE;
  g_object_get(gtk_widget_get_settings(w),"gtk-enable-animations",&animations,NULL);
  if (!animations) return FALSE;
  if (!rx_effect_preference_enabled()) return FALSE;
  GdkWindow *gw=gtk_widget_get_window(w);
  if (gdk_window_get_state(gw)&(GDK_WINDOW_STATE_FULLSCREEN|GDK_WINDOW_STATE_ICONIFIED)) return FALSE;
  GdkDisplay *display=gtk_widget_get_display(w);
  if (!GDK_IS_X11_DISPLAY(display)) return FALSE;
  Display *x=gdk_x11_display_get_xdisplay(display);
  Atom type=None;
  int format=0;
  unsigned long n=0,tail=0;
  unsigned char *data=NULL;
  gboolean valid=XGetWindowProperty(x,gdk_x11_window_get_xid(gw),
      XInternAtom(x,"_NET_WM_ICON_GEOMETRY",False),0,4,False,XA_CARDINAL,
      &type,&format,&n,&tail,&data)==Success &&
      type==XA_CARDINAL && format==32 && n==4 && tail==0 && data;
  if (valid) {
    unsigned long *v=(unsigned long *)data;
    int factor=MAX(1,gdk_window_get_scale_factor(gw));
    if (v[2]>2048 || v[3]>2048) valid=FALSE;
    else *end=(GdkRectangle){(gint32)v[0]/factor,(gint32)v[1]/factor,(int)v[2]/factor,(int)v[3]/factor};
  }
  if (data) XFree(data);
  if (!valid||end->width<2||end->height<2) return FALSE;
  GdkMonitor *m=gdk_display_get_monitor_at_point(display,end->x,end->y);
  if (!m) return FALSE;
  GdkRectangle area;
  gdk_monitor_get_geometry(m,&area);
  if (!gdk_rectangle_intersect(&area,end,NULL)) return FALSE;
  gdk_window_get_frame_extents(gw,start);
  return start->width>=40 && start->height>=30 && start->width<=16384 && start->height<=16384;
}

static void rx_effect_box(cairo_t *cr,double x,double y,double w,double h,double r) {
  cairo_new_sub_path(cr);
  cairo_arc(cr,x+w-r,y+r,r,-G_PI_2,0);
  cairo_arc(cr,x+w-r,y+h-r,r,0,G_PI_2);
  cairo_arc(cr,x+r,y+h-r,r,G_PI_2,G_PI);
  cairo_arc(cr,x+r,y+r,r,G_PI,G_PI*1.5);
  cairo_close_path(cr);
}
static gboolean rx_effect_draw(GtkWidget *w,cairo_t *cr,gpointer data) {
  RxWindowEffect *fx=data;
  int width,height;
  gdk_window_get_geometry(gtk_widget_get_window(w),NULL,NULL,&width,&height);
  cairo_set_operator(cr,CAIRO_OPERATOR_SOURCE);
  if (fx->composited) {
    cairo_set_source_rgba(cr,0,0,0,0);
    cairo_paint(cr);
    cairo_set_operator(cr,CAIRO_OPERATOR_OVER);
    if (width>4&&height>4) {
      rx_effect_box(cr,1,1,width-2,height-2,MIN(12.,MIN(width,height)*.16));
      cairo_set_source_rgba(cr,.18,.27,.39,.39*(1.-fx->fade*.65));
      cairo_fill_preserve(cr);
      cairo_set_source_rgba(cr,.80,.88,1.,.92*(1.-fx->fade*.65));
      cairo_set_line_width(cr,1.7);
      cairo_stroke(cr);
    }
  } else {
    cairo_set_source_rgb(cr,.49,.66,.91);
    cairo_paint(cr);
  }
  return TRUE;
}
static void rx_effect_frame(RxWindowEffect *fx,GdkRectangle r) {
  GdkWindow *gw=gtk_widget_get_window(fx->overlay);
  if (!gw) return;
  gdk_window_move_resize(gw,r.x,r.y,r.width,r.height);
  if (!fx->composited) {
    cairo_rectangle_int_t all={0,0,r.width,r.height};
    cairo_rectangle_int_t cut={2,2,MAX(0,r.width-4),MAX(0,r.height-4)};
    cairo_region_t *outline=cairo_region_create_rectangle(&all);
    cairo_region_subtract_rectangle(outline,&cut);
    gdk_window_shape_combine_region(gw,outline,0,0);
    cairo_region_destroy(outline);
  }
  gtk_widget_queue_draw(fx->overlay);
}
static int rx_effect_lerp(int from,int to,double t) {
  return (int)lround(from+(to-from)*t);
}
static void rx_effect_free(gpointer data) {
  RxWindowEffect *fx=data;
  gtk_widget_destroy(fx->overlay);
  g_object_unref(fx->overlay);
  if (fx->closing) {
    gtk_widget_destroy(fx->closing);
    g_object_unref(fx->closing);
  }
  g_free(fx);
}
static gboolean rx_effect_tick(gpointer data) {
  RxWindowEffect *fx=data;
  double elapsed=(g_get_monotonic_time()-fx->start)/175000.;
  if (elapsed>=1.) return G_SOURCE_REMOVE;
  double t=elapsed*elapsed*(3.-2.*elapsed);
  fx->fade=elapsed;
  rx_effect_frame(fx,(GdkRectangle){
      rx_effect_lerp(fx->from.x,fx->to.x,t),rx_effect_lerp(fx->from.y,fx->to.y,t),
      rx_effect_lerp(fx->from.width,fx->to.width,t),rx_effect_lerp(fx->from.height,fx->to.height,t)});
  return G_SOURCE_CONTINUE;
}
static gboolean rx_effect_start(GtkWidget *w,gboolean close) {
  GdkRectangle from,to;
  if (!rx_effect_eligible(w,&from,&to)) return FALSE;
  RxWindowEffect *fx=g_new0(RxWindowEffect,1);
  fx->from=from;fx->to=to;
  GdkScreen *screen=gtk_widget_get_screen(w);
  GtkWidget *popup=gtk_window_new(GTK_WINDOW_POPUP);
  fx->overlay=g_object_ref_sink(popup);
  gtk_window_set_screen(GTK_WINDOW(popup),screen);
  gtk_window_set_title(GTK_WINDOW(popup),"Ruxen — silhouette");
  gtk_window_set_accept_focus(GTK_WINDOW(popup),FALSE);
  gtk_window_set_focus_on_map(GTK_WINDOW(popup),FALSE);
  gtk_window_set_skip_taskbar_hint(GTK_WINDOW(popup),TRUE);
  gtk_window_set_skip_pager_hint(GTK_WINDOW(popup),TRUE);
  gtk_widget_set_app_paintable(popup,TRUE);
  GdkVisual *rgba=gdk_screen_get_rgba_visual(screen);
  fx->composited=rgba && gdk_screen_is_composited(screen);
  if (fx->composited) gtk_widget_set_visual(popup,rgba);
  g_signal_connect(popup,"draw",G_CALLBACK(rx_effect_draw),fx);
  gtk_window_move(GTK_WINDOW(popup),from.x,from.y);
  gtk_window_set_default_size(GTK_WINDOW(popup),from.width,from.height);
  gtk_widget_realize(popup);
  gdk_window_set_pass_through(gtk_widget_get_window(popup),TRUE);
  rx_effect_frame(fx,from);
  gtk_widget_show(popup);
  if (close) {
    /* This callback is connected after delete-event handlers. At this point
       the original action has been approved; do not ask save guards twice. */
    g_object_set_data(G_OBJECT(w),"rx-effect-closing",GINT_TO_POINTER(1));
    fx->closing=g_object_ref(w);
    gtk_widget_hide(w);
  }
  fx->start=g_get_monotonic_time();
  g_timeout_add_full(G_PRIORITY_DEFAULT,15,rx_effect_tick,fx,rx_effect_free);
  return TRUE;
}
static gboolean rx_effect_delete(GtkWidget *w,GdkEvent *event,gpointer unused) {
  (void)event;(void)unused;
  return rx_effect_start(w,TRUE);
}
static void rx_effect_minimize(GtkButton *button,gpointer user) {
  (void)button;
  GtkWindow *win=user;
  rx_effect_start(GTK_WIDGET(win),FALSE);
  gtk_window_iconify(win);
}
#endif
