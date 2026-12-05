/* Ruxen OS — Machines virtuelles (façon UTM / GNOME Boxes).
 *
 * Interface GTK3 en français (palette Ruxen : encre #14161f, surfaces chaudes
 * #fbfaf7, accent ambre #e39b2d, coins 12 px).
 *
 * Fonctionnalités :
 * - Bibliothèque de machines virtuelles en cartes (miniatures, état, ressources)
 *   stockées dans ~/Machines virtuelles/<nom>/ (config.json + disk.qcow2).
 * - Assistant « Nouvelle machine » (modèles Debian, Ubuntu, Fedora, Windows 11
 *   ARM, Ruxen OS, ou image ISO personnalisée ; RAM, CPU, disque, réseau,
 *   dossier partagé VirtIO-9p).
 * - Moteur QEMU optionnel (paquet Boutique ruxen-vms.rpk) : qemu-system-aarch64
 *   et qemu-system-x86_64, accélération KVM automatique si /dev/kvm est présent
 *   et accessible, sinon émulation avec avertissement simple et clair.
 * - Affichage intégré dans la fenêtre via un client VNC (RFB 3.8) natif léger
 *   (0 bibliothèque cliente supplémentaire), avec souris, clavier et partage du
 *   presse-papiers (ClientCutText / ServerCutText).
 * - Contrôle QMP sur socket Unix : démarrer, suspendre/reprendre, arrêt propre,
 *   arrêt forcé, capture de miniature, gestion d'instantanés (créer, restaurer,
 *   supprimer).
 *
 * Aucune commande bloquante dans le fil GTK : créations de disques, captures,
 * instantanés et dialogue QMP/VNC sont asynchrones.
 */
#define _GNU_SOURCE
#include <arpa/inet.h>
#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <gio/gio.h>
#include <gio/gunixsocketaddress.h>
#include <glib/gstdio.h>
#include <gtk/gtk.h>
#include <json-glib/json-glib.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/utsname.h>
#include <time.h>
#include <unistd.h>

#include "ruxen-windowing.h"

/* ---- Modèles prédéfinis ------------------------------------------------- */

typedef struct {
  const char *id;
  const char *label;
  const char *arch;
  int ram_mb;
  int cpus;
  int disk_gb;
  const char *summary;
} VmTemplate;

static const VmTemplate VM_TEMPLATES[] = {
  { "ruxen",   "Ruxen OS",         "aarch64", 2048, 2, 16, "Tester une version de Ruxen OS dans un environnement isolé." },
  { "debian",  "Debian",           "aarch64", 2048, 2, 20, "Système Linux léger et stable, idéal pour le développement." },
  { "ubuntu",  "Ubuntu",           "aarch64", 4096, 2, 30, "Système Linux populaire avec bureau complet." },
  { "fedora",  "Fedora",           "aarch64", 4096, 2, 30, "Système Linux moderne à jour." },
  { "win11",   "Windows 11 ARM",   "aarch64", 4096, 4, 64, "Windows 11 pour processeurs ARM (image ISO officielle requise)." },
  { "custom",  "Autre système",    "aarch64", 2048, 2, 20, "Choisissez librement l’architecture (ARM ou PC x86_64) et l’image ISO." },
};

/* ---- État d'une VM et du client VNC embarqué ---------------------------- */

typedef enum {
  VM_STOPPED = 0,
  VM_RUNNING,
  VM_PAUSED
} VmState;

typedef struct {
  char *name;
  char *dir;
  char *os_id;
  char *arch;        /* "aarch64" ou "x86_64" */
  int ram_mb;
  int cpus;
  int disk_gb;
  char *iso_path;
  gboolean net_enabled;
  char *shared_dir;  /* dossier hôte VirtIO-9p optionnel */

  /* Runtime */
  VmState state;
  GPid qemu_pid;
  int vnc_display;   /* ex. 0 -> port 5900 */
  char *qmp_sock;
  char *err_note;
} VmEntry;

typedef struct {
  gboolean connected;
  gboolean running;
  gboolean stop_req;
  int port;
  int width;
  int height;
  unsigned char *fb;     /* BGRA32 (CAIRO_FORMAT_RGB24) */
  GMutex lock;
  GSocketConnection *conn;
  GOutputStream *out;
  GThread *thread;
  VmEntry *vm;
  int mouse_mask;
  gboolean fb_dirty;
} VncClient;

typedef struct {
  GtkApplication *app;
  GtkWidget *win;
  GtkWidget *header;
  GtkWidget *stack;
  GtkWidget *back_btn;
  GtkWidget *new_btn;
  GtkWidget *banner_box;
  GtkWidget *banner_lbl;
  GtkWidget *pkg_banner;
  GtkWidget *flow_box;
  GtkWidget *status_lbl;

  /* Vue Console intégrée */
  GtkWidget *console_title;
  GtkWidget *console_sub;
  GtkWidget *console_accel_lbl;
  GtkWidget *console_area;
  GtkWidget *console_pause_btn;
  GtkWidget *console_stop_btn;
  GtkWidget *console_snap_btn;
  GtkWidget *console_fs_btn;
  GtkWidget *console_details_lbl;
  gboolean fullscreen;

  GPtrArray *vms; /* VmEntry* */
  VmEntry *active_vm;
  VncClient vnc;
  guint vnc_redraw_id;
  gboolean host_kvm_ok;
  char *host_arch;
} VmApp;

static VmApp g_vm;

/* ---- CSS Ruxen ---------------------------------------------------------- */

static const char VM_CSS[] =
    "* { font-family: Manrope, Inter, Sans; font-size: 14px; }"
    "window { background-color: #f7f5f0; color: #14161f; }"
    "headerbar { background-image: none; background-color: #f7f5f0; border-bottom: 1px solid #e6e2d9; min-height: 44px; box-shadow: none; }"
    "headerbar button { background-image: none; background-color: transparent; border: 0; border-radius: 8px; color: #2b2d36; min-width: 28px; min-height: 28px; box-shadow: none; }"
    "headerbar button:hover { background-color: rgba(20,22,31,.07); }"
    ".rx-wcontrols { margin-left: 8px; }"
    "headerbar button.rx-wbutton { min-width: 40px; min-height: 30px; padding: 0; border-radius: 6px; }"
    "headerbar button.rx-close:hover { background-color: #e0392b; }"
    "headerbar button.rx-close:hover image { color: #ffffff; }"
    ".page-scroll, .page-scroll viewport { background-color: #f7f5f0; }"
    ".vm-card { background-color: #ffffff; border-radius: 12px; padding: 14px; box-shadow: 0 0 0 1px rgba(20,22,31,.08); }"
    ".vm-title { font-size: 16px; font-weight: 700; color: #14161f; }"
    ".vm-badge-run { background-color: #dff3e6; color: #1b6538; border-radius: 8px; padding: 2px 8px; font-size: 11px; font-weight: 600; }"
    ".vm-badge-pause { background-color: #fdf1d6; color: #875709; border-radius: 8px; padding: 2px 8px; font-size: 11px; font-weight: 600; }"
    ".vm-badge-stop { background-color: #efece5; color: #6e6c66; border-radius: 8px; padding: 2px 8px; font-size: 11px; font-weight: 600; }"
    ".banner-warn { background-color: #fdf4e3; color: #7c4d08; border-bottom: 1px solid #f2dfb7; padding: 10px 16px; }"
    ".banner-info { background-color: #eef4fb; color: #1b4372; border-bottom: 1px solid #d5e4f5; padding: 10px 16px; }"
    ".console-bar { background-color: #14161f; color: #fbfaf7; padding: 8px 14px; }"
    ".console-bar label { color: #fbfaf7; }"
    ".console-bar button { background-image: none; background-color: rgba(255,255,255,.10); color: #fbfaf7; border: 0; border-radius: 8px; padding: 5px 10px; box-shadow: none; }"
    ".console-bar button:hover { background-color: rgba(255,255,255,.20); }"
    ".console-canvas { background-color: #0e1017; }"
    "button.suggested-action { background-image: none; background-color: #e39b2d; color: #14161f; border: 0; border-radius: 10px; padding: 7px 14px; font-weight: 600; box-shadow: none; }"
    "button.suggested-action:hover { background-color: #ecab45; }"
    "button.destructive-action { background-image: none; background-color: #d94b3d; color: #ffffff; border: 0; border-radius: 10px; padding: 7px 14px; font-weight: 600; box-shadow: none; }"
    ".muted { color: #77756e; font-size: 12px; }"
    ".section-title { font-size: 13px; font-weight: 700; color: #6c6a64; }";

/* ---- Utilitaires chemins et détection QEMU/KVM -------------------------- */

static char *vms_root_dir(void) {
  char *dir = g_build_filename(g_get_home_dir(), "Machines virtuelles", NULL);
  g_mkdir_with_parents(dir, 0700);
  return dir;
}

static char *find_tool(const char *name) {
  const char *dirs[] = { "/usr/bin", "/data/apps/rpk/usr/bin", "/usr/local/bin", NULL };
  for (int i = 0; dirs[i]; i++) {
    char *p = g_build_filename(dirs[i], name, NULL);
    if (g_file_test(p, G_FILE_TEST_IS_EXECUTABLE)) return p;
    g_free(p);
  }
  return NULL;
}

static char *find_firmware_code(const char *arch) {
  if (!g_strcmp0(arch, "x86_64")) {
    const char *cands[] = {
      "/data/apps/rpk/usr/share/OVMF/OVMF_CODE.fd",
      "/usr/share/OVMF/OVMF_CODE.fd",
      "/usr/share/OVMF/OVMF_CODE_4M.fd",
      "/usr/share/ovmf/OVMF.fd",
      NULL
    };
    for (int i = 0; cands[i]; i++)
      if (g_file_test(cands[i], G_FILE_TEST_IS_REGULAR)) return g_strdup(cands[i]);
    return NULL;
  }
  const char *cands[] = {
    "/data/apps/rpk/usr/share/AAVMF/AAVMF_CODE.fd",
    "/data/apps/rpk/usr/share/qemu-efi-aarch64/QEMU_EFI.fd",
    "/usr/share/AAVMF/AAVMF_CODE.fd",
    "/usr/share/qemu-efi-aarch64/QEMU_EFI.fd",
    NULL
  };
  for (int i = 0; cands[i]; i++)
    if (g_file_test(cands[i], G_FILE_TEST_IS_REGULAR)) return g_strdup(cands[i]);
  return NULL;
}

static char *find_firmware_vars(const char *arch) {
  if (!g_strcmp0(arch, "x86_64")) {
    const char *cands[] = {
      "/data/apps/rpk/usr/share/OVMF/OVMF_VARS.fd",
      "/usr/share/OVMF/OVMF_VARS.fd",
      NULL
    };
    for (int i = 0; cands[i]; i++)
      if (g_file_test(cands[i], G_FILE_TEST_IS_REGULAR)) return g_strdup(cands[i]);
    return NULL;
  }
  const char *cands[] = {
    "/data/apps/rpk/usr/share/AAVMF/AAVMF_VARS.fd",
    "/usr/share/AAVMF/AAVMF_VARS.fd",
    NULL
  };
  for (int i = 0; cands[i]; i++)
    if (g_file_test(cands[i], G_FILE_TEST_IS_REGULAR)) return g_strdup(cands[i]);
  return NULL;
}

static gboolean vm_uses_kvm(const VmEntry *v) {
  return g_vm.host_kvm_ok && v && g_vm.host_arch && !g_strcmp0(v->arch, g_vm.host_arch);
}

static char *sanitize_vm_name(const char *raw) {
  GString *s = g_string_new(NULL);
  for (const char *p = raw ? raw : ""; *p; p++) {
    unsigned char ch = (unsigned char)*p;
    if (ch == '/' || ch == '\\' || ch == '\0' || ch < 32) continue;
    g_string_append_c(s, (char)ch);
  }
  g_strstrip(s->str);
  if (!*s->str || !strcmp(s->str, ".") || !strcmp(s->str, "..")) {
    g_string_assign(s, "Ma machine");
  }
  return g_string_free(s, FALSE);
}

static void vm_entry_free(gpointer p) {
  VmEntry *v = p;
  if (!v) return;
  g_free(v->name);
  g_free(v->dir);
  g_free(v->os_id);
  g_free(v->arch);
  g_free(v->iso_path);
  g_free(v->shared_dir);
  g_free(v->qmp_sock);
  g_free(v->err_note);
  g_free(v);
}

/* ---- Persistance JSON (~/Machines virtuelles/<nom>/config.json) --------- */

