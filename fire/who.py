import gdb,struct
gdb.execute('set pagination off'); gdb.execute('set architecture aarch64'); gdb.execute('target remote :3388')
inf=gdb.selected_inferior()
import subprocess
A={l.split()[2]:int(l.split()[0],16) for l in subprocess.run(['llvm-nm','../xnu.macho'],capture_output=True,text=True).stdout.splitlines() if len(l.split())==3}
def rd(a,n): return bytes(inf.read_memory(a&(2**64-1),n))
def u64(a): return struct.unpack('<Q',rd(a,8))[0]
def image(pc):
    a=pc&~0xfff
    for i in range(0x800):
        try: h=rd(a,32)
        except gdb.error: a-=0x1000; continue
        if h[:4]==b'\xcf\xfa\xed\xfe':
            nc=struct.unpack('<I',h[16:20])[0];o=a+32;name='main';
            for _ in range(nc):
                c,s=struct.unpack('<II',rd(o,8))
                if c in(0xd,0xe): off=struct.unpack('<I',rd(o+8,4))[0]; name=rd(o+off,s-off).split(b'\0')[0].decode()
                o+=s
            return name,pc-a
        a-=0x1000
    return '?',pc
gdb.execute('hbreak *%#x'%A['_exception_triage'])
gdb.execute('continue')
R=lambda r:int(gdb.parse_and_eval('$'+r))&(2**64-1)
# user state: saved frame pointed to by ACT; use ELR_EL1/SP_EL0-independent: search x0..; take from thread saved state
gdb.execute('printf "exc x0=%lx x2=%lx lr=%lx\\n",$x0,$x2,$lr')
for name in('ELR_EL1','FAR_EL1','ESR_EL1','SP_EL0'):
    try: print(name,hex(int(gdb.parse_and_eval('$'+name))&(2**64-1)))
    except Exception as e: print(name,e)

pc=int(gdb.parse_and_eval('$ELR_EL1'))&(2**64-1); base=int(gdb.parse_and_eval('$SP_EL0'))&(2**64-1)
found=None
for start in (base-0x800,):
    for o in range(0,0x2000,8):
        try:
            if u64(start+o)==pc: found=start+o; break
        except gdb.error: pass
if not found:
    k=R('x29')
    for o in range(0,0x1000,8):
        try:
            if u64(k-0x200+o)==pc: found=k-0x200+o; break
        except gdb.error: pass
print('saved pc at',found and hex(found))
if found:
    x=[u64(found-0x100+8*i) for i in range(33)]
    for i in range(0,32,4): print(' '.join('x%d=%x'%(j,x[j]) for j in range(i,min(i+4,32))))
    print('PC',image(pc)); print('LR',image(x[30]))
    f=x[29]
    for i in range(14):
        if not f: break
        try: nf,lr=u64(f),u64(f+8)
        except gdb.error: break
        if not lr: break
        n,o=image(lr); print('  #%d %s +%#x'%(i,n,o)); f=nf
