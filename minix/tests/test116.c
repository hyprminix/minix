/* Test 116 - requests that system services must refuse or survive.
 *
 * Each of these once stopped a service, hung it, or leaked its memory, and all
 * of them can be made by an ordinary user.  The test therefore runs as one.
 */
#include <sys/types.h>
#include <sys/ipc.h>
#include <sys/mman.h>
#include <sys/shm.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/wait.h>
#include <minix/callnr.h>
#include <minix/com.h>
#include <minix/ipc.h>
#include <minix/syslib.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define ITERATIONS	2
#define MB		((size_t)1 << 20)
#define PAGE		4096
#define MAPS		700	/* more than an 8-bit counter can count */
#define ATTACHES	300	/* likewise */

int max_error = 5;
#include "common.h"

static int
open_temp(void)
{
	char name[] = "tmp.XXXXXX", page[PAGE];
	int fd;

	if ((fd = mkstemp(name)) < 0) e(1);
	if (unlink(name) != 0) e(2);
	memset(page, 7, sizeof(page));
	if (write(fd, page, sizeof(page)) != sizeof(page)) e(3);
	return fd;
}

static int
wait_status(pid_t pid)
{
	int status;

	if (pid < 0) return -1;
	if (waitpid(pid, &status, 0) != pid) return -1;
	return status;
}

/* Lengths and addresses that do not fit in a process. */
static void
test_sizes(void)
{
	size_t len[] = { (size_t)-1, (size_t)-(PAGE - 1), (size_t)-PAGE,
	    ~((size_t)-1 >> 1) };
	void *bad = (void *)0x10000123;
	unsigned int i;
	char *p;
	int fd;

	subtest = 1;

	fd = open_temp();

	for (i = 0; i < __arraycount(len); i++) {
		if (mmap(NULL, len[i], PROT_READ | PROT_WRITE,
		    MAP_ANON | MAP_PRIVATE, -1, 0) != MAP_FAILED) e(1);
		if (mmap(NULL, len[i], PROT_READ, MAP_PRIVATE, fd, 0) !=
		    MAP_FAILED) e(2);
		if (shmget(IPC_PRIVATE, len[i], IPC_CREAT | 0600) != -1) e(3);
	}

	if (mmap(bad, PAGE, PROT_READ, MAP_ANON | MAP_PRIVATE | MAP_FIXED, -1,
	    0) != MAP_FAILED) e(4);
	p = mmap(bad, PAGE, PROT_READ, MAP_ANON | MAP_PRIVATE, -1, 0);
	if (p == MAP_FAILED) e(5);
	if ((uintptr_t)p % PAGE != 0) e(6);
	if (munmap(p, PAGE) != 0) e(7);

	if (mmap(NULL, PAGE, PROT_READ, MAP_PRIVATE, fd, -PAGE) != MAP_FAILED)
		e(8);

	/* A failed file mapping must not use up a file descriptor of VM. */
	for (i = 0; i < 600; i++)
		if (mmap(bad, PAGE, PROT_READ, MAP_PRIVATE | MAP_FIXED, fd,
		    0) != MAP_FAILED) e(9);
	p = mmap(NULL, PAGE, PROT_READ, MAP_PRIVATE, fd, 0);
	if (p == MAP_FAILED) e(10);
	if (p[1] != 7) e(11);
	if (munmap(p, PAGE) != 0) e(12);

	if (close(fd) != 0) e(13);
}

