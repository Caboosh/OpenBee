import sys,os,time
exec(open(os.path.join(os.path.dirname(os.path.abspath(__file__)),'emu.py')).read())
e=Emu(sys.argv[1]);u=e.uc;at=[];mhz=lambda v:((v>>7)*32+(v&127))*2+479
def call(uc,a,n,d):at.append(bytes(uc.mem_read(uc.reg_read(UC_ARM_REG_R0),uc.reg_read(UC_ARM_REG_R1))).decode('latin1'))
u.hook_add(UC_HOOK_CODE,call,begin=0x800b91c,end=0x800b91c)
u.hook_add(UC_HOOK_CODE,lambda uc,a,n,d:pb2.append(e.odr[0x40010c00]>>2&1),begin=0x8008330,end=0x8008330);pb2=[]
e.run(1,True);t=time.time()
def step(k=1):
    for _ in range(k):
        e.run(150000);x=int.from_bytes(u.mem_read(0x20000100,4),'little');u.mem_write(0x20000100,(x+60).to_bytes(4,'little'));u.mem_write(0x200000ca,b'\1')
while not e.tuner:step()
step(6);print('boot: overlay',e.osd,'\n tuner',e.tuner,'\n AT',at,' PB2',e.odr[0x40010c00]>>2&1)
m=struct.unpack('<32I',u.mem_read(0x20000434,0x80))
for i in range(8):
    n=bytes(u.mem_read(m[i*4],16)).split(b'\0')[0];print(' menu',i,n,hex(m[i*4+1]),hex(m[i*4+2]),m[i*4+3])
got={}
for key in [4]*8+[2]*6:
    n=len(e.tuner);u.mem_write(0x2000084a,bytes([key]));step(5)
    st=u.mem_read(0x20000aa6,3);print('key',key,'channel idx',st[1],'band idx',st[2],[(x[1],x[2],mhz(x[3])) for x in e.tuner[n:]][:2],end=' | ')
    if time.time()-t>50:break
print('\nAT after keys',sorted(set(at)),'overlay writes',len(e.osd),e.osd[-6:],'pb2 at tune',pb2[:4],'now',e.odr[0x40010c00]>>2&1)
