import sys,os,time
exec(open(os.path.join(os.path.dirname(os.path.abspath(__file__)),'emu.py')).read())
from PIL import Image
t0=time.time();shots=[]
def go(e,ms):
    x=e.ms()+ms
    while e.ms()<x:e.run(4000)
def tap(e,v,after=130):e.adc=v;go(e,40);e.adc=0xc30;go(e,after)
U,D,L,R,P=0x53d,0x6ef,0x802,0x8fc,0x39c   # readings seen in Cameron's video
mhz=lambda v:((v>>7)*32+(v&127))*2+479
e=Emu(sys.argv[1],0xc30);e.run(1,True);go(e,500)
stock=struct.unpack('<48H',open(sys.argv[2],'rb').read()[0x801055c-0x8005000:][:96])
print('boot tuner',e.tuner,'== stock',e.tuner==[(25,1,1,10757)],'overlay',e.osd,'mute',e.odr[0x40010c00]>>2&1)
go(e,500);print('mute after settle',e.odr[0x40010c00]>>2&1,'asked',e.asked,'lost bytes',e.lost);shots.append(e.frames[-1])
ok=0
for b in range(6):
    for c in range(8):
        f=e.tuner[-1];want=stock[b*8+c];N=(want-479)//2
        ok+=f==(25,1,1,N//32<<7|N%32)
        if (b,c)==(4,6):shots.append(e.frames[-1])
        tap(e,U)
    tap(e,R)
print('channels sending the right tuner word:',ok,'of 48; tuner writes',len(e.tuner),'expected',1+48+6)
e2=mhz(e.tuner[-1][3]);tap(e,L);tap(e,D);print('wrap left+down ->',mhz(e.tuner[-1][3]),'expected L8',stock[47])
[tap(e,x) for x in(P,D,D,D,P)];go(e,600);print("audio off mute",e.odr[0x40010c00]>>2&1);shots.append(e.frames[-1]);tap(e,P);go(e,600);print('audio on mute',e.odr[0x40010c00]>>2&1)
e.reply='';go(e,1500);shots.append(e.frames[-1])
print('lost bytes',e.lost,'asked',e.asked,'usb',e.usb,'flash writes',len(e.flashw),'resets',e.reg.get(0xe000ed0c,0),'secs',round(time.time()-t0))
s=Emu(sys.argv[1],0xc30);s.uc.mem_write(0x08019000,bytes([0xa5,6,4]));s.run(1,True);go(s,400);print('saved R7 starts on',mhz(s.tuner[0][3]))
W=Image.new('L',(798,414),90)
for i,f in enumerate(shots[:4]):
    m=Image.new('L',(128,64));m.putdata([255*(f[y//8*128+x]>>(y%8)&1) for y in range(64) for x in range(128)]);W.paste(m.resize((384,192),0),(10+i%2*394,10+i//2*202))
W.save('/tmp/t2.png')
