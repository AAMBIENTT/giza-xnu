/* Touch menu for giza. Draws its own buttons through /dev/giza and runs Apple's iPadOS programs when tapped. */
typedef unsigned int u32; typedef unsigned long u64; typedef long i64; typedef unsigned char u8;
#include "font.h"
static u64 r1;
static i64 sc(u64 n,u64 a,u64 b,u64 c,u64 d,u64 e,u64 f){
    register u64 x16 __asm__("x16")=n,x0 __asm__("x0")=a,x1 __asm__("x1")=b,x2 __asm__("x2")=c,x3 __asm__("x3")=d,x4 __asm__("x4")=e,x5 __asm__("x5")=f; u64 err;
    __asm__ volatile("svc #0x80\n cset %0, cs":"=r"(err),"+r"(x0),"+r"(x1):"r"(x16),"r"(x2),"r"(x3),"r"(x4),"r"(x5):"cc","memory","x6","x7","x8","x9","x10","x11","x12","x13","x14","x15","x17");
    r1=x1; return err?-(i64)x0:(i64)x0; }
#define SC(n,a,b,c) sc(n,(u64)(a),(u64)(b),(u64)(c),0,0,0)
__attribute__((used,noreturn)) static void cstart(void);
__attribute__((section(".text.start"),naked,noreturn)) void start(void){
    __asm__ volatile("mov x0, sp\n and x1, x0, #0xfffffffffffffff0\n mov sp, x1\n mov x29, xzr\n mov x30, xzr\n b cstart\n"); }
void *memset(void*d,int c,u64 n){ volatile u8*p=d; while(n--)*p++=(u8)c; return d; }
void *memcpy(void*d,const void*s,u64 n){ volatile u8*p=d; const u8*q=s; while(n--)*p++=*q++; return d; }
static u64 len(const char*s){u64 n=0;while(s[n])n++;return n;}
static void nap(int ms){ i64 tv[2]={ms/1000,(ms%1000)*1000}; sc(93,0,0,0,0,(u64)tv,0); }

/* ---- drawing ---- */
#define W 800
#define TOP 400
#define H 1280
#define LINES 13
#define COLS 49
#define PY (TOP+56)
#define BY 888
#define BLACK 0xff000000u
#define WHITE 0xffffffffu
#define NAVY 0xff5a3018u
#define GREY 0xff3a3230u
#define LIT 0xffd08030u
#define CYAN 0xffffff00u
#define GREEN 0xff60e060u
static int fd; static u32 strip[W*32];
static void put(int x,int y,int n,const u32*src){ sc(154,fd,(u64)src,(u64)n*4,(u64)y*3200+(u64)x*4,0,0); }
static void rect(int x,int y,int w,int h,u32 c){
    if(x<0){w+=x;x=0;} if(y<TOP){h-=TOP-y;y=TOP;} if(x+w>W)w=W-x; if(y+h>H)h=H-y; if(w<=0||h<=0) return;
    int rows=w==W?32:1; for(int i=0;i<w*rows;i++) strip[i]=c;
    while(h>0){ int k=h<rows?h:rows; put(x,y,w*k,strip); y+=k; h-=k; } }
static void text(int x,int y,const char*s,int n,int pad,u32 f,u32 b){   /* 16x32 letters */
    int w=(n>pad?n:pad)*16; if(w>W-x) w=W-x;
    for(int r=0;r<16;r++){ for(int i=0;i<w;i++){ int k=i/16; char c=k<n?s[k]:' '; if(c<32||c>126) c='?'; strip[i]=(font[c-32][r]>>(7-(i&15)/2))&1?f:b; }
        put(x,y+2*r,w,strip); put(x,y+2*r+1,w,strip); } }
