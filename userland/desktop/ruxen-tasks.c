#define _POSIX_C_SOURCE 200809L
#include <gtk/gtk.h>
#include <gdk/gdkx.h>
#include <X11/Xatom.h>
#include <dirent.h>
#include <pwd.h>
#include <signal.h>
#include <unistd.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <time.h>
#include "ruxen-task-metrics.h"

enum { ICONE, NOM, PID, USAGER, CPU, RSS, LECTURE, ECRITURE, ETAT, GROUPE, DEBUT, COMMANDE, COLONNES };
typedef struct { guint64 ticks, debut, lectures, ecritures; } Ancien;
typedef struct {
    GtkWidget *fenetre, *vue, *recherche, *dessin, *chiffres;
    GtkListStore *liste;
    GtkTreeModelFilter *filtre;
    GHashTable *precedents, *icones;
    guint64 total, inactif, disque, reseau;
    double historique[6][40], coeurs[256][40];
    guint64 coeur_total[256], coeur_idle[256];
    guint ncoeurs, position, echantillons;
    gint64 instant;
} Moniteur;
static Moniteur m;
static char *lire(const char *chemin) { char *s=NULL; g_file_get_contents(chemin,&s,NULL,NULL); return s; }
static char *proc_lire(int pid,const char *nom) { char p[128]; g_snprintf(p,sizeof p,"/proc/%d/%s",pid,nom); return lire(p); }
static guint64 valeur(const char *s,const char *cle) {
    if (!s) return 0;
    const char *p=s;
    while (*p) { if (g_str_has_prefix(p,cle)) return g_ascii_strtoull(p+strlen(cle),NULL,10); p=strchr(p,'\n'); if (!p) break; p++; }
    return 0;
}
static void message(const char *texte) {
    GtkWidget *d=gtk_message_dialog_new(GTK_WINDOW(m.fenetre),GTK_DIALOG_DESTROY_WITH_PARENT,GTK_MESSAGE_INFO,GTK_BUTTONS_CLOSE,"%s",texte);
    g_signal_connect_swapped(d,"response",G_CALLBACK(gtk_widget_destroy),d); gtk_widget_show(d);
}
static gboolean confirmer(const char *texte) {
    GtkWidget *d=gtk_message_dialog_new(GTK_WINDOW(m.fenetre),GTK_DIALOG_MODAL,GTK_MESSAGE_WARNING,GTK_BUTTONS_OK_CANCEL,"%s",texte);
    gboolean oui=gtk_dialog_run(GTK_DIALOG(d))==GTK_RESPONSE_OK; gtk_widget_destroy(d); return oui;
}
static gboolean selection(int *pid,guint64 *debut) {
    GtkTreeIter it; GtkTreeModel *model;
    if (!gtk_tree_selection_get_selected(gtk_tree_view_get_selection(GTK_TREE_VIEW(m.vue)),&model,&it)) return FALSE;
    gtk_tree_model_get(model,&it,PID,pid,DEBUT,debut,-1); return TRUE;
}
static gboolean identite(int pid,guint64 debut) {
    char *s=proc_lire(pid,"stat"); if (!s) return FALSE;
    char *p=strrchr(s,')'); gboolean ok=FALSE;
    if (p) { char **v=g_strsplit(p+2," ",-1); if (g_strv_length(v)>19) ok=g_ascii_strtoull(v[19],NULL,10)==debut; g_strfreev(v); }
    g_free(s); return ok;
}
typedef struct { int pid; guint64 debut; } Cible;
static void envoyer(int pid,guint64 debut,int signal) {
    if (!identite(pid,debut)) { message("Le processus a disparu ou son identifiant a été réutilisé."); return; }
    if (kill(pid,signal)<0) {
        if (errno==EPERM) message("Ce processus appartient à un autre utilisateur. Le pont ruxen-admin ne fournit pas encore d’action de signal sécurisée ; action refusée.");
        else message(g_strerror(errno));
    }
}
static gboolean proposer_force(gpointer data) {
    Cible *c=data;
    if (identite(c->pid,c->debut)&&confirmer("Ce processus fonctionne encore. Forcer sa fermeture ? Les données non enregistrées seront perdues.")) envoyer(c->pid,c->debut,SIGKILL);
    g_free(c); return G_SOURCE_REMOVE;
}
static void action(GtkWidget *widget,gpointer data) {
    (void)widget; int pid; guint64 debut; int sig=GPOINTER_TO_INT(data);
    if (!selection(&pid,&debut)) return;
    char *nom=proc_lire(pid,"comm");
    gboolean protege=pid==1||(nom&&(strstr(nom,"ruxen-session")||strstr(nom,"Xorg")||strstr(nom,"openbox")));
    g_free(nom);
    if (protege&&!confirmer("Attention : cette action sur un processus essentiel peut fermer la session ou arrêter le système. Continuer ?")) return;
    envoyer(pid,debut,sig);
    if (sig==SIGTERM) { Cible *c=g_new(Cible,1); c->pid=pid; c->debut=debut; g_timeout_add_seconds(3,proposer_force,c); }
}
static void proprietes(GtkWidget *widget,gpointer data) {
    (void)widget; (void)data; int pid; guint64 debut; if (!selection(&pid,&debut)||!identite(pid,debut)) return;
    char lien[128], chemin[4096]; g_snprintf(lien,sizeof lien,"/proc/%d/exe",pid);
    ssize_t n=readlink(lien,chemin,sizeof chemin-1); chemin[n>0?n:0]=0;
    char *commande=NULL; gsize taille=0; g_snprintf(lien,sizeof lien,"/proc/%d/cmdline",pid);
    g_file_get_contents(lien,&commande,&taille,NULL); for (gsize i=0;i<taille;i++) if (!commande[i]) commande[i]=' ';
    char *status=proc_lire(pid,"status"), *uptime=lire("/proc/uptime");
    double age=uptime?g_ascii_strtod(uptime,NULL)-(double)debut/sysconf(_SC_CLK_TCK):0;
    time_t demarrage=time(NULL)-(time_t)MAX(0,age); char date[80]; struct tm tm;
    localtime_r(&demarrage,&tm); strftime(date,sizeof date,"%d/%m/%Y %H:%M:%S",&tm);
    char *texte=g_strdup_printf("PID : %d\nProgramme : %s\nCommande : %s\nDémarrage : %s\nThreads : %"G_GUINT64_FORMAT,pid,chemin,commande?commande:"Non accessible",date,valeur(status,"Threads:"));
    char *valide=g_utf8_make_valid(texte,-1);message(valide);g_free(valide); g_free(texte); g_free(commande); g_free(status); g_free(uptime);
}
static void emplacement(GtkWidget *widget,gpointer data) {
    (void)widget; (void)data; int pid; guint64 debut; if (!selection(&pid,&debut)||!identite(pid,debut)) return;
    char lien[128], chemin[4096]; g_snprintf(lien,sizeof lien,"/proc/%d/exe",pid); ssize_t n=readlink(lien,chemin,sizeof chemin-1);
    if (n<0) { message("Emplacement inaccessible."); return; } chemin[n]=0;
    char *parent=g_path_get_dirname(chemin), *uri=g_filename_to_uri(parent,NULL,NULL); GError *erreur=NULL;
    if (uri&&!g_app_info_launch_default_for_uri(uri,NULL,&erreur)) { message(erreur->message); g_clear_error(&erreur); }
    g_free(uri); g_free(parent);
}
static gboolean clavier(GtkWidget *w,GdkEventKey *e,gpointer data) {
    (void)w; (void)data; if (e->keyval==GDK_KEY_Delete) { action(NULL,GINT_TO_POINTER(SIGTERM)); return TRUE; } return FALSE;
}
static gboolean menu(GtkWidget *w,GdkEventButton *e,gpointer data) {
    (void)data; if (e->button!=3) return FALSE;
    GtkTreePath *p=NULL; if (gtk_tree_view_get_path_at_pos(GTK_TREE_VIEW(w),(int)e->x,(int)e->y,&p,NULL,NULL,NULL)) { gtk_tree_view_set_cursor(GTK_TREE_VIEW(w),p,NULL,FALSE); gtk_tree_path_free(p); }
    GtkWidget *menu=gtk_menu_new();
    const char *titres[]={"Terminer","Forcer à quitter","Suspendre","Reprendre","Ouvrir l’emplacement","Propriétés"};
    int signaux[]={SIGTERM,SIGKILL,SIGSTOP,SIGCONT};
    for (int i=0;i<6;i++) { GtkWidget *item=gtk_menu_item_new_with_label(titres[i]); gtk_menu_shell_append(GTK_MENU_SHELL(menu),item);
        if(i<4) g_signal_connect(item,"activate",G_CALLBACK(action),GINT_TO_POINTER(signaux[i]));
        else g_signal_connect(item,"activate",i==4?G_CALLBACK(emplacement):G_CALLBACK(proprietes),NULL);
    }
    g_signal_connect_swapped(menu,"selection-done",G_CALLBACK(gtk_widget_destroy),menu);
    gtk_widget_show_all(menu); gtk_menu_popup_at_pointer(GTK_MENU(menu),(GdkEvent*)e); return TRUE;
}
static GHashTable *fenetres(void) {
    GHashTable *pids=g_hash_table_new(g_direct_hash,g_direct_equal);
    GdkDisplay *gd=gdk_display_get_default(); if (!GDK_IS_X11_DISPLAY(gd)) return pids;
    Display *d=gdk_x11_display_get_xdisplay(gd); Atom type; int format; unsigned long count,rest; unsigned char *data=NULL;
    gdk_x11_display_error_trap_push(gd);
    if (XGetWindowProperty(d,DefaultRootWindow(d),XInternAtom(d,"_NET_CLIENT_LIST",False),0,65536,False,XA_WINDOW,&type,&format,&count,&rest,&data)==Success&&data&&format==32) {
        Window *wins=(Window*)data;
        for (unsigned long i=0;i<count;i++) { unsigned char *v=NULL; unsigned long n;
            if(XGetWindowProperty(d,wins[i],XInternAtom(d,"_NET_WM_PID",False),0,1,False,XA_CARDINAL,&type,&format,&n,&rest,&v)==Success&&v&&n&&format==32) g_hash_table_add(pids,GUINT_TO_POINTER((guint)*(unsigned long*)v));
            if(v) XFree(v);
        }
    }
    if(data) XFree(data);
    gdk_x11_display_error_trap_pop_ignored(gd); return pids;
}
static gboolean visible(GtkTreeModel *model,GtkTreeIter *it,gpointer data) {
    (void)data; char *nom,*user,*commande; int pid; gtk_tree_model_get(model,it,NOM,&nom,USAGER,&user,PID,&pid,COMMANDE,&commande,-1);
    char *texte=g_strdup_printf("%s %s %d %s",nom,user,pid,commande), *normal=g_utf8_casefold(texte,-1), *q=g_utf8_casefold(gtk_entry_get_text(GTK_ENTRY(m.recherche)),-1);
    gboolean oui=strstr(normal,q)!=NULL; g_free(nom); g_free(user);g_free(commande); g_free(texte); g_free(normal); g_free(q); return oui;
}
static void rechercher(GtkEditable *e,gpointer data) { (void)e; (void)data; gtk_tree_model_filter_refilter(m.filtre); }
static void cellule(GtkTreeViewColumn *c,GtkCellRenderer *r,GtkTreeModel *model,GtkTreeIter *it,gpointer data) {
    (void)c; int col=GPOINTER_TO_INT(data); char *texte=NULL;
    if(col==CPU) { double v; gtk_tree_model_get(model,it,col,&v,-1); texte=g_strdup_printf("%.1f %%",v); }
    else { guint64 v; gtk_tree_model_get(model,it,col,&v,-1);
        if (v == RX_NO_RATE) texte=g_strdup("");
        else { char *taille=g_format_size(v); texte=col==RSS?g_strdup(taille):g_strdup_printf("%s/s",taille); g_free(taille); }
    }
    g_object_set(r,"text",texte,NULL); g_free(texte);
}
static gint ordre(GtkTreeModel *model,GtkTreeIter *a,GtkTreeIter *b,gpointer data) {
    (void)data; int ga,gb; char *na,*nb; gtk_tree_model_get(model,a,GROUPE,&ga,NOM,&na,-1); gtk_tree_model_get(model,b,GROUPE,&gb,NOM,&nb,-1);
    int r=ga==gb?g_utf8_collate(na,nb):ga-gb; g_free(na); g_free(nb); return r;
}
static void groupe_cellule(GtkTreeViewColumn *col,GtkCellRenderer *r,GtkTreeModel *model,GtkTreeIter *it,gpointer data) {
    (void)col; (void)data; int g; gtk_tree_model_get(model,it,GROUPE,&g,-1);
    const char *noms[]={"Applications","Processus d’arrière-plan","Système"}; g_object_set(r,"text",noms[CLAMP(g,0,2)],NULL);
}
static void performances(double secondes) {
    char *s=lire("/proc/stat"); guint64 total=0,idle=0; guint coeur=0;
    if(s) { char **lignes=g_strsplit(s,"\n",-1); for(guint i=0;lignes[i];i++) {
        if(!g_str_has_prefix(lignes[i],"cpu")) continue;
        char nom[32]; unsigned long long a=0,b=0,c=0,d=0,e=0,f=0,g=0,h=0;
        if(sscanf(lignes[i],"%31s %llu %llu %llu %llu %llu %llu %llu %llu",nom,&a,&b,&c,&d,&e,&f,&g,&h)<5) continue;
        guint64 t=a+b+c+d+e+f+g+h, repos=d+e;
        if(!strcmp(nom,"cpu")) { total=t; idle=repos; }
        else if(coeur<256) { guint64 dt=t-m.coeur_total[coeur],di=repos-m.coeur_idle[coeur]; m.coeurs[coeur][m.position]=m.coeur_total[coeur]&&dt?100.0*(dt-di)/dt:0; m.coeur_total[coeur]=t; m.coeur_idle[coeur++]=repos; }
    } g_strfreev(lignes); } g_free(s); m.ncoeurs=coeur;
    m.historique[0][m.position]=m.total&&total>m.total?100.0*(1.0-(double)(idle-m.inactif)/(total-m.total)):0;
    m.total=total; m.inactif=idle;
    s=lire("/proc/meminfo"); guint64 mem=valeur(s,"MemTotal:"), dispo=valeur(s,"MemAvailable:"),swap=valeur(s,"SwapTotal:"),libre=valeur(s,"SwapFree:");
    m.historique[1][m.position]=mem?100.0*(mem-dispo)/mem:0; m.historique[2][m.position]=swap?100.0*(swap-libre)/swap:0; g_free(s);
    guint64 disque=0,reseau=0; s=lire("/proc/diskstats");
    if(s) { char **ls=g_strsplit(s,"\n",-1); for(guint i=0;ls[i];i++) { unsigned major,minor; char nom[64]; unsigned long long r,rm,rs,rt,w,wm,ws;
        if(sscanf(ls[i],"%u %u %63s %llu %llu %llu %llu %llu %llu %llu",&major,&minor,nom,&r,&rm,&rs,&rt,&w,&wm,&ws)==10) {
            char *part=g_strdup_printf("/sys/class/block/%s/partition",nom);
            if(!g_file_test(part,G_FILE_TEST_EXISTS)&&!g_str_has_prefix(nom,"loop")&&!g_str_has_prefix(nom,"ram")) disque+=(rs+ws)*512;
            g_free(part);
        }
    } g_strfreev(ls); } g_free(s); s=lire("/proc/net/dev");
    if(s) { char **ls=g_strsplit(s,"\n",-1); for(guint i=0;ls[i];i++) { char *p=strchr(ls[i],':'); if(!p) continue; *p=0; if(!strcmp(g_strstrip(ls[i]),"lo")) continue;
        unsigned long long a[9]; if(sscanf(p+1,"%llu %llu %llu %llu %llu %llu %llu %llu %llu",&a[0],&a[1],&a[2],&a[3],&a[4],&a[5],&a[6],&a[7],&a[8])==9) reseau+=a[0]+a[8];
    } g_strfreev(ls); } g_free(s);
    m.historique[3][m.position]=m.disque&&disque>=m.disque?(disque-m.disque)/secondes:0;
    m.historique[4][m.position]=m.reseau&&reseau>=m.reseau?(reseau-m.reseau)/secondes:0; m.disque=disque; m.reseau=reseau;
    double gpu=rx_gpu_peak("/sys/class/drm");
    m.historique[5][m.position]=gpu;
    char *md=g_format_size((mem-dispo)*1024), *mt=g_format_size(mem*1024), *dd=g_format_size((guint64)m.historique[3][m.position]), *rr=g_format_size((guint64)m.historique[4][m.position]);
    char *texte=g_strdup_printf("CPU  %.1f %% · %u cœurs\nMémoire  %s / %s\nSwap  %.1f %%\nDisque  %s/s\nRéseau  %s/s\nHistorique : 60 secondes",m.historique[0][m.position],coeur,md,mt,m.historique[2][m.position],dd,rr);
    if (gpu>=0) { char *avec_gpu=g_strdup_printf("%s\nGPU le plus actif  %.0f %%",texte,gpu); g_free(texte);texte=avec_gpu; }
    gtk_label_set_text(GTK_LABEL(m.chiffres),texte); g_free(texte);g_free(md);g_free(mt);g_free(dd);g_free(rr);
    m.position=(m.position+1)%40; m.echantillons=MIN(40,m.echantillons+1); gtk_widget_queue_draw(m.dessin);
}
static gboolean actualiser(gpointer data) {
    (void)data; gint64 maintenant=g_get_monotonic_time(); double dt=m.instant?(maintenant-m.instant)/1000000.0:1.5; m.instant=maintenant;
    GtkAdjustment *ajustement=gtk_scrollable_get_vadjustment(GTK_SCROLLABLE(m.vue));
    double defilement=gtk_adjustment_get_value(ajustement);
    performances(MAX(dt,0.001));
    GHashTable *fen=fenetres(), *nouveaux=g_hash_table_new_full(g_direct_hash,g_direct_equal,NULL,g_free), *vus=g_hash_table_new(g_direct_hash,g_direct_equal);
    GHashTable *lignes=g_hash_table_new_full(g_direct_hash,g_direct_equal,NULL,g_free);
    GtkTreeIter ligne; gboolean presente=gtk_tree_model_get_iter_first(GTK_TREE_MODEL(m.liste),&ligne);
    while(presente) {int id;gtk_tree_model_get(GTK_TREE_MODEL(m.liste),&ligne,PID,&id,-1);GtkTreeIter *copie=g_new(GtkTreeIter,1);*copie=ligne;g_hash_table_insert(lignes,GINT_TO_POINTER(id),copie);presente=gtk_tree_model_iter_next(GTK_TREE_MODEL(m.liste),&ligne);}
    DIR *dir=opendir("/proc"); if(!dir) {g_hash_table_destroy(fen);g_hash_table_destroy(nouveaux);g_hash_table_destroy(vus);g_hash_table_destroy(lignes);return G_SOURCE_CONTINUE;}
    struct dirent *ent;
    while((ent=readdir(dir))) {
        int pid=atoi(ent->d_name); if(pid<=0) continue; char *stat=proc_lire(pid,"stat"); if(!stat) continue;
        char *fin=strrchr(stat,')'),*debut=strchr(stat,'('); if(!fin||!debut) {g_free(stat);continue;}
        *fin=0; char *nom=g_utf8_make_valid(debut+1,-1); char **v=g_strsplit(fin+2," ",-1);
        if(g_strv_length(v)<22) {g_strfreev(v);g_free(nom);g_free(stat);continue;}
        Ancien *a=g_new0(Ancien,1); a->ticks=g_ascii_strtoull(v[11],NULL,10)+g_ascii_strtoull(v[12],NULL,10); a->debut=g_ascii_strtoull(v[19],NULL,10);
        Ancien *avant=g_hash_table_lookup(m.precedents,GINT_TO_POINTER(pid)); double cpu=avant&&avant->debut==a->debut&&a->ticks>=avant->ticks?100.0*(a->ticks-avant->ticks)/sysconf(_SC_CLK_TCK)/dt:0;
        char *status=proc_lire(pid,"status"), *io=proc_lire(pid,"io"); uid_t uid=(uid_t)valeur(status,"Uid:"); struct passwd *pw=getpwuid(uid); char uidtexte[32]; g_snprintf(uidtexte,sizeof uidtexte,"%u",(unsigned)uid);
        a->lectures=rx_io_bytes(io,"read_bytes:"); a->ecritures=rx_io_bytes(io,"write_bytes:");
        gboolean meme_processus=avant&&avant->debut==a->debut;
        guint64 debit_l=rx_counter_rate(meme_processus?avant->lectures:RX_NO_RATE,a->lectures,dt);
        guint64 debit_e=rx_counter_rate(meme_processus?avant->ecritures:RX_NO_RATE,a->ecritures,dt);
        int groupe=uid!=getuid()?2:g_hash_table_contains(fen,GINT_TO_POINTER(pid))?0:1;
        const char *etat=v[0][0]=='R'?"Actif":v[0][0]=='T'?"Suspendu":v[0][0]=='Z'?"Zombie":"En attente";
        GtkTreeIter it; GtkTreeIter *existante=g_hash_table_lookup(lignes,GINT_TO_POINTER(pid));
        if(existante)it=*existante;else gtk_list_store_append(m.liste,&it);
        GIcon *icone=g_hash_table_lookup(m.icones,nom);
        if(!icone) {char chemin[128],exe[4096];g_snprintf(chemin,sizeof chemin,"/proc/%d/exe",pid);ssize_t taille=readlink(chemin,exe,sizeof exe-1);if(taille>0){exe[taille]=0;char *base=g_path_get_basename(exe);icone=g_hash_table_lookup(m.icones,base);g_free(base);}}
        /* Lire cmdline directement permet aussi les recherches sur les arguments. */
        char chemin_cmd[128],*cmd=NULL;gsize longueur=0;g_snprintf(chemin_cmd,sizeof chemin_cmd,"/proc/%d/cmdline",pid);
        g_file_get_contents(chemin_cmd,&cmd,&longueur,NULL);for(gsize i=0;i<longueur;i++)if(!cmd[i])cmd[i]=' ';

        char *commande_valide=g_utf8_make_valid(cmd?cmd:"",-1);
        gtk_list_store_set(m.liste,&it,ICONE,icone,NOM,nom,PID,pid,USAGER,pw?pw->pw_name:uidtexte,CPU,cpu,RSS,valeur(status,"VmRSS:")*1024,LECTURE,debit_l,ECRITURE,debit_e,ETAT,etat,GROUPE,groupe,DEBUT,a->debut,COMMANDE,commande_valide,-1);
        g_hash_table_add(vus,GINT_TO_POINTER(pid)); g_hash_table_insert(nouveaux,GINT_TO_POINTER(pid),a);
        g_free(commande_valide);g_free(cmd);g_free(status);g_free(io);g_strfreev(v);g_free(nom);g_free(stat);
    }
    closedir(dir); GtkTreeIter it; gboolean valid=gtk_tree_model_get_iter_first(GTK_TREE_MODEL(m.liste),&it);
    while(valid) {int pid;gtk_tree_model_get(GTK_TREE_MODEL(m.liste),&it,PID,&pid,-1);if(!g_hash_table_contains(vus,GINT_TO_POINTER(pid)))valid=gtk_list_store_remove(m.liste,&it);else valid=gtk_tree_model_iter_next(GTK_TREE_MODEL(m.liste),&it);}
    g_hash_table_destroy(m.precedents);m.precedents=nouveaux;g_hash_table_destroy(vus);g_hash_table_destroy(fen);g_hash_table_destroy(lignes);gtk_adjustment_set_value(ajustement,defilement);return G_SOURCE_CONTINUE;
}
static gboolean graphe(GtkWidget *w,cairo_t *cr,gpointer data) {
    (void)data; guint dernier=(m.position+39)%40;
    int ngraphes=m.echantillons&&m.historique[5][dernier]>=0?6:5;
    double largeur=gtk_widget_get_allocated_width(w), hauteur=gtk_widget_get_allocated_height(w)/(double)ngraphes;
    const char *titres[]={"CPU global et par cœur","Mémoire","Swap","Disque (octets/s)","Réseau (octets/s)","GPU le plus actif (%)"};
    for(int g=0;g<ngraphes;g++) {
        double max=100; if(g==3||g==4) {max=1;for(int i=0;i<40;i++)max=MAX(max,m.historique[g][i]);}
        cairo_set_source_rgb(cr,0.08,0.09,0.12);cairo_move_to(cr,8,g*hauteur+17);cairo_show_text(cr,titres[g]);
        cairo_set_source_rgba(cr,0.2,0.2,0.2,0.12);cairo_rectangle(cr,8,g*hauteur+25,largeur-16,hauteur-35);cairo_stroke(cr);
        guint series=g==0?m.ncoeurs+1:1;
        for(guint s=0;s<series;s++) {cairo_set_source_rgba(cr,0.89,0.61,0.18,s?0.25:1);cairo_set_line_width(cr,s?1:2);
            gboolean precedent=FALSE;
            for(guint i=0;i<m.echantillons;i++) {guint index=(m.position+40-m.echantillons+i)%40;double v=s?m.coeurs[s-1][index]:m.historique[g][index];
                if(v<0) {precedent=FALSE;continue;}
                double x=8+(largeur-16)*(40-m.echantillons+i)/39.0,y=(g+1)*hauteur-10-CLAMP(v/max,0,1)*(hauteur-35);
                if(precedent)cairo_line_to(cr,x,y);else cairo_move_to(cr,x,y);precedent=TRUE;
            } cairo_stroke(cr);
        }
    } return FALSE;
}
static void demarrage(GtkSwitch *interrupteur,GParamSpec *spec,gpointer data) {
    (void)spec; const char *source=data; GKeyFile *cle=g_key_file_new();GError *e=NULL;
    if(g_key_file_load_from_file(cle,source,G_KEY_FILE_KEEP_COMMENTS,&e)) {
        g_key_file_set_boolean(cle,"Desktop Entry","Hidden",!gtk_switch_get_active(interrupteur));
        char *dir=g_build_filename(g_get_user_config_dir(),"autostart",NULL),*nom=g_path_get_basename(source),*dest=g_build_filename(dir,nom,NULL);g_mkdir_with_parents(dir,0700);
        if(!g_key_file_save_to_file(cle,dest,&e))message(e->message);
        g_free(dir);g_free(nom);g_free(dest);
    } else message(e->message);
    g_clear_error(&e);g_key_file_unref(cle);
}
static GtkWidget *page_demarrage(void) {
    GtkWidget *liste=gtk_list_box_new(); GHashTable *fichiers=g_hash_table_new_full(g_str_hash,g_str_equal,g_free,g_free);
    char *perso=g_build_filename(g_get_user_config_dir(),"autostart",NULL);const char *dirs[]={"/etc/xdg/autostart",perso};
    for(guint i=0;i<2;i++) {GDir *d=g_dir_open(dirs[i],0,NULL);if(!d)continue;const char *nom;while((nom=g_dir_read_name(d)))if(g_str_has_suffix(nom,".desktop"))g_hash_table_replace(fichiers,g_strdup(nom),g_build_filename(dirs[i],nom,NULL));g_dir_close(d);}
    GHashTableIter iter;gpointer nom,source;g_hash_table_iter_init(&iter,fichiers);
    while(g_hash_table_iter_next(&iter,&nom,&source)) {GKeyFile *cle=g_key_file_new();if(g_key_file_load_from_file(cle,source,0,NULL)) {char *titre=g_key_file_get_locale_string(cle,"Desktop Entry","Name",NULL,NULL);GtkWidget *row=gtk_box_new(GTK_ORIENTATION_HORIZONTAL,12),*sw=gtk_switch_new(),*texte=gtk_label_new(titre?titre:nom);gtk_widget_set_margin_start(row,16);gtk_widget_set_margin_end(row,16);gtk_widget_set_margin_top(row,10);gtk_widget_set_margin_bottom(row,10);gtk_label_set_xalign(GTK_LABEL(texte),0);gtk_box_pack_start(GTK_BOX(row),texte,TRUE,TRUE,0);gtk_box_pack_end(GTK_BOX(row),sw,FALSE,FALSE,0);gtk_switch_set_active(GTK_SWITCH(sw),!g_key_file_get_boolean(cle,"Desktop Entry","Hidden",NULL));g_object_set_data_full(G_OBJECT(sw),"source",g_strdup(source),g_free);g_signal_connect(sw,"notify::active",G_CALLBACK(demarrage),g_object_get_data(G_OBJECT(sw),"source"));gtk_list_box_insert(GTK_LIST_BOX(liste),row,-1);g_free(titre);}g_key_file_unref(cle);}
    g_hash_table_destroy(fichiers);g_free(perso);GtkWidget *scroll=gtk_scrolled_window_new(NULL,NULL);gtk_container_add(GTK_CONTAINER(scroll),liste);return scroll;
}
static void activer(GtkApplication *app,gpointer data) {
    (void)data;if(m.fenetre){gtk_window_present(GTK_WINDOW(m.fenetre));return;}
    m.precedents=g_hash_table_new_full(g_direct_hash,g_direct_equal,NULL,g_free);m.icones=g_hash_table_new_full(g_str_hash,g_str_equal,g_free,g_object_unref);
    GList *applications=g_app_info_get_all();for(GList *l=applications;l;l=l->next){GAppInfo *a=l->data;const char *exe=g_app_info_get_executable(a);GIcon *ic=g_app_info_get_icon(a);if(exe&&ic){char *base=g_path_get_basename(exe);g_hash_table_replace(m.icones,base,g_object_ref(ic));}}g_list_free_full(applications,g_object_unref);
    m.fenetre=gtk_application_window_new(app);gtk_window_set_default_size(GTK_WINDOW(m.fenetre),1120,720);
    GtkWidget *bar=gtk_header_bar_new();gtk_header_bar_set_title(GTK_HEADER_BAR(bar),"Gestionnaire des tâches");gtk_header_bar_set_show_close_button(GTK_HEADER_BAR(bar),TRUE);gtk_window_set_titlebar(GTK_WINDOW(m.fenetre),bar);
    GtkCssProvider *css=gtk_css_provider_new();
    gtk_css_provider_load_from_data(css,"window {background:#fbfaf7;color:#14161f;} button, entry {border-radius:12px;} treeview:selected {background:#e39b2d;color:#14161f;}",-1,NULL);
    gtk_style_context_add_provider_for_screen(gdk_screen_get_default(),GTK_STYLE_PROVIDER(css),GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);g_object_unref(css);
    GtkWidget *onglets=gtk_notebook_new(),*page=gtk_box_new(GTK_ORIENTATION_VERTICAL,8),*outils=gtk_box_new(GTK_ORIENTATION_HORIZONTAL,8);gtk_container_add(GTK_CONTAINER(m.fenetre),onglets);
    m.recherche=gtk_search_entry_new();gtk_entry_set_placeholder_text(GTK_ENTRY(m.recherche),"Rechercher un processus, un PID, un utilisateur");gtk_box_pack_start(GTK_BOX(outils),m.recherche,TRUE,TRUE,0);
    const char *boutons[]={"Fin de tâche","Forcer à quitter"};for(int i=0;i<2;i++){GtkWidget *b=gtk_button_new_with_label(boutons[i]);g_signal_connect(b,"clicked",G_CALLBACK(action),GINT_TO_POINTER(i?SIGKILL:SIGTERM));gtk_box_pack_start(GTK_BOX(outils),b,FALSE,FALSE,0);}gtk_box_pack_start(GTK_BOX(page),outils,FALSE,FALSE,0);
    m.liste=gtk_list_store_new(COLONNES,G_TYPE_ICON,G_TYPE_STRING,G_TYPE_INT,G_TYPE_STRING,G_TYPE_DOUBLE,G_TYPE_UINT64,G_TYPE_UINT64,G_TYPE_UINT64,G_TYPE_STRING,G_TYPE_INT,G_TYPE_UINT64,G_TYPE_STRING);
    m.filtre=GTK_TREE_MODEL_FILTER(gtk_tree_model_filter_new(GTK_TREE_MODEL(m.liste),NULL));gtk_tree_model_filter_set_visible_func(m.filtre,visible,NULL,NULL);
    GtkTreeModel *tri=gtk_tree_model_sort_new_with_model(GTK_TREE_MODEL(m.filtre));gtk_tree_sortable_set_sort_func(GTK_TREE_SORTABLE(tri),NOM,ordre,NULL,NULL);gtk_tree_sortable_set_sort_column_id(GTK_TREE_SORTABLE(tri),NOM,GTK_SORT_ASCENDING);
    m.vue=gtk_tree_view_new_with_model(tri);g_object_unref(tri);GtkTreeViewColumn *col=gtk_tree_view_column_new();gtk_tree_view_column_set_title(col,"Nom / groupe");GtkCellRenderer *icone=gtk_cell_renderer_pixbuf_new(),*texte=gtk_cell_renderer_text_new();gtk_tree_view_column_pack_start(col,icone,FALSE);gtk_tree_view_column_add_attribute(col,icone,"gicon",ICONE);gtk_tree_view_column_pack_start(col,texte,TRUE);gtk_tree_view_column_add_attribute(col,texte,"text",NOM);gtk_tree_view_column_set_sort_column_id(col,NOM);gtk_tree_view_append_column(GTK_TREE_VIEW(m.vue),col);
    GtkTreeViewColumn *groupe=gtk_tree_view_column_new(); GtkCellRenderer *gr=gtk_cell_renderer_text_new();
    gtk_tree_view_column_set_title(groupe,"Groupe"); gtk_tree_view_column_pack_start(groupe,gr,TRUE);
    gtk_tree_view_column_set_cell_data_func(groupe,gr,groupe_cellule,NULL,NULL); gtk_tree_view_append_column(GTK_TREE_VIEW(m.vue),groupe);
    const char *titres[]={"PID","Utilisateur","CPU","Mémoire","Lecture disque","Écriture disque","État"};int champs[]={PID,USAGER,CPU,RSS,LECTURE,ECRITURE,ETAT};
    for(int i=0;i<7;i++){GtkCellRenderer *r=gtk_cell_renderer_text_new();GtkTreeViewColumn *c=gtk_tree_view_column_new();gtk_tree_view_column_set_title(c,titres[i]);gtk_tree_view_column_pack_start(c,r,TRUE);if(champs[i]>=CPU&&champs[i]<=ECRITURE)gtk_tree_view_column_set_cell_data_func(c,r,cellule,GINT_TO_POINTER(champs[i]),NULL);else gtk_tree_view_column_add_attribute(c,r,"text",champs[i]);gtk_tree_view_column_set_sort_column_id(c,champs[i]);gtk_tree_view_column_set_resizable(c,TRUE);gtk_tree_view_append_column(GTK_TREE_VIEW(m.vue),c);}
    GtkWidget *scroll=gtk_scrolled_window_new(NULL,NULL);gtk_container_add(GTK_CONTAINER(scroll),m.vue);gtk_box_pack_start(GTK_BOX(page),scroll,TRUE,TRUE,0);gtk_notebook_append_page(GTK_NOTEBOOK(onglets),page,gtk_label_new("Processus"));
    GtkWidget *perf=gtk_box_new(GTK_ORIENTATION_HORIZONTAL,24);m.chiffres=gtk_label_new("");gtk_label_set_xalign(GTK_LABEL(m.chiffres),0);gtk_box_pack_start(GTK_BOX(perf),m.chiffres,FALSE,FALSE,16);m.dessin=gtk_drawing_area_new();gtk_widget_set_size_request(m.dessin,520,540);gtk_box_pack_start(GTK_BOX(perf),m.dessin,TRUE,TRUE,8);g_signal_connect(m.dessin,"draw",G_CALLBACK(graphe),NULL);gtk_notebook_append_page(GTK_NOTEBOOK(onglets),perf,gtk_label_new("Performances"));gtk_notebook_append_page(GTK_NOTEBOOK(onglets),page_demarrage(),gtk_label_new("Démarrage"));
    g_signal_connect(m.recherche,"changed",G_CALLBACK(rechercher),NULL);g_signal_connect(m.vue,"button-press-event",G_CALLBACK(menu),NULL);g_signal_connect(m.vue,"key-press-event",G_CALLBACK(clavier),NULL);actualiser(NULL);g_timeout_add(1500,actualiser,NULL);gtk_widget_show_all(m.fenetre);
}
int main(int argc,char **argv) {GtkApplication *app=gtk_application_new("org.ruxen.Tasks",G_APPLICATION_DEFAULT_FLAGS);g_signal_connect(app,"activate",G_CALLBACK(activer),NULL);int code=g_application_run(G_APPLICATION(app),argc,argv);g_object_unref(app);return code;}
