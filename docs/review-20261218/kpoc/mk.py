import sys
b=open(sys.argv[1],'rb').read(); prog=open(sys.argv[2],'rb').read()
i=b.rfind(b'TRAILER!!!')-110; assert b[i:i+6]==b'070701'
def ent(name,data,mode,ino):
    n=name.encode()+b'\0'
    h='070701'+''.join('%08x'%x for x in(ino,mode,0,0,1,0,len(data),0,0,0,0,len(n),0))
    o=h.encode()+n; o+=b'\0'*(-len(o)%4); return o+data+b'\0'*(-len(data)%4)
o=b[:i]+ent('kt',prog,0o100755,9999)+ent('TRAILER!!!',b'',0,0)
o+=b'\0'*(-len(o)%512); open(sys.argv[3],'wb').write(o)
