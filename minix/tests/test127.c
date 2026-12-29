/* Test for sandbox_enter(2) - by the HyprMinix project.
 *
 * There is no way out of a sandbox, so each part runs in a child process.
 */

#include <sys/types.h>
#include <sys/ioctl.h>
#include <sys/ipc.h>
#include <sys/mman.h>
#include <sys/param.h>
#include <sys/ptrace.h>
#include <sys/resource.h>
#include <sys/shm.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/sysctl.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <netinet/in.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <lib.h>
#include <minix/com.h>
#include <minix/ipc.h>
#include <minix/sandbox.h>

int max_error = 5;
#include "common.h"

static char top[PATH_MAX];		/* the test directory */
static char buf[PATH_MAX], buf2[PATH_MAX];

#define FAILS(call, err)						\
	do {								\
		errno = 0;						\
		if ((call) != -1) e(__LINE__);				\
		else if (errno != (err)) {				\
			fprintf(stderr, "line %d: errno %d\n", __LINE__, \
			    errno);					\
			e(__LINE__);					\
		}							\
	} while (0)
#define WORKS(call)							\
	do {								\
		if ((call) == -1) {					\
			fprintf(stderr, "line %d: errno %d\n", __LINE__, \
			    errno);					\
			e(__LINE__);					\
		}							\
	} while (0)

/* An absolute path in the test directory. */
static char *
p(const char * name)
{
	snprintf(buf, sizeof(buf), "%s/%s", top, name);
	return buf;
}

static char *
q(const char * name)
{
	snprintf(buf2, sizeof(buf2), "%s/%s", top, name);
	return buf2;
}

static void
make_file(const char * name, const char * text)
{
	int fd;

	if ((fd = open(name, O_WRONLY | O_CREAT | O_TRUNC, 0644)) < 0) e(1);
	if (write(fd, text, strlen(text)) != (ssize_t)strlen(text)) e(2);
	if (close(fd) != 0) e(3);
}

/* Open for reading, and see whether it is the right file. */
static int
is_file(const char * name, const char * text)
{
	char b[64];
	ssize_t n;
	int fd;

	if ((fd = open(name, O_RDONLY)) < 0) return -1;
	n = read(fd, b, sizeof(b));
	(void)close(fd);
	return n == (ssize_t)strlen(text) && !memcmp(b, text, n);
}

static void
enter(const char * r, const char * w, const char * c, const char * f,
	int flags)
{
	struct sandbox_rule rules[4];
	char path[4][PATH_MAX];
	const char *names[4];
	const int access[4] = { SANDBOX_READ, SANDBOX_READ | SANDBOX_WRITE,
	    SANDBOX_CREATE, SANDBOX_READ };
	int i, n = 0;

	names[0] = r;
	names[1] = w;
	names[2] = c;
	names[3] = f;
	for (i = 0; i < 4; i++) {
		if (names[i] == NULL) continue;
		snprintf(path[n], sizeof(path[n]), "%s/%s", top, names[i]);
		rules[n].path = path[n];
		rules[n].access = access[i];
		n++;
	}
	if (sandbox_enter(rules, n, flags) != 0) {
		e(10);
		exit(1);
	}
}

/* Run a part in a child process; return its status. */
static int
run_status(void (* func)(void))
{
	pid_t pid;
	int status;

	fflush(stdout);
	fflush(stderr);
	if ((pid = fork()) < 0) e(20);
	if (pid == 0) {
		errct = 0;
		func();
		_exit(errct > 0);
	}
	if (waitpid(pid, &status, 0) != pid) e(21);
	return status;
}

static void
run(void (* func)(void))
{
	if (run_status(func) != 0) e(22);
}

