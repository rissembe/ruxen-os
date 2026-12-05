#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/utsname.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
static void quote(FILE *f,const char *s){fputc('"',f);for(;*s;s++){unsigned char c=*s;if(c=='"'||c=='\\')fprintf(f,"\\%c",c);else if(c<32)fprintf(f,"\\u%04x",c);else fputc(c,f);}fputc('"',f);}
static void field_file(FILE *f,const char *key,const char *path){char data[4097]={0};FILE *in=fopen(path,"r");if(in){if(fseek(in,0,SEEK_END)==0){long size=ftell(in);if(size>4096)fseek(in,-4096,SEEK_END);else rewind(in);}size_t n=fread(data,1,4096,in);data[n]=0;fclose(in);}fprintf(f,",\"%s\":",key);quote(f,data);}
int main(int argc,char **argv){if(argc<2){fprintf(stderr,"Usage: ruxen-run PROGRAMME [ARGUMENT...]\n");return 2;}char errpath[]="/tmp/ruxen-run-stderr-XXXXXX";int errfd=mkstemp(errpath);pid_t pid=fork();if(pid<0)return 125;if(pid==0){if(errfd>=0)dup2(errfd,2);if(errfd>=0)close(errfd);execvp(argv[1],argv+1);perror(argv[1]);_exit(errno==ENOENT?127:126);}if(errfd>=0)close(errfd);int status;if(waitpid(pid,&status,0)<0)return 125;int code=WIFEXITED(status)?WEXITSTATUS(status):128+WTERMSIG(status);if(code){char path[256];snprintf(path,sizeof path,"/data/log/crash/%ld-%ld.json",(long)time(NULL),(long)pid);int fd=open(path,O_WRONLY|O_CREAT|O_EXCL,0600);if(fd>=0){FILE *f=fdopen(fd,"w");struct utsname u;uname(&u);fprintf(f,"{\"application\":");quote(f,argv[1]);fprintf(f,",\"exit_code\":%d,\"signal\":%d,\"timestamp\":%ld,\"pid\":%ld,\"kernel\":",code,WIFSIGNALED(status)?WTERMSIG(status):0,(long)time(NULL),(long)pid);quote(f,u.release);field_file(f,"os","/etc/os-release");field_file(f,"memory","/proc/meminfo");field_file(f,"stderr",errpath);field_file(f,"errors_log","/data/log/errors.log");field_file(f,"crash_log","/data/log/crash.log");fputs("}\n",f);fclose(f);pid_t n=fork();if(n==0){execl("/usr/bin/ruxen-diagnostic","ruxen-diagnostic",path,(char*)NULL);_exit(127);}}}unlink(errpath);return code;}
