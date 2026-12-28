/* Test for address space randomization - by the HyprMinix project.
 *
 * Each time a program is started, its text and data, its libraries and
 * mappings, and its stack are to be at different addresses, that do not depend
 * on each other.  Only amd64 does this.  Nobody but the owner of a process
 * may find out where it has them.  The kernel option no_aslr=1 makes this test
 * fail.
 */

#include <sys/types.h>
#include <sys/param.h>
#include <sys/stat.h>
#include <sys/sysctl.h>
#include <sys/wait.h>
#include <errno.h>
#include <fcntl.h>
#include <lib.h>
#include <minix/vm.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

int max_error = 5;
#include "common.h"
#include "t126.h"

#define ROUNDS	12
#define SCRIPT	"script"

static char longarg[LONGARG + 1];

/* Run a helper program, and get the addresses from it. */
static void
run(const char * prog, struct places * places)
{
	char *argv[] = { __UNCONST(prog), __UNCONST(ARG1), __UNCONST(""),
	    longarg, NULL };
	char *envp[] = { __UNCONST(ENV0), __UNCONST(ENV1), NULL };
	int fd[2], status;
	pid_t pid;

	if (pipe(fd) != 0) e(1);
	switch (pid = fork()) {
	case -1:
		e(2);
		break;
	case 0:
		if (dup2(fd[1], STDOUT_FILENO) != STDOUT_FILENO) _exit(98);
		close(fd[0]);
		close(fd[1]);
		execve(prog, argv, envp);
		_exit(99);
	}
	close(fd[1]);
	memset(places, 0, sizeof(*places));
	if (read(fd[0], places, sizeof(*places)) != sizeof(*places)) e(3);
	close(fd[0]);
	if (waitpid(pid, &status, 0) != pid) e(4);
	if (status != 0) {
		printf("%s: status 0x%x\n", prog, status);
		e(5);
	}
}

/*
 * Are the addresses of 'a', less those of 'b' if it is not negative, different
 * in all rounds?
 */
static int
all_different(const struct places * p, int a, int b)
{
	unsigned long v[ROUNDS];
	int i, j;

	for (i = 0; i < ROUNDS; i++) {
		v[i] = p[i].at[a] - (b < 0 ? 0 : p[i].at[b]);
		for (j = 0; j < i; j++)
			if (v[i] == v[j])
				return 0;
	}
	return 1;
}

static void
test126a(const char * prog, int is_static)
{
	struct places p[ROUNDS];
	int i;

	for (i = 0; i < ROUNDS; i++)
		run(prog, &p[i]);

#if defined(__x86_64__)
	for (i = 0; i < NR_PLACES; i++)
		if (!all_different(p, i, -1)) e(10 + i);
	if (!all_different(p, P_TEXT, P_MMAP)) e(20);
	if (!all_different(p, P_TEXT, P_STACK)) e(21);
	if (!all_different(p, P_MMAP, P_STACK)) e(22);
	if (!is_static && !all_different(p, P_TEXT, P_LIBC)) e(23);
#endif

	/* These belong together. */
	if (all_different(p, P_TEXT, P_DATA)) e(24);
	if (is_static && all_different(p, P_TEXT, P_LIBC)) e(25);
	for (i = 0; i < ROUNDS; i++) {
		if (p[i].at[P_HEAP] < p[i].at[P_DATA]) e(26);
		if (p[i].at[P_HEAP] - p[i].at[P_DATA] > 1024 * 1024) e(27);
		if (p[i].at[P_STACK] < p[i].at[P_MMAP]) e(28);
	}
}

/*
 * The initial stack of a script is made in another way: its interpreter and
 * its own name are inserted.
 */
