/* Modèle autonome ; aucun accès disque, aucune dépendance graphique. */
#ifndef RUXEN_MONTAGE_MODELE_H
#define RUXEN_MONTAGE_MODELE_H
#include <ctype.h>
#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef struct {
    char chemin[4096], texte[1024], police[256];
    int piste, rotation, miroir, transition, style, animation;
    unsigned couleur;
    double debut, fin, duree, position, vitesse, volume, fondu, liaison;
    double luminosite, contraste, saturation, temperature;
    double gauche, droite, haut, bas, taille, x, y;
} RxClip;
typedef struct {
    RxClip *clips;
    size_t nombre;
} RxPlan;
typedef struct RxEtat {
    RxPlan plan;
    struct RxEtat *suivant;
} RxEtat;
typedef struct {
    RxEtat *annuler, *retablir;
} RxHistorique;
static inline RxClip rx_clip_defaut(void) {
    RxClip c = {0};
    c.vitesse = c.volume = c.contraste = c.saturation = 1;
    c.taille = 48;
    c.x = .5;
    c.y = .85;
    c.couleur = 0xffffffff;
    strcpy(c.police, "Manrope");
    return c;
}
static inline double rx_longueur(const RxClip *c) { return (c->fin - c->debut) / c->vitesse; }
static inline double rx_duree(const RxPlan *p) {
    double t = 0;
    for (size_t i = 0; i < p->nombre; i++)
        t = fmax(t, p->clips[i].position + rx_longueur(p->clips + i));
    return t;
}
static inline void rx_plan_liberer(RxPlan *p) {
    free(p->clips);
    *p = (RxPlan){0};
}
static inline int rx_plan_copier(RxPlan *d, const RxPlan *s) {
    RxClip *c = s->nombre ? malloc(s->nombre * sizeof *c) : NULL;
    if (s->nombre && !c)
        return 0;
    if (c)
        memcpy(c, s->clips, s->nombre * sizeof *c);
    *d = (RxPlan){c, s->nombre};
    return 1;
}
static inline int rx_ajouter(RxPlan *p, RxClip c) {
    RxClip *n = realloc(p->clips, (p->nombre + 1) * sizeof *n);
    if (!n)
        return 0;
    p->clips = n;
    p->clips[p->nombre++] = c;
    return 1;
}
static inline void rx_retirer(RxPlan *p, size_t i) {
    if (i >= p->nombre)
        return;
    memmove(p->clips + i, p->clips + i + 1, (p->nombre - i - 1) * sizeof *p->clips);
    p->nombre--;
}
/* L'ordre du tableau est l'ordre de montage de chaque piste. */
static inline void rx_aimanter(RxPlan *p) {
    double fin[3] = {0}, precedent[3] = {0};
    for (size_t i = 0; i < p->nombre; i++) {
        RxClip *c = p->clips + i;
        double chevauchement =
            c->transition ? fmin(c->liaison, fmin(precedent[c->piste] / 2, rx_longueur(c) / 2)) : 0;
        c->position = fmax(0, fin[c->piste] - chevauchement);
        fin[c->piste] = c->position + rx_longueur(c);
        precedent[c->piste] = rx_longueur(c);
    }
}
static inline int rx_couper(RxPlan *p, size_t i, double temps) {
    if (i >= p->nombre)
        return 0;
    RxClip c = p->clips[i];
    double source = c.debut + (temps - c.position) * c.vitesse;
    if (source - c.debut < .04 || c.fin - source < .04)
        return 0;
    if (!rx_ajouter(p, c))
        return 0;
    memmove(p->clips + i + 2, p->clips + i + 1, (p->nombre - i - 2) * sizeof c);
    p->clips[i + 1] = c;
    p->clips[i].fin = source;
    p->clips[i + 1].debut = source;
    p->clips[i + 1].position = temps;
    p->clips[i + 1].transition = 0;
    return 1;
}
static inline void rx_pile_vider(RxEtat **pile) {
    while (*pile) {
        RxEtat *e = *pile;
        *pile = e->suivant;
        rx_plan_liberer(&e->plan);
        free(e);
    }
}
static inline int rx_memoriser(RxHistorique *h, const RxPlan *p) {
    RxEtat *e = calloc(1, sizeof *e);
    if (!e)
        return 0;
    if (!rx_plan_copier(&e->plan, p)) {
        free(e);
        return 0;
    }
    e->suivant = h->annuler;
    h->annuler = e;
    rx_pile_vider(&h->retablir);
    return 1;
}
static inline int rx_historique(RxPlan *p, RxEtat **de, RxEtat **vers) {
    if (!*de)
        return 0;
    RxEtat *e = *de;
    *de = e->suivant;
    RxPlan courant = *p;
    *p = e->plan;
    e->plan = courant;
    e->suivant = *vers;
    *vers = e;
    return 1;
}
/* JSON lisible, nombres indépendants de la locale (l'application fixe LC_NUMERIC=C). */
static inline void rx_json_chaine(FILE *f, const char *s) {
    fputc('"', f);
    for (; *s; s++) {
        unsigned char c = (unsigned char)*s;
        if (c == '"' || c == '\\') {
            fputc('\\', f);
            fputc(c, f);
        } else if (c < 32)
            fprintf(f, "\\u%04x", c);
        else
            fputc(c, f);
    }
    fputc('"', f);
}
#define RX_REELS(X)                                                                                          \
    X(debut)                                                                                                 \
    X(fin)                                                                                                   \
    X(duree)                                                                                                 \
    X(position) X(vitesse) X(volume) X(fondu) X(liaison) X(luminosite) X(contraste) X(saturation)            \
        X(temperature) X(gauche) X(droite) X(haut) X(bas) X(taille) X(x) X(y)
