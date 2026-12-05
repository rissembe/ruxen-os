/* Montage Ruxen : le même graphe GES sert à la visionneuse et à l'export. */
#define _GNU_SOURCE
#include "ruxen-photos-common.h"
#include "ruxen-video-editor-modele.h"
#include "ruxen-video-editor-temperature.h"
#include <gdk/gdkkeysyms.h>
#include <ges/ges.h>
#include <gst/app/gstappsink.h>
#include <gst/controller/controller.h>
#include <gst/pbutils/pbutils.h>
#include <gst/video/video.h>
#include <locale.h>
#include <sys/stat.h>
#include <unistd.h>

typedef struct {
    char *chemin, *uri;
    GESUriClipAsset *asset;
    double duree;
    gboolean photo, son, audio;
    int largeur, hauteur;
    GPtrArray *images;
    float onde[256];
} Media;
typedef struct {
    GtkWidget *fenetre, *barre, *pile, *accueil, *recents, *bibliotheque, *frise, *scroll, *video, *apercu,
        *position, *etat, *progres, *inspecteur, *zoom;
    GtkWidget *panneau_biblio, *panneau_inspecteur, *panneau_timeline, *outils_top, *outils_export;
    GtkWidget *lignes[11], *groupe_video, *groupe_titre;
    GtkWidget *champs[24], *texte, *police, *couleur, *rotation, *miroir, *transition, *style, *animation;
    GPtrArray *medias;
    GQueue *attente;
    GHashTable *importes;
    char *argument;
    RxPlan plan;
    RxHistorique historique;
    GArray *selection;
    GESPipeline *pipeline;
    GstElement *source;
    GstElement *sink;
    char *projet, *dossier_export, *cache;
    double tete, px, ancre, origine, gx, gy, rate;
    int actif, poignee;
    gboolean lecture, plein, occupe, ferme, actualise, magnetique, recadrage, source_active, express;
    guint bus, bus_source, revision, imports, retard;
    gboolean sauvegarde, fermeture, seek_attente, chargement, preparation;
    guint generation;
    GCancellable *annulation;
    gint progression;
} Montage;
static Montage v;
static void action(GtkWidget *, gpointer);
static void ouvrir(const char *);
static void importer_chemin(const char *);
static void reconstruire(void);
static void inspecter(void);
static void rafraichir(void);
static void sauvegarder(gboolean);
static void projet_ouvrir(const char *);
static void import_suivant(void);
static void statut(const char *s) { gtk_label_set_text(GTK_LABEL(v.etat), s); }
static Media *media_trouver(const char *chemin) {
    for (guint i = 0; i < v.medias->len; i++) {
        Media *m = g_ptr_array_index(v.medias, i);
        if (!strcmp(m->chemin, chemin))
            return m;
    }
    return NULL;
}
static RxClip *courant(void) {
    return v.actif >= 0 && (size_t)v.actif < v.plan.nombre ? v.plan.clips + v.actif : NULL;
}
static gboolean choisi(guint i) { return i < v.selection->len && g_array_index(v.selection, gboolean, i); }
static void selection_taille(void) {
    guint avant = v.selection->len;
    g_array_set_size(v.selection, v.plan.nombre);
    for (guint i = avant; i < v.selection->len; i++)
        g_array_index(v.selection, gboolean, i) = FALSE;
}
static void choisir(int i, gboolean ajouter) {
    selection_taille();
    if (!ajouter)
        memset(v.selection->data, 0, v.selection->len * sizeof(gboolean));
    v.actif = i;
    if (i >= 0)
        g_array_index(v.selection, gboolean, i) = TRUE;
    inspecter();
}
static void memoriser(void) {
    if (!rx_memoriser(&v.historique, &v.plan))
        statut("Mémoire insuffisante pour annuler cette modification.");
}
static void modifier(void) {
    if (v.magnetique)
        rx_aimanter(&v.plan);
    v.revision++;
    rafraichir();
    reconstruire();
}
static void media_liberer(gpointer p) {
    Media *m = p;
    g_clear_object(&m->asset);
    g_ptr_array_unref(m->images);
    g_free(m->chemin);
    g_free(m->uri);
    g_free(m);
}
static GdkPixbuf *echantillon(GstSample *s) {
    GstVideoInfo info;
    GstVideoFrame f;
    if (!s || !gst_video_info_from_caps(&info, gst_sample_get_caps(s)) ||
        !gst_video_frame_map(&f, &info, gst_sample_get_buffer(s), GST_MAP_READ))
        return NULL;
    int w = GST_VIDEO_INFO_WIDTH(&info), h = GST_VIDEO_INFO_HEIGHT(&info);
    GdkPixbuf *p = gdk_pixbuf_new(GDK_COLORSPACE_RGB, FALSE, 8, w, h);
    for (int y = 0; y < h; y++)
        memcpy(gdk_pixbuf_get_pixels(p) + y * gdk_pixbuf_get_rowstride(p),
               (guchar *)GST_VIDEO_FRAME_PLANE_DATA(&f, 0) + y * GST_VIDEO_FRAME_PLANE_STRIDE(&f, 0), w * 3);
    gst_video_frame_unmap(&f);
    return p;
}
typedef struct {
    char *chemin;
    gint64 date, taille;
} CacheEntree;
static void cache_entree_liberer(gpointer p) {
    CacheEntree *e = p;
    g_free(e->chemin);
    g_free(e);
}
static gint cache_comparer(gconstpointer a, gconstpointer b) {
    const CacheEntree *aa = *(CacheEntree *const *)a, *bb = *(CacheEntree *const *)b;
    return aa->date < bb->date ? -1 : aa->date > bb->date;
}
static void cache_purger(void) {
    GDir *dir = g_dir_open(v.cache, 0, NULL);
    if (!dir)
        return;
    GPtrArray *liste = g_ptr_array_new_with_free_func(cache_entree_liberer);
    const char *nom;
    gint64 total = 0;
    while ((nom = g_dir_read_name(dir)))
        if (g_str_has_suffix(nom, ".jpg") || g_str_has_suffix(nom, ".onde")) {
            char *p = g_build_filename(v.cache, nom, NULL);
            GStatBuf st;
            if (!g_lstat(p, &st) && S_ISREG(st.st_mode)) {
                CacheEntree *e = g_new0(CacheEntree, 1);
                e->chemin = p;
                e->date = st.st_mtime;
                e->taille = st.st_size;
                total += e->taille;
                g_ptr_array_add(liste, e);
            } else
                g_free(p);
        }
    g_dir_close(dir);
    if (total > 256 * 1024 * 1024) {
        g_ptr_array_sort(liste, cache_comparer);
        for (guint i = 0; i < liste->len && total > 192 * 1024 * 1024; i++) {
            CacheEntree *e = g_ptr_array_index(liste, i);
            if (!g_unlink(e->chemin))
                total -= e->taille;
        }
    }
    g_ptr_array_unref(liste);
}
/* Tous les décodages et les accès au cache sont effectués dans ce travailleur. */
static void media_fil(GTask *t, gpointer objet, gpointer data, GCancellable *annulation) {
    (void)objet;
    Media *m = data;
    GError *e = NULL;
    m->asset = ges_uri_clip_asset_request_sync(m->uri, &e);
    if (!m->asset) {
        if (e)
            g_task_return_error(t, e);
        else
            g_task_return_new_error(t, G_IO_ERROR, G_IO_ERROR_FAILED, "Ce média n’est pas reconnu.");
        return;
    }
    m->photo = ges_uri_clip_asset_is_image(m->asset);
    m->duree = m->photo ? 5 : ges_uri_clip_asset_get_duration(m->asset) / (double)GST_SECOND;
    const GList *flux = ges_uri_clip_asset_get_stream_assets(m->asset);
    m->son = TRUE;
    for (const GList *l = flux; l; l = l->next) {
        GstDiscovererStreamInfo *info = ges_uri_source_asset_get_stream_info(l->data);
        if (GST_IS_DISCOVERER_AUDIO_INFO(info))
            m->audio = TRUE;
        if (GST_IS_DISCOVERER_VIDEO_INFO(info)) {
            m->son = FALSE;
            m->largeur = gst_discoverer_video_info_get_width(GST_DISCOVERER_VIDEO_INFO(info));
            m->hauteur = gst_discoverer_video_info_get_height(GST_DISCOVERER_VIDEO_INFO(info));
        }
    }
    if (!isfinite(m->duree) || m->duree <= 0 || m->duree > 86400) {
        g_task_return_new_error(t, G_IO_ERROR, G_IO_ERROR_INVALID_DATA,
                                "Ce média dépasse la durée prise en charge (24 heures).");
        return;
    }
    GStatBuf st = {0};
    g_stat(m->chemin, &st);
    char *signature =
        g_strdup_printf("%s:%lld:%lld", m->chemin, (long long)st.st_size, (long long)st.st_mtime);
    char *cle = g_compute_checksum_for_string(G_CHECKSUM_SHA256, signature, -1);
    g_free(signature);
    g_mkdir_with_parents(v.cache, 0700);
    cache_purger();
    if (!m->son) {
        GstElement *p =
            gst_parse_launch("playbin video-sink=\"videoconvert ! videoscale ! "
                             "video/x-raw,format=RGB,width=144,height=81,pixel-aspect-ratio=1/1 ! appsink "
                             "name=images max-buffers=1 drop=true\" audio-sink=fakesink",
                             NULL);
        if (p) {
            g_object_set(p, "uri", m->uri, NULL);
            GstElement *bin = NULL;
            g_object_get(p, "video-sink", &bin, NULL);
            GstElement *sink = bin && GST_IS_BIN(bin) ? gst_bin_get_by_name(GST_BIN(bin), "images") : NULL;
            gst_element_set_state(p, GST_STATE_PAUSED);
            gst_element_get_state(p, NULL, NULL, 5 * GST_SECOND);
            for (int i = 0; i < (m->photo ? 1 : 8) && !g_cancellable_is_cancelled(annulation); i++) {
                char *f = g_strdup_printf("%s/%s-%d.jpg", v.cache, cle, i);
                GdkPixbuf *image = gdk_pixbuf_new_from_file_at_scale(f, 144, 81, TRUE, NULL);
                if (!image && sink) {
                    if (!m->photo)
                        gst_element_seek_simple(p, GST_FORMAT_TIME,
                                                GST_SEEK_FLAG_FLUSH | GST_SEEK_FLAG_KEY_UNIT,
                                                (gint64)(m->duree * i / 8 * GST_SECOND));
                    GstSample *sample = gst_app_sink_try_pull_preroll(GST_APP_SINK(sink), 2 * GST_SECOND);
                    image = echantillon(sample);
                    if (sample)
                        gst_sample_unref(sample);
                    if (image)
                        gdk_pixbuf_save(image, f, "jpeg", NULL, "quality", "75", NULL);
                }
                if (image)
                    g_ptr_array_add(m->images, image);
                g_free(f);
            }
            gst_element_set_state(p, GST_STATE_NULL);
            if (sink)
                gst_object_unref(sink);
            if (bin)
                gst_object_unref(bin);
            gst_object_unref(p);
        }
    }
    char *onde_cache = g_strdup_printf("%s/%s.onde", v.cache, cle);
    gboolean onde_chargee = FALSE;
    GStatBuf onde_stat;
    if (!g_stat(onde_cache, &onde_stat) && onde_stat.st_size == (gint64)sizeof m->onde) {
        char *contenu = NULL;
        gsize longueur = 0;
        if (g_file_get_contents(onde_cache, &contenu, &longueur, NULL) && longueur == sizeof m->onde) {
            memcpy(m->onde, contenu, sizeof m->onde);
            onde_chargee = TRUE;
            for (int j = 0; j < 256; j++)
                if (!isfinite(m->onde[j]) || m->onde[j] < 0 || m->onde[j] > 1) {
                    memset(m->onde, 0, sizeof m->onde);
                    onde_chargee = FALSE;
                    break;
                }
        }
        g_free(contenu);
    }
    if (m->audio && !onde_chargee) {
        /* 256 pics réels, répartis sur la source ; 32 fenêtres PCM bornées. */
        GstElement *p = gst_parse_launch("uridecodebin name=d d. ! queue ! audioconvert ! audioresample ! "
                                         "audio/x-raw,format=F32LE,channels=1,rate=8000 ! appsink name=onde "
                                         "max-buffers=2 drop=true sync=false",
                                         NULL);
        if (p) {
            GstElement *d = gst_bin_get_by_name(GST_BIN(p), "d"),
                       *sink = gst_bin_get_by_name(GST_BIN(p), "onde");
            g_object_set(d, "uri", m->uri, NULL);
            gst_element_set_state(p, GST_STATE_PAUSED);
            if (gst_element_get_state(p, NULL, NULL, 3 * GST_SECOND) != GST_STATE_CHANGE_FAILURE) {
                for (int i = 0; i < 32 && !g_cancellable_is_cancelled(annulation); i++) {
                    gst_element_seek_simple(p, GST_FORMAT_TIME, GST_SEEK_FLAG_FLUSH | GST_SEEK_FLAG_KEY_UNIT,
                                            (gint64)(m->duree * i / 32 * GST_SECOND));
                    GstSample *s = gst_app_sink_try_pull_preroll(GST_APP_SINK(sink), 150 * GST_MSECOND);
                    GstMapInfo map;
                    if (s && gst_buffer_map(gst_sample_get_buffer(s), &map, GST_MAP_READ)) {
                        const float *pcm = (const float *)map.data;
                        size_t n = map.size / sizeof(float);
                        for (size_t j = 0; j < n; j++) {
                            int b = i * 8 + (int)(j * 8 / MAX(n, 1));
                            m->onde[b] = fmaxf(m->onde[b], fminf(1, fabsf(pcm[j])));
                        }
                        gst_buffer_unmap(gst_sample_get_buffer(s), &map);
                    }
                    if (s)
                        gst_sample_unref(s);
                }
            }
            gst_element_set_state(p, GST_STATE_NULL);
            gst_object_unref(d);
            gst_object_unref(sink);
            gst_object_unref(p);
        }
    }
    if (m->audio && !onde_chargee)
        g_file_set_contents(onde_cache, (const char *)m->onde, sizeof m->onde, NULL);
    g_free(onde_cache);
    g_free(cle);
    if (!g_task_return_error_if_cancelled(t))
        g_task_return_boolean(t, TRUE);
}
static void ajouter_media(Media *m) {
    memoriser();
    RxClip c = rx_clip_defaut();
    g_strlcpy(c.chemin, m->chemin, sizeof c.chemin);
    c.duree = m->photo ? 86400 : m->duree;
    c.fin = m->duree;
    c.piste = m->son ? 2 : 0;
    c.position = v.tete;
    if (!rx_ajouter(&v.plan, c))
        return;
    choisir((int)v.plan.nombre - 1, FALSE);
    gtk_stack_set_visible_child_name(GTK_STACK(v.pile), "montage");
    modifier();
}
static void glisser_media(GtkWidget *w, GdkDragContext *ctx, GtkSelectionData *d, guint info, guint temps,
                          gpointer data) {
    (void)w;
    (void)ctx;
    (void)info;
    (void)temps;
    Media *m = data;
    gtk_selection_data_set(d, gdk_atom_intern_static_string("application/x-ruxen-media"), 8,
                           (const guchar *)m->chemin, strlen(m->chemin));
}
static void bibliotheque_activer(GtkFlowBox *box, GtkFlowBoxChild *row, gpointer data) {
    (void)box;
    (void)data;
    Media *m = g_object_get_data(G_OBJECT(row), "media");
    if (!m)
        return;
    gst_element_set_state(GST_ELEMENT(v.pipeline), GST_STATE_PAUSED);
    if (!v.source)
        return;
    gst_element_set_state(v.source, GST_STATE_NULL);
    g_object_set(v.source, "uri", m->uri, NULL);
    gtk_stack_set_visible_child_name(GTK_STACK(v.video), "source");
    v.source_active = TRUE;
    gst_element_set_state(v.source, GST_STATE_PLAYING);
    statut("Source · cliquez sur la frise pour revenir au montage.");
}
static void media_fin(GObject *o, GAsyncResult *r, gpointer data) {
    (void)o;
    (void)data;
    GTask *t = G_TASK(r);
    GError *e = NULL;
    gboolean ok = g_task_propagate_boolean(t, &e);
    if (v.ferme) {
        g_clear_error(&e);
        return;
    }
    v.imports--;
    if (ok) {
        Media *original = g_task_get_task_data(t);
        Media *m = g_memdup2(original, sizeof *m);
        m->asset = g_object_ref(original->asset);
        m->images = g_ptr_array_ref(original->images);
        m->chemin = g_strdup(original->chemin);
        m->uri = g_strdup(original->uri);
        g_ptr_array_add(v.medias, m);
        GtkWidget *row = gtk_flow_box_child_new(), *b = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
        if (m->images->len)
            gtk_box_pack_start(GTK_BOX(b), gtk_image_new_from_pixbuf(g_ptr_array_index(m->images, 0)), FALSE,
                               FALSE, 0);
        else
            gtk_box_pack_start(GTK_BOX(b), gtk_image_new_from_icon_name(m->son ? "audio-x-generic-symbolic" : "video-x-generic-symbolic", GTK_ICON_SIZE_DIALOG), FALSE, FALSE, 0);
        char *base = g_filename_display_basename(m->chemin), *texte = g_strdup_printf("%s\n%s · %.1f s", base,
                                                                                      m->photo ? "Photo"
                                                                                      : m->son ? "Son"
                                                                                               : "Vidéo",
                                                                                      m->duree);
        GtkWidget *label = gtk_label_new(texte);
        gtk_label_set_ellipsize(GTK_LABEL(label), PANGO_ELLIPSIZE_MIDDLE);
        gtk_label_set_xalign(GTK_LABEL(label), 0);
        gtk_label_set_max_width_chars(GTK_LABEL(label), 16);
        gtk_box_pack_start(GTK_BOX(b), label, TRUE, TRUE, 0);
        gtk_container_add(GTK_CONTAINER(row), b);
        gtk_container_add(GTK_CONTAINER(v.bibliotheque), row);
        g_object_set_data(G_OBJECT(row), "media", m);
        GtkTargetEntry cible = {"application/x-ruxen-media", GTK_TARGET_SAME_APP, 0};
        gtk_drag_source_set(row, GDK_BUTTON1_MASK, &cible, 1, GDK_ACTION_COPY);
        g_signal_connect(row, "drag-data-get", G_CALLBACK(glisser_media), m);
        gtk_widget_show_all(row);
        g_free(base);
        g_free(texte);
        if (v.express || (v.argument && !strcmp(v.argument, m->chemin))) {
            ajouter_media(m);
            if (!m->son && v.plan.nombre > 1) {
                RxClip *c = courant();
                c->transition = 1;
                c->liaison = .5;
                modifier();
            }
        }
        statut("Média prêt · glissez-le sur une piste pour commencer.");
    } else {
        Media *m = g_task_get_task_data(t);
        g_hash_table_remove(v.importes, m->chemin);
        rx_erreur(v.fenetre, "Impossible d’importer ce média.", e ? e->message : "");
        g_clear_error(&e);
    }
    if (v.imports)
        import_suivant();
    else {
        v.express = FALSE;
        inspecter();
        reconstruire();
    }
}
static void import_suivant(void) {
    Media *m = g_queue_pop_head(v.attente);
    if (!m)
        return;
    GTask *t = g_task_new(NULL, v.annulation, media_fin, NULL);
    g_task_set_task_data(t, m, media_liberer);
    g_task_run_in_thread(t, media_fil);
    g_object_unref(t);
}
static void ouvrir(const char *chemin) {
    if (v.occupe)
        return;
    if (g_str_has_suffix(chemin, ".rxmontage")) {
        projet_ouvrir(chemin);
        return;
    }
    importer_chemin(chemin);
}
static void importer_chemin(const char *chemin) {
    if (v.occupe)
        return;
    if (v.medias->len + v.imports >= 128) {
        statut("La bibliothèque est limitée à 128 médias par session.");
        return;
    }
    char *canon = g_canonicalize_filename(chemin, NULL);
    if (strlen(canon) >= sizeof(((RxClip *)0)->chemin)) {
        g_free(canon);
        statut("Le chemin de ce média est trop long.");
        return;
    }
    if (g_hash_table_contains(v.importes, canon)) {
        g_free(canon);
        return;
    }
    g_hash_table_add(v.importes, g_strdup(canon));
    Media *m = g_new0(Media, 1);
    m->chemin = canon;
    m->uri = g_filename_to_uri(canon, NULL, NULL);
    m->images = g_ptr_array_new_with_free_func(g_object_unref);
    if (!m->uri) {
        media_liberer(m);
        return;
    }
    v.imports++;
    g_queue_push_tail(v.attente, m);
    if (v.imports == 1)
        import_suivant();
    statut("Préparation des médias en arrière-plan…");
}
static gboolean effet(GESClip *clip, const char *description, GError **e) {
    GESEffect *f = ges_effect_new(description);
    if (f && ges_container_add(GES_CONTAINER(clip), GES_TIMELINE_ELEMENT(f)))
        return TRUE;
    if (f)
        g_object_unref(f);
    g_set_error(e, G_IO_ERROR, G_IO_ERROR_NOT_SUPPORTED, "Cet effet n’est pas disponible : %s", description);
    return FALSE;
}
/* Courbes dans le temps de la source, selon le contrat GES des propriétés contrôlées. */
static void courbe(GESTrackElement *el, const char *propriete, double debut, double duree, double fondu,
                   double niveau, gboolean entree) {
    GstControlSource *s = gst_interpolation_control_source_new();
    g_object_set(s, "mode", GST_INTERPOLATION_MODE_LINEAR, NULL);
    GstTimedValueControlSource *t = GST_TIMED_VALUE_CONTROL_SOURCE(s);
    double f = fmin(fondu, duree / 2);
    gst_timed_value_control_source_set(t, (guint64)(debut * GST_SECOND), entree && f > 0 ? 0 : niveau);
    if (f > 0) {
        gst_timed_value_control_source_set(t, (guint64)((debut + f) * GST_SECOND), niveau);
        gst_timed_value_control_source_set(t, (guint64)((debut + duree - f) * GST_SECOND), niveau);
    }
    gst_timed_value_control_source_set(t, (guint64)((debut + duree) * GST_SECOND), f > 0 ? 0 : niveau);
    ges_track_element_set_control_source(el, s, propriete, "direct");
    gst_object_unref(s);
}
static gboolean effets_clip(GESClip *clip, const RxClip *c, Media *m, int hauteur, gboolean audio_seul,
                            GError **e) {
    char desc[512];
    if (c->piste != 1) {
        if (c->vitesse != 1) {
            if (c->piste == 0 && !m->son && !audio_seul) {
                g_snprintf(desc, sizeof desc, "videorate rate=%.8g", c->vitesse);
                if (!effet(clip, desc, e))
                    return FALSE;
            }
            if (m->audio) {
                g_snprintf(desc, sizeof desc, "pitch tempo=%.8g", c->vitesse);
                if (!effet(clip, desc, e))
                    return FALSE;
            }
        }
        if (c->piste == 0 && !m->son && !audio_seul) {
            if (c->rotation) {
                g_snprintf(desc, sizeof desc, "videoflip method=%d", c->rotation);
                if (!effet(clip, desc, e))
                    return FALSE;
            }
            if (c->miroir && !effet(clip, "videoflip method=4", e))
                return FALSE;
            if (c->gauche || c->droite || c->haut || c->bas) {
                g_snprintf(desc, sizeof desc, "videocrop left=%d right=%d top=%d bottom=%d",
                           (int)(c->gauche * m->largeur), (int)(c->droite * m->largeur),
                           (int)(c->haut * m->hauteur), (int)(c->bas * m->hauteur));
                if (!effet(clip, desc, e))
                    return FALSE;
            }
            g_snprintf(desc, sizeof desc, "videobalance brightness=%.8g contrast=%.8g saturation=%.8g",
                       c->luminosite, c->contraste, c->saturation);
            if (!effet(clip, desc, e))
                return FALSE;
            if (c->temperature) {
                g_snprintf(desc, sizeof desc,
                           "videoconvert ! ruxentemperature temperature=%.8g ! videoconvert", c->temperature);
                if (!effet(clip, desc, e))
                    return FALSE;
            }
        }
    }
    GList *enfants = ges_container_get_children(GES_CONTAINER(clip), FALSE);
    for (GList *l = enfants; l; l = l->next) {
        if (GES_IS_AUDIO_SOURCE(l->data))
            courbe(GES_TRACK_ELEMENT(l->data), "volume", c->debut, c->fin - c->debut, c->fondu * c->vitesse,
                   c->volume, FALSE);
        if (GES_IS_VIDEO_SOURCE(l->data) && c->piste == 1 && c->animation == 1)
            courbe(GES_TRACK_ELEMENT(l->data), "alpha", 0, rx_longueur(c), .5, 1, TRUE);
    }
    if (c->piste == 1 && c->animation == 2)
        for (GList *l = enfants; l; l = l->next)
            if (GES_IS_VIDEO_SOURCE(l->data)) {
                GstControlSource *source = gst_interpolation_control_source_new();
                g_object_set(source, "mode", GST_INTERPOLATION_MODE_LINEAR, NULL);
                GstTimedValueControlSource *t = GST_TIMED_VALUE_CONTROL_SOURCE(source);
                gst_timed_value_control_source_set(t, 0, hauteur);
                gst_timed_value_control_source_set(t, (guint64)(rx_longueur(c) * GST_SECOND), -hauteur);
                ges_track_element_set_control_source(GES_TRACK_ELEMENT(l->data), source, "posy", "direct");
                gst_object_unref(source);
            }
    g_list_free_full(enfants, g_object_unref);
    return TRUE;
}
typedef struct {
    RxPlan plan;
    GPtrArray *medias;
    char *destination, *temp;
    int largeur, hauteur;
    gboolean mp4, audio, petit;
} Export;
static Media *export_media(Export *ex, const char *chemin) {
    for (guint i = 0; i < ex->medias->len; i++) {
        Media *m = g_ptr_array_index(ex->medias, i);
        if (!strcmp(m->chemin, chemin))
            return m;
    }
    return NULL;
}
/* Animation des sources aux jonctions, sans copie des images sur le fil GTK. */
static void animation_jonction(GESClip *clip, const RxClip *c, double entree, int type_entree, double sortie,
                               int type_sortie, int largeur) {
    if (c->piste != 0)
        return;
    GList *enfants = ges_container_get_children(GES_CONTAINER(clip), FALSE);
    for (GList *l = enfants; l; l = l->next)
        if (GES_IS_VIDEO_SOURCE(l->data)) {
            if (type_entree == 2 || type_sortie == 2) {
                GstControlSource *s = gst_interpolation_control_source_new();
                g_object_set(s, "mode", GST_INTERPOLATION_MODE_LINEAR, NULL);
                GstTimedValueControlSource *t = GST_TIMED_VALUE_CONTROL_SOURCE(s);
                gst_timed_value_control_source_set(t, (guint64)(c->debut * GST_SECOND),
                                                   type_entree == 2 ? 0 : 1);
                if (type_entree == 2 && entree > 0) {
                    gst_timed_value_control_source_set(
                        t, (guint64)((c->debut + entree * c->vitesse / 2) * GST_SECOND), 0);
                    gst_timed_value_control_source_set(
                        t, (guint64)((c->debut + entree * c->vitesse) * GST_SECOND), 1);
                }
                if (type_sortie == 2 && sortie > 0) {
                    gst_timed_value_control_source_set(
                        t, (guint64)((c->fin - sortie * c->vitesse) * GST_SECOND), 1);
                    gst_timed_value_control_source_set(
                        t, (guint64)((c->fin - sortie * c->vitesse / 2) * GST_SECOND), 0);
                }
                gst_timed_value_control_source_set(t, (guint64)(c->fin * GST_SECOND),
                                                   type_sortie == 2 ? 0 : 1);
                ges_track_element_set_control_source(GES_TRACK_ELEMENT(l->data), s, "alpha", "direct");
                gst_object_unref(s);
            }
            if (type_entree == 3 || type_sortie == 3) {
                GstControlSource *s = gst_interpolation_control_source_new();
                g_object_set(s, "mode", GST_INTERPOLATION_MODE_LINEAR, NULL);
                GstTimedValueControlSource *t = GST_TIMED_VALUE_CONTROL_SOURCE(s);
                gst_timed_value_control_source_set(t, (guint64)(c->debut * GST_SECOND),
                                                   type_entree == 3 ? largeur : 0);
                if (type_entree == 3 && entree > 0)
                    gst_timed_value_control_source_set(
                        t, (guint64)((c->debut + entree * c->vitesse) * GST_SECOND), 0);
                if (type_sortie == 3 && sortie > 0)
                    gst_timed_value_control_source_set(
                        t, (guint64)((c->fin - sortie * c->vitesse) * GST_SECOND), 0);
                gst_timed_value_control_source_set(t, (guint64)(c->fin * GST_SECOND),
                                                   type_sortie == 3 ? -largeur : 0);
                ges_track_element_set_control_source(GES_TRACK_ELEMENT(l->data), s, "posx", "direct");
                gst_object_unref(s);
            }
        }
    g_list_free_full(enfants, g_object_unref);
}
static GESTimeline *construire(Export *ex, GError **e) {
    GESTimeline *t = ges_timeline_new();
    GESLayer *pistes[3];
    GESClip **rendu = g_new0(GESClip *, ex->plan.nombre);
    if (!ex->audio) {
        GESTrack *video = GES_TRACK(ges_video_track_new());
        GstCaps *caps = gst_caps_new_simple("video/x-raw", "width", G_TYPE_INT, ex->largeur, "height",
                                            G_TYPE_INT, ex->hauteur, "framerate", GST_TYPE_FRACTION, 30, 1,
                                            "pixel-aspect-ratio", GST_TYPE_FRACTION, 1, 1, NULL);
        ges_track_set_restriction_caps(video, caps);
        gst_caps_unref(caps);
        ges_timeline_add_track(t, video);
    }
    ges_timeline_add_track(t, GES_TRACK(ges_audio_track_new()));
    for (int i = 0; i < 3; i++) {
        pistes[i] = ges_layer_new();
        ges_layer_set_priority(pistes[i], i == 1 ? 0 : i == 0 ? 1 : 2);
        ges_timeline_add_layer(t, pistes[i]);
        ges_layer_set_auto_transition(pistes[i], TRUE);
    }
    for (size_t i = 0; i < ex->plan.nombre; i++) {
        RxClip *c = ex->plan.clips + i;
        GESClip *clip = NULL;
        if (c->piste == 1) {
            if (ex->audio)
                continue;
            GESTitleClip *titre = ges_title_clip_new();
            if (!titre) {
                g_set_error_literal(e, G_IO_ERROR, G_IO_ERROR_FAILED, "Le titre ne peut pas être créé.");
                goto erreur;
            }
            char *font = g_strdup_printf("%s %.0f", c->police, c->taille * ex->hauteur / 1080.);
            g_object_set(titre, "text", c->texte, "font-desc", font, "color", c->couleur, "halignment",
                         GES_TEXT_HALIGN_POSITION, "valignment", GES_TEXT_VALIGN_POSITION, "xpos", c->x,
                         "ypos", c->y, NULL);
            g_free(font);
            clip = GES_CLIP(titre);
            ges_timeline_element_set_start(GES_TIMELINE_ELEMENT(clip), (guint64)(c->position * GST_SECOND));
            ges_timeline_element_set_duration(GES_TIMELINE_ELEMENT(clip),
                                              (guint64)(rx_longueur(c) * GST_SECOND));
            if (!ges_layer_add_clip(pistes[1], clip)) {
                g_object_unref(clip);
                clip = NULL;
            }
        } else {
            Media *m = export_media(ex, c->chemin);
            if (!m) {
                g_set_error(e, G_IO_ERROR, G_IO_ERROR_NOT_FOUND, "Média manquant : %s", c->chemin);
                goto erreur;
            }
            if (ex->audio && !m->audio)
                continue;
            GESTrackType types = ex->audio || c->piste == 2 || m->son ? GES_TRACK_TYPE_AUDIO
                                 : !m->audio                          ? GES_TRACK_TYPE_VIDEO
                                             : GES_TRACK_TYPE_AUDIO | GES_TRACK_TYPE_VIDEO;
            clip = ges_layer_add_asset(pistes[c->piste], GES_ASSET(m->asset),
                                       (guint64)(c->position * GST_SECOND), (guint64)(c->debut * GST_SECOND),
                                       (guint64)((c->fin - c->debut) * GST_SECOND), types);
            if (clip && !effets_clip(clip, c, m, ex->hauteur, ex->audio, e))
                goto erreur;
            if (clip && !ges_timeline_element_set_duration(GES_TIMELINE_ELEMENT(clip),
                                                           (guint64)(rx_longueur(c) * GST_SECOND))) {
                g_set_error_literal(e, G_IO_ERROR, G_IO_ERROR_FAILED,
                                    "La vitesse ne peut pas être appliquée.");
                goto erreur;
            }
        }
        if (!clip) {
            g_set_error_literal(e, G_IO_ERROR, G_IO_ERROR_FAILED,
                                "Un clip ne peut pas être placé sur cette piste.");
            goto erreur;
        }
        rendu[i] = clip;
        if (c->piste == 1 && !effets_clip(clip, c, NULL, ex->hauteur, ex->audio, e))
            goto erreur;
    }
    for (size_t i = 0; i < ex->plan.nombre; i++)
        if (rendu[i]) {
            RxClip *c = ex->plan.clips + i;
            double entree = 0, sortie = 0;
            int te = 0, ts = 0;
            for (size_t j = 0; j < i; j++)
                if (ex->plan.clips[j].piste == c->piste) {
                    RxClip *p = ex->plan.clips + j;
                    entree = MAX(0, p->position + rx_longueur(p) - c->position);
                    te = entree > 0 ? c->transition : 0;
                }
            for (size_t j = i + 1; j < ex->plan.nombre; j++)
                if (ex->plan.clips[j].piste == c->piste) {
                    RxClip *p = ex->plan.clips + j;
                    sortie = MAX(0, c->position + rx_longueur(c) - p->position);
                    ts = sortie > 0 ? p->transition : 0;
                    break;
                }
            animation_jonction(rendu[i], c, entree, te, sortie, ts, ex->largeur);
        }
    /* Les transitions automatiques GES suivent les chevauchements du modèle. */
    for (int k = 0; k < 3; k++) {
        GList *clips = ges_layer_get_clips(pistes[k]);
        for (GList *l = clips; l; l = l->next)
            if (GES_IS_TRANSITION_CLIP(l->data)) {
                guint64 start = ges_timeline_element_get_start(GES_TIMELINE_ELEMENT(l->data));
                int type = 1;
                for (size_t j = 0; j < ex->plan.nombre; j++) {
                    RxClip *c = ex->plan.clips + j;
                    if (c->piste == k && fabs(c->position - start / (double)GST_SECOND) < .02) {
                        type = c->transition;
                        break;
                    }
                }
                /* Les noms sont les identifiants GES, jamais des libellés d'interface. */
                GEnumClass *klass = g_type_class_ref(GES_VIDEO_STANDARD_TRANSITION_TYPE_TYPE);
                const char *nom = type == 4 ? "bar-wipe-lr" : "crossfade";
                GEnumValue *val = g_enum_get_value_by_nick(klass, nom);
                if (val)
                    g_object_set(l->data, "vtype", val->value, NULL);
                g_type_class_unref(klass);
            }
        g_list_free_full(clips, g_object_unref);
    }
    ges_timeline_commit(t);
    g_free(rendu);
    return t;
erreur:
    g_free(rendu);
    gst_object_unref(t);
    return NULL;
}
static gboolean bus_message(GstBus *b, GstMessage *m, gpointer d) {
    (void)b;
    (void)d;
    if (v.ferme)
        return G_SOURCE_REMOVE;
    if (GST_MESSAGE_TYPE(m) == GST_MESSAGE_ERROR) {
        GError *e = NULL;
        gst_message_parse_error(m, &e, NULL);
        statut("L’aperçu ne peut pas être lu.");
        rx_erreur(v.fenetre, "Impossible de lire le montage.", e ? e->message : "");
        g_clear_error(&e);
        v.lecture = FALSE;
    }
    if (GST_MESSAGE_TYPE(m) == GST_MESSAGE_ASYNC_DONE && v.seek_attente) {
        v.seek_attente = FALSE;
        gst_element_seek_simple(GST_ELEMENT(v.pipeline), GST_FORMAT_TIME,
                                GST_SEEK_FLAG_FLUSH | GST_SEEK_FLAG_ACCURATE, (gint64)(v.tete * GST_SECOND));
    }
    if (GST_MESSAGE_TYPE(m) == GST_MESSAGE_EOS) {
        v.lecture = FALSE;
        gst_element_set_state(GST_ELEMENT(v.pipeline), GST_STATE_PAUSED);
    }
    return G_SOURCE_CONTINUE;
}
static gboolean source_message(GstBus *b, GstMessage *message, gpointer data) {
    (void)b;
    (void)data;
    if (v.ferme)
        return G_SOURCE_REMOVE;
    if (v.source_active && GST_MESSAGE_TYPE(message) == GST_MESSAGE_ERROR) {
        GError *e = NULL;
        gst_message_parse_error(message, &e, NULL);
        rx_erreur(v.fenetre, "Impossible de lire cette source.", e ? e->message : "");
        g_clear_error(&e);
        gst_element_set_state(v.source, GST_STATE_PAUSED);
    }
    if (v.source_active && GST_MESSAGE_TYPE(message) == GST_MESSAGE_EOS)
        gst_element_set_state(v.source, GST_STATE_PAUSED);
    return G_SOURCE_CONTINUE;
}
static void quitter_source(void) {
    if (v.source_active) {
        gst_element_set_state(v.source, GST_STATE_NULL);
        v.source_active = FALSE;
        gtk_stack_set_visible_child_name(GTK_STACK(v.video), "montage");
    }
}
static void aller(double t) {
    quitter_source();
    v.tete = CLAMP(t, 0, rx_duree(&v.plan));
    gst_element_seek_simple(GST_ELEMENT(v.pipeline), GST_FORMAT_TIME,
                            GST_SEEK_FLAG_FLUSH | GST_SEEK_FLAG_ACCURATE, (gint64)(v.tete * GST_SECOND));
    gtk_widget_queue_draw(v.frise);
}
typedef struct {
    Export export;
    guint generation;
} ApercuTravail;
static void apercu_demarrer(void);
static void apercu_liberer(gpointer p) {
    ApercuTravail *t = p;
    rx_plan_liberer(&t->export.plan);
    g_ptr_array_unref(t->export.medias);
    g_free(t);
}
static void apercu_fil(GTask *t, gpointer objet, gpointer data, GCancellable *annulation) {
    (void)objet;
    (void)annulation;
    ApercuTravail *travail = data;
    GError *e = NULL;
    GESTimeline *timeline = construire(&travail->export, &e);
    if (timeline)
        g_task_return_pointer(t, timeline, (GDestroyNotify)gst_object_unref);
    else if (e)
        g_task_return_error(t, e);
    else
        g_task_return_new_error(t, G_IO_ERROR, G_IO_ERROR_FAILED, "Le montage ne peut pas être préparé.");
}
static void apercu_fin(GObject *objet, GAsyncResult *r, gpointer data) {
    (void)objet;
    (void)data;
    GTask *t = G_TASK(r);
    ApercuTravail *travail = g_task_get_task_data(t);
    GError *e = NULL;
    GESTimeline *timeline = g_task_propagate_pointer(t, &e);
    v.preparation = FALSE;
    if (v.ferme) {
        if (timeline)
            gst_object_unref(timeline);
        g_clear_error(&e);
        return;
    }
    if (travail->generation != v.generation || v.imports) {
        if (timeline)
            gst_object_unref(timeline);
        g_clear_error(&e);
        if (!v.imports)
            apercu_demarrer();
        return;
    }
    if (e) {
        rx_erreur(v.fenetre, "Le montage ne peut pas être préparé.", e->message);
        g_error_free(e);
        return;
    }
    v.lecture = FALSE;
    if (v.bus) {
        g_source_remove(v.bus);
        v.bus = 0;
    }
    gst_element_set_state(GST_ELEMENT(v.pipeline), GST_STATE_NULL);
    gst_object_unref(v.pipeline);
    v.pipeline = ges_pipeline_new();
    g_object_set(v.pipeline, "video-sink", v.sink, NULL);
    ges_pipeline_set_mode(v.pipeline, GES_PIPELINE_MODE_PREVIEW);
    if (ges_pipeline_set_timeline(v.pipeline, timeline)) {
        v.seek_attente = TRUE;
        gst_element_set_state(GST_ELEMENT(v.pipeline), GST_STATE_PAUSED);
    } else {
        gst_object_unref(timeline);
        statut("Le montage ne peut pas être affiché.");
    }
    GstBus *bus = gst_element_get_bus(GST_ELEMENT(v.pipeline));
    v.bus = gst_bus_add_watch(bus, bus_message, NULL);
    gst_object_unref(bus);
}
static void apercu_demarrer(void) {
    if (v.ferme || v.imports || v.preparation || v.chargement || !v.plan.nombre)
        return;
    ApercuTravail *t = g_new0(ApercuTravail, 1);
    t->generation = v.generation;
    t->export.largeur = 960;
    t->export.hauteur = 540;
    if (!rx_plan_copier(&t->export.plan, &v.plan)) {
        g_free(t);
        statut("Mémoire insuffisante pour préparer l’aperçu.");
        return;
    }
    /* Les médias restent immuables et vivants pendant toute la session. Le tableau est privé. */
    t->export.medias = g_ptr_array_new();
    for (guint i = 0; i < v.medias->len; i++)
        g_ptr_array_add(t->export.medias, g_ptr_array_index(v.medias, i));
    if (v.recadrage && v.actif >= 0 && (size_t)v.actif < t->export.plan.nombre) {
        RxClip *c = t->export.plan.clips + v.actif;
        c->gauche = c->droite = c->haut = c->bas = 0;
    }
    v.preparation = TRUE;
    GTask *task = g_task_new(NULL, NULL, apercu_fin, NULL);
    g_task_set_task_data(task, t, apercu_liberer);
    g_task_run_in_thread(task, apercu_fil);
    g_object_unref(task);
}
static void reconstruire(void) {
    if (v.ferme)
        return;
    v.generation++;
    quitter_source();
    v.lecture = FALSE;
    gst_element_set_state(GST_ELEMENT(v.pipeline), GST_STATE_PAUSED);
    if (!v.plan.nombre) {
        if (v.bus) {
            g_source_remove(v.bus);
            v.bus = 0;
        }
        gst_element_set_state(GST_ELEMENT(v.pipeline), GST_STATE_NULL);
        gst_object_unref(v.pipeline);
        v.pipeline = ges_pipeline_new();
        g_object_set(v.pipeline, "video-sink", v.sink, NULL);
        return;
    }
    apercu_demarrer();
}
static void arrondi(cairo_t *cr, double x, double y, double w, double h) {
    double r = 8;
    w = MAX(w, 2);
    r = MIN(r, w / 2);
    cairo_new_sub_path(cr);
    cairo_arc(cr, x + w - r, y + r, r, -G_PI / 2, 0);
    cairo_arc(cr, x + w - r, y + h - r, r, 0, G_PI / 2);
    cairo_arc(cr, x + r, y + h - r, r, G_PI / 2, G_PI);
    cairo_arc(cr, x + r, y + r, r, G_PI, 3 * G_PI / 2);
    cairo_close_path(cr);
}
static void dessiner_texte(cairo_t *cr, double x, double y, const char *s) {
    cairo_move_to(cr, x, y);
    cairo_show_text(cr, s);
}
static gboolean dessiner(GtkWidget *w, cairo_t *cr, gpointer data) {
    (void)data;
    double largeur = gtk_widget_get_allocated_width(w);
    double cx1, cy1, cx2, cy2;
    cairo_clip_extents(cr, &cx1, &cy1, &cx2, &cy2);
    (void)cy1;
    (void)cy2;
    cairo_set_source_rgb(cr, .106, .114, .141);
    cairo_paint(cr);
    cairo_select_font_face(cr, "Manrope", CAIRO_FONT_SLANT_NORMAL, CAIRO_FONT_WEIGHT_NORMAL);
    cairo_set_font_size(cr, 12);
    const char *noms[] = {"Vidéo", "Titres", "Musique / Son"};
    for (int k = 0; k < 3; k++) {
        cairo_set_source_rgb(cr, .13, .14, .18);
        cairo_rectangle(cr, 0, 36 + k * 86, largeur, 80);
        cairo_fill(cr);
        cairo_set_source_rgb(cr, .85, .85, .88);
        dessiner_texte(cr, 8, 56 + k * 86, noms[k]);
    }
    double pas = v.px < 15 ? 10 : v.px < 40 ? 5 : v.px < 100 ? 1 : .5;
    for (double t = MAX(0, floor((cx1 - 120) / v.px / pas) * pas); t < (cx2 - 120) / v.px; t += pas) {
        double x = 120 + t * v.px;
        cairo_set_source_rgba(cr, 1, 1, 1, .12);
        cairo_move_to(cr, x, 25);
        cairo_line_to(cr, x, 294);
        cairo_stroke(cr);
        char s[32];
        g_snprintf(s, sizeof s, "%.1f s", t);
        cairo_set_source_rgb(cr, .7, .7, .74);
        dessiner_texte(cr, x + 3, 18, s);
    }
    for (size_t i = 0; i < v.plan.nombre; i++) {
        RxClip *c = v.plan.clips + i;
        double x = 120 + c->position * v.px, y = 40 + c->piste * 86, ww = rx_longueur(c) * v.px;
        if (x + ww < cx1 || x > cx2)
            continue;
        cairo_save(cr);
        arrondi(cr, x, y, ww, 70);
        cairo_clip(cr);
        cairo_set_source_rgb(cr,
                             c->piste == 0   ? .89
                             : c->piste == 1 ? .48
                                             : .18,
                             c->piste == 0   ? .61
                             : c->piste == 1 ? .40
                                             : .43,
                             c->piste == 0   ? .18
                             : c->piste == 1 ? .65
                                             : .38);
        cairo_paint(cr);
        Media *m = media_trouver(c->chemin);
        if (m && m->images->len && c->piste == 0) {
            for (double dx = MAX(0, floor((cx1 - x) / 96) * 96); dx < MIN(ww, cx2 - x); dx += 96) {
                double s = c->debut + dx / v.px * c->vitesse;
                guint j = MIN(m->images->len - 1, (guint)(s / m->duree * m->images->len));
                GdkPixbuf *p = g_ptr_array_index(m->images, j);
                cairo_save(cr);
                cairo_rectangle(cr, x + dx, y + 22, MIN(96, ww - dx), 48);
                cairo_clip(cr);
                cairo_translate(cr, x + dx, y + 22);
                cairo_scale(cr, 96. / gdk_pixbuf_get_width(p), 48. / gdk_pixbuf_get_height(p));
                gdk_cairo_set_source_pixbuf(cr, p, 0, 0);
                cairo_paint(cr);
                cairo_restore(cr);
            }
        }
        if (m && c->piste == 2) {
            cairo_set_source_rgba(cr, .8, 1, .87, .8);
            for (double dx = MAX(2, cx1 - x); dx < MIN(ww, cx2 - x); dx += 3) {
                double s = c->debut + dx / v.px * c->vitesse;
                int j = CLAMP((int)(s / m->duree * 256), 0, 255);
                double a = m->onde[j] * 22;
                cairo_rectangle(cr, x + dx, y + 45 - a, 2, MAX(1, a * 2));
            }
            cairo_fill(cr);
        }
        char *base = c->piste == 1 ? g_strdup(c->texte) : g_filename_display_basename(c->chemin);
        cairo_set_source_rgba(cr, 0, 0, 0, .4);
        cairo_rectangle(cr, x, y, ww, 22);
        cairo_fill(cr);
        cairo_set_source_rgb(cr, 1, 1, 1);
        dessiner_texte(cr, x + 8, y + 16, base);
        g_free(base);
        if (c->transition) {
            cairo_set_source_rgba(cr, .89, .61, .18, .7);
            cairo_rectangle(cr, x, y, c->liaison * v.px, 70);
            cairo_fill(cr);
        }
        cairo_restore(cr);
        cairo_set_source_rgb(cr, choisi(i) ? .89 : .45, choisi(i) ? .61 : .49, choisi(i) ? .18 : .55);
        cairo_set_line_width(cr, choisi(i) ? 3 : 1);
        arrondi(cr, x, y, ww, 70);
        cairo_stroke(cr);
        if (choisi(i)) {
            cairo_rectangle(cr, x + 2, y + 22, 4, 26);
            cairo_rectangle(cr, x + ww - 6, y + 22, 4, 26);
            cairo_fill(cr);
        }
    }
    double x = 120 + v.tete * v.px;
    cairo_set_source_rgb(cr, .96, .68, .26);
    cairo_set_line_width(cr, 2);
    cairo_move_to(cr, x, 23);
    cairo_line_to(cr, x, 298);
    cairo_stroke(cr);
    cairo_move_to(cr, x - 6, 23);
    cairo_line_to(cr, x + 6, 23);
    cairo_line_to(cr, x, 32);
    cairo_fill(cr);
    return FALSE;
}
static int toucher(double x, double y) {
    for (int i = (int)v.plan.nombre - 1; i >= 0; i--) {
        RxClip *c = v.plan.clips + i;
        if (y >= 40 + c->piste * 86 && y <= 110 + c->piste * 86 && x >= 120 + c->position * v.px &&
            x <= 120 + (c->position + rx_longueur(c)) * v.px)
            return i;
    }
    return -1;
}
static gboolean clic(GtkWidget *w, GdkEventButton *e, gpointer d) {
    (void)w;
    (void)d;
    if (e->button != 1 || v.occupe)
        return FALSE;
    gtk_widget_grab_focus(v.frise);
    int i = toucher(e->x, e->y);
    if (i < 0) {
        v.poignee = 4;
        aller((e->x - 120) / v.px);
        return TRUE;
    }
    choisir(i, choisi(i) || (e->state & GDK_CONTROL_MASK) != 0);
    RxClip *c = courant();
    memoriser();
    v.ancre = e->x;
    v.origine = c->position;
    v.gx = c->debut;
    v.gy = c->fin;
    double x = 120 + c->position * v.px;
    v.poignee = e->x - x < 9 ? 1 : x + rx_longueur(c) * v.px - e->x < 9 ? 2 : 3;
    gtk_widget_queue_draw(v.frise);
    return TRUE;
}
static gboolean mouvement(GtkWidget *w, GdkEventMotion *e, gpointer d) {
    (void)w;
    (void)d;
    if (!(e->state & GDK_BUTTON1_MASK) || !v.poignee)
        return FALSE;
    if (v.poignee == 4) {
        aller((e->x - 120) / v.px);
        return TRUE;
    }
    RxClip *c = courant();
    if (!c)
        return FALSE;
    double delta = (e->x - v.ancre) / v.px;
    if (v.poignee == 1) {
        c->debut = CLAMP(v.gx + delta * c->vitesse, 0, c->fin - .04);
        if (!v.magnetique)
            c->position = MAX(0, v.origine + (c->debut - v.gx) / c->vitesse);
    }
    if (v.poignee == 2)
        c->fin = CLAMP(v.gy + delta * c->vitesse, c->debut + .04, c->duree);
    if (v.poignee == 3) {
        double deplacement = MAX(-v.origine, delta);
        if (v.historique.annuler)
            for (size_t i = 0; i < v.plan.nombre; i++)
                if (choisi(i))
                    v.plan.clips[i].position =
                        MAX(0, v.historique.annuler->plan.clips[i].position + deplacement);
    }
    gtk_widget_queue_draw(v.frise);
    return TRUE;
}
static gboolean relacher(GtkWidget *w, GdkEventButton *e, gpointer d) {
    (void)w;
    (void)e;
    (void)d;
    if (v.poignee && v.poignee != 4) {
        if (v.poignee == 3 && v.magnetique && courant()) {
            /* Déplacement en bloc des clips sélectionnés, ordre des autres conservé. */
            double cible = courant()->position;
            int piste = courant()->piste;
            RxPlan n = {0}, bloc = {0};
            for (size_t i = 0; i < v.plan.nombre; i++)
                if (choisi(i))
                    rx_ajouter(&bloc, v.plan.clips[i]);
            gboolean insere = FALSE;
            for (size_t i = 0; i < v.plan.nombre; i++)
                if (!choisi(i)) {
                    RxClip c = v.plan.clips[i];
                    if (!insere && c.piste == piste && c.position + rx_longueur(&c) / 2 >= cible) {
                        for (size_t j = 0; j < bloc.nombre; j++)
                            rx_ajouter(&n, bloc.clips[j]);
                        insere = TRUE;
                    }
                    rx_ajouter(&n, c);
                }
            if (!insere)
                for (size_t j = 0; j < bloc.nombre; j++)
                    rx_ajouter(&n, bloc.clips[j]);
            rx_plan_liberer(&bloc);
            rx_plan_liberer(&v.plan);
            v.plan = n;
            choisir(-1, FALSE);
        }
        modifier();
    }
    v.poignee = 0;
    return TRUE;
}
static void zoom_change(GtkRange *r, gpointer d) {
    (void)d;
    v.px = gtk_range_get_value(r);
    rafraichir();
}
static gboolean molette(GtkWidget *w, GdkEventScroll *e, gpointer d) {
    (void)w;
    (void)d;
    if (!(e->state & GDK_CONTROL_MASK))
        return FALSE;
    double dy = e->direction == GDK_SCROLL_UP ? -1 : e->direction == GDK_SCROLL_DOWN ? 1 : e->delta_y;
    gtk_range_set_value(GTK_RANGE(v.zoom), CLAMP(v.px * (dy < 0 ? 1.15 : .87), 5, 240));
    return TRUE;
}
static void depot(GtkWidget *w, GdkDragContext *ctx, gint x, gint y, GtkSelectionData *d, guint cible,
                  guint temps, gpointer data) {
    (void)data;
    if (v.occupe || v.chargement || gtk_selection_data_get_length(d) <= 0 ||
        !gtk_selection_data_get_data(d)) {
        gtk_drag_finish(ctx, FALSE, FALSE, temps);
        return;
    }
    gboolean ok = FALSE;
    if (cible == 1) {
        char *chemin =
            g_strndup((const char *)gtk_selection_data_get_data(d), MAX(0, gtk_selection_data_get_length(d)));
        Media *m = media_trouver(chemin);
        if (m) {
            v.tete = MAX(0, (x - 120) / v.px);
            ajouter_media(m);
            RxClip *c = courant();
            int piste = CLAMP((y - 36) / 86, 0, 2);
            if (c && piste != 1 && (piste != 2 || m->audio)) {
                c->piste = piste;
                modifier();
            }
            ok = TRUE;
        }
        g_free(chemin);
    } else if (cible == 2) {
        int i = toucher(x, y);
        if (i >= 0) {
            char *s = g_strndup((const char *)gtk_selection_data_get_data(d),
                                MAX(0, gtk_selection_data_get_length(d)));
            memoriser();
            v.plan.clips[i].transition = CLAMP(atoi(s), 1, 4);
            v.plan.clips[i].liaison = .5;
            choisir(i, FALSE);
            modifier();
            g_free(s);
            ok = TRUE;
        }
    } else {
        char **uris = gtk_selection_data_get_uris(d);
        for (int i = 0; uris && uris[i]; i++) {
            char *p = g_filename_from_uri(uris[i], NULL, NULL);
            if (p) {
                ouvrir(p);
                g_free(p);
                ok = TRUE;
            }
        }
        g_strfreev(uris);
    }
    gtk_drag_finish(ctx, ok, FALSE, temps);
    (void)w;
}
static void transition_glisser(GtkWidget *w, GdkDragContext *ctx, GtkSelectionData *d, guint info,
                               guint temps, gpointer data) {
    (void)w;
    (void)ctx;
    (void)info;
    (void)temps;
    char s[8];
    g_snprintf(s, sizeof s, "%d", GPOINTER_TO_INT(data));
    gtk_selection_data_set(d, gdk_atom_intern_static_string("application/x-ruxen-transition"), 8, (guchar *)s,
                           strlen(s));
}
static gboolean recadrer_dessin(GtkWidget *w, cairo_t *cr, gpointer d) {
    (void)d;
    RxClip *c = courant();
    if (!v.recadrage || !c)
        return FALSE;
    double ww = gtk_widget_get_allocated_width(w), h = gtk_widget_get_allocated_height(w);
    double x = c->gauche * ww, y = c->haut * h, r = (1 - c->droite) * ww, b = (1 - c->bas) * h;
    cairo_set_source_rgba(cr, 1, .72, .3, .9);
    cairo_set_line_width(cr, 2);
    cairo_rectangle(cr, x, y, r - x, b - y);
    cairo_stroke(cr);
    for (int i = 0; i < 4; i++) {
        cairo_rectangle(cr, (i & 1 ? r : x) - 6, (i & 2 ? b : y) - 6, 12, 12);
        cairo_fill(cr);
    }
    return FALSE;
}
static gboolean recadrer_clic(GtkWidget *w, GdkEventButton *e, gpointer d) {
    (void)d;
    if (!v.recadrage || !courant())
        return FALSE;
    memoriser();
    double largeur = gtk_widget_get_allocated_width(w), hauteur = gtk_widget_get_allocated_height(w);
    v.gx = CLAMP(e->x / largeur, 0, 1);
    v.gy = CLAMP(e->y / hauteur, 0, 1);
    RxClip *c = courant();
    for (int coin = 0; coin < 4; coin++) {
        double x = coin & 1 ? 1 - c->droite : c->gauche, y = coin & 2 ? 1 - c->bas : c->haut;
        if (fabs(e->x - x * largeur) < 18 && fabs(e->y - y * hauteur) < 18) {
            v.gx = coin & 1 ? c->gauche : 1 - c->droite;
            v.gy = coin & 2 ? c->haut : 1 - c->bas;
            break;
        }
    }
    return TRUE;
}
static gboolean recadrer_fin(GtkWidget *w, GdkEventButton *e, gpointer d) {
    (void)d;
    RxClip *c = courant();
    if (!v.recadrage || !c)
        return FALSE;
    double x = CLAMP(e->x / gtk_widget_get_allocated_width(w), 0, 1),
           y = CLAMP(e->y / gtk_widget_get_allocated_height(w), 0, 1);
    if (fabs(x - v.gx) > .1 && fabs(y - v.gy) > .1) {
        c->gauche = MIN(x, v.gx);
        c->droite = 1 - MAX(x, v.gx);
        c->haut = MIN(y, v.gy);
        c->bas = 1 - MAX(y, v.gy);
        modifier();
    }
    gtk_widget_queue_draw(w);
    return TRUE;
}
static const char *titres_champs[] = {
    "Vitesse",           "Volume",      "Fondu de fin (s)",        "Luminosité",      "Contraste",
    "Saturation",        "Température", "Durée de transition (s)", "Taille du texte", "Position horizontale",
    "Position verticale"};