/* Files: what is allowed, and what is not. */
static void
part_a(void)
{
	struct stat st, st2;
	struct statvfs sv;
	char b[PATH_MAX];
	int fd;

	subtest = 1;
	enter("r", "w", "c", "x/file", 0);

	/* The directory for reading. */
	if (is_file(p("r/a"), "ra") != 1) e(1);
	if (is_file(p("r/sub/b"), "rb") != 1) e(2);
	if (is_file(p("r//./sub/../a"), "ra") != 1) e(3);
	if (is_file(p("w/../r/a"), "ra") != 1) e(4);
	WORKS(stat(p("r"), &st));
	WORKS(stat(p("r/"), &st));
	WORKS(access(p("r/a"), R_OK));
	WORKS(statvfs(p("r"), &sv));
	FAILS(open(p("r/none"), O_RDONLY), ENOENT);
	FAILS(open(p("r/a"), O_WRONLY), EACCES);
	FAILS(open(p("r/a"), O_RDWR), EACCES);
	FAILS(open(p("r/a"), O_RDONLY | O_TRUNC), EACCES);
	FAILS(open(p("r/a"), O_RDONLY | O_CREAT, 0644), EACCES);
	FAILS(open(p("r/new"), O_WRONLY | O_CREAT, 0644), EACCES);
	FAILS(open(p("r/new"), O_WRONLY | O_CREAT | O_EXCL, 0644), EACCES);
	FAILS(truncate(p("r/a"), 0), EACCES);
	FAILS(unlink(p("r/a")), EACCES);
	FAILS(mkdir(p("r/new"), 0755), EACCES);
	FAILS(rmdir(p("r/empty")), EACCES);
	FAILS(chmod(p("r/a"), 0600), EACCES);
	FAILS(utimes(p("r/a"), NULL), EACCES);
	FAILS(symlink("a", p("r/new")), EACCES);
	FAILS(rename(p("r/a"), q("w/a2")), EACCES);
	FAILS(rename(p("w/a"), q("r/a")), EACCES);
	FAILS(link(p("r/a"), q("w/a2")), EACCES);
	WORKS(fd = open(p("r/a"), O_RDONLY));
	FAILS(fchmod(fd, 0600), EPERM);
	FAILS(futimes(fd, NULL), EPERM);
	FAILS(ftruncate(fd, 0), EBADF);
	WORKS(close(fd));

	/* The rest of the system. */
	FAILS(open(p("x/secret"), O_RDONLY), ENOENT);
	FAILS(open(p("r/../x/secret"), O_RDONLY), ENOENT);
	FAILS(open(p("r/sub/../../x/secret"), O_RDONLY), ENOENT);
	FAILS(open(p("rr"), O_RDONLY), ENOENT);	/* not in "r" */
	FAILS(stat(p("rr"), &st), ENOENT);
	FAILS(stat(p("x/secret"), &st), ENOENT);
	FAILS(access(p("x/secret"), F_OK), ENOENT);
	FAILS(open("/etc/passwd", O_RDONLY), ENOENT);
	FAILS(open("/", O_RDONLY), ENOENT);
	FAILS(open(top, O_RDONLY), ENOENT);
	FAILS(open("/dev/tty", O_RDWR), ENOENT);
	FAILS(open("/../../etc/passwd", O_RDONLY), ENOENT);

	/* The directories above may be looked at, but not opened. */
	WORKS(stat("/", &st));
	WORKS(stat(top, &st));
	WORKS(lstat(p("x"), &st));
	if (realpath(p("r/sub"), b) == NULL) e(5);

	/* One file. */
	if (is_file(p("x/file"), "xf") != 1) e(6);
	FAILS(open(p("x"), O_RDONLY), ENOENT);

	/* Symbolic links. */
	if (is_file(p("r/ln_abs_ok"), "wa") != 1) e(7);
	if (is_file(p("r/ln_rel_ok"), "rb") != 1) e(8);
	FAILS(open(p("r/ln_abs"), O_RDONLY), ENOENT);
	FAILS(open(p("r/ln_rel"), O_RDONLY), ENOENT);
	FAILS(open(p("r/ln_dir/secret"), O_RDONLY), ENOENT);
	FAILS(open(p("r/ln_root/etc/passwd"), O_RDONLY), ENOENT);
	FAILS(stat(p("r/ln_abs"), &st), ENOENT);
	FAILS(truncate(p("w/ln_r"), 0), EACCES);
	FAILS(open(p("w/ln_r"), O_WRONLY), EACCES);
	FAILS(open(p("w/ln_r"), O_WRONLY | O_CREAT, 0644), EACCES);
	FAILS(open(p("w/ln_new"), O_WRONLY | O_CREAT, 0644), ENOENT);
	if (readlink(p("r/ln_abs"), b, sizeof(b)) <= 0) e(9);

	/* New symbolic links do not help. */
	WORKS(symlink(q("x/secret"), p("w/mine1")));
	FAILS(open(p("w/mine1"), O_RDONLY), ENOENT);
	WORKS(symlink("../x/secret", p("w/mine2")));
	FAILS(open(p("w/mine2"), O_RDONLY), ENOENT);
	WORKS(symlink("..", p("w/mine3")));
	FAILS(open(p("w/mine3/x/secret"), O_RDONLY), ENOENT);
	FAILS(open(p("w/mine3/x/new"), O_WRONLY | O_CREAT, 0644), ENOENT);
	FAILS(unlink(p("w/mine3/x/secret")), ENOENT);
	FAILS(mkdir(p("w/mine3/x/new"), 0755), ENOENT);
	WORKS(symlink("/", p("w/mine4")));
	FAILS(open(p("w/mine4/etc/passwd"), O_RDONLY), ENOENT);
	FAILS(link(p("x/secret"), q("w/mine5")), ENOENT);
	FAILS(rename(p("x/secret"), q("w/mine5")), ENOENT);
	FAILS(rename(p("w/mine1"), q("x/mine5")), ENOENT);

	/* The directory for writing. */
	WORKS(fd = open(p("w/new"), O_RDWR | O_CREAT, 0644));
	if (write(fd, "new", 3) != 3) e(11);
	WORKS(fchmod(fd, 0600));
	WORKS(ftruncate(fd, 1));
	WORKS(close(fd));
	if (is_file(p("w/new"), "n") != 1) e(12);
	WORKS(rename(p("w/new"), q("w/new2")));
	WORKS(truncate(p("w/new2"), 0));
	WORKS(chmod(p("w/new2"), 0640));
	WORKS(utimes(p("w/new2"), NULL));
	WORKS(link(p("w/new2"), q("w/new3")));
	WORKS(unlink(p("w/new2")));
	WORKS(mkdir(p("w/dir"), 0755));
	WORKS(close(open(p("w/dir/f"), O_WRONLY | O_CREAT | O_EXCL, 0600)));
	WORKS(unlink(p("w/dir/f")));
	WORKS(rmdir(p("w/dir")));
	if (unlink(p("w")) != -1) e(14);
	if (rmdir(p("w")) != -1) e(15);
	if (rename(p("w"), q("w/w")) != -1) e(16);
	FAILS(rmdir(p("w/..")), ENOENT);
	FAILS(chown(p("w/new3"), -1, -1), EPERM);
	FAILS(mknod(p("w/node"), S_IFIFO | 0600, 0), EPERM);

	/* The directory for new files. */
	WORKS(fd = open(p("c/new"), O_RDWR | O_CREAT | O_EXCL, 0600));
	WORKS(ftruncate(fd, 4096));
	WORKS(close(fd));
	FAILS(open(p("c/new"), O_RDONLY), EACCES);
	FAILS(open(p("c/new"), O_RDWR | O_CREAT, 0600), EACCES);
	FAILS(open(p("c/new"), O_RDWR | O_CREAT | O_EXCL, 0600), EEXIST);
	FAILS(open(p("c/ln"), O_RDWR | O_CREAT | O_EXCL, 0600), EEXIST);
	FAILS(open(p("c/a"), O_RDONLY), EACCES);
	FAILS(open(p("c"), O_RDONLY), EACCES);
	FAILS(rename(p("c/new"), q("w/new")), EACCES);
	WORKS(unlink(p("c/new")));

	/* Relative paths, and directory file descriptors. */
	FAILS(open("r/a", O_RDONLY), EACCES);
	FAILS(open(".", O_RDONLY), EACCES);
	FAILS(chdir(p("r")), EPERM);
	FAILS(chroot(p("w")), EPERM);
	WORKS(fd = open(p("r/sub"), O_RDONLY | O_DIRECTORY));
	FAILS(fchdir(fd), EPERM);
	WORKS(fstatat(fd, "b", &st, 0));
	WORKS(stat(p("r/sub"), &st));
	WORKS(fstatat(fd, "../../..", &st2, 0));	/* stays there */
	if (st.st_ino != st2.st_ino || st.st_dev != st2.st_dev) e(13);
	FAILS(openat(fd, "../../x/secret", O_RDONLY), ENOENT);
	FAILS(openat(fd, "new", O_WRONLY | O_CREAT | O_EXCL, 0600), EACCES);
	FAILS(unlinkat(fd, "b", 0), EACCES);
	FAILS(openat(fd, "/etc/passwd", O_RDONLY), ENOENT);
	WORKS(close(fd));
}

