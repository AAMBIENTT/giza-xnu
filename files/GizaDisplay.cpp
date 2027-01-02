/*
 * Two kernel services iPadOS needs before anything can appear on screen, written from scratch for giza:
 *   IOCoreSurfaceRoot   - shared picture memory (what IOSurface.framework talks to)
 *   IOMobileFramebuffer - the display (what Core Animation's window server talks to)
 * Message layouts were worked out by reading how Apple's user-space libraries (iPadOS 13.1) call them. No Apple driver code is used.
 */
#include <IOKit/IOLib.h>
#include <IOKit/IOService.h>
#include <IOKit/IOUserClient.h>
#include <IOKit/IOBufferMemoryDescriptor.h>
#include <IOKit/IOTimerEventSource.h>
#include <IOKit/IOWorkLoop.h>
#include <libkern/c++/OSUnserialize.h>
#include <libkern/c++/OSSerialize.h>
extern "C" {
#include <kern/thread_call.h>
#include <kern/clock.h>
extern volatile uint32_t *giza_screen_pixels(uint32_t *pitch);
extern void giza_screen_take(void);
extern int giza_gpu_slots(void), giza_gpu_map(int, uint32_t, uint64_t), giza_gpu_flush(void), giza_gpu_draw(int);
extern void giza_port_limit(mach_port_t port, unsigned int n);
}
#define RECSIZE 0xdd0
#define MAXSURF 4096

/* ---------------------------------------------------------------- surfaces */
struct SurfPlane { uint32_t w, h, bpr, off, r10, size; uint16_t bpe; uint8_t ew, eh; uint8_t ncomp, addrfmt, r1e[0x6c - 0x1e]; } __attribute__((packed));
struct SurfRec {
	uint64_t base, shared, shared_rw;
	uint32_t id, alloc, w, h, bpr, off, fmt, r34, planes, r3c;
	uint16_t bpe; uint8_t ew, eh;
	uint32_t cache, seed, subsampling;
	SurfPlane p[32];
} __attribute__((packed));
static_assert(sizeof(SurfPlane) == 0x6c, "plane"); static_assert(sizeof(SurfRec) == RECSIZE, "record");
struct SurfShared { uint64_t registryID; uint16_t accel, accel2; uint32_t seed, r10, uses, valueSeed, ycbcr, valueSize; uint8_t casting, displayable, sysmem, r27; uint64_t prot; uint8_t r30[0x68]; uint32_t comp[4]; };
static_assert(offsetof(SurfShared, seed) == 0xc && offsetof(SurfShared, uses) == 0x14 && offsetof(SurfShared, valueSize) == 0x20 && offsetof(SurfShared, prot) == 0x28 && offsetof(SurfShared, comp) == 0x98, "shared");

class GizaSurface : public OSObject
{
	OSDeclareDefaultStructors(GizaSurface);
public:
	SurfRec rec; OSDictionary *values; IOMemoryDescriptor *mem; IOBufferMemoryDescriptor *own, *page; SurfShared *sh;
	static GizaSurface * make(OSDictionary *d, IOMemoryDescriptor *client = NULL);
	static GizaSurface * find(uint32_t id);      /* retained */
	virtual void free() APPLE_KEXT_OVERRIDE;
};
OSDefineMetaClassAndStructors(GizaSurface, OSObject);
static GizaSurface *gTable[MAXSURF]; static IOLock *gLock; static uint32_t gNext = 1;

