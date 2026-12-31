"""Minimal AT32F415 emulator: runs an app image, decodes the OLED bus, feeds the button ADC."""
import sys,struct
from unicorn import *
from unicorn.arm_const import *
class Emu:
    def __init__(s,path,adc=0xfff):
        s.img=open(path,'rb').read();s.adc=adc;s.uc=u=Uc(UC_ARCH_ARM,UC_MODE_THUMB|UC_MODE_MCLASS)
        u.mem_map(0x08000000,0x40000);u.mem_write(0x08000000,b'\xff'*0x40000);u.mem_write(0x08005000,s.img)
        u.mem_map(0x20000000,0x8000);u.mem_map(0x1ffff000,0x1000);u.mem_write(0x1ffff7e0,struct.pack('<H',256))
        for b,n in((0x40000000,0x30000),(0xe0000000,0x100000),(0x50000000,0x40000)): u.mem_map(b,n)
        s.reg={};s.odr={0x40010800:0,0x40010c00:0};s.touched=set();s.usb=0
        s.scl=s.sda=1;s.bits=[];s.tx=[];s.frames=[];s.beeps=0;s.pages=bytearray(1024);s.log=[];s.unk=set()
        u.hook_add(UC_HOOK_MEM_READ,s.rd,begin=0x40000000,end=0x5003ffff);u.hook_add(UC_HOOK_MEM_WRITE,s.wr,begin=0x40000000,end=0x5003ffff)
        u.hook_add(UC_HOOK_MEM_READ,s.rd,begin=0xe0000000,end=0xe00fffff)
        u.hook_add(UC_HOOK_MEM_WRITE,s.wr,begin=0xe0000000,end=0xe00fffff)
        s.n=0;u.hook_add(UC_HOOK_BLOCK,s.blk)
        s.flashw=[];u.hook_add(UC_HOOK_MEM_WRITE,s.fl,begin=0x08000000,end=0x0803ffff)
        s.sp,s.pc=struct.unpack('<2I',s.img[:8])
    def blk(s,u,a,n,d):s.n+=n//2
    strict=False;keys=0;locked=True;sector=2048;ops=0;cut=None;erased=[]
    def op(s):
        s.ops+=1
        if s.cut is not None and s.ops>s.cut:s.dead=True;s.uc.emu_stop();return True
    dead=False
    def fl(s,u,a,ad,n,v,d):
        s.flashw.append(ad)
        if not s.strict:return
        assert n==2 and not s.locked and s.reg.get(0x40022010,0)&1,'bad flash write'
        assert bytes(u.mem_read(ad,2))==b'\xff\xff','program over used flash at %x'%ad
        if s.op():s.torn=ad
    def flreg(s,r,v):
        if r==0x40022004:
            s.keys=1 if v==0x45670123 else 2 if v==0xcdef89ab and s.keys==1 else 0
            if s.keys==2:s.locked=False
        if r==0x40022010:
            if v&0x80:s.locked=True;s.keys=0
            elif v&0x42==0x42:
                assert not s.locked;a=s.reg[0x40022014];assert a%s.sector==0
                n=s.sector//(2 if s.op() else 1)      # a power cut leaves the sector half erased
                s.erased.append(a);s.uc.mem_write(a,b'\xff'*n)
    def put(s,a,v):s.uc.mem_write(a&~3,struct.pack('<I',v&0xffffffff))
    def rd(s,u,acc,a,n,v,d):
        r=a&~3;x=s.reg.get(r,0);s.touched.add(r)
        if a>=0x50000000 and a<0x60000000:s.usb+=1
        if r==0x40021000: x|=(x&0x01010001)<<1
        elif r==0x40021004: x=(x&~0xc)|((x&3)<<2)
        elif r==0xe000e010: x|=0x10000
        elif r==0x40012408: x&=~0xc            # calibration done
        elif r==0x40012400: x|=2               # conversion done
        elif r==0x40000024: x=s.n*3//2//8000&0xffff   # about 1.5 cycles per instruction
        elif r==0x4001244c: x=s.adc
        elif r==0x40010808:x=0xff7f|s.miso<<7
        elif r==0x40010c08:x=0xffff
        elif r==0x4002200c: x=0
        elif r==0x40013800: x=0xc0
        elif r==0x40004400:
            s.feed();x=0xc0 if s.usbusy<s.ms() else 0
            if s.rdr is not None:x|=0x20
        elif r==0x40004404: x=s.rdr or 0;s.rdr=None
        s.put(r,x)
    reply='+RSI:%d,%d\n';rs=(63,28);txt='';rdr=None;rq=();usbusy=0;lost=0;asked=0
    air=None;fresh=[];floor=0
    def signal(s):                             # with transmitters in s.air, the answer depends on the tuned frequency
        if s.air is None:return s.rs
        s.fresh.append(s.ms()-s.tuned_at)
        v=s.tuner[-1][3];f=((v>>7)*32+(v&127))*2+479;x=s.floor+(f*7%3)
        for g,p in s.air:x=max(x,int(p/(1+((f-g)/14.0)**4)))
        return min(100,x),min(100,int(x*.7))
    tuned_at=0
    def ms(s):return s.n*1.5/8000
    def feed(s):                               # one received byte per 1.04 ms; unread bytes are lost
        while s.rq and s.rq[0][0]<=s.ms():
            if s.rdr is not None:s.lost+=1
            s.rdr=s.rq.pop(0)[1]
    def wr(s,u,acc,a,n,v,d):
        r=a&~3;s.touched.add(r)
        if a>=0x50000000 and a<0x60000000:s.usb+=1
        s.reg[r]=v&0xffffffff
        if r==0x40004404:
            assert s.usbusy<s.ms(),'uart overrun';s.usbusy=s.ms()+1.04;s.txt+=chr(v&255)
            if s.txt.endswith('AT+RSI=?\n') and s.reply:
                s.asked+=1;t=s.ms()+5;s.rq=[(t+i*1.04,ord(c)) for i,c in enumerate(s.reply%s.signal())]
        if s.strict:s.flreg(r,v&0xffffffff)
        g=r&~0x3ff
        if g in s.odr and r-g in(0xc,0x10,0x14):
            o=s.odr[g]
            if r-g==0x10:o=(o|v&0xffff)&~(v>>16)
            elif r-g==0x14:o&=~v
            else:o=v&0xffff
            if g==0x40010c00 and (o^s.odr[g])&1:s.beeps+=1
            s.odr[g]=o;s.i2c();s.spi()
    # tuner: PB3 select, PB5 clock, PA15 data, LSB first.  overlay: PA10 select, PA5 clock, PA6 data, MSB first
    tcs=tck=ocs=ock=1;tb=();ob=();tuner=None;osd=None
    def spi(s):
        a,b=s.odr[0x40010800],s.odr[0x40010c00]
        if s.tuner is None:s.tuner=[];s.osd=[]
        cs,ck=b>>3&1,b>>5&1
        if s.tcs and not cs:s.tb=[]
        if not cs and ck and not s.tck:s.tb.append(a>>15&1)
        if cs and not s.tcs and s.tb:
            v=sum(x<<i for i,x in enumerate(s.tb));s.tuner.append((len(s.tb),v&15,v>>4&1,v>>5));s.tuned_at=s.ms()
        s.tcs,s.tck=cs,ck
        cs,ck=a>>10&1,a>>5&1
        if s.ocs and not cs:s.ob=[]
        if not cs and ck and not s.ock:s.ob.append(a>>6&1)
        if not cs and s.ock and not ck and len(s.ob)>=8 and s.ob[0]:   # reads: next bit after each falling edge
            if len(s.ob)==8:s.oval=s.status(int(''.join(map(str,s.ob[:8])),2));s.oreads.append((s.ms(),s.oval))
            if len(s.ob)<16:s.miso=s.oval>>(15-len(s.ob))&1
        if cs and not s.ocs and s.ob:
            s.osdreg(s.ob)
            s.osd.append(bytes(int(''.join(map(str,s.ob[i:i+8])),2) for i in range(0,len(s.ob)-7,8)).hex())
        s.ocs,s.ock=cs,ck
    # overlay chip: keeps what it was sent. video: 0 none, 1 PAL, 2 NTSC. It knows the standard 900 ms after a reset.
    miso=1;oval=0;video=0;vm0=0;oreset=0;odmm=0;opos=0
    def status(s,r):
        assert r==0xa0
        return s.video if s.video and s.vm0==0 and s.ms()-s.oreset>900 else 4
    def osdreg(s,b):
        if s.cells is None:s.cells=[0x3f]*512;s.oreads=[];s.oshow=[]
        if b[0] or len(b)!=16:return
        r,v=(int(''.join(map(str,b[i:i+8])),2) for i in(0,8))
        if r==0:
            if v&2:s.vm0=s.odmm=0;s.oreset=s.ms()
            else:
                assert s.ms()-s.oreset>1 or v==0x20,'written too soon after reset'
                s.vm0=v;s.oshow.append((s.ms(),v))
        elif r==4:s.odmm=v
        elif r==5:s.opos=s.opos&255|(v&1)<<8
        elif r==6:s.opos=s.opos&256|v
        elif r==7:assert s.odmm==0x40;s.cells[s.opos]=v
    cells=None;oreads=()
    def goggles(s):                             # what the goggles show
        if not s.vm0&8:return []
        D={0:' ',0x0a:'0',0x41:'.',0x49:'-',0x4a:'<',0xed:'[',0xee:'#',0xf2:'_',0xf3:']'};D.update({i:str(i) for i in range(1,10)});D.update({11+i:chr(65+i) for i in range(26)})
        return [''.join(D.get(c,'?') for c in s.cells[r*30:r*30+30]) for r in range(13)]
    def i2c(s):
        c=s.odr[0x40010800]>>8&1;d=s.odr[0x40010c00]>>4&1
        if c and s.scl:
            if s.sda and not d:s.stop();s.bits=[]
            elif d and not s.sda:s.stop()
        elif c and not s.scl:
            s.bits.append(d)
            if len(s.bits)==9:
                s.tx.append(int(''.join(map(str,s.bits[:8])),2));s.bits=[]
        s.scl,s.sda=c,d
    col=page=0;c0=0;c1=127;p0=0;p1=7;mode=2;pend=None;args=None;on=False;cmds=()
    def stop(s):
        t=s.tx;s.tx=[]
        if len(t)<2:return
        if t[0]!=0x78:raise SystemExit('bad i2c address %x'%t[0])
        if t[1]==0:
            for b in t[2:]:s.cmd(b)
        elif t[1]==0x40:
            for b in t[2:]:s.data(b)
            if len(t)>1000:s.frames.append(bytes(s.pages))
        else:s.unk.add(t[1])
    # commands split over several I2C transfers are joined, as the real controller does
    need={0x21:2,0x22:2,0x20:1,0x81:1,0xa8:1,0xd3:1,0xd5:1,0xd9:1,0xda:1,0xdb:1,0x8d:1}
    def cmd(s,b):
        s.log.append(b)
        if s.pend is not None:
            s.args.append(b)
            if len(s.args)==s.need[s.pend]:
                p,a=s.pend,s.args;s.pend=None
                if p==0x20:s.mode=a[0]
                if p==0x21:s.c0,s.c1=a;s.col=a[0]
                if p==0x22:s.p0,s.p1=a;s.page=a[0]
            return
        if b in s.need:s.pend=b;s.args=[]
        elif b in(0xae,0xaf):s.on=b==0xaf
        elif b>>3==0x16:s.page=b&7
        elif b<0x10:s.col=s.col&0xf0|b
        elif b<0x20:s.col=s.col&15|(b&15)<<4
    def data(s,b):
        s.pages[s.page*128+s.col]=b
        s.col+=1
        if s.col>s.c1:
            s.col=s.c0
            if s.mode==0:s.page=s.p0 if s.page==s.p1 else s.page+1
    def run(s,n,first=False):
        u=s.uc
        if first:u.reg_write(UC_ARM_REG_SP,s.sp)
        u.emu_start((s.pc if first else u.reg_read(UC_ARM_REG_PC))|1,0xfffffffe,count=n)
def show(f):
    for y in range(0,64,2):
        print(''.join(' ▀▄█'[(f[y//8*128+x]>>(y%8)&1)|(f[(y+1)//8*128+x]>>((y+1)%8)&1)<<1] for x in range(128)))
