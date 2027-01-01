# sign.py FILE IDENT [ENTITLEMENT...] : ad-hoc sign one of our own programs, replacing its signature
import sys,struct,hashlib,plistlib
f,ident,ents=sys.argv[1],sys.argv[2],sys.argv[3:]; b=bytearray(open(f,'rb').read())
n=struct.unpack('<I',b[16:20])[0]; p=32; le=cs=None; txt=0
for i in range(n):
    c,l=struct.unpack('<2I',b[p:p+8])
    if c==0x19:
        nm=bytes(b[p+8:p+24]).rstrip(b'\0')
        if nm==b'__LINKEDIT': le=p
        if nm==b'__TEXT': txt=struct.unpack('<Q',b[p+48:p+56])[0]
    if c==0x1d: cs=p
    p+=l
off=struct.unpack('<I',b[cs+8:cs+12])[0]; b=b[:off]
blob=lambda m,d: struct.pack('>2I',m,8+len(d))+d
req=blob(0xfade0c01,struct.pack('>I',0)); ent=blob(0xfade7171,plistlib.dumps({e:True for e in ents}))
sp={2:req,5:ent}; ns=5; pages=(off+4095)//4096; idb=ident.encode()+b'\0'
hoff=88+len(idb)+ns*32; cdl=hoff+pages*32; idx=[(0,None),(2,req),(5,ent)]; total=12+8*len(idx)+cdl+len(req)+len(ent); pad=(total+15)&~15
struct.pack_into('<I',b,cs+12,pad); fo=struct.unpack('<Q',b[le+40:le+48])[0]; fs=off+pad-fo; struct.pack_into('<Q',b,le+48,fs); struct.pack_into('<Q',b,le+32,(fs+0x3fff)&~0x3fff)
H=lambda d: hashlib.sha256(d).digest()
cd=struct.pack('>9I4BI',0xfade0c02,cdl,0x20400,2,hoff,88,ns,pages,off,32,2,0,12,0)+struct.pack('>II',0,0)+struct.pack('>IQ',0,0)+struct.pack('>3Q',0,txt,1)
assert len(cd)==88,len(cd)
cd+=idb+b''.join(H(sp[k]) if k in sp else bytes(32) for k in range(ns,0,-1))+b''.join(H(bytes(b[i:min(i+4096,off)])) for i in range(0,off,4096)); assert len(cd)==cdl
o=12+8*len(idx); h=b''; d=b''
for t,x in idx:
    x=cd if t==0 else x; h+=struct.pack('>2I',t,o); d+=x; o+=len(x)
sb=struct.pack('>3I',0xfade0cc0,o,len(idx))+h+d; open(f,'wb').write(bytes(b)+sb+bytes(pad-len(sb))); print('signed',f,ident,ents)
