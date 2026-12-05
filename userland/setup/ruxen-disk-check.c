#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#ifdef __linux__
#include "ruxen-disks.h"
#endif
int main(int argc,char **argv){
#ifdef __linux__
 if(argc!=3||strcmp(argv[1],"--check")){fprintf(stderr,"usage: ruxen-disk-check --check NOM\n");return 2;}
 unsigned long long sectors=0;
 if(!disk_eligible(argv[2],&sectors)){fprintf(stderr,"disque non admissible (monté, live, absent ou <3 Gio): %s\n",argv[2]);return 1;}
 printf("%s %llu\n",argv[2],sectors);return 0;
#else
 (void)argc;(void)argv;fprintf(stderr,"contrôle Linux requis\n");return 2;
#endif
}
