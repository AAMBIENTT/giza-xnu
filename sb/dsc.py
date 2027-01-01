import struct,sys,mmap,re
f=open('/home/claude/giza/sys/cache','rb'); d=mmap.mmap(f.fileno(),0,prot=mmap.PROT_READ)
mo,mc,io,ic=struct.unpack('<4I',d[16:32]); maps=[struct.unpack('<QQQII',d[mo+32*i:mo+32*i+32]) for i in range(mc)]
def off(va):
    for a,s,o,_,_ in maps:
        if a<=va<a+s: return va-a+o
def cstr(o): return d[o:d.find(b'\0',o)].decode('latin1')
imgs={}
for i in range(ic):
    a,_,_,p,_=struct.unpack('<QQQII',d[io+32*i:io+32*i+32]); imgs[cstr(p)]=a
def find(n): return [p for p in imgs if p.split('/')[-1]==n][0]
def segs(p):
    o=off(imgs[p]); n=struct.unpack('<I',d[o+16:o+20])[0]; q=o+32; r=[]; st=None
    for _ in range(n):
        c,s=struct.unpack('<II',d[q:q+8])
        if c==0x19:
            nm=d[q+8:q+24].rstrip(b'\0').decode(); va,vs,fo,fs=struct.unpack('<4Q',d[q+24:q+56]); ns=struct.unpack('<I',d[q+64:q+68])[0]
            r.append((nm,va,vs,fo,fs,[(d[q+72+80*k:q+88+80*k].rstrip(b'\0').decode(),)+struct.unpack('<QQ',d[q+104+80*k:q+120+80*k]) for k in range(ns)]))
        if c==2: st=struct.unpack('<4I',d[q+8:q+24])
        q+=s
    return r,st
def syms(p):
    _,st=segs(p); so,n,sto,_=st
    for i in range(n):
        x,t,s,de,v=struct.unpack('<IBBHQ',d[so+16*i:so+16*i+16])
        if v and not t&0xe0: yield v,cstr(sto+x)
def strings(p,pat):
    for nm,va,vs,fo,fs,secs in segs(p)[0]:
        for s,a,l in secs:
            if 'cstring' in s or 'methname' in s or 'const' in s:
                b=d[off(a):off(a)+l]
                for m in re.finditer(rb'[\x20-\x7e]{4,}',b):
                    if re.search(pat,m.group(),re.I): yield s,a+m.start(),m.group().decode()
