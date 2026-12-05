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
#include <dirent.h>
#include <poll.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/prctl.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <linux/fb.h>
#include <linux/input.h>
#endif
#define amber gfx_amber
#define muted gfx_muted
#include "../gfx/ruxen-gfx.h"
#undef amber
#undef muted
static const Color amber={227,155,45}, muted={100,103,114};
#include "ruxen-font.h"
#ifdef __linux__
#include "ruxen-disks.h"
#endif

static const Color panel={242,239,232}, border={214,210,201}, pale={20,22,31};
static int preview_mode;
static int screen_no,selection,field,layout,done,waiting_keyboard,exit_screen,accel_warning;
static char username[64],hostname[64]="ruxen",password[64],confirm[64],notice[128];
static int update_boot_mode;
static int encrypt_disk,unlock_mode,unlock_attempts,unlock_ok;
static char disk_phrase[128],disk_confirm[128],unlock_device[256];
#ifdef __linux__
static pid_t unlock_pid=-1;
#endif
static char install_message[160],install_error[160];
static int install_step,install_percent,online_updates,updates_available;
/* Valeur affichée : rejoint en douceur le pourcentage réel (jamais au-delà). */
static float install_shown;
static double install_animation,install_started,transition_started;
static double bench_now(void);
static char network_text[1024],wifi_names[32][64],wifi_details[32][96],wifi_password[64],wifi_ssid[64];static int wifi_count,wifi_selection,network_field,network_mode;
#ifdef __linux__
static pid_t network_job=-1,network_status_job=-1;static int network_scanning;
#endif
static const char *languages[]={"Français","English","Español","Deutsch","Português","Italiano","Nederlands","Arabe"};
static const char *layouts[]={"Français AZERTY","Français (variante OSS)","Belge","Suisse romand","Canadien français","Français Bépo","US QWERTY","US International","Royaume-Uni","Allemand QWERTZ","Espagnol","Italien","Portugais","Arabe"};
static int language;
static const char *locales[]={"fr_FR.UTF-8","en_US.UTF-8","es_ES.UTF-8","de_DE.UTF-8","pt_PT.UTF-8","it_IT.UTF-8","nl_NL.UTF-8","ar_SA.UTF-8"};
static const char *keymaps[]={"fr","fr","be","ch","ca","fr","us","us","gb","de","es","it","pt","ara"};
static const char *variants[]={"","oss","","fr","fr","bepo","","intl","","","","","",""};
static const char *zones[]={"Europe/Paris","Europe/London","Europe/Brussels","Europe/Zurich","Europe/Berlin","Europe/Madrid","Europe/Rome","Europe/Lisbon","Europe/Amsterdam","America/Montreal","America/New_York","America/Sao_Paulo","Africa/Casablanca","Africa/Algiers","Asia/Riyadh","Asia/Tokyo","Australia/Sydney","Etc/UTC"};
#define N_LAYOUTS 14
#define N_ZONES 18
static int timezone_index,detect_stage,test_focus,username_edited,autologin,avatar;
static char keyboard_test[128],fullname[64],initials[16];
static const Color avatar_colors[]={{227,155,45},{62,145,116},{75,125,190},{157,98,173}};
static void edit_text(char *dest,size_t cap,int key,int ch){
 size_t n=strlen(dest);
 if(key==8||key==127){if(n){do{n--;}while(n&&((unsigned char)dest[n]&192)==128);dest[n]=0;}return;}
 if(ch<32||ch==127||ch>0x10ffff)return;
 char b[5]={0};int k=0;
 if(ch<128)b[k++]=(char)ch;else if(ch<2048){b[k++]=(char)(192|(ch>>6));b[k++]=(char)(128|(ch&63));}
 else if(ch<65536){b[k++]=(char)(224|(ch>>12));b[k++]=(char)(128|((ch>>6)&63));b[k++]=(char)(128|(ch&63));}
 if(n+(size_t)k<cap){memcpy(dest+n,b,(size_t)k);dest[n+k]=0;}
}
static void derive_user(void){
 if(username_edited)return;
 size_t n=0;for(const unsigned char *p=(const unsigned char*)fullname;*p&&n<sizeof username-1;p++){
  unsigned char c=*p;if(c>='A'&&c<='Z')c+=32;
  if((c>='a'&&c<='z')||(c>='0'&&c<='9'))username[n++]=(char)c;
  else if(c==' '&&n&&username[n-1]!='_')username[n++]='_';
 }if(n&&username[n-1]=='_')n--;username[n]=0;
}
static int secret_score(const char *secret){int lower=0,upper=0,digit=0,symbol=0;for(const unsigned char *p=(const unsigned char*)secret;*p;p++){lower|=*p>='a'&&*p<='z';upper|=*p>='A'&&*p<='Z';digit|=*p>='0'&&*p<='9';symbol|=!((*p>='a'&&*p<='z')||(*p>='A'&&*p<='Z')||(*p>='0'&&*p<='9'));}int score=(strlen(secret)>=8)+(strlen(secret)>=12)+(strlen(secret)>=16)+(lower+upper+digit+symbol>=3);return score;}
static int layout_first(void){return selection/5*5;}

struct disk_info {char name[64],size[64],model[64],serial[64],status[80];unsigned long long sectors;int available;};
static struct disk_info disks[32],target_disk;static int ndisk,disk_page;
static void box(float x,float y,float w,float h,float radius,Color c,float opacity){
 int x0=(int)floorf(x),x1=(int)ceilf(x+w),y0=(int)floorf(y),y1=(int)ceilf(y+h);
 if(gfx_clip_on){if(x0<gfx_x0)x0=gfx_x0;if(x1>gfx_x1)x1=gfx_x1;if(y0<gfx_y0)y0=gfx_y0;if(y1>gfx_y1)y1=gfx_y1;}
 if(x0<0)x0=0;if(y0<0)y0=0;if(x1>W)x1=W;if(y1>H)y1=H;
 float solid=radius-.5f;
 for(int j=y0;j<y1;j++)for(int i=x0;i<x1;i++){
  float dx=maxf(maxf(x+radius-(i+.5f),0),i+.5f-(x+w-radius));
  float dy=maxf(maxf(y+radius-(j+.5f),0),j+.5f-(y+h-radius));
  /* À l'intérieur opaque, ni racine carrée ni mélange alpha ne sont utiles. */
  if(opacity==1 && solid>=0 && dx*dx+dy*dy<=solid*solid){
   unsigned char *p=rgb+((size_t)j*W+i)*3;p[0]=c.r;p[1]=c.g;p[2]=c.b;continue;
  }
  pixel(i,j,c,opacity*clamp(radius+.5f-hypotf(dx,dy)));
 }
}
/* Lato pré-rasterisée ; échantillonnage bilinéaire, runtime libc/libm. */
static unsigned cp(const char **s){const unsigned char *p=(const unsigned char*)*s;unsigned c=*p++;int n=c>=0xf0?3:c>=0xe0?2:c>=0xc0?1:0;if(n)c&=(1u<<(6-n))-1;while(n--&&*p){c=(c<<6)|(*p++&63);}*s=(const char*)p;return c;}
static int font_index(unsigned c){for(int i=0;i<FONT_COUNT;i++)if(font_codes[i]==c)return i;return 31;}
static float label_width(const char *s,float size){float w=0;while(*s){int i=font_index(cp(&s));w+=font_advances[i]/256.f*size/52.f;}return w;}
static float sample_glyph(int g,float sx,float sy){int x=(int)floorf(sx),y=(int)floorf(sy);float fx=sx-x,fy=sy-y;if(x<0||y<0||x>=FONT_W-1||y>=FONT_H-1)return 0;
 const uint8_t (*p)[FONT_W]=font_pixels[g];return ((1-fx)*(1-fy)*p[y][x]+fx*(1-fy)*p[y][x+1]+(1-fx)*fy*p[y+1][x]+fx*fy*p[y+1][x+1])/255.f;}
static void label(const char *s,float x,float y,float size,Color c){float scale=size/52.f;while(*s){int g=font_index(cp(&s));int dx=(int)ceilf(FONT_W*scale),dy=(int)ceilf(FONT_H*scale);
 for(int j=0;j<dy;j++)for(int i=0;i<dx;i++){if(gfx_clip_on&&((int)x+i<gfx_x0||(int)x+i>=gfx_x1||(int)y+j<gfx_y0||(int)y+j>=gfx_y1))continue;float a=sample_glyph(g,(i+.5f)/scale-.5f,(j+.5f)/scale-.5f);if(a>.01f)pixel((int)x+i,(int)y+j,c,a);}x+=font_advances[g]/256.f*scale;}}
