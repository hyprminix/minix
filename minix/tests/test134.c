/* Test typing letters outside ASCII at the prompt of /bin/sh - by the
 * HyprMinix project.
 *
 * With line editing, the shell dropped them.
 */

#include <sys/types.h>
#include <sys/ioctl.h>
#include <sys/wait.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <termios.h>
#include <unistd.h>
#include <util.h>

int max_error = 20;
#include "common.h"

static int master;
static pid_t shell;
static char buf[8192];
static size_t len;

/* Read what the shell prints, until 'text' is there or nothing comes. */
static int
expect(const char *text, int timeout)
{
	struct pollfd pfd;
	ssize_t r;

	for (;;) {
		buf[len] = '\0';
		if (strstr(buf, text) != NULL) return 1;
		pfd.fd = master;
		pfd.events = POLLIN;
		if (len == sizeof(buf) - 1 || poll(&pfd, 1, timeout) <= 0)
			return 0;
		r = read(master, buf + len, sizeof(buf) - 1 - len);
		if (r <= 0) return 0;
		len += r;
	}
}

/* Type it. */
static void
type(const char *s)
{
	size_t n = strlen(s);

	len = 0;
	if (write(master, s, n) != (ssize_t)n) e(1);
}

static void
start_shell(const char *locale, const char *mode)
{
	struct winsize ws;

	memset(&ws, 0, sizeof(ws));
	ws.ws_row = 24;
	ws.ws_col = 200;
	if ((shell = forkpty(&master, NULL, NULL, &ws)) < 0) e(2);
	if (shell == 0) {
		unsetenv("ENV");
		unsetenv("LANG");
		setenv("LC_ALL", locale, 1);
		setenv("TERM", "vt100", 1);
		setenv("PS1", "ready> ", 1);
		execl("/bin/sh", "sh", "-i", mode, NULL);
		_exit(127);
	}
	len = 0;
	if (!expect("ready> ", 10000)) e(3);
}

static void
stop(void)
{
	int status;

	type("exit 7\n");
	(void)expect("no such text", 1000);
	close(master);
	if (waitpid(shell, &status, 0) != shell) e(4);
	if (!WIFEXITED(status) || WEXITSTATUS(status) != 7) e(5);
}

/* Type 'typed' as part of a command.  The command must get 'text'. */
static void
check(const char *typed, const char *text, int err)
{
	char cmd[256], out[256];
	size_t i;

	/* The output differs from the echo of the command: 42, not $((6*7)).
	 * It is in hexadecimal digits, to see what really arrived.
	 */
	snprintf(cmd, sizeof(cmd),
	    "printf %%s '%s' | od -An -tx1 | tr -d ' \\n'; echo =$((6*7))\n",
	    typed);
	for (i = 0; text[i] != '\0'; i++)
		sprintf(&out[i * 2], "%02x", (unsigned char)text[i]);
	strcpy(&out[i * 2], "=42");
	type(cmd);
	if (!expect("=42", 5000)) e(err);
	if (strstr(buf, out) == NULL) {
		printf("typed '%s', want %s, got: %s\n", typed, out, buf);
		e(err);
	}
	(void)expect("ready> ", 2000);
}

int
main(int argc, char **argv)
{
	static const char *locale[] = { "en_US.UTF-8", "C" };
	static const char *mode[] = { "-E", "-V", "+E" };
	unsigned int l, m;
	int err;

	start(134);

	for (l = 0; l < 2; l++) {
		for (m = 0; m < 3; m++) {
			/* In the C locale, line editing takes such bytes as
			 * keys with Alt, which the console sends that way.
			 */
			if (l == 1 && m != 2) continue;
			err = 10 + 20 * (l * 3 + m);
			subtest = l * 3 + m + 1;
			start_shell(locale[l], mode[m]);
			check("plain", "plain", err);
			/* 2, 3 and 4 bytes, and bytes that the shell uses
			 * internally (0x81 to 0x88).
			 */
			check("\303\251", "\303\251", err + 1);
			check("a\303\200\303\201\303\210b",
			    "a\303\200\303\201\303\210b", err + 2);
			check("\342\202\254", "\342\202\254", err + 3);
			check("\360\237\230\200", "\360\237\230\200", err + 4);
			stop();
		}
	}

	/* Alt-b goes back a word: ESC b, or in the C locale also b + 0x80.
	 * ^E then goes to the end of the line.
	 */
	subtest = 7;
	start_shell("en_US.UTF-8", "-E");
	check("xy\033bz\005", "zxy", 130);
	check("\303\251y\033bz\005", "z\303\251y", 131);
	stop();
	start_shell("C", "-E");
	check("xy\033bz\005", "zxy", 132);
	check("xy\342z\005", "zxy", 133);
	stop();

	/* Backspace takes away the whole letter. */
	subtest = 8;
	start_shell("en_US.UTF-8", "-E");
	check("x\303\251\177y", "xy", 140);
	check("x\342\202\254\177y", "xy", 141);
	/* The history (^P) has the letters too. */
	check("x\342\202\254\303\251", "x\342\202\254\303\251", 142);
	type("\020\n");
	if (!expect("78e282acc3a9=42", 5000)) e(143);
	(void)expect("ready> ", 2000);
	stop();

	quit();
	return 0;
}
