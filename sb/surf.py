import sys,collections; sys.path.insert(0,'/home/claude/giza')
from kmem import *
t=SY['__ZL6gTable']; v=struct.unpack('<4096Q',rd(t,4096*8)); C=collections.Counter(); tot=0
for s in v:
    if not s: continue
    b=rd(s,0x80)
    if not b: print('bad'); continue
    rc=struct.unpack_from('<I',b,8)[0]&0xffff; r=struct.unpack_from('<3Q10I',b,0xc if len(sys.argv)<2 else int(sys.argv[1],0))
    C[(r[5],r[6],r[4]>>10,struct.pack('>I',r[9]).decode(errors='replace'),rc)]+=1; tot+=r[4]
print(tot>>20,'MB',len([1 for s in v if s])); [print(n,k) for k,n in C.most_common(30)]
if not tot: print(rd([s for s in v if s][0],0x80).hex())
