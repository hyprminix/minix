/*
 * mixer - how loud the sound is, and where it goes.
 */

#include <sys/types.h>
#include <sys/ioctl.h>
#include <sys/soundcard.h>

#include <err.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static const char *const names[SOUND_MIXER_NRDEVICES] = SOUND_DEVICE_NAMES;
static int fd;

static __dead void
usage(void)
{
	fprintf(stderr, "usage: mixer [-f device] "
	    "[control [[+|-]volume[:volume] | mute | unmute | toggle]]\n"
	    "       mixer [-f device] out [name | next]\n"
	    "       mixer [-f device] -s | -r file\n");
	exit(2);
}

static int
get(unsigned long request)
{
	int v;

	if (ioctl(fd, request, &v) != 0)
		err(1, "reading the mixer");
	return v;
}

static void
show(int dev)
{
	int v = get(MIXER_READ(dev));

	printf("%-4s %3d:%-3d%s\n", names[dev], v & 0xff, (v >> 8) & 0xff,
	    get(SOUND_MIXER_READ_MUTE) & 1 << dev ? " muted" : "");
}

/* A number, or a change of the present one. */
static int
value(const char **s, int now)
{
	char *end;
	long v = strtol(*s, &end, 10);

	if (end == *s)
		usage();
	if (**s == '+' || **s == '-')
		v += now;
	*s = end;
	return v < 0 ? 0 : v > 100 ? 100 : v;
}

static int
by_name(const char *name)
{
	int dev, devs = get(SOUND_MIXER_READ_DEVMASK);

	for (dev = 0; dev < SOUND_MIXER_NRDEVICES; dev++)
		if (strcmp(name, names[dev]) == 0 && (devs & 1 << dev))
			return dev;
	return -1;
}

static void
set_mute(int dev, int on)
{
	int v = get(SOUND_MIXER_READ_MUTE);

	v = on ? v | 1 << dev : v & ~(1 << dev);
	if (ioctl(fd, SOUND_MIXER_WRITE_MUTE, &v) != 0)
		err(1, "%s", names[dev]);
}

static void
set_volume(int dev, const char *arg)
{
	const char *s = arg;
	int v = get(MIXER_READ(dev)), l, r;

	l = value(&s, v & 0xff);
	if (*s == ':')
		s++;
	else
		s = arg;
	r = value(&s, (v >> 8) & 0xff);
	if (*s != '\0')
		usage();
	v = l | r << 8;
	if (ioctl(fd, MIXER_WRITE(dev), &v) != 0)
		err(1, "%s", names[dev]);
}

/* ---- where the sound goes ----------------------------------------- */

static oss_mixer_enuminfo targets;

static const char *
target(int i)
{
	return targets.strings + targets.strindex[i];
}

static int
is_target(int i, const char *name)
{
	size_t n = strlen(name);

	return strncmp(target(i), name, n) == 0 &&
	    (target(i)[n] == ' ' || target(i)[n] == '\0');
}

static int
read_targets(void)
{
	return ioctl(fd, SNDCTL_DSP_GET_PLAYTGT_NAMES, &targets);
}

/* Returns -1 if there is no such target. */
static int
set_target(const char *name)
{
	int i;

	for (i = 0; i < targets.nvalues; i++)
		if (is_target(i, name))
			break;
	if (i == targets.nvalues)
		return -1;
	if (ioctl(fd, SNDCTL_DSP_SET_PLAYTGT, &i) != 0)
		err(1, "%s", name);
	return 0;
}

/* The target after the one in use; those without a screen are left out. */
static void
next_target(const char *now)
{
	char name[32];
	int i, k;

	for (i = 1; i < targets.nvalues - 1 && !is_target(i, now); i++)
		;
	for (k = 1; k < targets.nvalues; k++) {
		i = i % (targets.nvalues - 1) + 1;
		if (strstr(target(i), "(no screen)") == NULL)
			break;
	}
	snprintf(name, sizeof(name), "%.*s", (int)strcspn(target(i), " "),
	    target(i));
	set_target(name);
}