/* Memory that is allocated at once, also read-only, from a file, contiguous */
static void
test_prealloc(void)
{
	char *p;
	pid_t pid;
	int fd;

	subtest = 2;

	p = mmap(NULL, 2 * PAGE, PROT_READ, MAP_ANON | MAP_PRIVATE |
	    MAP_PREALLOC, -1, 0);
	if (p == MAP_FAILED) e(1);
	if (p[0] != 0 || p[2 * PAGE - 1] != 0) e(2);
	if (munmap(p, 2 * PAGE) != 0) e(3);

	fd = open_temp();
	p = mmap(NULL, PAGE, PROT_READ, MAP_PRIVATE | MAP_PREALLOC, fd, 0);
	if (p == MAP_FAILED) e(4);
	if (p[PAGE - 1] != 7) e(5);
	if (munmap(p, PAGE) != 0) e(6);
	if (close(fd) != 0) e(7);

	/* Contiguous memory may be unavailable if memory is fragmented. */
	p = mmap(NULL, 4 * PAGE, PROT_READ | PROT_WRITE, MAP_ANON |
	    MAP_PRIVATE | MAP_CONTIG | MAP_PREALLOC, -1, 0);
	if (p != MAP_FAILED) {
		memset(p, 6, 4 * PAGE);
		if ((pid = fork()) == 0) {
			p[PAGE] = 9;
			_exit(p[PAGE] != 9 || p[PAGE + 1] != 6);
		}
		if (wait_status(pid) != 0) e(8);
		if (p[PAGE] != 6) e(9);
		p[PAGE] = 8;
		if (p[PAGE] != 8 || p[PAGE - 1] != 6) e(10);
		if (munmap(p, 4 * PAGE) != 0) e(11);
	}
}

/* Many users of the same page. */
static void
test_counts(void)
{
	static char *map[MAPS];
	struct shmid_ds ds;
	char *p, *addr[ATTACHES];
	int i, fd, id;

	subtest = 3;

	fd = open_temp();
	for (i = 0; i < MAPS; i++) {
		map[i] = mmap(NULL, PAGE, PROT_READ, MAP_PRIVATE, fd, 0);
		if (map[i] == MAP_FAILED) e(1);
		if (map[i][9] != 7) e(2);
	}
	for (i = 0; i < MAPS - 1; i++)
		if (munmap(map[i], PAGE) != 0) e(3);
	if ((p = malloc(4 * MB)) == NULL) e(4);
	memset(p, 3, 4 * MB);
	if (map[MAPS - 1][9] != 7) e(5);
	free(p);
	if (munmap(map[MAPS - 1], PAGE) != 0) e(6);
	if (close(fd) != 0) e(7);

	if ((id = shmget(IPC_PRIVATE, PAGE, IPC_CREAT | 0600)) == -1) e(8);
	for (i = 0; i < ATTACHES; i++)
		if ((addr[i] = shmat(id, NULL, 0)) == (void *)-1) e(9);
	if (shmctl(id, IPC_STAT, &ds) != 0) e(10);
	if (ds.shm_nattch != ATTACHES) e(11);
	addr[0][0] = 5;
	if (addr[ATTACHES - 1][0] != 5) e(12);
	for (i = 0; i < ATTACHES; i++)
		if (shmdt(addr[i]) != 0) e(13);
	if (shmctl(id, IPC_RMID, NULL) != 0) e(14);
}

/* Using a lot of memory must not harm others, nor must asking for it. */
static void
test_memory(void)
{
	size_t len[] = { (size_t)1 << 30, (size_t)-1 >> 1, (size_t)-1 >> 17,
	    (size_t)-1 >> 20, (size_t)-1 >> 24 };
	static int id[1024];
	unsigned int i;
	size_t off;
	pid_t pid;
	char *p;
	int n;

	subtest = 4;

	for (i = 0; i < __arraycount(len); i++) {
		p = mmap(NULL, len[i], PROT_NONE, MAP_ANON | MAP_PRIVATE, -1,
		    0);
		if (p != MAP_FAILED && munmap(p, len[i]) != 0) e(1);
	}
	if (brk((void *)((uintptr_t)-1 >> 1)) != -1) e(2);
	if (brk((void *)-PAGE) != -1) e(3);

	for (n = 0; n < (int)__arraycount(id); n++)
		if ((id[n] = shmget(IPC_PRIVATE, 16 * MB,
		    IPC_CREAT | 0600)) == -1)
			break;
	if (n == 0) e(4);
	if (n < (int)__arraycount(id) && errno != ENOMEM) e(5);
	while (n-- > 0)
		if (shmctl(id[n], IPC_RMID, NULL) != 0) e(6);

	/*
	 * Use memory until there is none; this ends the child.  A core dump of
	 * all that memory could fill the disk, so be where it cannot be made.
	 */
	if ((pid = fork()) == 0) {
		if (chdir("/") != 0) _exit(1);
		signal(SIGSEGV, SIG_DFL);
		for (;;) {
			p = mmap(NULL, MB, PROT_READ | PROT_WRITE,
			    MAP_ANON | MAP_PRIVATE, -1, 0);
			if (p == MAP_FAILED)
				_exit(0);
			for (off = 0; off < MB; off += PAGE)
				p[off] = 1;
		}
	}
	if (wait_status(pid) == -1) e(7);

	/* All of that must be available again. */
	if ((pid = fork()) == 0) {
		if ((p = malloc(16 * MB)) == NULL)
			_exit(1);
		memset(p, 1, 16 * MB);
		_exit(0);
	}
	if (wait_status(pid) != 0) e(8);
}

