import sys,os,time
exec(open(os.path.join(os.path.dirname(os.path.abspath(__file__)),'emu.py')).read())
from PIL import Image
U,D,L,R,P,I=0x53d,0x6ef,0x802,0x8fc,0x39c,0xc30;t0=time.time();shots=[]
def go(e,ms):
    x=e.ms()+ms
    while e.ms()<x:e.run(4000)
def tap(e,v,hold=60,after=250):e.adc=v;go(e,hold);e.adc=I;go(e,after)
tuned=lambda e:(lambda v:((v>>7)*32+(v&127))*2+479)(e.tuner[-1][3])
tb=struct.unpack('<48H',open(sys.argv[2],'rb').read()[0x801055c-0x8005000:][:96])
def start(air):
    e=Emu(sys.argv[1],I);e.air=air;e.run(1,True);go(e,900);return e
which=sys.argv[3]
if which=='ui':
    e=start([(5880,98),(5658,45)]);m0=e.beeps
    tap(e,P,800);n=len(e.tuner);a=e.ms();print('hold opens scanner, muted',e.odr[0x40010c00]>>2&1)
    go(e,1200);shots.append(e.frames[-1])
    while len(e.tuner)<n+63:go(e,50)
    print('one sweep: %.1f s'%((e.ms()-a)/1000),'answers taken at least %.0f ms after tuning'%min(e.fresh),'lost',e.lost);go(e,200);shots.append(e.frames[-1])
    tap(e,R);tap(e,R);shots.append(e.frames[-1]);tap(e,U);tap(e,P,60,900);print('press tunes to',tuned(e),'(want 5880, tuner grid 5879) muted',e.odr[0x40010c00]>>2&1);shots.append(e.frames[-1])
    go(e,100)
    tap(e,P,800);go(e,500);tap(e,P,800,300);print('hold again cancels, back on',tuned(e))
    e.air=[];tap(e,P,800);go(e,4000);shots.append(e.frames[-1]);tap(e,P);print('nothing on air: press keeps',tuned(e))
    e.reply='';tap(e,P,800);go(e,1500);tap(e,P,800,1500);shots.append(e.frames[-1]);print('no replies: still responds, on',tuned(e),'flash',len(e.flashw),'usb',e.usb,'resets',e.reg.get(0xe000ed0c,0))
    W=Image.new('L',(1192,414),90)
    for i,f in enumerate(shots[:6]):
        m=Image.new('L',(128,64));m.putdata([255*(f[y//8*128+x]>>(y%8)&1) for y in range(64) for x in range(128)]);W.paste(m.resize((384,192),0),(10+i%3*394,10+i//3*202))
    W.save('/tmp/s.png')
else:
    lo,hi,p,fl=map(int,which.split('-'));e=start([]);e.floor=fl;w=0;bad=[]
    for c in range(lo,hi):
        e.air=[(tb[c],p)];tap(e,P,760,50);n=len(e.tuner)
        while len(e.tuner)<n+63:go(e,40)
        go(e,150);tap(e,P,60,150);err=abs(tuned(e)-tb[c]);w=max(w,err)
        if err>6:bad.append((tb[c],tuned(e)))
    print(which,'worst miss',w,'MHz; more than 6 MHz off:',bad)
print('secs',round(time.time()-t0))