static void
output(const char *name)
{
	mixer_info mi;
	int i, now;

	if (read_targets() != 0)
		err(1, "out");
	if (ioctl(fd, SOUND_MIXER_INFO, &mi) != 0)
		err(1, "reading the mixer");
	if (name != NULL && strcmp(name, "next") == 0)
		next_target(mi.handle);
	else if (name != NULL && set_target(name) != 0)
		errx(1, "%s: no such output", name);

	if (ioctl(fd, SOUND_MIXER_INFO, &mi) != 0 ||
	    ioctl(fd, SNDCTL_DSP_GET_PLAYTGT, &now) != 0)
		err(1, "reading the mixer");
	for (i = 0; i < targets.nvalues; i++)
		printf("%c%c %s\n", i == now ? '*' : ' ',
		    i > 0 && is_target(i, mi.handle) ? '>' : ' ', target(i));
}

/* ---- all of it in a file ------------------------------------------ */

static void
save(const char *file)
{
	char tmp[1024];
	FILE *f;
	int dev, devs = get(SOUND_MIXER_READ_DEVMASK), v, now;

	if (snprintf(tmp, sizeof(tmp), "%s.new", file) >= (int)sizeof(tmp))
		errx(1, "%s: name too long", file);
	if ((f = fopen(tmp, "w")) == NULL)
		err(1, "%s", tmp);
	for (dev = 0; dev < SOUND_MIXER_NRDEVICES; dev++) {
		if (!(devs & 1 << dev))
			continue;
		v = get(MIXER_READ(dev));
		fprintf(f, "%s %d:%d\n%s %s\n", names[dev], v & 0xff,
		    (v >> 8) & 0xff, names[dev],
		    get(SOUND_MIXER_READ_MUTE) & 1 << dev ? "mute" : "unmute");
	}
	if (read_targets() == 0 &&
	    ioctl(fd, SNDCTL_DSP_GET_PLAYTGT, &now) == 0)
		fprintf(f, "out %.*s\n", (int)strcspn(target(now), " "),
		    target(now));
	if (fflush(f) != 0 || fsync(fileno(f)) != 0 || fclose(f) != 0 ||
	    rename(tmp, file) != 0)
		err(1, "%s", file);
}

/* What is not there any more is left out: the hardware may be another. */
static void
restore(const char *file)
{
	char l[200], name[100], arg[100];
	FILE *f;
	int dev;

	if ((f = fopen(file, "r")) == NULL)
		err(1, "%s", file);
	if (read_targets() != 0)
		targets.nvalues = 0;
	while (fgets(l, sizeof(l), f) != NULL) {
		if (sscanf(l, "%99s %99s", name, arg) != 2)
			continue;
		if (strcmp(name, "out") == 0)
			(void)set_target(arg);
		else if ((dev = by_name(name)) < 0)
			continue;
		else if (strcmp(arg, "mute") == 0 || strcmp(arg, "unmute") == 0)
			set_mute(dev, arg[0] == 'm');
		else if (arg[0] >= '0' && arg[0] <= '9')
			set_volume(dev, arg);
	}
	fclose(f);
}

int
main(int argc, char **argv)
{
	const char *device = "/dev/mixer", *to = NULL, *from = NULL, *s;
	int ch, dev, devs;

	while ((ch = getopt(argc, argv, "f:r:s:")) != -1)
		switch (ch) {
		case 'f':
			device = optarg;
			break;
		case 'r':
			from = optarg;
			break;
		case 's':
			to = optarg;
			break;
		default:
			usage();
		}
	argc -= optind;
	argv += optind;
	if (argc > 2 || ((from || to) && argc > 0) || (from && to))
		usage();
	if ((fd = open(device, O_RDWR)) < 0)
		err(1, "%s", device);
	if (from != NULL) {
		restore(from);
		return 0;
	}
	if (to != NULL) {
		save(to);
		return 0;
	}

	if (argc == 0) {
		devs = get(SOUND_MIXER_READ_DEVMASK);
		for (dev = 0; dev < SOUND_MIXER_NRDEVICES; dev++)
			if (devs & 1 << dev)
				show(dev);
		return 0;
	}
	if (strcmp(argv[0], "out") == 0) {
		output(argv[1]);
		return 0;
	}
	if ((dev = by_name(argv[0])) < 0)
		errx(1, "%s: no such control", argv[0]);
	if (argc == 2) {
		s = argv[1];
		if (strcmp(s, "mute") == 0)
			set_mute(dev, 1);
		else if (strcmp(s, "unmute") == 0)
			set_mute(dev, 0);
		else if (strcmp(s, "toggle") == 0)
			set_mute(dev,
			    !(get(SOUND_MIXER_READ_MUTE) & 1 << dev));
		else
			set_volume(dev, s);
	}
	show(dev);
	return 0;
}
