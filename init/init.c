/* First userspace program on giza: runs as pid 1, talks to Darwin with real Mach-O syscalls. */
typedef unsigned long u64; typedef long i64;
static i64 sc(u64 n,u64 a,u64 b,u64 c,u64 d,u64 e,u64 f){
    register u64 x16 __asm__("x16")=n,x0 __asm__("x0")=a,x1 __asm__("x1")=b,x2 __asm__("x2")=c,x3 __asm__("x3")=d,x4 __asm__("x4")=e,x5 __asm__("x5")=f; u64 err;
    __asm__ volatile("svc #0x80\n cset %0, cs":"=r"(err),"+r"(x0),"+r"(x1):"r"(x16),"r"(x2),"r"(x3),"r"(x4),"r"(x5):"cc","memory","x6","x7","x8","x9","x10","x11","x12","x13","x14","x15","x17");
    return err?-(i64)x0:(i64)x0; }
static i64 do_fork(int*child){ register u64 x16 __asm__("x16")=2,x0 __asm__("x0")=0,x1 __asm__("x1")=0; u64 err;
    __asm__ volatile("svc #0x80\n cset %0, cs":"=r"(err),"+r"(x0),"+r"(x1):"r"(x16):"cc","memory","x2","x3","x4","x5","x6","x7","x8","x9","x10","x11","x12","x13","x14","x15","x17");
    *child=(x1!=0); return err?-(i64)x0:(i64)x0; }
static u64 len(const char*s){u64 n=0;while(s[n])n++;return n;}
static int fd; static void p(const char*s){ sc(4,fd,(u64)s,len(s),0,0,0); }
static void num(i64 v){ char b[24]; int i=23; b[i]=0; int neg=v<0; if(neg)v=-v; do{b[--i]='0'+v%10;v/=10;}while(v); if(neg)b[--i]='-'; p(b+i); }
static void run(const char*const*argv){
    static const char*const envp[]={"PATH=/bin:/usr/bin:/sbin:/usr/sbin","HOME=/",0};
    p("\n$"); for(int i=0;argv[i];i++){ p(" "); p(argv[i]); } p("\n");
    int child; i64 r=do_fork(&child);
    if(r<0){ p("fork failed "); num(-r); p("\n"); return; }
    if(child){ r=sc(59,(u64)argv[0],(u64)argv,(u64)envp,0,0,0); p("exec failed "); num(-r); p("\n"); sc(1,111,0,0,0,0,0); }
    int st=0; r=sc(7,(u64)r,(u64)&st,0,0,0,0);
    if(st&0x7f){ p("[killed by signal "); num(st&0x7f); p("]\n"); } else { p("[finished, exit code "); num((st>>8)&0xff); p("]\n"); }
}
static void show(const char*label,const char*name){ char buf[256]; u64 l=sizeof(buf)-1; for(int i=0;i<256;i++)((volatile char*)buf)[i]=0;
    i64 r=sc(274,(u64)name,len(name),(u64)buf,(u64)&l,0,0); p(label); if(r<0){p("error ");num(-r);}else p(buf); p("\n"); }
__attribute__((used,noreturn)) static void cstart(u64 sp0);
/* The kernel hands over argc/argv at an sp that may not be 16-byte aligned; A53 faults on that. Align it first, as dyld does. */
__attribute__((section(".text.start"),naked,noreturn)) void start(void){
    __asm__ volatile("mov x0, sp\n and x1, x0, #0xfffffffffffffff0\n mov sp, x1\n mov x29, xzr\n mov x30, xzr\n b cstart\n"); }
static void cstart(u64 sp0){
    fd=sc(5,(u64)"/dev/console",2,0,0,0,0); if(fd<0) fd=0;
    for(int i=0;i<3;i++) if(i!=fd) sc(90,fd,i,0,0,0,0);
    p("\n\n*** HELLO FROM USERSPACE ***\n"); p("This is a real Darwin program running on a Fire HD 8.\n\n");
    p("stack offset at launch: "); num(sp0&15); p(" (fixed to 0)\n"); p("my process id:  "); num(sc(20,0,0,0,0,0,0)); p("\n");
    show("system:         ","kern.ostype"); show("release:        ","kern.osrelease"); show("machine:        ","hw.machine"); show("model:          ","hw.model"); show("kernel:\n  ","kern.version");
    { u64 m=0,l=8; if(sc(274,(u64)"hw.memsize",10,(u64)&m,(u64)&l,0,0)>=0){ p("memory:         "); num((i64)(m>>20)); p(" MB\n"); } }
    p("\n");
    { /* launchd's job at boot: cache the "what kind of build is this" answers. Two bits each, 2 = known and "no" (Libc variant.c). */
      u64 v=0x70000000F0000000UL|0x0AAAAAAAUL; i64 r=sc(274,(u64)"kern.osvariant_status",21,0,0,(u64)&v,8); if(r<0){ p("osvariant "); num(-r); p("\n"); } }
    { static const char*const a[]={"/bin/cat","/hello.txt",0}; run(a); }
    { static const char*const a[]={"/bin/cat","/System/Library/CoreServices/SystemVersion.plist",0}; run(a); }
    for(i64 t=1;;t++){ i64 tv[2]={5,0}; sc(93,0,0,0,0,(u64)tv,0); p("still alive, "); num(t*5); p(" seconds\n"); }
}
