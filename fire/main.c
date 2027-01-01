/* giza XNU loader + tiny EL2 monitor. No storage access of any kind. */
typedef unsigned int u32; typedef unsigned long u64; typedef unsigned char u8;
#define R(a) (*(volatile u32 *)(u64)(a))
#define WDT 0x10007000UL
#define OVL 0x14007000UL
#define DRAM_LO 0x41800000UL   /* above our own 17 MB image */
#define DRAM_HI 0xA0000000UL
#define HZ SR(cntfrq_el0)
#define SR(n) ({u64 v_;__asm__ volatile("mrs %0, " #n:"=r"(v_));v_;})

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
static volatile u32 traps, quiet;
void on_exception(void){
    int e2=SR(CurrentEL)==8; u64 esr,elr,far;
    if(e2){esr=SR(esr_el2);elr=SR(elr_el2);far=SR(far_el2);} else {esr=SR(esr_el1);elr=SR(elr_el1);far=SR(far_el1);}
    if(fb&&!quiet){ if((esr>>26)==0x3c && (esr&0xffff)==0x77) s_("caught our test crash\n");
      else {fg=0xff4040ff;s_("UNEXPECTED CRASH\n");kv(" cause ",esr);kv(" where ",elr);kv(" addr  ",far);} }
    if(++traps>8){ R(WDT+0)=0x22000000u|0x14u; R(WDT+0x14)=0x1209; for(;;); }
    elr+=4; if(e2)__asm__ volatile("msr elr_el2,%0"::"r"(elr)); else __asm__ volatile("msr elr_el1,%0"::"r"(elr));
}
void do_brk(void);

#define GP(o) R(0x10005000UL+(o))
static void gt_us(u32 n){ u64 t=now(),w=(HZ/1000000)*n; while(now()-t<w); }
#include "giza_gt9.h"
#define BOX(i) R(GBOX+4*(i))
/* ---- power chip: reads, plus only the enable/level bits of the touch and card supplies ---- */
#define PWRAP 0x1000d000UL
static int pm_idle(void){ for(u32 i=0;i<2000;i++){ u32 v=R(PWRAP+0xa4); u32 f=(v>>16)&7; if(f==6) R(PWRAP+0xa8)=1; else if(f==0&&((v>>21)&1)) return 0; gt_us(1);} return 1; }
static int pm_rd(u32 a,u32*o){ if(pm_idle()) return 1; R(PWRAP+0xa0)=(a>>1)<<16;
    for(u32 i=0;i<2000;i++){ u32 v=R(PWRAP+0xa4); if(((v>>16)&7)==6){ *o=v&0xffff; R(PWRAP+0xa8)=1; return 0; } gt_us(1);} return 2; }
static int pm_set(u32 a,u32 mask,u32 val){ u32 v,c; if(a!=0x50c&&a!=0x532&&a!=0x536&&a!=0x538&&!(a==0x504&&mask==0x1000)&&!(a==0x506&&mask==0x4000)&&!(a==0x52a&&mask==0x10)&&!(a==0x52c&&mask==0x80)) return 9;
    if(pm_rd(a,&v)) return 1; v=(v&~mask)|val; if(pm_idle()) return 2; R(PWRAP+0xa0)=(1u<<31)|((a>>1)<<16)|v; if(pm_rd(a,&c)) return 3; return (c&mask)==val?0:4; }
static int touch_up(void){ u32 v=0; u8 c[6];
    if(pm_rd(0x100,&v)||(v&0xff)!=0x23) return 1;
    p_mode0(46);p_mode0(35);p_low(46);p_low(35);
    if(pm_set(0x532,0xe0,0xc0)||pm_set(0x538,0xe0,0x60)||pm_set(0x50c,0x8000,0x8000)||pm_set(0x536,0x8000,0x8000)) return 2;
    wait_ms(30); p_in(GP_SDA);p_in(GP_SCL);p_mode0(GP_SDA);p_mode0(GP_SCL); wait_ms(20);
    p_low(35); wait_ms(2); p_high(46); wait_ms(6); p_low(35); wait_ms(50); p_in(35); wait_ms(60);
    if(gt_rd(0x8047,c,6)) return 3; BOX(B_MAXX)=c[1]|(c[2]<<8); BOX(B_MAXY)=c[3]|(c[4]<<8); return 0; }