static gboolean vm_save_config(const VmEntry *v) {
  if (!v || !v->dir) return FALSE;
  g_mkdir_with_parents(v->dir, 0700);
  JsonBuilder *b = json_builder_new();
  json_builder_begin_object(b);
  json_builder_set_member_name(b, "name");        json_builder_add_string_value(b, v->name);
  json_builder_set_member_name(b, "os");          json_builder_add_string_value(b, v->os_id ? v->os_id : "custom");
  json_builder_set_member_name(b, "arch");        json_builder_add_string_value(b, v->arch ? v->arch : "aarch64");
  json_builder_set_member_name(b, "ram_mb");      json_builder_add_int_value(b, v->ram_mb);
  json_builder_set_member_name(b, "cpus");        json_builder_add_int_value(b, v->cpus);
  json_builder_set_member_name(b, "disk_gb");     json_builder_add_int_value(b, v->disk_gb);
  json_builder_set_member_name(b, "net_enabled"); json_builder_add_boolean_value(b, v->net_enabled);
  if (v->iso_path && *v->iso_path) {
    json_builder_set_member_name(b, "iso_path");
    json_builder_add_string_value(b, v->iso_path);
  }
  if (v->shared_dir && *v->shared_dir) {
    json_builder_set_member_name(b, "shared_dir");
    json_builder_add_string_value(b, v->shared_dir);
  }
  json_builder_end_object(b);

  JsonGenerator *gen = json_generator_new();
  JsonNode *root = json_builder_get_root(b);
  json_generator_set_root(gen, root);
  json_generator_set_pretty(gen, TRUE);
  char *data = json_generator_to_data(gen, NULL);
  char *cfg = g_build_filename(v->dir, "config.json", NULL);
  gboolean ok = g_file_set_contents(cfg, data, -1, NULL);
  g_free(cfg);
  g_free(data);
  json_node_free(root);
  g_object_unref(gen);
  g_object_unref(b);
  return ok;
}

static VmEntry *vm_load_from_dir(const char *dir) {
  char *cfg = g_build_filename(dir, "config.json", NULL);
  JsonParser *p = json_parser_new();
  if (!json_parser_load_from_file(p, cfg, NULL)) {
    g_free(cfg);
    g_object_unref(p);
    return NULL;
  }
  g_free(cfg);
  JsonNode *root = json_parser_get_root(p);
  if (!root || !JSON_NODE_HOLDS_OBJECT(root)) {
    g_object_unref(p);
    return NULL;
  }
  JsonObject *o = json_node_get_object(root);
  VmEntry *v = g_new0(VmEntry, 1);
  char *base = g_path_get_basename(dir);
  v->name = g_strdup(json_object_get_string_member_with_default(o, "name", base));
  g_free(base);
  v->dir = g_strdup(dir);
  v->os_id = g_strdup(json_object_get_string_member_with_default(o, "os", "custom"));
  v->arch = g_strdup(json_object_get_string_member_with_default(o, "arch", "aarch64"));
  v->ram_mb = (int)json_object_get_int_member_with_default(o, "ram_mb", 2048);
  v->cpus = (int)json_object_get_int_member_with_default(o, "cpus", 2);
  v->disk_gb = (int)json_object_get_int_member_with_default(o, "disk_gb", 20);
  v->net_enabled = json_object_get_boolean_member_with_default(o, "net_enabled", TRUE);
  if (json_object_has_member(o, "iso_path"))
    v->iso_path = g_strdup(json_object_get_string_member(o, "iso_path"));
  if (json_object_has_member(o, "shared_dir"))
    v->shared_dir = g_strdup(json_object_get_string_member(o, "shared_dir"));
  v->qmp_sock = g_build_filename(dir, "qmp.sock", NULL);
  v->state = VM_STOPPED;
  g_object_unref(p);
  return v;
}

/* ---- Communication QMP asynchrone (socket Unix privé) ------------------- */

typedef struct {
  char *sock_path;
  char *cmd_json;
  GSourceFunc done_cb;
  gpointer done_data;
} QmpJob;

static gpointer qmp_worker(gpointer data) {
  QmpJob *job = data;
  GSocketClient *client = g_socket_client_new();
  g_socket_client_set_timeout(client, 4);
  GSocketAddress *addr = g_unix_socket_address_new(job->sock_path);
  GSocketConnection *conn = g_socket_client_connect(client, G_SOCKET_CONNECTABLE(addr), NULL, NULL);
  if (conn) {
    GOutputStream *out = g_io_stream_get_output_stream(G_IO_STREAM(conn));
    GInputStream *in = g_io_stream_get_input_stream(G_IO_STREAM(conn));
    char buf[1024];
    /* Lire la bannière QMP puis négocier qmp_capabilities */
    (void)g_input_stream_read(in, buf, sizeof buf, NULL, NULL);
    const char *caps = "{\"execute\":\"qmp_capabilities\"}\n";
    g_output_stream_write_all(out, caps, strlen(caps), NULL, NULL, NULL);
    (void)g_input_stream_read(in, buf, sizeof buf, NULL, NULL);
    /* Envoyer la commande */
    g_output_stream_write_all(out, job->cmd_json, strlen(job->cmd_json), NULL, NULL, NULL);
    (void)g_input_stream_read(in, buf, sizeof buf, NULL, NULL);
    g_io_stream_close(G_IO_STREAM(conn), NULL, NULL);
    g_object_unref(conn);
  }
  g_object_unref(addr);
  g_object_unref(client);
  if (job->done_cb) g_idle_add(job->done_cb, job->done_data);
  g_free(job->sock_path);
  g_free(job->cmd_json);
  g_free(job);
  return NULL;
}

static void qmp_send_async(VmEntry *v, const char *cmd_json, GSourceFunc done_cb, gpointer done_data) {
  if (!v || !v->qmp_sock) return;
  QmpJob *job = g_new0(QmpJob, 1);
  job->sock_path = g_strdup(v->qmp_sock);
  job->cmd_json = g_strconcat(cmd_json, "\n", NULL);
  job->done_cb = done_cb;
  job->done_data = done_data;
  GThread *t = g_thread_new("ruxen-qmp", qmp_worker, job);
  g_thread_unref(t);
}

/* ---- Client VNC (RFB 3.8) léger embarqué dans la fenêtre ---------------- */

static gboolean rfb_read_exact(GInputStream *in, void *dst, gsize n) {
  gsize got = 0;
  return g_input_stream_read_all(in, dst, n, &got, NULL, NULL) && got == n;
}

static gboolean rfb_write_exact(GOutputStream *out, const void *src, gsize n) {
  if (!out) return FALSE;
  gsize put = 0;
  return g_output_stream_write_all(out, src, n, &put, NULL, NULL) && put == n;
}

static void vnc_request_update(VncClient *c, gboolean incremental) {
  if (!c->connected || !c->out) return;
  unsigned char req[10];
  req[0] = 3; /* FramebufferUpdateRequest */
  req[1] = incremental ? 1 : 0;
  req[2] = 0; req[3] = 0;
  req[4] = 0; req[5] = 0;
  req[6] = (unsigned char)((c->width >> 8) & 0xff);
  req[7] = (unsigned char)(c->width & 0xff);
  req[8] = (unsigned char)((c->height >> 8) & 0xff);
  req[9] = (unsigned char)(c->height & 0xff);
  rfb_write_exact(c->out, req, sizeof req);
}

static void vnc_send_key(VncClient *c, guint32 keysym, gboolean down) {
  g_mutex_lock(&c->lock);
  if (c->connected && c->out) {
    unsigned char msg[8] = {
      4, down ? 1 : 0, 0, 0,
      (unsigned char)((keysym >> 24) & 0xff),
      (unsigned char)((keysym >> 16) & 0xff),
      (unsigned char)((keysym >> 8) & 0xff),
      (unsigned char)(keysym & 0xff)
    };
    rfb_write_exact(c->out, msg, sizeof msg);
  }
  g_mutex_unlock(&c->lock);
}

static void vnc_send_pointer(VncClient *c, int mask, int x, int y) {
  g_mutex_lock(&c->lock);
  if (c->connected && c->out && c->width > 0 && c->height > 0) {
    x = CLAMP(x, 0, c->width - 1);
    y = CLAMP(y, 0, c->height - 1);
    unsigned char msg[6] = {
      5, (unsigned char)mask,
      (unsigned char)((x >> 8) & 0xff), (unsigned char)(x & 0xff),
      (unsigned char)((y >> 8) & 0xff), (unsigned char)(y & 0xff)
    };
    rfb_write_exact(c->out, msg, sizeof msg);
  }
  g_mutex_unlock(&c->lock);
}

static void vnc_send_clipboard(VncClient *c, const char *text) {
  if (!text) return;
  gsize len = strlen(text);
  if (len > 65536) len = 65536;
  g_mutex_lock(&c->lock);
  if (c->connected && c->out) {
    unsigned char hdr[8] = {
      6, 0, 0, 0,
      (unsigned char)((len >> 24) & 0xff),
      (unsigned char)((len >> 16) & 0xff),
      (unsigned char)((len >> 8) & 0xff),
      (unsigned char)(len & 0xff)
    };
    if (rfb_write_exact(c->out, hdr, sizeof hdr))
      rfb_write_exact(c->out, text, len);
  }
  g_mutex_unlock(&c->lock);
}

static gboolean vnc_set_host_clipboard_idle(gpointer data) {
  char *text = data;
  if (text && *text) {
    GtkClipboard *cb = gtk_clipboard_get(GDK_SELECTION_CLIPBOARD);
    gtk_clipboard_set_text(cb, text, -1);
  }
  g_free(text);
  return G_SOURCE_REMOVE;
}