static int disk_compare(const void *a,const void *b){return strcmp(((const struct disk_info*)a)->name,((const struct disk_info*)b)->name);}
static int disks_read(void){
#ifdef __linux__
 struct disk_info previous[32];memcpy(previous,disks,sizeof disks);int old_count=ndisk;
 char selected[64]="";if(screen_no==2&&selection>=0&&selection<ndisk)snprintf(selected,sizeof selected,"%s",disks[selection].name);
 memset(disks,0,sizeof disks);ndisk=0;
 DIR *d=opendir("/sys/block");struct dirent *e;
 if(d){
 while((e=readdir(d))&&ndisk<32){unsigned long long sectors=0;
  if(!disk_name_ok(e->d_name))continue;
  if(!disk_eligible(e->d_name,&sectors))continue;
  struct disk_info *di=&disks[ndisk++];snprintf(di->name,sizeof di->name,"%.48s",e->d_name);di->sectors=sectors;
  snprintf(di->size,sizeof di->size,"%.1f Gio",(double)sectors*512.0/1073741824.0);
  disk_attribute(e->d_name,"model",di->model,sizeof di->model);
  disk_attribute(e->d_name,"serial",di->serial,sizeof di->serial);
  di->available=1;
  snprintf(di->status,sizeof di->status,"Disponible pour installer Ruxen OS");
 }
 closedir(d);}
 qsort(disks,ndisk,sizeof disks[0],disk_compare);
 if(screen_no==2){selection=-1;for(int i=0;i<ndisk;i++)if(!strcmp(disks[i].name,selected))selection=i;}
 if(disk_page*4>=ndisk)disk_page=0;
 return old_count!=ndisk||memcmp(previous,disks,sizeof disks)!=0;
#else
 return 0;
#endif
}
static const char *titles[]={"Choisir une langue","Disposition du clavier","Choisir un disque","Créer un compte","Vérifier les choix","Confirmer l'effacement","Installation","Installation terminée","Échec de l'installation","Connexion réseau","Fuseau horaire","Chiffrement du disque","Déverrouiller vos données"};
static const char *helps[]={"Bienvenue ! Choisissez votre langue pour commencer.","Sélectionnez votre clavier. Détection : bouton ou touche #.","Recherche automatique des disques de cette machine.","Ces informations préparent votre compte.","Vérifiez le disque avant de lancer l'installation.","Cette opération détruit les données du disque choisi.","Copie et configuration en cours.","Retirez la clé lorsque l’écran s’éteint, après avoir lancé le redémarrage.","Le journal est dans /data/log/install.log.","Facultatif : F10 ou Passer pour continuer hors ligne.","Choisissez votre région et votre ville.","Protégez vos fichiers avec une phrase secrète.","Saisissez votre phrase secrète pour démarrer."};
static const char *steps[]={"Bienvenue","Clavier","Réseau","Fuseau","Disque","Compte","Résumé","Installation"};
static float sc,px0,py0,pw,ph,cx0,cw;
static void txt(const char *s,float x,float y,float size,Color c){label(s,x,y,size*sc,c);}
static void card(float x,float y,float w,float h,int active){box(x,y,w,h,10*sc,active?(Color){248,229,194}:panel,1);if(active){box(x,y,w,h,10*sc,amber,.25f);box(x,y,4*sc,h,2*sc,amber,1);}}
static void button(const char *s,float x,float y,float w,int primary){box(x,y,w,45*sc,8*sc,primary?amber:border,1);float tw=label_width(s,20*sc);label(s,x+(w-tw)/2,y+8*sc,20*sc,pale);}
static void row2(const char *name,const char *secondary,int index,float y){float h=49*sc;card(cx0,y,cw,h,selection==index);txt(name,cx0+18*sc,y+2*sc,30,pale);if(secondary){float w=label_width(secondary,18*sc);txt(secondary,cx0+cw-w-18*sc,y+10*sc,18,muted);}}
static void setup_background(void){box(0,0,W,H,0,(Color){20,22,31},1);}
/* En-tête de l’installateur : le félin Ruxen (même dessin que le splash). */
static void ring_logo(float x,float y,float r){draw_logo(x,y,r*2.3f,1,0);}
static void setup_render(void){
 setup_background();
 if(update_boot_mode||screen_no==13){
  render_boot((float)(install_animation*1000),install_shown/100.f,0);
  const char *message="Installation de la mise à jour...";
  float size=minf(W/32.f,28.f),width=label_width(message,size);
  label(message,(W-width)/2,H*.83f,size,amber);return;
 }
 if(screen_no==12){
  sc=minf(W/1280.f,H/800.f);cx0=W*.15f;cw=W*.7f;py0=H*.17f;ph=H*.66f;
  box(cx0-30*sc,py0,cw+60*sc,ph,16*sc,(Color){251,250,247},1);
  ring_logo(cx0+30*sc,py0+40*sc,22*sc);
  txt("Déverrouiller vos données",cx0,py0+85*sc,34,pale);
  txt("Votre phrase secrète protège tous vos fichiers.",cx0,py0+143*sc,21,muted);
  char masked[129];memset(masked,'*',strlen(disk_phrase));masked[strlen(disk_phrase)]=0;
  box(cx0,py0+200*sc,cw,52*sc,12*sc,panel,1);txt(masked,cx0+12*sc,py0+205*sc,24,pale);
  char keyboard_label[160];snprintf(keyboard_label,sizeof keyboard_label,"Clavier : %s (Tab pour changer)",layouts[layout]);
  txt(keyboard_label,cx0,py0+272*sc,18,muted);
  txt(notice[0]?notice:"Entrée pour ouvrir votre session",cx0,py0+315*sc,18,amber);
  button(unlock_attempts>=3?"Redémarrez pour réessayer":"Déverrouiller",cx0,py0+375*sc,cw,1);
  return;
 }
 if(exit_screen){float scale=minf(W/1280.f,H/800.f);if(scale<.55f)scale=.55f;
  label(screen_no==7?"Installation terminée":"Configuration fermée",W*.12f,H*.37f,42*scale,(Color){251,250,247});
  label("Console disponible sur le port série",W*.12f,H*.47f,25*scale,amber);
  if(accel_warning)label("ACCÉLÉRATION ABSENTE : VM en émulation",W*.12f,H*.90f,18*scale,amber);
  return;}sc=minf(W/1280.f,H/800.f);if(sc<.55f)sc=.55f;
 pw=minf(W-32*sc,1000*sc);ph=H-34*sc;px0=(W-pw)/2;py0=(H-ph)/2;
 box(px0,py0,pw,ph,16*sc,(Color){251,250,247},1);
 box(px0,py0,pw,58*sc,16*sc,panel,1);
 box(px0,py0+56*sc,pw,2*sc,0,border,1);
 ring_logo(px0+38*sc,py0+29*sc,19*sc);
 txt("Ruxen OS",px0+67*sc,py0+8*sc,27,pale);
 txt("Configuration initiale",px0+pw-260*sc,py0+12*sc,18,muted);
 float rail=198*sc,body_x=px0+rail+33*sc;
 box(px0+rail,py0+58*sc,1*sc,ph-58*sc,0,border,1);
 float step_top=py0+104*sc,step_gap=48*sc;
 box(px0+44*sc,step_top+14*sc,2*sc,step_gap*7,0,border,1);
 int visual_step=screen_no==0?0:screen_no==1?1:screen_no==9?2:screen_no==10?3:screen_no==2?4:screen_no==3||screen_no==11?5:screen_no==4||screen_no==5?6:7;
 for(int i=0;i<8;i++){float sy=step_top+i*step_gap;Color dot=i<=visual_step?amber:border;
  disk(px0+45*sc,sy+14*sc,12*sc,dot,1);
  if(i<visual_step){Color dark={26,18,3};line(px0+39*sc,sy+14*sc,px0+44*sc,sy+19*sc,2.6f*sc,dark,1);line(px0+44*sc,sy+19*sc,px0+52*sc,sy+9*sc,2.6f*sc,dark,1);}
  else {char num[4];snprintf(num,sizeof num,"%d",i+1);txt(num,px0+38*sc,sy-5*sc,22,i==visual_step?(Color){26,18,3}:muted);}
  txt(steps[i],px0+69*sc,sy-5*sc,17,i==visual_step?amber:i<visual_step?pale:muted);
 }
 cx0=body_x;cw=px0+pw-body_x-32*sc;
 txt(screen_no==0?"Installer Ruxen":titles[screen_no],body_x,py0+78*sc,36,pale);
 txt(helps[screen_no],body_x,py0+124*sc,20,muted);
 float top=py0+179*sc;
 if(screen_no==0){const char *english[]={"French","English","Spanish","German","Portuguese","Italian","Dutch","Arabic"};for(int i=0;i<8;i++)row2(languages[i],english[i],i,top+i*55*sc);}
 else if(screen_no==1){
  int first=layout_first();for(int i=first;i<N_LAYOUTS&&i<first+5;i++)row2(layouts[i],NULL,i,top+(i-first)*52*sc);
  button("Précédents",cx0,top+268*sc,145*sc,0);button("Suivants",cx0+155*sc,top+268*sc,130*sc,0);
  button("Détecter (F2)",cx0+295*sc,top+268*sc,cw-295*sc,detect_stage!=0);
  txt(detect_stage==1?"Appuyez sur la touche marquée A":detect_stage==2?"Appuyez sur la touche marquée Z":test_focus?"Test : tapez ici (Tab pour quitter)":"Cliquez dans le champ pour tester le clavier",cx0,top+322*sc,18,muted);
  box(cx0,top+358*sc,cw,48*sc,12*sc,test_focus?border:panel,1);txt(keyboard_test,cx0+12*sc,top+363*sc,22,pale);
  txt("Haut/Bas : liste complète ; Tab : champ de test",cx0,top+415*sc,17,muted);
 }
 else if(screen_no==10){int first=selection/6*6;
  for(int i=first;i<N_ZONES&&i<first+6;i++)row2(zones[i],NULL,i,top+(i-first)*52*sc);
  button("Précédents",cx0,top+320*sc,155*sc,0);button("Suivants",cx0+170*sc,top+320*sc,155*sc,0);
  char clock_text[96];time_t now=time(NULL);struct tm tm;
  char tz[96];snprintf(tz,sizeof tz,":/usr/share/zoneinfo/%s",zones[selection]);FILE *zonefile=fopen(tz+1,"rb");int zone_available=zonefile!=NULL;if(zonefile)fclose(zonefile);setenv("TZ",zone_available?tz:"UTC0",1);tzset();
  if(localtime_r(&now,&tm)){strftime(clock_text,sizeof clock_text,zone_available?"Heure locale : %d/%m/%Y  %H:%M:%S":"Heure UTC : %d/%m/%Y  %H:%M:%S",&tm);txt(clock_text,cx0,top+390*sc,21,pale);if(!zone_available)txt("Fuseau appliqué à la cible ; aperçu UTC dans ce live.",cx0,top+430*sc,17,muted);}
 }
 else if(screen_no==2){
  int first=disk_page*4;
  button("<",cx0+190*sc,top,45*sc,0);button(">",cx0+245*sc,top,45*sc,0);
  button("Actualiser",cx0+cw-145*sc,top,145*sc,0);
  char count[80];snprintf(count,sizeof count,"%d disque%s disponible%s",ndisk,ndisk>1?"s":"",ndisk>1?"s":"");txt(count,cx0,top+6*sc,21,pale);
  if(!ndisk)txt("Aucun disque disponible pour l'installation.",cx0,top+70*sc,21,muted);
  for(int i=first;i<ndisk&&i<first+4;i++){float y=top+(64+(i-first)*80)*sc;char title[100],detail[160];
   snprintf(title,sizeof title,"%.32s",disks[i].model[0]?disks[i].model:!strncmp(disks[i].name,"nvme",4)?"Disque NVMe":!strncmp(disks[i].name,"vd",2)?"Disque VirtIO":"Disque de stockage");
   card(cx0,y,cw,72*sc,selection==i);txt(title,cx0+16*sc,y+1*sc,24,disks[i].available?pale:muted);
   float sizew=label_width(disks[i].size,20*sc);txt(disks[i].size,cx0+cw-sizew-16*sc,y+3*sc,20,pale);
   snprintf(detail,sizeof detail,"/dev/%s%s%.32s",disks[i].name,disks[i].serial[0]?" | ":"",disks[i].serial);txt(detail,cx0+16*sc,y+28*sc,16,muted);
   txt(disks[i].status,cx0+16*sc,y+49*sc,16,disks[i].available?amber:muted);
  }
  if(selection>=0&&selection<ndisk){double mib=disks[selection].sectors/2048.0,root=6144;
   FILE *image=fopen("/usr/share/ruxen/system.img","rb");if(image){if(fseek(image,0,SEEK_END)==0){long bytes=ftell(image);if(bytes>0)root=maxf(6144,ceil(bytes/1048576.0)*2.5);}fclose(image);}
   double data=mib-2*root-514;
   char plan[160];snprintf(plan,sizeof plan,"ESP 512 Mio | Système 2 × %.1f Gio | Données %.1f Gio",root/1024,data/1024);txt(plan,cx0,top+398*sc,17,pale);
   box(cx0,top+434*sc,cw,12*sc,6*sc,border,1);box(cx0,top+434*sc,cw*(2*root+512)/mib,12*sc,6*sc,amber,1);
  }else txt("Choisissez explicitement le disque à effacer.",cx0,top+405*sc,18,muted);
 }
 else if(screen_no==3){const char *names[]={"Nom complet","Identifiant","Nom de la machine","Mot de passe","Confirmer le mot de passe","Initiales de l'avatar"};const char *values[]={fullname,username,hostname,password,confirm,initials};
  for(int i=0;i<6;i++){float fy=top+i*55*sc;txt(names[i],cx0,fy+8*sc,17,muted);float fx=cx0+210*sc;box(fx,fy,cw-210*sc,45*sc,12*sc,field==i?border:panel,1);
   char masked[70];const char *display=values[i];if(i==3||i==4){size_t n=strlen(values[i]);memset(masked,'*',n);masked[n]=0;display=masked;}
   txt(display,fx+10*sc,fy+5*sc,22,pale);
  }
  char strength[80];const char *levels[]={"À saisir","Faible","Moyenne","Bonne","Forte"};snprintf(strength,sizeof strength,"Robustesse : %s",levels[secret_score(password)]);txt(strength,cx0,top+338*sc,17,muted);
  button(autologin?"[x] Connexion automatique":"[ ] Connexion automatique",cx0,top+370*sc,310*sc,field==6);
  for(int i=0;i<4;i++){float x=cx0+335*sc+i*48*sc;disk(x+18*sc,top+392*sc,20*sc,i==avatar?pale:border,1);disk(x+18*sc,top+392*sc,16*sc,avatar_colors[i],1);}
  txt("Tab : champs, connexion automatique, couleur ; Espace : choisir",cx0,top+429*sc,16,muted);
 }
 else if(screen_no==11){
  button(encrypt_disk?"[x] Chiffrer le disque":"[ ] Chiffrer le disque",cx0,top,cw,encrypt_disk);
  txt("Vos fichiers seront illisibles sans votre phrase secrète,",cx0,top+65*sc,18,pale);
  txt("même si l'ordinateur est volé.",cx0,top+94*sc,18,pale);
  txt("Si vous l'oubliez, vos données seront perdues.",cx0,top+135*sc,18,amber);
  if(encrypt_disk){const char *names[]={"Phrase secrète","Confirmer la phrase"};const char *values[]={disk_phrase,disk_confirm};
   for(int i=0;i<2;i++){float y=top+(190+i*85)*sc;txt(names[i],cx0,y,18,muted);
    box(cx0,y+29*sc,cw,48*sc,12*sc,field==i+1?border:panel,1);
    char masked[129];memset(masked,'*',strlen(values[i]));masked[strlen(values[i])]=0;txt(masked,cx0+12*sc,y+34*sc,22,pale);}
   const char *levels[]={"À saisir","Faible","Moyenne","Bonne","Forte"};char strength[96];
   snprintf(strength,sizeof strength,"Robustesse : %s, 12 caractères minimum",levels[secret_score(disk_phrase)]);
   txt(strength,cx0,top+376*sc,17,muted);
  }
 }
 else if(screen_no==4){char disk_summary[100];snprintf(disk_summary,sizeof disk_summary,"%.24s - %.20s",target_disk.name,target_disk.size);
  const char *keys[]={"Langue / clavier","Fuseau horaire","Disque à effacer","Compte / machine","Connexion automatique","Avatar"};
  char regional[160],account[150],profile[80];snprintf(regional,sizeof regional,"%s / %s",languages[language],layouts[layout]);snprintf(account,sizeof account,"%s / %s",username,hostname);snprintf(profile,sizeof profile,"%s, couleur %d",initials[0]?initials:"Auto",avatar+1);
  const char *vals[]={regional,zones[timezone_index],target_disk.name[0]?disk_summary:"Aucun",account,autologin?"Oui":"Non",encrypt_disk?"Données chiffrées":profile};
  for(int i=0;i<6;i++){float ry=top+i*55*sc;card(cx0,ry,cw,49*sc,0);txt(keys[i],cx0+12*sc,ry+1*sc,16,muted);txt(vals[i],cx0+12*sc,ry+22*sc,18,pale);}
  txt("Toutes les partitions et données de ce disque seront effacées.",cx0,top+345*sc,17,amber);
  button(selection?"[x] Je confirme l'effacement":"[ ] Je confirme l'effacement",cx0,top+380*sc,cw,selection);
  txt("Espace : confirmer ; Entrée ou Installer : lancer",cx0,top+433*sc,17,muted);
 }
 else if(screen_no==5){txt("Retournez au résumé pour installer Ruxen OS.",cx0,top,21,pale);
 }else if(screen_no==6){
  float center=cx0+cw/2;float cycle=fmod(install_animation,15.0);float ms=cycle<3?4180+cycle*850:6800;
  box(cx0,top,cw,135*sc,12*sc,(Color){20,22,31},1);word(ms,center,top+40*sc,9*sc);
  int slide=((int)install_animation/15)%3;
  const char *tip_titles[]={"Un espace pour vos idées","Vos applications, même hors ligne","Un système qui vous appartient"};
  const char *tip_lines[]={"Classez vos documents et retrouvez vos fichiers.","Navigateur, bureautique et multimédia sur votre disque.","Votre compte personnel et vos données restent sur cet appareil."};
  box(cx0,top+150*sc,cw,150*sc,14*sc,panel,1);
  txt(tip_titles[slide],cx0+20*sc,top+170*sc,26,pale);
  txt(tip_lines[slide],cx0+20*sc,top+223*sc,17,muted);
  char remaining[96];double elapsed=install_started>0?bench_now()-install_started:0;
  if(install_percent>=5&&elapsed>5){int seconds=(int)(elapsed*(100-install_percent)/install_percent);snprintf(remaining,sizeof remaining,"Étape %d/7 — Environ %d min %02d s restantes",install_step,seconds/60,seconds%60);}else snprintf(remaining,sizeof remaining,"Étape %d/7 — Estimation en préparation",install_step);
  txt(remaining,cx0,top+285*sc,17,pale);
  txt(install_message[0]?install_message:"Préparation de l'installation...",cx0,top+330*sc,18,muted);
  float by=py0+ph-50*sc;char percent[16];snprintf(percent,sizeof percent,"%d %%",(int)(install_shown+.5f));
  txt("Ruxen OS",cx0,by-42*sc,23,pale);float tw=label_width(percent,22*sc);txt(percent,cx0+cw-tw,by-42*sc,22,pale);
  box(cx0,by,cw,12*sc,6*sc,border,1);if(install_shown>=.5f)box(cx0,by,maxf(12*sc,cw*install_shown/100.f),12*sc,6*sc,amber,1);
 }else if(screen_no==9){
  if(network_mode==0){box(cx0,top,cw,230*sc,12*sc,panel,1);
   char lines[1024];snprintf(lines,sizeof lines,"%s",network_text[0]?network_text:"Recherche de la connexion réseau...");int row=0;char *line=strtok(lines,"\n");while(line&&row<7){char rendered[160];char *value=strchr(line,'=');if(value){*value++=0;const char *key=!strcmp(line,"iface")?"Interface":!strcmp(line,"type")?"Liaison":!strcmp(line,"ssid")?"Wi-Fi":!strcmp(line,"ip")?"Adresse IP":!strcmp(line,"gateway")?"Passerelle":!strcmp(line,"dns")?"DNS":!strcmp(line,"internet")?"Internet":"État";snprintf(rendered,sizeof rendered,"%s : %.100s",key,!strcmp(line,"internet")?(!strcmp(value,"1")?"accessible":"indisponible"):value);}else snprintf(rendered,sizeof rendered,"%.150s",line);txt(rendered,cx0+16*sc,top+(14+row*28)*sc,16,pale);line=strtok(NULL,"\n");row++;}
   button("Actualiser",cx0,top+250*sc,135*sc,0);button("Wi-Fi...",cx0+150*sc,top+250*sc,135*sc,0);
   button(!updates_available?"Canal Ruxen non configuré":online_updates?"Mises à jour : oui":"Mises à jour : non",cx0+300*sc,top+250*sc,230*sc,online_updates);
   txt("Sans Internet, les paquets embarqués seront installés.",cx0,top+330*sc,17,muted);
   txt(updates_available?"Les mises à jour utilisent le canal signé Ruxen.":"Aucun dépôt Ruxen publié : utilisation des paquets embarqués.",cx0,top+365*sc,16,muted);
  }else if(network_mode==1){txt("Sélectionnez votre réseau Wi-Fi",cx0,top,23,pale);
   int first=wifi_selection/6*6;for(int i=first;i<wifi_count&&i<first+6;i++){selection=wifi_selection;row2(wifi_names[i],wifi_details[i],i,top+(50+(i-first)*50)*sc);}
   button("Précédents",cx0+275*sc,top+420*sc,120*sc,0);button("Suivants",cx0+405*sc,top+420*sc,120*sc,0);
   if(!wifi_count)txt("Recherche en cours ou aucun réseau trouvé.",cx0,top+80*sc,18,muted);
   char state[100];snprintf(state,sizeof state,"%.99s",network_text);state[strcspn(state,"\n")]=0;txt(state,cx0,top+390*sc,17,muted);
   button("État Ethernet / réseau",cx0,top+420*sc,260*sc,0);
  }else{txt("Connexion au réseau Wi-Fi",cx0,top,24,pale);txt("Nom du réseau (SSID)",cx0,top+65*sc,19,muted);
   box(cx0,top+98*sc,cw,50*sc,8*sc,panel,1);txt(wifi_ssid,cx0+14*sc,top+100*sc,23,pale);
   txt("Mot de passe",cx0,top+175*sc,19,muted);box(cx0,top+208*sc,cw,50*sc,8*sc,panel,1);
   char masked[64];memset(masked,'*',strlen(wifi_password));masked[strlen(wifi_password)]=0;txt(masked,cx0+14*sc,top+210*sc,23,pale);
   button("Se connecter",cx0,top+300*sc,200*sc,1);txt(network_field?"Saisie : mot de passe":"Saisie : nom du réseau",cx0,top+370*sc,17,muted);
  }
 }else if(screen_no==7){txt("Ruxen OS est installé.",cx0,top+20*sc,28,pale);
  txt("Votre système est prêt. Vous pouvez redémarrer.",cx0,top+85*sc,20,amber);
  txt("Retirez la clé lorsque l’écran s’éteint.",cx0,top+121*sc,20,amber);
 }else if(screen_no==8){txt("Installation interrompue",cx0,top+20*sc,27,amber);
  txt(install_error[0]?install_error:"Erreur inconnue",cx0,top+85*sc,20,pale);
  txt("Consultez /data/log/install.log sur la console.",cx0,top+150*sc,18,muted);}

 double transition=bench_now()-transition_started;
 if(transition>=0&&transition<.18)box(cx0,py0+76*sc,cw,ph-160*sc,12*sc,(Color){251,250,247},.45f*(1-ease((float)(transition/.18))));
 if(notice[0])txt(notice,cx0,py0+ph-(waiting_keyboard?155:100)*sc,17,amber);
 if(waiting_keyboard){txt("Aucun clavier détecté - branchez un clavier",cx0,py0+ph-128*sc,17,amber);
  txt("ou utilisez la console série",cx0,py0+ph-105*sc,17,amber);}
 float foot=py0+ph-67*sc;if(screen_no!=6)box(px0,foot-8*sc,pw,1*sc,0,border,1);
 if(screen_no!=6&&accel_warning)txt("ACCÉLÉRATION ABSENTE : VM en émulation",px0+24*sc,foot+8*sc,16,amber);
 else if(screen_no!=6)txt("Tab / flèches : choisir | Échap : retour",px0+24*sc,foot+8*sc,16,muted);
 if(screen_no!=6){button("Retour",px0+pw-265*sc,foot,105*sc,0);button(screen_no==4?"Installer":screen_no==7?"Redémarrer":screen_no==9?"Passer":screen_no==8?"Console":"Continuer",px0+pw-151*sc,foot,130*sc,1);}
}
#ifdef __linux__
static int install_fd=-1;static pid_t install_pid=-1;
static void start_install(void){FILE *choice=fopen("/run/ruxen-install-online","w");if(choice){fprintf(choice,"%s\n",online_updates?"yes":"no");fclose(choice);}
 int input[2],output[2];if(pipe(input)<0){snprintf(install_error,sizeof install_error,"Création du canal impossible");screen_no=8;return;}
 if(pipe(output)<0){close(input[0]);close(input[1]);snprintf(install_error,sizeof install_error,"Création du canal impossible");screen_no=8;return;}
 install_pid=fork();if(install_pid==0){signal(SIGPIPE,SIG_DFL);close(input[1]);close(output[0]);dup2(input[0],0);dup2(output[1],1);dup2(output[1],2);close(input[0]);close(output[1]);
  char lang[4],keyb[4],size[32],color[4];snprintf(size,sizeof size,"%llu",target_disk.sectors);snprintf(lang,sizeof lang,"%d",language);snprintf(keyb,sizeof keyb,"%d",layout);snprintf(color,sizeof color,"%d",avatar);
  execl("/bin/sh","sh","/etc/ruxen-install","--install",target_disk.name,username,hostname,lang,keyb,"--confirmed",size,"--settings",locales[language],keymaps[layout],variants[layout],zones[timezone_index],autologin?"1":"0",fullname,initials,color,"--encrypt",encrypt_disk?"1":"0",(char*)NULL);_exit(127);}
 close(input[0]);close(output[1]);if(install_pid<0){close(input[1]);close(output[0]);strcpy(install_error,"fork impossible");screen_no=8;return;}
 size_t len=strlen(password);if(write(input[1],password,len)!=(ssize_t)len||write(input[1],"\n",1)!=1){
  close(input[1]);close(output[0]);waitpid(install_pid,NULL,0);memset(password,0,sizeof password);memset(confirm,0,sizeof confirm);
  strcpy(install_error,"Transmission du secret impossible");screen_no=8;return;}
 if(encrypt_disk){size_t n=strlen(disk_phrase);if(write(input[1],disk_phrase,n)!=(ssize_t)n||write(input[1],"\n",1)!=1){strcpy(install_error,"Transmission de la phrase impossible");}}
 close(input[1]);memset(password,0,sizeof password);memset(confirm,0,sizeof confirm);memset(disk_phrase,0,sizeof disk_phrase);memset(disk_confirm,0,sizeof disk_confirm);
 install_fd=output[0];fcntl(install_fd,F_SETFL,O_NONBLOCK);screen_no=6;install_started=bench_now();install_step=0;install_percent=0;install_shown=0;strcpy(install_message,"Vérification du disque...");}
