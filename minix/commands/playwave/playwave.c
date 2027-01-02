/*
 * playwave - play sound files in the WAVE format.
 *
 * Integers of 8, 16, 24 and 32 bits and floating point, of any number of
 * channels (the first two are played) and any rate the driver takes.
 */

#include <sys/types.h>
#include <sys/ioctl.h>
#include <sys/ioc_sound.h>
#include <sys/soundcard.h>

#include <err.h>
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define WAVE_PCM	0x0001
#define WAVE_FLOAT	0x0003
#define WAVE_EXTENSIBLE	0xfffe

#define CHUNK		4096		/* frames at a time */

struct wave {
	unsigned int format, chans, rate, align, bits;
	uint32_t len;			/* bytes of sound; all ones: not known */
};

static __dead void
usage(void)
{
	fprintf(stderr, "usage: playwave [-i] [-d device] [-v volume] "
	    "file ...\n");
	exit(2);
}

static unsigned int
get16(const unsigned char *p)
{
	return p[0] | p[1] << 8;
}

static uint32_t
get32(const unsigned char *p)
{
	return get16(p) | (uint32_t)get16(p + 2) << 16;
}

/* Skip n bytes; the file may be a pipe. */
static int
skip(FILE *f, uint32_t n)
{
	for (; n > 0; n--)
		if (getc(f) == EOF)
			return -1;
	return 0;
}

/* Read up to the start of the sound. */
static int
read_header(FILE *f, struct wave *w)
{
	unsigned char b[40];
	uint32_t len, odd;

	memset(w, 0, sizeof(*w));
	if (fread(b, 12, 1, f) != 1 || memcmp(b, "RIFF", 4) != 0 ||
	    memcmp(b + 8, "WAVE", 4) != 0)
		return -1;
	while (fread(b, 8, 1, f) == 1) {
		len = get32(b + 4);
		odd = len & 1;
		if (memcmp(b, "data", 4) == 0) {
			w->len = len == 0 ? 0xffffffffU : len;
			return w->align == 0 ? -1 : 0;
		}
		if (memcmp(b, "fmt ", 4) == 0) {
			if (len < 16 || fread(b, len < 40 ? len : 40, 1, f) != 1)
				return -1;
			w->format = get16(b);
			w->chans = get16(b + 2);
			w->rate = get32(b + 4);
			w->align = get16(b + 12);
			w->bits = get16(b + 14);
			if (w->format == WAVE_EXTENSIBLE && len >= 26)
				w->format = get16(b + 24);
			len -= len < 40 ? len : 40;
		}
		if (skip(f, len) != 0 || skip(f, odd) != 0)
			return -1;
	}
	return -1;
}

/* Drivers from before the OSS interface. */
static int
setup_old(int fd, int chans, unsigned int rate)
{
	unsigned int stereo = chans - 1, bits = 16, sign = 1, size;

	if (ioctl(fd, DSPIOMAX, &size) != 0 ||
	    ioctl(fd, DSPIOSIZE, &size) != 0 ||
	    ioctl(fd, DSPIOSTEREO, &stereo) != 0 ||
	    ioctl(fd, DSPIORATE, &rate) != 0 ||
	    ioctl(fd, DSPIOBITS, &bits) != 0 ||
	    ioctl(fd, DSPIOSIGN, &sign) != 0)
		return -1;
	return size;
}

/* One sample of the file as 32 bits. */
static int32_t
sample(const unsigned char *p, const struct wave *w)
{
	float f;

	switch (w->bits) {
	case 8:
		return (int32_t)((uint32_t)(p[0] ^ 0x80) << 24);
	case 16:
		return (int32_t)((uint32_t)get16(p) << 16);
	case 24:
		return (int32_t)((uint32_t)get16(p) << 8 |
		    (uint32_t)p[2] << 24);
	default:
		if (w->format != WAVE_FLOAT)
			return (int32_t)get32(p);
		memcpy(&f, p, sizeof(f));
		return f >= 1.0f ? INT32_MAX : f <= -1.0f ? INT32_MIN :
		    f == f ? (int32_t)(f * 2147483648.0f) : 0;
	}
}

