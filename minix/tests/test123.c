/* Test for UNIX domain sockets that are closed by the connecting side before
 * the connection is accepted - by the HyprMinix project.
 *
 * The connection used to disappear from the queue of the listening socket,
 * along with the data sent on it, so that accept(2) blocked, possibly forever.
 */

#include <sys/types.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

int max_error = 5;
#include "common.h"

#define PATH	"sock"
#define CPATH	"csock"
#define ROUNDS	400		/* more than UDS has sockets */

static void
fill_addr(struct sockaddr_un * sun, const char * path)
{
	memset(sun, 0, sizeof(*sun));
	sun->sun_family = AF_UNIX;
	strcpy(sun->sun_path, path);
}

/* Create a listening socket.  It does not block in accept(2). */
static int
get_listener(int type, int backlog)
{
	struct sockaddr_un sun;
	int s;

	(void)unlink(PATH);
	fill_addr(&sun, PATH);
	if ((s = socket(AF_UNIX, type, 0)) < 0) e(1);
	if (bind(s, (struct sockaddr *)&sun, sizeof(sun)) != 0) e(2);
	if (listen(s, backlog) != 0) e(3);
	if (fcntl(s, F_SETFL, O_NONBLOCK) != 0) e(4);
	return s;
}

static int
get_client(int type)
{
	struct sockaddr_un sun;
	int c;

	fill_addr(&sun, PATH);
	if ((c = socket(AF_UNIX, type, 0)) < 0) e(5);
	if (connect(c, (struct sockaddr *)&sun, sizeof(sun)) != 0) e(6);
	return c;
}

/* Return whether the socket is ready for reading. */
static int
is_ready(int s)
{
	struct pollfd pfd;

	pfd.fd = s;
	pfd.events = POLLIN;
	pfd.revents = 0;
	return poll(&pfd, 1, 0) == 1 && (pfd.revents & POLLIN);
}

/* Expect the given data and then end-of-file. */
static void
expect(int fd, const char * data)
{
	char buf[64];
	size_t len = strlen(data);

	if (len > 0) {
		if (!is_ready(fd)) e(10);
		if (read(fd, buf, sizeof(buf)) != (ssize_t)len) e(11);
		if (memcmp(buf, data, len) != 0) e(12);
	}
	if (!is_ready(fd)) e(13);
	if (read(fd, buf, sizeof(buf)) != 0) e(14);
	if (read(fd, buf, sizeof(buf)) != 0) e(15);
}

/* Connect, optionally send data, close, and only then accept. */
static void
test_basic(int type)
{
	struct sockaddr_un sun;
	struct sockaddr_storage ss;
	socklen_t len;
	int s, c, r;

	subtest = 1;

	s = get_listener(type, 5);
	if (is_ready(s)) e(20);

	/* Without data. */
	c = get_client(type);
	if (close(c) != 0) e(21);
	if (!is_ready(s)) e(22);
	if ((r = accept(s, NULL, NULL)) < 0) e(23);
	expect(r, "");
	if (close(r) != 0) e(24);

	/* With data, from a bound socket. */
	(void)unlink(CPATH);
	fill_addr(&sun, CPATH);
	if ((c = socket(AF_UNIX, type, 0)) < 0) e(25);
	if (bind(c, (struct sockaddr *)&sun, sizeof(sun)) != 0) e(26);
	fill_addr(&sun, PATH);
	if (connect(c, (struct sockaddr *)&sun, sizeof(sun)) != 0) e(27);
	if (write(c, "hello", 5) != 5) e(28);
	if (close(c) != 0) e(29);
	if (!is_ready(s)) e(30);
	len = sizeof(ss);
	if ((r = accept(s, (struct sockaddr *)&ss, &len)) < 0) e(31);
	if (len < 2 || ss.ss_family != AF_UNIX) e(32);

	/* The new socket is disconnected, but it has our address. */
	len = sizeof(ss);
	if (getpeername(r, (struct sockaddr *)&ss, &len) != -1) e(33);
	if (errno != ENOTCONN) e(34);
	len = sizeof(ss);
	if (getsockname(r, (struct sockaddr *)&ss, &len) != 0) e(35);
	if (strcmp(((struct sockaddr_un *)&ss)->sun_path, PATH) != 0) e(36);

	/* Nobody is there to receive a reply. */
	if (write(r, "x", 1) != -1) e(37);
	if (errno != EPIPE) e(38);
	expect(r, "hello");
	if (close(r) != 0) e(39);

	/* Nothing is left. */
	if (is_ready(s)) e(40);
	if (accept(s, NULL, NULL) != -1) e(41);
	if (errno != EWOULDBLOCK) e(42);

	if (close(s) != 0) e(43);
	if (unlink(PATH) != 0) e(44);
	if (unlink(CPATH) != 0) e(45);
}

