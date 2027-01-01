import struct
code=open('init.bin','rb').read(); BASE=0x100000000; PG=0x4000
al=lambda x,a=PG:(x+a-1)//a*a
def seg(n,va,vs,fo,fs,mx,ip): return struct.pack('<II16sQQQQIIII',0x19,72,n.encode(),va,vs,fo,fs,mx,ip,0,0)
tx=al(len(code)+PG); DS=0x100000; assert tx==0x8000,'code too big'
regs=[0]*29+[0,0,0]; pc=BASE+PG
ts=struct.pack('<32QQII',*regs,pc,0,0)   # x0-28,fp,lr,sp,pc,cpsr,pad = 68 words
assert len(ts)==272
cmds=[seg('__PAGEZERO',0,BASE,0,0,0,0),seg('__TEXT',BASE,tx,0,tx,5,5),seg('__DATA',BASE+tx,DS,0,0,3,3),seg('__LINKEDIT',BASE+tx+DS,PG,tx,0,1,1),
 struct.pack('<IIIIII',0x32,24,1,0x000b0000,0x000b0000,0), struct.pack('<II16s',0x1b,24,b'giza-first-init!'),
 struct.pack('<IIII',0x5,16+len(ts),6,68)+ts]
b=b''.join(cmds); h=struct.pack('<IiiIIIII',0xfeedfacf,0x0100000c,0,2,len(cmds),len(b),1,0)
open('launchd','wb').write((h+b).ljust(PG,b'\0')+code.ljust(tx-PG,b'\0')); print('launchd',tx)
