/* Calculs indépendants de GTK, utilisés par les tâches de retouche. */
#ifndef RUXEN_PHOTOS_PIXELS_H
#define RUXEN_PHOTOS_PIXELS_H
#include <math.h>
#include <string.h>
typedef enum {
    RX_PHOTO_LUMIERE,RX_PHOTO_CONTRASTE,RX_PHOTO_SATURATION,
    RX_PHOTO_TEMPERATURE,RX_PHOTO_NB,RX_PHOTO_SEPIA,RX_PHOTO_VIF,
    RX_PHOTO_NET,RX_PHOTO_DOUX,RX_PHOTO_REDRESSER
}
RxPhotoEffet;
static inline unsigned char rx_photo_canal(double valeur) {
    return (unsigned char)(valeur<0?0:valeur>255?255:valeur);
}
static inline void rx_photo_pixel(const unsigned char *pixels,int pas,int canaux,
int largeur,int hauteur,int x,int y,RxPhotoEffet effet,double valeur,
double cosinus,double sinus,unsigned char *sortie) {
    const unsigned char *s=pixels+y*pas+x*canaux;
    if(effet==RX_PHOTO_REDRESSER) {
        double sx=cosinus*(x-largeur/2.0)+sinus*(y-hauteur/2.0)+largeur/2.0;
        double sy=-sinus*(x-largeur/2.0)+cosinus*(y-hauteur/2.0)+hauteur/2.0;
        if(sx<0||sy<0||sx>largeur-1||sy>hauteur-1) {
            memset(sortie,0,(size_t)canaux);
            return;
        }
        int ax=(int)floor(sx),ay=(int)floor(sy);
        int bx=ax+1<largeur?ax+1:ax,by=ay+1<hauteur?ay+1:ay;
        double dx=sx-ax,dy=sy-ay;
        for(int c=0;c<canaux;c++)sortie[c]=rx_photo_canal(
        (1-dy)*((1-dx)*pixels[ay*pas+ax*canaux+c]+dx*pixels[ay*pas+bx*canaux+c])+
        dy*((1-dx)*pixels[by*pas+ax*canaux+c]+dx*pixels[by*pas+bx*canaux+c]));
        return;
    }
    double r=s[0],g=s[1],b=s[2],gris=.2126*r+.7152*g+.0722*b;
    switch(effet) {
        case RX_PHOTO_LUMIERE:r+=valeur;
        g+=valeur;
        b+=valeur;
        break;
        case RX_PHOTO_CONTRASTE:r=(r-128)*valeur+128;
        g=(g-128)*valeur+128;
        b=(b-128)*valeur+128;
        break;
        case RX_PHOTO_SATURATION:r=gris+(r-gris)*valeur;
        g=gris+(g-gris)*valeur;
        b=gris+(b-gris)*valeur;
        break;
        case RX_PHOTO_TEMPERATURE:r+=valeur;
        b-=valeur;
        break;
        case RX_PHOTO_NB:r=g=b=gris;
        break;
        case RX_PHOTO_SEPIA:r=.393*s[0]+.769*s[1]+.189*s[2];
        g=.349*s[0]+.686*s[1]+.168*s[2];
        b=.272*s[0]+.534*s[1]+.131*s[2];
        break;
        case RX_PHOTO_VIF:r=(gris+(r-gris)*1.3-128)*1.1+128;
        g=(gris+(g-gris)*1.3-128)*1.1+128;
        b=(gris+(b-gris)*1.3-128)*1.1+128;
        break;
        case RX_PHOTO_NET:case RX_PHOTO_DOUX: {
            double sommes[3]= {
                0,0,0
            };
            int nombre=0;
            int haut=y>0?y-1:0,bas=y+1<hauteur?y+1:hauteur-1;
            int gauche=x>0?x-1:0,droite=x+1<largeur?x+1:largeur-1;
            for(int yy=haut;yy<=bas;yy++)for(int xx=gauche;xx<=droite;xx++) {
                const unsigned char *p=pixels+yy*pas+xx*canaux;
                for(int c=0;c<3;c++)sommes[c]+=p[c];
                nombre++;
            }
            double force=effet==RX_PHOTO_NET?valeur:-1;
            r+=force*(r-sommes[0]/nombre);
            g+=force*(g-sommes[1]/nombre);
            b+=force*(b-sommes[2]/nombre);
            break;
        }
        case RX_PHOTO_REDRESSER:break;
    }
    sortie[0]=rx_photo_canal(r);
    sortie[1]=rx_photo_canal(g);
    sortie[2]=rx_photo_canal(b);
    if(canaux==4)sortie[3]=s[3];
}
typedef struct {
    int x,y,largeur,hauteur;
}
RxPhotoRectangle;
static inline int rx_photo_rectangle(double x0,double y0,double x1,double y1,
int largeur,int hauteur,double ratio,RxPhotoRectangle *r) {
    if(largeur<1||hauteur<1||!isfinite(x0)||!isfinite(y0)||!isfinite(x1)||!isfinite(y1)||!isfinite(ratio)||ratio<0)return 0;
    double a=fmin(fmax(fmin(x0,x1),0),largeur-1),b=fmin(fmax(fmin(y0,y1),0),hauteur-1);
    double w=fmin(fmax(fmax(x0,x1),0),largeur)-a,h=fmin(fmax(fmax(y0,y1),0),hauteur)-b;
    if(ratio>0&&h>0) {
        if(w/h>ratio)w=h*ratio;
        else h=w/ratio;
    }
    r->x=(int)a;
    r->y=(int)b;
    r->largeur=(int)w;
    r->hauteur=(int)h;
    return r->largeur>0&&r->hauteur>0&&r->x+r->largeur<=largeur&&r->y+r->hauteur<=hauteur;
}
#ifdef RUXEN_PHOTOS_TEST
#include <assert.h>
#include <stdio.h>
int main(void) {
    unsigned char source[12]= {
        100,150,200,7,100,150,200,13,100,150,200,255
    },sortie[4];
    rx_photo_pixel(source,12,4,3,1,0,0,RX_PHOTO_LUMIERE,100,1,0,sortie);
    assert(sortie[0]==200&&sortie[1]==250&&sortie[2]==255&&sortie[3]==7);
    rx_photo_pixel(source,12,4,3,1,2,0,RX_PHOTO_TEMPERATURE,-200,1,0,sortie);
    assert(sortie[0]==0&&sortie[2]==255&&sortie[3]==255);
    rx_photo_pixel(source,12,4,3,1,1,0,RX_PHOTO_SATURATION,0,1,0,sortie);
    assert(sortie[0]==sortie[1]&&sortie[1]==sortie[2]&&sortie[3]==13);
    for(int x=0;x<3;x++)for(int effet=RX_PHOTO_NET;effet<=RX_PHOTO_DOUX;effet++) {
        rx_photo_pixel(source,12,4,3,1,x,0,(RxPhotoEffet)effet,2,1,0,sortie);
        assert(!memcmp(sortie,source+x*4,4));
    }
    for(int x=0;x<3;x++) {
        rx_photo_pixel(source,12,4,3,1,x,0,RX_PHOTO_REDRESSER,0,1,0,sortie);
        assert(!memcmp(sortie,source+x*4,4));
    }
    unsigned char gris[27];
    memset(gris,128,sizeof gris);
    for(int effet=RX_PHOTO_LUMIERE;effet<=RX_PHOTO_REDRESSER;effet++)for(int y=0;y<3;y++)for(int x=0;x<3;x++) {
        rx_photo_pixel(gris,9,3,3,3,x,y,(RxPhotoEffet)effet,.75,.7,.7,sortie);
    }
    RxPhotoRectangle r;
    assert(rx_photo_rectangle(90,80,-10,-20,100,100,1,&r));
    assert(r.x==0&&r.y==0&&r.largeur==80&&r.hauteur==80);
    assert(rx_photo_rectangle(0,0,1920,1080,1920,1080,16.0/9,&r));
    assert(r.largeur==1920&&r.hauteur==1080);
    assert(!rx_photo_rectangle(0,0,0,0,100,100,0,&r));
    assert(!rx_photo_rectangle(NAN,0,1,1,100,100,0,&r));
    puts("Retouches : bornes, alpha, filtres, bords, redressement et recadrage vérifiés.");
    return 0;
}
#endif
#endif
