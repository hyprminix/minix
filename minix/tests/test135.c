/* Test posix_spawn(3): signals for the caller, and file numbers that are in
 * the way.
 *
 * The caller waits until the new program runs.  A signal that arrived then
 * (the end of another child, for example) was taken for a failure to start the
 * program, after which the call waited for the program to end.
 */
#include <sys/types.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <spawn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "common.h"

int max_error = 4;

extern char **environ;

#define FIFO	"fifo"
#define NAP	20	/* how long the new program runs, unless killed */

static char *nap[] = { __UNCONST("sleep"), __UNCONST("20"), NULL };
static volatile sig_atomic_t signals;

static void
handler(int sig)
{

	(void)sig;
	signals++;
}

/* End the program that was started; it must still be running. */
static void
finish(pid_t pid)
{
	int status;

	if (waitpid(pid, &status, WNOHANG) != 0) e(1);
	if (kill(pid, SIGKILL) != 0) e(2);
	if (waitpid(pid, &status, 0) != pid) e(3);
	if (!WIFSIGNALED(status) || WTERMSIG(status) != SIGKILL) e(4);
}

/*
 * Start PATH while children of ours end.  A file action opens a FIFO in the
 * new process, so that the call lasts until the last one of them opens it.
 */
static void
spawn(const char *path, int flags, int result)
{
	posix_spawn_file_actions_t fa;
	struct sigaction sa;
	pid_t pid, other[3];
	time_t begin;
	int i, fd, r, status;

	memset(&sa, 0, sizeof(sa));
	sa.sa_handler = handler;
	sa.sa_flags = flags;
	if (sigaction(SIGCHLD, &sa, NULL) != 0) e(10);
	signals = 0;

	for (i = 0; i < 3; i++) {
		if ((other[i] = fork()) == -1) e(11);
		if (other[i] == 0) {
			sleep(i + 1);
			if (i == 2 && (fd = open(FIFO, O_WRONLY)) == -1)
				_exit(1);
			_exit(0);
		}
	}

	if (posix_spawn_file_actions_init(&fa) != 0) e(12);
	if (posix_spawn_file_actions_addopen(&fa, 0, FIFO, O_RDONLY, 0) != 0)
		e(13);
	begin = time(NULL);
	pid = -1;
	r = posix_spawn(&pid, path, &fa, NULL, nap, environ);
	if (r != result) e(14);
	if (time(NULL) - begin > NAP / 2) e(15);
	if (signals < 2) e(16);
	if (r == 0)
		finish(pid);
	else if (waitpid(pid, &status, 0) != -1 || errno != ECHILD)
		e(17);			/* the call has waited for it */
	if (posix_spawn_file_actions_destroy(&fa) != 0) e(18);

	for (i = 0; i < 3; i++) {
		while ((r = waitpid(other[i], &status, 0)) == -1 &&
		    errno == EINTR)
			;
		if (r != other[i] || status != 0) e(19);
	}
	signal(SIGCHLD, SIG_DFL);
}

static void
test_signals(void)
{

	subtest = 1;
	spawn("/bin/sleep", 0, 0);
	spawn("/bin/sleep", SA_RESTART, 0);
	subtest = 2;
	spawn("/nonexistent", 0, ENOENT);
}

/*
 * The new process needs the file numbers that the call itself has in use: they
 * make room, and nothing of that is left over in the new program.
 */
static void
test_numbers(void)
{
	posix_spawn_file_actions_t fa;
	char script[256];
	char *argv[] = { __UNCONST("sh"), __UNCONST("-c"), script, NULL };
	time_t begin;
	pid_t pid;
	int i, k, low, status;

	subtest = 3;

	/* The lowest free file numbers are those of the pipe in the call. */
	if ((low = open("/dev/null", O_RDWR)) == -1) e(1);
	close(low);

	for (k = 0; k < 2; k++) {
		if (posix_spawn_file_actions_init(&fa) != 0) e(2);
		for (i = low; i < low + 3; i++) {
			if (k == 0) {
				if (posix_spawn_file_actions_adddup2(&fa, 1,
				    i) != 0) e(3);
			} else {
				if (posix_spawn_file_actions_addopen(&fa, i,
				    "/dev/null", O_RDWR, 0) != 0) e(4);
			}
		}
		begin = time(NULL);
		if (posix_spawn(&pid, "/bin/sleep", &fa, NULL, nap,
		    environ) != 0) e(5);
		if (time(NULL) - begin > NAP / 2) e(6);
		else finish(pid);

		/* No other file is open in the program. */
		snprintf(script, sizeof(script), "for i in 3 4 5 6 7 8 9; do "
		    "if [ $i -ge %d ] && [ $i -lt %d ]; then "
		    "(: >&$i) 2>/dev/null || exit 1; "
		    "elif [ $i -ge %d ]; then "
		    "(: >&$i) 2>/dev/null && exit 2; fi; done; exit 0",
		    low, low + 3, low);
		if (posix_spawn(&pid, "/bin/sh", &fa, NULL, argv,
		    environ) != 0) e(7);
		if (waitpid(pid, &status, 0) != pid) e(8);
		if (status != 0) e(9);
		if (posix_spawn_file_actions_destroy(&fa) != 0) e(10);
	}
}

int
main(void)
{

	start(135);
	if (mkfifo(FIFO, 0600) != 0) e(1);
	test_signals();
	test_numbers();
	quit();
	return 0;
}
