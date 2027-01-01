/* Goodix GT9xx over a hand-toggled two-wire bus (MT8163 GPIO). Needs u8/u32/u64, GP(off) register access, gt_us(n). */
#define GP_SDA 75
#define GP_SCL 76
#define GREG(off,p) GP((off)+(((p)>>4)<<4))
static void p_mode0(u32 p){ u32 o=0x600+((p/5)<<4), sh=3*(p%5); GP(o)=GP(o)&~(7u<<sh); }
static void p_low(u32 p){ GREG(0x400+8,p)=1u<<(p&15); GREG(0+4,p)=1u<<(p&15); }
static void p_high(u32 p){ GREG(0x400+4,p)=1u<<(p&15); GREG(0+4,p)=1u<<(p&15); }
static void p_in(u32 p){ GREG(0+8,p)=1u<<(p&15); }
static u32 p_get(u32 p){ return (GREG(0x500,p)>>(p&15))&1; }
#define GT_T 3
static void sda(int v){ if(v) p_in(GP_SDA); else p_low(GP_SDA); }
static void scl(int v){ if(!v){p_low(GP_SCL);return;} p_in(GP_SCL); for(u32 i=0;i<500;i++){ if(p_get(GP_SCL)) return; gt_us(1);} }
static void i_start(void){ sda(1);gt_us(GT_T);scl(1);gt_us(GT_T);sda(0);gt_us(GT_T);scl(0);gt_us(GT_T); }
static void i_stop(void){ sda(0);gt_us(GT_T);scl(1);gt_us(GT_T);sda(1);gt_us(GT_T); }
static int i_wr(u8 b){ for(int i=7;i>=0;i--){ sda((b>>i)&1);gt_us(GT_T);scl(1);gt_us(GT_T);scl(0);gt_us(GT_T);} sda(1);gt_us(GT_T);scl(1);gt_us(GT_T);int n=p_get(GP_SDA);scl(0);gt_us(GT_T);return n; }
static u8 i_rd(int ack){ u8 v=0; sda(1); for(int i=0;i<8;i++){ gt_us(GT_T);scl(1);gt_us(GT_T);v=(u8)((v<<1)|p_get(GP_SDA));scl(0);gt_us(GT_T);} sda(!ack);gt_us(GT_T);scl(1);gt_us(GT_T);scl(0);gt_us(GT_T);sda(1); return v; }
#define GT 0x5d
static int gt_rd(u32 reg,u8*b,int n){ i_start(); int e=i_wr(GT<<1)||i_wr((u8)(reg>>8))||i_wr((u8)reg); i_stop(); gt_us(10); if(e) return 1;
    i_start(); if(i_wr((GT<<1)|1)){i_stop();return 2;} for(int i=0;i<n;i++) b[i]=i_rd(i<n-1); i_stop(); gt_us(10); return 0; }
static int gt_wr1(u32 reg,u8 v){ i_start(); int e=i_wr(GT<<1)||i_wr((u8)(reg>>8))||i_wr((u8)reg)||i_wr(v); i_stop(); gt_us(10); return e; }
struct giza_touch { u32 fresh, n; struct { u32 id, x, y; } f[5]; };
/* 1 = new report stored, 0 = nothing new, -1 = bus error */
static int gt_poll(struct giza_touch*t){ u8 st=0,q[40]; if(gt_rd(0x814e,&st,1)) return -1; if(!(st&0x80)) return 0;
    int n=st&15; if(n>5) n=5; if(n&&gt_rd(0x814f,q,n*8)) return -1; gt_wr1(0x814e,0);
    t->n=(u32)n; for(int i=0;i<n;i++){ t->f[i].id=q[i*8]&15; t->f[i].x=q[i*8+1]|((u32)q[i*8+2]<<8); t->f[i].y=q[i*8+3]|((u32)q[i*8+4]<<8); } return 1; }
/* mailbox the loader leaves for the kernel (words) */
#define GBOX 0x44514000UL
enum { B_MAGIC, B_MODE, B_FB, B_PITCH, B_BEAT, B_MAXX, B_MAXY, B_TN=8, B_TXY=9, B_DISK=10 /* first page */, B_DISKPG=11 /* pages, 0 = none */ };
#define GBOX_MAGIC 0x545a4947u
