/* Ruxen : suivi local, sans titre de fenêtre ni adresse visitée. */
#include <gtk/gtk.h>
#include <glib/gstdio.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/extensions/scrnsaver.h>
#include <sys/file.h>
#include <fcntl.h>
#include <unistd.h>
#include <signal.h>
#include "ruxen-focus-ui.h"
static Display *display;
static char *directory;
static gint64 previous;
static volatile sig_atomic_t running=1;
static void stop_daemon(int sig) { (void)sig; running=0; }
static int xerror(Display *d, XErrorEvent *e) { (void)d; (void)e; return 0; }
static char *path_for(const char *name) { return g_build_filename(directory,name,NULL); }
static GKeyFile *load(const char *name) {
    GKeyFile *k=g_key_file_new(); char *p=path_for(name);
    g_key_file_load_from_file(k,p,G_KEY_FILE_NONE,NULL); g_free(p); return k;
}
static void save(const char *name,GKeyFile *k) {
    char *p=path_for(name); gsize n; char *s=g_key_file_to_data(k,&n,NULL);
    if (!g_file_set_contents(p,s,(gssize)n,NULL)) g_printerr("Impossible d’enregistrer le suivi.\n");
    g_free(s); g_free(p);
}
static void notify(const char *message) {
    const char *args[]={"/usr/bin/notify-send","Concentration",message,NULL};
    GSubprocess *p=g_subprocess_newv(args,G_SUBPROCESS_FLAGS_STDOUT_SILENCE|G_SUBPROCESS_FLAGS_STDERR_SILENCE,NULL);
    if(p) g_object_unref(p);
}
static char *active_class(Window *window) {
    Atom type; int format; unsigned long count,left; unsigned char *data=NULL;
    if(XGetWindowProperty(display,DefaultRootWindow(display),XInternAtom(display,"_NET_ACTIVE_WINDOW",False),0,1,False,XA_WINDOW,&type,&format,&count,&left,&data)!=Success) return NULL;
    if(!data || count!=1 || format!=32) { if(data) XFree(data); return NULL; }
    *window=*(Window *)data; XFree(data); if(!*window) return NULL;
    XClassHint hint={0}; if(!XGetClassHint(display,*window,&hint)) return NULL;
    char *result=hint.res_class?g_utf8_make_valid(hint.res_class,-1):NULL;
    if(hint.res_name) XFree(hint.res_name);
    if(hint.res_class) XFree(hint.res_class);
    return result;
}
static gboolean tick(void) {
    gint64 now=g_get_monotonic_time(); gint64 elapsed=(now-previous)/G_USEC_PER_SEC; previous=now;
    GKeyFile *session=load("session.ini");
    gint64 end=g_key_file_get_int64(session,"Session","end",NULL);
    gboolean focus=end>g_get_real_time()/G_USEC_PER_SEC;
    if(end && !focus) {
        gint64 start=g_key_file_get_int64(session,"Session","start",NULL);
        char *summary=g_strdup_printf("Séance terminée : %" G_GINT64_FORMAT " minutes. Bravo pour ce temps réservé.",(end-start)/60);
        g_key_file_set_int64(session,"Session","end",0); save("session.ini",session);
        char *p=path_for("silence"); g_unlink(p); g_free(p);
        p=path_for("resume.txt"); g_file_set_contents(p,summary,-1,NULL); g_free(p); notify(summary); g_free(summary);
    }
    g_key_file_unref(session);
    Window window=0; char *app=active_class(&window); if(!app) return G_SOURCE_CONTINUE;
    XScreenSaverInfo *idle=XScreenSaverAllocInfo();
    gboolean present=FALSE;
    if(idle) { present=XScreenSaverQueryInfo(display,DefaultRootWindow(display),idle) && idle->idle<60000; XFree(idle); }
    if(present && elapsed>0 && elapsed<=5 && !strpbrk(app,"\n\r[]=") && strlen(app)<200) {
        GDateTime *date=g_date_time_new_now_local(); char *day=g_date_time_format(date,"%F.ini");
        GKeyFile *stats=load(day); gint64 total=g_key_file_get_int64(stats,"Applications",app,NULL)+elapsed;
        g_key_file_set_int64(stats,"Applications",app,total); save(day,stats); g_key_file_unref(stats);
        GKeyFile *rules=load("regles.ini");
        gint limit=g_key_file_get_integer(rules,"Limites",app,NULL);
        char *mark=g_strdup_printf("%s:%s",day,app);
        GKeyFile *warnings=load("avertissements.ini");
        if(limit>0 && total>=limit*60 && g_key_file_get_integer(warnings,"Jour",mark,NULL)!=limit) {
            notify("Votre limite est atteinte. Encore 10 minutes ? Ouvrez Concentration pour prolonger.");
            g_key_file_set_integer(warnings,"Jour",mark,limit); save("avertissements.ini",warnings);
        }
        if(focus && g_key_file_get_boolean(rules,"Blocage",app,NULL)) {
            /* Réduction, sans tuer l’application ni perdre ses documents. */
            XIconifyWindow(display,window,DefaultScreen(display)); XFlush(display);
        }
        g_key_file_unref(warnings); g_free(mark); g_key_file_unref(rules); g_free(day); g_date_time_unref(date);
    }
    g_free(app); return G_SOURCE_CONTINUE;
}
int main(int argc,char **argv) {
    umask(077); directory=g_build_filename(g_get_user_data_dir(),"ruxen","focus",NULL); g_mkdir_with_parents(directory,0700);
    if(argc==2 && !strcmp(argv[1],"--daemon")) {
        char *p=path_for("daemon.lock"); int fd=open(p,O_CREAT|O_RDWR,0600); g_free(p);
        if(fd<0 || flock(fd,LOCK_EX|LOCK_NB)) return 1;
        display=XOpenDisplay(NULL); if(!display) return 1;
        XSetErrorHandler(xerror); signal(SIGTERM,stop_daemon); signal(SIGINT,stop_daemon);
        previous=g_get_monotonic_time();
        while(running) { g_usleep(G_USEC_PER_SEC); tick(); }
        XCloseDisplay(display); close(fd); g_free(directory); return 0;
    }
    gtk_init(&argc,&argv); GtkWidget *w=gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_window_set_title(GTK_WINDOW(w),"Concentration"); gtk_window_set_default_size(GTK_WINDOW(w),620,660);
    GtkWidget *body=gtk_box_new(GTK_ORIENTATION_VERTICAL,12); gtk_container_set_border_width(GTK_CONTAINER(body),20);
    GtkWidget *scroll=gtk_scrolled_window_new(NULL,NULL);
    gtk_container_add(GTK_CONTAINER(w),scroll); gtk_container_add(GTK_CONTAINER(scroll),body); rxf_page(body);
    g_signal_connect(w,"destroy",G_CALLBACK(gtk_main_quit),NULL); gtk_widget_show_all(w); gtk_main(); g_free(directory); return 0;
}
