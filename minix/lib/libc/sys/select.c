#include <sys/cdefs.h>
#include <lib.h>
#include "namespace.h"

#include <errno.h>
#include <string.h>
#include <sys/time.h>
#include <sys/select.h>

/* From sigreturn.c: how many signal handlers have returned so far. */
void __libc_sig_returns(unsigned int *user, unsigned int *own);

/*
 * libminc (the minimal libc statically linked into services and drivers)
 * and static programs without signal handlers do not pull in sigreturn.o;
 * provide a fallback for them.  Otherwise the strong definition in
 * sigreturn.c wins.
 */
__weak void
__libc_sig_returns(unsigned int *user, unsigned int *own)
{
	*user = *own = 0;
}

int select(int nfds,
	fd_set *readfds, fd_set *writefds, fd_set *errorfds,
	struct timeval *timeout)
{
  message m;
  struct timeval start, now, elapsed, wait;
  unsigned int user, own, user0, own0;
  int haveto = (timeout != NULL);
  int r;

  /*
   * A signal handler interrupts select(2), and poll(2) which is built on it,
   * also if it was installed with SA_RESTART: programs count on that to look
   * at what the handler did.  The exception are the handlers with which libc
   * itself implements timerfd and signalfd.  The program does not know about
   * those, so go on waiting if no other handler has run, with the time
   * waited so far deducted from the timeout.
   * VFS reuses the message buffer for the reply, so rebuild it per attempt.
   */
  __libc_sig_returns(&user0, &own0);
  if (haveto) {
	wait = *timeout;
	gettimeofday(&start, NULL);
  }

  for (;;) {
	memset(&m, 0, sizeof(m));
	m.m_lc_vfs_select.nfds = nfds;
	m.m_lc_vfs_select.readfds = readfds;
	m.m_lc_vfs_select.writefds = writefds;
	m.m_lc_vfs_select.errorfds = errorfds;
	m.m_lc_vfs_select.timeout = haveto ? (vir_bytes)&wait : (vir_bytes)NULL;

	r = _syscall(VFS_PROC_NR, VFS_SELECT, &m);
	if (r != -1 || errno != EINTR)
		break;
	__libc_sig_returns(&user, &own);
	if (user != user0 || own == own0)
		break;
	own0 = own;
	if (!haveto)
		continue;
	gettimeofday(&now, NULL);
	if (timercmp(&now, &start, <))
		continue;	/* the clock was set back */
	timersub(&now, &start, &elapsed);
	if (timercmp(&elapsed, timeout, <))
		timersub(timeout, &elapsed, &wait);
	else
		timerclear(&wait);	/* expired: only look at the files */
  }

  return r;
}


#if defined(__minix) && defined(__weak_alias)
__weak_alias(select, __select50)
#endif