static void
test126b(void)
{
	char *argv[] = { __UNCONST("zero"), __UNCONST(ARG1), __UNCONST(""),
	    longarg, NULL };
	char *envp[] = { __UNCONST(ENV0), __UNCONST(ENV1), NULL };
	int fd, i, status;
	pid_t pid;
	static const char text[] = "#!/bin/sh -e\n"
	    "[ \"$0\" = " SCRIPT " ]\n[ $# = 3 ]\n[ \"$1\" = \"" ARG1 "\" ]\n"
	    "[ \"x$2\" = x ]\n[ ${#3} = 30000 ]\n[ $FIRST = 1 ]\n"
	    "[ \"${SECOND-no}\" = \"\" ]\nexit 42\n";

	if ((fd = open(SCRIPT, O_WRONLY | O_CREAT, 0755)) < 0) e(1);
	if (write(fd, text, sizeof(text) - 1) != sizeof(text) - 1) e(2);
	if (close(fd) != 0) e(3);

	for (i = 0; i < ROUNDS; i++) {
		switch (pid = fork()) {
		case -1:
			e(4);
			break;
		case 0:
			execve(SCRIPT, argv, envp);
			_exit(99);
		}
		if (waitpid(pid, &status, 0) != pid) e(5);
		if (!WIFEXITED(status) || WEXITSTATUS(status) != 42) e(6);
	}
	if (unlink(SCRIPT) != 0) e(7);
}

/* Ask VM for the memory regions of a process. */
static int
get_regions(endpoint_t endpt)
{
	struct vm_region_info vri[2];
	message m;

	memset(&m, 0, sizeof(m));
	m.m_lsys_vm_info.what = VMIW_REGION;
	m.m_lsys_vm_info.ep = endpt;
	m.m_lsys_vm_info.count = 2;
	m.m_lsys_vm_info.ptr = (vir_bytes)vri;
	return _syscall(VM_PROC_NR, VM_INFO, &m);
}

/* Read the environment of a process. */
static int
get_env(pid_t pid)
{
	int mib[4] = { CTL_KERN, KERN_PROC_ARGS, pid, KERN_PROC_ENV };
	char buf[4096];
	size_t len = sizeof(buf);

	return sysctl(mib, 4, buf, &len, NULL, 0);
}

static int
can_open(pid_t pid, const char * name)
{
	char path[64];
	int fd;

	snprintf(path, sizeof(path), "/proc/%d/%s", (int)pid, name);
	if ((fd = open(path, O_RDONLY)) < 0)
		return 0;
	close(fd);
	return 1;
}

/* Who may see what of a process? */
static void
test126c(void)
{
	pid_t parent = getpid(), pid;
	int status;

	if (geteuid() != 0)
		return;

	switch (pid = fork()) {
	case -1:
		e(1);
		break;
	case 0:
		if (get_env(parent) != 0) e(2);
		if (!can_open(parent, "map")) e(3);
		if (!can_open(parent, "environ")) e(4);

		if (setgid(1) != 0 || setuid(1) != 0) e(5);

		/* Its own */
		if (get_regions(SELF) != 0) e(6);
		if (get_env(getpid()) != 0) e(7);
		if (!can_open(getpid(), "map")) e(8);
		if (!can_open(getpid(), "environ")) e(9);

		/* That of another user, and of a service */
		if (get_regions(INIT_PROC_NR) != -1 || errno != EPERM) e(10);
		if (get_regions(VFS_PROC_NR) != -1 || errno != EPERM) e(11);
		if (get_env(parent) != -1 || errno != EPERM) e(12);
		if (can_open(parent, "map") || errno != EACCES) e(13);
		if (can_open(parent, "environ") || errno != EACCES) e(14);
		if (!can_open(parent, "cmdline")) e(15);
		_exit(errct != 0);
	}
	if (waitpid(pid, &status, 0) != pid || status != 0) e(16);
}

int
main(int argc, char ** argv)
{
	int i, m = 0xf;

	start(126);
	if (argc == 2) m = atoi(argv[1]);
	memset(longarg, 'x', LONGARG);

	for (i = 0; i < 2; i++) {
		if (m & 1) { subtest = 1; test126a("../t126a", 0); }
		if (m & 2) { subtest = 2; test126a("../t126b", 1); }
		if (m & 4) { subtest = 3; test126b(); }
		if (m & 8) { subtest = 4; test126c(); }
	}

	quit();
	return -1;
}