static char install_line[256];static size_t install_line_len;
static void install_parse(const char *line){if(!strncmp(line,"STEP ",5)){int step=atoi(line+5);if(step>=1&&step<=7)install_step=step;
 const char *msg=strchr(line+5,' ');snprintf(install_message,sizeof install_message,"%s",msg?msg+1:line+5);}
 else if(!strncmp(line,"PROGRESS ",9)){int p=atoi(line+9);if(p>=install_percent&&p<=100)install_percent=p;const char *msg=strchr(line+9,' ');if(msg)snprintf(install_message,sizeof install_message,"%.159s",msg+1);}
 else if(!strncmp(line,"ERROR ",6))snprintf(install_error,sizeof install_error,"%s",line+6);}
static void install_read(void){char buf[256];ssize_t n=read(install_fd,buf,sizeof buf);
 if(n>0){for(ssize_t i=0;i<n;i++){if(buf[i]=='\n'){install_line[install_line_len]=0;install_parse(install_line);install_line_len=0;}
  else if(install_line_len<sizeof install_line-1)install_line[install_line_len++]=buf[i];}return;}
 if(n==0||(n<0&&errno!=EAGAIN&&errno!=EWOULDBLOCK)){close(install_fd);install_fd=-1;int status=0;
  if(waitpid(install_pid,&status,0)<0||!WIFEXITED(status)||WEXITSTATUS(status)!=0){if(!install_error[0])strcpy(install_error,"Le backend a quitté en erreur");screen_no=8;}
  else{screen_no=7;install_percent=100;}}}