static uint64_t
num(OSDictionary *d, const char *k, uint64_t def)
{
	OSObject *o = d ? d->getObject(k) : NULL;
	if (OSNumber *n = OSDynamicCast(OSNumber, o)) { return n->unsigned64BitValue(); }
	if (OSBoolean *b = OSDynamicCast(OSBoolean, o)) { return b->getValue(); }
	return def;
}
GizaSurface *
GizaSurface::make(OSDictionary *d, IOMemoryDescriptor *client)
{
	GizaSurface *s = new GizaSurface; if (!s) { return NULL; }
	if (!s->init()) { s->release(); return NULL; }
	SurfRec &r = s->rec; bzero(&r, sizeof(r));
	r.w = (uint32_t)num(d, "IOSurfaceWidth", 0); r.h = (uint32_t)num(d, "IOSurfaceHeight", 0); r.fmt = (uint32_t)num(d, "IOSurfacePixelFormat", 0);
	r.ew = (uint8_t)num(d, "IOSurfaceElementWidth", 1); r.eh = (uint8_t)num(d, "IOSurfaceElementHeight", 1);
	uint64_t bpe = num(d, "IOSurfaceBytesPerElement", 1), rows = (r.h + r.eh - 1) / (r.eh ? r.eh : 1), cols = (r.w + r.ew - 1) / (r.ew ? r.ew : 1);
	uint64_t bpr = num(d, "IOSurfaceBytesPerRow", (cols * bpe + 63) & ~63ULL), off = num(d, "IOSurfaceOffset", 0), need = off + bpr * rows;
	r.cache = (uint32_t)num(d, "IOSurfaceCacheMode", 0); r.subsampling = (uint8_t)num(d, "IOSurfaceSubsampling", 0);
	OSArray *pi = d ? OSDynamicCast(OSArray, d->getObject("IOSurfacePlaneInfo")) : NULL; uint64_t at = 0;
	r.planes = pi ? pi->getCount() : 0; if (r.planes > 32) { s->release(); return NULL; }
	for (uint32_t i = 0; i < r.planes; i++) {
		OSDictionary *q = OSDynamicCast(OSDictionary, pi->getObject(i)); SurfPlane &p = r.p[i];
		p.w = (uint32_t)num(q, "IOSurfacePlaneWidth", r.w); p.h = (uint32_t)num(q, "IOSurfacePlaneHeight", r.h); p.bpe = (uint16_t)num(q, "IOSurfacePlaneBytesPerElement", 1);
		p.ew = (uint8_t)num(q, "IOSurfacePlaneElementWidth", 1); p.eh = (uint8_t)num(q, "IOSurfacePlaneElementHeight", 1);
		p.bpr = (uint32_t)num(q, "IOSurfacePlaneBytesPerRow", ((uint64_t)p.w * p.bpe / (p.ew ? p.ew : 1) + 63) & ~63ULL);
		uint64_t po = num(q, "IOSurfacePlaneOffset", at), ps = num(q, "IOSurfacePlaneSize", (uint64_t)p.bpr * (p.h / (p.eh ? p.eh : 1)));
		p.off = (uint32_t)po; p.size = (uint32_t)ps; at = round_page_64(po + ps); if (po + ps > need || i == 0) { need = po + ps > need ? po + ps : need; }
	}
	uint64_t size = num(d, "IOSurfaceAllocSize", need); if (size < need && !client) { size = need; }
	if (!size || size > 256ULL << 20 || bpr > 0x7fffffff) { s->release(); return NULL; }
	r.alloc = (uint32_t)size; r.bpe = (uint16_t)bpe; r.bpr = (uint32_t)bpr; r.off = (uint32_t)off;
	if (client) { client->retain(); s->mem = client; } else {
		s->own = IOBufferMemoryDescriptor::inTaskWithOptions(kernel_task, kIODirectionInOut | kIOMemoryKernelUserShared | kIOMemoryPageable, round_page_64(size), PAGE_SIZE);
		if (!s->own) { s->release(); return NULL; }
		s->own->retain(); s->mem = s->own;
	}
	s->page = IOBufferMemoryDescriptor::inTaskWithOptions(kernel_task, kIODirectionInOut | kIOMemoryKernelUserShared, PAGE_SIZE, PAGE_SIZE);
	if (!s->page) { s->release(); return NULL; }
	s->sh = (SurfShared *)s->page->getBytesNoCopy(); bzero(s->sh, PAGE_SIZE);
	s->sh->casting = (uint8_t)num(d, "IOSurfacePixelSizeCastingAllowed", 1); s->sh->displayable = 1; s->sh->valueSeed = 1;
	s->values = OSDictionary::withCapacity(4); if (d) { s->values->setObject("CreationProperties", d); if (OSObject *n = d->getObject("IOSurfaceName")) { s->values->setObject("IOSurfaceName", n); } }
	s->sh->valueSize = 4096;
	IOLockLock(gLock);
	for (uint32_t i = 0; i < MAXSURF; i++) {
		uint32_t id = gNext++; if (!(id % MAXSURF)) { continue; }
		if (!gTable[id % MAXSURF]) { r.id = id; gTable[id % MAXSURF] = s; break; }
	}
	IOLockUnlock(gLock);
	s->sh->registryID = 0x100000000ULL + r.id;
	if (!r.id) { s->release(); return NULL; }
	return s;
}
GizaSurface *
GizaSurface::find(uint32_t id)
{
	IOLockLock(gLock); GizaSurface *s = gTable[id % MAXSURF]; if (s && (s->rec.id != id || s->getRetainCount() < 1)) { s = NULL; } if (s) { s->retain(); } IOLockUnlock(gLock); return s;
}
void
GizaSurface::free()
{
	if (rec.id) { IOLockLock(gLock); if (gTable[rec.id % MAXSURF] == this) { gTable[rec.id % MAXSURF] = NULL; } IOLockUnlock(gLock); }
	OSSafeReleaseNULL(values); OSSafeReleaseNULL(mem); OSSafeReleaseNULL(own); OSSafeReleaseNULL(page); OSObject::free();
}

