/* init de Ruxen OS (Phase 2) : PID 1 avec services supervisés.
 *
 * Services : fichiers /etc/services.d/<nom>.svc, lancés dans l'ordre alphabétique.
 *   exec=<commande>      commande lancée via /bin/sh -c "<commande>"
 *   oneshot=yes          attendre la fin avant de lancer le service suivant
 *   respawn=yes          relancer le service s'il se termine
 *   tty=<périphérique>   terminal de contrôle (job control, Ctrl+C)
 *
 * Arrêt : BusyBox signale PID 1 : SIGUSR1 = halt, SIGUSR2 = poweroff, SIGTERM = reboot.
 */
#define _GNU_SOURCE
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <sys/sysmacros.h>
#include <sys/utsname.h>
#include <sys/mount.h>
#include <sys/reboot.h>
#include <sys/wait.h>

#define MAX_SVC 32
#define SVC_DIR "/etc/services.d"

struct service {
    char name[64];
    char exec[512];
    char tty[128];
    int oneshot, respawn;
    int echecs;     /* démarrages ratés consécutifs (mort en < 2 s) */
    int abandonne;
    pid_t pid;
    time_t debut;
};

static struct service svc[MAX_SVC];
static int nsvc;
static volatile sig_atomic_t demande = 0; /* 0 = rien, sinon commande reboot() */

static void sur_signal(int sig) {
    switch (sig) {
    case SIGUSR1: demande = RB_HALT_SYSTEM; break;
    case SIGUSR2: demande = RB_POWER_OFF;   break;
    case SIGTERM: demande = RB_AUTOBOOT;    break;
    }
}

static void arreter(int cmd) {
    printf("\nRuxen OS : arrêt du système...\n");
    kill(-1, SIGTERM);
    for (int i = 0; i < 30; i++) {          /* jusqu'à 3 s pour finir proprement */
        while (waitpid(-1, NULL, WNOHANG) > 0) ;
        if (kill(-1, 0) < 0 && errno == ESRCH) break;
        usleep(100000);
    }
    kill(-1, SIGKILL);
    sync();
    umount("/etc");
    umount("/data");
    umount("/run/ruxen-esp");
    umount("/proc");
    umount("/sys");
    reboot(cmd);
    for (;;) pause();
}

static int comparer(const struct dirent **a, const struct dirent **b) {
    return strcmp((*a)->d_name, (*b)->d_name);
}

static int filtre_svc(const struct dirent *e) {
    size_t n = strlen(e->d_name);
    return n > 4 && strcmp(e->d_name + n - 4, ".svc") == 0;
}

static void charger_services(void) {
    struct dirent **liste;
    int n = scandir(SVC_DIR, &liste, filtre_svc, comparer);
    for (int i = 0; i < n && nsvc < MAX_SVC; i++) {
        char chemin[300], ligne[300];
        snprintf(chemin, sizeof chemin, SVC_DIR "/%s", liste[i]->d_name);
        FILE *f = fopen(chemin, "r");
        if (f) {
            struct service *s = &svc[nsvc];
            memset(s, 0, sizeof *s);
            size_t name_len = strlen(liste[i]->d_name) - 4;
            if (name_len >= sizeof s->name) name_len = sizeof s->name - 1;
            memcpy(s->name, liste[i]->d_name, name_len);
            s->name[name_len] = 0;
            while (fgets(ligne, sizeof ligne, f)) {
                ligne[strcspn(ligne, "\r\n")] = 0;
                if (strncmp(ligne, "exec=", 5) == 0) {
                    size_t len = strnlen(ligne + 5, sizeof ligne - 5);
                    if (len >= sizeof s->exec) len = sizeof s->exec - 1;
                    memcpy(s->exec, ligne + 5, len); s->exec[len] = 0;
                } else if (strncmp(ligne, "tty=", 4) == 0) {
                    size_t len = strnlen(ligne + 4, sizeof s->tty - 1);
                    memcpy(s->tty, ligne + 4, len); s->tty[len] = 0;
                }
                else if (strcmp(ligne, "oneshot=yes") == 0) s->oneshot = 1;
                else if (strcmp(ligne, "respawn=yes") == 0) s->respawn = 1;
            }
            fclose(f);
            if (s->exec[0]) nsvc++;
        }
        free(liste[i]);
    }
    if (n >= 0) free(liste);
    if (nsvc == 0) { /* repli : un simple shell sur la console */
        snprintf(svc[0].name, sizeof svc[0].name, "console");
        snprintf(svc[0].exec, sizeof svc[0].exec, "/bin/sh");
        svc[0].respawn = 1;
        nsvc = 1;
    }
}

