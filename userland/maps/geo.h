#ifndef CARTES_GEO_H
#define CARTES_GEO_H
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define PI 3.14159265358979323846
static double borne(double x,double a,double b){return fmin(b,fmax(a,x));}
static double monde(int z){return 256.0*(1<<z);}
static double px(double lon,int z){return (lon+180)/360*monde(z);}
static double py(double lat,int z){double r=borne(lat,-85.05112878,85.05112878)*PI/180;return (1-asinh(tan(r))/PI)/2*monde(z);}
static double longitude(double x,int z){return x/monde(z)*360-180;}
static double latitude(double y,int z){return atan(sinh(PI*(1-2*y/monde(z))))*180/PI;}
static double distance(double a,double b,double c,double d){double r=PI/180,h=pow(sin((c-a)*r/2),2)+cos(a*r)*cos(c*r)*pow(sin((d-b)*r/2),2);return 12742000*asin(sqrt(borne(h,0,1)));}
static void dms(double v,char *s,size_t n){double t=round(fabs(v)*3600);snprintf(s,n,"%s%d° %02d′ %02d″",v<0?"−":"",(int)(t/3600),(int)(fmod(t,3600)/60),(int)fmod(t,60));}
static int coord(const char *s,double *a,double *b){char *e; if(!strncmp(s,"geo:",4))s+=4;*a=strtod(s,&e);if(e==s||*e!=',')return 0;s=e+1;*b=strtod(s,&e);return e!=s&&(!*e||*e==';'||*e=='?')&&isfinite(*a)&&isfinite(*b)&&fabs(*a)<=90&&fabs(*b)<=180;}
#endif
