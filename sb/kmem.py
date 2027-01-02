# kmem.py: read kernel memory from the emulator dump by virtual address
import mmap,struct,subprocess
f=open('/tmp/ramk.bin','rb'); M=mmap.mmap(f.fileno(),0,access=mmap.ACCESS_READ); PB=0x50000000; VB=0xfffffff004000000
SY={}
for l in subprocess.run(['llvm-nm','/home/claude/giza/xnu.macho'],capture_output=True,text=True).stdout.split('\n'):
    p=l.split()
    if len(p)==3: SY[p[2]]=int(p[0],16)
def pr(pa,n): o=pa-PB; return M[o:o+n] if 0<=o<len(M) else None
def kst(va,n): return pr(va-VB+PB,n)
root=struct.unpack('<Q',kst(SY['_cpu_ttep'],8))[0]
def v2p(va):
    t=root; 
    for lv,sh in((1,30),(2,21),(3,12)):
        i=(va>>sh)&(0x1ff if lv>1 else 0xff); b=pr(t+i*8,8)
        if b is None: return None
        e=struct.unpack('<Q',b)[0]
        if not e&1: return None
        pa=e&0xfffffffff000
        if lv==3 or not e&2: m=(1<<sh)-1; return (pa&~m)|(va&m)
        t=pa
def rd(va,n):
    r=b''
    while n:
        c=min(n,4096-(va&4095)); p=v2p(va); b=pr(p,c) if p else None
        if b is None: return None
        r+=b; va+=c; n-=c
    return r
def q(va): b=rd(va,8); return struct.unpack('<Q',b)[0] if b else None