static gpointer vnc_reader_thread(gpointer data) {
  VncClient *c = data;
  GSocketClient *sc = g_socket_client_new();
  g_socket_client_set_timeout(sc, 3);

  /* Attendre que QEMU ouvre le port VNC local (jusqu'à ~6 s) */
  GSocketConnection *conn = NULL;
  for (int tries = 0; tries < 24 && !c->stop_req; tries++) {
    conn = g_socket_client_connect_to_host(sc, "127.0.0.1", (guint16)c->port, NULL, NULL);
    if (conn) break;
    g_usleep(250000);
  }
  g_object_unref(sc);
  if (!conn || c->stop_req) {
    if (conn) g_object_unref(conn);
    c->running = FALSE;
    return NULL;
  }

  g_socket_set_timeout(g_socket_connection_get_socket(conn), 0);
  GInputStream *in = g_io_stream_get_input_stream(G_IO_STREAM(conn));
  GOutputStream *out = g_io_stream_get_output_stream(G_IO_STREAM(conn));

  /* Handshake RFB 3.8 */
  char ver[12];
  if (!rfb_read_exact(in, ver, 12)) goto done;
  if (!rfb_write_exact(out, "RFB 003.008\n", 12)) goto done;

  /* Sécurité : accepter type 1 (None, local 127.0.0.1 uniquement) */
  unsigned char nsec = 0;
  if (!rfb_read_exact(in, &nsec, 1) || nsec == 0) goto done;
  unsigned char *types = g_malloc(nsec);
  gboolean has_none = FALSE;
  if (rfb_read_exact(in, types, nsec)) {
    for (int i = 0; i < nsec; i++)
      if (types[i] == 1) has_none = TRUE;
  }
  g_free(types);
  if (!has_none) goto done;
  unsigned char chosen = 1;
  if (!rfb_write_exact(out, &chosen, 1)) goto done;
  guint32 sec_res = 1;
  if (!rfb_read_exact(in, &sec_res, 4) || g_ntohl(sec_res) != 0) goto done;

  /* ClientInit : shared = 1 */
  unsigned char shared = 1;
  if (!rfb_write_exact(out, &shared, 1)) goto done;

  /* ServerInit */
  unsigned char sinit[24];
  if (!rfb_read_exact(in, sinit, 24)) goto done;
  int w = (sinit[0] << 8) | sinit[1];
  int h = (sinit[2] << 8) | sinit[3];
  guint32 name_len = ((guint32)sinit[20] << 24) | ((guint32)sinit[21] << 16) |
                     ((guint32)sinit[22] << 8) | (guint32)sinit[23];
  if (name_len > 0 && name_len < 4096) {
    char *skip = g_malloc(name_len);
    (void)rfb_read_exact(in, skip, name_len);
    g_free(skip);
  }
  if (w <= 0 || h <= 0 || w > 4096 || h > 4096) goto done;

  g_mutex_lock(&c->lock);
  c->conn = conn;
  c->out = out;
  c->width = w;
  c->height = h;
  g_free(c->fb);
  c->fb = g_malloc0((gsize)w * (gsize)h * 4);
  c->connected = TRUE;
  g_mutex_unlock(&c->lock);

  /* SetPixelFormat : 32 bpp little-endian BGRX (format natif CAIRO_FORMAT_RGB24) */
  unsigned char pf[20] = {
    0, 0, 0, 0,
    32, 24, 0, 1, /* bpp=32, depth=24, little-endian=0, true-color=1 */
    0, 255, 0, 255, 0, 255, /* rmax, gmax, bmax = 255 */
    16, 8, 0,     /* rshift=16, gshift=8, bshift=0 => 0x00RRGGBB */
    0, 0, 0
  };
  if (!rfb_write_exact(out, pf, sizeof pf)) goto done;

  /* SetEncodings : Raw (0), CopyRect (1), DesktopSize (-223) */
  unsigned char enc[16] = {
    2, 0, 0, 3,
    0, 0, 0, 0,
    0, 0, 0, 1,
    0xff, 0xff, 0xff, 0x21
  };
  if (!rfb_write_exact(out, enc, sizeof enc)) goto done;

  vnc_request_update(c, FALSE);

  while (!c->stop_req) {
    unsigned char mtype = 0;
    if (!rfb_read_exact(in, &mtype, 1)) break;

    if (mtype == 0) {
      /* FramebufferUpdate */
      unsigned char hdr[3];
      if (!rfb_read_exact(in, hdr, 3)) break;
      int nrects = (hdr[1] << 8) | hdr[2];
      for (int r = 0; r < nrects; r++) {
        unsigned char rh[12];
        if (!rfb_read_exact(in, rh, 12)) goto done;
        int rx = (rh[0] << 8) | rh[1];
        int ry = (rh[2] << 8) | rh[3];
        int rw = (rh[4] << 8) | rh[5];
        int rh_px = (rh[6] << 8) | rh[7];
        gint32 etype = (gint32)(((guint32)rh[8] << 24) | ((guint32)rh[9] << 16) |
                                ((guint32)rh[10] << 8) | (guint32)rh[11]);

        if (etype == -223) {
          /* Redimensionnement dynamique (DesktopSize) */
          if (rw > 0 && rh_px > 0 && rw <= 4096 && rh_px <= 4096) {
            g_mutex_lock(&c->lock);
            c->width = rw;
            c->height = rh_px;
            g_free(c->fb);
            c->fb = g_malloc0((gsize)rw * (gsize)rh_px * 4);
            c->fb_dirty = TRUE;
            g_mutex_unlock(&c->lock);
          }
        } else if (etype == 0) {
          /* Raw */
          gsize bytes = (gsize)rw * (gsize)rh_px * 4;
          unsigned char *tmp = g_malloc(bytes);
          if (!rfb_read_exact(in, tmp, bytes)) { g_free(tmp); goto done; }
          g_mutex_lock(&c->lock);
          if (c->fb) {
            for (int y = 0; y < rh_px; y++) {
              if (ry + y < 0 || ry + y >= c->height) continue;
              int copy_w = MIN(rw, c->width - rx);
              if (copy_w > 0 && rx >= 0) {
                memcpy(c->fb + ((gsize)(ry + y) * (gsize)c->width + (gsize)rx) * 4,
                       tmp + (gsize)y * (gsize)rw * 4,
                       (gsize)copy_w * 4);
              }
            }
            c->fb_dirty = TRUE;
          }
          g_mutex_unlock(&c->lock);
          g_free(tmp);
        } else if (etype == 1) {
          /* CopyRect */
          unsigned char cp[4];
          if (!rfb_read_exact(in, cp, 4)) goto done;
          int sx = (cp[0] << 8) | cp[1];
          int sy = (cp[2] << 8) | cp[3];
          g_mutex_lock(&c->lock);
          if (c->fb && rw > 0 && rh_px > 0) {
            unsigned char *tmp = g_malloc((gsize)rw * (gsize)rh_px * 4);
            for (int y = 0; y < rh_px; y++) {
              if (sy + y >= 0 && sy + y < c->height && sx >= 0 && sx + rw <= c->width)
                memcpy(tmp + (gsize)y * (gsize)rw * 4,
                       c->fb + ((gsize)(sy + y) * (gsize)c->width + (gsize)sx) * 4,
                       (gsize)rw * 4);
            }
            for (int y = 0; y < rh_px; y++) {
              if (ry + y >= 0 && ry + y < c->height && rx >= 0 && rx + rw <= c->width)
                memcpy(c->fb + ((gsize)(ry + y) * (gsize)c->width + (gsize)rx) * 4,
                       tmp + (gsize)y * (gsize)rw * 4,
                       (gsize)rw * 4);
            }
            g_free(tmp);
            c->fb_dirty = TRUE;
          }
          g_mutex_unlock(&c->lock);
        } else {
          goto done;
        }
      }
      g_mutex_lock(&c->lock);
      vnc_request_update(c, TRUE);
      g_mutex_unlock(&c->lock);
    } else if (mtype == 1) {
      /* SetColourMapEntries : ignorer */
      unsigned char ch[5];
      if (!rfb_read_exact(in, ch, 5)) break;
      int n = (ch[3] << 8) | ch[4];
      unsigned char *skip = g_malloc((gsize)n * 6);
      gboolean ok = rfb_read_exact(in, skip, (gsize)n * 6);
      g_free(skip);
      if (!ok) break;
    } else if (mtype == 2) {
      /* Bell */
    } else if (mtype == 3) {
      /* ServerCutText : presse-papiers invité -> hôte */
      unsigned char ch[7];
      if (!rfb_read_exact(in, ch, 7)) break;
      guint32 len = ((guint32)ch[3] << 24) | ((guint32)ch[4] << 16) |
                    ((guint32)ch[5] << 8) | (guint32)ch[6];
      if (len > 0 && len <= 131072) {
        char *txt = g_malloc(len + 1);
        if (rfb_read_exact(in, txt, len)) {
          txt[len] = '\0';
          char *utf = g_utf8_make_valid(txt, (gssize)len);
          g_idle_add(vnc_set_host_clipboard_idle, utf);
        }
        g_free(txt);
      } else if (len > 131072) {
        break;
      }
    } else {
      break;
    }
  }

done:
  g_mutex_lock(&c->lock);
  c->connected = FALSE;
  c->out = NULL;
  if (c->conn) {
    g_io_stream_close(G_IO_STREAM(c->conn), NULL, NULL);
    g_object_unref(c->conn);
    c->conn = NULL;
  }
  c->running = FALSE;
  g_mutex_unlock(&c->lock);
  return NULL;
}

static void vnc_disconnect(void) {
  g_mutex_lock(&g_vm.vnc.lock);
  g_vm.vnc.stop_req = TRUE;
  if (g_vm.vnc.conn)
    g_io_stream_close(G_IO_STREAM(g_vm.vnc.conn), NULL, NULL);
  g_mutex_unlock(&g_vm.vnc.lock);
  if (g_vm.vnc.thread) {
    g_thread_join(g_vm.vnc.thread);
    g_vm.vnc.thread = NULL;
  }
  g_vm.vnc.vm = NULL;
}

static void vnc_connect(VmEntry *v) {
  vnc_disconnect();
  g_mutex_lock(&g_vm.vnc.lock);
  g_vm.vnc.stop_req = FALSE;
  g_vm.vnc.running = TRUE;
  g_vm.vnc.connected = FALSE;
  g_vm.vnc.port = 5900 + v->vnc_display;
  g_vm.vnc.vm = v;
  g_vm.vnc.fb_dirty = TRUE;
  g_mutex_unlock(&g_vm.vnc.lock);
  g_vm.vnc.thread = g_thread_new("ruxen-vnc", vnc_reader_thread, &g_vm.vnc);
}

static gboolean vnc_redraw_tick(gpointer unused) {
  (void)unused;
  if (g_vm.console_area && g_vm.vnc.fb_dirty) {
    g_vm.vnc.fb_dirty = FALSE;
    gtk_widget_queue_draw(g_vm.console_area);
  }
  return G_SOURCE_CONTINUE;
}

static void vnc_save_preview_png(VmEntry *v) {
  if (!v || !v->dir) return;
  g_mutex_lock(&g_vm.vnc.lock);
  if (g_vm.vnc.fb && g_vm.vnc.width > 0 && g_vm.vnc.height > 0) {
    cairo_surface_t *surf = cairo_image_surface_create_for_data(
        g_vm.vnc.fb, CAIRO_FORMAT_RGB24, g_vm.vnc.width, g_vm.vnc.height, g_vm.vnc.width * 4);
    char *png = g_build_filename(v->dir, "preview.png", NULL);
    cairo_surface_write_to_png(surf, png);
    g_free(png);
    cairo_surface_destroy(surf);
  }
  g_mutex_unlock(&g_vm.vnc.lock);
}

/* ---- Rendu et événements de l'écran intégré ----------------------------- */

static void compute_console_transform(GtkWidget *w, double *ox, double *oy, double *scale) {
  int aw = gtk_widget_get_allocated_width(w);
  int ah = gtk_widget_get_allocated_height(w);
  if (g_vm.vnc.width <= 0 || g_vm.vnc.height <= 0 || aw <= 0 || ah <= 0) {
    *ox = 0; *oy = 0; *scale = 1.0;
    return;
  }
  double sx = (double)aw / (double)g_vm.vnc.width;
  double sy = (double)ah / (double)g_vm.vnc.height;
  *scale = MIN(sx, sy);
  *ox = (aw - g_vm.vnc.width * (*scale)) / 2.0;
  *oy = (ah - g_vm.vnc.height * (*scale)) / 2.0;
}

static gboolean on_console_draw(GtkWidget *w, cairo_t *cr, gpointer unused) {
  (void)unused;
  int aw = gtk_widget_get_allocated_width(w);
  int ah = gtk_widget_get_allocated_height(w);
  cairo_set_source_rgb(cr, 0.06, 0.07, 0.10);
  cairo_rectangle(cr, 0, 0, aw, ah);
  cairo_fill(cr);

  g_mutex_lock(&g_vm.vnc.lock);
  if (g_vm.vnc.connected && g_vm.vnc.fb && g_vm.vnc.width > 0 && g_vm.vnc.height > 0) {
    double ox, oy, sc;
    compute_console_transform(w, &ox, &oy, &sc);
    cairo_surface_t *surf = cairo_image_surface_create_for_data(
        g_vm.vnc.fb, CAIRO_FORMAT_RGB24, g_vm.vnc.width, g_vm.vnc.height, g_vm.vnc.width * 4);
    cairo_save(cr);
    cairo_translate(cr, ox, oy);
    cairo_scale(cr, sc, sc);
    cairo_set_source_surface(cr, surf, 0, 0);
    cairo_pattern_set_filter(cairo_get_source(cr), CAIRO_FILTER_BILINEAR);
    cairo_paint(cr);
    cairo_restore(cr);
    cairo_surface_destroy(surf);
  } else {
    cairo_set_source_rgb(cr, 0.90, 0.89, 0.86);
    cairo_select_font_face(cr, "Sans", CAIRO_FONT_SLANT_NORMAL, CAIRO_FONT_WEIGHT_BOLD);
    cairo_set_font_size(cr, 16);
    const char *msg = (g_vm.active_vm && g_vm.active_vm->state == VM_STOPPED)
                          ? "Machine arrêtée"
                          : "Démarrage de l’affichage de la machine virtuelle…";
    cairo_text_extents_t ext;
    cairo_text_extents(cr, msg, &ext);
    cairo_move_to(cr, (aw - ext.width) / 2.0, ah / 2.0);
    cairo_show_text(cr, msg);
  }
  g_mutex_unlock(&g_vm.vnc.lock);
  return TRUE;
}

static void console_pointer_event(GtkWidget *w, double ex, double ey, int mask) {
  double ox, oy, sc;
  g_mutex_lock(&g_vm.vnc.lock);
  compute_console_transform(w, &ox, &oy, &sc);
  g_mutex_unlock(&g_vm.vnc.lock);
  if (sc <= 0.0) return;
  int vx = (int)((ex - ox) / sc);
  int vy = (int)((ey - oy) / sc);
  vnc_send_pointer(&g_vm.vnc, mask, vx, vy);
}

static gboolean on_console_motion(GtkWidget *w, GdkEventMotion *e, gpointer unused) {
  (void)unused;
  console_pointer_event(w, e->x, e->y, g_vm.vnc.mouse_mask);
  return TRUE;
}