#define RX_ENTIERS(X) X(piste) X(rotation) X(miroir) X(transition) X(style) X(animation)
static inline int rx_ecrire(FILE *f, const RxPlan *p) {
    fputs("{\"version\":1,\"clips\":[\n", f);
    for (size_t i = 0; i < p->nombre; i++) {
        const RxClip *c = p->clips + i;
        fputs(" {\"chemin\":", f);
        rx_json_chaine(f, c->chemin);
        fputs(",\"texte\":", f);
        rx_json_chaine(f, c->texte);
        fputs(",\"police\":", f);
        rx_json_chaine(f, c->police);
#define RX_ECRIRE_REEL(n) fprintf(f, ",\"" #n "\":%.17g", c->n);
        RX_REELS(RX_ECRIRE_REEL)
#undef RX_ECRIRE_REEL
#define RX_ECRIRE_ENTIER(n) fprintf(f, ",\"" #n "\":%d", c->n);
        RX_ENTIERS(RX_ECRIRE_ENTIER)
#undef RX_ECRIRE_ENTIER
        fprintf(f, ",\"couleur\":%u}%s\n", c->couleur, i + 1 < p->nombre ? "," : "");
    }
    fputs("]}\n", f);
    return !ferror(f);
}
static inline void rx_blanc(const char **s) {
    while (isspace((unsigned char)**s))
        (*s)++;
}
static inline int rx_symbole(const char **s, char c) {
    rx_blanc(s);
    if (**s != c)
        return 0;
    (*s)++;
    return 1;
}
static inline int rx_lire_chaine(const char **s, char *d, size_t cap) {
    if (!rx_symbole(s, '"'))
        return 0;
    size_t n = 0;
    while (**s && **s != '"') {
        unsigned char c = (unsigned char)*(*s)++;
        if (c == '\\') {
            c = (unsigned char)*(*s)++;
            if (c == 'u') {
                unsigned v = 0;
                for (int j = 0; j < 4; j++) {
                    unsigned char h = (unsigned char)**s;
                    if (!isxdigit(h))
                        return 0;
                    (*s)++;
                    v = v * 16 + (h <= '9' ? h - '0' : tolower(h) - 'a' + 10);
                }
                if (!v || v > 127)
                    return 0;
                c = (unsigned char)v;
            } else if (c == 'n')
                c = '\n';
            else if (c == 'r')
                c = '\r';
            else if (c == 't')
                c = '\t';
            else if (c != '"' && c != '\\' && c != '/')
                return 0;
        } else if (c < 32)
            return 0;
        if (n + 1 >= cap)
            return 0;
        d[n++] = (char)c;
    }
    d[n] = 0;
    return rx_symbole(s, '"');
}
static inline int rx_clip_valide(const RxClip *c) {
#define RX_FINITE(n)                                                                                         \
    if (!isfinite(c->n))                                                                                     \
        return 0;
    RX_REELS(RX_FINITE)
#undef RX_FINITE
    return c->piste >= 0 && c->piste < 3 && c->debut >= 0 && c->fin <= c->duree && c->fin - c->debut >= .04 &&
           c->duree <= 86400 && c->position >= 0 && c->position <= 86400 && c->vitesse >= .25 &&
           c->vitesse <= 4 && c->volume >= 0 && c->volume <= 2 && c->fondu >= 0 && c->fondu <= 30 &&
           c->liaison >= 0 && c->liaison <= 5 && c->rotation >= 0 && c->rotation <= 3 &&
           (c->miroir == 0 || c->miroir == 1) && c->animation >= 0 && c->animation <= 2 &&
           c->transition >= 0 && c->transition <= 4 && c->taille >= 8 && c->taille <= 200 && c->x >= 0 &&
           c->x <= 1 && c->y >= 0 && c->y <= 1 && c->gauche >= 0 && c->droite >= 0 && c->haut >= 0 &&
           c->bas >= 0 && c->gauche + c->droite < .95 && c->haut + c->bas < .95 && c->luminosite >= -1 &&
           c->luminosite <= 1 && c->contraste >= 0 && c->contraste <= 2 && c->saturation >= 0 &&
           c->saturation <= 2 && c->temperature >= -1 && c->temperature <= 1 &&
           (c->piste == 1 || c->chemin[0] == '/') && c->police[0];
}
static inline int rx_lire(const char *s, RxPlan *sortie) {
    RxPlan p = {0};
    char cle[64];
    if (!rx_symbole(&s, '{') || !rx_lire_chaine(&s, cle, sizeof cle) || strcmp(cle, "version") ||
        !rx_symbole(&s, ':') || !rx_symbole(&s, '1') || !rx_symbole(&s, ',') ||
        !rx_lire_chaine(&s, cle, sizeof cle) || strcmp(cle, "clips") || !rx_symbole(&s, ':') ||
        !rx_symbole(&s, '['))
        return 0;
    rx_blanc(&s);
    while (*s != ']') {
        RxClip c = rx_clip_defaut();
        if (p.nombre >= 10000 || !rx_symbole(&s, '{'))
            goto erreur;
        do {
            if (!rx_lire_chaine(&s, cle, sizeof cle) || !rx_symbole(&s, ':'))
                goto erreur;
            if (!strcmp(cle, "chemin")) {
                if (!rx_lire_chaine(&s, c.chemin, sizeof c.chemin))
                    goto erreur;
            } else if (!strcmp(cle, "texte")) {
                if (!rx_lire_chaine(&s, c.texte, sizeof c.texte))
                    goto erreur;
            } else if (!strcmp(cle, "police")) {
                if (!rx_lire_chaine(&s, c.police, sizeof c.police))
                    goto erreur;
            } else {
                char *fin;
                errno = 0;
                double v = strtod(s, &fin);
                if (fin == s || errno || !isfinite(v))
                    goto erreur;
                s = fin;
                if (!strcmp(cle, "couleur")) {
                    if (v < 0 || v > 4294967295.0 || floor(v) != v)
                        goto erreur;
                    c.couleur = (unsigned)v;
                }
#define RX_LIRE_REEL(n) else if (!strcmp(cle, #n)) c.n = v;
                RX_REELS(RX_LIRE_REEL)
#undef RX_LIRE_REEL
#define RX_LIRE_ENTIER(n)                                                                                    \
    else if (!strcmp(cle, #n)) {                                                                             \
        if (v < -2147483647 || v > 2147483647 || floor(v) != v)                                              \
            goto erreur;                                                                                     \
        c.n = (int)v;                                                                                        \
    }
                RX_ENTIERS(RX_LIRE_ENTIER)
#undef RX_LIRE_ENTIER
                else goto erreur;
            }
            rx_blanc(&s);
            if (*s != ',')
                break;
            s++;
        } while (1);
        if (!rx_symbole(&s, '}') || !rx_clip_valide(&c) || !rx_ajouter(&p, c))
            goto erreur;
        rx_blanc(&s);
        if (*s != ',')
            break;
        s++;
        rx_blanc(&s);
        if (*s == ']')
            goto erreur;
    }
    if (!rx_symbole(&s, ']') || !rx_symbole(&s, '}'))
        goto erreur;
    rx_blanc(&s);
    if (*s)
        goto erreur;
    *sortie = p;
    return 1;
erreur:
    rx_plan_liberer(&p);
    return 0;
}
#ifdef RUXEN_MONTAGE_TEST
#include <assert.h>
int main(void) {
    RxPlan p = {0}, q = {0};
    RxHistorique h = {0};
    RxClip c = rx_clip_defaut();
    strcpy(c.chemin, "/Films/été \"bleu\".mp4");
    c.fin = c.duree = 10;
    assert(rx_clip_valide(&c));
    assert(rx_ajouter(&p, c));
    assert(rx_memoriser(&h, &p));
    assert(rx_couper(&p, 0, 4));
    assert(p.nombre == 2 && p.clips[1].debut == 4);
    assert(!rx_couper(&p, 0, .001));
    assert(rx_historique(&p, &h.annuler, &h.retablir) && p.nombre == 1);
    assert(rx_historique(&p, &h.retablir, &h.annuler) && p.nombre == 2);
    p.clips[1].position = 100;
    rx_aimanter(&p);
    assert(p.clips[1].position == 4);
    p.clips[1].transition = 1;
    p.clips[1].liaison = 1;
    rx_aimanter(&p);
    assert(p.clips[1].position == 3 && rx_duree(&p) == 9);
    FILE *f = tmpfile();
    assert(f && rx_ecrire(f, &p));
    long n = ftell(f);
    rewind(f);
    char *s = calloc((size_t)n + 1, 1);
    assert(fread(s, 1, (size_t)n, f) == (size_t)n);
    fclose(f);
    assert(rx_lire(s, &q));
    assert(q.nombre == 2 && !strcmp(p.clips[0].chemin, q.clips[0].chemin));
    assert(q.clips[1].position == 3);
    rx_retirer(&q, 0);
    assert(q.nombre == 1);
    /* Toute troncature du document doit être refusée sans fuite. */
    for (long i = 0; i < n - 2; i++) {
        char avant = s[i];
        s[i] = 0;
        RxPlan invalide = {0};
        assert(!rx_lire(s, &invalide));
        s[i] = avant;
    }
    free(s);
    rx_plan_liberer(&q);
    assert(!rx_lire("{\"version\":1,\"clips\":[{\"vitesse\":0}]}", &q));
    assert(!rx_lire("{\"version\":2,\"clips\":[]}", &q));
    assert(!rx_lire("{\"version\":1,\"clips\":[{\"piste\":9,\"fin\":1,\"duree\":1}]}", &q));
    /* Les pistes son et titre ne déplacent pas les blocs vidéo. */
    RxClip son = rx_clip_defaut();
    strcpy(son.chemin, "/Musique/test.ogg");
    son.piste = 2;
    son.fin = son.duree = 2;
    assert(rx_ajouter(&p, son));
    rx_aimanter(&p);
    assert(p.clips[2].position == 0 && p.clips[1].position == 3);
    rx_retirer(&p, 2);
    c.vitesse = NAN;
    assert(!rx_clip_valide(&c));
    for (int i = 0; i < 1000; i++)
        assert(rx_memoriser(&h, &p));
    for (int i = 0; i < 1000; i++)
        assert(rx_historique(&p, &h.annuler, &h.retablir));
    rx_plan_liberer(&p);
    rx_pile_vider(&h.annuler);
    rx_pile_vider(&h.retablir);
    puts("Montage : coupe, magnétisme, transitions, 1000 annulations et JSON vérifiés.");
    return 0;
}
#endif
#endif
