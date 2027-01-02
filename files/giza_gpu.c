/*
 * The tablet's graphics chip (ARM Mali-T720), used for one job so far: shrinking each finished iPad-size frame onto the panel.
 * Power, clock and register steps follow the public Linux sources for this chip; the drawing job itself is a recording of Mesa's
 * open source driver (giza_gpu_shrink.h). Nothing here runs in the emulator, and any failure falls back to the CPU.
 */
#include <stdint.h>
#include <sys/types.h>
#include <sys/systm.h>
#include <kern/locks.h>
#include "giza_box.h"
#include "giza_gpu_shrink.h"

extern int printf(const char *, ...);
extern vm_offset_t ml_io_map(vm_offset_t, vm_size_t);
extern vm_offset_t ml_io_map_wcomb(vm_offset_t, vm_size_t);
extern void delay(int);
extern void IOSleep(unsigned int);
extern uint64_t mach_absolute_time(void);
typedef lck_mtx_t IOLock; extern IOLock *IOLockAlloc(void);
#define IOLockLock(l) lck_mtx_lock(l)
#define IOLockUnlock(l) lck_mtx_unlock(l)

typedef uint32_t u32; typedef uint64_t u64;
#define GP_BASE  0x90000000UL          /* above the memory the kernel was given, below the screen */
#define GP_TABS  64
#define GP_BACK  (GP_BASE + 0x100000)  /* what the job's own buffers live in, GV_LO upwards */
#define GV_TOP   0xf8400000u           /* 4 MB of the 128 MB shape heap is plenty for one rectangle */
#define GV_PANEL 0xe0000000u
#define GV_SLOT(s) (0xd0000000u + (u32)(s) * 0x1000000u)
#define SLOTS 3
#define UT_BASE 0x96000000UL          /* page tables for programs' memory */
#define DSB() __asm__ volatile("dsb sy")

static volatile u32 *gpu; static volatile u64 *tabs; static volatile u32 *pages[GV_PAGES];
static u32 cores, used, ready, panel_off; static u64 tick_hz = 13000000;
static u32 rd(u32 o) { DSB(); return gpu[o / 4]; }
static void wr(u32 o, u32 v) { DSB(); gpu[o / 4] = v; DSB(); }
static int
until(volatile u32 *r, u32 mask, u32 want, u32 us)
{
	u32 i; for (i = 0; i < us / 2; i++) { DSB(); if ((*r & mask) == want) { return 0; } delay(2); } return 1;
}
#define WAIT(o, m, w, us) until(&gpu[(o) / 4], m, w, us)

static int
domain(volatile u32 *spm, u32 off, u32 sta, u32 pdn, u32 ack)
{
	volatile u32 *c = &spm[off / 4]; u32 v = *c;
#define STEP(x) do { v = (x); *c = v; DSB(); } while (0)
	STEP(v | 4); STEP(v | 8);
	if (until(&spm[0x60c / 4], sta, sta, 200000) || until(&spm[0x610 / 4], sta, sta, 200000)) { return 1; }
	STEP(v & ~16u); STEP(v & ~2u); STEP(v | 1); STEP(v & ~pdn);
	return ack && until(c, ack, 0, 200000);
}
static int
wake(void)                                                             /* reset the chip and switch its parts on */
{
	u32 l2, ti;
	wr(0x28, 0); wr(0x1008, 0); wr(0x2008, 0); wr(0x24, ~0u); wr(0x30, 1);
	if (WAIT(0x20, 1u << 8, 1u << 8, 200000)) { return 5; }
	wr(0x24, ~0u); wr(0xf04, 1u << 25); wr(0xf0c, rd(0xf0c) & ~0x0f000000u);
	l2 = rd(0x120); ti = rd(0x110); cores = rd(0x100);
	wr(0x1a0, l2); if (WAIT(0x160, l2, l2, 200000)) { return 6; }
	wr(0x190, ti); if (WAIT(0x150, ti, ti, 200000)) { return 7; }
	wr(0x180, cores); if (WAIT(0x140, cores, cores, 200000)) { return 8; }
	return 0;
}
static int
power_up(void)
{
	volatile u32 *top = (volatile u32 *)ml_io_map(0x10000000, 0x2000), *spm = (volatile u32 *)ml_io_map(0x10006000, 0x1000);
	volatile u32 *pll = (volatile u32 *)ml_io_map(0x1000c000, 0x1000), *mfg = (volatile u32 *)ml_io_map(0x13000000, 0x1000);
	gpu = (volatile u32 *)ml_io_map(0x13040000, 0x4000);
#define MUX(sel) do { top[0x50 / 4] = (top[0x50 / 4] & ~((1u << 31) | (3u << 24))) | ((u32)(sel) << 24); DSB(); top[1] = 1u << 7; DSB(); delay(50); } while (0)
	MUX(0);                                                         /* slow clock while powering up */
	spm[0] = (0xb16u << 16) | 1; DSB();
	if (domain(spm, 0x2c4, 1u << 23, 0xf00, 0)) { return 1; }
	top[0x1220 / 4] &= ~((1u << 21) | (1u << 23)); DSB();
	if (until(&top[0x1228 / 4], (1u << 21) | (1u << 23), 0, 100000)) { return 2; }
	if (domain(spm, 0x214, 1u << 4, 0x3f00, 1u << 16)) { return 3; }
	mfg[2] = 1; DSB(); delay(20);
	if (rd(0) >> 16 != 0x720) { return 4; }
	pll[0x24c / 4] |= 1; DSB(); delay(5); pll[0x24c / 4] &= ~2u; DSB(); delay(5); pll[0x240 / 4] &= ~1u; DSB(); delay(5);
	pll[0x244 / 4] = (1u << 31) | (2u << 24) | (299u * 4 * 8192 / 13); DSB(); delay(5); pll[0x240 / 4] |= 1; DSB(); delay(100);
	MUX(1);                                                         /* 299 MHz, its slowest normal speed */
	return wake();
}

