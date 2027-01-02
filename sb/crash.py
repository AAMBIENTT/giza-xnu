# crash.py : readable backtraces from the kernel's "giza crash" notes in the memory dump
import re
from fbmap import *
import macho1
t=open('/tmp/ramk.bin','rb').read(); best=b''
for m in re.finditer(rb'giza crash: \S+\[\d+\] type',t):
    b=t[max(0,t.rfind(b'\0',0,m.start())):]; e=t.find(b'\0',m.start()); s=t[t.rfind(b'\0',0,m.start())+1:e]
    if len(s)>len(best): best=s
T=best.decode(errors='replace'); seen={}
for blk in re.split(r'(?=giza crash: \S+\[\d+\] type)',T)[1:]:
    h=re.match(r'giza crash: (\S+)\[(\d+)\] type (\d+) code (\w+) (\w+) slide (\w+) exe (\w+)',blk)
    if not h: continue
    n,pid,ty,c0,c1,sl,ex=h.groups(); sl,ex=int(sl,16),int(ex,16); g=re.search(r'pc (\w+) lr (\w+)([ 0-9a-f]*)',blk)
    if not g: continue
    a=[int(x,16) for x in(g[1],g[2])]+[int(x,16) for x in g[3].split()]; key=(n,a[0]-sl if a[0]>1<<32 else a[0])
    if key in seen: seen[key]+=1; continue
    seen[key]=1; prog=macho1.find(n); print('\n== %s[%s] type %s code %s %s'%(n,pid,ty,c0,c1))
    for i,v in enumerate(a):
        b=v-sl-(4 if i else 0)
        if 0x180000000<=b<0x1d0000000: q=image_at(b); r='%s  %s'%((q or '?').split('/')[-1],name(b))
        elif prog and 0<=v-ex<0x4000000: r=prog.name(v-ex+0x100000000-(4 if i else 0))
        else: r='?'
        print('  %-3s %x  %s'%(['pc','lr'][i] if i<2 else '',b if b>0x180000000 else v-ex+0x100000000,r))
    for l in re.findall(r'giza crash: (x\d+ ".*?")',blk): print('     ',l)
print({k[0]+' %x'%k[1]:v for k,v in seen.items()})
