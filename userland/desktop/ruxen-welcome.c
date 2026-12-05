/* Animation d'accueil (déverrouillage, ouverture de session), dans l'esprit
   de l'intro Mbolo : le R se trace, son point ambre glisse sous « RUXEN »,
   le soulignement se remplit, puis tout s'efface et révèle le bureau.
   Même dessin que le démarrage (userland/gfx/ruxen-gfx.h).

   ruxen-welcome [--after PID]
     --after PID : se prépare sans s'afficher, puis démarre dès que PID se
                   termine (i3lock), pour éviter tout flash du bureau.
   Un clic ou une touche passe l'animation. */
#include <gtk/gtk.h>
#include <math.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include "../gfx/ruxen-gfx.h"

#define SPEED 1.4    /* intro plus courte qu'au démarrage */
#define END_MS 2650  /* temps d'animation (échelle du démarrage) avant fondu */
#define FADE_S .42

static GtkWidget *win;
static cairo_surface_t *frame_surface;
static gint64 t0, fade_t0;
static pid_t wait_pid;

static void render_frame(double ms) {
  float shown = ease((float)(ms - 1950) / 520.f);
  render_boot((float)ms, shown, 0);
  cairo_surface_flush(frame_surface);
  unsigned char *d = cairo_image_surface_get_data(frame_surface);
  int stride = cairo_image_surface_get_stride(frame_surface);
  for (int y = 0; y < H; y++) {
    uint32_t *row = (uint32_t *)(d + (size_t)y * stride);
    const unsigned char *s = rgb + (size_t)y * W * 3;
    for (int x = 0; x < W; x++, s += 3)
      row[x] = 0xff000000u | (uint32_t)s[0] << 16 | (uint32_t)s[1] << 8 | s[2];
  }
  cairo_surface_mark_dirty(frame_surface);
}

static gboolean on_draw(GtkWidget *w, cairo_t *cr, gpointer unused) {
  (void)unused;
  int ww = gtk_widget_get_allocated_width(w), wh = gtk_widget_get_allocated_height(w);
  cairo_scale(cr, (double)ww / W, (double)wh / H);
  cairo_set_source_surface(cr, frame_surface, 0, 0);
  cairo_pattern_set_filter(cairo_get_source(cr), CAIRO_FILTER_GOOD);
  cairo_paint(cr);
  return TRUE;
}

static gboolean tick(GtkWidget *w, GdkFrameClock *clock, gpointer unused) {
  (void)unused;
  gint64 now = gdk_frame_clock_get_frame_time(clock);
  if (!t0)
    t0 = now;
  double ms = (now - t0) / 1000.0 * SPEED;
  if (ms >= END_MS && !fade_t0)
    fade_t0 = now;
  if (fade_t0) {
    double f = (now - fade_t0) / 1e6 / FADE_S;
    if (f >= 1) {
      gtk_main_quit();
      return G_SOURCE_REMOVE;
    }
    gtk_widget_set_opacity(w, 1 - f * f * (3 - 2 * f));
  } else {
    render_frame(ms);
  }
  gtk_widget_queue_draw(w);
  return G_SOURCE_CONTINUE;
}

static gboolean skip(GtkWidget *w, GdkEvent *e, gpointer unused) {
  (void)w;
  (void)e;
  (void)unused;
  if (!fade_t0)
    fade_t0 = g_get_monotonic_time();
  return TRUE;
}

static void start(void) {
  gtk_widget_show_all(win);
  gtk_widget_add_tick_callback(win, tick, NULL, NULL);
}

static gboolean wait_for_pid(gpointer unused) {
  (void)unused;
  if (kill(wait_pid, 0) == 0)
    return G_SOURCE_CONTINUE;
  start();
  return G_SOURCE_REMOVE;
}

int main(int argc, char **argv) {
  for (int i = 1; i < argc; i++)
    if (!strcmp(argv[i], "--after") && i + 1 < argc)
      wait_pid = (pid_t)atoi(argv[++i]);
  gtk_init(&argc, &argv);
  GdkScreen *screen = gdk_screen_get_default();
  int sw = gdk_screen_get_width(screen), sh = gdk_screen_get_height(screen);
  /* Rendu à demi-résolution puis agrandi : léger, et les traits restent doux. */
  W = MAX(320, sw / 2);
  H = MAX(200, sh / 2);
  rgb = malloc((size_t)W * H * 3);
  frame_surface = cairo_image_surface_create(CAIRO_FORMAT_RGB24, W, H);
  if (!rgb || cairo_surface_status(frame_surface) != CAIRO_STATUS_SUCCESS)
    return 0;
  render_frame(0);

  win = gtk_window_new(GTK_WINDOW_POPUP);
  gtk_widget_set_name(win, "ruxen-welcome");
  GdkVisual *visual = gdk_screen_get_rgba_visual(screen);
  if (visual)
    gtk_widget_set_visual(win, visual);
  gtk_window_move(GTK_WINDOW(win), 0, 0);
  gtk_window_set_default_size(GTK_WINDOW(win), sw, sh);
  gtk_widget_set_size_request(win, sw, sh);
  gtk_widget_set_app_paintable(win, TRUE);
  gtk_widget_add_events(win, GDK_BUTTON_PRESS_MASK | GDK_KEY_PRESS_MASK);
  g_signal_connect(win, "draw", G_CALLBACK(on_draw), NULL);
  g_signal_connect(win, "button-press-event", G_CALLBACK(skip), NULL);
  g_signal_connect(win, "key-press-event", G_CALLBACK(skip), NULL);

  if (wait_pid > 0)
    g_timeout_add(25, wait_for_pid, NULL);
  else
    start();
  gtk_main();
  return 0;
}
