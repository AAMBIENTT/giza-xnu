
/* giza: describe a crashing program in the kernel log (where it stopped, who called it, and any text in its registers) */
#include <vm/vm_shared_region.h>
extern char *proc_name_address(void *p);
extern int proc_selfpid(void);
extern int copyinstr(const user_addr_t from, char *to, size_t max, size_t *len);
static void
giza_crash(exception_type_t ex, mach_exception_data_t code)
{
	static int count; task_t t = current_task(); uint64_t slide = 0, fp, v[2]; char s[120]; size_t n;
	if (t == kernel_task || (ex != EXC_BAD_ACCESS && ex != EXC_BAD_INSTRUCTION && ex != EXC_ARITHMETIC && ex != EXC_BREAKPOINT && ex != EXC_CRASH) || count >= 60) { return; }
	struct arm_saved_state *ss = get_user_regs(current_thread()); if (!ss) { return; }
	count++;
	vm_shared_region_t r = vm_shared_region_get(t); if (r) { slide = r->sr_slide_info.slide; vm_shared_region_deallocate(r); }
	printf("giza crash: %s[%d] type %d code %llx %llx slide %llx exe %llx\n", proc_name_address(t->bsd_info), proc_selfpid(), ex, (uint64_t)code[0], (uint64_t)code[1], slide, (uint64_t)t->mach_header_vm_address);
	printf("giza crash: pc %llx lr %llx", get_saved_state_pc(ss), get_saved_state_lr(ss));
	fp = get_saved_state_fp(ss);
	for (int i = 0; i < 32 && fp && !(fp & 7); i++) { if (copyin((user_addr_t)fp, (char *)v, 16)) { break; } printf(" %llx", v[1]); if (v[0] <= fp) { break; } fp = v[0]; }
	printf("\n");
	for (unsigned i = 0; i < 29; i++) {
		uint64_t a = get_saved_state_reg(ss, i); unsigned k = 0; if (a < 0x100000000ULL || copyinstr((user_addr_t)a, s, sizeof(s), &n)) { continue; }
		while (s[k] >= 32 && s[k] < 127) { k++; } if (k > 4 && !s[k]) { printf("giza crash: x%u \"%s\"\n", i, s); }
	}
}
