import sys,os
exec(open(os.path.join(os.path.dirname(os.path.abspath(__file__)),'emu.py')).read())
e=Emu(sys.argv[1]);e.run(1,True)
import time;t=time.time()
try:
    while len(e.frames)<4 and time.time()-t<50:
        e.run(300000);x=int.from_bytes(e.uc.mem_read(0x20000100,4),'little');e.uc.mem_write(0x20000100,(x+60).to_bytes(4,'little'));e.uc.mem_write(0x200000ca,b'\1')
except UcError as x: print('ERR',x,hex(e.uc.reg_read(UC_ARM_REG_PC)))
print('pc',hex(e.uc.reg_read(UC_ARM_REG_PC)),'frames',len(e.frames),'usb accesses',e.usb,'mode',e.mode,'on',e.on)
print('init cmds',[hex(b) for b in e.log[:32]])
print('data 2e3c in RAM:',bytes(e.uc.mem_read(0x20000000,0x8000)).find(b'\x3c\x2e'))
print({hex(k):hex(v) for k,v in sorted(e.reg.items()) if 0x40010000<=k<0x40010c20 or 0x40012400<=k<0x40012500 or 0x40021000<=k<0x40021060})
print('flash writes',len(e.flashw),sorted({hex(a&~0x7ff) for a in e.flashw}))

m=e.uc.mem_read(0x20000434,0x90);print(struct.unpack('<36I',m))
