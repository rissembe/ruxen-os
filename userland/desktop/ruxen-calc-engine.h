#ifndef RUXEN_CALC_ENGINE_H
#define RUXEN_CALC_ENGINE_H
#include <ctype.h>
#include <math.h>
#include <string.h>
#include <stdlib.h>
#ifndef RX_CALC_STRTOD
#define RX_CALC_STRTOD strtod
#endif
typedef struct { const char *p; const char *error; } RxCalc;
static void rx_skip(RxCalc *c){while(isspace((unsigned char)*c->p))c->p++;}
static double rx_expr(RxCalc *c);
static double rx_primary(RxCalc *c){rx_skip(c); if(*c->p=='('){c->p++;double v=rx_expr(c);rx_skip(c);if(*c->p!=')')c->error="Parenthèse fermante attendue";else c->p++;return v;} if(isalpha((unsigned char)*c->p)){char name[16];int n=0;while(isalpha((unsigned char)*c->p)&&n<15)name[n++]=*c->p++;name[n]=0;if(!strcmp(name,"pi"))return acos(-1);if(!strcmp(name,"e"))return exp(1);double x=rx_primary(c);if(!strcmp(name,"sin"))return sin(x);if(!strcmp(name,"cos"))return cos(x);if(!strcmp(name,"tan"))return tan(x);if(!strcmp(name,"ln")){if(x<=0)c->error="Domaine du logarithme";return log(x);}if(!strcmp(name,"log")){if(x<=0)c->error="Domaine du logarithme";return log10(x);}if(!strcmp(name,"sqrt")||!strcmp(name,"racine")){if(x<0)c->error="Racine négative";return sqrt(x);}c->error="Fonction inconnue";return 0;}char *end;double v=RX_CALC_STRTOD(c->p,&end);if(end==c->p){c->error="Nombre attendu";return 0;}c->p=end;return v;}
static double rx_unary(RxCalc *c){rx_skip(c);if(*c->p=='+'){c->p++;return rx_unary(c);}if(*c->p=='-'){c->p++;return -rx_unary(c);}return rx_primary(c);}
static double rx_power(RxCalc *c){double a=rx_unary(c);rx_skip(c);if(*c->p=='^'){c->p++;a=pow(a,rx_power(c));}return a;}
static double rx_term(RxCalc *c){double a=rx_power(c);for(;;){rx_skip(c);char op=*c->p;if(op!='*'&&op!='/')break;c->p++;double b=rx_power(c);if(op=='/'&&b==0)c->error="Division par zéro";else a=op=='*'?a*b:a/b;}return a;}
static double rx_expr(RxCalc *c){double a=rx_term(c);for(;;){rx_skip(c);char op=*c->p;if(op!='+'&&op!='-')break;c->p++;double b=rx_term(c);a=op=='+'?a+b:a-b;}return a;}
static int rx_calc_eval(const char *expression,double *out,const char **error){RxCalc c={expression,NULL};double v=rx_expr(&c);rx_skip(&c);if(!c.error&&*c.p)c.error="Caractère inattendu";if(!c.error&&!isfinite(v))c.error="Résultat non défini";if(error)*error=c.error;if(c.error)return 0;if(out)*out=v;return 1;}
#endif