/* The ends of the address space and of files. */
static void
test_ends(void)
{
	static char data[2 * PAGE];
	char *p, *used;
	pid_t pid;
	int fd, status;

	subtest = 5;

	/* With a page at 0, a used address must still count as used. */
	if ((pid = fork()) == 0) {
		data[0] = data[PAGE] = 1;
		used = data + PAGE - (uintptr_t)data % PAGE;
		(void)mmap(NULL, PAGE, PROT_READ | PROT_WRITE, MAP_ANON |
		    MAP_PRIVATE | MAP_FIXED, -1, 0);
		p = mmap(used, PAGE, PROT_READ, MAP_ANON | MAP_PRIVATE, -1, 0);
		_exit(p == used);
	}
	if (wait_status(pid) != 0) e(1);

	/* Far beyond the end of a file, there is nothing to read. */
	fd = open_temp();
	if ((pid = fork()) == 0) {
		if (chdir("/") != 0) _exit(3);
		signal(SIGSEGV, SIG_DFL);
		signal(SIGBUS, SIG_DFL);
		p = mmap(NULL, PAGE, PROT_READ, MAP_PRIVATE, fd,
		    (off_t)5 << 32);
		if (p == MAP_FAILED)
			_exit(0);
		_exit(*(volatile char *)p == 0 ? 1 : 2);
	}
	status = wait_status(pid);
	if (!WIFSIGNALED(status) && status != 0) e(2);
	if (close(fd) != 0) e(3);
}

