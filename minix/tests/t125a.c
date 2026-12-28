/* Helper of test125: a program that overwrites its own stack.  It is built
 * twice, dynamically (t125a) and statically (t125b) linked.
 */
#include <sys/wait.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define SIZE	16

extern long __stack_chk_guard[];

static void __attribute__((__noinline__))
fill(volatile char * p, size_t len)
{
	while (len--)
		*p++ = 'A';
}

static int __attribute__((__noinline__))
smash(size_t len)
{
	char buf[SIZE];

	fill(buf, len);
	return buf[SIZE / 2];
}

/* Not an array, but its address is taken. */
static int __attribute__((__noinline__))
smash_var(size_t len)
{
	long var;

	fill((volatile char *)&var, len);
	return (int)(var & 0xff);
}

static void
handler(int sig)
{
	/* This program's state can not be trusted: must not get here. */
	_exit(3);
}

#ifndef STATIC
static void *
thread(void * arg)
{
	smash(SIZE * 3);
	return NULL;
}
#endif

int
main(int argc, char ** argv)
{
	int status;
	pid_t pid;
#ifndef STATIC
	pthread_t t;
#endif

	if (argc != 2)
		return 2;
	signal(SIGABRT, handler);

	if (!strcmp(argv[1], "guard")) {
		/* The child of a fork has the same guard. */
		if ((pid = fork()) == -1)
			return 2;
		(void)write(STDOUT_FILENO, __stack_chk_guard, sizeof(long));
		if (pid == 0)
			_exit(0);
		if (waitpid(pid, &status, 0) != pid || status != 0)
			return 2;
	} else if (!strcmp(argv[1], "fits")) {
		if (smash(SIZE) != 'A' || smash_var(sizeof(long)) != 'A')
			return 2;
	} else if (!strcmp(argv[1], "array")) {
		smash(SIZE * 3);
	} else if (!strcmp(argv[1], "variable")) {
		smash_var(sizeof(long) * 5);
#ifndef STATIC
	} else if (!strcmp(argv[1], "thread")) {
		if (pthread_create(&t, NULL, thread, NULL) != 0)
			return 2;
		pthread_join(t, NULL);
#endif
	} else
		return 2;

	return 0;
}
