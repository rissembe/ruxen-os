/* Profil local partagé entre la connexion, le verrouillage et Paramètres.
   Tout vit dans le dossier de l'utilisateur, aucun compte en ligne :
     ~/.config/ruxen/desktop.ini  [Desktop] wallpaper, profile-first, …
     ~/.config/ruxen/avatar.png   photo de profil (carrée, 256 px) */
#include <math.h>
static char *rx_profile_value(const char *home, const char *key) {
  char *path = g_build_filename(home, ".config", "ruxen", "desktop.ini", NULL);
  GKeyFile *k = g_key_file_new();
  char *v = NULL;
  if (g_key_file_load_from_file(k, path, G_KEY_FILE_NONE, NULL))
    v = g_key_file_get_string(k, "Desktop", key, NULL);
  g_key_file_unref(k);
  g_free(path);
  if (v && !*v)
    g_clear_pointer(&v, g_free);
  return v;
}
static GdkPixbuf *rx_profile_wallpaper(const char *home, int w, int h) {
  char *p = rx_profile_value(home, "wallpaper");
  GdkPixbuf *pix = p ? gdk_pixbuf_new_from_file_at_scale(p, w, h, TRUE, NULL)
                     : NULL;
  g_free(p);
  if (!pix)
    pix = gdk_pixbuf_new_from_file_at_scale("/usr/share/ruxen/wallpaper.png",
                                            w, h, TRUE, NULL);
  return pix;
}
static GdkPixbuf *rx_profile_avatar(const char *home, int size) {
  char *p = g_build_filename(home, ".config", "ruxen", "avatar.png", NULL);
  GdkPixbuf *pix = gdk_pixbuf_new_from_file_at_scale(p, size, size, FALSE, NULL);
  g_free(p);
  return pix;
}
static char *rx_profile_display_name(const char *home, const char *login) {
  char *mode = rx_profile_value(home, "profile-display");
  gboolean only_login = mode && !strcmp(mode, "login");
  g_free(mode);
  if (only_login)
    return g_strdup(login);
  char *first = rx_profile_value(home, "profile-first"),
       *last = rx_profile_value(home, "profile-last");
  char *name = first || last ? g_strjoin(" ", first ? first : "", last ? last : "",
                                         NULL)
                             : g_strdup(login);
  g_strstrip(name);
  g_free(first);
  g_free(last);
  return name;
}
/* Date en français sans dépendre des locales installées :
   longue « samedi 21 novembre », courte « sam. 21 nov. ». */