class GizaSurfaceRoot : public IOService { OSDeclareDefaultStructors(GizaSurfaceRoot); public: virtual IOReturn newUserClient(task_t t, void *sec, UInt32 type, OSDictionary *p, IOUserClient **h) APPLE_KEXT_OVERRIDE; };
OSDefineMetaClassAndStructors(GizaSurfaceRoot, IOService);

class GizaSurfaceClient : public IOUserClient
{
	OSDeclareDefaultStructors(GizaSurfaceClient);
	struct Ent { GizaSurface *s; IOMemoryMap *m, *pg; uint32_t refs; Ent *next; } *list; IOLock *lk; task_t owner;
	IOReturn give(GizaSurface *s, IOExternalMethodArguments *a, bool byport = false);
	void drop(Ent *e) { OSSafeReleaseNULL(e->m); OSSafeReleaseNULL(e->pg); OSSafeReleaseNULL(e->s); IOFree(e, sizeof(Ent)); }
	Ent * get(uint32_t id) { for (Ent *e = list; e; e = e->next) { if (e->s->rec.id == id) { return e; } } return NULL; }
	OSObject * input(IOExternalMethodArguments *a, uint32_t skip, uint32_t *id);
public:
	virtual bool initWithTask(task_t t, void *s, UInt32 type) APPLE_KEXT_OVERRIDE { if (!IOUserClient::initWithTask(t, s, type)) { return false; } owner = t; list = NULL; lk = IOLockAlloc(); return lk != NULL; }
	virtual IOReturn clientClose() APPLE_KEXT_OVERRIDE { if (!isInactive()) { terminate(); } return kIOReturnSuccess; }
	virtual void free() APPLE_KEXT_OVERRIDE { while (list) { Ent *e = list; list = e->next; drop(e); } if (lk) { IOLockFree(lk); } IOUserClient::free(); }
	virtual IOReturn externalMethod(uint32_t sel, IOExternalMethodArguments *a, IOExternalMethodDispatch *d, OSObject *t, void *r) APPLE_KEXT_OVERRIDE;
};
OSDefineMetaClassAndStructors(GizaSurfaceClient, IOUserClient);

