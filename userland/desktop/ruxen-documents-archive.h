/* Lecture d'archives et XML : aucune extraction et aucun accès réseau. */
#ifndef RUXEN_DOCUMENTS_ARCHIVE_H
#define RUXEN_DOCUMENTS_ARCHIVE_H
#include <gio/gio.h>
#include <archive.h>
#include <archive_entry.h>
#include "ruxen-documents-xml.h"
static inline GHashTable *archive_lire(const char *chemin,GError **erreur) {
    struct archive *a=archive_read_new();
    archive_read_support_format_zip(a);
    archive_read_support_filter_all(a);
    GHashTable *zip=g_hash_table_new_full(g_str_hash,g_str_equal,g_free,(GDestroyNotify)g_bytes_unref);
    if(archive_read_open_filename(a,chemin,65536)!=ARCHIVE_OK) {
        g_set_error(erreur,G_IO_ERROR,G_IO_ERROR_INVALID_DATA,"Archive illisible : %s",archive_error_string(a));
        archive_read_free(a);
        g_hash_table_unref(zip);
        return NULL;
    }
    struct archive_entry *entree;
    gsize total=0;
    guint nombre_entrees=0;
    int statut;
    while((statut=archive_read_next_header(a,&entree))==ARCHIVE_OK) {
        const char *nom=archive_entry_pathname(entree);
        la_int64_t taille=archive_entry_size(entree);
        if(!nom||++nombre_entrees>10000) {
            g_set_error_literal(erreur,G_IO_ERROR,G_IO_ERROR_INVALID_DATA,"Cette archive contient trop d’éléments.");
            break;
        }
        if(taille<0||taille>64*1024*1024||total+(gsize)taille>200*1024*1024) {
            g_set_error_literal(erreur,G_IO_ERROR,G_IO_ERROR_NO_SPACE,"Ce document dépasse la limite de lecture (200 Mo).");
            break;
        }
        if(archive_entry_filetype(entree)!=AE_IFREG) {
            archive_read_data_skip(a);
            continue;
        }
        guchar *buf=g_malloc((gsize)taille+1);
        gsize lu=0;
        while(lu<(gsize)taille) {
            la_ssize_t n=archive_read_data(a,buf+lu,(gsize)taille-lu);
            if(n<=0)break;
            lu+=(gsize)n;
        }
        if(lu!=(gsize)taille) {
            g_free(buf);
            g_set_error_literal(erreur,G_IO_ERROR,G_IO_ERROR_INVALID_DATA,"Archive incomplète.");
            break;
        }
        buf[lu]=0;
        total+=lu;
        g_hash_table_replace(zip,g_strdup(nom),g_bytes_new_take(buf,lu));
    }
    if(statut!=ARCHIVE_EOF&&!*erreur)g_set_error_literal(erreur,G_IO_ERROR,G_IO_ERROR_INVALID_DATA,"Archive endommagée.");
    archive_read_free(a);
    if(*erreur) {
        g_hash_table_unref(zip);
        return NULL;
    }
    return zip;
}
#ifdef RUXEN_DOCUMENTS_ARCHIVE_TEST
#include <assert.h>
#include <stdio.h>
int main(int argc,char **argv) {
    assert(argc==2);
    GError *e=NULL;
    char *p=g_build_filename(argv[1],"normal.zip",NULL);
    GHashTable *zip=archive_lire(p,&e);
    g_free(p);
    assert(zip&&!e);
    xmlDoc *doc=xml_lire(zip,"content.xml");
    assert(doc);
    xmlNode *racine=xmlDocGetRootElement(doc);
    assert(noeud(racine,"document")&&enfant(racine,"p"));
    xmlNode *paragraphe=trouver(racine,"p");
    char *val=attribut(paragraphe,"style");
    assert(!g_strcmp0(val,"français & image"));
    g_free(val);
    xmlFreeDoc(doc);
    assert(g_hash_table_contains(zip,"../../ruxen-archive-escape"));
    g_hash_table_unref(zip);
    p=g_build_filename(argv[1],"xml-refuses.zip",NULL);
    zip=archive_lire(p,&e);
    g_free(p);
    assert(zip&&!e);
    assert(!xml_lire(zip,"dtd.xml"));
    assert(!xml_lire(zip,"invalide.xml"));
    g_hash_table_unref(zip);
    const char *noms[]= {
        "trop-grand.zip","trop-entrees.zip","tronque.zip","absent.zip"
    };
    for(unsigned i=0;i<sizeof noms/sizeof noms[0];i++) {
        p=g_build_filename(argv[1],noms[i],NULL);
        zip=archive_lire(p,&e);
        g_free(p);
        assert(!zip&&e);
        g_clear_error(&e);
    }
    puts("Documents : ZIP normal, chemins internes, UTF-8, refus DTD/XML invalide, limites et archives endommagées vérifiés.");
    return 0;
}
#endif
#endif