static gboolean on_console_button(GtkWidget *w, GdkEventButton *e, gpointer unused) {
  (void)unused;
  gtk_widget_grab_focus(w);
  int bit = (e->button == 1) ? 1 : (e->button == 2) ? 2 : (e->button == 3) ? 4 : 0;
  if (e->type == GDK_BUTTON_PRESS) g_vm.vnc.mouse_mask |= bit;
  else if (e->type == GDK_BUTTON_RELEASE) g_vm.vnc.mouse_mask &= ~bit;
  console_pointer_event(w, e->x, e->y, g_vm.vnc.mouse_mask);
  return TRUE;
}

static gboolean on_console_scroll(GtkWidget *w, GdkEventScroll *e, gpointer unused) {
  (void)unused;
  int bit = (e->direction == GDK_SCROLL_UP) ? 8 : (e->direction == GDK_SCROLL_DOWN) ? 16 : 0;
  if (bit) {
    console_pointer_event(w, e->x, e->y, g_vm.vnc.mouse_mask | bit);
    console_pointer_event(w, e->x, e->y, g_vm.vnc.mouse_mask);
  }
  return TRUE;
}

static gboolean on_console_key(GtkWidget *w, GdkEventKey *e, gpointer unused) {
  (void)w; (void)unused;
  gboolean down = (e->type == GDK_KEY_PRESS);
  vnc_send_key(&g_vm.vnc, e->keyval, down);
  return TRUE;
}

/* ---- Lancement / arrêt / pause d'une VM (QEMU) -------------------------- */

static void rebuild_library_cards(void);
static void update_console_controls(void);

static int allocate_vnc_display(void) {
  for (int d = 0; d < 64; d++) {
    gboolean used = FALSE;
    for (guint i = 0; i < g_vm.vms->len; i++) {
      VmEntry *v = g_ptr_array_index(g_vm.vms, i);
      if (v->state != VM_STOPPED && v->vnc_display == d) { used = TRUE; break; }
    }
    if (!used) return d;
  }
  return 0;
}

static void on_qemu_exited(GPid pid, gint status, gpointer data) {
  (void)status;
  VmEntry *v = data;
  g_spawn_close_pid(pid);
  if (g_vm.active_vm == v) {
    vnc_save_preview_png(v);
    vnc_disconnect();
  }
  v->qemu_pid = 0;
  v->state = VM_STOPPED;
  if (v->qmp_sock) g_unlink(v->qmp_sock);
  rebuild_library_cards();
  update_console_controls();
  if (g_vm.console_area) gtk_widget_queue_draw(g_vm.console_area);
  gtk_label_set_text(GTK_LABEL(g_vm.status_lbl), "Machine virtuelle arrêtée.");
}

static void vm_start(VmEntry *v) {
  if (!v || v->state != VM_STOPPED) return;

  const char *bin_name = !g_strcmp0(v->arch, "x86_64") ? "qemu-system-x86_64" : "qemu-system-aarch64";
  char *qemu = find_tool(bin_name);
  if (!qemu) {
    GtkWidget *d = gtk_message_dialog_new(
        GTK_WINDOW(g_vm.win), GTK_DIALOG_MODAL, GTK_MESSAGE_INFO, GTK_BUTTONS_CLOSE,
        "Moteur de machines virtuelles non installé");
    gtk_message_dialog_format_secondary_text(
        GTK_MESSAGE_DIALOG(d),
        "Installez le paquet optionnel « Machines virtuelles » dans la Boutique Ruxen "
        "pour démarrer « %s ».", v->name);
    gtk_dialog_run(GTK_DIALOG(d));
    gtk_widget_destroy(d);
    return;
  }

  char *disk = g_build_filename(v->dir, "disk.qcow2", NULL);
  if (!g_file_test(disk, G_FILE_TEST_IS_REGULAR)) {
    g_free(disk);
    g_free(qemu);
    gtk_label_set_text(GTK_LABEL(g_vm.status_lbl), "Disque virtuel introuvable.");
    return;
  }

  v->vnc_display = allocate_vnc_display();
  g_unlink(v->qmp_sock);

  gboolean use_kvm = vm_uses_kvm(v);
  GPtrArray *argv = g_ptr_array_new_with_free_func(g_free);
  g_ptr_array_add(argv, qemu);

  if (!g_strcmp0(v->arch, "x86_64")) {
    g_ptr_array_add(argv, g_strdup("-machine"));
    g_ptr_array_add(argv, g_strdup(use_kvm ? "q35,accel=kvm" : "q35,accel=tcg"));
    g_ptr_array_add(argv, g_strdup("-cpu"));
    g_ptr_array_add(argv, g_strdup(use_kvm ? "host" : "max"));
  } else {
    g_ptr_array_add(argv, g_strdup("-machine"));
    g_ptr_array_add(argv, g_strdup(use_kvm ? "virt,accel=kvm,gic-version=max" : "virt,accel=tcg"));
    g_ptr_array_add(argv, g_strdup("-cpu"));
    g_ptr_array_add(argv, g_strdup(use_kvm ? "host" : "cortex-a72"));
  }

  g_ptr_array_add(argv, g_strdup("-smp"));
  g_ptr_array_add(argv, g_strdup_printf("%d", CLAMP(v->cpus, 1, 16)));
  g_ptr_array_add(argv, g_strdup("-m"));
  g_ptr_array_add(argv, g_strdup_printf("%d", CLAMP(v->ram_mb, 512, 32768)));

  /* Firmware UEFI si présent */
  char *fw_code = find_firmware_code(v->arch);
  char *fw_vars_tpl = find_firmware_vars(v->arch);
  if (fw_code) {
    g_ptr_array_add(argv, g_strdup("-drive"));
    g_ptr_array_add(argv, g_strdup_printf("if=pflash,format=raw,readonly=on,file=%s", fw_code));
    if (fw_vars_tpl) {
      char *local_vars = g_build_filename(v->dir, "efi-vars.fd", NULL);
      if (!g_file_test(local_vars, G_FILE_TEST_IS_REGULAR)) {
        GFile *s = g_file_new_for_path(fw_vars_tpl);
        GFile *d = g_file_new_for_path(local_vars);
        g_file_copy(s, d, G_FILE_COPY_NONE, NULL, NULL, NULL, NULL);
        g_object_unref(s);
        g_object_unref(d);
      }
      g_ptr_array_add(argv, g_strdup("-drive"));
      g_ptr_array_add(argv, g_strdup_printf("if=pflash,format=raw,file=%s", local_vars));
      g_free(local_vars);
    }
  }
  g_free(fw_code);
  g_free(fw_vars_tpl);

  /* Disque principal VirtIO */
  g_ptr_array_add(argv, g_strdup("-drive"));
  g_ptr_array_add(argv, g_strdup_printf("file=%s,if=virtio,format=qcow2", disk));
  g_free(disk);

  /* Image ISO d'installation optionnelle */
  if (v->iso_path && *v->iso_path && g_file_test(v->iso_path, G_FILE_TEST_IS_REGULAR)) {
    g_ptr_array_add(argv, g_strdup("-drive"));
    g_ptr_array_add(argv, g_strdup_printf("file=%s,media=cdrom,readonly=on,if=none,id=cd0", v->iso_path));
    g_ptr_array_add(argv, g_strdup("-device"));
    g_ptr_array_add(argv, g_strdup("virtio-scsi-pci,id=scsi0"));
    g_ptr_array_add(argv, g_strdup("-device"));
    g_ptr_array_add(argv, g_strdup("scsi-cd,drive=cd0"));
  }

  /* Affichage + USB clavier/souris absolue */
  g_ptr_array_add(argv, g_strdup("-device"));
  g_ptr_array_add(argv, g_strdup("virtio-gpu-pci"));
  g_ptr_array_add(argv, g_strdup("-device"));
  g_ptr_array_add(argv, g_strdup("qemu-xhci"));
  g_ptr_array_add(argv, g_strdup("-device"));
  g_ptr_array_add(argv, g_strdup("usb-kbd"));
  g_ptr_array_add(argv, g_strdup("-device"));
  g_ptr_array_add(argv, g_strdup("usb-tablet"));

  /* Réseau utilisateur (aucun privilège root requis) */
  if (v->net_enabled) {
    g_ptr_array_add(argv, g_strdup("-netdev"));
    g_ptr_array_add(argv, g_strdup("user,id=net0"));
    g_ptr_array_add(argv, g_strdup("-device"));
    g_ptr_array_add(argv, g_strdup("virtio-net-pci,netdev=net0"));
  } else {
    g_ptr_array_add(argv, g_strdup("-nic"));
    g_ptr_array_add(argv, g_strdup("none"));
  }

  /* Dossier partagé optionnel (VirtIO-9p, montable dans l'invité par mount -t 9p ruxen-share) */
  if (v->shared_dir && *v->shared_dir && g_file_test(v->shared_dir, G_FILE_TEST_IS_DIR)) {
    g_ptr_array_add(argv, g_strdup("-virtfs"));
    g_ptr_array_add(argv, g_strdup_printf("local,path=%s,mount_tag=ruxen-share,security_model=none", v->shared_dir));
  }

  /* Serveur VNC local (127.0.0.1 uniquement) et socket QMP privé */
  g_ptr_array_add(argv, g_strdup("-vnc"));
  g_ptr_array_add(argv, g_strdup_printf("127.0.0.1:%d", v->vnc_display));
  g_ptr_array_add(argv, g_strdup("-qmp"));
  g_ptr_array_add(argv, g_strdup_printf("unix:%s,server=on,wait=off", v->qmp_sock));
  g_ptr_array_add(argv, NULL);

  GError *err = NULL;
  GPid pid = 0;
  if (!g_spawn_async(v->dir, (char **)argv->pdata, NULL, G_SPAWN_DO_NOT_REAP_CHILD,
                     NULL, NULL, &pid, &err)) {
    gtk_label_set_text(GTK_LABEL(g_vm.status_lbl), err ? err->message : "Démarrage impossible.");
    g_clear_error(&err);
    g_ptr_array_free(argv, TRUE);
    return;
  }
  g_ptr_array_free(argv, TRUE);

  v->qemu_pid = pid;
  v->state = VM_RUNNING;
  g_child_watch_add(pid, on_qemu_exited, v);

  /* Basculer vers la vue Console intégrée */
  g_vm.active_vm = v;
  vnc_connect(v);
  update_console_controls();
  rebuild_library_cards();
  gtk_stack_set_visible_child_name(GTK_STACK(g_vm.stack), "console");
  gtk_widget_show(g_vm.back_btn);
  gtk_widget_hide(g_vm.new_btn);
  gtk_widget_grab_focus(g_vm.console_area);
}

/* ---- Gestion des instantanés (qemu-img / QMP asynchrone) ---------------- */

typedef struct {
  VmEntry *vm;
  GtkWidget *dlg;
  GtkWidget *list_box;
  GtkWidget *status_lbl;
} SnapDlgCtx;

static void snap_refresh(SnapDlgCtx *ctx);

static void snap_op_done(GObject *src, GAsyncResult *res, gpointer data) {
  SnapDlgCtx *ctx = data;
  char *out = NULL, *err = NULL;
  g_subprocess_communicate_utf8_finish(G_SUBPROCESS(src), res, &out, &err, NULL);
  if (GTK_IS_DIALOG(ctx->dlg)) {
    gtk_label_set_text(GTK_LABEL(ctx->status_lbl),
                       (err && *err) ? err : "Instantanés mis à jour.");
    snap_refresh(ctx);
  }
  g_free(out);
  g_free(err);
}

static void on_snap_action(GtkButton *btn, gpointer data) {
  SnapDlgCtx *ctx = data;
  const char *op = g_object_get_data(G_OBJECT(btn), "snap-op");
  const char *snap_name = g_object_get_data(G_OBJECT(btn), "snap-name");
  if (!ctx || !ctx->vm || !op || !snap_name) return;

  if (ctx->vm->state != VM_STOPPED) {
    /* À chaud via QMP human-monitor-command */
    const char *hmp = !strcmp(op, "apply") ? "loadvm" : "delvm";
    char *cmd = g_strdup_printf("{\"execute\":\"human-monitor-command\",\"arguments\":{\"command-line\":\"%s %s\"}}",
                                hmp, snap_name);
    qmp_send_async(ctx->vm, cmd, NULL, NULL);
    g_free(cmd);
    gtk_label_set_text(GTK_LABEL(ctx->status_lbl), "Commande d’instantané envoyée à la machine active.");
    return;
  }

  char *qimg = find_tool("qemu-img");
  if (!qimg) return;
  char *disk = g_build_filename(ctx->vm->dir, "disk.qcow2", NULL);
  const char *flag = !strcmp(op, "apply") ? "-a" : "-d";
  const char *argv[] = { qimg, "snapshot", flag, snap_name, disk, NULL };
  GSubprocess *p = g_subprocess_newv(argv, G_SUBPROCESS_FLAGS_STDOUT_PIPE | G_SUBPROCESS_FLAGS_STDERR_PIPE, NULL);
  g_free(disk);
  g_free(qimg);
  if (p) {
    gtk_label_set_text(GTK_LABEL(ctx->status_lbl), "Opération en cours…");
    g_subprocess_communicate_utf8_async(p, NULL, NULL, snap_op_done, ctx);
    g_object_unref(p);
  }
}