/* ---- microSD card, read only ---- */
static void sd_us(u32 n){ gt_us(n); }
#define SM(o) R(0x11240000UL+(o))
#include "giza_sd.h"
static struct giza_sd sd;
#ifdef EMU
static int fs_rd(u32 l,u32 n,u32*b){ for(u32 i=0;i<n*128;i++) b[i]=R(0xA0000000UL+(u64)l*512+4*i); return 0; }
static int card_up(void){ return 0; }
#else
static int fs_rd(u32 l,u32 n,u32*b){ return sd_read(&sd,l,n,b); }
static int card_up(void){ u64 P=0x10005000UL;
    int e=pm_set(0x506,0x4000,0); if(!e) e=pm_set(0x504,0x1000,0); wait_ms(100);
    if(!e) e=pm_set(0x52c,0x80,0x80); if(!e) e=pm_set(0x52a,0x10,0x10); if(!e) e=pm_set(0x506,0x4000,0x4000); if(!e) e=pm_set(0x504,0x1000,0x1000); if(e) return 10+e; wait_ms(50);
    R(0x10000070)=R(0x10000070)&~((7u<<8)|(1u<<15)); R(0x10000004)=1u<<13; R(0x1000108c)=1u<<4; gt_us(100);
    for(u32 p=121;p<=126;p++){ u64 a=P+0x600+((p/5)<<4); u32 sh=3*(p%5); R(a)=(R(a)&~(7u<<sh))|(1u<<sh); }
    R(P+0xc84)=1u<<4; R(P+0xc74)=1u<<4; R(P+0xc94)=1u<<4; R(P+0xc88)=(1u<<8)|(1u<<9); R(P+0xc84)=1u<<10;
    R(P+0xca8)=0x3333u; R(P+0xca4)=0x4444u; R(P+0xc74)=(1u<<8)|(1u<<9); R(P+0xc78)=1u<<10; wait_ms(5);
    e=sd_start(&sd); if(!e) e=sd_clock(1,0); return e; }
