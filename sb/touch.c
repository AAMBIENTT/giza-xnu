/*
 * Connects the tablet's touchscreen to iPadOS. It registers two input devices with Apple's input service (backboardd):
 * a built-in touchscreen and a button panel. Touches on the picture go to the first. The strip under the picture holds a
 * drawn home button, and touching it presses "home" on the second.
 */
typedef unsigned int u32; typedef unsigned long u64; typedef unsigned long size_t; typedef long i64; typedef const void*T; typedef double F;
extern int setvbuf(void*,char*,int,size_t); extern void*__stdoutp; extern int printf(const char*,...); extern int open(const char*,int,...); extern i64 read(int,void*,size_t); extern i64 pwrite(int,const void*,size_t,i64); extern unsigned sleep(unsigned); extern int usleep(u32); extern void exit(int); extern u64 mach_absolute_time(void); extern void*dispatch_queue_create(const char*,T); extern T dispatch_queue_attr_make_with_qos_class(T,u32,int); extern int pthread_set_qos_class_self_np(u32,int); extern int setpriority(int,u32,int);
extern T CFDictionaryCreateMutable(T,i64,T,T); extern void CFDictionarySetValue(T,T,T); extern T CFNumberCreate(T,i64,T); extern T CFStringCreateWithCString(T,const char*,u32); extern T CFArrayCreate(T,T*,i64,T); extern void CFRelease(T); extern T CFRetain(T); extern T CFDictionaryGetValue(T,T);
extern const char kCFTypeDictionaryKeyCallBacks[], kCFTypeDictionaryValueCallBacks[], kCFTypeArrayCallBacks[]; extern const T kCFBooleanTrue;
extern T IOHIDEventSystemClientCreate(T); extern void IOHIDEventSystemClientScheduleWithDispatchQueue(T,T); extern T IOHIDVirtualServiceClientCreate(T,T,T,void*,void*); extern int IOHIDVirtualServiceClientDispatchEvent(T,T);
extern T IOHIDEventCreateDigitizerEvent(T,u64,u32,u32,u32,u32,u32,F,F,F,F,F,u32,u32,u32); extern T IOHIDEventCreateDigitizerFingerEvent(T,u64,u32,u32,u32,F,F,F,F,F,u32,u32,u32); extern T IOHIDEventCreateKeyboardEvent(T,u64,u32,u32,u32,u32); extern void IOHIDEventAppendEvent(T,T,u32); extern void IOHIDEventSetIntegerValue(T,u32,i64);
struct touch { u32 fresh,n; struct { u32 id,x,y; } f[5]; };
#define TOP 107   /* the picture is 800x1066, centred on the 800x1280 panel */
#define PICH 1066
#define HX 400
#define HY 1226
static T S(const char*s){ return CFStringCreateWithCString(0,s,0x08000100); } static T N(int v){ return CFNumberCreate(0,3,&v); }
static T props(int page,int usage,const char*name){ T d=CFDictionaryCreateMutable(0,0,kCFTypeDictionaryKeyCallBacks,kCFTypeDictionaryValueCallBacks), p=CFDictionaryCreateMutable(0,0,kCFTypeDictionaryKeyCallBacks,kCFTypeDictionaryValueCallBacks);
    CFDictionarySetValue(p,S("DeviceUsagePage"),N(page)); CFDictionarySetValue(p,S("DeviceUsage"),N(usage)); CFDictionarySetValue(d,S("DeviceUsagePairs"),CFArrayCreate(0,&p,1,kCFTypeArrayCallBacks));
    CFDictionarySetValue(d,S("PrimaryUsagePage"),N(page)); CFDictionarySetValue(d,S("PrimaryUsage"),N(usage)); CFDictionarySetValue(d,S("Product"),S(name)); CFDictionarySetValue(d,S("Transport"),S("I2C")); CFDictionarySetValue(d,S("VendorID"),N(0x6769)); CFDictionarySetValue(d,S("ProductID"),N(page));
    CFDictionarySetValue(d,S("Built-In"),kCFBooleanTrue); if(page==13) CFDictionarySetValue(d,S("DisplayIntegrated"),kCFBooleanTrue); return d; }
