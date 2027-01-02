/*
 * Stand-in "AppleKeyStore" for a tablet with no secure element.
 * It reports one key bag that is always unlocked and has no passcode. It protects nothing:
 * there are no keys here, and requests to wrap or unwrap keys are refused, not faked.
 */
#include <IOKit/IOService.h>
#include <IOKit/IOUserClient.h>
#include <IOKit/IOLib.h>

#define BAG       1           /* the only key bag */
#define STATE     (2 | 4)     /* bit 0 locked, bit 1 no passcode set, bit 2 has been unlocked since start */

class AppleKeyStore : public IOService
{
	OSDeclareDefaultStructors(AppleKeyStore);
public:
	virtual IOReturn newUserClient(task_t t, void *sec, UInt32 type, OSDictionary *p, IOUserClient **h) APPLE_KEXT_OVERRIDE;
};
OSDefineMetaClassAndStructors(AppleKeyStore, IOService);

class GizaKeyClient : public IOUserClient
{
	OSDeclareDefaultStructors(GizaKeyClient);
public:
	mach_port_t note; int pid;
	virtual IOReturn clientClose() APPLE_KEXT_OVERRIDE { if (!isInactive()) { terminate(); } return kIOReturnSuccess; }
	virtual void free() APPLE_KEXT_OVERRIDE { if (note) { releaseNotificationPort(note); note = MACH_PORT_NULL; } IOUserClient::free(); }
	/* lock state never changes, so the port is kept but nothing is ever sent */
	virtual IOReturn registerNotificationPort(mach_port_t p, UInt32, io_user_reference_t) APPLE_KEXT_OVERRIDE { if (note) { releaseNotificationPort(note); } note = p; return kIOReturnSuccess; }
	virtual IOReturn externalMethod(uint32_t sel, IOExternalMethodArguments *a, IOExternalMethodDispatch *d, OSObject *t, void *r) APPLE_KEXT_OVERRIDE;
};
OSDefineMetaClassAndStructors(GizaKeyClient, IOUserClient);

IOReturn
AppleKeyStore::newUserClient(task_t t, void *sec, UInt32 type, OSDictionary *, IOUserClient **h)
{
	GizaKeyClient *c = new GizaKeyClient;
	if (!c) { return kIOReturnNoMemory; }
	if (!c->initWithTask(t, sec, type) || !c->attach(this) || !c->start(this)) { c->release(); return kIOReturnError; }
	*h = c; return kIOReturnSuccess;
}

extern "C" int proc_selfpid(void);
IOReturn
GizaKeyClient::externalMethod(uint32_t sel, IOExternalMethodArguments *a, IOExternalMethodDispatch *, OSObject *, void *)
{
	#define OUT(v) do { if (a->scalarOutputCount < 1) { return kIOReturnBadArgument; } a->scalarOutput[0] = (v); a->scalarOutputCount = 1; return kIOReturnSuccess; } while (0)
	switch (sel) {
	case 0x00: return kIOReturnSuccess;   /* open */
	case 0x0e: OUT(BAG);                  /* which bag is the system bag */
	case 0x07: OUT(STATE);                /* lock state */
	case 0x1a: case 0x1b: case 0x64: case 0x65: return kIOReturnSuccess;   /* hold or release "stay unlocked": it never locks */
	case 0x11: case 0x23: {               /* device state: a DER set of (name, number) pairs */
		static const struct { const char *k; uint8_t v; } f[] = {
			{"ss", STATE}, {"sls", 3 /* unlocked, no passcode set */}, {"sb", 0}, {"sfa", 0}, {"sgs", 0}, {"sas", 0}, {"sgpe", 0}, {"srcd", 0}, {"sr", 0} };
		uint8_t b[128]; uint32_t n = 2; if (!a->structureOutput) { return kIOReturnBadArgument; }
		for (auto &e : f) { uint8_t l = (uint8_t)strlen(e.k); b[n++] = 0x30; b[n++] = (uint8_t)(l + 5); b[n++] = 0x0c; b[n++] = l; memcpy(b + n, e.k, l); n += l; b[n++] = 2; b[n++] = 1; b[n++] = e.v; }
		b[0] = 0x31; b[1] = (uint8_t)(n - 2); if (n - 2 > 127 || a->structureOutputSize < n) { return kIOReturnNoSpace; }
		memcpy(a->structureOutput, b, n); a->structureOutputSize = n; return kIOReturnSuccess; }
	default: break;
	}
	/* name each kind of request once per program, so the log shows what is really needed */
	static uint32_t seen[64]; static int n; uint32_t k = ((uint32_t)proc_selfpid() << 8) | (sel & 0xff); bool old = false;
	for (int i = 0; i < n && i < 64; i++) { if (seen[i] == k) { old = true; } }
	if (!old && n < 64) { seen[n++] = k; IOLog("giza keys: pid %d request %#x refused (in %d, %d bytes; out %d, %d bytes; first %#llx)\n", proc_selfpid(), sel, a->scalarInputCount, a->structureInputSize, a->scalarOutputCount, a->structureOutputSize, a->scalarInputCount ? a->scalarInput[0] : 0ULL); }
	return kIOReturnUnsupported;
}

/* called once by the platform driver; programs look for IOService:/IOResources/AppleKeyStore */
void giza_keys_start(void);
void
giza_keys_start(void)
{
	AppleKeyStore *k = new AppleKeyStore; IOService *res = IOService::getResourceService();
	if (k && res && k->init() && k->attach(res) && k->start(res)) { k->setName("AppleKeyStore"); k->registerService(); IOLog("giza: key store stand-in ready (no passcode, no encryption)\n"); }
	else { IOLog("giza: key store stand-in failed\n"); }
}
