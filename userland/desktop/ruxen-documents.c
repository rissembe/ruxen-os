/* Lecteur de documents Ruxen, rendu initial dans un fil de travail. */
#include "ruxen-documents-format.h"
#include <poppler.h>
#include <cairo-pdf.h>
#include <gdk/gdkkeysyms.h>
typedef struct {
    char *chemin;
    Contenu *contenu;
    PopplerDocument *pdf;
    GPtrArray *textes;
    GArray *dimensions;
}
Lecture;
typedef struct {
    double largeur,hauteur;
}
Dimensions;
typedef struct {
    GtkWidget *fenetre,*barre,*pages,*miniatures,*recherche,*etat,*onglets,*table,*feuilles,*defilement;
    Lecture *lecture;
    double zoom,sx,sy,ex,ey;
    int page_selection,resultat;
    gboolean occupe,ferme,plein,selection,formulaire_modifie;
    char *texte_selection;
    GArray *trouves;
}
LecteurDocuments;
static LecteurDocuments d;
static void ouvrir(const char *chemin);
static void lecture_liberer(gpointer donnees) {
    Lecture *l=donnees;
    g_free(l->chemin);
    if(l->contenu)contenu_liberer(l->contenu);
    g_clear_object(&l->pdf);
    g_ptr_array_unref(l->textes);
    g_array_unref(l->dimensions);
    g_free(l);
}
static void charger_fil(GTask *task,gpointer objet,gpointer donnees,GCancellable *annulation) {
    (void)objet;
    (void)annulation;
    Lecture *l=donnees;
    GError *e=NULL;
    char *min=g_ascii_strdown(l->chemin,-1);
    if(g_str_has_suffix(min,".pdf")) {
        char *uri=g_filename_to_uri(l->chemin,NULL,&e);
        if(uri) {
            l->pdf=poppler_document_new_from_file(uri,NULL,&e);
            g_free(uri);
        }
        if(l->pdf) {
            l->contenu=g_new0(Contenu,1);
            l->contenu->blocs=g_ptr_array_new_with_free_func(bloc_liberer);
            l->contenu->feuilles=g_ptr_array_new_with_free_func(feuille_liberer);
            l->contenu->pages=g_ptr_array_new_with_free_func((GDestroyNotify)cairo_surface_destroy);
            int nombre=poppler_document_get_n_pages(l->pdf);
            for(int i=0;i<nombre;i++) {
                PopplerPage *page=poppler_document_get_page(l->pdf,i);
                Dimensions dim;
                poppler_page_get_size(page,&dim.largeur,&dim.hauteur);
                g_array_append_val(l->dimensions,dim);
                cairo_surface_t *s=cairo_recording_surface_create(CAIRO_CONTENT_COLOR_ALPHA,&(cairo_rectangle_t) {
                    0,0,dim.largeur,dim.hauteur
                });
                cairo_t *cr=cairo_create(s);
                cairo_set_source_rgb(cr,1,1,1);
                cairo_paint(cr);
                poppler_page_render_for_printing(page,cr);
                cairo_destroy(cr);
                g_ptr_array_add(l->contenu->pages,s);
                char *texte=poppler_page_get_text(page);
                g_ptr_array_add(l->textes,texte?texte:g_strdup(""));
                g_object_unref(page);
            }
        }
    }
    else {
        l->contenu=document_lire(l->chemin,&e);
        if(l->contenu)for(guint i=0;i<l->contenu->pages->len;i++) {
            Dimensions dim= {
                595,842
            };
            g_array_append_val(l->dimensions,dim);
            g_ptr_array_add(l->textes,g_strdup(l->contenu->textes_pages&&i<l->contenu->textes_pages->len?g_ptr_array_index(l->contenu->textes_pages,i):""));
        }
    }
    g_free(min);
    if(e) {
        lecture_liberer(l);
        g_task_return_error(task,e);
    }
    else g_task_return_pointer(task,l,lecture_liberer);
}
static gboolean page_dessiner(GtkWidget *w,cairo_t *cr,gpointer donnees) {
    guint page=GPOINTER_TO_UINT(donnees);
    if(!d.lecture||page>=d.lecture->contenu->pages->len)return FALSE;
    gboolean miniature=GPOINTER_TO_INT(g_object_get_data(G_OBJECT(w),"miniature"));
    Dimensions dim=g_array_index(d.lecture->dimensions,Dimensions,page);
    double zoom=miniature?120.0/dim.largeur:d.zoom;
    cairo_scale(cr,zoom,zoom);
    cairo_set_source_surface(cr,g_ptr_array_index(d.lecture->contenu->pages,page),0,0);
    cairo_paint(cr);
    if(!miniature&&d.selection&&(int)page==d.page_selection) {
        cairo_set_source_rgba(cr,.9,.61,.18,.3);
        cairo_rectangle(cr,MIN(d.sx,d.ex),MIN(d.sy,d.ey),fabs(d.ex-d.sx),fabs(d.ey-d.sy));
        cairo_fill(cr);
    }
    return FALSE;
}
static void aller_page(int index) {
    GList *pages=gtk_container_get_children(GTK_CONTAINER(d.pages));
    GtkWidget *page=g_list_nth_data(pages,index);
    if(page) {
        GtkAllocation allocation;
        gtk_widget_get_allocation(page,&allocation);
        GtkAdjustment *a=gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(d.defilement));
        gtk_adjustment_set_value(a,allocation.y);
    }
    g_list_free(pages);
}
static void vignette(GtkButton *b,gpointer donnees) {
    (void)b;
    aller_page(GPOINTER_TO_INT(donnees));
}
static gboolean page_presse(GtkWidget *w,GdkEventButton *e,gpointer donnees) {
    (void)w;
    if(e->button!=1)return FALSE;
    d.page_selection=GPOINTER_TO_INT(donnees);
    d.sx=d.ex=e->x/d.zoom;
    d.sy=d.ey=e->y/d.zoom;
    d.selection=TRUE;
    g_clear_pointer(&d.texte_selection,g_free);
    return TRUE;
}
static gboolean page_mouvement(GtkWidget *w,GdkEventMotion *e,gpointer donnees) {
    if((e->state&GDK_BUTTON1_MASK)&&d.selection&&d.page_selection==GPOINTER_TO_INT(donnees)) {
        d.ex=e->x/d.zoom;
        d.ey=e->y/d.zoom;
        gtk_widget_queue_draw(w);
        return TRUE;
    }
    return FALSE;
}
static void lien_ouvrir(PopplerAction *a) {
    if(!a)return;
    if(a->type==POPPLER_ACTION_URI) {
        const char *uri=a->uri.uri;
        if(uri&&(g_str_has_prefix(uri,"https://")||g_str_has_prefix(uri,"http://")||g_str_has_prefix(uri,"mailto:"))) {
            GError *e=NULL;
            gtk_show_uri_on_window(GTK_WINDOW(d.fenetre),uri,GDK_CURRENT_TIME,&e);
            if(e) {
                rx_erreur(d.fenetre,"L’opération n’a pas pu aboutir.",e->message);
                g_error_free(e);
            }
        }
    }
    else if(a->type==POPPLER_ACTION_GOTO_DEST&&a->goto_dest.dest) {
        PopplerDest *dest=a->goto_dest.dest,*resolu=NULL;
        if(dest->type==POPPLER_DEST_NAMED)resolu=poppler_document_find_dest(d.lecture->pdf,dest->named_dest);
        if(resolu)dest=resolu;
        aller_page(MAX(0,dest->page_num-1));
        if(resolu)poppler_dest_free(resolu);
    }
}
static gboolean page_relache(GtkWidget *w,GdkEventButton *e,gpointer donnees) {
    if(!d.lecture||!d.lecture->pdf)return FALSE;
    int index=GPOINTER_TO_INT(donnees);
    d.ex=e->x/d.zoom;
    d.ey=e->y/d.zoom;
    PopplerPage *page=poppler_document_get_page(d.lecture->pdf,index);
    PopplerRectangle rect= {
        MIN(d.sx,d.ex),MIN(d.sy,d.ey),MAX(d.sx,d.ex),MAX(d.sy,d.ey)
    };
    if(fabs(d.ex-d.sx)>3||fabs(d.ey-d.sy)>3) {
        g_free(d.texte_selection);
        d.texte_selection=poppler_page_get_selected_text(page,POPPLER_SELECTION_GLYPH,&rect);
        gtk_label_set_text(GTK_LABEL(d.etat),"Texte sélectionné · Ctrl+C pour copier");
    }
    else {
        Dimensions dim=g_array_index(d.lecture->dimensions,Dimensions,index);
        double py=dim.hauteur-d.ey;
        GList *liens=poppler_page_get_link_mapping(page);
        for(GList *l=liens;l;l=l->next) {
            PopplerLinkMapping *m=l->data;
            if(d.ex>=m->area.x1&&d.ex<=m->area.x2&&py>=m->area.y1&&py<=m->area.y2) {
                lien_ouvrir(m->action);
                break;
            }
        }
        poppler_page_free_link_mapping(liens);
        GList *champs=poppler_page_get_form_field_mapping(page);
        for(GList *l=champs;l;l=l->next) {
            PopplerFormFieldMapping *m=l->data;
            if(d.ex<m->area.x1||d.ex>m->area.x2||py<m->area.y1||py>m->area.y2||poppler_form_field_is_read_only(m->field))continue;
            PopplerFormFieldType type=poppler_form_field_get_field_type(m->field);
            if(type==POPPLER_FORM_FIELD_TEXT) {
                GtkWidget *dialog=gtk_dialog_new_with_buttons("Remplir le champ",GTK_WINDOW(d.fenetre),GTK_DIALOG_MODAL,"Annuler",GTK_RESPONSE_CANCEL,"Appliquer",GTK_RESPONSE_ACCEPT,NULL),*entry=gtk_entry_new();
                char *texte=poppler_form_field_text_get_text(m->field);
                gtk_entry_set_text(GTK_ENTRY(entry),texte?texte:"");
                g_free(texte);
                gtk_box_pack_start(GTK_BOX(gtk_dialog_get_content_area(GTK_DIALOG(dialog))),entry,FALSE,FALSE,12);
                gtk_widget_show_all(dialog);
                if(gtk_dialog_run(GTK_DIALOG(dialog))==GTK_RESPONSE_ACCEPT) {
                    poppler_form_field_text_set_text(m->field,gtk_entry_get_text(GTK_ENTRY(entry)));
                    d.formulaire_modifie=TRUE;
                }
                gtk_widget_destroy(dialog);
            }
            else if(type==POPPLER_FORM_FIELD_BUTTON) {
                poppler_form_field_button_set_state(m->field,!poppler_form_field_button_get_state(m->field));
                d.formulaire_modifie=TRUE;
            }
            cairo_surface_t *s=cairo_recording_surface_create(CAIRO_CONTENT_COLOR_ALPHA,&(cairo_rectangle_t) {
                0,0,dim.largeur,dim.hauteur
            });
            cairo_t *cr=cairo_create(s);
            cairo_set_source_rgb(cr,1,1,1);
            cairo_paint(cr);
            poppler_page_render_for_printing(page,cr);
            cairo_destroy(cr);
            cairo_surface_destroy(g_ptr_array_index(d.lecture->contenu->pages,index));
            g_ptr_array_index(d.lecture->contenu->pages,index)=s;
            gtk_widget_queue_draw(w);
            break;
        }
        poppler_page_free_form_field_mapping(champs);
    }
    g_object_unref(page);
    return TRUE;
}
static void table_afficher(GtkComboBox *combo,gpointer donnees) {
    (void)donnees;
    if(!d.lecture)return;
    int n=gtk_combo_box_get_active(combo);
    if(n<0||(guint)n>=d.lecture->contenu->feuilles->len)return;
    Feuille *f=g_ptr_array_index(d.lecture->contenu->feuilles,n);
    GList *cols=gtk_tree_view_get_columns(GTK_TREE_VIEW(d.table));
    for(GList *l=cols;l;l=l->next)gtk_tree_view_remove_column(GTK_TREE_VIEW(d.table),l->data);
    g_list_free(cols);
    int nombre=1;
    for(guint r=0;r<f->lignes->len;r++) {
        char **row=g_ptr_array_index(f->lignes,r);
        for(int col=0;row[col];col++)if(*row[col])nombre=MAX(nombre,col+1);
    }
    GType types[256];
    for(int i=0;i<nombre;i++)types[i]=G_TYPE_STRING;
    GtkListStore *model=gtk_list_store_newv(nombre,types);
    for(guint r=0;r<f->lignes->len;r++) {
        GtkTreeIter iter;
        gtk_list_store_append(model,&iter);
        char **row=g_ptr_array_index(f->lignes,r);
        guint cellules=g_strv_length(row);
        for(int col=0;col<nombre;col++)gtk_list_store_set(model,&iter,col,(guint)col<cellules?row[col]:"",-1);
    }
    for(int i=0;i<nombre;i++) {
        char nom[16];
        if(i<26)g_snprintf(nom,sizeof nom,"%c",'A'+i);
        else g_snprintf(nom,sizeof nom,"%c%c",'A'+i/26-1,'A'+i%26);
        GtkCellRenderer *cell=gtk_cell_renderer_text_new();
        GtkTreeViewColumn *col=gtk_tree_view_column_new_with_attributes(nom,cell,"text",i,NULL);
        gtk_tree_view_column_set_resizable(col,TRUE);
        gtk_tree_view_append_column(GTK_TREE_VIEW(d.table),col);
    }
    gtk_tree_view_set_model(GTK_TREE_VIEW(d.table),GTK_TREE_MODEL(model));
    g_object_unref(model);
}
static void pages_afficher(void) {
    GList *enfants=gtk_container_get_children(GTK_CONTAINER(d.pages));
    for(GList *l=enfants;l;l=l->next)gtk_widget_destroy(l->data);
    g_list_free(enfants);
    enfants=gtk_container_get_children(GTK_CONTAINER(d.miniatures));
    for(GList *l=enfants;l;l=l->next)gtk_widget_destroy(l->data);
    g_list_free(enfants);
    if(!d.lecture)return;
    for(guint i=0;i<d.lecture->contenu->pages->len;i++) {
        Dimensions dim=g_array_index(d.lecture->dimensions,Dimensions,i);
        GtkWidget *page=gtk_drawing_area_new();
        gtk_widget_set_size_request(page,ceil(dim.largeur*d.zoom),ceil(dim.hauteur*d.zoom));
        gtk_widget_set_halign(page,GTK_ALIGN_CENTER);
        gtk_box_pack_start(GTK_BOX(d.pages),page,FALSE,FALSE,8);
        g_signal_connect(page,"draw",G_CALLBACK(page_dessiner),GUINT_TO_POINTER(i));
        gtk_widget_add_events(page,GDK_BUTTON_PRESS_MASK|GDK_BUTTON_RELEASE_MASK|GDK_POINTER_MOTION_MASK);
        g_signal_connect(page,"button-press-event",G_CALLBACK(page_presse),GUINT_TO_POINTER(i));
        g_signal_connect(page,"motion-notify-event",G_CALLBACK(page_mouvement),GUINT_TO_POINTER(i));
        g_signal_connect(page,"button-release-event",G_CALLBACK(page_relache),GUINT_TO_POINTER(i));
        GtkWidget *b=gtk_button_new(),*petit=gtk_drawing_area_new();
        gtk_widget_set_size_request(petit,120,dim.hauteur*120/dim.largeur);
        g_object_set_data(G_OBJECT(petit),"miniature",GINT_TO_POINTER(1));
        g_signal_connect(petit,"draw",G_CALLBACK(page_dessiner),GUINT_TO_POINTER(i));
        gtk_container_add(GTK_CONTAINER(b),petit);
        g_signal_connect(b,"clicked",G_CALLBACK(vignette),GUINT_TO_POINTER(i));
        gtk_box_pack_start(GTK_BOX(d.miniatures),b,FALSE,FALSE,4);
    }
    gtk_widget_show_all(d.pages);
    gtk_widget_show_all(d.miniatures);
}
static void charge(GObject *objet,GAsyncResult *r,gpointer donnees) {
    (void)objet;
    (void)donnees;
    GTask *task=G_TASK(r);
    GError *e=NULL;
    Lecture *nouveau=g_task_propagate_pointer(task,&e);
    if(d.ferme) {
        if(nouveau)lecture_liberer(nouveau);
        g_clear_error(&e);
        return;
    }
    d.occupe=FALSE;
    if(!nouveau) {
        rx_erreur(d.fenetre,"L’opération n’a pas pu aboutir.",e->message);
        gtk_label_set_text(GTK_LABEL(d.etat),"Impossible d’ouvrir ce document");
        g_error_free(e);
        return;
    }
    if(d.lecture)lecture_liberer(d.lecture);
    d.lecture=nouveau;
    d.formulaire_modifie=FALSE;
    d.selection=FALSE;
    g_clear_pointer(&d.texte_selection,g_free);
    gtk_combo_box_text_remove_all(GTK_COMBO_BOX_TEXT(d.feuilles));
    for(guint i=0;i<d.lecture->contenu->feuilles->len;i++) {
        Feuille *f=g_ptr_array_index(d.lecture->contenu->feuilles,i);
        gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(d.feuilles),f->nom);
    }
    gtk_combo_box_set_active(GTK_COMBO_BOX(d.feuilles),0);
    gtk_stack_set_visible_child_name(GTK_STACK(d.onglets),d.lecture->contenu->feuilles->len?"table":"pages");
    pages_afficher();
    char *base=g_path_get_basename(d.lecture->chemin);
    gtk_header_bar_set_subtitle(GTK_HEADER_BAR(d.barre),base);
    g_free(base);
    gtk_label_set_text(GTK_LABEL(d.etat),d.lecture->contenu->limite?"Lecture limitée : document trop volumineux. Ouvrez-le avec LibreOffice.":d.lecture->contenu->feuilles->len?"Lecture seule · valeurs enregistrées dans le document · 10 000 lignes et 256 colonnes par feuille":"Ctrl+F : rechercher · Ctrl+C : copier · Ctrl+P : imprimer · F11 : plein écran");
}
static gboolean abandonner_formulaire(void) {
    if(!d.formulaire_modifie)return TRUE;
    GtkWidget *dialog=gtk_message_dialog_new(GTK_WINDOW(d.fenetre),GTK_DIALOG_MODAL,GTK_MESSAGE_QUESTION,GTK_BUTTONS_NONE,"Abandonner les champs du formulaire non enregistrés ?");
    gtk_dialog_add_buttons(GTK_DIALOG(dialog),"Continuer",GTK_RESPONSE_CANCEL,"Abandonner",GTK_RESPONSE_ACCEPT,NULL);
    gboolean ok=gtk_dialog_run(GTK_DIALOG(dialog))==GTK_RESPONSE_ACCEPT;
    gtk_widget_destroy(dialog);
    return ok;
}
static void ouvrir(const char *chemin) {
    if(d.occupe||!abandonner_formulaire())return;
    d.occupe=TRUE;
    gtk_label_set_text(GTK_LABEL(d.etat),"Ouverture du document…");
    Lecture *l=g_new0(Lecture,1);
    l->chemin=g_canonicalize_filename(chemin,NULL);
    l->dimensions=g_array_new(FALSE,FALSE,sizeof(Dimensions));
    l->textes=g_ptr_array_new_with_free_func(g_free);
    GTask *task=g_task_new(NULL,NULL,charge,NULL);
    g_task_set_task_data(task,l,NULL);
    g_task_run_in_thread(task,charger_fil);
    g_object_unref(task);
}
static void rechercher(GtkEntry *entry,gpointer donnees) {
    (void)donnees;
    if(!d.lecture)return;
    const char *q=gtk_entry_get_text(entry);
    g_array_set_size(d.trouves,0);
    if(!*q)return;
    char *requete=g_utf8_casefold(q,-1);
    for(guint i=0;i<d.lecture->textes->len;i++) {
        char *texte=g_utf8_casefold(g_ptr_array_index(d.lecture->textes,i),-1);
        if(strstr(texte,requete)) {
            int page=(int)i;
            g_array_append_val(d.trouves,page);
        }
        g_free(texte);
    }
    g_free(requete);
    d.resultat=0;
    if(d.trouves->len)aller_page(g_array_index(d.trouves,int,0));
    char *message=g_strdup_printf("%u page(s) correspondante(s) · Entrée : rechercher · Suivant : autre résultat",d.trouves->len);
    gtk_label_set_text(GTK_LABEL(d.etat),message);
    g_free(message);
}
static void imprimer_page(GtkPrintOperation *op,GtkPrintContext *ctx,gint page,gpointer donnees) {
    (void)op;
    (void)donnees;
    Dimensions dim=g_array_index(d.lecture->dimensions,Dimensions,page);
    cairo_t *cr=gtk_print_context_get_cairo_context(ctx);
    double zoom=MIN(gtk_print_context_get_width(ctx)/dim.largeur,gtk_print_context_get_height(ctx)/dim.hauteur);
    cairo_scale(cr,zoom,zoom);
    cairo_set_source_surface(cr,g_ptr_array_index(d.lecture->contenu->pages,page),0,0);
    cairo_paint(cr);
}
static void action(GtkWidget *w,gpointer donnees) {
    (void)w;
    const char *op=donnees;
    if(!strcmp(op,"ouvrir")) {
        char *f=rx_choisir(d.fenetre,"Ouvrir un document",FALSE,NULL);
        if(f) {
            ouvrir(f);
            g_free(f);
        }
        return;
    }
    if(!strcmp(op,"plein")) {
        d.plein=!d.plein;
        if(d.plein)gtk_window_fullscreen(GTK_WINDOW(d.fenetre));
        else gtk_window_unfullscreen(GTK_WINDOW(d.fenetre));
        return;
    }
    if(!d.lecture||d.occupe)return;
    if(!strcmp(op,"plus")||!strcmp(op,"moins")) {
        d.zoom=CLAMP(d.zoom*(!strcmp(op,"plus")?1.2:1/1.2),.2,4);
        pages_afficher();
    }
    else if(!strcmp(op,"copier")) {
        const char *s=d.texte_selection?d.texte_selection:d.lecture->contenu->texte;
        if(s)gtk_clipboard_set_text(gtk_clipboard_get(GDK_SELECTION_CLIPBOARD),s,-1);
    }
    else if(!strcmp(op,"suivant")) {
        if(d.trouves->len) {
            d.resultat=(d.resultat+1)%d.trouves->len;
            aller_page(g_array_index(d.trouves,int,d.resultat));
        }
    }
    else if(!strcmp(op,"libreoffice"))rx_lancer(d.fenetre,"libreoffice",d.lecture->chemin);
    else if(!strcmp(op,"pdf")||!strcmp(op,"imprimer")) {
        if(!d.lecture->contenu->pages->len) {
            rx_message(d.fenetre,"L’impression des feuilles de calcul n’est pas disponible. Ouvrez-les avec LibreOffice.");
            return;
        }
        gboolean export=!strcmp(op,"pdf");
        char *dest=export?rx_choisir(d.fenetre,"Exporter en PDF",TRUE,"Document.pdf"):NULL;
        if(export&&!dest)return;
        GtkPrintOperation *print=gtk_print_operation_new();
        gtk_print_operation_set_n_pages(print,d.lecture->contenu->pages->len);
        gtk_print_operation_set_allow_async(print,FALSE);
        g_signal_connect(print,"draw-page",G_CALLBACK(imprimer_page),NULL);
        if(dest)gtk_print_operation_set_export_filename(print,dest);
        GError *e=NULL;
        gtk_print_operation_run(print,export?GTK_PRINT_OPERATION_ACTION_EXPORT:GTK_PRINT_OPERATION_ACTION_PRINT_DIALOG,GTK_WINDOW(d.fenetre),&e);
        if(e) {
            rx_erreur(d.fenetre,"L’opération n’a pas pu aboutir.",e->message);
            g_error_free(e);
        }
        g_object_unref(print);
        g_free(dest);
    }
    else if(!strcmp(op,"formulaire")&&d.lecture->pdf) {
        char *dest=rx_choisir(d.fenetre,"Enregistrer le formulaire",TRUE,"Formulaire.pdf");
        if(dest) {
            char *uri=g_filename_to_uri(dest,NULL,NULL);
            GError *e=NULL;
            if(poppler_document_save(d.lecture->pdf,uri,&e))d.formulaire_modifie=FALSE;
            else {
                rx_erreur(d.fenetre,"L’opération n’a pas pu aboutir.",e->message);
                g_error_free(e);
            }
            g_free(uri);
            g_free(dest);
        }
    }
}
static gboolean touches(GtkWidget *w,GdkEventKey *e,gpointer donnees) {
    (void)w;
    (void)donnees;
    if(e->keyval==GDK_KEY_F11) {
        action(NULL,"plein");
        return TRUE;
    }
    if(e->state&GDK_CONTROL_MASK) {
        if(e->keyval==GDK_KEY_f) {
            gtk_widget_grab_focus(d.recherche);
            return TRUE;
        }
        if(e->keyval==GDK_KEY_o) {
            action(NULL,"ouvrir");
            return TRUE;
        }
        if(e->keyval==GDK_KEY_p) {
            action(NULL,"imprimer");
            return TRUE;
        }
        if(e->keyval==GDK_KEY_c&&!GTK_IS_ENTRY(gtk_window_get_focus(GTK_WINDOW(d.fenetre)))) {
            action(NULL,"copier");
            return TRUE;
        }
        if(e->keyval==GDK_KEY_plus) {
            action(NULL,"plus");
            return TRUE;
        }
        if(e->keyval==GDK_KEY_minus) {
            action(NULL,"moins");
            return TRUE;
        }
    }
    if(e->keyval==GDK_KEY_Escape&&d.plein) {
        action(NULL,"plein");
        return TRUE;
    }
    return FALSE;
}
static gboolean demander_fermeture(GtkWidget *w,GdkEvent *e,gpointer donnees) {
    (void)w;
    (void)e;
    (void)donnees;
    return !abandonner_formulaire();
}
static void fermer(GtkWidget *w,gpointer donnees) {
    (void)w;
    (void)donnees;
    d.ferme=TRUE;
    gtk_main_quit();
}
int main(int argc,char **argv) {
    gtk_init(&argc,&argv);
    rx_style();
    d.zoom=1;
    d.trouves=g_array_new(FALSE,FALSE,sizeof(int));
    d.fenetre=rx_fenetre("Documents",&d.barre);
    GtkWidget *boite=gtk_box_new(GTK_ORIENTATION_VERTICAL,6),*outils=rx_ligne(boite);
    gtk_container_add(GTK_CONTAINER(d.fenetre),boite);
    const char *noms[]= {
        "Ouvrir","−","+","Imprimer","Exporter en PDF","LibreOffice","Enregistrer le formulaire","Plein écran"
    },*ops[]= {
        "ouvrir","moins","plus","imprimer","pdf","libreoffice","formulaire","plein"
    };
    for(guint i=0;i<G_N_ELEMENTS(ops);i++)rx_bouton(outils,noms[i],G_CALLBACK(action),(gpointer)ops[i]);
    d.recherche=gtk_search_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(d.recherche),"Rechercher dans le document");
    gtk_box_pack_start(GTK_BOX(boite),d.recherche,FALSE,FALSE,0);
    g_signal_connect(d.recherche,"activate",G_CALLBACK(rechercher),NULL);
    rx_bouton(outils,"Suivant",G_CALLBACK(action),"suivant");
    d.onglets=gtk_stack_new();
    gtk_box_pack_start(GTK_BOX(boite),d.onglets,TRUE,TRUE,0);
    GtkWidget *lecture=gtk_box_new(GTK_ORIENTATION_HORIZONTAL,8);
    d.miniatures=gtk_box_new(GTK_ORIENTATION_VERTICAL,4);
    GtkWidget *mini=rx_defiler(d.miniatures);
    gtk_widget_set_size_request(mini,155,-1);
    gtk_box_pack_start(GTK_BOX(lecture),mini,FALSE,FALSE,0);
    d.pages=gtk_box_new(GTK_ORIENTATION_VERTICAL,8);
    d.defilement=rx_defiler(d.pages);
    gtk_box_pack_start(GTK_BOX(lecture),d.defilement,TRUE,TRUE,0);
    gtk_stack_add_named(GTK_STACK(d.onglets),lecture,"pages");
    GtkWidget *table=gtk_box_new(GTK_ORIENTATION_VERTICAL,4);
    d.feuilles=gtk_combo_box_text_new();
    gtk_box_pack_start(GTK_BOX(table),d.feuilles,FALSE,FALSE,0);
    g_signal_connect(d.feuilles,"changed",G_CALLBACK(table_afficher),NULL);
    d.table=gtk_tree_view_new();
    gtk_tree_view_set_grid_lines(GTK_TREE_VIEW(d.table),GTK_TREE_VIEW_GRID_LINES_BOTH);
    gtk_box_pack_start(GTK_BOX(table),rx_defiler(d.table),TRUE,TRUE,0);
    gtk_stack_add_named(GTK_STACK(d.onglets),table,"table");
    d.etat=gtk_label_new("Ouvrez un document ou déposez-le ici");
    gtk_label_set_ellipsize(GTK_LABEL(d.etat),PANGO_ELLIPSIZE_END);
    gtk_box_pack_start(GTK_BOX(boite),d.etat,FALSE,FALSE,8);
    rx_accepter_depot(d.fenetre,ouvrir);
    g_signal_connect(d.fenetre,"delete-event",G_CALLBACK(demander_fermeture),NULL);
    g_signal_connect(d.fenetre,"destroy",G_CALLBACK(fermer),NULL);
    g_signal_connect(d.fenetre,"key-press-event",G_CALLBACK(touches),NULL);
    gtk_widget_show_all(d.fenetre);
    if(argc>1)ouvrir(argv[1]);
    gtk_main();
    /* La tâche de lecture possède ses données jusqu’à sa fin. */if(d.lecture)lecture_liberer(d.lecture);
    g_array_unref(d.trouves);
    g_free(d.texte_selection);
    return 0;
}