/* Other calls. */
static pid_t victim;
static int sock_in, sock_dgram, master, slave, passed;

static void *
do_nothing(void * arg)
{
	return arg;
}

static void
common_calls(void)
{
	static char *argv[] = { NULL };
	struct sockaddr_un sun;
	struct timeval tv;
	struct rlimit rl;
	struct winsize ws;
	message m;
	pthread_t t;
	char c = 'x', *ptr;
	int fds[2], status;

	/* Processes. */
	FAILS(fork(), EPERM);
	FAILS(execve("/bin/sh", argv, argv), EPERM);
	FAILS(kill(victim, SIGKILL), EPERM);
	FAILS(kill(victim, 0), EPERM);
	FAILS(kill(0, 0), EPERM);
	FAILS(kill(-1, 0), EPERM);
	FAILS(kill(getppid(), 0), EPERM);
	FAILS(ptrace(T_ATTACH, victim, 0, 0), EPERM);
	FAILS(ptrace(T_OK, 0, 0, 0), EPERM);
	FAILS(setuid(getuid()), EPERM);
	FAILS(setgid(getgid()), EPERM);
	FAILS(setsid(), EPERM);
	FAILS(setpriority(PRIO_PROCESS, 0, 5), EPERM);
	WORKS(kill(getpid(), 0));

	/* Services other than PM, VFS and VM: RS, SysV IPC, DS. */
	memset(&m, 0, sizeof(m));
	m.m_type = 0x7ff;
	if (ipc_sendrec(RS_PROC_NR, &m) != -ECALLDENIED) e(1);
	if (ipc_sendrec(DS_PROC_NR, &m) != -ECALLDENIED) e(2);
	if (ipc_sendrec(SYSTEM, &m) != -ECALLDENIED) e(3);
	if (shmget(IPC_PRIVATE, 4096, IPC_CREAT | 0600) != -1) e(4);

	/* Files and sockets that are open already. */
	memset(&sun, 0, sizeof(sun));
	sun.sun_family = AF_UNIX;
	strcpy(sun.sun_path, "sock");
	if (connect(sock_dgram, (struct sockaddr *)&sun, sizeof(sun)) != -1)
		e(16);
	if (sendto(sock_dgram, &c, 1, 0, (struct sockaddr *)&sun,
	    sizeof(sun)) != -1) e(5);
	snprintf(sun.sun_path, sizeof(sun.sun_path), "%s", p("r/sock"));
	if (sendto(sock_dgram, &c, 1, 0, (struct sockaddr *)&sun,
	    sizeof(sun)) != -1) e(6);
	if (write(sock_in, &c, 1) != 1) e(7);
	if (read(passed, &c, 1) != 1 || c != 's') e(8);

	/* A terminal. */
	WORKS(ioctl(slave, TIOCGWINSZ, &ws));
	FAILS(ioctl(slave, TIOCSWINSZ, &ws), EPERM);
	FAILS(ioctl(slave, TIOCSTI, &c), EPERM);
	FAILS(ioctl(slave, TIOCSCTTY, 0), EPERM);
	if (!isatty(slave)) e(9);

	/* What a program needs for itself. */
	WORKS(pipe(fds));
	if (write(fds[1], &c, 1) != 1) e(10);
	if (read(fds[0], &c, 1) != 1) e(11);
	WORKS(close(fds[0]));
	WORKS(close(fds[1]));
	WORKS(socketpair(AF_UNIX, SOCK_STREAM, 0, fds));
	WORKS(close(fds[0]));
	WORKS(close(fds[1]));
	WORKS(gettimeofday(&tv, NULL));
	WORKS(getrlimit(RLIMIT_NOFILE, &rl));
	ptr = mmap(NULL, 65536, PROT_READ | PROT_WRITE,
	    MAP_ANON | MAP_PRIVATE, -1, 0);
	if (ptr == MAP_FAILED) e(12);
	ptr[5] = 1;
	WORKS(mprotect(ptr, 65536, PROT_READ));
	WORKS(munmap(ptr, 65536));
	if ((ptr = malloc(1 << 20)) == NULL) e(13);
	free(ptr);
	if (pthread_create(&t, NULL, do_nothing, NULL) != 0) e(14);
	if (pthread_join(t, NULL) != 0) e(15);
	FAILS(waitpid(-1, &status, WNOHANG), ECHILD);
}

