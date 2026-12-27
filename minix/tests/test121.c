/* Tests for fcntl(2) file locks between processes - by the HyprMinix project.
 *
 * Unlocking a region used to remove the locks of other processes on it as
 * well, changing the type of a lock added a second one instead, and the whole
 * system had eight locks.
 */

#include <sys/types.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

int max_error = 5;
#include "common.h"

#define FILE1	"file1"
#define FILE2	"file2"
#define NBYTES	64		/* bytes in the random test */
#define NPROCS	3		/* processes in the random test */
#define MODE(t)	((t) == F_WRLCK ? 2 : (t) == F_RDLCK ? 1 : 0)	/* in the model */

static int
lk(int fd, int cmd, int type, off_t start, off_t len)
{
	struct flock fl;

	memset(&fl, 0, sizeof(fl));
	fl.l_type = type;
	fl.l_whence = SEEK_SET;
	fl.l_start = start;
	fl.l_len = len;
	return fcntl(fd, cmd, &fl);
}

/*
 * A process that sets locks, and tells what it sees, on request.
 */
struct req {
	int cmd;		/* fcntl command, 0 = close a second fd */
	int type;
	off_t start;
	off_t len;
};
struct rep {
	int r;
	int err;
	struct flock fl;
};
struct peer {
	pid_t pid;
	int to, from;
};

static void
peer_main(int in, int out)
{
	struct req q;
	struct rep p;
	int fd, fd2;

	if ((fd = open(FILE1, O_RDWR)) < 0) exit(1);
	while (read(in, &q, sizeof(q)) == sizeof(q)) {
		memset(&p, 0, sizeof(p));
		if (q.cmd == 0) {
			fd2 = open(FILE1, O_RDONLY);
			p.r = close(fd2);
		} else {
			p.fl.l_type = q.type;
			p.fl.l_whence = SEEK_SET;
			p.fl.l_start = q.start;
			p.fl.l_len = q.len;
			p.r = fcntl(fd, q.cmd, &p.fl);
			p.err = errno;
		}
		if (write(out, &p, sizeof(p)) != sizeof(p)) exit(1);
	}
	exit(0);
}

static void
peer_start(struct peer *p)
{
	int a[2], b[2];

	if (pipe(a) != 0 || pipe(b) != 0) e(1);
	fcntl(a[1], F_SETFD, FD_CLOEXEC);
	if ((p->pid = fork()) < 0) e(2);
	if (p->pid == 0) {
		close(a[1]);
		close(b[0]);
		peer_main(a[0], b[1]);
	}
	close(a[0]);
	close(b[1]);
	p->to = a[1];
	p->from = b[0];
}

static void
peer_stop(struct peer *p)
{
	/* Later peers have a copy of this pipe, so closing it is not enough. */
	close(p->to);
	close(p->from);
	kill(p->pid, SIGKILL);
	if (waitpid(p->pid, NULL, 0) != p->pid) e(1);
}

static void
ask(struct peer *p, int cmd, int type, off_t start, off_t len)
{
	struct req q;

	memset(&q, 0, sizeof(q));
	q.cmd = cmd;
	q.type = type;
	q.start = start;
	q.len = len;
	if (write(p->to, &q, sizeof(q)) != sizeof(q)) e(1);
}

static struct rep
answer(struct peer *p)
{
	struct rep r;

	memset(&r, 0, sizeof(r));
	if (read(p->from, &r, sizeof(r)) != sizeof(r)) e(1);
	return r;
}

static int
plk(struct peer *p, int cmd, int type, off_t start, off_t len)
{
	struct rep r;

	ask(p, cmd, type, start, len);
	r = answer(p);
	errno = r.err;
	return r.r;
}

static void
makefile(const char *name)
{
	int fd;

	if ((fd = open(name, O_RDWR | O_CREAT | O_TRUNC, 0600)) < 0) e(1);
	if (write(fd, "0123456789", 10) != 10) e(2);
	close(fd);
}

/*
 * The locks of other processes stay when a process unlocks a region.
 */
