#ifndef RUXEN_GFX_H
#define RUXEN_GFX_H
/* Rendu RGB commun : splash et installateur. Fonctions internes au TU. */
typedef struct { float x,y; } Pt;
typedef struct { unsigned char r,g,b; } Color;
static const Color ink={230,238,242}, muted={143,163,176}, amber={24,128,255};
static unsigned char *rgb;
static int W,H;
static unsigned char *gfx_bg;static int gfx_bg_w,gfx_bg_h;
static int gfx_clip_on,gfx_x0,gfx_y0,gfx_x1,gfx_y1;
static void gfx_clip(int x0,int y0,int x1,int y1){gfx_clip_on=1;gfx_x0=x0;gfx_y0=y0;gfx_x1=x1;gfx_y1=y1;}
static void gfx_unclip(void){gfx_clip_on=0;}
#ifdef __linux__
static volatile sig_atomic_t stop_flag;
#endif
static float minf(float a,float b){return a<b?a:b;}
static float maxf(float a,float b){return a>b?a:b;}
static float clamp(float a){return minf(1,maxf(0,a));}
static float ease(float a){a=clamp(a);return a*a*(3-2*a);}
static float mix(float a,float b,float t){return a+(b-a)*t;}
static Pt cubic(Pt a,Pt b,Pt c,Pt d,float t){float s=1-t;return (Pt){s*s*s*a.x+3*s*s*t*b.x+3*s*t*t*c.x+t*t*t*d.x,s*s*s*a.y+3*s*s*t*b.y+3*s*t*t*c.y+t*t*t*d.y};}
static Color blendcolor(Color a,Color b,float t){return (Color){(unsigned char)mix(a.r,b.r,t),(unsigned char)mix(a.g,b.g,t),(unsigned char)mix(a.b,b.b,t)};}
static void pixel(int x,int y,Color c,float alpha){if(x<0||y<0||x>=W||y>=H||(gfx_clip_on&&(x<gfx_x0||x>=gfx_x1||y<gfx_y0||y>=gfx_y1)))return; unsigned char *p=rgb+((size_t)y*W+x)*3;alpha=clamp(alpha);p[0]=(unsigned char)mix(p[0],c.r,alpha);p[1]=(unsigned char)mix(p[1],c.g,alpha);p[2]=(unsigned char)mix(p[2],c.b,alpha);}
static void disk(float x,float y,float radius,Color c,float opacity){int x0=(int)floorf(x-radius-1),x1=(int)ceilf(x+radius+1),y0=(int)floorf(y-radius-1),y1=(int)ceilf(y+radius+1);for(int j=maxf(0,y0);j<minf(H,y1);j++)for(int i=maxf(0,x0);i<minf(W,x1);i++){float d=hypotf(i+.5f-x,j+.5f-y);float a=clamp(radius+.5f-d)*opacity;if(a>0)pixel(i,j,c,a);}}
static void line(float x,float y,float X,float Y,float width,Color c,float opacity){float len=hypotf(X-x,Y-y);int n=(int)(len/maxf(.7f,width*.18f))+1;for(int i=0;i<=n;i++){float t=(float)i/n;disk(mix(x,X,t),mix(y,Y,t),width*.5f,c,opacity);}}
#include "ruxen-logo-rgba.h"
/* Logo félin : image 160 px mise à l'échelle (bilinéaire), fondu « opacity »,
   et reflet lumineux qui traverse le logo quand sheen va de 0 à 1. */
