#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <pwd.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef __linux__
#include <sys/mount.h>
#include <sys/swap.h>
#endif
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#ifndef SWAP_FLAG_PREFER
#define SWAP_FLAG_PREFER 0x8000
#define SWAP_FLAG_PRIO_MASK 0x7fff
#define SWAP_FLAG_PRIO_SHIFT 0
#endif
#ifdef __APPLE__
extern int clearenv(void); /* absent des en-têtes du SDK macOS */
#endif
/* Small, fixed-command bridge for the first local administrator (UID 1000).
 * No arbitrary executable, path, environment or shell command is accepted.
 * Network subcommands forward to /etc/ruxen-network with validated arguments ;
 * the Wi-Fi password travels on stdin, never in argv. */

static int valid_ssid(const char *p) {
  size_t n = strlen(p);
  if (n < 1 || n > 32)
    return 0;
  for (size_t i = 0; i < n; i++) {
    unsigned char c = (unsigned char)p[i];
    if (c < 0x20 || c == 0x7f || c == '"' || c == '\\' || c == '\t')
      return 0;
  }
  return 1;
}
/* Nom de VPN / fichier : [A-Za-z0-9_.-]{1,32}, sans point initial. */
static int valid_name(const char *p) {
  size_t n = strlen(p);
  if (n < 1 || n > 32 || p[0] == '.')
    return 0;
  for (size_t i = 0; i < n; i++) {
    char c = p[i];
    if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
          (c >= '0' && c <= '9') || c == '_' || c == '.' || c == '-'))
      return 0;
  }
  return 1;
}
static int valid_mac(const char *p) {
  size_t n = strlen(p);
  if (n != 17)
    return 0;
  for (size_t i = 0; i < n; i++) {
    char c = p[i];
    if (i % 3 == 2) {
      if (c != ':')
        return 0;
    } else if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') ||
                 (c >= 'A' && c <= 'F')))
      return 0;
  }
  return 1;
}
/* Chemin de fichier autorisé : sous le HOME de l'utilisateur appelant, .conf/.ovpn. */
static int valid_import_path(const char *p, const char *home) {
  size_t n = strlen(p), h = strlen(home);
  if (n < 6 || n > 4096 || h == 0)
    return 0;
  if (strncmp(p, home, h) || p[h] != '/')
    return 0;
  if (strcmp(p + n - 5, ".conf") && strcmp(p + n - 5, ".ovpn"))
    return 0;
  for (size_t i = h; i < n; i++) {
    unsigned char c = (unsigned char)p[i];
    if (c < 0x20 || c == 0x7f)
      return 0;
  }
  return 1;
}
static int is_on_off_status(const char *p) {
  return !strcmp(p, "on") || !strcmp(p, "off") || !strcmp(p, "status");
}

/* ---- validation stricte des verbes update, disk, privacy, vm-net ---- */

