/*
 * Read-only microSD access for giza (MT8163 MSDC1 at 0x11240000). Derived from the register use in MediaTek's GPL driver mt81xx-sd.c.
 * Nothing here can write: sd_cmd() refuses every command that is not on its short read list, and the write bit is never set.
 * Needs: u8/u32/u64, SM(off) card controller register, sd_us(n).
 */
enum { S_CFG=0, S_IOCON=4, S_PS=8, S_INT=0xc, S_INTEN=0x10, S_FIFO=0x14, S_RX=0x1c, S_SCFG=0x30, S_CMD=0x34, S_ARG=0x38, S_STS=0x3c, S_R0=0x40, S_BLK=0x50, S_PB0=0xb0, S_PB1=0xb4, S_PB2=0xb8, S_TUNE0=0xf0, S_E50=0x208 };
#define SI_CMD (1u<<8)
#define SI_CMDTMO (1u<<9)
#define SI_CMDCRC (1u<<10)
#define SI_XFER (1u<<12)
#define SI_DATTMO (1u<<14)
#define SI_DATCRC (1u<<15)
struct giza_sd { u32 rca, hc, blocks, cid[4], csd[4], ocr, lasterr, retries; };
static int sd_wait(u32 off,u32 mask,u32 want,u32 us){ while((SM(off)&mask)!=want){ if(!us--) return 1; sd_us(1); } return 0; }
static void sd_reset(void){ SM(S_CFG)|=4; sd_wait(S_CFG,4,0,10000); SM(S_FIFO)|=1u<<31; sd_wait(S_FIFO,1u<<31,0,10000); SM(S_INT)=SM(S_INT); }
/* source is 26 MHz. mode 0: 26/(4*div), or 13 MHz when div is 0. mode 1: 26 MHz */
static int sd_clock(u32 mode,u32 div){ SM(S_CFG)&=~2u; u32 c=SM(S_CFG); c&=~((0xfffu<<8)|(3u<<20)|(1u<<18)); SM(S_CFG)=c|(mode<<20)|(div<<8); if(sd_wait(S_CFG,1u<<7,1u<<7,100000)) return 1; SM(S_CFG)|=2; return 0; }
static int sd_hw(void){
    SM(S_CFG)|=1; sd_reset(); SM(S_PS)&=~1u; SM(S_INTEN)=0; SM(S_INT)=SM(S_INT);
    SM(S_TUNE0)=0; SM(S_IOCON)=0; SM(S_PB0)=(0x403c0046u&~(0x1fu<<10))|(1u<<10); SM(S_PB1)=0xffff0089u; SM(S_E50)|=1u<<4;
    u32 p=SM(S_PB2); p&=~((3u<<2)|(7u<<16)|(7u<<29)|(1u<<15)); p|=(3u<<2)|(2u<<16)|(2u<<29)|(1u<<28); SM(S_PB2)=p;
    SM(S_TUNE0)|=(1u<<13)|(1u<<21); SM(S_PB0)=(SM(S_PB0)&~(7u<<7))|(1u<<7);
    u32 s=SM(S_SCFG); s&=~((3u<<16)|(1u<<20)|(0xffu<<24)); SM(S_SCFG)=s|(1u<<19)|(20u<<24);
    SM(S_CFG)|=1u<<3;                                         /* PIO: the processor empties the FIFO */
    return sd_clock(0,17); }                                  /* 382 kHz for identification */
/* resp: 0 none, 1 R1/R6/R7, 2 R2, 3 R3, 7 R1b. blks > 0 means data comes to us. */
static int sd_cmd(u32 op,u32 arg,u32 resp,u32 blks,u32 blen){
    switch(op){ case 0: case 2: case 3: case 6: case 7: case 8: case 9: case 12: case 13: case 16: case 17: case 18: case 41: case 55: break; default: return 99; }
    if(sd_wait(S_STS,2,0,50000)) return 10;
    if(op!=12&&op!=13&&op!=0&&sd_wait(S_PS,1u<<16,1u<<16,1000000)) return 11;
    if(SM(S_FIFO)&0xff00ffu) sd_reset();
    SM(S_INT)=SM(S_INT); u32 raw=op|(resp<<7);
    if(op==12) raw|=1u<<14;
    if(blks){ raw|=(blen&0xfff)<<16; raw|=(blks>1?2u:1u)<<11; SM(S_BLK)=blks; }
    SM(S_ARG)=arg; SM(S_CMD)=raw; u32 t=1000000,i;
    while(!((i=SM(S_INT))&(SI_CMD|SI_CMDTMO|SI_CMDCRC))){ if(!t--) return 12; sd_us(1); }
    SM(S_INT)=i&(SI_CMD|SI_CMDTMO|SI_CMDCRC);
    if(i&SI_CMDTMO){ sd_reset(); return 1; }
    if(i&SI_CMDCRC){ if(resp==3) return 0; sd_reset(); return 2; }
    return 0; }