static void snap_list_done(GObject *src, GAsyncResult *res, gpointer data) {
  SnapDlgCtx *ctx = data;
  char *out = NULL;
  g_subprocess_communicate_utf8_finish(G_SUBPROCESS(src), res, &out, NULL, NULL);
  if (!GTK_IS_DIALOG(ctx->dlg)) { g_free(out); return; }

  GList *kids = gtk_container_get_children(GTK_CONTAINER(ctx->list_box));
  for (GList *it = kids; it; it = it->next) gtk_widget_destroy(GTK_WIDGET(it->data));
  g_list_free(kids);

  int count = 0;
  if (out) {
    char **lines = g_strsplit(out, "\n", -1);
    for (int i = 0; lines[i]; i++) {
      /* Format qemu-img snapshot -l : ID  TAG  VM_SIZE  DATE  TIME ... */
      char *l = g_strstrip(lines[i]);
      if (!*l || !g_ascii_isdigit(l[0])) continue;
      char **cols = g_strsplit_set(l, " \t", -1);
      char *tag = NULL;
      int seen = 0;
      for (int c = 0; cols[c]; c++) {
        if (!*cols[c]) continue;
        if (seen == 1) { tag = cols[c]; break; }
        seen++;
      }
      if (tag && *tag) {
        GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
        gtk_container_set_border_width(GTK_CONTAINER(row), 6);
        GtkWidget *lbl = gtk_label_new(tag);
        gtk_widget_set_halign(lbl, GTK_ALIGN_START);
        gtk_box_pack_start(GTK_BOX(row), lbl, TRUE, TRUE, 0);

        GtkWidget *btn_apply = gtk_button_new_with_label("Restaurer");
        g_object_set_data(G_OBJECT(btn_apply), "snap-op", (gpointer)"apply");
        g_object_set_data_full(G_OBJECT(btn_apply), "snap-name", g_strdup(tag), g_free);
        g_signal_connect(btn_apply, "clicked", G_CALLBACK(on_snap_action), ctx);

        GtkWidget *btn_del = gtk_button_new_with_label("Supprimer");
        g_object_set_data(G_OBJECT(btn_del), "snap-op", (gpointer)"delete");
        g_object_set_data_full(G_OBJECT(btn_del), "snap-name", g_strdup(tag), g_free);
        g_signal_connect(btn_del, "clicked", G_CALLBACK(on_snap_action), ctx);

        gtk_box_pack_end(GTK_BOX(row), btn_del, FALSE, FALSE, 0);
        gtk_box_pack_end(GTK_BOX(row), btn_apply, FALSE, FALSE, 0);
        gtk_box_pack_start(GTK_BOX(ctx->list_box), row, FALSE, FALSE, 0);
        count++;
      }
      g_strfreev(cols);
    }
    g_strfreev(lines);
  }
  g_free(out);

  if (count == 0) {
    GtkWidget *empty = gtk_label_new("Aucun instantané enregistré pour cette machine.");
    gtk_style_context_add_class(gtk_widget_get_style_context(empty), "muted");
    gtk_box_pack_start(GTK_BOX(ctx->list_box), empty, FALSE, FALSE, 8);
  }
  gtk_widget_show_all(ctx->list_box);
}

static void snap_refresh(SnapDlgCtx *ctx) {
  char *qimg = find_tool("qemu-img");
  if (!qimg) return;
  char *disk = g_build_filename(ctx->vm->dir, "disk.qcow2", NULL);
  const char *argv[] = { qimg, "snapshot", "-l", disk, NULL };
  GSubprocess *p = g_subprocess_newv(argv, G_SUBPROCESS_FLAGS_STDOUT_PIPE | G_SUBPROCESS_FLAGS_STDERR_PIPE, NULL);
  g_free(disk);
  g_free(qimg);
  if (p) {
    g_subprocess_communicate_utf8_async(p, NULL, NULL, snap_list_done, ctx);
    g_object_unref(p);
  }
}

static void on_snap_create_clicked(GtkButton *btn, gpointer data) {
  SnapDlgCtx *ctx = data;
  GtkWidget *entry = g_object_get_data(G_OBJECT(btn), "snap-entry");
  const char *raw = gtk_entry_get_text(GTK_ENTRY(entry));
  GString *safe = g_string_new(NULL);
  for (const char *p = raw ? raw : ""; *p; p++)
    if (g_ascii_isalnum(*p) || *p == '-' || *p == '_') g_string_append_c(safe, *p);
  if (!safe->len) g_string_printf(safe, "point-%ld", (long)time(NULL));

  if (ctx->vm->state != VM_STOPPED) {
    char *cmd = g_strdup_printf("{\"execute\":\"human-monitor-command\",\"arguments\":{\"command-line\":\"savevm %s\"}}",
                                safe->str);
    qmp_send_async(ctx->vm, cmd, NULL, NULL);
    g_free(cmd);
    gtk_label_set_text(GTK_LABEL(ctx->status_lbl), "Instantané demandé sur la machine active.");
    g_string_free(safe, TRUE);
    return;
  }

  char *qimg = find_tool("qemu-img");
  if (qimg) {
    char *disk = g_build_filename(ctx->vm->dir, "disk.qcow2", NULL);
    const char *argv[] = { qimg, "snapshot", "-c", safe->str, disk, NULL };
    GSubprocess *p = g_subprocess_newv(argv, G_SUBPROCESS_FLAGS_STDOUT_PIPE | G_SUBPROCESS_FLAGS_STDERR_PIPE, NULL);
    g_free(disk);
    g_free(qimg);
    if (p) {
      gtk_label_set_text(GTK_LABEL(ctx->status_lbl), "Création de l’instantané…");
      g_subprocess_communicate_utf8_async(p, NULL, NULL, snap_op_done, ctx);
      g_object_unref(p);
    }
  }
  g_string_free(safe, TRUE);
  gtk_entry_set_text(GTK_ENTRY(entry), "");
}

static void show_snapshots_dialog(VmEntry *v) {
  if (!v) return;
  GtkWidget *dlg = gtk_dialog_new_with_buttons(
      "Instantanés", GTK_WINDOW(g_vm.win), GTK_DIALOG_MODAL,
      "Fermer", GTK_RESPONSE_CLOSE, NULL);
  gtk_window_set_default_size(GTK_WINDOW(dlg), 480, 340);
  GtkWidget *area = gtk_dialog_get_content_area(GTK_DIALOG(dlg));
  gtk_container_set_border_width(GTK_CONTAINER(area), 14);
  gtk_box_set_spacing(GTK_BOX(area), 10);

  SnapDlgCtx *ctx = g_new0(SnapDlgCtx, 1);
  ctx->vm = v;
  ctx->dlg = dlg;

  GtkWidget *add_row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
  GtkWidget *entry = gtk_entry_new();
  gtk_entry_set_placeholder_text(GTK_ENTRY(entry), "Nom du nouvel instantané (ex. avant-mise-a-jour)");
  GtkWidget *add_btn = gtk_button_new_with_label("Créer un instantané");
  gtk_style_context_add_class(gtk_widget_get_style_context(add_btn), "suggested-action");
  g_object_set_data(G_OBJECT(add_btn), "snap-entry", entry);
  g_signal_connect(add_btn, "clicked", G_CALLBACK(on_snap_create_clicked), ctx);
  gtk_box_pack_start(GTK_BOX(add_row), entry, TRUE, TRUE, 0);
  gtk_box_pack_end(GTK_BOX(add_row), add_btn, FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(area), add_row, FALSE, FALSE, 0);

  GtkWidget *scroll = gtk_scrolled_window_new(NULL, NULL);
  ctx->list_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
  gtk_container_add(GTK_CONTAINER(scroll), ctx->list_box);
  gtk_box_pack_start(GTK_BOX(area), scroll, TRUE, TRUE, 0);

  ctx->status_lbl = gtk_label_new("Un instantané sauvegarde l’état du disque pour revenir en arrière.");
  gtk_style_context_add_class(gtk_widget_get_style_context(ctx->status_lbl), "muted");
  gtk_widget_set_halign(ctx->status_lbl, GTK_ALIGN_START);
  gtk_box_pack_start(GTK_BOX(area), ctx->status_lbl, FALSE, FALSE, 0);

  gtk_widget_show_all(dlg);
  snap_refresh(ctx);
  gtk_dialog_run(GTK_DIALOG(dlg));
  gtk_widget_destroy(dlg);
  g_free(ctx);
}

/* ---- Assistant « Nouvelle machine » ------------------------------------- */

typedef struct {
  VmEntry *vm;
} CreateDiskCtx;

static void on_create_disk_done(GObject *src, GAsyncResult *res, gpointer data) {
  CreateDiskCtx *ctx = data;
  char *out = NULL, *err = NULL;
  gboolean ok = g_subprocess_communicate_utf8_finish(G_SUBPROCESS(src), res, &out, &err, NULL) &&
                g_subprocess_get_successful(G_SUBPROCESS(src));
  if (ok) {
    vm_save_config(ctx->vm);
    g_ptr_array_add(g_vm.vms, ctx->vm);
    rebuild_library_cards();
    char *msg = g_strdup_printf("Machine « %s » prête (%d Go).", ctx->vm->name, ctx->vm->disk_gb);
    gtk_label_set_text(GTK_LABEL(g_vm.status_lbl), msg);
    g_free(msg);
  } else {
    char *msg = g_strdup_printf("Création du disque échouée : %s", (err && *err) ? err : "vérifiez le paquet Machines virtuelles.");
    gtk_label_set_text(GTK_LABEL(g_vm.status_lbl), msg);
    g_free(msg);
    vm_entry_free(ctx->vm);
  }
  g_free(out);
  g_free(err);
  g_free(ctx);
}

typedef struct {
  GtkWidget *name_entry;
  GtkWidget *arch_combo;
  GtkWidget *ram_spin;
  GtkWidget *cpu_spin;
  GtkWidget *disk_spin;
  GtkWidget *summary_lbl;
} VmWizardWidgets;

static void on_tpl_combo_changed(GtkComboBox *combo, gpointer data) {
  VmWizardWidgets *w = data;
  const char *id = gtk_combo_box_get_active_id(combo);
  if (!id || !w) return;
  for (guint i = 0; i < G_N_ELEMENTS(VM_TEMPLATES); i++) {
    if (!strcmp(VM_TEMPLATES[i].id, id)) {
      gtk_entry_set_text(GTK_ENTRY(w->name_entry), VM_TEMPLATES[i].label);
      gtk_combo_box_set_active_id(GTK_COMBO_BOX(w->arch_combo), VM_TEMPLATES[i].arch);
      gtk_spin_button_set_value(GTK_SPIN_BUTTON(w->ram_spin), VM_TEMPLATES[i].ram_mb);
      gtk_spin_button_set_value(GTK_SPIN_BUTTON(w->cpu_spin), VM_TEMPLATES[i].cpus);
      gtk_spin_button_set_value(GTK_SPIN_BUTTON(w->disk_spin), VM_TEMPLATES[i].disk_gb);
      gtk_label_set_text(GTK_LABEL(w->summary_lbl), VM_TEMPLATES[i].summary);
      break;
    }
  }
}

