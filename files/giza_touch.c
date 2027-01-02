/*
 * /dev/giza for the Fire HD 8 2016 (giza): read = touch state, write at offset = screen pixels.
 * The loader powers up the touch chip and describes it in a small mailbox; this only polls it.
 * Also gives the kernel a working restart through the watchdog block.
 */
#include <stdint.h>
#include <sys/types.h>
#include <sys/errno.h>
#include <sys/systm.h>
#include <sys/conf.h>
#include <sys/uio.h>
#include <miscfs/devfs/devfs.h>

extern int printf(const char *, ...);
extern vm_offset_t ml_io_map(vm_offset_t, vm_size_t);
extern vm_offset_t ml_io_map_wcomb(vm_offset_t, vm_size_t);
extern void delay(int);
extern void IOSleep(unsigned int);
extern int (*PE_halt_restart)(unsigned int);

typedef uint8_t u8; typedef uint32_t u32; typedef uint64_t u64;
static volatile u32 *gpio, *wdt, *box;
static vm_offset_t screen; static u32 screen_len;
#define GP(off) gpio[(off) / 4]
#define gt_us(n) delay(n)
#include "giza_gt9.h"

/* Side buttons. Volume up is a keypad line; power and volume down are status bits in the power chip,
 * read through the same wrapper block the loader uses. Only the power-off below ever writes to that chip. */
enum { KEY_POWER = 1, KEY_UP = 2, KEY_DOWN = 4 };
static volatile u32 *wrap; static volatile uint16_t *keypad; static u32 keys;
static int
pm_idle(void)
{
	int i; for (i = 0; i < 2000; i++) { u32 v = wrap[0xa4 / 4], f = (v >> 16) & 7; if (f == 6) { wrap[0xa8 / 4] = 1; } else if (f == 0 && ((v >> 21) & 1)) { return 0; } delay(1); }
	return 1;
}
static int
pm_read(u32 reg, u32 *out)
{
	int i; if (pm_idle()) { return 1; }
	wrap[0xa0 / 4] = (reg >> 1) << 16;
	for (i = 0; i < 2000; i++) { u32 v = wrap[0xa4 / 4]; if (((v >> 16) & 7) == 6) { *out = v & 0xffff; wrap[0xa8 / 4] = 1; return 0; } delay(1); }
	return 1;
}
static void pm_write(u32 reg, u32 v) { if (!pm_idle()) { wrap[0xa0 / 4] = (1u << 31) | ((reg >> 1) << 16) | v; } }
static u32
read_keys(void)
{
	u32 v, k = keys & (KEY_POWER | KEY_DOWN);
	if (box[B_MODE] != 1) { return box[B_KEYS]; }
	if (!pm_read(0x142, &v)) { k = (v & 2 ? 0 : KEY_POWER) | (v & 4 ? 0 : KEY_DOWN); }   /* bits are 1 while released */
	return k | (keypad[2] & 1 ? 0 : KEY_UP);
}
static void
power_off(void)
{
	static const uint16_t seq[][2] = { { 0x36, 0x586a }, { 0x36, 0x9136 }, { 0x00, 0x4309 } }; u32 v; int i, j;
	for (i = 0; i < 3; i++) { pm_write(0x8000 + seq[i][0], seq[i][1]); pm_write(0x803c, 1); for (j = 0; j < 500 && !pm_read(0x8000, &v) && (v & 0x40); j++) { delay(10); } }
	for (i = 0; i < 3000; i++) { delay(1000); }     /* still here: a charger is plugged in */
}

static struct giza_touch last;
static int opened, taken;
extern void initialize_screen(void *, unsigned int);
static u32 test_n, test_xy;

volatile u32 *giza_screen_pixels(u32 *pitch);
volatile u32 *giza_screen_pixels(u32 *pitch) { if (!screen) { return NULL; } *pitch = box[B_PITCH]; return (volatile u32 *)screen; }
void giza_screen_take(void);
void giza_screen_take(void) { if (!taken) { taken = 1; initialize_screen(NULL, 5); } }

