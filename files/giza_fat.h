/* Finds one file in the top folder of a FAT32 or exFAT card and lists where its pieces are. Read-only. Needs fs_rd(lba,count,buf) -> 0 ok. */
struct giza_ext { u32 lba, n; };
struct giza_file { u32 kind /* 32 FAT32, 64 exFAT */, start, spc, next, bytes_hi; u64 bytes; struct giza_ext x[64]; };
static u32 f_16(const u8*p){ return p[0]|(u32)p[1]<<8; }
static u32 f_32(const u8*p){ return f_16(p)|f_16(p+2)<<16; }
static u8 f_up(u8 c){ return c>='a'&&c<='z'?(u8)(c-32):c; }
static int f_kind(const u8*b){ if(f_16(b+510)!=0xaa55) return 0; if(b[3]=='E'&&b[4]=='X'&&b[5]=='F'&&b[6]=='A'&&b[7]=='T') return 64; if(b[82]=='F'&&b[83]=='A'&&b[84]=='T'&&b[85]=='3'&&b[86]=='2') return 32; return 0; }
/* look in the file system that starts at sector st. results as fat_find */
static int fat_in(u32 st,const char*name,struct giza_file*o,u32*buf){
    u8*b=(u8*)buf; o->next=0; o->bytes=0; o->kind=0; if(fs_rd(st,1,buf)) return 4; if(!(o->kind=(u32)f_kind(b))) return 1;
    u32 fat,heap,cl,spc; o->start=st;
    if(o->kind==64){ fat=st+f_32(b+80); heap=st+f_32(b+88); cl=f_32(b+96); if(b[108]!=9) return 1; spc=1u<<b[109]; }
    else { if(f_16(b+11)!=512) return 1; spc=b[13]; fat=st+f_16(b+14); heap=fat+b[16]*f_32(b+36); cl=f_32(b+44); }
    o->spc=spc; u32 fl=0,contig=0,have=0; u64 sz=0; u32 *fb=buf+512,fbl=~0u; u8 *fbb=(u8*)fb;
    #define NEXT(c) ({ u32 s_=fat+((c)>>7); if(s_!=fbl){ if(fs_rd(s_,1,fb)) return 4; fbl=s_; } u32 v_=fb[(c)&127]; o->kind==32?(v_&0x0fffffff):v_; })
    #define ENDC(c) (o->kind==32?(c)>=0x0ffffff8u:(c)>=0xfffffff8u)
    u32 nl=0; while(name[nl]) nl++; u32 gl=0,match=0,left=0; (void)fbb;
    for(u32 guard=0;cl>=2&&!ENDC(cl)&&!have&&guard<4096;guard++){
        for(u32 s=0;s<spc&&!have;s++){ if(fs_rd(heap+(cl-2)*spc+s,1,buf)) return 4;
            for(u32 i=0;i<512&&!have;i+=32){ u8*e=b+i;
                if(o->kind==32){ if(!e[0]) return 2; if(e[0]==0xe5||(e[11]&0x18)||(e[11]&0xf)==0xf) continue; char n[13]; u32 k=0; for(int j=0;j<8&&e[j]!=' ';j++) n[k++]=(char)e[j]; if(e[8]!=' '){ n[k++]='.'; for(int j=8;j<11&&e[j]!=' ';j++) n[k++]=(char)e[j]; }
                    u32 q=0; while(q<k&&q<nl&&n[q]==name[q]) q++; if(q==k&&k==nl){ fl=f_16(e+20)<<16|f_16(e+26); sz=f_32(e+28); have=1; } }
                else { if(!e[0]) return 2; if(e[0]==0x85){ left=e[1]; match=0; gl=0; if(f_16(e+4)&0x10) left=0; } else if(e[0]==0xc0&&left){ contig=(e[1]>>1)&1; gl=e[3]; fl=f_32(e+20); sz=f_32(e+24)|(u64)f_32(e+28)<<32; match=gl==nl; if(!match) left=0; }
                    else if(e[0]==0xc1&&left&&match){ u32 base=nl-gl; for(u32 j=0;j<15&&gl;j++,gl--) if(e[3+2*j]||f_up(e[2+2*j])!=(u8)name[base+j]) match=0; if(match&&!gl) have=1; if(!match) left=0; } } } }
        if(!have) cl=NEXT(cl); }
    if(!have) return 2; o->bytes=sz; u32 need=(u32)((sz+(u64)spc*512-1)/((u64)spc*512));
    if(!need) return 2;
    if(contig){ o->x[0].lba=heap+(fl-2)*spc; o->x[0].n=need*spc; o->next=1; return 0; }
    for(u32 c=fl;need;need--){ if(c<2||ENDC(c)) return 5; u32 l=heap+(c-2)*spc; if(o->next&&o->x[o->next-1].lba+o->x[o->next-1].n==l) o->x[o->next-1].n+=spc; else { if(o->next==64) return 3; o->x[o->next].lba=l; o->x[o->next++].n=spc; } if(need>1) c=NEXT(c); }
    return 0; }

/* name: 8.3 style, upper case, like "IPADOS.IMG". buf: 1024 words. 0 found, 1 no usable file system, 2 not found, 3 in too many pieces, 4 read error, 5 bad chain.
   Handles a bare file system, MBR (any type code), GPT, and as a last resort the usual starting points. */
static int fat_find(const char*name,struct giza_file*o,u32*buf){
    u8*b=(u8*)buf; u32 c[20],n=0,gpt=0; int best=1;
    if(fs_rd(0,1,buf)) return 4; c[n++]=0;
    if(f_16(b+510)==0xaa55&&!f_kind(b)) for(int i=0;i<4;i++){ u8 t=b[450+16*i]; u32 s=f_32(b+454+16*i); if(t==0xee) gpt=1; else if(t&&s) c[n++]=s; }
    if(fs_rd(1,1,buf)) return 4; if(gpt||(buf[0]==0x20494645u&&buf[1]==0x54524150u)){ u32 l=f_32(b+72); if(!l||l>64) l=2; if(!fs_rd(l,1,buf)) for(int i=0;i<4;i++) if(buf[i*32]&&f_32(b+i*128+32)) c[n++]=f_32(b+i*128+32); }
    c[n++]=2048; c[n++]=8192; c[n++]=32768; c[n++]=63; c[n++]=128; c[n++]=34; c[n++]=264192;
    for(u32 i=0;i<n;i++){ int r=fat_in(c[i],name,o,buf); if(!r) return 0; if(r==4&&i) continue; if(r==4) return 4; if(r!=1&&(best==1||best==2)) best=r; }
    return best; }