/* Nom de périphérique bloc : sda, sda1, nvme0n1, nvme0n1p2, mmcblk0, mmcblk0p1, vda, loop0. */
static int valid_devname(const char *p) {
  size_t n = strlen(p);
  int letter = 0, digit = 0;
  if (n < 2 || n > 32)
    return 0;
  for (size_t i = 0; i < n; i++) {
    char c = p[i];
    if (c >= 'a' && c <= 'z')
      letter = 1;
    else if (c >= '0' && c <= '9')
      digit = 1;
    else
      return 0;
  }
  return letter && digit;
}
/* Nom de mapping device-mapper : ruxen-sda1, coffre-MonCoffre, vc-… */
static int valid_mapper(const char *p) {
  size_t n = strlen(p);
  int dash = 0;
  if (n < 3 || n > 64)
    return 0;
  for (size_t i = 0; i < n; i++) {
    char c = p[i];
    if (c == '-')
      dash = 1;
    else if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')))
      return 0;
  }
  return dash;
}
/* Étiquette de volume : 1 à 32 octets imprimables, sans guillemet ni antislash. */
static int valid_label(const char *p) {
  size_t n = strlen(p);
  if (n < 1 || n > 32)
    return 0;
  for (size_t i = 0; i < n; i++) {
    unsigned char c = (unsigned char)p[i];
    if (c < 0x20 || c == 0x7f || c == '"' || c == '\\')
      return 0;
  }
  return 1;
}
static int valid_format(const char *p) {
  return !strcmp(p, "ext4") || !strcmp(p, "exfat") || !strcmp(p, "fat32") ||
         !strcmp(p, "ntfs");
}
/* Taille de coffre en Mo : chiffres uniquement, 1 à 7 chiffres, non nulle. */
static int valid_size_mo(const char *p) {
  size_t n = strlen(p);
  if (n < 1 || n > 7 || p[0] == '0')
    return 0;
  for (size_t i = 0; i < n; i++)
    if (p[i] < '0' || p[i] > '9')
      return 0;
  return 1;
}
/* Chemin de fichier : sous le HOME de l'appelant ou sous /media, sans segment « .. ». */
static int valid_user_path(const char *p, const char *home) {
  size_t n = strlen(p), h = home ? strlen(home) : 0;
  if (n < 2 || n > 4096)
    return 0;
  if (!strncmp(p, "/media/", 7)) {
    /* autorisé tel quel */
  } else if (h > 0 && !strncmp(p, home, h) && p[h] == '/') {
    /* sous le HOME de l'appelant */
  } else
    return 0;
  for (size_t i = 0; i < n; i++) {
    unsigned char c = (unsigned char)p[i];
    if (c < 0x20 || c == 0x7f)
      return 0;
  }
  /* Aucun segment ne vaut « .. » (p, /p/.., p/../x, etc.). */
  const char *s = p;
  while (*s) {
    const char *e = strchr(s, '/');
    size_t len = e ? (size_t)(e - s) : strlen(s);
    if (len == 2 && s[0] == '.' && s[1] == '.')
      return 0;
    if (!e)
      break;
    s = e + 1;
  }
  return 1;
}
/* Identifiant d'application Flatpak : org.exemple.App, 1 à 128 caractères. */
static int valid_appid(const char *p) {
  size_t n = strlen(p);
  int dot = 0;
  if (n < 3 || n > 128 || p[0] == '.' || p[0] == '-')
    return 0;
  for (size_t i = 0; i < n; i++) {
    char c = p[i];
    if (c == '.')
      dot = 1;
    else if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
               (c >= '0' && c <= '9') || c == '_' || c == '-'))
      return 0;
  }
  return dot;
}
static int valid_flatpak_perm(const char *p) {
  return !strcmp(p, "camera") || !strcmp(p, "microphone") ||
         !strcmp(p, "files") || !strcmp(p, "network") ||
         !strcmp(p, "notifications");
}
/* Valide les arguments du verbe « update » (/etc/ruxen-update) ;
 * a[0] = sous-commande, n = argc - 2. Arity et valeurs strictement contrôlées. */