/* File descriptors that are not files, and null buffers. */
static void
test_files(void)
{
	struct statvfs st;
	struct stat sb;
	struct msghdr msg;
	struct iovec iov;
	char buf[8];
	int i, fd, rfd, pfd[2], sfd[2];

	subtest = 6;

	if (pipe(pfd) != 0) e(1);
	if (socketpair(AF_UNIX, SOCK_STREAM, 0, sfd) != 0) e(2);
	(void)fstatvfs(pfd[0], &st);
	(void)fstatvfs(sfd[0], &st);

	if (write(sfd[0], NULL, 100) != -1) e(3);
	if (write(sfd[0], "abc", 3) != 3) e(4);
	if (read(sfd[1], NULL, 3) != -1) e(5);
	if (read(sfd[1], buf, sizeof(buf)) != 3) e(6);
	memset(&msg, 0, sizeof(msg));
	iov.iov_base = buf;
	iov.iov_len = 3;
	msg.msg_iov = &iov;
	msg.msg_iovlen = 1;
	msg.msg_controllen = 64;
	msg.msg_namelen = 64;
	(void)sendmsg(sfd[0], &msg, 0);

	close(pfd[0]);
	close(pfd[1]);
	close(sfd[0]);
	close(sfd[1]);

	/* A failed open must not leave its close-on-exec flag behind. */
	if (open(".", O_RDWR | O_CLOEXEC) != -1) e(7);
	if ((fd = open(".", O_RDONLY)) < 0) e(8);
	if (fcntl(fd, F_GETFD) != 0) e(9);
	if (close(fd) != 0) e(10);
	if (open(".", O_RDWR | O_CLOEXEC) != -1) e(11);
	if (fcntl(0, F_DUPFD, fd) != fd) e(12);
	if (close(fd) != 0) e(13);

	/* Linking a directory into itself made VFS wait for itself. */
	if (mkdir("dir", 0755) != 0) e(14);
	if (link("dir", "dir/x") != -1) e(15);
	if (link("dir", "dir/../dir/x") != -1) e(16);
	if (link(".", "x") != -1) e(17);
	if (rmdir("dir") != 0) e(18);
	if ((fd = open("a", O_CREAT | O_RDWR, 0644)) < 0) e(19);
	if (close(fd) != 0) e(20);
	if (link("a", "b") != 0) e(21);
	if (link("a", "a") != -1 || errno != EEXIST) e(22);
	if (unlink("a") != 0 || unlink("b") != 0) e(23);

	/*
	 * The device number of a pipe is meaningless.  It must not be taken
	 * for the number of a disk block when the pipe is resized or removed.
	 */
	if (mknod("pipe", S_IFIFO | 0600, (dev_t)30000) != 0) e(24);
	if (stat("pipe", &sb) != 0) e(25);
	if (!S_ISFIFO(sb.st_mode)) e(26);
	(void)truncate("pipe", (off_t)100000);
	(void)truncate("pipe", (off_t)0);
	for (i = 0; i < 2; i++) {
		if ((rfd = open("pipe", O_RDONLY | O_NONBLOCK)) < 0) e(27);
		if ((fd = open("pipe", O_WRONLY | O_CREAT | O_TRUNC,
		    0600)) < 0) e(28);
		if (write(fd, "abc", 3) != 3) e(29);
		if (read(rfd, buf, sizeof(buf)) != 3) e(33);
		(void)write(fd, "def", 3);
		(void)ftruncate(fd, (off_t)100000);
		(void)ftruncate(fd, (off_t)0);
		if (close(fd) != 0 || close(rfd) != 0) e(34);
	}
	if (unlink("pipe") != 0) e(30);
	if (mknod("dev", S_IFCHR | 0600, (dev_t)30000) != -1) e(31);
	if (errno != EPERM) e(32);
}

static void
put_file(const char *path)
{
	int fd;

	if ((fd = open(path, O_CREAT | O_TRUNC | O_WRONLY, 0644)) < 0) e(100);
	if (write(fd, "x", 1) != 1) e(101);
	if (close(fd) != 0) e(102);
}

/* Rename a file back and forth between two directories. */
static pid_t
renamer(const char *from, const char *to)
{
	pid_t pid;
	int i;

	if ((pid = fork()) == 0) {
		for (i = 0; i < 1500; i++) {
			(void)rename(from, to);
			(void)rename(to, from);
			(void)link(from, to);
		}
		_exit(0);
	}
	return pid;
}

