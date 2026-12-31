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
    tap(e,D);tap(e,D);tap(e,D);tap(e,P);show(e,'exit');ok(e.vm0==0x20 and len(e.tuner)==n,'exit: video only, tuner never touched')
    tap(e,U);show(e,'locked home');ok(len(e.tuner)==n,'lock stops channel change');tap(e,P,1500);ok(len(e.tuner)==n,'lock stops scan');ok(e.vm0==0x20,'goggles still show video');tap(e,P);show(e,'press while locked');ok(e.vm0==0x20,'lock stops menu')
    go(e,2500);k=M=bytes(e.uc.mem_read(0x08018000,0x1000));fine(e)
    e=start();e.uc.mem_write(0x08018000,M);e.run(1,True);go(e,900);tap(e,U);ok(tuned(e)==5879,'lock remembered after restart');go(e,2500)
    n=len(e.tuner);tap(e,P,3300);show(e,'unlocked');ok(e.vm0==0x20 and len(e.tuner)==n,'unlocking opens nothing');go(e,2500);tap(e,P);[tap(e,U) for _ in range(4)];show(e,'after restart');ok(e.vm0==0x68,'video setting remembered');go(e,21000);ok(e.vm0==0x20,'menu closes after 20 s')
elif w=='chan':
    e=start(2);go(e,2500);[tap(e,x) for x in(P,U,U,U,U,P,P,P,P,P,P,P,D,D,D,P)];ok(e.vm0==0x20,'video setting on, menu closed');go(e,2500);tap(e,U,60,500);show(e,'to R8, no picture there');ok(e.vm0==0x38,'blank page');go(e,2300);show(e,'SAVED');go(e,2500);ok(e.vm0==0x20,'page closes')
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
# Signal bars over live video. Only register 0 decides what happens to the picture, so its writes are counted.
rows=lambda e:[(i,x.strip()) for i,x in enumerate(e.goggles()) if x.strip()]
vm=lambda e:[x for x in e.osd if x[:2]=='00' and len(x)==4]
M1=lambda v:struct.pack('<4H',1,v,65534,~v&65535)
def boot(v,std=1,air=((5880,98),)):
    e=E(sys.argv[1],I);e.std=std;e.air=list(air);e.strict=True;e.uc.mem_write(0x08019000,bytes([0xa5,6,4]));e.uc.mem_write(0x08000000,b'BOOT'*0x1400);e.uc.mem_write(0x08018000,M1(v));e.run(1,True);go(e,3000);return e
def flight(e,mode,name):
    n=len(vm(e));good=True
    for p in(60,19,10,3,0,45,4,98,0,30):
        e.air=[(5880,p)] if p else [];go(e,1300);good&=e.vm0==mode
        if p in(60,3):show(e,'%s, signal %d'%(name,p))
    ok(good and len(vm(e))==n,name+': fades and dropouts switch nothing')
if w=='bars1':
    e=start();go(e,2500);ok(e.vm0==0x20,'off by default');tap(e,P);tap(e,U);tap(e,U);tap(e,U);show(e,'menu');tap(e,P);show(e,'TOP');ok(e.vm0==0x38,'menu still on grey');tap(e,P,800);show(e,'home');ok(e.vm0==0x68 and [i for i,_ in rows(e)]==[1,2],'PAL: bars over video, top');go(e,2500);flight(e,0x68,'PAL')
    M=bytes(e.uc.mem_read(0x08018000,0x1000));ok(struct.unpack('<H',M[2:4])[0]==0x5466,'saved');ok(set(e.txt.split('\n'))<={'AT+RSI=?',''} or e.txt.replace('AT+RSI=?\n','') in 'AT+RSI=?','only AT+RSI is ever sent');fine(e)
if w=='bars2':
    e=boot(0x5866,2);show(e,'NTSC bottom after restart');ok(e.vm0==0x28 and [i for i,_ in rows(e)]==[10,11],'NTSC: bottom');flight(e,0x28,'NTSC')
    e.reply='';go(e,1500);show(e,'second controller silent');ok(rows(e)==[] and e.vm0==0x28,'no old reading left up');fine(e)
    e=boot(0x5866,1);ok(e.vm0==0x68 and [i for i,_ in rows(e)]==[13,14],'PAL: bottom')
