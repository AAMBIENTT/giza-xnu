/* Giza window server demo: Apple's Core Animation window server composites every layer; this program only moves them. */
typedef unsigned char u8; typedef unsigned int u32; typedef unsigned long size_t; typedef long i64; typedef double CGFloat; typedef const void*T; typedef void*id; typedef void*SEL;
typedef struct { CGFloat x,y; } P; typedef struct { CGFloat w,h; } Z; typedef struct { P o; Z s; } Rc; typedef struct { CGFloat a,b,c,d,tx,ty; } AT;
extern int printf(const char*,...); extern int open(const char*,int,...); extern i64 read(int,void*,size_t); extern void*calloc(size_t,size_t); extern int setvbuf(void*,char*,int,size_t); extern void*__stdoutp; extern void _exit(int); extern unsigned sleep(unsigned); extern int usleep(u32); extern size_t strlen(const char*); extern void free(void*);
extern void*dlopen(const char*,int); extern char*dlerror(void); extern void*dlsym(void*,const char*); extern int reboot(int); extern int setenv(const char*,const char*,int); extern int dup2(int,int);
extern int backtrace(void**,int); extern void backtrace_symbols_fd(void*const*,int,int); extern void*signal(int,void(*)(int));
extern id objc_getClass(const char*); extern SEL sel_registerName(const char*); extern void objc_msgSend(void); extern id objc_autoreleasePoolPush(void); extern void objc_autoreleasePoolPop(id);
extern T kCTFontAttributeName, kCTForegroundColorAttributeName; extern char kCFTypeDictionaryKeyCallBacks[], kCFTypeDictionaryValueCallBacks[];
extern T CFStringCreateWithCString(T,const char*,u32), CFDictionaryCreate(T,T*,T*,i64,void*,void*), CFAttributedStringCreate(T,T,T), CFURLCreateFromFileSystemRepresentation(T,const u8*,i64,u8), CFArrayGetValueAtIndex(T,i64); extern void CFRelease(T); extern i64 CFArrayGetCount(T);
extern T CGColorSpaceCreateDeviceRGB(void), CGBitmapContextCreate(void*,size_t,size_t,size_t,size_t,T,u32), CGBitmapContextCreateImage(T), CGColorCreate(T,const CGFloat*), CGGradientCreateWithColorComponents(T,const CGFloat*,const CGFloat*,size_t), CGPathCreateWithRoundedRect(Rc,CGFloat,CGFloat,const AT*);
extern void CGContextDrawLinearGradient(T,T,P,P,u32), CGContextAddPath(T,T), CGContextClip(T), CGContextSetTextPosition(T,CGFloat,CGFloat), CGContextRelease(T);
extern T CTFontManagerCreateFontDescriptorsFromURL(T), CTFontCreateWithFontDescriptor(T,CGFloat,const AT*), CTLineCreateWithAttributedString(T); extern void CTLineDraw(T,T); extern double CTLineGetTypographicBounds(T,CGFloat*,CGFloat*,CGFloat*);
#define M(r,...) ((r(*)(id,SEL,##__VA_ARGS__))objc_msgSend)
#define S(n) sel_registerName(n)
static id c(const char*n){ id k=objc_getClass(n); if(!k) printf("giza demo: no class %s\n",n); return k; }
static id m0(id o,const char*s){ return M(id)(o,S(s)); }
static id str(const char*s){ return M(id,const char*)(c("NSString"),S("stringWithUTF8String:"),s); }
static id num(double v){ return M(id,double)(c("NSNumber"),S("numberWithDouble:"),v); }
static void put(id d,id k,id v){ if(k&&v) M(void,id,id)(d,S("setObject:forKey:"),v,k); }
static void boom(int n){ void*b[48]; printf("giza demo: CRASH signal %d\n",n); int k=backtrace(b,48); backtrace_symbols_fd(b,k<30?k:30,1); sleep(20); _exit(n); }
static T cs;
static T font(const char*p,CGFloat sz){ T u=CFURLCreateFromFileSystemRepresentation(0,(const u8*)p,(i64)strlen(p),0),d=CTFontManagerCreateFontDescriptorsFromURL(u),f=0; if(d&&CFArrayGetCount(d)>0) f=CTFontCreateWithFontDescriptor(CFArrayGetValueAtIndex(d,0),sz,0); if(d) CFRelease(d); CFRelease(u); if(!f) printf("giza demo: no font %s\n",p); return f; }
/* a w x h picture: optional rounded gradient, one centred line of text with its baseline by from the top */
static T pic(int w,int h,CGFloat r,u32 top,u32 bot,const char*s,T f,CGFloat by,u32 tc){ void*px=calloc(w*h,4); T cx=CGBitmapContextCreate(px,w,h,8,w*4,cs,1);
    if(r>=0){ Rc q={{0,0},{w,h}}; CGContextAddPath(cx,CGPathCreateWithRoundedRect(q,r,r,0)); CGContextClip(cx); CGFloat k[8]={(top>>16&255)/255.,(top>>8&255)/255.,(top&255)/255.,1,(bot>>16&255)/255.,(bot>>8&255)/255.,(bot&255)/255.,1}; P a={0,h},b={0,0}; CGContextDrawLinearGradient(cx,CGGradientCreateWithColorComponents(cs,k,0,2),a,b,3); }
    if(f&&s){ CGFloat k[4]={(tc>>16&255)/255.,(tc>>8&255)/255.,(tc&255)/255.,1}; T st=CFStringCreateWithCString(0,s,0x08000100),K[2]={kCTFontAttributeName,kCTForegroundColorAttributeName},V[2]={f,CGColorCreate(cs,k)}; T l=CTLineCreateWithAttributedString(CFAttributedStringCreate(0,st,CFDictionaryCreate(0,K,V,2,kCFTypeDictionaryKeyCallBacks,kCFTypeDictionaryValueCallBacks))); CGFloat tw=CTLineGetTypographicBounds(l,0,0,0); CGContextSetTextPosition(cx,(w-tw)/2,h-by); CTLineDraw(l,cx); }
    T i=CGBitmapContextCreateImage(cx); CGContextRelease(cx); free(px); return i; }
