/*
 * Starts Apple's open source HFS+ (hfs-522.100.5), statically linked instead of loaded as a kext.
 * Mirrors com_apple_filesystems_hfs::start() in hfs/core/hfs_iokit.cpp, minus the IOMedia lookups.
 */
#include <mach/vm_statistics.h>
#include <sys/mount.h>
#include <sys/vnode_if.h>
#include <libkern/libkern.h>
#include "hfs.h"
#include "hfs_iokit.h"

extern struct vnodeopv_desc hfs_vnodeop_opv_desc, hfs_specop_opv_desc, hfs_fifoop_opv_desc;
extern struct vfsops hfs_vfsops;
extern int hfs_converterinit(void);
extern void giza_policy_start(void);
extern void giza_touch_start(void);

#ifndef panic_on_assert
bool panic_on_assert = true;
#endif

int
giza_hfs_start(void)
{
	static int done;
	static vfstable_t handle;
	struct vnodeopv_desc *descs[] = { &hfs_vnodeop_opv_desc, &hfs_specop_opv_desc, &hfs_fifoop_opv_desc };
	struct vfs_fsentry vfe = {
		.vfe_vfsops = &hfs_vfsops, .vfe_vopcnt = 3, .vfe_opvdescs = descs, .vfe_fsname = "hfs",
		.vfe_flags = VFS_TBLNOTYPENUM | VFS_TBLLOCALVOL | VFS_TBLREADDIR_EXTENDED | VFS_TBL64BITREADY |
		    VFS_TBLVNOP_PAGEOUTV2 | VFS_TBLVNOP_PAGEINV2 | VFS_TBLTHREADSAFE | VFS_TBLCANMOUNTROOT | VFS_TBLNATIVEXATTR
	};
	if (done) { return 0; }
	done = 1;
	giza_policy_start();
	giza_touch_start();
	hfs_converterinit();
	int ret = vfs_fsadd(&vfe, &handle);
	if (ret) { printf("giza: hfs registration failed (%d)\n", ret); return ret; }
	hfs_init_zones();
	hfs_sysctl_register();
	printf("giza: hfs+ filesystem ready\n");
	return 0;
}

int hfs_is_ejectable(const char *d) { (void)d; return 0; }
void hfs_iterate_media_with_content(const char *c, int (*f)(const char *, const char *, void *), void *a) { (void)c; (void)f; (void)a; }
kern_return_t hfs_get_platform_serial_number(char *s, uint32_t n) { if (n) { strlcpy(s, "GIZA00000001", n); } return KERN_SUCCESS; }

/* allocation accounting: charge HFS memory to the file subsystem, there is no kext to charge */
uint32_t OSKextGetCurrentLoadTag(void);
uint32_t OSKextGetCurrentLoadTag(void) { return VM_KERN_MEMORY_FILE; }
