import sys; sys.path.insert(0,'/home/claude/giza')
from dsc import *; import capstone,bisect
md=capstone.Cs(capstone.CS_ARCH_ARM64,capstone.CS_MODE_ARM); _s={}; 
def image_at(va):
    b=None
    for p,a in imgs.items():
        if a<=va and (b is None or a>imgs[b]): b=p
    return b
def sy(p):
    if p not in _s: L=sorted(set(syms(p))); _s[p]=([a for a,_ in L],[n for _,n in L])
    return _s[p]
def name(va):
    p=image_at(va)
    if not p: return hex(va)
    A,N=sy(p); i=bisect.bisect(A,va)-1
    return '%s%s'%(N[i] if i>=0 else p.split('/')[-1]+'?', '+%#x'%(va-A[i]) if i>=0 and A[i]!=va else '')
def code(va,n):
    try: o=off(va); return d[o:o+n] if o is not None else b''
    except: return b''
def thunk(va):
    b=code(va,12); I=list(md.disasm(b,va))
    if len(I)==3 and I[0].mnemonic=='adrp' and I[1].mnemonic=='add' and I[2].mnemonic=='br': return int(I[0].op_str.split('#')[1],16)+int(I[1].op_str.split('#')[1],16)
    if len(I)==3 and I[0].mnemonic=='adrp' and I[1].mnemonic=='ldr' and I[2].mnemonic=='br':
        q=int(I[0].op_str.split('#')[1],16)+(int(I[1].op_str.split('#')[1].rstrip(']'),16) if '#' in I[1].op_str else 0); return struct.unpack('<Q',code(q,8))[0]&0xffffffffff
    return va
def func(va,maxn=400,out=print):
    regs={}; end=va
    for k,i in enumerate(md.disasm(code(va,maxn*4),va)):
        t='%x: %-6s %s'%(i.address,i.mnemonic,i.op_str); c=''
        ops=i.op_str.replace(' ','').split(',')
        if i.mnemonic=='adrp': regs[ops[0]]=int(ops[1][1:],16)
        elif i.mnemonic=='add' and len(ops)==3 and ops[1] in regs and ops[2][0]=='#': regs[ops[0]]=regs[ops[1]]+int(ops[2][1:],16); v=regs[ops[0]]; o=off(v); s=d[o:o+80].split(b'\0')[0] if o else b''; c=repr(s.decode()) if len(s)>2 and all(32<=x<127 or x==10 for x in s) else name(v)
        elif i.mnemonic in('bl','b') and ops[0][0]=='#': v=int(ops[0][1:],16); c=name(thunk(v)) if i.mnemonic=='bl' or not(va<=v<va+maxn*4) else ''
        out(t+('   ; '+c if c else ''))
        if i.mnemonic in('bl','blr'): regs.pop('x0',None)
        if i.mnemonic=='ret' or (i.mnemonic=='b' and k>3 and c and not(va<=int(ops[0][1:],16)<va+maxn*4)):
            if i.address>=end: break
        if i.mnemonic.startswith('b.') or i.mnemonic in('cbz','cbnz','tbz','tbnz'): end=max(end,int(ops[-1][1:],16))
def callers(p,target):
    tx=[x for x in segs(p)[0] if x[0]=='__TEXT'][0]; sec=[s for s in tx[5] if s[0]=='__text'][0]; a,l=sec[1],sec[2]; b=code(a,l); r=[]
    for k in range(0,l,4):
        w=struct.unpack('<I',b[k:k+4])[0]
        if w>>26==0x25:
            im=w&0x3ffffff; im-=(im&0x2000000)<<1; v=a+k+im*4
            if v==target or thunk(v)==target: r.append(a+k)
    return r