IOReturn
GizaSurfaceRoot::newUserClient(task_t t, void *sec, UInt32 type, OSDictionary *, IOUserClient **h)
{
	GizaSurfaceClient *c = new GizaSurfaceClient;
	if (!c) { return kIOReturnNoMemory; }
	if (!c->initWithTask(t, sec, type) || !c->attach(this) || !c->start(this)) { c->release(); return kIOReturnError; }
	*h = c; return kIOReturnSuccess;
}
/* hand a surface to this program: map it in, and fill the 0xdd0-byte record. Consumes one reference to s. */
IOReturn
GizaSurfaceClient::give(GizaSurface *s, IOExternalMethodArguments *a, bool byport)
{
	if (!a->structureOutput || a->structureOutputSize < RECSIZE) { s->release(); return kIOReturnBadArgument; }
	IOLockLock(lk); Ent *e = get(s->rec.id);
	bool had = e != NULL;
	if (e) { s->release(); } else {
		e = (Ent *)IOMalloc(sizeof(Ent)); bzero(e, sizeof(*e)); e->s = s;
		e->m = s->mem->createMappingInTask(owner, 0, kIOMapAnywhere); e->pg = s->page->createMappingInTask(owner, 0, kIOMapAnywhere);
		if (!e->m || !e->pg) { IOLockUnlock(lk); drop(e); return kIOReturnNoMemory; }
		e->next = list; list = e;
	}
	if (!had || !byport) { e->refs++; }
	SurfRec *o = (SurfRec *)a->structureOutput; memcpy(o, &e->s->rec, RECSIZE);
	o->base = e->m->getVirtualAddress(); o->shared = e->pg->getVirtualAddress(); o->shared_rw = o->shared + 0x800; o->seed = e->s->sh->seed; a->structureOutputSize = RECSIZE;
	if (had && byport) { o->base = ~0ULL; }   /* tells the library to use the copy it already has */
	IOLockUnlock(lk); return kIOReturnSuccess;
}
/* {id, pad, serialized object} or just a serialized object; input may be inline or a memory descriptor */
OSObject *
GizaSurfaceClient::input(IOExternalMethodArguments *a, uint32_t skip, uint32_t *id)
{
	size_t n = a->structureInputDescriptor ? a->structureInputDescriptor->getLength() : a->structureInputSize; if (n <= skip || n > 1 << 20) { return NULL; }
	char *b = (char *)IOMalloc(n + 1); if (!b) { return NULL; }
	if (a->structureInputDescriptor) { a->structureInputDescriptor->prepare(); a->structureInputDescriptor->readBytes(0, b, n); a->structureInputDescriptor->complete(); } else { memcpy(b, a->structureInput, n); }
	b[n] = 0; if (id) { *id = *(uint32_t *)(void *)b; } OSObject *o = OSUnserializeXML(b + skip, n - skip, (OSString **)NULL); IOFree(b, n + 1); return o;
}
IOReturn
GizaSurfaceClient::externalMethod(uint32_t sel, IOExternalMethodArguments *a, IOExternalMethodDispatch *, OSObject *, void *)
{
	const uint64_t *in = a->scalarInput; uint32_t ni = a->scalarInputCount; IOReturn ret = kIOReturnSuccess;
	switch (sel) {
	case 0: { OSObject *o = input(a, 0, NULL); OSDictionary *d = OSDynamicCast(OSDictionary, o); GizaSurface *s = d ? GizaSurface::make(d) : NULL; OSSafeReleaseNULL(o); return s ? give(s, a) : kIOReturnBadArgument; }
	case 1: { if (!ni) { return kIOReturnBadArgument; } IOLockLock(lk); for (Ent **p = &list; *p; p = &(*p)->next) { if ((*p)->s->rec.id == (uint32_t)in[0]) { Ent *e = *p; if (--e->refs) { IOLockUnlock(lk); return kIOReturnSuccess; } *p = e->next; IOLockUnlock(lk); drop(e); return kIOReturnSuccess; } } IOLockUnlock(lk); return kIOReturnNotFound; }
	case 4: { GizaSurface *s = ni ? GizaSurface::find((uint32_t)in[0]) : NULL; return s ? give(s, a) : kIOReturnNotFound; }
	case 0x22: { OSObject *o = NULL; if (!ni || copyObjectForPortNameInTask(owner, (mach_port_name_t)in[0], &o) != kIOReturnSuccess || !o) { return kIOReturnBadArgument; } GizaSurface *s = OSDynamicCast(GizaSurface, o); if (!s) { o->release(); return kIOReturnBadArgument; } return give(s, a, true); }
	case 0x23: { GizaSurface *s = ni ? GizaSurface::find((uint32_t)in[0]) : NULL; mach_port_name_t n = 0; if (!s) { return kIOReturnNotFound; } ret = copyPortNameForObjectInTask(owner, s, &n); s->release();   /* the port keeps its own reference */ if (ret != kIOReturnSuccess) { return ret; } a->scalarOutput[0] = n; a->scalarOutputCount = 1; return ret; }
	case 2: case 3: {
		if (a->structureInputSize < 8) { return kIOReturnBadArgument; }
		const uint32_t *q = (const uint32_t *)a->structureInput; IOLockLock(lk); Ent *e = get(q[0]); if (!e) { IOLockUnlock(lk); return kIOReturnNotFound; }
		if (sel == 3) { if (!(q[1] & 1)) { e->s->sh->seed++; } if (a->structureOutput && a->structureOutputSize >= 4) { *(uint32_t *)a->structureOutput = e->s->sh->seed; a->structureOutputSize = 4; } } else if (a->structureOutput && a->structureOutputSize >= RECSIZE) {
			SurfRec *o = (SurfRec *)a->structureOutput; memcpy(o, &e->s->rec, RECSIZE); o->base = e->m->getVirtualAddress(); o->shared = e->pg->getVirtualAddress(); o->shared_rw = o->shared + 0x800; o->seed = e->s->sh->seed; a->structureOutputSize = RECSIZE; }
		IOLockUnlock(lk); return ret; }
	case 7: { /* wrap memory the program already has: address, size */
		if (ni < 2) { return kIOReturnBadArgument; } IOMemoryDescriptor *m = IOMemoryDescriptor::withAddressRange(in[0], in[1], kIODirectionInOut, owner); if (!m) { return kIOReturnNoMemory; }
		if (m->prepare() != kIOReturnSuccess) { m->release(); return kIOReturnVMError; }
		OSDictionary *d = OSDictionary::withCapacity(1); OSNumber *n = OSNumber::withNumber(in[1], 64); d->setObject("IOSurfaceAllocSize", n); GizaSurface *s = GizaSurface::make(d, m); n->release(); d->release(); m->release(); return s ? give(s, a) : kIOReturnNoMemory; }
	case 9: case 0xb: { uint32_t id = 0; OSObject *o = input(a, 8, &id); GizaSurface *s = GizaSurface::find(id); if (!s || !o) { OSSafeReleaseNULL(s); OSSafeReleaseNULL(o); return kIOReturnBadArgument; }
		OSArray *v = OSDynamicCast(OSArray, o); IOLockLock(gLock);
		if (sel == 9 && v) { OSString *k = OSDynamicCast(OSString, v->getObject(1)); if (k) { s->values->setObject(k, v->getObject(0)); } else if (OSDictionary *m = OSDynamicCast(OSDictionary, v->getObject(0))) { s->values->merge(m); } }
		if (sel == 0xb) { OSString *k = OSDynamicCast(OSString, v ? v->getObject(0) : o); if (k) { s->values->removeObject(k); } else { s->values->flushCollection(); } }
		s->sh->valueSeed++; IOLockUnlock(gLock);
		if (a->structureOutput && a->structureOutputSize >= 4) { *(uint32_t *)a->structureOutput = s->sh->valueSeed; a->structureOutputSize = 4; }
		o->release(); s->release(); return kIOReturnSuccess; }
	case 0xa: { if (a->structureInputSize < 4) { return kIOReturnBadArgument; } GizaSurface *s = GizaSurface::find(*(const uint32_t *)a->structureInput); if (!s) { return kIOReturnNotFound; }
		OSSerialize *z = OSSerialize::withCapacity(4096); IOLockLock(gLock); uint32_t vs = s->sh->valueSeed; bool ok = z && s->values->serialize(z); IOLockUnlock(gLock);
		if (ok) { uint32_t l = z->getLength(), head[2] = { vs, 0 }; size_t room = a->structureOutputDescriptor ? a->structureOutputDescriptor->getLength() : a->structureOutputSize;
			if (l + 8 > room) { ret = kIOReturnNoSpace; } else if (a->structureOutputDescriptor) { a->structureOutputDescriptor->prepare(); a->structureOutputDescriptor->writeBytes(0, head, 8); a->structureOutputDescriptor->writeBytes(8, z->text(), l); a->structureOutputDescriptor->complete(); a->structureOutputDescriptorSize = l + 8; } else { memcpy(a->structureOutput, head, 8); memcpy((char *)a->structureOutput + 8, z->text(), l); a->structureOutputSize = l + 8; } } else { ret = kIOReturnNoMemory; }
		OSSafeReleaseNULL(z); s->release(); return ret; }
	case 0xd: if (a->structureOutput && a->structureOutputSize >= 0x18) { bzero(a->structureOutput, 0x18); uint16_t *o = (uint16_t *)a->structureOutput; o[0xb] = 1; a->structureOutputSize = 0x18; } return ret;
	case 0xe: case 0xf: { GizaSurface *s = ni ? GizaSurface::find((uint32_t)in[0]) : NULL; if (!s) { return kIOReturnNotFound; } OSAddAtomic(sel == 0xe ? 1 : -1, (volatile SInt32 *)&s->sh->uses); s->release(); return ret; }
	case 5: { GizaSurface *s = ni > 1 ? GizaSurface::find((uint32_t)in[0]) : NULL; if (!s) { return kIOReturnNotFound; } s->sh->ycbcr = (uint32_t)in[1]; s->release(); return ret; }
	case 0x14: if (a->scalarOutputCount) { a->scalarOutput[0] = 0; } return ret;            /* never purged */
	case 0x17: case 0x19: if (a->scalarOutputCount) { a->scalarOutput[0] = 0; } return ret; /* not tiled */
	case 0xc: case 0x11: case 0x12: case 0x13: case 0x15: case 0x16: case 0x18: case 0x1b: case 0x1d: case 0x21: case 0x2a: return ret;
	default: IOLog("giza surface: call %#x not supported\n", sel); return kIOReturnUnsupported;
	}
}

