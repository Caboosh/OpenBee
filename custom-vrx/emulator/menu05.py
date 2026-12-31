import sys,os,time
exec(open(os.path.join(os.path.dirname(os.path.abspath(__file__)),'emu.py')).read())
from PIL import Image
U,D,L,R,P,I=0x53d,0x6ef,0x802,0x8fc,0x39c,0xc30;t0=time.time();shots=[]
class E(Emu):
    std=1;novid=False
    @property
    def video(s):
        if not s.tuner or not s.air or s.novid:return 0
        v=s.tuner[-1][3];f=((v>>7)*32+(v&127))*2+479
        return s.std if any(abs(f-g)<8 for g,p in s.air) else 0
def go(e,ms):
    x=e.ms()+ms
    while e.ms()<x:e.run(4000)
def tap(e,v,hold=60,after=400):e.adc=v;go(e,hold);e.adc=I;go(e,after)
tuned=lambda e:(lambda v:((v>>7)*32+(v&127))*2+479)(e.tuner[-1][3])
def start(std=1,air=[(5880,98)],saved=(6,4)):
    e=E(sys.argv[1],I);e.std=std;e.air=air;e.strict=True;e.uc.mem_write(0x08019000,bytes([0xa5,*saved]));e.uc.mem_write(0x08000000,b'BOOT'*0x1400);e.run(1,True);go(e,800);return e
def show(e,t):
    g=e.goggles();print('--',t,'| overlay mode %02x'%e.vm0,'tuned',tuned(e));[print('   |'+x+'|') for x in g if x.strip()];shots.append(e.frames[-1])
def ok(c,t):print('PASS' if c else 'FAIL',t)
def fine(e):
    ok(all(0x08018000<=a<0x08019000 for a in e.flashw+e.erased) and bytes(e.uc.mem_read(0x08000000,0x5000))==b'BOOT'*0x1400,'flash writes only in our gap');ok(e.lost==0 and not e.usb and not e.reg.get(0xe000ed0c),'no lost serial bytes, USB use or crashes: lost %d'%e.lost)
w=sys.argv[2]
if w=='menu':
    e=start();ok(e.vm0==0x20,'starts with video only');go(e,2500);ok(len(e.oreads)==1 and e.vm0==0x20,'picture standard read once');n=len(e.tuner)
    tap(e,P);show(e,'menu');ok(e.vm0==0x38,'menu is on the grey page with a picture present')
    tap(e,D);tap(e,D);tap(e,P);show(e,'channel lock on');tap(e,D);tap(e,P);show(e,'audio off');go(e,2200);show(e,'saved');ok(e.odr[0x40010c00]>>2&1==1,'muted')
    tap(e,P);tap(e,D);tap(e,P);show(e,'over the picture');ok(e.vm0==0x68,'live PAL');tap(e,P);ok(e.vm0==0x20,'goggle text off gives video only');tap(e,P);ok(e.vm0==0x38,'grey again');tap(e,P)
    tap(e,D);tap(e,P);show(e,'exit');ok(e.vm0==0x20 and len(e.tuner)==n,'exit: video only, tuner never touched')
    tap(e,U);show(e,'locked home');ok(len(e.tuner)==n,'lock stops channel change');tap(e,P,1500);ok(len(e.tuner)==n,'lock stops scan');ok(e.vm0==0x20,'goggles still show video');tap(e,P);show(e,'press while locked');ok(e.vm0==0x20,'lock stops menu')
    go(e,2500);k=M=bytes(e.uc.mem_read(0x08018000,0x1000));fine(e)
    e=start();e.uc.mem_write(0x08018000,M);e.run(1,True);go(e,900);tap(e,U);ok(tuned(e)==5879,'lock remembered after restart');go(e,2500)
    n=len(e.tuner);tap(e,P,3300);show(e,'unlocked');ok(e.vm0==0x20 and len(e.tuner)==n,'unlocking opens nothing');go(e,2500);tap(e,P);tap(e,U);tap(e,U);show(e,'after restart');ok(e.vm0==0x68,'video setting remembered');go(e,21000);ok(e.vm0==0x20,'menu closes after 20 s')