#endif
static int valid_account(void){if(!fullname[0]||!username[0]||!hostname[0]){strcpy(notice,"Nom, identifiant et machine requis.");return 0;}
 if(!strcmp(username,"root")){strcpy(notice,"Utilisateur root réservé.");return 0;}
 for(const char *p=username;*p;p++)if(!((*p>='a'&&*p<='z')||(*p>='0'&&*p<='9')||*p=='_')){strcpy(notice,"Utilisateur : a-z, 0-9, _ uniquement.");return 0;}
 for(const char *p=hostname;*p;p++)if(!((*p>='a'&&*p<='z')||(*p>='A'&&*p<='Z')||(*p>='0'&&*p<='9')||*p=='-')){strcpy(notice,"Machine : lettres, chiffres, - uniquement.");return 0;}
 if(hostname[0]=='-'||hostname[strlen(hostname)-1]=='-'){strcpy(notice,"Nom de machine invalide.");return 0;}
 for(const char *p=fullname;*p;p++)if(*p==':'||*p=='\n'||*p=='\r'){strcpy(notice,"Nom complet : caractère interdit.");return 0;}
 for(const unsigned char *p=(const unsigned char*)fullname;*p;p++)if(*p<32||*p=='='||*p=='['||*p==']'||*p=='\\'){strcpy(notice,"Nom complet : caractère interdit.");return 0;}
 for(const unsigned char *p=(const unsigned char*)initials;*p;p++)if(*p<32||*p==':'||*p=='='||*p=='['||*p==']'||*p=='\\'){strcpy(notice,"Initiales : caractère interdit.");return 0;}
 if(strlen(password)<8){strcpy(notice,"Mot de passe : 8 caractères minimum.");return 0;}
 if(strcmp(password,confirm)){strcpy(notice,"Les mots de passe diffèrent.");return 0;}return 1;}
