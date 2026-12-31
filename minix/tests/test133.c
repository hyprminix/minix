/* Test for the order of things when a process ends - by the HyprMinix
 * project.
 *
 * The parent used to learn that its child has ended before the child's files
 * were closed and its memory was free again.  A program that then relied on
 * either failed now and then, mostly on several CPUs.
 */

#include <sys/types.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

int max_error = 5;
#include "common.h"

#define MB		((size_t)1 << 20)
#define PAGE		4096
#define ROUNDS		200	/* for the files */
#define MEMROUNDS	2	/* for the memory */
/* A core dump of all memory would fill the disk; here nobody can make one. */
#define NOCORE		"/proc"
#define SPARE		(8 * PAGE)
#define FILES		40	/* takes a moment to close */

/* The ways to end. */
enum { END_EXIT, END_TERM, END_ABORT, NENDS };

static volatile sig_atomic_t children;

static void
handler(int sig)
{
	children++;
}

static void
end(int how)
{
	switch (how) {
	case END_EXIT:	_exit(0);
	case END_TERM:	kill(getpid(), SIGTERM); break;
	case END_ABORT:	signal(SIGABRT, SIG_DFL); abort();
	}
	_exit(99);
}

static int
ended(int how, int status)
{
	switch (how) {
	case END_EXIT:	return WIFEXITED(status) && WEXITSTATUS(status) == 0;
	case END_TERM:	return WIFSIGNALED(status) &&
			    WTERMSIG(status) == SIGTERM;
	default:	return WIFSIGNALED(status) &&
			    WTERMSIG(status) == SIGABRT;
	}
}

/* When wait() returns, the only writer of the pipe is gone. */
static void
test133a(int how, int by_signal)
{
	sigset_t set, old;
	struct sigaction sa;
	int i, j, fd[2], status, rounds, late = 0;
	pid_t pid;
	char c;

	subtest = 1;
	/* PM reports each core dump. */
	rounds = (how == END_ABORT) ? ROUNDS / 20 : ROUNDS;
	if (by_signal) {
		memset(&sa, 0, sizeof(sa));
		sa.sa_handler = handler;
		if (sigaction(SIGCHLD, &sa, NULL) != 0) e(1);
		sigemptyset(&set);
		sigaddset(&set, SIGCHLD);
		if (sigprocmask(SIG_BLOCK, &set, &old) != 0) e(2);
	}
	for (i = 0; i < rounds; i++) {
		children = 0;
		if (pipe(fd) != 0) e(3);
		if (fcntl(fd[0], F_SETFL, O_NONBLOCK) != 0) e(4);
		if ((pid = fork()) < 0) e(5);
		if (pid == 0) {
			/* The pipe closes last. */
			for (j = 0; j < FILES; j++)
				(void)open("/dev/null", O_RDONLY);
			if (dup2(fd[1], FILES + 20) < 0) _exit(98);
			close(fd[1]);
			end(how);
		}
		close(fd[1]);
		if (by_signal)
			while (children == 0) sigsuspend(&old);
		else if (waitpid(pid, &status, 0) != pid || !ended(how, status))
			e(6);
		if (read(fd[0], &c, 1) != 0) late++;
		if (by_signal && (waitpid(pid, &status, WNOHANG) != pid ||
		    !ended(how, status))) e(7);
		close(fd[0]);
	}
	if (by_signal) {
		if (sigprocmask(SIG_SETMASK, &old, NULL) != 0) e(8);
		signal(SIGCHLD, SIG_DFL);
	}
	if (late > 0) {
		printf("end %d: %d of %d times the pipe was still open\n", how,
		    late, rounds);
		e(9);
	}
}

/* A port on which the child listened can be used again. */
static void
test133b(void)
{
	struct sockaddr_in sin;
	socklen_t len;
	int i, s, t, fd[2], status, late = 0;
	pid_t pid;

	subtest = 2;
	for (i = 0; i < ROUNDS; i++) {
		memset(&sin, 0, sizeof(sin));
		sin.sin_family = AF_INET;
		sin.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
		if (pipe(fd) != 0) e(1);
		if ((pid = fork()) < 0) e(2);
		if (pid == 0) {
			len = sizeof(sin);
			if ((s = socket(AF_INET, SOCK_STREAM, 0)) < 0 ||
			    bind(s, (struct sockaddr *)&sin, len) != 0 ||
			    listen(s, 1) != 0 ||
			    getsockname(s, (struct sockaddr *)&sin,
			    &len) != 0 ||
			    write(fd[1], &sin, sizeof(sin)) != sizeof(sin))
				_exit(1);
			_exit(0);
		}
		if (waitpid(pid, &status, 0) != pid || status != 0) e(3);
		if (status == 0) {
			if (read(fd[0], &sin, sizeof(sin)) != sizeof(sin)) e(4);
			if ((t = socket(AF_INET, SOCK_STREAM, 0)) < 0) e(5);
			if (bind(t, (struct sockaddr *)&sin,
			    sizeof(sin)) != 0) late++;
			close(t);
		}
		close(fd[0]);
		close(fd[1]);
	}
	if (late > 0) {
		printf("%d of %d times the port was in use\n", late, ROUNDS);
		e(6);
	}
}

