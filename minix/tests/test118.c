/* Test 118 - SIGCHLD is sent for every child that ends, also when the parent
 * is already waiting for it, and does not disturb that wait.
 */
#include <sys/resource.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <errno.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

int max_error = 5;
#include "common.h"

#define ROUNDS	50

static volatile sig_atomic_t count;

static void
handler(int sig)
{
	if (sig != SIGCHLD) e(100);
	count++;
}

static void
catch(void (*func)(int))
{
	struct sigaction sa;

	memset(&sa, 0, sizeof(sa));
	sa.sa_handler = func;
	sigemptyset(&sa.sa_mask);
	if (sigaction(SIGCHLD, &sa, NULL) != 0) e(101);
}

/* Start a child that ends after 'ms' milliseconds, by signal 'sig' if set. */
static pid_t
child(int ms, int status, int sig)
{
	pid_t pid;

	if ((pid = fork()) < 0) e(102);
	if (pid == 0) {
		if (ms > 0) usleep(ms * 1000);
		if (sig != 0) {
			signal(sig, SIG_DFL);
			raise(sig);
		}
		_exit(status);
	}
	return pid;
}

/* The parent is waiting when the child ends. */
static void
test_waiting(void)
{
	pid_t pid;
	int i, status;

	subtest = 1;
	catch(handler);

	count = 0;
	pid = child(200, 7, 0);
	if (waitpid(pid, &status, 0) != pid) e(1);
	if (!WIFEXITED(status) || WEXITSTATUS(status) != 7) e(2);
	if (count != 1) e(3);

	/* Any child. */
	count = 0;
	pid = child(200, 0, 0);
	if (wait(&status) != pid) e(4);
	if (count != 1) e(5);

	/* A child that is killed. */
	count = 0;
	pid = child(200, 0, SIGKILL);
	if (waitpid(pid, &status, 0) != pid) e(6);
	if (!WIFSIGNALED(status) || WTERMSIG(status) != SIGKILL) e(7);
	if (count != 1) e(8);

	/* Many in turn, some of them before the parent waits. */
	for (i = 0; i < ROUNDS; i++) {
		count = 0;
		pid = child(0, i, 0);
		while (waitpid(pid, &status, 0) != pid)
			if (errno != EINTR) e(9);
		if (!WIFEXITED(status) || WEXITSTATUS(status) != i) e(10);
		if (count != 1) e(11);
	}
	if (wait(&status) != -1 || errno != ECHILD) e(12);
}

/* The parent is not waiting when the child ends. */
static void
test_not_waiting(void)
{
	sigset_t set, old;
	pid_t pid;
	int status;

	subtest = 2;
	catch(handler);
	sigemptyset(&set);
	sigaddset(&set, SIGCHLD);
	if (sigprocmask(SIG_BLOCK, &set, &old) != 0) e(1);

	count = 0;
	pid = child(100, 3, 0);
	sigdelset(&old, SIGCHLD);
	if (sigsuspend(&old) != -1 || errno != EINTR) e(2);
	if (count != 1) e(3);
	if (waitpid(pid, &status, WNOHANG) != pid) e(4);
	if (count != 1) e(5);

	if (sigprocmask(SIG_SETMASK, &old, NULL) != 0) e(6);
	if (count != 1) e(7);
}

/* The parent waits while it blocks the signal.  Then the signal is not left
 * pending, unless there is another child to wait for.
 */
static void
test_blocked(void)
{
	sigset_t set, old, pending;
	pid_t pid, pid2;
	int i;

	subtest = 3;
	catch(handler);
	sigemptyset(&set);
	sigaddset(&set, SIGCHLD);
	if (sigprocmask(SIG_BLOCK, &set, &old) != 0) e(1);
	count = 0;

	/* The child ends after (0) or before (1) the call. */
	for (i = 0; i < 2; i++) {
		pid = child(i == 0 ? 200 : 0, 0, 0);
		if (i == 1) usleep(200000);
		if (sigpending(&pending) != 0) e(2);
		if (sigismember(&pending, SIGCHLD) != i) e(3);
		if (waitpid(pid, NULL, 0) != pid) e(4);
		if (sigpending(&pending) != 0) e(5);
		if (sigismember(&pending, SIGCHLD)) e(6);
	}

	pid = child(0, 0, 0);
	pid2 = child(200, 0, 0);
	if (waitpid(pid2, NULL, 0) != pid2) e(7);
	if (sigpending(&pending) != 0) e(8);
	if (!sigismember(&pending, SIGCHLD)) e(9);
	if (waitpid(pid, NULL, 0) != pid) e(10);
	if (sigpending(&pending) != 0) e(11);
	if (sigismember(&pending, SIGCHLD)) e(12);

	if (count != 0) e(13);
	if (sigprocmask(SIG_SETMASK, &old, NULL) != 0) e(14);
	if (count != 0) e(15);

	/* This uses it: the program does not notice the child. */
	if (system("exit 3") != W_EXITCODE(3, 0)) e(16);
	if (count != 0) e(17);
}

/* A wait that fails at the end leaves the child, and the signal comes. */
static void
test_fault(void)
{
	pid_t pid;
	int status;

	subtest = 4;
	catch(handler);

	count = 0;
	pid = child(200, 9, 0);
	if (wait4(pid, &status, 0, (struct rusage *)8) != -1) e(1);
	if (errno != EFAULT) e(2);
	if (count != 1) e(3);
	if (waitpid(pid, &status, WNOHANG) != pid) e(4);
	if (!WIFEXITED(status) || WEXITSTATUS(status) != 9) e(5);
	if (count != 1) e(6);
}

/* Without a handler nothing happens. */
static void
test_default(void)
{
	pid_t pid;

	subtest = 5;
	count = 0;
	catch(SIG_DFL);
	pid = child(100, 0, 0);
	if (waitpid(pid, NULL, 0) != pid) e(1);
	if (count != 0) e(2);
}

static void *
waiter(void *arg)
{
	pid_t pid = *(pid_t *)arg;

	if (waitpid(pid, NULL, 0) != pid) e(100);
	return NULL;
}

/* One thread waits for the child, the other one gets the signal. */
static void
test_thread(void)
{
	pthread_t thread;
	sigset_t set, old;
	pid_t pid;

	subtest = 6;
	catch(handler);
	sigemptyset(&set);
	sigaddset(&set, SIGCHLD);
	if (pthread_sigmask(SIG_BLOCK, &set, &old) != 0) e(1);

	count = 0;
	pid = child(300, 0, 0);
	if (pthread_create(&thread, NULL, waiter, &pid) != 0) e(2);
	sigdelset(&old, SIGCHLD);
	if (sigsuspend(&old) != -1 || errno != EINTR) e(3);
	if (count != 1) e(4);
	if (pthread_join(thread, NULL) != 0) e(5);
	if (pthread_sigmask(SIG_SETMASK, &old, NULL) != 0) e(6);
	if (count != 1) e(7);
}

int
main(int argc, char **argv)
{
	int i, m = 0xFFFF;

	start(118);
	if (argc == 2) m = atoi(argv[1]);

	for (i = 0; i < 2; i++) {
		if (m & 1) test_waiting();
		if (m & 2) test_not_waiting();
		if (m & 4) test_blocked();
		if (m & 8) test_fault();
		if (m & 16) test_default();
		if (m & 32) test_thread();
	}
	quit();
	return -1;
}
