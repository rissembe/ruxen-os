#include <assert.h>
#include "geo.h"
int main(void){for(int z=2;z<=19;z++)for(int lat=-80;lat<=80;lat+=10){assert(fabs(latitude(py(lat,z),z)-lat)<1e-8);assert(fabs(longitude(px(2.35,z),z)-2.35)<1e-8);}double a,b;assert(coord("geo:48.85,2.35",&a,&b));assert(!coord("nan,2",&a,&b));assert(!coord("91,0",&a,&b));assert(!coord("12,",&a,&b));assert(!coord("12,2xyz",&a,&b));char s[80];dms(12.9999999,s,sizeof s);assert(!strcmp(s,"13° 00′ 00″"));assert(distance(0,0,0,0)==0);assert(fabs(distance(0,0,0,1)-111194.9266)<1);puts("Conversions, DMS, coordonnées et distance : OK");return 0;}