static int update_args_ok(int n, char **a) {
  if (n == 1) {
    const char *s = a[0];
    return !strcmp(s, "check") || !strcmp(s, "download") ||
           !strcmp(s, "apply") || !strcmp(s, "status") ||
           !strcmp(s, "rollback") || !strcmp(s, "cancel") ||
           !strcmp(s, "mark-success") || !strcmp(s, "automatic") ||
           !strcmp(s, "apps-check") || !strcmp(s, "apps-update");
  }
  if (n == 2 && !strcmp(a[0], "reboot"))
    return !strcmp(a[1], "now") || !strcmp(a[1], "tonight");
  if (n == 3 && !strcmp(a[0], "preferences")) {
    if (!strcmp(a[1], "auto-check") || !strcmp(a[1], "auto-download"))
      return !strcmp(a[2], "0") || !strcmp(a[2], "1");
    if (!strcmp(a[1], "branch"))
      return !strcmp(a[2], "stable") || !strcmp(a[2], "beta");
  }
  return 0;
}
/* Exécute un script à verbos fixes : jamais de shell intermédiaire avec des données utilisateur. */
static int forward(const char *script, char **args) {
  char *v[24];
  int i = 0;
  v[i++] = (char *)"sh";
  v[i++] = (char *)script;
  for (char **a = args; *a && i < 23; a++)
    v[i++] = *a;
  v[i] = NULL;
  execv("/bin/sh", v);
  return 1;
}
/* Valide les arguments du verbe « disk » ; a[0] = sous-commande, n = argc - 2. */
static int disk_args_ok(int n, char **a, const char *home) {
  if (!strcmp(a[0], "list") || !strcmp(a[0], "vault-list"))
    return n == 1;
  if (!strcmp(a[0], "benchmark"))
    return n == 1 || (n == 2 && valid_devname(a[1]));
  if (!strcmp(a[0], "info") || !strcmp(a[0], "check") ||
      !strcmp(a[0], "repair") || !strcmp(a[0], "smart") ||
      !strcmp(a[0], "eject") || !strcmp(a[0], "mount") ||
      !strcmp(a[0], "unmount"))
    return n == 2 && valid_devname(a[1]);
  if (!strcmp(a[0], "unlock") || !strcmp(a[0], "lock"))
    return n == 2 && (valid_devname(a[1]) || valid_mapper(a[1]));
  if (!strcmp(a[0], "erase"))
    return n == 5 && valid_devname(a[1]) && valid_format(a[2]) &&
           valid_label(a[3]) && !strcmp(a[4], "--yes-erase") &&
           !strcmp(a[5], a[1]);
  if (!strcmp(a[0], "format-partition"))
    return n == 4 && valid_devname(a[1]) && valid_format(a[2]) &&
           valid_label(a[3]);
  if (!strcmp(a[0], "rename"))
    return n == 3 && valid_devname(a[1]) && valid_label(a[2]);
  if (!strcmp(a[0], "encrypt"))
    return (n == 4 && valid_devname(a[1]) && !strcmp(a[2], "--yes-erase") &&
            !strcmp(a[3], a[1])) ||
           (n == 5 && valid_devname(a[1]) &&
            (!strcmp(a[2], "ext4") || !strcmp(a[2], "exfat")) &&
            !strcmp(a[3], "--yes-erase") && !strcmp(a[4], a[1]));
  if (!strcmp(a[0], "image-create"))
    return n == 3 && valid_devname(a[1]) && valid_user_path(a[2], home);
  if (!strcmp(a[0], "vault-create"))
    return n == 4 && valid_user_path(a[1], home) && valid_size_mo(a[2]) &&
           (!strcmp(a[3], "ext4") || !strcmp(a[3], "exfat"));
  if (!strcmp(a[0], "vault-open") || !strcmp(a[0], "vault-close"))
    return n == 2 && valid_user_path(a[1], home);
  if (!strcmp(a[0], "veracrypt-open"))
    return n == 2 && (valid_user_path(a[1], home) || valid_devname(a[1]));
  return 0;
}
/* Valide les arguments du verbe « privacy » ; a[0] = sous-commande, n = argc - 2. */
static int privacy_args_ok(int n, char **a) {
  if (!strcmp(a[0], "camera") || !strcmp(a[0], "microphone") ||
      !strcmp(a[0], "location"))
    return n == 2 && is_on_off_status(a[1]);
  if (!strcmp(a[0], "flatpak-list"))
    return n == 2 && valid_appid(a[1]);
  if (!strcmp(a[0], "flatpak-set"))
    return n == 4 && valid_appid(a[1]) && valid_flatpak_perm(a[2]) &&
           (!strcmp(a[3], "on") || !strcmp(a[3], "off"));
  if (!strcmp(a[0], "in-use") || !strcmp(a[0], "apply"))
    return n == 1;
  return 0;
}

/* ---- tableau de confiance (pare-feu par application) ---- */

