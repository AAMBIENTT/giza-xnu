/* giza touch test: display, watchdog, touch power rails, touch I2C. No storage access. */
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

/* ---- pins (pinctrl-mt8163.c: 16 per register, set at +4, clear at +8) ---- */
#define PIO 0x10005000UL
#define P_INT 35
#define P_RST 46
#define P_SDA 75
#define P_SCL 76
#define PREG(off,p) (PIO+(off)+(((p)>>4)<<4))
static void p_mode0(u32 p){ u64 a=PIO+0x600+((p/5)<<4); u32 sh=3*(p%5); R(a)=R(a)&~(7u<<sh); }
static void p_low(u32 p){ R(PREG(0x400,p)+8)=1u<<(p&15); R(PREG(0,p)+4)=1u<<(p&15); }   /* drive 0 */
static void p_high(u32 p){ R(PREG(0x400,p)+4)=1u<<(p&15); R(PREG(0,p)+4)=1u<<(p&15); }  /* drive 1 */
static void p_in(u32 p){ R(PREG(0,p)+8)=1u<<(p&15); }                                   /* release */
static u32 p_get(u32 p){ return (R(PREG(0x500,p))>>(p&15))&1; }
static void us(u32 n){ u64 t=now(); while(now()-t<13*n); }
/* ---- power chip, reads plus exactly four writable registers ---- */
#define PWRAP 0x1000d000UL
static int pm_idle(void){ for(u32 i=0;i<2000;i++){ u32 v=R(PWRAP+0xa4); u32 f=(v>>16)&7; if(f==6) R(PWRAP+0xa8)=1; else if(f==0&&((v>>21)&1)) return 0; us(1);} return 1; }
static int pm_rd(u32 a,u32*o){ if(pm_idle()) return 1; R(PWRAP+0xa0)=(a>>1)<<16;
    for(u32 i=0;i<2000;i++){ u32 v=R(PWRAP+0xa4); if(((v>>16)&7)==6){ *o=v&0xffff; R(PWRAP+0xa8)=1; return 0; } us(1);} return 2; }
#define VGP2_EN 0x050C
#define VGP2_V  0x0532
#define VAF_EN  0x0536
#define VAF_V   0x0538
static int pm_set(u32 a,u32 mask,u32 val){ u32 v;
    if(a!=VGP2_EN&&a!=VGP2_V&&a!=VAF_EN&&a!=VAF_V) return 9;
    if(pm_rd(a,&v)) return 1; v=(v&~mask)|val; if(pm_idle()) return 2; R(PWRAP+0xa0)=(1u<<31)|((a>>1)<<16)|v;
    u32 c; if(pm_rd(a,&c)) return 3; return (c&mask)==val?0:4; }
/* ---- two-wire bus, toggled by hand ---- */
#define T 3
static void sda(int v){ if(v) p_in(P_SDA); else p_low(P_SDA); }
static int scl(int v){ if(!v){p_low(P_SCL);return 0;} p_in(P_SCL); for(u32 i=0;i<500;i++){ if(p_get(P_SCL)) return 0; us(1);} return 1; }
static void i_start(void){ sda(1);us(T);scl(1);us(T);sda(0);us(T);scl(0);us(T); }
static void i_stop(void){ sda(0);us(T);scl(1);us(T);sda(1);us(T); }
static int i_wr(u8 b){ for(int i=7;i>=0;i--){ sda((b>>i)&1);us(T);scl(1);us(T);scl(0);us(T);} sda(1);us(T);scl(1);us(T);int n=p_get(P_SDA);scl(0);us(T);return n; }
static u8 i_rd(int ack){ u8 v=0; sda(1); for(int i=0;i<8;i++){ us(T);scl(1);us(T);v=(v<<1)|p_get(P_SDA);scl(0);us(T);} sda(!ack);us(T);scl(1);us(T);scl(0);us(T);sda(1); return v; }
static int i_probe(u8 a){ i_start(); int n=i_wr(a<<1); i_stop(); us(20); return !n; }
#define GT 0x5d
static int gt_rd(u32 reg,u8*b,int n){ i_start(); int e=i_wr(GT<<1)||i_wr(reg>>8)||i_wr(reg&255); i_stop(); us(10); if(e) return 1;
    i_start(); if(i_wr((GT<<1)|1)){i_stop();return 2;} for(int i=0;i<n;i++) b[i]=i_rd(i<n-1); i_stop(); us(10); return 0; }