/* ---------------------------------------------------------------- display */
/* iPadOS only knows Apple's own screens, so it is told about an iPad mini screen and each frame is shrunk to fit the real panel */
#define DW 1536
#define DH 2048
#define PW 800    /* the real panel */
#define PH 1280
class IOMobileFramebuffer : public IOService
{
	OSDeclareDefaultStructors(IOMobileFramebuffer);
public:
	IOLock *lk; GizaSurface *idle; uint32_t swap, frames; thread_call_t tick; uint64_t period, due, beat; OSSet *watchers; bool running;
	virtual bool start(IOService *p) APPLE_KEXT_OVERRIDE;
	virtual IOReturn newUserClient(task_t t, void *sec, UInt32 type, OSDictionary *p, IOUserClient **h) APPLE_KEXT_OVERRIDE;
	void show(uint32_t id, const uint32_t *r);
	void arm(); static void fire(thread_call_param_t a, thread_call_param_t b);
};
OSDefineMetaClassAndStructors(IOMobileFramebuffer, IOService);

#define VSYNC 5   /* signal numbers: 0 hot plug, 1 power, 2 HDCP, 3 frame info, 4 CRC, 5 refresh */
class GizaDisplayClient : public IOUserClient
{
	OSDeclareDefaultStructors(GizaDisplayClient);
public:
	IOMobileFramebuffer *fb; task_t owner; mach_port_t port[8]; OSAsyncReference64 ref[8]; bool on[8];
	/* frame number, time and frame length, each as two 32-bit halves */
	void vsync(uint64_t count, uint64_t t, uint64_t period) { io_user_reference_t v[6] = { (uint32_t)count, count >> 32, (uint32_t)t, t >> 32, (uint32_t)period, period >> 32 };
		static int n; IOReturn e = sendAsyncResult64WithOptions(ref[VSYNC], kIOReturnSuccess, v, 6, kIOUserNotifyOptionCanDrop); if (n < 4) { n++; IOLog("giza display: refresh signal sent, result %x\n", e); } }
	virtual bool initWithTask(task_t t, void *s, UInt32 type) APPLE_KEXT_OVERRIDE { owner = t; return IOUserClient::initWithTask(t, s, type); }
	virtual bool start(IOService *p) APPLE_KEXT_OVERRIDE { fb = OSDynamicCast(IOMobileFramebuffer, p); return fb && IOUserClient::start(p); }
	virtual IOReturn registerNotificationPort(mach_port_t p, UInt32 type, io_user_reference_t) APPLE_KEXT_OVERRIDE { IOLog("giza display: signal port %d = %p\n", (int)type, p); if (type > 7) { return kIOReturnBadArgument; } if (port[type]) { releaseNotificationPort(port[type]); } port[type] = p; if (type == VSYNC) { giza_port_limit(p, 1); } return kIOReturnSuccess; }
	virtual IOReturn clientClose() APPLE_KEXT_OVERRIDE { IOLockLock(fb->lk); for (int i = 0; i < 8; i++) { on[i] = false; } fb->watchers->removeObject(this); IOLockUnlock(fb->lk); if (!isInactive()) { terminate(); } return kIOReturnSuccess; }
	virtual IOReturn externalMethod(uint32_t sel, IOExternalMethodArguments *a, IOExternalMethodDispatch *d, OSObject *t, void *r) APPLE_KEXT_OVERRIDE;
};
OSDefineMetaClassAndStructors(GizaDisplayClient, IOUserClient);

