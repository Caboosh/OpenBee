import sys,os
exec(open(os.path.join(os.path.dirname(os.path.abspath(__file__)),'emu.py')).read())
e=Emu(sys.argv[1],0xc30);e.air=[(5800,85)]
from collections import Counter
C=Counter();o=e.feed
def feed():
    a=e.lost;o()
    if e.lost>a:C[hex(e.uc.reg_read(UC_ARM_REG_LR))]+=1
e.feed=feed
def go(ms):
    x=e.ms()+ms
    while e.ms()<x:e.run(4000)
e.run(1,True);go(900);e.adc=0x39c;go(800);e.adc=0xc30;n=len(e.tuner);a=e.ms();last=[e.ms()];go(3000)
print('points per second %.1f'%((len(e.tuner)-n)/3),'lost',e.lost,C.most_common(6))