/* Journaux : /data/log/<fichier> (persistant) ou /run/<fichier> si /data est absent.
 *   boot.log    un démarrage par ligne (noyau, date)
 *   crash.log   services tués par un signal (SIGSEGV, SIGKILL...)
 *   errors.log  services terminés en erreur ou abandonnés
 * Jamais de mot de passe ni de contenu de fichier dans ces journaux. */
static void journal(const char *fichier, const char *fmt, ...) {
    char chemin[96], ligne[400], date[32];
    struct stat sb;
    time_t t = time(NULL);
    strftime(date, sizeof date, "%Y-%m-%dT%H:%M:%SZ", gmtime(&t));
    snprintf(chemin, sizeof chemin, "%s/%s", stat("/data/log", &sb) == 0 ? "/data/log" : "/run", fichier);
    va_list ap; va_start(ap, fmt);
    int n = snprintf(ligne, sizeof ligne, "%s ", date);
    vsnprintf(ligne + n, sizeof ligne - n - 2, fmt, ap);
    va_end(ap);
    strcat(ligne, "\n");
    int fd = open(chemin, O_WRONLY | O_CREAT | O_APPEND, 0640);
    if (fd >= 0) {
        size_t left = strlen(ligne), off = 0;
        while (left) {
            ssize_t nwrite = write(fd, ligne + off, left);
            if (nwrite < 0 && errno == EINTR) continue;
            if (nwrite <= 0) break;
            off += (size_t)nwrite; left -= (size_t)nwrite;
        }
        close(fd);
    }
}

static double uptime_seconds(void) {
    double seconds = 0;
    FILE *f = fopen("/proc/uptime", "r");
    if (f) { if (fscanf(f, "%lf", &seconds) != 1) seconds = 0; fclose(f); }
    return seconds;
}

static void boot_jalon(const char *nom) {
    journal("boot.log", "uptime=%.2f %s", uptime_seconds(), nom);
}

static int fichier_contient(const char *chemin, const char *mot) {
    char buf[256];
    FILE *f = fopen(chemin, "rb");
    if (!f) return 0;
    size_t n = fread(buf, 1, sizeof buf, f);
    fclose(f);
    size_t len = strlen(mot);
    for (size_t i = 0; i + len <= n; i++)
        if (strncasecmp(buf + i, mot, len) == 0) return 1;
    return 0;
}

/* QEMU virt aarch64 peut exposer DMI, DT ou seulement des tables ACPI. */
static int machine_qemu(void) {
    if (fichier_contient("/sys/devices/virtual/dmi/id/sys_vendor", "QEMU")) return 1;
    if (fichier_contient("/sys/firmware/devicetree/base/model", "QEMU") ||
        fichier_contient("/sys/firmware/devicetree/base/model", "linux,dummy-virt") ||
        fichier_contient("/sys/firmware/devicetree/base/compatible", "linux,dummy-virt")) return 1;
    FILE *f = fopen("/sys/firmware/acpi/tables/FACP", "rb");
    if (f) {
        char oem[7] = {0};
        if (fseek(f, 10, SEEK_SET) == 0 && fread(oem, 1, 6, f) == 6) {
            fclose(f);
            if (strncasecmp(oem, "QEMU", 4) == 0 || strncasecmp(oem, "BOCHS", 5) == 0) return 1;
        } else fclose(f);
    }
    return 0;
}

static long cpu_implementer(void) {
    FILE *f = fopen("/proc/cpuinfo", "r");
    if (!f) return -1;
    char line[256]; long value = -1;
    while (fgets(line, sizeof line, f)) {
        if (strncasecmp(line, "CPU implementer", 15) != 0) continue;
        char *colon = strchr(line, ':');
        if (colon) value = strtol(colon + 1, NULL, 0);
        break;
    }
    fclose(f);
    return value;
}

static unsigned long mem_total_mib(void) {
    FILE *f = fopen("/proc/meminfo", "r");
    if (!f) return 0;
    unsigned long kib = 0;
    if (fscanf(f, "MemTotal: %lu kB", &kib) != 1) kib = 0;
    fclose(f);
    return kib / 1024;
}

