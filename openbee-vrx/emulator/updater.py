"""Port of the SpeedyBee updater's hex reader: checks it would write exactly our image."""
import sys
L=open(sys.argv[1]).read().split();img=open(sys.argv[2],'rb').read()
parts=[];text='';num3=0
for i,l in enumerate(L):
    t=l[7:9]
    if t=='04':
        n=(int(l[9:13],16)<<16)+int(L[i+1][3:7],16)
        n6=(int(text,16) if text else 0)+num3-16
        if n-n6>16 or num3%16 or num3==2048: text='%08X'%n;parts.append([n,bytearray(b'\xff'*2048)]);num3=0
        continue
    if t=='01' or i+1==len(L):break
    if t!='00':continue
    b=bytes.fromhex(l[9:-2]);assert len(b)==int(l[1:3],16)
    if num3==2048:parts.append([parts[-1][0]+2048,bytearray(b'\xff'*2048)]);num3=0
    parts[-1][1][num3:num3+len(b)]=b;num3+=len(b)
f=b''.join(bytes(p[1]) for p in parts)
print('first address',hex(parts[0][0]),'blocks',len(parts),'matches image:',f[:len(img)]==img and set(f[len(img):])<={255})