static u32 row[800]; /* backboardd asks the program for each property of its devices */
static T answer(T dict,T ctx,T svc,T key){ if((u64)key<0x10000) return 0;   /* an event request, not a property name */ T v=CFDictionaryGetValue(dict,key); return v?CFRetain(v):0; }
static const void*cb[8]={0,0,0,(void*)answer};
static void strip(int fd,int y0,int y1,int pressed){ for(int y=y0;y<y1;y++){ for(int x=0;x<800;x++){ int dx=x-HX,dy=y-HY,r=dx*dx+dy*dy; u32 c=0xff000000; if(y>=TOP+PICH){ if(r>=32*32&&r<36*36) c=0xff9a9a9a; else if(r<32*32) c=pressed?0xff666666:0xff1c1c1c; } row[x]=c; } pwrite(fd,row,3200,(i64)y*3200); } }
static void send(T svc,T e){ if(!IOHIDVirtualServiceClientDispatchEvent(svc,e)){ printf("giza touch: input service went away, starting over\n"); exit(1); } CFRelease(e); }
static void home(T svc,int down){ printf("giza touch: home %s\n",down?"down":"up"); T e=IOHIDEventCreateKeyboardEvent(0,mach_absolute_time(),0x0c,0x40,down,0); IOHIDEventSetIntegerValue(e,4,1); send(svc,e); }
int main(void){ setvbuf(__stdoutp,0,2,0); setpriority(0,0,-20); pthread_set_qos_class_self_np(0x21,0); int fd=open("/dev/giza",2); if(fd<0){ printf("giza touch: no touchscreen\n"); for(;;) sleep(600); }
    T c=IOHIDEventSystemClientCreate(0); if(!c){ sleep(2); return 1; } IOHIDEventSystemClientScheduleWithDispatchQueue(c,dispatch_queue_create("giza.touch",dispatch_queue_attr_make_with_qos_class(0,0x21,0)));
    T ps=props(13,4,"giza touchscreen"), pb=props(12,1,"giza home button"), scr=IOHIDVirtualServiceClientCreate(c,ps,cb,(void*)ps,0), btn=IOHIDVirtualServiceClientCreate(c,pb,cb,(void*)pb,0); if(!scr||!btn){ printf("giza touch: could not register (%p %p)\n",scr,btn); sleep(3); return 1; }
    printf("giza touch: touchscreen and home button registered\n"); sleep(1); strip(fd,0,TOP,0); strip(fd,TOP+PICH,1280,0);
    struct { int used; u32 id; F x,y; } g[5]={{0}}; int hb=-1;
    for(;;){ struct touch t; if(read(fd,&t,sizeof t)!=(i64)sizeof t){ usleep(50000); continue; } if(!t.fresh) continue;
        u64 now=mach_absolute_time(); u32 any=0,all=0; T kids[10]; int nk=0; F cx=0,cy=0; int live=0;
        int still=0; for(u32 i=0;i<t.n&&i<5;i++) if((int)t.f[i].id==hb) still=1; if(hb>=0&&!still){ hb=-1; home(btn,0); strip(fd,TOP+PICH,1280,0); }
        for(int j=0;j<5;j++) if(g[j].used){ int on=0; for(u32 i=0;i<t.n&&i<5;i++) on|=t.f[i].id==g[j].id; if(on) continue; g[j].used=0; kids[nk++]=IOHIDEventCreateDigitizerFingerEvent(0,now,j+1,j+2,3,g[j].x,g[j].y,0,0,0,0,0,0); all|=3; }
        for(u32 i=0;i<t.n&&i<5;i++){ u32 X=t.f[i].x,Y=t.f[i].y,id=t.f[i].id; if((int)id==hb) continue; int s=-1,fr=-1; for(int j=0;j<5;j++) if(g[j].used&&g[j].id==id) s=j; else if(!g[j].used&&fr<0) fr=j; u32 mask=4;
            if(s<0){ if(Y>=TOP+PICH){ if(hb<0){ hb=(int)id; strip(fd,TOP+PICH,1280,1); home(btn,1); } continue; } if(Y<TOP||fr<0) continue; s=fr; g[s].used=1; g[s].id=id; mask=3; }
            F x=X/800., y=((F)Y-TOP)/PICH; if(x<0) x=0; if(x>.9999) x=.9999; if(y<0) y=0; if(y>.9999) y=.9999; if(mask==4&&x==g[s].x&&y==g[s].y) mask=0; g[s].x=x; g[s].y=y; live++; any=1; cx+=x; cy+=y; all|=mask; kids[nk++]=IOHIDEventCreateDigitizerFingerEvent(0,now,s+1,s+2,mask,x,y,0,0,0,1,1,0); }
        if(!nk||!all){ for(int i=0;i<nk;i++) CFRelease(kids[i]); continue; } if(live){ cx/=live; cy/=live; }
        T hand=IOHIDEventCreateDigitizerEvent(0,now,3,0,1,all,0,cx,cy,0,0,0,any,any,0); IOHIDEventSetIntegerValue(hand,0xb0019,1); IOHIDEventSetIntegerValue(hand,4,1);
        for(int i=0;i<nk;i++){ IOHIDEventSetIntegerValue(kids[i],0xb0019,1); IOHIDEventAppendEvent(hand,kids[i],0); CFRelease(kids[i]); } send(scr,hand); } }
