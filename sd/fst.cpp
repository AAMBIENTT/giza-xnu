#include <cstdio>
#include <cstdlib>
#include <cstring>
typedef unsigned char u8; typedef unsigned u32; typedef unsigned long u64;
static FILE*F; static int rds; static int fs_rd(u32 l,u32 n,u32*b){ rds++; fseeko(F,(off_t)l*512,0); return fread(b,512,n,F)!=n; }
#include "/home/claude/giza-xnu/files/giza_fat.h"
int main(int c,char**v){ F=fopen(v[1],"rb"); static u32 buf[1024]; static giza_file o; int r=fat_find(v[2],&o,buf); printf("%-14s find=%d kind=%u pieces=%u bytes=%lu reads=%d ",v[2],r,o.kind,o.next,o.bytes,rds); if(r||c<4){puts("");return 0;}
 FILE*g=fopen(v[3],"rb"); u64 left=o.bytes; int bad=0; static u32 d[128]; static char w[512]; for(u32 i=0;i<o.next;i++) for(u32 s=0;s<o.x[i].n&&left;s++){ fs_rd(o.x[i].lba+s,1,d); size_t k=left<512?left:512; if(fread(w,1,k,g)!=k||memcmp(w,d,k)) bad++; left-=k; } puts(bad||left?"CONTENT WRONG":"content matches"); }
