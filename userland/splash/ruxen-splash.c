#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <math.h>
#include <time.h>
#include <signal.h>
#include <errno.h>
#ifdef __linux__
#include <fcntl.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <linux/fb.h>
#endif
#include "../gfx/ruxen-gfx.h"
#include "../setup/ruxen-font.h"

static unsigned warning_cp(const char **s){const unsigned char *p=(const unsigned char *)*s;unsigned c=*p++;if(c>=0xc0&&c<0xe0&&*p)c=((c&31)<<6)|(*p++&63);*s=(const char *)p;return c;}
static int warning_font_index(unsigned c){for(int i=0;i<FONT_COUNT;i++)if(font_codes[i]==c)return i;return 31;}
static void warning_text(const char *s,float x,float y,float size){float scale=size/52.f;
 while(*s){int g=warning_font_index(warning_cp(&s)),dx=(int)ceilf(FONT_W*scale),dy=(int)ceilf(FONT_H*scale);
  for(int j=0;j<dy;j++)for(int i=0;i<dx;i++){
   float sx=(i+.5f)/scale-.5f,sy=(j+.5f)/scale-.5f;int ix=(int)floorf(sx),iy=(int)floorf(sy);
   if(ix<0||iy<0||ix>=FONT_W-1||iy>=FONT_H-1)continue;
   float fx=sx-ix,fy=sy-iy;const uint8_t (*p)[FONT_W]=font_pixels[g];
   float alpha=((1-fx)*(1-fy)*p[iy][ix]+fx*(1-fy)*p[iy][ix+1]+(1-fx)*fy*p[iy+1][ix]+fx*fy*p[iy+1][ix+1])/255.f;
   if(alpha>.01f)pixel((int)x+i,(int)y+j,amber,alpha);
  }
  x+=font_advances[g]/256.f*scale;
 }
}
static void warning_render(void){const char *msg="ACCÉLÉRATION ABSENTE : VM en émulation";
 float size=maxf(14.f,minf(W,H)*.025f),x=maxf(15.f,W*.05f),y=H-size*2.5f;
 int left=(int)x-10,right=(int)minf(W-10,x+size*23),top=(int)y-4,bottom=(int)(y+size*1.5f);
 for(int j=top;j<bottom;j++)for(int i=left;i<right;i++)pixel(i,j,(Color){8,15,22},.94f);
 warning_text(msg,x,y,size);
}

static double now(void){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return t.tv_sec+t.tv_nsec/1e9;}
static int ppm(const char *name){FILE *f=fopen(name,"wb");if(!f){perror(name);return 1;}fprintf(f,"P6\n%d %d\n255\n",W,H);int ok=fwrite(rgb,3,(size_t)W*H,f)==(size_t)W*H;if(fclose(f))ok=0;return !ok;}
static int benchmark(int n){const int sizes[][2]={{800,600},{1280,800},{1920,1080},{3840,2160}};
 for(int i=0;i<4;i++){W=sizes[i][0];H=sizes[i][1];rgb=malloc((size_t)W*H*3);if(!rgb)return 1;
  free(gfx_bg);gfx_bg=NULL;gfx_bg_w=gfx_bg_h=0;double start=now();
  for(int k=0;k<n;k++)render(6500.f);printf("splash %dx%d %.3f ms/image (%d images)\n",W,H,(now()-start)*1000/n,n);free(rgb);}
 free(gfx_bg);gfx_bg=NULL;return 0;}
