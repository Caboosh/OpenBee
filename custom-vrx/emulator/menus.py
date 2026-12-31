import sys,os,time
exec(open(os.path.join(os.path.dirname(os.path.abspath(__file__)),'emu.py')).read())
from PIL import Image
e=Emu(sys.argv[1]);u=e.uc;e.rs=tuple(map(int,sys.argv[5].split("-"))) if len(sys.argv)>5 else e.rs;keys=[int(x) for x in sys.argv[2].split(',')] if sys.argv[2] else [];out=sys.argv[3];shots=[]
e.run(1,True);t=time.time()
cells=[0]*512;reg7=[0]*64
ptr=[0]
def grid(ws):
    for w in ws:
        if len(w)==2:
            v=int(w,16)
            if v==255:reg7[4]&=~1
            else:cells[ptr[0]]=v;ptr[0]=(ptr[0]+1)&511
            continue
        r,v=int(w[:2],16),int(w[2:4],16)
        if r<64:reg7[r]=v
        if r==4 and v&1:ptr[0]=(reg7[5]&1)<<8|reg7[6]
        if r==7:
            i=(reg7[5]&1)<<8|reg7[6]
            if reg7[5]&2:pass
            else:cells[i]=v
        if r==4 and v&4 or r==0 and v&2:cells[:]=[0]*512
D={0:' ',0x0a:'0',**{i:str(i) for i in range(1,10)},**{0x0b+i:chr(65+i) for i in range(26)},**{0x25+i:chr(97+i) for i in range(26)}}
def pg():
    for r in range(16):
        t=cells[r*30:r*30+30]
        if any(t):print('   %2d|'%r+''.join(D.get(c,'<%02x>'%c) for c in t)+'|')
def step(k=1):
    for _ in range(k):
        e.run(150000);x=int.from_bytes(u.mem_read(0x20000100,4),'little');u.mem_write(0x20000100,(x+60).to_bytes(4,'little'));u.mem_write(0x200000ca,b'\1')
while len(e.frames)<1:step()
step(8);shots.append(bytes(e.pages));print('boot osd',len(e.osd),e.osd[:40])
m=struct.unpack('<48I',u.mem_read(0x20000434,0xc0))
for i in range(12):
    try:print(' menu',i,bytes(u.mem_read(m[i*4],20)).split(b'\0')[0] if m[i*4]>0x8000000 else m[i*4],[hex(x) for x in m[i*4+1:i*4+4]])
    except Exception as x:print(i,x)
for k in keys:
    n=len(e.osd);u.mem_write(0x2000084a,bytes([k]));step(int(sys.argv[4]));shots.append(bytes(e.pages));w=e.osd[n:];grid(w);print('key',k,'osd writes',len(w),'ctl',[x for x in w if len(x)!=2 and x[:2] not in('05','06','07')][:50]);pg()
print('secs',round(time.time()-t),'flash',sorted(set(map(hex,e.flashw))))
W=Image.new('L',(10+4*394,10+(len(shots)+3)//4*202),90)
for i,f in enumerate(shots):
    im=Image.new('L',(128,64));im.putdata([255*(f[y//8*128+x]>>(y%8)&1) for y in range(64) for x in range(128)]);W.paste(im.resize((384,192),0),(10+i%4*394,10+i//4*202))
W.save(out)
