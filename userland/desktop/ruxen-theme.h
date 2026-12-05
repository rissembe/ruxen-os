/* Ruxen OS — moteur de thème : mode clair/sombre, couleur d'accent, polices.
 *
 * Préférences (~/.config/ruxen/desktop.ini, groupe [Desktop]) :
 *   theme-mode=clair|sombre   accent=ambre|bleu|vert|violet|rose|cyan|graphite
 *   font-ui=Inter  font-title=Manrope  font-mono=JetBrains Mono  font-size=10
 *   font-aa=gris|rgb|aucun     font-hinting=aucun|leger|moyen|complet
 *
 * Les applications Ruxen transforment leur CSS au démarrage
 * (rx_theme_transform). Pour toutes les autres applications GTK,
 * rx_theme_apply_user() génère le thème « Ruxen-perso » dans
 * ~/.local/share/themes, la configuration fontconfig de l'utilisateur
 * (sans-serif / monospace = polices choisies) et XSETTINGS, puis recharge
 * xsettingsd : le changement est immédiat dans les fenêtres ouvertes.
 * Utilise pref_string()/pref_set() de ruxen-personalization.h. */

typedef struct {
  const char *id, *name;
  /* accent, survol, foncé, très foncé, teinte, sans focus, bordure,
     texte sur accent, texte sur teinte, composantes RGB */
  const char *c[9];
  const char *rgb;
} RxAccent;

static const RxAccent rx_accents[] = {
  {"ambre", "Ambre", {"#e39b2d", "#ecab45", "#c97f12", "#8a5a0b", "#fbefd9", "#e9b25c", "#d48c1f", "#1b1406", "#3d2a07"}, "227,155,45"},
  {"bleu", "Bleu", {"#3b82f6", "#5b96f7", "#2563eb", "#1e40af", "#dde9fd", "#7aa7f8", "#2f6fd8", "#ffffff", "#123170"}, "59,130,246"},
  {"vert", "Vert", {"#2f9e6a", "#45b07e", "#23845a", "#17583c", "#d8efe4", "#6cbd96", "#278a5b", "#ffffff", "#0f3d29"}, "47,158,106"},
  {"violet", "Violet", {"#8b5cf6", "#9d76f7", "#7c3aed", "#4c1d95", "#ece4fd", "#b197f9", "#7a4be0", "#ffffff", "#3b1675"}, "139,92,246"},
  {"rose", "Rose", {"#e0457b", "#e7648f", "#c9346a", "#85183f", "#fbdde8", "#ea86a8", "#c93b6c", "#ffffff", "#6b1233"}, "224,69,123"},
  {"cyan", "Cyan", {"#0ea5b7", "#2bb7c7", "#0b8796", "#075560", "#d6f1f4", "#5cc2ce", "#0c93a3", "#ffffff", "#053e46"}, "14,165,183"},
  {"graphite", "Graphite", {"#5b6070", "#6e7383", "#474b58", "#2a2d36", "#e5e6ea", "#8d91a0", "#4e5262", "#ffffff", "#20232b"}, "91,96,112"},
};

static const RxAccent *rx_accent(void) {
  char *id = pref_string("accent", "ambre");
  const RxAccent *a = &rx_accents[0];
  for (guint i = 0; i < G_N_ELEMENTS(rx_accents); i++)
    if (!strcmp(id, rx_accents[i].id)) a = &rx_accents[i];
  g_free(id);
  return a;
}

static gboolean rx_dark(void) {
  char *m = pref_string("theme-mode", "clair");
  gboolean d = !strcmp(m, "sombre");
  g_free(m);
  return d;
}

static int rx_font_size(void) {
  char *s = pref_string("font-size", "10");
  int v = atoi(s);
  g_free(s);
  return CLAMP(v, 8, 16);
}

static char *rx_replace_all(char *s, const char *from, const char *to) {
  if (!strcmp(from, to)) return s;
  char **parts = g_strsplit(s, from, -1);
  char *r = g_strjoinv(to, parts);
  g_strfreev(parts);
  g_free(s);
  return r;
}

/* Remplace la palette ambre d'origine par l'accent choisi. Passage par des
   jetons pour éviter qu'une couleur remplacée soit remplacée à nouveau. */
static char *rx_recolor(const char *css) {
  const RxAccent *base = &rx_accents[0], *a = rx_accent();
  char *s = g_strdup(css);
  if (a == base) return s;
  for (int i = 0; i < 9; i++) {
    char tok[16];
    g_snprintf(tok, sizeof tok, "@@RXA%d@@", i);
    s = rx_replace_all(s, base->c[i], tok);
  }
  s = rx_replace_all(s, base->rgb, "@@RXRGB@@");
  for (int i = 0; i < 9; i++) {
    char tok[16];
    g_snprintf(tok, sizeof tok, "@@RXA%d@@", i);
    s = rx_replace_all(s, tok, a->c[i]);
  }
  return rx_replace_all(s, "@@RXRGB@@", a->rgb);
}

/* Variante sombre des surfaces des applications Ruxen (mêmes sélecteurs que
   css/modern_css de ruxen-desktop.c, chargée après eux : elle l'emporte). */
