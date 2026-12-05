/* Image de l'écran de verrouillage pour i3lock (qui garde la saisie et PAM) :
   fond d'écran flouté, date, avatar au centre (l'anneau de saisie d'i3lock
   l'entoure), nom et consigne. Écrit un PNG à la taille de l'écran. */
static int lock_image(const char *out) {
  GdkScreen *sc = gdk_screen_get_default();
  int w = gdk_screen_get_width(sc), h = gdk_screen_get_height(sc);
  const char *home = g_get_home_dir();
  struct passwd *pw = getpwuid(getuid());
  char *name = rx_profile_display_name(home, pw ? pw->pw_name : "Ruxen");
  GdkPixbuf *wall = rx_profile_wallpaper(home, w, h),
            *avatar = rx_profile_avatar(home, 256);
  cairo_surface_t *s = cairo_image_surface_create(CAIRO_FORMAT_RGB24, w, h);
  cairo_t *cr = cairo_create(s);
  rx_paint_backdrop(cr, wall, w, h, 16, .5);
  time_t now = time(NULL);
  struct tm tm;
  localtime_r(&now, &tm);
  char date[80], since[64];
  rx_date_fr(&tm, TRUE, date, sizeof date);
  strftime(since, sizeof since, "Verrouillé à %H:%M", &tm);
  rx_paint_text(cr, date, "Inter, Sans Semi-Bold 30", w / 2.0, h * .14, 1);
  rx_paint_text(cr, since, "Inter, Sans Medium 14", w / 2.0, h * .14 + 48, .8);
  rx_paint_avatar(cr, avatar, name, w / 2.0, h / 2.0, 66);
  rx_paint_text(cr, name, "Inter, Sans Semi-Bold 20", w / 2.0, h / 2.0 + 112, 1);
  rx_paint_text(cr, "Saisissez votre mot de passe puis Entrée",
                "Inter, Sans 12", w / 2.0, h / 2.0 + 146, .75);
  cairo_destroy(cr);
  cairo_status_t st = cairo_surface_write_to_png(s, out);
  cairo_surface_destroy(s);
  if (wall)
    g_object_unref(wall);
  if (avatar)
    g_object_unref(avatar);
  g_free(name);
  return st == CAIRO_STATUS_SUCCESS ? 0 : 1;
}
