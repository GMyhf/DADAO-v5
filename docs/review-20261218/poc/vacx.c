#include <stdio.h>
#include <stdarg.h>
__attribute__((noinline)) int f(int n,...){ va_list a; va_start(a,n); _Complex int c=va_arg(a,_Complex int); long t=va_arg(a,long); va_end(a); int ok=__real__ c==3&&__imag__ c==4&&t==77; printf("va complex int %d+%di tail=%ld %s\n",__real__ c,__imag__ c,t,ok?"OK":"BUG"); return !ok; }
__attribute__((noinline)) int g(int n,...){ va_list a; va_start(a,n); _Complex long c=va_arg(a,_Complex long); long t=va_arg(a,long); va_end(a); int ok=__real__ c==3&&__imag__ c==4&&t==77; printf("va complex long %ld+%ldi tail=%ld %s\n",__real__ c,__imag__ c,t,ok?"OK":"BUG"); return !ok; }
int main(){ _Complex int c; __real__ c=3; __imag__ c=4; _Complex long l; __real__ l=3; __imag__ l=4; return f(0,c,77L)|g(0,l,77L); }
