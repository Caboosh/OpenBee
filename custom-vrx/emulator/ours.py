import sys,os,time
exec(open(os.path.join(os.path.dirname(os.path.abspath(__file__)),'emu.py')).read())
e=Emu(sys.argv[1]);e.run(1,True);out=sys.argv[2]
def frames(n):
    k=len(e.frames)+n;t=time.time()
    while len(e.frames)<k:
        e.run(100000)
        if time.time()-t>40:raise SystemExit('TIMEOUT pc=%x'%e.uc.reg_read(UC_ARM_REG_PC))
    return e.frames[-1]
imgs=[]
def dot(f):  # centre of the 5x5 block inside the frame
    P=[(x,y) for y in range(16,63) for x in range(76,127) if f[y//8*128+x]>>(y%8)&1];return (min(p[0] for p in P)+2,min(p[1] for p in P)+2,len(P))
frames(2);a=e.n;frames(4);print('instructions per frame',(e.n-a)//4,'-> about %.0f ms'%((e.n-a)/4*1.5/8000))
base=frames(1);imgs.append(('idle',base));print('idle dot',dot(base),'beeps',e.beeps)
for name,v in(('RIGHT',0x8d0),('LEFT',0x7d0),('UP',0x510),('DOWN',0x6d0),('PRESS',0x300)):
    p0=dot(frames(1));b0=e.beeps;e.adc=v;f=frames(8);imgs.append((name,f));e.adc=0xfff;g=frames(4);print(name,p0,'->',dot(g),'edges',e.beeps-b0,'beeper left',e.odr[0x40010c00]&1)
b0=e.beeps;c=0
for j in range(4):   # taps of about 45 ms at different moments
    n=e.n+int((90+j*23)*8000/1.5)
    while e.n<n:e.run(20000)
    e.adc=0x300;n=e.n+int(45*8000/1.5)
    while e.n<n:e.run(20000)
    e.adc=0xfff
frames(3);print('4 quick taps seen as',(e.beeps-b0)//120)
for v in(0x8d0,0x7d0,0x510,0x6d0): e.adc=v;f=frames(35);print('hold to edge',hex(v),dot(f));imgs.append(('edge',f))
print('usb',e.usb,'flash writes',len(e.flashw),'display on',e.on,'unknown i2c',e.unk)
print('init equals stock:',bytes(e.log[:27]).hex())
print('resets requested',e.reg.get(0xe000ed0c,0),'idle pins PA %x PB %x'%(e.odr[0x40010800],e.odr[0x40010c00]))
print({hex(k):hex(v) for k,v in e.reg.items() if k in(0x40010800,0x40010804,0x40010c00,0x40010c04,0x40010030)})
from PIL import Image
W=Image.new('L',(128*3*3+40,64*3*2+30),90)
for i,(n,f) in enumerate(imgs[:6]):
    m=Image.new('L',(128,64));m.putdata([255*(f[y//8*128+x]>>(y%8)&1) for y in range(64) for x in range(128)])
    W.paste(m.resize((384,192),0),(10+i%3*394,10+i//3*202))
W.save(out)
