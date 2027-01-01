/* Draws on the Fire's screen with Apple's CoreGraphics and CoreText, processor only. */
typedef unsigned char u8; typedef unsigned int u32; typedef unsigned long size_t; typedef double CGFloat; typedef const void *T;
typedef struct { CGFloat x,y; } P; typedef struct { CGFloat w,h; } Z; typedef struct { P o; Z s; } Rc; typedef struct { long loc,len; } Rg; typedef struct { CGFloat a,b,c,d,tx,ty; } AT;
extern int printf(const char*,...); extern int open(const char*,int,...); extern long pwrite(int,const void*,size_t,long); extern void *calloc(size_t,size_t); extern unsigned int sleep(unsigned int); extern int setvbuf(void*,char*,int,size_t); extern void *__stdoutp; extern void exit(int);
extern unsigned long long mach_absolute_time(void);
extern T kCFAllocatorDefault, kCTFontAttributeName, kCTForegroundColorAttributeName; extern char kCFTypeDictionaryKeyCallBacks[], kCFTypeDictionaryValueCallBacks[];
extern T CFStringCreateWithCString(T,const char*,u32); extern u8 CFStringGetCString(T,char*,long,u32); extern T CFDictionaryCreate(T,T*,T*,long,void*,void*); extern T CFAttributedStringCreate(T,T,T); extern T CFURLCreateFromFileSystemRepresentation(T,const u8*,long,u8); extern void CFRelease(T); extern T CFArrayGetValueAtIndex(T,long); extern long CFArrayGetCount(T);
extern T CGColorSpaceCreateDeviceRGB(void); extern T CGBitmapContextCreate(void*,size_t,size_t,size_t,size_t,T,u32); extern T CGColorCreate(T,const CGFloat*);
extern void CGContextSetRGBFillColor(T,CGFloat,CGFloat,CGFloat,CGFloat), CGContextFillRect(T,Rc), CGContextDrawLinearGradient(T,T,P,P,u32), CGContextAddPath(T,T), CGContextClip(T), CGContextSaveGState(T), CGContextRestoreGState(T), CGContextFillPath(T), CGContextFillEllipseInRect(T,Rc), CGContextSetTextPosition(T,CGFloat,CGFloat), CGContextSetShadowWithColor(T,Z,CGFloat,T), CGContextSetRGBStrokeColor(T,CGFloat,CGFloat,CGFloat,CGFloat), CGContextSetLineWidth(T,CGFloat), CGContextStrokePath(T);
extern T CGGradientCreateWithColorComponents(T,const CGFloat*,const CGFloat*,size_t); extern T CGPathCreateWithRoundedRect(Rc,CGFloat,CGFloat,const AT*);
extern T CTFontManagerCreateFontDescriptorsFromURL(T), CTFontCreateWithFontDescriptor(T,CGFloat,const AT*), CTFontCreateUIFontForLanguage(u32,CGFloat,T), CTFontCopyPostScriptName(T), CTLineCreateWithAttributedString(T); extern void CTLineDraw(T,T); extern double CTLineGetTypographicBounds(T,CGFloat*,CGFloat*,CGFloat*);
extern int backtrace(void**,int); extern void backtrace_symbols_fd(void*const*,int,int); extern void *signal(int,void(*)(int)); extern void _exit(int);
#define SF "/System/Library/Fonts/CoreUI/SFUI.ttf"
#define UTF8 0x08000100u
#define W 800
#define H 1280
static T cs,cx; static u32 *px; static int fd;
static Rc R(CGFloat x,CGFloat y,CGFloat w,CGFloat h){ Rc r={{x,H-y-h},{w,h}}; return r; }      /* y from the top, like the screen */
static void step(const char*s){ printf("  graphics: %s\n",s); }
static T fontfile(const char*p,int idx,CGFloat sz){ long n=0; while(p[n])n++; T u=CFURLCreateFromFileSystemRepresentation(0,(const u8*)p,n,0); T d=CTFontManagerCreateFontDescriptorsFromURL(u); if(!d||CFArrayGetCount(d)<=idx) { printf("  no font %s\n",p); return 0; } return CTFontCreateWithFontDescriptor(CFArrayGetValueAtIndex(d,idx),sz,0); }
static void name(T f){ char b[80]; T s=f?CTFontCopyPostScriptName(f):0; if(s&&CFStringGetCString(s,b,80,UTF8)) printf("  font %s\n",b); }
static void say(const char*s,T f,CGFloat x,CGFloat y,int mid,CGFloat g,CGFloat al){ if(!f) return; CGFloat c[4]={g,g,g,al}; T col=CGColorCreate(cs,c); T k[2]={kCTFontAttributeName,kCTForegroundColorAttributeName},v[2]={f,col};
    T d=CFDictionaryCreate(0,k,v,2,kCFTypeDictionaryKeyCallBacks,kCFTypeDictionaryValueCallBacks), str=CFStringCreateWithCString(0,s,UTF8), a=CFAttributedStringCreate(0,str,d), l=CTLineCreateWithAttributedString(a);
    if(mid) x-=CTLineGetTypographicBounds(l,0,0,0)/2; CGContextSetTextPosition(cx,x,H-y); CTLineDraw(l,cx); CFRelease(l);CFRelease(a);CFRelease(str);CFRelease(d);CFRelease(col); }
