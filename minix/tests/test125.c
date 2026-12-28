/* Test for the detection of overwritten stacks - by the HyprMinix project.
 *
 * Programs are to be killed with SIGABRT when a function returns whose stack
 * frame has been overwritten, and what they check for it must differ from one
 * run to the next.  Only amd64 is built this way.
 */

#include <sys/types.h>
#include <sys/wait.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <minix/ipc.h>

int max_error = 5;
#include "common.h"

#define ROUNDS	16

static const char * const progs[] = { "../t125a", "../t125b" };

/* Run a helper program, get what it writes, and return its exit status. */
static int
run(const char * prog, const char * mode, void * buf, size_t size)
{
	int fd[2], status;
	size_t len;
	ssize_t r;
	pid_t pid;

	if (pipe(fd) != 0) e(1);
	switch (pid = fork()) {
	case -1:
		e(2);
		break;
	case 0:
		if (dup2(fd[1], STDOUT_FILENO) != STDOUT_FILENO) _exit(99);
		close(fd[0]);
		close(fd[1]);
		execl(prog, prog, mode, (char *)NULL);
		_exit(99);
	}
	close(fd[1]);
	for (len = 0; len < size; len += r)
		if ((r = read(fd[0], (char *)buf + len, size - len)) <= 0)
			break;
	if (len != size) e(3);
	close(fd[0]);
	if (waitpid(pid, &status, 0) != pid) e(4);
	return status;
}

static void
must_abort(const char * prog, const char * mode, int nr)
{
	int status;

	status = run(prog, mode, NULL, 0);
	if (!WIFSIGNALED(status) || WTERMSIG(status) != SIGABRT) {
		printf("%s %s: status 0x%x\n", prog, mode, status);
		e(nr);
	}
}

/* Overwriting the stack must end a program, and nothing else must. */
static void
test125a(void)
{
	size_t i;

	subtest = 1;

	for (i = 0; i < __arraycount(progs); i++) {
		if (run(progs[i], "fits", NULL, 0) != 0) e(10);
		must_abort(progs[i], "array", 11);
		must_abort(progs[i], "variable", 12);
	}
	must_abort(progs[0], "thread", 13);
}

/* The guards of programs must be hard to guess. */
static void
test125b(void)
{
	unsigned long guard[__arraycount(progs) * ROUNDS], pair[2];
	unsigned long ones, zeros;
	size_t i, j;

	subtest = 2;

	ones = zeros = 0;
	for (i = 0; i < __arraycount(guard); i++) {
		if (run(progs[i % __arraycount(progs)], "guard", pair,
		    sizeof(pair)) != 0) e(20);
		if (pair[0] != pair[1]) e(21);
		guard[i] = pair[0];
		if (*(unsigned char *)&guard[i] != 0) e(22);
		for (j = 0; j < i; j++)
			if (guard[i] == guard[j]) e(23);
		ones |= guard[i];
		zeros |= ~guard[i];
	}
	/* Every other bit must have been both: once in 2^25 runs, one is not. */
	if ((ones | 0xff) != ~0UL) e(24);
	if (zeros != ~0UL) e(25);
}

/* The source of those numbers. */
static void
test125c(void)
{
	unsigned long val[256], ones, zeros;
	size_t i, j;

	subtest = 3;

	ones = zeros = 0;
	for (i = 0; i < __arraycount(val); i++) {
		if (ipc_minix_random(&val[i]) != 0) e(30);
		for (j = 0; j < i; j++)
			if (sizeof(long) > 4 && val[i] == val[j]) e(31);
		ones |= val[i];
		zeros |= ~val[i];
	}
	if (ones != ~0UL || zeros != ~0UL) e(32);
}

int
main(int argc, char ** argv)
{
	int m = 0xFFFF;

	start(125);

	if (argc == 2)
		m = atoi(argv[1]);

#if defined(__SSP__) || defined(__SSP_STRONG__) || defined(__SSP_ALL__)
	if (m & 1) test125a();
	if (m & 2) test125b();
#endif
	if (m & 4) test125c();

	quit();
	return 0;
}
