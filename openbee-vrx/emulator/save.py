import sys,os,time,random
exec(open(os.path.join(os.path.dirname(os.path.abspath(__file__)),'emu.py')).read())
U,D,L,R,P,I=0x53d,0x6ef,0x802,0x8fc,0x39c,0xc30;t0=time.time();img=sys.argv[1];LO,HI=0x08018000,0x08019000
class Dead(Exception):pass
def go(e,ms):
    x=e.ms()+ms
    while e.ms()<x:
        e.run(4000)
        if e.dead:raise Dead
def tap(e,v,after=120):e.adc=v;go(e,40);e.adc=I;go(e,after)
STOCK=bytes([0xa5,6,4])+bytes(range(40))
def boot(mem=None,sector=2048,cut=None):
    e=Emu(img,I);e.strict=True;e.sector=sector;e.cut=cut
    e.uc.mem_write(0x08019000,STOCK);e.uc.mem_write(0x08000000,b'BOOT'*0x1400)
    if mem:e.uc.mem_write(LO,mem)
    e.run(1,True);go(e,300);return e
M=lambda e:bytes(e.uc.mem_read(LO,0x1000))
st=lambda e:(lambda v:((v>>7)*32+(v&127))*2+479)(e.tuner[0][3])
def intact(e):
    assert all(LO<=a<HI for a in e.flashw+e.erased),'WROTE OUTSIDE'
    assert bytes(e.uc.mem_read(0x08000000,0x5000))==b'BOOT'*0x1400 and bytes(e.uc.mem_read(0x08019000,43))==STOCK
    assert bytes(e.uc.mem_read(0x08005000,len(e.img)))==e.img and e.locked
def slots(vals,seq0):   # fill one sector as if saved len(vals) times
    return b''.join(struct.pack('<4H',(seq0+i)&65535,v,~(seq0+i)&65535,~v&65535) for i,v in enumerate(vals)).ljust(2048,b'\xff')
w=sys.argv[2]
if w=='basic':
    e=boot();print('first start uses stock channel',st(e));tap(e,U);tap(e,U);n=len(e.flashw);go(e,1000);print('writes within 1 s of a change',len(e.flashw)-n)
    go(e,2200);print('one save, halfwords written',len(e.flashw),'locked',e.locked);f=e.frames[-1];go(e,3000);print('still',len(e.flashw),'after 3 s idle');intact(e)
    e=boot(M(e));print('restart on',st(e),'(R1 5658 -> grid 5657)');[tap(e,x) for x in(P,D,D,D,P)];go(e,3000);e=boot(M(e));go(e,900);print('audio off remembered, muted',e.odr[0x40010c00]>>2&1,'channel',st(e));go(e,2500);print('no save without a change',len(e.flashw));intact(e)
    from PIL import Image
    m=Image.new('L',(128,64));m.putdata([255*(f[y//8*128+x]>>(y%8)&1) for y in range(64) for x in range(128)]);m.resize((512,256),0).save('/tmp/sv.png')
else:
    sec=int(w);bad=0;n=0
    V=lambda c:0x5040|c
    new=lambda e:(tap(e,U),go(e,2700))
    # sector full (wraps to the other), near the 16-bit counter wrap, other sector holding older saves
    for name,mem in(('empty',b'\xff'*4096),('mid',slots([V(8)]*5,1)+b'\xff'*2048),('full A',slots([V(8)]*128,100)+b'\xff'*2048),('full B, old A',slots([V(1)]*128,65400)+slots([V(8)]*128,65528)),('junk',bytes(random.Random(1).randbytes(4096)))):
        if len(sys.argv)>3 and name[:4]!=sys.argv[3]:continue
        mem=bytes(mem[:1024]+(mem[1024:2048] if sec==2048 else b'\xff'*1024)+mem[2048:])
        e=boot(mem,sec);old=st(e);new(e);intact(e);ops=e.ops;e2=boot(M(e),sec);want=st(e2)
        res=[]
        for c in range(ops+1):
            e=boot(mem,sec,c)
            try:new(e)
            except Dead:pass
            m=bytearray(M(e))
            if getattr(e,'torn',None):m[e.torn-LO:e.torn-LO+2]=random.Random(c).randbytes(2)   # half-written value
            e3=boot(bytes(m),sec);g=st(e3);res.append('new' if g==want else 'old' if g==old else 'BAD %d'%g)
            new(e3);intact(e3);a=e3.tuner[-1][3];e4=boot(M(e3),sec);assert e4.tuner[0][3]==a,'save after power cut failed'
        print(sec,name,'old',old,'new',want,'ops',ops,'after power cut:',res)
print('secs',round(time.time()-t0))
