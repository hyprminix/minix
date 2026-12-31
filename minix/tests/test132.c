/* Test for the special characters of terminals - by the HyprMinix project.
 *
 * REPRINT (^R) and STATUS (^T) belong to the line editing of canonical
 * mode.  The terminal drivers took them out of the input in other modes too,
 * so that no shell could use them as keys.
 */

#include <sys/types.h>
#include <sys/ioctl.h>
#include <sys/wait.h>
#include <errno.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <termios.h>
#include <unistd.h>
#include <util.h>

int max_error = 5;
#include "common.h"

#define CTRL_C	"\003"
#define CTRL_R	"\022"
#define CTRL_T	"\024"
#define CTRL_V	"\026"

static volatile sig_atomic_t infos, ints;
static int master, slave;

static void
handler(int sig)
{
	if (sig == SIGINFO) infos++;
	if (sig == SIGINT) ints++;
}

static void
set_mode(tcflag_t lflag)
{
	struct termios t;

	if (tcgetattr(slave, &t) != 0) e(100);
	t.c_iflag = ICRNL;
	t.c_lflag = lflag;
	t.c_cc[VMIN] = 1;
	t.c_cc[VTIME] = 0;
	t.c_cc[VREPRINT] = CTRL_R[0];
	t.c_cc[VSTATUS] = CTRL_T[0];
	t.c_cc[VLNEXT] = CTRL_V[0];
	t.c_cc[VINTR] = CTRL_C[0];
	if (tcsetattr(slave, TCSAFLUSH, &t) != 0) e(101);
}

/* Type something; a program shall read this, with so many signals. */
static void
type(const char *in, const char *out, int winfos, int wints, int err)
{
	char buf[64];
	size_t have, want;
	ssize_t r;
	struct pollfd pfd;
	int i, avail;

	infos = ints = 0;
	want = strlen(out);
	if (write(master, in, strlen(in)) != (ssize_t)strlen(in)) e(err);
	/* Do not wait forever for what the driver has kept. */
	for (have = 0, i = 0; i < 20 && have <= want; i++) {
		pfd.fd = slave;
		pfd.events = POLLIN;
		if ((avail = poll(&pfd, 1, 0)) < 0 && errno != EINTR) e(err);
		if (avail > 0) {
			r = read(slave, buf + have, sizeof(buf) - have);
			if (r <= 0) {
				if (r < 0 && errno == EINTR) continue;
				e(err);
				break;
			}
			have += r;
		} else if (have == want && infos == winfos && ints == wints &&
		    i >= 2)
			break;
		usleep(20000);
	}
	if (have != want || memcmp(buf, out, want) != 0) {
		printf("read %d bytes, not %d\n", (int)have, (int)want);
		e(err);
	}
	if (infos != winfos || ints != wints) {
		printf("SIGINFO %d, SIGINT %d\n", (int)infos, (int)ints);
		e(err);
	}
}

/* Line editing: both do their work and are not read. */
static void
test132a(void)
{
	subtest = 1;
	set_mode(ICANON | ISIG | IEXTEN);
	type("ab" CTRL_R "c\n", "abc\n", 0, 0, 1);
	type("ab" CTRL_T "c\n", "abc\n", 1, 0, 2);
	type(CTRL_V CTRL_R CTRL_V CTRL_T "\n", CTRL_R CTRL_T "\n", 0, 0, 3);
	type("ab" CTRL_C "c\n", "c\n", 0, 1, 4);

	/* Without IEXTEN and ISIG they are characters here as well. */
	set_mode(ICANON);
	type(CTRL_R CTRL_T "\n", CTRL_R CTRL_T "\n", 0, 0, 5);
}

/* The mode of shells with their own line editing: they are keys. */
static void
test132b(void)
{
	subtest = 2;
	set_mode(ISIG | IEXTEN);
	type(CTRL_R, CTRL_R, 0, 0, 1);
	type(CTRL_T, CTRL_T, 0, 0, 2);
	type("a" CTRL_R "b" CTRL_T "c", "a" CTRL_R "b" CTRL_T "c", 0, 0, 3);

	/* These two are for all modes. */
	type(CTRL_V CTRL_C, CTRL_C, 0, 0, 4);
	type(CTRL_C, "", 0, 1, 5);
}

/* Raw mode: all is input. */
static void
test132c(void)
{
	subtest = 3;
	set_mode(0);
	type(CTRL_R CTRL_T CTRL_V CTRL_C, CTRL_R CTRL_T CTRL_V CTRL_C,
	    0, 0, 1);
}

int
main(void)
{
	struct sigaction sa;
	pid_t pid;
	int status;

	start(132);

	if (openpty(&master, &slave, NULL, NULL, NULL) != 0) e(1);

	/* The signals go to the session of the terminal. */
	if ((pid = fork()) < 0) e(2);
	if (pid == 0) {
		errct = 0;
		if (setsid() < 0) e(3);
		if (ioctl(slave, TIOCSCTTY, NULL) != 0) e(4);
		memset(&sa, 0, sizeof(sa));
		sa.sa_handler = handler;
		if (sigaction(SIGINFO, &sa, NULL) != 0) e(5);
		if (sigaction(SIGINT, &sa, NULL) != 0) e(6);
		test132a();
		test132b();
		test132c();
		exit(errct != 0);
	}
	if (waitpid(pid, &status, 0) != pid) e(7);
	if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) e(8);

	quit();
	return 0;
}
