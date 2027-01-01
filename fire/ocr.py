# exact text from the emulated console: matches Apple's own 8x16 console font
import re
from PIL import Image
s=open('/home/claude/giza/xnu/osfmk/console/iso_font.c').read(); v=[int(x,16) for x in re.findall(r'0x([0-9a-fA-F]{2})',s[s.index('{'):])][:256*16]
G={}
for c in range(32,127):
    g=tuple(v[c*16:c*16+16]); G[tuple(int('{:08b}'.format(b)[::-1],2) for b in g)]=chr(c)
def read(im):
    if isinstance(im,str): im=Image.open(im)
    p=im.convert('L').load(); out=[]
    for r in range(80):
        l=''
        for c in range(100):
            g=tuple(sum((p[c*8+x,r*16+y]>120)<<(7-x) for x in range(8)) for y in range(16)); l+=G.get(g,'~' if any(g) else ' ')
        out.append(l.rstrip())
    return out
def merge(log,scr):
    scr=[x for x in scr]; 
    while scr and not scr[-1]: scr.pop()
    if not log: return scr
    for k in range(min(len(log),len(scr)),2,-1):
        if log[-k:]==scr[:k]: return log+scr[k:]
    # overlap by longest suffix of log found in scr
    for st in range(len(scr)-3):
        if scr[st:st+4]==log[-4:]: return log+scr[st+4:]
    return log+['<gap>']+scr
