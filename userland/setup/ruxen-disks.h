#ifndef RUXEN_DISKS_H
#define RUXEN_DISKS_H
#ifdef __linux__
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>
#include <ctype.h>
#include <limits.h>
static int disk_name_ok(const char *n){
 if(strncmp(n,"vd",2)&&strncmp(n,"sd",2)&&strncmp(n,"nvme",4)&&strncmp(n,"mmcblk",6))return 0;
 if(!*n)return 0;for(const char *p=n;*p;p++)if(!isalnum((unsigned char)*p))return 0;
 return strlen(n)<48;
}
static int disk_devnum(const char *path,unsigned *major,unsigned *minor){FILE *f=fopen(path,"r");if(!f)return 0;int ok=fscanf(f,"%u:%u",major,minor)==2;fclose(f);return ok;}
static int disk_dev_mounted(unsigned major,unsigned minor){FILE *f=fopen("/proc/self/mountinfo","r");if(!f)return 1;char line[4096];int found=0;
 while(fgets(line,sizeof line,f)){unsigned a,b;if(sscanf(line,"%*u %*u %u:%u",&a,&b)==2&&a==major&&b==minor){found=1;break;}}
 fclose(f);return found;}
static int disk_has_holders(const char *base){char path[240];snprintf(path,sizeof path,"%s/holders",base);
 DIR *d=opendir(path);if(!d)return 1;struct dirent *e;int held=0;
 while((e=readdir(d)))if(strcmp(e->d_name,".")&&strcmp(e->d_name,"..")){held=1;break;}
 closedir(d);return held;}
static int disk_mounted(const char *name){char base[160],path[240];unsigned a,b;
 snprintf(base,sizeof base,"/sys/block/%s",name);snprintf(path,sizeof path,"%s/dev",base);
 if(!disk_devnum(path,&a,&b))return 1;if(disk_dev_mounted(a,b)||disk_has_holders(base))return 1;
 DIR *d=opendir(base);if(!d)return 1;struct dirent *e;int mounted=0;size_t len=strlen(name);
 while((e=readdir(d))){if(strncmp(e->d_name,name,len)||!e->d_name[len])continue;
  snprintf(path,sizeof path,"%s/%.80s/dev",base,e->d_name);
  if(disk_devnum(path,&a,&b)&&disk_dev_mounted(a,b)){mounted=1;break;}
  snprintf(path,sizeof path,"%s/%.80s",base,e->d_name);
  if(disk_has_holders(path)){mounted=1;break;}}
 closedir(d);return mounted;}
static inline void disk_attribute(const char *name,const char *attribute,char *out,size_t cap){char path[200];snprintf(path,sizeof path,"/sys/block/%.48s/device/%s",name,attribute);
 FILE *f=fopen(path,"r");out[0]=0;if(!f)return;if(fgets(out,(int)cap,f)){
  out[strcspn(out,"\r\n")]=0;for(char *p=out;*p;p++)if((unsigned char)*p<32||*p=='|')*p=' ';}
 fclose(f);}
static int disk_eligible(const char *name,unsigned long long *sectors){char path[160];if(!disk_name_ok(name)||disk_mounted(name))return 0;
 snprintf(path,sizeof path,"/sys/block/%s/ro",name);FILE *ro=fopen(path,"r");int readonly=1;
 if(!ro)return 0;int readable=fscanf(ro,"%d",&readonly)==1;fclose(ro);if(!readable||readonly)return 0;
 snprintf(path,sizeof path,"/sys/block/%s/size",name);FILE *f=fopen(path,"r");if(!f)return 0;
 int ok=fscanf(f,"%llu",sectors)==1;fclose(f);unsigned long long minimum=28315648ULL;FILE *minfile=fopen("/etc/ruxen/min-disk-sectors","r");if(minfile){unsigned long long value;if(fscanf(minfile,"%llu",&value)==1&&value>minimum)minimum=value;fclose(minfile);}
 return ok&&*sectors>=minimum; /* 13,5 Gio minimum : ESP + A/B + données */}
#endif
#endif
