#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <signal.h>
#include <setjmp.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <sys/syscall.h>
#define PG 65536
static sigjmp_buf jb; static volatile int sg;
static void h(int s){ sg=s; siglongjmp(jb,1); }
int main(int c,char**v){ setvbuf(stdout,0,_IONBF,0); const char*t=v[1];
 if(!strcmp(t,"refault")){ /* 同一地址反复缺页，全部合法 */
  volatile char*p=mmap(0,PG,3,MAP_PRIVATE|MAP_ANONYMOUS,-1,0); signal(SIGSEGV,h);
  volatile int i=0; if(sigsetjmp(jb,1)){ printf("refault: 第 %d 次合法写入收到信号 %d BUG\n",i+1,sg); return 1; }
  for(i=0;i<20;i++){ p[8]=i; madvise((void*)p,PG,MADV_DONTNEED); } printf("refault: 20 次 OK\n"); return 0; }
 if(!strcmp(t,"reread")){ /* 只读触发，同一地址同一类缺页，全部合法 */
  volatile char*p=mmap(0,PG,3,MAP_PRIVATE|MAP_ANONYMOUS,-1,0); signal(SIGSEGV,h);
  static volatile int i; if(sigsetjmp(jb,1)){ printf("reread: 第 %d 次合法读取收到信号 %d BUG\n",i+1,sg); return 1; }
  for(i=0;i<20;i++){ (void)p[8]; madvise((void*)p,PG,MADV_DONTNEED); } printf("reread: 20 次 OK\n"); return 0; }
 if(!strcmp(t,"sigbus")){ int f=open("/tmp/x",O_RDWR|O_CREAT|O_TRUNC,0600); if(ftruncate(f,PG))perror("ftruncate"); volatile char*p=mmap(0,2*PG,PROT_READ,MAP_SHARED,f,0); if(p==MAP_FAILED){perror("mmap");return 2;}
  signal(SIGSEGV,h); signal(SIGBUS,h); if(!sigsetjmp(jb,1)){ (void)p[0]; (void)p[PG+8]; }
  printf("sigbus: 收到信号 %d (期望 SIGBUS=%d) %s\n",sg,SIGBUS,sg==SIGBUS?"OK":"BUG"); return 0; }
 if(!strcmp(t,"fork2")){ volatile char*p=mmap(0,PG,3,MAP_PRIVATE|MAP_ANONYMOUS,-1,0); p[0]=1; int q[2],r[2]; if(pipe(q)||pipe(r))return 2;
  mprotect((void*)p,PG,PROT_READ); pid_t a=fork(); if(!a){ char b; (void)p[0]; write(r[1],"r",1); read(q[0],&b,1); printf("fork2: 子进程1 读到 %d (期望 1) %s\n",p[0],p[0]==1?"OK":"BUG"); _exit(0); }
  char b; read(r[0],&b,1); mprotect((void*)p,PG,3); pid_t d=fork(); if(!d)_exit(0); waitpid(d,0,0); p[0]=77; write(q[1],"g",1); waitpid(a,0,0); return 0; }
 if(!strncmp(t,"futex",5)){ /* futexrw=可写对照 futexro=只读页 futexcx=LOCK_PI 走 cmpxchg 于只读页 */
  int*u=mmap(0,PG,3,MAP_PRIVATE|MAP_ANONYMOUS,-1,0); u[0]=0; if(strcmp(t,"futexrw"))mprotect(u,PG,PROT_READ); static int w; errno=0; long r;
  if(!strcmp(t,"futexcx")) r=syscall(SYS_futex,u,6|128,0,(void*)0,(void*)0,0); else r=syscall(SYS_futex,&w,5|128,1,(void*)1,u,(0<<28)|(0<<24)|(1<<12)|0);
  printf("%s: 返回 %ld errno=%d 页值=%d\n",t,r,errno,u[0]); return 0; }
 return 9; }