/* Closing some of several connections must not change their order. */
static void
test_order(int type)
{
	int i, s, r, c[5];
	char buf[2] = "0";

	subtest = 2;

	s = get_listener(type, 5);
	for (i = 0; i < 5; i++) {
		c[i] = get_client(type);
		buf[0] = '0' + i;
		if (write(c[i], buf, 1) != 1) e(50);
	}

	/* In the middle, at the end, at the start; 1 and 3 stay. */
	if (close(c[2]) != 0) e(51);
	if (close(c[4]) != 0) e(52);
	if (close(c[0]) != 0) e(53);

	for (i = 0; i < 5; i++) {
		if (!is_ready(s)) e(54);
		if ((r = accept(s, NULL, NULL)) < 0) e(55);
		buf[0] = '0' + i;
		if (i == 1 || i == 3) {
			/* These must still work in both directions. */
			if (write(r, "y", 1) != 1) e(56);
			if (read(c[i], buf, 1) != 1 || buf[0] != 'y') e(57);
			if (close(c[i]) != 0) e(58);
			buf[0] = '0' + i;
		}
		expect(r, buf);
		if (close(r) != 0) e(59);
	}
	if (is_ready(s)) e(60);
	if (close(s) != 0) e(61);
	if (unlink(PATH) != 0) e(62);
}

/* A file descriptor sent before the close must arrive as well. */
static void
test_fd(int type)
{
	struct msghdr msg;
	struct iovec iov;
	struct cmsghdr *cmsg;
	union {
		struct cmsghdr hdr;
		char buf[CMSG_SPACE(sizeof(int))];
	} ctl;
	char buf[8];
	int s, c, r, fd, p[2], accepted;

	subtest = 3;

	/*
	 * With the second round, the listening socket is closed without
	 * accepting the connection, and the file descriptor must be closed.
	 */
	for (accepted = 1; accepted >= 0; accepted--) {
		s = get_listener(type, 5);
		c = get_client(type);
		if (pipe(p) != 0) e(70);

		memset(&msg, 0, sizeof(msg));
		memset(&ctl, 0, sizeof(ctl));
		iov.iov_base = __UNCONST("f");
		iov.iov_len = 1;
		msg.msg_iov = &iov;
		msg.msg_iovlen = 1;
		msg.msg_control = &ctl;
		msg.msg_controllen = sizeof(ctl.buf);
		cmsg = CMSG_FIRSTHDR(&msg);
		cmsg->cmsg_level = SOL_SOCKET;
		cmsg->cmsg_type = SCM_RIGHTS;
		cmsg->cmsg_len = CMSG_LEN(sizeof(int));
		memcpy(CMSG_DATA(cmsg), &p[1], sizeof(int));
		if (sendmsg(c, &msg, 0) != 1) e(71);
		if (close(p[1]) != 0) e(72);
		if (close(c) != 0) e(73);

		if (accepted) {
			if ((r = accept(s, NULL, NULL)) < 0) e(74);
			memset(&ctl, 0, sizeof(ctl));
			iov.iov_base = buf;
			iov.iov_len = sizeof(buf);
			msg.msg_controllen = sizeof(ctl.buf);
			if (recvmsg(r, &msg, 0) != 1) e(75);
			if (buf[0] != 'f') e(76);
			if ((cmsg = CMSG_FIRSTHDR(&msg)) == NULL) {
				e(77);
				return;
			}
			if (cmsg->cmsg_type != SCM_RIGHTS) e(78);
			memcpy(&fd, CMSG_DATA(cmsg), sizeof(int));
			if (write(fd, "pipe", 4) != 4) e(79);
			if (close(fd) != 0) e(80);
			if (read(p[0], buf, sizeof(buf)) != 4) e(81);
			expect(r, "");
			if (close(r) != 0) e(82);
			if (close(s) != 0) e(83);
		} else
			if (close(s) != 0) e(84);

		/* No writer may be left; this would block otherwise. */
		alarm(10);
		if (read(p[0], buf, sizeof(buf)) != 0) e(85);
		alarm(0);
		if (close(p[0]) != 0) e(86);
		if (unlink(PATH) != 0) e(87);
	}
}

/*
 * Neither accepting closed connections nor closing the listening socket with
 * such connections on its queue may leak sockets.
 */
static void
test_leak(int type)
{
	int i, j, s, r;

	subtest = 4;

	s = get_listener(type, 5);
	for (i = 0; i < ROUNDS; i++) {
		r = get_client(type);
		if (write(r, "z", 1) != 1) e(90);
		if (close(r) != 0) e(91);
		if ((r = accept(s, NULL, NULL)) < 0) e(92);
		if (close(r) != 0) e(93);
		if (errct > 0) return;
	}
	if (close(s) != 0) e(94);

	for (i = 0; i < ROUNDS / 4; i++) {
		s = get_listener(type, 5);
		for (j = 0; j < 4; j++) {
			r = get_client(type);
			if (write(r, "z", 1) != 1) e(95);
			if (close(r) != 0) e(96);
		}
		if (close(s) != 0) e(97);
		if (errct > 0) return;
	}
	if (unlink(PATH) != 0) e(98);
}

#ifdef __minix
/*
 * Closed connections count for the backlog until they are accepted.  The limit
 * itself may be somewhat higher than requested.
 */
