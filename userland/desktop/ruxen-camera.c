/* Caméra Ruxen : une seule capture V4L2 partagée entre aperçu et prises. */
#include "ruxen-photos-common.h"
#include <gst/gst.h>
#include <gst/app/gstappsink.h>
#include <gst/video/video.h>
#include <gdk/gdkkeysyms.h>
#include <unistd.h>
#include <sys/stat.h>
typedef struct {
    char *nom,*chemin;
}
Appareil;
typedef struct {
    GtkWidget *fenetre,*barre,*apercu,*etat,*appareils,*resolution,*miroir,*delai,*galerie,*video,*photo;
    GstElement *pipeline,*capture;
    GPtrArray *cameras;
    char *destination,*temp;
    guint bus,compte;
    int secondes;
    gint64 fin_depuis;
    gboolean recherche,avec_son,enregistre,finalise,occupe,ferme,plein,autorise;
}
Camera;
static Camera c;
static gboolean permission(const char *nom) {
    char *chemin=g_build_filename("/run/ruxen-privacy",nom,NULL),*s=NULL;
    g_file_get_contents(chemin,&s,NULL,NULL);
    gboolean oui=!s||strcmp(g_strstrip(s),"0");
    g_free(s);
    g_free(chemin);
    return oui;
}
static void appareil_liberer(gpointer donnees) {
    Appareil *a=donnees;
    g_free(a->nom);
    g_free(a->chemin);
    g_free(a);
}
static void arreter(void) {
    if(c.bus) {
        g_source_remove(c.bus);
        c.bus=0;
    }
    if(c.pipeline) {
        gst_element_set_state(c.pipeline,GST_STATE_NULL);
        gst_object_unref(c.pipeline);
        c.pipeline=NULL;
    }
    g_clear_object(&c.capture);
    if(c.compte) {
        g_source_remove(c.compte);
        c.compte=0;
    }
    c.enregistre=FALSE;
    c.finalise=FALSE;
    gtk_button_set_label(GTK_BUTTON(c.video),"Enregistrer une vidéo");
}
static void apercu_demarrer(void);
static void cameras_rechercher(void);
static char *nouveau_chemin(gboolean video) {
    const char *base=g_get_user_special_dir(video?G_USER_DIRECTORY_VIDEOS:G_USER_DIRECTORY_PICTURES);
    char *racine=base?g_strdup(base):g_build_filename(g_get_home_dir(),video?"Vidéos":"Images",NULL);
    char *dir=g_build_filename(racine,"Caméra",NULL);
    g_free(racine);
    if(g_mkdir_with_parents(dir,0700)) {
        g_free(dir);
        return NULL;
    }
    GDateTime *date=g_date_time_new_now_local();
    char *stamp=g_date_time_format(date,"%Y-%m-%d_%H-%M-%S"),*uuid=g_uuid_string_random(),*nom=g_strdup_printf("%s_%.8s.%s",stamp,uuid,video?"webm":"jpg"),*chemin=g_build_filename(dir,nom,NULL);
    g_date_time_unref(date);
    g_free(stamp);
    g_free(uuid);
    g_free(nom);
    g_free(dir);
    return chemin;
}
static void prise_ouvrir(GtkButton *b,gpointer donnees) {
    (void)b;
    const char *chemin=donnees;
    rx_lancer(c.fenetre,g_str_has_suffix(chemin,".webm")?"ruxen-media":"ruxen-photos",chemin);
}
static void galerie_ajouter(const char *chemin) {
    GtkWidget *b=gtk_button_new();
    char *base=g_path_get_basename(chemin);
    gtk_button_set_label(GTK_BUTTON(b),base);
    g_free(base);
    g_object_set_data_full(G_OBJECT(b),"chemin",g_strdup(chemin),g_free);
    g_signal_connect(b,"clicked",G_CALLBACK(prise_ouvrir),g_object_get_data(G_OBJECT(b),"chemin"));
    gtk_box_pack_start(GTK_BOX(c.galerie),b,FALSE,FALSE,0);
    gtk_widget_show_all(b);
    GList *enfants=gtk_container_get_children(GTK_CONTAINER(c.galerie));
    if(g_list_length(enfants)>16)gtk_widget_destroy(enfants->data);
    g_list_free(enfants);
}
static gboolean bus(GstBus *bus,GstMessage *message,gpointer donnees) {
    (void)bus;
    (void)donnees;
    if(GST_MESSAGE_TYPE(message)==GST_MESSAGE_ERROR) {
        GError *e=NULL;
        gst_message_parse_error(message,&e,NULL);
        gtk_label_set_text(GTK_LABEL(c.etat),permission("camera")?"La caméra est indisponible. Vérifiez le branchement et la résolution.":"L’accès à la caméra est désactivé dans Confidentialité");
        rx_erreur(c.fenetre,"L’opération n’a pas pu aboutir.",e->message);
        g_error_free(e);
        /* La source courante est retirée par son retour. */c.bus=0;
        arreter();
        if(c.temp)g_unlink(c.temp);
        return G_SOURCE_REMOVE;
    }
    if(GST_MESSAGE_TYPE(message)==GST_MESSAGE_EOS) {
        c.bus=0;
        gboolean fini=c.finalise;
        arreter();
        if(fini&&c.temp&&c.destination) {
            if(g_rename(c.temp,c.destination)==0) {
                galerie_ajouter(c.destination);
                gtk_label_set_text(GTK_LABEL(c.etat),"Vidéo enregistrée");
            }
            else {
                rx_message(c.fenetre,"Impossible de déplacer la vidéo enregistrée.");
                g_unlink(c.temp);
            }
        }
        apercu_demarrer();
        return G_SOURCE_REMOVE;
    }
    return G_SOURCE_CONTINUE;
}
static gboolean construire(gboolean enregistrement) {
    if(!permission("camera")) {
        gtk_label_set_text(GTK_LABEL(c.etat),"L’accès à la caméra est désactivé dans Confidentialité");
        return FALSE;
    }
    int i=gtk_combo_box_get_active(GTK_COMBO_BOX(c.appareils));
    if(!c.cameras||i<0||(guint)i>=c.cameras->len) {
        gtk_label_set_text(GTK_LABEL(c.etat),"Aucune caméra détectée");
        return FALSE;
    }
    Appareil *a=g_ptr_array_index(c.cameras,i);
    int tailles[][2]= {
        {
            640,480
        }, {
            1280,720
        }, {
            1920,1080
        }
    };
    int r=CLAMP(gtk_combo_box_get_active(GTK_COMBO_BOX(c.resolution)),0,2);
    gboolean miroir=gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(c.miroir));
    gboolean son=permission("microphone");
    GError *e=NULL;
    const char *description=enregistrement?(son?
    "v4l2src name=camera ! videoconvert ! videoscale ! capsfilter name=format ! videoflip name=miroir ! tee name=t t. ! queue leaky=downstream max-size-buffers=2 ! gtksink name=apercu sync=false t. ! queue leaky=downstream max-size-buffers=1 ! videoconvert ! video/x-raw,format=RGB ! appsink name=photo max-buffers=1 drop=true sync=false t. ! queue ! videoconvert ! vp8enc deadline=1 target-bitrate=4000000 ! queue ! mux. pulsesrc ! queue ! audioconvert ! audioresample ! vorbisenc ! queue ! mux. webmmux name=mux ! filesink name=fichier":
    "v4l2src name=camera ! videoconvert ! videoscale ! capsfilter name=format ! videoflip name=miroir ! tee name=t t. ! queue leaky=downstream max-size-buffers=2 ! gtksink name=apercu sync=false t. ! queue leaky=downstream max-size-buffers=1 ! videoconvert ! video/x-raw,format=RGB ! appsink name=photo max-buffers=1 drop=true sync=false t. ! queue ! videoconvert ! vp8enc deadline=1 target-bitrate=4000000 ! queue ! mux. webmmux name=mux ! filesink name=fichier"):
    "v4l2src name=camera ! videoconvert ! videoscale ! capsfilter name=format ! videoflip name=miroir ! tee name=t t. ! queue leaky=downstream max-size-buffers=2 ! gtksink name=apercu sync=false t. ! queue leaky=downstream max-size-buffers=1 ! videoconvert ! video/x-raw,format=RGB ! appsink name=photo max-buffers=1 drop=true sync=false";
    c.pipeline=gst_parse_launch(description,&e);
    if(e||!c.pipeline) {
        rx_message(c.fenetre,e?e->message:"La caméra ne peut pas démarrer.");
        g_clear_error(&e);
        if(c.pipeline) {
            gst_object_unref(c.pipeline);
            c.pipeline=NULL;
        }
        return FALSE;
    }
    GstElement *source=gst_bin_get_by_name(GST_BIN(c.pipeline),"camera"),*format=gst_bin_get_by_name(GST_BIN(c.pipeline),"format"),*flip=gst_bin_get_by_name(GST_BIN(c.pipeline),"miroir"),*sink=gst_bin_get_by_name(GST_BIN(c.pipeline),"apercu");
    g_object_set(source,"device",a->chemin,NULL);
    GstCaps *caps=gst_caps_new_simple("video/x-raw","width",G_TYPE_INT,tailles[r][0],"height",G_TYPE_INT,tailles[r][1],NULL);
    g_object_set(format,"caps",caps,NULL);
    gst_caps_unref(caps);
    g_object_set(flip,"method",miroir?4:0,NULL);
    c.capture=gst_bin_get_by_name(GST_BIN(c.pipeline),"photo");
    GtkWidget *widget=NULL;
    g_object_get(sink,"widget",&widget,NULL);
    GList *anciens=gtk_container_get_children(GTK_CONTAINER(c.apercu));
    for(GList *l=anciens;l;l=l->next)gtk_widget_destroy(l->data);
    g_list_free(anciens);
    gtk_box_pack_start(GTK_BOX(c.apercu),widget,TRUE,TRUE,0);
    gtk_widget_show(widget);
    g_object_unref(widget);
    gst_object_unref(source);
    gst_object_unref(format);
    gst_object_unref(flip);
    gst_object_unref(sink);
    if(enregistrement) {
        GstElement *f=gst_bin_get_by_name(GST_BIN(c.pipeline),"fichier");
        g_object_set(f,"location",c.temp,NULL);
        gst_object_unref(f);
    }
    GstBus *b=gst_element_get_bus(c.pipeline);
    c.bus=gst_bus_add_watch(b,bus,NULL);
    gst_object_unref(b);
    if(gst_element_set_state(c.pipeline,GST_STATE_PLAYING)==GST_STATE_CHANGE_FAILURE) {
        arreter();
        gtk_label_set_text(GTK_LABEL(c.etat),"La caméra ne peut pas démarrer à cette résolution.");
        return FALSE;
    }
    c.enregistre=enregistrement;
    c.avec_son=enregistrement&&son;
    gtk_button_set_label(GTK_BUTTON(c.video),enregistrement?"Arrêter la vidéo":"Enregistrer une vidéo");
    gtk_label_set_text(GTK_LABEL(c.etat),enregistrement?(son?"Enregistrement vidéo avec son…":"Enregistrement vidéo sans son · microphone désactivé dans Confidentialité"):"Caméra prête · Espace : photo · V : vidéo · F11 : plein écran");
    return TRUE;
}
static void apercu_demarrer(void) {
    if(!c.ferme&&!c.pipeline)construire(FALSE);
}
static void changer(GtkWidget *w,gpointer donnees) {
    (void)w;
    (void)donnees;
    if(c.recherche||c.enregistre||c.finalise||c.occupe)return;
    arreter();
    apercu_demarrer();
}
typedef struct {
    GstElement *sink;
    char *destination;
    gboolean miroir;
}
PhotoTravail;
static void photo_liberer(gpointer donnees) {
    PhotoTravail *t=donnees;
    gst_object_unref(t->sink);
    g_free(t->destination);
    g_free(t);
}
static void photo_fil(GTask *task,gpointer objet,gpointer donnees,GCancellable *annulation) {
    (void)objet;
    (void)annulation;
    PhotoTravail *t=donnees;
    GstSample *sample=gst_app_sink_try_pull_sample(GST_APP_SINK(t->sink),2*GST_SECOND);
    if(!sample) {
        g_task_return_new_error(task,G_IO_ERROR,G_IO_ERROR_FAILED,"Aucune image reçue de la caméra.");
        return;
    }
    GstVideoInfo info;
    GstVideoFrame frame;
    if(!gst_video_info_from_caps(&info,gst_sample_get_caps(sample))||!gst_video_frame_map(&frame,&info,gst_sample_get_buffer(sample),GST_MAP_READ)) {
        gst_sample_unref(sample);
        g_task_return_new_error(task,G_IO_ERROR,G_IO_ERROR_FAILED,"L’image reçue est illisible.");
        return;
    }
    int w=GST_VIDEO_INFO_WIDTH(&info),h=GST_VIDEO_INFO_HEIGHT(&info);
    GdkPixbuf *pix=gdk_pixbuf_new(GDK_COLORSPACE_RGB,FALSE,8,w,h);
    for(int y=0;y<h;y++)memcpy(gdk_pixbuf_get_pixels(pix)+y*gdk_pixbuf_get_rowstride(pix),(guchar*)GST_VIDEO_FRAME_PLANE_DATA(&frame,0)+y*GST_VIDEO_FRAME_PLANE_STRIDE(&frame,0),w*3);
    gst_video_frame_unmap(&frame);
    gst_sample_unref(sample);
    if(!permission("camera")) {
        g_object_unref(pix);
        g_task_return_new_error(task,G_IO_ERROR,G_IO_ERROR_PERMISSION_DENIED,"L’accès à la caméra a été désactivé.");
        return;
    }
    char *temp=g_strconcat(t->destination,".ruxen-XXXXXX",NULL);
    int fd=g_mkstemp(temp);
    GError *e=NULL;
    gboolean ok=FALSE;
    if(fd<0)g_set_error_literal(&e,G_IO_ERROR,G_IO_ERROR_FAILED,"Impossible de créer la photo.");
    else {
        close(fd);
        ok=gdk_pixbuf_save(pix,temp,"jpeg",&e,"quality","95",NULL);
        if(ok&&!permission("camera")) {
            ok=FALSE;
            g_set_error_literal(&e,G_IO_ERROR,G_IO_ERROR_PERMISSION_DENIED,"L’accès à la caméra a été désactivé.");
        }
        if(ok&&g_rename(temp,t->destination)!=0) {
            ok=FALSE;
            g_set_error_literal(&e,G_IO_ERROR,G_IO_ERROR_FAILED,"Impossible d’enregistrer la photo.");
        }
    }
    g_unlink(temp);
    g_free(temp);
    g_object_unref(pix);
    if(ok)g_task_return_boolean(task,TRUE);
    else g_task_return_error(task,e);
}
static void photo_fin(GObject *objet,GAsyncResult *r,gpointer donnees) {
    (void)objet;
    (void)donnees;
    GError *e=NULL;
    gboolean ok=g_task_propagate_boolean(G_TASK(r),&e);
    PhotoTravail *t=g_task_get_task_data(G_TASK(r));
    if(!c.ferme) {
        c.occupe=FALSE;
        if(ok) {
            galerie_ajouter(t->destination);
            gtk_label_set_text(GTK_LABEL(c.etat),"Photo enregistrée");
        }
        else {
            rx_erreur(c.fenetre,"L’opération n’a pas pu aboutir.",e->message);
            gtk_label_set_text(GTK_LABEL(c.etat),"La photo n’a pas été enregistrée");
        }
    }
    g_clear_error(&e);
}
static void prendre(void) {
    if(!permission("camera")||!c.capture||c.occupe)return;
    char *dest=nouveau_chemin(FALSE);
    if(!dest) {
        rx_message(c.fenetre,"Le dossier Images/Caméra ne peut pas être créé.");
        return;
    }
    PhotoTravail *t=g_new0(PhotoTravail,1);
    t->destination=dest;
    t->sink=gst_object_ref(c.capture);
    c.occupe=TRUE;
    GTask *task=g_task_new(NULL,NULL,photo_fin,NULL);
    g_task_set_task_data(task,t,photo_liberer);
    g_task_run_in_thread(task,photo_fil);
    g_object_unref(task);
}
static gboolean decompter(gpointer donnees) {
    (void)donnees;
    if(!permission("camera")) {
        c.compte=0;
        return G_SOURCE_REMOVE;
    }
    if(--c.secondes<=0) {
        c.compte=0;
        prendre();
        return G_SOURCE_REMOVE;
    }
    char *s=g_strdup_printf("Photo dans %d…",c.secondes);
    gtk_label_set_text(GTK_LABEL(c.etat),s);
    g_free(s);
    return G_SOURCE_CONTINUE;
}
static void action(GtkWidget *w,gpointer donnees) {
    (void)w;
    const char *op=donnees;
    if(!strcmp(op,"plein")) {
        c.plein=!c.plein;
        if(c.plein)gtk_window_fullscreen(GTK_WINDOW(c.fenetre));
        else gtk_window_unfullscreen(GTK_WINDOW(c.fenetre));
        return;
    }
    if(!strcmp(op,"actualiser")) {
        if(!c.enregistre&&!c.finalise&&!c.occupe)cameras_rechercher();
        return;
    }
    if(!permission("camera")) {
        gtk_label_set_text(GTK_LABEL(c.etat),"L’accès à la caméra est désactivé dans Confidentialité");
        return;
    }
    if(!strcmp(op,"photo")) {
        if(c.compte||c.occupe||!c.capture)return;
        int i=gtk_combo_box_get_active(GTK_COMBO_BOX(c.delai));
        c.secondes=i==1?3:i==2?10:0;
        if(c.secondes) {
            char *s=g_strdup_printf("Photo dans %d…",c.secondes);
            gtk_label_set_text(GTK_LABEL(c.etat),s);
            g_free(s);
            c.compte=g_timeout_add_seconds(1,decompter,NULL);
        }
        else prendre();
    }
    else if(!strcmp(op,"video")) {
        if(c.finalise||c.occupe)return;
        if(c.enregistre) {
            c.finalise=TRUE;
            c.fin_depuis=g_get_monotonic_time();
            gtk_label_set_text(GTK_LABEL(c.etat),"Enregistrement de la vidéo…");
            gst_element_send_event(c.pipeline,gst_event_new_eos());
            return;
        }
        arreter();
        g_free(c.destination);
        g_free(c.temp);
        c.destination=nouveau_chemin(TRUE);
        if(!c.destination) {
            rx_message(c.fenetre,"Le dossier Vidéos/Caméra ne peut pas être créé.");
            apercu_demarrer();
            return;
        }
        c.temp=g_strconcat(c.destination,".part",NULL);
        if(!construire(TRUE)) {
            g_unlink(c.temp);
            apercu_demarrer();
        }
    }
}
static gboolean confidentialite(gpointer donnees) {
    (void)donnees;
    gboolean autorise=permission("camera");
    if(!autorise) {
        if(c.pipeline) {
            arreter();
            if(c.temp)g_unlink(c.temp);
        }
        gtk_label_set_text(GTK_LABEL(c.etat),"L’accès à la caméra est désactivé dans Confidentialité");
    }
    else if(!c.autorise)cameras_rechercher();
    if(c.enregistre&&c.avec_son&&!permission("microphone")) {
        /* Libérer immédiatement le microphone : ne pas attendre un EOS. */arreter();
        if(c.temp)g_unlink(c.temp);
        apercu_demarrer();
        gtk_label_set_text(GTK_LABEL(c.etat),"Enregistrement interrompu : le microphone a été désactivé dans Confidentialité");
    }
    if(c.finalise&&g_get_monotonic_time()-c.fin_depuis>15000000) {
        arreter();
        if(c.temp)g_unlink(c.temp);
        gtk_label_set_text(GTK_LABEL(c.etat),"La caméra ne répond plus. La vidéo incomplète a été supprimée.");
    }
    c.autorise=autorise;
    return G_SOURCE_CONTINUE;
}
static void cameras_rechercher_fil(GTask *task,gpointer objet,gpointer donnees,GCancellable *annulation) {
    (void)objet;
    (void)donnees;
    (void)annulation;
    GPtrArray *cameras=g_ptr_array_new_with_free_func(appareil_liberer);
    GstDeviceMonitor *m=gst_device_monitor_new();
    gst_device_monitor_add_filter(m,"Video/Source",NULL);
    if(gst_device_monitor_start(m)) {
        GList *devices=gst_device_monitor_get_devices(m);
        for(GList *l=devices;l;l=l->next) {
            GstDevice *dev=l->data;
            GstStructure *props=gst_device_get_properties(dev);
            const char *chemin=props?gst_structure_get_string(props,"device.path"):NULL;
            if(!chemin&&props)chemin=gst_structure_get_string(props,"api.v4l2.path");
            if(chemin&&g_str_has_prefix(chemin,"/dev/video")) {
                Appareil *a=g_new0(Appareil,1);
                a->nom=gst_device_get_display_name(dev);
                a->chemin=g_strdup(chemin);
                g_ptr_array_add(cameras,a);
            }
            if(props)gst_structure_free(props);
        }
        g_list_free_full(devices,gst_object_unref);
        gst_device_monitor_stop(m);
    }
    gst_object_unref(m);
    g_task_return_pointer(task,cameras,(GDestroyNotify)g_ptr_array_unref);
}
static void cameras_trouvees(GObject *objet,GAsyncResult *r,gpointer donnees) {
    (void)objet;
    (void)donnees;
    GPtrArray *cameras=g_task_propagate_pointer(G_TASK(r),NULL);
    if(c.ferme) {
        g_ptr_array_unref(cameras);
        return;
    }
    gtk_combo_box_text_remove_all(GTK_COMBO_BOX_TEXT(c.appareils));
    if(c.cameras)g_ptr_array_unref(c.cameras);
    c.cameras=cameras;
    for(guint i=0;i<cameras->len;i++) {
        Appareil *a=g_ptr_array_index(cameras,i);
        gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(c.appareils),a->nom);
    }
    c.recherche=FALSE;
    if(cameras->len)gtk_combo_box_set_active(GTK_COMBO_BOX(c.appareils),0);
    else gtk_label_set_text(GTK_LABEL(c.etat),permission("camera")?"Aucune caméra détectée":"L’accès à la caméra est désactivé dans Confidentialité");
}
static void cameras_rechercher(void) {
    if(c.recherche||c.enregistre||c.finalise||c.occupe)return;
    arreter();
    c.recherche=TRUE;
    GTask *task=g_task_new(NULL,NULL,cameras_trouvees,NULL);
    g_task_run_in_thread(task,cameras_rechercher_fil);
    g_object_unref(task);
}
typedef struct {
    char *chemin;
    gint64 date;
}
Prise;
static void prise_liberer(gpointer donnees) {
    Prise *p=donnees;
    g_free(p->chemin);
    g_free(p);
}
static gint prise_ordre(gconstpointer a,gconstpointer b) {
    const Prise *x=*(Prise *const*)a,*y=*(Prise *const*)b;
    return x->date>y->date?-1:x->date<y->date?1:0;
}
static void galerie_fil(GTask *task,gpointer objet,gpointer donnees,GCancellable *annulation) {
    (void)objet;
    (void)donnees;
    (void)annulation;
    GPtrArray *prises=g_ptr_array_new_with_free_func(prise_liberer);
    for(int i=0;i<2;i++) {
        const char *base=g_get_user_special_dir(i?G_USER_DIRECTORY_VIDEOS:G_USER_DIRECTORY_PICTURES);
        char *racine=base?g_strdup(base):g_build_filename(g_get_home_dir(),i?"Vidéos":"Images",NULL),*dir=g_build_filename(racine,"Caméra",NULL);
        GDir *d=g_dir_open(dir,0,NULL);
        if(d) {
            const char *nom;
            while((nom=g_dir_read_name(d))) {
                if(!g_str_has_suffix(nom,".jpg")&&!g_str_has_suffix(nom,".webm"))continue;
                char *f=g_build_filename(dir,nom,NULL);
                GStatBuf st;
                if(g_stat(f,&st)==0&&S_ISREG(st.st_mode)) {
                    Prise *p=g_new0(Prise,1);
                    p->chemin=f;
                    p->date=st.st_mtime;
                    g_ptr_array_add(prises,p);
                }
                else g_free(f);
            }
            g_dir_close(d);
        }
        g_free(racine);
        g_free(dir);
    }
    g_ptr_array_sort(prises,prise_ordre);
    while(prises->len>16)g_ptr_array_remove_index(prises,prises->len-1);
    g_task_return_pointer(task,prises,(GDestroyNotify)g_ptr_array_unref);
}
static void galerie_charge(GObject *objet,GAsyncResult *r,gpointer donnees) {
    (void)objet;
    (void)donnees;
    GPtrArray *prises=g_task_propagate_pointer(G_TASK(r),NULL);
    if(!c.ferme)for(int i=(int)prises->len-1;i>=0;i--)galerie_ajouter(((Prise*)g_ptr_array_index(prises,i))->chemin);
    g_ptr_array_unref(prises);
}
static gboolean fermer(GtkWidget *w,GdkEvent *e,gpointer donnees) {
    (void)w;
    (void)e;
    (void)donnees;
    if(c.occupe) {
        rx_message(c.fenetre,"La photo est en cours d’enregistrement.");
        return TRUE;
    }
    if(c.enregistre||c.finalise) {
        if(!c.finalise)action(NULL,"video");
        rx_message(c.fenetre,"Attendez que la vidéo soit enregistrée avant de fermer.");
        return TRUE;
    }
    return FALSE;
}
static void detruire(GtkWidget *w,gpointer donnees) {
    (void)w;
    (void)donnees;
    c.ferme=TRUE;
    arreter();
    gtk_main_quit();
}
static gboolean touches(GtkWidget *w,GdkEventKey *e,gpointer donnees) {
    (void)w;
    (void)donnees;
    if(e->keyval==GDK_KEY_space) {
        action(NULL,"photo");
        return TRUE;
    }
    if(e->keyval==GDK_KEY_v) {
        action(NULL,"video");
        return TRUE;
    }
    if(e->keyval==GDK_KEY_F11||(e->keyval==GDK_KEY_Escape&&c.plein)) {
        action(NULL,"plein");
        return TRUE;
    }
    return FALSE;
}
int main(int argc,char **argv) {
    gst_init(&argc,&argv);
    gtk_init(&argc,&argv);
    rx_style();
    c.autorise=permission("camera");
    c.fenetre=rx_fenetre("Caméra",&c.barre);
    GtkWidget *boite=gtk_box_new(GTK_ORIENTATION_VERTICAL,6),*r=rx_ligne(boite);
    gtk_container_add(GTK_CONTAINER(c.fenetre),boite);
    c.appareils=gtk_combo_box_text_new();
    gtk_box_pack_start(GTK_BOX(r),c.appareils,FALSE,FALSE,0);
    g_signal_connect(c.appareils,"changed",G_CALLBACK(changer),NULL);
    c.resolution=gtk_combo_box_text_new();
    const char *resolutions[]= {
        "640 × 480","1280 × 720","1920 × 1080"
    };
    for(int i=0;i<3;i++)gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(c.resolution),resolutions[i]);
    gtk_combo_box_set_active(GTK_COMBO_BOX(c.resolution),0);
    gtk_box_pack_start(GTK_BOX(r),c.resolution,FALSE,FALSE,0);
    g_signal_connect(c.resolution,"changed",G_CALLBACK(changer),NULL);
    c.miroir=gtk_check_button_new_with_label("Miroir");
    gtk_box_pack_start(GTK_BOX(r),c.miroir,FALSE,FALSE,0);
    g_signal_connect(c.miroir,"toggled",G_CALLBACK(changer),NULL);
    c.delai=gtk_combo_box_text_new();
    const char *delais[]= {
        "Sans compte à rebours","3 secondes","10 secondes"
    };
    for(int i=0;i<3;i++)gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(c.delai),delais[i]);
    gtk_combo_box_set_active(GTK_COMBO_BOX(c.delai),0);
    gtk_box_pack_start(GTK_BOX(r),c.delai,FALSE,FALSE,0);
    rx_bouton(r,"Actualiser",G_CALLBACK(action),"actualiser");
    rx_bouton(r,"Plein écran",G_CALLBACK(action),"plein");
    c.apercu=gtk_box_new(GTK_ORIENTATION_VERTICAL,0);
    gtk_box_pack_start(GTK_BOX(boite),c.apercu,TRUE,TRUE,0);
    r=gtk_box_new(GTK_ORIENTATION_HORIZONTAL,12);
    gtk_widget_set_halign(r,GTK_ALIGN_CENTER);
    gtk_box_pack_start(GTK_BOX(boite),r,FALSE,FALSE,4);
    c.photo=rx_bouton(r,"Prendre une photo",G_CALLBACK(action),"photo");
    c.video=rx_bouton(r,"Enregistrer une vidéo",G_CALLBACK(action),"video");
    c.etat=gtk_label_new("Recherche des caméras…");
    gtk_box_pack_start(GTK_BOX(boite),c.etat,FALSE,FALSE,6);
    c.galerie=gtk_box_new(GTK_ORIENTATION_HORIZONTAL,6);
    GtkWidget *galerie=rx_defiler(c.galerie);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(galerie),GTK_POLICY_AUTOMATIC,GTK_POLICY_NEVER);
    gtk_widget_set_size_request(galerie,-1,65);
    gtk_box_pack_start(GTK_BOX(boite),galerie,FALSE,FALSE,0);
    g_signal_connect(c.fenetre,"delete-event",G_CALLBACK(fermer),NULL);
    g_signal_connect(c.fenetre,"destroy",G_CALLBACK(detruire),NULL);
    g_signal_connect(c.fenetre,"key-press-event",G_CALLBACK(touches),NULL);
    gtk_widget_show_all(c.fenetre);
    cameras_rechercher();
    GTask *galerie_task=g_task_new(NULL,NULL,galerie_charge,NULL);
    g_task_run_in_thread(galerie_task,galerie_fil);
    g_object_unref(galerie_task);
    guint timer=g_timeout_add(400,confidentialite,NULL);
    gtk_main();
    g_source_remove(timer);
    if(c.cameras)g_ptr_array_unref(c.cameras);
    g_free(c.destination);
    g_free(c.temp);
    return 0;
}
