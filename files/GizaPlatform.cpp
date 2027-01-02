/*
 * Minimal platform expert for Amazon Fire HD 8 2016 (giza, MT8163) on XNU's BCM2837 target.
 * Claims the board, registers the boot CPU, and lets matching continue. No device drivers.
 * Timer interrupts are delivered by the EL2 monitor in the loader as virtual FIQs.
 */
#include <IOKit/IOPlatformExpert.h>
#include <IOKit/IODeviceTreeSupport.h>
#include <IOKit/IOLib.h>
extern "C" {
#include <machine/machine_routines.h>
void giza_trust_set(const void *, unsigned int);
}

class GizaPlatformExpert : public IODTPlatformExpert
{
	OSDeclareDefaultStructors(GizaPlatformExpert);
public:
	virtual bool start(IOService * provider) APPLE_KEXT_OVERRIDE;
	virtual const char * deleteList(void) APPLE_KEXT_OVERRIDE;
	virtual const char * excludeList(void) APPLE_KEXT_OVERRIDE;
	virtual bool getMachineName(char * name, int maxLength) APPLE_KEXT_OVERRIDE;
	virtual bool getModelName(char * name, int maxLength) APPLE_KEXT_OVERRIDE;
};

extern void giza_display_start(IOService *);
extern void giza_keys_start(void);
extern void giza_gpu_service(void);
static volatile bool gGizaReady;

/* StartIOKit calls this so BSD never races ahead of the platform expert. */
extern "C" void
giza_wait_platform(void)
{
	for (int i = 0; i < 5000 && !gGizaReady; i++) { IOSleep(1); }
	if (!gGizaReady) { IOLog("giza: platform still not ready after 5 s, continuing\n"); }
}

#define super IODTPlatformExpert
OSDefineMetaClassAndStructors(GizaPlatformExpert, IODTPlatformExpert);

bool
GizaPlatformExpert::start(IOService * provider)
{
	ml_processor_info_t            info;
	processor_t                    processor = NULL;
	ipi_handler_t                  ipi = NULL;
	perfmon_interrupt_handler_func pmi = NULL;
	kern_return_t                  kr;

	IOLog("giza: platform expert starting\n");
	ml_init_max_cpus(1);

	bzero(&info, sizeof(info));
	info.cpu_id       = (cpu_id_t)this;
	info.log_id       = 0;
	info.phys_id      = 0;
	info.cluster_type = CLUSTER_TYPE_SMP;
	info.l2_cache_size = 512 * 1024;
	kr = ml_processor_register(&info, &processor, &ipi, &pmi);
	IOLog("giza: cpu0 registered (%d)\n", kr);

	if (!super::start(provider)) {
		IOLog("giza: platform start failed\n");
		return false;
	}
	/* Apple's published list of approved program hashes (from the IPSW), sorted, 20 bytes each; placed by the loader */
	IORegistryEntry * chosen = IORegistryEntry::fromPath("/chosen", gIODTPlane);
	OSData * trust = chosen ? OSDynamicCast(OSData, chosen->getProperty("giza-trust")) : NULL;
	if (trust) { trust->retain(); giza_trust_set(trust->getBytesNoCopy(), trust->getLength()); }
	OSSafeReleaseNULL(chosen);
	registerService();
	giza_display_start(this);
	giza_keys_start();
	giza_gpu_service();
	IOLog("giza: platform ready\n");
	gGizaReady = true;
	return true;
}

const char * GizaPlatformExpert::deleteList(void) { return "()"; }
const char * GizaPlatformExpert::excludeList(void) { return "('chosen','memory','options','aliases','defaults','cpus')"; }
bool GizaPlatformExpert::getMachineName(char * name, int maxLength) { strlcpy(name, "iPad5,1", maxLength); return true; }
bool GizaPlatformExpert::getModelName(char * name, int maxLength) { strlcpy(name, "J96AP", maxLength); return true; }
