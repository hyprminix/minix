/* Test for the stop signals - by the HyprMinix project.
 *
 * MINIX cannot stop processes, except for a debugger.  SIGSTOP, SIGTSTP,
 * SIGTTIN and SIGTTOU used to end a process that did nothing about them:
 * an editor that suspended itself with kill(0, SIGSTOP) took its terminal
 * along.  They are ignored now.
 */

#include <sys/types.h>
#include <sys/wait.h>
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

int max_error = 5;
#include "common.h"

static const int sigs[] = { SIGSTOP, SIGTSTP, SIGTTIN, SIGTTOU };
#define NSIGS	((int)(sizeof(sigs) / sizeof(sigs[0])))

static volatile sig_atomic_t caught;

static void
handler(int sig)
{
	caught = sig;
}

/* Wait for the child, which must end with this code. */
static void
expect_exit(pid_t pid, int code, int err)
{
	int status;

	if (waitpid(pid, &status, 0) != pid) e(err);
	if (!WIFEXITED(status) || WEXITSTATUS(status) != code) {
		printf("child: status 0x%x\n", status);
		e(err);
	}
}

/* A child in the middle of a read() is not disturbed. */
static void
test131a(int sig)
{
	int down[2], up[2];
	pid_t pid;
	char c;

	subtest = 1;
	if (pipe(down) != 0 || pipe(up) != 0) e(1);
	switch (pid = fork()) {
	case -1:
		e(2);
		return;
	case 0:
		close(down[1]);
		close(up[0]);
		if (write(up[1], "r", 1) != 1) _exit(1);
		if (read(down[0], &c, 1) != 1) _exit(2);
		if (write(up[1], &c, 1) != 1) _exit(3);
		_exit(42);
	}
	close(down[0]);
	close(up[1]);
	if (read(up[0], &c, 1) != 1 || c != 'r') e(3);
	usleep(50000);			/* now it is in read() */
	if (kill(pid, sig) != 0) e(4);
	usleep(50000);
	if (waitpid(pid, NULL, WNOHANG) != 0) e(5);
	signal(SIGPIPE, SIG_IGN);
	if (write(down[1], "x", 1) != 1) e(6);
	if (read(up[0], &c, 1) != 1 || c != 'x') e(7);
	signal(SIGPIPE, SIG_DFL);
	close(down[1]);
	close(up[0]);
	expect_exit(pid, 42, 8);
}

/* What an editor does: the whole process group, from within. */
static void
test131b(int sig)
{
	pid_t pid, member;
	int status;

	subtest = 2;
	switch (pid = fork()) {
	case -1:
		e(1);
		return;
	case 0:
		if (setsid() < 0) _exit(1);
		if ((member = fork()) == 0) {
			sleep(1);
			_exit(7);
		}
		if (kill(0, sig) != 0) _exit(2);
		if (raise(sig) != 0) _exit(3);
		if (waitpid(member, &status, 0) != member) _exit(4);
		if (!WIFEXITED(status) || WEXITSTATUS(status) != 7) _exit(5);
		_exit(42);
	}
	expect_exit(pid, 42, 2);
}

/* Catching, ignoring and blocking them works as with other signals. */
static void
test131c(int sig)
{
	sigset_t set, old, pending;

	if (sig == SIGSTOP) return;	/* not for this one */
	subtest = 3;
	caught = 0;
	if (signal(sig, handler) == SIG_ERR) e(1);
	if (raise(sig) != 0) e(2);
	if (caught != sig) e(3);

	caught = 0;
	if (signal(sig, SIG_IGN) != handler) e(4);
	if (raise(sig) != 0) e(5);

	if (signal(sig, SIG_DFL) != SIG_IGN) e(6);
	sigemptyset(&set);
	sigaddset(&set, sig);
	if (sigprocmask(SIG_BLOCK, &set, &old) != 0) e(7);
	if (raise(sig) != 0) e(8);
	if (signal(sig, handler) != SIG_DFL) e(9);
	if (raise(sig) != 0) e(10);
	if (sigpending(&pending) != 0 || !sigismember(&pending, sig)) e(11);
	if (caught != 0) e(12);
	if (sigprocmask(SIG_SETMASK, &old, NULL) != 0) e(13);
	if (caught != sig) e(14);

	/* Pending while it still has its default action. */
	if (signal(sig, SIG_DFL) != handler) e(15);
	if (sigprocmask(SIG_BLOCK, &set, &old) != 0) e(16);
	if (raise(sig) != 0) e(17);
	if (sigprocmask(SIG_SETMASK, &old, NULL) != 0) e(18);
	if (sigpending(&pending) != 0 || sigismember(&pending, sig)) e(19);
}

/* The signals that end a process still do, also after a stop signal. */
static void
test131d(int sig)
{
	static const int fatal[] = { SIGKILL, SIGTERM, SIGHUP };
	pid_t pid;
	int i, status;

	subtest = 4;
	for (i = 0; i < 3; i++) {
		if ((pid = fork()) < 0) e(1);
		if (pid == 0) {
			for (;;) pause();
		}
		if (kill(pid, sig) != 0) e(2);
		if (kill(pid, fatal[i]) != 0) e(3);
		if (waitpid(pid, &status, 0) != pid) e(4);
		if (!WIFSIGNALED(status) || WTERMSIG(status) != fatal[i]) e(5);
	}
}

int
main(void)
{
	int i;

	start(131);

	for (i = 0; i < NSIGS; i++) {
		test131a(sigs[i]);
		test131b(sigs[i]);
		test131d(sigs[i]);
	}
	if (errct == 0)		/* else they would end this process */
		for (i = 0; i < NSIGS; i++)
			test131c(sigs[i]);

	quit();
	return 0;
}
