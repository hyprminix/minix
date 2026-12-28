/* Helper program for test126: report where things are in memory.
 *
 * t126b is the same program, statically linked.  Static programs can not use
 * threads.
 */

#include <sys/types.h>
#include <sys/param.h>
#include <sys/exec.h>
#include <sys/mman.h>
#include <errno.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "t126.h"

#define HEAP	(64 * 1024 * 1024)
#define PAGE	4096

extern struct ps_strings *__ps_strings;
extern char **environ;
extern int not_defined_anywhere(void) __attribute__((__weak__));

static int data = 1;
static int bss;

/* These need relocations if the program can be loaded anywhere. */
static int *data_ptr = &data;
static int *bss_ptr = &bss;
int (*weak_ptr)(void) = not_defined_anywhere;
static const char * const strings[] = { "one", "two", "three" };
static volatile sig_atomic_t signals;

static void
check(int ok, int nr)
{

	if (!ok)
		_exit(nr);
}

static int
compare(const void * a, const void * b)
{

	return strcmp(*(const char * const *)a, *(const char * const *)b);
}

static void
handler(int sig)
{

	signals += (sig == SIGUSR1);
}

#ifndef STATIC
static void *
thread(void * arg)
{

	bss++;
	return arg;
}
#endif

int
main(int argc, char ** argv)
{
	struct places places;
	struct sigaction sa;
	const char *sorted[3];
#ifndef STATIC
	pthread_t t;
	void *res;
#endif
	char *heap, *map, *end;
	size_t i;

	/* Has the program been relocated? */
	check(data_ptr == &data && *data_ptr == 1 && bss_ptr == &bss, 11);
	check(weak_ptr == NULL, 12);
	check(!strcmp(strings[2], "three"), 13);
	memcpy(sorted, strings, sizeof(sorted));
	qsort(sorted, 3, sizeof(sorted[0]), compare);
	check(sorted[1] == strings[2], 14);

	/* Are all pointers in the stack image right? */
	check(argc == 4 && argv[4] == NULL, 15);
	check(!strcmp(argv[1], ARG1) && !strcmp(argv[2], ""), 16);
	check(strlen(argv[3]) == LONGARG && argv[3][LONGARG - 1] == 'x', 17);
	check(environ[0] != NULL && !strcmp(environ[0], ENV0), 18);
	check(environ[1] != NULL && !strcmp(environ[1], ENV1), 19);
	check(environ[2] == NULL, 20);
	check(__ps_strings->ps_argvstr == argv, 21);
	check(__ps_strings->ps_nargvstr == argc, 22);
	check(__ps_strings->ps_envstr == argv + argc + 1, 23);
	check(__ps_strings->ps_nenvstr == 2, 24);

	/* Is there room for the heap? */
	check((heap = sbrk(HEAP)) != (char *)-1, 25);
	end = heap + HEAP;
	check(sbrk(0) == end, 26);
	for (i = 0; i < HEAP; i += 1024 * 1024)
		heap[i] = 1;
	end[-1] = 1;

	/* The heap must not grow over, or past, something else. */
	map = mmap((char *)roundup((uintptr_t)end, PAGE) + 4 * PAGE, PAGE,
	    PROT_READ | PROT_WRITE, MAP_ANON | MAP_PRIVATE | MAP_FIXED, -1, 0);
	check(map != MAP_FAILED, 33);
	map[0] = 2;
	check(sbrk(5 * PAGE) == (char *)-1 && errno == ENOMEM, 34);
	check(sbrk(64 * PAGE) == (char *)-1 && errno == ENOMEM, 35);
	check(sbrk(2 * PAGE) == end, 36);
	check(sbrk(-2 * PAGE) == end + 2 * PAGE, 37);
	check(sbrk(3 * PAGE) == end && sbrk(-3 * PAGE) != (char *)-1, 38);
	check(map[0] == 2 && sbrk(0) == end, 39);

	/* Do signals and threads work? */
	memset(&sa, 0, sizeof(sa));
	sa.sa_handler = handler;
	check(sigaction(SIGUSR1, &sa, NULL) == 0, 27);
	check(kill(getpid(), SIGUSR1) == 0 && signals == 1, 28);
#ifndef STATIC
	check(pthread_create(&t, NULL, thread, &data) == 0, 29);
	check(pthread_join(t, &res) == 0 && res == &data && bss == 1, 30);
#endif

	map = mmap(NULL, 4096, PROT_READ, MAP_ANON | MAP_PRIVATE, -1, 0);
	check(map != MAP_FAILED, 31);

	places.at[P_TEXT] = (unsigned long)main;
	places.at[P_DATA] = (unsigned long)&data;
	places.at[P_HEAP] = (unsigned long)heap;
	places.at[P_LIBC] = (unsigned long)strtoul;
	places.at[P_MMAP] = (unsigned long)map;
	places.at[P_STACK] = (unsigned long)&places;
	check(write(STDOUT_FILENO, &places, sizeof(places)) ==
	    sizeof(places), 32);

	return 0;
}