static void setnum(IOService *s, const char *k, uint32_t v) { s->setProperty(k, v, 32); }
bool
IOMobileFramebuffer::start(IOService *p)
{
	if (!IOService::start(p)) { return false; }
	lk = IOLockAlloc(); watchers = OSSet::withCapacity(2); tick = thread_call_allocate(fire, this); nanoseconds_to_absolutetime(16666667, &period);
	OSDictionary *d = OSDictionary::withCapacity(6); struct { const char *k; uint32_t v; } q[] = {{"IOSurfaceWidth", DW}, {"IOSurfaceHeight", DH}, {"IOSurfaceBytesPerElement", 4}, {"IOSurfacePixelFormat", 'BGRA'}};
	for (auto &e : q) { OSNumber *n = OSNumber::withNumber(e.v, 32); d->setObject(e.k, n); n->release(); }
	idle = GizaSurface::make(d); d->release();
	setnum(this, "DisplayWidth", DW); setnum(this, "DisplayHeight", DH); setnum(this, "CanvasWidth", DW); setnum(this, "CanvasHeight", DH); setProperty("external", false); setProperty("DisplayPipeStrideRequirement", 64, 32);
	registerService(); IOLog("giza: display service ready (%dx%d)\n", DW, DH); return true;
}
IOReturn
IOMobileFramebuffer::newUserClient(task_t t, void *sec, UInt32 type, OSDictionary *, IOUserClient **h)
{
	GizaDisplayClient *c = new GizaDisplayClient;
	if (!c) { return kIOReturnNoMemory; }
	if (!c->initWithTask(t, sec, type) || !c->attach(this) || !c->start(this)) { c->release(); return kIOReturnError; }
	*h = c; return kIOReturnSuccess;
}
/* hand the frame to the graphics chip. It keeps the last few frame buffers mapped; they are held until their place is needed. */
static bool
gpu_show(GizaSurface *s)
{
	static struct { GizaSurface *s; uint32_t used; } slot[4]; static uint32_t now; int n = giza_gpu_slots(), k = -1, old = 0;
	if (!n || s->rec.w != DW || s->rec.h != DH || s->rec.bpr != DW * 4 || (s->rec.off & PAGE_MASK)) { return false; }
	for (int i = 0; i < n; i++) { if (slot[i].s == s) { k = i; } if (slot[i].used < slot[old].used) { old = i; } }
	if (k < 0) {
		k = old; if (slot[k].s) { slot[k].s->own->complete(); OSSafeReleaseNULL(slot[k].s); }
		if (s->own->prepare() != kIOReturnSuccess) { return false; }
		bool bad = false; for (uint32_t o = 0; o < DW * DH * 4 && !bad; o += PAGE_SIZE) { IOByteCount l = 0; uint64_t pa = s->own->getPhysicalSegment(s->rec.off + o, &l, kIOMemoryMapperNone); bad = !pa || l < PAGE_SIZE || giza_gpu_map(k, o, pa); }
		if (giza_gpu_flush() || bad) { s->own->complete(); return false; }
		s->retain(); slot[k].s = s;
	}
	slot[k].used = ++now; return giza_gpu_draw(k) == 0;
}
/* copy a finished frame to the panel. The panel wants red first, surfaces are blue first. */
void
IOMobileFramebuffer::show(uint32_t id, const uint32_t *)
{
	GizaSurface *s = GizaSurface::find(id); if (!s) { return; }
	uint32_t pitch = 0; volatile uint32_t *fbp = giza_screen_pixels(&pitch);
	if (fbp && s->own && s->rec.bpe == 4 && s->rec.bpr >= (uint64_t)s->rec.w * 4) {
		if (!frames++) { IOLog("giza: first frame from the window server, surface %d %dx%d %08x\n", id, s->rec.w, s->rec.h, s->rec.fmt); giza_screen_take(); }
		const uint8_t *src = (const uint8_t *)s->own->getBytesNoCopy() + s->rec.off; uint32_t w = s->rec.w, h = s->rec.h;
		static IOLock *one; if (!one) { one = IOLockAlloc(); } IOLockLock(one); bool g = gpu_show(s); IOLockUnlock(one);
		static int mark = -1, since; if (mark != g || ++since > 30) { mark = g; since = 0; for (int y = 6; y < 14; y++) { for (int x = 6; x < 14; x++) { *(volatile uint32_t *)(volatile void *)((volatile uint8_t *)fbp + y * pitch + x * 4) = g ? 0xff00c000u : 0xff0080ffu; } } }   /* corner dot: green = graphics chip, orange = processor */
		if (g) {
		} else if (w <= PW) {   /* fits: copy as is */
			if (h > PH) { h = PH; }
			for (uint32_t y = 0; y < h; y++) {
				const uint64_t *p = (const uint64_t *)(const void *)(src + (uint64_t)y * s->rec.bpr); volatile uint64_t *q = (volatile uint64_t *)(volatile void *)((volatile uint8_t *)fbp + (uint64_t)y * pitch);
				for (uint32_t x = 0; x < w / 2; x++) { uint64_t v = p[x]; q[x] = (v & 0x0000ff000000ff00ULL) | ((v >> 16) & 0x000000ff000000ffULL) | ((v & 0x000000ff000000ffULL) << 16) | 0xff000000ff000000ULL; }
			}
		} else {         /* shrink to the panel's width, centred, averaging four neighbours */
			static uint16_t sx[PW]; static uint32_t sxw; uint32_t ph = (uint32_t)((uint64_t)h * PW / w); if (ph > PH) { ph = PH; } uint32_t top = (PH - ph) / 2;
			if (sxw != w) { for (uint32_t x = 0; x < PW; x++) { uint32_t k = x * w / PW; sx[x] = (uint16_t)(k + 1 < w ? k : w - 2); } sxw = w; }
			for (uint32_t y = 0; y < ph; y++) {
				uint32_t sy = y * h / ph; if (sy + 1 >= h) { sy = h - 2; }
				const uint32_t *a = (const uint32_t *)(const void *)(src + (uint64_t)sy * s->rec.bpr), *b = (const uint32_t *)(const void *)((const uint8_t *)a + s->rec.bpr);
				volatile uint64_t *q = (volatile uint64_t *)(volatile void *)((volatile uint8_t *)fbp + (uint64_t)(y + top) * pitch);
				for (uint32_t x = 0; x < PW; x += 2) {
					uint64_t o = 0;
					for (uint32_t k = 0; k < 2; k++) {
						uint32_t i = sx[x + k], p0 = a[i], p1 = a[i + 1], p2 = b[i], p3 = b[i + 1];
						uint32_t rb = (((p0 & 0xff00ff) + (p1 & 0xff00ff) + (p2 & 0xff00ff) + (p3 & 0xff00ff)) >> 2) & 0xff00ff, g = (((p0 & 0xff00) + (p1 & 0xff00) + (p2 & 0xff00) + (p3 & 0xff00)) >> 2) & 0xff00;
						o |= (uint64_t)((rb >> 16) | ((rb & 0xff) << 16) | g | 0xff000000u) << (32 * k);
					}
					q[x / 2] = o;
				}
			}
		}
	}
	s->release();
}
void IOMobileFramebuffer::arm() { uint64_t now = mach_absolute_time(); due += period; if (due <= now) { due = now + period; } thread_call_enter_delayed(tick, due); }
void
IOMobileFramebuffer::fire(thread_call_param_t a, thread_call_param_t)
{
	IOMobileFramebuffer *f = (IOMobileFramebuffer *)a; uint64_t t = mach_absolute_time(); bool any = false; IOLockLock(f->lk);
	OSCollectionIterator *i = OSCollectionIterator::withCollection(f->watchers);
	while (i) { GizaDisplayClient *c = OSDynamicCast(GizaDisplayClient, i->getNextObject()); if (!c) { break; }
		if (c->on[VSYNC]) { any = true; c->vsync(f->beat, t, f->period); } }
	f->beat++;
	OSSafeReleaseNULL(i); f->running = any; if (any) { f->arm(); } IOLockUnlock(f->lk);
}
IOReturn
GizaDisplayClient::externalMethod(uint32_t sel, IOExternalMethodArguments *a, IOExternalMethodDispatch *, OSObject *, void *)
{
	const uint64_t *in = a->scalarInput; uint32_t ni = a->scalarInputCount; uint64_t *out = a->scalarOutput;
	#define OUT(n) do { if (a->scalarOutputCount < (n)) { return kIOReturnBadArgument; } a->scalarOutputCount = (n); } while (0)
	switch (sel) {
	case 3: OUT(1); out[0] = fb->idle ? fb->idle->rec.id : 0; return kIOReturnSuccess;
	case 4: OUT(1); out[0] = OSIncrementAtomic((volatile SInt32 *)&fb->swap) + 1; return kIOReturnSuccess;
	case 5: { /* finished frame: 0x278 bytes; ids of up to three layers at 0x44, enabled bits at 0xc8 */
		if (a->structureInputSize < 0x278) { return kIOReturnBadArgument; } const uint32_t *q = (const uint32_t *)a->structureInput; static int n; if (n < 4) { n++; IOLog("giza display: swap %d layers %d %d %d mask %x\n", q[0x10], q[0x11], q[0x12], q[0x13], q[0x32]); }
		for (int i = 0; i < 3; i++) { if (q[0x11 + i]) { fb->show(q[0x11 + i], q); } } return kIOReturnSuccess; }
	case 7: OUT(1); out[0] = 0x6769; return kIOReturnSuccess;
	case 8: OUT(2); out[0] = DW; out[1] = DH; return kIOReturnSuccess;
	case 0x12: OUT(1); out[0] = 1; return kIOReturnSuccess;
	case 0x19: OUT(1); out[0] = 1; return kIOReturnSuccess;
	case 0x31: OUT(1); out[0] = 1; return kIOReturnSuccess;   /* may this frame buffer be reused? Always: a frame is copied to the panel at once */
	case 0x1c: OUT(1); out[0] = 326; return kIOReturnSuccess;   /* dots per inch */
	case 0x1d: if (a->structureOutputSize < 8) { return kIOReturnBadArgument; } ((float *)a->structureOutput)[0] = 119.7f; ((float *)a->structureOutput)[1] = 159.6f; a->structureOutputSize = 8; return kIOReturnSuccess;   /* millimetres */
	case 0x48: { if (ni < 4) { return kIOReturnBadArgument; } uint32_t k = (uint32_t)in[2]; static int n48; if (n48 < 6) { n48++; IOLog("giza display: refresh signal %d %s, port %p\n", k, in[0] ? "on" : "off", k < 8 ? port[k] : NULL); } if (k > 7) { return kIOReturnBadArgument; }
		IOLockLock(fb->lk); if (in[0] && port[k]) { setAsyncReference64(ref[k], port[k], in[0], in[1], owner);   /* with the task, so the message uses the 64-bit layout */ on[k] = true; fb->watchers->setObject(this); if (k == VSYNC && !fb->running) { fb->running = true; fb->due = mach_absolute_time(); fb->arm(); } } else { on[k] = false; } IOLockUnlock(fb->lk); return kIOReturnSuccess; }
	case 6: case 0xa: case 0xb: case 0xc: case 0xd: case 0x10: case 0x11: case 0x13: case 0x14: case 0x16: case 0x1b: case 0x1e: case 0x1f: case 0x21: case 0x22: case 0x23: case 0x32: case 0x33: case 0x34: case 0x35: case 0x37: case 0x39: case 0x45: case 0x49: case 0x4d: case 0x50: return kIOReturnSuccess;
	case 0xf: for (uint32_t i = 0; i < a->scalarOutputCount; i++) { out[i] = 0; } return kIOReturnSuccess;   /* colour remap: off */
	case 0x4a: return kIOReturnUnsupported;   /* optional frame details */
	default: IOLog("giza display: call %#x not supported (%d in, %d out)\n", sel, ni, a->scalarOutputCount); return kIOReturnUnsupported;
	}
}

/* called once by the platform driver */
void giza_display_start(IOService *provider);
void
giza_display_start(IOService *provider)
{
	gLock = IOLockAlloc();
	GizaSurfaceRoot *r = new GizaSurfaceRoot; if (r && r->init() && r->attach(provider) && r->start(provider)) { r->setName("IOCoreSurfaceRoot"); r->setProperty("IOUserClientClass", "IOSurfaceRootUserClient"); r->registerService(); IOLog("giza: surface service ready\n"); }
	IOMobileFramebuffer *f = new IOMobileFramebuffer; if (f && f->init() && f->attach(provider)) { f->start(provider); }
}