__attribute__((unused)) static void draw_logo(float cx,float cy,float size,float opacity,float sheen){
 if(opacity<=0||size<2)return;
 /* Le félin opaque a son centre en (68,78) dans le carré 160×160. */
 int x0=(int)lroundf(cx-size*68.f/159.f),y0=(int)lroundf(cy-size*78.f/159.f),n=(int)ceilf(size);
 float k=(float)(RUXEN_LOGO_W-1)/maxf(1,size-1);
 for(int j=0;j<n;j++)for(int i=0;i<n;i++){
  int X=x0+i,Y=y0+j;
  if(X<0||Y<0||X>=W||Y>=H||(gfx_clip_on&&(X<gfx_x0||X>=gfx_x1||Y<gfx_y0||Y>=gfx_y1)))continue;
  float u=i*k,v=j*k;int a=(int)u,b=(int)v;if(a>=RUXEN_LOGO_W-1)a=RUXEN_LOGO_W-2;if(b>=RUXEN_LOGO_H-1)b=RUXEN_LOGO_H-2;
  float fu=u-a,fv=v-b,ch[4]={0,0,0,0};
  for(int q=0;q<4;q++){uint32_t px=ruxen_logo_argb[(b+(q>>1))*RUXEN_LOGO_W+a+(q&1)];float w=((q&1)?fu:1-fu)*((q>>1)?fv:1-fv);
   ch[0]+=w*(px>>24);ch[1]+=w*((px>>16)&255);ch[2]+=w*((px>>8)&255);ch[3]+=w*(px&255);}
  float al=ch[0]/255.f*opacity;if(al<=0.002f)continue;
  /* reflet : bande diagonale douce, seulement sur le logo */
  float d=((float)i+(float)j)/(2*size)-(sheen*1.6f-.3f),gl=sheen>0&&sheen<1?expf(-d*d*90)*.55f:0;
  unsigned char *p=rgb+((size_t)Y*W+X)*3;
  for(int c=0;c<3;c++){float src=ch[c+1]*opacity+gl*255*al;if(src>255*al)src=255*al;p[c]=(unsigned char)(src+p[c]*(1-al));}
 }
}
static void background(void){
 size_t size=(size_t)W*H*3;
 if(!gfx_bg||gfx_bg_w!=W||gfx_bg_h!=H){free(gfx_bg);gfx_bg=malloc(size);gfx_bg_w=W;gfx_bg_h=H;
  if(!gfx_bg){gfx_bg_w=gfx_bg_h=0;return;}
  for(int y=0;y<H;y++)for(int x=0;x<W;x++){
   float dx=(x-W*.48f)/(W*.48f),dy=(y-H*.40f)/(H*.58f);
   float t=clamp(1-powf(clamp(hypotf(dx,dy)/1.15f),1.65f));
   Color c=blendcolor((Color){14,22,32},(Color){21,34,48},t*.9f);
   unsigned char *p=gfx_bg+((size_t)y*W+x)*3;p[0]=c.r;p[1]=c.g;p[2]=c.b;
  }
 }
 int x0=gfx_clip_on?gfx_x0:0,y0=gfx_clip_on?gfx_y0:0,x1=gfx_clip_on?gfx_x1:W,y1=gfx_clip_on?gfx_y1:H;
 if(x0<0)x0=0;if(y0<0)y0=0;if(x1>W)x1=W;if(y1>H)y1=H;
 for(int y=y0;y<y1;y++)memcpy(rgb+((size_t)y*W+x0)*3,gfx_bg+((size_t)y*W+x0)*3,(size_t)(x1-x0)*3);
}
#define MAXPATH 900
/* Lettres construites sur une grille vectorielle 0..1, avec le même pinceau doux que le logo. */
static void letter_line(float x,float y,float w,float h,float x0,float y0,float x1,float y1,float thick,float opacity){
 line(x+x0*w,y+y0*h,x+x1*w,y+y1*h,thick,ink,opacity);
}
static void letter_curve(float x,float y,float w,float h,Pt a,Pt b,Pt c,Pt d,float thick,float opacity){
 Pt prev=a;
 for(int i=1;i<=32;i++){Pt q=cubic(a,b,c,d,(float)i/32);
  letter_line(x,y,w,h,prev.x,prev.y,q.x,q.y,thick,opacity);prev=q;}
}
static void letter(int k,float x,float y,float w,float h,float thick,float opacity){
 switch(k){
 case 0: /* R : fût, boucle et jambe */
  letter_line(x,y,w,h,.08f,.06f,.08f,.94f,thick,opacity);
  letter_line(x,y,w,h,.08f,.06f,.48f,.06f,thick,opacity);
  letter_curve(x,y,w,h,(Pt){.48f,.06f},(Pt){1.02f,.06f},(Pt){1.02f,.52f},(Pt){.48f,.52f},thick,opacity);
  letter_line(x,y,w,h,.48f,.52f,.08f,.52f,thick,opacity);
  letter_line(x,y,w,h,.48f,.52f,.94f,.94f,thick,opacity);break;
 case 1: /* U : base en arche */
  letter_line(x,y,w,h,.08f,.06f,.08f,.62f,thick,opacity);
  letter_curve(x,y,w,h,(Pt){.08f,.62f},(Pt){.08f,1.05f},(Pt){.92f,1.05f},(Pt){.92f,.62f},thick,opacity);
  letter_line(x,y,w,h,.92f,.62f,.92f,.06f,thick,opacity);break;
 case 2: /* X */
  letter_line(x,y,w,h,.08f,.06f,.92f,.94f,thick,opacity);
  letter_line(x,y,w,h,.92f,.06f,.08f,.94f,thick,opacity);break;
 case 3: /* E */
  letter_line(x,y,w,h,.08f,.06f,.08f,.94f,thick,opacity);
  letter_line(x,y,w,h,.08f,.06f,.92f,.06f,thick,opacity);
  letter_line(x,y,w,h,.08f,.50f,.76f,.50f,thick,opacity);
  letter_line(x,y,w,h,.08f,.94f,.92f,.94f,thick,opacity);break;
 case 4: /* N */
  letter_line(x,y,w,h,.08f,.94f,.08f,.06f,thick,opacity);
  letter_line(x,y,w,h,.08f,.06f,.92f,.94f,thick,opacity);
  letter_line(x,y,w,h,.92f,.94f,.92f,.06f,thick,opacity);break;
 }
}
static void word(float ms,float center,float y,float unit){
 float h=5*unit,w=h*.72f,thick=h*.13f;
 float gap=mix(h*.30f,h*.18f,ease((ms-4200)/1500));
 float total=5*w+4*gap,x=center-total/2;
 for(int k=0;k<5;k++){
  float op=ease((ms-4180-k*160)/750);
  letter(k,x,y+(1-op)*h*.23f,w,h,thick,op);
  x+=w+gap;
 }
}
static void render(float ms){background();float base=minf(W,H),scale=.22f*base/48.f,cx=W*.5f,marktop=H*.28f-8*scale;
 float lo=ease(ms/1400),lz=mix(.9f,1,1-powf(1-ease(ms/1600),2));
 draw_logo(cx,marktop+32*scale,70*scale*lz,lo,clamp((ms-1500)/1400));
float wy=marktop+64*scale+minf(25,H*.03f),wu=minf(base*.019f,16);word(ms,cx,wy,wu);float ty=wy+5*wu+minf(18,H*.022f);float fs=maxf(2.f,floorf(base/300.f));float by=ty+7*fs+minf(43,H*.05f),bw=minf(220,W*.65f),op=ease((ms-5350)/600),prog=ease((ms-5350)/1250);for(int i=0;i<(int)bw;i++){float t=i/bw;Color c=blendcolor(muted,ink,clamp(t/.66f));if(t>.66f)c=blendcolor(ink,amber,(t-.66f)/.34f);pixel((int)(cx-bw/2+i),(int)by,muted,.17f*op);if(t<=prog)pixel((int)(cx-bw/2+i),(int)by,c,op);}}