/* Paths for which VFS has to lock the same object, or several, at once. */
static void
test_paths(void)
{
	char name[32], other[64], other2[64];
	struct stat sb;
	pid_t pid[4];
	int i, fd;

	subtest = 8;

	if (mkdir("d", 0755) != 0) e(1);
	if (mkdir("d/e", 0755) != 0) e(2);

	/* Create files through symbolic links that lead nowhere yet. */
	if (symlink("./new1", "l1") != 0) e(3);
	put_file("l1");
	if (stat("new1", &sb) != 0) e(4);
	if (symlink("new2", "l2") != 0) e(5);
	put_file("l2");
	if (stat("new2", &sb) != 0) e(6);
	if (symlink("d/l3b", "l3") != 0) e(7);
	if (symlink("e/new3", "d/l3b") != 0) e(8);
	put_file("l3");
	if (stat("d/e/new3", &sb) != 0) e(9);
	if (symlink("../d/./e/../new4", "d/l4") != 0) e(10);
	put_file("d/l4");
	if (stat("d/new4", &sb) != 0) e(11);
	put_file("d/l4");

	/* Symbolic links do not count as absent for these. */
	if (symlink("nowhere", "l5") != 0) e(12);
	if (mkdir("l5", 0755) != -1 || errno != EEXIST) e(13);
	if (symlink("x", "l5") != -1 || errno != EEXIST) e(14);
	if (link("new1", "l5") != -1 || errno != EEXIST) e(15);
	if (mkfifo("l5", 0600) != -1 || errno != EEXIST) e(16);
	if (open("l5", O_CREAT | O_EXCL, 0600) != -1 || errno != EEXIST) e(17);
	if (stat("nowhere", &sb) != -1 || errno != ENOENT) e(18);

	/* Loops and long chains. */
	if (symlink("./loop", "loop") != 0) e(19);
	if (open("loop", O_CREAT, 0600) != -1 || errno != ELOOP) e(20);
	if (unlink("loop") != 0) e(21);
	if (symlink("loop2", "loop") != 0) e(22);
	if (symlink("d/../loop", "loop2") != 0) e(23);
	if (open("loop", O_CREAT, 0600) != -1 || errno != ELOOP) e(24);
	if (unlink("loop") != 0 || unlink("loop2") != 0) e(25);
	for (i = 0; i < 5; i++) {
		snprintf(name, sizeof(name), "c%d", i);
		snprintf(other, sizeof(other), "%sc%d", i % 2 ? "./" : "d/../",
		    i + 1);
		if (symlink(other, name) != 0) e(26);
	}
	put_file("c0");
	if (lstat("c5", &sb) != 0 || !S_ISREG(sb.st_mode)) e(27);

	/* The directory itself, also with the sticky bit. */
	for (i = 0; i < 2; i++) {
		if (chmod("d", i ? 01755 : 0755) != 0) e(28);
		if (chmod("d/e", i ? 01755 : 0755) != 0) e(29);
		if (rmdir("d/e/.") != -1) e(30);
		if (rmdir("d/e/..") != -1) e(31);
		if (rmdir("d/.") != -1) e(32);
		if (rmdir(".") != -1 || rmdir("..") != -1) e(33);
		if (unlink("d/.") != -1 || unlink("d/..") != -1) e(34);
		if (rename("d/.", "z") != -1) e(35);
		if (rename("d/..", "z") != -1) e(36);
		if (rename("d", "d/e/z") != -1 || errno != EINVAL) e(37);
		if (rename("d/e", "d/.") != -1) e(38);
		if (rename("new1", "d/e/..") != -1) e(39);
		if (mkdir("d/.", 0755) != -1 || mkdir("..", 0755) != -1) e(40);
		if (open("d/.", O_CREAT | O_WRONLY, 0600) != -1) e(41);
		if (open("d/..", O_CREAT | O_WRONLY, 0600) != -1) e(42);
		if ((fd = open("d/..", O_RDONLY)) < 0) e(43);
		if (close(fd) != 0) e(44);
		if (rename("d/e", "d/f") != 0) e(45);
		if (rename("d/f", "z") != 0) e(46);
		if (rename("z", "d/e") != 0) e(47);
		if (rename("d/new4", "d/new4") != 0) e(48);
		if (rmdir("d") != -1) e(49);
	}
	if (stat("d/e/.", &sb) != 0 || !S_ISDIR(sb.st_mode)) e(50);
	if (stat("z", &sb) != -1) e(51);

	/* Mount points, and names in other file systems. */
	if (rename("new1", "/usr") != -1) e(52);
	if (rename("/usr", "z") != -1) e(53);
	if (rename("new1", "/") != -1 || rename("/", "z") != -1) e(54);
	if (link("new1", "/usr") != -1 || link("/usr", "z") != -1) e(55);
	if (rename("new1", "/usr/..") != -1) e(56);
	if (rmdir("/usr") != -1 || rmdir("/usr/..") != -1) e(57);
	if (unlink("/usr/.") != -1 || mkdir("/usr/..", 0755) != -1) e(58);
	if (open("/usr", O_CREAT | O_WRONLY, 0600) != -1) e(59);
	if (stat("new1", &sb) != 0) e(60);

	/*
	 * Rename and link in opposite directions, within a file system and
	 * between two: usually, /tmp is not on the same one as /usr/tmp.
	 */
	snprintf(other, sizeof(other), "/tmp/t116.%d", (int)getpid());
	snprintf(other2, sizeof(other2), "/usr/tmp/t116.%d", (int)getpid());
	put_file(other);
	put_file(other2);
	snprintf(name, sizeof(name), "%s.b", other);
	pid[0] = renamer(other, other2);
	pid[1] = renamer(other2, other);
	pid[2] = renamer("d/new4", "d/e/new5");
	pid[3] = renamer("d/e/new3", "d/new6");
	for (i = 0; i < 1500; i++) {
		(void)rmdir("d/e/..");
		(void)rmdir("/usr/tmp/..");
		(void)open("/usr/..", O_CREAT | O_WRONLY, 0600);
		(void)mkdir("/usr", 0755);
	}
	for (i = 0; i < 4; i++)
		if (wait_status(pid[i]) != 0) e(61);
	(void)unlink(other);
	(void)unlink(other2);

	if (system("rm -rf d l1 l2 l3 l5 c0 c1 c2 c3 c4 c5 new1 new2") != 0)
		e(62);
	if (stat("d", &sb) != -1) e(63);
}

