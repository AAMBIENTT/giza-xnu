import struct,sys,zlib,gzip,hashlib
d=open(sys.argv[1],'rb').read(); pay=open('t.bin','rb').read(); blob=open('blob.bin','rb').read()
ks,_,rs,_,ss,_,_,pg,dt,_=struct.unpack('<10I',d[8:48]); al=lambda n:(n+pg-1)//pg*pg
k=d[pg:pg+ks]; z=zlib.decompressobj(31); img=bytearray(z.decompress(k)); tail=z.unused_data
OFF=0x10000; img[OFF:OFF+len(pay)]=pay
L=len(img); assert len(pay)<=0x10000 and 0x20000+len(blob)<=L; img[0x40:OFF]=bytes(OFF-0x40); img[OFF+len(pay):]=bytes(L-OFF-len(pay)); img[0x20000:0x20000+len(blob)]=blob; assert len(img)==L
img[4:8]=struct.pack('<I',0x14000000|((OFF-4)//4))     # first jump -> our code
nk=gzip.compress(bytes(img),9,mtime=0)+tail
rd=d[pg+al(ks):pg+al(ks)+rs]
h=bytearray(d[:pg]); struct.pack_into('<I',h,8,len(nk))
def dig(k):
  s=hashlib.sha1()
  for b in(k,rd,b''): s.update(b); s.update(struct.pack('<I',len(b)))
  return s.digest()
print('orig id matches sha1 scheme:',d[576:596]==dig(k))
h[576:608]=dig(nk)+b'\0'*12
p=lambda b:b+b'\0'*(al(len(b))-len(b))
o=bytes(h)+p(nk)+p(rd); assert len(o)<=len(d)
open('Image.test','wb').write(img)
open('giza-apple-kernel.img','wb').write(o); print(len(o),'limit',len(d),hashlib.sha256(o).hexdigest())