if w=='bars3':
    e=boot(0x5466,1);n=len(e.oreads);e.air=[];go(e,25000);ok(e.vm0==0x68 and len(e.oreads)==n,'25 s of silence: nothing switched');go(e,7000);ok(e.vm0==0x20,'over 30 s: back to video only');go(e,5000);e.std=2;e.air=[(5880,98)];go(e,2500);show(e,'NTSC drone next');ok(e.vm0==0x28,'new picture standard picked up')
if w=='bars4':
    e=boot(0x54e6);ok(e.vm0==0x68,'shown while locked');tap(e,U);tap(e,P);ok(e.vm0==0x68 and len(e.tuner)==1,'lock still blocks everything')
    e=boot(0x5666);ok(e.vm0==0x68,'shown with goggle text off');n=len(vm(e));tap(e,P);ok(rows(e)[0][0]==1 and len(rows(e))==2 and len(vm(e))==n,'menu stays out of the goggles');tap(e,P,800);tap(e,P,800);go(e,1500);ok(e.vm0==0x20,'scanner: video only');tap(e,P,800);go(e,3000);ok(e.vm0==0x68,'bars back after the scanner')
    e=boot(0x5766);tap(e,P);show(e,'menu over video');ok(e.vm0==0x68 and len(rows(e))==9,'menu replaces the bars');tap(e,P,800);ok(len(rows(e))==2,'and gives them back');fine(e)
if w=='bars5':
    e=boot(0x5466);tap(e,U);show(e,'channel change');ok(e.vm0==0x38,'channel page');go(e,6000);ok(e.vm0==0x20,'no picture on R8: video only');tap(e,D);go(e,7000);ok(e.vm0==0x68,'bars back on R7')
    e=boot(0x5466);e.novid=True;tap(e,U);tap(e,D);go(e,14000);ok(e.vm0==0x20,'signal without picture: video only');n=len(vm(e));go(e,4000);ok(len(vm(e))==n,'and it stops asking')
    for v,t in((0x5066,'0.7 save'),(0x5166,'0.5 save'),(0x5021,'0.4 save'),(0x5c66,'invalid setting'),(0x7466,'invalid mark')):
        e=boot(v);ok(e.vm0==0x20,t+': bars off')
if w=='bars6':
    raw=lambda e:[e.goggles()[i] for i in(1,2)]
    for v,n in((0x5466,8),(0x6466,25)):
        e=boot(v);good=True;show(e,'%d cells, 98 and 67'%n)
        for p in(98,75,50,20,3,0):
            e.air=[(5880,p)] if p else [];go(e,700);a=e.signal()
            for x,y in zip(a,raw(e)):
                k=sum(x*n>=100*i+50 for i in range(n));good&=y==('  '+('-'*k if k==n else ('-'*k).ljust(n-1)+'.')).ljust(30)
        show(e,'no signal');ok(good,'dashes match the readings, dot at the end')
    e=boot(0x5466);tap(e,P);tap(e,U);tap(e,U);tap(e,P);show(e,'length changed');tap(e,P,800);go(e,2500);show(e,'long now');M=bytes(e.uc.mem_read(0x08018000,0x1000));ok(struct.unpack('<H',M[10:12])[0]==0x6466,'long saved');fine(e)
    e=boot(0x5466);e.uc.mem_write(0x08018000,M);e.run(1,True);go(e,3500);ok(raw(e)[0].count('-')>20,'long remembered after restart')
W=Image.new('L',(10+4*394,10+(len(shots)+3)//4*202),90)
for i,f in enumerate(shots):
    im=Image.new('L',(128,64));im.putdata([255*(f[y//8*128+x]>>(y%8)&1) for y in range(64) for x in range(128)]);W.paste(im.resize((384,192),0),(10+i%4*394,10+i//4*202))
W.save('/tmp/5%s.png'%w);print('secs',round(time.time()-t0))
