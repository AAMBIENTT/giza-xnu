import subprocess,sys,time,socket,struct
from PIL import Image
q=subprocess.Popen('qemu-system-aarch64 -M virt,virtualization=on,gic-version=2 -cpu cortex-a53 -m 3750 -device loader,file=../sys/card.img,addr=0xA0000000,force-raw=on -kernel bs.elf -device loader,file=emuImage,addr=0x40080000,force-raw=on -display none -serial null -monitor none -qmp unix:/tmp/qmp,server=on,wait=off -gdb tcp::3399 -d int -D /dev/null'.split(),stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL)
time.sleep(1)
import json
qs=socket.socket(socket.AF_UNIX); qs.connect('/tmp/qmp'); qf=qs.makefile('rw')
qf.readline()
def qmp(c,**a):
    qf.write(json.dumps(dict(execute=c,arguments=a))+'\n'); qf.flush()
    while True:
        r=json.loads(qf.readline())
        if 'return' in r or 'error' in r: return r
qmp('qmp_capabilities')
def w32(vals,base):   # physical write through the gdb stub, CPU paused only for an instant
    s=socket.create_connection(('127.0.0.1',3399)); 
    def pk(d):
        s.sendall(b'$'+d+b'#%02x'%(sum(d)&255)); b=b''
        while b'#' not in b or len(b)<b.index(b'#')+3: b+=s.recv(4096)
        s.sendall(b'+'); return b
    pk(b'?'); r1=pk(b'Qqemu.PhyMemMode:1'); d=struct.pack('<%dI'%len(vals),*vals); r2=pk(b'M%x,%x:'%(base,len(d))+d.hex().encode()); pk(b'D'); s.close(); return r1,r2
def shot(n):
    qmp('pmemsave',val=0x98600000,size=4096000,filename='/home/claude/giza/fire/fb.raw'); im=Image.frombuffer('RGBA',(800,1280),open('fb.raw','rb').read(),'raw','RGBA',0,1); bg=Image.new('RGBA',(800,1280),(0,0,0,255)); bg.alpha_composite(im); bg.convert('RGB').save(n)
def tap(x,y,wait=3):
    w32([1,x|y<<16],0x44514020); time.sleep(.4); w32([0,x|y<<16],0x44514020); time.sleep(wait)
try: exec(open(sys.argv[1]).read())
finally: q.kill()
