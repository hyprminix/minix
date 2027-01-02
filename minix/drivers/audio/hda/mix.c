/*
 * The mixer of the hda driver.  The hardware always runs with 48000 samples
 * a second, 16 bits and two channels; whatever a program plays is brought to
 * that and added up, and what is recorded goes the other way.
 *
 * Rates are changed with a windowed sinc filter of RS_TAPS samples, with
 * RS_PHASES positions between two samples and a straight line between those.
 */

#include <stdlib.h>
#include <string.h>
#include <sys/soundcard.h>

#include "mix.h"

int
fmt_bytes(int fmt)
{
	switch (fmt) {
	case AFMT_U8:		return 1;
	case AFMT_S16_LE:
	case AFMT_S16_BE:	return 2;
	case AFMT_S32_LE:
	case AFMT_FLOAT:	return 4;
	default:		return 0;
	}
}

/* ---- rates -------------------------------------------------------- */

#define PI	3.14159265358979323846

/* (A service has no libm.) */
static double
sine(double x)
{
	double t, s;
	int i;

	x -= 2 * PI * (double)(long)(x / (2 * PI));	/* -2 pi .. 2 pi */
	if (x > PI)
		x -= 2 * PI;
	else if (x < -PI)
		x += 2 * PI;
	for (s = t = x, i = 3; i < 30; i += 2) {
		t *= -x * x / ((i - 1) * i);
		s += t;
	}
	return s;
}

/* The Bessel function I0 of the Kaiser window; q is the square of x. */
static double
bessel(double q)
{
	double t = 1, s = 1;
	int i;

	for (i = 1; i < 40; i++) {
		t *= q / 4 / (i * i);
		s += t;
	}
	return s;
}

int
rs_init(struct resampler *rs, int in, int out)
{
	const double beta = 8;
	double cut, x, r, sum, v[RS_TAPS];
	int p, i;

	rs_free(rs);
	rs->in = in;
	rs->out = out;
	rs_reset(rs);
	if (in == out)
		return 0;
	rs->table = malloc((RS_PHASES + 1) * sizeof(rs->table[0]));
	if (rs->table == NULL)
		return -1;

	/* What neither side can carry has to go; 1 is half the rate of in. */
	cut = in > out ? (double)out / in : 1;
	cut *= 0.94;
	for (p = 0; p <= RS_PHASES; p++) {
		sum = 0;
		for (i = 0; i < RS_TAPS; i++) {
			/* hist[0] is the oldest sample; the point in time
			 * wanted is p / RS_PHASES after the middle one.
			 */
			x = i - (RS_TAPS / 2 - 1) - (double)p / RS_PHASES;
			r = x / (RS_TAPS / 2);
			v[i] = x == 0 ? cut : sine(PI * cut * x) / (PI * x);
			v[i] *= r * r >= 1 ? 0 :
			    bessel(beta * beta * (1 - r * r));
			sum += v[i];
		}
		for (i = 0; i < RS_TAPS; i++)
			rs->table[p][i] = (float)(v[i] / sum);
	}
	return 0;
}

void
rs_reset(struct resampler *rs)
{
	rs->acc = 0;
	rs->pos = 0;
	memset(rs->hist, 0, sizeof(rs->hist));
	rs->one[0] = rs->one[1] = 0;
}

void
rs_free(struct resampler *rs)
{
	free(rs->table);
	rs->table = NULL;
}

static inline void
rs_push(struct resampler *rs, float l, float r)
{
	if (rs->table == NULL) {
		rs->one[0] = l;
		rs->one[1] = r;
		return;
	}
	rs->hist[0][rs->pos] = rs->hist[0][rs->pos + RS_TAPS] = l;
	rs->hist[1][rs->pos] = rs->hist[1][rs->pos + RS_TAPS] = r;
	if (++rs->pos == RS_TAPS)
		rs->pos = 0;
}

/* The sample at the time acc / out after the middle of the history. */
static inline void
rs_get(struct resampler *rs, float *l, float *r)
{
	const float *a, *b, *h0, *h1;
	float f, c, s0 = 0, s1 = 0;
	int i, p;

	if (rs->table == NULL) {
		*l = rs->one[0];
		*r = rs->one[1];
		return;
	}
	f = (float)rs->acc * RS_PHASES / rs->out;
	p = (int)f;
	if (p >= RS_PHASES)
		p = RS_PHASES - 1;
	f -= p;
	a = rs->table[p];
	b = rs->table[p + 1];
	h0 = &rs->hist[0][rs->pos];
	h1 = &rs->hist[1][rs->pos];
	for (i = 0; i < RS_TAPS; i++) {
		c = a[i] + f * (b[i] - a[i]);
		s0 += c * h0[i];
		s1 += c * h1[i];
	}
	*l = s0;
	*r = s1;
}