elif w=='chan':
    e=start(2);go(e,2500);[tap(e,x) for x in(P,U,U,P,P,P,P,P,P,P,D,P)];ok(e.vm0==0x20,'video setting on, menu closed');go(e,2500);tap(e,U,60,500);show(e,'to R8, no picture there');ok(e.vm0==0x38,'blank page');go(e,2300);show(e,'SAVED');go(e,2500);ok(e.vm0==0x20,'page closes')
    tap(e,D,60,1000);show(e,'back to R7');ok(e.vm0==0x38,'blank page just after tuning');go(e,6000);ok(e.vm0==0x20,'closed');tap(e,P);show(e,'menu over NTSC');ok(e.vm0==0x28,'live NTSC')
    e.air=[(5300,1)];go(e,2500);show(e,'picture lost while menu open');ok(e.vm0==0x38,'falls back to blank page');e.air=[(5880,98)];go(e,1500);ok(e.vm0==0x38,'no jumping back');fine(e)
    e.reply='';go(e,1500);show(e,'second controller silent');tap(e,P,800);ok(e.vm0==0x20,'hold closes menu')
elif w=='scan':
    e=start();go(e,2500);tap(e,P);tap(e,P);ok(e.vm0==0x38,'scan page');go(e,5000);show(e,'scan');n=e.beeps;tap(e,P,60,600);show(e,'picked');ok(tuned(e)==5879,'tuned to pick')
    go(e,6000);ok(e.vm0==0x20,'closed');tap(e,P);tap(e,D);tap(e,P);b=e.beeps;go(e,3000);show(e,'finder');ok(e.vm0==0x38,'finder on grey');print('beeps in 3 s, strong',(e.beeps-b)//120);e.air=[(5880,30)];go(e,500);b=e.beeps;go(e,3000);print('beeps in 3 s, weak',(e.beeps-b)//120);e.air=[(5300,1)];go(e,500);b=e.beeps;go(e,2000);print('beeps, none',(e.beeps-b)//120)
    tap(e,P);show(e,'back to menu');fine(e)
    e=start(1);e.novid=True;go(e,14000);ok(len(e.oreads)==3 and e.vm0==0x20,'signal without picture: 3 tries, then stops (%d)'%len(e.oreads));tap(e,P);ok(e.vm0==0x38,'blank page')
if w=='lock':
    e=start();go(e,2500);tap(e,P);tap(e,D);tap(e,D);tap(e,P);n=len(e.tuner);tap(e,P,4000,400);tap(e,U);ok(len(e.tuner)==n and e.vm0==0x20,'holding to close the menu does not unlock')
    for k in(P,U,D,L,R,P,R):
        tap(e,k,60,100)
    ok(len(e.tuner)==n and e.vm0==0x20,'quick knocks do nothing');e.adc=P;go(e,2000);show(e,'while holding');e.adc=I;go(e,400);tap(e,U);ok(len(e.tuner)==n,'2 s hold does not unlock')
    tap(e,P,3300,300);show(e,'after 3 s');tap(e,U);ok(len(e.tuner)==n+1,'unlocked: channel changes');go(e,4000);n=len(e.tuner);tap(e,P,4000,300);tap(e,P,60,500);ok(len(e.tuner)>n+20,'long hold when unlocked opens the scanner only');go(e,5000)
    M=bytes(e.uc.mem_read(0x08018000,0x1000));fine(e);e=start();e.uc.mem_write(0x08018000,M);e.run(1,True);go(e,900);n=len(e.tuner);tap(e,U);ok(len(e.tuner)==n+1,'unlock remembered after restart')
W=Image.new('L',(10+4*394,10+(len(shots)+3)//4*202),90)
for i,f in enumerate(shots):
    im=Image.new('L',(128,64));im.putdata([255*(f[y//8*128+x]>>(y%8)&1) for y in range(64) for x in range(128)]);W.paste(im.resize((384,192),0),(10+i%4*394,10+i//4*202))
W.save('/tmp/5%s.png'%w);print('secs',round(time.time()-t0))