static int
get_ncpu(void)
{
	size_t len;
	int n;

	len = sizeof(n);
	return sysctlbyname("hw.ncpu", &n, &len, NULL, 0) == 0 ? n : -1;
}

static void
part_b(void)
{
	subtest = 2;
	enter("r", NULL, NULL, NULL, 0);
	common_calls();
	FAILS(socket(AF_INET, SOCK_STREAM, 0), EPERM);
	FAILS(socket(AF_UNIX, SOCK_STREAM, 0), EPERM);
	if (get_ncpu() != -1) e(20);

	/* Once is enough. */
	FAILS(sandbox_enter(NULL, 0, 0), EPERM);
	FAILS(sandbox_enter(NULL, 0, SANDBOX_INET), EPERM);
}

static void
part_c(void)
{
	struct sockaddr_un sun;
	struct sockaddr_in sin;
	int s;

	subtest = 3;
	enter("r", "w", NULL, NULL, SANDBOX_INET | SANDBOX_SYSCTL);
	common_calls();
	if (get_ncpu() < 1) e(20);

	WORKS(s = socket(AF_INET, SOCK_DGRAM, 0));
	memset(&sin, 0, sizeof(sin));
	sin.sin_family = AF_INET;
	sin.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
	WORKS(bind(s, (struct sockaddr *)&sin, sizeof(sin)));
	WORKS(close(s));

	/* Local sockets are files, which no rule is for. */
	WORKS(s = socket(AF_UNIX, SOCK_STREAM, 0));
	memset(&sun, 0, sizeof(sun));
	sun.sun_family = AF_UNIX;
	snprintf(sun.sun_path, sizeof(sun.sun_path), "%s", p("w/sock"));
	if (connect(s, (struct sockaddr *)&sun, sizeof(sun)) != -1) e(21);
	snprintf(sun.sun_path, sizeof(sun.sun_path), "%s", p("w/sock2"));
	if (bind(s, (struct sockaddr *)&sun, sizeof(sun)) != -1) e(22);
	WORKS(close(s));
}

