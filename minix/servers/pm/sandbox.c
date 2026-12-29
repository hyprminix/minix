/* sandbox_enter(2): a process gives up nearly all calls, for good.  PM keeps
 * the list for its own calls and lets the kernel limit the services that the
 * process can talk to; VFS has the rules for files.
 *
 * The entry points into this file are:
 *   do_sandbox:	perform the SANDBOX call
 *   sandbox_refuses:	tell whether a process in a sandbox may not make a call
 */

#include "pm.h"
#include <minix/callnr.h>
#include <minix/com.h>
#include <minix/sandbox.h>
#include "mproc.h"

/*===========================================================================*
 *				do_sandbox				     *
 *===========================================================================*/
int
do_sandbox(void)
{
  struct mproc *rml = lwp_leader(mp);
  struct mproc *rmp;
  int r, flags;

  flags = m_in.m_lc_sandbox.flags;
  if (flags & ~(SANDBOX_INET | SANDBOX_SYSCTL)) return(EINVAL);
  if (rml->mp_flags & PRIV_PROC) return(EPERM);

  /* The kernel has the limit per thread; new threads copy it. */
  for (rmp = &mproc[0]; rmp < &mproc[NR_PROCS]; rmp++) {
	if ((rmp->mp_flags & (IN_USE | LWP_ZOMBIE)) != IN_USE) continue;
	if (lwp_leader(rmp) != rml) continue;
	if ((r = sys_privsandbox(rmp->mp_endpoint, flags)) != OK)
		panic("PM: no sandbox for %d: %d", rmp->mp_endpoint, r);
  }
  rml->mp_sandbox = TRUE;
  return(OK);
}

/*===========================================================================*
 *				sandbox_refuses				     *
 *===========================================================================*/
int
sandbox_refuses(int call_nr)
{
/* The calling process is in a sandbox: return whether it may not make this
 * call.  It has no business with other processes: what is left is about the
 * process itself, its threads and the time.
 */
  switch (call_nr) {
  case PM_EXIT: case PM_WAIT4:
  case PM_GETPID: case PM_GETUID: case PM_GETGID: case PM_GETGROUPS:
  case PM_GETPGRP: case PM_GETSID: case PM_ISSETUGID:
  case PM_GETPRIORITY: case PM_GETRUSAGE: case PM_RLIMIT:
  case PM_ITIMER: case PM_GETTIMEOFDAY:
  case PM_CLOCK_GETRES: case PM_CLOCK_GETTIME:
  case PM_GETMCONTEXT: case PM_SETMCONTEXT:
  case PM_SIGACTION: case PM_SIGSUSPEND: case PM_SIGPENDING:
  case PM_SIGPROCMASK: case PM_SIGRETURN: case PM_SIGTIMEDWAIT:
  case PM_SIGALTSTACK:
  case PM_LWP_CREATE: case PM_LWP_EXIT: case PM_LWP_SELF:
  case PM_LWP_WAIT: case PM_LWP_DETACH: case PM_LWP_KILL:
  case PM_LWP_WAKEUP: case PM_LWP_SETPRIVATE: case PM_LWP_GETPRIVATE:
  case PM_LWP_PARK: case PM_LWP_UNPARK: case PM_LWP_UNPARK_ALL:
  case PM_LWP_SETNAME: case PM_LWP_GETNAME:
	return(FALSE);

  case PM_KILL:			/* raise(3), abort(3) */
	return(m_in.m_lc_pm_sig.pid != lwp_leader(mp)->mp_pid);

  default:
	return(TRUE);
  }
}
