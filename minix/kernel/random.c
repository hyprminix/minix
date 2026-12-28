/*
 * A small random number generator, for values that must be hard to guess and
 * that are needed before any driver runs: the stack protector's guard values,
 * of the kernel and, through the MINIX_RANDOM trap, of every process.  The
 * /dev/random driver remains the source for everything else.
 *
 * The generator is ChaCha20 with a key that is replaced on every use, so that
 * its state says nothing about the numbers it returned before.  The key comes
 * from the CPU's random number instruction, if it has one, and from the time
 * that serializing instructions take.  Every use adds the time it is made at.
 */

#include "kernel/kernel.h"
#include "arch_proto.h"

#include <string.h>
#include <minix/minlib.h>

#define KEY_WORDS	8
#define BLOCK_WORDS	16
#define SEED_ROUNDS	16	/* each adds KEY_WORDS samples to the key */

static u32_t key[KEY_WORDS];
static int seeded;

#define ROTL(x, n)	(((x) << (n)) | ((x) >> (32 - (n))))
#define QUARTER(a, b, c, d)				\
	do {						\
		a += b; d ^= a; d = ROTL(d, 16);	\
		c += d; b ^= c; b = ROTL(b, 12);	\
		a += b; d ^= a; d = ROTL(d, 8);		\
		c += d; b ^= c; b = ROTL(b, 7);		\
	} while (0)

/*
 * Compute one ChaCha20 block from the key and the current time.  The first
 * part becomes the new key; return some of the rest.
 */
static u64_t next_block(void)
{
	static const u32_t sigma[4] =
	    { 0x61707865, 0x3320646e, 0x79622d32, 0x6b206574 };
	u32_t in[BLOCK_WORDS], x[BLOCK_WORDS];
	u64_t tsc, r;
	int i;

	read_tsc_64(&tsc);

	memcpy(&in[0], sigma, sizeof(sigma));
	memcpy(&in[4], key, sizeof(key));
	in[12] = in[13] = 0;
	in[14] = (u32_t)tsc;
	in[15] = (u32_t)(tsc >> 32);
	memcpy(x, in, sizeof(x));

	for (i = 0; i < 10; i++) {
		QUARTER(x[0], x[4], x[8], x[12]);
		QUARTER(x[1], x[5], x[9], x[13]);
		QUARTER(x[2], x[6], x[10], x[14]);
		QUARTER(x[3], x[7], x[11], x[15]);
		QUARTER(x[0], x[5], x[10], x[15]);
		QUARTER(x[1], x[6], x[11], x[12]);
		QUARTER(x[2], x[7], x[8], x[13]);
		QUARTER(x[3], x[4], x[9], x[14]);
	}
	for (i = 0; i < BLOCK_WORDS; i++)
		x[i] += in[i];

	memcpy(key, x, sizeof(key));
	r = ((u64_t)x[KEY_WORDS] << 32) | x[KEY_WORDS + 1];

	return r;
}

#if defined(__i386__) || defined(__x86_64__)
/* Is there an RDRAND instruction? */
static int have_rdrand(void)
{
	u32_t eax, ebx, ecx, edx;

	eax = 1;
	ebx = ecx = edx = 0;
	_cpuid(&eax, &ebx, &ecx, &edx);
	return (ecx & (1U << 30)) != 0;
}

static u32_t rdrand(void)
{
	u32_t val = 0;
	unsigned char ok = 0;
	int tries;

	for (tries = 0; tries < 10 && !ok; tries++)
		__asm__ __volatile__("rdrand %0; setc %1"
		    : "=r" (val), "=qm" (ok) : : "cc");
	return ok ? val : 0;
}
#endif

static void seed(void)
{
	u64_t tsc;
	int i, j;
#if defined(__i386__) || defined(__x86_64__)
	u32_t eax, ebx, ecx, edx;
	int use_rdrand = have_rdrand();
#endif

	for (i = 0; i < SEED_ROUNDS; i++) {
		for (j = 0; j < KEY_WORDS; j++) {
#if defined(__i386__) || defined(__x86_64__)
			/* Takes a varying time, a virtual machine most so. */
			eax = ebx = ecx = edx = 0;
			_cpuid(&eax, &ebx, &ecx, &edx);
			if (use_rdrand)
				key[j] ^= rdrand();
#endif
			read_tsc_64(&tsc);
			key[j] ^= (u32_t)tsc ^ ROTL((u32_t)(tsc >> 32), 16);
		}
		(void)next_block();
	}
	seeded = 1;
}

/*
 * Return a random number.  The caller holds the big kernel lock, or is the
 * only one running.
 */
u64_t random_value(void)
{
	if (!seeded)
		seed();
	return next_block();
}
