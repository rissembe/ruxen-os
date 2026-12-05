/* Ruxen desktop: real local power supply, no invented percentage. */
#ifndef RUXEN_POWER_H
#define RUXEN_POWER_H
typedef struct { int level, batteries; gboolean charging, full; } RxPower;
static char *rx_power_field(const char *dir, const char *name) {
  char *path = g_build_filename(dir, name, NULL), *text = NULL;
  if (!g_file_get_contents(path, &text, NULL, NULL)) g_clear_pointer(&text, g_free);
  g_free(path);
  return text ? g_strstrip(text) : NULL;
}
static RxPower rx_read_power(void) {
  const char *path = "/sys/class/power_supply";
#ifdef RUXEN_TEST_FIXTURES
  const char *fixture = g_getenv("RUXEN_TEST_POWER_FIXTURE");
  if (fixture && *fixture) path = fixture;
#endif
  RxPower value = {.level = -1};
  GDir *dir = g_dir_open(path, 0, NULL);
  if (!dir) return value;
  const char *entry; int measured = 0, total = 0, full = 0;
  while ((entry = g_dir_read_name(dir))) {
    char *item = g_build_filename(path, entry, NULL);
    char *type = rx_power_field(item, "type");
    char *present = rx_power_field(item, "present");
    char *scope = rx_power_field(item, "scope");
    if (g_strcmp0(type, "Battery") == 0 && g_strcmp0(present, "0") != 0 &&
        g_strcmp0(scope, "Device") != 0) {
      value.batteries++;
      char *cap = rx_power_field(item, "capacity"), *state = rx_power_field(item, "status");
      char *end = NULL;
      if (cap && g_ascii_isdigit(*cap)) {
        gint64 n = g_ascii_strtoll(cap, &end, 10);
        if (!*end && n >= 0 && n <= 100) { total += (int)n; measured++; }
      }
      value.charging |= g_strcmp0(state, "Charging") == 0;
      full += g_strcmp0(state, "Full") == 0;
      g_free(cap); g_free(state);
    }
    g_free(type); g_free(present); g_free(scope); g_free(item);
  }
  g_dir_close(dir);
  if (measured) value.level = (total + measured / 2) / measured;
  value.full = value.batteries > 0 && full == value.batteries;
  return value;
}
static const char *rx_power_state(RxPower state) {
  if (!state.batteries) return "Aucune batterie détectée";
  if (state.charging) return "En charge";
  if (state.full) return "Complètement chargée";
  return state.level >= 0 ? "Sur batterie" : "Niveau indisponible";
}
static GtkWidget *rx_power_content(void) {
  RxPower power = rx_read_power();
  GtkWidget *body = box(1, 10);
  gtk_container_set_border_width(GTK_CONTAINER(body), 16);
  GtkWidget *title = label("Batterie", "shell-quick-title");
  gtk_box_pack_start(GTK_BOX(body), title, FALSE, FALSE, 0);
  if (power.level >= 0) {
    char *n = g_strdup_printf("%d %%", power.level);
    gtk_box_pack_start(GTK_BOX(body), label(n, "shell-power-level"), FALSE, FALSE, 0);
    g_free(n);
    GtkWidget *meter = gtk_progress_bar_new();
    gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(meter), power.level / 100.);
    gtk_box_pack_start(GTK_BOX(body), meter, FALSE, FALSE, 0);
  }
  gtk_box_pack_start(GTK_BOX(body), label(rx_power_state(power), "shell-quick-subtitle"), FALSE, FALSE, 0);
  return body;
}
#endif