static void diagnostiquer_acceleration(void) {
    long implementer = cpu_implementer();
    long cpus = sysconf(_SC_NPROCESSORS_ONLN);
    int qemu = machine_qemu();
    char implementer_text[32];
    if (implementer < 0) snprintf(implementer_text, sizeof implementer_text, "inconnu");
    else snprintf(implementer_text, sizeof implementer_text, "0x%lx", (unsigned long)implementer);
    journal("boot.log", "uptime=%.2f CPU implementer=%s cpus=%ld mémoire=%lu MiB QEMU=%s",
            uptime_seconds(), implementer_text, cpus, mem_total_mib(), qemu ? "oui" : "non confirmé");
    if (qemu && implementer >= 0 && implementer != 0x61) {
        int fd = open("/run/ruxen-no-accel", O_WRONLY | O_CREAT | O_TRUNC, 0644);
        if (fd >= 0) close(fd);
        journal("boot.log", "uptime=%.2f ACCÉLÉRATION ABSENTE : VM en émulation (CPU implementer=0x%lx)",
                uptime_seconds(), (unsigned long)implementer);
    }
}

static void lancer(struct service *s) {
    s->debut = time(NULL);
    s->pid = fork();
    if (s->pid == 0) {
        setsid();
        if (s->tty[0]) {
            int fd = open(s->tty, O_RDWR);
            if (fd >= 0) {
                ioctl(fd, TIOCSCTTY, 0);
                dup2(fd, 0); dup2(fd, 1); dup2(fd, 2);
                if (fd > 2) close(fd);
            }
        }
        signal(SIGUSR1, SIG_DFL); signal(SIGUSR2, SIG_DFL); signal(SIGTERM, SIG_DFL);
        if (!strcmp(s->name, "05-splash") && access("/run/ruxen-update-boot", F_OK) == 0)
            execl("/bin/ruxen-setup", "ruxen-splash", "--update-boot", (char *)NULL);
        execl("/bin/sh", "sh", "-c", s->exec, (char *)NULL);
        _exit(127);
    }
    if (s->pid < 0) { printf("[ruxen] échec fork pour %s\n", s->name); return; }
    if (s->oneshot) {
        int st = 0;
        while (waitpid(s->pid, &st, 0) < 0 && errno == EINTR) {
            if (demande) arreter(demande);
        }
        if (WIFSIGNALED(st)) journal("crash.log", "service %s tué par le signal %d", s->name, WTERMSIG(st));
        else if (WIFEXITED(st) && WEXITSTATUS(st) != 0) journal("errors.log", "service %s terminé avec le code %d", s->name, WEXITSTATUS(st));
        s->pid = 0;
    }
}

/* Retrouver la partition 3 du disque portant réellement la racine (partition 2).
 * Ne pas dépendre de vda : SATA, NVMe, MMC et ordre des disques peuvent varier. */
static void monter_data(void) {
    if (access("/run/ruxen-slot", F_OK) == 0) return;
    struct stat root;
    char sysdev[128], device[272], *partition_path = NULL;
    if (stat("/", &root) < 0) return;
    snprintf(sysdev, sizeof sysdev, "/sys/dev/block/%u:%u", major(root.st_dev), minor(root.st_dev));
    char *disk = realpath(sysdev, NULL);
    if (!disk) return; /* initramfs sans disque : pas de partition persistante. */
    if (asprintf(&partition_path, "%s/partition", disk) < 0) { free(disk); return; }
    FILE *part = fopen(partition_path, "r");
    unsigned number = 0;
    if (part) { if (fscanf(part, "%u", &number) != 1) number = 0; fclose(part); }
    free(partition_path);
    if (number != 2) { free(disk); return; }
    char *slash = strrchr(disk, '/');
    if (!slash) { free(disk); return; }
    *slash = 0;
    DIR *dir = opendir(disk);
    if (dir) {
        struct dirent *entry;
        while ((entry = readdir(dir))) {
            if (entry->d_name[0] == '.') continue;
            if (asprintf(&partition_path, "%s/%s/partition", disk, entry->d_name) < 0) break;
            part = fopen(partition_path, "r");
            free(partition_path);
            number = 0;
            if (part) { if (fscanf(part, "%u", &number) != 1) number = 0; fclose(part); }
            if (number != 3) continue;
            snprintf(device, sizeof device, "/dev/%s", entry->d_name);
            if (mount(device, "/data", "ext4", MS_NOATIME, NULL) < 0)
                printf("[ruxen] montage /data depuis %s impossible : %s\n", device, strerror(errno));
            break;
        }
        closedir(dir);
    }
    free(disk);
}

