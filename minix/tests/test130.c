/* Test for the sort functions, small and empty arrays - by the HyprMinix
 * project.
 *
 * mergesort(3) used to sort the memory around an array of 0 elements.
 */

#include <sys/types.h>
#include <sys/wait.h>
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

int max_error = 5;
#include "common.h"

#define MAXN	70		/* elements */
#define GUARD	16		/* elements before and after the array */
#define KEYS	7		/* few, so that many elements are equal */

struct elem {
	int key;
	int pos;		/* where it was before */
	char fill[24];
};

static struct elem buf[GUARD + MAXN + GUARD], copy[GUARD + MAXN + GUARD];
static int outside;		/* comparisons with something else */

static int
compare(const void *a, const void *b)
{
	const struct elem *x = a, *y = b;

	/* The functions may pass copies, but none of the guards. */
	if (x->pos < 0 || y->pos < 0)
		outside++;
	return (x->key > y->key) - (x->key < y->key);
}

static int
do_qsort(void *base, size_t n, size_t size,
	int (*cmp)(const void *, const void *))
{
	qsort(base, n, size, cmp);
	return 0;
}

static const struct {
	const char *name;
	int (*sort)(void *, size_t, size_t,
	    int (*)(const void *, const void *));
	int stable;
} sorts[] = {
	{ "qsort", do_qsort, 0 },
	{ "heapsort", heapsort, 0 },
	{ "mergesort", mergesort, 1 },
};

/* Sort n elements with one function.  The guards must stay as they are. */
static void
sort_n(int s, int n)
{
	struct elem *a = &buf[GUARD];
	char seen[MAXN];
	int i;

	for (i = 0; i < GUARD + MAXN + GUARD; i++) {
		memset(&buf[i], 'a' + i % 26, sizeof(buf[i]));
		buf[i].key = rand() % KEYS;
		buf[i].pos = (i >= GUARD && i < GUARD + n) ? i - GUARD : -1;
	}
	memcpy(copy, buf, sizeof(buf));
	outside = 0;

	if (sorts[s].sort(a, n, sizeof(*a), compare) != 0) e(1);
	if (outside != 0) e(2);
	if (memcmp(buf, copy, GUARD * sizeof(buf[0])) != 0) e(3);
	if (memcmp(&a[n], &copy[GUARD + n],
	    (MAXN - n + GUARD) * sizeof(buf[0])) != 0) e(4);

	memset(seen, 0, sizeof(seen));
	for (i = 0; i < n; i++) {
		if (a[i].pos < 0 || a[i].pos >= n || seen[a[i].pos]++) e(5);
		else if (memcmp(&a[i], &copy[GUARD + a[i].pos],
		    sizeof(a[i])) != 0) e(6);
		if (i == 0)
			continue;
		if (a[i - 1].key > a[i].key) e(7);
		if (sorts[s].stable && a[i - 1].key == a[i].key &&
		    a[i - 1].pos > a[i].pos) e(8);
	}
}

/* A broken function may crash or never return: use a child process. */
static void
test130a(int s, int from, int to)
{
	pid_t pid;
	int n, round, status;

	subtest = s + 1;
	if ((pid = fork()) == -1) {
		e(10);
		return;
	}
	if (pid == 0) {
		signal(SIGALRM, SIG_DFL);
		alarm(30);
		errct = 0;
		for (n = from; n <= to; n++)
			for (round = 0; round < 50; round++)
				sort_n(s, n);
		exit(errct != 0);
	}
	if (waitpid(pid, &status, 0) != pid) e(11);
	if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) {
		printf("%s, %d to %d elements: status 0x%x\n", sorts[s].name,
		    from, to, status);
		e(12);
	}
}

/* What the manual page says about errors, also for empty arrays. */
static void
test130b(void)
{
	char c[4] = "cab";

	subtest = 9;
	errno = 0;
	if (mergesort(c, 3, 1, compare) != -1 || errno != EINVAL) e(20);
	if (strcmp(c, "cab") != 0) e(21);
	if (mergesort(NULL, 0, sizeof(struct elem), compare) != 0) e(22);
}

/* The string sorts have a loop of the same kind. */
static void
test130c(void)
{
	const unsigned char *v[3], *a = (const unsigned char *)"b",
	    *b = (const unsigned char *)"a", *c = (const unsigned char *)"0";

	subtest = 10;
	v[0] = a; v[1] = b; v[2] = c;
	if (radixsort(&v[1], 0, NULL, 0) != 0) e(30);
	if (sradixsort(&v[1], 0, NULL, 0) != 0) e(31);
	if (v[0] != a || v[1] != b || v[2] != c) e(32);
	if (radixsort(v, 2, NULL, 0) != 0) e(33);
	if (v[0] != b || v[1] != a || v[2] != c) e(34);
	if (sradixsort(v, 3, NULL, 0) != 0) e(35);
	if (v[0] != c || v[1] != b || v[2] != a) e(36);
}

int
main(void)
{
	int s;

	start(130);

	for (s = 0; s < (int)(sizeof(sorts) / sizeof(sorts[0])); s++) {
		test130a(s, 0, 0);
		test130a(s, 1, MAXN);
	}
	test130b();
	test130c();

	quit();
	return 0;
}
