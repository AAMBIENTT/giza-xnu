/* Status program started by Apple's launchd on giza: lists running processes, then reports every 10 s. */
typedef unsigned long u64; typedef long i64;
static i64 sc(u64 n,u64 a,u64 b,u64 c,u64 d,u64 e,u64 f){
    register u64 x16 __asm__("x16")=n,x0 __asm__("x0")=a,x1 __asm__("x1")=b,x2 __asm__("x2")=c,x3 __asm__("x3")=d,x4 __asm__("x4")=e,x5 __asm__("x5")=f; u64 err;
    __asm__ volatile("svc #0x80\n cset %0, cs":"=r"(err),"+r"(x0),"+r"(x1):"r"(x16),"r"(x2),"r"(x3),"r"(x4),"r"(x5):"cc","memory","x6","x7","x8","x9","x10","x11","x12","x13","x14","x15","x17");
    return err?-(i64)x0:(i64)x0; }
static u64 len(const char*s){u64 n=0;while(s[n])n++;return n;}
static int fd; static void p(const char*s){ sc(4,fd,(u64)s,len(s),0,0,0); }
static void num(i64 v){ char b[24]; int i=23; b[i]=0; int neg=v<0; if(neg)v=-v; do{b[--i]='0'+v%10;v/=10;}while(v); if(neg)b[--i]='-'; p(b+i); }
static void show(const char*label,const char*name){ char buf[256]; u64 l=sizeof(buf)-1; for(int i=0;i<256;i++)((volatile char*)buf)[i]=0;
    i64 r=sc(274,(u64)name,len(name),(u64)buf,(u64)&l,0,0); p(label); if(r<0){p("error ");num(-r);}else p(buf); p("\n"); }
__attribute__((used,noreturn)) static void cstart(u64 sp0);
/* The kernel hands over argc/argv at an sp that may not be 16-byte aligned; A53 faults on that. Align it first, as dyld does. */
__attribute__((section(".text.start"),naked,noreturn)) void start(void){
    __asm__ volatile("mov x0, sp\n and x1, x0, #0xfffffffffffffff0\n mov sp, x1\n mov x29, xzr\n mov x30, xzr\n b cstart\n"); }
static unsigned char buf[648*64];
static void procs(void){
    int mib[3]={1,14,0}; u64 l=sizeof(buf); i64 r=sc(202,(u64)mib,3,(u64)buf,(u64)&l,0,0);
    if(r<0){ p("process list failed "); num(-r); p("\n"); return; }
    p("  PID  PARENT  PROGRAM\n");
    for(u64 o=0;o+648<=l;o+=648){ int pid=*(int*)(buf+o+40), ppid=*(int*)(buf+o+560); const char*c=(const char*)buf+o+243;
        p(pid<10?"    ":pid<100?"   ":"  "); num(pid); p("  "); p(ppid<10?"     ":ppid<100?"    ":"   "); num(ppid); p("  "); p(c); p("\n"); }
}
static void cstart(u64 sp0){ (void)sp0;
    fd=sc(5,(u64)"/dev/console",2,0,0,0,0); if(fd<0) fd=1;
    i64 tv[2]={3,0}; sc(93,0,0,0,0,(u64)tv,0);
    p("\n*** GIZA STATUS ***  started by launchd, my process id is "); num(sc(20,0,0,0,0,0,0)); p("\n");
    show("system:   ","kern.ostype"); show("release:  ","kern.osrelease"); show("model:    ","hw.model"); p("\n"); procs(); p("\n");
    for(i64 t=1;;t++){ i64 w[2]={10,0}; sc(93,0,0,0,0,(u64)w,0); p("system up, "); num(t*10); p(" seconds\n"); }
}
