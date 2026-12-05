/* Opt-in desktop only: dark surfaces, precise borders, one calm accent. */
static void rx_style_install(void) {
  static const char *css =
    "#launcher {background-image:linear-gradient(to bottom,#161922,#0b0d12);color:#eaf0fb;"
    "border:1px solid #465163;border-radius:16px;padding:12px;}"
    "#launcher.shell-glass {background-color:transparent;"
    "background-image:linear-gradient(to bottom,rgba(26,32,43,.88),rgba(8,11,17,.83));}"
    "#launcher.shell-glass .launcher-detail {background-color:rgba(13,17,25,.75);}"
    "#launcher .launcher-search {background:rgba(8,11,17,.83);border:1px solid #303747;color:#f5f7fb;outline:none;}"
    "#launcher .launcher-search:focus {border-color:#6e97e2;box-shadow:none;outline:none;}"
    "#launcher .launcher-search image,#launcher .launcher-search placeholder {color:#b4c3dd;}"
    "#launcher button.suggested-action {background-image:linear-gradient(to bottom,#4b76bf,#355a9c);color:#f6f9ff;border:1px solid #7295d1;}"
    "#launcher button.suggested-action label {color:#f6f9ff;}"
    "#launcher .launcher-detail {background:#10141b;border:1px solid #2a3241;border-radius:12px;}"
    "#launcher .launcher-list row:hover {background:rgba(165,195,255,.06);}"
    "#launcher list row:selected {background:rgba(97,133,231,.24);border-radius:8px;}"
    "#files-window {background:#0d0f14;color:#e7edf9;border-radius:0;}"
    "#files-window headerbar#files-header {border-radius:0;}"
    "#files-window > box,#files-window scrolledwindow,#files-window viewport {background-color:#0d0f14;border-radius:0;}"
    "#files-window headerbar {background-image:linear-gradient(to bottom,#20242d,#141720);"
    "color:#e7edf9;box-shadow:none;border-bottom:1px solid #303643;}"
    "#files-window headerbar .files-new {background:transparent;color:#d7e5ff;border:1px solid transparent;"
    "border-radius:8px;padding:4px;min-width:24px;min-height:24px;margin-left:2px;}"
    "#files-window headerbar .files-new:hover,#files-window headerbar .files-new:focus {background:#293752;border-color:#485c81;}"
    "#files-window headerbar .files-new image {color:#d7e5ff;}"
    "#files-window .files-brand label {color:#eef4ff;}"
    "#files-window .files-brand-mark {background:#548fea;}"
    "#files-window .files-add-location label {color:#afcaff;}"
    "#files-window headerbar .files-tab {background:none;border:none;color:#aab7ca;box-shadow:none;}"
    "#files-window headerbar .files-tab label {color:#aab7ca;}"
    "#files-window headerbar .files-tab.current {background:transparent;color:#eef4ff;border-bottom:1px solid #e8ad66;border-radius:0;}"
    "#files-window headerbar .files-tab.current label {background:transparent;color:#eef4ff;}"
    "#files-window headerbar .files-menu,#files-window headerbar .rx-wcontrols button {color:#e4e9f4;}"
    "#files-window headerbar entry {background:#11151e;color:#eef4ff;border:1px solid #343d51;border-radius:8px;}"
    "#files-window .rail-column,#files-window .rail,#files-window .rail-column viewport {background:#141820;color:#dfe7f7;border-color:#262c38;}"
    "#files-window .rail .nav-button,#files-window .rail .nav-button label {color:#bfcbdf;}"
    "#files-window .rail .nav-button.active {background:transparent;border-radius:0;border-left:2px solid #e8ad66;}"
    "#files-window .rail .nav-button.active label {color:#eef5ff;}"
    "#files-window .rail .section-title,#files-window .files-card-subtitle,#files-window .muted {color:#a0aec4;}"
    "#files-window .files-home-card,#files-window .files-storage,#files-window .files-recents.view {background:#151923;border-color:#292f3b;color:#e3eaf9;}"
    "#files-window .files-home-card label,#files-window .files-storage label {color:#e3eaf9;}"
    "#files-window .files-quick,#files-window .files-filter {background:#1d2636;border-radius:9px;}"
    "#files-window .files-quick label,#files-window .files-filter label {color:#e3eaf9;}"
    "#files-window .files-filter:checked {background:#2a4b83;}"
    "#files-window .view,#files-window iconview {background-color:#0d0f14;color:#e3eaf9;}"
    "#files-window .view:selected,#files-window iconview:selected,#files-window .files-recents.view:selected {background:#29497b;color:#fff;}"
    "#files-window treeview header button,#files-window .files-recents header button {background:#171c27;color:#b9c9e6;box-shadow:none;}"
    "#files-window .title,#files-window .files-card-title,#files-window .files-action-icon {color:#edf3ff;}"
    "#files-window .files-action-icon {background:#26334a;}"
    "#files-window .files-storage progressbar trough {background:#252d3b;}"
    "#files-window .files-storage progressbar progress {background:#709bff;}"
    ".shell-quick,#shell-battery,#network-popover,.shell-notifications {"
    "background-image:linear-gradient(to bottom,#171b24,#0c0f16);color:#eef3fc;"
    "border:1px solid #364153;border-radius:13px;}"
    ".shell-quick label,#shell-battery label,#network-popover label,.shell-notifications label {color:#edf3ff;}"
    ".shell-quick-title {font-weight:700;font-size:16px;}"
    ".shell-quick label.shell-quick-subtitle,#shell-battery label.shell-quick-subtitle,#network-popover label.shell-quick-subtitle {"
    "color:#aebbd2;font-size:12px;}"
    "#shell-battery .shell-power-level {font-size:30px;font-weight:700;color:#e8f1ff;}"
    "#shell-battery progressbar trough {min-height:6px;border:0;border-radius:6px;background:#282f3e;}"
    "#shell-battery progressbar progress {min-height:6px;border:0;border-radius:6px;"
    "background-image:linear-gradient(to right,#456ec5,#8ab4ff);}"
    ".shell-quick .shell-quick-button,#shell-battery .shell-quick-button,#network-popover .shell-quick-button {"
    "border:1px solid #3b4860;border-radius:8px;background:#1a2539;color:#edf3ff;box-shadow:none;}"
    ".shell-quick .shell-quick-button:hover,#shell-battery .shell-quick-button:hover,#network-popover .shell-quick-button:hover {background:#283c5e;}"
    "#ruxen-ilot {background:#0e1118;border-color:#303646;border-radius:13px;}"
    /* Centre de contrôle : tuiles en cartes arrondies, actif en ambre plein. */
    "#ruxen-control button.cc-tile {background:rgba(52,49,71,.62);border:1px solid rgba(255,255,255,.09);border-radius:12px;}"
    "#ruxen-control button.cc-tile:hover {background:rgba(72,68,96,.75);color:#ffd096;}"
    "#ruxen-control button.cc-tile.cc-active {background:#e39b2d;border-color:#e39b2d;color:#fff;}"
    "#ruxen-control button.cc-tile.cc-active label,#ruxen-control button.cc-tile.cc-active image {color:#fff;}"
    "#ruxen-control button.cc-icon {border:1px solid #4a4458;border-radius:8px;}"
    "#ruxen-control button.cc-pill {background:rgba(52,49,71,.62);border:1px solid #4a4458;border-radius:999px;padding:4px 16px;}"
    "#ruxen-control button.cc-widget-choice {background:rgba(52,49,71,.62);border:1px solid rgba(255,255,255,.09);border-radius:9px;padding:4px 8px;}"
    "#ruxen-control button.cc-widget-choice:checked {background:#e39b2d;border-color:#e39b2d;color:#fff;}"
    "#ruxen-control button.cc-widget-choice:checked label,#ruxen-control button.cc-widget-choice:checked image {color:#fff;}";
  GtkCssProvider *p = gtk_css_provider_new();
  GError *error = NULL;
  if (gtk_css_provider_load_from_data(p, css, -1, &error))
    gtk_style_context_add_provider_for_screen(gdk_screen_get_default(), GTK_STYLE_PROVIDER(p),
                                              GTK_STYLE_PROVIDER_PRIORITY_APPLICATION + 7);
  else {
    g_printerr("Style interface : %s\n", error ? error->message : "erreur");
    g_clear_error(&error);
  }
  g_object_unref(p);
}