#ifdef __linux__
static void on_signal(int sig){(void)sig;stop_flag=1;}
static void hidecursor(void){int fd=open("/dev/tty0",O_WRONLY|O_NOCTTY);if(fd>=0){(void)write(fd,"\033[?25l",6);close(fd);}}
static uint32_t pack_color(const unsigned char *p,const struct fb_var_screeninfo *v){return ((uint32_t)(p[0]>>(8-v->red.length))<<v->red.offset)|((uint32_t)(p[1]>>(8-v->green.length))<<v->green.offset)|((uint32_t)(p[2]>>(8-v->blue.length))<<v->blue.offset);}
static void present(unsigned char *map,size_t mapsize,const struct fb_var_screeninfo *v,const struct fb_fix_screeninfo *f,unsigned char *packed,int down,int first){
 int bytes=v->bits_per_pixel/8,x0=first?0:(int)(v->xres*.15f),x1=first?v->xres:(int)(v->xres*.85f),y0=first?0:(int)(v->yres*.10f),y1=first?v->yres:(int)(v->yres*.90f);
 for(int y=y0;y<y1;y++){unsigned char *dst=packed+(size_t)y*v->xres*bytes;
  for(int x=x0;x<x1;x++){int sx=x/down,sy=y/down;if(sx>=W)sx=W-1;if(sy>=H)sy=H-1;
   uint32_t value=pack_color(rgb+((size_t)sy*W+sx)*3,v);memcpy(dst+(size_t)x*bytes,&value,bytes);}
  size_t off=(size_t)(y+v->yoffset)*f->line_length+(size_t)(x0+v->xoffset)*bytes;
  size_t len=(size_t)(x1-x0)*bytes;
  if(off+len<=mapsize)memcpy(map+off,dst+(size_t)x0*bytes,len);
 }
}
#endif
int main(int argc,char **argv){(void)gfx_clip;(void)gfx_unclip;const char *fbpath="/dev/fb0",*out=NULL;int hold=0,nocursor=0,at=6500,sw=1280,sh=800,bench=0,force_warning=0,preview_progress=-1;
 for(int i=1;i<argc;i++){if(!strcmp(argv[i],"--hold"))hold=1;else if(!strcmp(argv[i],"--no-cursor"))nocursor=1;else if(!strcmp(argv[i],"--force-warning"))force_warning=1;
  else if(!strcmp(argv[i],"--bench")&&i+1<argc)bench=atoi(argv[++i]);
  else if(!strcmp(argv[i],"--progress")&&i+1<argc)preview_progress=atoi(argv[++i]);
  else if((!strcmp(argv[i],"--fb")||!strcmp(argv[i],"--ppm")||!strcmp(argv[i],"--at")||!strcmp(argv[i],"--size"))&&i+1<argc){const char *key=argv[i++],*val=argv[i];
   if(!strcmp(key,"--fb"))fbpath=val;else if(!strcmp(key,"--ppm"))out=val;else if(!strcmp(key,"--at"))at=atoi(val);else if(sscanf(val,"%dx%d",&sw,&sh)!=2){fprintf(stderr,"taille invalide\n");return 2;}}
  else {fprintf(stderr,"option invalide: %s\n",argv[i]);return 2;}}
 if(bench<0)return 2;if(bench)return benchmark(bench);
 int show_warning=force_warning;
#ifdef __linux__
 if(access("/run/ruxen-no-accel",F_OK)==0)show_warning=1;
#endif
#ifdef __linux__
 if(nocursor&&!out)hidecursor();int fd=-1;void *map=MAP_FAILED;size_t mapsize=0;struct fb_var_screeninfo v;struct fb_fix_screeninfo f;int down=1;
 if(!out){for(int attempt=0;attempt<=30;attempt++){fd=open(fbpath,O_RDWR);if(fd>=0||errno!=ENOENT||attempt==30)break;struct timespec delay={0,100000000L};nanosleep(&delay,NULL);}
  if(fd<0){fprintf(stderr,"splash: %s indisponible: %s\n",fbpath,strerror(errno));return 0;}
  if(ioctl(fd,FBIOGET_VSCREENINFO,&v)<0||ioctl(fd,FBIOGET_FSCREENINFO,&f)<0||!(v.bits_per_pixel==32||v.bits_per_pixel==16)||!v.red.length||!v.green.length||!v.blue.length){fprintf(stderr,"splash: framebuffer non pris en charge\n");close(fd);return 0;}
  if(v.red.length>8||v.green.length>8||v.blue.length>8){close(fd);return 0;}
  down=v.xres< v.yres ? (v.xres>1080?2:1):(v.yres>1080?2:1);
  W=(v.xres+down-1)/down;H=(v.yres+down-1)/down;mapsize=f.smem_len;map=mmap(NULL,mapsize,PROT_READ|PROT_WRITE,MAP_SHARED,fd,0);
  if(map==MAP_FAILED){fprintf(stderr,"splash: mmap impossible\n");close(fd);return 0;}}
#else
 (void)fbpath;(void)hold;(void)nocursor;
 if(!out){fprintf(stderr,"splash: framebuffer Linux requis\n");return 0;}
#endif
 if(out){W=sw;H=sh;}if(W<1||H<1||W>8192||H>8192){fprintf(stderr,"dimensions non prises en charge\n");return out?2:0;}
 rgb=malloc((size_t)W*H*3);if(!rgb){fprintf(stderr,"mémoire insuffisante\n");return out?1:0;}
 if(out){if(preview_progress>=0)render_boot((float)at,clamp(preview_progress/100.f),0);else render(clamp(at/6500.f)*6500);if(show_warning)warning_render();int rc=ppm(out);free(rgb);free(gfx_bg);return rc;}
#ifdef __linux__
 signal(SIGTERM,on_signal);signal(SIGINT,on_signal);int bytes=v.bits_per_pixel/8;
 unsigned char *packed=malloc((size_t)v.xres*v.yres*bytes);if(!packed){free(rgb);munmap(map,mapsize);close(fd);return 0;}
 /* Progression réelle : /run/ruxen-boot-progress (0..100), écrit par les
    scripts de démarrage. Sans fichier, une progression lente au temps sert de
    repli, plafonnée à 90 % ; au-delà de 45 s on rend la main quoi qu'il arrive. */
 double start=now(),fade_start=0;int frame=0,target=0;float shown=0;
 while(!stop_flag){float ms=(float)((now()-start)*1000);
  if(frame%3==0){int t=boot_target();if(t<0)t=(int)minf(90,ms/120);if(t>target)target=t>100?100:t;}
  if(ms>=1950){float goal=target/100.f,gap=goal-shown;shown=gap<.002f?goal:shown+maxf(.003f,gap*.085f);if(shown>goal)shown=goal;}
  if(!fade_start&&ms>=2300&&shown>=.999f)fade_start=now();
  if(!fade_start&&ms>=45000)fade_start=now();
  float fade=fade_start?(float)((now()-fade_start)/.42):0;
  render_boot(ms,shown,minf(1,fade));if(show_warning)warning_render();present(map,mapsize,&v,&f,packed,down,frame==0);
  if(fade>=1&&!hold)break;frame++;double next=start+frame/30.0;struct timespec ts={(time_t)next,(long)((next-(time_t)next)*1e9)};
  clock_nanosleep(CLOCK_MONOTONIC,TIMER_ABSTIME,&ts,NULL);}
 free(packed);munmap(map,mapsize);close(fd);
#endif
 free(rgb);free(gfx_bg);return 0;
}
