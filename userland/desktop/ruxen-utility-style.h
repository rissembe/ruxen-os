/* Shared GTK tokens, scoped to native utility windows only. */
static void rx_utility_class(GtkWidget *widget,const char *name) {
  gtk_style_context_add_class(gtk_widget_get_style_context(widget),name);
}
static void rx_utility_mode(GtkWidget *w,const char *mode) {
  GtkStyleContext *c=gtk_widget_get_style_context(w);
  gtk_style_context_remove_class(c,"rx-util-light");gtk_style_context_remove_class(c,"rx-util-dark");
  rx_utility_class(w,!strcmp(mode,"sombre")?"rx-util-dark":"rx-util-light");
}
static gboolean rx_utility_watch(gpointer widget) {
  char *mode=pref_string("theme-mode","clair");rx_utility_mode(GTK_WIDGET(widget),mode);g_free(mode);return G_SOURCE_CONTINUE;
}
static void rx_utility_unwatch(GtkWidget *widget,gpointer data) {(void)widget;g_source_remove(GPOINTER_TO_UINT(data));}
static void rx_utility_style(GtkWidget *w) {
  static gboolean installed;
  if(!installed){
    const char *css=
     "@define-color rx_du_bg #131720; @define-color rx_du_rail #151923; @define-color rx_du_panel #20252f;"
     "@define-color rx_du_ink #f3f5fa; @define-color rx_du_muted #b2bbcb; @define-color rx_du_line #353c48;"
     "@define-color rx_lu_bg #f5f3ed; @define-color rx_lu_rail #ebe8de; @define-color rx_lu_panel #fffcf6;"
     "@define-color rx_lu_ink #262521; @define-color rx_lu_muted #5d5a55; @define-color rx_lu_line #d3ccbd;"
     ".rx-utility headerbar {min-height:51px;box-shadow:none;padding:0 17px;border-radius:12px 12px 0 0;}"
     ".rx-utility headerbar .window-title {font-size:20px;font-weight:700;}"
     ".rx-utility .rx-util-title {font-size:25px;font-weight:800;}"
     ".rx-utility .rx-util-accent {background:#d79542;color:#261a0f;border:1px solid #ca8736;}"
     ".rx-utility .rx-util-accent label {color:#261a0f;}"
     ".rx-utility .rx-util-accent:hover {background:#edb369;}"
     ".rx-utility .rx-util-rail,.rx-utility .rx-util-side {padding:13px;border-width:1px;border-style:solid;border-radius:0;}"
     ".rx-utility .rx-util-content {padding:16px;}"
     ".rx-utility button {background:none;border:1px solid transparent;border-radius:7px;box-shadow:none;text-shadow:none;padding:5px 8px;}"
     ".rx-utility button.rx-util-accent {border:1px solid #ca8736;background:#d79542;color:#261a0f;}"
     ".rx-utility .rx-util-panel {border:1px solid;border-radius:9px;padding:8px;}"
     ".rx-utility .rx-util-nav {padding:8px 10px;}"
     ".rx-utility .rx-util-selected {background:rgba(208,141,56,.27);border-color:#b27d3d;}"
     ".rx-utility.rx-util-dark,.rx-utility.rx-util-dark .rx-util-content,.rx-utility.rx-util-dark viewport,.rx-utility.rx-util-dark treeview,.rx-utility.rx-util-dark list {background:@rx_du_bg;color:@rx_du_ink;}"
     ".rx-utility.rx-util-dark *, .rx-utility.rx-util-dark label {color:@rx_du_ink;}"
     ".rx-utility.rx-util-dark headerbar,.rx-utility.rx-util-dark .rx-util-rail,.rx-utility.rx-util-dark .rx-util-side {background:@rx_du_rail;border-color:@rx_du_line;}"
     ".rx-utility.rx-util-dark .rx-util-panel,.rx-utility.rx-util-dark entry,.rx-utility.rx-util-dark textview,.rx-utility.rx-util-dark textview text {background:@rx_du_panel;border-color:@rx_du_line;}"
     ".rx-utility.rx-util-dark .rx-util-muted {color:@rx_du_muted;}"
     ".rx-utility.rx-util-dark button:hover {background:#333b48;}"
     ".rx-utility.rx-util-dark separator {background:@rx_du_line;}"
     ".rx-utility.rx-util-light,.rx-utility.rx-util-light .rx-util-content,.rx-utility.rx-util-light viewport,.rx-utility.rx-util-light treeview,.rx-utility.rx-util-light list {background:@rx_lu_bg;color:@rx_lu_ink;}"
     ".rx-utility.rx-util-light *, .rx-utility.rx-util-light label {color:@rx_lu_ink;}"
     ".rx-utility.rx-util-light headerbar,.rx-utility.rx-util-light .rx-util-rail,.rx-utility.rx-util-light .rx-util-side {background:@rx_lu_rail;border-color:@rx_lu_line;}"
     ".rx-utility.rx-util-light .rx-util-panel,.rx-utility.rx-util-light entry,.rx-utility.rx-util-light textview,.rx-utility.rx-util-light textview text {background:@rx_lu_panel;border-color:@rx_lu_line;}"
     ".rx-utility.rx-util-light .rx-util-muted {color:@rx_lu_muted;}"
     ".rx-utility.rx-util-light button:hover {background:#e2d9c8;}"
     ".rx-utility.rx-util-light separator {background:@rx_lu_line;}"
     ".rx-utility.rx-util-dark .rx-util-accent label,.rx-utility.rx-util-light .rx-util-accent label {color:#21170d;}"
     ".rx-utility .rx-clock-time,.rx-utility .rx-clock-alarm-time {font-size:32px;font-weight:700;}"
     ".rx-utility .rx-clock-rail-active {background:rgba(211,148,65,.27);}"
     ".rx-utility .rx-calc-expression {font-size:19px;}"
     ".rx-utility .rx-calc-result {font-size:53px;font-weight:800;}"
     ".rx-utility .rx-calc-key {font-size:20px;min-height:42px;}"
     ".rx-utility .rx-calc-result-row {font-size:19px;font-weight:700;}"
     ".rx-utility .rx-calc-main {min-height:50px;}"
     ".rx-utility button.rx-calc-main label {font-size:24px;font-weight:600;}"
     ".rx-utility.rx-util-dark button.rx-util-accent,.rx-utility.rx-util-light button.rx-util-accent {background:#d79542;border-color:#b67632;}"
     ".rx-utility.rx-util-dark calendar,.rx-utility.rx-util-dark calendar.header {background:#20252f;color:#f3f5fa;border-color:#3a424c;}"
     ".rx-utility.rx-util-dark calendar:indeterminate {color:#707e8f;}"
     ".rx-utility calendar:selected {background:#ce9247;color:#20160b;}"
     ".rx-utility .rx-clock-world-time {font-size:24px;font-weight:600;}"
     ".rx-utility .rx-clock-side-title {font-size:19px;font-weight:700;}";
    GtkCssProvider *p=gtk_css_provider_new();GError *error=NULL;
    if(gtk_css_provider_load_from_data(p,css,-1,&error)) {
      gtk_style_context_add_provider_for_screen(gdk_screen_get_default(),GTK_STYLE_PROVIDER(p),GTK_STYLE_PROVIDER_PRIORITY_APPLICATION+17);installed=TRUE;
    }else{g_warning("Thème des utilitaires : %s",error->message);g_clear_error(&error);}
    g_object_unref(p);
  }
  rx_utility_class(w,"rx-utility");
  rx_utility_watch(w);
  guint id=g_timeout_add_seconds(2,rx_utility_watch,w);
  g_signal_connect(w,"destroy",G_CALLBACK(rx_utility_unwatch),GUINT_TO_POINTER(id));
}
static void rx_utility_appearance(GtkButton *b,gpointer unused) {
  (void)unused;
  GtkWidget *w=gtk_widget_get_toplevel(GTK_WIDGET(b));
  GtkWidget *d=gtk_dialog_new_with_buttons("Apparence",GTK_WINDOW(w),GTK_DIALOG_MODAL|GTK_DIALOG_DESTROY_WITH_PARENT,
      "Annuler",GTK_RESPONSE_CANCEL,"Clair",1,"Sombre",2,NULL);
  GtkWidget *body=gtk_dialog_get_content_area(GTK_DIALOG(d));gtk_container_set_border_width(GTK_CONTAINER(body),14);
  gtk_box_pack_start(GTK_BOX(body),label("L’apparence est partagée entre les utilitaires Ruxen.",NULL),FALSE,FALSE,0);
  gtk_widget_show_all(d);
  int response=gtk_dialog_run(GTK_DIALOG(d));
  if(response==1||response==2){pref_set("theme-mode",response==2?"sombre":"clair");rx_utility_watch(w);}
  gtk_widget_destroy(d);
}
/* Light counterparts for the previously refactored desktop windows. */
static gboolean rx_existing_light_tick(gpointer widget) {
  GtkStyleContext *c=gtk_widget_get_style_context(GTK_WIDGET(widget));
  char *mode=pref_string("theme-mode","clair");
  if(!strcmp(mode,"clair"))gtk_style_context_add_class(c,"rx-ref-light");
  else gtk_style_context_remove_class(c,"rx-ref-light");
  g_free(mode);return G_SOURCE_CONTINUE;
}
static void rx_existing_light(GtkWidget *w) {
  static gboolean installed;
  if(!installed) {
    GtkCssProvider *p=gtk_css_provider_new();GError *e=NULL;
    const char *css=
     ".rx-ref-light,.rx-ref-light * {color:#302a23;}"
     "#settings-window.rx-ref-light,#settings-window.rx-ref-light .settings-body,#settings-window.rx-ref-light .page-scroll,#settings-window.rx-ref-light .page-scroll viewport {background:#faf7ef;color:#302a23;}"
     "#settings-window.rx-ref-light .rx-prefs-rail,#settings-window.rx-ref-light .rx-prefs-rail .rail,#settings-window.rx-ref-light .rx-prefs-rail viewport,#settings-window.rx-ref-light headerbar {background:#eee9dc;border-color:#d7cebe;}"
     "#settings-window.rx-ref-light .rx-prefs-rail .nav-button label,#settings-window.rx-ref-light .rx-prefs-rail .rail-group {color:#302a23;}"
     "#settings-window.rx-ref-light .rx-prefs-rail .nav-button.active {background:#ead3a5;color:#302a23;border-color:#ba995c;}"
     "#settings-window.rx-ref-light .settings-search,#settings-window.rx-ref-light .rx-prefs-display-row combobox button,#settings-window.rx-ref-light .rx-prefs-map button {background:#f9f5e9;color:#302a23;border-color:#cfc4b0;}"
     "#settings-window.rx-ref-light .settings-search placeholder,#settings-window.rx-ref-light .settings-search image,#settings-window.rx-ref-light .settings-body .muted,#settings-window.rx-ref-light .rx-prefs-muted {color:#6a6053;}"
     "#settings-window.rx-ref-light .settings-body .card,#settings-window.rx-ref-light .settings-body .group,#settings-window.rx-ref-light .rx-prefs-map {background:#f0ebdd;border-color:#d7cebe;}"
     "#settings-window.rx-ref-light .rx-prefs-display-row,#settings-window.rx-ref-light frame.rx-prefs-map > border {border-color:#d7cebe;}"
     "#settings-window.rx-ref-light .rx-prefs-separator {background:#d7cebe;}"
     "#rux-package-window.rx-ref-light,#rux-package-window.rx-ref-light .ruxi-body {background:#f9f6ec;color:#302a23;}"
     "#rux-package-window.rx-ref-light headerbar,#rux-package-window.rx-ref-light .ruxi-rail,#rux-package-window.rx-ref-light .ruxi-card {background:#ece8dd;border-color:#d6cdbd;}"
     "#rux-package-window.rx-ref-light .ruxi-muted,#rux-package-window.rx-ref-light .ruxi-step label {color:#5d574d;}"
     "#rux-package-window.rx-ref-light .ruxi-step-active label,#rux-package-window.rx-ref-light .ruxi-step-active image {color:white;}"
     "#rux-package-window.rx-ref-light button.ruxi-action {background:#e7e0d2;border-color:#cbbfac;color:#302a23;}"
     "#rux-package-window.rx-ref-light .ruxi-app-icon {background:#d4dfef;}";
    if(gtk_css_provider_load_from_data(p,css,-1,&e)){
      gtk_style_context_add_provider_for_screen(gdk_screen_get_default(),GTK_STYLE_PROVIDER(p),GTK_STYLE_PROVIDER_PRIORITY_APPLICATION+18);
      installed=TRUE;
    }else{g_warning("Mode clair du bureau : %s",e->message);g_clear_error(&e);}
    g_object_unref(p);
  }
  rx_existing_light_tick(w);
  guint id=g_timeout_add_seconds(2,rx_existing_light_tick,w);
  g_signal_connect(w,"destroy",G_CALLBACK(rx_utility_unwatch),GUINT_TO_POINTER(id));
}