#endif
#include "giza_fat.h"
static struct giza_file file; static u32 fbuf[1024] __attribute__((aligned(16)));
#include "layout.h"   /* LOAD ENTRY BOOTARGS BLOB_LEN BLOB_SUM KMEM_LO KMEM_HI VIDEO_OFF */
#ifndef GICD
#define GICD 0x10221000UL
#define GICC 0x10222000UL
#endif
#define PLOG 0x44510000UL
#define WR(n,v) __asm__ volatile("msr " #n ", %0"::"r"((u64)(v)))
#define ISB() __asm__ volatile("isb")
#define DSB() __asm__ volatile("dsb sy")
#define HCR_BASE ((1UL<<31)|(1UL<<4)|(1UL<<3))
static void cache_range(u64 a,u64 n){ DSB(); for(u64 p=a&~63UL;p<a+n;p+=64) __asm__ volatile("dc civac, %0"::"r"(p)); DSB(); }
static void wdt_off(void){ R(WDT+0)=0x22000000u|(R(WDT+0)&0xfeu); R(WDT+8)=0x1971; }
static void reboot(void){ R(WDT+0)=0x22000000u|0x14u; R(WDT+0x14)=0x1209; for(;;) __asm__ volatile("wfi"); }
extern char hyp_vectors[] __attribute__((visibility("hidden")));
void enter_el1(u64 pc,u64 x0) __attribute__((noreturn));
void drop_plain(u64 pc,u64 x0) __attribute__((noreturn));
static u32 secs,ticks,fatal,beat,stale;
static void gic_on(u32 irq){ R(GICD+0x100)=1u<<irq; }
static void gic_off(u32 irq){ R(GICD+0x180)=1u<<irq; DSB(); }
static void pad(void){ while(cx<W/8-2) ch(' '); cx=0; cy++; }
static void overlay(u64 *x,u64 pc,u64 spsr){
    int os=S,ox=cx,oy=cy; u32 of=fg; S=1; cx=0; cy=H/16-5; fg=0xff00ffff;
    s_("-- giza monitor "); dec(secs); s_("s  ticks "); dec(ticks); s_(beat?"  menu stopped":"  restart at 300s"); pad();
    s_("pc "); hex(pc); s_(" lr "); hex(x[30]); s_(" psr "); hex(spsr); pad();
    s_("last fault: why "); hex(SR(esr_el1)); s_(" at "); hex(SR(elr_el1)); s_(" addr "); hex(SR(far_el1)); pad();
    S=os; cx=ox; cy=oy; fg=of;
}
/* x[0..30] = interrupted registers. kind: 0 sync, 1 irq/other */
void hyp_trap(u64 *x,u64 kind){
    u64 pc=SR(elr_el2),spsr=SR(spsr_el2);
    if(kind){
        u32 iar=R(GICC+0xc), id=iar&0x3ff;
        if(id==30){ gic_off(30); ticks++; WR(hcr_el2,HCR_BASE|(1UL<<6)); ISB(); }   /* kernel timer -> virtual FIQ */
        else if(id==26){ WR(cnthp_tval_el2,SR(cntfrq_el0)); ISB(); secs++; if(secs==15) R(OVL+0x30)=R(OVL+0x30)&~0x100u; /* fallback: turn per-pixel alpha off */ R(WDT+8)=0x1971;
            u32 b=BOX(B_BEAT); if(b!=beat){beat=b;stale=0;} else stale++;      /* menu alive: stay out of the way */
            if(!b||stale>20) overlay(x,pc,spsr); if(stale>=(b?120:300)) reboot(); }
        if(id<1020) R(GICC+0x10)=iar;
        return;
    }
    u64 esr=SR(esr_el2); u32 iss=esr&0x1ffffff;
    if((esr>>26)==0x18){
        u32 key=iss&0x3ffc1e, rt=(iss>>5)&31; int rd=iss&1;  /* op0,op2,op1,CRn,CRm */
        #define KEY(op2) ((3u<<20)|((op2)<<17)|(3u<<14)|(14u<<10)|(2u<<1))
        u64 v=rt==31?0:x[rt]; int hit=1;
        if(key==KEY(0u)){ if(rd) v=(u64)(long)(int)SR(cntp_tval_el0); else WR(cntp_tval_el0,v); }
        else if(key==KEY(1u)){ if(rd) v=SR(cntp_ctl_el0); else WR(cntp_ctl_el0,v); }
        else if(key==KEY(2u)){ if(rd) v=SR(cntp_cval_el0); else WR(cntp_cval_el0,v); }
        else hit=0;
        if(hit){
            if(rd){ if(rt!=31) x[rt]=v&(key==KEY(0u)?0xffffffffUL:~0UL); }
            else { ISB(); WR(hcr_el2,HCR_BASE); ISB(); gic_on(30); }
            WR(elr_el2,pc+4); return;
        }
    }
    if(!fatal++){ S=1; cx=0; cy=H/16-9; fg=0xff4040ff; s_("MONITOR TRAP why "); hex(esr); s_(" pc "); hex(pc); s_(" addr "); hex(SR(far_el2)); pad(); overlay(x,pc,spsr); }
    WR(elr_el2,pc+4);
}
static void die(const char*m){ fg=0xff4040ff; s_(m); s_("\nrestarting in 60 s\n"); wait_ms(60000); reboot(); }
/* LZ4 block decoder; caches are off, so copy 8 bytes at a time where alignment allows */
#define B(a) (*(volatile u8*)(u64)(a))
static void cpy(u64 d,u64 s,u64 n,int far){
    if(far && n>=16 && ((d^s)&7)==0){ while(d&7){B(d++)=B(s++);n--;} for(;n>=8;n-=8,d+=8,s+=8) *(volatile u64*)d=*(volatile u64*)s; }
    while(n--) B(d++)=B(s++);
}
static int unlz4(u64 s,u64 sl,u64 d,u64 dl){
    u64 se=s+sl,d0=d,de=d+dl; u32 nk=0;
    while(s<se){
        u32 t=B(s++); u64 n=t>>4; if(n==15){u8 c; do{c=B(s++);n+=c;}while(c==255&&s<se);}
        if(n>se-s||n>de-d) return 1; cpy(d,s,n,1); d+=n; s+=n; if(s>=se) break;
        u64 o=B(s)|((u64)B(s+1)<<8); s+=2; n=t&15; if(n==15){u8 c; do{c=B(s++);n+=c;}while(c==255&&s<se);} n+=4;
        if(!o||o>d-d0||n>de-d) return 1; cpy(d,d-o,n,o>=8); d+=n;
        if(!(++nk&0xffff)) R(WDT+8)=0x1971;
    }
    return d!=de;
}
void cmain(u64 dt,u64 image){
    wdt_off();
    u32 on=R(OVL+0x2c),len=0;
    for(int i=0;i<4&&!fb;i++) if(on&(1u<<i)){ u64 a=R(OVL+0xf40+i*0x20);u32 p=R(OVL+0x44+i*0x20)&0xffff; if(p>=W*4&&p<=8192&&ok(a,p*H)){fb=a;pitch=p;} }
    if(!fb){const u32*p=dt_prop(dt,"chosen","atag,videolfb",&len); if(p&&len>=8){u64 a=(u64)p[0]|((u64)p[1]<<32); if(ok(a,W*H*4)){fb=a;pitch=W*4;}}}
    if(!fb){fb=0x98600000UL;pitch=3200;}
    for(u32 y=0;y<H;y++) for(u32 x=0;x<W;x++) px(x,y,0xff000000u);
    int el=SR(CurrentEL)>>2;
    fg=0xff00ff00; s_("GIZA LOADER\n"); fg=0xffffffff; s_("level "); dec(el); s_("  screen "); hex(fb); ch('\n');
    if(R(PLOG)==0x46554e4bu){   /* crash log the kernel left before the last restart */
        u32 o=R(PLOG+20),n=R(PLOG+24); R(PLOG)=0;
        fg=0xff00ffff; s_("\nlast crash log:\n"); S=1; cy=9; fg=0xffc0c0c0;
        if(o<0x4000&&n&&o+n<=0x4000) for(u32 i=0;i<n&&cy<H/16-3;i++){ u32 w=R(PLOG+((o+i)&~3u)); char c=(char)(w>>(8*((o+i)&3))); if(!c) break; ch(c); }
        s_("\n\n(continuing in 20 s)"); wait_ms(20000); S=2;
        for(u32 y=0;y<H;y++) for(u32 x=0;x<W;x++) px(x,y,0xff000000u); cx=cy=0; fg=0xffffffff;
    } else R(PLOG)=0;
    u64 src=image+0x20000; u32 sum=0;
    s_("checking kernel... "); for(u64 i=0;i<((Z_LEN+3)&~3UL);i+=4) sum+=R(src+i);
    if(sum!=Z_SUM){ hex(sum); die("\nkernel copy is damaged"); } s_("ok\n");
    s_("testing memory... "); u32 bad=0;
    for(u64 a=KMEM_LO;a<KMEM_HI;a+=0x100000) R(a+0x40)=(u32)(a>>8)^0x5a5a5a5au; DSB();
    for(u64 a=KMEM_LO;a<KMEM_HI;a+=0x100000) if(R(a+0x40)!=((u32)(a>>8)^0x5a5a5a5au)){ if(!bad) {s_("bad at "); hex(a);} bad++; }
    if(bad||traps) die("\nmemory test failed"); s_("ok\n");
    s_("unpacking kernel and iPadOS files... "); cache_range(KMEM_LO,KMEM_HI-KMEM_LO);
if(unlz4(src,Z_LEN,LOAD,BLOB_LEN)) die("\nunpack failed");
    sum=0; for(u64 i=0;i<BLOB_LEN;i+=4) sum+=R(LOAD+i); if(sum!=BLOB_SUM) die("\nunpacked data is wrong");
    volatile u64*v=(volatile u64*)(BOOTARGS+VIDEO_OFF); v[0]=fb; v[2]=pitch;
    cache_range(LOAD,BLOB_LEN); __asm__ volatile("ic iallu; dsb sy; isb"); s_("ok\n");
    for(u32 i=0;i<256;i++) BOX(i)=0;
    u32 te=touch_up();
#ifdef EMU
    BOX(B_MODE)=2; BOX(B_MAXX)=W; BOX(B_MAXY)=H;
#else
    BOX(B_MODE)=te?0:1;
#endif
    BOX(B_FB)=fb; BOX(B_PITCH)=pitch; BOX(B_MAGIC)=GBOX_MAGIC; cache_range(GBOX,256);
#ifdef CARDROOT
    s_("microSD card... "); int ce=card_up(); if(ce){ dec(ce); die("\ncard did not start. Is it in the slot?"); }
    ce=fat_find("IPADOS.IMG",&file,fbuf);
#ifndef EMU
    if(ce){ s_("trying slow speed... "); sd_clock(0,0); ce=fat_find("IPADOS.IMG",&file,fbuf); }
#endif
    if(ce){ int k=ce; u8*q=(u8*)fbuf; s_("\ncard MB "); dec(sd.blocks/2048); s_(" last error "); dec(sd.lasterr); s_(" retries "); dec(sd.retries); ch('\n');
        for(u32 sec=0;sec<2;sec++){ k=fs_rd(sec,1,fbuf); s_("sector "); dec(sec); s_(" code "); dec(k); s_(" starts "); for(int i=0;i<4;i++){ hex(fbuf[i]); ch(' '); } s_("\n  mark "); hex(fbuf[127]>>16); ch('\n'); if(!sec) for(int i=0;i<4;i++){ s_("  part "); hex(q[450+16*i]); s_(" at "); dec(f_32(q+454+16*i)); s_(" size "); dec(f_32(q+458+16*i)); ch('\n'); } }
        u32 c0=0; fs_rd(0,1,fbuf); for(int i=0;i<4&&!c0;i++) c0=f_32(q+454+16*i); if(c0&&c0<sd.blocks&&!fs_rd(c0,1,fbuf)){ s_("first part "); for(int i=0;i<4;i++){ hex(fbuf[i]); ch(' '); } ch('\n'); } }
    if(ce==1) die("\nno FAT32 or exFAT found. Please send a photo of this"); if(ce==2) die("\nIPADOS.IMG is not on the card"); if(ce){ dec(ce); die("\ncould not read IPADOS.IMG"); }
    if(fs_rd(file.x[0].lba+2,1,fbuf)||((fbuf[0]&0xffff)!=0x2b48&&(fbuf[0]&0xffff)!=0x5848)) die("\nIPADOS.IMG is damaged, copy it again");
    dec(file.bytes>>20); s_(" MB iPadOS disk found\n");
#ifdef EMU
    BOX(B_CARD)=2;
#else
    BOX(B_CARD)=1;
#endif
    BOX(B_CARD+1)=sd.hc; BOX(B_CARD+2)=sd.blocks; BOX(B_CARD+3)=sd.rca; BOX(B_CARD+4)=(u32)file.bytes; BOX(B_CARD+5)=(u32)(file.bytes>>32); BOX(B_CARD+6)=file.next;
    for(u32 i=0;i<file.next;i++){ BOX(B_CARD+8+2*i)=file.x[i].lba; BOX(B_CARD+9+2*i)=file.x[i].n; }
    cache_range(GBOX,1024);
#endif
    if(te){ s_("touch: not available, step "); dec(te); ch('\n'); } else s_("touch screen... ok\n");
    fg=0xff00ff00; s_("\nstarting Apple's kernel...\n"); fg=0xffffffff; wait_ms(3000);
    if(el!=2) drop_plain(ENTRY,BOOTARGS);
    WR(vbar_el2,hyp_vectors); WR(hcr_el2,HCR_BASE);
    WR(cnthctl_el2,1);                       /* counter readable, EL1 physical timer trapped to us */
    WR(cntvoff_el2,0); WR(cptr_el2,0x33ff); WR(hstr_el2,0); WR(vttbr_el2,0);
    WR(mdcr_el2,(SR(pmcr_el0)>>11)&31); WR(vpidr_el2,SR(midr_el1)); WR(vmpidr_el2,SR(mpidr_el1));
    WR(sctlr_el1,0x30d00800); WR(cntp_ctl_el0,0);
    R(GICD+0x180)=0xffffffffu; for(u32 i=32;i<256;i+=32) R(GICD+0x180+i/8)=0xffffffffu;  /* all off */
    R(GICD+0x418)=0xa0a0a0a0u; R(GICD+0x41c)=0xa0a0a0a0u;
    R(GICD)=1; R(GICC+4)=0xff; R(GICC)=1; gic_on(26); gic_on(30);
    WR(cnthp_tval_el2,SR(cntfrq_el0)); WR(cnthp_ctl_el2,1); DSB(); ISB();
    enter_el1(ENTRY,BOOTARGS);
}