static const char rx_dark_css[] =
  "window {background-color:#17191f;color:#e9e7e1;}"
  "label {color:#e9e7e1;} .muted {color:#9a978f;} .title, .row-title {color:#f4f2ed;}"
  ".section-title {color:#8f8c84;}"
  "button {background-color:#252830;border-color:#323642;color:#e9e7e1;}"
  "button:hover {background-color:#2d3039;} button:active {background-color:#353944;}"
  ".rail {background-color:#1d2027;border-right-color:#2a2d36;}"
  ".nav-button {color:#d9d6cf;} .nav-button:hover {background-color:rgba(255,255,255,.06);}"
  ".nav-button.active {background-color:rgba(227,155,45,.18);color:#f3c98a;}"
  ".card, .group, .content-surface, list.store-list {background-color:#22252d;box-shadow:0 0 0 1px rgba(255,255,255,.06);}"
  ".group > .group-row, list.store-list > row {border-bottom-color:#2c2f38;}"
  "list.store-list > row:hover {background-color:#272a33;}"
  ".settings-body, .page-scroll, .page-scroll viewport {background-color:#17191f;}"
  "entry {background-color:#1f2229;border-color:#343846;color:#e9e7e1;}"
  "combobox button {background-color:#2a2d36;}"
  "iconview {background-color:#1f2229;color:#e9e7e1;}"
  "scale slider {background-color:#e9e7e1;border-color:#4a4e5c;}"
  "popover, menu, .menu {background-color:#22252d;color:#e9e7e1;}"
  "menuitem:hover {background-color:rgba(227,155,45,.22);color:#fff;}"
  "headerbar, #files-window headerbar {background-color:#17191f;}"
  "headerbar .window-title {color:#f4f2ed;} headerbar button, headerbar button image {color:#d9d6cf;}"
  "headerbar button:hover, headerbar button.rx-wbutton:hover {background-color:rgba(255,255,255,.08);}"
  "popover.rx-snap {background-color:#22252d;border-color:#323642;} button.rx-zone {background-color:#2a2d36;border-color:#3a3e4a;}"
  "#files-window, #files-window headerbar {background-color:#17191f;}"
  "#files-window .rail-column {background-color:#1d2027;border-right-color:#2a2d36;}"
  "#files-window headerbar {background-image:linear-gradient(to right,#1d2027 0px,#1d2027 235px,#2a2d36 235px,#2a2d36 236px,transparent 236px);}"
  "#settings-window headerbar {background-image:linear-gradient(to right,#1d2027 0px,#1d2027 231px,#2a2d36 231px,#2a2d36 232px,transparent 232px);}"
  "#files-window .nav-button.active {background-color:rgba(227,155,45,.18);color:#f3c98a;}"
  ".recent-tile {background-color:#22252d;}"
  "#files-window iconview:selected, #files-window treeview:selected, iconview:selected {background-color:rgba(227,155,45,.25);color:#fff;}"
  "treeview.view {background-color:#1f2229;color:#e9e7e1;} treeview.view header button {background-color:#22252d;}"
  "textview, textview text {background-color:#1f2229;color:#e9e7e1;}"
  "scrollbar slider {background-color:rgba(255,255,255,.22);}";

/* CSS final d'une application Ruxen : accent, mode et polices appliqués. */
static char *rx_theme_transform(const char *css) {
  char *base = rx_dark() ? g_strconcat(css, rx_dark_css, NULL) : g_strdup(css);
  char *s = rx_recolor(base);
  g_free(base);
  char *ui = pref_string("font-ui", "Inter"), *title = pref_string("font-title", "Manrope");
  int px = (int)(rx_font_size() * 1.4 + 0.5);
  char *font = g_strdup_printf("font-family:'%s',Inter,Sans; font-size:%dpx;", ui, px);
  s = rx_replace_all(s, "font-family:Inter,Sans; font-size:14px;", font);
  char *titles = g_strdup_printf(
      ".title, .launcher-title, .file-card-title, .page-title {font-family:'%s','%s',Sans;letter-spacing:-.2px;}",
      title, ui);
  char *r = g_strconcat(s, titles, NULL);
  g_free(s); g_free(font); g_free(titles); g_free(ui); g_free(title);
  return r;
}

static const char *rx_hint_name(void) {
  static char v[16];
  char *h = pref_string("font-hinting", "leger");
  g_strlcpy(v, !strcmp(h, "aucun") ? "hintnone" : !strcmp(h, "moyen") ? "hintmedium"
               : !strcmp(h, "complet") ? "hintfull" : "hintslight", sizeof v);
  g_free(h);
  return v;
}

static void rx_write(const char *path, const char *data) {
  char *dir = g_path_get_dirname(path);
  g_mkdir_with_parents(dir, 0700);
  g_free(dir);
  g_file_set_contents(path, data, -1, NULL);
}

/* Génère le thème GTK, fontconfig et XSETTINGS de l'utilisateur, puis
   recharge xsettingsd. Appelé à l'ouverture de session et par Paramètres. */
