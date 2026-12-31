import sys,os
exec(open(os.path.join(os.path.dirname(os.path.abspath(__file__)),'emu.py')).read())
e=Emu(sys.argv[1]);tr=[];o=e.rd
def rd(u,acc,a,n,v,d):
    o(u,acc,a,n,v,d)
    if a==0x4001244c:tr.append(e.n*1.5/8000)
e.uc.hook_add(UC_HOOK_MEM_READ,rd,begin=0x40012400,end=0x400124ff)
e.run(1,True)
def go(ms):
    n=e.n+int(ms*8000/1.5)
    while e.n<n:e.run(5000)
go(300);k=len(tr);go(300);print('sample gaps ms',[round(b-a,1) for a,b in zip(tr[k:],tr[k+1:])][:20])
for w in(25,35,45,60,80):
    b=e.beeps
    for j in range(8):e.adc=0x300;go(w);e.adc=0xfff;go(150+j*13)
    go(150);print('tap',w,'ms: seen',(e.beeps-b)//120,'of 8')
