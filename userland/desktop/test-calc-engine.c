#include "ruxen-calc-engine.h"
#include <assert.h>
#include <stdio.h>
static void ok(const char *s,double expected){double x;const char *e;assert(rx_calc_eval(s,&x,&e));assert(fabs(x-expected)<1e-9);}
static void bad(const char *s){double x;const char *e;assert(!rx_calc_eval(s,&x,&e));assert(e);}
int main(void){ok("2+3*4",14);ok("(2+3)*4",20);ok("2^3^2",512);ok("sin(pi/2)+ln(e)",2);ok("sqrt(9)+log(100)",5);ok("-3+5",2);bad("1/0");bad("sqrt(-1)");bad("2+(");bad("bogus(2)");puts("calculatrice: OK");}