static void network_refresh(void){
#ifdef __linux__
 if(!preview_mode&&network_status_job<0&&access("/etc/ruxen-network",X_OK)==0){
  network_status_job=fork();if(network_status_job==0){int fd=open("/run/ruxen-setup-network-status",O_WRONLY|O_CREAT|O_TRUNC,0600);if(fd<0)_exit(126);dup2(fd,1);dup2(fd,2);close(fd);execl("/bin/sh","sh","/etc/ruxen-network","status",(char*)NULL);_exit(127);}
 }
#endif
 updates_available=0;FILE *channel=fopen("/etc/ruxen/channel","r");if(channel){char url[256];if(fgets(url,sizeof url,channel)&&!strncmp(url,"https://",8))updates_available=1;fclose(channel);}
 FILE *f=fopen("/run/ruxen-setup-network-status","r");network_text[0]=0;if(f){size_t n=fread(network_text,1,sizeof network_text-1,f);network_text[n]=0;fclose(f);}
}
static void network_start(int scan){
#ifdef __linux__
 if(preview_mode){strcpy(network_text,"Prévisualisation hors ligne");return;}
 if(network_job>0)return;
 if(access("/etc/ruxen-network",X_OK)!=0){screen_no=10;selection=timezone_index;return;}
 int input[2];if(pipe(input)<0)return;network_scanning=scan?1:2;network_job=fork();
 if(network_job==0){close(input[1]);dup2(input[0],0);close(input[0]);int fd=open(scan?"/run/ruxen-wifi-list":"/run/ruxen-wifi-connect",O_WRONLY|O_CREAT|O_TRUNC,0600);if(fd>=0){dup2(fd,1);dup2(fd,2);close(fd);}if(scan)execl("/bin/sh","sh","/etc/ruxen-network","wifi-list",(char*)NULL);else execl("/bin/sh","sh","/etc/ruxen-network","wifi-connect",wifi_ssid,(char*)NULL);_exit(127);}
 close(input[0]);if(network_job>0&&!scan){size_t len=strlen(wifi_password);ssize_t a=write(input[1],wifi_password,len),b=write(input[1],"\n",1);(void)a;(void)b;}close(input[1]);memset(wifi_password,0,sizeof wifi_password);
 if(scan){network_mode=1;wifi_count=0;wifi_selection=0;}else{network_mode=0;strcpy(notice,"Connexion Wi-Fi en cours...");}
#else
 (void)scan;strcpy(notice,"Recherche Wi-Fi disponible sur le système réel.");
#endif
}
static int valid_encryption(void){
 if(!encrypt_disk)return 1;
 if(strlen(disk_phrase)<12){strcpy(notice,"Phrase secrète : 12 caractères minimum.");return 0;}
 if(strcmp(disk_phrase,disk_confirm)){strcpy(notice,"Les phrases secrètes diffèrent.");return 0;}return 1;
}
static void unlock_start(void){
#ifdef __linux__
 if(preview_mode||unlock_pid>0||unlock_attempts>=3)return;
 int input[2];if(pipe(input)<0){strcpy(notice,"Ouverture impossible.");return;}
 unlock_pid=fork();
 if(unlock_pid==0){close(input[1]);dup2(input[0],0);close(input[0]);
  int quiet=open("/dev/null",O_WRONLY);if(quiet>=0){dup2(quiet,1);dup2(quiet,2);close(quiet);}
  execl("/sbin/cryptsetup","cryptsetup","open","--key-file","-",unlock_device,"ruxen-data",(char*)NULL);_exit(127);}
 close(input[0]);if(unlock_pid<0){close(input[1]);strcpy(notice,"Ouverture impossible.");return;}
 size_t n=strlen(disk_phrase);ssize_t written=write(input[1],disk_phrase,n);close(input[1]);
 memset(disk_phrase,0,sizeof disk_phrase);unlock_attempts++;
 snprintf(notice,sizeof notice,"%s",written==(ssize_t)n?"Ouverture de vos données...":"Transmission impossible.");
#endif
}
static void action(int key,int ch){
 if(update_boot_mode)return;
 if(screen_no==6)return;
 if(screen_no==12){
  if(key==9){layout=(layout+1)%N_LAYOUTS;return;}
  if(key==13){unlock_start();return;}
  if(unlock_attempts>=3)return;
#ifdef __linux__
  if(unlock_pid>0)return;
#endif
  edit_text(disk_phrase,sizeof disk_phrase,key,ch);return;
 }
 notice[0]=0;
 if(screen_no==11){
  if(key==27){screen_no=3;field=0;return;}
  if(key==9){field=(field+1)%(encrypt_disk?3:1);return;}
  if(field==0&&(ch==' ')){encrypt_disk=!encrypt_disk;return;}
  if(key==13){if(valid_encryption()){screen_no=4;selection=0;}return;}
  if(field>0)edit_text(field==1?disk_phrase:disk_confirm,sizeof disk_phrase,key,ch);return;
 }
 if(key==27){if(screen_no==9&&network_mode){network_mode=0;return;}if(screen_no==0||screen_no==7||screen_no==8)done=1;else{if(screen_no==1&&detect_stage){detect_stage=0;return;}screen_no=screen_no==2?10:screen_no==10?9:screen_no==9?1:screen_no==4?11:screen_no==3?2:0;selection=screen_no==0?language:screen_no==1?layout:screen_no==10?timezone_index:screen_no==2?-1:0;test_focus=0;}return;}
 if(screen_no==7){if(key==13){
#ifdef __linux__
  if(!preview_mode)kill(1,SIGTERM); /* init effectue le redémarrage ordonné. */
#endif
  done=1;}return;}
 if(screen_no==8){if(key==13)done=1;return;}
 if(screen_no==5){screen_no=4;return;}
 if(screen_no==9){
  if(key==1010||key==1011){screen_no=10;selection=timezone_index;return;}
  if(network_mode==2){char *dest=network_field?wifi_password:wifi_ssid;if(key==9){network_field=!network_field;return;}if(key==8){edit_text(dest,64,key,0);return;}if(key==13){if(wifi_ssid[0])network_start(0);else strcpy(notice,"Nom du réseau requis.");return;}edit_text(dest,64,key,ch);return;}
  if(network_mode==1){if(key==1001&&wifi_count)wifi_selection=(wifi_selection+wifi_count-1)%wifi_count;if(key==1002&&wifi_count)wifi_selection=(wifi_selection+1)%wifi_count;if(key==13&&wifi_count){snprintf(wifi_ssid,sizeof wifi_ssid,"%s",wifi_names[wifi_selection]);network_mode=2;network_field=1;}return;}
  if(ch=='u'||key==9){if(updates_available)online_updates=!online_updates;else strcpy(notice,"Aucun canal Ruxen n'est configuré.");}if(ch=='r'||key==1005)network_refresh();if(ch=='w')network_start(1);if(key==13){screen_no=10;selection=timezone_index;}return;}

 if(screen_no==4&&ch==' '){selection=!selection;return;}
 if(screen_no==4&&key==13){
  if(!selection){strcpy(notice,"Confirmez explicitement l’effacement du disque.");return;}
#ifdef __linux__
  if(preview_mode){screen_no=6;strcpy(install_message,"Prévisualisation uniquement");return;}
  unsigned long long sectors=0;
  if(!disk_eligible(target_disk.name,&sectors)||sectors!=target_disk.sectors){strcpy(notice,"Disque indisponible ou modifié. Choisissez à nouveau.");return;}
  start_install();
#else
  screen_no=6;strcpy(install_message,"Prévisualisation uniquement");
#endif
  return;
 }
 if(screen_no==2&&(key==1005||ch=='r'||ch=='R')){disks_read();return;}
 if(screen_no==1){
  if(key==1006&&!test_focus){detect_stage=1;return;}
  if(key==9){layout=selection;test_focus=!test_focus;return;}
  if(test_focus){edit_text(keyboard_test,sizeof keyboard_test,key,ch);return;}
 }
 if(screen_no==3){char *fields[]={fullname,username,hostname,password,confirm,initials};
  if(key==9){field=(field+1)%8;return;}
  if(field==6){if(ch==' '||key==13)autologin=!autologin;return;}
  if(field==7){if(ch==' '||key==1002||key==13)avatar=(avatar+1)%4;else if(key==1001)avatar=(avatar+3)%4;return;}
  if(key==13){if(field<5){field++;return;}if(valid_account()){screen_no=11;field=0;selection=0;}return;}
  edit_text(fields[field],field==5?sizeof initials:sizeof username,key,ch);
  if(field==1)username_edited=1;if(field==0)derive_user();return;
 }

 int count=screen_no==0?8:screen_no==1?N_LAYOUTS:screen_no==10?N_ZONES:screen_no==2?ndisk:0;
 if(key==1001&&count)selection=selection<0?count-1:(selection+count-1)%count;
 else if(key==1002&&count)selection=(selection+1)%count;
 else if(key==13){if(screen_no==0){language=selection;int defaults[]={0,6,10,9,12,11,6,13};int time_defaults[]={0,10,5,4,7,6,8,14};layout=defaults[language];timezone_index=time_defaults[language];screen_no=1;selection=layout;}
  else if(screen_no==1){layout=selection;screen_no=9;selection=0;network_refresh();network_start(1);}
  else if(screen_no==10){timezone_index=selection;screen_no=2;selection=-1;disks_read();}
  else if(screen_no==2){if(selection<0||selection>=ndisk){strcpy(notice,"Choisissez un disque dans la liste.");return;}if(!disks[selection].available){strcpy(notice,"Ce disque est indisponible. Choisissez un autre disque.");return;}target_disk=disks[selection];screen_no=3;field=0;}}
 if(screen_no==2&&selection>=0)disk_page=selection/4;
}
static int inside(float x,float y,float left,float top,float width,float height){return x>=left&&y>=top&&x<left+width&&y<top+height;}
static void pointer_action(int x,int y){
 if(update_boot_mode)return;
 if(done||screen_no==6)return;
 if(screen_no==12){if(inside(x,y,cx0,py0+375*sc,cw,45*sc))unlock_start();return;}
 float foot=py0+ph-67*sc,top=py0+179*sc;
 if(inside(x,y,px0+pw-265*sc,foot,105*sc,45*sc)){action(27,0);return;}
 if(inside(x,y,px0+pw-151*sc,foot,130*sc,45*sc)){
  if(screen_no==9){action(1010,0);}
  else if(screen_no==1){test_focus=0;detect_stage=0;action(13,0);}
  else if(screen_no==1){test_focus=0;detect_stage=0;action(13,0);}
  else if(screen_no==11){if(valid_encryption()){screen_no=4;selection=0;}}
  else if(screen_no==3){if(valid_account()){screen_no=11;field=0;selection=0;}}
  else action(13,0);return;
 }
 if(screen_no==11){
  if(inside(x,y,cx0,top,cw,45*sc)){encrypt_disk=!encrypt_disk;field=0;return;}
  for(int i=0;i<2;i++)if(inside(x,y,cx0,top+(219+i*85)*sc,cw,48*sc)){field=i+1;return;}
 }
 if(screen_no==4&&inside(x,y,cx0,top+380*sc,cw,45*sc)){selection=!selection;return;}
 if(screen_no==1){
  if(inside(x,y,cx0,top+358*sc,cw,48*sc)){test_focus=1;return;}
  if(inside(x,y,cx0+295*sc,top+268*sc,cw-295*sc,45*sc)){test_focus=0;detect_stage=1;return;}
  if(inside(x,y,cx0,top+268*sc,145*sc,45*sc)){selection=(selection+N_LAYOUTS-5)%N_LAYOUTS;return;}
  if(inside(x,y,cx0+155*sc,top+268*sc,130*sc,45*sc)){selection=(selection+5)%N_LAYOUTS;return;}
 }
 if(screen_no==10){int first=selection/6*6;for(int i=first;i<N_ZONES&&i<first+6;i++)if(inside(x,y,cx0,top+(i-first)*52*sc,cw,49*sc)){selection=i;return;}
  if(inside(x,y,cx0,top+320*sc,155*sc,45*sc)){selection=(selection+N_ZONES-6)%N_ZONES;return;}
  if(inside(x,y,cx0+170*sc,top+320*sc,155*sc,45*sc)){selection=(selection+6)%N_ZONES;return;}
 }
 if(screen_no==9){
  if(network_mode==0){if(inside(x,y,cx0,top+250*sc,135*sc,45*sc)){network_refresh();return;}if(inside(x,y,cx0+150*sc,top+250*sc,135*sc,45*sc)){network_start(1);return;}if(inside(x,y,cx0+300*sc,top+250*sc,230*sc,45*sc)){if(updates_available)online_updates=!online_updates;else strcpy(notice,"Aucun canal Ruxen n'est configuré.");return;}}
  else if(network_mode==1){if(inside(x,y,cx0,top+420*sc,260*sc,45*sc)){network_mode=0;return;}if(wifi_count&&inside(x,y,cx0+275*sc,top+420*sc,120*sc,45*sc)){wifi_selection=(wifi_selection+wifi_count-1)%wifi_count;return;}if(wifi_count&&inside(x,y,cx0+405*sc,top+420*sc,120*sc,45*sc)){wifi_selection=(wifi_selection+6)%wifi_count;return;}int first=wifi_selection/6*6;for(int i=first;i<wifi_count&&i<first+6;i++)if(inside(x,y,cx0,top+(50+(i-first)*50)*sc,cw,49*sc)){wifi_selection=i;snprintf(wifi_ssid,sizeof wifi_ssid,"%s",wifi_names[i]);network_mode=2;network_field=1;return;}}
  else{if(inside(x,y,cx0,top+98*sc,cw,50*sc))network_field=0;if(inside(x,y,cx0,top+208*sc,cw,50*sc))network_field=1;if(inside(x,y,cx0,top+300*sc,200*sc,45*sc)){if(wifi_ssid[0])network_start(0);return;}}
 }

 if(screen_no==2&&ndisk){int pages=(ndisk+3)/4;if(inside(x,y,cx0+190*sc,top,45*sc,45*sc)){disk_page=(disk_page+pages-1)%pages;selection=-1;return;}if(inside(x,y,cx0+245*sc,top,45*sc,45*sc)){disk_page=(disk_page+1)%pages;selection=-1;return;}}
 if(screen_no==2&&inside(x,y,cx0+cw-145*sc,top,145*sc,45*sc)){disks_read();return;}
 if(screen_no==0||screen_no==1){int first=screen_no==0?0:layout_first(),count=screen_no==0?8:N_LAYOUTS;float gap=(screen_no==0?55:52)*sc;
  for(int i=first;i<count&&i<first+(screen_no==0?8:5);i++)if(inside(x,y,cx0,top+(i-first)*gap,cw,49*sc)){selection=i;layout=screen_no==1?i:layout;test_focus=0;notice[0]=0;return;}}
 if(screen_no==2){int first=disk_page*4;
  for(int i=first;i<ndisk&&i<first+4;i++)if(inside(x,y,cx0,top+(64+(i-first)*80)*sc,cw,72*sc)){
   selection=i;snprintf(notice,sizeof notice,"%s",disks[i].available?"":disks[i].status);return;}}
 if(screen_no==3){for(int i=0;i<6;i++)if(inside(x,y,cx0+210*sc,top+i*55*sc,cw-210*sc,45*sc)){field=i;return;}
  if(inside(x,y,cx0,top+370*sc,310*sc,45*sc)){autologin=!autologin;return;}
  for(int i=0;i<4;i++)if(inside(x,y,cx0+(335+i*48)*sc,top+370*sc,40*sc,45*sc)){avatar=i;return;}
 }
}
static int ppm_write(const char *name){FILE *f=fopen(name,"wb");if(!f){perror(name);return 1;}fprintf(f,"P6\n%d %d\n255\n",W,H);int ok=fwrite(rgb,3,(size_t)W*H,f)==(size_t)W*H;if(fclose(f))ok=0;return !ok;}
#ifdef __linux__
static void log_first_frame(void){
 FILE *uptime=fopen("/proc/uptime","r");double seconds=0;
 if(uptime){if(fscanf(uptime,"%lf",&seconds)!=1)seconds=0;fclose(uptime);}
 const char *path=access("/data/log",F_OK)==0?"/data/log/boot.log":"/run/boot.log";
 FILE *log=fopen(path,"a");if(log){fprintf(log,"uptime=%.2f setup affiché\n",seconds);fclose(log);}
}
static int pointer_x,pointer_y,pointer_visible,pointer_changed,pointer_pressed;
struct keyboard {int fd;char path[128];int kind;struct input_absinfo ax,ay;};
static struct keyboard inputfds[32];static int ninput,shift_down,altgr_down;
static void close_input(int i){close(inputfds[i].fd);inputfds[i]=inputfds[--ninput];}
static int keyboard_bits(int fd){unsigned long ev[(EV_MAX+8*sizeof(long))/(8*sizeof(long))];unsigned long bits[(KEY_MAX+8*sizeof(long))/(8*sizeof(long))];
 memset(ev,0,sizeof ev);memset(bits,0,sizeof bits);
 if(ioctl(fd,EVIOCGBIT(0,sizeof ev),ev)<0 || !(ev[EV_KEY/(8*sizeof(long))]&(1UL<<(EV_KEY%(8*sizeof(long))))))return 0;
 if(ioctl(fd,EVIOCGBIT(EV_KEY,sizeof bits),bits)<0)return 0;
 int keyboard=(bits[KEY_A/(8*sizeof(long))]&(1UL<<(KEY_A%(8*sizeof(long))))) &&
        (bits[KEY_ENTER/(8*sizeof(long))]&(1UL<<(KEY_ENTER%(8*sizeof(long)))));
 int mouse=(bits[BTN_LEFT/(8*sizeof(long))]&(1UL<<(BTN_LEFT%(8*sizeof(long)))));
 return (keyboard?1:0)|(mouse?2:0);
}
static int scan_inputs(void){DIR *d=opendir("/dev/input");if(!d)return 0;int changed=0;struct dirent *e;
 while((e=readdir(d))&&ninput<32){if(strncmp(e->d_name,"event",5))continue;
  char path[128];snprintf(path,sizeof path,"/dev/input/%.100s",e->d_name);int known=0;
  for(int i=0;i<ninput;i++)if(!strcmp(path,inputfds[i].path)){known=1;break;}if(known)continue;
  int fd=open(path,O_RDONLY|O_NONBLOCK|O_CLOEXEC);if(fd<0)continue;
  int kind=keyboard_bits(fd);
  if(kind){struct keyboard *input=&inputfds[ninput];memset(input,0,sizeof *input);input->fd=fd;input->kind=kind;
   if(kind&2){ioctl(fd,EVIOCGABS(ABS_X),&input->ax);ioctl(fd,EVIOCGABS(ABS_Y),&input->ay);}
   snprintf(input->path,sizeof input->path,"%s",path);ninput++;changed=1;}
  else close(fd);
 }closedir(d);return changed;}
