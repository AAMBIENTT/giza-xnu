import struct,sys,json,os
cfg=dict(phys=0x50000000,virt=0xfffffff004000000,mem=0x40000000,fb=0x98600000,io=0x10000000,iosz=0x8000000,tb=13000000,cmd='rd='+os.environ.get('RD','md0')+' serial=0 -v debug=0x144 -noprogress cs_enforcement_disable=1 amfi_get_out_of_my_way=1')
d=open('../xnu.strip','rb').read(); P,V=cfg['phys'],cfg['virt']
n=struct.unpack('<I',d[16:20])[0];o=32;segs=[];top=0
for _ in range(n):
  c,s=struct.unpack('<II',d[o:o+8])
  if c==0x19:
    v=struct.unpack('<QQQQ',d[o+24:o+56])
    if v[1]: segs.append(v); top=max(top,v[0]+v[1])
  elif c==5: entry=struct.unpack('<Q',d[o+16+32*8:o+24+32*8])[0]
  o+=s
base=min(s[0] for s in segs); img=bytearray(top-base)
for va,vs,fo,fs in segs: img[va-base:va-base+fs]=d[fo:fo+fs]
# giza's display layer uses per-pixel alpha; Apple's 32-bit console colours have alpha 0 (invisible). Make them opaque.
tab=[0xFFFFFFFF,0,0,0,0x23232323,0x7C007C00,0x00FF0000,0x3FF00000]; pat=struct.pack('<8I',*tab); assert img.count(pat)==1; i=img.index(pat)
for r in range(8): img[i+r*16+11]=0xff
# crash log: Pi address 0x3c0fc000 is not RAM on giza -> 0x44510000 (reserved log area, survives restarts)
pat=struct.pack('<III',0x52980000,0x52880001,0x72a00000|(0x3c0f<<5)); assert img.count(pat)==1; i=img.index(pat)
img[i:i+12]=struct.pack('<III',0x52800000,0x52880001,0x72a00000|(0x4451<<5))
# Pi-only step: 'mov w1,#0xf0 ; str w1,[x0]' routes the Pi's timer; on giza that address is plain RAM
pat=struct.pack('<II',0x52801e01,0xb9000001); assert img.count(pat)==1; i=img.index(pat)+4; img[i:i+4]=struct.pack('<I',0xd503201f)
al=lambda x,a:(x+a-1)//a*a
U=lambda *a:b''.join(struct.pack('<I',x) for x in a); Q=lambda *a:b''.join(struct.pack('<Q',x) for x in a); S=lambda s:s.encode()+b'\0'
def node(props,kids=()):
  b=struct.pack('<II',len(props),len(kids))
  for k,v in props: b+=k.encode().ljust(32,b'\0')+struct.pack('<I',len(v))+v.ljust(al(len(v),4),b'\0')
  return b+b''.join(kids)
import random; random.seed(1)
cpu=node([('name',S('cpu0')),('device_type',S('cpu')),('state',S('running')),('reg',U(0)),('cpu-id',U(0)),('cluster-id',U(0)),
 ('timebase-frequency',Q(cfg['tb'])),('clock-frequency',Q(1200000000)),('bus-frequency',Q(100000000)),('memory-frequency',Q(400000000)),('peripheral-frequency',Q(100000000)),('fixed-frequency',Q(24000000))])
dtva=al(top,0x4000); 
def dt(mm): return node([('name',S('device-tree')),('compatible',S('J96AP')+S('iPad5,1')+S('bcm2837')),('model',S('iPad5,1')),('target-type',S('J96')),('region-info',S('LL/A').ljust(32,b'\0')),('model-number',S('MK6J2').ljust(32,b'\0')),('serial-number',S('GIZA0000TEST').ljust(32,b'\0')),('#address-cells',U(2)),('#size-cells',U(2))],[
 node([('name',S('chosen')),('debug-enabled',U(1)),('firmware-version',S('giza-loader')),('random-seed',bytes(random.Random(7).randrange(256) for _ in range(64))),('chip-id',U(0x7000)),('board-id',U(8)),('display-scale',U(2)),('display-rotation',U(0)),('unique-chip-id',Q(1)),('dram-vendor-id',U(1)),('embedded-panic-log-size',U(0x4000))]+([('giza-trust',open('../trust.bin','rb').read())] if os.path.exists('../trust.bin') else []),
   [node([('name',S('memory-map'))]+mm)]),
 node([('name',S('product')),('artwork-device-idiom',S('pad')),('artwork-scale-factor',U(2)),('artwork-display-gamut',S('sRGB')),('device-perf-memory-class',U(2)),('product-name',S('iPad mini 4'))]),
 node([('name',S('defaults')),('no-effaceable-storage',U(1))]),
 node([('name',S('cpus'))],[cpu]),
 node([('name',S('arm-io')),('device_type',S('bcm2837-io')),('#address-cells',U(2)),('#size-cells',U(2)),('ranges',Q(0,cfg['io'],cfg['iosz'])),('chip-revision',U(0)),('soc-generation',S('H7'))]),
])
p=lambda va:va-V+P
rd=open(os.environ.get('RAMD','../root.hfs'),'rb').read(); dtb=dt([('RAMDisk',Q(0,0))])
rdva=al(dtva+len(dtb),0x4000); dtb=dt([('RAMDisk',Q(p(rdva),al(len(rd),0x4000)))])
bava=al(rdva+len(rd),0x4000); end=bava+0x4000
video=Q(cfg['fb'],0,3200,800,int(os.environ.get('CH','400')),32)   # Apple's console gets the top 400 lines, the menu the rest
ba=struct.pack('<HHI',2,2,0)+Q(V,P,cfg['mem'],p(end))+video+U(0,0)+Q(dtva)+U(len(dtb))+cfg['cmd'].encode().ljust(int(sys.argv[1]) if len(sys.argv)>1 else 608,b'\0')
ba+=b'\0'*(-len(ba)%8)+Q(0,cfg['mem'])
blob=bytes(img).ljust(dtva-base,b'\0')+dtb.ljust(rdva-dtva,b'\0')+rd.ljust(bava-rdva,b'\0')+ba.ljust(0x4000,b'\0')
open('blob.bin','wb').write(blob)
json.dump(dict(load=p(base),entry=p(entry),ba=p(bava),top=p(end)),open('layout.json','w')); print({k:hex(v) for k,v in json.load(open('layout.json')).items()},len(blob))

import lz4.block
blob+=b'\0'*(-len(blob)%8); z=lz4.block.compress(blob,mode='high_compression',compression=12,store_size=False); zl=len(z); z+=b'\0'*(-len(z)%4)
open('blob.bin','wb').write(z)
sm=lambda b:sum(struct.unpack('<%dI'%(len(b)//4),b))&0xffffffff
open('layout.h','w').write(''.join('#define %s %#xUL\n'%kv for kv in dict(LOAD=p(base),ENTRY=p(entry),BOOTARGS=p(bava),BLOB_LEN=len(blob),Z_LEN=zl,KMEM_LO=P,KMEM_HI=P+cfg['mem'],VIDEO_OFF=40).items())+'#define BLOB_SUM %#xu\n#define Z_SUM %#xu\n'%(sm(blob),sm(z)))
print('kernel+root',len(blob),'compressed',zl)