static void
sub_a(void)
{
	struct peer a, b;

	subtest = 1;
	makefile(FILE1);
	peer_start(&a);
	peer_start(&b);

	if (plk(&a, F_SETLK, F_WRLCK, 0, 10) != 0) e(1);
	if (plk(&b, F_SETLK, F_UNLCK, 0, 0) != 0) e(2);
	if (plk(&b, F_SETLK, F_WRLCK, 0, 10) != -1 || errno != EAGAIN) e(3);
	if (plk(&b, F_SETLK, F_RDLCK, 5, 1) != -1 || errno != EAGAIN) e(4);
	if (plk(&a, F_SETLK, F_UNLCK, 0, 0) != 0) e(5);

	/* Two readers; one of them stops. */
	if (plk(&a, F_SETLK, F_RDLCK, 0, 10) != 0) e(6);
	if (plk(&b, F_SETLK, F_RDLCK, 0, 10) != 0) e(7);
	if (plk(&b, F_SETLK, F_UNLCK, 0, 10) != 0) e(8);
	if (plk(&b, F_SETLK, F_WRLCK, 0, 10) != -1 || errno != EAGAIN) e(9);

	/* Closing any descriptor for the file releases one's own locks. */
	ask(&b, 0, 0, 0, 0);
	if (answer(&b).r != 0) e(10);
	if (plk(&b, F_SETLK, F_WRLCK, 0, 10) != -1 || errno != EAGAIN) e(11);
	ask(&a, 0, 0, 0, 0);
	if (answer(&a).r != 0) e(12);
	if (plk(&b, F_SETLK, F_WRLCK, 0, 10) != 0) e(13);

	/* So does the end of the process. */
	peer_stop(&b);
	if (plk(&a, F_SETLK, F_WRLCK, 0, 10) != 0) e(14);
	peer_stop(&a);
}

/*
 * A new lock replaces the process's own ones.
 */
static void
sub_b(void)
{
	struct peer a, b;
	struct rep r;

	subtest = 2;
	peer_start(&a);
	peer_start(&b);

	/* From write to read: others can read now. */
	if (plk(&a, F_SETLK, F_WRLCK, 0, 10) != 0) e(1);
	if (plk(&b, F_SETLK, F_RDLCK, 0, 10) != -1 || errno != EAGAIN) e(2);
	if (plk(&a, F_SETLK, F_RDLCK, 0, 10) != 0) e(3);
	if (plk(&b, F_SETLK, F_RDLCK, 0, 10) != 0) e(4);

	/* From read to write: not while another reads. */
	if (plk(&a, F_SETLK, F_WRLCK, 0, 10) != -1 || errno != EAGAIN) e(5);
	if (plk(&b, F_SETLK, F_UNLCK, 0, 10) != 0) e(6);
	if (plk(&a, F_SETLK, F_WRLCK, 0, 10) != 0) e(7);
	if (plk(&b, F_SETLK, F_RDLCK, 0, 10) != -1 || errno != EAGAIN) e(8);

	/* A read lock in the middle of a write lock; what F_GETLK tells. */
	if (plk(&a, F_SETLK, F_RDLCK, 3, 4) != 0) e(9);
	if (plk(&b, F_SETLK, F_RDLCK, 3, 4) != 0) e(10);
	if (plk(&b, F_SETLK, F_RDLCK, 2, 1) != -1 || errno != EAGAIN) e(11);
	if (plk(&b, F_SETLK, F_RDLCK, 7, 1) != -1 || errno != EAGAIN) e(12);
	ask(&b, F_GETLK, F_WRLCK, 5, 1);
	r = answer(&b);
	if (r.r != 0 || r.fl.l_type != F_RDLCK || r.fl.l_start != 3 ||
	    r.fl.l_len != 4 || r.fl.l_pid != a.pid) e(13);
	ask(&b, F_GETLK, F_RDLCK, 5, 5);
	r = answer(&b);
	if (r.r != 0 || r.fl.l_type != F_WRLCK || r.fl.l_start != 7 ||
	    r.fl.l_len != 3) e(14);

	/* Write again: one lock, as F_GETLK shows. */
	if (plk(&b, F_SETLK, F_UNLCK, 0, 0) != 0) e(15);
	if (plk(&a, F_SETLK, F_WRLCK, 3, 4) != 0) e(16);
	ask(&b, F_GETLK, F_RDLCK, 0, 0);
	r = answer(&b);
	if (r.r != 0 || r.fl.l_type != F_WRLCK || r.fl.l_start != 0 ||
	    r.fl.l_len != 10) e(17);

	/* Unlock the middle. */
	if (plk(&a, F_SETLK, F_UNLCK, 4, 2) != 0) e(18);
	if (plk(&b, F_SETLK, F_WRLCK, 4, 2) != 0) e(19);
	if (plk(&b, F_SETLK, F_WRLCK, 3, 1) != -1) e(20);
	if (plk(&b, F_SETLK, F_WRLCK, 6, 1) != -1) e(21);

	peer_stop(&a);
	peer_stop(&b);
}

/*
 * Regions: to the end of the file, before the start, far away, and wrong.
 */
