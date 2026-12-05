#include <X11/Xatom.h>
#include <gdk/gdkx.h>
/* Fenêtres de bureau gérées par Openbox (type DOCK + réservation d'écran) :
   une fenêtre POPUP (override-redirect) passait sous les applications. */
static void shell_strut(GtkWidget *w, int left, int right, int top, int bottom) {
  GdkWindow *g = gtk_widget_get_window(w);
  if (!g) return;
  Display *d = GDK_WINDOW_XDISPLAY(g);
  Window id = GDK_WINDOW_XID(g);
  Screen *screen = DefaultScreenOfDisplay(d);
  unsigned long sw = WidthOfScreen(screen), sh = HeightOfScreen(screen);
  int scale = gtk_widget_get_scale_factor(w);
  unsigned long v[12] = {left * scale, right * scale, top * scale, bottom * scale,
                         0, left ? sh - 1 : 0, 0, right ? sh - 1 : 0,
                         0, top ? sw - 1 : 0, 0, bottom ? sw - 1 : 0};
  /* Xlib attend des unsigned long natifs pour les CARDINAL au format 32. */
  XChangeProperty(d, id, XInternAtom(d, "_NET_WM_STRUT_PARTIAL", False),
                  XA_CARDINAL, 32, PropModeReplace, (unsigned char *)v, 12);
  XChangeProperty(d, id, XInternAtom(d, "_NET_WM_STRUT", False),
                  XA_CARDINAL, 32, PropModeReplace, (unsigned char *)v, 4);
  XFlush(d);
}
static void shell_surface(GtkWidget *w) {
  gtk_window_set_decorated(GTK_WINDOW(w), FALSE);
  gtk_window_set_type_hint(GTK_WINDOW(w), GDK_WINDOW_TYPE_HINT_DOCK);
  gtk_window_set_skip_taskbar_hint(GTK_WINDOW(w), TRUE);
  gtk_window_set_skip_pager_hint(GTK_WINDOW(w), TRUE);
  gtk_window_set_accept_focus(GTK_WINDOW(w), FALSE);
  gtk_window_set_keep_above(GTK_WINDOW(w), TRUE);
  gtk_window_stick(GTK_WINDOW(w));
}
#define DOCK_GAP 6
#define RX_STATUS_HEIGHT 40
typedef enum { DOCK_BOTTOM, DOCK_LEFT, DOCK_RIGHT, DOCK_TOP, DOCK_OFF } RxDockEdge;
static RxDockEdge dock_edge;
static gboolean dock_auto_hide, dock_revealed = TRUE;
static GdkRectangle dock_rect;
static gboolean dock_vertical(void) {
  return dock_edge == DOCK_LEFT || dock_edge == DOCK_RIGHT;
}
static void dock_place(GtkWidget *w, GdkRectangle *a, gpointer unused) {
  (void)unused;
  GdkScreen *s = gdk_screen_get_default();
  int sw = gdk_screen_get_width(s), sh = gdk_screen_get_height(s);
  int x = MAX(0, (sw - a->width) / 2);
  int y = MAX(RX_STATUS_HEIGHT, (sh + RX_STATUS_HEIGHT - a->height) / 2);
  int side = a->width + 2 * DOCK_GAP, tall = a->height + 2 * DOCK_GAP;
  switch (dock_edge) {
  case DOCK_LEFT: x = DOCK_GAP; break;
  case DOCK_RIGHT: x = MAX(0, sw - a->width - DOCK_GAP); break;
  case DOCK_TOP: y = RX_STATUS_HEIGHT + DOCK_GAP; break;
  case DOCK_BOTTOM: y = MAX(RX_STATUS_HEIGHT, sh - a->height - DOCK_GAP); break;
  case DOCK_OFF: shell_strut(w, 0, 0, 0, 0); return;
  }
  dock_rect = (GdkRectangle){x, y, a->width, a->height};
  if (dock_auto_hide && !dock_revealed) {
    switch (dock_edge) {
    case DOCK_LEFT: x = 2 - a->width; break;
    case DOCK_RIGHT: x = sw - 2; break;
    case DOCK_TOP: y = RX_STATUS_HEIGHT; break;
    case DOCK_BOTTOM: y = sh - 2; break;
    default: break;
    }
  }
  gtk_window_move(GTK_WINDOW(w), x, y);
  gtk_widget_set_opacity(w, !dock_auto_hide || dock_revealed ? 1 : 0);
  GdkWindow *gw = gtk_widget_get_window(w);
  if (gw) gdk_window_set_pass_through(gw, dock_auto_hide && !dock_revealed);
  shell_strut(w, !dock_auto_hide && dock_edge == DOCK_LEFT ? side : 0,
                 !dock_auto_hide && dock_edge == DOCK_RIGHT ? side : 0,
                 !dock_auto_hide && dock_edge == DOCK_TOP ? tall + RX_STATUS_HEIGHT : 0,
                 !dock_auto_hide && dock_edge == DOCK_BOTTOM ? tall : 0);
}
static void dock_place_now(GtkWidget *w) {
  GtkAllocation a;
  gtk_widget_get_allocation(w, &a);
  dock_place(w, &a, NULL);
}
static void dock_realized(GtkWidget *w, gpointer unused) {
  (void)unused;
  dock_place_now(w);
}
static void status_realized(GtkWidget *w, gpointer unused) {
  (void)unused;
  shell_strut(w, 0, 0, RX_STATUS_HEIGHT, 0);
}
static Window xproperty_window(Display *d, Window w, const char *name) {
  Atom type;
  int format;
  unsigned long count, left;
  unsigned char *data = NULL;
  Window result = 0;
  if (XGetWindowProperty(d, w, XInternAtom(d, name, False), 0, 1, False,
                         XA_WINDOW, &type, &format, &count, &left,
                         &data) == Success &&
      data && count)
    result = *(Window *)data;
  if (data)
    XFree(data);
  return result;
}
#include "ruxen-dock.h"
static GtkWidget *status_canvas;
static char *status_text;
static gboolean status_online;
/* Éléments de la barre du haut, chacun activable dans Personnalisation. */
typedef struct { const char *pref, *icon, *action; } StatusSlot;
static const StatusSlot status_slots[] = {
    {"bar-power", "system-shutdown-symbolic", "power"},
    {"bar-network", NULL, "/usr/bin/ruxen-desktop --settings Réseau"},
    {"bar-volume", "audio-volume-high-symbolic",
     "/usr/bin/ruxen-desktop --settings Son"},
    {"bar-lock", "system-lock-screen-symbolic", "/usr/bin/ruxen-lock"},
};
static int status_hit[G_N_ELEMENTS(status_slots) + 1];
static int status_label_end;
static gboolean pref_on(const char *key, gboolean fallback) {
  char *v = pref_string(key, fallback ? "1" : "0");
  gboolean on = strcmp(v, "0") != 0;
  g_free(v);
  return on;
}
#include "ruxen-ilot.h"
#if __has_include("ruxen-notifications.h")
#include "ruxen-notifications.h"
#define RX_NOTIFICATIONS 1
#endif
static RxPower status_power = {.level = -1};
static int status_battery_left = -1, status_battery_right, status_bell_x = -1;
static GtkWidget *status_power_menu_window;
static void status_open_battery(void) {
  if (status_power_menu_window) {
    gtk_widget_destroy(status_power_menu_window);
    return;
  }
  int width = 300;
  status_power_menu_window = rx_dropdown_new(status_battery_right - width, width);
  g_object_add_weak_pointer(G_OBJECT(status_power_menu_window), (gpointer *)&status_power_menu_window);
  gtk_window_set_title(GTK_WINDOW(status_power_menu_window), "Ruxen — Batterie");
  gtk_widget_set_name(status_power_menu_window, "shell-battery");
  gtk_style_context_add_class(gtk_widget_get_style_context(status_power_menu_window), "shell-quick");
  GtkWidget *body = rx_power_content();
  GtkWidget *settings = button("Réglages d’énergie…", "/usr/bin/ruxen-desktop --settings Énergie");
  gtk_style_context_add_class(gtk_widget_get_style_context(settings), "shell-quick-button");
  gtk_box_pack_start(GTK_BOX(body), settings, FALSE, FALSE, 0);
  gtk_container_add(GTK_CONTAINER(status_power_menu_window), body);
  gtk_widget_show_all(status_power_menu_window);
}
/* État réseau (contrat ruxen-network status : lignes clé=valeur), lu sans
   bloquer le fil GTK ; repli sur l'instantané écrit au démarrage. */
