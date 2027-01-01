/* giza card test: reads the microSD card. Cannot write to it, and never touches internal storage. */
typedef unsigned int u32; typedef unsigned long u64; typedef unsigned char u8;
#define R(a) (*(volatile u32 *)(u64)(a))
#define WDT 0x10007000UL
#define OVL 0x14007000UL
#define DRAM_LO 0x41800000UL   /* above our own 17 MB image */
#define DRAM_HI 0xA0000000UL
#define HZ 13000000UL

static u64 now(void){u64 v;__asm__ volatile("isb; mrs %0, cntvct_el0":"=r"(v));return v;}
static void wait_ms(u32 ms){
    u64 t0=now(), want=(HZ/1000)*ms; u32 same=0; u64 last=t0;
    for(;;){ u64 t=now(); if(t-t0>=want) return;
        if(t==last){ if(++same>20000000u) return; } else {same=0; last=t;}
        if(!(t&0xfffff)) R(WDT+8)=0x1971; }
}
static u32 be(const u32*p){u32 v=*(volatile const u32*)p;return __builtin_bswap32(v);}
static int eq(const char*s,const char*k){while(*k){if(*s++!=*k++)return 0;}return *s==0;}

static int isnode(const char*n,const char*k){while(*k)if(*n++!=*k++)return 0;return *n==0||*n=='@';}
static const u32* dt_prop(u64 dt,const char*node,const char*want,u32*plen){int in=0;
    if(!dt||(dt&3)||dt<0x40000000UL||dt>=DRAM_HI) return 0;
    const u32*h=(const u32*)dt; if(be(h)!=0xd00dfeed) return 0;
    u32 total=be(h+1); if(total>0x200000) return 0;
    const u32*p=(const u32*)(dt+be(h+2)); const char*str=(const char*)(dt+be(h+3));
    const u32*end=(const u32*)(dt+total);
    while(p<end){ u32 t=be(p++);
        if(t==1){ in=isnode((const char*)p,node); while(p<end){u32 w=*(volatile const u32*)p++; if(!(w>>24)) break;} }
        else if(t==3){ u32 len=be(p),no=be(p+1); p+=2;
            if(in&&eq(str+no,want)){*plen=len;return p;}
            p+=(len+3)/4; }
        else if(t==9) break; }
    return 0;
}

#include "font.h"
#define SR(n) ({u64 v;__asm__ volatile("mrs %0, " #n:"=r"(v));v;})
#define W 800
#define H 1280
static int S=2;
static u64 fb; static u32 pitch; static int cx,cy; static u32 fg;
static int ok(u64 a,u32 n){return a>=DRAM_LO && !(a&3) && n && a+n<=DRAM_HI;}
static void px(int x,int y,u32 c){R(fb+(u64)y*pitch+x*4)=c;}
static void ch(char c){
    if(c=='\n'){cx=0;cy++;return;}
    if(c<32||c>126)c='?';
    if(cx>=W/(8*S)-1){cx=0;cy++;}
    if(cy>=H/(16*S)-1) return;
    int X=8+cx*8*S,Y=16+cy*16*S; if(X+8*S>W){cx++;return;}
    for(int y=0;y<16*S;y++){u8 b=font[c-32][y/S];for(int x=0;x<8*S;x++)px(X+x,Y+y,(b>>(7-x/S))&1?fg:0xff000000u);}
    cx++;
}
static void s_(const char*s){while(*s)ch(*s++);}
static void hex(u64 v){char b[17];int i=16;b[16]=0;do{b[--i]="0123456789abcdef"[v&15];v>>=4;}while(v);s_("0x");s_(b+i);}
static void dec(u64 v){char b[21];int i=20;b[20]=0;do{b[--i]='0'+v%10;v/=10;}while(v);s_(b+i);}
static void kv(const char*k,u64 v){s_(k);hex(v);ch('\n');}
static volatile u32 traps;
void on_exception(void){
    int e2=SR(CurrentEL)==8; u64 esr,elr,far;
    if(e2){esr=SR(esr_el2);elr=SR(elr_el2);far=SR(far_el2);} else {esr=SR(esr_el1);elr=SR(elr_el1);far=SR(far_el1);}
    if(fb){ if((esr>>26)==0x3c && (esr&0xffff)==0x77) s_("caught our test crash\n");
      else {fg=0xff4040ff;s_("UNEXPECTED CRASH\n");kv(" cause ",esr);kv(" where ",elr);kv(" addr  ",far);} }
    if(++traps>8){ R(WDT+0)=0x22000000u|0x14u; R(WDT+0x14)=0x1209; for(;;); }
    elr+=4; if(e2)__asm__ volatile("msr elr_el2,%0"::"r"(elr)); else __asm__ volatile("msr elr_el1,%0"::"r"(elr));
}


