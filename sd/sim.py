import re
s=open('main.c').read(); s=s.replace('#define R(a) (*(volatile u32 *)(u64)(a))','#define R(a) (Reg{(u64)(a)})'); s=re.sub(r'static u64 now\(void\)\{.*?\n','',s,count=1)
a=s.index('static volatile u32 traps;');b=s.index('#define PIO 0x10005000UL');s=s[:a]+s[b:]
s=s.replace('volatile u32*d','Dst d').replace('(volatile u32*)d','Dst{(u64)d}').replace('sd_read(&sd,l,n,b)','sd_readb(l,n,b)').replace('sd_read(&sd,0,1,buf)','sd_readb(0,1,buf)')
h=open('/home/claude/giza-xnu/files/giza_sd.h').read().replace('volatile u32*d','Dst d')
s=s.replace('#include "giza_sd.h"',h).replace('static int fs_rd','static int sd_readb(u32 l,u32 n,u32*b){ int e=sd_read(&sd,l,n,Dst{0x50800000UL}); for(u32 i=0;i<n*128;i++) b[i]=R(0x50800000UL+4*i); return e; }\nstatic int fs_rd')
s=s.replace('typedef unsigned int u32; typedef unsigned long u64; typedef unsigned char u8;','')
open('body.inc','w').write(s)
