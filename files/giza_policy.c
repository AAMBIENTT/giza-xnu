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
struct cs_blob;
extern const unsigned char *csblob_get_cdhash(struct cs_blob *);
extern int memcmp(const void *, const void *, size_t);
#include <kern/cs_blobs.h>
#include <kern/task.h>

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

/*
 * A program counts as Apple's own only if the hash of its signed code directory is on the trust list that ships with
 * iPadOS. Such programs also get HARD and KILL, so the kernel kills them if any page does not match its signature.
 * Everything else still runs, but as an ordinary (non-platform) program.
 */
static const unsigned char *trust;
static unsigned int trusted;
void giza_trust_set(const void *p, unsigned int len);
void
giza_trust_set(const void *p, unsigned int len)
{
	unsigned int i, n = len / CS_CDHASH_LEN;
	const unsigned char *t = p;
	for (i = 1; i < n; i++) {
		if (memcmp(t + (i - 1) * CS_CDHASH_LEN, t + i * CS_CDHASH_LEN, CS_CDHASH_LEN) >= 0) { printf("giza: trust list is not sorted, ignored\n"); return; }
	}
	trust = t; trusted = n;
	printf("giza: %d approved program hashes\n", n);
}
static int
giza_check_signature(__unused struct vnode *vp, __unused struct label *l, __unused cpu_type_t cpu, struct cs_blob *b,
    unsigned int *cs_flags, __unused unsigned int *signer, __unused int flags, __unused char **why, __unused size_t *whylen)
{
	unsigned int lo = 0, hi = trusted;
	const unsigned char *h = csblob_get_cdhash(b);
	*cs_flags &= ~CS_PLATFORM_BINARY;
	*cs_flags |= CS_SIGNED;         /* it has a signature; says nothing about whose */
	while (lo < hi) {
		unsigned int m = (lo + hi) / 2;
		int c = memcmp(h, trust + m * CS_CDHASH_LEN, CS_CDHASH_LEN);
		if (!c) { *cs_flags |= CS_VALID | CS_PLATFORM_BINARY | CS_HARD | CS_KILL; return 0; }
		if (c < 0) { hi = m; } else { lo = m + 1; }
	}
	return 0;
}

/*
 * A few privileged operations are open to programs that Apple signed with the matching permission. Only programs on the trust
 * list count: writing the same permission into some other program gains nothing. Anything not named here stays root-only.
 */
extern struct proc *current_proc(void);
extern int csproc_get_platform_binary(struct proc *);
extern _Bool IOTaskHasEntitlement(task_t, const char *);
static int
giza_priv_grant(__unused kauth_cred_t cred, int priv)
{
	static const struct { int priv; const char *name; } need[] = {
		{ 1008, "com.apple.private.kernel.work-interval" },               /* PRIV_WORK_INTERVAL */
		{ 14004, "com.apple.private.vfs.dataless-resolver" },             /* PRIV_VFS_DATALESS_RESOLVER */
		{ 14005, "com.apple.private.vfs.dataless-manipulation" },         /* PRIV_VFS_DATALESS_MANIPULATION */
	};
	static int said[24], n; int i;
	if (!csproc_get_platform_binary(current_proc())) { return EPERM; }
	for (i = 0; i < (int)(sizeof(need) / sizeof(need[0])); i++) {
		if (need[i].priv == priv && IOTaskHasEntitlement(current_task(), need[i].name)) { return 0; }
	}
	for (i = 0; i < n; i++) { if (said[i] == priv) { return EPERM; } }
	if (n < 24) { said[n++] = priv; printf("giza: privilege %d refused to %d\n", priv, proc_pid(current_proc())); }
	return EPERM;
}

