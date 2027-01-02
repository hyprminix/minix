/*
 * recwave - record sound to a file in the WAVE format.
 */

#include <sys/types.h>
#include <sys/ioctl.h>
#include <sys/ioc_sound.h>
#include <sys/soundcard.h>

#include <err.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static volatile sig_atomic_t stop;

static __dead void
usage(void)
{
	fprintf(stderr, "usage: recwave [-s] [-b bits] [-d device] [-r rate] "
	    "[-t seconds] file\n");
	exit(2);
}

static void
on_signal(int sig)
{
	(void)sig;
	stop = 1;
}

static void
put(unsigned char *p, uint32_t v, int n)
{
	for (; n > 0; n--, v >>= 8)
		*p++ = v;
}

static int
write_header(int fd, int chans, int rate, int bits, uint32_t len)
{
	unsigned char h[44];

	memcpy(h, "RIFF", 4);
	put(h + 4, len == 0 ? 0 : len + 36, 4);
	memcpy(h + 8, "WAVEfmt ", 8);
	put(h + 16, 16, 4);
	put(h + 20, 1, 2);
	put(h + 22, chans, 2);
	put(h + 24, rate, 4);
	put(h + 28, rate * chans * (bits / 8), 4);
	put(h + 32, chans * (bits / 8), 2);
	put(h + 34, bits, 2);
	memcpy(h + 36, "data", 4);
	put(h + 40, len, 4);
	return write(fd, h, sizeof(h)) == sizeof(h) ? 0 : -1;
}

int
main(int argc, char **argv)
{
	const char *device = "/dev/audio";
	static unsigned char buf[65536];
	struct sigaction sa;
	double seconds = 0;
	uint64_t limit = UINT32_MAX - 44, len = 0;
	size_t want, chunk = 4096;
	unsigned int size, u;
	ssize_t n, k, m;
	int ch, bits = 16, chans = 1, rate = 44100, in, out, v;

	while ((ch = getopt(argc, argv, "b:d:r:st:")) != -1)
		switch (ch) {
		case 'b':
			bits = atoi(optarg);
			if (bits != 8 && bits != 16)
				errx(2, "8 or 16 bits");
			break;
		case 'd':
			device = optarg;
			break;
		case 'r':
			rate = atoi(optarg);
			break;
		case 's':
			chans = 2;
			break;
		case 't':
			if ((seconds = atof(optarg)) <= 0)
				usage();
			break;
		default:
			usage();
		}
	if (argc - optind != 1)
		usage();

	if ((in = open(device, O_RDONLY)) < 0)
		err(1, "%s", device);
	v = bits == 8 ? AFMT_U8 : AFMT_S16_LE;
	if (ioctl(in, SNDCTL_DSP_SETFMT, &v) == 0) {
		if (v != (bits == 8 ? AFMT_U8 : AFMT_S16_LE) ||
		    ioctl(in, SNDCTL_DSP_CHANNELS, &chans) != 0 ||
		    ioctl(in, SNDCTL_DSP_SPEED, &rate) != 0)
			errx(1, "%s: format not supported", device);
	} else if (errno == ENOTTY) {
		/* A driver from before the OSS interface. */
		u = chans - 1;
		if (ioctl(in, DSPIOMAX, &size) != 0 || size > sizeof(buf) ||
		    ioctl(in, DSPIOSIZE, &size) != 0 ||
		    ioctl(in, DSPIOSTEREO, &u) != 0)
			err(1, "%s", device);
		u = rate;
		v = ioctl(in, DSPIORATE, &u);
		u = bits;
		v |= ioctl(in, DSPIOBITS, &u);
		u = bits == 16;
		v |= ioctl(in, DSPIOSIGN, &u);
		if (v != 0)
			err(1, "%s", device);
		chunk = size;
	} else
		err(1, "%s", device);

	if ((out = open(argv[optind], O_WRONLY | O_CREAT | O_TRUNC, 0666)) < 0)
		err(1, "%s", argv[optind]);
	if (write_header(out, chans, rate, bits, 0) != 0)
		err(1, "%s", argv[optind]);

	memset(&sa, 0, sizeof(sa));
	sa.sa_handler = on_signal;
	sigaction(SIGINT, &sa, NULL);
	sigaction(SIGTERM, &sa, NULL);
	sigaction(SIGHUP, &sa, NULL);

	if (seconds > 0 && seconds * rate * chans * (bits / 8) < limit)
		limit = (uint64_t)(seconds * rate) * chans * (bits / 8);
	else
		fprintf(stderr, "recording, Ctrl-C ends it\n");
	while (!stop && len < limit) {
		want = limit - len < chunk ? limit - len : chunk;
		if ((n = read(in, buf, want)) < 0) {
			if (errno == EINTR)
				continue;
			warn("%s", device);
			break;
		}
		if (n == 0)
			break;
		for (k = 0; k < n; k += m)
			if ((m = write(out, buf + k, n - k)) < 0) {
				if (errno != EINTR)
					err(1, "%s", argv[optind]);
				m = 0;
			}
		len += n;
	}
	/* Now the length is known (unless this is a pipe). */
	if (lseek(out, 0, SEEK_SET) == 0 &&
	    write_header(out, chans, rate, bits, len) != 0)
		err(1, "%s", argv[optind]);
	if (close(out) != 0)
		err(1, "%s", argv[optind]);
	return 0;
}