/* ---- formats ------------------------------------------------------ */

static inline float
get(const uint8_t *p, int fmt)
{
	uint32_t u;
	float f;

	switch (fmt) {
	case AFMT_U8:
		return (p[0] - 128) / 128.0f;
	case AFMT_S16_LE:
		return (int16_t)(p[0] | p[1] << 8) / 32768.0f;
	case AFMT_S16_BE:
		return (int16_t)(p[1] | p[0] << 8) / 32768.0f;
	case AFMT_S32_LE:
		u = p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24;
		return (int32_t)u / 2147483648.0f;
	default:
		memcpy(&f, p, sizeof(f));
		/* Not a number, or far out: it must not spoil the rest. */
		return f >= -8.0f && f <= 8.0f ? f : 0.0f;
	}
}

static inline int
clip16(float f)
{
	f *= 32768.0f;
	if (f >= 32767.0f)
		return 32767;
	if (f <= -32768.0f)
		return -32768;
	return (int)(f + (f < 0 ? -0.5f : 0.5f));
}

static inline void
put(uint8_t *p, int fmt, float f)
{
	int32_t v;

	switch (fmt) {
	case AFMT_U8:
		v = clip16(f);
		v = (v + 32768 + 128) >> 8;
		p[0] = v > 255 ? 255 : v;
		break;
	case AFMT_S16_LE:
		v = clip16(f);
		p[0] = v;
		p[1] = v >> 8;
		break;
	case AFMT_S16_BE:
		v = clip16(f);
		p[1] = v;
		p[0] = v >> 8;
		break;
	case AFMT_S32_LE:
		v = f >= 1.0f ? INT32_MAX : f <= -1.0f ? INT32_MIN :
		    (int32_t)(f * 2147483648.0f);
		memcpy(p, &v, sizeof(v));
		break;
	default:
		memcpy(p, &f, sizeof(f));
		break;
	}
}

/* ---- the work ----------------------------------------------------- */

/*
 * Add n frames of what is in the ring to the bus.  Returns after how many of
 * them the ring had nothing more to give, or n.
 */
size_t
mix_play(const struct format *f, struct resampler *rs, struct ring *r,
	float *bus, size_t n, float left, float right)
{
	size_t i, sb = fmt_bytes(f->fmt), fb = sb * f->chans, good = n;
	const uint8_t *p;
	float a, b;

	for (i = 0; i < n; i++) {
		rs->acc += rs->in;
		while (rs->acc >= rs->out) {
			rs->acc -= rs->out;
			if (ring_used(r) < fb) {
				/* Let the filter run out. */
				if (good == n)
					good = i;
				rs_push(rs, 0, 0);
				continue;
			}
			p = &r->buf[r->rd % r->size];
			a = get(p, f->fmt);
			b = f->chans == 2 ? get(p + sb, f->fmt) : a;
			rs_push(rs, a, b);
			r->rd += fb;
		}
		rs_get(rs, &a, &b);
		bus[2 * i] += a * left;
		bus[2 * i + 1] += b * right;
	}
	return good;
}

/* Put n frames from the hardware in the ring.  Returns how many frames of
 * the program did not fit.
 */
size_t
mix_record(const struct format *f, struct resampler *rs, struct ring *r,
	const int16_t *in, size_t n, float left, float right)
{
	size_t i, sb = fmt_bytes(f->fmt), fb = sb * f->chans, lost = 0;
	uint8_t *p;
	float a, b;

	for (i = 0; i < n; i++) {
		rs_push(rs, in[2 * i] / 32768.0f * left,
		    in[2 * i + 1] / 32768.0f * right);
		for (; rs->acc < rs->out; rs->acc += rs->in) {
			rs_get(rs, &a, &b);
			if (ring_space(r) < fb) {
				lost++;
				continue;
			}
			p = &r->buf[r->wr % r->size];
			if (f->chans == 2) {
				put(p, f->fmt, a);
				put(p + sb, f->fmt, b);
			} else
				put(p, f->fmt, (a + b) / 2);
			r->wr += fb;
		}
		rs->acc -= rs->out;
	}
	return lost;
}

void
mix_out(const float *bus, int16_t *out, size_t n, float left, float right)
{
	size_t i;

	for (i = 0; i < n; i++) {
		out[2 * i] = clip16(bus[2 * i] * left);
		out[2 * i + 1] = clip16(bus[2 * i + 1] * right);
	}
}

/* 0 to 100 as the ear hears it: half way is a quarter (-12 dB). */
float
mix_gain(int volume)
{
	float v = (volume < 0 ? 0 : volume > 100 ? 100 : volume) / 100.0f;

	return v * v;
}