static int gt_wr1(u32 reg,u8 v){ i_start(); int e=i_wr(GT<<1)||i_wr(reg>>8)||i_wr(reg&255)||i_wr(v); i_stop(); us(10); return e; }
static void reboot(void){ R(WDT+0)=0x22000000u|0x14u; R(WDT+0x14)=0x1209; for(;;); }
static void die(const char*m){ fg=0xff4040ff; s_("\n"); s_(m); s_("\nTake a photo. Restarting in 2 minutes.\n"); wait_ms(120000); reboot(); }
static void box(int x,int y,int w,int h,u32 c){ for(int j=y;j<y+h;j++) for(int i=x;i<x+w;i++) if(i>=0&&i<W&&j>=0&&j<H) px(i,j,c); }
#define PTOP 460
static void canvas(void){ box(0,PTOP,W,H-PTOP,0xff000000u); box(0,PTOP,W,2,0xff808080u); box(0,H-90,W,90,0xff503020u); int a=cx,b=cy; u32 f=fg; cx=20; cy=(H-70)/32; fg=0xffffffff; s_("CLEAR"); cx=a;cy=b;fg=f; }
void cmain(u64 dt){
    R(WDT+0)=0x22000000u|(R(WDT+0)&0xfeu); R(WDT+8)=0x1971;
    u32 on=R(OVL+0x2c),len=0;
    for(int i=0;i<4&&!fb;i++) if(on&(1u<<i)){ u64 a=R(OVL+0xf40+i*0x20);u32 p=R(OVL+0x44+i*0x20)&0xffff; if(p>=W*4&&p<=8192&&ok(a,p*H)){fb=a;pitch=p;} }
    if(!fb){const u32*p=dt_prop(dt,"chosen","atag,videolfb",&len); if(p&&len>=8){u64 a=(u64)p[0]|((u64)p[1]<<32); if(ok(a,W*H*4)){fb=a;pitch=W*4;}}}
    if(!fb){fb=0x98600000UL;pitch=3200;}
    box(0,0,W,H,0xff000000u);
    fg=0xff00ff00; s_("GIZA TOUCH TEST\n"); fg=0xffffffff;
    u32 v=0,a=0,b=0,c=0,d=0;
    if(pm_rd(0x0100,&v)) die("power chip did not answer");
    s_("power chip "); hex(v); pm_rd(VGP2_EN,&a);pm_rd(VGP2_V,&b);pm_rd(VAF_EN,&c);pm_rd(VAF_V,&d);
    s_("\nbefore "); hex(a);ch(' ');hex(b);ch(' ');hex(c);ch(' ');hex(d);ch('\n');
    if((v&0xff)!=0x23) die("unexpected power chip, not touching it");
    /* reset and interrupt low while power comes up */
    p_mode0(P_RST);p_mode0(P_INT); p_low(P_RST);p_low(P_INT);
    int e=pm_set(VGP2_V,0xE0,0xC0); if(!e) e=pm_set(VAF_V,0xE0,0x60); if(!e) e=pm_set(VGP2_EN,0x8000,0x8000); if(!e) e=pm_set(VAF_EN,0x8000,0x8000);
    if(e){ s_("power step failed "); dec(e); die(""); }
    s_("touch power on (3.0 V / 1.8 V)\n"); wait_ms(30);
    p_in(P_SDA);p_in(P_SCL);p_mode0(P_SDA);p_mode0(P_SCL); us(50);
    s_("bus idle levels "); dec(p_get(P_SDA)); dec(p_get(P_SCL)); s_(" (want 11)\n");
    /* address select: INT low at reset release = 0x5d */
    wait_ms(20); p_low(P_INT); wait_ms(2); p_high(P_RST); wait_ms(6); p_low(P_INT); wait_ms(50); p_in(P_INT); wait_ms(60);
    s_("found:"); if(i_probe(0x2c)) s_(" backlight(0x2c)"); int at=i_probe(GT), alt=i_probe(0x14); if(at) s_(" touch(0x5d)"); if(alt) s_(" touch(0x14)"); ch('\n');
    if(!at) die("touch chip not at 0x5d");
    u8 id[8]; for(int i=0;i<8;i++) id[i]=0;
    if(gt_rd(0x8140,id,6)) die("touch chip would not talk");
    s_("chip GT"); for(int i=0;i<4;i++) if(id[i]) ch(id[i]); s_(" firmware "); hex(id[4]|(id[5]<<8));
    u8 cf[6]; gt_rd(0x8047,cf,6); u32 mx=cf[1]|(cf[2]<<8), my=cf[3]|(cf[4]<<8);
    s_("\nconfig v"); dec(cf[0]); s_(" range "); dec(mx); ch('x'); dec(my); s_(" points "); dec(cf[5]&15); ch('\n');
    if(!mx||mx>8192) mx=W; if(!my||my>8192) my=H;
    fg=0xff00ffff; s_("\nDRAW WITH YOUR FINGER BELOW\n"); int row=cy; canvas();
    static const u32 col[5]={0xff00ffffu,0xffffff00u,0xff00ff00u,0xffff00ffu,0xff4080ffu};
    u64 t0=now(); u32 cnt=0,err=0,last=999;
    for(;;){
        u32 sec=(now()-t0)/HZ; if(sec>=300) reboot();
        u8 st=0; if(gt_rd(0x814E,&st,1)){ err++; wait_ms(5); }
        else if(st&0x80){ int n=st&15; u8 q[40]; if(n>5) n=5;
            if(n&&!gt_rd(0x814F,q,n*8)){ cnt++;
                for(int i=0;i<n;i++){ u32 X=q[i*8+1]|(q[i*8+2]<<8),Y=q[i*8+3]|(q[i*8+4]<<8); int sx=X*W/mx,sy=Y*H/my;
                    if(i==0){ cx=0;cy=row; fg=0xffffffff; s_("raw ");dec(X);ch(',');dec(Y);s_("  fingers ");dec(n);s_("   "); }
                    if(sy>=H-90) canvas(); else if(sy>PTOP+8) box(sx-5,sy-5,11,11,col[(q[i*8]&15)%5]); } }
            gt_wr1(0x814E,0); }
        if(sec!=last){ last=sec; cx=0;cy=row+1; fg=0xffc0c0c0; s_("reports ");dec(cnt);s_(" errors ");dec(err);s_(" restart in ");dec(300-sec);s_("s  "); }
        wait_ms(8);
    }
}
