#include <stdio.h>
__attribute__((noinline)) unsigned long opq(void*p){ unsigned long v; __asm__ volatile("":"=r"(v):"0"((unsigned long)p)); return v; }
__attribute__((noinline)) int g(int d){ _Alignas(64) char b[64]; b[0]=d; __asm__ volatile(""::"r"(b):"memory"); unsigned long m=opq(b)&63; int bad=m!=0; printf("align depth=%d mod64=%lu %s\n",d,m,bad?"BUG":"OK"); return bad|(d?g(d-1):0); }
int main(){ return g(4); }
