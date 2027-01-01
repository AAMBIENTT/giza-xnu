# memory disk 0 can be served from the microSD card (files/giza_card.c)
import sys
f=sys.argv[1]; s=open(f).read()
def r(a,b):
    global s
    assert s.count(a)==1,(a,s.count(a)); s=s.replace(a,b)
r("\tmdata = ((addr64_t)mdev[devid].mdBase << 12) + uio->uio_offset;","\tif (giza_card_owns(devid)) { return ENXIO; }\n\tmdata = ((addr64_t)mdev[devid].mdBase << 12) + uio->uio_offset;")
r("\tfvaddr = (mdev[devid].mdBase << 12) + blkoff;","""\tif (giza_card_owns(devid)) {
\t\tint e = (buf_flags(bp) & B_READ) ? giza_card_read(blkoff, (void *)vaddr, (uint32_t)buf_count(bp)) : EROFS;
\t\tbuf_unmap(bp);
\t\tif (e) { buf_seterror(bp, e); } else { buf_setresid(bp, 0); }
\t\tbuf_biodone(bp);
\t\treturn;
\t}
\tfvaddr = (mdev[devid].mdBase << 12) + blkoff;""")
i=s.index("#include <vm/vm_map.h>") if "#include <vm/vm_map.h>" in s else s.index("#include <sys/conf.h>")
s=s[:i]+"extern int giza_card_owns(int);\nextern int giza_card_read(unsigned long long, void *, unsigned int);\n"+s[i:]
open(f,"w").write(s); print("memdev patched")