#include "ruxen-keyboard.h"
static int event_action(struct input_event *e){
 if(e->type!=EV_KEY)return 0;
 if(e->code==KEY_LEFTSHIFT||e->code==KEY_RIGHTSHIFT){if(e->value)shift_down|=e->code==KEY_LEFTSHIFT?1:2;else shift_down&=~(e->code==KEY_LEFTSHIFT?1:2);return 0;}
 if(e->code==KEY_RIGHTALT){altgr_down=e->value!=0;return 0;}if(!e->value)return 0;
 if(screen_no==1&&detect_stage){
  if(e->code==KEY_ESC){detect_stage=0;return 1;}
  if(detect_stage==1){if(e->code==KEY_Q)layout=0;else if(e->code==KEY_A)layout=6;else{strcpy(notice,"Touche non reconnue. Réessayez ou choisissez dans la liste.");return 1;}detect_stage=2;}
  else{if(e->code==KEY_Y)layout=9;else if(e->code==KEY_LEFTBRACE)layout=5;else if(e->code!=KEY_Z&&e->code!=KEY_W){strcpy(notice,"Touche non reconnue. Choisissez dans la liste.");return 1;}detect_stage=0;strcpy(notice,"Disposition proposée : testez puis ajustez si nécessaire.");}
  selection=layout;return 1;
 }
 int k=e->code==KEY_ESC?27:e->code==KEY_ENTER?13:e->code==KEY_TAB?9:e->code==KEY_BACKSPACE?8:e->code==KEY_UP?1001:e->code==KEY_DOWN?1002:e->code==KEY_F5?1005:e->code==KEY_F2?1006:e->code==KEY_F10?1010:0;
 if(screen_no==1&&!test_focus)layout=selection;
 action(k,keychar(e->code));return 1;
}
static int pointer_event(struct keyboard *input,struct input_event *e){
 if(e->type==EV_ABS){struct input_absinfo *a=e->code==ABS_X?&input->ax:&input->ay;
  if((e->code==ABS_X||e->code==ABS_Y)&&a->maximum>a->minimum){
   int value=(int)((long long)(e->value-a->minimum)*((e->code==ABS_X?W:H)-1)/(a->maximum-a->minimum));
   if(e->code==ABS_X)pointer_x=value;else pointer_y=value;pointer_visible=pointer_changed=1;}}
 if(e->type==EV_REL){if(e->code==REL_X)pointer_x+=e->value;else if(e->code==REL_Y)pointer_y+=e->value;
  else if(e->code==REL_WHEEL&&(screen_no==2||screen_no==1||screen_no==10||screen_no==0)){action(e->value>0?1001:1002,0);return 1;}
  if(e->code==REL_X||e->code==REL_Y)pointer_visible=pointer_changed=1;}
 if(pointer_x<0)pointer_x=0;if(pointer_x>=W)pointer_x=W-1;if(pointer_y<0)pointer_y=0;if(pointer_y>=H)pointer_y=H-1;
 if(e->type==EV_KEY&&e->code==BTN_LEFT&&e->value==1)pointer_pressed=1;
 if(e->type==EV_SYN&&e->code==SYN_REPORT&&pointer_pressed){pointer_pressed=0;pointer_action(pointer_x,pointer_y);return 1;}
 return 0;
}
static int keyboard_count(void){int count=0;for(int i=0;i<ninput;i++)if(inputfds[i].kind&1)count++;return count;}
static Color pointer_pixel(int x,int y,Color original){
 if(!pointer_visible)return original;int dx=x-pointer_x,dy=y-pointer_y;
 if(dx<0||dy<0||dy>=18||dx>dy*2/3)return original;
 return dx<2||dy<2||dx>=dy*2/3-1||dy>=16?(Color){10,16,23}:pale;
}
/* Le shell garde ttyAMA0. Le setup ne lit que ce FIFO :
 * depuis nc, lancer `cat > /run/ruxen-setup-input`, puis Ctrl+C pour revenir au shell. */