/* Racine en lecture seule ; configuration sur la partition persistante.
 * Sans disque (initramfs), l'overlay reste temporaire dans /run. */
static void preparer_fichiers(void) {
    unsigned long f = MS_NOSUID | MS_NODEV;
    if (access("/run/ruxen-slot", F_OK) != 0)
        mount("tmpfs", "/run", "tmpfs", f, "mode=0755");
    mount("tmpfs", "/tmp", "tmpfs", f, "mode=1777");
    mount("tmpfs", "/var", "tmpfs", f, "mode=0755");
    mkdir("/run/lock", 0755);
    symlink("/run", "/var/run");
    symlink("/run/lock", "/var/lock");
    mkdir("/var/tmp", 01777);
    chmod("/var/tmp", 01777);
    mkdir("/run/overlay", 0755);
    mkdir("/run/overlay/etc", 0755);
    mkdir("/run/overlay/etc/upper", 0755);
    mkdir("/run/overlay/etc/work", 0755);
    monter_data();
    const char *overlay_options =
        "lowerdir=/etc,upperdir=/run/overlay/etc/upper,workdir=/run/overlay/etc/work";
    struct stat root_state, data_state;
    if (stat("/", &root_state) == 0 && stat("/data", &data_state) == 0 &&
        root_state.st_dev != data_state.st_dev) {
        mkdir("/data/system", 0700);
        mkdir("/data/system/etc", 0700);
        mkdir("/data/system/etc/upper", 0755);
        mkdir("/data/system/etc/work", 0700);
        chmod("/data/system/etc/upper", 0755);
        overlay_options =
            "lowerdir=/etc,upperdir=/data/system/etc/upper,workdir=/data/system/etc/work";
    }
    if (mount("overlay", "/etc", "overlay", 0, overlay_options) < 0)
        printf("[ruxen] overlay /etc indisponible : %s\n", strerror(errno));
}

/* Démarrage A/B depuis l'initramfs. Les chemins et arguments sont fixes ;
 * seul un PARTUUID validé est accepté depuis la ligne du noyau. */