#define PIO 0x10005000UL
static void sd_us(u32 n){ u64 t=now(); while(now()-t<13*n); }
static void us(u32 n){ sd_us(n); }
#define PWRAP 0x1000d000UL
static int pm_idle(void){ for(u32 i=0;i<2000;i++){ u32 v=R(PWRAP+0xa4); u32 f=(v>>16)&7; if(f==6) R(PWRAP+0xa8)=1; else if(f==0&&((v>>21)&1)) return 0; us(1);} return 1; }
static int pm_rd(u32 a,u32*o){ if(pm_idle()) return 1; R(PWRAP+0xa0)=(a>>1)<<16;
    for(u32 i=0;i<2000;i++){ u32 v=R(PWRAP+0xa4); if(((v>>16)&7)==6){ *o=v&0xffff; R(PWRAP+0xa8)=1; return 0; } us(1);} return 2; }

/* card supplies: VMC on/off 0x504 bit12, level 0x52a bit4; VMCH on/off 0x506 bit14, level 0x52c bit7 */
static int pm_set(u32 a,u32 mask,u32 val){ u32 v,c; if(!((a==0x504&&mask==0x1000)||(a==0x506&&mask==0x4000)||(a==0x52a&&mask==0x10)||(a==0x52c&&mask==0x80))) return 9;
    if(pm_rd(a,&v)) return 1; v=(v&~mask)|val; if(pm_idle()) return 2; R(PWRAP+0xa0)=(1u<<31)|((a>>1)<<16)|v; if(pm_rd(a,&c)) return 3; return (c&mask)==val?0:4; }
#define SM(o) R(0x11240000UL+(o))
#include "giza_sd.h"
static struct giza_sd sd; static int fs_rd(u32 l,u32 n,u32*b){ return sd_read(&sd,l,n,b); }
#include "giza_fat.h"
#include "sum.h"
#define BUF 0x50000000UL
static void reboot(void){ R(WDT+0)=0x22000000u|0x14u; R(WDT+0x14)=0x1209; for(;;); }
static void stop(int ok_,const char*m){ fg=ok_?0xff00ff00:0xff4040ff; s_("\n"); s_(m); fg=0xffffffff; s_("\nTake a photo. Restarting in 2 minutes.\n"); wait_ms(120000); reboot(); }
static void mode1(u32 p){ u64 a=PIO+0x600+((p/5)<<4); u32 sh=3*(p%5); R(a)=(R(a)&~(7u<<sh))|(1u<<sh); }
static void pins(void){
    for(u32 p=121;p<=126;p++) mode1(p);
    R(PIO+0xc80+4)=1u<<4; R(PIO+0xc70+4)=1u<<4; R(PIO+0xc90+4)=1u<<4;                       /* inputs on */
    R(PIO+0xc80+8)=(1u<<8)|(1u<<9); R(PIO+0xc80+4)=1u<<10;                                   /* CMD pull up */
    R(PIO+0xca0+8)=0x1111u|0x2222u; R(PIO+0xca0+4)=0x4444u;                                  /* DAT0-3 pull up */
    R(PIO+0xc70+4)=(1u<<8)|(1u<<9); R(PIO+0xc70+8)=1u<<10; }                                 /* CLK pull down */
