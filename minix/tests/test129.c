/* Test for limits in libc - by the HyprMinix project.
 *
 * link_ntoa(3) must stay inside its buffer, qsort(3) must not use much stack
 * whatever the input, and iconv(3) must respect the size of the output buffer
 * and survive any input for the encodings that keep state.
 */

#include <sys/types.h>
#include <sys/socket.h>
#include <net/if_dl.h>
#include <errno.h>
#include <iconv.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

int max_error = 5;
#include "common.h"

#define GUARD	0x5a

/*
 * Addresses and names of any size: at most 63 characters come back.
 */
static void
test_link_ntoa(void)
{
	static union {
		struct sockaddr_dl sdl;
		char buf[sizeof(struct sockaddr_dl) + 512];
	} u;
	static const int sizes[] = { 0, 1, 6, 15, 20, 21, 22, 30, 31, 32, 61,
	    62, 63, 64, 65, 127, 200, 255 };
	unsigned int i, j, k, nlen, alen;
	char expect[2048], *p, *s;

	subtest = 1;

	for (i = 0; i < __arraycount(sizes); i++) {
		for (j = 0; j < __arraycount(sizes); j++) {
			nlen = sizes[i];
			alen = sizes[j];
			memset(&u, 0, sizeof(u));
			u.sdl.sdl_family = AF_LINK;
			u.sdl.sdl_nlen = nlen;
			u.sdl.sdl_alen = alen;
			memset(u.sdl.sdl_data, 'n', nlen);
			memset(u.sdl.sdl_data + nlen, 0xab, alen);

			p = expect;
			for (k = 0; k < nlen; k++) *p++ = 'n';
			if (nlen > 0 && alen > 0) *p++ = ':';
			for (k = 0; k < alen; k++)
				p += sprintf(p, "%sab", k > 0 ? "." : "");
			*p = '\0';
			expect[63] = '\0';

			s = link_ntoa(&u.sdl);
			if (strlen(s) > 63) e(1);
			if (strcmp(s, expect) != 0) e(2);
		}
	}
}

/*
 * M. D. McIlroy's "A Killer Adversary for Quicksort": the comparison function
 * decides on the values while qsort() runs, such that each partitioning
 * splits off next to nothing.  With "sign" -1, the large part is at the left.
 */
#define NELEM	12000

static int val[NELEM], ptrs[NELEM];
static int nsolid, candidate, gas, sign;
static uintptr_t stack_top, stack_low;

static int
adversary(const void * a, const void * b)
{
	int x = *(const int *)a, y = *(const int *)b;
	char here;

	if ((uintptr_t)&here < stack_low) stack_low = (uintptr_t)&here;

	if (val[x] == gas && val[y] == gas) {
		if (x == candidate) val[x] = nsolid++;
		else val[y] = nsolid++;
	}
	if (val[x] == gas) candidate = x;
	else if (val[y] == gas) candidate = y;
	return sign * (val[x] - val[y]);
}

static void
test_qsort(void)
{
	char here;
	int i;

	subtest = 2;

	for (sign = -1; sign <= 1; sign += 2) {
		gas = NELEM;
		nsolid = candidate = 0;
		for (i = 0; i < NELEM; i++) {
			ptrs[i] = i;
			val[i] = gas;
		}
		stack_top = stack_low = (uintptr_t)&here;
		qsort(ptrs, NELEM, sizeof(ptrs[0]), adversary);
		for (i = 1; i < NELEM; i++)
			if (sign * (val[ptrs[i - 1]] - val[ptrs[i]]) > 0) e(1);
		/* At most log2(NELEM) calls deep. */
		if (stack_top - stack_low > 16 * 1024) e(2);
	}
}

/* Convert all of "in" with at most "room" bytes of output for each call. */
static ssize_t
convert(iconv_t cd, const char * in, size_t inlen, char * out, size_t outsize,
	size_t room)
{
	char buf[64 + 16], *op;
	const char *ip = in;
	size_t left, r, total = 0, stuck = 0, n;
	int flush = 0, i;

	(void)iconv(cd, NULL, NULL, NULL, NULL);
	for (;;) {
		memset(buf, GUARD, sizeof(buf));
		op = buf;
		left = room;
		errno = 0;
		if (!flush)
			r = iconv(cd, (void *)&ip, &inlen, &op, &left);
		else
			r = iconv(cd, NULL, NULL, &op, &left);
		if (left > room || op != buf + room - left) {
			e(10);
			return -1;
		}
		for (i = room; i < (int)sizeof(buf); i++)
			if (buf[i] != GUARD) {
				e(11);
				return -1;
			}
		n = room - left;
		if (total + n > outsize) {
			e(12);
			return -1;
		}
		memcpy(out + total, buf, n);
		total += n;
		if (r == (size_t)-1) {
			if (errno != E2BIG) return -1;
			/* No progress: the next character needs more room. */
			if (n == 0 && ++stuck > 1) return -2;
			if (n != 0) stuck = 0;
			continue;
		}
		if (flush) return total;
		flush = 1;
		stuck = 0;
	}
}