static int executer(char *const argv[]) {
    pid_t p = fork();
    if (p == 0) { execv(argv[0], argv); _exit(127); }
    if (p < 0) return -1;
    int st = 0;
    while (waitpid(p, &st, 0) < 0) { if (errno != EINTR) return -1; }
    return WIFEXITED(st) ? WEXITSTATUS(st) : -1;
}
static void echec_demarrage(const char *texte) {
    fprintf(stderr, "Ruxen : %s\n", texte);
    sync(); sleep(8); reboot(RB_AUTOBOOT);
    for (;;) pause();
}
/* Bloc standard grubenv : GRUB compte l'essai avant même de charger Linux. */
static void essais_grub(char active, int pending, int tries) {
    char env[1024]; memset(env, '#', sizeof env);
    int n = snprintf(env, sizeof env, "# GRUB Environment Block\nruxen_trial=%s\nruxen_tries=%d\n",
                     pending ? (active == 'A' ? "A" : "B") : "", tries);
    if (n < 0 || (size_t)n >= sizeof env) echec_demarrage("Compteur indisponible.");
    env[n] = '#';
    FILE *f = fopen("/run/ruxen-esp/ruxen/attempts.env.new", "wb");
    if (!f) echec_demarrage("Compteur indisponible.");
    if (fwrite(env, 1, sizeof env, f) != sizeof env || fflush(f) != 0 || fsync(fileno(f)) != 0)
        echec_demarrage("Compteur non enregistré.");
    if (fclose(f) != 0 || rename("/run/ruxen-esp/ruxen/attempts.env.new", "/run/ruxen-esp/ruxen/attempts.env") < 0)
        echec_demarrage("Compteur non enregistré.");
    sync();
}
static void etat_ab(char active, char previous, int pending, int tries) {
    essais_grub(active, pending, tries);
    FILE *f = fopen("/run/ruxen-esp/ruxen/state.new", "w");
    if (!f) echec_demarrage("Impossible de préparer le démarrage.");
    fprintf(f, "active=%c\nprevious=%c\npending=%d\ntries=%d\n", active, previous, pending, tries);
    if (fflush(f) != 0 || fsync(fileno(f)) != 0) echec_demarrage("État non enregistré.");
    if (fclose(f) != 0) echec_demarrage("État non enregistré.");
    if (rename("/run/ruxen-esp/ruxen/state.new", "/run/ruxen-esp/ruxen/state") < 0)
        echec_demarrage("État non enregistré.");
    sync();
    f = fopen("/run/ruxen-esp/ruxen/slot.cfg.new", "w");
    if (!f) echec_demarrage("Sélection du système indisponible.");
    fprintf(f, "set ruxen_slot=%c\n", active);
    if (fflush(f) != 0 || fsync(fileno(f)) != 0) echec_demarrage("Sélection non enregistrée.");
    if (fclose(f) != 0 || rename("/run/ruxen-esp/ruxen/slot.cfg.new", "/run/ruxen-esp/ruxen/slot.cfg") < 0)
        echec_demarrage("Sélection non enregistrée.");
    sync();
}
static void fichier_ab(const char *path, const char *value) {
    FILE *f = fopen(path, "w");
    if (!f) echec_demarrage("Configuration de démarrage indisponible.");
    if (fprintf(f, "%s\n", value) < 0 || fclose(f) != 0)
        echec_demarrage("Configuration de démarrage indisponible.");
}
static void demarrer_ab(void) {
    if (access("/run/ruxen-slot", F_OK) == 0) return; /* switch_root déjà effectué */
    char cmdline[4096] = "", uuid[37] = "", boot = 0;
    int rollback = 0, attempt = 0;
    FILE *f = fopen("/proc/cmdline", "r");
    if (!f) return;
    if (!fgets(cmdline, sizeof cmdline, f)) cmdline[0] = 0;
    fclose(f);
    char *save = NULL;
    for (char *p = strtok_r(cmdline, " \n", &save); p; p = strtok_r(NULL, " \n", &save)) {
        if (!strncmp(p, "ruxen.esp=PARTUUID=", 19)) {
            const char *v = p + 19;
            if (strlen(v) != 36) echec_demarrage("Identifiant du disque invalide.");
            for (int i = 0; i < 36; i++) {
                int dash = i == 8 || i == 13 || i == 18 || i == 23;
                if (dash ? v[i] != '-' : !((v[i] >= '0' && v[i] <= '9') ||
                    (v[i] >= 'a' && v[i] <= 'f') || (v[i] >= 'A' && v[i] <= 'F')))
                    echec_demarrage("Identifiant du disque invalide.");
            }
            memcpy(uuid, v, sizeof uuid);
            /* blkid compare les PARTUUID en minuscules : normaliser. */
            for (int i = 0; uuid[i]; i++) if (uuid[i] >= 'A' && uuid[i] <= 'F') uuid[i] += 'a' - 'A';
        }
        if (!strcmp(p, "ruxen.rollback=1")) rollback = 1;
        if (!strncmp(p, "ruxen.attempt=", 14)) attempt = atoi(p + 14);
        if (!strcmp(p, "ruxen.boot=A")) boot = 'A';
        if (!strcmp(p, "ruxen.boot=B")) boot = 'B';
    }
    if (!uuid[0]) return; /* ancien live ext4 */
    mkdir("/run", 0755);
    if (mount("tmpfs", "/run", "tmpfs", MS_NOSUID | MS_NODEV, "mode=0755") < 0)
        echec_demarrage("Mémoire de démarrage indisponible.");
    mkdir("/run/ruxen-esp", 0700);
    char spec[64]; snprintf(spec, sizeof spec, "PARTUUID=%s", uuid);
    int pipes[2]; if (pipe(pipes) < 0) echec_demarrage("Disque introuvable.");
    pid_t p = fork();
    if (p == 0) {
        close(pipes[0]); dup2(pipes[1], 1); close(pipes[1]);
        execl("/bin/findfs", "findfs", spec, (char *)NULL); _exit(127);
    }
    close(pipes[1]);
    char device[256] = ""; ssize_t n = read(pipes[0], device, sizeof device - 1); close(pipes[0]);
    int st = 0; if (p > 0) while (waitpid(p, &st, 0) < 0 && errno == EINTR) {}
    if (p < 0 || n <= 0 || !WIFEXITED(st) || WEXITSTATUS(st)) echec_demarrage("Disque introuvable.");
    device[strcspn(device, "\r\n")] = 0;
    char *resolved = realpath(device, NULL);
    if (!resolved || strncmp(resolved, "/dev/", 5)) echec_demarrage("Disque introuvable.");
    if (mount(resolved, "/run/ruxen-esp", "vfat", MS_NOSUID | MS_NODEV | MS_NOEXEC, "umask=0077") < 0)
        echec_demarrage("Partition de démarrage indisponible.");
    /* La partition ESP doit être la première, quel que soit le type de disque. */
    size_t len = strlen(resolved);
    if (len < 6 || resolved[len-1] != '1') echec_demarrage("Partition de démarrage invalide.");
    resolved[--len] = 0;
    if (len && resolved[len-1] == 'p') resolved[--len] = 0;
    fichier_ab("/run/ruxen-disk", resolved);
    char active = 0, previous = 0, line[128]; int pending = -1, tries = -1;
    f = fopen("/run/ruxen-esp/ruxen/state", "r");
    if (!f) echec_demarrage("État de démarrage absent.");
    while (fgets(line, sizeof line, f)) {
        if (!strncmp(line,"active=",7)) active = line[7];
        if (!strncmp(line,"previous=",9)) previous = line[9];
        if (!strncmp(line,"pending=",8)) pending = atoi(line+8);
        if (!strncmp(line,"tries=",6)) tries = atoi(line+6);
    }
    fclose(f);
    if ((active != 'A' && active != 'B') || (previous != 'A' && previous != 'B') ||
        (pending != 0 && pending != 1) || tries < 0 || tries > 3)
        echec_demarrage("État de démarrage invalide.");
    if (rollback && pending && boot == previous && boot != active) {
        char failed = active; active = previous; previous = failed; pending = 0; tries = 0;
        etat_ab(active, previous, 0, 0);
        fprintf(stderr, "Ruxen : Retour automatique à la version précédente.\n");
    }
    if (pending && tries >= 3) {
        etat_ab(previous, active, 0, 0);
        echec_demarrage("Retour automatique à la version précédente.");
    }
    if (boot != active) {
        /* Répare une coupure entre publication de state et du sélecteur GRUB. */
        etat_ab(active, previous, pending, tries);
        echec_demarrage("Chargement de la version sélectionnée.");
    }
    if (pending) etat_ab(active, previous, 1, attempt >= 1 && attempt <= 3 ? attempt : tries + 1);
    char slot[2] = {active, 0}; fichier_ab("/run/ruxen-slot", slot);
    char rootdev[280], datadev[280];
    const char *sep = len && resolved[len-1] >= '0' && resolved[len-1] <= '9' ? "p" : "";
    snprintf(rootdev, sizeof rootdev, "%s%s%d", resolved, sep, active == 'A' ? 2 : 3);
    snprintf(datadev, sizeof datadev, "%s%s4", resolved, sep); free(resolved);
    mkdir("/newroot",0755); mkdir("/data",0755);
    if (access("/run/ruxen-esp/ruxen/encrypted", F_OK) == 0) {
        char *unlock[] = {"/bin/ruxen-setup", "--unlock", datadev,
                         "/run/ruxen-esp/ruxen/keyboard", NULL};
        if (executer(unlock) != 0) {
            fprintf(stderr, "Ruxen : déverrouillage impossible. Redémarrez pour réessayer.\n");
            for (;;) pause();
        }
        snprintf(datadev, sizeof datadev, "/dev/mapper/ruxen-data");
    }
    if (mount(datadev, "/data", "ext4", MS_NOATIME, NULL) < 0)
        echec_demarrage("Vos données ne peuvent pas être ouvertes.");
    if (mount(rootdev, "/newroot", "squashfs", MS_RDONLY, NULL) < 0)
        echec_demarrage("Cette version ne démarre pas. Nouvel essai automatique.");
    if (pending) {
        fichier_ab("/run/ruxen-boot-progress", "8 Installation de la mise à jour…");
        fichier_ab("/run/ruxen-update-boot", "1");
    }
    const char *dirs[] = {"/dev", "/proc", "/sys", "/run", "/data"};
    for (unsigned i = 0; i < sizeof dirs / sizeof dirs[0]; i++) {
        char dest[64]; snprintf(dest, sizeof dest, "/newroot%s", dirs[i]);
        if (mount(dirs[i], dest, NULL, MS_MOVE, NULL) < 0)
            echec_demarrage("Transfert du système impossible.");
    }
    execl("/bin/busybox", "busybox", "switch_root", "/newroot", "/init", (char *)NULL);
    echec_demarrage("Le système ne peut pas démarrer.");
}
static void delai_demarrage(int sig) {
    (void)sig;
    if (access("/run/ruxen-boot-success", F_OK) == 0) return;
    /* Le temps passé à l'écran de connexion n'est pas un plantage. */
    if (access("/run/ruxen-login-ready", F_OK) == 0) { alarm(180); return; }
    demande = RB_AUTOBOOT;
}


