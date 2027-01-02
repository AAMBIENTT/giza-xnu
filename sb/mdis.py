# annotated disassembly of a standalone arm64 program: mdis.py FILE (writes FILE.s)
import sys,struct,capstone,bisect,re
f=sys.argv[1]; d=open(f,'rb').read(); n=struct.unpack_from('<I',d,16)[0]; o=32; S=[]; segs=[]; fs=None; sym=None; dsy=None
for _ in range(n):
    c,l=struct.unpack_from('<II',d,o)
    if c==0x19:
        nm=d[o+8:o+24].rstrip(b'\0').decode(); va,vs,fo,fz=struct.unpack_from('<QQQQ',d,o+24); segs.append((nm,va,vs,fo,fz)); ns=struct.unpack_from('<I',d,o+64)[0]
        for k in range(ns):
            q=o+72+k*80; S.append((d[q:q+16].rstrip(b'\0').decode(),d[q+16:q+32].rstrip(b'\0').decode())+struct.unpack_from('<QQIIIIIII',d,q+32))
    if c==2: sym=struct.unpack_from('<IIII',d,o+8)
    if c==0xb: dsy=struct.unpack_from('<18I',d,o+8)
    if c==0x26: fs=struct.unpack_from('<II',d,o+8)
    o+=l
def off(v):
    for nm,va,vs,fo,fz in segs:
        if va<=v<va+fz: return fo+v-va
def cs(v):
    q=off(v); 
    if q is None: return None
    s=d[q:q+160].split(b'\0')[0]; return s.decode() if s and all(32<=c<127 or c==10 for c in s) else None
def q64(v):
    q=off(v); return struct.unpack_from('<Q',d,q)[0]&0xfffffffff if q is not None else 0
names={}; syms=[]
for i in range(sym[1]):
    x,t,_,_,v=struct.unpack_from('<IBBHQ',d,sym[0]+16*i); s=d[sym[2]+x:].split(b'\0',1)[0].decode(); syms.append(s)
    if t&0xe==0xe and v: names[v]=s
for s in S:
    st=s[7+1]&0xff; 
    if st in(6,7,8):
        e=8 if st!=8 else s[10]; r1=s[9]
        for k in range(s[3]//e):
            ix=struct.unpack_from('<I',d,dsy[12]+4*(r1+k))[0]
            if ix<len(syms): names[s[2]+k*e]=syms[ix]
sec={s[0]:s for s in S}
def rng(n): s=sec.get(n); return range(s[2],s[2]+s[3],8) if s else []
for v in rng('__objc_selrefs'): names[v]='@sel '+str(cs(q64(v)))
for v in rng('__objc_classrefs'):
    if v not in names: names[v]='@class '+str(names.get(q64(v)))
cf=sec.get('__cfstring')
if cf:
    for v in range(cf[2],cf[2]+cf[3],32): names[v]='@"%s"'%cs(q64(v+16))
# objc classes
for v in rng('__objc_classlist'):
    c=q64(v)
    for k,pre in((c,'-'),(q64(c),'+')):
        ro=q64(k+32)&~7
        if not off(ro): continue
        cn=cs(q64(ro+24)); names[k]='@class '+str(cn); ml=q64(ro+32)
        if off(ml):
            es,ct=struct.unpack_from('<II',d,off(ml)); es&=0xffff
            for j in range(ct): a=ml+8+j*24; names[q64(a+16)]='%s[%s %s]'%(pre,cn,cs(q64(a)))
def nm(v):
    if v in names: return names[v]
    s=cs(v); return repr(s) if s else None
md=capstone.Cs(capstone.CS_ARCH_ARM64,0); md.skipdata=True
starts=set(); a=segs[1][1] if segs[0][0]=='__PAGEZERO' else segs[0][1]; q=fs[0]
while 1:
    r=sh=0
    while 1:
        b=d[q]; q+=1; r|=(b&127)<<sh; sh+=7
        if b<128: break
    if not r: break
    a+=r; starts.add(a)
T=sec['__text']; out=open(f+'.s','w'); R={}
for i in md.disasm(d[T[4]:T[4]+T[3]],T[2]):
    if i.address in starts: out.write('\n==== %x %s\n'%(i.address,names.get(i.address,''))); R={}
    p=i.op_str.replace(' ','').split(','); t=''
    if i.mnemonic in('adrp','adr'): R[p[0]]=int(p[1][1:],16); t=nm(R[p[0]]) if i.mnemonic=='adr' else ''
    elif i.mnemonic=='add' and len(p)==3 and p[1] in R and p[2][0]=='#': v=R[p[1]]+int(p[2][1:],16); t=nm(v) or hex(v); R[p[0]]=v
    elif i.mnemonic in('ldr','str','ldrsw','ldrb','strb') and len(p)==3 and p[1].strip('[]') in R and p[2][0]=='#': v=R[p[1].strip('[]')]+int(p[2].rstrip(']!')[1:],16); t=names.get(v) or hex(v); i.mnemonic[0]=='l' and R.pop(p[0],None)
    elif i.mnemonic in('bl','b') and p[0][0]=='#': v=int(p[0][1:],16); t=names.get(v) or ''
    elif p[0] in R and not i.mnemonic.startswith(('st','cmp','cb','tb')): R.pop(p[0])
    out.write('%x: %-6s %s%s\n'%(i.address,i.mnemonic,i.op_str,'   ; '+str(t) if t else ''))