static u32 readfile(struct giza_file*f,u32*ms){ u64 t=now(); u32 left=(u32)((f->bytes+511)/512),e=0; u64 d=BUF; for(u32 i=0;i<f->next&&left;i++){ u32 n=f->x[i].n<left?f->x[i].n:left; if((e=sd_read(&sd,f->x[i].lba,n,(volatile u32*)d))) break; d+=(u64)n*512; left-=n; } *ms=(u32)((now()-t)/13000); return e; }
static int sums(void){ u32 a=0,b=0; for(u64 i=0;i<FLEN;i+=4){ a+=R(BUF+i); b+=a; } return a==FSUM_A&&b==FSUM_B; }
static void speed(u32 ms){ u32 k=ms?FLEN/ms:0; dec(k/1000); ch('.'); dec(k/100%10); s_(" MB/s"); }
void cmain(u64 dt){
    R(WDT+0)=0x22000000u|(R(WDT+0)&0xfeu); R(WDT+8)=0x1971;
    u32 on=R(OVL+0x2c),len=0,v=0,a=0,b=0,c=0,d=0,e,ms=0; static struct giza_file f; static u32 buf[1024] __attribute__((aligned(16)));
    for(int i=0;i<4&&!fb;i++) if(on&(1u<<i)){ u64 x=R(OVL+0xf40+i*0x20);u32 p=R(OVL+0x44+i*0x20)&0xffff; if(p>=W*4&&p<=8192&&ok(x,p*H)){fb=x;pitch=p;} }
    if(!fb){const u32*p=dt_prop(dt,"chosen","atag,videolfb",&len); if(p&&len>=8){u64 x=(u64)p[0]|((u64)p[1]<<32); if(ok(x,W*H*4)){fb=x;pitch=W*4;}}}
    if(!fb){fb=0x98600000UL;pitch=3200;}
    for(u32 y=0;y<H;y++) for(u32 x=0;x<W;x++) px(x,y,0xff000000u);
    fg=0xff00ff00; s_("GIZA CARD TEST (read only)\n"); fg=0xffffffff;
    if(pm_rd(0x100,&v)||(v&0xff)!=0x23) stop(0,"power chip did not answer");
    pm_rd(0x504,&a);pm_rd(0x52a,&b);pm_rd(0x506,&c);pm_rd(0x52c,&d); s_("power before "); hex(a);ch(' ');hex(b);ch(' ');hex(c);ch(' ');hex(d); s_("\ncard switch "); dec((R(PIO+0x500+(49>>4<<4))>>(49&15))&1); s_(" (0 = card in)\n");
    /* power the card off and on so it starts fresh at 3.3 V */
    e=pm_set(0x506,0x4000,0); if(!e) e=pm_set(0x504,0x1000,0); wait_ms(100);
    if(!e) e=pm_set(0x52c,0x80,0x80); if(!e) e=pm_set(0x52a,0x10,0x10); if(!e) e=pm_set(0x506,0x4000,0x4000); if(!e) e=pm_set(0x504,0x1000,0x1000);
    if(e){ s_("step "); dec(e); stop(0,"card power failed"); } wait_ms(50);
    /* clock: 26 MHz crystal as source, then open the gate */
    R(0x10000070)=R(0x10000070)&~((7u<<8)|(1u<<15)); R(0x10000004)=1u<<13; R(0x1000108c)=1u<<4; us(100); pins(); wait_ms(5);
    s_("reader "); hex(SM(S_CFG)); ch(' '); hex(SM(S_PS)); ch('\n');
    e=sd_start(&sd); if(e){ s_("card start code "); dec(e); s_(" status "); hex(SM(S_INT)); ch(' '); hex(SM(S_PS)); stop(0,"card did not start (is it in the slot?)"); }
    s_("card \""); u32 q=sd.cid[0],w=sd.cid[1]; char nm[5]={(char)(q&255),(char)(w>>24),(char)(w>>16),(char)(w>>8),(char)w}; for(int i=0;i<5;i++) ch(nm[i]); s_("\"  "); dec(sd.blocks/2048); s_(" MB\n");
    e=sd_read(&sd,0,1,buf); if(e){ s_("read code "); dec(e); stop(0,"first read failed"); } s_("first read ok, mark "); hex(buf[127]>>16); ch('\n');
    e=fat_find("GIZATEST.BIN",&f,buf); s_(f.kind==64?"format exFAT\n":f.kind==32?"format FAT32\n":"format unknown\n");
    if(e==1) stop(0,"card needs to be FAT32 or exFAT"); if(e==2) stop(0,"GIZATEST.BIN is not on the card"); if(e){ s_("file code "); dec(e); stop(0,"could not follow the file"); }
    s_("found test file, "); dec(f.bytes); s_(" bytes, pieces "); dec(f.next); ch('\n'); if(f.bytes!=FLEN) stop(0,"the test file is the wrong size");
    for(u64 i=0;i<FLEN;i+=4) R(BUF+i)=0;
    e=readfile(&f,&ms); if(e){ s_("read code "); dec(e); stop(0,"reading at 13 MHz failed"); } int g1=sums(); s_("13 MHz: "); s_(g1?"correct, ":"DATA WRONG, "); speed(ms); s_(" retries "); dec(sd.retries); ch('\n');
    if(!g1) stop(0,"data came back wrong");
    for(int y=0;y<640;y++) for(int x=0;x<400;x++) px(200+x,620+y,R(BUF+(u64)(y*400+x)*4)|0xff000000u);    /* picture from the file */
    for(u64 i=0;i<FLEN;i+=4) R(BUF+i)=0; sd.retries=0; sd_clock(1,0);
    e=readfile(&f,&ms); int g2=!e&&sums(); s_("26 MHz: "); if(e){ s_("code "); dec(e); } else { s_(g2?"correct, ":"DATA WRONG, "); speed(ms); } s_(" retries "); dec(sd.retries); ch('\n');
    stop(1,"CARD READER WORKS");
}
