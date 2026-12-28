/* Test for memory that may not be executed - by the HyprMinix project.
 *
 * Without PROT_EXEC, no memory of a process may be executed: not its data,
 * heap and stack, nor what it maps.  With PROT_EXEC it must work, as programs
 * that generate code depend on it.  Only amd64 can refuse to execute memory;
 * elsewhere, and on CPUs without that feature, just the latter is tested.
 */

#include <sys/types.h>
#include <sys/ipc.h>
#include <sys/mman.h>
#include <sys/shm.h>
#include <sys/wait.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <setjmp.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#if defined(__i386__) || defined(__x86_64__)
#include <minix/cpufeature.h>
#endif

int max_error = 5;
#include "common.h"

#define FILENAME	"code"

/* mov $42, %eax; ret */
static const unsigned char code[] = { 0xb8, 42, 0, 0, 0, 0xc3 };

static unsigned char data_code[] = { 0xb8, 42, 0, 0, 0, 0xc3 };
static unsigned char bss_code[sizeof(code)];

static int have_nx;
static size_t pagesize;
static sigjmp_buf env;
static void * volatile fault_addr;
static void * volatile fix_addr;

static void
handler(int sig, siginfo_t * si, void * ctx)
{
	if (sig != SIGSEGV) e(1);
	fault_addr = si->si_addr;
	if (fix_addr != NULL) {
		/* Allow it after all: the program is to go on. */
		if (mprotect(fix_addr, pagesize, PROT_READ | PROT_EXEC) != 0)
			e(2);
		fix_addr = NULL;
		return;
	}
	siglongjmp(env, 1);
}

/* Call code at the given address.  Return 0 if it ran, 1 if it could not. */
static int
try(void * addr)
{
	int (* volatile func)(void) = (int (*)(void))addr;

	fault_addr = NULL;
	if (sigsetjmp(env, 1) != 0) {
		if (fault_addr != addr) e(3);
		return 1;
	}
	if (func() != 42) e(4);
	return 0;
}

static void
must_run(void * addr, int nr)
{
	if (try(addr) != 0) e(nr);
}

static void
must_fail(void * addr, int nr)
{
	if (have_nx && try(addr) != 1) e(nr);
}

static void *
get_mem(int prot, int flags)
{
	void * p;

	p = mmap(NULL, 3 * pagesize, prot, MAP_ANON | flags, -1, 0);
	if (p == MAP_FAILED) e(5);
	return p;
}

/* The memory every process has. */
static void
test_process(void)
{
	unsigned char stack_code[sizeof(code)];
	void * p;

	subtest = 1;
	memcpy(stack_code, code, sizeof(code));
	memcpy(bss_code, code, sizeof(code));
	must_fail(data_code, 10);
	must_fail(bss_code, 11);
	must_fail(stack_code, 12);

	if ((p = sbrk(pagesize)) == (void *)-1) e(13);
	memcpy(p, code, sizeof(code));
	must_fail(p, 14);

	if ((p = malloc(sizeof(code))) == NULL) e(15);
	memcpy(p, code, sizeof(code));
	must_fail(p, 16);
	free(p);

	if ((p = malloc(1024 * 1024)) == NULL) e(17);
	memcpy(p, code, sizeof(code));
	must_fail(p, 18);
	free(p);
}

static void
test_mmap(void)
{
	unsigned char * p;

	subtest = 2;
	p = get_mem(PROT_READ | PROT_WRITE, MAP_PRIVATE);
	must_fail(p + pagesize, 20);		/* never touched */
	memcpy(p, code, sizeof(code));
	must_fail(p, 21);

	/* The usual ways to generate code. */
	if (mprotect(p, pagesize, PROT_READ | PROT_EXEC) != 0) e(22);
	must_run(p, 23);
	memcpy(p + pagesize, code, sizeof(code));
	must_fail(p + pagesize, 24);		/* only the first page */
	if (mprotect(p, pagesize, PROT_READ | PROT_WRITE) != 0) e(25);
	must_fail(p, 26);
	if (mprotect(p, pagesize, PROT_READ | PROT_WRITE | PROT_EXEC) != 0)
		e(27);
	must_run(p, 28);
	p[1] = 41;
	p[1] = 42;
	must_run(p, 29);
	if (mprotect(p, pagesize, PROT_READ) != 0) e(30);
	must_fail(p, 31);
	if (mprotect(p, pagesize, PROT_EXEC) != 0) e(32);
	must_run(p, 33);
	if (mprotect(p, pagesize, PROT_NONE) != 0) e(34);
	if (try(p) != 1) e(35);
	if (munmap(p, 3 * pagesize) != 0) e(36);

	p = get_mem(PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE);
	memcpy(p + pagesize, code, sizeof(code));
	must_run(p + pagesize, 37);
	if (munmap(p, 3 * pagesize) != 0) e(38);

	/* Reserve first, use later. */
	p = get_mem(PROT_NONE, MAP_PRIVATE);
	if (mprotect(p + pagesize, pagesize,
	    PROT_READ | PROT_WRITE | PROT_EXEC) != 0) e(39);
	memcpy(p + pagesize, code, sizeof(code));
	must_run(p + pagesize, 40);
	if (munmap(p, 3 * pagesize) != 0) e(41);
}

/* A handler for SIGSEGV may make the memory executable and return. */
static void
test_handler(void)
{
	unsigned char * p;

	subtest = 3;
	p = get_mem(PROT_READ | PROT_WRITE, MAP_PRIVATE);
	memcpy(p, code, sizeof(code));
	if (have_nx) {
		fix_addr = p;
		must_run(p, 50);
		if (fix_addr != NULL) e(51);
		if (fault_addr != p) e(52);
	}
	if (munmap(p, 3 * pagesize) != 0) e(53);
}