/* Nom d'application bloquable : [A-Za-z0-9._-]{1,128}, sans point ni tiret initial. */
static int valid_trust_appname(const char *p) {
  size_t n = strlen(p);
  if (n < 1 || n > 128 || p[0] == '.' || p[0] == '-')
    return 0;
  for (size_t i = 0; i < n; i++) {
    char c = p[i];
    if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
          (c >= '0' && c <= '9') || c == '.' || c == '_' || c == '-'))
      return 0;
  }
  return 1;
}
/* Valide les arguments du verbe « trust » ; a[0] = sous-commande, n = argc - 2. */
static int trust_args_ok(int n, char **a) {
  if (n == 2 && (!strcmp(a[0], "block") || !strcmp(a[0], "unblock")))
    return valid_trust_appname(a[1]);
  if (n == 1 && (!strcmp(a[0], "blocked") || !strcmp(a[0], "apply") ||
                 !strcmp(a[0], "status")))
    return 1;
  return 0;
}

#ifdef __linux__
/* ---- montage en lecture seule (« Récupérer mes fichiers ») ---- */

/* Monte <devname> en ro,nosuid,nodev,noexec sous /run/media/<utilisateur>/<devname>.
 * Essaie ext4, exFAT, FAT puis NTFS ; aucun repli en écriture. */
