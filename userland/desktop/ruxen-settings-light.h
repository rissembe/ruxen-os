#ifndef RUXEN_SETTINGS_LIGHT_H
#define RUXEN_SETTINGS_LIGHT_H
#include <gio/gio.h>
static void rxl_result(GObject *source,GAsyncResult *result,gpointer data) {
    GtkLabel *status=data; char *out=NULL,*err=NULL; GError *error=NULL;
    gboolean ok=g_subprocess_communicate_utf8_finish(G_SUBPROCESS(source),result,&out,&err,&error);
    if(!ok || !g_subprocess_get_successful(G_SUBPROCESS(source))) gtk_label_set_text(status,error?error->message:(err?err:"Le réglage n’a pas pu être appliqué."));
    else {
        gint64 before=0,available=0; gboolean enabled=FALSE,recommended=FALSE;
        char **lines=g_strsplit(out?out:"","\n",-1);
        for(int i=0;lines[i];i++) {
            if(g_str_has_prefix(lines[i],"before_kib=")) before=g_ascii_strtoll(lines[i]+11,NULL,10);
            if(g_str_has_prefix(lines[i],"available_kib=")) available=g_ascii_strtoll(lines[i]+14,NULL,10);
            if(!strcmp(lines[i],"enabled=1")) enabled=TRUE;
            if(!strcmp(lines[i],"recommended=1")) recommended=TRUE;
        }
        char *message;
        if(available) message=g_strdup_printf("Mode léger %s. %s\nMémoire disponible : %" G_GINT64_FORMAT " Mio. Variation depuis le changement : %" G_GINT64_FORMAT " Mio (autres applications comprises).",enabled?"activé":"désactivé",recommended?"Conseillé sur cet ordinateur.":"",available/1024,before?(available-before)/1024:0);
        else message=g_strdup(out?out:"");
        gtk_label_set_text(status,message); g_free(message); g_strfreev(lines);
    }
    g_clear_error(&error); g_free(out); g_free(err); g_object_unref(status);
}
static void rxl_run(GtkButton *button,gpointer data) {
    GtkLabel *status=data; const char *action=g_object_get_data(G_OBJECT(button),"light-action");
    GError *error=NULL; GSubprocess *p=g_subprocess_new(G_SUBPROCESS_FLAGS_STDOUT_PIPE|G_SUBPROCESS_FLAGS_STDERR_PIPE,&error,"/etc/ruxen-light",action,NULL);
    if(!p) {gtk_label_set_text(status,error->message);g_error_free(error);return;}
    g_subprocess_communicate_utf8_async(p,NULL,NULL,rxl_result,g_object_ref(status)); g_object_unref(p);
}
static gboolean light_settings_page(const char *page,GtkWidget *body) {
    if(g_strcmp0(page,"Mode léger")) return FALSE;
    GtkWidget *explanation=gtk_label_new("Moins d’effets et d’aperçus pour garder un ordinateur réactif.\nLa mémoire compressée demande le raccordement système décrit dans la documentation.");
    gtk_label_set_line_wrap(GTK_LABEL(explanation),TRUE); gtk_box_pack_start(GTK_BOX(body),explanation,FALSE,FALSE,0);
    GtkWidget *status=gtk_label_new("Vérifiez l’état pour mesurer la mémoire disponible."); gtk_label_set_line_wrap(GTK_LABEL(status),TRUE);
    const char *actions[]={"on","off","auto","status"}; const char *titles[]={"Activer","Désactiver","Choisir automatiquement","Actualiser la mémoire"};
    for(int i=0;i<4;i++) {GtkWidget *b=gtk_button_new_with_label(titles[i]);g_object_set_data(G_OBJECT(b),"light-action",(gpointer)actions[i]);g_signal_connect_object(b,"clicked",G_CALLBACK(rxl_run),status,0);gtk_box_pack_start(GTK_BOX(body),b,FALSE,FALSE,0);}
    gtk_box_pack_start(GTK_BOX(body),status,FALSE,FALSE,0); return TRUE;
}
#endif
