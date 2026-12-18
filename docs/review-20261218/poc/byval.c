#include <stdio.h>
struct S{long a[9];};
__attribute__((noinline)) long f(struct S s){ s.a[0]=99; __asm__ volatile("": :"r"(&s):"memory"); return s.a[0]+s.a[8]; }
int main(){ volatile struct S x; for(int i=0;i<9;i++)x.a[i]=i+1; struct S y=*(struct S*)&x; long r=f(y); __asm__ volatile("":::"memory"); printf("byval r=%ld y.a[0]=%ld 期望1 %s\n",r,y.a[0],y.a[0]==1?"OK":"BUG"); return y.a[0]!=1; }