static void
sub_c(void)
{
	struct peer a;
	struct flock fl;
	int fd;

	subtest = 3;
	peer_start(&a);
	if ((fd = open(FILE1, O_RDWR)) < 0) e(1);

	if (lk(fd, F_SETLK, F_WRLCK, 5, 0) != 0) e(2);
	if (plk(&a, F_SETLK, F_WRLCK, 4, 1) != 0) e(3);
	if (plk(&a, F_SETLK, F_WRLCK, (off_t)1 << 40, 1) != -1) e(4);
	ask(&a, F_GETLK, F_WRLCK, 100, 1);
	fl = answer(&a).fl;
	if (fl.l_type != F_WRLCK || fl.l_start != 5 || fl.l_len != 0) e(5);
	if (lk(fd, F_SETLK, F_UNLCK, 0, 0) != 0) e(6);
	if (plk(&a, F_SETLK, F_UNLCK, 0, 0) != 0) e(7);

	/* A negative length: the bytes before the start. */
	if (lk(fd, F_SETLK, F_WRLCK, 5, -3) != 0) e(8);
	ask(&a, F_GETLK, F_WRLCK, 0, 0);
	fl = answer(&a).fl;
	if (fl.l_type != F_WRLCK || fl.l_start != 2 || fl.l_len != 3) e(9);
	if (lk(fd, F_SETLK, F_WRLCK, 2, -3) != -1 || errno != EINVAL) e(10);
	if (lk(fd, F_SETLK, F_WRLCK, -1, 3) != -1 || errno != EINVAL) e(11);

	/* From the end of the file (10 bytes) and from the position. */
	if (lk(fd, F_SETLK, F_UNLCK, 0, 0) != 0) e(12);
	memset(&fl, 0, sizeof(fl));
	fl.l_type = F_WRLCK;
	fl.l_whence = SEEK_END;
	fl.l_start = -2;
	fl.l_len = 1;
	if (fcntl(fd, F_SETLK, &fl) != 0) e(13);
	if (lseek(fd, 4, SEEK_SET) != 4) e(14);
	fl.l_whence = SEEK_CUR;
	fl.l_start = 1;
	if (fcntl(fd, F_SETLK, &fl) != 0) e(15);
	if (plk(&a, F_SETLK, F_WRLCK, 8, 1) != -1) e(16);
	if (plk(&a, F_SETLK, F_WRLCK, 5, 1) != -1) e(17);
	if (plk(&a, F_SETLK, F_WRLCK, 6, 2) != 0) e(18);

	close(fd);
	peer_stop(&a);
}

/*
 * A process that waits for a lock gets it when the last conflict goes, also
 * when that is a write lock that becomes a read lock.
 */
static void
sub_d(void)
{
	struct peer a, b, c;

	subtest = 4;
	peer_start(&a);
	peer_start(&b);
	peer_start(&c);

	if (plk(&a, F_SETLK, F_RDLCK, 0, 10) != 0) e(1);
	if (plk(&b, F_SETLK, F_RDLCK, 0, 10) != 0) e(2);
	ask(&c, F_SETLKW, F_WRLCK, 0, 10);
	usleep(100000);
	if (plk(&a, F_SETLK, F_UNLCK, 0, 10) != 0) e(3);
	usleep(100000);
	/* It must still wait, for b. */
	if (plk(&a, F_SETLK, F_RDLCK, 0, 10) != 0) e(4);
	if (plk(&a, F_SETLK, F_UNLCK, 0, 10) != 0) e(5);
	if (plk(&b, F_SETLK, F_UNLCK, 0, 10) != 0) e(6);
	if (answer(&c).r != 0) e(7);
	if (plk(&a, F_SETLK, F_RDLCK, 0, 10) != -1) e(8);

	ask(&a, F_SETLKW, F_RDLCK, 0, 10);
	usleep(100000);
	if (plk(&c, F_SETLK, F_RDLCK, 0, 10) != 0) e(9);
	if (answer(&a).r != 0) e(10);

	peer_stop(&a);
	peer_stop(&b);
	peer_stop(&c);
}

/*
 * Many locks; the table is full at some point, and nothing changes then.
 */
static void
sub_e(void)
{
	struct peer a;
	int i, n, fd;

	subtest = 5;
	peer_start(&a);
	makefile(FILE2);
	if ((fd = open(FILE1, O_RDWR)) < 0) e(1);

	for (n = 0; n < 3000; n++)
		if (lk(fd, F_SETLK, F_WRLCK, (off_t)n * 2, 1) != 0) break;
	if (n < 200) e(2);
	if (n < 3000 && errno != ENOLCK) e(3);

	/* Relocking and joining need no more locks, splitting does. */
	if (lk(fd, F_SETLK, F_WRLCK, 0, 1) != 0) e(4);
	if (lk(fd, F_SETLK, F_WRLCK, 0, 21) != 0) e(5);
	for (i = 0; i < 1000; i++) {
		if (lk(fd, F_SETLK, F_RDLCK, 0, 21) != 0) e(6);
		if (lk(fd, F_SETLK, F_WRLCK, 0, 21) != 0) e(7);
	}
	if (plk(&a, F_SETLK, F_RDLCK, 20, 1) != -1 || errno != EAGAIN) e(8);
	if (plk(&a, F_SETLK, F_RDLCK, 21, 1) != 0) e(9);
	if (lk(fd, F_SETLK, F_UNLCK, 0, 0) != 0) e(10);
	if (plk(&a, F_SETLK, F_WRLCK, 0, 0) != 0) e(11);

	close(fd);
	peer_stop(&a);
}