/* ---- output panel ---- */
static char ln[LINES][COLS+1]; static u8 lc[LINES]; static int nl,col; static u8 tone;
static void show(void){ static const u32 cs[3]={WHITE,GREEN,CYAN}; for(int i=0;i<LINES;i++) text(8,PY+i*32,ln[i],(int)len(ln[i]),COLS,cs[lc[i]],BLACK); }
static void wipe(void){ for(int i=0;i<LINES;i++) ln[i][0]=0; nl=col=0; }
static void nline(void){ if(nl==LINES-1){ for(int i=1;i<LINES;i++){ memcpy(ln[i-1],ln[i],COLS+1); lc[i-1]=lc[i]; } } else nl++; ln[nl][0]=0; col=0; }
static void oc(char c){ if(c=='\n'){ nline(); return; } if(c=='\t') c=' '; if(c<32) return; if(col==COLS) nline(); lc[nl]=tone; ln[nl][col++]=c; ln[nl][col]=0; }
static void o(const char*s){ while(*s) oc(*s++); }
static void on(i64 v){ char b[24]; int i=23; b[i]=0; int neg=v<0; if(neg)v=-v; do{b[--i]='0'+v%10;v/=10;}while(v); if(neg)b[--i]='-'; o(b+i); }
/* ---- run one of Apple's programs, output into the panel ---- */
static const char*const envp[]={"PATH=/usr/bin:/bin:/usr/sbin:/sbin","HOME=/private/var/root",0};
static int run(const char*const*av){
    tone=1; o("$"); for(int i=0;av[i];i++){ o(" "); o(av[i]); } o("\n"); tone=0; show();
    i64 rd=SC(42,0,0,0); int wr=(int)r1; if(rd<0){ o("pipe failed\n"); return -1; }
    i64 pid=SC(2,0,0,0);
    if(pid>=0&&r1==1){
        SC(90,wr,1,0); SC(90,wr,2,0); SC(6,0,0,0); SC(5,"/dev/null",0,0); SC(6,rd,0,0); SC(6,wr,0,0); SC(6,fd,0,0);
        i64 e=SC(59,av[0],av,envp); char m[]="could not start, error 000\n"; e=-e; m[23]+=e/100; m[24]+=e/10%10; m[25]+=e%10; SC(4,1,m,27); SC(1,127,0,0); }
    SC(6,wr,0,0);
    if(pid<0){ o("fork failed "); on(-pid); o("\n"); SC(6,rd,0,0); return -1; }
    SC(92,rd,4,4); char b[256]; int idle=0;
    for(;;){ i64 n=SC(3,rd,b,sizeof b); if(n>0){ for(i64 i=0;i<n;i++) oc(b[i]); idle=0; }
        else if(n==-35){ if(++idle>1000){ SC(37,pid,9,0); o("(stopped after 10 s)\n"); break; } nap(10); } else break; }
    SC(6,rd,0,0); int st=0; sc(7,(u64)pid,(u64)&st,0,0,0,0);
    if(st){ if(col) o("\n"); tone=2; o((st&127)?"stopped by signal ":"exit code "); on((st&127)?(st&127):(st>>8)&255); o("\n"); tone=0; }
    show(); return st; }
#define RUN(...) ({ static const char*const a_[]={__VA_ARGS__,0}; run(a_); })
/* ---- small built-ins (the ramdisk has no ps or ls) ---- */
static u8 pb[648*64];
static void procs(void){ static const int mib[3]={1,14,0}; u64 l=sizeof pb; i64 r=sc(202,(u64)mib,3,(u64)pb,(u64)&l,0,0); if(r<0){ o("error "); on(-r); return; }
    tone=2; o("  PID PARENT  PROGRAM\n"); tone=0;
    for(u64 i=0;i+648<=l;i+=648){ int p=*(int*)(pb+i+40),q=*(int*)(pb+i+560); o(p<10?"    ":p<100?"   ":"  "); on(p); o(q<10?"      ":q<100?"     ":"    "); on(q); o("  "); o((char*)pb+i+243); o("\n"); } }
static void list(const char*d){ static u8 b[4096] __attribute__((aligned(8))); u64 base=0; i64 f=SC(5,d,0,0); tone=2; o(d); o(" has: "); tone=0; if(f<0){ o("error "); on(-f); o("\n"); return; }
    for(;;){ i64 n=sc(344,(u64)f,(u64)b,sizeof b,(u64)&base,0,0); if(n<=0) break; for(i64 i=0;i<n;){ u32 rl=*(unsigned short*)(b+i+16); if(!rl) break; const char*nm=(const char*)b+i+21; if(nm[0]>' '&&nm[0]<127&&nm[0]!='.'){ o(nm); o("  "); } i+=rl; } }
    SC(6,f,0,0); o("\n"); }
/* ---- buttons ---- */
struct btn { short x,y,w,h; const char*t; };
static void draw(const struct btn*b,u32 c){ rect(b->x+4,b->y+4,b->w-8,b->h-8,c); int n=(int)len(b->t); text(b->x+(b->w-n*16)/2,b->y+(b->h-32)/2,b->t,n,0,WHITE,c); }
static const struct btn menu[]={ {0,BY,400,98,"iPadOS version"},{400,BY,400,98,"Calculator"},{0,BY+98,400,98,"Processes"},{400,BY+98,400,98,"Disks"},
    {0,BY+196,400,98,"Files"},{400,BY+196,400,98,"Edit text"},{0,BY+294,400,98,"Draw"},{400,BY+294,400,98,"Restart"} };