static void on_new_vm_clicked(GtkButton *b, gpointer unused) {
  (void)b; (void)unused;
  GtkWidget *dlg = gtk_dialog_new_with_buttons(
      "Nouvelle machine virtuelle", GTK_WINDOW(g_vm.win), GTK_DIALOG_MODAL,
      "Annuler", GTK_RESPONSE_CANCEL,
      "Créer la machine", GTK_RESPONSE_ACCEPT, NULL);
  gtk_window_set_default_size(GTK_WINDOW(dlg), 540, 540);
  GtkWidget *area = gtk_dialog_get_content_area(GTK_DIALOG(dlg));
  gtk_container_set_border_width(GTK_CONTAINER(area), 18);
  gtk_box_set_spacing(GTK_BOX(area), 10);

  GtkWidget *grid = gtk_grid_new();
  gtk_grid_set_row_spacing(GTK_GRID(grid), 10);
  gtk_grid_set_column_spacing(GTK_GRID(grid), 12);
  gtk_box_pack_start(GTK_BOX(area), grid, TRUE, TRUE, 0);

  int row = 0;
  GtkWidget *tpl_combo = gtk_combo_box_text_new();
  for (guint i = 0; i < G_N_ELEMENTS(VM_TEMPLATES); i++)
    gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(tpl_combo), VM_TEMPLATES[i].id, VM_TEMPLATES[i].label);
  gtk_combo_box_set_active_id(GTK_COMBO_BOX(tpl_combo), "debian");
  gtk_grid_attach(GTK_GRID(grid), gtk_label_new("Modèle de système"), 0, row, 1, 1);
  gtk_grid_attach(GTK_GRID(grid), tpl_combo, 1, row++, 1, 1);

  GtkWidget *summary_lbl = gtk_label_new(VM_TEMPLATES[1].summary);
  gtk_label_set_line_wrap(GTK_LABEL(summary_lbl), TRUE);
  gtk_widget_set_halign(summary_lbl, GTK_ALIGN_START);
  gtk_style_context_add_class(gtk_widget_get_style_context(summary_lbl), "muted");
  gtk_grid_attach(GTK_GRID(grid), summary_lbl, 1, row++, 1, 1);

  GtkWidget *name_entry = gtk_entry_new();
  gtk_entry_set_text(GTK_ENTRY(name_entry), "Debian");
  gtk_widget_set_hexpand(name_entry, TRUE);
  gtk_grid_attach(GTK_GRID(grid), gtk_label_new("Nom de la machine"), 0, row, 1, 1);
  gtk_grid_attach(GTK_GRID(grid), name_entry, 1, row++, 1, 1);

  GtkWidget *iso_btn = gtk_file_chooser_button_new("Choisir une image ISO…", GTK_FILE_CHOOSER_ACTION_OPEN);
  GtkFileFilter *flt = gtk_file_filter_new();
  gtk_file_filter_set_name(flt, "Images disque (*.iso, *.img)");
  gtk_file_filter_add_pattern(flt, "*.iso");
  gtk_file_filter_add_pattern(flt, "*.img");
  gtk_file_chooser_add_filter(GTK_FILE_CHOOSER(iso_btn), flt);
  gtk_grid_attach(GTK_GRID(grid), gtk_label_new("Image d’installation (ISO)"), 0, row, 1, 1);
  gtk_grid_attach(GTK_GRID(grid), iso_btn, 1, row++, 1, 1);

  GtkWidget *arch_combo = gtk_combo_box_text_new();
  gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(arch_combo), "aarch64", "ARM 64 bits (rapide / natif)");
  gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(arch_combo), "x86_64", "PC x86_64 (émulé, plus lent)");
  gtk_combo_box_set_active_id(GTK_COMBO_BOX(arch_combo), "aarch64");
  gtk_grid_attach(GTK_GRID(grid), gtk_label_new("Architecture"), 0, row, 1, 1);
  gtk_grid_attach(GTK_GRID(grid), arch_combo, 1, row++, 1, 1);

  GtkWidget *ram_spin = gtk_spin_button_new_with_range(512, 16384, 512);
  gtk_spin_button_set_value(GTK_SPIN_BUTTON(ram_spin), 2048);
  gtk_grid_attach(GTK_GRID(grid), gtk_label_new("Mémoire vive (Mo)"), 0, row, 1, 1);
  gtk_grid_attach(GTK_GRID(grid), ram_spin, 1, row++, 1, 1);

  GtkWidget *cpu_spin = gtk_spin_button_new_with_range(1, 8, 1);
  gtk_spin_button_set_value(GTK_SPIN_BUTTON(cpu_spin), 2);
  gtk_grid_attach(GTK_GRID(grid), gtk_label_new("Processeurs"), 0, row, 1, 1);
  gtk_grid_attach(GTK_GRID(grid), cpu_spin, 1, row++, 1, 1);

  GtkWidget *disk_spin = gtk_spin_button_new_with_range(8, 256, 4);
  gtk_spin_button_set_value(GTK_SPIN_BUTTON(disk_spin), 20);
  gtk_grid_attach(GTK_GRID(grid), gtk_label_new("Taille du disque (Go)"), 0, row, 1, 1);
  gtk_grid_attach(GTK_GRID(grid), disk_spin, 1, row++, 1, 1);

  GtkWidget *net_switch = gtk_switch_new();
  gtk_switch_set_active(GTK_SWITCH(net_switch), TRUE);
  gtk_widget_set_halign(net_switch, GTK_ALIGN_START);
  gtk_grid_attach(GTK_GRID(grid), gtk_label_new("Partager la connexion Internet"), 0, row, 1, 1);
  gtk_grid_attach(GTK_GRID(grid), net_switch, 1, row++, 1, 1);

  GtkWidget *share_btn = gtk_file_chooser_button_new("Aucun dossier partagé", GTK_FILE_CHOOSER_ACTION_SELECT_FOLDER);
  gtk_grid_attach(GTK_GRID(grid), gtk_label_new("Dossier partagé (optionnel)"), 0, row, 1, 1);
  gtk_grid_attach(GTK_GRID(grid), share_btn, 1, row++, 1, 1);

  VmWizardWidgets wiz = { name_entry, arch_combo, ram_spin, cpu_spin, disk_spin, summary_lbl };
  g_signal_connect(tpl_combo, "changed", G_CALLBACK(on_tpl_combo_changed), &wiz);

  GtkWidget *note = gtk_label_new(
      g_vm.host_kvm_ok
          ? "La virtualisation matérielle est disponible pour les machines ARM 64 bits."
          : "Plus lent : la virtualisation matérielle n’est pas disponible sur cette machine (émulation logicielle).");
  gtk_label_set_line_wrap(GTK_LABEL(note), TRUE);
  gtk_style_context_add_class(gtk_widget_get_style_context(note), "muted");
  gtk_box_pack_start(GTK_BOX(area), note, FALSE, FALSE, 6);

  GtkWidget *ok_btn = gtk_dialog_get_widget_for_response(GTK_DIALOG(dlg), GTK_RESPONSE_ACCEPT);
  if (ok_btn)
    gtk_style_context_add_class(gtk_widget_get_style_context(ok_btn), "suggested-action");

  gtk_widget_show_all(dlg);
  if (gtk_dialog_run(GTK_DIALOG(dlg)) == GTK_RESPONSE_ACCEPT) {
    char *clean = sanitize_vm_name(gtk_entry_get_text(GTK_ENTRY(name_entry)));
    char *root = vms_root_dir();
    char *dir = g_build_filename(root, clean, NULL);
    g_free(root);

    VmEntry *v = g_new0(VmEntry, 1);
    v->name = clean;
    v->dir = dir;
    v->os_id = g_strdup(gtk_combo_box_get_active_id(GTK_COMBO_BOX(tpl_combo)));
    v->arch = g_strdup(gtk_combo_box_get_active_id(GTK_COMBO_BOX(arch_combo)));
    v->ram_mb = gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(ram_spin));
    v->cpus = gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(cpu_spin));
    v->disk_gb = gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(disk_spin));
    v->net_enabled = gtk_switch_get_active(GTK_SWITCH(net_switch));
    v->iso_path = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(iso_btn));
    v->shared_dir = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(share_btn));
    v->qmp_sock = g_build_filename(v->dir, "qmp.sock", NULL);
    g_mkdir_with_parents(v->dir, 0700);

    char *qimg = find_tool("qemu-img");
    if (qimg) {
      char *disk = g_build_filename(v->dir, "disk.qcow2", NULL);
      char *size = g_strdup_printf("%dG", v->disk_gb);
      const char *argv[] = { qimg, "create", "-f", "qcow2", disk, size, NULL };
      GSubprocess *p = g_subprocess_newv(argv, G_SUBPROCESS_FLAGS_STDOUT_PIPE | G_SUBPROCESS_FLAGS_STDERR_PIPE, NULL);
      g_free(disk);
      g_free(size);
      g_free(qimg);
      if (p) {
        CreateDiskCtx *ctx = g_new0(CreateDiskCtx, 1);
        ctx->vm = v;
        gtk_label_set_text(GTK_LABEL(g_vm.status_lbl), "Création du disque virtuel…");
        g_subprocess_communicate_utf8_async(p, NULL, NULL, on_create_disk_done, ctx);
        g_object_unref(p);
      } else {
        vm_entry_free(v);
      }
    } else {
      /* Enregistrer la configuration même si le paquet QEMU n'est pas encore installé */
      vm_save_config(v);
      g_ptr_array_add(g_vm.vms, v);
      rebuild_library_cards();
      gtk_label_set_text(GTK_LABEL(g_vm.status_lbl),
                         "Configuration enregistrée. Installez « Machines virtuelles » dans la Boutique pour créer le disque et démarrer.");
    }
  }
  gtk_widget_destroy(dlg);
}

/* ---- Actions des cartes et de la console -------------------------------- */

static void remove_dir_recursive_safe(const char *dir, const char *root) {
  if (!dir || !root || !g_str_has_prefix(dir, root) || strlen(dir) <= strlen(root) + 1)
    return;
  GDir *d = g_dir_open(dir, 0, NULL);
  if (!d) return;
  const char *fn;
  while ((fn = g_dir_read_name(d))) {
    char *child = g_build_filename(dir, fn, NULL);
    if (g_file_test(child, G_FILE_TEST_IS_DIR) && !g_file_test(child, G_FILE_TEST_IS_SYMLINK))
      remove_dir_recursive_safe(child, root);
    else
      g_unlink(child);
    g_free(child);
  }
  g_dir_close(d);
  g_rmdir(dir);
}

static void on_card_start(GtkButton *b, gpointer data) {
  (void)b;
  VmEntry *v = data;
  if (v->state == VM_STOPPED) {
    vm_start(v);
  } else {
    g_vm.active_vm = v;
    vnc_connect(v);
    update_console_controls();
    gtk_stack_set_visible_child_name(GTK_STACK(g_vm.stack), "console");
    gtk_widget_show(g_vm.back_btn);
    gtk_widget_hide(g_vm.new_btn);
  }
}

static void on_card_snaps(GtkButton *b, gpointer data) {
  (void)b;
  show_snapshots_dialog((VmEntry *)data);
}

static void on_card_delete(GtkButton *b, gpointer data) {
  (void)b;
  VmEntry *v = data;
  if (!v) return;
  if (v->state != VM_STOPPED) {
    gtk_label_set_text(GTK_LABEL(g_vm.status_lbl), "Arrêtez la machine avant de la supprimer.");
    return;
  }
  GtkWidget *d = gtk_message_dialog_new(
      GTK_WINDOW(g_vm.win), GTK_DIALOG_MODAL, GTK_MESSAGE_WARNING, GTK_BUTTONS_OK_CANCEL,
      "Supprimer la machine « %s » ?", v->name);
  gtk_message_dialog_format_secondary_text(
      GTK_MESSAGE_DIALOG(d),
      "Son disque virtuel et ses instantanés dans ~/Machines virtuelles/%s seront définitivement effacés.",
      v->name);
  if (gtk_dialog_run(GTK_DIALOG(d)) == GTK_RESPONSE_OK) {
    char *root = vms_root_dir();
    remove_dir_recursive_safe(v->dir, root);
    g_free(root);
    g_ptr_array_remove(g_vm.vms, v);
    rebuild_library_cards();
  }
  gtk_widget_destroy(d);
}

static void on_back_to_library(GtkButton *b, gpointer unused) {
  (void)b; (void)unused;
  if (g_vm.fullscreen) {
    gtk_window_unfullscreen(GTK_WINDOW(g_vm.win));
    g_vm.fullscreen = FALSE;
  }
  if (g_vm.active_vm) vnc_save_preview_png(g_vm.active_vm);
  vnc_disconnect();
  g_vm.active_vm = NULL;
  gtk_stack_set_visible_child_name(GTK_STACK(g_vm.stack), "library");
  gtk_widget_hide(g_vm.back_btn);
  gtk_widget_show(g_vm.new_btn);
  rebuild_library_cards();
}

