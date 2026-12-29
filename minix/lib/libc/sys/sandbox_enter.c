#include <sys/cdefs.h>
#include "namespace.h"
#include <lib.h>

#include <errno.h>
#include <string.h>
#include <minix/sandbox.h>

/*
 * sandbox_enter(2): VFS takes the rules for files, and PM (with the kernel)
 * stops all but a few of the other calls.  VFS goes first: PM does not refuse
 * anything that VFS accepts, so a failure leaves the process as it was.
 */
int
sandbox_enter(const struct sandbox_rule *rules, size_t nrules, int flags)
{
	struct sandbox_urule urules[SANDBOX_MAX_RULES];
	message m;
	size_t i;

	if (nrules > SANDBOX_MAX_RULES) {
		errno = EINVAL;
		return -1;
	}
	memset(urules, 0, sizeof(urules));
	for (i = 0; i < nrules; i++) {
		urules[i].path = rules[i].path;
		urules[i].len = strlen(rules[i].path) + 1;
		urules[i].access = rules[i].access;
	}

	memset(&m, 0, sizeof(m));
	m.m_lc_sandbox.rules = (vir_bytes)urules;
	m.m_lc_sandbox.nrules = nrules;
	m.m_lc_sandbox.flags = flags;
	if (_syscall(VFS_PROC_NR, VFS_SANDBOX, &m) < 0)
		return -1;

	memset(&m, 0, sizeof(m));
	m.m_lc_sandbox.flags = flags;
	return _syscall(PM_PROC_NR, PM_SANDBOX, &m) < 0 ? -1 : 0;
}