int main(void) {
    struct sigaction sa = { .sa_handler = sur_signal };
    sigemptyset(&sa.sa_mask);
    sigaction(SIGUSR1, &sa, NULL);
    sigaction(SIGUSR2, &sa, NULL);
    sigaction(SIGTERM, &sa, NULL);

    if (access("/run/ruxen-slot", F_OK) != 0) {
    mount("proc", "/proc", "proc", 0, NULL);
    mount("sysfs", "/sys", "sysfs", 0, NULL);
    mount("devtmpfs", "/dev", "devtmpfs", 0, NULL);
    symlink("/proc/self/fd", "/dev/fd");
    symlink("fd/0", "/dev/stdin");
    symlink("fd/1", "/dev/stdout");
    symlink("fd/2", "/dev/stderr");
    mkdir("/dev/pts", 0755);
    if (mount("devpts", "/dev/pts", "devpts", MS_NOSUID | MS_NOEXEC, "mode=0620,ptmxmode=0666") < 0) perror("devpts");
    mkdir("/dev/shm", 01777);
    if (mount("tmpfs", "/dev/shm", "tmpfs", MS_NOSUID | MS_NODEV, "mode=1777") < 0) perror("shm");
    }
    demarrer_ab();
    preparer_fichiers();
    if (access("/run/ruxen-update-boot", F_OK) == 0) {
        struct sigaction watchdog = { .sa_handler = delai_demarrage };
        sigemptyset(&watchdog.sa_mask); sigaction(SIGALRM, &watchdog, NULL); alarm(180);
    }
    mkdir("/data/log", 0750);
    boot_jalon("init démarré");
    diagnostiquer_acceleration();
    { struct utsname u; uname(&u); journal("boot.log", "démarrage de Ruxen OS, noyau %s %s", u.release, u.machine); }
    printf("\n=== Ruxen OS — Phase 2 ===\nNoyau Linux + init à services. Tape 'poweroff' pour quitter.\n\n");

    charger_services();
    for (int i = 0; i < nsvc; i++) {
        if (demande) arreter(demande);
        lancer(&svc[i]);
        journal("boot.log", "uptime=%.2f service %s lancé", uptime_seconds(), svc[i].name);
    }
    boot_jalon("services lancés");

    for (;;) {
        if (demande) arreter(demande);

        int st;
        pid_t p = waitpid(-1, &st, 0);
        if (p < 0) {
            if (errno == ECHILD) pause();
            continue;
        }
        for (int i = 0; i < nsvc; i++) {
            struct service *s = &svc[i];
            if (s->pid != p) continue;
            s->pid = 0;
            if (!demande) {
                if (WIFSIGNALED(st)) journal("crash.log", "service %s (pid %d) tué par le signal %d%s", s->name, p, WTERMSIG(st), WCOREDUMP(st) ? " (core dumped)" : "");
                else if (WIFEXITED(st) && WEXITSTATUS(st) != 0) journal("errors.log", "service %s (pid %d) terminé avec le code %d", s->name, p, WEXITSTATUS(st));
            }
            if (!s->respawn || demande) break;
            if (time(NULL) - s->debut < 2) s->echecs++; else s->echecs = 0;
            if (s->echecs >= 5) {
                printf("[ruxen] service %s abandonné (redémarrages trop rapides)\n", s->name);
                s->abandonne = 1;
                journal("errors.log", "service %s abandonné après %d redémarrages trop rapides", s->name, s->echecs);
                break;
            }
            if (s->echecs) sleep(1);
            if (!demande) lancer(s);
            break;
        }
    }
}
