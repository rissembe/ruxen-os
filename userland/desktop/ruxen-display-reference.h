/* Page Affichage : affichage fidèle aux écrans réellement détectés. */
static GtkWidget *rx_screen_map,*rx_screen_select,*rx_screen_rates,*rx_screen_apply;
static gboolean rx_screen_loading;
static int rx_selected_screen;
static void rx_screen_fill(void);
static gboolean rx_screen_rect(int screen,int w,int h,double *x,double *y,double *dw,double *dh) {
  GdkDisplay *d=gdk_display_get_default();
  GdkRectangle area={0}, bounds={0};
  int count=gdk_display_get_n_monitors(d);
  if(screen>=count || screen<0)return FALSE;
  for(int i=0;i<count;i++){
    gdk_monitor_get_geometry(gdk_display_get_monitor(d,i),&area);
    if(i==0)bounds=area;else gdk_rectangle_union(&bounds,&area,&bounds);
  }
  gdk_monitor_get_geometry(gdk_display_get_monitor(d,screen),&area);
  double fit=MIN(MIN(w*.60,400)/MAX(1,bounds.width),108./MAX(1,bounds.height));
  if(count==1)fit=MIN(fit,180./MAX(1,bounds.width));
  *dw=MAX(10,area.width*fit-6);*dh=MAX(10,area.height*fit-3);
  *x=(w-bounds.width*fit)/2+(area.x-bounds.x)*fit;
  *y=(h-bounds.height*fit)/2+(area.y-bounds.y)*fit;
  return TRUE;
}
static void rx_display_shape(cairo_t *cr,double x,double y,double w,double h) {
  const double r=10;
  cairo_new_sub_path(cr);
  cairo_arc(cr,x+w-r,y+r,r,-G_PI/2,0);cairo_arc(cr,x+w-r,y+h-r,r,0,G_PI/2);
  cairo_arc(cr,x+r,y+h-r,r,G_PI/2,G_PI);cairo_arc(cr,x+r,y+r,r,G_PI,3*G_PI/2);cairo_close_path(cr);
}
static gboolean rx_screen_draw(GtkWidget *w,cairo_t *cr,gpointer u) {
  (void)u;
  int width=gtk_widget_get_allocated_width(w),height=gtk_widget_get_allocated_height(w);
  int count=gdk_display_get_n_monitors(gdk_display_get_default());
  for(int i=0;i<count;i++){
    double x,y,dw,dh;
    if(!rx_screen_rect(i,width,height,&x,&y,&dw,&dh))continue;
    gboolean active=i==rx_selected_screen;
    rx_display_shape(cr,x,y,dw,dh);
    if(active)cairo_set_source_rgb(cr,.28,.19,.115);else cairo_set_source_rgb(cr,.15,.15,.186);
    cairo_fill_preserve(cr);cairo_set_line_width(cr,active?2.5:1.5);
    if(active)cairo_set_source_rgb(cr,.93,.62,.27);else cairo_set_source_rgb(cr,.33,.33,.38);
    cairo_stroke(cr);
    cairo_set_source_rgb(cr,1,.97,.94);
    cairo_select_font_face(cr,"Sans",CAIRO_FONT_SLANT_NORMAL,CAIRO_FONT_WEIGHT_NORMAL);
    cairo_set_font_size(cr,25);char number[12];g_snprintf(number,sizeof number,"%d",i+1);
    cairo_text_extents_t ext;cairo_text_extents(cr,number,&ext);
    cairo_move_to(cr,x+(dw-ext.width)/2-ext.x_bearing,y+(dh-ext.height)/2-ext.y_bearing);
    cairo_show_text(cr,number);
  }
  return FALSE;
}
static gboolean rx_screen_press(GtkWidget *w,GdkEventButton *e,gpointer u) {
  (void)u;
  if(e->button!=1)return FALSE;
  for(int i=0;i<gdk_display_get_n_monitors(gdk_display_get_default());i++){
    double x,y,dw,dh;
    if(rx_screen_rect(i,gtk_widget_get_allocated_width(w),gtk_widget_get_allocated_height(w),&x,&y,&dw,&dh) &&
      e->x>=x&&e->y>=y&&e->x<=x+dw&&e->y<=y+dh) {
      gtk_combo_box_set_active(GTK_COMBO_BOX(rx_screen_select),i);return TRUE;
    }
  }
  return FALSE;
}
static gboolean rx_screen_badge_close(gpointer widget) {
  gtk_widget_destroy(GTK_WIDGET(widget));
  return G_SOURCE_REMOVE;
}
static void rx_screen_identify(GtkButton *b,gpointer unused) {
  (void)b;(void)unused;
  GdkDisplay *d=gdk_display_get_default();
  for(int i=0;i<gdk_display_get_n_monitors(d);i++){
    GdkRectangle area;gdk_monitor_get_workarea(gdk_display_get_monitor(d,i),&area);
    GtkWidget *badge=gtk_window_new(GTK_WINDOW_POPUP);
    gtk_window_set_title(GTK_WINDOW(badge),"Identification de l’écran");
    gtk_window_set_default_size(GTK_WINDOW(badge),110,75);
    gtk_window_set_accept_focus(GTK_WINDOW(badge),FALSE);
    gtk_window_set_keep_above(GTK_WINDOW(badge),TRUE);
    gtk_window_move(GTK_WINDOW(badge),area.x+(area.width-110)/2,area.y+24);
    char *name=g_strdup_printf("Écran %d",i+1);GtkWidget *num=gtk_label_new(name);g_free(name);
    gtk_container_add(GTK_CONTAINER(badge),num);
    gtk_widget_show_all(badge);
    g_timeout_add_seconds_full(G_PRIORITY_DEFAULT,2,rx_screen_badge_close,g_object_ref(badge),g_object_unref);
  }
}
static GdkMonitor *rx_screen_active(void) {
  GdkDisplay *d=gdk_display_get_default();
  return rx_selected_screen>=0 && rx_selected_screen<gdk_display_get_n_monitors(d)?gdk_display_get_monitor(d,rx_selected_screen):NULL;
}
static gboolean rx_screen_can_apply(void) {
  /* The existing changer targets the main output only. Never redirect it from a secondary screen. */
  return gdk_display_get_n_monitors(gdk_display_get_default())==1;
}
static void rx_screen_mode_edited(GtkComboBox *b,gpointer u) {
  (void)u;if(rx_screen_loading)return;
  gboolean ok;char *current=display_run("current",NULL,&ok);
  const char *id=gtk_combo_box_get_active_id(b);
  gtk_widget_set_visible(rx_screen_apply,ok&&id&&strcmp(id,current)&&rx_screen_can_apply());
  g_free(current);
}
static void rx_screen_changed(GtkComboBox *b,gpointer u) {
  (void)u;rx_selected_screen=gtk_combo_box_get_active(b);
  gtk_widget_queue_draw(rx_screen_map);rx_screen_fill();
}
static void rx_screen_fill(void) {
  if(!rx_screen_select || !display_list)return;
  rx_screen_loading=TRUE;
  gtk_combo_box_text_remove_all(GTK_COMBO_BOX_TEXT(display_list));
  gtk_combo_box_text_remove_all(GTK_COMBO_BOX_TEXT(rx_screen_rates));
  GdkMonitor *m=rx_screen_active();
  gboolean ok=FALSE;
  char *cur=rx_screen_can_apply()?display_run("current",NULL,&ok):NULL;
  GdkRectangle rect={0};if(m)gdk_monitor_get_geometry(m,&rect);
  if(!ok||!cur||!strchr(cur,'x')) {
    g_free(cur);cur=g_strdup_printf("%dx%d",rect.width,rect.height);
  }
  int x=rect.width,y=rect.height;
  sscanf(cur,"%dx%d",&x,&y);
  char *title=m?g_strdup_printf("%d × %d (actuelle)",x,y):g_strdup("Indisponible");
  gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(display_list),cur,title);g_free(title);
  gboolean other=FALSE;
  if(ok&&rx_screen_can_apply()){
    GHashTable *modes=display_driver_modes();
    GList *keys=g_hash_table_get_keys(modes);
    keys=g_list_sort(keys,(GCompareFunc)g_strcmp0);
    for(GList *l=keys;l;l=l->next)if(strcmp(l->data,cur)){
      int w,h;if(sscanf(l->data,"%dx%d",&w,&h)!=2)continue;
      char *s=g_strdup_printf("%d × %d",w,h);
      gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(display_list),l->data,s);g_free(s);other=TRUE;
    }
    g_list_free(keys);g_hash_table_unref(modes);
  }
  gtk_combo_box_set_active(GTK_COMBO_BOX(display_list),0);
  gtk_widget_set_sensitive(display_list,other);
  int mhz=m?gdk_monitor_get_refresh_rate(m):0;
  double hz=mhz/1000.;
  char *rate=mhz<=0?g_strdup("Indisponible"):fabs(hz-round(hz))<.015?g_strdup_printf("%.0f Hz",hz):g_strdup_printf("%.2f Hz",hz);
  gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(rx_screen_rates),rate);g_free(rate);
  gtk_combo_box_set_active(GTK_COMBO_BOX(rx_screen_rates),0);
  gtk_widget_set_sensitive(rx_screen_rates,FALSE);
  if(display_status&&gtk_widget_get_visible(display_status))gtk_widget_hide(display_status);
  gtk_widget_hide(rx_screen_apply);
  rx_screen_loading=FALSE;g_free(cur);
}
static GtkWidget *rx_screen_row(const char *name,const char *sub,const char *icon,GtkWidget *control,gboolean wide) {
  GtkWidget *row=box(0,13),*words=box(1,4);
  rx_prefs_class(row,"rx-prefs-display-row");
  if(icon)gtk_box_pack_start(GTK_BOX(row),rx_prefs_icon(icon,26),FALSE,FALSE,0);
  gtk_box_pack_start(GTK_BOX(words),label(name,NULL),FALSE,FALSE,0);
  if(sub)gtk_box_pack_start(GTK_BOX(words),label(sub,"rx-prefs-muted"),FALSE,FALSE,0);
  gtk_widget_set_valign(words,GTK_ALIGN_CENTER);
  gtk_box_pack_start(GTK_BOX(row),words,TRUE,TRUE,0);
  gtk_widget_set_valign(control,GTK_ALIGN_CENTER);
  if(wide)gtk_widget_set_size_request(control,315,-1);
  gtk_box_pack_end(GTK_BOX(row),control,FALSE,FALSE,0);
  return row;
}
static void rx_screen_release(GtkWidget *w,gpointer u) {
  (void)w;(void)u;
  display_status=NULL;display_list=NULL;
  rx_screen_select=NULL;rx_screen_rates=NULL;rx_screen_apply=NULL;rx_screen_map=NULL;
  display_ref_refresh=NULL;
  if(display_previous)display_revert();
}
static void rx_screen_apply_clicked(GtkButton *b,gpointer u) {
  if(!rx_screen_can_apply())return;
  display_apply_mode(b,u);
  if(display_status&&*gtk_label_get_text(GTK_LABEL(display_status)))gtk_widget_show(display_status);
}
static int rx_screen_brightness_pct(void) {
  const char *base="/sys/class/backlight";
  GDir *dir=g_dir_open(base,0,NULL);if(!dir)return -1;
  int pct=-1;const char *entry;
  while((entry=g_dir_read_name(dir))){
    char *item=g_build_filename(base,entry,NULL);
    char *cur=rx_power_field(item,"actual_brightness"),*max=rx_power_field(item,"max_brightness");
    int n=cur?atoi(cur):-1,m=max?atoi(max):0;
    g_free(item);g_free(cur);g_free(max);
    if(n>=0 && m>0 && n<=m){pct=lround(n*100./m);break;}
  }
  g_dir_close(dir);return pct;
}
static void rx_screen_page(GtkWidget *parent) {
  GtkWidget *line=gtk_separator_new(GTK_ORIENTATION_HORIZONTAL);rx_prefs_class(line,"rx-prefs-separator");
  gtk_box_pack_start(GTK_BOX(parent),line,FALSE,FALSE,0);
  GtkWidget *body=box(1,0),*section=label("Disposition des écrans","rx-prefs-section");
  gtk_widget_set_margin_start(body,4);gtk_widget_set_margin_end(body,4);
  gtk_widget_set_margin_bottom(section,10);
  gtk_box_pack_start(GTK_BOX(body),section,FALSE,FALSE,0);
  GtkWidget *frame=gtk_frame_new(NULL);rx_prefs_class(frame,"rx-prefs-map");
  gtk_frame_set_shadow_type(GTK_FRAME(frame),GTK_SHADOW_IN);
  GtkWidget *overlay=gtk_overlay_new();gtk_container_add(GTK_CONTAINER(frame),overlay);
  gtk_widget_set_size_request(overlay,-1,150);
  rx_screen_map=gtk_drawing_area_new();gtk_container_add(GTK_CONTAINER(overlay),rx_screen_map);
  gtk_widget_add_events(rx_screen_map,GDK_BUTTON_PRESS_MASK);
  g_signal_connect(rx_screen_map,"draw",G_CALLBACK(rx_screen_draw),NULL);
  g_signal_connect(rx_screen_map,"button-press-event",G_CALLBACK(rx_screen_press),NULL);
  GtkWidget *identify=gtk_button_new_with_label("Identifier");
  gtk_button_set_image(GTK_BUTTON(identify),rx_prefs_icon("find-location-symbolic",16));
  gtk_button_set_always_show_image(GTK_BUTTON(identify),TRUE);
  gtk_widget_set_halign(identify,GTK_ALIGN_END);gtk_widget_set_valign(identify,GTK_ALIGN_END);
  gtk_widget_set_margin_end(identify,16);gtk_widget_set_margin_bottom(identify,18);
  g_signal_connect(identify,"clicked",G_CALLBACK(rx_screen_identify),NULL);
  gtk_overlay_add_overlay(GTK_OVERLAY(overlay),identify);
  gtk_widget_set_margin_bottom(frame,10);gtk_box_pack_start(GTK_BOX(body),frame,FALSE,FALSE,0);
  rx_screen_select=gtk_combo_box_text_new();
  GdkDisplay *d=gdk_display_get_default();
  GdkMonitor *primary=gdk_display_get_primary_monitor(d);
  rx_selected_screen=0;
  for(int i=0;i<gdk_display_get_n_monitors(d);i++){
    gboolean main=gdk_display_get_monitor(d,i)==primary;
    char *name=g_strdup_printf("Écran %d%s",i+1,main?" (principal)":"");
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(rx_screen_select),name);g_free(name);
    if(main)rx_selected_screen=i;
  }
  gtk_combo_box_set_active(GTK_COMBO_BOX(rx_screen_select),rx_selected_screen);
  display_list=gtk_combo_box_text_new();rx_screen_rates=gtk_combo_box_text_new();
  gtk_box_pack_start(GTK_BOX(body),rx_screen_row("Écran",NULL,NULL,rx_screen_select,TRUE),FALSE,FALSE,0);
  gtk_box_pack_start(GTK_BOX(body),rx_screen_row("Résolution",NULL,NULL,display_list,TRUE),FALSE,FALSE,0);
  gtk_box_pack_start(GTK_BOX(body),rx_screen_row("Fréquence de rafraîchissement",NULL,NULL,rx_screen_rates,TRUE),FALSE,FALSE,0);
  GtkWidget *scale=choice("ui-scale","1",(const char *[]){"1","1.25","1.5","1.75","2"},
      (const char *[]){"100 %","125 %","150 %","175 %","200 %"},5);
  gtk_widget_set_tooltip_text(scale,"Ce réglage prend effet à la prochaine connexion.");
  gtk_box_pack_start(GTK_BOX(body),rx_screen_row("Échelle d’affichage",NULL,NULL,scale,TRUE),FALSE,FALSE,0);
  GtkWidget *light=box(0,14),*range=gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL,0,100,1);
  gtk_scale_set_draw_value(GTK_SCALE(range),FALSE);
  gtk_widget_set_size_request(range,260,-1);
  int pct=rx_screen_brightness_pct();gtk_range_set_value(GTK_RANGE(range),MAX(0,pct));
  gtk_widget_set_sensitive(range,FALSE);
  char *value=pct>=0?g_strdup_printf("%d %%",pct):g_strdup("Non détectée");
  gtk_box_pack_start(GTK_BOX(light),range,TRUE,TRUE,0);gtk_box_pack_end(GTK_BOX(light),label(value,"rx-prefs-muted"),FALSE,FALSE,0);g_free(value);
  gtk_box_pack_start(GTK_BOX(body),rx_screen_row("Luminosité",NULL,"display-brightness-symbolic",light,TRUE),FALSE,FALSE,0);
  GtkWidget *night=gtk_switch_new();gtk_widget_set_sensitive(night,FALSE);
  const char *night_note="Non disponible dans cette session.";
  gtk_box_pack_start(GTK_BOX(body),rx_screen_row("Éclairage nocturne",night_note,"weather-clear-night-symbolic",night,FALSE),FALSE,FALSE,0);
  display_status=label("","rx-prefs-muted");gtk_widget_set_no_show_all(display_status,TRUE);
  gtk_box_pack_start(GTK_BOX(body),display_status,FALSE,FALSE,0);
  rx_screen_apply=button("Appliquer",NULL);gtk_widget_set_no_show_all(rx_screen_apply,TRUE);
  gtk_widget_set_halign(rx_screen_apply,GTK_ALIGN_END);gtk_box_pack_start(GTK_BOX(body),rx_screen_apply,FALSE,FALSE,0);
  g_signal_connect(rx_screen_select,"changed",G_CALLBACK(rx_screen_changed),NULL);
  g_signal_connect(display_list,"changed",G_CALLBACK(rx_screen_mode_edited),NULL);
  g_signal_connect(rx_screen_apply,"clicked",G_CALLBACK(rx_screen_apply_clicked),NULL);
  g_signal_connect(body,"destroy",G_CALLBACK(rx_screen_release),NULL);
  gtk_box_pack_start(GTK_BOX(parent),body,FALSE,FALSE,0);
  display_ref_refresh=rx_screen_fill;
  rx_screen_fill();
}
