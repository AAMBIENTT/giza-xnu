/* hfs/core/kext-config.h for giza: the macOS feature set, but QUOTA off as on iOS (this kernel has no quota support) */
#ifndef _hfs_config_
#define _hfs_config_
#define HFS_COMPRESSION 1
#define FIFO 1
#define QUOTA 0
#define NAMEDSTREAMS 1
#define CONFIG_HFS_DIRLINK 1
#define CONFIG_SEARCHFS 1
#endif
