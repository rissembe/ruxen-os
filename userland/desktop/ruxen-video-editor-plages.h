/* Calcul des coupes dans le temps de la source, indépendamment de GES. */
#ifndef RUXEN_VIDEO_EDITOR_PLAGES_H
#define RUXEN_VIDEO_EDITOR_PLAGES_H
#include <math.h>
typedef struct {
    double debut,fin;
}
RxVideoPlage;
static inline int rx_video_plage_valide(RxVideoPlage p,double duree) {
    return isfinite(p.debut)&&isfinite(p.fin)&&isfinite(duree)&&p.debut>=0&&p.fin<=duree&&p.fin-p.debut>=.04;
}
static inline int rx_video_diviser(RxVideoPlage p,double instant,RxVideoPlage sortie[2]) {
    if(!isfinite(instant)||instant-p.debut<.04||p.fin-instant<.04)return 0;
    sortie[0]=(RxVideoPlage) {
        p.debut,instant
    };
    sortie[1]=(RxVideoPlage) {
        instant,p.fin
    };
    return 1;
}
/* -1 = saisie invalide, sinon nombre de passages conservés (0 à 2). */
static inline int rx_video_retirer(RxVideoPlage p,RxVideoPlage coupe,RxVideoPlage sortie[2]) {
    if(!isfinite(coupe.debut)||!isfinite(coupe.fin)||coupe.debut<p.debut||coupe.fin>p.fin||coupe.fin<=coupe.debut)return -1;
    int n=0;
    if(coupe.debut-p.debut>=.04)sortie[n++]=(RxVideoPlage) {
        p.debut,coupe.debut
    };
    if(p.fin-coupe.fin>=.04)sortie[n++]=(RxVideoPlage) {
        coupe.fin,p.fin
    };
    return n;
}
#ifdef RUXEN_VIDEO_PLAGES_TEST
#include <assert.h>
#include <stdio.h>
int main(void) {
    RxVideoPlage p= {
        2,12
    },resultats[2];
    assert(rx_video_plage_valide(p,20));
    assert(!rx_video_plage_valide(p,10));
    assert(!rx_video_plage_valide((RxVideoPlage) {
        -1,4
    },20));
    assert(rx_video_diviser(p,7,resultats));
    assert(resultats[0].debut==2&&resultats[0].fin==7&&resultats[1].debut==7&&resultats[1].fin==12);
    assert(!rx_video_diviser(p,2,resultats));
    assert(!rx_video_diviser(p,NAN,resultats));
    assert(rx_video_retirer(p,(RxVideoPlage) {
        5,9
    },resultats)==2);
    assert(resultats[0].debut==2&&resultats[0].fin==5&&resultats[1].debut==9&&resultats[1].fin==12);
    assert(rx_video_retirer(p,(RxVideoPlage) {
        2,9
    },resultats)==1&&resultats[0].debut==9);
    assert(rx_video_retirer(p,p,resultats)==0);
    assert(rx_video_retirer(p,(RxVideoPlage) {
        1,8
    },resultats)==-1);
    assert(rx_video_retirer(p,(RxVideoPlage) {
        9,5
    },resultats)==-1);
    puts("Vidéo : validité, division, suppression interne et coupes aux bords vérifiées.");
    return 0;
}
#endif
#endif
