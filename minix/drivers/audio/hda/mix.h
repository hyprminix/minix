/* Sample formats, rates and volumes: between a program's buffer and ours. */
#ifndef MIX_H
#define MIX_H

#include <stddef.h>
#include <stdint.h>

#define HW_RATE		48000
#define RATE_MIN	4000
#define RATE_MAX	192000

#define RS_TAPS		64
#define RS_PHASES	128

/* A change of the sample rate, for two channels. */
struct resampler {
	int in, out;			/* rates */
	int acc;			/* time between two samples of in,
					 * in units of 1/out of them */
	int pos;
	float hist[2][2 * RS_TAPS];	/* the last samples, twice */
	float (*table)[RS_TAPS];	/* NULL: rates are the same */
	float one[2];
};

/* The buffer of a program that plays or records. */
struct ring {
	uint8_t *buf;
	size_t size;			/* whole frames */
	uint64_t rd, wr;		/* bytes since the start */
};

struct format {
	int fmt;			/* AFMT_... */
	int chans;			/* 1 or 2 */
	int rate;
};

int fmt_bytes(int fmt);			/* of a sample; 0: not known */
#define FORMATS	(AFMT_U8 | AFMT_S16_LE | AFMT_S16_BE | AFMT_S32_LE | AFMT_FLOAT)

int rs_init(struct resampler *rs, int in, int out);
void rs_free(struct resampler *rs);
void rs_reset(struct resampler *rs);

size_t mix_play(const struct format *f, struct resampler *rs, struct ring *r,
	float *bus, size_t n, float left, float right);
size_t mix_record(const struct format *f, struct resampler *rs,
	struct ring *r, const int16_t *in, size_t n, float left, float right);
void mix_out(const float *bus, int16_t *out, size_t n, float left,
	float right);
float mix_gain(int volume);

static inline size_t ring_used(const struct ring *r)
{
	return (size_t)(r->wr - r->rd);
}

static inline size_t ring_space(const struct ring *r)
{
	return r->size - ring_used(r);
}

#endif