static int
play(const char *name, const char *device, int info, int volume)
{
	FILE *f = strcmp(name, "-") == 0 ? stdin : fopen(name, "r");
	static unsigned char out[CHUNK * 2 * 4];
	unsigned char *in;
	struct wave w;
	int32_t s;
	size_t n, i, c, fill, old = 0;
	ssize_t r;
	int fd, fmt = AFMT_S32_LE, chans, rate, bytes = 4;

	if (f == NULL) {
		warn("%s", name);
		return 1;
	}
	if (read_header(f, &w) != 0) {
		warnx("%s: not a WAVE file", name);
		return 1;
	}
	if (w.chans == 0 || w.rate == 0 ||
	    w.align != w.chans * (w.bits / 8) ||
	    !((w.format == WAVE_PCM && (w.bits == 8 || w.bits == 16 ||
	    w.bits == 24 || w.bits == 32)) ||
	    (w.format == WAVE_FLOAT && w.bits == 32))) {
		warnx("%s: format %u with %u bits is not supported", name,
		    w.format, w.bits);
		return 1;
	}
	if (info) {
		printf("%s: %u Hz, %u channel%s, %u bits%s", name, w.rate,
		    w.chans, w.chans == 1 ? "" : "s", w.bits,
		    w.format == WAVE_FLOAT ? " (floating point)" : "");
		if (w.len != 0xffffffffU)
			printf(", %.1f s",
			    (double)w.len / w.align / w.rate);
		printf("\n");
		fflush(stdout);
	}

	if ((fd = open(device, O_WRONLY)) < 0)
		err(1, "%s", device);
	chans = w.chans == 1 ? 1 : 2;
	rate = w.rate;
	if (ioctl(fd, SNDCTL_DSP_SETFMT, &fmt) == 0) {
		if (fmt == AFMT_S16_LE)
			bytes = 2;
		else if (fmt != AFMT_S32_LE)
			errx(1, "%s: unknown format", device);
		if (ioctl(fd, SNDCTL_DSP_CHANNELS, &chans) != 0 ||
		    ioctl(fd, SNDCTL_DSP_SPEED, &rate) != 0)
			err(1, "%s", device);
		if (chans != 1 && chans != 2)
			errx(1, "%s: %d channels", device, chans);
		if (volume >= 0) {
			volume |= volume << 8;
			if (ioctl(fd, SNDCTL_DSP_SETPLAYVOL, &volume) != 0)
				warn("volume");
		}
	} else if (errno == ENOTTY && (r = setup_old(fd, chans, w.rate)) > 0) {
		bytes = 2;
		old = r;
	} else
		err(1, "%s", device);
	if (rate < (int)w.rate - (int)w.rate / 20 ||
	    rate > (int)w.rate + (int)w.rate / 20)
		warnx("%s: played with %d Hz", name, rate);

	if ((in = malloc((size_t)CHUNK * w.align)) == NULL)
		err(1, NULL);
	for (fill = 0; w.len >= w.align; ) {
		n = w.len / w.align;
		n = fread(in, w.align, n < CHUNK ? n : CHUNK, f);
		if (n == 0)
			break;
		if (w.len != 0xffffffffU)
			w.len -= n * w.align;
		for (i = fill = 0; i < n; i++)
			for (c = 0; c < (size_t)chans; c++, fill += bytes) {
				s = sample(in + i * w.align +
				    (c < w.chans ? c : 0) * (w.bits / 8), &w);
				out[fill] = s >> (bytes == 2 ? 16 : 0);
				out[fill + 1] = s >> (bytes == 2 ? 24 : 8);
				if (bytes == 4) {
					out[fill + 2] = s >> 16;
					out[fill + 3] = s >> 24;
				}
			}
		/* The old drivers only take whole fragments. */
		if (old > 0 && old <= sizeof(out))
			for (; fill % old != 0; fill++)
				out[fill] = 0;
		for (i = 0; i < fill; i += r) {
			c = fill - i;
			r = write(fd, out + i, old > 0 && c > old ? old : c);
			if (r < 0 && errno == EINTR)
				r = 0;
			else if (r <= 0)
				err(1, "%s", device);
		}
	}
	free(in);
	if (old == 0)
		while (ioctl(fd, SNDCTL_DSP_SYNC, NULL) != 0 &&
		    errno == EINTR)
			;
	close(fd);
	if (ferror(f)) {
		warn("%s", name);
		return 1;
	}
	if (f != stdin)
		fclose(f);
	return 0;
}

int
main(int argc, char **argv)
{
	const char *device = "/dev/audio";
	int ch, info = 0, volume = -1, r = 0;

	while ((ch = getopt(argc, argv, "d:iv:")) != -1)
		switch (ch) {
		case 'd':
			device = optarg;
			break;
		case 'i':
			info = 1;
			break;
		case 'v':
			volume = atoi(optarg);
			if (volume < 0 || volume > 100)
				errx(2, "the volume is 0 to 100");
			break;
		default:
			usage();
		}
	argc -= optind;
	argv += optind;
	if (argc == 0)
		usage();
	for (; argc > 0; argc--, argv++)
		r |= play(*argv, device, info, volume);
	return r;
}