static void rx_theme_apply_user(void) {
  gboolean dark = rx_dark();
  char *src = NULL;
  g_file_get_contents(dark ? "/usr/share/themes/Ruxen-sombre/gtk-3.0/gtk.css"
                           : "/usr/share/themes/Ruxen/gtk-3.0/gtk.css", &src, NULL, NULL);
  if (src) {
    char *css = rx_recolor(src);
    char *path = g_build_filename(g_get_user_data_dir(), "themes", "Ruxen-perso",
                                  "gtk-3.0", "gtk.css", NULL);
    rx_write(path, css);
    g_free(path); g_free(css); g_free(src);
  }
  char *ui = pref_string("font-ui", "Inter"), *mono = pref_string("font-mono", "JetBrains Mono");
  char *aa = pref_string("font-aa", "gris");
  gboolean antialias = strcmp(aa, "aucun") != 0, subpixel = !strcmp(aa, "rgb");
  char *eui = g_markup_escape_text(ui, -1), *emono = g_markup_escape_text(mono, -1);
  char *fc = g_strdup_printf(
      "<?xml version=\"1.0\"?>\n<!DOCTYPE fontconfig SYSTEM \"fonts.dtd\">\n"
      "<!-- Généré par Paramètres > Polices (Ruxen OS) : ne pas modifier. -->\n<fontconfig>\n"
      " <alias><family>sans-serif</family><prefer><family>%s</family><family>Inter</family>"
      "<family>Noto Color Emoji</family></prefer></alias>\n"
      " <alias><family>monospace</family><prefer><family>%s</family><family>DejaVu Sans Mono</family>"
      "<family>Noto Color Emoji</family></prefer></alias>\n"
      " <match target=\"font\"><edit name=\"antialias\" mode=\"assign\"><bool>%s</bool></edit>"
      "<edit name=\"hinting\" mode=\"assign\"><bool>%s</bool></edit>"
      "<edit name=\"hintstyle\" mode=\"assign\"><const>%s</const></edit>"
      "<edit name=\"rgba\" mode=\"assign\"><const>%s</const></edit>"
      "<edit name=\"lcdfilter\" mode=\"assign\"><const>lcddefault</const></edit></match>\n"
      "</fontconfig>\n",
      eui, emono, antialias ? "true" : "false",
      strcmp(rx_hint_name(), "hintnone") ? "true" : "false", rx_hint_name(),
      subpixel ? "rgb" : "none");
  char *fcpath = g_build_filename(g_get_user_config_dir(), "fontconfig", "fonts.conf", NULL);
  rx_write(fcpath, fc);
  g_free(fcpath); g_free(fc); g_free(eui); g_free(emono);

  /* XSETTINGS : mêmes calculs d'échelle et de curseur que ruxen-session. */
  char *scale_s = pref_string("ui-scale", "1"), *cursor_s = pref_string("cursor-size", "24");
  double scale = g_ascii_strtod(scale_s, NULL);
  if (scale < 1 || scale > 2) scale = 1;
  int cursor = atoi(cursor_s);
  if (cursor != 24 && cursor != 32 && cursor != 48 && cursor != 64) cursor = 24;
  int wscale = scale >= 2 ? 2 : 1;
  int gdpi = (int)(96 * 1024 * (wscale == 2 ? 1 : scale));
  char *xs = g_strdup_printf(
      "Net/ThemeName \"Ruxen-perso\"\nNet/IconThemeName \"Ruxen\"\n"
      "Gtk/CursorThemeName \"Ruxen\"\nGtk/CursorThemeSize %d\n"
      "Gtk/FontName \"%s %d\"\nGtk/MonospaceFontName \"%s %d\"\n"
      "Xft/DPI %d\nXft/Antialias %d\nXft/Hinting %d\nXft/HintStyle \"%s\"\nXft/RGBA \"%s\"\n"
      "Gdk/WindowScalingFactor %d\nNet/EnableEventSounds 0\n",
      (int)(cursor * scale), ui, rx_font_size(), mono, rx_font_size(), gdpi,
      antialias ? 1 : 0, strcmp(rx_hint_name(), "hintnone") ? 1 : 0, rx_hint_name(),
      subpixel ? "rgb" : "none", wscale);
  char *xspath = g_build_filename(g_get_user_config_dir(), "xsettingsd.conf", NULL);
  rx_write(xspath, xs);
  g_free(xspath); g_free(xs); g_free(scale_s); g_free(cursor_s);
  g_free(ui); g_free(mono); g_free(aa);
  /* Applications Qt : même mode clair/sombre via le greffon GTK. */
  char *gtk3 = g_strdup_printf("[Settings]\ngtk-theme-name=Ruxen-perso\ngtk-icon-theme-name=Ruxen\n"
                               "gtk-application-prefer-dark-theme=%d\n", dark ? 1 : 0);
  char *gtkpath = g_build_filename(g_get_user_config_dir(), "gtk-3.0", "settings.ini", NULL);
  rx_write(gtkpath, gtk3);
  g_free(gtkpath); g_free(gtk3);
  g_spawn_command_line_async("pkill -HUP -x xsettingsd", NULL);
}