static int mount_readonly(const char *devname, uid_t caller) {
  if (!valid_devname(devname))
    return 2;
  char dev[80];
  snprintf(dev, sizeof dev, "/dev/%s", devname);
  struct stat st;
  if (stat(dev, &st) != 0 || !S_ISBLK(st.st_mode)) {
    fputs("Périphérique inconnu\n", stderr);
    return 1;
  }
  struct passwd *pw = getpwuid(caller);
  char user[64] = "invite";
  if (pw && pw->pw_dir && pw->pw_dir[0] == '/') {
    const char *b = strrchr(pw->pw_dir, '/');
    snprintf(user, sizeof user, "%s", b && b[1] ? b + 1 : pw->pw_dir);
  }
  for (char *p = user; *p; p++)
    if (!((*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z') ||
          (*p >= '0' && *p <= '9') || *p == '_' || *p == '-'))
      return 2;
  char base[160], point[256];
  snprintf(base, sizeof base, "/run/media/%s", user);
  snprintf(point, sizeof point, "%s/%s", base, devname);
  mkdir("/run/media", 0755);
  mkdir(base, 0755);
  chown(base, caller, caller);
  /* Déjà monté : ne rien refaire, renvoyer le point existant. */
  size_t dl = strlen(dev), pl = strlen(point);
  FILE *f = fopen("/proc/mounts", "r");
  char line[1024];
  int deja = 0;
  if (f) {
    while (fgets(line, sizeof line, f))
      if (!strncmp(line, dev, dl) && line[dl] == ' ' &&
          !strncmp(line + dl + 1, point, pl) && line[dl + 1 + pl] == ' ') {
        deja = 1;
        break;
      }
    fclose(f);
  }
  if (deja) {
    printf("%s\n", point);
    return 0;
  }
  mkdir(point, 0755);
  chown(point, caller, caller);
  const char *types[] = {"ext4", "exfat", "vfat", "ntfs3", "ntfs", NULL};
  unsigned long flags = MS_RDONLY | MS_NOSUID | MS_NODEV | MS_NOEXEC;
  int ok = 0;
  for (int i = 0; types[i] && !ok; i++)
    if (mount(dev, point, types[i], flags, NULL) == 0)
      ok = 1;
  if (!ok) {
    rmdir(point);
    fputs("Montage en lecture seule impossible : système de fichiers non pris en charge.\n",
          stderr);
    return 1;
  }
  printf("%s\n", point);
  return 0;
}

/* ---- Mode léger — swap zram (50 % de la RAM, max 4 Gio) ---- */

static long mem_total_kib(void) {
  FILE *f = fopen("/proc/meminfo", "r");
  char line[256];
  long total = 0;
  if (!f)
    return 0;
  while (fgets(line, sizeof line, f))
    if (!strncmp(line, "MemTotal:", 9)) {
      total = strtol(line + 9, NULL, 10);
      break;
    }
  fclose(f);
  return total;
}
static int write_str(const char *path, const char *s) {
  int fd = open(path, O_WRONLY);
  if (fd < 0)
    return 0;
  ssize_t r = write(fd, s, strlen(s));
  close(fd);
  return r == (ssize_t)strlen(s);
}
static int zram_present(void) {
  return access("/sys/block/zram0", F_OK) == 0;
}
static int zram_on(void) {
  long total = mem_total_kib();
  if (total <= 0) {
    fputs("Mémoire totale inconnue\n", stderr);
    return 1;
  }
  long size_kib = total / 2;
  if (size_kib > 4194304)
    size_kib = 4194304; /* plafond 4 Gio */
  if (size_kib < 16384)
    size_kib = 16384; /* au moins 16 Mio */
  if (!zram_present()) {
    if (access("/sys/class/zram-control/hot_add", W_OK) != 0) {
      fputs("La compression de la mémoire n'est pas disponible sur ce noyau.\n",
            stderr);
      return 1;
    }
    int fd = open("/sys/class/zram-control/hot_add", O_WRONLY);
    if (fd < 0 || write(fd, "1", 1) != 1) {
      if (fd >= 0)
        close(fd);
      fputs("Création du périphérique de mémoire compressée impossible\n", stderr);
      return 1;
    }
    close(fd);
    for (int i = 0; i < 50 && !zram_present(); i++)
      usleep(100000);
    if (!zram_present()) {
      fputs("Périphérique de mémoire compressée introuvable\n", stderr);
      return 1;
    }
  }
  char buf[64];
  snprintf(buf, sizeof buf, "%lld", (long long)size_kib * 1024);
  write_str("/sys/block/zram0/disksize", buf);
  write_str("/sys/block/zram0/reset", "1");
  /* Reformate la zone d'échange (commande fixe, aucun argument utilisateur). */
  pid_t p = fork();
  if (p == 0) {
    execl("/sbin/mkswap", "mkswap", "/dev/zram0", (char *)NULL);
    execl("/usr/sbin/mkswap", "mkswap", "/dev/zram0", (char *)NULL);
    _exit(127);
  }
  if (p < 0)
    return 1;
  int st = 0;
  while (waitpid(p, &st, 0) < 0 && errno == EINTR)
    ;
  if (!WIFEXITED(st) || WEXITSTATUS(st) != 0) {
    fputs("Préparation de la mémoire compressée impossible\n", stderr);
    return 1;
  }
  if (swapon("/dev/zram0", SWAP_FLAG_PREFER | (100 << SWAP_FLAG_PRIO_SHIFT)) != 0) {
    fputs("Activation de la mémoire compressée impossible\n", stderr);
    return 1;
  }
  mkdir("/data/system", 0755);
  write_str("/data/system/light-zram.conf", "zram=1\n");
  printf("zram=1\ntaille_kib=%ld\n", size_kib);
  return 0;
}
static int zram_off(void) {
  if (zram_present()) {
    swapoff("/dev/zram0");
    write_str("/sys/block/zram0/reset", "1");
  }
  mkdir("/data/system", 0755);
  write_str("/data/system/light-zram.conf", "zram=0\n");
  printf("zram=0\n");
  return 0;
}
static int zram_status(void) {
  int on = 0;
  long size = 0;
  if (zram_present()) {
    FILE *f = fopen("/proc/swaps", "r");
    char line[512];
    if (f) {
      while (fgets(line, sizeof line, f))
        if (strstr(line, "/dev/zram0")) {
          on = 1;
          break;
        }
      fclose(f);
    }
    FILE *g = fopen("/sys/block/zram0/disksize", "r");
    if (g) {
      if (fscanf(g, "%ld", &size) != 1)
        size = 0;
      fclose(g);
    }
  }
  printf("zram=%d\n", on);
  if (on)
    printf("taille_kib=%ld\n", size / 1024);
  return 0;
}

#else /* plateformes sans mount(2)/swapon(2) : stubs pour le banc de test */
static int mount_readonly(const char *devname, uid_t caller) {
  (void)devname;
  (void)caller;
  fputs("Montage en lecture seule indisponible sur cette plateforme\n", stderr);
  return 1;
}
static int zram_on(void) {
  fputs("zram indisponible sur cette plateforme\n", stderr);
  return 1;
}
static int zram_off(void) { return zram_on(); }
static int zram_status(void) {
  printf("zram=0\n");
  return 0;
}
#endif

int main(int argc, char **argv) {
  uid_t caller = getuid();
  if (caller != 1000 && caller != 0) {
    fputs("Accès administrateur requis\n", stderr);
    return 1;
  }
  if (setgid(0) || setuid(0))
    return 1;
  clearenv();
  setenv("PATH", "/usr/bin:/bin:/usr/sbin:/sbin", 1);
  setenv("LANG", "C.UTF-8", 1);
  /* UID réel de l'appelant : les scripts (ruxen-disk, ruxen-privacy) en ont besoin
   * pour savoir quel dossier personnel est autorisé. */
  {
    char uidbuf[16];
    snprintf(uidbuf, sizeof uidbuf, "%lu", (unsigned long)caller);
    setenv("RUXEN_CALLER_UID", uidbuf, 1);
  }
  if (argc == 2 && !strcmp(argv[1], "kernel-check")) {
    execl("/bin/sh", "sh", "/etc/ruxen-kernel-updates", (char *)NULL);
  }
  if (argc == 2 && !strcmp(argv[1], "updates")) {
    execl("/bin/sh", "sh", "/etc/ruxen-updates", "--check", (char *)NULL);
  }
  if (argc == 2 && !strcmp(argv[1], "reboot")) {
    execl("/bin/busybox", "busybox", "reboot", (char *)NULL);
  }
  if (argc == 2 && !strcmp(argv[1], "poweroff")) {
    execl("/bin/busybox", "busybox", "poweroff", (char *)NULL);
  }
  if (argc >= 3 && !strcmp(argv[1], "network")) {
    const char *sub = argv[2];
    /* Consultations sans argument : status, scan, wifi-list, vpn-list. */
    if (argc == 3 && (!strcmp(sub, "status") || !strcmp(sub, "scan") ||
                      !strcmp(sub, "wifi-list") || !strcmp(sub, "vpn-list")))
      execl("/bin/sh", "sh", "/etc/ruxen-network", sub, (char *)NULL);
    /* Connexion Wi-Fi : le mot de passe arrive sur stdin (hérité), jamais en argv. */
    if (argc == 4 && (!strcmp(sub, "wifi-connect") || !strcmp(sub, "connect")) &&
        valid_ssid(argv[3]))
      execl("/bin/sh", "sh", "/etc/ruxen-network", "wifi-connect", argv[3],
            (char *)NULL);
    if (argc == 4 && !strcmp(sub, "wifi-forget") && valid_ssid(argv[3]))
      execl("/bin/sh", "sh", "/etc/ruxen-network", "wifi-forget", argv[3],
            (char *)NULL);
    if (argc == 4 && !strcmp(sub, "wifi-power") && is_on_off_status(argv[3]))
      execl("/bin/sh", "sh", "/etc/ruxen-network", "wifi-power", argv[3],
            (char *)NULL);
    if (argc == 4 && !strcmp(sub, "tor") && is_on_off_status(argv[3]))
      execl("/bin/sh", "sh", "/etc/ruxen-network", "tor", argv[3],
            (char *)NULL);
    if (argc == 4 && !strcmp(sub, "firewall") && is_on_off_status(argv[3]))
      execl("/bin/sh", "sh", "/etc/ruxen-network", "firewall", argv[3],
            (char *)NULL);
    if (argc == 4 && (!strcmp(sub, "vpn-up") || !strcmp(sub, "vpn-down") ||
                      !strcmp(sub, "vpn-remove")) &&
        valid_name(argv[3]))
      execl("/bin/sh", "sh", "/etc/ruxen-network", sub, argv[3], (char *)NULL);
    if (argc == 4 && !strcmp(sub, "vpn-import")) {
      struct passwd *pw = getpwuid(caller);
      if (pw && pw->pw_dir && valid_import_path(argv[3], pw->pw_dir))
        execl("/bin/sh", "sh", "/etc/ruxen-network", "vpn-import", argv[3],
              (char *)NULL);
    }
    if (argc == 4 && !strcmp(sub, "bluetooth") &&
        (!strcmp(argv[3], "status") || !strcmp(argv[3], "devices")))
      execl("/bin/sh", "sh", "/etc/ruxen-network", "bluetooth", argv[3],
            (char *)NULL);
    if (argc == 5 && !strcmp(sub, "bluetooth") &&
        (!strcmp(argv[3], "power") || !strcmp(argv[3], "scan")) &&
        is_on_off_status(argv[4]) && strcmp(argv[4], "status"))
      execl("/bin/sh", "sh", "/etc/ruxen-network", "bluetooth", argv[3],
            argv[4], (char *)NULL);
    if (argc == 5 && !strcmp(sub, "bluetooth") &&
        (!strcmp(argv[3], "pair") || !strcmp(argv[3], "remove")) &&
        valid_mac(argv[4]))
      execl("/bin/sh", "sh", "/etc/ruxen-network", "bluetooth", argv[3],
            argv[4], (char *)NULL);
    /* Ethernet historique : 5 arguments contrôlés côté /etc/ruxen-network. */
    if (argc == 8 && !strcmp(sub, "ethernet"))
      execl("/bin/sh", "sh", "/etc/ruxen-network", "ethernet", argv[3], argv[4],
            argv[5], argv[6], argv[7], (char *)NULL);
  }
  if (argc >= 3 && !strcmp(argv[1], "storage")) {
    if (argc == 3 && !strcmp(argv[2], "list"))
      execl("/bin/sh", "sh", "/etc/ruxen-storage", "list", (char *)NULL);
    if (argc == 4 && (!strcmp(argv[2], "mount") || !strcmp(argv[2], "unmount"))) {
      const char *p = argv[3];
      if (!*p || strlen(p) > 64)
        return 2;
      for (; *p; p++)
        if (!((*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z') ||
              (*p >= '0' && *p <= '9')))
          return 2;
      execl("/bin/sh", "sh", "/etc/ruxen-storage", argv[2], argv[3], (char *)NULL);
    }
  }
  if (argc == 4 && !strcmp(argv[1], "rpk-install")) {
    const char *p = argv[2], *sig = argv[3];
    size_t n = strlen(p);
    if (n < 6 || n > 4096 ||
        (strncmp(p, "/data/", 6) &&
         strcmp(p, "/usr/share/ruxen/packages/ruxen-dev.rpk")) ||
        strcmp(p + n - 4, ".rpk") || strlen(sig) != n + 4 || strncmp(sig, p, n) ||
        strcmp(sig + n, ".sig"))
      return 2;
    execl("/bin/sh", "sh", "/etc/ruxen-pkg", "install", p, "/", (char *)NULL);
  }
  if (argc == 3 && !strcmp(argv[1], "rpk-remove")) {
    const char *p = argv[2];
    size_t n = strlen(p);
    if (!n || n > 100)
      return 2;
    for (; *p; p++)
      if (!((*p >= 'a' && *p <= 'z') || (*p >= '0' && *p <= '9') || *p == '-'))
        return 2;
    execl("/bin/sh", "sh", "/etc/ruxen-pkg", "remove", argv[2], (char *)NULL);
  }
  /* réparation : arité exacte, zéro argument en plus.
   * « reset-settings » est volontairement absent : exécuté par l'utilisateur lui-même. */
  if (argc == 3 && !strcmp(argv[1], "repair")) {
    const char *s = argv[2];
    if (!strcmp(s, "prepare-backup") || !strcmp(s, "verify-system") ||
        !strcmp(s, "rollback") || !strcmp(s, "check-data"))
      return forward("/etc/ruxen-repair", argv + 2);
    fputs("Arguments de réparation non autorisés\n", stderr);
    return 2;
  }
  /* montage en lecture seule d'un disque d'un autre ordinateur
   * (« Récupérer mes fichiers ») : traité en C, aucun repli en écriture. */
  if (argc == 4 && !strcmp(argv[1], "disk") && !strcmp(argv[2], "mount-readonly"))
    return mount_readonly(argv[3], caller);
  /* mises à jour : verbes fixes, arité stricte. */
  if (argc >= 3 && !strcmp(argv[1], "update")) {
    if (update_args_ok(argc - 2, argv + 2))
      return forward("/etc/ruxen-update", argv + 2);
    fputs("Arguments de mise à jour non autorisés\n", stderr);
    return 2;
  }
  /* utilitaire de disque : arguments validés un par un. */
  if (argc >= 3 && !strcmp(argv[1], "disk")) {
    struct passwd *pw = getpwuid(caller);
    if (disk_args_ok(argc - 2, argv + 2, pw ? pw->pw_dir : NULL))
      return forward("/etc/ruxen-disk", argv + 2);
    fputs("Arguments de disque non autorisés\n", stderr);
    return 2;
  }
  /* confidentialité : caméra, micro, localisation, autorisations Flatpak. */
  if (argc >= 3 && !strcmp(argv[1], "privacy")) {
    if (privacy_args_ok(argc - 2, argv + 2))
      return forward("/etc/ruxen-privacy", argv + 2);
    fputs("Arguments de confidentialité non autorisés\n", stderr);
    return 2;
  }
  /* Mode léger : mémoire compressée zram (50 % de la RAM, max 4 Gio). */
  if (argc == 4 && !strcmp(argv[1], "light") && !strcmp(argv[2], "zram")) {
    if (!strcmp(argv[3], "status"))
      return zram_status();
    if (!strcmp(argv[3], "on"))
      return zram_on();
    if (!strcmp(argv[3], "off"))
      return zram_off();
    fputs("Arguments du mode léger non autorisés\n", stderr);
    return 2;
  }
  /* tableau de confiance : blocage réseau par application (pare-feu). */
  if (argc >= 3 && !strcmp(argv[1], "trust")) {
    if (trust_args_ok(argc - 2, argv + 2))
      return forward("/etc/ruxen-trust", argv + 2);
    fputs("Arguments de confiance non autorisés\n", stderr);
    return 2;
  }
  /* réseau des machines virtuelles (état persistant + drapeau runtime). */
  if (argc == 3 && !strcmp(argv[1], "vm-net")) {
    if (!strcmp(argv[2], "status")) {
      char b = '0';
      int fd = open("/run/ruxen-vm-net", O_RDONLY);
      if (fd >= 0) {
        ssize_t r = read(fd, &b, 1);
        (void)r;
        close(fd);
      }
      if (b != '0' && b != '1')
        b = '0';
      printf("vm-net=%c\n", b);
      return 0;
    }
    if (!strcmp(argv[2], "on") || !strcmp(argv[2], "off")) {
      const char *v = argv[2][1] == 'n' ? "1" : "0";
      mkdir("/run", 0755);
      mkdir("/data/system", 0755);
      int fd = open("/run/ruxen-vm-net", O_WRONLY | O_CREAT | O_TRUNC, 0644);
      if (fd >= 0) {
        ssize_t r = write(fd, v, 1);
        (void)r;
        close(fd);
      }
      fd = open("/data/system/vm-net.conf", O_WRONLY | O_CREAT | O_TRUNC, 0644);
      if (fd >= 0) {
        char line[32];
        int len = snprintf(line, sizeof line, "vm-net=%s\n", v);
        ssize_t r = write(fd, line, (size_t)len);
        (void)r;
        close(fd);
      }
      printf("vm-net=%s\n", v);
      return 0;
    }
    return 2;
  }
  fputs("Commande non autorisée\n", stderr);
  return 2;
}