#define AS(r) (0x2400 + (r))
#define PTE(pa) ((u64)(pa) | (1u << 6) | (1u << 7) | 1)                 /* readable, writable page */
static volatile u64 *
leaf(u32 va)
{
	volatile u64 *l2 = tabs + 2 * 512; u32 i = (va >> 21) & 511;
	if (!(l2[i] & 1)) {
		u32 k; volatile u64 *t; if (used >= GP_TABS) { return NULL; }
		t = tabs + 512 * used; for (k = 0; k < 512; k++) { t[k] = 2; }
		DSB(); l2[i] = (GP_BASE + 4096UL * used) | 3; used++;
	}
	return tabs + (l2[i] - GP_BASE - 3) / 8 + ((va >> 12) & 511);
}
static int as_cmd(u32 c) { if (WAIT(AS(0x28), 1, 0, 50000)) { return 1; } wr(AS(0x18), c); return WAIT(AS(0x28), 1, 0, 50000); }
static int forget(void) { DSB(); wr(AS(0x10), 31); wr(AS(0x14), 0); return as_cmd(2) || as_cmd(4); }   /* drop cached page tables */

static int
view(void)
{
	u64 root = GP_BASE | 3 | 4; wr(0x2004, ~0u); wr(AS(0), (u32)root); wr(AS(4), 0); wr(AS(8), 0x4d4f48); wr(AS(0xc), 0);
	return as_cmd(1) || forget() ? 4 : 0;
}
static int user_tables(void);
static int
map_all(u32 screen)
{
	u32 i, va;
	tabs = (volatile u64 *)ml_io_map_wcomb(GP_BASE, GP_TABS * 4096UL); if (!tabs) { return 1; }
	for (i = 0; i < 3 * 512; i++) { tabs[i] = 2; }
	tabs[0] = (GP_BASE + 4096) | 3; tabs[512 + 3] = (GP_BASE + 8192) | 3; used = 3;
	for (va = GV_LO; va < GV_TOP; va += 4096) { volatile u64 *p = leaf(va); if (!p) { return 2; } *p = PTE(GP_BACK + (va - GV_LO)); }
	screen += 107 * 3200; panel_off = screen & 4095; screen &= ~4095u;       /* the picture starts 107 lines down */
	for (i = 0; i < 0x342000; i += 4096) { volatile u64 *p = leaf(GV_PANEL + i); if (!p) { return 2; } *p = PTE(screen + i); }
	for (i = 0; i < GV_PAGES; i++) { if (!(pages[i] = (volatile u32 *)ml_io_map_wcomb(GP_BACK + (gv_page[i] - GV_LO), 4096))) { return 3; } }
	if (user_tables()) { return 5; } tabs[512 + 1] = UT_BASE | 3; tabs[512 + 2] = (UT_BASE + 4096) | 3;
	return view();
}