static void fillgrad(const CGFloat*c,int n,P a,P b){ T g=CGGradientCreateWithColorComponents(cs,c,0,n); CGContextDrawLinearGradient(cx,g,a,b,3); CFRelease(g); }
static void flush(void){ for(int y=0;y<H;y+=32) pwrite(fd,px+y*W,W*32*4,(long)y*W*4); }
static void crash(int n){ void*b[40]; printf("  graphics: crashed, signal %d\n",n); int k=backtrace(b,40); backtrace_symbols_fd(b,k<26?k:26,1); _exit(1); }
int main(void){ for(int i=4;i<13;i++) if(i!=9) signal(i,crash);
    setvbuf(__stdoutp,0,2,0); step("program started, libraries loaded");
    fd=open("/dev/giza",2); px=calloc(W*H,4); cs=CGColorSpaceCreateDeviceRGB(); cx=CGBitmapContextCreate(px,W,H,8,W*4,cs,1 /* RGBA, premultiplied last */); if(!cx){ step("no drawing context"); return 1; } step("CoreGraphics context ready");
    unsigned long long t0=mach_absolute_time();
    { CGFloat c[]={.10,.09,.32,1, .45,.18,.55,1, .95,.45,.40,1}; P a={0,H},b={W,0}; fillgrad(c,3,a,b); }
    CGContextSetRGBFillColor(cx,1,1,1,.08); CGContextFillEllipseInRect(cx,R(-150,300,700,700)); CGContextFillEllipseInRect(cx,R(350,650,650,650)); flush(); step("gradient and circles");
    T big=fontfile(SF,0,120), mid=fontfile(SF,0,40), sm=fontfile(SF,0,26); if(!mid) mid=fontfile("/System/Library/Fonts/Core/HelveticaNeue.ttc",0,40); if(!sm) sm=fontfile("/System/Library/Fonts/Core/HelveticaNeue.ttc",0,26); name(big); name(mid); step("fonts loaded");
    if(!big) big=mid; say("iPadOS",big,400,250,1,1,1); say("running on an Amazon Fire HD 8",mid,400,330,1,1,.85); step("text drawn");
    static const CGFloat q[6][8]={{.20,.78,.35,1,.05,.55,.25,1},{.25,.62,1,1,.05,.35,.90,1},{1,.62,.15,1,.95,.35,.05,1},{.95,.30,.45,1,.75,.10,.40,1},{.60,.45,.98,1,.35,.20,.80,1},{.55,.57,.62,1,.30,.32,.37,1}}; static const char*nm[6]={"Draw","Files","Math","Disks","Info","Restart"};
    CGFloat sh[4]={0,0,0,.45}; T shc=CGColorCreate(cs,sh); for(int i=0;i<6;i++){ CGFloat x=90+(i%3)*235,y=480+(i/3)*260; Rc r=R(x,y,150,150); T p=CGPathCreateWithRoundedRect(r,34,34,0); CGContextSaveGState(cx); Z o={0,-8}; CGContextSetShadowWithColor(cx,o,18,shc); CGContextSetRGBFillColor(cx,0,0,0,1); CGContextAddPath(cx,p); CGContextFillPath(cx); CGContextRestoreGState(cx);
        CGContextSaveGState(cx); CGContextAddPath(cx,p); CGContextClip(cx); P a={x,H-y},b={x,H-y-150}; fillgrad(q[i],2,a,b); CGContextRestoreGState(cx); char L[2]={nm[i][0],0}; say(L,big,x+75,y+118,1,1,1); say(nm[i],sm,x+75,y+185,1,1,1); CFRelease(p); } flush(); step("icons drawn");
    say("Drawn by Apple's CoreGraphics and CoreText",sm,400,1150,1,1,.8); say("iPadOS 13.1, no GPU",sm,400,1190,1,1,.6);
    flush(); printf("  graphics: DONE, %llu ticks\n",mach_absolute_time()-t0); for(int i=0;;i++){ sleep(i<5?2:60); if(i<5) flush(); } }