/* All threads are in the sandbox. */
static pthread_barrier_t bar1, bar2;

static void *
try_thread(void * arg)
{
	if (arg != NULL) {
		pthread_barrier_wait(&bar1);
		pthread_barrier_wait(&bar2);
	}
	FAILS(open(p("x/secret"), O_RDONLY), ENOENT);
	FAILS(fork(), EPERM);
	FAILS(kill(victim, 0), EPERM);
	WORKS(kill(getpid(), 0));
	if (get_ncpu() != -1) e(1);
	return NULL;
}

static void
part_d(void)
{
	pthread_t t1, t2;

	subtest = 4;
	if (pthread_barrier_init(&bar1, NULL, 2) != 0) e(1);
	if (pthread_barrier_init(&bar2, NULL, 2) != 0) e(2);
	if (pthread_create(&t1, NULL, try_thread, &t1) != 0) e(3);
	pthread_barrier_wait(&bar1);
	enter("r", NULL, NULL, NULL, 0);
	pthread_barrier_wait(&bar2);
	if (pthread_join(t1, NULL) != 0) e(4);
	if (pthread_create(&t2, NULL, try_thread, NULL) != 0) e(5);
	if (pthread_join(t2, NULL) != 0) e(6);
}

/* A thread enters the sandbox for the whole process. */
static void *
enter_thread(void * arg)
{
	enter("r", NULL, NULL, NULL, 0);
	return arg;
}

static void
part_e(void)
{
	pthread_t t;

	subtest = 5;
	if (pthread_create(&t, NULL, enter_thread, NULL) != 0) e(1);
	if (pthread_join(t, NULL) != 0) e(2);
	(void)try_thread(NULL);
}

