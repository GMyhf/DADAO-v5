#include <stdio.h>
struct S{long a[9];};
struct S g={{1,2,3,4,5,6,7,8,9}};
__attribute__((noinline)) void esc(void*p){ __asm__ volatile(""::"r"(p):"memory"); }
__attribute__((noinline)) void f(struct S s){ s.a[0]=99; esc(&s); }
__attribute__((noinline)) long rd(volatile struct S*p){ return p->a[0]; }
int main(){ struct S y=g; esc(&y); f(y); esc(&y); long l=rd(&y); f(g); esc(&g); long m=rd(&g); printf("局部=%ld 全局=%ld 期望1,1 %s\n",l,m,(l==1&&m==1)?"OK":"BUG"); return 0; }