/* Démarrage : le félin Ruxen apparaît, un point se détache et glisse
   sous « RUXEN » qui se pose, puis le soulignement devient la vraie barre de
   progression (point ambre en tête) jusqu'à 100 %, avant un fondu.
   ms : temps écoulé ; shown : progression affichée 0..1 ; fade : 0..1. */
#define BOOT_FILE "/run/ruxen-boot-progress"
static int boot_target(void){FILE *f=fopen(BOOT_FILE,"r");int v=-1;if(f){if(fscanf(f,"%d",&v)!=1)v=-1;fclose(f);}return v;}
static void render_boot(float ms,float shown,float fade){
 background();
 float base=minf(W,H),scale=.22f*base/48.f,cx=W*.5f,marktop=H*.28f-8*scale;
 /* Le félin apparaît (fondu et léger zoom), puis un reflet le traverse. */
 float lo=ease(ms/700),lz=mix(.9f,1,1-powf(1-ease(ms/900),2));
 draw_logo(cx,marktop+32*scale,70*scale*lz,lo,clamp((ms-700)/900));
 float wy=marktop+64*scale+minf(25,H*.03f),wu=minf(base*.019f,16);
 word(4180+(ms-1600)*1.7f,cx,wy,wu);               /* le nom se pose */
 float bw=21.6f*wu,ux=cx-bw/2,uy=wy+5*wu+maxf(14,base*.03f),th=maxf(2.f,base*.0038f),dr=maxf(3.f,base*.0062f);
 Pt from={cx+(51-32)*scale,marktop+56*scale},to={ux,uy};
 float sw=ease((ms-1500)/480),line_on=ease((ms-1900)/300);
 if(line_on>0)line(ux,uy,ux+bw,uy,th,muted,.22f*line_on);
 Pt dot;
 if(ms<1500)dot=from;
 else if(sw<1){Pt c={from.x,to.y+(from.y-to.y)*.15f};float u=sw,v=1-u;dot=(Pt){v*v*from.x+2*v*u*c.x+u*u*to.x,v*v*from.y+2*v*u*c.y+u*u*to.y};}
 else{float x1=ux+bw*clamp(shown);if(x1>ux+.5f)line(ux,uy,x1,uy,th,amber,1);dot=(Pt){x1,uy};}
 if(ms>=1450){float o=ease((ms-1450)/120);for(int r=6;r>=1;r--)disk(dot.x,dot.y,dr*(1+r*.45f),amber,o*.05f);disk(dot.x,dot.y,dr,amber,o);}
 if(fade>0&&gfx_bg){float a=ease(fade);for(size_t i=0,n=(size_t)W*H*3;i<n;i++)rgb[i]=(unsigned char)mix(rgb[i],gfx_bg[i],a);}
}

#endif
