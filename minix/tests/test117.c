/* Test 117 - open() flags that refuse a file: O_NOFOLLOW and O_DIRECTORY.
 *
 * Programs use these to stay away from links that somebody else may have put
 * in a shared directory.  A flag that is ignored gives them no error at all.
 */
#include <sys/stat.h>
#include <sys/wait.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

int max_error = 5;
#include "common.h"

static char cwd[PATH_MAX];

/* Open the file, and return 0 or the error. */
static int
try_open(const char *path, int flags)
{
	int fd;

	if ((fd = open(path, flags, 0600)) < 0) return errno;
	if (close(fd) != 0) e(100);
	return 0;
}

static void
make_file(const char *path)
{
	int fd;

	if ((fd = open(path, O_CREAT | O_EXCL | O_WRONLY, 0600)) < 0) e(101);
	if (write(fd, "data", 4) != 4) e(102);
	if (close(fd) != 0) e(103);
}

static off_t
file_size(const char *path)
{
	struct stat st;

	if (lstat(path, &st) != 0) return -1;
	return st.st_size;
}

static void
test_nofollow(void)
{
	char path[PATH_MAX + 32];
	struct stat st;
	int fd, i;

	/* Other files are opened as usual. */
	if (try_open("file", O_RDONLY | O_NOFOLLOW) != 0) e(1);
	if (try_open("dir", O_RDONLY | O_NOFOLLOW) != 0) e(2);
	if (try_open("none", O_RDONLY | O_NOFOLLOW) != ENOENT) e(3);
	if (try_open("/dev/null", O_RDWR | O_NOFOLLOW) != 0) e(4);

	/* A link is not, whatever it refers to. */
	if (try_open("link", O_RDONLY) != 0) e(5);
	if (try_open("link", O_RDONLY | O_NOFOLLOW) != ELOOP) e(6);
	if (try_open("linkdir", O_RDONLY | O_NOFOLLOW) != ELOOP) e(7);
	if (try_open("dangling", O_RDONLY | O_NOFOLLOW) != ELOOP) e(8);
	if (try_open("self", O_RDONLY | O_NOFOLLOW) != ELOOP) e(9);
	snprintf(path, sizeof(path), "%s/link", cwd);
	if (try_open(path, O_RDONLY | O_NOFOLLOW) != ELOOP) e(10);

	/* Nothing is truncated or created through it. */
	if (try_open("link", O_WRONLY | O_TRUNC | O_NOFOLLOW) != ELOOP) e(11);
	if (try_open("link", O_WRONLY | O_CREAT | O_TRUNC | O_NOFOLLOW) !=
	    ELOOP) e(12);
	if (try_open(path, O_WRONLY | O_CREAT | O_TRUNC | O_NOFOLLOW) !=
	    ELOOP) e(13);
	if (file_size("file") != 4) e(14);
	if (try_open("dangling", O_WRONLY | O_CREAT | O_NOFOLLOW) != ELOOP)
		e(15);
	if (file_size("none") != -1) e(16);
	if (try_open("link", O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW) !=
	    EEXIST) e(17);

	/* Links before the last component are followed. */
	if (try_open("linkdir/inside", O_RDONLY | O_NOFOLLOW) != 0) e(18);
	if (try_open("linkdir/new", O_WRONLY | O_CREAT | O_NOFOLLOW) != 0)
		e(19);
	if (unlink("dir/new") != 0) e(20);
	if (try_open("linkdir/.", O_RDONLY | O_NOFOLLOW) != 0) e(21);

	/* A new file is made as usual. */
	if (try_open("none", O_WRONLY | O_CREAT | O_NOFOLLOW) != 0) e(22);
	if (unlink("none") != 0) e(23);

	/* Relative to a directory. */
	if ((fd = open("dir", O_RDONLY)) < 0) e(24);
	if (openat(fd, "inlink", O_RDONLY | O_NOFOLLOW) != -1) e(25);
	if (errno != ELOOP) e(26);
	if (close(fd) != 0) e(27);

	/* Nothing is left locked or in use. */
	for (i = 0; i < 2000; i++)
		if (try_open("link", O_RDWR | O_CREAT | O_NOFOLLOW) != ELOOP)
			e(28);
	if (lstat("link", &st) != 0) e(29);
	if (!S_ISLNK(st.st_mode)) e(30);
}

static void
test_directory(void)
{
	if (try_open("dir", O_RDONLY | O_DIRECTORY) != 0) e(1);
	if (try_open("linkdir", O_RDONLY | O_DIRECTORY) != 0) e(2);
	if (try_open("file", O_RDONLY | O_DIRECTORY) != ENOTDIR) e(3);
	if (try_open("link", O_RDONLY | O_DIRECTORY) != ENOTDIR) e(4);
	if (try_open("/dev/null", O_RDONLY | O_DIRECTORY) != ENOTDIR) e(5);
	if (try_open("linkdir", O_RDONLY | O_DIRECTORY | O_NOFOLLOW) != ELOOP)
		e(6);
	if (try_open("file", O_WRONLY | O_TRUNC | O_DIRECTORY) != ENOTDIR)
		e(7);
	if (file_size("file") != 4) e(8);

	/* This would block for a writer. */
	if (mkfifo("fifo", 0600) != 0) e(9);
	if (try_open("fifo", O_RDONLY | O_DIRECTORY) != ENOTDIR) e(10);
	if (unlink("fifo") != 0) e(11);

	if (try_open("none", O_WRONLY | O_CREAT | O_DIRECTORY) != EINVAL)
		e(12);
	if (file_size("none") != -1) e(13);
}

/* A core dump does not go through a link. */
static void
test_core(void)
{
	char name[32];
	pid_t pid;
	int status;

	if ((pid = fork()) < 0) e(1);
	if (pid == 0) {
		snprintf(name, sizeof(name), "core.%d", (int)getpid());
		if (symlink("file", name) != 0) _exit(1);
		signal(SIGABRT, SIG_DFL);
		abort();
	}
	if (waitpid(pid, &status, 0) != pid) e(2);
	if (!WIFSIGNALED(status) || WTERMSIG(status) != SIGABRT) e(3);
	if (WCOREDUMP(status)) e(4);
	if (file_size("file") != 4) e(5);
	snprintf(name, sizeof(name), "core.%d", (int)pid);
	if (unlink(name) != 0) e(6);
}

int
main(int argc, char **argv)
{
	int i, m = 0xFFFF;

	start(117);
	if (argc == 2) m = atoi(argv[1]);

	if (getcwd(cwd, sizeof(cwd)) == NULL) e(1);
	make_file("file");
	if (mkdir("dir", 0700) != 0) e(2);
	make_file("dir/inside");
	if (symlink("file", "link") != 0) e(3);
	if (symlink("dir", "linkdir") != 0) e(4);
	if (symlink("none", "dangling") != 0) e(5);
	if (symlink("self", "self") != 0) e(6);
	if (symlink("inside", "dir/inlink") != 0) e(7);

	for (i = 0; i < 2; i++) {
		if (m & 1) { subtest = 1; test_nofollow(); }
		if (m & 2) { subtest = 2; test_directory(); }
		if (m & 4) { subtest = 3; test_core(); }
	}
	quit();
	return -1;
}
