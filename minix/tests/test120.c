/* Test 120 - waiting for a pipe: poll(2) must report a pipe as ready when it
 * is, and only then, whatever happens to other descriptors of the pipe.
 */
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

int max_error = 5;
#include "common.h"

#define ROUNDS	20

static char buf[2 * PIPE_BUF];

static int
ms_since(const struct timeval *start)
{
	struct timeval now;

	gettimeofday(&now, NULL);
	return (now.tv_sec - start->tv_sec) * 1000 +
	    (now.tv_usec - start->tv_usec) / 1000;
}

static int
ready(int fd, int events, int ms)
{
	struct pollfd pfd;
	int r;

	pfd.fd = fd;
	pfd.events = events;
	pfd.revents = 0;
	if ((r = poll(&pfd, 1, ms)) < 0) e(100);
	return r;
}

/* Wait for nothing to happen: a time-out is expected. */
static void
quiet(int fd, int events, int err)
{
	struct timeval start;

	gettimeofday(&start, NULL);
	if (ready(fd, events, 150) != 0) e(err);
	if (ms_since(&start) < 130) e(err);
}

static void
reap(pid_t pid)
{
	int status;

	if (waitpid(pid, &status, 0) != pid) e(101);
	if (status != 0) e(102);
}

static void
nonblock(int fd)
{
	if (fcntl(fd, F_SETFL, fcntl(fd, F_GETFL) | O_NONBLOCK) != 0) e(103);
}

static void
fill(int fd)
{
	nonblock(fd);
	while (write(fd, buf, PIPE_BUF) > 0);
	while (write(fd, buf, 1) > 0);
	if (errno != EAGAIN) e(104);
}

/* Other processes close their copies of the descriptors. */
static void
test_child_close(void)
{
	int i, p[2], full[2];
	pid_t pid;

	if (pipe(p) != 0) e(1);
	if (pipe(full) != 0) e(2);
	fill(full[1]);
	for (i = 0; i < ROUNDS; i++) {
		if ((pid = fork()) < 0) e(3);
		if (pid == 0) {
			usleep(50000);
			_exit(0);
		}
		if (i % 2 == 0)
			quiet(p[0], POLLIN, 4);
		else
			quiet(full[1], POLLOUT, 5);
		reap(pid);
	}

	/* the last writer goes: end of file */
	if ((pid = fork()) < 0) e(6);
	if (pid == 0) {
		usleep(50000);
		_exit(0);
	}
	close(p[1]);
	if (ready(p[0], POLLIN, 5000) != 1) e(7);
	if (read(p[0], buf, 1) != 0) e(8);
	reap(pid);
	close(p[0]);

	/* the last reader goes: writing fails */
	if ((pid = fork()) < 0) e(9);
	if (pid == 0) {
		usleep(50000);
		_exit(0);
	}
	close(full[0]);
	if (ready(full[1], POLLOUT, 5000) != 1) e(10);
	signal(SIGPIPE, SIG_IGN);
	if (write(full[1], buf, 1) != -1 || errno != EPIPE) e(11);
	signal(SIGPIPE, SIG_DFL);
	reap(pid);
	close(full[1]);
}

/* A FIFO that several processes have opened themselves. */
static void
test_fifo(void)
{
	int i, rd, wr;
	pid_t pid;

	if (mkfifo("fifo", 0600) != 0) e(20);
	if ((rd = open("fifo", O_RDONLY | O_NONBLOCK)) < 0) e(21);
	if ((wr = open("fifo", O_WRONLY)) < 0) e(22);
	for (i = 0; i < ROUNDS / 4; i++) {
		if ((pid = fork()) < 0) e(23);
		if (pid == 0) {
			close(wr);
			if ((wr = open("fifo", O_WRONLY)) < 0) e(24);
			usleep(50000);
			_exit(0);
		}
		quiet(rd, POLLIN, 25);
		reap(pid);
	}
	if ((pid = fork()) < 0) e(26);
	if (pid == 0) {
		usleep(50000);
		_exit(0);
	}
	close(wr);
	if (ready(rd, POLLIN, 5000) != 1) e(27);
	if (read(rd, buf, 1) != 0) e(28);
	reap(pid);
	close(rd);
	if (unlink("fifo") != 0) e(29);
}

/* A reader makes room in a full pipe. */
static void
test_room(void)
{
	static const int size[] = { _POSIX_PIPE_BUF, 5000, PIPE_BUF - 1,
	    PIPE_BUF };
	unsigned int i;
	int p[2], done[2];
	pid_t pid;
	char c;

	/* a pipe is writable until it is full */
	if (pipe(p) != 0) e(30);
	if (ready(p[1], POLLOUT, 0) != 1) e(31);
	if (write(p[1], buf, 1000) != 1000) e(32);
	if (ready(p[1], POLLOUT, 0) != 1) e(33);
	fill(p[1]);
	if (ready(p[1], POLLOUT, 0) != 0) e(34);
	close(p[0]);
	close(p[1]);

	for (i = 0; i < sizeof(size) / sizeof(size[0]); i++) {
		if (pipe(p) != 0) e(40);
		if (pipe(done) != 0) e(41);
		fill(p[1]);
		if ((pid = fork()) < 0) e(42);
		if (pid == 0) {
			close(p[1]);
			close(done[1]);
			usleep(100000);
			if (read(p[0], buf, size[i]) != size[i]) _exit(1);
			/* do not end, nor read again, before the parent
			 * says so */
			(void)read(done[0], &c, 1);
			_exit(0);
		}
		if (ready(p[1], POLLOUT, 3000) != 1) e(43);
		if (write(p[1], buf, 100) != 100) e(44);
		close(done[1]);
		reap(pid);
		close(done[0]);
		close(p[0]);
		close(p[1]);
	}

	/* the same for a process that waits in write() */
	if (pipe(p) != 0) e(45);
	if (pipe(done) != 0) e(46);
	fill(p[1]);
	if (fcntl(p[1], F_SETFL, 0) != 0) e(47);
	if ((pid = fork()) < 0) e(48);
	if (pid == 0) {
		alarm(3);
		if (write(p[1], buf, 100) != 100) _exit(1);
		if (write(done[1], "x", 1) != 1) _exit(1);
		_exit(0);
	}
	usleep(100000);
	if (read(p[0], buf, 1000) != 1000) e(49);
	if (ready(done[0], POLLIN, 5000) != 1) e(50);
	reap(pid);
	close(done[0]);
	close(done[1]);
	close(p[0]);
	close(p[1]);
}

/* Data arrives. */
static void
test_data(void)
{
	int i, p[2];
	pid_t pid;

	if (pipe(p) != 0) e(60);
	for (i = 0; i < ROUNDS; i++) {
		if ((pid = fork()) < 0) e(61);
		if (pid == 0) {
			usleep(20000);
			if (write(p[1], "ab", 2) != 2) _exit(1);
			_exit(0);
		}
		if (ready(p[0], POLLIN, 5000) != 1) e(62);
		if (read(p[0], buf, 1) != 1) e(63);
		if (ready(p[0], POLLIN, 5000) != 1) e(64);
		if (read(p[0], buf, sizeof(buf)) != 1) e(65);
		reap(pid);
	}
	close(p[0]);
	close(p[1]);
}

int
main(int argc, char **argv)
{
	int i;

	start(120);

	for (i = 0; i < 2; i++) {
		test_child_close();
		test_fifo();
		test_room();
		test_data();
	}

	quit();
	return 0;
}
