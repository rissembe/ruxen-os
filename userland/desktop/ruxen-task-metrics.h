#ifndef RUXEN_TASK_METRICS_H
#define RUXEN_TASK_METRICS_H
#include <glib.h>
#include <errno.h>
#include <math.h>

#define RX_NO_RATE G_MAXUINT64
static inline guint64 rx_counter_rate(guint64 old, guint64 now, double seconds) {
    if (old == RX_NO_RATE || now == RX_NO_RATE || now < old ||
        !(seconds > 0) || !isfinite(seconds)) return RX_NO_RATE;
    double rate = (now - old) / seconds;
    return rate < (double)RX_NO_RATE ? (guint64)rate : RX_NO_RATE;
}

static inline gboolean rx_uint_line(const char *s, guint64 *value) {
    if (!s) return FALSE;
    while (*s == ' ' || *s == '\t') ++s;
    if (!g_ascii_isdigit(*s)) return FALSE;
    char *end;
    errno = 0;
    guint64 n = g_ascii_strtoull(s, &end, 10);
    if (errno) return FALSE;
    while (*end == ' ' || *end == '\t' || *end == '\r') ++end;
    if (*end && *end != '\n') return FALSE;
    *value = n;
    return TRUE;
}

static inline guint64 rx_io_bytes(const char *s, const char *key) {
    while (s && *s) {
        if (g_str_has_prefix(s,key)) {
            guint64 n;
            return rx_uint_line(s + strlen(key), &n) ? n : RX_NO_RATE;
        }
        s = strchr(s,'\n');
        if (s) ++s;
    }
    return RX_NO_RATE;
}

static inline double rx_gpu_peak(const char *drm_dir) {
    GDir *dir = g_dir_open(drm_dir,0,NULL);
    if (!dir) return -1;
    double peak = -1;
    const char *name;
    while ((name=g_dir_read_name(dir))) {
        if (!g_str_has_prefix(name,"card") || !g_ascii_isdigit(name[4]) ||
            name[4+strspn(name+4,"0123456789")]) continue;
        char *path = g_build_filename(drm_dir,name,"device","gpu_busy_percent",NULL);
        char *contents = NULL;
        guint64 busy;
        if (g_file_get_contents(path,&contents,NULL,NULL) &&
            rx_uint_line(contents,&busy) && busy <= 100) peak = MAX(peak,(double) busy);
        g_free(contents);
        g_free(path);
    }
    g_dir_close(dir);
    return peak;
}
#endif