/* write the CPU's finished pixels out to memory, where the graphics chip looks: whole cache at once, it is far smaller than a frame */
static void
clean_cache(int drop)                                                  /* drop: also forget what was read before, the chip is about to change it */
{
	u64 lv; DSB();
	for (lv = 0; lv < 2; lv++) {
		u64 id, set, way, sets, ways; u32 line, shift;
		__asm__ volatile("msr csselr_el1, %1; isb; mrs %0, ccsidr_el1" : "=r"(id) : "r"(lv << 1));
		line = (u32)(id & 7) + 4; ways = ((id >> 3) & 0x3ff) + 1; sets = ((id >> 13) & 0x7fff) + 1; shift = (u32)__builtin_clz((u32)(ways - 1));
		for (way = 0; way < ways; way++) { for (set = 0; set < sets; set++) { u64 w = (way << shift) | (set << line) | (lv << 1); if (drop) { __asm__ volatile("dc cisw, %0" :: "r"(w)); } else { __asm__ volatile("dc csw, %0" :: "r"(w)); } } }
		DSB();
	}
}

static u32
run(u32 head, u32 slot, u32 nap)
{
	u32 b = 0x1800 + slot * 0x80, done = 1u << slot, bad = 0x10000u << slot, s, i;
	wr(0x1004, done | bad); wr(b + 0x40, head); wr(b + 0x44, 0); wr(b + 0x50, cores); wr(b + 0x54, 0); wr(b + 0x58, (3u << 12) | (3u << 8) | (1u << 10) | (8u << 16)); wr(b + 0x60, 1);
	if (!nap) { for (i = 0; i < 400; i++) { s = rd(0x1000); if (s & (done | bad) || rd(0x2000)) { break; } delay(5); } nap = i == 400 && slot == 0; } else { IOSleep(nap); }                                       /* let the programs use the processor meanwhile */
	for (i = 0; i < 2000; i++) {
		s = rd(0x1000); if (s & bad) { return rd(b + 0x24) | 0x80000000u; } if (s & done) { return 0; } if (rd(0x2000)) { return 0x40000000u | rd(AS(0x1c)); }
		if (nap) { IOSleep(1); } else { delay(20); }
	}
	return 0xffffffffu;
}

/* ---- programs drawing through Mesa: their memory sits at 1-3 GB in the chip's view, page tables in the spare memory below the screen */
#define UT_PAGES (2 + 1024)
#define UV_LO 0x40000000u
#define GRAN 0x4000u                                                    /* iPadOS's page size */
#define UN (0x80000000u / GRAN)
static volatile u64 *ut; static uint32_t umap[UN / 32]; static u32 uhint; static IOLock *one;
static int
user_tables(void)
{
	u32 i, k; ut = (volatile u64 *)ml_io_map_wcomb(UT_BASE, UT_PAGES * 4096UL); if (!ut) { return 1; }
	for (i = 0; i < 1024; i++) { ut[i] = (UT_BASE + 4096UL * (2 + i)) | 3; for (k = 0; k < 512; k++) { ut[512 * (2 + i) + k] = 2; } }
	DSB(); umap[0] |= 1; return 0;
}
static volatile u64 *uleaf(u32 va) { return ut + 1024 + ((va - UV_LO) >> 12); }
int giza_gpu_here(void), giza_gpu_user_map(uint32_t, u64 (*)(void *, u32), void *, uint32_t *), giza_gpu_user_run(uint32_t, uint32_t, uint32_t *); void giza_gpu_user_unmap(uint32_t, uint32_t);
int giza_gpu_here(void) { return ready != 0; }
int
giza_gpu_user_map(uint32_t size, u64 (*page)(void *, u32), void *ctx, uint32_t *out)
{
	u32 n = (size + GRAN - 1) / GRAN, al = 1, i, j, va, turn; if (!ut || !n || n > UN / 2) { return 1; }
	while (al < n && al < 0x1000000u / GRAN) { al <<= 1; }           /* programs for the chip may not cross a 16 MB line */
	IOLockLock(one);
	for (turn = 0, i = (uhint + al - 1) / al * al;; i += al) {
		if (i + n > UN) { if (turn++) { IOLockUnlock(one); return 2; } i = 0; }
		for (j = 0; j < n && !(umap[(i + j) / 32] & (1u << ((i + j) % 32))); j++) { }
		if (j == n) { break; }
	}
	for (j = 0; j < n; j++) { umap[(i + j) / 32] |= 1u << ((i + j) % 32); }
	uhint = i + n < UN ? i + n : 0; va = UV_LO + i * GRAN;
	for (j = 0; j < size; j += 4096) {
		u64 pa = page(ctx, j); if (!pa || (pa & 4095) || pa >> 32) { IOLockUnlock(one); giza_gpu_user_unmap(va, size); return 3; } *uleaf(va + j) = PTE(pa);
	}
	if (ready) { forget(); } IOLockUnlock(one); *out = va; return 0;
}
void
giza_gpu_user_unmap(uint32_t va, uint32_t size)
{
	u32 i = (va - UV_LO) / GRAN, n = (size + GRAN - 1) / GRAN, j; IOLockLock(one);
	for (j = 0; j < n * 4; j++) { *uleaf(va + j * 4096) = 2; } if (ready) { forget(); }
	for (j = i; j < i + n; j++) { umap[j / 32] &= ~(1u << (j % 32)); } if (i < uhint) { uhint = i; } IOLockUnlock(one);
}
static int restart(void);
/* one chain of work, finished when this returns; what = 1 for filling in pixels, 0 for shapes */
int
giza_gpu_user_run(uint32_t head, uint32_t what, uint32_t *at)
{
	u32 e; static u64 spent[2]; static u32 n[2]; u64 t; if (!ready) { return -1; }
	IOLockLock(one); t = mach_absolute_time(); clean_cache(1); e = run(head, what ? 0 : 1, 0); *at = e ? rd(AS(0x20)) : 0;
	if (e && restart()) { ready = 0; printf("giza gpu: could not restart the graphics chip\n"); }
	what = what ? 1 : 0; spent[what] += mach_absolute_time() - t; if (++n[what] == 2000) { printf("giza gpu: programs' %s jobs take %d us\n", what ? "pixel" : "shape", (int)(spent[what] * 1000000 / tick_hz / 2000)); n[what] = 0; spent[what] = 0; }
	IOLockUnlock(one); return (int)e;
}