static int serial_state,serial_esc_ticks;
static void serial_byte(unsigned char b){
 if(serial_state==1){if(b=='['){serial_state=2;return;}action(27,0);serial_state=0;}
 if(serial_state==2){serial_state=0;if(b=='A'){action(1001,0);return;}if(b=='B'){action(1002,0);return;}if(b=='C'||b=='D')return;}
 if(b==27){serial_state=1;serial_esc_ticks=0;return;}
 if(b=='\r'||b=='\n')action(13,0);else if(b==9)action(9,0);
 else if(b==8||b==127)action(8,0);else if(b>=32&&b<127)action(0,b);
}
#endif
static double bench_now(void){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return t.tv_sec+t.tv_nsec/1e9;}
static int benchmark(int n){const int sizes[][2]={{800,600},{1280,800},{1920,1080},{3840,2160}};
 for(int i=0;i<4;i++){W=sizes[i][0];H=sizes[i][1];rgb=malloc((size_t)W*H*3);if(!rgb)return 1;
  free(gfx_bg);gfx_bg=NULL;gfx_bg_w=gfx_bg_h=0;gfx_unclip();double start=bench_now();
  for(int k=0;k<n;k++)setup_render();printf("setup %dx%d %.3f ms/image (%d images)\n",W,H,(bench_now()-start)*1000/n,n);free(rgb);}
 free(gfx_bg);gfx_bg=NULL;return 0;}
