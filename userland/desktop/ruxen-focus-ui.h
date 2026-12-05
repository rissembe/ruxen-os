#ifndef RUXEN_FOCUS_UI_H
#define RUXEN_FOCUS_UI_H
#include <gtk/gtk.h>
#include <glib/gstdio.h>
#include <sys/stat.h>
#include <X11/Xatom.h>
/* Le même contenu est utilisable dans Paramètres et dans l’application. */
static char *rxf_path(const char *file) {
    char *dir=g_build_filename(g_get_user_data_dir(),"ruxen","focus",NULL);
    g_mkdir_with_parents(dir,0700); g_chmod(dir,0700); char *p=g_build_filename(dir,file,NULL); g_free(dir); return p;
}
static void rxf_write(const char *file,GKeyFile *k) {
    char *p=rxf_path(file); gsize n; char *s=g_key_file_to_data(k,&n,NULL);
    g_file_set_contents(p,s,(gssize)n,NULL); g_chmod(p,0600); g_free(s); g_free(p);
}
static void rxf_start(GtkButton *b,gpointer data) {
    (void)b; int minutes=gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(data));
    GKeyFile *k=g_key_file_new(); gint64 start=g_get_real_time()/G_USEC_PER_SEC;
    g_key_file_set_int64(k,"Session","start",start); g_key_file_set_int64(k,"Session","end",start+minutes*60);
    rxf_write("session.ini",k); g_key_file_unref(k);
    char *p=rxf_path("silence"); g_file_set_contents(p,"1\n",-1,NULL); g_chmod(p,0600); g_free(p);
    gtk_button_set_label(b,"Séance démarrée");
}
static void rxf_cancel(GtkButton *b,gpointer data) {
    (void)b; (void)data; GKeyFile *k=g_key_file_new(); rxf_write("session.ini",k); g_key_file_unref(k);
    char *p=rxf_path("silence"); g_unlink(p); g_free(p);
}
static void rxf_erase(GtkButton *b,gpointer data) {
    (void)data; char *dir=rxf_path(""); GDir *d=g_dir_open(dir,0,NULL); const char *name;
    if(d) { while((name=g_dir_read_name(d))) {
        /* Le verrou reste en place pour empêcher un deuxième démon. */
        if(!strcmp(name,"daemon.lock")) continue;
        char *p=g_build_filename(dir,name,NULL); g_unlink(p); g_free(p);
    } g_dir_close(d); } g_free(dir); gtk_button_set_label(b,"Historique effacé");
}
static void rxf_rules(GtkButton *b,gpointer data) {
    GtkWidget **w=data; const char *app=gtk_entry_get_text(GTK_ENTRY(w[0]));
    if(!*app || strlen(app)>199 || strpbrk(app,"\n\r[]= ")) { gtk_button_set_label(b,"Indiquez une classe d’application valide"); return; }
    char *p=rxf_path("regles.ini"); GKeyFile *k=g_key_file_new(); g_key_file_load_from_file(k,p,0,NULL); g_free(p);
    g_key_file_set_integer(k,"Limites",app,gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(w[1])));
    g_key_file_set_boolean(k,"Blocage",app,gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(w[2])));
    rxf_write("regles.ini",k); g_key_file_unref(k); gtk_button_set_label(b,"Règle enregistrée");
}
static void rxf_sites(GtkButton *b,gpointer data) {
    const char *input=gtk_entry_get_text(GTK_ENTRY(data)); char **domains=g_strsplit(input,",",-1);
    GKeyFile *k=g_key_file_new(); char *p=rxf_path("regles.ini"); g_key_file_load_from_file(k,p,0,NULL); g_free(p);
    g_key_file_remove_group(k,"Sites",NULL);
    for(int i=0;domains[i];i++) {
        char *domain=g_strstrip(domains[i]); if(!*domain) continue;
        gboolean valid=strchr(domain,'.')!=NULL && strlen(domain)<=253;
        for(const char *c=domain;*c;c++) if(!g_ascii_isalnum(*c) && *c!='.' && *c!='-') valid=FALSE;
        if(!valid) { gtk_button_set_label(b,"Indiquez des domaines séparés par des virgules"); g_strfreev(domains); g_key_file_unref(k); return; }
        char *lower=g_ascii_strdown(domain,-1); g_key_file_set_boolean(k,"Sites",lower,TRUE); g_free(lower);
    }
    rxf_write("regles.ini",k); g_key_file_unref(k); g_strfreev(domains);
    gtk_button_set_label(b,"Sites enregistrés (raccordement navigateur requis)");
}
static void rxf_free_widgets(gpointer data,GClosure *closure) { (void)closure; g_free(data); }
static gboolean rxf_graph(GtkWidget *widget,cairo_t *cr,gpointer data) {
    (void)data; double width=gtk_widget_get_allocated_width(widget)/7.0;
    GDateTime *now=g_date_time_new_now_local(); gint64 totals[7]={0}; gint64 maximum=3600;
    for(int i=0;i<7;i++) {
        GDateTime *day=g_date_time_add_days(now,i-6); char *file=g_date_time_format(day,"%F.ini"),*p=rxf_path(file);
        GKeyFile *k=g_key_file_new(); g_key_file_load_from_file(k,p,0,NULL); gsize n=0;
        char **keys=g_key_file_get_keys(k,"Applications",&n,NULL);
        for(gsize j=0;j<n;j++) totals[i]+=g_key_file_get_int64(k,"Applications",keys[j],NULL);
        maximum=MAX(maximum,totals[i]); g_strfreev(keys); g_key_file_unref(k); g_free(file); g_free(p); g_date_time_unref(day);
    }
    for(int i=0;i<7;i++) {
        double h=80.0*totals[i]/maximum; cairo_set_source_rgb(cr,.89,.61,.18); cairo_rectangle(cr,i*width+6,85-h,width-12,h); cairo_fill(cr);
        cairo_set_source_rgb(cr,.08,.09,.12); cairo_move_to(cr,i*width+6,105);
        char *s=g_strdup_printf("%" G_GINT64_FORMAT " min",totals[i]/60); cairo_show_text(cr,s); g_free(s);
    } g_date_time_unref(now); return FALSE;
}
static void rxf_page(GtkWidget *body) {
    GtkWidget *title=gtk_label_new("Concentration et temps d’écran"); gtk_box_pack_start(GTK_BOX(body),title,FALSE,FALSE,0);
    GtkWidget *description=gtk_label_new("Les 7 derniers jours, du plus ancien à aujourd’hui.\nTout reste sur cet ordinateur. Le suivi s’arrête après une minute sans activité.");
    gtk_label_set_line_wrap(GTK_LABEL(description),TRUE); gtk_box_pack_start(GTK_BOX(body),description,FALSE,FALSE,0);
    GtkWidget *graph=gtk_drawing_area_new(); gtk_widget_set_size_request(graph,350,115); g_signal_connect(graph,"draw",G_CALLBACK(rxf_graph),NULL); gtk_box_pack_start(GTK_BOX(body),graph,FALSE,FALSE,0);
    GDateTime *today=g_date_time_new_now_local(); char *dayfile=g_date_time_format(today,"%F.ini");
    char *today_path=rxf_path(dayfile); GKeyFile *usage=g_key_file_new(); g_key_file_load_from_file(usage,today_path,0,NULL);
    gsize app_count=0; char **app_names=g_key_file_get_keys(usage,"Applications",&app_count,NULL);
    GString *daily=g_string_new("Aujourd’hui, par application :");
    for(gsize i=0;i<app_count;i++) g_string_append_printf(daily,"\n%s : %" G_GINT64_FORMAT " min",app_names[i],g_key_file_get_int64(usage,"Applications",app_names[i],NULL)/60);
    if(!app_count) g_string_append(daily," aucun temps enregistré");
    GtkWidget *daily_label=gtk_label_new(daily->str); gtk_label_set_selectable(GTK_LABEL(daily_label),TRUE);
    GtkWidget *scroll=gtk_scrolled_window_new(NULL,NULL); gtk_widget_set_size_request(scroll,-1,90); gtk_container_add(GTK_CONTAINER(scroll),daily_label);
    gtk_box_pack_start(GTK_BOX(body),scroll,FALSE,FALSE,0);
    g_string_free(daily,TRUE);g_strfreev(app_names);g_key_file_unref(usage);g_free(today_path);g_free(dayfile);g_date_time_unref(today);
    GtkWidget *minutes=gtk_spin_button_new_with_range(1,240,1); gtk_spin_button_set_value(GTK_SPIN_BUTTON(minutes),25);
    gtk_box_pack_start(GTK_BOX(body),gtk_label_new("Durée en minutes : 25, 50 ou votre choix"),FALSE,FALSE,0); gtk_box_pack_start(GTK_BOX(body),minutes,FALSE,FALSE,0);
    GtkWidget *start=gtk_button_new_with_label("Commencer"); g_signal_connect(start,"clicked",G_CALLBACK(rxf_start),minutes); gtk_box_pack_start(GTK_BOX(body),start,FALSE,FALSE,0);
    GtkWidget *cancel=gtk_button_new_with_label("Terminer la séance"); g_signal_connect(cancel,"clicked",G_CALLBACK(rxf_cancel),NULL); gtk_box_pack_start(GTK_BOX(body),cancel,FALSE,FALSE,0);
    char *p=rxf_path("resume.txt"),*summary=NULL; g_file_get_contents(p,&summary,NULL,NULL); g_free(p);
    gtk_box_pack_start(GTK_BOX(body),gtk_label_new(summary?summary:"Votre résumé apparaîtra ici après la séance."),FALSE,FALSE,0); g_free(summary);
    GtkWidget **w=g_new0(GtkWidget *,3); w[0]=gtk_entry_new(); gtk_entry_set_placeholder_text(GTK_ENTRY(w[0]),"Nom technique de l’application, par exemple ruxen-navigateur");
    w[1]=gtk_spin_button_new_with_range(0,1440,10); w[2]=gtk_check_button_new_with_label("Réduire cette application pendant la séance");
    gtk_box_pack_start(GTK_BOX(body),gtk_label_new("Limite douce en minutes (0 : aucune). Pour prolonger de 10 minutes, augmentez la limite."),FALSE,FALSE,0);
    for(int i=0;i<3;i++) gtk_box_pack_start(GTK_BOX(body),w[i],FALSE,FALSE,0);
    GtkWidget *rule=gtk_button_new_with_label("Enregistrer la règle"); g_signal_connect_data(rule,"clicked",G_CALLBACK(rxf_rules),w,rxf_free_widgets,0); gtk_box_pack_start(GTK_BOX(body),rule,FALSE,FALSE,0);
    GtkWidget *sites=gtk_entry_new(); gtk_entry_set_placeholder_text(GTK_ENTRY(sites),"Sites distrayants : exemple.fr, autre.fr");
    p=rxf_path("regles.ini"); GKeyFile *site_rules=g_key_file_new(); g_key_file_load_from_file(site_rules,p,0,NULL); g_free(p);
    char **domains=g_key_file_get_keys(site_rules,"Sites",NULL,NULL);
    if(domains) {char *joined=g_strjoinv(", ",domains); gtk_entry_set_text(GTK_ENTRY(sites),joined);g_free(joined);g_strfreev(domains);} g_key_file_unref(site_rules);
    gtk_box_pack_start(GTK_BOX(body),sites,FALSE,FALSE,0);
    GtkWidget *site_button=gtk_button_new_with_label("Enregistrer les sites (navigateur à raccorder)");
    g_signal_connect_object(site_button,"clicked",G_CALLBACK(rxf_sites),sites,0); gtk_box_pack_start(GTK_BOX(body),site_button,FALSE,FALSE,0);
    GtkWidget *erase=gtk_button_new_with_label("Effacer tout le suivi et les règles"); g_signal_connect(erase,"clicked",G_CALLBACK(rxf_erase),NULL); gtk_box_pack_start(GTK_BOX(body),erase,FALSE,FALSE,0);
}
#endif