static int restart(void) { return wake() || view(); }

/* ---- used by the display driver */
int giza_gpu_slots(void), giza_gpu_map(int, u32, u64), giza_gpu_flush(void), giza_gpu_draw(int);
void giza_gpu_start(volatile uint32_t *);
int giza_gpu_slots(void) { return ready ? SLOTS : 0; }
int giza_gpu_map(int s, u32 off, u64 pa) { volatile u64 *p = leaf(GV_SLOT(s) + off); if (!p || (pa & 4095)) { return 1; } *p = PTE(pa); return 0; }
int giza_gpu_flush(void) { return forget(); }
int
giza_gpu_draw(int s)
{
	static u64 spent, n; u64 t = mach_absolute_time(); u32 i, k, e; const u32 (*w)[2] = gv_words, (*end)[2] = gv_words + sizeof(gv_words) / sizeof(gv_words[0]);
	IOLockLock(one); clean_cache(0);
	for (i = 0; i < GV_PAGES; i++) {
		volatile u64 *q = (volatile u64 *)(volatile void *)pages[i]; for (k = 0; k < 512; k++) { q[k] = 0; }
		for (; w < end && ((*w)[0] & ~4095u) == gv_page[i]; w++) { pages[i][((*w)[0] & 4095) / 4] = (*w)[1]; }
		if ((GV_TEX & ~4095u) == gv_page[i]) { q[(GV_TEX & 4095) / 8] = GV_SLOT(s); }
		if ((GV_SCREEN & ~4095u) == gv_page[i]) { q[(GV_SCREEN & 4095) / 8] = GV_PANEL + panel_off; }
	}
	e = run(GV_JOB0, 1, 0);
	if (!e) {
		for (k = 0; k < sizeof(gv_second) / sizeof(gv_second[0]); k++) { for (i = 0; i < GV_PAGES; i++) { if ((gv_second[k].at & ~4095u) == gv_page[i]) { ((volatile u64 *)(volatile void *)pages[i])[(gv_second[k].at & 4095) / 8] = gv_second[k].v; } } }
		e = run(GV_JOB1, 0, 5);
	}
	if (e) { printf("giza gpu: drawing failed, %x, fault %x at %x. Back to the processor.\n", e, rd(AS(0x1c)), rd(AS(0x20))); ready = 0; IOLockUnlock(one); return 1; }
	IOLockUnlock(one); spent += mach_absolute_time() - t; if (!(++n % 300)) { printf("giza gpu: %d frames, %d us each\n", (int)n, (int)(spent * 1000000 / tick_hz / n)); }
	return 0;
}
void
giza_gpu_start(volatile uint32_t *box)
{
	int e; one = IOLockAlloc(); if (box[B_MODE] != 1) { user_tables(); }      /* emulator: programs' memory bookkeeping only, no chip */
	if (box[B_MODE] != 1 || box[B_PITCH] != 3200) { return; }          /* emulator */
	if ((e = power_up())) { printf("giza gpu: did not start, step %d\n", e); return; }
	if ((e = map_all(box[B_FB]))) { printf("giza gpu: memory map failed, step %d\n", e); return; }
	ready = 1; printf("giza gpu: Mali-T720 ready (%x, cores %x)\n", rd(0), cores);
}
