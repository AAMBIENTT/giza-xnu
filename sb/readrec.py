# pull the recorder's pages out of a memory dump -> /tmp/rec-<id>-N.log
import mmap,struct,collections
f=open('/tmp/ramk.bin','rb'); m=mmap.mmap(f.fileno(),0,access=mmap.ACCESS_READ); R=collections.defaultdict(dict); p=-1
while (p:=m.find(b'GLZG',p+1))>=0:
    if p&0xfff: continue
    _,i,s,l=struct.unpack('<4I',m[p:p+16])
    if s<192 and 0<l<=4080: R[i].setdefault(s,[]).append(m[p+16:p+16+l])
for i,d in R.items():
    n=max(len(v) for v in d.values()); print(hex(i),'pages',len(d),'copies',n)
    for k in range(n): open('/tmp/rec-%x-%d.log'%(i,k),'wb').write(b''.join(d[s][min(k,len(d[s])-1)] for s in sorted(d)))
