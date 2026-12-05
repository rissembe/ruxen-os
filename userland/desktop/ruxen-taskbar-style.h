#ifndef RUXEN_TASKBAR_STYLE_H
#define RUXEN_TASKBAR_STYLE_H
/* Une ligne sobre sous le bureau ; les commandes principales restent en haut. */
static void dock_install_rail_style(void) {
  GtkCssProvider *p = gtk_css_provider_new();
  GError *error = NULL;
  static const char *css =
    "#rx-taskbar-rail {background-image:linear-gradient(to bottom,rgba(21,27,37,.97),rgba(8,11,15,.98));"
    "border:0;border-radius:5px; color:#e7edf9;}"
    "#rx-taskbar-rail button.rail-launcher,#rx-taskbar-rail button.rail-options {"
    "background-image:none;background-color:transparent;border:1px solid transparent;"
    "border-radius:5px;min-height:17px;min-width:17px;padding:0 2px;color:#cadcf6;box-shadow:none;outline:none;}"
    "#rx-taskbar-rail button.rail-launcher:hover,#rx-taskbar-rail button.rail-options:hover {"
    "background-color:transparent;border-color:transparent;color:#ffcb88;}"
    "#rx-taskbar-rail button.rail-app {background-image:none;background-color:transparent;"
    "border:1px solid transparent;border-radius:4px;min-height:17px;min-width:21px;padding:0 3px;box-shadow:none;outline:none;}"
    "#rx-taskbar-rail button.rail-app:hover {background-color:rgba(150,178,231,.12);"
    "border-color:rgba(150,178,231,.22);}"
    "#rx-taskbar-rail button.rail-running {background-color:transparent;}"
    "#rx-taskbar-rail button.rail-active {background-color:transparent;border-color:transparent;}"
    "#rx-taskbar-rail button.rail-insert-before {border-left:2px solid #8dbcff;}"
    "#rx-taskbar-rail button.rail-insert-after {border-right:2px solid #8dbcff;}"
    "#rx-taskbar-rail .rail-vertical button.rail-insert-before {border-left-color:transparent;border-top:2px solid #8dbcff;}"
    "#rx-taskbar-rail .rail-vertical button.rail-insert-after {border-right-color:transparent;border-bottom:2px solid #8dbcff;}"
    "#rx-taskbar-rail .rail-dash {background:none;}"
    "#rx-taskbar-rail scrollbar {min-width:4px;min-height:4px;}"
    "#rx-taskbar-rail scrollbar slider {min-width:4px;min-height:4px;background:#486080;}"
    "#launcher.orbis-launcher {border:1px solid rgba(148,173,216,.40);"
    "border-radius:14px;padding:5px; color:#eaf0fb;background-color:#121720;"
    "background-image:linear-gradient(to bottom,#1b2331,#0b0f17);}"
    "#launcher.orbis-launcher.shell-glass {background-color:transparent;"
    "background-image:linear-gradient(to bottom,rgba(23,29,39,.84),rgba(8,12,19,.86));}"
    "#launcher.orbis-launcher .orbis-launch-wrap,#launcher.orbis-launcher list,"
    "#launcher.orbis-launcher viewport,#launcher.orbis-launcher scrolledwindow {background:transparent;}"
    "#launcher.orbis-launcher .launcher-detail {background-color:rgba(18,26,39,.57);"
    "border:1px solid rgba(148,173,216,.18);border-radius:10px;}"
    "#launcher.orbis-launcher .orbis-launch-handle {background:transparent;color:#c5d5ee;font-size:10px;}"
    "#launcher.orbis-launcher .orbis-launch-handle:hover {background-color:#344661;}"
    "#launcher.orbis-launcher list row:selected {background-color:rgba(93,143,225,.27);border-radius:7px;}";
  if (gtk_css_provider_load_from_data(p, css, -1, &error))
    gtk_style_context_add_provider_for_screen(gdk_screen_get_default(), GTK_STYLE_PROVIDER(p),
                                              GTK_STYLE_PROVIDER_PRIORITY_APPLICATION + 12);
  else {
    g_printerr("Rail Ruxen : %s\n", error ? error->message : "erreur");
    g_clear_error(&error);
  }
  g_object_unref(p);
}
#endif
