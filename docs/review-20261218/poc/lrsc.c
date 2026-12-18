#include <stdio.h>
#include <pthread.h>
static volatile unsigned long w=1; static volatile int ph; static unsigned long st=9;
static void*B(void*x){ while(ph!=1) {} w=2; __sync_synchronize(); ph=2; return 0; }
int main(){ pthread_t t; pthread_create(&t,0,B,0); for(volatile int i=0;i<20000;i++);
 register volatile unsigned long *p __asm__("rb18")=&w; register unsigned long o __asm__("rd16"); register unsigned long n __asm__("rd18")=3; register unsigned long s __asm__("rd17");
 __asm__ volatile("lr.o.nn\t%0, [%1]":"=r"(o):"r"(p):"memory"); ph=1; while(ph!=2);
 __asm__ volatile("sc.o.nn\t%0, %1, [%2]":"=r"(s):"r"(n),"r"(p):"memory"); st=s; pthread_join(t,0);
 printf("lrsc old=%lu sc=%lu(期望非0) w=%lu(期望2) %s\n",o,st,w,(st&&w==2)?"OK":"BUG"); return 0; }
