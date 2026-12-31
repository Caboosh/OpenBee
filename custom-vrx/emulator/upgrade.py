# settings saved by 0.4, and damaged ones, in 0.5
import sys
sys.argv=[__file__,sys.argv[1],'none'];exec(open(__file__.replace('upgrade','menu05')).read().split("w=sys.argv[2]")[0])
for v,want,name in((0x5021,5657,'0.4 save R2, audio off'),(0x5060,5657,'0.4 save R1, audio on'),(0x5160,5657,'0.5 save, blank page'),(0x5260,5657,'0.5 save, goggle text off'),(0x5470,5879,'unknown extra bit: stock channel'),(0x5070,5361,'bad channel')):
    e=E(sys.argv[1],I);e.air=[(want+1,90)];e.uc.mem_write(0x08019000,bytes([0xa5,6,4]));e.uc.mem_write(0x08018000,struct.pack('<4H',1,v,65534,~v&65535));e.run(1,True);go(e,900);go(e,2500);tap(e,P);print(name,'| menu mode %02x |'%e.vm0,'->',tuned(e),'muted',e.odr[0x40010c00]>>2&1)
