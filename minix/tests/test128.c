/* Tests for details that make an attacker's work harder:
 *
 * - The local port numbers that TCP and UDP sockets get are not in sequence.
 *   As such numbers can come up again soon, a new connection can replace one
 *   that is in TIME_WAIT state.
 * - A process that sets the AC flag, which on amd64 switches off the kernel's
 *   protection against using user pages by mistake (SMAP), can use the system
 *   as usual.  The flag is the process's own: it survives system calls.
 */

#include <sys/types.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#if defined(__x86_64__)
#include <minix/com.h>
#include <minix/ipc.h>
#endif

#include "common.h"

#define ITERATIONS	3
#define PORTS		64

/*
 * Look at a series of port numbers.  With 16384 to choose from, the chance
 * that a number is one of the four after the previous one is 1 in 4096.  Only
 * sockets that are open at the same time must have different ones.
 */
static void
check_ports(const unsigned int * port, int unique)
{
	unsigned int i, j, near;

	for (i = near = 0; i < PORTS; i++) {
		if (port[i] < IPPORT_ANONMIN || port[i] > 65535) e(1);

		for (j = 0; unique && j < i; j++)
			if (port[i] == port[j]) e(2);

		if (i > 0 && port[i] - port[i - 1] <= 4)
			near++;
	}

	if (near > 4) e(3);
}

/*
 * Test the port numbers of sockets that are all open at once, bound to port 0
 * explicitly.
 */
static void
test_bind(int type)
{
	struct sockaddr_in sin;
	unsigned int i, port[PORTS];
	socklen_t len;
	int fd[PORTS];

	for (i = 0; i < PORTS; i++) {
		if ((fd[i] = socket(AF_INET, type, 0)) < 0) e(1);

		memset(&sin, 0, sizeof(sin));
		sin.sin_family = AF_INET;
		sin.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
		if (bind(fd[i], (struct sockaddr *)&sin, sizeof(sin)) != 0)
			e(2);

		len = sizeof(sin);
		if (getsockname(fd[i], (struct sockaddr *)&sin, &len) != 0)
			e(3);
		port[i] = ntohs(sin.sin_port);
	}

	check_ports(port, 1 /*unique*/);

	for (i = 0; i < PORTS; i++)
		if (close(fd[i]) != 0) e(4);
}

/*
 * Test the port numbers that sockets get when they connect.  Each is
 * closed before the next one is made, as in DNS lookups.
 */
static void
test_connect(int type)
{
	struct sockaddr_in sin, lsin;
	unsigned int i, port[PORTS];
	socklen_t len;
	int lfd, fd, afd;

	if ((lfd = socket(AF_INET, type, 0)) < 0) e(1);
	memset(&lsin, 0, sizeof(lsin));
	lsin.sin_family = AF_INET;
	lsin.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
	if (bind(lfd, (struct sockaddr *)&lsin, sizeof(lsin)) != 0) e(2);
	len = sizeof(lsin);
	if (getsockname(lfd, (struct sockaddr *)&lsin, &len) != 0) e(3);
	if (type == SOCK_STREAM && listen(lfd, 5) != 0) e(4);

	for (i = 0; i < PORTS; i++) {
		if ((fd = socket(AF_INET, type, 0)) < 0) e(5);
		if (connect(fd, (struct sockaddr *)&lsin, sizeof(lsin)) != 0)
			e(6);

		len = sizeof(sin);
		if (getsockname(fd, (struct sockaddr *)&sin, &len) != 0) e(7);
		port[i] = ntohs(sin.sin_port);

		if (type == SOCK_STREAM) {
			len = sizeof(sin);
			if ((afd = accept(lfd, (struct sockaddr *)&sin,
			    &len)) < 0) e(8);
			if (ntohs(sin.sin_port) != port[i]) e(9);
			if (close(afd) != 0) e(10);
		}
		if (close(fd) != 0) e(11);
	}

	check_ports(port, 0 /*unique*/);

	if (close(lfd) != 0) e(12);
}

/*
 * Test making a connection from the same port as the previous one, while the
 * side that closed that one first, the server, is still in TIME_WAIT state.
 * With random port numbers this happens now and then.
 */
static void
test_reconnect(void)
{
	struct sockaddr_in sin, lsin;
	socklen_t len;
	char c;
	int i, on, lfd, fd, afd;

	if ((lfd = socket(AF_INET, SOCK_STREAM, 0)) < 0) e(1);
	memset(&lsin, 0, sizeof(lsin));
	lsin.sin_family = AF_INET;
	lsin.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
	if (bind(lfd, (struct sockaddr *)&lsin, sizeof(lsin)) != 0) e(2);
	len = sizeof(lsin);
	if (getsockname(lfd, (struct sockaddr *)&lsin, &len) != 0) e(3);
	if (listen(lfd, 5) != 0) e(4);

	memset(&sin, 0, sizeof(sin));
	sin.sin_family = AF_INET;
	sin.sin_addr.s_addr = htonl(INADDR_LOOPBACK);

	for (i = 0; i < 5; i++) {
		if ((fd = socket(AF_INET, SOCK_STREAM, 0)) < 0) e(5);
		on = 1;
		if (setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &on,
		    sizeof(on)) != 0) e(6);

		/* The first time, this picks a port for all. */
		if (bind(fd, (struct sockaddr *)&sin, sizeof(sin)) != 0) e(7);
		len = sizeof(sin);
		if (getsockname(fd, (struct sockaddr *)&sin, &len) != 0) e(8);

		if (connect(fd, (struct sockaddr *)&lsin, sizeof(lsin)) != 0)
			e(9);
		if ((afd = accept(lfd, NULL, NULL)) < 0) e(10);

		/* The connection has to work, too. */
		if (write(fd, "x", 1) != 1) e(11);
		if (read(afd, &c, 1) != 1 || c != 'x') e(12);
		if (write(afd, "y", 1) != 1) e(13);
		if (read(fd, &c, 1) != 1 || c != 'y') e(14);

		if (close(afd) != 0) e(15);
		if (read(fd, &c, 1) != 0) e(16);
		if (close(fd) != 0) e(17);

		/* Sequence numbers advance with the clock. */
		usleep(100000);
	}

	if (close(lfd) != 0) e(18);
}

