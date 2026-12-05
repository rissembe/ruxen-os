/* PNG RGB, filtre nul et DEFLATE stocké : aucune dépendance nouvelle.
 * Ce mode hors framebuffer sert au backend pour le profil installé. */
static uint32_t avatar_crc(const unsigned char *p,size_t n){uint32_t c=0xffffffffu;for(size_t i=0;i<n;i++){c^=p[i];for(int j=0;j<8;j++)c=(c>>1)^(0xedb88320u& (0u-(c&1)));}return ~c;}
static void avatar_u32(unsigned char *p,uint32_t v){p[0]=(unsigned char)(v>>24);p[1]=(unsigned char)(v>>16);p[2]=(unsigned char)(v>>8);p[3]=(unsigned char)v;}
static int avatar_chunk(FILE *f,const char *type,const unsigned char *data,size_t n){
 unsigned char *b=malloc(n+12);if(!b)return 0;avatar_u32(b,(uint32_t)n);memcpy(b+4,type,4);if(n)memcpy(b+8,data,n);avatar_u32(b+8+n,avatar_crc(b+4,n+4));int ok=fwrite(b,1,n+12,f)==n+12;free(b);return ok;
}
static int avatar_png(const char *path,int color,const char *text){
 if(color<0||color>3||strlen(text)>63)return 2;
 W=H=256;rgb=malloc(256*256*3);if(!rgb)return 1;gfx_unclip();
 box(0,0,256,256,0,avatar_colors[color],1);
 char letters[16]={0};size_t n=0;const char *p=text;
 for(int i=0;i<2&&*p;i++){const char *start=p;unsigned c=cp(&p);size_t bytes=(size_t)(p-start);if(n+bytes>=sizeof letters)break;memcpy(letters+n,start,bytes);if(c>='a'&&c<='z')letters[n]=(char)(c-32);n+=bytes;}
 if(!n)strcpy(letters,"R");label(letters,(256-label_width(letters,90))/2,69,90,pale);
 size_t rawlen=256*(1+256*3),blocks=(rawlen+65534)/65535,zlen=2+rawlen+5*blocks+4;
 unsigned char *raw=malloc(rawlen),*z=malloc(zlen);if(!raw||!z){free(raw);free(z);free(rgb);rgb=NULL;return 1;}
 for(int y=0;y<256;y++){raw[y*769]=0;memcpy(raw+y*769+1,rgb+y*768,768);}free(rgb);rgb=NULL;
 z[0]=0x78;z[1]=0x01;size_t off=2,pos=0;while(pos<rawlen){size_t len=rawlen-pos;if(len>65535)len=65535;unsigned inv=(unsigned)len^65535u;z[off++]=(pos+len==rawlen);z[off++]=(unsigned char)len;z[off++]=(unsigned char)(len>>8);z[off++]=(unsigned char)inv;z[off++]=(unsigned char)(inv>>8);memcpy(z+off,raw+pos,len);off+=len;pos+=len;}
 uint32_t a=1,b=0;for(size_t i=0;i<rawlen;i++){a=(a+raw[i])%65521;b=(b+a)%65521;}avatar_u32(z+off,(b<<16)|a);free(raw);
 FILE *f=fopen(path,"wb");if(!f){free(z);return 1;}unsigned char ihdr[13]={0};avatar_u32(ihdr,256);avatar_u32(ihdr+4,256);ihdr[8]=8;ihdr[9]=2;
 int ok=fwrite("\211PNG\r\n\032\n",1,8,f)==8&&avatar_chunk(f,"IHDR",ihdr,13)&&avatar_chunk(f,"IDAT",z,zlen)&&avatar_chunk(f,"IEND",NULL,0);free(z);if(fclose(f))ok=0;return ok?0:1;
}