/* Bad arguments leave the process as it was. */
static void
part_f(void)
{
	struct sandbox_rule rules[SANDBOX_MAX_RULES + 1];
	size_t i;

	subtest = 6;
	rules[0].path = "r";
	rules[0].access = SANDBOX_READ;
	FAILS(sandbox_enter(rules, 1, 0), EINVAL);
	rules[0].path = "";
	FAILS(sandbox_enter(rules, 1, 0), EINVAL);
	rules[0].path = p("none");
	FAILS(sandbox_enter(rules, 1, 0), ENOENT);
	rules[0].path = p("r");
	rules[0].access = 0;
	FAILS(sandbox_enter(rules, 1, 0), EINVAL);
	rules[0].access = SANDBOX_OPTIONAL;
	FAILS(sandbox_enter(rules, 1, 0), EINVAL);
	rules[0].access = 0x100 | SANDBOX_READ;
	FAILS(sandbox_enter(rules, 1, 0), EINVAL);
	rules[0].access = SANDBOX_READ;
	FAILS(sandbox_enter(rules, 1, 0x100), EINVAL);
	FAILS(sandbox_enter(rules, SANDBOX_MAX_RULES + 1, 0), EINVAL);
	if (is_file(p("x/secret"), "secret") != 1) e(1);
	WORKS(kill(victim, 0));

	/* The most rules; optional ones; the longest path counts; a file
	 * that does not exist yet.
	 */
	for (i = 0; i < SANDBOX_MAX_RULES; i++) {
		rules[i].path = "/none/at/all";
		rules[i].access = SANDBOX_READ | SANDBOX_OPTIONAL;
	}
	rules[10].path = top;
	rules[20].path = strdup(p("w"));
	rules[20].access = SANDBOX_READ | SANDBOX_WRITE;
	rules[SANDBOX_MAX_RULES - 1].path = strdup(p("x/newfile"));
	rules[SANDBOX_MAX_RULES - 1].access = SANDBOX_WRITE;
	WORKS(sandbox_enter(rules, SANDBOX_MAX_RULES, 0));
	if (is_file(p("r/a"), "ra") != 1) e(2);
	if (is_file(p("x/secret"), "secret") != 1) e(3);
	FAILS(open(p("r/a"), O_WRONLY), EACCES);
	WORKS(close(open(p("w/a"), O_WRONLY)));
	WORKS(close(open(p("x/newfile"), O_WRONLY | O_CREAT, 0600)));
	WORKS(unlink(p("x/newfile")));
	FAILS(open("/etc/passwd", O_RDONLY), ENOENT);
}

/* All of the file system, for reading only; and no rules at all. */
static void
part_g(void)
{
	struct sandbox_rule rule;
	struct stat st;

	subtest = 7;
	rule.path = "/";
	rule.access = SANDBOX_READ;
	WORKS(sandbox_enter(&rule, 1, 0));
	WORKS(close(open("/etc/passwd", O_RDONLY)));
	WORKS(close(open("/", O_RDONLY)));
	WORKS(stat("/usr/bin/../lib", &st));
	if (is_file(p("r/ln_rel"), "secret") != 1) e(1);
	FAILS(open(p("w/a"), O_WRONLY), EACCES);
	FAILS(unlink(p("w/a")), EACCES);
}

static void
part_h(void)
{
	struct stat st;

	subtest = 8;
	WORKS(sandbox_enter(NULL, 0, 0));
	FAILS(open("/etc/passwd", O_RDONLY), ENOENT);
	FAILS(stat("/", &st), ENOENT);
	FAILS(open(p("w/a"), O_RDONLY), ENOENT);
}

/* Signals end the process as usual, but leave no core file. */
static void
part_i(void)
{
	subtest = 9;
	enter("r", "w", NULL, NULL, 0);
	abort();
}