/*
 * Random requests of several processes, compared with a simple model.
 */
static void
sub_f(void)
{
	static int model[NPROCS][NBYTES];
	struct peer p[NPROCS];
	struct rep r;
	int i, j, n, who, type, start, len, bad, cmd;

	subtest = 6;
	srandom(121);
	memset(model, 0, sizeof(model));
	for (i = 0; i < NPROCS; i++) peer_start(&p[i]);

	for (n = 0; n < 6000; n++) {
		who = random() % NPROCS;
		start = random() % NBYTES;
		len = 1 + random() % (random() % 4 == 0 ? NBYTES : 6);
		if (start + len > NBYTES) len = NBYTES - start;
		i = random() % 10;
		type = i < 3 ? F_WRLCK : i < 6 ? F_RDLCK : F_UNLCK;
		cmd = type != F_UNLCK && random() % 4 == 0 ? F_GETLK : F_SETLK;

		bad = 0;
		for (i = 0; i < NPROCS; i++)
			for (j = start; j < start + len && type != F_UNLCK; j++)
				if (i != who && model[i][j] != 0 &&
				    (type == F_WRLCK || model[i][j] == MODE(F_WRLCK)))
					bad = 1;

		ask(&p[who], cmd, type, start, len);
		r = answer(&p[who]);
		if (cmd == F_GETLK) {
			if (r.r != 0) e(1);
			if ((r.fl.l_type != F_UNLCK) != bad) e(2);
			if (!bad) continue;
			/* The lock told must be exactly one in the model. */
			for (i = 0; i < NPROCS && p[i].pid != r.fl.l_pid; i++);
			if (i == NPROCS || i == who) { e(3); continue; }
			for (j = 0; j < r.fl.l_len; j++)
				if (model[i][r.fl.l_start + j] !=
				    MODE(r.fl.l_type))
					e(4);
			j = r.fl.l_start - 1;
			if (j >= 0 && model[i][j] == MODE(r.fl.l_type)) e(5);
			j = r.fl.l_start + r.fl.l_len;
			if (j < NBYTES && model[i][j] == MODE(r.fl.l_type)) e(6);
		} else if (bad) {
			if (r.r != -1 || r.err != EAGAIN) e(7);
		} else {
			if (r.r != 0) e(8);
			for (j = start; j < start + len; j++)
				model[who][j] = MODE(type);
		}
	}
	for (i = 0; i < NPROCS; i++) peer_stop(&p[i]);
}

/*
 * What locks are for: processes that add to a number in a file.
 */
static void
sub_g(void)
{
	int i, j, fd, n, s;
	pid_t pid[4];

	subtest = 7;
	if ((fd = open(FILE2, O_RDWR | O_CREAT | O_TRUNC, 0600)) < 0) e(1);
	n = 0;
	if (write(fd, &n, sizeof(n)) != sizeof(n)) e(2);
	close(fd);

	for (i = 0; i < 4; i++) {
		if ((pid[i] = fork()) < 0) e(3);
		if (pid[i] != 0) continue;
		for (j = 0; j < 500; j++) {
			if ((fd = open(FILE2, O_RDWR)) < 0) exit(1);
			if (lk(fd, F_SETLKW, F_WRLCK, 0, 0) != 0) exit(2);
			if (pread(fd, &n, sizeof(n), 0) != sizeof(n)) exit(3);
			n++;
			if (pwrite(fd, &n, sizeof(n), 0) != sizeof(n)) exit(4);
			if (j % 2 && lk(fd, F_SETLK, F_UNLCK, 0, 0) != 0)
				exit(5);
			close(fd);	/* unlocks too */
		}
		exit(0);
	}
	for (i = 0; i < 4; i++) {
		if (waitpid(pid[i], &s, 0) != pid[i]) e(4);
		if (!WIFEXITED(s) || WEXITSTATUS(s) != 0) e(5);
	}
	if ((fd = open(FILE2, O_RDONLY)) < 0) e(6);
	if (read(fd, &n, sizeof(n)) != sizeof(n)) e(7);
	if (n != 4 * 500) e(8);
	close(fd);
}

int
main(int argc, char **argv)
{
	int m;

	start(121);
	m = argc > 1 ? atoi(argv[1]) : 0177;
	if (m & 001) sub_a();
	if (m & 002) sub_b();
	if (m & 004) sub_c();
	if (m & 010) sub_d();
	if (m & 020) sub_e();
	if (m & 040) sub_f();
	if (m & 0100) sub_g();
	quit();
}
