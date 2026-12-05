/* Paramètres : première version visuelle. Aucun style ne sort de la fenêtre. */
static GtkWidget *rx_prefs_icon(const char *icon,int size) {
  GtkWidget *w=gtk_image_new_from_icon_name(icon,GTK_ICON_SIZE_BUTTON);
  gtk_image_set_pixel_size(GTK_IMAGE(w),size);
  return w;
}
static void rx_prefs_class(GtkWidget *w,const char *name) {
  gtk_style_context_add_class(gtk_widget_get_style_context(w),name);
}
static GtkWidget *rx_prefs_display_title(void) {
  GtkWidget *row=box(0,20), *text=box(1,3);
  GtkWidget *icon=rx_prefs_icon("video-display-symbolic",34);
  gtk_widget_set_valign(icon,GTK_ALIGN_START);
  gtk_widget_set_margin_top(icon,5);
  gtk_box_pack_start(GTK_BOX(row),icon,FALSE,FALSE,0);
  gtk_box_pack_start(GTK_BOX(text),label("Affichage","rx-prefs-display-title"),FALSE,FALSE,0);
  gtk_box_pack_start(GTK_BOX(text),label("Gérez vos écrans, la résolution, la luminosité et l’échelle.","rx-prefs-display-subtitle"),FALSE,FALSE,0);
  gtk_box_pack_start(GTK_BOX(row),text,TRUE,TRUE,0);
  gtk_widget_set_margin_start(row,7);gtk_widget_set_margin_bottom(row,9);
  return row;
}
static void rx_prefs_settings_style(void) {
  GtkCssProvider *p=gtk_css_provider_new();
  GError *e=NULL;
  const char *css=
    "#settings-window,#settings-window * {color:#eeeeF3;}"
    "#settings-window {background:#202129;border:1px solid #44454e;border-radius:13px;}"
    "#settings-window headerbar {background:#191a20;min-height:50px;border-bottom:1px solid #252631;padding:0 18px 0 23px;box-shadow:none;}"
    "#settings-window headerbar .window-title {font-size:20px;font-weight:700;}"
    "#settings-window headerbar .rx-wcontrols button {background:none;border:0;box-shadow:none;margin:0;padding:4px 7px;min-height:24px;min-width:24px;}"
    "#settings-window headerbar .rx-wcontrols button.rx-close {background:#ab5b14;border-radius:9px;min-width:20px;min-height:20px;padding:3px;}"
    "#settings-window headerbar .rx-wcontrols button.rx-close:hover {background:#d77d21;}"
    "#settings-window .rx-prefs-rail,#settings-window .rx-prefs-rail scrolledwindow,#settings-window .rx-prefs-rail viewport,#settings-window .rx-prefs-rail .rail {background:#1b1c23;}"
    "#settings-window .rx-prefs-rail {border-right:1px solid #2e3039;}"
    "#settings-window .settings-search {background:#2b2c34;border:1px solid #4d4e57;border-radius:9px;min-height:39px;padding:0 10px;margin:0;box-shadow:none;}"
    "#settings-window .settings-search placeholder,#settings-window .settings-search image {color:#bbbcc7;}"
    "#settings-window .rx-prefs-rail .rail {padding:0 12px;}"
    "#settings-window .rx-prefs-rail .rail-group {color:#ededf0;font-weight:700;font-size:15px;padding:7px 10px 0;}"
    "#settings-window .rx-prefs-rail .nav-button {border:1px solid transparent;border-radius:8px;min-height:33px;padding:0 18px;background:none;color:#eeeef3;}"
    "#settings-window .rx-prefs-rail .nav-button:hover {background:#303039;}"
    "#settings-window .rx-prefs-rail .nav-button.active {background:linear-gradient(to right,#72502b,#674323);border:1px solid #886539;color:#fff4e8;}"
    "#settings-window .rx-prefs-rail .nav-button label {color:#eeeef3;font-size:14px;}"
    "#settings-window .settings-body,#settings-window .page-scroll,#settings-window .page-scroll viewport {background:#202129;}"
    "#settings-window .settings-body {padding:21px 30px 24px;}"
    "#settings-window .settings-body .card,#settings-window .settings-body .group {background:#24252d;border-color:#393b45;}"
    "#settings-window .settings-body .group-row {border-color:#393b45;}"
    "#settings-window .settings-body .muted,#settings-window .rx-prefs-muted {color:#babac4;}"
    "#settings-window .rx-prefs-display-title {font-size:28px;font-weight:800;}"
    "#settings-window .rx-prefs-display-subtitle {font-size:15px;}"
    "#settings-window .rx-prefs-section {font-size:17px;font-weight:700;}"
    "#settings-window .rx-prefs-map {background:#1f2028;border-radius:10px;}#settings-window frame.rx-prefs-map > border {border:1px solid #383a44;border-radius:10px;}"
    "#settings-window .rx-prefs-map button,#settings-window .rx-prefs-display-row combobox button {background:#2e2f38;color:#f5f4f8;border:1px solid #50515c;border-radius:8px;min-height:28px;padding:0 10px;box-shadow:none;text-shadow:none;}"
    "#settings-window .rx-prefs-display-row combobox button:disabled {background:#2a2b33;opacity:.66;}"
    "#settings-window .rx-prefs-display-row {border-bottom:1px solid #3b3b44;min-height:47px;}"
    "#settings-window .rx-prefs-display-row label {font-size:15px;}"
    "#settings-window .rx-prefs-display-row label.rx-prefs-muted {font-size:12px;}"
    "#settings-window .rx-prefs-display-row scale trough {background:#494a55;border:0;border-radius:8px;min-height:6px;}"
    "#settings-window .rx-prefs-display-row scale highlight {background:#eea54b;border:0;border-radius:8px;}"
    "#settings-window .rx-prefs-display-row scale slider {background:#faf9f7;border:0;min-height:16px;min-width:16px;}"
    "#settings-window .rx-prefs-display-row switch {border-radius:16px;}"
    "#settings-window .rx-prefs-display-row switch:disabled {opacity:.55;}"
    "#settings-window .rx-prefs-separator {background:#3e3f48;min-height:1px;}"
    /* Boutons d'action des pages (ex. « Vérifier les mises à jour ») : en
       sombre, fond sombre bordé et texte clair (lisible sur #202129) ; en
       clair, blanc à texte sombre comme le reste du thème clair. */
    "#settings-window .settings-body button {background:#2e2f38;color:#f5f4f8;border:1px solid #50515c;border-radius:8px;box-shadow:none;text-shadow:none;padding:7px 12px;}"
    "#settings-window .settings-body button:hover {background:#383a45;border-color:#5d5f6b;}"
    "#settings-window.rx-ref-light .settings-body button {background:#fff;color:#1d1f27;border:1px solid #e0ddd4;}"
    "#settings-window.rx-ref-light .settings-body button:hover {background:#f4f2ed;}";
  if(gtk_css_provider_load_from_data(p,css,-1,&e))
    gtk_style_context_add_provider_for_screen(gdk_screen_get_default(),GTK_STYLE_PROVIDER(p),GTK_STYLE_PROVIDER_PRIORITY_APPLICATION+16);
  else {g_warning("Paramètres : %s",e->message);g_clear_error(&e);}
  g_object_unref(p);
}
