#include <stdio.h>
float rf(float,float); double rd(double,double);
int main(){ int a=(int)(rf(0.75f,1.f)*100),b=(int)(rd(3.,4.)*100),c=(int)(rd(5.5,2.)*100); printf("rem(0.75,1)*100=%d(期望-25) rem(3,4)*100=%d(期望-100) 对照rem(5.5,2)*100=%d(期望-50) %s\n",a,b,c,(a==-25&&b==-100&&c==-50)?"OK":"BUG"); return 0; }
