/*
 * Serves one file on the microSD card (found by the loader) as read-only /dev/md0.
 * memdev.c hands reads for device 0 to giza_card_read(); writes are refused there and the card driver has no write path.
 */
#include <stdint.h>
#include <sys/types.h>
#include <sys/errno.h>
#include <sys/systm.h>
#include <sys/param.h>
#include <kern/locks.h>
#include <mach/vm_param.h>

extern int printf(const char *, ...);
extern vm_offset_t ml_io_map(vm_offset_t, vm_size_t);
extern void delay(int);
extern dev_t mdevadd(int, uint64_t, unsigned int, int);
extern pmap_t kernel_pmap;
extern ppnum_t pmap_find_phys(pmap_t, addr64_t);
extern void bcopy_phys(addr64_t, addr64_t, vm_size_t);

typedef uint8_t u8; typedef uint32_t u32; typedef uint64_t u64;
static volatile u32 *card;
#define SM(off) card[(off) / 4]
#define sd_us(n) delay(n)
#include "giza_sd.h"
#include "giza_box.h"

#define GIZA_VAR_MB 96
extern vm_map_t kernel_map;
extern kern_return_t kmem_alloc_pageable(vm_map_t, vm_offset_t *, vm_size_t, vm_tag_t);
static struct giza_sd sd;
static struct { u32 lba, n; } ext[64];
static u32 pieces, kind;
static u64 total;
static lck_mtx_t *lock;

int giza_card_owns(int devid);
int giza_card_owns(int devid) { return devid == 0 && kind != 0; }

int giza_card_read(uint64_t off, void *va, uint32_t n);
int
giza_card_read(uint64_t off, void *va, uint32_t n)
{
	u32 sec = (u32)(off / 512), cnt = n / 512, i, e = 0;
	u8 *d = va;
	if ((off | n) & 511 || ((uintptr_t)va & 3) || off + n > total) { return EINVAL; }
	lck_mtx_lock(lock);
	for (i = 0; i < pieces && cnt && !e; i++) {
		if (sec >= ext[i].n) { sec -= ext[i].n; continue; }
		u32 k = ext[i].n - sec;
		if (k > cnt) { k = cnt; }
		if (kind == 1) {
			e = (u32)sd_read(&sd, ext[i].lba + sec, k, (volatile u32 *)d);
		} else {                /* emulator: the card is an image in memory */
			u64 src = 0xA0000000ULL + (u64)(ext[i].lba + sec) * 512;
			for (u32 l = k * 512, o = 0; l;) {
				u64 v = (u64)(uintptr_t)d + o;
				u32 c = 4096 - (v & 4095), c2 = 4096 - ((src + o) & 4095);
				if (c > c2) { c = c2; }
				if (c > l) { c = l; }
				bcopy_phys(src + o, ((u64)pmap_find_phys(kernel_pmap, v) << 12) | (v & 4095), c);
				o += c; l -= c;
			}
		}
		d += k * 512; cnt -= k; sec = 0;
	}
	lck_mtx_unlock(lock);
	if (e) { printf("giza: card read failed, code %d at %lld\n", e, off); return EIO; }
	return cnt ? EIO : 0;
}

void giza_card_start(volatile uint32_t *box);
void
giza_card_start(volatile uint32_t *box)
{
	u32 i;
	if (!box[B_CARD]) { return; }
	lock = lck_mtx_alloc_init(lck_grp_alloc_init("giza card", LCK_GRP_ATTR_NULL), LCK_ATTR_NULL);
	card = (volatile u32 *)ml_io_map(0x11240000, 0x1000);
	sd.hc = box[B_CARD + 1]; sd.blocks = box[B_CARD + 2]; sd.rca = box[B_CARD + 3];
	total = ((u64)box[B_CARD + 5] << 32 | box[B_CARD + 4]) & ~4095ULL;
	pieces = box[B_CARD + 6];
	if (pieces > 64) { return; }
	for (i = 0; i < pieces; i++) { ext[i].lba = box[B_CARD + 8 + 2 * i]; ext[i].n = box[B_CARD + 9 + 2 * i]; }
	kind = box[B_CARD];
	mdevadd(0, 0x100000000ULL, (unsigned int)(total >> 12), 1);     /* address is a placeholder, never used */
	{       /* an empty disk in pageable memory for /var: only the parts that get used take up memory */
		vm_offset_t va = 0;
		if (kmem_alloc_pageable(kernel_map, &va, GIZA_VAR_MB << 20, VM_KERN_MEMORY_FILE) == 0) { mdevadd(2, (uint64_t)va >> 12, GIZA_VAR_MB << 8, 0); }
	}
	printf("giza: iPadOS disk on the card, %lld MB in %d piece(s), read-only\n", total >> 20, pieces);
}
