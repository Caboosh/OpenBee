import sys
def norm(p):
    d=open(p,'rb').read();o=[]
    for i in range(0,len(d),65):
        r=d[i:i+65]
        if r[2]==0xA3:r=r[:5+(r[3]<<8|r[4])]
        o.append(r)
    return o
def fl(p,bin):
    f=open(p,'rb').read();b=open(bin,'rb').read();n=(len(b)+2047)//2048*2048;b=b.ljust(n,b'\xff')
    orig=bytes(i*7&255 for i in range(0x20000))
    return f[0x5000:0x5000+n]==b, f[:0x4c00]==orig[:0x4c00], f[0x5000+n:]==orig[0x5000+n:]
for a,b,x in zip(*[iter(sys.argv[1:])]*3):
    A,B=norm(a+'.log'),norm(b+'.log');print(a,'reports',len(A),len(B),'same as official:',A==B,'| flash = file, bootloader kept, rest kept:',fl(a+'.flash',x),'| flash same:',open(a+'.flash','rb').read()==open(b+'.flash','rb').read())