#include "ruxen-avatar-png.h"
int main(int argc,char **argv){(void)unlock_ok;(void)render;(void)gfx_clip;(void)render_boot;(void)boot_target;(void)disk_compare;(void)pointer_action;(void)locales;(void)keymaps;(void)variants;
 if(argc==5&&!strcmp(argv[1],"--avatar"))return avatar_png(argv[2],atoi(argv[3]),argv[4]);const char *out=NULL,*keys=NULL;int sw=1280,sh=800,preview=-1,no_keyboard_preview=0,bench=0,auto_mode=0;
 for(int i=1;i<argc;i++){if(!strcmp(argv[i],"--update-boot")){update_boot_mode=1;screen_no=13;install_started=bench_now();
#ifdef __linux__
 prctl(PR_SET_NAME,"ruxen-splash",0,0,0);
#endif
 }else if(!strcmp(argv[i],"--no-keyboard"))no_keyboard_preview=1;else if(!strcmp(argv[i],"--unlock")&&i+2<argc){
 unlock_mode=1;screen_no=12;snprintf(unlock_device,sizeof unlock_device,"%s",argv[++i]);
 FILE *keyboard_file=fopen(argv[++i],"r");char linebuf[160],map[16]="fr",variant[16]="";
 if(keyboard_file){while(fgets(linebuf,sizeof linebuf,keyboard_file)){if(!strncmp(linebuf,"XKBLAYOUT=",10))sscanf(linebuf+10,"\"%15[^\"]",map);if(!strncmp(linebuf,"XKBVARIANT=",11))sscanf(linebuf+11,"\"%15[^\"]",variant);}fclose(keyboard_file);}
 for(int j=0;j<N_LAYOUTS;j++)if(!strcmp(map,keymaps[j])&&!strcmp(variant,variants[j])){layout=j;break;}
 }else if(!strcmp(argv[i],"--auto"))auto_mode=1;else if(!strcmp(argv[i],"--force-warning"))accel_warning=1;else if(!strcmp(argv[i],"--bench")&&i+1<argc)bench=atoi(argv[++i]);else if(!strcmp(argv[i],"--ppm")&&i+1<argc)out=argv[++i];else if((!strcmp(argv[i],"--screen")||!strcmp(argv[i],"--preview"))&&i+1<argc)preview=atoi(argv[++i]);else if(!strcmp(argv[i],"--size")&&i+1<argc){if(sscanf(argv[++i],"%dx%d",&sw,&sh)!=2)return 2;}else if(!strcmp(argv[i],"--keys")&&i+1<argc)keys=argv[++i];else{fprintf(stderr,"Option inconnue : %s\n",argv[i]);return 2;}}
 if(bench<0)return 2;if(bench)return benchmark(bench);
 if(auto_mode){
#ifdef __linux__
  execl("/bin/sh","sh","/etc/ruxen-autoinstall",(char*)NULL);perror("autoinstall");return 1;
#else
  fprintf(stderr,"autoinstall Linux requis\n");return 2;
#endif
 }
#ifdef __linux__
 if(access("/run/ruxen-no-accel",F_OK)==0)accel_warning=1;
#endif
 signal(SIGPIPE,SIG_IGN);disks_read();if(out){preview_mode=1;W=sw;H=sh;if(W<800||H<600||W>3840||H>2160||preview>13||preview< -1)return 2;
 if(preview>=0)screen_no=preview;if(screen_no==13){install_animation=3;install_shown=50;}waiting_keyboard=no_keyboard_preview;if(!ndisk){strcpy(disks[0].name,"vdb");strcpy(disks[0].size,"128 Gio");strcpy(disks[0].model,"SSD de démonstration");strcpy(disks[0].status,"Disponible pour installer Ruxen OS");disks[0].available=1;disks[0].sectors=268435456;target_disk=disks[0];ndisk=1;}
 if(keys){for(const char *p=keys;*p;p++){int k=0,ch=0;
 if(*p=='\\'&&p[1]){p++;k=*p=='n'?13:*p=='t'?9:*p=='u'?1001:*p=='d'?1002:*p=='e'?27:*p=='b'?8:0;if(!k)ch=*p;}
 else {k=*p=='\n'?13:*p=='\t'?9:*p==27?27:0;if(!k)ch=*p;}
 action(k,ch);
 }}if(done)exit_screen=1;rgb=malloc((size_t)W*H*3);if(!rgb)return 1;setup_render();int rc=ppm_write(out);free(rgb);return rc;}
#ifdef __linux__
 int fd=open("/dev/fb0",O_RDWR);if(fd<0){fprintf(stderr,"setup: /dev/fb0 absent\n");return unlock_mode?1:0;}
 struct fb_var_screeninfo v;struct fb_fix_screeninfo f;if(ioctl(fd,FBIOGET_VSCREENINFO,&v)<0||ioctl(fd,FBIOGET_FSCREENINFO,&f)<0||(v.bits_per_pixel!=16&&v.bits_per_pixel!=32)){close(fd);return unlock_mode?1:0;}
 int down=(v.xres>1080&&v.yres>1080)?2:1;
 W=(v.xres+down-1)/down;H=(v.yres+down-1)/down;if(v.xres<800||v.yres<600||v.xres>3840||v.yres>2160){close(fd);return unlock_mode?1:0;}size_t mapsize=f.smem_len;unsigned char *map=mmap(NULL,mapsize,PROT_READ|PROT_WRITE,MAP_SHARED,fd,0);if(map==MAP_FAILED){close(fd);return unlock_mode?1:0;}
 rgb=malloc((size_t)W*H*3);unsigned char *packed=malloc((size_t)v.xres*v.yres*(v.bits_per_pixel/8));if(!rgb||!packed){free(rgb);free(packed);munmap(map,mapsize);close(fd);return unlock_mode?1:0;}
 const char *fifo_path="/run/ruxen-setup-input";
 if(mkfifo(fifo_path,0600)<0&&errno!=EEXIST)fprintf(stderr,"setup: FIFO série indisponible: %s\n",strerror(errno));
 struct stat fifo_stat;int serial_fd=-1;
 if(stat(fifo_path,&fifo_stat)==0&&S_ISFIFO(fifo_stat.st_mode)){chmod(fifo_path,0600);serial_fd=open(fifo_path,O_RDWR|O_NONBLOCK|O_CLOEXEC);}
 if(serial_fd<0)fprintf(stderr,"setup: ouverture FIFO impossible: %s\n",strerror(errno));
 scan_inputs();waiting_keyboard=keyboard_count()==0;pointer_x=W/2;pointer_y=H/2;
 int dirty=1,last_screen=-1,first_frame=1,old_pointer_x=pointer_x,old_pointer_y=pointer_y;
 double next_scan=bench_now()+.2,next_disk_scan=bench_now()+1,next_animation=0,next_transition=0;
 unsigned profile_frames=0;
 for(;;){
  if(update_boot_mode){
   install_animation=bench_now()-install_started;int target=boot_target();if(target<0)target=8;
   install_shown+=(target-install_shown)*.16f;dirty=1;
   if(target>=100&&install_shown>99.5f)break;
  }
  if(unlock_pid>0){int st=0;pid_t result=waitpid(unlock_pid,&st,WNOHANG);if(result==unlock_pid){unlock_pid=-1;
   if(WIFEXITED(st)&&WEXITSTATUS(st)==0){unlock_ok=1;done=1;}
   else snprintf(notice,sizeof notice,"%s",unlock_attempts>=3?"Trois essais échoués. Redémarrez pour réessayer.":"Phrase incorrecte. Réessayez.");dirty=1;}}
  if(dirty||pointer_changed){
  double frame_start=bench_now();
  if(last_screen!=screen_no)transition_started=bench_now();
  if(last_screen==screen_no&&!exit_screen&&screen_no!=12&&!update_boot_mode)gfx_clip((int)(cx0-4*sc),(int)(py0+75*sc),(int)(px0+pw),(int)(py0+ph-65*sc));
  else gfx_unclip();
  int x0=gfx_clip_on?gfx_x0:0,y0=gfx_clip_on?gfx_y0:0,x1=gfx_clip_on?gfx_x1:W,y1=gfx_clip_on?gfx_y1:H;
  if(dirty){setup_render();
   FILE *state=fopen("/run/ruxen-setup-state","w");if(state){fprintf(state,"screen=%d selection=%d target=%s disks=%d\n",screen_no,selection,target_disk.name,ndisk);fclose(state);}}
  if(!dirty){x0=minf(old_pointer_x,pointer_x);y0=minf(old_pointer_y,pointer_y);x1=maxf(old_pointer_x,pointer_x)+14;y1=maxf(old_pointer_y,pointer_y)+20;}
  else if(pointer_changed){x0=minf(x0,minf(old_pointer_x,pointer_x));y0=minf(y0,minf(old_pointer_y,pointer_y));x1=maxf(x1,maxf(old_pointer_x,pointer_x)+14);y1=maxf(y1,maxf(old_pointer_y,pointer_y)+20);}
  if(x0<0)x0=0;if(y0<0)y0=0;if(x1>W)x1=W;if(y1>H)y1=H;
  double rendered=bench_now();int bytes=v.bits_per_pixel/8;
  int px_start=x0*down,py_start=y0*down,px_end=x1*down,py_end=y1*down;
  if(px_end>(int)v.xres)px_end=(int)v.xres;if(py_end>(int)v.yres)py_end=(int)v.yres;
  for(int y=py_start;y<py_end;y++){unsigned char *dst=packed+(size_t)y*v.xres*bytes;
   int sy=y/down;
   for(int x=px_start;x<px_end;x++){int sx=x/down;
    unsigned char *p=rgb+((size_t)sy*W+sx)*3;
    Color c=pointer_pixel(sx,sy,(Color){p[0],p[1],p[2]});
    uint32_t value=((uint32_t)(c.r>>(8-v.red.length))<<v.red.offset)|((uint32_t)(c.g>>(8-v.green.length))<<v.green.offset)|((uint32_t)(c.b>>(8-v.blue.length))<<v.blue.offset);
    memcpy(dst+(size_t)x*bytes,&value,bytes);}
   size_t off=(size_t)(y+v.yoffset)*f.line_length+(size_t)(px_start+v.xoffset)*bytes;
   size_t len=(size_t)(px_end-px_start)*bytes;
   if(off+len<=mapsize)memcpy(map+off,dst+(size_t)px_start*bytes,len);
  }
  double presented=bench_now();
  /* Mesures bornées, sans touches ni données du compte dans le journal. */
  if(profile_frames<64){FILE *perf=fopen("/run/ruxen-setup-perf.log",profile_frames?"a":"w");
   if(perf){fprintf(perf,"frame=%u screen=%d fb=%ux%u render_ms=%.3f present_ms=%.3f total_ms=%.3f\n",
    profile_frames,screen_no,v.xres,v.yres,(rendered-frame_start)*1000,(presented-rendered)*1000,(presented-frame_start)*1000);fclose(perf);}profile_frames++;}
  if(first_frame){log_first_frame();first_frame=0;}
  last_screen=screen_no;dirty=0;pointer_changed=0;old_pointer_x=pointer_x;old_pointer_y=pointer_y;}
  if(done)break;
  struct pollfd pfd[34];int count=0,serial_index=-1,install_index=-1;
  for(int i=0;i<ninput;i++){pfd[count].fd=inputfds[i].fd;pfd[count].events=POLLIN;count++;}
  if(serial_fd>=0){serial_index=count;pfd[count].fd=serial_fd;pfd[count].events=POLLIN;count++;}
  if(install_fd>=0){install_index=count;pfd[count].fd=install_fd;pfd[count].events=POLLIN;count++;}
  int rc=poll(pfd,count,screen_no==6||update_boot_mode?33:200);if(rc<0&&errno!=EINTR)break;
  for(int i=ninput-1;i>=0;i--){if(pfd[i].revents&(POLLHUP|POLLERR|POLLNVAL)){close_input(i);dirty=1;continue;}
   if(pfd[i].revents&POLLIN){struct input_event e;ssize_t n;
    while((n=read(inputfds[i].fd,&e,sizeof e))==sizeof e){
     if((inputfds[i].kind&2)&&pointer_event(&inputfds[i],&e))dirty=1;
     if((inputfds[i].kind&1)&&event_action(&e))dirty=1;}
    if(n<0&&errno!=EAGAIN&&errno!=EWOULDBLOCK){close_input(i);dirty=1;}}
  }
  if(serial_index>=0&&(pfd[serial_index].revents&POLLIN)){
   unsigned char bytes[128];ssize_t n;while((n=read(serial_fd,bytes,sizeof bytes))>0){for(ssize_t i=0;i<n;i++)serial_byte(bytes[i]);dirty=1;}}
  if(serial_state==1&&++serial_esc_ticks>=2){serial_state=0;action(27,0);dirty=1;}
  if(install_index>=0&&(pfd[install_index].revents&(POLLIN|POLLHUP|POLLERR))){install_read();dirty=1;}
  if(bench_now()-transition_started<.18&&bench_now()>=next_transition){dirty=1;next_transition=bench_now()+.033;}
  if(screen_no==6&&bench_now()>=next_animation){install_animation=bench_now()-install_started;{float gap=install_percent-install_shown;install_shown=gap<.05f?install_percent:install_shown+maxf(.04f,gap*.09f);if(install_shown>install_percent)install_shown=install_percent;}next_animation=bench_now()+.033;dirty=1;}
  if(network_job>0){int status=0;pid_t result=waitpid(network_job,&status,WNOHANG);if(result==network_job){network_job=-1;
   if(network_scanning==1){wifi_count=0;FILE *f=fopen("/run/ruxen-wifi-list","r");char linebuf[512];if(f){while(wifi_count<32&&fgets(linebuf,sizeof linebuf,f)){char *tab=strchr(linebuf,'\t');if(!tab)continue;*tab=0;if(!linebuf[0])continue;if(strlen(linebuf)>=sizeof wifi_names[0])continue;
     memcpy(wifi_names[wifi_count],linebuf,strlen(linebuf)+1);
     int signal=0,active=0,known=0;char security[16]="";if(sscanf(tab+1,"%d\t%15s\t%d\t%d",&signal,security,&active,&known)!=4)continue;
     snprintf(wifi_details[wifi_count],96,"%d %% %s%s",signal,security,active?" connecté":known?" connu":"");wifi_count++;}fclose(f);}
    if(screen_no==9&&network_mode==1&&!wifi_count){screen_no=10;selection=timezone_index;strcpy(notice,"Aucun Wi-Fi : installation hors ligne ou Ethernet.");}
   }else if(network_scanning==2){snprintf(notice,sizeof notice,"%s",WIFEXITED(status)&&WEXITSTATUS(status)==0?"Connexion Wi-Fi établie.":"Connexion impossible. Réessayez ou choisissez Passer.");network_mode=0;}
   network_refresh();dirty=1;
  }}
  if(network_status_job>0){int status;pid_t result=waitpid(network_status_job,&status,WNOHANG);if(result==network_status_job){network_status_job=-1;FILE *f=fopen("/run/ruxen-setup-network-status","r");if(f){size_t n=fread(network_text,1,sizeof network_text-1,f);network_text[n]=0;fclose(f);}dirty=1;}}
  if(bench_now()>=next_scan){if(scan_inputs())dirty=1;next_scan=bench_now()+.2;}
  if(bench_now()>=next_disk_scan){if(screen_no==2&&disks_read())dirty=1;if(screen_no==10)dirty=1;next_disk_scan=bench_now()+1;}
  int waiting=keyboard_count()==0;if(waiting!=waiting_keyboard){waiting_keyboard=waiting;dirty=1;}
  if(done){exit_screen=1;dirty=1;}
 }
 for(int i=0;i<ninput;i++)close(inputfds[i].fd);
 if(serial_fd>=0)close(serial_fd);unlink(fifo_path);
 free(rgb);free(packed);munmap(map,mapsize);close(fd);return unlock_mode&&!unlock_ok?1:0;
#else
 fprintf(stderr,"setup: framebuffer Linux requis (utiliser --ppm)\n");return 0;
#endif
}