static void on_console_pause_clicked(GtkButton *b, gpointer unused) {
  (void)b; (void)unused;
  VmEntry *v = g_vm.active_vm;
  if (!v || v->state == VM_STOPPED) return;
  if (v->state == VM_RUNNING) {
    qmp_send_async(v, "{\"execute\":\"stop\"}", NULL, NULL);
    v->state = VM_PAUSED;
  } else {
    qmp_send_async(v, "{\"execute\":\"cont\"}", NULL, NULL);
    v->state = VM_RUNNING;
  }
  update_console_controls();
}

static void on_console_stop_clicked(GtkButton *b, gpointer unused) {
  (void)b; (void)unused;
  VmEntry *v = g_vm.active_vm;
  if (!v || v->state == VM_STOPPED) return;
  GtkWidget *d = gtk_message_dialog_new(
      GTK_WINDOW(g_vm.win), GTK_DIALOG_MODAL, GTK_MESSAGE_QUESTION, GTK_BUTTONS_CANCEL,
      "Arrêter « %s » ?", v->name);
  gtk_dialog_add_button(GTK_DIALOG(d), "Arrêt propre", 1);
  gtk_dialog_add_button(GTK_DIALOG(d), "Forcer l’arrêt", 2);
  int r = gtk_dialog_run(GTK_DIALOG(d));
  gtk_widget_destroy(d);
  if (r == 1) {
    qmp_send_async(v, "{\"execute\":\"system_powerdown\"}", NULL, NULL);
    gtk_label_set_text(GTK_LABEL(g_vm.status_lbl), "Signal d’extinction envoyé au système invité…");
  } else if (r == 2) {
    qmp_send_async(v, "{\"execute\":\"quit\"}", NULL, NULL);
    if (v->qemu_pid > 0) kill(v->qemu_pid, SIGTERM);
  }
}

static void on_console_clip_clicked(GtkButton *b, gpointer unused) {
  (void)b; (void)unused;
  GtkClipboard *cb = gtk_clipboard_get(GDK_SELECTION_CLIPBOARD);
  char *txt = gtk_clipboard_wait_for_text(cb);
  if (txt) {
    vnc_send_clipboard(&g_vm.vnc, txt);
    gtk_label_set_text(GTK_LABEL(g_vm.status_lbl), "Presse-papiers envoyé vers la machine virtuelle.");
    g_free(txt);
  }
}

static void on_console_cad_clicked(GtkButton *b, gpointer unused) {
  (void)b; (void)unused;
  vnc_send_key(&g_vm.vnc, 0xffe3, TRUE);  /* Control_L */
  vnc_send_key(&g_vm.vnc, 0xffe9, TRUE);  /* Alt_L */
  vnc_send_key(&g_vm.vnc, 0xffff, TRUE);  /* Delete */
  vnc_send_key(&g_vm.vnc, 0xffff, FALSE);
  vnc_send_key(&g_vm.vnc, 0xffe9, FALSE);
  vnc_send_key(&g_vm.vnc, 0xffe3, FALSE);
}

static void on_console_fs_clicked(GtkButton *b, gpointer unused) {
  (void)b; (void)unused;
  g_vm.fullscreen = !g_vm.fullscreen;
  if (g_vm.fullscreen) gtk_window_fullscreen(GTK_WINDOW(g_vm.win));
  else gtk_window_unfullscreen(GTK_WINDOW(g_vm.win));
}

static void on_console_snap_clicked(GtkButton *b, gpointer unused) {
  (void)b; (void)unused;
  show_snapshots_dialog(g_vm.active_vm);
}

static void update_console_controls(void) {
  VmEntry *v = g_vm.active_vm;
  if (!v) return;
  gtk_label_set_text(GTK_LABEL(g_vm.console_title), v->name);
  char *sub = g_strdup_printf("%s · %d Mo RAM · %d CPU",
                              !g_strcmp0(v->arch, "x86_64") ? "PC x86_64" : "ARM 64 bits",
                              v->ram_mb, v->cpus);
  gtk_label_set_text(GTK_LABEL(g_vm.console_sub), sub);
  g_free(sub);

  gboolean kvm = vm_uses_kvm(v);
  gtk_label_set_text(GTK_LABEL(g_vm.console_accel_lbl),
                     kvm ? "Accélération matérielle active"
                         : "Plus lent : la virtualisation matérielle n’est pas disponible");
  gtk_button_set_label(GTK_BUTTON(g_vm.console_pause_btn),
                       v->state == VM_PAUSED ? "Reprendre" : "Suspendre");

  char *det = g_strdup_printf("Processeur : %s · Accélération : %s · Écran : local (port %d) · Dossier : %s%s%s",
                              v->arch, kvm ? "matérielle" : "logicielle",
                              5900 + v->vnc_display, v->dir,
                              (v->shared_dir && *v->shared_dir) ? " · Partage 9p (tag ruxen-share) : " : "",
                              (v->shared_dir && *v->shared_dir) ? v->shared_dir : "");
  gtk_label_set_text(GTK_LABEL(g_vm.console_details_lbl), det);
  g_free(det);
}

/* ---- Cartes de la bibliothèque ------------------------------------------ */

static gboolean draw_vm_thumb(GtkWidget *w, cairo_t *cr, gpointer data) {
  VmEntry *v = data;
  int W = gtk_widget_get_allocated_width(w);
  int H = gtk_widget_get_allocated_height(w);
  double r = 10.0;
  cairo_new_sub_path(cr);
  cairo_arc(cr, W - r, r, r, -G_PI / 2, 0);
  cairo_arc(cr, W - r, H - r, r, 0, G_PI / 2);
  cairo_arc(cr, r, H - r, r, G_PI / 2, G_PI);
  cairo_arc(cr, r, r, r, G_PI, 3 * G_PI / 2);
  cairo_close_path(cr);
  cairo_clip(cr);

  char *png = g_build_filename(v->dir, "preview.png", NULL);
  GdkPixbuf *pix = g_file_test(png, G_FILE_TEST_IS_REGULAR)
                       ? gdk_pixbuf_new_from_file_at_scale(png, W, H, FALSE, NULL)
                       : NULL;
  g_free(png);
  if (pix) {
    gdk_cairo_set_source_pixbuf(cr, pix, 0, 0);
    cairo_paint(cr);
    g_object_unref(pix);
  } else {
    cairo_set_source_rgb(cr, 0.08, 0.09, 0.12);
    cairo_paint(cr);
    cairo_set_source_rgba(cr, 0.89, 0.61, 0.18, 0.22);
    cairo_arc(cr, W * 0.85, H * 0.20, 48, 0, 2 * G_PI);
    cairo_fill(cr);
    cairo_set_source_rgb(cr, 0.96, 0.95, 0.92);
    cairo_select_font_face(cr, "Sans", CAIRO_FONT_SLANT_NORMAL, CAIRO_FONT_WEIGHT_BOLD);
    cairo_set_font_size(cr, 15);
    cairo_move_to(cr, 14, H - 16);
    cairo_show_text(cr, v->name);
  }
  return FALSE;
}

static void rebuild_library_cards(void) {
  if (!g_vm.flow_box) return;
  GList *kids = gtk_container_get_children(GTK_CONTAINER(g_vm.flow_box));
  for (GList *it = kids; it; it = it->next) gtk_widget_destroy(GTK_WIDGET(it->data));
  g_list_free(kids);

  if (g_vm.vms->len == 0) {
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    gtk_widget_set_margin_top(box, 42);
    GtkWidget *t = gtk_label_new("Aucune machine virtuelle pour le moment");
    gtk_style_context_add_class(gtk_widget_get_style_context(t), "vm-title");
    GtkWidget *s = gtk_label_new("Cliquez sur « + Nouvelle machine » pour installer Debian, Ubuntu, Fedora, Windows 11 ARM ou Ruxen OS.");
    gtk_style_context_add_class(gtk_widget_get_style_context(s), "muted");
    gtk_box_pack_start(GTK_BOX(box), t, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box), s, FALSE, FALSE, 0);
    gtk_flow_box_insert(GTK_FLOW_BOX(g_vm.flow_box), box, -1);
    gtk_widget_show_all(g_vm.flow_box);
    return;
  }

  for (guint i = 0; i < g_vm.vms->len; i++) {
    VmEntry *v = g_ptr_array_index(g_vm.vms, i);
    GtkWidget *card = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_style_context_add_class(gtk_widget_get_style_context(card), "vm-card");
    gtk_widget_set_size_request(card, 270, -1);

    GtkWidget *thumb = gtk_drawing_area_new();
    gtk_widget_set_size_request(thumb, 240, 128);
    g_signal_connect(thumb, "draw", G_CALLBACK(draw_vm_thumb), v);
    gtk_box_pack_start(GTK_BOX(card), thumb, FALSE, FALSE, 0);

    GtkWidget *hdr = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    GtkWidget *nm = gtk_label_new(v->name);
    gtk_style_context_add_class(gtk_widget_get_style_context(nm), "vm-title");
    gtk_widget_set_halign(nm, GTK_ALIGN_START);
    gtk_label_set_ellipsize(GTK_LABEL(nm), PANGO_ELLIPSIZE_END);

    const char *st_txt = v->state == VM_RUNNING ? "En cours" :
                         v->state == VM_PAUSED  ? "En pause" : "Arrêtée";
    const char *st_cls = v->state == VM_RUNNING ? "vm-badge-run" :
                         v->state == VM_PAUSED  ? "vm-badge-pause" : "vm-badge-stop";
    GtkWidget *badge = gtk_label_new(st_txt);
    gtk_style_context_add_class(gtk_widget_get_style_context(badge), st_cls);
    gtk_box_pack_start(GTK_BOX(hdr), nm, TRUE, TRUE, 0);
    gtk_box_pack_end(GTK_BOX(hdr), badge, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(card), hdr, FALSE, FALSE, 0);

    char *meta = g_strdup_printf("%s · %d Mo RAM · %d CPU · %d Go",
                                 !g_strcmp0(v->arch, "x86_64") ? "PC x86_64 (émulé)" : "ARM 64 bits",
                                 v->ram_mb, v->cpus, v->disk_gb);
    GtkWidget *ml = gtk_label_new(meta);
    gtk_widget_set_halign(ml, GTK_ALIGN_START);
    gtk_style_context_add_class(gtk_widget_get_style_context(ml), "muted");
    gtk_box_pack_start(GTK_BOX(card), ml, FALSE, FALSE, 0);
    g_free(meta);

    GtkWidget *acts = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    GtkWidget *play = gtk_button_new_with_label(v->state == VM_STOPPED ? "Démarrer" : "Afficher");
    gtk_style_context_add_class(gtk_widget_get_style_context(play), "suggested-action");
    g_signal_connect(play, "clicked", G_CALLBACK(on_card_start), v);

    GtkWidget *snaps = gtk_button_new_with_label("Instantanés");
    g_signal_connect(snaps, "clicked", G_CALLBACK(on_card_snaps), v);

    GtkWidget *del = gtk_button_new_from_icon_name("user-trash-symbolic", GTK_ICON_SIZE_MENU);
    gtk_widget_set_tooltip_text(del, "Supprimer cette machine");
    g_signal_connect(del, "clicked", G_CALLBACK(on_card_delete), v);

    gtk_box_pack_start(GTK_BOX(acts), play, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(acts), snaps, FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(acts), del, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(card), acts, FALSE, FALSE, 2);

    gtk_flow_box_insert(GTK_FLOW_BOX(g_vm.flow_box), card, -1);
  }
  gtk_widget_show_all(g_vm.flow_box);
}

static void load_all_vms(void) {
  g_ptr_array_set_size(g_vm.vms, 0);
  char *root = vms_root_dir();
  GDir *d = g_dir_open(root, 0, NULL);
  if (d) {
    const char *fn;
    while ((fn = g_dir_read_name(d))) {
      char *sub = g_build_filename(root, fn, NULL);
      if (g_file_test(sub, G_FILE_TEST_IS_DIR)) {
        VmEntry *v = vm_load_from_dir(sub);
        if (v) g_ptr_array_add(g_vm.vms, v);
      }
      g_free(sub);
    }
    g_dir_close(d);
  }
  g_free(root);
}

static void on_install_vms_pkg(GtkButton *b, gpointer unused) {
  (void)b; (void)unused;
  g_spawn_command_line_async("/usr/bin/ruxen-desktop --store", NULL);
}

/* ---- Construction de la fenêtre ----------------------------------------- */