#define K(c,r,t) {(c)*200,BY+(r)*78,200,78,t}
static const struct btn calc[]={ K(0,0,"7"),K(1,0,"8"),K(2,0,"9"),K(3,0,"/"),K(0,1,"4"),K(1,1,"5"),K(2,1,"6"),K(3,1,"*"),K(0,2,"1"),K(1,2,"2"),K(2,2,"3"),K(3,2,"-"),K(0,3,"C"),K(1,3,"0"),K(2,3,"="),K(3,3,"+"),{0,BY+312,800,78,"Back"} };
static const struct btn paint[]={ {0,1190,400,90,"Clear"},{400,1190,400,90,"Back"} };
static const struct btn*cur; static int ncur,view;
static void screen(int v){ view=v; cur=v==0?menu:v==1?calc:paint; ncur=v==0?8:v==1?17:2;
    rect(0,TOP,W,H-TOP,BLACK);
    rect(0,TOP,W,48,NAVY); const char*t=v==2?"Draw with your fingers":v==1?"Calculator: Apple's /bin/expr":"iPadOS 13.1 programs on a Fire HD 8"; text(16,TOP+8,t,(int)len(t),0,WHITE,NAVY);
    for(int i=0;i<ncur;i++) draw(cur+i,GREY); if(v!=2) show(); }
static char ex[40]; static int ne;
static int isop(char c){ return c=='+'||c=='-'||c=='*'||c=='/'; }
static void calckey(char k){
    if(k=='C'){ ne=0; ex[0]=0; wipe(); o("Tap numbers, then =\n"); show(); return; }
    if(k=='='){ static char w[80]; static const char*av[24]; int n=0,j=0; av[n++]="/bin/expr";
        for(int i=0;i<ne&&n<22;){ av[n++]=w+j; if(isop(ex[i])) w[j++]=ex[i++]; else while(i<ne&&!isop(ex[i])) w[j++]=ex[i++]; w[j++]=0; }
        av[n]=0; if(n>1){ if(col) o("\n"); run(av); } ne=0; ex[0]=0; return; }
    if(ne<30){ if(isop(k)&&(!ne||isop(ex[ne-1]))) return; ex[ne++]=k; ex[ne]=0; }
    if(col) { col=0; ln[nl][0]=0; } tone=2; o(ex); tone=0; show(); }
static void press(int i){
    if(view==1){ if(i==16){ wipe(); screen(0); } else calckey(calc[i].t[0]); return; }
    if(view==2){ if(i==0) rect(0,TOP+48,W,1190-TOP-48,BLACK); else screen(0); return; }
    wipe();
    switch(i){
    case 0: RUN("/usr/bin/sed","-n","s/<[^>]*>//gp","/System/Library/CoreServices/SystemVersion.plist"); break;
    case 1: screen(1); calckey('C'); return;
    case 2: procs(); break;
    case 3: RUN("/sbin/mount"); break;
    case 4: { static int rw; if(!rw){ if(RUN("/System/Library/Filesystems/hfs.fs/Contents/Resources/mount_hfs","-o","update,rw","/dev/md0","/")) break; rw=1; } }      /* the in-memory disk, never the tablet's storage */
            RUN("/bin/mkdir","/tmp/demo"); RUN("/bin/ln","/hello.txt","/tmp/demo/one.txt"); RUN("/bin/mv","/tmp/demo/one.txt","/tmp/demo/two.txt");
            list("/tmp/demo"); RUN("/bin/rm","-r","/tmp/demo"); list("/"); break;
    case 5: RUN("/usr/bin/sed","s/an Amazon Fire HD 8/a three dollar tablet/","/hello.txt"); break;
    case 6: screen(2); return;
    case 7: o("Restarting...\n"); show(); nap(500); SC(55,0,0,0); o("the kernel said no\n"); break; }
    show(); }
struct touch { u32 fresh,n; struct { u32 id,x,y; } f[5]; };
static void cstart(void){
    fd=(int)SC(5,"/dev/giza",2,0); if(fd<0){ i64 c=SC(5,"/dev/console",1,0); SC(4,c,"menu: no /dev/giza\n",19); nap(5000); SC(1,1,0,0); }
    wipe(); tone=1; o("Ready. Tap a button.\n"); tone=0; rect(0,TOP,W,H-TOP,BLACK); screen(0);
    static const u32 pc[5]={0xff00ffffu,0xffffff00u,0xff00ff00u,0xffff00ffu,0xff4080ffu}; int held=-1,down=0;
    for(;;){ struct touch t; if(SC(3,fd,&t,sizeof t)!=sizeof t){ nap(50); continue; } if(!t.fresh) continue;
        if(t.n&&!down){ down=1; for(int i=0;i<ncur;i++) if((int)t.f[0].x>=cur[i].x&&(int)t.f[0].x<cur[i].x+cur[i].w&&(int)t.f[0].y>=cur[i].y&&(int)t.f[0].y<cur[i].y+cur[i].h){ held=i; draw(cur+i,LIT); } }
        else if(!t.n&&down){ down=0; if(held>=0){ int h=held; held=-1; draw(cur+h,GREY); press(h); } }
        if(view==2&&held<0) for(u32 i=0;i<t.n&&i<5;i++){ int x=(int)t.f[i].x,y=(int)t.f[i].y; if(y>TOP+56&&y<1182) rect(x-5,y-5,11,11,pc[t.f[i].id%5]); } } }