static double *valeur(RxClip *c, int i) {
    switch (i) {
    case 0:
        return &c->vitesse;
    case 1:
        return &c->volume;
    case 2:
        return &c->fondu;
    case 3:
        return &c->luminosite;
    case 4:
        return &c->contraste;
    case 5:
        return &c->saturation;
    case 6:
        return &c->temperature;
    case 7:
        return &c->liaison;
    case 8:
        return &c->taille;
    case 9:
        return &c->x;
    default:
        return &c->y;
    }
}
static gboolean retarder(gpointer d) {
    (void)d;
    v.retard = 0;
    modifier();
    return G_SOURCE_REMOVE;
}
static void inspecteur_change(GtkWidget *w, gpointer d) {
    (void)w;
    (void)d;
    if (v.actualise || v.occupe)
        return;
    RxClip *c = courant();
    if (!c)
        return;
    if (!v.retard)
        memoriser();
    for (int i = 0; i < 11; i++)
        *valeur(c, i) = gtk_range_get_value(GTK_RANGE(v.champs[i]));
    c->rotation = gtk_combo_box_get_active(GTK_COMBO_BOX(v.rotation));
    c->miroir = gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(v.miroir));
    c->transition = gtk_combo_box_get_active(GTK_COMBO_BOX(v.transition));
    GtkTextBuffer *tampon = gtk_text_view_get_buffer(GTK_TEXT_VIEW(v.texte));
    GtkTextIter a, b;
    gtk_text_buffer_get_bounds(tampon, &a, &b);
    char *texte = gtk_text_buffer_get_text(tampon, &a, &b, FALSE);
    g_strlcpy(c->texte, texte, sizeof c->texte);
    char *invalide = NULL;
    if (!g_utf8_validate(c->texte, -1, (const char **)&invalide) && invalide)
        *invalide = 0;
    g_free(texte);
    char *font = gtk_font_chooser_get_font(GTK_FONT_CHOOSER(v.police));
    PangoFontDescription *p = pango_font_description_from_string(font);
    const char *famille = p ? pango_font_description_get_family(p) : NULL;
    g_strlcpy(c->police, famille ? famille : "Manrope", sizeof c->police);
    pango_font_description_free(p);
    g_free(font);
    GdkRGBA couleur;
    gtk_color_chooser_get_rgba(GTK_COLOR_CHOOSER(v.couleur), &couleur);
    c->couleur = 0xff000000 | ((unsigned)(couleur.red * 255) << 16) | ((unsigned)(couleur.green * 255) << 8) |
                 (unsigned)(couleur.blue * 255);
    c->animation = gtk_combo_box_get_active(GTK_COMBO_BOX(v.animation));
    if (v.retard)
        g_source_remove(v.retard);
    v.retard = g_timeout_add(180, retarder, NULL);
}
static void inspecter(void) {
    RxClip *c = courant();
    gtk_widget_set_sensitive(v.inspecteur, c != NULL);
    if (!c)
        return;
    v.actualise = TRUE;
    Media *m = media_trouver(c->chemin);
    gboolean video = c->piste == 0 && (!m || !m->son), son = c->piste != 1 && (!m || m->audio),
             titre = c->piste == 1;
    for (int i = 0; i < 11; i++) {
        gboolean visible = i == 0 ? !titre : i == 1 || i == 2 ? son : i >= 8 ? titre : video;
        gtk_widget_set_visible(v.lignes[i], visible);
    }
    gtk_widget_set_visible(v.groupe_video, video);
    gtk_widget_set_visible(v.groupe_titre, titre);
    gtk_widget_set_visible(v.transition, video);
    for (int i = 0; i < 11; i++)
        gtk_range_set_value(GTK_RANGE(v.champs[i]), *valeur(c, i));
    gtk_combo_box_set_active(GTK_COMBO_BOX(v.rotation), c->rotation);
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(v.miroir), c->miroir);
    gtk_combo_box_set_active(GTK_COMBO_BOX(v.transition), c->transition);
    gtk_text_buffer_set_text(gtk_text_view_get_buffer(GTK_TEXT_VIEW(v.texte)), c->texte, -1);
    gtk_font_chooser_set_font(GTK_FONT_CHOOSER(v.police), c->police);
    GdkRGBA couleur = {((c->couleur >> 16) & 255) / 255., ((c->couleur >> 8) & 255) / 255.,
                       (c->couleur & 255) / 255., 1};
    gtk_color_chooser_set_rgba(GTK_COLOR_CHOOSER(v.couleur), &couleur);
    gtk_combo_box_set_active(GTK_COMBO_BOX(v.animation), c->animation);
    v.actualise = FALSE;
}
static void rafraichir(void) {
    gtk_widget_set_size_request(v.frise, MAX(900, (int)((rx_duree(&v.plan) + 10) * v.px + 120)), 302);
    gtk_widget_queue_draw(v.frise);
    gtk_widget_queue_draw(v.apercu);
    selection_taille();
}
typedef struct {
    char *chemin, *json;
    RxPlan plan;
    gboolean auto_save, charger;
} ProjetTravail;
static void projet_liberer(gpointer d) {
    ProjetTravail *p = d;
    g_free(p->chemin);
    g_free(p->json);
    rx_plan_liberer(&p->plan);
    g_free(p);
}
static void projet_fil(GTask *t, gpointer o, gpointer data, GCancellable *annulation) {
    (void)o;
    (void)annulation;
    ProjetTravail *p = data;
    GError *e = NULL;
    if (p->charger) {
        GStatBuf st;
        if (g_stat(p->chemin, &st) || st.st_size > 32 * 1024 * 1024) {
            g_task_return_new_error(t, G_IO_ERROR, G_IO_ERROR_INVALID_DATA,
                                    "Le projet est absent ou trop volumineux.");
            return;
        }
        if (!g_file_get_contents(p->chemin, &p->json, NULL, &e)) {
            g_task_return_error(t, e);
            return;
        }
        if (!g_utf8_validate(p->json, -1, NULL) || !rx_lire(p->json, &p->plan)) {
            g_task_return_new_error(t, G_IO_ERROR, G_IO_ERROR_INVALID_DATA,
                                    "Le projet n’est pas un projet Montage valide.");
            return;
        }
    } else {
        char *parent = g_path_get_dirname(p->chemin);
        g_mkdir_with_parents(parent, 0700);
        g_free(parent);
        GFile *f = g_file_new_for_path(p->chemin);
        gboolean ok = g_file_replace_contents(f, p->json, strlen(p->json), NULL, FALSE, G_FILE_CREATE_PRIVATE,
                                              NULL, NULL, &e);
        g_object_unref(f);
        if (!ok) {
            g_task_return_error(t, e);
            return;
        }
    }
    g_task_return_boolean(t, TRUE);
}
static void recent_ajouter(const char *p) {
    char *uri = g_filename_to_uri(p, NULL, NULL);
    if (uri) {
        gtk_recent_manager_add_item(gtk_recent_manager_get_default(), uri);
        g_free(uri);
    }
}
static void projet_fin(GObject *o, GAsyncResult *r, gpointer d) {
    (void)o;
    (void)d;
    GError *e = NULL;
    GTask *t = G_TASK(r);
    ProjetTravail *p = g_task_get_task_data(t);
    gboolean ok = g_task_propagate_boolean(t, &e);
    if (v.ferme) {
        g_clear_error(&e);
        return;
    }
    v.sauvegarde = FALSE;
    v.chargement = FALSE;
    if (!ok) {
        v.fermeture = FALSE;
        rx_erreur(v.fenetre, "Le projet n’a pas pu être traité.", e ? e->message : "");
        g_clear_error(&e);
        return;
    }
    if (p->charger) {
        rx_pile_vider(&v.historique.annuler);
        rx_pile_vider(&v.historique.retablir);
        rx_plan_liberer(&v.plan);
        v.plan = p->plan;
        p->plan = (RxPlan){0};
        g_free(v.projet);
        v.projet = g_strdup(p->chemin);
        choisir(-1, FALSE);
        gtk_stack_set_visible_child_name(GTK_STACK(v.pile), "montage");
        for (size_t i = 0; i < v.plan.nombre; i++)
            if (v.plan.clips[i].piste != 1)
                importer_chemin(v.plan.clips[i].chemin);
        rafraichir();
        if (!v.imports)
            reconstruire();
        recent_ajouter(p->chemin);
        statut("Projet ouvert · les sources sont préparées en arrière-plan.");
    } else if (v.fermeture) {
        v.fermeture = FALSE;
        gtk_widget_destroy(v.fenetre);
        return;
    } else if (!p->auto_save) {
        g_free(v.projet);
        v.projet = g_strdup(p->chemin);
        recent_ajouter(p->chemin);
        statut("Projet enregistré.");
    }
}
static void projet_ouvrir(const char *p) {
    if (v.occupe || v.imports || v.sauvegarde || v.chargement)
        return;
    ProjetTravail *d = g_new0(ProjetTravail, 1);
    d->charger = TRUE;
    v.chargement = TRUE;
    v.generation++;
    d->chemin = g_strdup(p);
    GTask *t = g_task_new(NULL, NULL, projet_fin, NULL);
    g_task_set_task_data(t, d, projet_liberer);
    g_task_run_in_thread(t, projet_fil);
    g_object_unref(t);
}
static void sauvegarder(gboolean auto_save) {
    if (v.retard) {
        g_source_remove(v.retard);
        v.retard = 0;
        modifier();
    }
    if (v.sauvegarde || v.chargement)
        return;
    if (!v.plan.nombre && auto_save)
        return;
    char *p = auto_save  ? g_build_filename(v.cache, "Recuperation.rxmontage", NULL)
              : v.projet ? g_strdup(v.projet)
                         : rx_choisir(v.fenetre, "Enregistrer le projet", TRUE, "Mon montage.rxmontage");
    if (!p)
        return;
    if (!g_str_has_suffix(p, ".rxmontage")) {
        char *n = g_strconcat(p, ".rxmontage", NULL);
        g_free(p);
        p = n;
    }
    ProjetTravail *d = g_new0(ProjetTravail, 1);
    d->chemin = p;
    d->auto_save = auto_save;
    size_t taille = 0;
    FILE *f = open_memstream(&d->json, &taille);
    if (!f) {
        projet_liberer(d);
        return;
    }
    int ok = rx_ecrire(f, &v.plan);
    if (fclose(f) || !ok) {
        projet_liberer(d);
        return;
    }
    v.sauvegarde = TRUE;
    GTask *t = g_task_new(NULL, NULL, projet_fin, NULL);
    g_task_set_task_data(t, d, projet_liberer);
    g_task_run_in_thread(t, projet_fil);
    g_object_unref(t);
}
static gboolean automatique(gpointer d) {
    (void)d;
    if (!v.occupe && !v.imports)
        sauvegarder(TRUE);
    return G_SOURCE_CONTINUE;
}
static gboolean disponible(const char *nom) {
    GstElementFactory *f = gst_element_factory_find(nom);
    if (f)
        gst_object_unref(f);
    return f != NULL;
}
static void export_liberer(gpointer d) {
    Export *e = d;
    rx_plan_liberer(&e->plan);
    g_ptr_array_unref(e->medias);
    g_free(e->destination);
    if (e->temp)
        g_unlink(e->temp);
    g_free(e->temp);
    g_free(e);
}
static void encodeur(GstBin *b, GstBin *sb, GstElement *el, gpointer data) {
    (void)b;
    (void)sb;
    Export *e = data;
    GstElementFactory *f = gst_element_get_factory(el);
    if (!f)
        return;
    const char *nom = gst_plugin_feature_get_name(GST_PLUGIN_FEATURE(f));
    if (!strcmp(nom, "x264enc"))
        g_object_set(el, "bitrate",
                     e->petit             ? 900
                     : e->largeur >= 3840 ? 24000
                                          : 6000,
                     "speed-preset", 3, NULL);
    if (!strcmp(nom, "vp8enc"))
        g_object_set(el, "target-bitrate",
                     e->petit             ? 900000
                     : e->largeur >= 3840 ? 24000000
                                          : 6000000,
                     "deadline", (gint64)1000000, NULL);
}
static void exporter_fil(GTask *t, gpointer o, gpointer data, GCancellable *annulation) {
    (void)o;
    Export *e = data;
    GError *erreur = NULL;
    GESTimeline *timeline = construire(e, &erreur);
    GESPipeline *p = NULL;
    GstEncodingContainerProfile *profil = NULL;
    if (!timeline)
        goto fin;
    p = ges_pipeline_new();
    if (!ges_pipeline_set_timeline(p, timeline)) {
        gst_object_unref(timeline);
        g_set_error_literal(&erreur, G_IO_ERROR, G_IO_ERROR_FAILED, "Le montage ne peut pas être exporté.");
        goto fin;
    }
    GstCaps *caps = gst_caps_from_string(e->audio ? "application/ogg"
                                         : e->mp4 ? "video/quicktime,variant=iso"
                                                  : "video/webm");
    profil = gst_encoding_container_profile_new("Montage Ruxen", NULL, caps, NULL);
    gst_caps_unref(caps);
    if (!e->audio) {
        caps = gst_caps_from_string(e->mp4 ? "video/x-h264" : "video/x-vp8");
        GstEncodingVideoProfile *vp = gst_encoding_video_profile_new(caps, NULL, NULL, 0);
        gst_caps_unref(caps);
        gst_encoding_container_profile_add_profile(profil, GST_ENCODING_PROFILE(vp));
    }
    caps = gst_caps_from_string(e->mp4 && !e->audio ? "audio/mpeg,mpegversion=4" : "audio/x-vorbis");
    GstEncodingAudioProfile *ap = gst_encoding_audio_profile_new(caps, NULL, NULL, 0);
    gst_caps_unref(caps);
    gst_encoding_container_profile_add_profile(profil, GST_ENCODING_PROFILE(ap));
    e->temp = g_strconcat(e->destination, ".ruxen-XXXXXX", NULL);
    int fd = g_mkstemp(e->temp);
    if (fd < 0) {
        g_set_error_literal(&erreur, G_IO_ERROR, G_IO_ERROR_FAILED, "Impossible de créer l’export.");
        goto fin;
    }
    close(fd);
    char *uri = g_filename_to_uri(e->temp, NULL, &erreur);
    if (!uri)
        goto fin;
    gboolean ok = ges_pipeline_set_render_settings(p, uri, GST_ENCODING_PROFILE(profil)) &&
                  ges_pipeline_set_mode(p, GES_PIPELINE_MODE_RENDER);
    g_free(uri);
    if (!ok) {
        g_set_error_literal(&erreur, G_IO_ERROR, G_IO_ERROR_FAILED,
                            "Les encodeurs de ce format ne sont pas disponibles.");
        goto fin;
    }
    g_signal_connect(p, "deep-element-added", G_CALLBACK(encodeur), e);
    ges_timeline_commit(timeline);
    GstBus *b = gst_element_get_bus(GST_ELEMENT(p));
    if (gst_element_set_state(GST_ELEMENT(p), GST_STATE_PLAYING) == GST_STATE_CHANGE_FAILURE)
        g_set_error_literal(&erreur, G_IO_ERROR, G_IO_ERROR_FAILED, "L’export ne peut pas démarrer.");
    while (!erreur) {
        if (g_cancellable_set_error_if_cancelled(annulation, &erreur))
            break;
        GstMessage *m = gst_bus_timed_pop_filtered(b, 100 * GST_MSECOND, GST_MESSAGE_ERROR | GST_MESSAGE_EOS);
        if (m) {
            gboolean fin = GST_MESSAGE_TYPE(m) == GST_MESSAGE_EOS;
            if (!fin)
                gst_message_parse_error(m, &erreur, NULL);
            gst_message_unref(m);
            if (fin)
                break;
        }
        gint64 pos = 0;
        double duree = rx_duree(&e->plan);
        if (duree > 0 && gst_element_query_position(GST_ELEMENT(p), GST_FORMAT_TIME, &pos))
            g_atomic_int_set(&v.progression, CLAMP((int)(pos / (duree * GST_SECOND) * 100), 0, 99));
    }
    gst_object_unref(b);
    gst_element_set_state(GST_ELEMENT(p), GST_STATE_NULL);
    if (!erreur)
        g_cancellable_set_error_if_cancelled(annulation, &erreur);
    if (!erreur && g_rename(e->temp, e->destination))
        g_set_error_literal(&erreur, G_IO_ERROR, G_IO_ERROR_FAILED,
                            "Impossible de placer l’export dans le dossier choisi.");
fin:
    if (p) {
        gst_element_set_state(GST_ELEMENT(p), GST_STATE_NULL);
        gst_object_unref(p);
    }
    if (profil)
        gst_encoding_profile_unref(GST_ENCODING_PROFILE(profil));
    if (erreur)
        g_task_return_error(t, erreur);
    else
        g_task_return_boolean(t, TRUE);
}
static void export_fin(GObject *o, GAsyncResult *r, gpointer d) {
    (void)o;
    (void)d;
    GError *e = NULL;
    gboolean ok = g_task_propagate_boolean(G_TASK(r), &e);
    if (v.ferme) {
        g_clear_error(&e);
        return;
    }
    v.occupe = FALSE;
    inspecter();
    g_clear_object(&v.annulation);
    v.annulation = g_cancellable_new();
    gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(v.progres), ok ? 1 : 0);
    statut(ok ? "Export terminé · Ouvrir le dossier pour retrouver la vidéo."
           : g_error_matches(e, G_IO_ERROR, G_IO_ERROR_CANCELLED) ? "Export annulé."
                                                                  : "L’export a échoué.");
    if (e && !g_error_matches(e, G_IO_ERROR, G_IO_ERROR_CANCELLED))
        rx_erreur(v.fenetre, "Impossible d’exporter le montage.", e->message);
    g_clear_error(&e);
}
static void exporter(gboolean audio) {
    if (v.occupe || v.imports || !v.plan.nombre)
        return;
    if (audio) {
        gboolean present = FALSE;
        for (size_t j = 0; j < v.plan.nombre; j++) {
            Media *m = media_trouver(v.plan.clips[j].chemin);
            if (m && m->audio)
                present = TRUE;
        }
        if (!present) {
            rx_message(v.fenetre, "Ce montage ne contient pas de son à extraire.");
            return;
        }
    }
    GtkWidget *dialog = gtk_dialog_new_with_buttons(
        audio ? "Extraire l’audio" : "Exporter le montage", GTK_WINDOW(v.fenetre), GTK_DIALOG_MODAL,
        "Annuler", GTK_RESPONSE_CANCEL, "Choisir le fichier", GTK_RESPONSE_ACCEPT, NULL);
    GtkWidget *b = gtk_dialog_get_content_area(GTK_DIALOG(dialog)), *preset = gtk_combo_box_text_new(),
              *format = gtk_combo_box_text_new();
    const char *noms[] = {"Ordinateur 1080p", "Téléphone vertical", "Réseaux sociaux carré",
                          "Petite taille (envoi par e-mail)", "Haute qualité 4K"};
    for (int i = 0; i < 5; i++)
        gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(preset), noms[i]);
    gtk_combo_box_set_active(GTK_COMBO_BOX(preset), 0);
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(format), "MP4 · H.264 / AAC");
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(format), "WebM");
    gtk_combo_box_set_active(GTK_COMBO_BOX(format), disponible("x264enc") && disponible("avenc_aac") ? 0 : 1);
    gtk_box_pack_start(GTK_BOX(b), preset, FALSE, FALSE, 8);
    gtk_box_pack_start(GTK_BOX(b), format, FALSE, FALSE, 8);
    char *taille = g_strdup_printf("Durée : %.1f s · estimation 1080p : environ %.1f Mo\nPetite taille : "
                                   "%.1f Mo · 4K : %.1f Mo\nLa taille finale dépend du contenu.",
                                   rx_duree(&v.plan), rx_duree(&v.plan) * 6.128 / 8,
                                   rx_duree(&v.plan) * 1.028 / 8, rx_duree(&v.plan) * 24.128 / 8);
    gtk_box_pack_start(GTK_BOX(b), gtk_label_new(taille), FALSE, FALSE, 8);
    g_free(taille);
    gtk_widget_show_all(dialog);
    int reponse = gtk_dialog_run(GTK_DIALOG(dialog)), i = gtk_combo_box_get_active(GTK_COMBO_BOX(preset));
    gboolean mp4 = gtk_combo_box_get_active(GTK_COMBO_BOX(format)) == 0;
    gtk_widget_destroy(dialog);
    if (reponse != GTK_RESPONSE_ACCEPT)
        return;
    if (mp4 && !audio && (!disponible("x264enc") || !disponible("avenc_aac") || !disponible("mp4mux"))) {
        rx_message(v.fenetre, "Ce format n’est pas disponible. Choisissez WebM.");
        return;
    }
    char *destination = rx_choisir(v.fenetre, "Enregistrer l’export", TRUE,
                                   audio ? "Audio.ogg"
                                   : mp4 ? "Mon montage.mp4"
                                         : "Mon montage.webm");
    if (!destination)
        return;
    for (guint j = 0; j < v.medias->len; j++)
        if (!g_strcmp0(destination, ((Media *)g_ptr_array_index(v.medias, j))->chemin) ||
            !g_strcmp0(destination, v.projet)) {
            rx_message(v.fenetre, "Choisissez un nouveau fichier pour conserver les sources et le projet.");
            g_free(destination);
            return;
        }
    Export *e = g_new0(Export, 1);
    rx_plan_copier(&e->plan, &v.plan);
    e->medias = g_ptr_array_ref(v.medias);
    e->destination = destination;
    e->mp4 = mp4;
    e->audio = audio;
    e->petit = i == 3;
    const int tailles[][2] = {{1920, 1080}, {1080, 1920}, {1080, 1080}, {854, 480}, {3840, 2160}};
    e->largeur = tailles[i][0];
    e->hauteur = tailles[i][1];
    g_free(v.dossier_export);
    v.dossier_export = g_path_get_dirname(destination);
    quitter_source();
    v.lecture = FALSE;
    gst_element_set_state(GST_ELEMENT(v.pipeline), GST_STATE_PAUSED);
    v.occupe = TRUE;
    gtk_widget_set_sensitive(v.inspecteur, FALSE);
    g_atomic_int_set(&v.progression, 0);
    GTask *t = g_task_new(NULL, v.annulation, export_fin, NULL);
    g_task_set_task_data(t, e, export_liberer);
    g_task_set_return_on_cancel(t, FALSE);
    g_task_set_check_cancellable(t, FALSE);
    g_task_run_in_thread(t, exporter_fil);
    g_object_unref(t);
    statut("Export en cours… Vous pouvez annuler à tout moment.");
}
static void importer(gboolean express) {
    GtkWidget *d = gtk_file_chooser_dialog_new(express ? "Choisir les clips et une musique"
                                                       : "Importer des vidéos, photos et musiques",
                                               GTK_WINDOW(v.fenetre), GTK_FILE_CHOOSER_ACTION_OPEN, "Annuler",
                                               GTK_RESPONSE_CANCEL, "Importer", GTK_RESPONSE_ACCEPT, NULL);
    GtkFileFilter *filtre = gtk_file_filter_new();
    gtk_file_filter_set_name(filtre, "Vidéos, photos et musiques");
    gtk_file_filter_add_mime_type(filtre, "video/*");
    gtk_file_filter_add_mime_type(filtre, "audio/*");
    gtk_file_filter_add_mime_type(filtre, "image/*");
    gtk_file_chooser_add_filter(GTK_FILE_CHOOSER(d), filtre);
    GtkFileFilter *tous = gtk_file_filter_new();
    gtk_file_filter_set_name(tous, "Tous les fichiers");
    gtk_file_filter_add_pattern(tous, "*");
    gtk_file_chooser_add_filter(GTK_FILE_CHOOSER(d), tous);
    gtk_file_chooser_set_select_multiple(GTK_FILE_CHOOSER(d), TRUE);
    gboolean accepte = gtk_dialog_run(GTK_DIALOG(d)) == GTK_RESPONSE_ACCEPT;
    if (accepte) {
        GSList *f = gtk_file_chooser_get_filenames(GTK_FILE_CHOOSER(d));
        v.express = express;
        for (GSList *l = f; l; l = l->next)
            ouvrir(l->data);
        g_slist_free_full(f, g_free);
    }
    gtk_widget_destroy(d);
    if (express && accepte) {
        memoriser();
        RxClip c = rx_clip_defaut();
        c.piste = 1;
        c.duree = 86400;
        c.fin = 3;
        c.y = .5;
        c.animation = 1;
        g_strlcpy(c.texte, "Mon montage", sizeof c.texte);
        rx_ajouter(&v.plan, c);
        modifier();
        gtk_stack_set_visible_child_name(GTK_STACK(v.pile), "montage");
    }
}
static void action(GtkWidget *w, gpointer data) {
    (void)w;
    const char *op = data;
    if (v.retard) {
        g_source_remove(v.retard);
        v.retard = 0;
        modifier();
    }
    if (!strcmp(op, "annuler-export")) {
        if (v.occupe)
            g_cancellable_cancel(v.annulation);
        return;
    }
    if (!strcmp(op, "dossier")) {
        if (v.dossier_export) {
            char *uri = g_filename_to_uri(v.dossier_export, NULL, NULL);
            gtk_show_uri_on_window(GTK_WINDOW(v.fenetre), uri, GDK_CURRENT_TIME, NULL);
            g_free(uri);
        }
        return;
    }
    if (v.occupe || v.fermeture || v.chargement)
        return;
    if (v.imports && (!strcmp(op, "nouveau") || !strcmp(op, "express") || !strcmp(op, "ouvrir")))
        return;
    if (!strcmp(op, "importer")) {
        importer(FALSE);
        return;
    }
    if (!strcmp(op, "express")) {
        importer(TRUE);
        return;
    }
    if (!strcmp(op, "nouveau")) {
        rx_pile_vider(&v.historique.annuler);
        rx_pile_vider(&v.historique.retablir);
        rx_plan_liberer(&v.plan);
        g_clear_pointer(&v.projet, g_free);
        choisir(-1, FALSE);
        v.tete = 0;
        gtk_stack_set_visible_child_name(GTK_STACK(v.pile), "montage");
        modifier();
        return;
    }
    if (!strcmp(op, "ouvrir")) {
        char *p = rx_choisir(v.fenetre, "Ouvrir un projet", FALSE, NULL);
        if (p) {
            projet_ouvrir(p);
            g_free(p);
        }
        return;
    }
    if (!strcmp(op, "recuperer")) {
        char *p = g_build_filename(v.cache, "Recuperation.rxmontage", NULL);
        projet_ouvrir(p);
        g_free(p);
        return;
    }
    if (!strcmp(op, "sauver")) {
        sauvegarder(FALSE);
        return;
    }
    if (!strcmp(op, "exporter") || !strcmp(op, "audio")) {
        exporter(!strcmp(op, "audio"));
        return;
    }
    if (!strcmp(op, "plein")) {
        v.plein = !v.plein;
        gtk_widget_set_visible(v.panneau_biblio, !v.plein);
        gtk_widget_set_visible(v.panneau_inspecteur, !v.plein);
        gtk_widget_set_visible(v.panneau_timeline, !v.plein);
        gtk_widget_set_visible(v.outils_top, !v.plein);
        gtk_widget_set_visible(v.outils_export, !v.plein);
        if (v.plein)
            gtk_window_fullscreen(GTK_WINDOW(v.fenetre));
        else
            gtk_window_unfullscreen(GTK_WINDOW(v.fenetre));
        return;
    }
    if (!strcmp(op, "lecture")) {
        if (v.preparation) {
            statut("Préparation de l’aperçu… Réessayez dans un instant.");
            return;
        }
        quitter_source();
        v.rate = 1;
        v.lecture = !v.lecture;
        gst_element_set_state(GST_ELEMENT(v.pipeline), v.lecture ? GST_STATE_PLAYING : GST_STATE_PAUSED);
        return;
    }
    if (!strcmp(op, "annuler") || !strcmp(op, "retablir")) {
        gboolean annuler = !strcmp(op, "annuler");
        if (rx_historique(&v.plan, annuler ? &v.historique.annuler : &v.historique.retablir,
                          annuler ? &v.historique.retablir : &v.historique.annuler)) {
            choisir(-1, FALSE);
            v.revision++;
            rafraichir();
            reconstruire();
        }
        return;
    }
    if (!strcmp(op, "magnetique")) {
        v.magnetique = !v.magnetique;
        statut(v.magnetique ? "Magnétisme activé · les clips se recollent." : "Placement libre activé.");
        return;
    }
    if (!strcmp(op, "ajouter")) {
        GList *selection = gtk_flow_box_get_selected_children(GTK_FLOW_BOX(v.bibliotheque));
        if (selection)
            ajouter_media(g_object_get_data(G_OBJECT(selection->data), "media"));
        g_list_free(selection);
        return;
    }
    if (!strcmp(op, "titre")) {
        memoriser();
        RxClip c = rx_clip_defaut();
        c.piste = 1;
        c.position = v.tete;
        c.duree = 86400;
        c.fin = 4;
        g_strlcpy(c.texte, "Votre titre", sizeof c.texte);
        rx_ajouter(&v.plan, c);
        choisir((int)v.plan.nombre - 1, FALSE);
        modifier();
        return;
    }
    if (!strcmp(op, "recadrer")) {
        v.recadrage = !v.recadrage;
        gtk_widget_set_visible(v.apercu, v.recadrage);
        reconstruire();
        statut("Recadrage · tracez le rectangle à conserver sur l’image.");
        return;
    }
    if (!courant())
        return;
    if (!strcmp(op, "supprimer")) {
        memoriser();
        for (int i = (int)v.plan.nombre - 1; i >= 0; i--)
            if (choisi(i))
                rx_retirer(&v.plan, i);
        choisir(-1, FALSE);
        modifier();
        return;
    }
    if (!strcmp(op, "couper")) {
        memoriser();
        for (int i = (int)v.plan.nombre - 1; i >= 0; i--)
            if (choisi(i))
                rx_couper(&v.plan, i, v.tete);
        choisir(-1, FALSE);
        modifier();
        return;
    }
    if (!strcmp(op, "naturel") || !strcmp(op, "doux") || !strcmp(op, "noir-blanc") || !strcmp(op, "chaud")) {
        memoriser();
        RxClip *c = courant();
        c->luminosite = 0;
        c->contraste = c->saturation = 1;
        c->temperature = 0;
        if (!strcmp(op, "doux")) {
            c->contraste = .85;
            c->saturation = .8;
        }
        if (!strcmp(op, "noir-blanc"))
            c->saturation = 0;
        if (!strcmp(op, "chaud"))
            c->temperature = .6;
        inspecter();
        modifier();
        return;
    }
    if (!strcmp(op, "ouverture") || !strcmp(op, "sous-titre") || !strcmp(op, "generique")) {
        memoriser();
        RxClip *c = courant();
        c->y = !strcmp(op, "ouverture") ? .5 : !strcmp(op, "generique") ? .2 : .85;
        c->taille = !strcmp(op, "sous-titre") ? 30 : 52;
        c->animation = !strcmp(op, "generique") ? 2 : 1;
        inspecter();
        modifier();
    }
}
static void navette(double sens) {
    quitter_source();
    v.rate = v.rate * sens > 0 ? CLAMP(v.rate * 2, -8, 8) : sens;
    if (v.rate < 0)
        gst_element_seek(GST_ELEMENT(v.pipeline), v.rate, GST_FORMAT_TIME,
                         GST_SEEK_FLAG_FLUSH | GST_SEEK_FLAG_ACCURATE, GST_SEEK_TYPE_SET, 0,
                         GST_SEEK_TYPE_SET, (gint64)(v.tete * GST_SECOND));
    else
        gst_element_seek(GST_ELEMENT(v.pipeline), v.rate, GST_FORMAT_TIME,
                         GST_SEEK_FLAG_FLUSH | GST_SEEK_FLAG_ACCURATE, GST_SEEK_TYPE_SET,
                         (gint64)(v.tete * GST_SECOND), GST_SEEK_TYPE_NONE, GST_CLOCK_TIME_NONE);
    v.lecture = TRUE;
    gst_element_set_state(GST_ELEMENT(v.pipeline), GST_STATE_PLAYING);
}
static gboolean touches(GtkWidget *w, GdkEventKey *e, gpointer d) {
    (void)w;
    (void)d;
    GtkWidget *focus = gtk_window_get_focus(GTK_WINDOW(v.fenetre));
    if (GTK_IS_ENTRY(focus) || GTK_IS_SPIN_BUTTON(focus) || GTK_IS_TEXT_VIEW(focus))
        return FALSE;
    if (e->state & GDK_CONTROL_MASK) {
        if (e->keyval == GDK_KEY_z || e->keyval == GDK_KEY_Z)
            action(NULL, e->state & GDK_SHIFT_MASK ? "retablir" : "annuler");
        else if (e->keyval == GDK_KEY_s)
            action(NULL, "sauver");
        else if (e->keyval == GDK_KEY_o)
            action(NULL, "ouvrir");
        else if (e->keyval == GDK_KEY_e)
            action(NULL, "exporter");
        else if (e->keyval == GDK_KEY_a) {
            selection_taille();
            for (guint i = 0; i < v.selection->len; i++)
                g_array_index(v.selection, gboolean, i) = TRUE;
            gtk_widget_queue_draw(v.frise);
        } else
            return FALSE;
        return TRUE;
    }
    switch (e->keyval) {
    case GDK_KEY_space:
        action(NULL, "lecture");
        break;
    case GDK_KEY_b:
    case GDK_KEY_B:
        action(NULL, "couper");
        break;
    case GDK_KEY_Delete:
        action(NULL, "supprimer");
        break;
    case GDK_KEY_Left:
        v.lecture = FALSE;
        gst_element_set_state(GST_ELEMENT(v.pipeline), GST_STATE_PAUSED);
        aller(v.tete - 1. / 30);
        break;
    case GDK_KEY_Right:
        v.lecture = FALSE;
        gst_element_set_state(GST_ELEMENT(v.pipeline), GST_STATE_PAUSED);
        aller(v.tete + 1. / 30);
        break;
    case GDK_KEY_j:
        navette(-1);
        break;
    case GDK_KEY_k:
        v.rate = 0;
        v.lecture = FALSE;
        gst_element_set_state(GST_ELEMENT(v.pipeline), GST_STATE_PAUSED);
        break;
    case GDK_KEY_l:
        navette(1);
        break;
    case GDK_KEY_F11:
        action(NULL, "plein");
        break;
    case GDK_KEY_Escape:
        if (v.plein)
            action(NULL, "plein");
        if (v.recadrage) {
            v.recadrage = FALSE;
            gtk_widget_hide(v.apercu);
            reconstruire();
        }
        break;
    default:
        return FALSE;
    }
    return TRUE;
}
static gboolean tick(GtkWidget *w, GdkFrameClock *clock, gpointer d) {
    (void)w;
    (void)clock;
    (void)d;
    if (v.lecture && !v.source_active) {
        gint64 t;
        if (gst_element_query_position(GST_ELEMENT(v.pipeline), GST_FORMAT_TIME, &t)) {
            v.tete = t / (double)GST_SECOND;
            gtk_widget_queue_draw(v.frise);
        }
    }
    char s[96];
    g_snprintf(s, sizeof s, "%02d:%05.2f  /  %02d:%05.2f", (int)v.tete / 60, fmod(v.tete, 60),
               (int)rx_duree(&v.plan) / 60, fmod(rx_duree(&v.plan), 60));
    gtk_label_set_text(GTK_LABEL(v.position), s);
    gtk_widget_set_visible(v.progres, v.occupe);
    if (v.occupe)
        gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(v.progres), g_atomic_int_get(&v.progression) / 100.);
    return G_SOURCE_CONTINUE;
}
static gboolean fermer(GtkWidget *w, GdkEvent *e, gpointer d) {
    (void)w;
    (void)e;
    (void)d;
    if (v.occupe || v.imports || v.chargement) {
        rx_message(v.fenetre, "Attendez la préparation des médias ou la fin de l’export avant de fermer.");
        return TRUE;
    }
    if (v.sauvegarde) {
        rx_message(v.fenetre, "L’enregistrement est en cours. Vous pourrez fermer dans un instant.");
        return TRUE;
    }
    if (v.plan.nombre) {
        v.fermeture = TRUE;
        sauvegarder(TRUE);
        return TRUE;
    }
    return FALSE;
}
static void detruire(GtkWidget *w, gpointer d) {
    (void)w;
    (void)d;
    v.ferme = TRUE;
    gtk_main_quit();
}
static GtkWidget *colonne(GtkWidget *parent, const char *titre) {
    GtkWidget *b = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_container_set_border_width(GTK_CONTAINER(b), 12);
    if (titre)
        gtk_box_pack_start(GTK_BOX(b), gtk_label_new(titre), FALSE, FALSE, 0);
    if (parent)
        gtk_box_pack_start(GTK_BOX(parent), b, TRUE, TRUE, 0);
    return b;
}
static GtkWidget *bouton(GtkWidget *b, const char *nom, const char *op) {
    return rx_bouton(b, nom, G_CALLBACK(action), (gpointer)op);
}
static GtkWidget *combo(GtkWidget *b, const char **noms, int n) {
    GtkWidget *c = gtk_combo_box_text_new();
    for (int i = 0; i < n; i++)
        gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(c), noms[i]);
    gtk_combo_box_set_active(GTK_COMBO_BOX(c), 0);
    gtk_box_pack_start(GTK_BOX(b), c, FALSE, FALSE, 0);
    g_signal_connect(c, "changed", G_CALLBACK(inspecteur_change), NULL);
    return c;
}
static GtkWidget *icone_action(const char *icone, const char *texte, const char *op) {
    GtkWidget *b = gtk_button_new_from_icon_name(icone, GTK_ICON_SIZE_BUTTON);
    gtk_widget_set_tooltip_text(b, texte);
    g_signal_connect(b, "clicked", G_CALLBACK(action), (gpointer)op);
    return b;
}
static void accueil_recent(GtkWidget *w, gpointer chemin) {
    (void)w;
    projet_ouvrir(chemin);
}
static void accueil_carte(GtkWidget *box, const char *icone, const char *titre,
                          const char *description, const char *op) {
    GtkWidget *b = gtk_button_new(), *contenu = colonne(NULL, NULL);
    gtk_widget_set_size_request(b, 260, 160);
    gtk_box_pack_start(GTK_BOX(contenu), gtk_image_new_from_icon_name(icone, GTK_ICON_SIZE_DIALOG), FALSE, FALSE, 8);
    GtkWidget *label = gtk_label_new(titre);
    gtk_style_context_add_class(gtk_widget_get_style_context(label), "title");
    gtk_box_pack_start(GTK_BOX(contenu), label, FALSE, FALSE, 0);
    label = gtk_label_new(description);
    gtk_label_set_line_wrap(GTK_LABEL(label), TRUE);
    gtk_box_pack_start(GTK_BOX(contenu), label, FALSE, FALSE, 0);
    gtk_container_add(GTK_CONTAINER(b), contenu);
    gtk_box_pack_start(GTK_BOX(box), b, TRUE, TRUE, 0);
    if (!strcmp(op, "express"))
        gtk_style_context_add_class(gtk_widget_get_style_context(b), "suggested-action");
    g_signal_connect(b, "clicked", G_CALLBACK(action), (gpointer)op);
}
/* Métadonnées des projets lues dans un travailleur, sans ralentir l’accueil. */
static gint recent_comparer(gconstpointer a, gconstpointer b) {
    time_t gauche = gtk_recent_info_get_modified((GtkRecentInfo *)a);
    time_t droite = gtk_recent_info_get_modified((GtkRecentInfo *)b);
    return gauche < droite ? 1 : gauche > droite ? -1 : 0;
}
static void recents_fil(GTask *t, gpointer o, gpointer data, GCancellable *a) {
    (void)o; (void)a;
    GPtrArray *lignes = g_ptr_array_new_with_free_func(g_free);
    GPtrArray *infos = data;
    for (guint i = 0; i < infos->len; i++) {
        GtkRecentInfo *info = g_ptr_array_index(infos, i);
        char *chemin = g_filename_from_uri(gtk_recent_info_get_uri(info), NULL, NULL);
        char *contenu = NULL;
        RxPlan plan = {0};
        GStatBuf st;
        if (chemin && !g_stat(chemin, &st) && st.st_size <= 32 * 1024 * 1024 && g_file_get_contents(chemin, &contenu, NULL, NULL) && rx_lire(contenu, &plan)) {
            char *nom = g_filename_display_basename(chemin);
            GDateTime *date = g_date_time_new_from_unix_local(gtk_recent_info_get_modified(info));
            char *jour = date ? g_date_time_format(date, "%d/%m/%Y · %H:%M") : g_strdup("Date inconnue");
            char *ligne = g_strdup_printf("%s\n%s · %02d:%02d", nom, jour,
                                         (int)rx_duree(&plan) / 60, (int)rx_duree(&plan) % 60);
            g_ptr_array_add(lignes, chemin); chemin = NULL;
            g_ptr_array_add(lignes, ligne);
            char *uri = plan.nombre ? g_filename_to_uri(plan.clips[0].chemin, NULL, NULL) : NULL;
            char *empreinte = uri ? g_compute_checksum_for_string(G_CHECKSUM_MD5, uri, -1) : NULL;
            char *png = empreinte ? g_strconcat(empreinte, ".png", NULL) : NULL;
            char *miniature = png ? g_build_filename(g_get_user_cache_dir(), "thumbnails", "normal", png, NULL) : g_strdup("");
            g_ptr_array_add(lignes, miniature);
            GdkPixbuf *image = *miniature ? gdk_pixbuf_new_from_file_at_scale(miniature, 96, 60, TRUE, NULL) : NULL;
            if (!image && plan.nombre) {
                GStatBuf media_stat;
                if (!g_stat(plan.clips[0].chemin, &media_stat)) {
                    char *signature = g_strdup_printf("%s:%lld:%lld", plan.clips[0].chemin,
                        (long long)media_stat.st_size, (long long)media_stat.st_mtime);
                    char *cle = g_compute_checksum_for_string(G_CHECKSUM_SHA256, signature, -1);
                    char *nom_cache = g_strdup_printf("%s/%s-0.jpg", v.cache, cle);
                    image = gdk_pixbuf_new_from_file_at_scale(nom_cache, 96, 60, TRUE, NULL);
                    g_free(nom_cache); g_free(cle); g_free(signature);
                }
                if (!image)
                    image = gdk_pixbuf_new_from_file_at_scale(plan.clips[0].chemin, 96, 60, TRUE, NULL);
            }
            if (image) {
                char cle[32]; g_snprintf(cle, sizeof cle, "miniature-%u", lignes->len - 3);
                g_object_set_data_full(G_OBJECT(t), cle, image, g_object_unref);
            }
            g_free(uri); g_free(empreinte); g_free(png);
            g_free(nom); g_free(jour);
            if (date) g_date_time_unref(date);
        }
        rx_plan_liberer(&plan); g_free(chemin); g_free(contenu);
    }
    g_task_return_pointer(t, lignes, (GDestroyNotify)g_ptr_array_unref);
}
static void recents_fin(GObject *o, GAsyncResult *r, gpointer d) {
    (void)o; (void)d;
    GPtrArray *lignes = g_task_propagate_pointer(G_TASK(r), NULL);
    if (!v.ferme && lignes) {
        if (!lignes->len)
            gtk_box_pack_start(GTK_BOX(v.recents), gtk_label_new("Vos prochains projets apparaîtront ici."), FALSE, FALSE, 12);
        for (guint i = 0; i + 2 < lignes->len; i += 3) {
            GtkWidget *b = gtk_button_new(), *ligne = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 16);
            char cle[32]; g_snprintf(cle, sizeof cle, "miniature-%u", i);
            GdkPixbuf *image = g_object_get_data(G_OBJECT(r), cle);
            gtk_box_pack_start(GTK_BOX(ligne), image ? gtk_image_new_from_pixbuf(image) : gtk_image_new_from_icon_name("video-x-generic", GTK_ICON_SIZE_DIALOG), FALSE, FALSE, 8);
            GtkWidget *label = gtk_label_new(g_ptr_array_index(lignes, i + 1));
            gtk_label_set_xalign(GTK_LABEL(label), 0);
            gtk_label_set_ellipsize(GTK_LABEL(label), PANGO_ELLIPSIZE_MIDDLE);
            gtk_box_pack_start(GTK_BOX(ligne), label, TRUE, TRUE, 8);
            gtk_container_add(GTK_CONTAINER(b), ligne);
            gtk_box_pack_start(GTK_BOX(v.recents), b, FALSE, FALSE, 4);
            g_object_set_data_full(G_OBJECT(b), "chemin", g_strdup(g_ptr_array_index(lignes, i)), g_free);
            g_signal_connect(b, "clicked", G_CALLBACK(accueil_recent), g_object_get_data(G_OBJECT(b), "chemin"));
        }
        gtk_widget_show_all(v.recents);
    }
    if (lignes) g_ptr_array_unref(lignes);
}
static void page_changee(GObject *o, GParamSpec *p, gpointer d) {
    (void)o; (void)p; (void)d;
    gboolean travail = !g_strcmp0(gtk_stack_get_visible_child_name(GTK_STACK(v.pile)), "montage");
    gtk_widget_set_visible(v.outils_top, travail);
    gtk_widget_set_visible(v.outils_export, travail);
    if (v.progres) gtk_widget_set_visible(v.progres, travail && v.occupe);
    if (v.etat) gtk_widget_set_visible(v.etat, travail);
}
/* Lecture du thème hors du fil GTK, puis application de la préférence. */
static void theme_fil(GTask *t, gpointer o, gpointer d, GCancellable *a) {
    (void)o;
    (void)d;
    (void)a;
    GKeyFile *f = g_key_file_new();
    char *p = g_build_filename(g_get_user_config_dir(), "ruxen", "desktop.ini", NULL);
    g_key_file_load_from_file(f, p, G_KEY_FILE_NONE, NULL);
    char *s = g_key_file_get_string(f, "Desktop", "theme-mode", NULL);
    g_task_return_pointer(t, s, g_free);
    g_key_file_unref(f);
    g_free(p);
}
static void theme_fin(GObject *o, GAsyncResult *r, gpointer d) {
    (void)o;
    (void)d;
    char *s = g_task_propagate_pointer(G_TASK(r), NULL);
    if (!v.ferme) {
        gboolean sombre = s && (!strcmp(s, "dark") || !strcmp(s, "sombre") || !strcmp(s, "1"));
        g_object_set(gtk_settings_get_default(), "gtk-application-prefer-dark-theme", sombre, NULL);
        GtkCssProvider *css = gtk_css_provider_new();
        gtk_css_provider_load_from_data(
            css,
            sombre ? "window {background:#14161f;color:#fbfaf7;} button,entry,combobox {border-radius:12px;}"
                   : "window {background:#fbfaf7;color:#14161f;} button,entry,combobox {border-radius:12px;}",
            -1, NULL);
        gtk_style_context_add_provider_for_screen(gdk_screen_get_default(), GTK_STYLE_PROVIDER(css),
                                                  GTK_STYLE_PROVIDER_PRIORITY_APPLICATION + 1);
        g_object_unref(css);
    }
    g_free(s);
}
int main(int argc, char **argv) {
    gst_init(&argc, &argv);
    gst_element_register(NULL, "ruxentemperature", GST_RANK_NONE, rx_temperature_get_type());
    ges_init();
    gtk_init(&argc, &argv);
    setlocale(LC_NUMERIC, "C");
    rx_style();
    GtkCssProvider *style = gtk_css_provider_new();
    gtk_css_provider_load_from_data(style, "#visionneuse {background:#1b1d24;} .title {font-size:20px;font-weight:bold;} .suggested-action {background:#e39b2d;color:#14161f;} flowboxchild {border-radius:12px;padding:8px;}", -1, NULL);
    gtk_style_context_add_provider_for_screen(gdk_screen_get_default(), GTK_STYLE_PROVIDER(style), GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
    g_object_unref(style);
    v.attente = g_queue_new();
    v.importes = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);
    v.px = 48;
    v.actif = -1;
    v.magnetique = TRUE;
    v.medias = g_ptr_array_new_with_free_func(media_liberer);
    v.selection = g_array_new(FALSE, TRUE, sizeof(gboolean));
    v.annulation = g_cancellable_new();
    v.cache = g_build_filename(g_get_user_cache_dir(), "ruxen", "montage", NULL);
    v.fenetre = rx_fenetre("Montage", &v.barre);
    rx_window_place(GTK_WINDOW(v.fenetre), 1280, 760);
    GtkWidget *racine = colonne(NULL, NULL);
    GtkWidget *page = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(page), GTK_POLICY_AUTOMATIC, GTK_POLICY_AUTOMATIC);
    gtk_container_add(GTK_CONTAINER(page), racine);
    gtk_container_add(GTK_CONTAINER(v.fenetre), page);
    gtk_widget_set_margin_bottom(racine, 84);
    GtkWidget *entete = v.barre;
    v.outils_top = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
    gtk_header_bar_pack_start(GTK_HEADER_BAR(entete), v.outils_top);
    const char *icones[] = {"edit-undo-symbolic", "edit-redo-symbolic", "edit-cut-symbolic"};
    const char *noms[] = {"Annuler", "Rétablir", "Couper"};
    const char *ops[] = {"annuler", "retablir", "couper"};
    for (int i = 0; i < 3; i++)
        gtk_box_pack_start(GTK_BOX(v.outils_top), icone_action(icones[i], noms[i], ops[i]), FALSE, FALSE, 0);
    GtkWidget *exporter_b = gtk_button_new_with_label("Exporter");
    gtk_style_context_add_class(gtk_widget_get_style_context(exporter_b), "suggested-action");
    g_signal_connect(exporter_b, "clicked", G_CALLBACK(action), "exporter");
    GtkWidget *actions_fin = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_header_bar_pack_end(GTK_HEADER_BAR(entete), actions_fin);
    gtk_box_pack_end(GTK_BOX(actions_fin), exporter_b, FALSE, FALSE, 0);
    GtkWidget *menu = gtk_menu_button_new(), *popover = gtk_popover_new(menu);
    gtk_button_set_image(GTK_BUTTON(menu), gtk_image_new_from_icon_name("open-menu-symbolic", GTK_ICON_SIZE_BUTTON));
    gtk_widget_set_tooltip_text(menu, "Actions du projet");
    gtk_menu_button_set_popover(GTK_MENU_BUTTON(menu), popover);
    GtkWidget *rares = colonne(NULL, NULL);
    gtk_container_add(GTK_CONTAINER(popover), rares);
    bouton(rares, "Nouveau projet", "nouveau"); bouton(rares, "Ouvrir un projet", "ouvrir");
    bouton(rares, "Enregistrer", "sauver"); bouton(rares, "Extraire l’audio", "audio");
    bouton(rares, "Annuler l’export", "annuler-export"); bouton(rares, "Ouvrir le dossier", "dossier");
    v.outils_export = actions_fin;
    gtk_box_pack_start(GTK_BOX(actions_fin), menu, FALSE, FALSE, 0);
    gtk_widget_show_all(rares);
    v.pile = gtk_stack_new();
    gtk_box_pack_start(GTK_BOX(racine), v.pile, TRUE, TRUE, 0);
    g_signal_connect(v.pile, "notify::visible-child-name", G_CALLBACK(page_changee), NULL);
    v.accueil = colonne(NULL, "Racontez votre histoire");
    gtk_stack_add_named(GTK_STACK(v.pile), v.accueil, "accueil");
    gtk_box_pack_start(GTK_BOX(v.accueil), gtk_label_new("Vos images, votre musique, votre montage."), FALSE, FALSE, 16);
    GtkWidget *cartes = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 18);
    gtk_box_pack_start(GTK_BOX(v.accueil), cartes, FALSE, FALSE, 8);
    accueil_carte(cartes, "document-new-symbolic", "Nouveau projet", "Créez un film à votre rythme.", "nouveau");
    accueil_carte(cartes, "media-playback-start-symbolic", "Montage express", "Choisissez vos clips et une musique. Votre film prend forme.", "express");
    GtkWidget *liens = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
    gtk_box_pack_start(GTK_BOX(v.accueil), liens, FALSE, FALSE, 8);
    bouton(liens, "Ouvrir un projet", "ouvrir");
    bouton(liens, "Récupérer la sauvegarde automatique", "recuperer");
    gtk_box_pack_start(GTK_BOX(v.accueil), gtk_label_new("Projets récents"), FALSE, FALSE, 8);
    v.recents = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    gtk_box_pack_start(GTK_BOX(v.accueil), rx_defiler(v.recents), TRUE, TRUE, 0);
    GPtrArray *infos = g_ptr_array_new_with_free_func((GDestroyNotify)gtk_recent_info_unref);
    GList *items = gtk_recent_manager_get_items(gtk_recent_manager_get_default());
    items = g_list_sort(items, recent_comparer);
    for (GList *l = items; l; l = l->next) {
        GtkRecentInfo *info = l->data;
        if (infos->len < 8 && g_str_has_suffix(gtk_recent_info_get_uri(info), ".rxmontage"))
            g_ptr_array_add(infos, gtk_recent_info_ref(info));
    }
    g_list_free_full(items, (GDestroyNotify)gtk_recent_info_unref);
    GTask *recents = g_task_new(NULL, NULL, recents_fin, NULL);
    g_task_set_task_data(recents, infos, (GDestroyNotify)g_ptr_array_unref);
    g_task_run_in_thread(recents, recents_fil); g_object_unref(recents);
    GtkWidget *vertical = gtk_paned_new(GTK_ORIENTATION_VERTICAL);
    gtk_stack_add_named(GTK_STACK(v.pile), vertical, "montage");
    GtkWidget *haut = gtk_paned_new(GTK_ORIENTATION_HORIZONTAL);
    gtk_paned_pack1(GTK_PANED(vertical), haut, TRUE, FALSE);
    GtkWidget *biblio = colonne(NULL, "Bibliothèque");
    v.panneau_biblio = biblio;
    gtk_widget_set_size_request(biblio, 280, 150);
    gtk_paned_pack1(GTK_PANED(haut), biblio, FALSE, FALSE);
    bouton(biblio, "Importer", "importer");
    bouton(biblio, "Ajouter au montage", "ajouter");
    v.bibliotheque = gtk_flow_box_new();
    gtk_flow_box_set_max_children_per_line(GTK_FLOW_BOX(v.bibliotheque), 3);
    gtk_flow_box_set_min_children_per_line(GTK_FLOW_BOX(v.bibliotheque), 2);
    gtk_flow_box_set_homogeneous(GTK_FLOW_BOX(v.bibliotheque), TRUE);
    gtk_flow_box_set_selection_mode(GTK_FLOW_BOX(v.bibliotheque), GTK_SELECTION_SINGLE);
    g_signal_connect(v.bibliotheque, "child-activated", G_CALLBACK(bibliotheque_activer), NULL);
    gtk_box_pack_start(GTK_BOX(biblio), rx_defiler(v.bibliotheque), TRUE, TRUE, 0);
    GtkWidget *droite = gtk_paned_new(GTK_ORIENTATION_HORIZONTAL);
    gtk_paned_pack2(GTK_PANED(haut), droite, TRUE, FALSE);
    GtkWidget *vue = colonne(NULL, "Visionneuse du montage");
    gtk_paned_pack1(GTK_PANED(droite), vue, TRUE, FALSE);
    v.sink = gst_element_factory_make("gtksink", NULL);
    v.pipeline = ges_pipeline_new();
    if (!v.sink || !v.pipeline) {
        g_printerr("La visionneuse du montage est indisponible.\n");
        return 1;
    }
    gst_object_ref_sink(v.sink);
    v.video = gtk_stack_new();
    GtkWidget *image_montage = NULL;
    g_object_get(v.sink, "widget", &image_montage, NULL);
    gtk_stack_add_named(GTK_STACK(v.video), image_montage, "montage");
    g_object_unref(image_montage);
    v.source = gst_element_factory_make("playbin", NULL);
    GstElement *source_sink = gst_element_factory_make("gtksink", NULL);
    if (v.source && source_sink) {
        g_object_set(v.source, "video-sink", source_sink, NULL);
        GstBus *b = gst_element_get_bus(v.source);
        v.bus_source = gst_bus_add_watch(b, source_message, NULL);
        gst_object_unref(b);
        GtkWidget *image_source = NULL;
        g_object_get(source_sink, "widget", &image_source, NULL);
        gtk_stack_add_named(GTK_STACK(v.video), image_source, "source");
        g_object_unref(image_source);
    }
    GtkWidget *overlay = gtk_overlay_new();
    gtk_container_add(GTK_CONTAINER(overlay), v.video);
    gtk_widget_set_size_request(overlay, 320, 180);
    gtk_box_pack_start(GTK_BOX(vue), overlay, TRUE, TRUE, 0);
    v.apercu = gtk_drawing_area_new();
    gtk_widget_set_hexpand(v.apercu, TRUE);
    gtk_widget_set_vexpand(v.apercu, TRUE);
    gtk_overlay_add_overlay(GTK_OVERLAY(overlay), v.apercu);
    gtk_widget_set_no_show_all(v.apercu, TRUE);
    gtk_widget_add_events(v.apercu, GDK_BUTTON_PRESS_MASK | GDK_BUTTON_RELEASE_MASK);
    g_signal_connect(v.apercu, "draw", G_CALLBACK(recadrer_dessin), NULL);
    g_signal_connect(v.apercu, "button-press-event", G_CALLBACK(recadrer_clic), NULL);
    g_signal_connect(v.apercu, "button-release-event", G_CALLBACK(recadrer_fin), NULL);
    gtk_widget_set_name(v.video, "visionneuse");
    GtkWidget *transport = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_widget_set_halign(transport, GTK_ALIGN_CENTER);
    gtk_box_pack_start(GTK_BOX(vue), transport, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(transport), icone_action("media-playback-start-symbolic", "Lecture / pause", "lecture"), FALSE, FALSE, 0);
    bouton(transport, "Plein écran", "plein");
    v.position = gtk_label_new("00:00 / 00:00");
    gtk_box_pack_start(GTK_BOX(vue), v.position, FALSE, FALSE, 0);
    v.inspecteur = colonne(NULL, "Inspecteur");
    GtkWidget *sc = rx_defiler(v.inspecteur);
    v.panneau_inspecteur = sc;
    gtk_widget_set_size_request(sc, 255, 150);
    gtk_paned_pack2(GTK_PANED(droite), sc, FALSE, FALSE);
    const double limites[][3] = {{.25, 4, .05}, {0, 2, .05}, {0, 30, .1},  {-1, 1, .02},
                                 {0, 2, .02},   {0, 2, .02}, {-1, 1, .02}, {0, 5, .1},
                                 {8, 200, 1},   {0, 1, .01}, {0, 1, .01}};
    for (int i = 0; i < 11; i++) {
        v.lignes[i] = colonne(v.inspecteur, NULL);
        gtk_box_pack_start(GTK_BOX(v.lignes[i]), gtk_label_new(titres_champs[i]), FALSE, FALSE, 0);
        v.champs[i] =
            gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, limites[i][0], limites[i][1], limites[i][2]);
        gtk_scale_set_draw_value(GTK_SCALE(v.champs[i]), TRUE);
        gtk_box_pack_start(GTK_BOX(v.lignes[i]), v.champs[i], FALSE, FALSE, 0);
        g_signal_connect(v.champs[i], "value-changed", G_CALLBACK(inspecteur_change), NULL);
    }
    v.groupe_video = colonne(v.inspecteur, NULL);
    const char *rot[] = {"Sans rotation", "Tourner de 90°", "Tourner de 180°", "Tourner de 270°"};
    v.rotation = combo(v.groupe_video, rot, 4);
    v.miroir = gtk_check_button_new_with_label("Retournement horizontal");
    gtk_box_pack_start(GTK_BOX(v.groupe_video), v.miroir, FALSE, FALSE, 0);
    g_signal_connect(v.miroir, "toggled", G_CALLBACK(inspecteur_change), NULL);
    bouton(v.groupe_video, "Recadrer sur l’image", "recadrer");
    const char *trans[] = {"Sans transition", "Fondu", "Fondu au noir", "Glissement", "Balayage"};
    v.transition = combo(v.inspecteur, trans, 5);
    GtkWidget *filtres = rx_ligne(v.groupe_video);
    bouton(filtres, "Naturel", "naturel");
    bouton(filtres, "Doux", "doux");
    bouton(filtres, "Noir et blanc", "noir-blanc");
    bouton(filtres, "Chaud", "chaud");
    v.groupe_titre = colonne(v.inspecteur, NULL);
    v.texte = gtk_text_view_new();
    gtk_text_view_set_wrap_mode(GTK_TEXT_VIEW(v.texte), GTK_WRAP_WORD_CHAR);
    gtk_box_pack_start(GTK_BOX(v.groupe_titre), gtk_label_new("Texte du titre"), FALSE, FALSE, 0);
    GtkWidget *texte_scroll = rx_defiler(v.texte);
    gtk_widget_set_size_request(texte_scroll, -1, 96);
    gtk_box_pack_start(GTK_BOX(v.groupe_titre), texte_scroll, FALSE, FALSE, 0);
    g_signal_connect(gtk_text_view_get_buffer(GTK_TEXT_VIEW(v.texte)), "changed",
                     G_CALLBACK(inspecteur_change), NULL);
    v.police = gtk_font_button_new_with_font("Manrope 48");
    gtk_box_pack_start(GTK_BOX(v.groupe_titre), v.police, FALSE, FALSE, 0);
    g_signal_connect(v.police, "font-set", G_CALLBACK(inspecteur_change), NULL);
    v.couleur = gtk_color_button_new();
    gtk_box_pack_start(GTK_BOX(v.groupe_titre), v.couleur, FALSE, FALSE, 0);
    g_signal_connect(v.couleur, "color-set", G_CALLBACK(inspecteur_change), NULL);
    const char *anim[] = {"Apparition directe", "Apparition en fondu", "Défilement du générique"};
    v.animation = combo(v.groupe_titre, anim, 3);
    bouton(v.groupe_titre, "Titre d’ouverture", "ouverture");
    bouton(v.groupe_titre, "Sous-titre bas d’écran", "sous-titre");
    bouton(v.groupe_titre, "Générique", "generique");
    GtkWidget *bas = colonne(NULL, NULL);
    v.panneau_timeline = bas;
    gtk_paned_pack2(GTK_PANED(vertical), bas, FALSE, FALSE);
    GtkWidget *outils_timeline = rx_ligne(bas);

    bouton(outils_timeline, "Supprimer", "supprimer");
    bouton(outils_timeline, "Magnétisme", "magnetique");
    bouton(outils_timeline, "Ajouter un titre", "titre");
    v.zoom = gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, 5, 240, 1);
    gtk_range_set_value(GTK_RANGE(v.zoom), v.px);
    gtk_widget_set_size_request(v.zoom, 150, -1);

    gtk_box_pack_start(GTK_BOX(v.outils_top), v.zoom, FALSE, FALSE, 0);
    gtk_widget_set_tooltip_text(v.zoom, "Zoom de la frise");
    gtk_scale_set_draw_value(GTK_SCALE(v.zoom), FALSE);
    g_signal_connect(v.zoom, "value-changed", G_CALLBACK(zoom_change), NULL);
    GtkTargetEntry trans_cible = {"application/x-ruxen-transition", GTK_TARGET_SAME_APP, 2};
    for (int i = 1; i <= 4; i++) {
        GtkWidget *b = gtk_button_new_with_label(trans[i]);
        gtk_box_pack_start(GTK_BOX(outils_timeline), b, FALSE, FALSE, 0);
        gtk_drag_source_set(b, GDK_BUTTON1_MASK, &trans_cible, 1, GDK_ACTION_COPY);
        g_signal_connect(b, "drag-data-get", G_CALLBACK(transition_glisser), GINT_TO_POINTER(i));
    }
    v.frise = gtk_drawing_area_new();
    gtk_widget_set_can_focus(v.frise, TRUE);
    gtk_widget_set_size_request(v.frise, 600, 302);
    v.scroll = rx_defiler(v.frise);
    gtk_box_pack_start(GTK_BOX(bas), v.scroll, TRUE, TRUE, 0);
    gtk_widget_add_events(v.frise, GDK_BUTTON_PRESS_MASK | GDK_BUTTON_RELEASE_MASK | GDK_POINTER_MOTION_MASK |
                                       GDK_SCROLL_MASK | GDK_SMOOTH_SCROLL_MASK);
    g_signal_connect(v.frise, "draw", G_CALLBACK(dessiner), NULL);
    g_signal_connect(v.frise, "button-press-event", G_CALLBACK(clic), NULL);
    g_signal_connect(v.frise, "button-release-event", G_CALLBACK(relacher), NULL);
    g_signal_connect(v.frise, "motion-notify-event", G_CALLBACK(mouvement), NULL);
    g_signal_connect(v.frise, "scroll-event", G_CALLBACK(molette), NULL);
    GtkTargetEntry cibles[] = {{"text/uri-list", 0, 0},
                               {"application/x-ruxen-media", GTK_TARGET_SAME_APP, 1},
                               {"application/x-ruxen-transition", GTK_TARGET_SAME_APP, 2}};
    gtk_drag_dest_set(v.frise, GTK_DEST_DEFAULT_ALL, cibles, 3, GDK_ACTION_COPY);
    g_signal_connect(v.frise, "drag-data-received", G_CALLBACK(depot), NULL);
    gtk_drag_dest_set(v.bibliotheque, GTK_DEST_DEFAULT_ALL, cibles, 1, GDK_ACTION_COPY);
    g_signal_connect(v.bibliotheque, "drag-data-received", G_CALLBACK(depot), NULL);
    v.progres = gtk_progress_bar_new();
    gtk_box_pack_start(GTK_BOX(racine), v.progres, FALSE, FALSE, 0);
    v.etat = gtk_label_new("Créez un projet ou essayez le montage express.");
    gtk_box_pack_start(GTK_BOX(racine), v.etat, FALSE, FALSE, 0);
    g_signal_connect(v.fenetre, "key-press-event", G_CALLBACK(touches), NULL);
    g_signal_connect(v.fenetre, "delete-event", G_CALLBACK(fermer), NULL);
    g_signal_connect(v.fenetre, "destroy", G_CALLBACK(detruire), NULL);
    gtk_widget_add_tick_callback(v.fenetre, tick, NULL, NULL);
    g_timeout_add_seconds(30, automatique, NULL);
    GTask *theme = g_task_new(NULL, NULL, theme_fin, NULL);
    g_task_run_in_thread(theme, theme_fil);
    g_object_unref(theme);
    gtk_widget_show_all(v.fenetre);
    gtk_widget_hide(v.apercu);
    gtk_widget_set_sensitive(v.inspecteur, FALSE);
    gtk_stack_set_visible_child_name(GTK_STACK(v.pile), "accueil");
    page_changee(NULL, NULL, NULL);
    reconstruire();
    if (argc > 1) {
        gtk_stack_set_visible_child_name(GTK_STACK(v.pile), "montage");
        v.argument = g_canonicalize_filename(argv[1], NULL);
        ouvrir(argv[1]);
    }
    gtk_main();
    if (v.retard)
        g_source_remove(v.retard);
    if (v.bus)
        g_source_remove(v.bus);
    if (v.bus_source)
        g_source_remove(v.bus_source);
    gst_element_set_state(GST_ELEMENT(v.pipeline), GST_STATE_NULL);
    if (v.source)
        gst_element_set_state(v.source, GST_STATE_NULL);
    /* La fermeture attend la sauvegarde automatique avant de quitter la boucle GTK. */
    return 0;
}