static void on_activate(GtkApplication *app, gpointer unused) {
  (void)unused;
  if (g_vm.win) {
    gtk_window_present(GTK_WINDOW(g_vm.win));
    return;
  }

  struct utsname u;
  uname(&u);
  g_vm.host_arch = g_strdup(u.machine);
  g_vm.host_kvm_ok = (access("/dev/kvm", R_OK | W_OK) == 0);
  g_vm.vms = g_ptr_array_new_with_free_func(vm_entry_free);
  g_mutex_init(&g_vm.vnc.lock);

  g_vm.win = gtk_application_window_new(app);
  gtk_window_set_title(GTK_WINDOW(g_vm.win), "Machines virtuelles");

  GtkCssProvider *css = gtk_css_provider_new();
  gtk_css_provider_load_from_data(css, VM_CSS, -1, NULL);
  gtk_style_context_add_provider_for_screen(gdk_screen_get_default(),
                                            GTK_STYLE_PROVIDER(css),
                                            GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
  g_object_unref(css);

  g_vm.header = gtk_header_bar_new();
  gtk_header_bar_set_title(GTK_HEADER_BAR(g_vm.header), "Machines virtuelles");

  g_vm.back_btn = gtk_button_new_with_label("← Bibliothèque");
  gtk_widget_set_no_show_all(g_vm.back_btn, TRUE);
  g_signal_connect(g_vm.back_btn, "clicked", G_CALLBACK(on_back_to_library), NULL);
  gtk_header_bar_pack_start(GTK_HEADER_BAR(g_vm.header), g_vm.back_btn);

  g_vm.new_btn = gtk_button_new_with_label("+ Nouvelle machine");
  gtk_style_context_add_class(gtk_widget_get_style_context(g_vm.new_btn), "suggested-action");
  g_signal_connect(g_vm.new_btn, "clicked", G_CALLBACK(on_new_vm_clicked), NULL);
  gtk_header_bar_pack_start(GTK_HEADER_BAR(g_vm.header), g_vm.new_btn);

  gtk_window_set_titlebar(GTK_WINDOW(g_vm.win), g_vm.header);
  rx_window_setup(GTK_WINDOW(g_vm.win), GTK_HEADER_BAR(g_vm.header), 1020, 680);

  GtkWidget *outer = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
  gtk_container_add(GTK_CONTAINER(g_vm.win), outer);

  /* Bandeau paquet QEMU absent (si optionnel pas encore installé) */
  char *qemu = find_tool("qemu-system-aarch64");
  if (!qemu) {
    g_vm.pkg_banner = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    gtk_style_context_add_class(gtk_widget_get_style_context(g_vm.pkg_banner), "banner-info");
    GtkWidget *lbl = gtk_label_new(
        "Le moteur de machines virtuelles est un composant optionnel. "
        "Installez « Machines virtuelles » depuis la Boutique pour lancer vos systèmes.");
    gtk_label_set_line_wrap(GTK_LABEL(lbl), TRUE);
    gtk_widget_set_halign(lbl, GTK_ALIGN_START);
    GtkWidget *btn = gtk_button_new_with_label("Ouvrir la Boutique");
    gtk_style_context_add_class(gtk_widget_get_style_context(btn), "suggested-action");
    g_signal_connect(btn, "clicked", G_CALLBACK(on_install_vms_pkg), NULL);
    gtk_box_pack_start(GTK_BOX(g_vm.pkg_banner), lbl, TRUE, TRUE, 0);
    gtk_box_pack_end(GTK_BOX(g_vm.pkg_banner), btn, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(outer), g_vm.pkg_banner, FALSE, FALSE, 0);
  }
  g_free(qemu);

  /* Bandeau virtualisation matérielle indisponible */
  if (!g_vm.host_kvm_ok) {
    g_vm.banner_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_style_context_add_class(gtk_widget_get_style_context(g_vm.banner_box), "banner-warn");
    g_vm.banner_lbl = gtk_label_new(
        "Plus lent : la virtualisation matérielle n’est pas disponible sur cet ordinateur. "
        "Les machines fonctionneront par émulation logicielle.");
    gtk_label_set_line_wrap(GTK_LABEL(g_vm.banner_lbl), TRUE);
    gtk_widget_set_halign(g_vm.banner_lbl, GTK_ALIGN_START);
    gtk_box_pack_start(GTK_BOX(g_vm.banner_box), g_vm.banner_lbl, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(outer), g_vm.banner_box, FALSE, FALSE, 0);
  }

  g_vm.stack = gtk_stack_new();
  gtk_stack_set_transition_type(GTK_STACK(g_vm.stack), GTK_STACK_TRANSITION_TYPE_CROSSFADE);
  gtk_box_pack_start(GTK_BOX(outer), g_vm.stack, TRUE, TRUE, 0);

  /* Page 1 : Bibliothèque */
  GtkWidget *lib_scroll = gtk_scrolled_window_new(NULL, NULL);
  gtk_style_context_add_class(gtk_widget_get_style_context(lib_scroll), "page-scroll");
  gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(lib_scroll),
                                 GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
  g_vm.flow_box = gtk_flow_box_new();
  gtk_flow_box_set_selection_mode(GTK_FLOW_BOX(g_vm.flow_box), GTK_SELECTION_NONE);
  gtk_flow_box_set_row_spacing(GTK_FLOW_BOX(g_vm.flow_box), 14);
  gtk_flow_box_set_column_spacing(GTK_FLOW_BOX(g_vm.flow_box), 14);
  gtk_container_set_border_width(GTK_CONTAINER(g_vm.flow_box), 20);
  gtk_widget_set_valign(g_vm.flow_box, GTK_ALIGN_START);
  gtk_container_add(GTK_CONTAINER(lib_scroll), g_vm.flow_box);
  gtk_stack_add_named(GTK_STACK(g_vm.stack), lib_scroll, "library");

  /* Page 2 : Console intégrée */
  GtkWidget *cons = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
  GtkWidget *cbar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
  gtk_style_context_add_class(gtk_widget_get_style_context(cbar), "console-bar");

  GtkWidget *info_col = gtk_box_new(GTK_ORIENTATION_VERTICAL, 1);
  g_vm.console_title = gtk_label_new("");
  gtk_widget_set_halign(g_vm.console_title, GTK_ALIGN_START);
  g_vm.console_sub = gtk_label_new("");
  gtk_widget_set_halign(g_vm.console_sub, GTK_ALIGN_START);
  g_vm.console_accel_lbl = gtk_label_new("");
  gtk_widget_set_halign(g_vm.console_accel_lbl, GTK_ALIGN_START);
  gtk_box_pack_start(GTK_BOX(info_col), g_vm.console_title, FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(info_col), g_vm.console_sub, FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(info_col), g_vm.console_accel_lbl, FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(cbar), info_col, TRUE, TRUE, 0);

  g_vm.console_pause_btn = gtk_button_new_with_label("Suspendre");
  g_signal_connect(g_vm.console_pause_btn, "clicked", G_CALLBACK(on_console_pause_clicked), NULL);
  g_vm.console_snap_btn = gtk_button_new_with_label("Instantanés");
  g_signal_connect(g_vm.console_snap_btn, "clicked", G_CALLBACK(on_console_snap_clicked), NULL);
  GtkWidget *clip_btn = gtk_button_new_with_label("Coller le presse-papiers");
  g_signal_connect(clip_btn, "clicked", G_CALLBACK(on_console_clip_clicked), NULL);
  GtkWidget *cad_btn = gtk_button_new_with_label("Ctrl+Alt+Suppr");
  g_signal_connect(cad_btn, "clicked", G_CALLBACK(on_console_cad_clicked), NULL);
  g_vm.console_fs_btn = gtk_button_new_with_label("Plein écran");
  g_signal_connect(g_vm.console_fs_btn, "clicked", G_CALLBACK(on_console_fs_clicked), NULL);
  g_vm.console_stop_btn = gtk_button_new_with_label("Arrêter");
  gtk_style_context_add_class(gtk_widget_get_style_context(g_vm.console_stop_btn), "destructive-action");
  g_signal_connect(g_vm.console_stop_btn, "clicked", G_CALLBACK(on_console_stop_clicked), NULL);

  gtk_box_pack_start(GTK_BOX(cbar), g_vm.console_pause_btn, FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(cbar), g_vm.console_snap_btn, FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(cbar), clip_btn, FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(cbar), cad_btn, FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(cbar), g_vm.console_fs_btn, FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(cbar), g_vm.console_stop_btn, FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(cons), cbar, FALSE, FALSE, 0);

  g_vm.console_area = gtk_drawing_area_new();
  gtk_style_context_add_class(gtk_widget_get_style_context(g_vm.console_area), "console-canvas");
  gtk_widget_set_can_focus(g_vm.console_area, TRUE);
  gtk_widget_add_events(g_vm.console_area,
                        GDK_POINTER_MOTION_MASK | GDK_BUTTON_PRESS_MASK |
                        GDK_BUTTON_RELEASE_MASK | GDK_SCROLL_MASK |
                        GDK_KEY_PRESS_MASK | GDK_KEY_RELEASE_MASK);
  g_signal_connect(g_vm.console_area, "draw", G_CALLBACK(on_console_draw), NULL);
  g_signal_connect(g_vm.console_area, "motion-notify-event", G_CALLBACK(on_console_motion), NULL);
  g_signal_connect(g_vm.console_area, "button-press-event", G_CALLBACK(on_console_button), NULL);
  g_signal_connect(g_vm.console_area, "button-release-event", G_CALLBACK(on_console_button), NULL);
  g_signal_connect(g_vm.console_area, "scroll-event", G_CALLBACK(on_console_scroll), NULL);
  g_signal_connect(g_vm.console_area, "key-press-event", G_CALLBACK(on_console_key), NULL);
  g_signal_connect(g_vm.console_area, "key-release-event", G_CALLBACK(on_console_key), NULL);
  gtk_box_pack_start(GTK_BOX(cons), g_vm.console_area, TRUE, TRUE, 0);

  /* Volet Détails replié par défaut (jargon technique hors de l'écran principal) */
  GtkWidget *exp = gtk_expander_new("Détails techniques");
  g_vm.console_details_lbl = gtk_label_new("");
  gtk_label_set_line_wrap(GTK_LABEL(g_vm.console_details_lbl), TRUE);
  gtk_widget_set_halign(g_vm.console_details_lbl, GTK_ALIGN_START);
  gtk_style_context_add_class(gtk_widget_get_style_context(g_vm.console_details_lbl), "muted");
  gtk_container_add(GTK_CONTAINER(exp), g_vm.console_details_lbl);
  gtk_box_pack_start(GTK_BOX(cons), exp, FALSE, FALSE, 4);

  gtk_stack_add_named(GTK_STACK(g_vm.stack), cons, "console");

  g_vm.status_lbl = gtk_label_new("Machines enregistrées dans ~/Machines virtuelles");
  gtk_widget_set_halign(g_vm.status_lbl, GTK_ALIGN_START);
  gtk_widget_set_margin_start(g_vm.status_lbl, 14);
  gtk_widget_set_margin_top(g_vm.status_lbl, 6);
  gtk_widget_set_margin_bottom(g_vm.status_lbl, 6);
  gtk_style_context_add_class(gtk_widget_get_style_context(g_vm.status_lbl), "muted");
  gtk_box_pack_start(GTK_BOX(outer), g_vm.status_lbl, FALSE, FALSE, 0);

  load_all_vms();
  rebuild_library_cards();
  g_vm.vnc_redraw_id = g_timeout_add(33, vnc_redraw_tick, NULL);
  gtk_widget_show_all(g_vm.win);
}

static void on_shutdown(GApplication *app, gpointer unused) {
  (void)app; (void)unused;
  if (g_vm.vnc_redraw_id) g_source_remove(g_vm.vnc_redraw_id);
  vnc_disconnect();
  if (g_vm.vms) {
    for (guint i = 0; i < g_vm.vms->len; i++) {
      VmEntry *v = g_ptr_array_index(g_vm.vms, i);
      if (v->qemu_pid > 0) kill(v->qemu_pid, SIGTERM);
    }
    g_ptr_array_free(g_vm.vms, TRUE);
  }
  g_free(g_vm.vnc.fb);
  g_free(g_vm.host_arch);
}

int main(int argc, char **argv) {
  GtkApplication *app = gtk_application_new("org.ruxen.VMs", G_APPLICATION_DEFAULT_FLAGS);
  g_vm.app = app;
  g_signal_connect(app, "activate", G_CALLBACK(on_activate), NULL);
  g_signal_connect(app, "shutdown", G_CALLBACK(on_shutdown), NULL);
  int rc = g_application_run(G_APPLICATION(app), argc, argv);
  g_object_unref(app);
  return rc;
}
