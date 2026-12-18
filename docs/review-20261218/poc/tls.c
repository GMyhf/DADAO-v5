#include <stdio.h>
__thread int a=0x1234; __thread _Alignas(64) char b[64]; 
int main(){ __asm__ volatile("":::"memory"); unsigned long m=(unsigned long)b; __asm__ volatile("":"+r"(m)); printf("tls a=%#x b%%64=%lu %s\n",a,m&63,(a==0x1234&&!(m&63))?"OK":"BUG"); return 0; }
