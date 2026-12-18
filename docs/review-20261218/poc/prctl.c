#include <stdio.h>
#include <string.h>
#include <errno.h>
#include <sys/prctl.h>
int main(){ char b[17]="unset"; errno=0; int r=prctl(PR_SET_NAME,"hello"); int e=errno; errno=0; int q=prctl(PR_GET_NAME,b); printf("prctl set=%d(%s) get=%d(%s) name=%.16s %s\n",r,strerror(e),q,strerror(errno),b,(!r&&!q&&!strcmp(b,"hello"))?"OK":"BUG"); return 0; }