static gboolean status_wifi, status_network_pending;
static char *status_kv(const char *text, const char *key) {
  size_t n = strlen(key);
  for (const char *l = text; l && *l; l = strchr(l, '\n') ? strchr(l, '\n') + 1 : NULL)
    if (!strncmp(l, key, n) && l[n] == '=') {
      const char *v = l + n + 1, *e = strchr(v, '\n');
      return g_strndup(v, e ? (size_t)(e - v) : strlen(v));
    }
  return g_strdup("");
}
static void status_network_apply(const char *text) {
  char *inet = status_kv(text, "internet"), *type = status_kv(text, "type"),
       *ssid = status_kv(text, "ssid"), *ip = status_kv(text, "ip");
  status_online = !strcmp(inet, "1");
  status_wifi = !strcmp(type, "wifi");
  char *tip = !*ip ? g_strdup("Non connecté — cliquez pour le Wi-Fi et le réseau")
              : status_wifi ? g_strdup_printf("Wi-Fi « %s » · %s%s", ssid, ip, status_online ? "" : " · sans Internet")
                            : g_strdup_printf("Ethernet · %s%s", ip, status_online ? "" : " · sans Internet");
  gtk_widget_set_has_tooltip(status_canvas, FALSE);
  g_free(tip); g_free(inet); g_free(type); g_free(ssid); g_free(ip);
}
static void status_network_done(GObject *src, GAsyncResult *res, gpointer u) {
  (void)u;
  status_network_pending = FALSE;
  char *out = NULL;
  if (g_subprocess_communicate_utf8_finish(G_SUBPROCESS(src), res, &out, NULL, NULL) && out && *out)
    status_network_apply(out);
  g_free(out);
  g_object_unref(src);
}
static void status_network_refresh(void) {
  if (status_network_pending) return;
  GSubprocess *p = g_subprocess_new(G_SUBPROCESS_FLAGS_STDOUT_PIPE | G_SUBPROCESS_FLAGS_STDERR_SILENCE, NULL,
                                    "/usr/bin/ruxen-admin", "network", "status", NULL);
  if (p) { status_network_pending = TRUE; g_subprocess_communicate_utf8_async(p, NULL, NULL, status_network_done, NULL); return; }
  char *network = read_file("/run/ruxen-network-status");
  status_network_apply(network);
  g_free(network);
}
static void status_round(cairo_t *cr,double x,double y,double width,double height,double radius){
  cairo_new_sub_path(cr);cairo_arc(cr,x+width-radius,y+radius,radius,-G_PI/2,0);cairo_arc(cr,x+width-radius,y+height-radius,radius,0,G_PI/2);cairo_arc(cr,x+radius,y+height-radius,radius,G_PI/2,G_PI);cairo_arc(cr,x+radius,y+radius,radius,G_PI,3*G_PI/2);cairo_close_path(cr);
}
static char *status_active_app(void){
  Display *d=GDK_DISPLAY_XDISPLAY(gdk_display_get_default());Window active=xproperty_window(d,DefaultRootWindow(d),"_NET_ACTIVE_WINDOW");if(!active||dock_window_skipped(d,active)){return g_strdup("");}
  char *title=dock_window_title(d,active),*result=NULL;XClassHint hint={0};XGetClassHint(d,active,&hint);
  for(guint i=0;i<G_N_ELEMENTS(dock_catalog);i++){const DockApp *app=&dock_catalog[i];
    if((app->match_class&&hint.res_class&&!g_ascii_strcasecmp(app->match_class,hint.res_class))||(app->match_class&&hint.res_name&&!g_ascii_strcasecmp(app->match_class,hint.res_name))||(app->match_title&&g_str_has_suffix(title,app->match_title))){result=g_strdup(app->title);break;}}
  if(!result){result=g_strdup("");}
  if(hint.res_class){XFree(hint.res_class);}if(hint.res_name){XFree(hint.res_name);}g_free(title);return result;
}
/* Les trois pictogrammes suivent les tracés de Main.dc.html. */
static void status_icon(cairo_t *cr,int kind,double x,double y){
  static GdkPixbuf *icons[3];static int battery_level=-2;int level=-1;
  if(kind==2){level=status_power.level;if(level!=battery_level){g_clear_object(&icons[2]);battery_level=level;}}
  if(!icons[kind]){
    const char *wifi="<path d='M2 9a15 15 0 0 1 20 0'/><path d='M5.5 12.5a10 10 0 0 1 13 0'/><path d='M9 16a5 5 0 0 1 6 0'/><circle cx='12' cy='19.5' r='1'/>";
    const char *sound="<path d='M11 5 6 9H3v6h3l5 4V5z'/><path d='M15.5 8.5a5 5 0 0 1 0 7'/>";
    char fill[32];g_ascii_formatd(fill,sizeof fill,"%.2f",MAX(0,level)*18.3/100.);
    char *battery=g_strdup_printf("<rect x='1' y='2' width='22' height='12' rx='3'/><rect x='4' y='5' width='%s' height='6' rx='1' fill='#e8e4f0' stroke='none'/><path d='M26 6v4'/>",fill);
    char *svg=g_strdup_printf("<svg xmlns='http://www.w3.org/2000/svg' width='%d' height='16' viewBox='0 0 %d %d' fill='none' stroke='#e8e4f0' stroke-width='2' stroke-linecap='round'>%s</svg>",kind==2?20:16,kind==2?28:24,kind==2?16:24,kind==0?wifi:kind==1?sound:battery);
    GdkPixbufLoader *loader=gdk_pixbuf_loader_new_with_type("svg",NULL);
    if(loader){gdk_pixbuf_loader_write(loader,(guchar*)svg,strlen(svg),NULL);gdk_pixbuf_loader_close(loader,NULL);GdkPixbuf *pix=gdk_pixbuf_loader_get_pixbuf(loader);if(pix){icons[kind]=g_object_ref(pix);}g_object_unref(loader);}g_free(svg);g_free(battery);
  }
  if(icons[kind]){gdk_cairo_set_source_pixbuf(cr,icons[kind],x,y);cairo_paint(cr);}
}
static gboolean status_draw(GtkWidget *widget,cairo_t *cr,gpointer unused){
  (void)unused;GtkAllocation a;gtk_widget_get_allocation(widget,&a);
  cairo_set_operator(cr,CAIRO_OPERATOR_SOURCE);
  cairo_set_source_rgba(cr,7./255,9./255,13./255,.96);
  cairo_paint(cr);
  cairo_set_operator(cr,CAIRO_OPERATOR_OVER);
  PangoLayout *text=gtk_widget_create_pango_layout(widget,NULL);PangoFontDescription *font=pango_font_description_from_string("Manrope, Sans 13px");pango_font_description_set_weight(font,PANGO_WEIGHT_SEMIBOLD);pango_layout_set_font_description(text,font);
  int width,height;for(guint i=0;i<G_N_ELEMENTS(status_slots);i++){status_hit[i]=-1;}
  pango_layout_set_text(text,status_text?status_text:"",-1);pango_layout_get_pixel_size(text,&width,&height);
  ilot_date_right=a.width-16;ilot_date_left=ilot_date_right-width-24;
  cairo_set_source_rgb(cr,.92,.94,.98);cairo_move_to(cr,ilot_date_left+12,(40-height)/2);pango_cairo_show_layout(cr,text);
  char battery[20];
  if (status_power.level >= 0) g_snprintf(battery,sizeof battery,"%d %%",status_power.level);
  else g_strlcpy(battery,status_power.batteries?"—":"Secteur",sizeof battery);
  pango_layout_set_text(text,battery,-1);
  pango_layout_get_pixel_size(text,&width,&height);
  status_battery_right=ilot_date_left-10;
  status_battery_left=status_battery_right-width-34;
  if (status_power.level >= 0) status_icon(cr,2,status_battery_left+6,12);
  else {
    cairo_set_source_rgba(cr,.83,.88,1,.78);
    cairo_move_to(cr,status_battery_left+16,11);cairo_line_to(cr,status_battery_left+9,21);
    cairo_line_to(cr,status_battery_left+15,21);cairo_line_to(cr,status_battery_left+12,29);
    cairo_line_to(cr,status_battery_left+21,17);cairo_line_to(cr,status_battery_left+15,17);
    cairo_close_path(cr);cairo_fill(cr);
  }
  cairo_set_source_rgba(cr,.93,.95,.99,.94);
  cairo_move_to(cr,status_battery_left+29,(40-height)/2);pango_cairo_show_layout(cr,text);
  int x=status_battery_left-64;
  status_hit[1]=x;status_icon(cr,0,x,12);
  status_hit[2]=x+31;status_icon(cr,1,x+31,12);
  status_bell_x=-1;
#ifdef RX_NOTIFICATIONS
  status_bell_x=x-28;
  cairo_set_source_rgba(cr,.90,.93,1,.9);cairo_set_line_width(cr,1.4);
  cairo_move_to(cr,status_bell_x+3,24);cairo_curve_to(cr,status_bell_x+6,22,status_bell_x+3,13,status_bell_x+10,13);
  cairo_curve_to(cr,status_bell_x+17,13,status_bell_x+14,22,status_bell_x+17,24);
  cairo_close_path(cr);cairo_stroke(cr);
  cairo_arc(cr,status_bell_x+10,26,1,0,2*G_PI);cairo_fill(cr);
  if(rx_notifications_count()>0){cairo_set_source_rgb(cr,.43,.70,1.);cairo_arc(cr,status_bell_x+17,12,2.4,0,2*G_PI);cairo_fill(cr);}
#endif
  cairo_set_source_rgb(cr,.34,.62,.97);status_round(cr,16,12,16,16,5);cairo_fill(cr);
  cairo_set_source_rgb(cr,244./255,241./255,234./255);pango_layout_set_text(text,"Ruxen",-1);pango_layout_get_pixel_size(text,&width,&height);cairo_move_to(cr,42,(40-height)/2);pango_cairo_show_layout(cr,text);status_label_end=42+width;
  char *app=status_active_app();if(*app){pango_layout_set_text(text,app,-1);pango_layout_set_width(text,180*PANGO_SCALE);pango_layout_set_ellipsize(text,PANGO_ELLIPSIZE_END);pango_layout_get_pixel_size(text,&width,&height);cairo_move_to(cr,status_label_end+18,(40-height)/2);pango_cairo_show_layout(cr,text);status_label_end+=18+width;}g_free(app);
  char *compact=ilot_compact();ilot_left=ilot_right=-1;
  char *clock_pos = pref_string("clock-position", "center");
  if (compact && !ilot_compact_kind && !strcmp(clock_pos, "right")) g_clear_pointer(&compact, g_free);
  g_free(clock_pos);
  if(compact){
    gboolean music=ilot_compact_kind==1,charging=ilot_compact_kind==3,marked=ilot_compact_kind>=2;
    pango_font_description_set_absolute_size(font,12*PANGO_SCALE);pango_font_description_set_weight(font,PANGO_WEIGHT_BOLD);pango_layout_set_font_description(text,font);pango_layout_set_width(text,190*PANGO_SCALE);pango_layout_set_text(text,compact,-1);pango_layout_get_pixel_size(text,&width,&height);
    int pill=music?MAX(260,width+68):width+(marked?44:24);ilot_left=(a.width-pill)/2;ilot_right=ilot_left+pill;
    if(ilot_left>status_label_end+8&&ilot_right<(status_bell_x>=0 ? status_bell_x : status_battery_left-66)-14){
      int offset=12;
      if(music){cairo_pattern_t *gradient=cairo_pattern_create_linear(ilot_left+5,9,ilot_left+27,31);cairo_pattern_add_color_stop_rgb(gradient,0,.89,.61,.18);cairo_pattern_add_color_stop_rgb(gradient,1,.54,.31,.85);cairo_set_source(cr,gradient);cairo_arc(cr,ilot_left+16,20,11,0,2*G_PI);cairo_fill(cr);cairo_pattern_destroy(gradient);offset=37;
        for(int i=0;i<4;i++){double h=5+((g_get_monotonic_time()/180000+i*3)%10);cairo_set_source_rgb(cr,.89,.61,.18);status_round(cr,ilot_right-23+i*5,27-h,3,h,1.5);cairo_fill(cr);}
      }else if(marked){
        if(ilot_compact_kind==4){cairo_set_source_rgb(cr,1,107./255,107./255);}
        else if(ilot_compact_kind==5){cairo_set_source_rgb(cr,106./255,168./255,1);}
        else{cairo_set_source_rgb(cr,charging?.30:.89,charging?.76:.61,charging?.54:.18);}cairo_arc(cr,ilot_left+15,20,4.5,0,2*G_PI);cairo_fill(cr);offset=29;}
      cairo_set_source_rgb(cr,1,1,1);cairo_move_to(cr,ilot_left+offset,(40-height)/2);pango_cairo_show_layout(cr,text);
    }else {ilot_left=ilot_right=-1;}g_free(compact);
  }
  pango_font_description_free(font);g_object_unref(text);return FALSE;
}
static gboolean status_animate(gpointer unused){(void)unused;if(ilot_music_active()){gtk_widget_queue_draw(status_canvas);}return G_SOURCE_CONTINUE;}
static gboolean status_tick(gpointer unused) {
  (void)unused;
  static int activity_tick;
  if(activity_tick--<=0){activity_tick=4;ilot_activity_refresh();}
  ilot_sync_timer();
  ilot_progress_tick();
  ilot_update();
  if (ilot_deadline && ilot_deadline <= g_get_monotonic_time()) {
    ilot_deadline = 0;
    gdk_display_beep(gdk_display_get_default());
  }
  if (ilot_timer_label) {
    char *t = ilot_timer_active() ? ilot_timer_text() : g_strdup("00:00");
    gtk_label_set_text(GTK_LABEL(ilot_timer_label),g_str_has_prefix(t,"Minuteur · ")?t+strlen("Minuteur · "):t); g_free(t);
  }
  char *format = pref_string("clock", "24");
  gboolean date = pref_on("clock-date", TRUE),
           seconds = pref_on("clock-seconds", FALSE);
  char fmt[64];
  g_snprintf(fmt, sizeof fmt, "%s",
             !strcmp(format, "12") ? (seconds ? "%I:%M:%S %p" : "%I:%M %p")
                                   : (seconds ? "%H:%M:%S" : "%H:%M"));
  time_t now = time(NULL);
  struct tm tm;
  localtime_r(&now, &tm);
  char value[100], hour[32], day[48] = "";
  strftime(hour, sizeof hour, fmt, &tm);
  if (date)
    rx_date_fr(&tm, FALSE, day, sizeof day);
  char *date_format = pref_string("ilot-date-format", "short");
  if (date && !strcmp(date_format, "numeric")) strftime(day, sizeof day, "%d/%m/%Y", &tm);
  g_free(date_format);
  g_snprintf(value, sizeof value, "%s%s%s", day, date ? " · " : "", hour);
  g_free(status_text);
  status_text = g_strdup(value);
  g_free(format);
  static int slow, power_tick;
  if (power_tick-- <= 0) { power_tick=4; status_power=rx_read_power(); }
  if (slow-- <= 0) {
    slow = 29;
    status_network_refresh();
    ilot_audio_refresh();
  }
  gtk_widget_queue_draw(status_canvas);
  return TRUE;
}
static void status_power_menu(GdkEventButton *event) {
  GtkWidget *menu = gtk_menu_new();
  const char *names[] = {"Verrouiller · Super+L", "Se déconnecter",
                         "Redémarrer", "Éteindre"},
             *keys[] = {NULL, "power-logout", "power-reboot", NULL},
             *commands[] = {"/usr/bin/ruxen-lock", "/usr/bin/openbox --exit",
                            "/usr/bin/ruxen-admin reboot",
                            "/usr/bin/ruxen-admin poweroff"};
  for (int i = 0; i < 4; i++) {
    if (keys[i] && !pref_on(keys[i], TRUE))
      continue;
    GtkWidget *item = gtk_menu_item_new_with_label(names[i]);
    g_signal_connect(item, "activate", G_CALLBACK(clicked),
                     (gpointer)commands[i]);
    gtk_menu_shell_append(GTK_MENU_SHELL(menu), item);
  }
  gtk_menu_shell_append(GTK_MENU_SHELL(menu), gtk_separator_menu_item_new());
  GtkWidget *custom = gtk_menu_item_new_with_label("Personnaliser la barre…");
  g_signal_connect(custom, "activate", G_CALLBACK(clicked),
                   "/usr/bin/ruxen-desktop --settings 'Barre du haut'");
  gtk_menu_shell_append(GTK_MENU_SHELL(menu), custom);
  g_signal_connect_swapped(menu, "selection-done",
                           G_CALLBACK(gtk_widget_destroy), menu);
  gtk_widget_show_all(menu);
  gtk_menu_popup_at_pointer(GTK_MENU(menu), (GdkEvent *)event);
}
#include "ruxen-widget-catalog.h"
#include "ruxen-control.h"
static gboolean status_click(GtkWidget *widget, GdkEventButton *event,
                             gpointer unused) {
  (void)unused;
  (void)widget;
  if (event->button == 3) {
    status_power_menu(event);
    return TRUE;
  }
  if (event->button != 1)
    return FALSE;
  /* Masque l'infobulle : elle couvrirait le menu qui s'ouvre. */
  gtk_widget_set_has_tooltip(status_canvas, FALSE);
  gtk_widget_set_has_tooltip(status_canvas, FALSE);
  if (status_battery_left >= 0 && event->x >= status_battery_left && event->x < status_battery_right) {
    status_open_battery(); return TRUE;
  }
#ifdef RX_NOTIFICATIONS
  if (status_bell_x >= 0 && event->x >= status_bell_x-3 && event->x < status_bell_x+21) {
    rx_notifications_open(); return TRUE;
  }
#endif
  for (guint i = 0; i < G_N_ELEMENTS(status_slots); i++)
    if (status_hit[i] >= 0 && event->x >= status_hit[i] - 6 &&
        event->x < status_hit[i] + 24) {
      if (!strcmp(status_slots[i].action, "power"))
        status_power_menu(event);
#ifdef RX_HAS_NETWORK_PAGES
      else if (!strcmp(status_slots[i].pref, "bar-network")) {
        /* Menu rapide : Wi-Fi, VPN, Tor, comme sur macOS/Windows. */
        network_pop_point = (GdkRectangle){status_hit[i] - 4, 0, 28, 40};
        network_quick_popover(widget);
      }
#endif
      else
        launch(status_slots[i].action);
      return TRUE;
    }
  if (event->x >= ilot_date_left && event->x <= ilot_date_right) {
    rx_cc_open(event);
  }
  else if (ilot_left >= 0 && event->x >= ilot_left && event->x <= ilot_right) ilot_open();
  else if (event->x < status_label_end + 20)
    launch("/usr/bin/ruxen-desktop --launcher");
  return TRUE;
}
static void status_bar(void) {
  window = gtk_window_new(GTK_WINDOW_TOPLEVEL);
  gtk_widget_set_name(window, "statusbar");
  GdkVisual *visual = gdk_screen_get_rgba_visual(gdk_screen_get_default());
  if (visual)
    gtk_widget_set_visual(window, visual);
  gtk_widget_set_app_paintable(window, TRUE);
  gtk_window_set_title(GTK_WINDOW(window), "Ruxen — état du système");
  shell_surface(window);
  int width = gdk_screen_get_width(gdk_screen_get_default());
  gtk_window_set_default_size(GTK_WINDOW(window), width, 40);
  gtk_window_move(GTK_WINDOW(window), 0, 0);
  g_signal_connect(window, "realize", G_CALLBACK(status_realized), NULL);
  status_canvas = gtk_drawing_area_new();
  gtk_widget_set_size_request(status_canvas, width, 40);
  gtk_widget_add_events(status_canvas, GDK_BUTTON_PRESS_MASK | GDK_SCROLL_MASK | GDK_SMOOTH_SCROLL_MASK | GDK_POINTER_MOTION_MASK);
  gtk_container_add(GTK_CONTAINER(window), status_canvas);
  g_signal_connect(status_canvas, "draw", G_CALLBACK(status_draw), NULL);
  g_signal_connect(status_canvas, "button-press-event",
                   G_CALLBACK(status_click), NULL);
  ilot_init();
#ifdef RX_NOTIFICATIONS
  rx_notifications_init();
  rx_notifications_edge_init(status_canvas);
#endif
  GtkGesture *swipe = gtk_gesture_swipe_new(status_canvas);
  g_signal_connect(swipe, "swipe", G_CALLBACK(ilot_swipe_down), NULL);
  g_object_set_data_full(G_OBJECT(status_canvas), "ilot-swipe", swipe, g_object_unref);
  g_signal_connect(status_canvas, "motion-notify-event", G_CALLBACK(ilot_hover), NULL);
  g_signal_connect(status_canvas, "scroll-event", G_CALLBACK(ilot_scroll), NULL);
  status_tick(NULL);
  g_timeout_add_seconds(1, status_tick, NULL);
  g_timeout_add(180,status_animate,NULL);
}
static GdkPixbuf *wall_pix;
static char *wall_path, *wall_fit, *wall_ratio, *wall_quality;
static GtkWidget *wall_canvas;
static gboolean rx_wall_clock, rx_wall_clock_hidden;
static gboolean rx_dw_has_cards(void);
static void rx_dw_toggle_visibility(void);
static char rx_wall_minute[6];
static void rx_wall_draw_clock(cairo_t *cr) {
  if (!rx_wall_clock || rx_wall_clock_hidden) return;
  status_round(cr,24,64,174,88,16);
  cairo_set_source_rgba(cr,.08,.07,.14,.90);cairo_fill_preserve(cr);
  cairo_set_source_rgba(cr,.75,.70,.82,.33);cairo_set_line_width(cr,1);cairo_stroke(cr);
  PangoLayout *l=pango_cairo_create_layout(cr);
  PangoFontDescription *font=pango_font_description_from_string("Sans Bold 29");
  pango_layout_set_font_description(l,font);pango_font_description_free(font);
  pango_layout_set_text(l,rx_wall_minute,-1);cairo_move_to(cr,38,72);
  cairo_set_source_rgb(cr,1,.95,.90);pango_cairo_show_layout(cr,l);
  GDateTime *now=g_date_time_new_now_local();
  struct tm date={0};
  date.tm_wday=g_date_time_get_day_of_week(now)%7;date.tm_mon=g_date_time_get_month(now)-1;date.tm_mday=g_date_time_get_day_of_month(now);
  char day[64];rx_date_fr(&date,FALSE,day,sizeof day);
  font=pango_font_description_from_string("Sans 10");pango_layout_set_font_description(l,font);pango_font_description_free(font);
  pango_layout_set_text(l,day,-1);cairo_move_to(cr,42,121);pango_cairo_show_layout(cr,l);
  g_date_time_unref(now);g_object_unref(l);
}
static gboolean rx_wall_clock_refresh(gpointer unused) {
  (void)unused;
  gboolean enabled=pref_on("widget-clock",FALSE);
  GDateTime *now=g_date_time_new_now_local();
  char *minute=g_date_time_format(now,"%H:%M");
  if (rx_wall_clock!=enabled || (enabled && strcmp(minute,rx_wall_minute))) {
    if (rx_wall_clock!=enabled) rx_wall_clock_hidden=FALSE;
    rx_wall_clock=enabled;g_strlcpy(rx_wall_minute,minute,sizeof rx_wall_minute);gtk_widget_queue_draw(wall_canvas);
  }
  g_free(minute);g_date_time_unref(now);return G_SOURCE_CONTINUE;
}
/* Only at the left edge of an empty desktop, never in applications. */
static gboolean rx_wall_widgets_edge(GtkWidget *w,GdkEventScroll *e,gpointer u) {
  (void)u;
  static guint32 last;
  static double total;
  static gboolean fired;
  GdkDevice *device=gdk_event_get_source_device((GdkEvent *)e);
  if ((!rx_wall_clock&&!rx_dw_has_cards()) || !device || gdk_device_get_source(device)!=GDK_SOURCE_TOUCHPAD ||
      gtk_get_event_widget((GdkEvent*)e)!=w || e->x>64 ||
      e->direction!=GDK_SCROLL_SMOOTH || e->is_stop || fabs(e->delta_x)<1.4*fabs(e->delta_y)) {
    total=0;fired=FALSE;return FALSE;
  }
  if ((guint32)(e->time-last)>260) {total=0;fired=FALSE;}
  last=e->time;total+=e->delta_x;
  if (!fired && fabs(total)>=1.6) {
    rx_wall_clock_hidden=!rx_wall_clock_hidden;rx_dw_toggle_visibility();gtk_widget_queue_draw(wall_canvas);fired=TRUE;
  }
  return TRUE;
}
static gboolean wallpaper_draw(GtkWidget *w, cairo_t *cr, gpointer unused) {
  (void)unused;
  GtkAllocation a;
  gtk_widget_get_allocation(w, &a);
  cairo_set_source_rgb(cr, .055, .075, .13);
  cairo_paint(cr);
  if (!wall_pix) {
    rx_wall_draw_clock(cr);
    return FALSE;
  }
  double iw = gdk_pixbuf_get_width(wall_pix),
         ih = gdk_pixbuf_get_height(wall_pix), vw = a.width, vh = a.height;
  double rw = 0, rh = 0;
  if (sscanf(wall_ratio, "%lf:%lf", &rw, &rh) == 2 && rh > 0 && rw > 0) {
    double r = rw / rh;
    if (vw / vh > r)
      vw = vh * r;
    else
      vh = vw / r;
  }
  double scale = !strcmp(wall_fit, "contain")  ? fmin(vw / iw, vh / ih)
                 : !strcmp(wall_fit, "center") ? 1
                                               : fmax(vw / iw, vh / ih);
  double sx = scale, sy = scale;
  if (!strcmp(wall_fit, "stretch")) {
    sx = vw / iw;
    sy = vh / ih;
  }
  cairo_save(cr);
  cairo_rectangle(cr, (a.width - vw) / 2, (a.height - vh) / 2, vw, vh);
  cairo_clip(cr);
  cairo_translate(cr, (a.width - iw * sx) / 2, (a.height - ih * sy) / 2);
  cairo_scale(cr, sx, sy);
  gdk_cairo_set_source_pixbuf(cr, wall_pix, 0, 0);
  cairo_pattern_set_filter(cairo_get_source(cr), !strcmp(wall_quality, "fast")
                                                     ? CAIRO_FILTER_FAST
                                                     : CAIRO_FILTER_BEST);
  cairo_paint(cr);
  cairo_restore(cr);
  rx_wall_draw_clock(cr);
  return FALSE;
}
static gboolean wallpaper_refresh(gpointer unused) {
  (void)unused;
  char *p = pref_string("wallpaper", "/usr/share/ruxen/wallpaper.png"),
       *f = pref_string("fit", "cover"), *r = pref_string("ratio", "screen"),
       *q = pref_string("quality", "best");
  gboolean changed = g_strcmp0(p, wall_path) || g_strcmp0(f, wall_fit) ||
                     g_strcmp0(r, wall_ratio) || g_strcmp0(q, wall_quality);
  if (g_strcmp0(p, wall_path)) {
    GdkPixbuf *pix =
        gdk_pixbuf_new_from_file_at_scale(p, 3840, 2160, TRUE, NULL);
    if (pix) {
      g_clear_object(&wall_pix);
      wall_pix = pix;
    } else if (!wall_pix)
      wall_pix =
          gdk_pixbuf_new_from_file("/usr/share/ruxen/wallpaper.png", NULL);
  }
  g_free(wall_path);
  g_free(wall_fit);
  g_free(wall_ratio);
  g_free(wall_quality);
  wall_path = p;
  wall_fit = f;
  wall_ratio = r;
  wall_quality = q;
  if (changed)
    gtk_widget_queue_draw(wall_canvas);
  return TRUE;
}
#include "ruxen-desktop-icons.h"
#include "ruxen-widgets.h"
static GFileMonitor *rx_wall_pref_monitor;
/* Changement de préférences (thème, fond…) : la fenêtre du bureau n'est
   jamais détruite ni recréée — on redessine le fond et on réaffirme la
   fenêtre pour que le fond d'écran reste affiché pendant le changement. */
