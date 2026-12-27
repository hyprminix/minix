#include <sys/cdefs.h>
#include <lib.h>
#include "namespace.h"

#include <string.h>
#include <signal.h>

int __sigreturn(void);

/*
 * Track which signals are handled with SA_RESTART, so that sem_wait(3) can go
 * on waiting after them.  The syscall layer (VFS/PM) does not tell us
 * SA_RESTART semantics, so we keep the bits here.
 * A signal whose handler is reset loses the bit (good enough: signal()
 * re-installs with SA_RESTART as usual on *BSD).
 */
static unsigned long sa_restart_map[(_NSIG + 8 * sizeof(long) - 1) /
    (8 * sizeof(long))];

/*
 * Signals that are handled by libc itself, for timerfd and signalfd: select(2)
 * and poll(2) go on waiting after them.  They are known by their handler, as
 * the program may save and restore the action with sigaction(2).
 */
#define NR_OWN	2
static void (*own_handler[NR_OWN])(int);
static volatile unsigned char sa_own[_NSIG];

/* for libpthread's sem.c */
int __libc_select_may_restart(void);

int
__libc_select_may_restart(void)
{
	size_t i;
	for (i = 0; i < sizeof(sa_restart_map) / sizeof(sa_restart_map[0]); i++)
		if (sa_restart_map[i])
			return 1;
	return 0;
}

/* for sigreturn.c */
int __libc_sig_own(int sig);

int
__libc_sig_own(int sig)
{
	return sig > 0 && sig < _NSIG && sa_own[sig];
}

/* sigprocmask.c */
void __libc_sfd_sigaction(int sig, void (*handler)(int));

int sigaction(int sig, const struct sigaction *act, struct sigaction *oact)
{
  message m;
  int i, r, own, was_own;

  was_own = __libc_sig_own(sig);
  if (act != NULL && sig > 0 && sig < _NSIG) {
	own = 0;
	for (i = 0; i < NR_OWN; i++)
		if (own_handler[i] != NULL && act->sa_handler == own_handler[i])
			own = 1;
	sa_own[sig] = own;
  }

  memset(&m, 0, sizeof(m));
  m.m_lc_pm_sig.nr = sig;
  m.m_lc_pm_sig.act = (vir_bytes)act;
  m.m_lc_pm_sig.oact = (vir_bytes)oact;
  m.m_lc_pm_sig.ret = (vir_bytes)__sigreturn;

  r = _syscall(PM_PROC_NR, PM_SIGACTION, &m);

  if (r >= 0 && act != NULL)
	__libc_sfd_sigaction(sig, act->sa_handler);	/* signalfd ownership */
  if (r < 0 && act != NULL && sig > 0 && sig < _NSIG)
	sa_own[sig] = was_own;
  if (r >= 0 && act != NULL) {
	unsigned long mask = 1UL << ((sig - 1) % (8 * sizeof(long)));
	int idx = (sig - 1) / (8 * sizeof(long));
	if ((act->sa_flags & SA_RESTART) != 0 &&
	    act->sa_handler != SIG_IGN && act->sa_handler != SIG_DFL)
		sa_restart_map[idx] |= mask;
	else
		sa_restart_map[idx] &= ~mask;
  }
  return r;
}

/* timerfd.c, signalfd.c: 'handler' is one of libc itself. */
void __libc_sig_own_handler(void (*handler)(int));

void
__libc_sig_own_handler(void (*handler)(int))
{
  int i;

  for (i = 0; i < NR_OWN; i++) {
	if (own_handler[i] == handler) return;
	if (own_handler[i] == NULL) {
		own_handler[i] = handler;
		return;
	}
  }
}

#if defined(__minix) && defined(__weak_alias)
__weak_alias(sigaction, __sigaction14)
#endif
