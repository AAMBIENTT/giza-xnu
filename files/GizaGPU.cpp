/*
 * The graphics chip as programs see it. iPadOS's GPU driver loader looks for an "IOAcceleratorES" service and opens the
 * plug-in it names (GizaGL.bundle, Mesa's open source driver). Memory and jobs are handed on to giza_gpu.c.
 */
#include <IOKit/IOService.h>
#include <IOKit/IOUserClient.h>
#include <IOKit/IOMemoryDescriptor.h>
#include <IOKit/IOLib.h>

extern "C" {
int giza_gpu_here(void), giza_gpu_user_map(uint32_t, uint64_t (*)(void *, uint32_t), void *, uint32_t *), giza_gpu_user_run(uint32_t, uint32_t, uint32_t *);
void giza_gpu_user_unmap(uint32_t, uint32_t);
}
class IOAcceleratorES : public IOService
{
	OSDeclareDefaultStructors(IOAcceleratorES);
public:
	virtual IOReturn newUserClient(task_t t, void *sec, UInt32 type, OSDictionary *p, IOUserClient **h) APPLE_KEXT_OVERRIDE;
};
OSDefineMetaClassAndStructors(IOAcceleratorES, IOService);

struct GPiece { IOMemoryDescriptor *m; uint32_t va, size; };
#define CHUNK 256
class GizaGPUClient : public IOUserClient
{
	OSDeclareDefaultStructors(GizaGPUClient);
public:
	task_t owner; IOLock *lk; GPiece *part[64];                     /* up to 16384 pieces of memory */
	virtual bool initWithTask(task_t t, void *s, UInt32 ty) APPLE_KEXT_OVERRIDE { if (!IOUserClient::initWithTask(t, s, ty)) { return false; } owner = t; bzero(part, sizeof(part)); return (lk = IOLockAlloc()) != NULL; }
	virtual IOReturn clientClose() APPLE_KEXT_OVERRIDE { if (!isInactive()) { terminate(); } return kIOReturnSuccess; }
	virtual void free() APPLE_KEXT_OVERRIDE;
	virtual IOReturn externalMethod(uint32_t sel, IOExternalMethodArguments *a, IOExternalMethodDispatch *d, OSObject *t, void *r) APPLE_KEXT_OVERRIDE;
	void drop(GPiece *g) { if (g->m) { giza_gpu_user_unmap(g->va, g->size); g->m->complete(); g->m->release(); g->m = NULL; } }
};
OSDefineMetaClassAndStructors(GizaGPUClient, IOUserClient);

void
GizaGPUClient::free()
{
	for (auto &p : part) { if (p) { for (int i = 0; i < CHUNK; i++) { drop(&p[i]); } IOFree(p, sizeof(GPiece) * CHUNK); p = NULL; } }
	if (lk) { IOLockFree(lk); lk = NULL; } IOUserClient::free();
}
IOReturn
IOAcceleratorES::newUserClient(task_t t, void *sec, UInt32 type, OSDictionary *, IOUserClient **h)
{
	GizaGPUClient *c = new GizaGPUClient; if (!c) { return kIOReturnNoMemory; }
	if (!c->initWithTask(t, sec, type) || !c->attach(this) || !c->start(this)) { c->release(); return kIOReturnError; }
	*h = c; return kIOReturnSuccess;
}
static uint64_t
page_of(void *m, uint32_t off)
{
	IOByteCount l = 0; uint64_t pa = ((IOMemoryDescriptor *)m)->getPhysicalSegment(off, &l, kIOMemoryMapperNone); return l < 4096 ? 0 : pa;
}
IOReturn
GizaGPUClient::externalMethod(uint32_t sel, IOExternalMethodArguments *a, IOExternalMethodDispatch *, OSObject *, void *)
{
	switch (sel) {
	case 0: if (a->scalarOutputCount < 2) { return kIOReturnBadArgument; } a->scalarOutput[0] = (uint64_t)giza_gpu_here(); a->scalarOutput[1] = 1; a->scalarOutputCount = 2; return kIOReturnSuccess;
	case 1: {                                                        /* memory the chip may use: address, size -> chip address, number */
		if (a->scalarInputCount != 2 || a->scalarOutputCount < 2) { return kIOReturnBadArgument; }
		uint64_t at = a->scalarInput[0], n = a->scalarInput[1]; if ((at & 0x3fff) || !n || n > 0x20000000) { return kIOReturnBadArgument; } n = (n + 0x3fff) & ~0x3fffULL;
		IOMemoryDescriptor *m = IOMemoryDescriptor::withAddressRange(at, n, kIODirectionInOut, owner); if (!m) { return kIOReturnNoMemory; }
		IOReturn e = m->prepare(); if (e) { m->release(); return e; }
		GPiece g = { m, 0, (uint32_t)n }; if (giza_gpu_user_map(g.size, page_of, m, &g.va)) { m->complete(); m->release(); return kIOReturnNoSpace; }
		IOLockLock(lk);
		for (int i = 0; i < 64; i++) {
			if (!part[i]) { part[i] = (GPiece *)IOMalloc(sizeof(GPiece) * CHUNK); if (!part[i]) { break; } bzero(part[i], sizeof(GPiece) * CHUNK); }
			for (int k = 0; k < CHUNK; k++) { if (!part[i][k].m) { part[i][k] = g; IOLockUnlock(lk); a->scalarOutput[0] = g.va; a->scalarOutput[1] = (uint64_t)(i * CHUNK + k + 1); a->scalarOutputCount = 2; return kIOReturnSuccess; } }
		}
		IOLockUnlock(lk); drop(&g); return kIOReturnNoResources; }
	case 2: {
		if (a->scalarInputCount != 1) { return kIOReturnBadArgument; } uint64_t i = a->scalarInput[0] - 1; if (i >= 64 * CHUNK || !part[i / CHUNK]) { return kIOReturnBadArgument; }
		IOLockLock(lk); GPiece g = part[i / CHUNK][i % CHUNK]; part[i / CHUNK][i % CHUNK].m = NULL; IOLockUnlock(lk); if (!g.m) { return kIOReturnBadArgument; } drop(&g); return kIOReturnSuccess; }
	case 3: {                                                        /* run a chain of work and wait for it */
		uint32_t f = 0; if (a->scalarInputCount != 2 || a->scalarOutputCount < 3 || a->scalarInput[0] >> 32) { return kIOReturnBadArgument; } if (!giza_gpu_here()) { return kIOReturnNotReady; }
		a->scalarOutput[0] = (uint32_t)giza_gpu_user_run((uint32_t)a->scalarInput[0], (uint32_t)a->scalarInput[1] & 1, &f); a->scalarOutput[1] = f; a->scalarOutput[2] = 0; a->scalarOutputCount = 3; return kIOReturnSuccess; }
	}
	return kIOReturnUnsupported;
}

void giza_gpu_service(void);
void
giza_gpu_service(void)
{
	IOAcceleratorES *k = new IOAcceleratorES; IOService *res = IOService::getResourceService();
	if (k && res && k->init() && k->attach(res) && k->start(res)) { k->setName("GizaGPU"); k->setProperty("MetalPluginName", "GizaGL"); k->setProperty("MetalPluginClassName", "GizaGLDevice"); k->registerService(); IOLog("giza: graphics service ready (%s)\n", giza_gpu_here() ? "Mali-T720" : "no chip"); }
}
