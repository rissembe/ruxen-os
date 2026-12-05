#define _POSIX_C_SOURCE 200809L
#include <gtk/gtk.h>
#include <curl/curl.h>
#include <json-glib/json-glib.h>
#include <glib/gstdio.h>
#include <sys/stat.h>
#include <time.h>
#include <locale.h>
#include "geo.h"
#define UA "RuxenCartes/0.3 (+https://github.com/rissembe/ruxen-os)"
typedef struct {
    double lat,lon;
}
Point;
typedef struct {
    char *url,*path,*key;
    int type;
    guint generation;
    GByteArray *bytes;
    gint64 expiry;
    gboolean no_store;
}
Travail;
static struct {
    GtkWidget *win,*map,*entry,*list,*info,*pointer,*side,*sidebar,*loc,*depart,*arrivee;
    GHashTable *tiles,*pending;
    GThreadPool *pool;
    GKeyFile *prefs;
    char *cache,*settings,*favorites,*tile_url,*search_url,*routing[3];
    double lat,lon,marklat,marklon,x,y,vx,vy;
    int zoom,active,mode;
    gboolean drag,mark,measure,closing;
    Point start;
    GArray *route;
    guint generation;
    gint64 search_time;
    GtkGesture *pinch;
}
m;
static void message(const char *s){
    gtk_label_set_text(GTK_LABEL(m.info),s);
}
static void rafraichir(void){
    gtk_widget_queue_draw(m.map);
}
static void centrer(double a,double b){
    m.lat=borne(a,-85.05112878,85.05112878);
    m.lon=fmod(b+540,360)-180;
    rafraichir();
}
static void copier(GtkWidget *w,gpointer d){
    (void)w;
    (void)d;
    char *s=g_strdup_printf("geo:%.7f,%.7f",m.marklat,m.marklon);
    gtk_clipboard_set_text(gtk_clipboard_get(GDK_SELECTION_CLIPBOARD),s,-1);
    g_free(s);
    message("Lien du lieu copié.");
}
static void epingle(double a,double b,const char *nom){
    m.mark=TRUE;
    m.marklat=a;
    m.marklon=b;
    if(m.arrivee){
        char *coordonnees=g_strdup_printf("%.7f,%.7f",a,b);
        gtk_entry_set_text(GTK_ENTRY(m.arrivee),coordonnees);
        g_free(coordonnees);
    }
    char x[80],y[80];
    dms(a,x,sizeof x);
    dms(b,y,sizeof y);
    char *s=g_strdup_printf("%s\n%.7f, %.7f\n%s — %s",nom,a,b,x,y);
    message(s);
    g_free(s);
    rafraichir();
}
static size_t recevoir(char *p,size_t a,size_t b,void *d){
    Travail *t=d;
    size_t n=a*b;
    if(t->bytes->len+n>8*1024*1024)return 0;
    g_byte_array_append(t->bytes,(guint8*)p,n);
    return n;
}
static size_t entete(char *p,size_t a,size_t b,void *d){
    Travail *t=d;
    size_t n=a*b;
    char *s=g_strndup(p,n);
    if(!g_ascii_strncasecmp(s,"Cache-Control:",14)){
        char *v=strstr(s,"max-age=");
        if(v)t->expiry=time(NULL)+MAX(0,g_ascii_strtoll(v+8,NULL,10));
        if(strstr(s,"no-store"))t->no_store=TRUE;
        if(strstr(s,"no-cache"))t->expiry=time(NULL);
    }
    else if(!g_ascii_strncasecmp(s,"Expires:",8)&&t->expiry==0){
        time_t x=curl_getdate(s+8,NULL);
        if(x>=0)t->expiry=x;
    }
    g_free(s);
    return n;
}
static void liberer(Travail *t){
    g_free(t->url);
    g_free(t->path);
    g_free(t->key);
    g_byte_array_unref(t->bytes);
    g_free(t);
}
static void resultat(GtkWidget *w,gpointer d){
    (void)w;
    Point *p=d;
    centrer(p->lat,p->lon);
    epingle(p->lat,p->lon,"Lieu sélectionné");
}
static void vider_liste(void){
    GList *l=gtk_container_get_children(GTK_CONTAINER(m.list));
    for(GList *p=l;p;p=p->next)gtk_widget_destroy(p->data);
    g_list_free(l);
}
static const char *texte(JsonObject *o,const char *k){
    return json_object_has_member(o,k)&&JSON_NODE_HOLDS_VALUE(json_object_get_member(o,k))?json_object_get_string_member(o,k):"";
}
static void analyser(Travail *t){
    JsonParser *p=json_parser_new();
    GError *e=NULL;
    if(!json_parser_load_from_data(p,(char*)t->bytes->data,t->bytes->len,&e)){
        message("Réponse du service illisible.");
        g_clear_error(&e);
        g_object_unref(p);
        return;
    }
    JsonNode *root=json_parser_get_root(p);
    vider_liste();
    if(t->type==1&&JSON_NODE_HOLDS_ARRAY(root)){
        JsonArray *a=json_node_get_array(root);
        for(guint i=0;i<json_array_get_length(a);i++){
            JsonNode *n=json_array_get_element(a,i);
            if(!JSON_NODE_HOLDS_OBJECT(n))continue;
            JsonObject *o=json_node_get_object(n);
            char *s=g_strdup_printf("%s,%s",texte(o,"lat"),texte(o,"lon"));
            Point v;
            if(coord(s,&v.lat,&v.lon)){
                GtkWidget *b=gtk_button_new_with_label(texte(o,"display_name"));
                Point *q=g_new(Point,1);
                *q=v;
                g_object_set_data_full(G_OBJECT(b),"point",q,g_free);
                g_signal_connect(b,"clicked",G_CALLBACK(resultat),q);
                gtk_box_pack_start(GTK_BOX(m.list),b,FALSE,FALSE,2);
            }
            g_free(s);
        }
        message(json_array_get_length(a)?"Choisissez un résultat.":"Aucun lieu trouvé.");
    }
    else if(t->type==2&&JSON_NODE_HOLDS_OBJECT(root)){
        JsonObject *o=json_node_get_object(root);
        if(json_object_has_member(o,"routes")){
            JsonArray *routes=json_object_get_array_member(o,"routes");
            if(json_array_get_length(routes)){
                JsonObject *r=json_array_get_object_element(routes,0);
                char *s=g_strdup_printf("%.1f km — %.0f minutes",json_object_get_double_member(r,"distance")/1000,json_object_get_double_member(r,"duration")/60);
                message(s);
                g_free(s);
                g_array_set_size(m.route,0);
                JsonObject *geo=json_object_get_object_member(r,"geometry");
                JsonArray *points=json_object_get_array_member(geo,"coordinates");
                for(guint i=0;i<json_array_get_length(points);i++){
                    JsonArray *pair=json_array_get_array_element(points,i);
                    Point q={
                        json_array_get_double_element(pair,1),json_array_get_double_element(pair,0)}
                    ;
                    g_array_append_val(m.route,q);
                }
                JsonArray *legs=json_object_get_array_member(r,"legs");
                for(guint j=0;j<json_array_get_length(legs);j++){
                    JsonArray *steps=json_object_get_array_member(json_array_get_object_element(legs,j),"steps");
                    for(guint i=0;i<json_array_get_length(steps);i++){
                        JsonObject *step=json_array_get_object_element(steps,i),*maneuver=json_object_get_object_member(step,"maneuver");
                        const char *mod=texte(maneuver,"modifier"),*type=texte(maneuver,"type");
                        const char *action=!strcmp(type,"arrive")?"Arrivée":!strcmp(type,"depart")?"Départ":strstr(type,"roundabout")?"Au rond-point":strstr(mod,"left")?"Tournez à gauche":strstr(mod,"right")?"Tournez à droite":"Continuez";
                        s=g_strdup_printf("%s — %s (%.0f m)",action,texte(step,"name"),json_object_get_double_member(step,"distance"));
                        GtkWidget *l=gtk_label_new(s);
                        gtk_label_set_line_wrap(GTK_LABEL(l),TRUE);
                        gtk_box_pack_start(GTK_BOX(m.list),l,FALSE,FALSE,4);
                        g_free(s);
                    }
                }
                rafraichir();
            }
            else message("Aucun itinéraire trouvé.");
        }
        else message("Le service ne peut pas calculer cet itinéraire.");
    }
    gtk_widget_show_all(m.list);
    g_object_unref(p);
}
static gboolean termine(gpointer data){
    Travail *t=data;
    m.active--;
    if(t->key)g_hash_table_remove(m.pending,t->key);
    if(!m.closing){
        if(t->type==0){
            if(!t->bytes->len){
                GdkPixbuf *vide=gdk_pixbuf_new(GDK_COLORSPACE_RGB,FALSE,8,256,256);
                gdk_pixbuf_fill(vide,0xeae8e2ff);
                g_hash_table_replace(m.tiles,g_strdup(t->key),vide);
            }
            if(t->bytes->len){
                GdkPixbufLoader *l=gdk_pixbuf_loader_new();
                if(gdk_pixbuf_loader_write(l,t->bytes->data,t->bytes->len,NULL)&&gdk_pixbuf_loader_close(l,NULL)){
                    GdkPixbuf *pix=gdk_pixbuf_loader_get_pixbuf(l);
                    if(pix){
                        if(g_hash_table_size(m.tiles)>256)g_hash_table_remove_all(m.tiles);
                        g_hash_table_replace(m.tiles,g_strdup(t->key),g_object_ref(pix));
                    }
                }
                g_object_unref(l);
            }
            rafraichir();
        }
        else if(t->generation==m.generation){
            if(t->bytes->len)analyser(t);
            else message("Service indisponible. Réessayez plus tard.");
        }
    }
    liberer(t);
    return G_SOURCE_REMOVE;
}
static void nettoyer_cache(void){
    GDir *dir=g_dir_open(m.cache,0,NULL);
    if(!dir)return;
    const char *n;
    guint64 total=0;
    GPtrArray *files=g_ptr_array_new_with_free_func(g_free);
    while((n=g_dir_read_name(dir))){
        char *p=g_build_filename(m.cache,n,NULL);
        GStatBuf st;
        if(!g_stat(p,&st)){
            total+=st.st_size;
            g_ptr_array_add(files,p);
        }
        else g_free(p);
    }
    g_dir_close(dir);
    /* Plafond strict ;
    les nouvelles vues repeuplent progressivement le cache. */if(total>256ULL*1024*1024)for(guint i=0;i<files->len;i++)g_unlink(g_ptr_array_index(files,i));
    g_ptr_array_unref(files);
}
static void charger(gpointer data,gpointer unused){
    (void)unused;
    static gsize entretien=0;
    if(g_once_init_enter(&entretien)){
        nettoyer_cache();
        g_once_init_leave(&entretien,1);
    }
    Travail *t=data;
    gboolean frais=FALSE;
    if(t->path){
        char *meta=g_strconcat(t->path,".expiry",NULL),*s=NULL;
        if(g_file_get_contents(meta,&s,NULL,NULL)){
            frais=g_ascii_strtoll(s,NULL,10)>time(NULL);
            g_free(s);
        }
        g_free(meta);
        if(frais){
            gsize n;
            char *v;
            if(g_file_get_contents(t->path,&v,&n,NULL)){
                g_byte_array_append(t->bytes,(guint8*)v,n);
                g_free(v);
            }
            else frais=FALSE;
        }
    }
    if(!frais){
        CURL *c=curl_easy_init();
        if(c){
            curl_easy_setopt(c,CURLOPT_URL,t->url);
            GStatBuf ancien;
            if(t->path&&!g_stat(t->path,&ancien)){
                curl_easy_setopt(c,CURLOPT_TIMECONDITION,CURL_TIMECOND_IFMODSINCE);
                curl_easy_setopt(c,CURLOPT_TIMEVALUE,(long)ancien.st_mtime);
            }
            curl_easy_setopt(c,CURLOPT_USERAGENT,UA);
            curl_easy_setopt(c,CURLOPT_WRITEFUNCTION,recevoir);
            curl_easy_setopt(c,CURLOPT_WRITEDATA,t);
            curl_easy_setopt(c,CURLOPT_HEADERFUNCTION,entete);
            curl_easy_setopt(c,CURLOPT_HEADERDATA,t);
            curl_easy_setopt(c,CURLOPT_CONNECTTIMEOUT,5L);
            curl_easy_setopt(c,CURLOPT_TIMEOUT,20L);
            curl_easy_setopt(c,CURLOPT_NOSIGNAL,1L);
            curl_easy_setopt(c,CURLOPT_PROTOCOLS_STR,"https");
            CURLcode code=curl_easy_perform(c);
            long status=0;
            curl_easy_getinfo(c,CURLINFO_RESPONSE_CODE,&status);
            curl_easy_cleanup(c);
            if(code==CURLE_OK&&status==304&&t->path){
                char *v;
                gsize n;
                if(g_file_get_contents(t->path,&v,&n,NULL)){
                    g_byte_array_append(t->bytes,(guint8*)v,n);
                    g_free(v);
                    status=200;
                }
            }
            if(code!=CURLE_OK||status!=200)g_byte_array_set_size(t->bytes,0);
            else if(t->path&&!t->no_store){
                g_file_set_contents(t->path,(char*)t->bytes->data,t->bytes->len,NULL);
                char *meta=g_strconcat(t->path,".expiry",NULL),*s=g_strdup_printf("%"G_GINT64_FORMAT,t->expiry?t->expiry:(gint64)time(NULL)+604800);
                g_file_set_contents(meta,s,-1,NULL);
                g_free(meta);
                g_free(s);
                static GMutex cache_mutex;
                g_mutex_lock(&cache_mutex);
                nettoyer_cache();
                g_mutex_unlock(&cache_mutex);
            }
        }
    }
    g_main_context_invoke(NULL,termine,t);
}
static void lancer(char *url,int type,char *key,char *path){
    Travail *t=g_new0(Travail,1);
    t->url=url;
    t->type=type;
    t->key=key;
    t->path=path;
    t->generation=m.generation;
    t->bytes=g_byte_array_new();
    if(key)g_hash_table_add(m.pending,g_strdup(key));
    m.active++;
    g_thread_pool_push(m.pool,t,NULL);
}
static char *remplacer(char *s,const char *a,const char *b){
    char **v=g_strsplit(s,a,-1);
    char *r=g_strjoinv(b,v);
    g_strfreev(v);
    g_free(s);
    return r;
}
static char *cle_tuile(int x,int y,int z){return g_strdup_printf("%s/%d-%d-%d",m.tile_url,z,x,y);}
static void tuile(int x,int y,int z){
    int n=1<<z;
    if(y<0||y>=n||m.active>=2)return;
    x=(x%n+n)%n;
    char *key=cle_tuile(x,y,z);
    if(g_hash_table_contains(m.pending,key)||g_hash_table_contains(m.tiles,key)){
        g_free(key);
        return;
    }
    char b[32];
    char *url=g_strdup(m.tile_url);
    g_snprintf(b,sizeof b,"%d",z);
    url=remplacer(url,"{z}",b);
    g_snprintf(b,sizeof b,"%d",x);
    url=remplacer(url,"{x}",b);
    g_snprintf(b,sizeof b,"%d",y);
    url=remplacer(url,"{y}",b);
    char *hash=g_compute_checksum_for_string(G_CHECKSUM_SHA256,url,-1);
    char *path=g_build_filename(m.cache,hash,NULL);
    g_free(hash);
    lancer(url,0,key,path);
}
static void tracer(cairo_t *cr,int w,int h,gboolean reseau){
    double ox=px(m.lon,m.zoom)-w/2.0,oy=py(m.lat,m.zoom)-h/2.0;
    cairo_set_source_rgb(cr,.92,.91,.88);
    cairo_paint(cr);
    int n=1<<m.zoom;
    for(int y=floor(oy/256);y<=(int)floor((oy+h)/256);y++)for(int x=floor(ox/256);x<=(int)floor((ox+w)/256);x++){
        char *k=cle_tuile((x%n+n)%n,y,m.zoom);
        GdkPixbuf *p=g_hash_table_lookup(m.tiles,k);
        if(p){
            gdk_cairo_set_source_pixbuf(cr,p,x*256-ox,y*256-oy);
            cairo_paint(cr);
        }
        else if(reseau)tuile(x,y,m.zoom);
        g_free(k);
    }
    gboolean sombre=FALSE;
    g_object_get(gtk_settings_get_default(),"gtk-application-prefer-dark-theme",&sombre,NULL);
    if(sombre){
        cairo_set_source_rgba(cr,.03,.04,.08,.55);
        cairo_paint(cr);
    }
    cairo_set_source_rgb(cr,.89,.61,.18);
    cairo_set_line_width(cr,5);
    for(guint i=0;i<m.route->len;i++){
        Point p=g_array_index(m.route,Point,i);
        double x=px(p.lon,m.zoom)-ox,y=py(p.lat,m.zoom)-oy;
        if(!i)cairo_move_to(cr,x,y);
        else cairo_line_to(cr,x,y);
    }
    cairo_stroke(cr);
    if(m.mark){
        cairo_arc(cr,px(m.marklon,m.zoom)-ox,py(m.marklat,m.zoom)-oy,8,0,2*PI);
        cairo_fill(cr);
    }
    cairo_set_source_rgba(cr,1,1,1,.9);
    cairo_rectangle(cr,8,h-48,240,40);
    cairo_fill(cr);
    cairo_set_source_rgb(cr,.08,.09,.12);
    cairo_set_font_size(cr,12);
    double metres=cos(m.lat*PI/180)*40075016.686/monde(m.zoom)*100;
    char *s=g_strdup_printf("N ↑     ━━━━━  %.0f m",metres);
    cairo_move_to(cr,16,h-30);
    cairo_show_text(cr,s);
    g_free(s);
    cairo_move_to(cr,16,h-12);
    cairo_show_text(cr,"© Contributeurs OpenStreetMap");
}
static gboolean dessiner(GtkWidget *w,cairo_t *cr,gpointer d){
    (void)d;
    tracer(cr,gtk_widget_get_allocated_width(w),gtk_widget_get_allocated_height(w),TRUE);
    return FALSE;
}
static void zoomer(int dz){
    m.zoom=CLAMP(m.zoom+dz,2,19);
    rafraichir();
}
static gboolean pression(GtkWidget *w,GdkEventButton *e,gpointer d){
    (void)d;
    if(e->button!=1)return FALSE;
    int h=gtk_widget_get_allocated_height(w);
    if(e->y>h-24&&e->x<250){
        gtk_show_uri_on_window(GTK_WINDOW(m.win),"https://www.openstreetmap.org/copyright",GDK_CURRENT_TIME,NULL);
        return TRUE;
    }
    if(e->type==GDK_2BUTTON_PRESS){
        zoomer(1);
        return TRUE;
    }
    m.drag=TRUE;
    m.x=e->x;
    m.y=e->y;
    m.vx=m.vy=0;
    return TRUE;
}
static gboolean mouvement(GtkWidget *w,GdkEventMotion *e,gpointer d){
    (void)d;
    double a=latitude(py(m.lat,m.zoom)+e->y-gtk_widget_get_allocated_height(w)/2.,m.zoom),b=longitude(px(m.lon,m.zoom)+e->x-gtk_widget_get_allocated_width(w)/2.,m.zoom);
    char x[80],y[80];
    dms(a,x,sizeof x);
    dms(b,y,sizeof y);
    char *s=g_strdup_printf("%.6f, %.6f  ·  %s / %s",a,b,x,y);
    gtk_label_set_text(GTK_LABEL(m.pointer),s);
    g_free(s);
    if(m.drag){
        m.vx=m.x-e->x;
        m.vy=m.y-e->y;
        centrer(latitude(py(m.lat,m.zoom)+m.vy,m.zoom),longitude(px(m.lon,m.zoom)+m.vx,m.zoom));
        m.x=e->x;
        m.y=e->y;
    }
    return TRUE;
}
static gboolean relacher(GtkWidget *w,GdkEventButton *e,gpointer d){
    (void)d;
    m.drag=FALSE;
    if(fabs(m.vx)+fabs(m.vy)<2){
        double a=latitude(py(m.lat,m.zoom)+e->y-gtk_widget_get_allocated_height(w)/2.,m.zoom),b=longitude(px(m.lon,m.zoom)+e->x-gtk_widget_get_allocated_width(w)/2.,m.zoom);
        if(m.measure&&m.mark){
            char *s=g_strdup_printf("Distance à vol d’oiseau : %.2f km",distance(m.marklat,m.marklon,a,b)/1000);
            message(s);
            g_free(s);
            m.measure=FALSE;
        }
        else epingle(a,b,"Point sélectionné");
    }
    return TRUE;
}
static gboolean inertie(gpointer d){
    (void)d;
    if(m.closing)return G_SOURCE_REMOVE;
    if(!m.drag&&(fabs(m.vx)+fabs(m.vy)>0.2)){
        m.vx*=.85;
        m.vy*=.85;
        centrer(latitude(py(m.lat,m.zoom)+m.vy,m.zoom),longitude(px(m.lon,m.zoom)+m.vx,m.zoom));
    }
    return G_SOURCE_CONTINUE;
}
static gboolean molette(GtkWidget *w,GdkEventScroll *e,gpointer d){
    (void)w;
    (void)d;
    zoomer(e->direction==GDK_SCROLL_UP||e->delta_y<0?1:-1);
    return TRUE;
}
static void pincement(GtkGestureZoom *g,double scale,gpointer d){
    (void)d;
    if(scale>1.3||scale<.77){
        zoomer(scale>1?1:-1);
        gtk_gesture_set_state(GTK_GESTURE(g),GTK_EVENT_SEQUENCE_DENIED);
    }
}
static void chercher(GtkWidget *w,gpointer d){
    (void)w;
    (void)d;
    const char *s=gtk_entry_get_text(GTK_ENTRY(m.entry));
    double a,b;
    if(coord(s,&a,&b)){
        centrer(a,b);
        epingle(a,b,"Coordonnées");
        return;
    }
    if(!*s)return;
    gint64 now=g_get_monotonic_time();
    if(now-m.search_time<1000000){
        message("Attendez une seconde avant une autre recherche.");
        return;
    }
    if(m.active>=2){
        message("La carte se charge. Réessayez dans un instant.");
        return;
    }
    m.search_time=now;
    m.generation++;
    char *q=g_uri_escape_string(s,NULL,FALSE),*url=g_strdup_printf("%s?format=jsonv2&limit=8&accept-language=fr&q=%s",m.search_url,q);
    g_free(q);
    char *hash=g_compute_checksum_for_string(G_CHECKSUM_SHA256,url,-1);char *path=g_build_filename(m.cache,hash,NULL);g_free(hash);lancer(url,1,NULL,path);
    message("Recherche en cours…");
}
static void favoris(GtkWidget *w,gpointer d){
    (void)w;
    JsonParser *p=json_parser_new();
    JsonArray *a=NULL;
    if(json_parser_load_from_file(p,m.favorites,NULL)&&JSON_NODE_HOLDS_ARRAY(json_parser_get_root(p)))a=json_array_ref(json_node_get_array(json_parser_get_root(p)));
    if(!a)a=json_array_new();
    if(d&&m.mark){
        JsonObject *o=json_object_new();
        json_object_set_double_member(o,"lat",m.marklat);
        json_object_set_double_member(o,"lon",m.marklon);
        json_array_add_object_element(a,o);
        JsonNode *n=json_node_new(JSON_NODE_ARRAY);
        json_node_set_array(n,a);
        JsonGenerator *g=json_generator_new();
        json_generator_set_root(g,n);
        json_generator_to_file(g,m.favorites,NULL);
        json_node_free(n);
        g_object_unref(g);
    }
    vider_liste();
    for(guint i=0;i<json_array_get_length(a);i++){
        JsonNode *n=json_array_get_element(a,i);
        if(!JSON_NODE_HOLDS_OBJECT(n))continue;
        JsonObject *o=json_node_get_object(n);
        if(!json_object_has_member(o,"lat")||!json_object_has_member(o,"lon"))continue;
        Point *q=g_new(Point,1);
        q->lat=json_object_get_double_member(o,"lat");
        q->lon=json_object_get_double_member(o,"lon");
        char *s=g_strdup_printf("%.6f, %.6f",q->lat,q->lon);
        GtkWidget *b=gtk_button_new_with_label(s);
        g_free(s);
        g_object_set_data_full(G_OBJECT(b),"point",q,g_free);
        g_signal_connect(b,"clicked",G_CALLBACK(resultat),q);
        gtk_box_pack_start(GTK_BOX(m.list),b,FALSE,FALSE,2);
    }
    json_array_unref(a);
    g_object_unref(p);
    gtk_widget_show_all(m.list);
}
static void imprimer_vue(GtkPrintOperation *op,GtkPrintContext *ctx,gint page,gpointer d){
    (void)op;
    (void)page;
    (void)d;
    tracer(gtk_print_context_get_cairo_context(ctx),gtk_print_context_get_width(ctx),gtk_print_context_get_height(ctx),FALSE);
}
static void exporter(void){
    GtkWidget *dialog=gtk_file_chooser_dialog_new("Exporter la carte",GTK_WINDOW(m.win),GTK_FILE_CHOOSER_ACTION_SAVE,"Annuler",GTK_RESPONSE_CANCEL,"Exporter",GTK_RESPONSE_ACCEPT,NULL);
    gtk_file_chooser_set_current_name(GTK_FILE_CHOOSER(dialog),"Carte.png");
    gtk_file_chooser_set_do_overwrite_confirmation(GTK_FILE_CHOOSER(dialog),TRUE);
    if(gtk_dialog_run(GTK_DIALOG(dialog))==GTK_RESPONSE_ACCEPT){
        char *path=gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(dialog));
        int w=gtk_widget_get_allocated_width(m.map),h=gtk_widget_get_allocated_height(m.map);
        cairo_surface_t *surface=cairo_image_surface_create(CAIRO_FORMAT_ARGB32,w,h);
        cairo_t *cr=cairo_create(surface);
        tracer(cr,w,h,FALSE);
        message(cairo_surface_write_to_png(surface,path)==CAIRO_STATUS_SUCCESS?"Vue exportée avec son attribution.":"Impossible d’exporter cette vue.");
        cairo_destroy(cr);
        cairo_surface_destroy(surface);
        g_free(path);
    }
    gtk_widget_destroy(dialog);
}
static void preferences(void){
    GtkWidget *dialog=gtk_dialog_new_with_buttons("Préférences",GTK_WINDOW(m.win),GTK_DIALOG_MODAL,"Annuler",GTK_RESPONSE_CANCEL,"Enregistrer",GTK_RESPONSE_OK,NULL);
    GtkWidget *box=gtk_dialog_get_content_area(GTK_DIALOG(dialog)),*entries[5];
    const char *noms[]={
        "Tuiles HTTPS ({z}, {x}, {y})","Recherche HTTPS","Itinéraires voiture HTTPS","Itinéraires vélo HTTPS","Itinéraires à pied HTTPS"}
    ;
    char **valeurs[]={
        &m.tile_url,&m.search_url,&m.routing[0],&m.routing[1],&m.routing[2]}
    ;
    for(int i=0;i<5;i++){
        gtk_box_pack_start(GTK_BOX(box),gtk_label_new(noms[i]),FALSE,FALSE,2);
        entries[i]=gtk_entry_new();
        gtk_entry_set_text(GTK_ENTRY(entries[i]),*valeurs[i]);
        gtk_widget_set_size_request(entries[i],500,-1);
        gtk_box_pack_start(GTK_BOX(box),entries[i],FALSE,FALSE,2);
    }
    gtk_box_pack_start(GTK_BOX(box),gtk_label_new("Les serveurs de démonstration ont un usage limité.\nChoisissez un serveur adapté à chaque mode."),FALSE,FALSE,8);
    gtk_widget_show_all(dialog);
    if(gtk_dialog_run(GTK_DIALOG(dialog))==GTK_RESPONSE_OK){
        gboolean ok=TRUE;
        for(int i=0;i<5;i++){
            const char *s=gtk_entry_get_text(GTK_ENTRY(entries[i]));
            if((*s&&!g_str_has_prefix(s,"https://"))||(i<2&&!*s))ok=FALSE;
        }
        const char *s=gtk_entry_get_text(GTK_ENTRY(entries[0]));
        if(!strstr(s,"{z}")||!strstr(s,"{x}")||!strstr(s,"{y}"))ok=FALSE;
        if(ok){
            for(int i=0;i<5;i++){
                g_free(*valeurs[i]);
                *valeurs[i]=g_strdup(gtk_entry_get_text(GTK_ENTRY(entries[i])));
            }
            g_hash_table_remove_all(m.tiles);
            rafraichir();
        }
        else message("Utilisez des adresses HTTPS et les trois paramètres des tuiles.");
    }
    gtk_widget_destroy(dialog);
}
/* Le contrôle de confidentialité et tous les appels GeoClue se font hors GTK. */
static void position_travail(GTask *task,gpointer source,gpointer data,GCancellable *cancel){
    (void)source;
    (void)data;
    (void)cancel;
    GError *e=NULL;
    GSubprocess *proc=g_subprocess_new(G_SUBPROCESS_FLAGS_STDOUT_PIPE|G_SUBPROCESS_FLAGS_STDERR_SILENCE,&e,"/usr/bin/ruxen-admin","privacy","location","status",NULL);
    char *out=NULL;
    gboolean permis=proc&&g_subprocess_communicate_utf8(proc,NULL,NULL,&out,NULL,&e)&&g_subprocess_get_successful(proc)&&out&&strstr(out,"location=1");
    g_free(out);
    g_clear_object(&proc);
    if(!permis){
        g_clear_error(&e);
        g_task_return_new_error(task,G_IO_ERROR,G_IO_ERROR_PERMISSION_DENIED,"Localisation désactivée ou indisponible dans Confidentialité.");
        return;
    }
    GDBusConnection *bus=g_bus_get_sync(G_BUS_TYPE_SYSTEM,NULL,&e);
    GVariant *v=NULL;
    char *client=NULL,*loc=NULL;
    Point *point=NULL;
    if(bus)v=g_dbus_connection_call_sync(bus,"org.freedesktop.GeoClue2","/org/freedesktop/GeoClue2/Manager","org.freedesktop.GeoClue2.Manager","GetClient",NULL,G_VARIANT_TYPE("(o)"),G_DBUS_CALL_FLAGS_NONE,5000,NULL,&e);
    if(v){
        g_variant_get(v,"(o)",&client);
        g_variant_unref(v);
        v=g_dbus_connection_call_sync(bus,"org.freedesktop.GeoClue2",client,"org.freedesktop.DBus.Properties","Set",g_variant_new("(ssv)","org.freedesktop.GeoClue2.Client","DesktopId",g_variant_new_string("org.ruxen.Cartes")),NULL,G_DBUS_CALL_FLAGS_NONE,5000,NULL,&e);
    }
    if(v){
        g_variant_unref(v);
        v=g_dbus_connection_call_sync(bus,"org.freedesktop.GeoClue2",client,"org.freedesktop.GeoClue2.Client","Start",NULL,NULL,G_DBUS_CALL_FLAGS_NONE,5000,NULL,&e);
    }
    if(v){
        g_variant_unref(v);
        v=NULL;
        for(int i=0;i<15&&!loc;i++){
            GVariant *r=g_dbus_connection_call_sync(bus,"org.freedesktop.GeoClue2",client,"org.freedesktop.DBus.Properties","Get",g_variant_new("(ss)","org.freedesktop.GeoClue2.Client","Location"),G_VARIANT_TYPE("(v)"),G_DBUS_CALL_FLAGS_NONE,1000,NULL,NULL);
            if(r){
                GVariant *inner;
                g_variant_get(r,"(v)",&inner);
                const char *s=g_variant_get_string(inner,NULL);
                if(strcmp(s,"/"))loc=g_strdup(s);
                g_variant_unref(inner);
                g_variant_unref(r);
            }
            if(!loc)g_usleep(1000000);
        }
        if(loc)v=g_dbus_connection_call_sync(bus,"org.freedesktop.GeoClue2",loc,"org.freedesktop.DBus.Properties","GetAll",g_variant_new("(s)","org.freedesktop.GeoClue2.Location"),G_VARIANT_TYPE("(a{sv})"),G_DBUS_CALL_FLAGS_NONE,5000,NULL,&e);
        if(v){
            GVariant *props;
            g_variant_get(v,"(@a{sv})",&props);
            point=g_new0(Point,1);
            if(!g_variant_lookup(props,"Latitude","d",&point->lat)||!g_variant_lookup(props,"Longitude","d",&point->lon))g_clear_pointer(&point,g_free);
            g_variant_unref(props);
            g_variant_unref(v);
        }
        GVariant *stop=g_dbus_connection_call_sync(bus,"org.freedesktop.GeoClue2",client,"org.freedesktop.GeoClue2.Client","Stop",NULL,NULL,G_DBUS_CALL_FLAGS_NONE,1000,NULL,NULL);
        if(stop)g_variant_unref(stop);
    }
    g_free(client);
    g_free(loc);
    g_clear_object(&bus);
    g_clear_error(&e);
    if(point)g_task_return_pointer(task,point,g_free);
    else g_task_return_new_error(task,G_IO_ERROR,G_IO_ERROR_FAILED,"Position indisponible. Saisissez latitude,longitude dans la recherche.");
}
static void position_fin(GObject *source,GAsyncResult *r,gpointer d){
    (void)source;
    (void)d;
    GError *e=NULL;
    Point *p=g_task_propagate_pointer(G_TASK(r),&e);
    if(!m.closing){
        if(p){
            centrer(p->lat,p->lon);
            epingle(p->lat,p->lon,"Ma position");
            gtk_widget_set_sensitive(m.loc,TRUE);
        }
        else{
            message(e->message);
            gtk_widget_set_sensitive(m.loc,e->code!=G_IO_ERROR_PERMISSION_DENIED);
            gtk_widget_set_tooltip_text(m.loc,e->message);
        }
    }
    g_free(p);
    g_clear_error(&e);
}
static void confidentialite_fin(GObject *source,GAsyncResult *r,gpointer d){
    (void)d;
    char *out=NULL;
    GError *e=NULL;
    gboolean ok=g_subprocess_communicate_utf8_finish(G_SUBPROCESS(source),r,&out,NULL,&e)&&g_subprocess_get_successful(G_SUBPROCESS(source))&&out&&strstr(out,"location=1");
    if(!m.closing){
        gtk_widget_set_sensitive(m.loc,ok);
        gtk_widget_set_tooltip_text(m.loc,ok?"Utiliser la position du système":"Localisation désactivée ou indisponible dans Confidentialité. Saisissez des coordonnées dans la recherche.");
    }
    g_free(out);
    g_clear_error(&e);
}
static gboolean confidentialite(gpointer d){
    (void)d;
    if(m.closing)return G_SOURCE_REMOVE;
    GSubprocess *p=g_subprocess_new(G_SUBPROCESS_FLAGS_STDOUT_PIPE|G_SUBPROCESS_FLAGS_STDERR_SILENCE,NULL,"/usr/bin/ruxen-admin","privacy","location","status",NULL);
    if(p){
        g_subprocess_communicate_utf8_async(p,NULL,NULL,confidentialite_fin,NULL);
        g_object_unref(p);
    }
    else gtk_widget_set_sensitive(m.loc,FALSE);
    return G_SOURCE_CONTINUE;
}
static void action(GtkWidget *w,gpointer d){
    (void)w;
    const char *a=d;
    if(!strcmp(a,"+"))zoomer(1);
    else if(!strcmp(a,"−"))zoomer(-1);
    else if(!strcmp(a,"Panneau"))gtk_widget_set_visible(m.sidebar,!gtk_widget_get_visible(m.sidebar));
    else if(!strcmp(a,"Mesurer")){
        m.measure=TRUE;
        message("Cliquez un départ, puis une arrivée sur la carte.");
        m.mark=FALSE;
    }
    else if(!strcmp(a,"Départ")){
        if(m.mark){
            m.start=(Point){
                m.marklat,m.marklon}
            ;
            char *texte=g_strdup_printf("%.7f,%.7f",m.start.lat,m.start.lon);
            gtk_entry_set_text(GTK_ENTRY(m.depart),texte);
            gtk_entry_set_text(GTK_ENTRY(m.arrivee),"");
            g_free(texte);
            m.mark=FALSE;
            message("Départ retenu. Choisissez une arrivée puis Itinéraire.");
        }
    }
    else if(!strcmp(a,"Itinéraire")){
        int mode=m.mode;
        double lat,lon;
        if(!coord(gtk_entry_get_text(GTK_ENTRY(m.depart)),&lat,&lon)){
            message("Indiquez le départ en latitude,longitude ou utilisez le lieu sélectionné.");
            return;
        }
        m.start=(Point){lat,lon};
        if(coord(gtk_entry_get_text(GTK_ENTRY(m.arrivee)),&lat,&lon)){
            m.marklat=lat; m.marklon=lon; m.mark=TRUE;
        } else {
            message("Recherchez une arrivée ou indiquez ses coordonnées.");
            return;
        }
        if(!m.mark){
            message("Choisissez un point d’arrivée.");
            return;
        }
        if(!*m.routing[mode]){
            message("Configurez un serveur adapté à ce mode dans Préférences.");
            return;
        }
        if(m.active>=2){
            message("La carte se charge. Réessayez dans un instant.");
            return;
        }
        m.generation++;
        char *url=g_strdup_printf("%s/%.7f,%.7f;%.7f,%.7f?overview=full&geometries=geojson&steps=true",m.routing[mode],m.start.lon,m.start.lat,m.marklon,m.marklat);
        lancer(url,2,NULL,NULL);
        message("Calcul en cours. Serveur de démonstration : usage limité.");
    }
    else if(!strcmp(a,"Exporter l’image"))exporter();
    else if(!strcmp(a,"Imprimer")){
        GtkPrintOperation *op=gtk_print_operation_new();
        gtk_print_operation_set_n_pages(op,1);
        g_signal_connect(op,"draw-page",G_CALLBACK(imprimer_vue),NULL);
        gtk_print_operation_run(op,GTK_PRINT_OPERATION_ACTION_PRINT_DIALOG,GTK_WINDOW(m.win),NULL);
        g_object_unref(op);
    }
    else if(!strcmp(a,"Préférences"))preferences();
    else if(!strcmp(a,"Ma position")){
        gtk_widget_set_sensitive(m.loc,FALSE);
        GTask *t=g_task_new(NULL,NULL,position_fin,NULL);
        g_task_run_in_thread(t,position_travail);
        g_object_unref(t);
    }
    else if(!strcmp(a,"Nord")){
        m.vx=m.vy=0;
        message("Le nord est en haut de la carte.");
    }
}
static GtkWidget *bouton(GtkWidget *box,const char *s){
    GtkWidget *b=gtk_button_new_with_label(s);
    gtk_box_pack_start(GTK_BOX(box),b,FALSE,FALSE,2);
    g_signal_connect(b,"clicked",G_CALLBACK(action),(gpointer)s);
    return b;
}
static GtkWidget *bouton_icone(GtkWidget *box,const char *icone,const char *titre){
    GtkWidget *b=bouton(box,titre);
    gtk_button_set_label(GTK_BUTTON(b),NULL);
    gtk_button_set_image(GTK_BUTTON(b),gtk_image_new_from_icon_name(icone,GTK_ICON_SIZE_BUTTON));
    gtk_widget_set_tooltip_text(b,titre);
    return b;
}
static void mode_change(GtkToggleButton *b,gpointer data){
    if(gtk_toggle_button_get_active(b))m.mode=GPOINTER_TO_INT(data);
}
static void fermer(GtkWidget *w,gpointer d){
    (void)w;
    (void)d;
    m.closing=TRUE;
    g_key_file_set_double(m.prefs,"vue","lat",m.lat);
    g_key_file_set_double(m.prefs,"vue","lon",m.lon);
    g_key_file_set_integer(m.prefs,"vue","zoom",m.zoom);
    const char *keys[]={
        "tiles","search","routing-car","routing-bike","routing-foot"}
    ;
    char *values[]={
        m.tile_url,m.search_url,m.routing[0],m.routing[1],m.routing[2]}
    ;
    for(int i=0;i<5;i++)g_key_file_set_string(m.prefs,"services",keys[i],values[i]);
    g_key_file_save_to_file(m.prefs,m.settings,NULL);
    gtk_main_quit();
}
static char *service(const char *key,const char *def,GHashTable *manifest){
    char *v=g_key_file_get_string(m.prefs,"services",key,NULL);
    if(v)return v;
    const char *s=g_hash_table_lookup(manifest,key);
    return g_strdup(s?s:def);
}
static int tester_json(void){
    const char *nominatim="[{\"lat\":\"48.85\",\"lon\":\"2.35\",\"display_name\":\"Paris\"}]";
    const char *osrm="{\"routes\":[{\"distance\":1200,\"duration\":300,\"geometry\":{\"coordinates\":[[2.35,48.85],[2.36,48.86]]},\"legs\":[{\"steps\":[{\"name\":\"Rue du Test\",\"distance\":1200,\"maneuver\":{\"type\":\"turn\",\"modifier\":\"left\"}}]}]}]}";
    JsonParser *p=json_parser_new();
    g_assert(json_parser_load_from_data(p,nominatim,-1,NULL));
    JsonObject *o=json_array_get_object_element(json_node_get_array(json_parser_get_root(p)),0);
    char *s=g_strdup_printf("%s,%s",texte(o,"lat"),texte(o,"lon"));
    double a,b;
    g_assert(coord(s,&a,&b));
    g_assert(fabs(a-48.85)<1e-8);
    g_assert_cmpstr(texte(o,"display_name"),==,"Paris");
    g_free(s);
    g_assert(json_parser_load_from_data(p,osrm,-1,NULL));
    o=json_array_get_object_element(json_object_get_array_member(json_node_get_object(json_parser_get_root(p)),"routes"),0);
    g_assert(json_object_get_double_member(o,"distance")==1200);
    g_assert(json_object_get_double_member(o,"duration")==300);
    JsonArray *points=json_object_get_array_member(json_object_get_object_member(o,"geometry"),"coordinates");
    g_assert(json_array_get_length(points)==2);
    g_assert(json_array_get_double_element(json_array_get_array_element(points,0),1)==48.85);
    JsonObject *step=json_array_get_object_element(json_object_get_array_member(json_array_get_object_element(json_object_get_array_member(o,"legs"),0),"steps"),0);
    g_assert_cmpstr(texte(json_object_get_object_member(step,"maneuver"),"modifier"),==,"left");
    g_assert(!json_parser_load_from_data(p,"{",-1,NULL));
    g_object_unref(p);
    g_print("Nominatim et OSRM : exemples JSON et réponse invalide OK\n");
    return 0;
}
/* La préférence du bureau est lue hors du fil de l’interface. */
static void apparence_lire(GTask *t, gpointer o, gpointer d, GCancellable *a) {
    (void)o; (void)d; (void)a;
    GKeyFile *f = g_key_file_new();
    char *p = g_build_filename(g_get_user_config_dir(), "ruxen", "desktop.ini", NULL);
    g_key_file_load_from_file(f, p, G_KEY_FILE_NONE, NULL);
    char *mode = g_key_file_get_string(f, "Desktop", "theme-mode", NULL);
    gboolean sombre = mode && (!strcmp(mode, "dark") || !strcmp(mode, "sombre") || !strcmp(mode, "1"));
    g_task_return_boolean(t, sombre);
    g_free(mode); g_free(p); g_key_file_unref(f);
}
static void apparence_fin(GObject *o, GAsyncResult *r, gpointer d) {
    (void)o; (void)d;
    gboolean sombre = g_task_propagate_boolean(G_TASK(r), NULL);
    g_object_set(gtk_settings_get_default(), "gtk-application-prefer-dark-theme", sombre, NULL);
    GtkCssProvider *css = gtk_css_provider_new();
    gtk_css_provider_load_from_data(css, sombre
        ? "window {background:#14161f;color:#fbfaf7;} .carte {background:#242630;border-radius:12px;padding:20px;}"
        : "window {background:#fbfaf7;color:#14161f;} .carte {background:#f1ede5;border-radius:12px;padding:20px;}", -1, NULL);
    gtk_style_context_add_provider_for_screen(gdk_screen_get_default(), GTK_STYLE_PROVIDER(css), GTK_STYLE_PROVIDER_PRIORITY_APPLICATION + 1);
    g_object_unref(css);
}
int main(int argc,char **argv){
    if(argc==2&&!strcmp(argv[1],"--test-json"))return tester_json();
    gtk_init(&argc,&argv);
    setlocale(LC_NUMERIC,"C");
    curl_global_init(CURL_GLOBAL_DEFAULT);
    GTask *apparence = g_task_new(NULL, NULL, apparence_fin, NULL);
    g_task_run_in_thread(apparence, apparence_lire);
    g_object_unref(apparence);
    m.cache=g_build_filename(g_get_user_cache_dir(),"ruxen/cartes",NULL);
    char *data=g_build_filename(g_get_user_data_dir(),"ruxen/cartes",NULL);
    g_mkdir_with_parents(m.cache,0700);
    g_mkdir_with_parents(data,0700);
    m.settings=g_build_filename(data,"preferences.ini",NULL);
    m.favorites=g_build_filename(data,"favoris.json",NULL);
    g_free(data);
    m.prefs=g_key_file_new();
    g_key_file_load_from_file(m.prefs,m.settings,G_KEY_FILE_NONE,NULL);
    m.lat=48.8566;
    m.lon=2.3522;
    m.zoom=12;
    if(g_key_file_has_key(m.prefs,"vue","lat",NULL)){
        m.lat=g_key_file_get_double(m.prefs,"vue","lat",NULL);
        m.lon=g_key_file_get_double(m.prefs,"vue","lon",NULL);
        m.zoom=CLAMP(g_key_file_get_integer(m.prefs,"vue","zoom",NULL),2,19);
    }
    if(argc>1)coord(argv[1],&m.lat,&m.lon);
    if(!isfinite(m.lat)||!isfinite(m.lon)){
        m.lat=48.8566;
        m.lon=2.3522;
    }
    m.lat=borne(m.lat,-85.05112878,85.05112878);
    m.lon=borne(m.lon,-180,180);
    m.start=(Point){
        m.lat,m.lon}
    ;
    GHashTable *manifest=g_hash_table_new_full(g_str_hash,g_str_equal,g_free,g_free);
    char *exe=g_file_read_link("/proc/self/exe",NULL),*dir=exe?g_path_get_dirname(exe):g_get_current_dir(),*path=g_build_filename(dir,"../manifest",NULL),*raw=NULL;
    if(g_file_get_contents(path,&raw,NULL,NULL)){
        char **lines=g_strsplit(raw,"\n",-1);
        for(int i=0;lines[i];i++){
            char *eq=strchr(lines[i],'=');
            if(eq){
                *eq=0;
                g_hash_table_replace(manifest,g_strdup(lines[i]),g_strdup(eq+1));
            }
        }
        g_strfreev(lines);
    }
    g_free(raw);
    g_free(path);
    g_free(dir);
    g_free(exe);
    m.tile_url=service("tiles","https://tile.openstreetmap.org/{z}/{x}/{y}.png",manifest);
    m.search_url=service("search","https://nominatim.openstreetmap.org/search",manifest);
    m.routing[0]=service("routing-car","https://router.project-osrm.org/route/v1/driving",manifest);
    m.routing[1]=service("routing-bike","",manifest);
    m.routing[2]=service("routing-foot","",manifest);
    g_hash_table_unref(manifest);
    m.tiles=g_hash_table_new_full(g_str_hash,g_str_equal,g_free,g_object_unref);
    m.pending=g_hash_table_new_full(g_str_hash,g_str_equal,g_free,NULL);
    m.route=g_array_new(FALSE,FALSE,sizeof(Point));
    m.pool=g_thread_pool_new(charger,NULL,2,FALSE,NULL);
    /* Nettoyage hors fil GTK, avant les téléchargements. */
    m.win=gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_window_set_title(GTK_WINDOW(m.win),"Cartes");
    exe=g_file_read_link("/proc/self/exe",NULL);
    if(exe){
        dir=g_path_get_dirname(exe);
        path=g_build_filename(dir,"..","share","icon.svg",NULL);
        gtk_window_set_icon_from_file(GTK_WINDOW(m.win),path,NULL);
        g_free(path);g_free(dir);g_free(exe);
    }
    gtk_window_set_default_size(GTK_WINDOW(m.win),1100,650);
    GtkCssProvider *css=gtk_css_provider_new();
    gtk_css_provider_load_from_data(css,"* {font-family: Manrope;} button {border-radius:12px; padding:8px;} .flottants button {border-radius:24px;min-width:28px;min-height:28px;} .section {font-size:18px;font-weight:bold;} button:checked, .suggested-action {background:#e39b2d;color:#14161f;} entry {border-radius:12px;} ",-1,NULL);
    gtk_style_context_add_provider_for_screen(gdk_screen_get_default(),GTK_STYLE_PROVIDER(css),GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
    g_object_unref(css);
    GtkWidget *root=gtk_box_new(GTK_ORIENTATION_VERTICAL,4),*bar=gtk_box_new(GTK_ORIENTATION_HORIZONTAL,4),*body=gtk_box_new(GTK_ORIENTATION_HORIZONTAL,4);
    gtk_widget_set_margin_bottom(root,84);
    gtk_container_add(GTK_CONTAINER(m.win),root);
    gtk_box_pack_start(GTK_BOX(root),bar,FALSE,FALSE,4);
    bouton_icone(bar,"sidebar-show-symbolic","Panneau");
    m.entry=gtk_search_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(m.entry),"Adresse, lieu ou latitude,longitude");
    gtk_box_pack_start(GTK_BOX(bar),m.entry,TRUE,TRUE,4);
    g_signal_connect(m.entry,"activate",G_CALLBACK(chercher),NULL);
    GtkWidget *search=gtk_button_new_with_label("Rechercher");
    gtk_box_pack_start(GTK_BOX(bar),search,FALSE,FALSE,2);
    g_signal_connect(search,"clicked",G_CALLBACK(chercher),NULL);
    bouton_icone(bar,"emblem-system-symbolic","Préférences");
    gtk_box_pack_start(GTK_BOX(root),body,TRUE,TRUE,0);
    m.side=gtk_box_new(GTK_ORIENTATION_VERTICAL,4);
    m.sidebar=gtk_scrolled_window_new(NULL,NULL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(m.sidebar),GTK_POLICY_NEVER,GTK_POLICY_AUTOMATIC);
    gtk_widget_set_size_request(m.sidebar,330,-1);
    gtk_container_add(GTK_CONTAINER(m.sidebar),m.side);
    gtk_box_pack_start(GTK_BOX(body),m.sidebar,FALSE,FALSE,4);
    m.info=gtk_label_new("Recherchez un lieu ou explorez la carte.");
    gtk_label_set_line_wrap(GTK_LABEL(m.info),TRUE);
    gtk_box_pack_start(GTK_BOX(m.side),m.info,FALSE,FALSE,8);
    GtkWidget *scroll=gtk_scrolled_window_new(NULL,NULL);
    gtk_widget_set_size_request(scroll,-1,130);
    gtk_box_pack_start(GTK_BOX(m.side),scroll,TRUE,TRUE,2);
    m.list=gtk_box_new(GTK_ORIENTATION_VERTICAL,2);
    gtk_container_add(GTK_CONTAINER(scroll),m.list);
    GtkWidget *titre=gtk_label_new("Itinéraire");
    gtk_style_context_add_class(gtk_widget_get_style_context(titre),"section");
    gtk_box_pack_start(GTK_BOX(m.side),titre,FALSE,FALSE,12);
    GtkWidget *modes=gtk_box_new(GTK_ORIENTATION_HORIZONTAL,0);
    gtk_style_context_add_class(gtk_widget_get_style_context(modes),"linked");
    gtk_box_pack_start(GTK_BOX(m.side),modes,FALSE,FALSE,4);
    GSList *groupe=NULL;
    const char *noms[]={"Voiture","Vélo","À pied"};
    const char *icones[]={"car-symbolic","bike-symbolic","walking-symbolic"};
    for(int i=0;i<3;i++){
        GtkWidget *b=gtk_radio_button_new(groupe);
        groupe=gtk_radio_button_get_group(GTK_RADIO_BUTTON(b));
        gtk_toggle_button_set_mode(GTK_TOGGLE_BUTTON(b),FALSE);
        GtkWidget *ligne=gtk_box_new(GTK_ORIENTATION_HORIZONTAL,3);
        /* Pas d'image brisée si le thème d'icônes n'a pas ce symbole. */
        if(gtk_icon_theme_has_icon(gtk_icon_theme_get_default(),icones[i]))
            gtk_box_pack_start(GTK_BOX(ligne),gtk_image_new_from_icon_name(icones[i],GTK_ICON_SIZE_BUTTON),FALSE,FALSE,0);
        gtk_box_pack_start(GTK_BOX(ligne),gtk_label_new(noms[i]),FALSE,FALSE,0);
        gtk_container_add(GTK_CONTAINER(b),ligne);
        gtk_box_pack_start(GTK_BOX(modes),b,TRUE,TRUE,0);
        g_signal_connect(b,"toggled",G_CALLBACK(mode_change),GINT_TO_POINTER(i));
    }
    gtk_box_pack_start(GTK_BOX(m.side),gtk_label_new("Départ"),FALSE,FALSE,2);
    m.depart=gtk_entry_new();
    char *origine=g_strdup_printf("%.7f,%.7f",m.start.lat,m.start.lon);
    gtk_entry_set_text(GTK_ENTRY(m.depart),origine);g_free(origine);
    gtk_entry_set_placeholder_text(GTK_ENTRY(m.depart),"Latitude,longitude");
    gtk_box_pack_start(GTK_BOX(m.side),m.depart,FALSE,FALSE,2);
    GtkWidget *retenir=bouton(m.side,"Départ");
    gtk_button_set_label(GTK_BUTTON(retenir),"Utiliser le lieu sélectionné comme départ");
    gtk_box_pack_start(GTK_BOX(m.side),gtk_label_new("Arrivée"),FALSE,FALSE,2);
    m.arrivee=gtk_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(m.arrivee),"Recherchez ou cliquez un lieu");
    gtk_box_pack_start(GTK_BOX(m.side),m.arrivee,FALSE,FALSE,2);
    GtkWidget *calcul=bouton(m.side,"Itinéraire");
    gtk_button_set_label(GTK_BUTTON(calcul),"Calculer l’itinéraire");
    gtk_style_context_add_class(gtk_widget_get_style_context(calcul),"suggested-action");
    GtkWidget *secondaires=gtk_box_new(GTK_ORIENTATION_HORIZONTAL,2);
    gtk_box_pack_start(GTK_BOX(m.side),secondaires,FALSE,FALSE,12);
    GtkWidget *copy=bouton_icone(secondaires,"edit-copy-symbolic","Copier le lien du lieu");
    g_signal_handlers_disconnect_matched(copy,G_SIGNAL_MATCH_FUNC,0,0,NULL,G_CALLBACK(action),NULL);
    g_signal_connect(copy,"clicked",G_CALLBACK(copier),NULL);
    GtkWidget *fav=bouton_icone(secondaires,"star-new-symbolic","Enregistrer ce lieu");
    g_signal_handlers_disconnect_matched(fav,G_SIGNAL_MATCH_FUNC,0,0,NULL,G_CALLBACK(action),NULL);
    g_signal_connect(fav,"clicked",G_CALLBACK(favoris),GINT_TO_POINTER(1));
    GtkWidget *show=bouton_icone(secondaires,"starred-symbolic","Favoris");
    g_signal_handlers_disconnect_matched(show,G_SIGNAL_MATCH_FUNC,0,0,NULL,G_CALLBACK(action),NULL);
    g_signal_connect(show,"clicked",G_CALLBACK(favoris),NULL);
    bouton_icone(secondaires,"edit-select-all-symbolic","Mesurer");
    bouton_icone(secondaires,"document-save-as-symbolic","Exporter l’image");
    bouton_icone(secondaires,"document-print-symbolic","Imprimer");
    GtkWidget *overlay=gtk_overlay_new();
    gtk_box_pack_start(GTK_BOX(body),overlay,TRUE,TRUE,0);
    m.map=gtk_drawing_area_new();
    gtk_container_add(GTK_CONTAINER(overlay),m.map);
    GtkWidget *controls=gtk_box_new(GTK_ORIENTATION_VERTICAL,4);
    gtk_widget_set_halign(controls,GTK_ALIGN_END);
    gtk_widget_set_valign(controls,GTK_ALIGN_START);
    gtk_widget_set_margin_end(controls,12);
    gtk_widget_set_margin_top(controls,12);
    gtk_overlay_add_overlay(GTK_OVERLAY(overlay),controls);
    gtk_style_context_add_class(gtk_widget_get_style_context(controls),"flottants");
    GtkWidget *zoom_plus=bouton_icone(controls,"zoom-in-symbolic","+");
    gtk_widget_set_tooltip_text(zoom_plus,"Agrandir la carte");
    GtkWidget *zoom_moins=bouton_icone(controls,"zoom-out-symbolic","−");
    gtk_widget_set_tooltip_text(zoom_moins,"Réduire la carte");
    bouton_icone(controls,"go-up-symbolic","Nord");
    m.loc=bouton_icone(controls,"find-location-symbolic","Ma position");
    m.pointer=gtk_label_new("");
    gtk_box_pack_start(GTK_BOX(root),m.pointer,FALSE,FALSE,4);
    gtk_widget_add_events(m.map,GDK_BUTTON_PRESS_MASK|GDK_BUTTON_RELEASE_MASK|GDK_POINTER_MOTION_MASK|GDK_SCROLL_MASK|GDK_SMOOTH_SCROLL_MASK);
    g_signal_connect(m.map,"draw",G_CALLBACK(dessiner),NULL);
    g_signal_connect(m.map,"button-press-event",G_CALLBACK(pression),NULL);
    g_signal_connect(m.map,"button-release-event",G_CALLBACK(relacher),NULL);
    g_signal_connect(m.map,"motion-notify-event",G_CALLBACK(mouvement),NULL);
    g_signal_connect(m.map,"scroll-event",G_CALLBACK(molette),NULL);
    m.pinch=gtk_gesture_zoom_new(m.map);
    g_signal_connect(m.pinch,"scale-changed",G_CALLBACK(pincement),NULL);
    g_signal_connect(m.win,"destroy",G_CALLBACK(fermer),NULL);
    g_timeout_add(16,inertie,NULL);
    gtk_widget_show_all(m.win);
    gtk_widget_set_sensitive(m.loc,FALSE);
    confidentialite(NULL);
    g_timeout_add_seconds(5,confidentialite,NULL);
    gtk_main();
    g_thread_pool_free(m.pool,FALSE,TRUE);
    while(g_main_context_pending(NULL))g_main_context_iteration(NULL,FALSE);
    curl_global_cleanup();
    return 0;
}