static void rx_wall_prefs_changed(GFileMonitor *m,GFile *from,GFile *to,GFileMonitorEvent ev,gpointer unused){
  (void)m;(void)from;(void)to;(void)unused;
  if(ev==G_FILE_MONITOR_EVENT_DELETED||ev==G_FILE_MONITOR_EVENT_UNMOUNTED)return;
  wallpaper_refresh(NULL);
  if(wall_canvas)gtk_widget_queue_draw(wall_canvas);
  if(window){
    gtk_widget_show(window);
    GdkWindow *gw=gtk_widget_get_window(window);
    if(gw)gdk_window_lower(gw);
  }
}
static void rx_wall_watch_prefs(void){
  char *path=g_build_filename(g_get_user_config_dir(),"ruxen","desktop.ini",NULL);
  GFile *f=g_file_new_for_path(path);
  rx_wall_pref_monitor=g_file_monitor_file(f,G_FILE_MONITOR_WATCH_MOVES,NULL,NULL);
  if(rx_wall_pref_monitor)g_signal_connect(rx_wall_pref_monitor,"changed",G_CALLBACK(rx_wall_prefs_changed),NULL);
  g_object_unref(f);g_free(path);
}
static void wallpaper(void){
  desktop_build();
  /* Affiche tout de suite la fenêtre du bureau : le fond est peint avant la
     construction des widgets, jamais d'écran gris pendant le démarrage. */
  gtk_widget_show_all(window);
  rx_dw_init();
  rx_wall_watch_prefs();
  rx_wall_clock_refresh(NULL);
  g_timeout_add_seconds(1,rx_wall_clock_refresh,NULL);
  gtk_widget_add_events(desktop_surface,GDK_SCROLL_MASK|GDK_SMOOTH_SCROLL_MASK);
  g_signal_connect(desktop_surface,"scroll-event",G_CALLBACK(rx_wall_widgets_edge),NULL);
#ifdef RX_NOTIFICATIONS
  gtk_widget_add_events(desktop_surface, GDK_SCROLL_MASK | GDK_SMOOTH_SCROLL_MASK);
  g_signal_connect(desktop_surface, "scroll-event", G_CALLBACK(rx_notifications_edge_scroll), GINT_TO_POINTER(1));
#endif
}
#include "ruxen-store.h"

static void shell_screen_changed(GdkScreen *screen,gpointer unused){
  (void)unused;int width=gdk_screen_get_width(screen),height=gdk_screen_get_height(screen);
  if(!strcmp(mode,"--panel")){dock_layout_geometry();}
  else if(!strcmp(mode,"--status")){gtk_widget_set_size_request(status_canvas,width,RX_STATUS_HEIGHT);gtk_window_resize(GTK_WINDOW(window),width,RX_STATUS_HEIGHT);gtk_window_move(GTK_WINDOW(window),0,0);shell_strut(window,0,0,RX_STATUS_HEIGHT,0);}
  else if(!strcmp(mode,"--wallpaper")){gtk_window_resize(GTK_WINDOW(window),width,height);gtk_window_move(GTK_WINDOW(window),0,0);desktop_reload();}
}
