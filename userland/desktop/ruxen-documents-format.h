/* Lecture bornée des archives bureautiques ; aucune extraction sur disque. */
#ifndef RUXEN_DOCUMENTS_FORMAT_H
#define RUXEN_DOCUMENTS_FORMAT_H
#include "ruxen-photos-common.h"
#include "ruxen-documents-archive.h"
#include <pango/pangocairo.h>
typedef struct {
    char *texte;
    GdkPixbuf *image;
    gboolean saut;
}
Bloc;
typedef struct {
    char *nom;
    GPtrArray *lignes;
}
Feuille;
typedef struct {
    GPtrArray *blocs,*feuilles,*pages,*textes_pages;
    guint cellules;
    gsize octets_cellules;
    gboolean limite;
    char *texte;
}
Contenu;
static void bloc_liberer(gpointer v) {
    Bloc *b=v;
    g_free(b->texte);
    g_clear_object(&b->image);
    g_free(b);
}
static void feuille_liberer(gpointer v) {
    Feuille *f=v;
    g_free(f->nom);
    g_ptr_array_unref(f->lignes);
    g_free(f);
}
static void contenu_liberer(gpointer v) {
    Contenu *c=v;
    g_ptr_array_unref(c->blocs);
    g_ptr_array_unref(c->feuilles);
    g_ptr_array_unref(c->pages);
    if(c->textes_pages)g_ptr_array_unref(c->textes_pages);
    g_free(c->texte);
    g_free(c);
}
static void ajouter_bloc(Contenu *c,const char *markup) {
    Bloc *b=g_new0(Bloc,1);
    b->texte=g_strdup(markup);
    g_ptr_array_add(c->blocs,b);
}
static void ajouter_image(Contenu *c,GHashTable *zip,const char *nom) {
    GBytes *octets=g_hash_table_lookup(zip,nom);
    if(!octets)return;
    gsize n;
    const guchar *s=g_bytes_get_data(octets,&n);
    GdkPixbufLoader *l=gdk_pixbuf_loader_new();
    if(gdk_pixbuf_loader_write(l,s,n,NULL)&&gdk_pixbuf_loader_close(l,NULL)) {
        GdkPixbuf *p=gdk_pixbuf_loader_get_pixbuf(l);
        if(p) {
            Bloc *b=g_new0(Bloc,1);
            b->image=g_object_ref(p);
            g_ptr_array_add(c->blocs,b);
        }
    }
    g_object_unref(l);
}
static void texte_xml(xmlNode *n,GString *texte) {
    for(;n;n=n->next) {
        if(n->type==XML_TEXT_NODE) {
            char *s=g_markup_escape_text((char*)n->content,-1);
            g_string_append(texte,s);
            g_free(s);
        }
        else if(noeud(n,"tab"))g_string_append_c(texte,'\t');
        else if(noeud(n,"line-break")||noeud(n,"br"))g_string_append_c(texte,'\n');
        else texte_xml(n->children,texte);
    }
}
static GHashTable *relations(GHashTable *zip) {
    GHashTable *r=g_hash_table_new_full(g_str_hash,g_str_equal,g_free,g_free);
    xmlDoc *d=xml_lire(zip,"word/_rels/document.xml.rels");
    if(d) {
        for(xmlNode *n=xmlDocGetRootElement(d)->children;n;n=n->next) {
            char *id=attribut(n,"Id"),*cible=attribut(n,"Target"),*mode=attribut(n,"TargetMode");
            if(id&&cible&&g_strcmp0(mode,"External")) {
                char *chemin=g_canonicalize_filename(cible,"/word");
                g_hash_table_replace(r,id,g_strdup(chemin+1));
                g_free(chemin);
            }
            else g_free(id);
            g_free(cible);
            g_free(mode);
        }
        xmlFreeDoc(d);
    }
    return r;
}
static void word_paragraphe(Contenu *c,GHashTable *zip,GHashTable *rels,xmlNode *n) {
    GString *texte=g_string_new("");
    xmlNode *proprietes=NULL;
    for(xmlNode *a=n->children;a;a=a->next)if(noeud(a,"pPr"))proprietes=a;
    xmlNode *style=trouver(proprietes?proprietes->children:NULL,"pStyle");
    char *val=attribut(style,"val");
    gboolean titre=val&&(g_str_has_prefix(val,"Heading")||g_str_has_prefix(val,"Titre"));
    if(titre)g_string_append(texte,"<span size='large' weight='bold'>");
    if(trouver(proprietes?proprietes->children:NULL,"numPr"))g_string_append(texte,"• ");
    for(xmlNode *a=n->children;a;a=a->next) {
        if(noeud(a,"pPr"))continue;
        xmlNode *r=a;
        if(noeud(a,"hyperlink"))r=a->children;
        for(;r;r=noeud(a,"hyperlink")?r->next:NULL) {
            if(!noeud(r,"r"))continue;
            xmlNode *pr=trouver(r->children,"rPr");
            gboolean gras=enfant(pr,"b"),italique=enfant(pr,"i"),souligne=enfant(pr,"u");
            if(gras)g_string_append(texte,"<b>");
            if(italique)g_string_append(texte,"<i>");
            if(souligne)g_string_append(texte,"<u>");
            for(xmlNode *x=r->children;x;x=x->next) {
                if(noeud(x,"t"))texte_xml(x->children,texte);
                else if(noeud(x,"tab"))g_string_append_c(texte,'\t');
                else if(noeud(x,"br")) {
                    char *type=attribut(x,"type");
                    if(!g_strcmp0(type,"page")) {
                        Bloc *b=g_new0(Bloc,1);
                        b->saut=TRUE;
                        g_ptr_array_add(c->blocs,b);
                    }
                    else g_string_append_c(texte,'\n');
                    g_free(type);
                }
                else if(noeud(x,"drawing")||noeud(x,"pict")) {
                    xmlNode *img=trouver(x->children,"blip");
                    if(!img)img=trouver(x->children,"imagedata");
                    char *id=attribut(img,"embed");
                    if(!id)id=attribut(img,"id");
                    const char *chemin=id?g_hash_table_lookup(rels,id):NULL;
                    if(chemin)ajouter_image(c,zip,chemin);
                    g_free(id);
                }
            }
            if(souligne)g_string_append(texte,"</u>");
            if(italique)g_string_append(texte,"</i>");
            if(gras)g_string_append(texte,"</b>");
        }
    }
    if(titre)g_string_append(texte,"</span>");
    ajouter_bloc(c,texte->str);
    g_string_free(texte,TRUE);
    g_free(val);
}
static void word_lire(Contenu *c,GHashTable *zip,xmlNode *n,GHashTable *rels) {
    for(;n;n=n->next) {
        if(noeud(n,"p"))word_paragraphe(c,zip,rels,n);
        else if(noeud(n,"tr")) {
            GString *s=g_string_new("");
            for(xmlNode *cell=n->children;cell;cell=cell->next)if(noeud(cell,"tc")) {
                if(s->len)g_string_append(s,"  │  ");
                texte_xml(cell->children,s);
            }
            ajouter_bloc(c,s->str);
            g_string_free(s,TRUE);
        }
        else word_lire(c,zip,n->children,rels);
    }
}
static void odf_texte(xmlNode *n,GString *s,GHashTable *styles) {
    for(;n;n=n->next) {
        if(n->type==XML_TEXT_NODE) {
            char *v=g_markup_escape_text((char*)n->content,-1);
            g_string_append(s,v);
            g_free(v);
        }
        else {
            char *nom=attribut(n,"style-name");
            const char *style=nom?g_hash_table_lookup(styles,nom):NULL;
            if(style)g_string_append(s,style);
            if(noeud(n,"s"))g_string_append_c(s,' ');
            else if(noeud(n,"tab"))g_string_append_c(s,'\t');
            else if(noeud(n,"line-break"))g_string_append_c(s,'\n');
            else odf_texte(n->children,s,styles);
            if(style)g_string_append(s,"</span>");
            g_free(nom);
        }
    }
}
static void odf_styles(xmlNode *n,GHashTable *styles) {
    for(;n;n=n->next) {
        if(noeud(n,"style")) {
            char *nom=attribut(n,"name");
            xmlNode *tp=trouver(n->children,"text-properties");
            char *gras=attribut(tp,"font-weight"),*it=attribut(tp,"font-style"),*u=attribut(tp,"text-underline-style");
            GString *m=g_string_new("<span");
            if(!g_strcmp0(gras,"bold"))g_string_append(m," weight='bold'");
            if(!g_strcmp0(it,"italic"))g_string_append(m," style='italic'");
            if(u&&strcmp(u,"none"))g_string_append(m," underline='single'");
            g_string_append_c(m,'>');
            if(nom)g_hash_table_replace(styles,nom,g_string_free(m,FALSE));
            else g_string_free(m,TRUE);
            g_free(gras);
            g_free(it);
            g_free(u);
        }
        odf_styles(n->children,styles);
    }
}
static void odf_lire(Contenu *c,GHashTable *zip,xmlNode *n,GHashTable *styles) {
    for(;n;n=n->next) {
        if(noeud(n,"p")||noeud(n,"h")) {
            GString *s=g_string_new(noeud(n,"h")?"<span size='large' weight='bold'>":"");
            if(noeud(n->parent,"list-item"))g_string_append(s,"• ");
            odf_texte(n->children,s,styles);
            if(noeud(n,"h"))g_string_append(s,"</span>");
            ajouter_bloc(c,s->str);
            g_string_free(s,TRUE);
            xmlNode *img=trouver(n->children,"image");
            char *href=attribut(img,"href");
            if(href)ajouter_image(c,zip,href);
            g_free(href);
        }
        else if(noeud(n,"table-row")) {
            GString *s=g_string_new("");
            for(xmlNode *cell=n->children;cell;cell=cell->next)if(noeud(cell,"table-cell")) {
                if(s->len)g_string_append(s,"  │  ");
                odf_texte(cell->children,s,styles);
            }
            ajouter_bloc(c,s->str);
            g_string_free(s,TRUE);
        }
        else odf_lire(c,zip,n->children,styles);
    }
}
static int colonne_excel(const char *r) {
    int col=0;
    for(;r&&g_ascii_isalpha(*r);r++)col=col*26+(g_ascii_toupper(*r)-'A'+1);
    return CLAMP(col-1,0,255);
}
/* Réduire les lignes creuses et borner aussi l'expansion des répétitions ODS. */
static char **ligne_reduire(char **ligne) {
    int fin=255;
    while(fin>0&&(!ligne[fin]||!*ligne[fin])) {
        g_free(ligne[fin]);
        ligne[fin--]=NULL;
    }
    for(int col=0;col<=fin;col++)if(!ligne[col])ligne[col]=g_strdup("");
    ligne[fin+1]=NULL;
    return g_renew(char*,ligne,fin+2);
}
static gboolean ligne_ajouter(Contenu *c,Feuille *f,char **ligne) {
    guint nombre=g_strv_length(ligne);
    gsize octets=0;
    for(guint i=0;i<nombre;i++)octets+=strlen(ligne[i]);
    if(c->cellules+nombre>500000||c->octets_cellules+octets>64*1024*1024) {
        c->limite=TRUE;
        g_strfreev(ligne);
        return FALSE;
    }
    c->cellules+=nombre;
    c->octets_cellules+=octets;
    g_ptr_array_add(f->lignes,ligne);
    return TRUE;
}
static void xlsx_feuille(Contenu *c,GHashTable *zip,const char *chemin,const char *nom,GPtrArray *chaines) {
    xmlDoc *d=xml_lire(zip,chemin);
    if(!d)return;
    if(c->feuilles->len>=32) {
        xmlFreeDoc(d);
        return;
    }
    Feuille *f=g_new0(Feuille,1);
    f->nom=g_strdup(nom);
    f->lignes=g_ptr_array_new_with_free_func((GDestroyNotify)g_strfreev);
    xmlNode *data=trouver(xmlDocGetRootElement(d),"sheetData");
    for(xmlNode *row=data?data->children:NULL;row&&f->lignes->len<10000&&c->feuilles->len<32;row=row->next) {
        if(!noeud(row,"row"))continue;
        char **ligne=g_new0(char*,257);
        int col=0;
        for(xmlNode *cell=row->children;cell;cell=cell->next) {
            if(!noeud(cell,"c"))continue;
            char *ref=attribut(cell,"r"),*type=attribut(cell,"t");
            if(ref)col=colonne_excel(ref);
            xmlNode *v=trouver(cell->children,!g_strcmp0(type,"inlineStr")?"is":"v");
            xmlChar *brut=v?xmlNodeGetContent(v):NULL;
            const char *s=brut?(char*)brut:"";
            if(!g_strcmp0(type,"s")) {
                guint index=(guint)g_ascii_strtoull(s,NULL,10);
                s=index<chaines->len?g_ptr_array_index(chaines,index):"";
            }
            if(col<256) {
                g_free(ligne[col]);
                ligne[col++]=g_strdup(s);
            }
            xmlFree(brut);
            g_free(ref);
            g_free(type);
        }
        ligne=ligne_reduire(ligne);
        if(!ligne_ajouter(c,f,ligne))break;
    }
    xmlFreeDoc(d);
    g_ptr_array_add(c->feuilles,f);
}
static void ods_feuilles(Contenu *c,xmlNode *n) {
    for(;n;n=n->next) {
        if(noeud(n,"table")&&c->feuilles->len<32) {
            Feuille *f=g_new0(Feuille,1);
            f->nom=attribut(n,"name");
            if(!f->nom)f->nom=g_strdup("Feuille");
            f->lignes=g_ptr_array_new_with_free_func((GDestroyNotify)g_strfreev);
            for(xmlNode *row=n->children;row&&f->lignes->len<10000&&c->feuilles->len<32;row=row->next)if(noeud(row,"table-row")) {
                char **ligne=g_new0(char*,257);
                int col=0;
                for(xmlNode *cell=row->children;cell&&col<256;cell=cell->next) {
                    if(!noeud(cell,"table-cell")&&!noeud(cell,"covered-table-cell"))continue;
                    char *rep=attribut(cell,"number-columns-repeated");
                    int repetitions=rep?CLAMP(g_ascii_strtoll(rep,NULL,10),1,256):1;
                    g_free(rep);
                    xmlChar *v=xmlNodeGetContent(cell);
                    for(int k=0;k<repetitions&&col<256;k++) {
                        g_free(ligne[col]);
                        ligne[col++]=g_strdup(v?(char*)v:"");
                    }
                    xmlFree(v);
                }
                char *rep=attribut(row,"number-rows-repeated");
                int repetitions=rep?CLAMP(g_ascii_strtoll(rep,NULL,10),1,10000):1;
                g_free(rep);
                ligne=ligne_reduire(ligne);
                if(!ligne_ajouter(c,f,ligne))break;
                for(int k=1;k<repetitions&&f->lignes->len<10000&&c->feuilles->len<32;k++)if(!ligne_ajouter(c,f,g_strdupv(ligne)))break;
            }
            g_ptr_array_add(c->feuilles,f);
        }
        else ods_feuilles(c,n->children);
    }
}
static char *rtf_texte(const char *src) {
    GString *s=g_string_new("");
    int ignorer=0,profondeur=0;
    for(const char *p=src;*p;p++) {
        if(*p=='{') {
            profondeur++;
            continue;
        }
        if(*p=='}') {
            if(ignorer==profondeur)ignorer=0;
            profondeur--;
            continue;
        }
        if(*p=='\\') {
            p++;
            if(!*p)break;
            if(*p=='\\'||*p=='{'||*p=='}') {
                if(!ignorer)g_string_append_c(s,*p);
                continue;
            }
            if(*p=='*') {
                ignorer=profondeur;
                continue;
            }
            if(*p=='\''&&p[1]&&p[2]) {
                char hex[3]= {
                    p[1],p[2],0
                };
                guchar b=(guchar)strtoul(hex,NULL,16);
                char octets[2]= {
                    (char)b,0
                };
                char *u=g_convert(octets,1,"UTF-8","WINDOWS-1252",NULL,NULL,NULL);
                if(u&&!ignorer)g_string_append(s,u);
                g_free(u);
                p+=2;
                continue;
            }
            const char *debut=p;
            while(g_ascii_isalpha(*p))p++;
            char *mot=g_strndup(debut,p-debut);
            if(!strcmp(mot,"fonttbl")||!strcmp(mot,"colortbl")||!strcmp(mot,"stylesheet")||!strcmp(mot,"pict")||!strcmp(mot,"info"))ignorer=profondeur;
            gboolean negatif=*p=='-';
            if(negatif)p++;
            int valeur=0;
            while(g_ascii_isdigit(*p)) {
                valeur=MIN(65535,valeur*10+(*p-'0'));
                p++;
            }
            if(!ignorer) {
                if(!strcmp(mot,"par")||!strcmp(mot,"line"))g_string_append_c(s,'\n');
                else if(!strcmp(mot,"tab"))g_string_append_c(s,'\t');
                else if(!strcmp(mot,"u")) {
                    gunichar u=(gunichar)(guint16)(negatif?-valeur:valeur);
                    if(g_unichar_validate(u))g_string_append_unichar(s,u);
                    if(*p=='?')p++;
                }
            }
            g_free(mot);
            if(*p!=' ')p--;
            continue;
        }
        if(!ignorer&&*p!='\r'&&*p!='\n')g_string_append_c(s,*p);
    }
    return g_string_free(s,FALSE);
}
static void pages_rendre(Contenu *c) {
    c->textes_pages=g_ptr_array_new_with_free_func(g_free);
    cairo_surface_t *surface=NULL;
    cairo_t *cr=NULL;
    double y=60;
    GString *texte=g_string_new("");
    for(guint i=0;i<c->blocs->len;i++) {
        Bloc *b=g_ptr_array_index(c->blocs,i);
        if(b->saut) {
            y=10000;
            continue;
        }
        PangoLayout *layout=NULL;
        double hauteur=0,largeur=0;
        if(b->texte) {
            if(!cr) {
                surface=cairo_recording_surface_create(CAIRO_CONTENT_COLOR_ALPHA,&(cairo_rectangle_t) {
                    0,0,595,842
                });
                g_ptr_array_add(c->pages,surface);
                g_ptr_array_add(c->textes_pages,g_strdup(""));
                cr=cairo_create(surface);
                cairo_set_source_rgb(cr,1,1,1);
                cairo_paint(cr);
                cairo_set_source_rgb(cr,.08,.09,.12);
                y=60;
            }
            layout=pango_cairo_create_layout(cr);
            pango_layout_set_width(layout,475*PANGO_SCALE);
            pango_layout_set_wrap(layout,PANGO_WRAP_WORD_CHAR);
            PangoFontDescription *font=pango_font_description_from_string("Sans 11");
            pango_layout_set_font_description(layout,font);
            pango_font_description_free(font);
            pango_layout_set_markup(layout,b->texte,-1);
            int w,h;
            pango_layout_get_pixel_size(layout,&w,&h);
            hauteur=h;
            g_string_append(texte,pango_layout_get_text(layout));
            g_string_append_c(texte,'\n');
        }
        else if(b->image) {
            largeur=MIN(475,gdk_pixbuf_get_width(b->image));
            hauteur=MIN(600,gdk_pixbuf_get_height(b->image)*largeur/gdk_pixbuf_get_width(b->image));
        }
        if(!cr||y>=782||(!layout&&y+hauteur>782)) {
            if(cr)cairo_destroy(cr);
            surface=cairo_recording_surface_create(CAIRO_CONTENT_COLOR_ALPHA,&(cairo_rectangle_t) {
                0,0,595,842
            });
            g_ptr_array_add(c->pages,surface);
            g_ptr_array_add(c->textes_pages,g_strdup(""));
            cr=cairo_create(surface);
            cairo_set_source_rgb(cr,1,1,1);
            cairo_paint(cr);
            cairo_set_source_rgb(cr,.08,.09,.12);
            y=60;
        }
        if(layout) {
            /* Découpe par ligne pour les paragraphes dépassant une page. */PangoLayoutIter *it=pango_layout_get_iter(layout);
            do {
                PangoRectangle rect;
                pango_layout_iter_get_line_extents(it,NULL,&rect);
                double ligne_h=rect.height/(double)PANGO_SCALE;
                if(y+ligne_h>782) {
                    cairo_destroy(cr);
                    surface=cairo_recording_surface_create(CAIRO_CONTENT_COLOR_ALPHA,&(cairo_rectangle_t) {
                        0,0,595,842
                    });
                    g_ptr_array_add(c->pages,surface);
                    g_ptr_array_add(c->textes_pages,g_strdup(""));
                    cr=cairo_create(surface);
                    cairo_set_source_rgb(cr,1,1,1);
                    cairo_paint(cr);
                    cairo_set_source_rgb(cr,.08,.09,.12);
                    y=60;
                }
                PangoLayoutLine *ligne=pango_layout_iter_get_line_readonly(it);
                const char *brut=pango_layout_get_text(layout);
                int debut=pango_layout_line_get_start_index(ligne),longueur=pango_layout_line_get_length(ligne);
                guint index=c->textes_pages->len-1;
                char *avant=g_ptr_array_index(c->textes_pages,index);
                g_ptr_array_index(c->textes_pages,index)=g_strdup_printf("%s%.*s\n",avant,longueur,brut+debut);
                g_free(avant);
                cairo_move_to(cr,60,y+(pango_layout_iter_get_baseline(it)-rect.y)/(double)PANGO_SCALE);
                pango_cairo_show_layout_line(cr,ligne);
                y+=ligne_h;
            }
            while(pango_layout_iter_next_line(it));
            pango_layout_iter_free(it);
            g_object_unref(layout);
        }
        else if(b->image) {
            cairo_save(cr);
            cairo_translate(cr,60,y);
            cairo_scale(cr,largeur/gdk_pixbuf_get_width(b->image),hauteur/gdk_pixbuf_get_height(b->image));
            gdk_cairo_set_source_pixbuf(cr,b->image,0,0);
            cairo_paint(cr);
            cairo_restore(cr);
            y+=hauteur;
        }
        y+=8;
    }
    if(cr)cairo_destroy(cr);
    c->texte=g_string_free(texte,FALSE);
}
static Contenu *document_lire(const char *chemin,GError **e) {
    Contenu *c=g_new0(Contenu,1);
    c->blocs=g_ptr_array_new_with_free_func(bloc_liberer);
    c->feuilles=g_ptr_array_new_with_free_func(feuille_liberer);
    c->pages=g_ptr_array_new_with_free_func((GDestroyNotify)cairo_surface_destroy);
    char *min=g_ascii_strdown(chemin,-1);
    gboolean zip=g_str_has_suffix(min,".docx")||g_str_has_suffix(min,".odt")||g_str_has_suffix(min,".xlsx")||g_str_has_suffix(min,".ods");
    if(zip) {
        GHashTable *archive=archive_lire(chemin,e);
        if(!archive)goto fin;
        const char *principal=g_str_has_suffix(min,".docx")?"word/document.xml":g_str_has_suffix(min,".xlsx")?"xl/workbook.xml":"content.xml";
        xmlDoc *d=xml_lire(archive,principal);
        if(!d) {
            g_set_error_literal(e,G_IO_ERROR,G_IO_ERROR_INVALID_DATA,"Le contenu de ce document est absent ou invalide.");
            g_hash_table_unref(archive);
            goto fin;
        }
        xmlNode *racine=xmlDocGetRootElement(d);
        if(g_str_has_suffix(min,".docx")) {
            GHashTable *r=relations(archive);
            word_lire(c,archive,racine,r);
            g_hash_table_unref(r);
        }
        else if(g_str_has_suffix(min,".odt")) {
            GHashTable *styles=g_hash_table_new_full(g_str_hash,g_str_equal,g_free,g_free);
            xmlDoc *sd=xml_lire(archive,"styles.xml");
            if(sd) {
                odf_styles(xmlDocGetRootElement(sd),styles);
                xmlFreeDoc(sd);
            }
            odf_styles(racine,styles);
            odf_lire(c,archive,racine,styles);
            g_hash_table_unref(styles);
        }
        else if(g_str_has_suffix(min,".ods"))ods_feuilles(c,racine);
        else {
            GPtrArray *chaines=g_ptr_array_new_with_free_func(g_free);
            xmlDoc *shared=xml_lire(archive,"xl/sharedStrings.xml");
            if(shared) {
                for(xmlNode *n=xmlDocGetRootElement(shared)->children;n;n=n->next)if(noeud(n,"si")) {
                    xmlChar *s=xmlNodeGetContent(n);
                    g_ptr_array_add(chaines,g_strdup((char*)s));
                    xmlFree(s);
                }
                xmlFreeDoc(shared);
            }
            xmlDoc *rel=xml_lire(archive,"xl/_rels/workbook.xml.rels");
            GHashTable *r=g_hash_table_new_full(g_str_hash,g_str_equal,g_free,g_free);
            if(rel) {
                for(xmlNode *n=xmlDocGetRootElement(rel)->children;n;n=n->next) {
                    char *id=attribut(n,"Id"),*target=attribut(n,"Target");
                    if(id&&target) {
                        char *v=g_canonicalize_filename(target,"/xl");
                        g_hash_table_replace(r,id,g_strdup(v+1));
                        g_free(v);
                    }
                    else g_free(id);
                    g_free(target);
                }
                xmlFreeDoc(rel);
            }
            xmlNode *sheets=trouver(racine,"sheets");
            for(xmlNode *n=sheets?sheets->children:NULL;n;n=n->next) {
                char *id=attribut(n,"id"),*nom=attribut(n,"name");
                const char *target=id?g_hash_table_lookup(r,id):NULL;
                if(target)xlsx_feuille(c,archive,target,nom?nom:"Feuille",chaines);
                g_free(id);
                g_free(nom);
            }
            g_hash_table_unref(r);
            g_ptr_array_unref(chaines);
        }
        xmlFreeDoc(d);
        g_hash_table_unref(archive);
    }
    else {
        GStatBuf st;
        if(g_stat(chemin,&st)||st.st_size>32*1024*1024) {
            g_set_error_literal(e,G_IO_ERROR,G_IO_ERROR_NO_SPACE,"Fichier absent ou texte trop volumineux (32 Mo maximum).");
            goto fin;
        }
        char *brut=NULL;
        if(!g_file_get_contents(chemin,&brut,NULL,e))goto fin;
        char *valide=g_utf8_make_valid(brut,-1),*texte=g_str_has_suffix(min,".rtf")?rtf_texte(valide):g_strdup(valide);
        g_free(brut);
        g_free(valide);
        char **lignes=g_strsplit(texte,"\n",-1);
        for(guint i=0;lignes[i];i++) {
            char *echappe=g_markup_escape_text(lignes[i],-1);
            if(g_str_has_suffix(min,".md")&&lignes[i][0]=='#') {
                char *m=g_strdup_printf("<span weight='bold' size='large'>%s</span>",echappe);
                ajouter_bloc(c,m);
                g_free(m);
            }
            else ajouter_bloc(c,echappe);
            g_free(echappe);
        }
        g_strfreev(lignes);
        g_free(texte);
    }
    pages_rendre(c);
    fin:g_free(min);
    if(*e) {
        contenu_liberer(c);
        return NULL;
    }
    return c;
}
#endif
