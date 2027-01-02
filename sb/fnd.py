# fnd.py ADDR...: disassemble the whole cache function containing ADDR, annotated (starts found from prologue/ret)
import sys
from fbmap import *
import adis
def start(a):
    k=a&~3
    while True:
        k-=4; w=struct.unpack('<I',code(k-4,4))[0]; n=struct.unpack('<I',code(k,4))[0]
        if (w in(0xd65f03c0,) or w>>26==5 or w&0xfffffc1f==0xd61f0000 or w>>24==0xd4) and ((n&0xffc003ff)==0xd10003ff or (n&0xffc07c00)==0xa9807c00&0xffc07c00 or (n>>22)==0x2a6): return k
if __name__=='__main__':
    for x in sys.argv[1:]: s=start(int(x,16)); print('\n## fn %x for %s'%(s,x)); adis.func(s,500)
