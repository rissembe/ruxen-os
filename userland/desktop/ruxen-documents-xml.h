/* Utilitaires XML bureautiques : DTD refusée, réseau désactivé. */
#ifndef RUXEN_DOCUMENTS_XML_H
#define RUXEN_DOCUMENTS_XML_H
#include <glib.h>
#include <libxml/parser.h>
#include <libxml/tree.h>
static inline gboolean noeud(xmlNode *n,const char *nom) {
    return n&&n->type==XML_ELEMENT_NODE&&!xmlStrcmp(n->name,BAD_CAST nom);
}
static inline char *attribut(xmlNode *n,const char *nom) {
    for(xmlAttr *a=n?n->properties:NULL;a;a=a->next)if(!xmlStrcmp(a->name,BAD_CAST nom)) {
        xmlChar *s=xmlNodeListGetString(n->doc,a->children,1);
        char *r=g_strdup((char*)s);
        xmlFree(s);
        return r;
    }
    return NULL;
}
static inline gboolean enfant(xmlNode *n,const char *nom) {
    for(xmlNode *c=n?n->children:NULL;c;c=c->next)if(noeud(c,nom))return TRUE;
    return FALSE;
}
static inline xmlNode *trouver(xmlNode *n,const char *nom) {
    for(;n;n=n->next) {
        if(noeud(n,nom))return n;
        xmlNode *r=trouver(n->children,nom);
        if(r)return r;
    }
    return NULL;
}
static inline xmlDoc *xml_lire(GHashTable *zip,const char *nom) {
    GBytes *b=g_hash_table_lookup(zip,nom);
    if(!b)return NULL;
    gsize taille;
    const char *s=g_bytes_get_data(b,&taille);
    xmlDoc *doc=xmlReadMemory(s,(int)taille,nom,NULL,XML_PARSE_NONET|XML_PARSE_NOERROR|XML_PARSE_NOWARNING|XML_PARSE_COMPACT);
    if(doc&&(!xmlDocGetRootElement(doc)||doc->intSubset||doc->extSubset)) {
        xmlFreeDoc(doc);
        return NULL;
    }
    return doc;
}
#ifdef RUXEN_DOCUMENTS_XML_TEST
#include <assert.h>
#include <stdio.h>
#include <string.h>
int main(void) {
    GHashTable *zip=g_hash_table_new_full(g_str_hash,g_str_equal,g_free,(GDestroyNotify)g_bytes_unref);
    const char *normal="<document><p style='français &amp; image'>Bonjour</p></document>",*dtd="<!DOCTYPE r SYSTEM 'file:///aucun-fichier-test'><r/>",*invalide="<r><p></r>";
    g_hash_table_insert(zip,g_strdup("normal"),g_bytes_new(normal,strlen(normal)));
    g_hash_table_insert(zip,g_strdup("dtd"),g_bytes_new(dtd,strlen(dtd)));
    g_hash_table_insert(zip,g_strdup("invalide"),g_bytes_new(invalide,strlen(invalide)));
    xmlDoc *doc=xml_lire(zip,"normal");
    assert(doc);
    xmlNode *racine=xmlDocGetRootElement(doc);
    assert(noeud(racine,"document")&&enfant(racine,"p"));
    xmlNode *p=trouver(racine,"p");
    char *val=attribut(p,"style");
    assert(!g_strcmp0(val,"français & image"));
    g_free(val);
    xmlFreeDoc(doc);
    assert(!xml_lire(zip,"dtd"));
    assert(!xml_lire(zip,"invalide"));
    assert(!xml_lire(zip,"absent"));
    g_hash_table_unref(zip);
    puts("XML : structure, UTF-8, attributs et refus des DTD/contenus invalides vérifiés.");
    return 0;
}
#endif
#endif
