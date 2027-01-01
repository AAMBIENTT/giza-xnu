import struct,sys,json
cfg=dict(phys=0x02000000,virt=0xfffffff004000000,mem=0x30000000,fb=0x34000000,io=0x3f000000,iosz=0x1000000,tb=62500000,cmd='serial=0 -v debug=0x14e -noprogress cs_enforcement_disable=1 amfi_get_out_of_my_way=1')
d=open('../xnu.macho','rb').read(); P,V=cfg['phys'],cfg['virt']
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
al=lambda x,a:(x+a-1)//a*a
U=lambda *a:b''.join(struct.pack('<I',x) for x in a); Q=lambda *a:b''.join(struct.pack('<Q',x) for x in a); S=lambda s:s.encode()+b'\0'
def node(props,kids=()):
  b=struct.pack('<II',len(props),len(kids))
  for k,v in props: b+=k.encode().ljust(32,b'\0')+struct.pack('<I',len(v))+v.ljust(al(len(v),4),b'\0')
  return b+b''.join(kids)
import random; random.seed(1)
cpu=node([('name',S('cpu0')),('device_type',S('cpu')),('state',S('running')),('reg',U(0)),('cpu-id',U(0)),('cluster-id',U(0)),
 ('timebase-frequency',U(cfg['tb'])),('clock-frequency',Q(1200000000)),('bus-frequency',Q(100000000)),('memory-frequency',Q(400000000)),('peripheral-frequency',Q(100000000)),('fixed-frequency',Q(24000000))])
dtva=al(top,0x4000); 
def dt(mm): return node([('name',S('device-tree')),('compatible',S('bcm2837')),('model',S('giza')),('target-type',S('giza')),('#address-cells',U(2)),('#size-cells',U(2))],[
 node([('name',S('chosen')),('debug-enabled',U(1)),('firmware-version',S('giza-loader')),('random-seed',bytes(random.Random(7).randrange(256) for _ in range(64))),('unique-chip-id',Q(1)),('dram-vendor-id',U(1)),('embedded-panic-log-size',U(0x4000))],
   [node([('name',S('memory-map'))]+mm)]),
 node([('name',S('defaults'))]),
 node([('name',S('cpus'))],[cpu]),
 node([('name',S('arm-io')),('device_type',S('bcm2837-io')),('#address-cells',U(2)),('#size-cells',U(2)),('ranges',Q(0,cfg['io'],cfg['iosz'])),('chip-revision',U(0))],[
   node([('name',S('gpio')),('reg',Q(0x200000,0x1000))]), node([('name',S('aux')),('reg',Q(0x215000,0x1000))])]),
])
t=dt([]); dtb=t
bava=al(dtva+len(dtb),0x4000); end=bava+0x4000
p=lambda va:va-V+P
video=Q(cfg['fb'],0,3200,800,1280,32)
ba=struct.pack('<HHI',2,2,0)+Q(V,P,cfg['mem'],p(end))+video+U(0,0)+Q(dtva)+U(len(dtb))+cfg['cmd'].encode().ljust(int(sys.argv[1]) if len(sys.argv)>1 else 608,b'\0')
ba+=b'\0'*(-len(ba)%8)+Q(0,cfg['mem'])
blob=bytes(img).ljust(dtva-base,b'\0')+dtb.ljust(bava-dtva,b'\0')+ba.ljust(0x4000,b'\0')
open('blob.bin','wb').write(blob)
json.dump(dict(load=p(base),entry=p(entry),ba=p(bava),top=p(end)),open('layout.json','w')); print({k:hex(v) for k,v in json.load(open('layout.json')).items()},len(blob))