static struct mac_policy_ops giza_ops = { .mpo_priv_grant = giza_priv_grant, .mpo_policy_syscall = giza_policy_syscall, .mpo_vnode_check_signature = giza_check_signature };
static struct mac_policy_conf giza_conf = {
	.mpc_name = "AMFI",
	.mpc_fullname = "giza policy: dyld answers, Apple trust list",
	.mpc_ops = &giza_ops,
	.mpc_loadtime_flags = MPC_LOADTIME_FLAG_UNLOADOK,
};
static mac_policy_handle_t giza_handle;

/*
 * Programs (launchd above all) ask "would the sandbox stop process P doing X?". This kernel has no sandbox, so no process is
 * ever sandboxed and the true answer is "no" for every kind of operation. Everything that is not a sandbox_check question
 * (extensions, containers, protected system files) is reported as not supported.
 */
struct sandbox_query { user_addr_t result; uint64_t pid, pidversion, op, arg, flags, rest[5]; };
/*
 * "May I use this open file this way?" (call 12: file descriptor, access() style mode). With no sandbox the answer is
 * whatever the ordinary owner and mode checks say for the caller, so ask those.
 */
#include <sys/vnode.h>
#include <sys/kauth.h>
#include <sys/file.h>
#include <sys/unistd.h>
static int
giza_may_use(user_addr_t arg)
{
	uint64_t a[2]; vnode_t vp = NULL; int e; kauth_action_t need = 0;
	if ((e = copyin(arg, a, sizeof(a)))) { return e; }
	if ((e = file_vnode((int)a[0], &vp))) { return e; }
	if ((e = vnode_getwithref(vp)) == 0) {
		int dir = vnode_isdir(vp);
		if (a[1] & R_OK) { need |= dir ? KAUTH_VNODE_LIST_DIRECTORY : KAUTH_VNODE_READ_DATA; }
		if (a[1] & W_OK) { need |= dir ? (KAUTH_VNODE_ADD_FILE | KAUTH_VNODE_ADD_SUBDIRECTORY) : KAUTH_VNODE_WRITE_DATA; }
		if (a[1] & X_OK) { need |= dir ? KAUTH_VNODE_SEARCH : KAUTH_VNODE_EXECUTE; }
		e = need ? vnode_authorize(vp, NULL, need, vfs_context_current()) : 0;
		vnode_put(vp);
	}
	file_drop((int)a[0]);
	return e;
}
static int
giza_sandbox_syscall(struct proc *p, int call, user_addr_t arg)
{
	static int said;
	struct sandbox_query q;
	uint64_t no = 0;
	unsigned int i;
	int error;

	if (call == 2) {
		if ((error = copyin(arg, &q, __offsetof(struct sandbox_query, rest)))) { return error; }
		if (q.op < 0x100) { return copyout(&no, q.result, sizeof(no)); }
		(void)i; if (said < 24) { said++; printf("giza: sandbox question %d from pid %d not answered\n", (int)q.op, proc_pid(p)); }
	} else if (call == 12) {
		return giza_may_use(arg);
	} else if (call != 4 && said < 24) {      /* 4 = container path: nothing here lives in a container */ said++; printf("giza: sandbox call %d from pid %d not supported\n", call, proc_pid(p)); }
	return ENOSYS;
}
static struct mac_policy_ops giza_sb_ops = { .mpo_policy_syscall = giza_sandbox_syscall };
static struct mac_policy_conf giza_sb_conf = {
	.mpc_name = "Sandbox",
	.mpc_fullname = "giza policy: no sandbox on this kernel",
	.mpc_ops = &giza_sb_ops,
	.mpc_loadtime_flags = MPC_LOADTIME_FLAG_UNLOADOK,
};
static mac_policy_handle_t giza_sb_handle;

void giza_policy_start(void);
void
giza_policy_start(void)
{
	int r = mac_policy_register(&giza_conf, &giza_handle, NULL);
	if (r) { printf("giza: dyld policy responder failed (%d)\n", r); }
	r = mac_policy_register(&giza_sb_conf, &giza_sb_handle, NULL);
	if (r) { printf("giza: sandbox responder failed (%d)\n", r); }
}
