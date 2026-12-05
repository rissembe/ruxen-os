/* Lecteur natif GTK3 / GStreamer 1.22 ; aucune commande de lecture externe. */
#include <gtk/gtk.h>
#include <gst/gst.h>
#include <gst/pbutils/pbutils.h>
#include <gst/tag/tag.h>
#include <string.h>
#include "ruxen-windowing.h"

typedef struct {
    GtkWidget *modifier,*win,*picture,*overlay,*controls,*scale,*temps,*play,*volume,*audio,*sous_titres,*liste,*titre,*artiste,*pochette,*visuel,*url,*speed;
    GstElement *player;
    GstDiscoverer *discoverer;
    GPtrArray *file;
    guint index,timer,bus_watch;
    gboolean glisse,plein,muet,boucle,aleatoire,video,ferme;
    gint64 duree,interaction;
    double vitesse;
    gboolean bibliotheque;
    GHashTable *connus;
    GCancellable *annulation;
} Lecteur;
static Lecteur l;
static void ouvrir_uri(const char *uri);
static void erreur(const char *texte) {
    GtkWidget *d=gtk_message_dialog_new(GTK_WINDOW(l.win),GTK_DIALOG_DESTROY_WITH_PARENT,GTK_MESSAGE_ERROR,GTK_BUTTONS_CLOSE,"%s",texte);
    g_signal_connect_swapped(d,"response",G_CALLBACK(gtk_widget_destroy),d);gtk_widget_show(d);
}
static void plein_ecran(void) {l.plein=!l.plein;if(l.plein)gtk_window_fullscreen(GTK_WINDOW(l.win));else gtk_window_unfullscreen(GTK_WINDOW(l.win));}
static void pause_lecture(void) {
    GstState etat;gst_element_get_state(l.player,&etat,NULL,0);gboolean joue=etat==GST_STATE_PLAYING;
    gst_element_set_state(l.player,joue?GST_STATE_PAUSED:GST_STATE_PLAYING);gtk_button_set_label(GTK_BUTTON(l.play),joue?"Lecture":"Pause");
}
static void positionner(gint64 position) {
    gst_element_seek(l.player,l.vitesse,GST_FORMAT_TIME,GST_SEEK_FLAG_FLUSH|GST_SEEK_FLAG_ACCURATE,GST_SEEK_TYPE_SET,MAX((gint64)0,position),GST_SEEK_TYPE_NONE,GST_CLOCK_TIME_NONE);
}
static void decaler(gint64 delta) {gint64 p=0;if(gst_element_query_position(l.player,GST_FORMAT_TIME,&p))positionner(p+delta);}
static void suivant(int direction) {
    if(!l.file->len)return;
    if(l.aleatoire&&l.file->len>1) {guint ancien=l.index;do{l.index=g_random_int_range(0,(gint)l.file->len);}while(l.index==ancien);}
    else l.index=(l.index+l.file->len+direction)%l.file->len;
    ouvrir_uri(g_ptr_array_index(l.file,l.index));
}
/* Publication du lecteur sur le bus de session pour les commandes de l’Îlot. */
static GDBusConnection *media_bus;
static GVariant *media_property(GDBusConnection *c, const char *sender, const char *path,
    const char *interface, const char *property, GError **error, gpointer data) {
    (void)c; (void)sender; (void)path; (void)interface; (void)error; (void)data;
    if (!strcmp(property,"Identity")) return g_variant_new_string("Ruxen Musique");
    if (!strcmp(property,"PlaybackStatus")) {
        GstState state; gst_element_get_state(l.player,&state,NULL,0);
        return g_variant_new_string(state==GST_STATE_PLAYING?"Playing":state==GST_STATE_PAUSED?"Paused":"Stopped");
    }
    if (!strcmp(property,"Position")) {
        gint64 position=0; gst_element_query_position(l.player,GST_FORMAT_TIME,&position);
        return g_variant_new_int64(position/1000);
    }
    if (!strcmp(property,"Metadata")) {
        GVariantBuilder b; g_variant_builder_init(&b,G_VARIANT_TYPE("a{sv}"));
        g_variant_builder_add(&b,"{sv}","mpris:trackid",g_variant_new_object_path("/org/mpris/MediaPlayer2/track/current"));
        g_variant_builder_add(&b,"{sv}","xesam:title",g_variant_new_string(gtk_label_get_text(GTK_LABEL(l.titre))));
        const char *artists[]={gtk_label_get_text(GTK_LABEL(l.artiste)),NULL};
        g_variant_builder_add(&b,"{sv}","xesam:artist",g_variant_new_strv(artists,-1));
        g_variant_builder_add(&b,"{sv}","mpris:length",g_variant_new_int64(MAX((gint64)0,l.duree)/1000));
        return g_variant_builder_end(&b);
    }
    return NULL;
}
static void media_method(GDBusConnection *c, const char *sender, const char *path,
    const char *interface, const char *method, GVariant *params, GDBusMethodInvocation *call, gpointer data) {
    (void)c; (void)sender; (void)path; (void)interface; (void)params; (void)data;
    if (!strcmp(method,"PlayPause")) pause_lecture();
    else if (!strcmp(method,"Next")) suivant(1);
    else if (!strcmp(method,"Previous")) suivant(-1);
    else {g_dbus_method_invocation_return_error(call,G_DBUS_ERROR,G_DBUS_ERROR_UNKNOWN_METHOD,"Commande inconnue");return;}
    g_dbus_method_invocation_return_value(call,NULL);
}
static void media_acquired(GDBusConnection *c, const char *name, gpointer data) {
    (void)name; (void)data;
    static const char xml[]="<node><interface name='org.mpris.MediaPlayer2'><property name='Identity' type='s' access='read'/></interface>"
        "<interface name='org.mpris.MediaPlayer2.Player'><method name='PlayPause'/><method name='Next'/><method name='Previous'/>"
        "<property name='PlaybackStatus' type='s' access='read'/><property name='Metadata' type='a{sv}' access='read'/><property name='Position' type='x' access='read'/></interface></node>";
    static const GDBusInterfaceVTable table={.method_call=media_method,.get_property=media_property};
    GDBusNodeInfo *info=g_dbus_node_info_new_for_xml(xml,NULL);
    if (!info) return;
    for (int i=0;info->interfaces[i];i++) g_dbus_connection_register_object(c,"/org/mpris/MediaPlayer2",info->interfaces[i],&table,NULL,NULL,NULL);
    g_dbus_node_info_unref(info); media_bus=c;
}
static void media_publish(void) {
    if (!media_bus) return;
    static GVariant *previous;
    GVariantBuilder changed; g_variant_builder_init(&changed,G_VARIANT_TYPE("a{sv}"));
    const char *keys[]={"PlaybackStatus","Metadata"};
    for (int i=0;i<2;i++) g_variant_builder_add(&changed,"{sv}",keys[i],media_property(NULL,NULL,NULL,NULL,keys[i],NULL,NULL));
    GVariant *values=g_variant_ref_sink(g_variant_builder_end(&changed));
    if (!previous || !g_variant_equal(previous,values)) {
        g_dbus_connection_emit_signal(media_bus,NULL,"/org/mpris/MediaPlayer2","org.freedesktop.DBus.Properties","PropertiesChanged",
            g_variant_new("(s@a{sv}as)","org.mpris.MediaPlayer2.Player",g_variant_ref(values),NULL),NULL);
        if (previous) g_variant_unref(previous);
        previous=g_variant_ref(values);
    }
    g_variant_unref(values);
}
static void ajouter(const char *uri,gboolean jouer) {
    if(g_hash_table_contains(l.connus,uri)) {if(jouer){for(guint i=0;i<l.file->len;i++)if(!strcmp(uri,g_ptr_array_index(l.file,i))){l.index=i;ouvrir_uri(uri);break;}}return;}
    g_hash_table_add(l.connus,g_strdup(uri));
    g_ptr_array_add(l.file,g_strdup(uri));GtkWidget *row=gtk_list_box_row_new();char *nom=g_filename_from_uri(uri,NULL,NULL),*base=nom?g_path_get_basename(nom):g_strdup(uri);
    GtkWidget *texte=gtk_label_new(base);gtk_label_set_xalign(GTK_LABEL(texte),0);gtk_label_set_ellipsize(GTK_LABEL(texte),PANGO_ELLIPSIZE_END);gtk_widget_set_tooltip_text(row,uri);gtk_container_add(GTK_CONTAINER(row),texte);gtk_list_box_insert(GTK_LIST_BOX(l.liste),row,-1);gtk_widget_show_all(row);
    g_object_set_data(G_OBJECT(row),"texte",texte);g_object_set_data_full(G_OBJECT(row),"uri",g_strdup(uri),g_free);
    gst_discoverer_discover_uri_async(l.discoverer,uri);
    if(jouer){l.index=l.file->len-1;ouvrir_uri(uri);}g_free(nom);g_free(base);
}
static void ouvrir_uri(const char *uri) {
    gtk_widget_set_sensitive(l.modifier,FALSE);gst_element_set_state(l.player,GST_STATE_NULL);l.duree=0;l.vitesse=1;gtk_combo_box_set_active(GTK_COMBO_BOX(l.speed),2);
    gtk_image_set_from_icon_name(GTK_IMAGE(l.pochette),"audio-x-generic",GTK_ICON_SIZE_DIALOG);gtk_label_set_text(GTK_LABEL(l.artiste),"");
    char *f=g_filename_from_uri(uri,NULL,NULL),*nom=f?g_path_get_basename(f):g_strdup(uri);gtk_label_set_text(GTK_LABEL(l.titre),nom);g_free(nom);
    char *sub=NULL;if(f){char *point=strrchr(f,'.'),*slash=strrchr(f,'/');if(point&&(!slash||point>slash))*point=0;char *srt=g_strconcat(f,".srt",NULL);if(g_file_test(srt,G_FILE_TEST_IS_REGULAR))sub=g_filename_to_uri(srt,NULL,NULL);g_free(srt);}g_free(f);
    guint flags=0;g_object_get(l.player,"flags",&flags,NULL);g_object_set(l.player,"flags",flags|(1u<<2),"uri",uri,"suburi",sub,NULL);g_free(sub);gst_element_set_state(l.player,GST_STATE_PLAYING);gtk_button_set_label(GTK_BUTTON(l.play),"Pause");
}
static void choisir(GtkWidget *widget,gpointer data) {
    (void)widget;(void)data;GtkWidget *d=gtk_file_chooser_dialog_new("Ouvrir des fichiers audio ou vidéo",GTK_WINDOW(l.win),GTK_FILE_CHOOSER_ACTION_OPEN,"Annuler",GTK_RESPONSE_CANCEL,"Ouvrir",GTK_RESPONSE_ACCEPT,NULL);gtk_file_chooser_set_select_multiple(GTK_FILE_CHOOSER(d),TRUE);
    if(gtk_dialog_run(GTK_DIALOG(d))==GTK_RESPONSE_ACCEPT){GSList *uris=gtk_file_chooser_get_uris(GTK_FILE_CHOOSER(d));gboolean premier=TRUE;for(GSList *i=uris;i;i=i->next){ajouter(i->data,premier);premier=FALSE;}g_slist_free_full(uris,g_free);}gtk_widget_destroy(d);
}
static void ouvrir_url(GtkEntry *entry,gpointer data) {
    (void)data;const char *uri=gtk_entry_get_text(entry);if(gst_uri_is_valid(uri))ajouter(uri,TRUE);else erreur("Saisissez une URL complète, par exemple https://serveur/musique.ogg.");
}
static void modifier_video(GtkWidget *widget,gpointer data) {
    (void)widget;(void)data;if(!l.video||l.index>=l.file->len)return;
    const char *uri=g_ptr_array_index(l.file,l.index);char *chemin=g_filename_from_uri(uri,NULL,NULL);
    if(!chemin){erreur("Enregistrez d’abord cette vidéo sur l’ordinateur pour la modifier.");return;}
    const char *args[]={"ruxen-video-editor",chemin,NULL};GError *e=NULL;
    GSubprocess *processus=g_subprocess_newv(args,G_SUBPROCESS_FLAGS_NONE,&e);
    if(processus)g_object_unref(processus);
    if(e){erreur(e->message);g_error_free(e);}g_free(chemin);
}
static void controle(GtkWidget *widget,gpointer data) {
    (void)widget;switch(GPOINTER_TO_INT(data)) {
        case 0:pause_lecture();break;case 1:suivant(-1);break;case 2:suivant(1);break;
        case 3:l.muet=!l.muet;g_object_set(l.player,"mute",l.muet,NULL);break;
        case 4:plein_ecran();break;
        case 5:gst_element_set_state(l.player,GST_STATE_PAUSED);gst_element_send_event(l.player,gst_event_new_step(GST_FORMAT_BUFFERS,1,1.0,TRUE,FALSE));break;
    }
}
static void options(GtkToggleButton *b,gpointer data) {if(GPOINTER_TO_INT(data)==0)l.boucle=gtk_toggle_button_get_active(b);else l.aleatoire=gtk_toggle_button_get_active(b);}
static void volume(GtkRange *r,gpointer data) {(void)data;g_object_set(l.player,"volume",gtk_range_get_value(r),NULL);}
static void vitesse(GtkComboBox *c,gpointer data) {(void)data;const double taux[]={0.5,0.75,1,1.25,1.5,2};int i=gtk_combo_box_get_active(c);if(i<0)return;l.vitesse=taux[i];gint64 p=0;if(gst_element_query_position(l.player,GST_FORMAT_TIME,&p))positionner(p);}
static void piste(GtkComboBox *c,gpointer data) {
    (void)data;if(g_object_get_data(G_OBJECT(c),"mise-a-jour"))return;
    const char *prop=g_object_get_data(G_OBJECT(c),"propriete");int index=gtk_combo_box_get_active(c)-1;g_object_set(l.player,prop,index,NULL);
    if(!strcmp(prop,"current-text")){guint flags=0;g_object_get(l.player,"flags",&flags,NULL);if(index<0)flags&=~(1u<<2);else flags|=1u<<2;g_object_set(l.player,"flags",flags,NULL);}
}
static void pistes(void) {
    GtkWidget *widgets[]={l.audio,l.sous_titres};const char *types[]={"audio","text"};
    for(int j=0;j<2;j++){g_object_set_data(G_OBJECT(widgets[j]),"mise-a-jour",GINT_TO_POINTER(1));int n=0,actif=-1;char *nombre=g_strconcat("n-",types[j],NULL),*courant=g_strconcat("current-",types[j],NULL);g_object_get(l.player,nombre,&n,courant,&actif,NULL);g_free(nombre);g_free(courant);
        gtk_combo_box_text_remove_all(GTK_COMBO_BOX_TEXT(widgets[j]));gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(widgets[j]),j?"Sans sous-titres":"Automatique");
        for(int i=0;i<n;i++){GstTagList *tags=NULL;char *langue=NULL,*titre=NULL;g_signal_emit_by_name(l.player,j?"get-text-tags":"get-audio-tags",i,&tags);if(tags){gst_tag_list_get_string(tags,GST_TAG_LANGUAGE_CODE,&langue);gst_tag_list_get_string(tags,GST_TAG_TITLE,&titre);gst_tag_list_unref(tags);}char *texte=g_strdup_printf("%s %d%s%s",j?"Sous-titres":"Audio",i+1,langue?" · ":titre?" · ":"",langue?langue:titre?titre:"");gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(widgets[j]),texte);g_free(langue);g_free(titre);g_free(texte);}
        gtk_combo_box_set_active(GTK_COMBO_BOX(widgets[j]),actif+1);g_object_set_data(G_OBJECT(widgets[j]),"mise-a-jour",NULL);
    }
}
static void tags_afficher(const GstTagList *tags) {
    char *titre=NULL,*artiste=NULL,*album=NULL;gst_tag_list_get_string(tags,GST_TAG_TITLE,&titre);gst_tag_list_get_string(tags,GST_TAG_ARTIST,&artiste);gst_tag_list_get_string(tags,GST_TAG_ALBUM,&album);
    if(titre)gtk_label_set_text(GTK_LABEL(l.titre),titre);
    if(artiste||album){char *texte=g_strdup_printf("%s%s%s",artiste?artiste:"",artiste&&album?" · ":"",album?album:"");gtk_label_set_text(GTK_LABEL(l.artiste),texte);g_free(texte);}
    GstSample *image=NULL;if(gst_tag_list_get_sample(tags,GST_TAG_IMAGE,&image)||gst_tag_list_get_sample(tags,GST_TAG_PREVIEW_IMAGE,&image)){GstMapInfo map;GstBuffer *buffer=gst_sample_get_buffer(image);if(buffer&&gst_buffer_map(buffer,&map,GST_MAP_READ)){GdkPixbufLoader *loader=gdk_pixbuf_loader_new();if(gdk_pixbuf_loader_write(loader,map.data,map.size,NULL)&&gdk_pixbuf_loader_close(loader,NULL)){GdkPixbuf *pix=gdk_pixbuf_loader_get_pixbuf(loader);if(pix){GdkPixbuf *petit=gdk_pixbuf_scale_simple(pix,240,240,GDK_INTERP_BILINEAR);gtk_image_set_from_pixbuf(GTK_IMAGE(l.pochette),petit);g_object_unref(petit);}}g_object_unref(loader);gst_buffer_unmap(buffer,&map);}gst_sample_unref(image);}
    g_free(titre);g_free(artiste);g_free(album);
}
static gboolean bus(GstBus *bus,GstMessage *message,gpointer data) {
    (void)bus;(void)data;
    switch(GST_MESSAGE_TYPE(message)) {
        case GST_MESSAGE_ERROR:{GError *e=NULL;char *debug=NULL;gst_message_parse_error(message,&e,&debug);char *texte=g_strdup_printf("Lecture impossible : %s",e->message);erreur(texte);g_free(texte);g_error_free(e);g_free(debug);gst_element_set_state(l.player,GST_STATE_NULL);break;}
        case GST_MESSAGE_ELEMENT:if(gst_is_missing_plugin_message(message)){char *format=gst_missing_plugin_message_get_description(message);char *texte=g_strdup_printf("Codec ou greffon manquant : %s. Installez les greffons multimédias correspondants.",format?format:"format inconnu");erreur(texte);g_free(format);g_free(texte);}break;
        case GST_MESSAGE_EOS:if(l.boucle){if(l.file->len>1)suivant(1);else positionner(0);}else if(l.index+1<l.file->len)suivant(1);else{gst_element_set_state(l.player,GST_STATE_PAUSED);gtk_button_set_label(GTK_BUTTON(l.play),"Lecture");}break;
        case GST_MESSAGE_TAG:{GstTagList *tags=NULL;gst_message_parse_tag(message,&tags);tags_afficher(tags);gst_tag_list_unref(tags);break;}
        case GST_MESSAGE_ASYNC_DONE:{int n=0;g_object_get(l.player,"n-video",&n,NULL);l.video=n>0;gtk_widget_set_sensitive(l.modifier,l.video);gtk_stack_set_visible_child_name(GTK_STACK(l.visuel),l.video?"video":"audio");pistes();break;}
        default:break;
    }return G_SOURCE_CONTINUE;
}
static gboolean tick(gpointer data) {
    media_publish();
    (void)data;gint64 p=0;if(gst_element_query_duration(l.player,GST_FORMAT_TIME,&l.duree)&&gst_element_query_position(l.player,GST_FORMAT_TIME,&p)&&l.duree>0){if(!l.glisse)gtk_range_set_value(GTK_RANGE(l.scale),100.0*p/l.duree);char texte[96];g_snprintf(texte,sizeof texte,"%02"G_GINT64_FORMAT":%02"G_GINT64_FORMAT" / %02"G_GINT64_FORMAT":%02"G_GINT64_FORMAT,p/GST_SECOND/60,p/GST_SECOND%60,l.duree/GST_SECOND/60,l.duree/GST_SECOND%60);gtk_label_set_text(GTK_LABEL(l.temps),texte);}
    gtk_widget_set_visible(l.controls,!l.video||l.glisse||g_get_monotonic_time()-l.interaction<2000000);return G_SOURCE_CONTINUE;
}
static gboolean mouvement(GtkWidget *w,GdkEventMotion *e,gpointer data) {(void)w;(void)e;(void)data;l.interaction=g_get_monotonic_time();gtk_widget_show(l.controls);return FALSE;}
static gboolean clic(GtkWidget *w,GdkEventButton *e,gpointer data) {(void)w;(void)data;if(e->type==GDK_2BUTTON_PRESS){plein_ecran();return TRUE;}return FALSE;}
static gboolean glisser(GtkWidget *w,GdkEventButton *e,gpointer data) {(void)w;(void)e;(void)data;l.glisse=TRUE;return FALSE;}
static gboolean relacher(GtkWidget *w,GdkEventButton *e,gpointer data) {(void)w;(void)e;(void)data;if(l.duree>0)positionner((gint64)(gtk_range_get_value(GTK_RANGE(l.scale))*l.duree/100.0));l.glisse=FALSE;return FALSE;}
static gboolean touches(GtkWidget *w,GdkEventKey *e,gpointer data) {
    (void)w;(void)data;if(GTK_IS_ENTRY(gtk_window_get_focus(GTK_WINDOW(l.win))))return FALSE;
    switch(e->keyval){case GDK_KEY_space:pause_lecture();break;case GDK_KEY_Left:decaler(-5*GST_SECOND);break;case GDK_KEY_Right:decaler(5*GST_SECOND);break;case GDK_KEY_Up:gtk_range_set_value(GTK_RANGE(l.volume),MIN(1,gtk_range_get_value(GTK_RANGE(l.volume))+0.05));break;case GDK_KEY_Down:gtk_range_set_value(GTK_RANGE(l.volume),MAX(0,gtk_range_get_value(GTK_RANGE(l.volume))-0.05));break;case GDK_KEY_m:case GDK_KEY_M:controle(NULL,GINT_TO_POINTER(3));break;case GDK_KEY_f:case GDK_KEY_F:plein_ecran();break;case GDK_KEY_Escape:if(l.plein)plein_ecran();break;case GDK_KEY_n:case GDK_KEY_N:suivant(1);break;case GDK_KEY_p:case GDK_KEY_P:suivant(-1);break;default:return FALSE;}l.interaction=g_get_monotonic_time();return TRUE;
}
static void depot(GtkWidget *w,GdkDragContext *ctx,gint x,gint y,GtkSelectionData *d,guint cible,guint temps,gpointer data) {
    (void)w;(void)x;(void)y;(void)cible;(void)data;char **uris=gtk_selection_data_get_uris(d);gboolean ok=uris&&uris[0];if(ok)for(guint i=0;uris[i];i++)ajouter(uris[i],i==0);g_strfreev(uris);gtk_drag_finish(ctx,ok,FALSE,temps);
}
static void selection(GtkListBox *box,GtkListBoxRow *row,gpointer data) {(void)box;(void)data;l.index=(guint)gtk_list_box_row_get_index(row);ouvrir_uri(g_ptr_array_index(l.file,l.index));}
static void decouvert(GstDiscoverer *d,GstDiscovererInfo *info,GError *error,gpointer data) {
    (void)d;(void)data;if(error||l.ferme)return;const char *uri=gst_discoverer_info_get_uri(info);GList *streams=gst_discoverer_info_get_audio_streams(info);
    GstDiscovererStreamInfo *stream=streams?g_object_ref(streams->data):gst_discoverer_info_get_stream_info(info);
    gst_discoverer_stream_info_list_free(streams);if(!stream)return;
    const GstTagList *tags=gst_discoverer_stream_info_get_tags(stream);if(!tags){g_object_unref(stream);return;}
    char *titre=NULL,*artiste=NULL;gst_tag_list_get_string(tags,GST_TAG_TITLE,&titre);gst_tag_list_get_string(tags,GST_TAG_ARTIST,&artiste);
    if(titre){GList *rows=gtk_container_get_children(GTK_CONTAINER(l.liste));for(GList *r=rows;r;r=r->next){if(!g_strcmp0(uri,g_object_get_data(G_OBJECT(r->data),"uri"))){char *texte=g_strdup_printf("%s%s%s",titre,artiste?" — ":"",artiste?artiste:"");gtk_label_set_text(GTK_LABEL(g_object_get_data(G_OBJECT(r->data),"texte")),texte);g_free(texte);}}g_list_free(rows);}g_free(titre);g_free(artiste);g_object_unref(stream);
}
/* Chaque sous-dossier est énuméré en lots asynchrones ; liens non suivis. */
static void parcourir(GFile *f);
static void lot(GObject *source,GAsyncResult *result,gpointer data) {
    (void)data;GError *error=NULL;GFileEnumerator *enumerateur=G_FILE_ENUMERATOR(source);
    GList *fichiers=g_file_enumerator_next_files_finish(enumerateur,result,&error);
    if(!l.ferme&&!error){for(GList *i=fichiers;i;i=i->next){GFileInfo *info=i->data;
        GFile *f=g_file_enumerator_get_child(enumerateur,info);
        if(g_file_info_get_file_type(info)==G_FILE_TYPE_DIRECTORY)parcourir(f);
        else {const char *type=g_file_info_get_content_type(info);
            if(g_file_info_get_file_type(info)==G_FILE_TYPE_REGULAR&&type&&g_str_has_prefix(type,"audio/")){char *uri=g_file_get_uri(f);ajouter(uri,FALSE);g_free(uri);}}
        g_object_unref(f);
    }}
    if(fichiers&&!error&&!l.ferme)g_file_enumerator_next_files_async(enumerateur,32,G_PRIORITY_DEFAULT,l.annulation,lot,NULL);
    else g_object_unref(enumerateur);
    g_list_free_full(fichiers,g_object_unref);g_clear_error(&error);
}
static void enumere(GObject *source,GAsyncResult *result,gpointer data) {
    (void)data;GError *e=NULL;GFileEnumerator *enumerateur=g_file_enumerate_children_finish(G_FILE(source),result,&e);
    if(enumerateur){if(!l.ferme)g_file_enumerator_next_files_async(enumerateur,32,G_PRIORITY_DEFAULT,l.annulation,lot,NULL);else g_object_unref(enumerateur);}g_clear_error(&e);
}
static void parcourir(GFile *f) {
    g_file_enumerate_children_async(f,"standard::name,standard::type,standard::content-type",G_FILE_QUERY_INFO_NOFOLLOW_SYMLINKS,G_PRIORITY_DEFAULT,l.annulation,enumere,NULL);
}
static void musique(GtkWidget *w,gpointer data) {
    (void)w;(void)data;if(l.bibliotheque)return;l.bibliotheque=TRUE;
    const char *repertoire=g_get_user_special_dir(G_USER_DIRECTORY_MUSIC);char *defaut=NULL;
    if(!repertoire){defaut=g_build_filename(g_get_home_dir(),"Musique",NULL);repertoire=defaut;}
    GFile *f=g_file_new_for_path(repertoire);parcourir(f);g_object_unref(f);g_free(defaut);
}
static void fermer(GtkWidget *w,gpointer data) {(void)w;(void)data;l.ferme=TRUE;g_cancellable_cancel(l.annulation);g_source_remove(l.timer);g_source_remove(l.bus_watch);gst_discoverer_stop(l.discoverer);gst_element_set_state(l.player,GST_STATE_NULL);gtk_main_quit();}
static GtkWidget *bouton(GtkWidget *box,const char *titre,int id) {GtkWidget *b=gtk_button_new_with_label(titre);g_signal_connect(b,"clicked",G_CALLBACK(controle),GINT_TO_POINTER(id));gtk_box_pack_start(GTK_BOX(box),b,FALSE,FALSE,0);return b;}
int main(int argc,char **argv) {
    gst_init(&argc,&argv);gtk_init(&argc,&argv);l.vitesse=1;l.connus=g_hash_table_new_full(g_str_hash,g_str_equal,g_free,NULL);l.file=g_ptr_array_new_with_free_func(g_free);l.annulation=g_cancellable_new();l.player=gst_element_factory_make("playbin","lecteur");GstElement *sink=gst_element_factory_make("gtksink","video");GError *error=NULL;l.discoverer=gst_discoverer_new(5*GST_SECOND,&error);
    if(!l.player||!sink||!l.discoverer){g_printerr("Lecture indisponible : playbin, gtksink ou GstDiscoverer absent. %s\n",error?error->message:"");g_clear_error(&error);return 1;}
    g_signal_connect(l.discoverer,"discovered",G_CALLBACK(decouvert),NULL);gst_discoverer_start(l.discoverer);g_object_set(l.player,"video-sink",sink,NULL);
    l.win=gtk_window_new(GTK_WINDOW_TOPLEVEL);gtk_window_set_default_size(GTK_WINDOW(l.win),1100,720);gtk_window_set_title(GTK_WINDOW(l.win),"Lecteur multimédia Ruxen");GtkWidget *bar=gtk_header_bar_new();gtk_header_bar_set_title(GTK_HEADER_BAR(bar),"Lecteur multimédia");gtk_header_bar_set_show_close_button(GTK_HEADER_BAR(bar),TRUE);gtk_window_set_titlebar(GTK_WINDOW(l.win),bar);rx_window_setup(GTK_WINDOW(l.win),GTK_HEADER_BAR(bar),1100,720);
    l.modifier=gtk_button_new_with_label("Modifier");gtk_header_bar_pack_start(GTK_HEADER_BAR(bar),l.modifier);gtk_widget_set_sensitive(l.modifier,FALSE);g_signal_connect(l.modifier,"clicked",G_CALLBACK(modifier_video),NULL);
    GtkWidget *ouvrir=gtk_button_new_with_label("Ouvrir"),*bmus=gtk_button_new_with_label("Musique");gtk_header_bar_pack_start(GTK_HEADER_BAR(bar),ouvrir);gtk_header_bar_pack_start(GTK_HEADER_BAR(bar),bmus);g_signal_connect(ouvrir,"clicked",G_CALLBACK(choisir),NULL);g_signal_connect(bmus,"clicked",G_CALLBACK(musique),NULL);l.url=gtk_entry_new();gtk_entry_set_placeholder_text(GTK_ENTRY(l.url),"URL du média…");gtk_header_bar_pack_end(GTK_HEADER_BAR(bar),l.url);g_signal_connect(l.url,"activate",G_CALLBACK(ouvrir_url),NULL);
    GtkWidget *outer=gtk_box_new(GTK_ORIENTATION_HORIZONTAL,8);gtk_container_add(GTK_CONTAINER(l.win),outer);l.overlay=gtk_overlay_new();gtk_box_pack_start(GTK_BOX(outer),l.overlay,TRUE,TRUE,0);l.visuel=gtk_stack_new();gtk_container_add(GTK_CONTAINER(l.overlay),l.visuel);g_object_get(sink,"widget",&l.picture,NULL);gtk_stack_add_named(GTK_STACK(l.visuel),l.picture,"video");g_object_unref(l.picture);
    GtkWidget *audio=gtk_box_new(GTK_ORIENTATION_VERTICAL,16);gtk_widget_set_valign(audio,GTK_ALIGN_CENTER);l.pochette=gtk_image_new_from_icon_name("audio-x-generic",GTK_ICON_SIZE_DIALOG);gtk_image_set_pixel_size(GTK_IMAGE(l.pochette),240);l.titre=gtk_label_new("Votre musique, vos vidéos");l.artiste=gtk_label_new("Ouvrez un fichier ou parcourez Musique");gtk_box_pack_start(GTK_BOX(audio),l.pochette,FALSE,FALSE,0);gtk_box_pack_start(GTK_BOX(audio),l.titre,FALSE,FALSE,0);gtk_box_pack_start(GTK_BOX(audio),l.artiste,FALSE,FALSE,0);gtk_stack_add_named(GTK_STACK(l.visuel),audio,"audio");gtk_stack_set_visible_child_name(GTK_STACK(l.visuel),"audio");
    l.controls=gtk_box_new(GTK_ORIENTATION_VERTICAL,6);gtk_widget_set_valign(l.controls,GTK_ALIGN_END);gtk_widget_set_margin_bottom(l.controls,12);gtk_widget_set_margin_start(l.controls,12);gtk_widget_set_margin_end(l.controls,12);gtk_style_context_add_class(gtk_widget_get_style_context(l.controls),"controles");gtk_overlay_add_overlay(GTK_OVERLAY(l.overlay),l.controls);
    l.scale=gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL,0,100,0.1);gtk_scale_set_draw_value(GTK_SCALE(l.scale),FALSE);gtk_box_pack_start(GTK_BOX(l.controls),l.scale,FALSE,FALSE,0);g_signal_connect(l.scale,"button-press-event",G_CALLBACK(glisser),NULL);g_signal_connect(l.scale,"button-release-event",G_CALLBACK(relacher),NULL);
    GtkWidget *rang=gtk_box_new(GTK_ORIENTATION_HORIZONTAL,6);gtk_box_pack_start(GTK_BOX(l.controls),rang,FALSE,FALSE,0);bouton(rang,"Précédent",1);l.play=bouton(rang,"Lecture",0);bouton(rang,"Suivant",2);bouton(rang,"Muet",3);l.temps=gtk_label_new("00:00 / 00:00");gtk_box_pack_start(GTK_BOX(rang),l.temps,TRUE,TRUE,0);l.volume=gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL,0,1,0.05);gtk_widget_set_size_request(l.volume,100,-1);gtk_range_set_value(GTK_RANGE(l.volume),1);gtk_scale_set_draw_value(GTK_SCALE(l.volume),FALSE);gtk_box_pack_start(GTK_BOX(rang),l.volume,FALSE,FALSE,0);g_signal_connect(l.volume,"value-changed",G_CALLBACK(volume),NULL);
    GtkWidget *options_row=gtk_box_new(GTK_ORIENTATION_HORIZONTAL,6);gtk_box_pack_start(GTK_BOX(l.controls),options_row,FALSE,FALSE,0);GtkWidget *speed=gtk_combo_box_text_new();l.speed=speed;const char *vitesses[]={"0,5×","0,75×","1×","1,25×","1,5×","2×"};for(int i=0;i<6;i++)gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(speed),vitesses[i]);gtk_combo_box_set_active(GTK_COMBO_BOX(speed),2);g_signal_connect(speed,"changed",G_CALLBACK(vitesse),NULL);gtk_box_pack_start(GTK_BOX(options_row),speed,FALSE,FALSE,0);
    l.audio=gtk_combo_box_text_new();l.sous_titres=gtk_combo_box_text_new();GtkWidget *pistes_widgets[]={l.audio,l.sous_titres};for(int i=0;i<2;i++){g_object_set_data(G_OBJECT(pistes_widgets[i]),"propriete",i?"current-text":"current-audio");g_signal_connect(pistes_widgets[i],"changed",G_CALLBACK(piste),NULL);gtk_box_pack_start(GTK_BOX(options_row),pistes_widgets[i],FALSE,FALSE,0);}bouton(options_row,"Image suivante",5);bouton(options_row,"Plein écran",4);
    GtkWidget *side=gtk_box_new(GTK_ORIENTATION_VERTICAL,6),*scroll=gtk_scrolled_window_new(NULL,NULL);gtk_widget_set_size_request(side,230,-1);gtk_box_pack_start(GTK_BOX(outer),side,FALSE,FALSE,0);gtk_box_pack_start(GTK_BOX(side),gtk_label_new("Musique et file d’attente"),FALSE,FALSE,8);GtkWidget *random=gtk_check_button_new_with_label("Lecture aléatoire"),*repeat=gtk_check_button_new_with_label("Répéter la file");g_signal_connect(random,"toggled",G_CALLBACK(options),GINT_TO_POINTER(1));g_signal_connect(repeat,"toggled",G_CALLBACK(options),GINT_TO_POINTER(0));gtk_box_pack_start(GTK_BOX(side),random,FALSE,FALSE,0);gtk_box_pack_start(GTK_BOX(side),repeat,FALSE,FALSE,0);l.liste=gtk_list_box_new();gtk_container_add(GTK_CONTAINER(scroll),l.liste);gtk_box_pack_start(GTK_BOX(side),scroll,TRUE,TRUE,0);g_signal_connect(l.liste,"row-activated",G_CALLBACK(selection),NULL);
    GtkCssProvider *css=gtk_css_provider_new();gtk_css_provider_load_from_data(css," .controles {background:@theme_bg_color;border-radius:12px;padding:8px;} button {border-radius:12px;} scale highlight {background:#e39b2d;}",-1,NULL);gtk_style_context_add_provider_for_screen(gdk_screen_get_default(),GTK_STYLE_PROVIDER(css),GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);g_object_unref(css);
    gtk_widget_add_events(l.win,GDK_POINTER_MOTION_MASK|GDK_BUTTON_PRESS_MASK);g_signal_connect(l.win,"motion-notify-event",G_CALLBACK(mouvement),NULL);g_signal_connect(l.win,"button-press-event",G_CALLBACK(clic),NULL);g_signal_connect(l.win,"key-press-event",G_CALLBACK(touches),NULL);g_signal_connect(l.win,"destroy",G_CALLBACK(fermer),NULL);GtkTargetEntry cibles[]={{"text/uri-list",0,0}};gtk_drag_dest_set(l.win,GTK_DEST_DEFAULT_ALL,cibles,1,GDK_ACTION_COPY);g_signal_connect(l.win,"drag-data-received",G_CALLBACK(depot),NULL);
    GstBus *b=gst_element_get_bus(l.player);l.bus_watch=gst_bus_add_watch(b,bus,NULL);gst_object_unref(b);l.timer=g_timeout_add(250,tick,NULL);l.interaction=g_get_monotonic_time();gtk_widget_show_all(l.win);
    guint media_owner=g_bus_own_name(G_BUS_TYPE_SESSION,"org.mpris.MediaPlayer2.ruxen",G_BUS_NAME_OWNER_FLAGS_NONE,media_acquired,NULL,NULL,NULL,NULL);
    for(int i=1;i<argc;i++){char *uri=gst_uri_is_valid(argv[i])?g_strdup(argv[i]):gst_filename_to_uri(argv[i],NULL);if(uri){ajouter(uri,i==1);g_free(uri);}}gtk_main();g_bus_unown_name(media_owner);gst_object_unref(l.player);g_object_unref(l.discoverer);g_hash_table_destroy(l.connus);g_object_unref(l.annulation);g_ptr_array_unref(l.file);return 0;
}