static id layer(id parent,T image,CGFloat x,CGFloat y,CGFloat w,CGFloat h){ id l=m0(c("CALayer"),"layer"); Rc f={{x,y},{w,h}}; M(void,Rc)(l,S("setFrame:"),f); if(image) M(void,id)(l,S("setContents:"),(id)image); if(parent) M(void,id)(parent,S("addSublayer:"),l); return m0(l,"retain"); }
static void still(int on){ id tx=c("CATransaction"); m0(tx,"begin"); M(void,int)(tx,S("setDisableActions:"),on); }
static void commit(void){ m0(c("CATransaction"),"commit"); m0(c("CATransaction"),"flush"); }
static void key(id l,const char*k,double v){ M(void,id,id)(l,S("setValue:forKeyPath:"),num(v),str(k)); }
static id anim(const char*path,double a,double b,double dur){ id n=M(id,id)(c("CABasicAnimation"),S("animationWithKeyPath:"),str(path)); M(void,id)(n,S("setFromValue:"),num(a)); M(void,id)(n,S("setToValue:"),num(b)); M(void,double)(n,S("setDuration:"),dur); M(void,int)(n,S("setAutoreverses:"),1); M(void,float)(n,S("setRepeatCount:"),1e9f); return n; }
struct touch { u32 fresh,n; struct { u32 id,x,y; } f[5]; };
#define NI 12
static id ic[NI]; static P at[NI]; static int order[NI];
static int in(u32 x,u32 y,int l,int t,int w,int h){ return (int)x>=l&&(int)x<l+w&&(int)y>=t&&(int)y<t+h; }
int main(void){ setvbuf(__stdoutp,0,2,0); dup2(1,2); for(int i=4;i<12;i++) if(i!=9) signal(i,boom); objc_autoreleasePoolPush();
    void*h=dlopen("/System/Library/Frameworks/QuartzCore.framework/QuartzCore",2); if(!h){ printf("giza demo: %s\n",dlerror()); sleep(60); return 1; } cs=CGColorSpaceCreateDeviceRGB();
    id sv=m0(c("CAWindowServer"),"server"),d=sv?m0(m0(sv,"displays"),"firstObject"):0; printf("giza demo: window server %p display %p\n",sv,d); if(!d){ sleep(60); return 1; }
    ((int(*)(void))dlsym(h,"CARenderServerStart"))(); u32 port=0; for(int i=0;i<20&&!port;i++){ port=((u32(*)(T))dlsym(h,"CARenderServerGetServerPort"))(0); if(!port) usleep(300000); } printf("giza demo: server port %x\n",port); if(!port){ printf("giza demo: the card file needs the update (run update-card.bat)\n"); sleep(60); return 1; }
    id o=m0(c("NSMutableDictionary"),"dictionary"); put(o,*(id*)dlsym(h,"kCAContextDisplayable"),num(1)); put(o,*(id*)dlsym(h,"kCAContextPortNumber"),num(port)); put(o,*(id*)dlsym(h,"kCAContextDisplayId"),num(M(u32)(d,S("displayId"))));
    id x=m0(M(id,id)(c("CAContext"),S("remoteContextWithOptions:"),o),"retain"); printf("giza demo: window %p\n",x); if(!x){ sleep(60); return 1; }
    #define UI "/System/Library/Fonts/CoreUI/SFUI.ttf"
    T f1=font(UI,46),f2=font(UI,27),f3=font(UI,34),fe=font("/System/Library/Fonts/Core/AppleColorEmoji@2x.ttc",88);
    id root=layer(0,pic(800,1280,0,0x2b1a6b,0x0d5c8f,0,0,0,0),0,0,800,1280);
    layer(root,pic(800,70,-1,0,0,"iPadOS window server",f1,50,0xffffff),0,46,800,70); id sub=layer(root,pic(800,44,-1,0,0,"Drag the icons. Hold two at once.",f2,30,0xd6dcff),0,120,800,44);
    static const char*em[NI]={"📷","🎵","🗺️","✉️","📅","🎮","📚","🧮","☀️","💬","⏰","🎨"}; static const u32 cl[NI][2]={{0xe9ecf2,0xb9c0cc},{0xff6482,0xfa233b},{0x8fe39a,0x35b34f},{0x5ac8fa,0x0a6cff},{0xffffff,0xe3e3e8},{0xbf8bff,0x6c35e0},{0xffc15a,0xff8a00},{0x6b6b73,0x2c2c30},{0x74c9ff,0x1f7ae0},{0x7ff08c,0x22c03f},{0x4a4a50,0x151518},{0xffe08a,0xff6fae}};
    for(int i=0;i<NI;i++){ at[i].x=170+i%3*230; at[i].y=310+i/3*215; order[i]=i; ic[i]=layer(root,pic(160,160,36,cl[i][0],cl[i][1],em[i],fe,112,0xffffff),at[i].x-80,at[i].y-80,160,160); }
    id bj=layer(root,pic(330,92,28,0x5b6cff,0x3d49d6,"Jiggle",f3,58,0xffffff),50,1130,330,92), br=layer(root,pic(330,92,28,0xff5c5c,0xd63333,"Restart",f3,58,0xffffff),420,1130,330,92); (void)sub;
#ifdef DBG
    printf("  trace from %p\n",dlsym(h,"CARenderServerRenderDisplay")); sleep(6);
#endif
#ifdef DBG
    { u32 tb[2]={0}; i64 sl=(i64)dlsym(h,"CARenderServerRenderDisplay")-0x186dac3f0; int e=((int(*)(u32*))dlsym((void*)-2,"mach_timebase_info"))(tb); u32*q=(u32*)(0x1c5c829b8+sl),*ci=(u32*)(0x1c5c103c0+sl); printf("  tb %d: %u/%u cached %u/%u  media x1e6 %lld  ticks %lld  factor %08x%08x inv %08x%08x\n",e,tb[0],tb[1],ci[0],ci[1],(long long)(((double(*)(void))dlsym(h,"CACurrentMediaTime"))()*1e6),((long long(*)(void))dlsym((void*)-2,"mach_absolute_time"))(),q[1],q[0],q[3],q[2]); sleep(20); }
#endif
    M(void,id)(x,S("setLayer:"),root); M(void,float)(x,S("setLevel:"),1.f); M(void,u32)(x,S("orderAbove:"),0); m0(c("CATransaction"),"flush"); printf("giza demo: on screen\n");
#ifdef DBG
    for(int i=0;i<40;i++){ sleep(2); still(1); P p={200+i*10,300+i*10}; M(void,P)(ic[0],S("setPosition:"),p); commit(); }
#endif
    int fd=open("/dev/giza",2); if(fd<0){ printf("giza demo: no touch\n"); for(;;) sleep(60); } int jig=0,z=10; struct { int used; u32 id; int k; CGFloat dx,dy; } g[5]={{0}};
    for(;;){ struct touch t; if(read(fd,&t,sizeof t)!=(i64)sizeof t){ usleep(50000); continue; } if(!t.fresh) continue; id pool=objc_autoreleasePoolPush();
        for(int j=0;j<5;j++) if(g[j].used){ int live=0; for(u32 i=0;i<t.n&&i<5;i++) live|=t.f[i].id==g[j].id; if(live) continue; g[j].used=0; int k=g[j].k;
            if(k<NI){ still(0); key(ic[k],"transform.scale",1); M(void,float)(ic[k],S("setOpacity:"),1.f); commit(); }
            else if(k==NI){ jig=!jig; still(0); M(void,float)(bj,S("setOpacity:"),jig?.6f:1.f); for(int i=0;i<NI;i++) if(jig) M(void,id,id)(ic[i],S("addAnimation:forKey:"),anim("transform.rotation",-.05,.05,.11+.004*(i%5)),str("j")); else M(void,id)(ic[i],S("removeAnimationForKey:"),str("j")); commit(); }
            else { printf("giza demo: restarting\n"); usleep(400000); reboot(0); } }
        for(u32 i=0;i<t.n&&i<5;i++){ int s=-1,fr=-1; for(int j=0;j<5;j++) if(g[j].used&&g[j].id==t.f[i].id) s=j; else if(!g[j].used) fr=j; u32 X=t.f[i].x,Y=t.f[i].y;
            if(s>=0){ int k=g[s].k; if(k<NI){ P p={X-g[s].dx,Y-g[s].dy}; at[k]=p; still(1); M(void,P)(ic[k],S("setPosition:"),p); commit(); } continue; }
            if(fr<0) continue; int k=-1; for(int q=NI-1;q>=0&&k<0;q--){ int n=order[q]; if(in(X,Y,at[n].x-80,at[n].y-80,160,160)) k=n; } int busy=0; for(int j=0;j<5;j++) busy|=g[j].used&&g[j].k==k; if(busy) k=-1;
            if(k<0&&in(X,Y,50,1130,330,92)) k=NI; if(k<0&&in(X,Y,420,1130,330,92)) k=NI+1; g[fr].used=1; g[fr].id=t.f[i].id; g[fr].k=k<0?NI+9:k; if(k<0){ g[fr].used=0; continue; }
            if(k<NI){ g[fr].dx=X-at[k].x; g[fr].dy=Y-at[k].y; int q=0; while(order[q]!=k) q++; for(;q<NI-1;q++) order[q]=order[q+1]; order[NI-1]=k; still(0); M(void,CGFloat)(ic[k],S("setZPosition:"),(CGFloat)++z); key(ic[k],"transform.scale",1.18); M(void,float)(ic[k],S("setOpacity:"),.85f); commit(); } }
        objc_autoreleasePoolPop(pool); } }
