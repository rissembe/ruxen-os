/* Photos Ruxen : décodage, retouches et enregistrement hors du fil GTK. */
#include "ruxen-photos-common.h"
#include "ruxen-photos-pixels.h"
#include <gdk/gdkkeysyms.h>
#include <time.h>
#include <unistd.h>
#ifdef RUXEN_HAVE_EXIF
#include <libexif/exif-data.h>
#endif
typedef struct {
    char *chemin;
    GdkPixbuf *vignette;
}
Photo;
typedef struct {
    GtkWidget *fenetre,*barre,*dessin,*ruban,*outils,*etat,*texte,*format;
    GdkPixbuf *image,*original;
    GdkPixbufAnimation *animation;
    GdkPixbufAnimationIter *iter;
    GPtrArray *photos,*annuler,*retablir;
    char *chemin,*exif;
    guint generation,diapo;
    gboolean ferme,occupe,modifie,comparer,plein,selection;
    double zoom,x0,y0,x1,y1,ox,oy,echelle,pan_x,pan_y,pan_debut_x,pan_debut_y;
}
Visionneuse;
static Visionneuse p;
typedef struct {
    char *chemin,*destination,*operation,*texte,*type,*exif;
    guint generation;
    GdkPixbuf *source,*resultat;
    GdkPixbufAnimation *animation;
    GPtrArray *photos;
    double a,b,c,d;
    int qualite;
    gboolean copie;
}
Travail;
static void ouvrir(const char *chemin);
static void action(GtkWidget *w,gpointer donnees);
static void photo_liberer(gpointer donnees) {
    Photo *f=donnees;
    g_free(f->chemin);
    g_clear_object(&f->vignette);
    g_free(f);
}
static void travail_liberer(gpointer donnees) {
    Travail *t=donnees;
    g_free(t->chemin);
    g_free(t->destination);
    g_free(t->operation);
    g_free(t->texte);
    g_free(t->type);
    g_free(t->exif);
    g_clear_object(&t->source);
    g_clear_object(&t->resultat);
    g_clear_object(&t->animation);
    if(t->photos)g_ptr_array_unref(t->photos);
    g_free(t);
}
static void afficher(void) {
    if(!p.ferme)gtk_widget_queue_draw(p.dessin);
}
static void historique(GPtrArray *liste,GdkPixbuf *image) {
    guint64 octets=0,nouveau=gdk_pixbuf_get_byte_length(image);
    for(guint i=0;i<liste->len;i++)octets+=gdk_pixbuf_get_byte_length(g_ptr_array_index(liste,i));
    while(liste->len&&(liste->len>=12||octets+nouveau>96*1024*1024)) {
        octets-=gdk_pixbuf_get_byte_length(g_ptr_array_index(liste,0));
        g_ptr_array_remove_index(liste,0);
    }
    /* Conserver au moins un état, même pour une photo dépassant ce budget. */
    g_ptr_array_add(liste,g_object_ref(image));
}
static gint ordre_photo(gconstpointer a,gconstpointer b) {
    return g_utf8_collate((*(Photo *const*)a)->chemin,(*(Photo *const*)b)->chemin);
}
static void charger_fil(GTask *tache,gpointer objet,gpointer donnees,GCancellable *annulation) {
    (void)objet;
    (void)annulation;
    Travail *t=donnees;
    GError *e=NULL;
    t->animation=gdk_pixbuf_animation_new_from_file(t->chemin,&e);
    if(!t->animation) {
        g_task_return_error(tache,e);
        return;
    }
#ifdef RUXEN_HAVE_EXIF
    ExifData *exif=exif_data_new_from_file(t->chemin);
    if(exif) {
        char fabricant[256]="",modele[256]="",date[256]="";
        ExifEntry *entree=exif_data_get_entry(exif,EXIF_TAG_MAKE);
        if(entree)exif_entry_get_value(entree,fabricant,sizeof fabricant);
        entree=exif_data_get_entry(exif,EXIF_TAG_MODEL);
        if(entree)exif_entry_get_value(entree,modele,sizeof modele);
        entree=exif_data_get_entry(exif,EXIF_TAG_DATE_TIME_ORIGINAL);
        if(entree)exif_entry_get_value(entree,date,sizeof date);
        t->exif=g_strdup_printf("Appareil : %s %s\nPrise de vue : %s",fabricant,modele,date);
        exif_data_unref(exif);
    }
#endif
    GdkPixbuf *brut=gdk_pixbuf_animation_get_static_image(t->animation);
    t->resultat=gdk_pixbuf_apply_embedded_orientation(brut);
    g_task_return_boolean(tache,TRUE);
}
static void dossier_fil(GTask *tache,gpointer objet,gpointer donnees,GCancellable *annulation) {
    (void)objet;
    (void)annulation;
    Travail *t=donnees;
    t->photos=g_ptr_array_new_with_free_func(photo_liberer);
    char *dir=g_path_get_dirname(t->chemin);
    GDir *d=g_dir_open(dir,0,NULL);
    if(d) {
        const char *nom;
        while((nom=g_dir_read_name(d))) {
            char *f=g_build_filename(dir,nom,NULL);
            int largeur=0,hauteur=0;
            if(gdk_pixbuf_get_file_info(f,&largeur,&hauteur)) {
                Photo *photo=g_new0(Photo,1);
                photo->chemin=f;
                g_ptr_array_add(t->photos,photo);
            }
            else g_free(f);
        }
        g_dir_close(d);
    }
    g_free(dir);
    g_ptr_array_sort(t->photos,ordre_photo);
    guint index=0;
    for(guint i=0;i<t->photos->len;i++)if(!g_strcmp0(((Photo*)g_ptr_array_index(t->photos,i))->chemin,t->chemin)) {
        index=i;
        break;
    }
    guint debut=index>35?index-35:0,fin=MIN(t->photos->len,debut+72);
    for(guint i=debut;i<fin;i++) {
        Photo *f=g_ptr_array_index(t->photos,i);
        f->vignette=gdk_pixbuf_new_from_file_at_scale(f->chemin,86,64,TRUE,NULL);
    }
    g_task_return_boolean(tache,TRUE);
}
static void vignette(GtkButton *b,gpointer donnees) {
    (void)b;
    ouvrir(donnees);
}
static void dossier_charge(GObject *objet,GAsyncResult *r,gpointer donnees) {
    (void)objet;
    (void)donnees;
    GTask *task=G_TASK(r);
    Travail *t=g_task_get_task_data(task);
    if(!g_task_propagate_boolean(task,NULL)||p.ferme||t->generation!=p.generation)return;
    if(p.photos)g_ptr_array_unref(p.photos);
    p.photos=g_ptr_array_ref(t->photos);
    GList *enfants=gtk_container_get_children(GTK_CONTAINER(p.ruban));
    for(GList *l=enfants;l;l=l->next)gtk_widget_destroy(l->data);
    g_list_free(enfants);
    for(guint i=0;i<p.photos->len;i++) {
        Photo *f=g_ptr_array_index(p.photos,i);
        if(!f->vignette)continue;
        GtkWidget *b=gtk_button_new(),*image=gtk_image_new_from_pixbuf(f->vignette);
        gtk_container_add(GTK_CONTAINER(b),image);
        gtk_widget_set_tooltip_text(b,f->chemin);
        g_object_set_data_full(G_OBJECT(b),"fichier",g_strdup(f->chemin),g_free);
        g_signal_connect(b,"clicked",G_CALLBACK(vignette),g_object_get_data(G_OBJECT(b),"fichier"));
        gtk_box_pack_start(GTK_BOX(p.ruban),b,FALSE,FALSE,0);
    }
    gtk_widget_show_all(p.ruban);
}
static void charge(GObject *objet,GAsyncResult *r,gpointer donnees) {
    (void)objet;
    (void)donnees;
    GTask *tache=G_TASK(r);
    Travail *t=g_task_get_task_data(tache);
    GError *e=NULL;
    gboolean ok=g_task_propagate_boolean(tache,&e);
    if(p.ferme||t->generation!=p.generation) {
        g_clear_error(&e);
        return;
    }
    p.occupe=FALSE;
    if(!ok) {
        gtk_label_set_text(GTK_LABEL(p.etat),"Cette image ne peut pas être ouverte.");
        rx_erreur(p.fenetre,"L’opération n’a pas pu aboutir.",e->message);
        g_error_free(e);
        return;
    }
    g_free(p.chemin);
    p.chemin=g_strdup(t->chemin);
    g_free(p.exif);
    p.exif=g_strdup(t->exif);
    g_set_object(&p.image,t->resultat);
    g_set_object(&p.original,t->resultat);
    g_set_object(&p.animation,t->animation);
    g_clear_object(&p.iter);
    if(!gdk_pixbuf_animation_is_static_image(p.animation))p.iter=gdk_pixbuf_animation_get_iter(p.animation,NULL);
    g_ptr_array_set_size(p.annuler,0);
    g_ptr_array_set_size(p.retablir,0);
    p.modifie=FALSE;
    p.selection=FALSE;
    p.zoom=0;
    p.pan_x=p.pan_y=0;
    Travail *dossier=g_new0(Travail,1);
    dossier->chemin=g_strdup(t->chemin);
    dossier->generation=t->generation;
    GTask *scan=g_task_new(NULL,NULL,dossier_charge,NULL);
    g_task_set_task_data(scan,dossier,travail_liberer);
    g_task_run_in_thread(scan,dossier_fil);
    g_object_unref(scan);
    char *base=g_path_get_basename(p.chemin);
    gtk_header_bar_set_subtitle(GTK_HEADER_BAR(p.barre),base);
    g_free(base);
    gtk_label_set_text(GTK_LABEL(p.etat),"Flèches : parcourir · Ctrl + molette : zoom · F11 : plein écran");
    afficher();
}
static gboolean abandonner(void) {
    if(!p.modifie)return TRUE;
    GtkWidget *d=gtk_message_dialog_new(GTK_WINDOW(p.fenetre),GTK_DIALOG_MODAL,GTK_MESSAGE_QUESTION,GTK_BUTTONS_NONE,"Abandonner les modifications non enregistrées ?");
    gtk_dialog_add_buttons(GTK_DIALOG(d),"Continuer la retouche",GTK_RESPONSE_CANCEL,"Abandonner",GTK_RESPONSE_ACCEPT,NULL);
    gboolean oui=gtk_dialog_run(GTK_DIALOG(d))==GTK_RESPONSE_ACCEPT;
    gtk_widget_destroy(d);
    return oui;
}
static void ouvrir(const char *chemin) {
    if(p.occupe||!abandonner())return;
    p.occupe=TRUE;
    gtk_label_set_text(GTK_LABEL(p.etat),"Ouverture…");
    Travail *t=g_new0(Travail,1);
    t->chemin=g_canonicalize_filename(chemin,NULL);
    t->generation=++p.generation;
    GTask *task=g_task_new(NULL,NULL,charge,NULL);
    g_task_set_task_data(task,t,travail_liberer);
    g_task_run_in_thread(task,charger_fil);
    g_object_unref(task);
}
static gboolean dessin(GtkWidget *w,cairo_t *cr,gpointer donnees) {
    (void)donnees;
    GdkPixbuf *image=p.comparer?p.original:p.image;
    if(!image)return FALSE;
    if(p.iter&&!p.modifie)image=gdk_pixbuf_animation_iter_get_pixbuf(p.iter);
    int largeur=gdk_pixbuf_get_width(image),hauteur=gdk_pixbuf_get_height(image);
    double a=gtk_widget_get_allocated_width(w),b=gtk_widget_get_allocated_height(w);
    p.echelle=p.zoom>0?p.zoom:MIN(a/largeur,b/hauteur);
    p.ox=(a-largeur*p.echelle)/2+p.pan_x;
    p.oy=(b-hauteur*p.echelle)/2+p.pan_y;
    cairo_save(cr);
    cairo_translate(cr,p.ox,p.oy);
    cairo_scale(cr,p.echelle,p.echelle);
    gdk_cairo_set_source_pixbuf(cr,image,0,0);
    cairo_paint(cr);
    cairo_restore(cr);
    if(p.selection) {
        cairo_set_source_rgba(cr,0.89,0.61,0.18,0.35);
        cairo_rectangle(cr,p.ox+p.x0*p.echelle,p.oy+p.y0*p.echelle,(p.x1-p.x0)*p.echelle,(p.y1-p.y0)*p.echelle);
        cairo_fill_preserve(cr);
        cairo_set_source_rgb(cr,0.89,0.61,0.18);
        cairo_stroke(cr);
    }
    return FALSE;
}
static void suivant(int direction) {
    if(!p.photos||!p.photos->len||p.occupe)return;
    for(guint i=0;i<p.photos->len;i++) {
        Photo *f=g_ptr_array_index(p.photos,i);
        if(!g_strcmp0(f->chemin,p.chemin)) {
            Photo *n=g_ptr_array_index(p.photos,(i+p.photos->len+direction)%p.photos->len);
            char *chemin=g_strdup(n->chemin);
            ouvrir(chemin);
            g_free(chemin);
            break;
        }
    }
}
static gboolean animer(gpointer donnees) {
    (void)donnees;
    if(p.iter&&!p.modifie&&gdk_pixbuf_animation_iter_advance(p.iter,NULL))afficher();
    return G_SOURCE_CONTINUE;
}
static gboolean diapo(gpointer donnees) {
    (void)donnees;
    if(!p.modifie)suivant(1);
    return G_SOURCE_CONTINUE;
}
static void plein(void) {
    p.plein=!p.plein;
    if(p.plein)gtk_window_fullscreen(GTK_WINDOW(p.fenetre));
    else gtk_window_unfullscreen(GTK_WINDOW(p.fenetre));
}
static gboolean molette(GtkWidget *w,GdkEventScroll *e,gpointer donnees) {
    (void)w;
    (void)donnees;
    double delta=e->direction==GDK_SCROLL_SMOOTH?e->delta_y:e->direction==GDK_SCROLL_UP?-1:1;
    if(e->state&GDK_CONTROL_MASK) {
        p.zoom=CLAMP((p.zoom?p.zoom:p.echelle)*pow(1.15,-delta),0.02,16);
        afficher();
    }
    else suivant(delta>0?1:-1);
    return TRUE;
}
static void pincement(GtkGestureZoom *g,double echelle,gpointer donnees) {
    (void)donnees;
    double *base=g_object_get_data(G_OBJECT(g),"base");
    if(base) {
        p.zoom=CLAMP(*base*echelle,0.02,16);
        afficher();
    }
}
static void debut_pincement(GtkGesture *g,GdkEventSequence *s,gpointer donnees) {
    (void)s;
    (void)donnees;
    double *base=g_new(double,1);
    *base=p.zoom?p.zoom:p.echelle;
    g_object_set_data_full(G_OBJECT(g),"base",base,g_free);
}
static void deplacer_debut(GtkGestureDrag *g,double x,double y,gpointer donnees) {
    (void)g;
    (void)x;
    (void)y;
    (void)donnees;
    p.pan_debut_x=p.pan_x;
    p.pan_debut_y=p.pan_y;
}
static void deplacer(GtkGestureDrag *g,double x,double y,gpointer donnees) {
    (void)g;
    (void)donnees;
    p.pan_x=p.pan_debut_x+x;
    p.pan_y=p.pan_debut_y+y;
    afficher();
}
static gboolean clic(GtkWidget *w,GdkEventButton *e,gpointer donnees) {
    (void)w;
    (void)donnees;
    if(!p.image||p.occupe||e->button!=1)return FALSE;
    p.x0=p.x1=CLAMP((e->x-p.ox)/p.echelle,0,gdk_pixbuf_get_width(p.image)-1);
    p.y0=p.y1=CLAMP((e->y-p.oy)/p.echelle,0,gdk_pixbuf_get_height(p.image)-1);
    p.selection=TRUE;
    afficher();
    return TRUE;
}
static gboolean mouvement(GtkWidget *w,GdkEventMotion *e,gpointer donnees) {
    (void)w;
    (void)donnees;
    if(!(e->state&GDK_BUTTON1_MASK)||!p.selection||!p.image)return FALSE;
    p.x1=CLAMP((e->x-p.ox)/p.echelle,0,gdk_pixbuf_get_width(p.image));
    p.y1=CLAMP((e->y-p.oy)/p.echelle,0,gdk_pixbuf_get_height(p.image));
    afficher();
    return TRUE;
}
static void retoucher_fil(GTask *task,gpointer objet,gpointer donnees,GCancellable *annulation) {
    (void)objet;
    (void)annulation;
    Travail *t=donnees;
    GdkPixbuf *src=t->source;
    int w=gdk_pixbuf_get_width(src),h=gdk_pixbuf_get_height(src);
    const char *op=t->operation;
    if(!strcmp(op,"rotation"))t->resultat=gdk_pixbuf_rotate_simple(src,GDK_PIXBUF_ROTATE_CLOCKWISE);
    else if(!strcmp(op,"miroir"))t->resultat=gdk_pixbuf_flip(src,TRUE);
    else if(!strcmp(op,"taille"))t->resultat=gdk_pixbuf_scale_simple(src,(int)t->a,(int)t->b,GDK_INTERP_HYPER);
    else if(!strcmp(op,"recadrer")) {
        GdkPixbuf *sub=gdk_pixbuf_new_subpixbuf(src,(int)t->a,(int)t->b,(int)t->c,(int)t->d);
        t->resultat=gdk_pixbuf_copy(sub);
        g_object_unref(sub);
    }
    else if(!strcmp(op,"texte")||!strcmp(op,"fleche")||!strcmp(op,"surligner")) {
        cairo_surface_t *surface=cairo_image_surface_create(CAIRO_FORMAT_ARGB32,w,h);
        cairo_t *cr=cairo_create(surface);
        gdk_cairo_set_source_pixbuf(cr,src,0,0);
        cairo_paint(cr);
        cairo_set_source_rgba(cr,1,0.66,0.1,!strcmp(op,"surligner")?0.4:1);
        cairo_set_line_width(cr,MAX(3,w/180.0));
        if(!strcmp(op,"texte")) {
            cairo_select_font_face(cr,"Sans",CAIRO_FONT_SLANT_NORMAL,CAIRO_FONT_WEIGHT_BOLD);
            cairo_set_font_size(cr,MAX(16,w/25.0));
            cairo_move_to(cr,t->a,t->b);
            cairo_show_text(cr,t->texte);
        }
        else if(!strcmp(op,"surligner")) {
            cairo_rectangle(cr,MIN(t->a,t->c),MIN(t->b,t->d),fabs(t->c-t->a),fabs(t->d-t->b));
            cairo_fill(cr);
        }
        else {
            double angle=atan2(t->d-t->b,t->c-t->a),l=MAX(16,w/30.0);
            cairo_move_to(cr,t->a,t->b);
            cairo_line_to(cr,t->c,t->d);
            cairo_line_to(cr,t->c-l*cos(angle-0.5),t->d-l*sin(angle-0.5));
            cairo_move_to(cr,t->c,t->d);
            cairo_line_to(cr,t->c-l*cos(angle+0.5),t->d-l*sin(angle+0.5));
            cairo_stroke(cr);
        }
        t->resultat=gdk_pixbuf_get_from_surface(surface,0,0,w,h);
        cairo_destroy(cr);
        cairo_surface_destroy(surface);
    }
    else {
        t->resultat=gdk_pixbuf_copy(src);
        if(!t->resultat) {
            g_task_return_new_error(task,G_IO_ERROR,G_IO_ERROR_NO_SPACE,"Mémoire insuffisante pour cette image.");
            return;
        }
        guchar *out=gdk_pixbuf_get_pixels(t->resultat),*in=gdk_pixbuf_get_pixels(src);
        int rs=gdk_pixbuf_get_rowstride(src),rd=gdk_pixbuf_get_rowstride(t->resultat),n=gdk_pixbuf_get_n_channels(src);
        double angle=t->a*G_PI/180,cs=cos(angle),sn=sin(angle);
        RxPhotoEffet effet=RX_PHOTO_LUMIERE;
        const char *noms[]= {
            "lumiere","contraste","saturation","temperature","nb","sepia","vif","net","doux","redresser"
        };
        for(guint i=0;i<G_N_ELEMENTS(noms);i++)if(!strcmp(op,noms[i])) {
            effet=(RxPhotoEffet)i;
            break;
        }
        for(int y=0;y<h;y++)for(int x=0;x<w;x++)rx_photo_pixel(in,rs,n,w,h,x,y,effet,t->a,cs,sn,out+y*rd+x*n);
    }
    if(!t->resultat)g_task_return_new_error(task,G_IO_ERROR,G_IO_ERROR_FAILED,"La retouche a échoué.");
    else g_task_return_boolean(task,TRUE);
}
static void retouche_fin(GObject *objet,GAsyncResult *r,gpointer donnees) {
    (void)objet;
    (void)donnees;
    GTask *task=G_TASK(r);
    Travail *t=g_task_get_task_data(task);
    GError *e=NULL;
    gboolean ok=g_task_propagate_boolean(task,&e);
    if(p.ferme) {
        g_clear_error(&e);
        return;
    }
    p.occupe=FALSE;
    if(ok) {
        historique(p.annuler,p.image);
        g_ptr_array_set_size(p.retablir,0);
        g_set_object(&p.image,t->resultat);
        p.modifie=TRUE;
        p.selection=FALSE;
        g_clear_object(&p.iter);
        gtk_label_set_text(GTK_LABEL(p.etat),"Modifications non enregistrées");
        afficher();
    }
    else {
        rx_erreur(p.fenetre,"L’opération n’a pas pu aboutir.",e->message);
        g_error_free(e);
    }
}
static void traitement(Travail *t) {
    if(!p.image||p.occupe) {
        travail_liberer(t);
        return;
    }
    p.occupe=TRUE;
    t->source=g_object_ref(p.image);
    GTask *task=g_task_new(NULL,NULL,retouche_fin,NULL);
    g_task_set_task_data(task,t,travail_liberer);
    g_task_run_in_thread(task,retoucher_fil);
    g_object_unref(task);
    gtk_label_set_text(GTK_LABEL(p.etat),"Retouche…");
}
static void apercu_fil(GTask *task,gpointer objet,gpointer donnees,GCancellable *annulation) {
    Travail *t=donnees;
    double facteur=MIN(1,MIN(520.0/gdk_pixbuf_get_width(t->source),340.0/gdk_pixbuf_get_height(t->source)));
    GdkPixbuf *petit=gdk_pixbuf_scale_simple(t->source,MAX(1,(int)(gdk_pixbuf_get_width(t->source)*facteur)),MAX(1,(int)(gdk_pixbuf_get_height(t->source)*facteur)),GDK_INTERP_BILINEAR);
    if(!petit) {
        g_task_return_new_error(task,G_IO_ERROR,G_IO_ERROR_NO_SPACE,"L’aperçu ne peut pas être créé.");
        return;
    }
    g_set_object(&t->source,petit);
    g_object_unref(petit);
    retoucher_fil(task,objet,donnees,annulation);
}
static void apercu_fin(GObject *objet,GAsyncResult *r,gpointer donnees) {
    (void)donnees;
    Travail *t=g_task_get_task_data(G_TASK(r));
    GError *e=NULL;
    gboolean ok=g_task_propagate_boolean(G_TASK(r),&e);
    if(ok&&!g_object_get_data(objet,"ferme")&&t->generation==GPOINTER_TO_UINT(g_object_get_data(objet,"generation"))) {
        GtkWidget *image=g_object_get_data(objet,"image-apercu");
        gtk_image_set_from_pixbuf(GTK_IMAGE(image),t->resultat);
    }
    g_clear_error(&e);
}
static gboolean apercu_demarrer(gpointer donnees) {
    GtkWidget *dialog=donnees;
    g_object_set_data(G_OBJECT(dialog),"attente",NULL);
    Travail *t=g_new0(Travail,1);
    t->operation=g_strdup(g_object_get_data(G_OBJECT(dialog),"operation"));
    t->a=gtk_spin_button_get_value(GTK_SPIN_BUTTON(g_object_get_data(G_OBJECT(dialog),"valeur")));
    t->source=g_object_ref(p.image);
    t->generation=GPOINTER_TO_UINT(g_object_get_data(G_OBJECT(dialog),"generation"));
    GTask *task=g_task_new(dialog,NULL,apercu_fin,NULL);
    g_task_set_task_data(task,t,travail_liberer);
    g_task_run_in_thread(task,apercu_fil);
    g_object_unref(task);
    return G_SOURCE_REMOVE;
}
static void apercu_changer(GtkSpinButton *spin,gpointer donnees) {
    (void)spin;
    GtkWidget *dialog=donnees;
    guint attente=GPOINTER_TO_UINT(g_object_get_data(G_OBJECT(dialog),"attente"));
    if(attente)g_source_remove(attente);
    guint generation=GPOINTER_TO_UINT(g_object_get_data(G_OBJECT(dialog),"generation"))+1;
    g_object_set_data(G_OBJECT(dialog),"generation",GUINT_TO_POINTER(generation));
    attente=g_timeout_add(90,apercu_demarrer,dialog);
    g_object_set_data(G_OBJECT(dialog),"attente",GUINT_TO_POINTER(attente));
}
static gboolean valeur(const char *titre,double min,double max,double pas,double defaut,double *resultat,const char *op) {
    GtkWidget *dialog=gtk_dialog_new_with_buttons(titre,GTK_WINDOW(p.fenetre),GTK_DIALOG_MODAL,"Annuler",GTK_RESPONSE_CANCEL,"Appliquer",GTK_RESPONSE_ACCEPT,NULL);
    GtkWidget *s=rx_nombre(gtk_dialog_get_content_area(GTK_DIALOG(dialog)),titre,min,max,pas,defaut);
    if(op) {
        GtkWidget *image=gtk_image_new();
        gtk_widget_set_size_request(image,520,340);
        gtk_box_pack_start(GTK_BOX(gtk_dialog_get_content_area(GTK_DIALOG(dialog))),image,TRUE,TRUE,8);
        g_object_set_data(G_OBJECT(dialog),"operation",(gpointer)op);
        g_object_set_data(G_OBJECT(dialog),"image-apercu",image);
        g_object_set_data(G_OBJECT(dialog),"valeur",s);
        g_signal_connect(s,"value-changed",G_CALLBACK(apercu_changer),dialog);
        apercu_changer(GTK_SPIN_BUTTON(s),dialog);
    }
    gtk_widget_show_all(dialog);
    gboolean ok=gtk_dialog_run(GTK_DIALOG(dialog))==GTK_RESPONSE_ACCEPT;
    if(ok)*resultat=gtk_spin_button_get_value(GTK_SPIN_BUTTON(s));
    g_object_set_data(G_OBJECT(dialog),"ferme",GINT_TO_POINTER(1));
    guint attente=GPOINTER_TO_UINT(g_object_get_data(G_OBJECT(dialog),"attente"));
    if(attente)g_source_remove(attente);
    gtk_widget_destroy(dialog);
    return ok;
}
static void sauver_fil(GTask *task,gpointer objet,gpointer donnees,GCancellable *annulation) {
    (void)objet;
    (void)annulation;
    Travail *t=donnees;
    GError *e=NULL;
    char *temp=g_strconcat(t->destination,".ruxen-XXXXXX",NULL);
    int fd=g_mkstemp(temp);
    if(fd<0) {
        g_task_return_new_error(task,G_IO_ERROR,G_IO_ERROR_FAILED,"Impossible de créer la copie temporaire.");
        g_free(temp);
        return;
    }
    close(fd);
    char qualite[8];
    g_snprintf(qualite,sizeof qualite,"%d",t->qualite);
    gboolean ok=!strcmp(t->type,"jpeg")?gdk_pixbuf_save(t->source,temp,"jpeg",&e,"quality",qualite,NULL):gdk_pixbuf_save(t->source,temp,t->type,&e,NULL);
    if(ok&&g_rename(temp,t->destination)!=0) {
        ok=FALSE;
        g_set_error_literal(&e,G_IO_ERROR,G_IO_ERROR_FAILED,"Impossible de remplacer le fichier. L’original est conservé.");
    }
    g_unlink(temp);
    g_free(temp);
    if(ok)g_task_return_boolean(task,TRUE);
    else g_task_return_error(task,e);
}
static void sauve(GObject *objet,GAsyncResult *r,gpointer donnees) {
    (void)objet;
    (void)donnees;
    GError *e=NULL;
    gboolean ok=g_task_propagate_boolean(G_TASK(r),&e);
    if(p.ferme) {
        g_clear_error(&e);
        return;
    }
    p.occupe=FALSE;
    if(ok) {
        p.modifie=FALSE;
        gtk_label_set_text(GTK_LABEL(p.etat),"Image enregistrée");
    }
    else {
        rx_erreur(p.fenetre,"L’opération n’a pas pu aboutir.",e->message);
        g_error_free(e);
    }
}
static void enregistrer(gboolean copie) {
    if(!p.image||p.occupe)return;
    char *dest=copie?rx_choisir(p.fenetre,"Enregistrer une copie",TRUE,"Photo.png"):g_strdup(p.chemin);
    if(!dest)return;
    const char *point=strrchr(dest,'.');
    char *extension=g_ascii_strdown(point?point+1:"",-1);
    const char *type=!strcmp(extension,"jpg")||!strcmp(extension,"jpeg")?"jpeg":!strcmp(extension,"png")?"png":!strcmp(extension,"webp")?"webp":NULL;
    if(!type) {
        rx_message(p.fenetre,"Choisissez un nom terminé par .jpg, .png ou .webp.");
        g_free(extension);
        g_free(dest);
        return;
    }
    double q=92;
    if(!strcmp(type,"jpeg")&&!valeur("Qualité JPEG",1,100,1,92,&q,NULL)) {
        g_free(extension);
        g_free(dest);
        return;
    }
    if(!copie) {
        GtkWidget *d=gtk_message_dialog_new(GTK_WINDOW(p.fenetre),GTK_DIALOG_MODAL,GTK_MESSAGE_QUESTION,GTK_BUTTONS_OK_CANCEL,"Remplacer l’image originale ?");
        gboolean ok=gtk_dialog_run(GTK_DIALOG(d))==GTK_RESPONSE_OK;
        gtk_widget_destroy(d);
        if(!ok) {
            g_free(extension);
            g_free(dest);
            return;
        }
    }
    Travail *t=g_new0(Travail,1);
    t->destination=dest;
    t->type=g_strdup(type);
    t->qualite=(int)q;
    t->source=g_object_ref(p.image);
    p.occupe=TRUE;
    GTask *task=g_task_new(NULL,NULL,sauve,NULL);
    g_task_set_task_data(task,t,travail_liberer);
    g_task_run_in_thread(task,sauver_fil);
    g_object_unref(task);
    g_free(extension);
}
static void corbeille_fin(GObject *objet,GAsyncResult *r,gpointer donnees) {
    (void)donnees;
    GError *e=NULL;
    gboolean ok=g_file_trash_finish(G_FILE(objet),r,&e);
    if(!p.ferme) {
        p.occupe=FALSE;
        if(ok) {
            p.modifie=FALSE;
            g_clear_object(&p.image);
            g_clear_object(&p.original);
            g_clear_object(&p.iter);
            g_clear_object(&p.animation);
            g_clear_pointer(&p.chemin,g_free);
            gtk_label_set_text(GTK_LABEL(p.etat),"Image déplacée dans la corbeille");
            afficher();
        }
        else rx_erreur(p.fenetre,"L’opération n’a pas pu aboutir.",e->message);
    }
    g_clear_error(&e);
}
static void action(GtkWidget *w,gpointer donnees) {
    (void)w;
    const char *op=donnees;
    if(!strcmp(op,"ouvrir")) {
        char *f=rx_choisir(p.fenetre,"Ouvrir une image",FALSE,NULL);
        if(f) {
            ouvrir(f);
            g_free(f);
        }
        return;
    }
    if(!strcmp(op,"plein")) {
        plein();
        return;
    }
    if(!strcmp(op,"precedent")) {
        suivant(-1);
        return;
    }
    if(!strcmp(op,"suivant")) {
        suivant(1);
        return;
    }
    if(!strcmp(op,"diapo")) {
        if(p.diapo) {
            g_source_remove(p.diapo);
            p.diapo=0;
        }
        else p.diapo=g_timeout_add_seconds(4,diapo,NULL);
        return;
    }
    if(!p.image||p.occupe)return;
    if(!strcmp(op,"modifier")) {
        gtk_widget_set_visible(p.outils,!gtk_widget_get_visible(p.outils));
        return;
    }
    if(!strcmp(op,"ajuster")||!strcmp(op,"100")) {
        p.zoom=!strcmp(op,"100")?1:0;
        p.pan_x=p.pan_y=0;
        afficher();
        return;
    }
    if(!strcmp(op,"comparer")) {
        p.comparer=!p.comparer;
        afficher();
        return;
    }
    if(!strcmp(op,"annuler")||!strcmp(op,"retablir")) {
        GPtrArray *de=!strcmp(op,"annuler")?p.annuler:p.retablir,*vers=de==p.annuler?p.retablir:p.annuler;
        if(de->len) {
            historique(vers,p.image);
            g_set_object(&p.image,g_ptr_array_index(de,de->len-1));
            g_ptr_array_remove_index(de,de->len-1);
            p.modifie=TRUE;
            afficher();
        }
        return;
    }
    if(!strcmp(op,"sauver")||!strcmp(op,"copie")) {
        enregistrer(!strcmp(op,"copie"));
        return;
    }
    if(!strcmp(op,"copier")) {
        gtk_clipboard_set_image(gtk_clipboard_get(GDK_SELECTION_CLIPBOARD),p.image);
        return;
    }
    if(!strcmp(op,"avec")) {
        GFile *f=g_file_new_for_path(p.chemin);
        GtkWidget *d=gtk_app_chooser_dialog_new(GTK_WINDOW(p.fenetre),GTK_DIALOG_MODAL,f);
        if(gtk_dialog_run(GTK_DIALOG(d))==GTK_RESPONSE_OK) {
            GAppInfo *app=gtk_app_chooser_get_app_info(GTK_APP_CHOOSER(d));
            if(app) {
                GList *liste=g_list_append(NULL,f);
                GError *e=NULL;
                g_app_info_launch(app,liste,NULL,&e);
                if(e) {
                    rx_erreur(p.fenetre,"L’opération n’a pas pu aboutir.",e->message);
                    g_error_free(e);
                }
                g_list_free(liste);
                g_object_unref(app);
            }
        }
        gtk_widget_destroy(d);
        g_object_unref(f);
        return;
    }
    if(!strcmp(op,"infos")) {
        GStatBuf st;
        char *taille=g_stat(p.chemin,&st)==0?g_format_size(st.st_size):g_strdup("Inconnue");
        char *date=g_stat(p.chemin,&st)==0?g_strdup(ctime(&st.st_mtime)):g_strdup("Inconnue");
        char *s=g_strdup_printf("%s\n%d × %d pixels\n%s\n%s\n%s",p.chemin,gdk_pixbuf_get_width(p.image),gdk_pixbuf_get_height(p.image),taille,date,p.exif?p.exif:"Appareil : non renseigné");
        rx_message(p.fenetre,s);
        g_free(s);
        g_free(taille);
        g_free(date);
        return;
    }
    if(!strcmp(op,"supprimer")) {
        GtkWidget *d=gtk_message_dialog_new(GTK_WINDOW(p.fenetre),GTK_DIALOG_MODAL,GTK_MESSAGE_QUESTION,GTK_BUTTONS_OK_CANCEL,"Déplacer cette image dans la corbeille ?");
        gboolean ok=gtk_dialog_run(GTK_DIALOG(d))==GTK_RESPONSE_OK;
        gtk_widget_destroy(d);
        if(ok) {
            GFile *f=g_file_new_for_path(p.chemin);
            p.occupe=TRUE;
            g_file_trash_async(f,G_PRIORITY_DEFAULT,NULL,corbeille_fin,NULL);
            g_object_unref(f);
        }
        return;
    }
    Travail *t=g_new0(Travail,1);
    t->operation=g_strdup(op);
    t->a=1;
    if(!strcmp(op,"taille")) {
        double largeur=gdk_pixbuf_get_width(p.image),hauteur=gdk_pixbuf_get_height(p.image);
        GtkWidget *d=gtk_dialog_new_with_buttons("Redimensionner",GTK_WINDOW(p.fenetre),GTK_DIALOG_MODAL,"Annuler",GTK_RESPONSE_CANCEL,"Appliquer",GTK_RESPONSE_ACCEPT,NULL),*b=gtk_dialog_get_content_area(GTK_DIALOG(d));
        GtkWidget *x=rx_nombre(b,"Largeur en pixels",1,16384,1,largeur),*y=rx_nombre(b,"Hauteur en pixels",1,16384,1,hauteur),*pct=rx_nombre(b,"Pourcentage (100 = dimensions ci-dessus)",1,400,1,100);
        gtk_widget_show_all(d);
        gboolean ok=gtk_dialog_run(GTK_DIALOG(d))==GTK_RESPONSE_ACCEPT;
        t->a=gtk_spin_button_get_value(GTK_SPIN_BUTTON(x));
        t->b=gtk_spin_button_get_value(GTK_SPIN_BUTTON(y));
        double pourcent=gtk_spin_button_get_value(GTK_SPIN_BUTTON(pct));
        if(pourcent!=100) {
            t->a=MAX(1,largeur*pourcent/100);
            t->b=MAX(1,hauteur*pourcent/100);
        }
        gtk_widget_destroy(d);
        if(!ok) {
            travail_liberer(t);
            return;
        }
    }
    else if(!strcmp(op,"recadrer")) {
        if(!p.selection||fabs(p.x1-p.x0)<2||fabs(p.y1-p.y0)<2) {
            rx_message(p.fenetre,"Tracez un rectangle sur la photo, puis cliquez sur Recadrer.");
            travail_liberer(t);
            return;
        }
        int format=gtk_combo_box_get_active(GTK_COMBO_BOX(p.format));
        double ratios[]= {
            0,1,4.0/3,16.0/9
        };
        RxPhotoRectangle rect;
        if(!rx_photo_rectangle(p.x0,p.y0,p.x1,p.y1,gdk_pixbuf_get_width(p.image),gdk_pixbuf_get_height(p.image),ratios[CLAMP(format,0,3)],&rect)) {
            travail_liberer(t);
            return;
        }
        t->a=rect.x;
        t->b=rect.y;
        t->c=rect.largeur;
        t->d=rect.hauteur;
    }
    else if(!strcmp(op,"texte")||!strcmp(op,"fleche")||!strcmp(op,"surligner")) {
        t->a=p.selection?p.x0:20;
        t->b=p.selection?p.y0:50;
        t->c=p.x1;
        t->d=p.y1;
        t->texte=g_strdup(gtk_entry_get_text(GTK_ENTRY(p.texte)));
        if(strcmp(op,"texte")&&!p.selection) {
            rx_message(p.fenetre,"Tracez la zone ou la flèche sur la photo.");
            travail_liberer(t);
            return;
        }
    }
    else if(!strcmp(op,"lumiere")||!strcmp(op,"temperature")) {
        if(!valeur(!strcmp(op,"lumiere")?"Luminosité":"Température",-100,100,1,0,&t->a,op)) {
            travail_liberer(t);
            return;
        }
    }
    else if(!strcmp(op,"contraste")||!strcmp(op,"saturation")||!strcmp(op,"net")) {
        if(!valeur("Intensité",0,3,0.05,1,&t->a,op)) {
            travail_liberer(t);
            return;
        }
    }
    else if(!strcmp(op,"redresser")) {
        if(!valeur("Angle de redressement (degrés)",-45,45,0.1,0,&t->a,op)) {
            travail_liberer(t);
            return;
        }
    }
    if(!strcmp(op,"taille")&&(t->a>16384||t->b>16384||t->a*t->b>100000000)) {
        rx_message(p.fenetre,"Choisissez une image de moins de 100 millions de pixels et 16 384 pixels par côté.");
        travail_liberer(t);
        return;
    }
    traitement(t);
}
static void fond(GtkWidget *w,gpointer donnees) {
    (void)w;
    (void)donnees;
    if(!p.chemin)return;
    const char *args[]= {
        "ruxen-desktop","--set-wallpaper",p.chemin,NULL
    };
    GError *e=NULL;
    GSubprocess *sub=g_subprocess_newv(args,0,&e);
    if(sub)g_object_unref(sub);
    if(e) {
        rx_erreur(p.fenetre,"L’opération n’a pas pu aboutir.",e->message);
        g_error_free(e);
    }
}
static gboolean touches(GtkWidget *w,GdkEventKey *e,gpointer donnees) {
    (void)w;
    (void)donnees;
    if(GTK_IS_ENTRY(gtk_window_get_focus(GTK_WINDOW(p.fenetre))))return FALSE;
    const char *op=NULL;
    switch(e->keyval) {
        case GDK_KEY_Left:op="precedent";
        break;
        case GDK_KEY_Right:op="suivant";
        break;
        case GDK_KEY_F11:op="plein";
        break;
        case GDK_KEY_Escape:if(p.plein)plein();
        return TRUE;
        case GDK_KEY_Delete:op="supprimer";
        break;
        case GDK_KEY_space:op="diapo";
        break;
        case GDK_KEY_o:if(e->state&GDK_CONTROL_MASK)op="ouvrir";
        break;
        case GDK_KEY_s:if(e->state&GDK_CONTROL_MASK)op=e->state&GDK_SHIFT_MASK?"copie":"sauver";
        break;
        case GDK_KEY_z:if(e->state&GDK_CONTROL_MASK)op=e->state&GDK_SHIFT_MASK?"retablir":"annuler";
        break;
        default:break;
    }
    if(!op)return FALSE;
    action(NULL,(gpointer)op);
    return TRUE;
}
static gboolean fermer(GtkWidget *w,GdkEvent *e,gpointer donnees) {
    (void)w;
    (void)e;
    (void)donnees;
    if(p.occupe) {
        rx_message(p.fenetre,"Attendez la fin du traitement avant de fermer.");
        return TRUE;
    }
    return !abandonner();
}
static void detruire(GtkWidget *w,gpointer donnees) {
    (void)w;
    (void)donnees;
    p.ferme=TRUE;
    gtk_main_quit();
}
int main(int argc,char **argv) {
    gtk_init(&argc,&argv);
    rx_style();
    p.annuler=g_ptr_array_new_with_free_func(g_object_unref);
    p.retablir=g_ptr_array_new_with_free_func(g_object_unref);
    p.fenetre=rx_fenetre("Photos",&p.barre);
    GtkWidget *boite=gtk_box_new(GTK_ORIENTATION_VERTICAL,4);
    gtk_container_add(GTK_CONTAINER(p.fenetre),boite);
    GtkWidget *outils=rx_ligne(boite);
    gtk_style_context_add_class(gtk_widget_get_style_context(outils),"ruxen-outils");
    const char *titres[]= {
        "Ouvrir","‹","›","Ajuster","100 %","Rotation","Modifier","Plein écran","Diaporama","Infos"
    },*ops[]= {
        "ouvrir","precedent","suivant","ajuster","100","rotation","modifier","plein","diapo","infos"
    };
    for(guint i=0;i<G_N_ELEMENTS(ops);i++)rx_bouton(outils,titres[i],G_CALLBACK(action),(gpointer)ops[i]);
    GtkWidget *menu=gtk_menu_button_new(),*pop=gtk_popover_new(menu),*choix=gtk_box_new(GTK_ORIENTATION_VERTICAL,4);
    gtk_button_set_label(GTK_BUTTON(menu),"Actions");
    gtk_container_add(GTK_CONTAINER(pop),choix);
    gtk_menu_button_set_popover(GTK_MENU_BUTTON(menu),pop);
    gtk_box_pack_start(GTK_BOX(outils),menu,FALSE,FALSE,0);
    rx_bouton(choix,"Définir comme fond d’écran",G_CALLBACK(fond),NULL);
    rx_bouton(choix,"Copier l’image",G_CALLBACK(action),"copier");
    rx_bouton(choix,"Ouvrir avec…",G_CALLBACK(action),"avec");
    rx_bouton(choix,"Mettre à la corbeille",G_CALLBACK(action),"supprimer");
    gtk_widget_show_all(choix);
    p.outils=gtk_box_new(GTK_ORIENTATION_VERTICAL,4);
    gtk_box_pack_start(GTK_BOX(boite),p.outils,FALSE,FALSE,0);
    GtkWidget *r1=rx_ligne(p.outils),*r2=rx_ligne(p.outils),*r3=rx_ligne(p.outils);
    p.format=gtk_combo_box_text_new();
    const char *formats[]= {
        "Libre","1:1","4:3","16:9"
    };
    for(int i=0;i<4;i++)gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(p.format),formats[i]);
    gtk_combo_box_set_active(GTK_COMBO_BOX(p.format),0);
    gtk_box_pack_start(GTK_BOX(r1),p.format,FALSE,FALSE,0);
    const char *rt[]= {
        "Recadrer","Redresser","Retourner","Redimensionner","Annuler","Rétablir","Avant / après","Enregistrer","Enregistrer une copie"
    },*ro[]= {
        "recadrer","redresser","miroir","taille","annuler","retablir","comparer","sauver","copie"
    };
    for(guint i=0;i<G_N_ELEMENTS(ro);i++)rx_bouton(r1,rt[i],G_CALLBACK(action),(gpointer)ro[i]);
    const char *ft[]= {
        "Luminosité","Contraste","Saturation","Température","Netteté","N&B","Sépia","Vif","Doux"
    },*fo[]= {
        "lumiere","contraste","saturation","temperature","net","nb","sepia","vif","doux"
    };
    for(guint i=0;i<G_N_ELEMENTS(fo);i++)rx_bouton(r2,ft[i],G_CALLBACK(action),(gpointer)fo[i]);
    p.texte=gtk_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(p.texte),"Annotation…");
    gtk_box_pack_start(GTK_BOX(r3),p.texte,TRUE,TRUE,0);
    rx_bouton(r3,"Texte",G_CALLBACK(action),"texte");
    rx_bouton(r3,"Flèche",G_CALLBACK(action),"fleche");
    rx_bouton(r3,"Surligneur",G_CALLBACK(action),"surligner");
    p.dessin=gtk_drawing_area_new();
    gtk_widget_add_events(p.dessin,GDK_SCROLL_MASK|GDK_SMOOTH_SCROLL_MASK|GDK_BUTTON_PRESS_MASK|GDK_POINTER_MOTION_MASK);
    gtk_box_pack_start(GTK_BOX(boite),p.dessin,TRUE,TRUE,0);
    g_signal_connect(p.dessin,"draw",G_CALLBACK(dessin),NULL);
    g_signal_connect(p.dessin,"scroll-event",G_CALLBACK(molette),NULL);
    g_signal_connect(p.dessin,"button-press-event",G_CALLBACK(clic),NULL);
    g_signal_connect(p.dessin,"motion-notify-event",G_CALLBACK(mouvement),NULL);
    GtkGesture *drag=gtk_gesture_drag_new(p.dessin);
    gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(drag),2);
    g_signal_connect(drag,"drag-begin",G_CALLBACK(deplacer_debut),NULL);
    g_signal_connect(drag,"drag-update",G_CALLBACK(deplacer),NULL);
    GtkGesture *g=gtk_gesture_zoom_new(p.dessin);
    g_signal_connect(g,"begin",G_CALLBACK(debut_pincement),NULL);
    g_signal_connect(g,"scale-changed",G_CALLBACK(pincement),NULL);
    p.ruban=gtk_box_new(GTK_ORIENTATION_HORIZONTAL,4);
    GtkWidget *scroll=rx_defiler(p.ruban);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll),GTK_POLICY_AUTOMATIC,GTK_POLICY_NEVER);
    gtk_widget_set_size_request(scroll,-1,88);
    gtk_box_pack_start(GTK_BOX(boite),scroll,FALSE,FALSE,0);
    p.etat=gtk_label_new("Ouvrez une image ou déposez-la ici");
    gtk_box_pack_start(GTK_BOX(boite),p.etat,FALSE,FALSE,8);
    rx_accepter_depot(p.fenetre,ouvrir);
    g_signal_connect(p.fenetre,"key-press-event",G_CALLBACK(touches),NULL);
    g_signal_connect(p.fenetre,"delete-event",G_CALLBACK(fermer),NULL);
    g_signal_connect(p.fenetre,"destroy",G_CALLBACK(detruire),NULL);
    gtk_widget_show_all(p.fenetre);
    gtk_widget_hide(p.outils);
    guint animation=g_timeout_add(40,animer,NULL);
    if(argc>1)ouvrir(argv[1]);
    gtk_main();
    g_source_remove(animation);
    if(p.diapo)g_source_remove(p.diapo);
    g_clear_object(&p.image);
    g_clear_object(&p.original);
    g_clear_object(&p.iter);
    g_clear_object(&p.animation);
    if(p.photos)g_ptr_array_unref(p.photos);
    g_ptr_array_unref(p.annuler);
    g_ptr_array_unref(p.retablir);
    g_free(p.chemin);
    g_free(p.exif);
    return 0;
}