static int
g_open(__unused dev_t d, __unused int f, __unused int t, __unused struct proc *p)
{
	opened++;
	return 0;     /* the menu and the program it runs may both hold it */
}
static int
g_close(__unused dev_t d, __unused int f, __unused int t, __unused struct proc *p)
{
	opened = 0;
	return 0;
}
static int
g_read(__unused dev_t d, struct uio *uio, __unused int f)
{
	int i, r = 0, full = uio_resid(uio) >= (user_ssize_t)(sizeof(last) + sizeof(keys));
	if (uio_resid(uio) < (user_ssize_t)sizeof(last)) { return EINVAL; }
	box[B_BEAT]++;
	for (i = 0; i < 12; i++) {
		if (box[B_MODE] == 1) {
			if ((r = gt_poll(&last)) < 0) { return EIO; }
		} else if (box[B_TN] != test_n || box[B_TXY] != test_xy) {
			test_n = box[B_TN]; test_xy = box[B_TXY];
			last.n = test_n ? 1 : 0; last.f[0].id = 0; last.f[0].x = test_xy & 0xffff; last.f[0].y = test_xy >> 16;
			r = 1;
		}
		if (full) { u32 k = read_keys(); if (k != keys) { keys = k; break; } }
		if (r) { break; }
		IOSleep(16);
	}
	last.fresh = (u32)r;
	r = uiomove((const char *)&last, sizeof(last), uio);
	return r || !full ? r : uiomove((const char *)&keys, sizeof(keys), uio);
}
static int
g_write(__unused dev_t d, struct uio *uio, __unused int f)
{
	off_t o = uio_offset(uio);
	user_ssize_t n = uio_resid(uio);
	if (o < 0 || n < 0 || o > screen_len || n > (user_ssize_t)(screen_len - o)) { return EINVAL; }
	if (o == 0) { giza_screen_take(); }        /* a program drawing from the top edge takes the screen from the console */
	return uiomove((const char *)(screen + o), (int)n, uio);
}
static struct cdevsw g_sw = {
	.d_open = g_open, .d_close = g_close, .d_read = g_read, .d_write = g_write,
	.d_ioctl = eno_ioctl, .d_stop = eno_stop, .d_reset = eno_reset, .d_select = eno_select,
	.d_mmap = eno_mmap, .d_strategy = eno_strat, .d_reserved_1 = eno_getc, .d_reserved_2 = eno_putc,
};

static int
g_restart(unsigned int type)
{
	if (type > 1) { return 0; }     /* 0 halt, 1 restart; leave the panic cases alone so the log can be read */
	if (type == 0 && box && box[B_MODE] == 1 && wrap) { power_off(); }
	wdt[0] = 0x22000000u | 0x14u;
	wdt[5] = 0x1209;
	for (;;) { delay(1000); }
}

extern void giza_card_start(volatile uint32_t *), giza_gpu_start(volatile uint32_t *);
void giza_touch_start(void);
void
giza_touch_start(void)
{
	int maj;
	wdt = (volatile u32 *)ml_io_map(0x10007000, 0x1000);
	PE_halt_restart = g_restart;
	box = (volatile u32 *)ml_io_map(GBOX, 0x1000);
	if (box[B_MAGIC] != GBOX_MAGIC || box[B_FB] < 0x41800000u || box[B_PITCH] < 3200 || box[B_PITCH] > 8192) {
		printf("giza: no touch information from the loader\n");
		return;
	}
	giza_card_start(box);
	giza_gpu_start(box);
	gpio = (volatile u32 *)ml_io_map(0x10005000, 0x1000);
	wrap = (volatile u32 *)ml_io_map(0x1000d000, 0x1000);
	keypad = (volatile uint16_t *)ml_io_map(0x10010000, 0x1000);
	screen_len = box[B_PITCH] * 1280;
	screen = ml_io_map_wcomb(box[B_FB], screen_len);
	maj = cdevsw_add(-1, &g_sw);
	if (maj < 0 || !devfs_make_node(makedev(maj, 0), DEVFS_CHAR, 0, 0, 0600, "giza")) {
		printf("giza: could not create /dev/giza\n");
		return;
	}
	printf("giza: touch and screen ready (mode %d)\n", box[B_MODE]);
}