/* Use all memory but what this process needs to end in any way. */
static void
use_memory(void)
{
	size_t off;
	char *p, *spare;
	int fd;

	if ((fd = open("/dev/zero", O_RDONLY)) < 0) _exit(97);
	spare = mmap(NULL, SPARE, PROT_READ | PROT_WRITE,
	    MAP_ANON | MAP_PRIVATE, -1, 0);
	if (spare == MAP_FAILED || read(fd, spare, SPARE) != SPARE) _exit(96);
	/* Get a page of its own for errno, which is still the parent's. */
	if (read(-1, spare, 1) != -1) _exit(94);
	for (;;) {
		p = mmap(NULL, MB, PROT_READ | PROT_WRITE,
		    MAP_ANON | MAP_PRIVATE, -1, 0);
		if (p == MAP_FAILED)
			break;
		/* A write of its own to the page would be a SIGSEGV. */
		for (off = 0; off < MB; off += PAGE)
			if (read(fd, p + off, PAGE) != PAGE)
				break;
		if (off < MB)
			break;
	}
	if (munmap(spare, SPARE) != 0) _exit(95);
}

/* When wait() returns, there is memory again. */
static void
test133c(int how)
{
	int i, j, status;
	size_t off;
	pid_t pid, child;
	char *p;

	subtest = 3;

	/* This process would not survive the fault: let another one try.  It
	 * needs more than the child leaves.
	 */
	if ((pid = fork()) < 0) e(1);
	if (pid == 0) {
		if (chdir(NOCORE) != 0) _exit(1);
		signal(SIGSEGV, SIG_DFL);
		for (i = 0; i < MEMROUNDS; i++) {
			p = mmap(NULL, 4 * MB, PROT_READ | PROT_WRITE,
			    MAP_ANON | MAP_PRIVATE, -1, 0);
			if (p == MAP_FAILED) _exit(2);
			if ((child = fork()) < 0) _exit(3);
			if (child == 0) {
				for (j = 0; j < FILES; j++)
					(void)open("/dev/null", O_RDONLY);
				use_memory();
				end(how);
			}
			if (waitpid(child, &status, 0) != child) _exit(4);
			for (off = 0; off < 4 * MB; off += PAGE)
				p[off] = 1;
			if (!ended(how, status)) _exit(5);
			if (munmap(p, 4 * MB) != 0) _exit(6);
		}
		_exit(0);
	}
	if (waitpid(pid, &status, 0) != pid) e(2);
	if (status != 0) {
		printf("end %d: status 0x%x\n", how, status);
		e(3);
	}
}

/* wait4() with WNOHANG and a killed child: it is there, and then gone. */
static void
test133d(void)
{
	int i, status, r;
	pid_t pid;

	subtest = 4;
	for (i = 0; i < ROUNDS; i++) {
		if ((pid = fork()) < 0) e(1);
		if (pid == 0)
			for (;;) pause();
		if (waitpid(pid, &status, WNOHANG) != 0) e(2);
		if (kill(pid, SIGKILL) != 0) e(3);
		while ((r = waitpid(pid, &status, WNOHANG)) == 0)
			;
		if (r != pid || !WIFSIGNALED(status) ||
		    WTERMSIG(status) != SIGKILL) e(4);
		if (waitpid(pid, &status, 0) != -1 || errno != ECHILD) e(5);
		if (kill(pid, 0) != -1 || errno != ESRCH) e(6);
	}
}

int
main(int argc, char **argv)
{
	int how, m;

	start(133);

	m = (argc == 2) ? atoi(argv[1]) : 0xf;

	for (how = 0; how < NENDS && (m & 0x1); how++) {
		test133a(how, 0);
		test133a(how, 1);
	}
	if (m & 0x2) test133b();
	if (m & 0x4) test133d();
	for (how = 0; how < NENDS && (m & 0x8); how++)
		test133c(how);

	quit();
	return 0;
}
