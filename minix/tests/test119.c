/* Test 119 - signals and poll(2), select(2) and epoll_wait(2): a handler of
 * the program always interrupts them, also with SA_RESTART.  The signals with
 * which libc implements timerfd and signalfd never do.
 */
#include <sys/epoll.h>
#include <sys/select.h>
#include <sys/signalfd.h>
#include <sys/time.h>
#include <sys/timerfd.h>
#include <sys/wait.h>
#include <errno.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

int max_error = 5;
#include "common.h"

#define ROUNDS	30

static volatile sig_atomic_t count;
static int quiet[2];		/* a pipe in which nothing happens */

static void
handler(int sig)
{
	count++;
}

static void
catch(int sig, int flags)
{
	struct sigaction sa;

	memset(&sa, 0, sizeof(sa));
	sa.sa_handler = handler;
	sa.sa_flags = flags;
	sigemptyset(&sa.sa_mask);
	if (sigaction(sig, &sa, NULL) != 0) e(100);
	count = 0;
}

/* Start a child that sends 'sig' after 'ms' milliseconds. */
static pid_t
sender(int sig, int ms)
{
	pid_t pid;

	if ((pid = fork()) < 0) e(101);
	if (pid == 0) {
		usleep(ms * 1000);
		kill(getppid(), sig);
		_exit(0);
	}
	return pid;
}

static void
reap(pid_t pid)
{
	int status;

	while (waitpid(pid, &status, 0) != pid)
		if (errno != EINTR) {
			e(102);
			return;
		}
	if (status != 0) e(103);
}

static int
ms_since(const struct timeval *start)
{
	struct timeval now;

	gettimeofday(&now, NULL);
	return (now.tv_sec - start->tv_sec) * 1000 +
	    (now.tv_usec - start->tv_usec) / 1000;
}

/* Wait for the quiet pipe in one of three ways.  ms < 0: no timeout. */
#define WAYS	3
static int
wait_quiet(int way, int ms)
{
	struct pollfd pfd;
	struct timeval tv;
	struct epoll_event ev;
	fd_set set;
	int r, fd, err;

	switch (way) {
	case 0:
		pfd.fd = quiet[0];
		pfd.events = POLLIN;
		return poll(&pfd, 1, ms);
	case 1:
		FD_ZERO(&set);
		FD_SET(quiet[0], &set);
		tv.tv_sec = ms / 1000;
		tv.tv_usec = ms % 1000 * 1000;
		r = select(quiet[0] + 1, &set, NULL, NULL,
		    ms < 0 ? NULL : &tv);
		if (r == 0 && FD_ISSET(quiet[0], &set)) e(104);
		return r;
	default:
		if ((fd = epoll_create1(0)) < 0) e(105);
		memset(&ev, 0, sizeof(ev));
		ev.events = EPOLLIN;
		if (epoll_ctl(fd, EPOLL_CTL_ADD, quiet[0], &ev) != 0) e(106);
		r = epoll_wait(fd, &ev, 1, ms);
		err = errno;
		close(fd);
		errno = err;
		return r;
	}
}

/* A handler of the program interrupts the wait. */
static void
test_interrupt(int flags)
{
	struct timeval start;
	pid_t pid;
	int way, ms;

	for (way = 0; way < WAYS; way++)
		for (ms = -1; ms <= 5000; ms += 5001) {
			catch(SIGUSR1, flags);
			gettimeofday(&start, NULL);
			pid = sender(SIGUSR1, 200);
			errno = 0;
			if (wait_quiet(way, ms) != -1) e(1);
			if (errno != EINTR) e(2);
			if (count != 1) e(3);
			if (ms_since(&start) > 3000) e(4);
			reap(pid);
		}
}

static int
start_timer(int ms)
{
	struct itimerspec its;
	int fd;

	if ((fd = timerfd_create(CLOCK_MONOTONIC, TFD_NONBLOCK)) < 0) e(107);
	memset(&its, 0, sizeof(its));
	its.it_value.tv_nsec = its.it_interval.tv_nsec = ms * 1000000L;
	if (timerfd_settime(fd, 0, &its, NULL) != 0) e(108);
	return fd;
}

/* No wait may end early, or take much longer. */
static void
check_wait(int ms)
{
	struct timeval start;
	int way, t;

	for (way = 0; way < WAYS; way++) {
		gettimeofday(&start, NULL);
		if (wait_quiet(way, ms) != 0) e(20);
		t = ms_since(&start);
		if (t < ms - 20) e(21);
		if (t > ms + 1000) e(22);
	}
}

/* A timerfd that the program does not wait for goes off many times. */
static void
test_timerfd(void)
{
	struct sigaction sa, old;
	int fd;

	/* a handler with SA_RESTART elsewhere must not matter */
	catch(SIGUSR1, SA_RESTART);
	fd = start_timer(30);
	check_wait(500);

	/* the program saves the action of the signal, and restores it */
	memset(&sa, 0, sizeof(sa));
	sa.sa_handler = SIG_IGN;
	if (sigaction(SIGALRM, &sa, &old) != 0) e(30);
	if (sigaction(SIGALRM, &old, NULL) != 0) e(31);
	close(fd);
	fd = start_timer(30);
	check_wait(500);
	close(fd);
}

static void
test_signalfd(void)
{
	struct signalfd_siginfo si;
	struct timeval start;
	sigset_t set, old;
	pid_t pid;
	int way, fd;

	sigemptyset(&set);
	sigaddset(&set, SIGUSR2);
	if (sigprocmask(SIG_BLOCK, &set, &old) != 0) e(40);
	if ((fd = signalfd(-1, &set, SFD_NONBLOCK)) < 0) e(41);
	for (way = 0; way < WAYS; way++) {
		gettimeofday(&start, NULL);
		pid = sender(SIGUSR2, 100);
		if (wait_quiet(way, 500) != 0) e(42);
		if (ms_since(&start) < 480) e(43);
		if (read(fd, &si, sizeof(si)) != sizeof(si)) e(44);
		if (si.ssi_signo != SIGUSR2) e(45);
		reap(pid);
	}
	close(fd);
	signal(SIGUSR2, SIG_DFL);
	if (sigprocmask(SIG_SETMASK, &old, NULL) != 0) e(46);
}

/* The signals of a timerfd do not hide those of the program. */
static void
test_both(void)
{
	pid_t pid;
	int i, fd;

	fd = start_timer(3);
	for (i = 0; i < ROUNDS; i++) {
		catch(SIGUSR1, i % 2 ? SA_RESTART : 0);
		/* Late enough for a busy system: before the wait starts, the
		 * signal would not interrupt it.
		 */
		pid = sender(SIGUSR1, 250 + i % 7);
		if (wait_quiet(i % WAYS, 5000) != -1) e(50);
		if (errno != EINTR) e(51);
		if (count != 1) e(52);
		reap(pid);
	}
	close(fd);
}

int
main(int argc, char **argv)
{
	start(119);

	if (pipe(quiet) != 0) e(110);
	test_interrupt(0);
	test_interrupt(SA_RESTART);
	test_timerfd();
	test_signalfd();
	test_both();

	quit();
	return 0;
}