static int sd_data(volatile u32*d,u32 bytes){ u32 left=bytes,idle=0;
    while(left){ u32 n=SM(S_FIFO)&0xff; if(n>=4){ if(n>left) n=left; idle=0; left-=n&~3u; for(;n>=4;n-=4) *d++=SM(S_RX); continue; }
        u32 i=SM(S_INT); if(i&SI_DATTMO) return 3; if(i&SI_DATCRC) return 4; sd_us(1); if(++idle>2000000) return 5; }
    u32 t=100000,i; while(!((i=SM(S_INT))&(SI_XFER|SI_DATCRC|SI_DATTMO))){ if(!t--) return 6; sd_us(1); }
    SM(S_INT)=i; return i&SI_DATCRC?4:i&SI_DATTMO?3:0; }
static int sd_read1(struct giza_sd*s,u32 lba,u32 n,volatile u32*d){
    if(lba>=s->blocks||n>s->blocks-lba) return 20;
    int e=sd_cmd(n>1?18:17,s->hc?lba:lba*512,1,n,512); if(!e) e=sd_data(d,n*512);
    if(e){ sd_reset(); sd_cmd(12,0,7,0,0); } else if(n>1) e=sd_cmd(12,0,7,0,0);
    return e; }
static int sd_read(struct giza_sd*s,u32 lba,u32 n,volatile u32*d){ while(n){ u32 k=n>2048?2048:n; int e=0; for(int t=0;t<4;t++){ if(!(e=sd_read1(s,lba,k,d))) break; s->retries++; s->lasterr=(u32)e; if(e==20) return e; } if(e) return e; lba+=k; n-=k; d+=k*128; } return 0; }
/* returns 0 or step*100+error */
static int sd_start(struct giza_sd*s){ int e; u32 v; s->retries=0; s->lasterr=0; s->rca=0;
    if(sd_hw()) return 100; sd_us(2000); sd_cmd(0,0,0,0,0); sd_us(2000);
    u32 v2=!(e=sd_cmd(8,0x1aa,1,0,0))&&(SM(S_R0)&0xfff)==0x1aa; if(!v2){ sd_cmd(0,0,0,0,0); sd_us(2000); }
    for(u32 t=0;;t++){ if((e=sd_cmd(55,0,1,0,0))) return 200+e; if((e=sd_cmd(41,0x00ff8000u|(v2?1u<<30:0),3,0,0))) return 300+e; v=SM(S_R0); if(v>>31) break; if(t>150) return 399; sd_us(10000); }
    s->ocr=v; s->hc=(v>>30)&1;
    if((e=sd_cmd(2,0,2,0,0))) return 400+e; for(int i=0;i<4;i++) s->cid[i]=SM(S_R0+12-4*i);
    if((e=sd_cmd(3,0,1,0,0))) return 500+e; s->rca=SM(S_R0)&0xffff0000u;
    if((e=sd_cmd(9,s->rca,2,0,0))) return 600+e; for(int i=0;i<4;i++) s->csd[i]=SM(S_R0+12-4*i);
    if(s->csd[0]>>30) s->blocks=(((s->csd[1]&0x3f)<<16|s->csd[2]>>16)+1)<<10;
    else { u32 cs=((s->csd[1]&0x3ff)<<2)|(s->csd[2]>>30),m=(s->csd[2]>>15)&7,bl=(s->csd[1]>>16)&15; s->blocks=(cs+1)<<(m+2+bl-9); }
    if((e=sd_cmd(7,s->rca,7,0,0))) return 700+e;
    if((e=sd_cmd(55,s->rca,1,0,0))||(e=sd_cmd(6,2,1,0,0))) return 800+e; SM(S_SCFG)=(SM(S_SCFG)&~(3u<<16))|(1u<<16);
    if(!s->hc&&(e=sd_cmd(16,512,1,0,0))) return 900+e;
    return sd_clock(0,0)?1000:0; }                            /* 13 MHz, 4 bits */