static const struct {
	const char *name;
	const char *text;	/* UTF-8 */
} enc[] = {
	{ "HZ", "a~b\xe4\xb8\xad\xe6\x96\x87~c\xe4\xb8\xad\nd\xe6\x96\x87" },
	{ "zW", "abc\n\xe4\xb8\xad\xe6\x96\x87 d\n\xe4\xb8\xad\n\ne" },
	{ "UTF-7", "a+b\xe4\xb8\xad\xf0\x9f\x98\x80-\xc3\xa9.\xf0\x9f\x98\x80z" },
	{ "VIQR", "a\xe1\xba\xa5\xe1\xbb\x87 x\\y\xe1\xbb\x9f z" },
	{ "ISO-2022-JP", "a\xe4\xb8\xad\xe6\x96\x87" "b\n\xe4\xb8\xad" },
	{ "ISO-2022-KR", "a\xea\xb0\x80\xeb\x82\x98" "b\n\xea\xb0\x80" },
	{ "ISO-2022-CN", "a\xe4\xb8\xad\xe6\x96\x87" "b\n\xe4\xb8\xad" },
	{ "UTF-8", "a\xe4\xb8\xad\xf0\x9f\x98\x80z" },
	{ "UTF-16", "a\xe4\xb8\xad\xf0\x9f\x98\x80z" },
	{ "GB18030", "a\xe4\xb8\xad\xc3\xa9z" },
};

/*
 * Whatever the room for output, the result is the same, nothing is written
 * past the end, and the way back gives the text again.
 */
static void
test_iconv_room(void)
{
	char whole[256], part[256], back[256];
	iconv_t to, from;
	ssize_t len, r;
	size_t room;
	unsigned int i;

	subtest = 3;

	for (i = 0; i < __arraycount(enc); i++) {
		if ((to = iconv_open(enc[i].name, "UTF-8")) == (iconv_t)-1 ||
		    (from = iconv_open("UTF-8", enc[i].name)) == (iconv_t)-1) {
			printf("no conversion for %s\n", enc[i].name);
			e(1);
			continue;
		}
		len = convert(to, enc[i].text, strlen(enc[i].text), whole,
		    sizeof(whole), 64);
		if (len <= 0) {
			printf("%s: cannot convert\n", enc[i].name);
			e(2);
			continue;
		}
		for (room = 0; room < 64; room++) {
			r = convert(to, enc[i].text, strlen(enc[i].text), part,
			    sizeof(part), room);
			if (r == -2 && room < 16) continue;	/* too small */
			if (r != len || memcmp(whole, part, len) != 0) {
				printf("%s: room %zu\n", enc[i].name, room);
				e(3);
			}
		}
		r = convert(from, whole, len, back, sizeof(back), 64);
		if (r != (ssize_t)strlen(enc[i].text) ||
		    memcmp(back, enc[i].text, r) != 0) {
			printf("%s: not the same text\n", enc[i].name);
			e(4);
		}
		iconv_close(to);
		iconv_close(from);
	}
}

/*
 * Damaged input may give errors, but no crash and no endless loop.
 */
static void
test_iconv_damaged(void)
{
	static const char special[] = "~{}+-\\'^`?.(\033\016\017$)A\n zW/";
	char in[48], out[64 + 16], *op;
	const char *ip;
	size_t inlen, left, r, room;
	unsigned int i, j, n, tries;
	iconv_t cd;

	subtest = 4;
	srandom(129);

	for (i = 0; i < __arraycount(enc); i++) {
		if ((cd = iconv_open("UTF-8", enc[i].name)) == (iconv_t)-1) {
			e(1);
			continue;
		}
		for (n = 0; n < 20000; n++) {
			inlen = 1 + random() % sizeof(in);
			for (j = 0; j < inlen; j++)
				in[j] = random() % 3 ?
				    special[random() % (sizeof(special) - 1)] :
				    random();
			if (n % 4 == 0)
				(void)iconv(cd, NULL, NULL, NULL, NULL);
			ip = in;
			tries = 0;
			while (inlen > 0) {
				memset(out, GUARD, sizeof(out));
				op = out;
				room = random() % 65;
				/* It must get on when there is much room. */
				if (++tries > 10 * sizeof(in)) room = 64;
				if (tries > 20 * sizeof(in)) {
					e(4);
					break;
				}
				left = room;
				r = iconv(cd, (void *)&ip, &inlen, &op, &left);
				for (j = room; j < sizeof(out); j++)
					if (out[j] != GUARD) e(2);
				if (ip < in || ip > in + sizeof(in)) {
					e(3);
					break;
				}
				if (r == (size_t)-1 && errno != E2BIG) {
					if (inlen == 0) break;
					ip++;	/* skip a byte */
					inlen--;
				}
			}
		}
		iconv_close(cd);
	}
}

int
main(int argc, char ** argv)
{
	int m = 0xF;

	start(129);

	if (argc == 2) m = atoi(argv[1]);

	if (m & 1) test_link_ntoa();
	if (m & 2) test_qsort();
	if (m & 4) test_iconv_room();
	if (m & 8) test_iconv_damaged();

	quit();
}