static void
test_backlog(int type)
{
	struct sockaddr_un sun;
	int i, n, s, c, r;

	subtest = 5;

	s = get_listener(type, 3);
	fill_addr(&sun, PATH);
	for (n = 0; n <= SOMAXCONN; n++) {
		if ((c = socket(AF_UNIX, type, 0)) < 0) e(100);
		if (connect(c, (struct sockaddr *)&sun, sizeof(sun)) != 0)
			break;
		if (close(c) != 0) e(101);
	}
	if (errno != ECONNREFUSED) e(102);
	if (n < 3 || n > SOMAXCONN) e(103);

	/* Accepting one connection makes room for exactly one. */
	if ((r = accept(s, NULL, NULL)) < 0) e(104);
	if (close(r) != 0) e(105);
	if (connect(c, (struct sockaddr *)&sun, sizeof(sun)) != 0) e(106);
	if (close(c) != 0) e(107);
	if ((c = socket(AF_UNIX, type, 0)) < 0) e(108);
	if (connect(c, (struct sockaddr *)&sun, sizeof(sun)) != -1) e(109);
	if (errno != ECONNREFUSED) e(110);
	if (close(c) != 0) e(111);

	for (i = 0; i < n; i++) {
		if ((r = accept(s, NULL, NULL)) < 0) e(112);
		if (close(r) != 0) e(113);
	}
	if (is_ready(s)) e(114);
	if (close(s) != 0) e(115);
	if (unlink(PATH) != 0) e(116);
}

/*
 * With LOCAL_CONNWAIT there is no connection until it is accepted.  Closing
 * the socket cancels the attempt.
 */
static void
test_connwait(int type)
{
	struct sockaddr_un sun;
	int s, c, r, val;

	subtest = 6;

	s = get_listener(type, 5);
	fill_addr(&sun, PATH);
	if ((c = socket(AF_UNIX, type, 0)) < 0) e(120);
	val = 1;
	if (setsockopt(c, 0, LOCAL_CONNWAIT, &val, sizeof(val)) != 0) e(121);
	if (fcntl(c, F_SETFL, O_NONBLOCK) != 0) e(122);
	if (connect(c, (struct sockaddr *)&sun, sizeof(sun)) != -1) e(123);
	if (errno != EINPROGRESS) e(124);
	if (!is_ready(s)) e(125);
	if (close(c) != 0) e(126);
	if (is_ready(s)) e(127);
	c = get_client(type);
	if (close(c) != 0) e(128);
	if ((r = accept(s, NULL, NULL)) < 0) e(129);
	expect(r, "");
	if (close(r) != 0) e(130);
	if (close(s) != 0) e(131);
	if (unlink(PATH) != 0) e(132);
}
#endif /* __minix */

/*
 * A server that blocks in accept(2) must get every connection of clients that
 * do not wait for it, whatever the timing.
 */
static void
test_race(int type)
{
	int i, n, s, r, status;
	char buf[8];
	pid_t pid[4];

	subtest = 7;

	s = get_listener(type, 5);
	if (fcntl(s, F_SETFL, 0) != 0) e(140);

	for (n = 0; n < 4; n++) {
		switch (pid[n] = fork()) {
		case -1:
			e(141);
			break;
		case 0:
			errct = 0;
			for (i = 0; i < ROUNDS / 4; i++) {
				struct sockaddr_un sun;

				fill_addr(&sun, PATH);
				if ((r = socket(AF_UNIX, type, 0)) < 0) e(142);
				/* The queue may be full: try again. */
				while (connect(r, (struct sockaddr *)&sun,
				    sizeof(sun)) != 0) {
					if (errno != ECONNREFUSED) {
						e(143);
						break;
					}
					usleep(1000);
				}
				if (write(r, "race", 4) != 4) e(144);
				if (close(r) != 0) e(145);
			}
			_exit(errct != 0);
		}
	}

	/* On failure, this blocks: have the alarm end the test. */
	alarm(60);
	for (i = 0; i < ROUNDS / 4 * 4; i++) {
		if ((r = accept(s, NULL, NULL)) < 0) e(146);
		if (read(r, buf, sizeof(buf)) != 4) e(147);
		if (read(r, buf, sizeof(buf)) != 0) e(148);
		if (close(r) != 0) e(149);
	}
	alarm(0);

	for (n = 0; n < 4; n++) {
		if (waitpid(pid[n], &status, 0) != pid[n]) e(150);
		if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) e(151);
	}
	if (close(s) != 0) e(152);
	if (unlink(PATH) != 0) e(153);
}

int
main(int argc, char ** argv)
{
	static const int types[] = { SOCK_STREAM, SOCK_SEQPACKET };
	unsigned int i;

	start(123);
	signal(SIGPIPE, SIG_IGN);

	for (i = 0; i < sizeof(types) / sizeof(types[0]); i++) {
		test_basic(types[i]);
		test_order(types[i]);
		test_fd(types[i]);
		test_leak(types[i]);
#ifdef __minix
		test_backlog(types[i]);
		test_connwait(types[i]);
#endif
		test_race(types[i]);
	}

	quit();
	return -1;
}
