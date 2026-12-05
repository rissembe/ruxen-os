/* Petits outils partagés des applications natives. */
#ifndef RUXEN_PHOTOS_COMMON_H
#define RUXEN_PHOTOS_COMMON_H
#include <gtk/gtk.h>
#include <gio/gio.h>
#include <glib/gstdio.h>
#include <math.h>
#include <string.h>
#include "ruxen-windowing.h"
static inline void rx_message(GtkWidget *parent,const char *texte) {
    GtkWidget *d=gtk_message_dialog_new(GTK_WINDOW(parent),GTK_DIALOG_DESTROY_WITH_PARENT,GTK_MESSAGE_INFO,GTK_BUTTONS_CLOSE,"%s",texte);
    g_signal_connect_swapped(d,"response",G_CALLBACK(gtk_widget_destroy),d);
    gtk_widget_show(d);
}
static inline void rx_erreur(GtkWidget *parent,const char *titre,const char *details) {
    GtkWidget *dialog=gtk_message_dialog_new(GTK_WINDOW(parent),GTK_DIALOG_DESTROY_WITH_PARENT,GTK_MESSAGE_ERROR,GTK_BUTTONS_CLOSE,"%s",titre);
    GtkWidget *volet=gtk_expander_new("Détails"),*texte=gtk_label_new(details?details:"");
    gtk_label_set_line_wrap(GTK_LABEL(texte),TRUE);
    gtk_label_set_selectable(GTK_LABEL(texte),TRUE);
    gtk_label_set_max_width_chars(GTK_LABEL(texte),80);
    gtk_container_add(GTK_CONTAINER(volet),texte);
    gtk_box_pack_start(GTK_BOX(gtk_message_dialog_get_message_area(GTK_MESSAGE_DIALOG(dialog))),volet,FALSE,FALSE,0);
    gtk_widget_show_all(volet);
    g_signal_connect_swapped(dialog,"response",G_CALLBACK(gtk_widget_destroy),dialog);
    gtk_widget_show(dialog);
}
static inline GtkWidget *rx_bouton(GtkWidget *boite,const char *titre,GCallback rappel,gpointer donnees) {
    GtkWidget *b=gtk_button_new_with_label(titre);
    gtk_box_pack_start(GTK_BOX(boite),b,FALSE,FALSE,0);
    if(rappel)g_signal_connect(b,"clicked",rappel,donnees);
    return b;
}
static inline GtkWidget *rx_defiler(GtkWidget *contenu) {
    GtkWidget *s=gtk_scrolled_window_new(NULL,NULL);
    gtk_container_add(GTK_CONTAINER(s),contenu);
    return s;
}
/* Les barres restent accessibles sur un écran de 800 pixels de large. */
static inline GtkWidget *rx_ligne(GtkWidget *parent) {
    GtkWidget *ligne=gtk_box_new(GTK_ORIENTATION_HORIZONTAL,4),*scroll=rx_defiler(ligne);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll),GTK_POLICY_AUTOMATIC,GTK_POLICY_NEVER);
    gtk_scrolled_window_set_propagate_natural_height(GTK_SCROLLED_WINDOW(scroll),TRUE);
    gtk_widget_set_size_request(scroll,120,48);
    gtk_box_pack_start(GTK_BOX(parent),scroll,FALSE,FALSE,0);
    return ligne;
}
static inline GtkWidget *rx_fenetre(const char *titre,GtkWidget **barre) {
    GtkWidget *w=gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_window_set_title(GTK_WINDOW(w),titre);
    gtk_window_set_default_size(GTK_WINDOW(w),1080,740);
    *barre=gtk_header_bar_new();
    gtk_header_bar_set_title(GTK_HEADER_BAR(*barre),titre);
    gtk_header_bar_set_show_close_button(GTK_HEADER_BAR(*barre),TRUE);
    gtk_window_set_titlebar(GTK_WINDOW(w),*barre);
    rx_window_setup(GTK_WINDOW(w),GTK_HEADER_BAR(*barre),1080,740);
    return w;
}
static inline void rx_style(void) {
    /* Les couleurs de surface viennent du thème : le mode sombre reste lisible. */
    GtkCssProvider *css=gtk_css_provider_new();
    gtk_css_provider_load_from_data(css,"button,entry,combobox {border-radius:12px;} .rx-wbutton {border:0;box-shadow:none;background:transparent;min-width:28px;min-height:28px;padding:2px;border-radius:4px;} .rx-close:hover {background:#d84949;color:white;} scale highlight, progressbar progress {background:#e39b2d;} .ruxen-outils {padding:8px;} .ruxen-page {background:white;color:#14161f;} window {font-family:Manrope;}",-1,NULL);
    gtk_style_context_add_provider_for_screen(gdk_screen_get_default(),GTK_STYLE_PROVIDER(css),GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
    g_object_unref(css);
}
static inline char *rx_choisir(GtkWidget *w,const char *titre,gboolean sauver,const char *nom) {
    GtkWidget *d=gtk_file_chooser_dialog_new(titre,GTK_WINDOW(w),sauver?GTK_FILE_CHOOSER_ACTION_SAVE:GTK_FILE_CHOOSER_ACTION_OPEN,"Annuler",GTK_RESPONSE_CANCEL,sauver?"Enregistrer":"Ouvrir",GTK_RESPONSE_ACCEPT,NULL);
    if(sauver) {
        gtk_file_chooser_set_do_overwrite_confirmation(GTK_FILE_CHOOSER(d),TRUE);
        if(nom)gtk_file_chooser_set_current_name(GTK_FILE_CHOOSER(d),nom);
    }
    char *p=NULL;
    if(gtk_dialog_run(GTK_DIALOG(d))==GTK_RESPONSE_ACCEPT)p=gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(d));
    gtk_widget_destroy(d);
    return p;
}
static inline void rx_lancer(GtkWidget *w,const char *programme,const char *argument) {
    const char *args[]= {
        programme,argument,NULL
    };
    GError *e=NULL;
    GSubprocess *p=g_subprocess_newv(args,G_SUBPROCESS_FLAGS_NONE,&e);
    if(p)g_object_unref(p);
    if(e) {
        rx_erreur(w,"Cette application n’est pas disponible.",e->message);
        g_error_free(e);
    }
}
typedef void (*RxOuvrir)(const char *);
static inline void rx_depot(GtkWidget *w,GdkDragContext *ctx,gint x,gint y,GtkSelectionData *d,guint cible,guint temps,gpointer rappel) {
    (void)w;
    (void)x;
    (void)y;
    (void)cible;
    char **uris=gtk_selection_data_get_uris(d);
    gboolean ok=FALSE;
    if(uris&&uris[0]) {
        char *p=g_filename_from_uri(uris[0],NULL,NULL);
        if(p) {
            ((RxOuvrir)rappel)(p);
            g_free(p);
            ok=TRUE;
        }
    }
    g_strfreev(uris);
    gtk_drag_finish(ctx,ok,FALSE,temps);
}
static inline void rx_accepter_depot(GtkWidget *w,RxOuvrir rappel) {
    GtkTargetEntry cibles[]= {
        {
            "text/uri-list",0,0
        }
    };
    gtk_drag_dest_set(w,GTK_DEST_DEFAULT_ALL,cibles,1,GDK_ACTION_COPY);
    g_signal_connect(w,"drag-data-received",G_CALLBACK(rx_depot),rappel);
}
static inline GtkWidget *rx_nombre(GtkWidget *boite,const char *titre,double min,double max,double pas,double valeur) {
    gtk_box_pack_start(GTK_BOX(boite),gtk_label_new(titre),FALSE,FALSE,0);
    GtkWidget *s=gtk_spin_button_new_with_range(min,max,pas);
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(s),valeur);
    gtk_box_pack_start(GTK_BOX(boite),s,FALSE,FALSE,0);
    return s;
}
#endif