/* Requests that services may get from the reincarnation server only. */
static void
test_control(void)
{
	endpoint_t ep[] = { PM_PROC_NR, VFS_PROC_NR, RS_PROC_NR, VM_PROC_NR,
	    MIB_PROC_NR, DS_PROC_NR, SCHED_PROC_NR };
	struct stat sb;
	message m;
	unsigned int i;

	subtest = 9;

	for (i = 0; i < __arraycount(ep); i++) {
		memset(&m, 0, sizeof(m));
		m.m_lsys_fi_ctl.subtype = RS_FI_CRASH;
		if (_syscall(ep[i], COMMON_REQ_FI_CTL, &m) != -1) e(1);
	}
	if (getppid() <= 0) e(2);
	if (stat(".", &sb) != 0) e(3);
}

/* Socket pairs, which most protocols do not support. */
static void
test_socketpair(void)
{
	int domain[] = { AF_INET, AF_INET6, AF_ROUTE, AF_LINK };
	int type, fd[2];
	unsigned int i;

	subtest = 7;

	for (i = 0; i < __arraycount(domain); i++)
		for (type = SOCK_STREAM; type <= SOCK_SEQPACKET; type++)
			if (socketpair(domain[i], type, 0, fd) != -1) e(1);

	/* Without a network service, the error is another one. */
	if ((fd[0] = socket(AF_INET, SOCK_STREAM, 0)) >= 0) {
		if (listen(fd[0], 1) != 0) e(2);
		if (close(fd[0]) != 0) e(3);
	} else if (errno != EAFNOSUPPORT) e(4);
}

int
main(int argc, char ** argv)
{
	int i, m;
	pid_t pid;

	start(116);

	m = (argc == 2) ? atoi(argv[1]) : 0x1ff;

	/*
	 * Leave the removal of the test directory to the parent, as the user
	 * that runs the tests may not be allowed to do that.
	 */
	if (chmod(".", 0777) != 0) e(1);
	if ((pid = fork()) == 0) {
		if (geteuid() == 0 && (setgid(12) != 0 || setuid(12) != 0))
			e(2);

		for (i = 0; i < ITERATIONS; i++) {
			if (m & 0x01) test_sizes();
			if (m & 0x02) test_prealloc();
			if (m & 0x04) test_counts();
			if (m & 0x08) test_memory();
			if (m & 0x10) test_ends();
			if (m & 0x20) test_files();
			if (m & 0x40) test_socketpair();
			if (m & 0x80) test_paths();
			if (m & 0x100) test_control();
		}
		_exit(errct > 0);
	}
	if (wait_status(pid) != 0) e(3);

	quit();
	return 0;
}