static void
test_files(void)
{
	int status;

	subtest = 0;
	if (getcwd(top, sizeof(top)) == NULL) e(1);
	if (mkdir("r", 0755) != 0) e(2);
	if (mkdir("r/sub", 0755) != 0) e(3);
	if (mkdir("r/empty", 0755) != 0) e(4);
	if (mkdir("rr", 0755) != 0) e(5);
	if (mkdir("w", 0755) != 0) e(6);
	if (mkdir("c", 0755) != 0) e(7);
	if (mkdir("x", 0755) != 0) e(8);
	make_file("r/a", "ra");
	make_file("r/sub/b", "rb");
	make_file("w/a", "wa");
	make_file("c/a", "ca");
	make_file("x/file", "xf");
	make_file("x/secret", "secret");
	if (symlink(p("w/a"), "r/ln_abs_ok") != 0) e(9);
	if (symlink("sub/b", "r/ln_rel_ok") != 0) e(10);
	if (symlink(p("x/secret"), "r/ln_abs") != 0) e(11);
	if (symlink("../x/secret", "r/ln_rel") != 0) e(12);
	if (symlink("../x", "r/ln_dir") != 0) e(13);
	if (symlink("/", "r/ln_root") != 0) e(14);
	if (symlink(p("r/a"), "w/ln_r") != 0) e(15);
	if (symlink(p("x/new"), "w/ln_new") != 0) e(16);
	if (symlink(p("x/new"), "c/ln") != 0) e(17);

	run(part_a);

	subtest = 1;
	if (is_file("r/a", "ra") != 1) e(30);
	if (is_file("x/secret", "secret") != 1) e(31);
	if (access("x/new", F_OK) == 0) e(32);

	/* The directories are free again. */
	if (system("rm -rf w c && mkdir w c") != 0) e(33);
	make_file("w/a", "wa");

	run(part_f);
	run(part_g);
	run(part_h);

	status = run_status(part_i);
	subtest = 9;
	if (!WIFSIGNALED(status) || WTERMSIG(status) != SIGABRT) e(1);
	if (system("ls | grep core") == 0) e(2);
}

static void
test_calls(void)
{
	struct sockaddr_un sun;
	int fds[2], s1, s2;

	subtest = 0;
	if ((victim = fork()) == 0) {
		for (;;) pause();
	}
	if (victim < 0) e(1);

	/* A listening socket, a bound one, a connected pair, a terminal and
	 * a file that no rule is for.
	 */
	memset(&sun, 0, sizeof(sun));
	sun.sun_family = AF_UNIX;
	strcpy(sun.sun_path, "w/sock");
	if ((s1 = socket(AF_UNIX, SOCK_STREAM, 0)) < 0) e(2);
	if (bind(s1, (struct sockaddr *)&sun, sizeof(sun)) != 0) e(3);
	if (listen(s1, 5) != 0) e(4);
	strcpy(sun.sun_path, "r/sock");
	if ((s2 = socket(AF_UNIX, SOCK_DGRAM, 0)) < 0) e(5);
	if (bind(s2, (struct sockaddr *)&sun, sizeof(sun)) != 0) e(6);
	if ((sock_dgram = socket(AF_UNIX, SOCK_DGRAM, 0)) < 0) e(7);
	if (socketpair(AF_UNIX, SOCK_STREAM, 0, fds) != 0) e(8);
	sock_in = fds[0];
	if ((master = posix_openpt(O_RDWR | O_NOCTTY)) < 0) e(9);
	if (grantpt(master) != 0) e(10);
	if (unlockpt(master) != 0) e(11);
	if ((slave = open(ptsname(master), O_RDWR | O_NOCTTY)) < 0) e(12);
	if ((passed = open("x/secret", O_RDONLY)) < 0) e(13);

	run(part_b);
	if (lseek(passed, 0, SEEK_SET) != 0) e(14);
	run(part_c);
	run(part_d);
	run(part_e);

	if (kill(victim, 0) != 0) e(15);
	if (kill(victim, SIGKILL) != 0) e(16);
	if (waitpid(victim, NULL, 0) != victim) e(17);
	close(s1);
	close(s2);
	close(sock_dgram);
	close(fds[0]);
	close(fds[1]);
	close(slave);
	close(master);
	close(passed);
}

int
main(int argc, char ** argv)
{
	int i;

	start(127);
	(void)argc;
	(void)argv;

	test_files();
	test_calls();

	/* No references are lost, in either direction. */
	for (i = 0; i < 300; i++)
		run(part_h);

	quit();
	return 0;
}