#if defined(__x86_64__)
#define PSL_AC	0x40000UL

static volatile sig_atomic_t got_signal;

static unsigned long
get_flags(void)
{
	unsigned long flags;

	/* Mind the red zone. */
	__asm__ __volatile__("leaq -128(%%rsp), %%rsp; pushfq; popq %0; "
	    "leaq 128(%%rsp), %%rsp" : "=r" (flags));

	return flags;
}

static void
set_flags(unsigned long flags)
{

	__asm__ __volatile__("leaq -128(%%rsp), %%rsp; pushq %0; popfq; "
	    "leaq 128(%%rsp), %%rsp" : : "r" (flags) : "cc", "memory");
}

static void
handler(int sig)
{

	got_signal = sig;
}

/*
 * Use the system with the AC flag set, in each way that enters the kernel.
 */
static void
test_ac_flag(void)
{
	struct timeval tv;
	volatile char *ptr;
	char buf[8192];
	pid_t pid;
	int i, status, fd[2];

	set_flags(get_flags() | PSL_AC);

	/* System calls, and copies in both directions. */
	if (getppid() <= 0) e(1);
	if (pipe(fd) != 0) e(2);
	memset(buf, 'x', sizeof(buf));
	if (write(fd[1], buf, sizeof(buf)) != sizeof(buf)) e(3);
	memset(buf, 0, sizeof(buf));
	if (read(fd[0], buf, sizeof(buf)) != sizeof(buf)) e(4);
	if (buf[0] != 'x' || buf[sizeof(buf) - 1] != 'x') e(5);
	if (close(fd[0]) != 0 || close(fd[1]) != 0) e(6);

	/* Message pointers that are not valid. */
	if (ipc_sendrec(PM_PROC_NR, (message *)8) == 0) e(7);
	if (ipc_sendrec(PM_PROC_NR, (message *)0xffffffff80600000UL) == 0)
		e(8);

	/* Page faults, and system calls that need them handled. */
	ptr = mmap(NULL, 16 * 4096, PROT_READ | PROT_WRITE,
	    MAP_ANON | MAP_PRIVATE, -1, 0);
	if (ptr == MAP_FAILED) e(9);
	for (i = 0; i < 8; i++)
		ptr[i * 4096] = i;
	if (gettimeofday((struct timeval *)(ptr + 9 * 4096), NULL) != 0) e(10);
	if (munmap((void *)ptr, 16 * 4096) != 0) e(11);

	if (!(get_flags() & PSL_AC)) e(12);

	/* Signals, and a new process. */
	got_signal = 0;
	if (signal(SIGUSR1, handler) == SIG_ERR) e(13);
	if (kill(getpid(), SIGUSR1) != 0) e(14);
	if (got_signal != SIGUSR1) e(15);

	switch (pid = fork()) {
	case -1:
		e(16);
		break;
	case 0:
		set_flags(get_flags() | PSL_AC);
		__asm__ __volatile__("ud2");
		_exit(0);
	default:
		if (waitpid(pid, &status, 0) != pid) e(17);
		if (!WIFSIGNALED(status) || WTERMSIG(status) != SIGILL) e(18);
	}

	/* Clock interrupts. */
	set_flags(get_flags() | PSL_AC);
	if (gettimeofday(&tv, NULL) != 0) e(19);
	for (i = tv.tv_sec; tv.tv_sec - i < 2; ) {
		for (status = 0; status < 100000; status++)
			(void)get_flags();
		if (gettimeofday(&tv, NULL) != 0) e(20);
	}
	if (!(get_flags() & PSL_AC)) e(21);

	set_flags(get_flags() & ~PSL_AC);
}
#endif /* defined(__x86_64__) */

int
main(int argc, char ** argv)
{
	int i, m;

	start(128);

	if (argc == 2)
		m = atoi(argv[1]);
	else
		m = 0xFF;

	for (i = 0; i < ITERATIONS; i++) {
		subtest = 1;
		if (m & 0x01) test_bind(SOCK_DGRAM);
		subtest = 2;
		if (m & 0x02) test_bind(SOCK_STREAM);
		subtest = 3;
		if (m & 0x04) test_connect(SOCK_DGRAM);
		subtest = 4;
		if (m & 0x08) test_connect(SOCK_STREAM);
		subtest = 5;
		if (m & 0x10) test_reconnect();
#if defined(__x86_64__)
		subtest = 6;
		if (m & 0x20) test_ac_flag();
#endif
	}

	quit();
}
