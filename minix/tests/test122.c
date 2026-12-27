/* Test for a deadlock in VFS between processes that leave a directory and
 * others that change it - by the HyprMinix project.
 *
 * To drop a reference to a directory VFS waited for its lock, even while it
 * kept other locks: chdir(2) the one of the file system, open(2) the one of a
 * file.  Others had the directory and waited for these: unlink(2) and creating
 * a file for the file system, rename(2) for the file.  All of VFS stopped, so
 * on failure this test hangs, with the rest of the system.
 */

#include <sys/types.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

int max_error = 5;
#include "common.h"

#define SECONDS	4		/* per subtest */
#define COPIES	3		/* processes of each kind */

static time_t end;

static int
running(void)
{
	return time(NULL) < end;
}

/* Go into the directory and out of it. */
static void
walk(int n)
{
	while (running()) {
		if (chdir("dir") != 0) e(1);
		if (chdir("sub") != 0) e(2);
		if (chdir("..") != 0) e(3);
		if (chdir("..") != 0) e(4);
	}
}

/* The same through open directories. */
static void
fwalk(int n)
{
	int top, dir, sub;

	if ((top = open(".", O_RDONLY)) < 0) e(10);
	if ((dir = open("dir", O_RDONLY)) < 0) e(11);
	if ((sub = open("dir/sub", O_RDONLY)) < 0) e(12);
	while (running()) {
		if (fchdir(dir) != 0) e(13);
		if (fchdir(sub) != 0) e(14);
		if (fchdir(dir) != 0) e(15);
		if (fchdir(top) != 0) e(16);
	}
	close(top);
	close(dir);
	close(sub);
}

/* Create and remove files in the directory. */
static void
change(int n)
{
	char name[32];
	struct stat st;
	int fd;

	snprintf(name, sizeof(name), "dir/file%d", n);
	while (running()) {
		if ((fd = open(name, O_CREAT | O_EXCL | O_RDWR, 0600)) < 0)
			e(20);
		if (close(fd) != 0) e(21);
		if (stat(name, &st) != 0) e(22);
		if (unlink(name) != 0) e(23);
		if (stat(name, &st) != -1 || errno != ENOENT) e(24);
	}
}

/* Try to create what is there already, and to remove what is not. */
static void
refuse(int n)
{
	int fd;

	while (running()) {
		if ((fd = open("dir/sub", O_CREAT | O_EXCL | O_RDWR, 0600)) !=
		    -1 || errno != EEXIST) e(30);
		if ((fd = open("dir/sub", O_CREAT | O_TRUNC | O_WRONLY,
		    0600)) != -1 || errno != EISDIR) e(31);
		if (unlink("dir/none") != -1 || errno != ENOENT) e(32);
		if (rmdir("dir") != -1 || errno != ENOTEMPTY) e(33);
	}
}

/* Make and remove directories, and rename. */
static void
dirs(int n)
{
	char a[32], b[32];

	snprintf(a, sizeof(a), "dir/a%d", n);
	snprintf(b, sizeof(b), "dir/sub/b%d", n);
	while (running()) {
		if (mkdir(a, 0700) != 0) e(40);
		if (rename(a, b) != 0) e(41);
		if (rmdir(b) != 0) e(42);
	}
}

static void
together(int sub, void (**fn)(int), int nfn)
{
	pid_t pid[16];
	int i, status;

	subtest = sub;
	end = time(NULL) + SECONDS;
	for (i = 0; i < nfn * COPIES; i++) {
		if ((pid[i] = fork()) < 0) e(50);
		if (pid[i] == 0) {
			errct = 0;
			fn[i % nfn](i);
			exit(errct != 0);
		}
	}
	for (i = 0; i < nfn * COPIES; i++) {
		if (waitpid(pid[i], &status, 0) != pid[i]) e(51);
		if (status != 0) e(52);
	}
}

int
main(int argc, char **argv)
{
	static void (*t1[])(int) = { walk, change };
	static void (*t2[])(int) = { fwalk, change };
	static void (*t3[])(int) = { walk, refuse, dirs };
	static void (*t4[])(int) = { walk, fwalk, change, refuse, dirs };

	start(122);
	if (mkdir("dir", 0755) != 0) e(60);
	if (mkdir("dir/sub", 0755) != 0) e(61);

	together(1, t1, 2);
	together(2, t2, 2);
	together(3, t3, 3);
	together(4, t4, 5);

	/* Nothing may be left, and nothing may still be in use. */
	if (rmdir("dir/sub") != 0) e(62);
	if (rmdir("dir") != 0) e(63);
	quit();
	return 0;
}