static void
test_file(void)
{
	unsigned char * p;
	char * buf;
	int fd, flags;

	subtest = 4;
	if ((buf = calloc(1, pagesize)) == NULL) e(60);
	memcpy(buf, code, sizeof(code));
	if ((fd = open(FILENAME, O_RDWR | O_CREAT | O_TRUNC, 0644)) < 0) e(61);
	if (write(fd, buf, pagesize) != (ssize_t)pagesize) e(62);

	for (flags = MAP_SHARED; ; flags = MAP_PRIVATE) {
		p = mmap(NULL, pagesize, PROT_READ, flags, fd, 0);
		if (p == MAP_FAILED) e(63);
		must_fail(p, 64);
		if (mprotect(p, pagesize, PROT_READ | PROT_EXEC) != 0) e(65);
		must_run(p, 66);
		if (munmap(p, pagesize) != 0) e(67);

		p = mmap(NULL, pagesize, PROT_READ | PROT_EXEC, flags, fd, 0);
		if (p == MAP_FAILED) e(68);
		must_run(p, 69);
		if (munmap(p, pagesize) != 0) e(70);

		p = mmap(NULL, pagesize, PROT_READ | PROT_WRITE, flags, fd, 0);
		if (p == MAP_FAILED) e(71);
		must_fail(p, 72);
		p[pagesize - 1] = 1;
		must_fail(p, 73);
		if (munmap(p, pagesize) != 0) e(74);
		if (flags == MAP_PRIVATE) break;
	}

	if (close(fd) != 0) e(75);
	if (unlink(FILENAME) != 0) e(76);
	free(buf);
}

static void
test_shm(void)
{
	void * p;
	int id;

	subtest = 5;
	if ((id = shmget(IPC_PRIVATE, pagesize, IPC_CREAT | 0600)) < 0) {
		if (errno != ENOSYS) e(80);	/* no IPC server */
		return;
	}
	if ((p = shmat(id, NULL, 0)) == (void *)-1) e(81);
	memcpy(p, code, sizeof(code));
	must_fail(p, 82);
	if (shmdt(p) != 0) e(83);
	if (shmctl(id, IPC_RMID, NULL) != 0) e(84);
}

/* A child gets the same memory with the same protection. */
static void
test_fork(void)
{
	unsigned char * p, * q;
	int status;
	pid_t pid;

	subtest = 6;
	p = get_mem(PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE);
	q = get_mem(PROT_READ | PROT_WRITE, MAP_PRIVATE);
	memcpy(p, code, sizeof(code));
	memcpy(q, code, sizeof(code));

	switch (pid = fork()) {
	case -1:
		e(90);
		break;
	case 0:
		errct = 0;
		must_run(p, 91);
		must_fail(q, 92);
		p[pagesize - 1] = 1;	/* copy on write */
		q[pagesize - 1] = 1;
		must_run(p, 93);
		must_fail(q, 94);
		if (mprotect(p, pagesize, PROT_READ) != 0) e(95);
		must_fail(p, 96);
		exit(errct);
	default:
		if (waitpid(pid, &status, 0) != pid) e(97);
		if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) e(98);
	}

	must_run(p, 99);
	must_fail(q, 100);
	if (munmap(p, 3 * pagesize) != 0) e(101);
	if (munmap(q, 3 * pagesize) != 0) e(102);
}

/* Without a handler, the process is killed. */
static void
test_kill(void)
{
	int (* volatile func)(void);
	int status;
	pid_t pid;

	subtest = 7;
	if (!have_nx) return;
	switch (pid = fork()) {
	case -1:
		e(110);
		break;
	case 0:
		if (signal(SIGSEGV, SIG_DFL) == SIG_ERR) e(111);
		func = (int (*)(void))(void *)data_code;
		(void)func();
		exit(1);
	default:
		if (waitpid(pid, &status, 0) != pid) e(112);
		if (!WIFSIGNALED(status) || WTERMSIG(status) != SIGSEGV) e(113);
	}
}

/* A thread's stack, and memory that another thread changes the use of. */
static void *
thread(void * arg)
{
	unsigned char stack_code[sizeof(code)];

	memcpy(stack_code, code, sizeof(code));
	must_fail(stack_code, 120);
	if (mprotect(arg, pagesize, PROT_READ | PROT_WRITE) != 0) e(121);
	return NULL;
}

static void
test_thread(void)
{
	unsigned char * p;
	pthread_t t;
	int i;

	subtest = 8;
	p = get_mem(PROT_READ | PROT_WRITE, MAP_PRIVATE);
	memcpy(p, code, sizeof(code));
	for (i = 0; i < 100; i++) {
		if (mprotect(p, pagesize, PROT_READ | PROT_EXEC) != 0) e(122);
		must_run(p, 123);
		if (pthread_create(&t, NULL, thread, p) != 0) e(124);
		if (pthread_join(t, NULL) != 0) e(125);
		must_fail(p, 126);
	}
	if (munmap(p, 3 * pagesize) != 0) e(127);
}

int
main(void)
{
	struct sigaction sa;

	start(124);
	pagesize = sysconf(_SC_PAGESIZE);

#if defined(__i386__) || defined(__x86_64__)
	have_nx = _cpufeature(_CPUF_I386_NX) != 0;

	memset(&sa, 0, sizeof(sa));
	sa.sa_sigaction = handler;
	sa.sa_flags = SA_SIGINFO;
	sigemptyset(&sa.sa_mask);
	if (sigaction(SIGSEGV, &sa, NULL) != 0) e(6);

	test_process();
	test_mmap();
	test_handler();
	test_file();
	test_shm();
	test_fork();
	test_kill();
	test_thread();
#endif

	quit();
}