static void rx_date_fr(const struct tm *tm, gboolean longue, char *out,
                       size_t size) {
  static const char *jours[] = {"dimanche", "lundi", "mardi", "mercredi",
                                "jeudi", "vendredi", "samedi"},
                    *jc[] = {"dim.", "lun.", "mar.", "mer.", "jeu.", "ven.",
                             "sam."},
                    *mois[] = {"janvier", "février", "mars", "avril", "mai",
                               "juin", "juillet", "août", "septembre",
                               "octobre", "novembre", "décembre"},
                    *mc[] = {"janv.", "févr.", "mars", "avr.", "mai", "juin",
                             "juil.", "août", "sept.", "oct.", "nov.", "déc."};
  if (longue)
    g_snprintf(out, size, "%s %d %s", jours[tm->tm_wday], tm->tm_mday,
               mois[tm->tm_mon]);
  else
    g_snprintf(out, size, "%s %d %s", jc[tm->tm_wday], tm->tm_mday,
               mc[tm->tm_mon]);
}
/* Fond « cover » flouté (réduction puis agrandissement) et assombri. */
static void rx_paint_backdrop(cairo_t *cr, GdkPixbuf *pix, int w, int h,
                              double blur, double dark) {
  cairo_set_source_rgb(cr, .055, .063, .094);
  cairo_paint(cr);
  if (pix) {
    int iw = gdk_pixbuf_get_width(pix), ih = gdk_pixbuf_get_height(pix);
    GdkPixbuf *src = pix;
    gboolean own = FALSE;
    if (blur > 1) {
      int sw = MAX(8, (int)(iw / blur)), sh = MAX(8, (int)(ih / blur));
      src = gdk_pixbuf_scale_simple(pix, sw, sh, GDK_INTERP_BILINEAR);
      own = TRUE;
    }
    double s = fmax((double)w / gdk_pixbuf_get_width(src),
                    (double)h / gdk_pixbuf_get_height(src));
    cairo_save(cr);
    cairo_translate(cr, (w - gdk_pixbuf_get_width(src) * s) / 2,
                    (h - gdk_pixbuf_get_height(src) * s) / 2);
    cairo_scale(cr, s, s);
    gdk_cairo_set_source_pixbuf(cr, src, 0, 0);
    cairo_pattern_set_filter(cairo_get_source(cr), CAIRO_FILTER_GOOD);
    cairo_pattern_set_extend(cairo_get_source(cr), CAIRO_EXTEND_PAD);
    cairo_paint(cr);
    cairo_restore(cr);
    if (own)
      g_object_unref(src);
  }
  cairo_pattern_t *g = cairo_pattern_create_linear(0, 0, 0, h);
  cairo_pattern_add_color_stop_rgba(g, 0, .03, .035, .06, dark * .7);
  cairo_pattern_add_color_stop_rgba(g, .55, .03, .035, .06, dark * .9);
  cairo_pattern_add_color_stop_rgba(g, 1, .03, .035, .06, dark * 1.25);
  cairo_set_source(cr, g);
  cairo_paint(cr);
  cairo_pattern_destroy(g);
}
/* Avatar rond : photo si présente, sinon initiale sur disque ambre. */
static void rx_paint_avatar(cairo_t *cr, GdkPixbuf *avatar, const char *name,
                            double cx, double cy, double r) {
  cairo_save(cr);
  cairo_arc(cr, cx, cy + 3, r + 2, 0, 2 * G_PI);
  cairo_set_source_rgba(cr, 0, 0, 0, .22);
  cairo_fill(cr);
  cairo_arc(cr, cx, cy, r, 0, 2 * G_PI);
  cairo_clip(cr);
  if (avatar) {
    double s = 2 * r / MIN(gdk_pixbuf_get_width(avatar),
                           gdk_pixbuf_get_height(avatar));
    cairo_translate(cr, cx - gdk_pixbuf_get_width(avatar) * s / 2,
                    cy - gdk_pixbuf_get_height(avatar) * s / 2);
    cairo_scale(cr, s, s);
    gdk_cairo_set_source_pixbuf(cr, avatar, 0, 0);
    cairo_pattern_set_filter(cairo_get_source(cr), CAIRO_FILTER_BEST);
    cairo_paint(cr);
  } else {
    cairo_pattern_t *g = cairo_pattern_create_linear(cx - r, cy - r, cx + r, cy + r);
    cairo_pattern_add_color_stop_rgb(g, 0, .95, .70, .30);
    cairo_pattern_add_color_stop_rgb(g, 1, .79, .50, .07);
    cairo_set_source(cr, g);
    cairo_paint(cr);
    cairo_pattern_destroy(g);
    gunichar c = name && *name ? g_unichar_toupper(g_utf8_get_char(name)) : 'R';
    char text[8] = {0};
    g_unichar_to_utf8(c, text);
    PangoLayout *l = pango_cairo_create_layout(cr);
    char *font = g_strdup_printf("Inter, Sans Semi-Bold %d", (int)(r * .8));
    PangoFontDescription *fd = pango_font_description_from_string(font);
    pango_layout_set_font_description(l, fd);
    pango_layout_set_text(l, text, -1);
    int tw, th;
    pango_layout_get_pixel_size(l, &tw, &th);
    cairo_set_source_rgb(cr, .11, .08, .02);
    cairo_move_to(cr, cx - tw / 2.0, cy - th / 2.0);
    pango_cairo_show_layout(cr, l);
    pango_font_description_free(fd);
    g_free(font);
    g_object_unref(l);
  }
  cairo_restore(cr);
  /* Sans new_path, l'arc partirait du dernier point du texte (trait parasite). */
  cairo_new_path(cr);
  cairo_arc(cr, cx, cy, r, 0, 2 * G_PI);
  cairo_set_source_rgba(cr, 1, 1, 1, .55);
  cairo_set_line_width(cr, 2);
  cairo_stroke(cr);
}
/* Texte centré (police Inter), ombre légère pour la lisibilité. */
static void rx_paint_text(cairo_t *cr, const char *text, const char *font,
                          double cx, double y, double alpha) {
  PangoLayout *l = pango_cairo_create_layout(cr);
  PangoFontDescription *fd = pango_font_description_from_string(font);
  pango_layout_set_font_description(l, fd);
  pango_layout_set_text(l, text, -1);
  int tw, th;
  pango_layout_get_pixel_size(l, &tw, &th);
  cairo_set_source_rgba(cr, 0, 0, 0, .25 * alpha);
  cairo_move_to(cr, cx - tw / 2.0, y + 1);
  pango_cairo_show_layout(cr, l);
  cairo_set_source_rgba(cr, .985, .98, .97, alpha);
  cairo_move_to(cr, cx - tw / 2.0, y);
  pango_cairo_show_layout(cr, l);
  pango_font_description_free(fd);
  g_object_unref(l);
}
