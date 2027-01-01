/*
 * Answers the one question iPadOS 13's dyld asks the kernel before loading a program
 * (policy "AMFI", call 90): which optional dyld features may this process use?
 * The real component is closed. This one always gives the strictest answer, no optional
 * features, and it does not check or enforce code signatures.
 */
#include <sys/types.h>
#include <sys/errno.h>
#include <sys/systm.h>
#include <sys/proc.h>
#include <security/mac_policy.h>

extern int printf(const char *, ...);

struct dyld_policy_args { uint64_t input_flags; user_addr_t output_flags; };

static int
giza_policy_syscall(__unused struct proc *p, int call, user_addr_t arg)
{
	struct dyld_policy_args a;
	uint64_t granted = 0;
	int error;

	if (call != 90) { return ENOSYS; }
	if ((error = copyin(arg, &a, sizeof(a)))) { return error; }
	return copyout(&granted, a.output_flags, sizeof(granted));
}

static struct mac_policy_ops giza_ops = { .mpo_policy_syscall = giza_policy_syscall };
static struct mac_policy_conf giza_conf = {
	.mpc_name = "AMFI",
	.mpc_fullname = "giza dyld policy responder (strictest answer, no enforcement)",
	.mpc_ops = &giza_ops,
	.mpc_loadtime_flags = MPC_LOADTIME_FLAG_UNLOADOK,
};
static mac_policy_handle_t giza_handle;

void giza_policy_start(void);
void
giza_policy_start(void)
{
	int r = mac_policy_register(&giza_conf, &giza_handle, NULL);
	if (r) { printf("giza: dyld policy responder failed (%d)\n", r); }
}
