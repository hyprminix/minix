/* Test the sound: the OSS interface of /dev/audio and /dev/mixer.
 *
 * Needs an Intel HD Audio controller (QEMU: -device intel-hda -device
 * hda-duplex); without one there is nothing to test.  It can be heard.
 */
#include <sys/types.h>
#include <sys/ioctl.h>
#include <sys/soundcard.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <minix/sandbox.h>

#include "common.h"

int max_error = 5;

#define RATE	48000

static int16_t sound[2 * RATE];		/* a second */

static double
now(void)
{
	struct timeval tv;

	gettimeofday(&tv, NULL);
	return tv.tv_sec + tv.tv_usec / 1e6;
}

static int
set(int fd, unsigned long request, int v)
{

	if (ioctl(fd, request, &v) != 0)
		e(1);
	return v;
}

static int
open_sound(int flags, int frag)
{
	int fd;

	if ((fd = open("/dev/audio", flags)) < 0)
		e(2);
	if (set(fd, SNDCTL_DSP_SETFMT, AFMT_S16_LE) != AFMT_S16_LE) e(3);
	if (set(fd, SNDCTL_DSP_CHANNELS, 2) != 2) e(4);
	if (set(fd, SNDCTL_DSP_SPEED, RATE) != RATE) e(5);
	if (frag != 0)
		(void)set(fd, SNDCTL_DSP_SETFRAGMENT, frag);
	return fd;
}

/* What a program asks for and what it gets. */
static void
test_format(void)
{
	audio_buf_info bi;
	int fd, v;

	subtest = 1;
	if ((fd = open("/dev/audio", O_WRONLY)) < 0) e(1);
	/* As always on a new open: 8000 Hz, 8 bits, one channel. */
	if (set(fd, SNDCTL_DSP_SPEED, 0) != 8000) e(2);
	if (set(fd, SNDCTL_DSP_SETFMT, AFMT_QUERY) != AFMT_U8) e(3);
	if (set(fd, SNDCTL_DSP_CHANNELS, 0) != 1) e(4);

	if (ioctl(fd, SNDCTL_DSP_GETFMTS, &v) != 0) e(5);
	if (!(v & AFMT_S16_LE) || !(v & AFMT_U8)) e(6);
	if (set(fd, SNDCTL_DSP_SETFMT, AFMT_MPEG) == AFMT_MPEG) e(7);
	if (set(fd, SNDCTL_DSP_CHANNELS, 6) != 2) e(8);
	if (set(fd, SNDCTL_DSP_STEREO, 0) != 0) e(9);
	if (set(fd, SNDCTL_DSP_CHANNELS, 0) != 1) e(10);
	if (set(fd, SNDCTL_DSP_SPEED, 44100) != 44100) e(11);
	if (set(fd, SNDCTL_DSP_SPEED, 1) < 1000) e(12);
	if (set(fd, SNDCTL_DSP_SPEED, 10000000) > 1000000) e(13);

	/* Eight fragments of 4096 bytes. */
	(void)set(fd, SNDCTL_DSP_SPEED, RATE);
	(void)set(fd, SNDCTL_DSP_SETFRAGMENT, 8 << 16 | 12);
	if (ioctl(fd, SNDCTL_DSP_GETOSPACE, &bi) != 0) e(14);
	if (bi.fragsize != 4096 || bi.fragstotal != 8 || bi.fragments != 8 ||
	    bi.bytes != 32768) e(15);
	if (ioctl(fd, SNDCTL_DSP_GETISPACE, &bi) != -1) e(16);
	if (read(fd, &v, sizeof(v)) != -1) e(17);
	errno = 0;
	if (ioctl(fd, TIOCGWINSZ, sound) != -1 || errno != ENOTTY) e(18);
	/* Silly wishes are no reason to fall over. */
	for (v = -1; v < 70; v++) {
		int x = v << 16 | (v & 0xff);

		if (ioctl(fd, SNDCTL_DSP_SETFRAGMENT, &x) != 0) e(19);
		if (ioctl(fd, SNDCTL_DSP_GETOSPACE, &bi) != 0) e(20);
		if (bi.fragstotal < 2 || bi.bytes <= 0 ||
		    bi.fragsize * bi.fragstotal != bi.bytes) e(21);
	}
	if (close(fd) != 0) e(22);
}

/* A second of sound takes a second, and we are told how far it is. */
static void
test_time(void)
{
	oss_count_t oc;
	audio_errinfo ei;
	double t;
	int fd, d, d2;

	subtest = 2;
	fd = open_sound(O_WRONLY, 0);
	t = now();
	if (write(fd, sound, sizeof(sound)) != sizeof(sound)) e(1);
	if (now() - t < 0.4 || now() - t > 1.1) e(2);
	if (ioctl(fd, SNDCTL_DSP_GETODELAY, &d) != 0) e(3);
	if (d <= 0 || d > (int)sizeof(sound) / 2) e(4);
	usleep(50000);
	if (ioctl(fd, SNDCTL_DSP_GETODELAY, &d2) != 0) e(5);
	if (d2 >= d) e(6);
	if (ioctl(fd, SNDCTL_DSP_GETERROR, &ei) != 0) e(7);
	if (ei.play_underruns != 0) e(8);
	if (ioctl(fd, SNDCTL_DSP_SYNC, NULL) != 0) e(9);
	t = now() - t;
	if (t < 0.95 || t > 1.5) e(10);
	if (ioctl(fd, SNDCTL_DSP_GETODELAY, &d) != 0) e(11);
	if (d != 0) e(12);
	if (ioctl(fd, SNDCTL_DSP_CURRENT_OPTR, &oc) != 0) e(13);
	if (oc.samples != RATE || oc.fifo_samples != 0) e(14);
	/* Once more, but stop it. */
	t = now();
	if (write(fd, sound, 20000) != 20000) e(15);
	if (ioctl(fd, SNDCTL_DSP_RESET, NULL) != 0) e(16);
	if (ioctl(fd, SNDCTL_DSP_SYNC, NULL) != 0) e(17);
	if (now() - t > 0.1) e(18);
	/* Even a very short sound comes to its end. */
	if (write(fd, sound, 40) != 40) e(19);
	if (ioctl(fd, SNDCTL_DSP_SYNC, NULL) != 0) e(20);
	if (close(fd) != 0) e(21);
}

static void
handler(int sig)
{

	(void)sig;
}

/* Without waiting, with poll(), and with a signal. */
static void
test_wait(void)
{
	struct sigaction sa;
	struct itimerval it;
	struct pollfd p;
	audio_buf_info bi;
	ssize_t n, all;
	pid_t pid;
	int fd, i;

	subtest = 3;
	fd = open_sound(O_WRONLY | O_NONBLOCK, 8 << 16 | 12);
	for (all = 0; (n = write(fd, sound, 3000)) > 0; all += n)
		if (all > 200000) e(1);
	if (n != -1 || errno != EAGAIN) e(2);
	if (all < 32768) e(3);
	p.fd = fd;
	p.events = POLLOUT;
	for (i = 0; i < 10; i++) {
		if (poll(&p, 1, 1000) != 1 || !(p.revents & POLLOUT)) e(4);
		if (ioctl(fd, SNDCTL_DSP_GETOSPACE, &bi) != 0) e(5);
		if (bi.fragments < 1) e(6);
		if (write(fd, sound, bi.bytes) != bi.bytes) e(7);
	}
	if (poll(&p, 1, 0) != 0) e(8);
	if (fcntl(fd, F_SETFL, 0) != 0) e(9);

	/* A signal ends a write that waits; what was taken is told. */
	memset(&sa, 0, sizeof(sa));
	sa.sa_handler = handler;
	sigaction(SIGALRM, &sa, NULL);
	memset(&it, 0, sizeof(it));
	it.it_value.tv_usec = 300000;
	setitimer(ITIMER_REAL, &it, NULL);
	n = write(fd, sound, sizeof(sound));
	if (n <= 0 || n >= (ssize_t)sizeof(sound)) e(10);
	if (ioctl(fd, SNDCTL_DSP_RESET, NULL) != 0) e(11);

	/* No other format while somebody waits in a write. */
	if ((pid = fork()) == -1) e(12);
	if (pid == 0) {
		n = write(fd, sound, sizeof(sound));
		exit(n != sizeof(sound));
	}
	usleep(200000);
	i = RATE / 2;
	if (ioctl(fd, SNDCTL_DSP_SPEED, &i) != -1 || errno != EBUSY) e(13);
	if (waitpid(pid, &i, 0) != pid || i != 0) e(14);
	if (set(fd, SNDCTL_DSP_SPEED, RATE / 2) != RATE / 2) e(15);
	if (close(fd) != 0) e(16);

	/* A large buffer of a slow sound: it would play on for a minute. */
	if ((fd = open("/dev/audio", O_WRONLY)) < 0) e(17);
	(void)set(fd, SNDCTL_DSP_SETFRAGMENT, 0x7fff << 16 | 12);
	if (ioctl(fd, SNDCTL_DSP_GETOSPACE, &bi) != 0) e(18);
	if (bi.bytes > 5 * 8000) e(19);
	if (close(fd) != 0) e(20);
}

/* Several programs at once: nobody waits for the others. */
static void
test_many(void)
{
	pid_t pid[4];
	double t = now();
	int i, fd, status, fds[100];

	subtest = 4;
	for (i = 0; i < 4; i++) {
		if ((pid[i] = fork()) == -1) e(1);
		if (pid[i] == 0) {
			fd = open_sound(O_WRONLY, 0);
			if (i & 1)
				(void)set(fd, SNDCTL_DSP_SPEED, RATE / 2);
			if (write(fd, sound, sizeof(sound) >> (i & 1)) !=
			    (ssize_t)sizeof(sound) >> (i & 1)) e(2);
			if (ioctl(fd, SNDCTL_DSP_SYNC, NULL) != 0) e(3);
			exit(errct != 0);
		}
	}
	for (i = 0; i < 4; i++)
		if (waitpid(pid[i], &status, 0) != pid[i] || status != 0) e(4);
	if (now() - t > 2.0) e(5);

	/* There is an end to it, and it can be used again after that. */
	for (i = 0; i < 100; i++)
		if ((fds[i] = open("/dev/audio", O_WRONLY)) < 0)
			break;
	if (i < 8 || i == 100 || errno != EBUSY) e(6);
	while (--i >= 0)
		if (close(fds[i]) != 0) e(7);
	if (close(open_sound(O_WRONLY, 0)) != 0) e(8);

	/* Killed while it plays. */
	for (i = 0; i < 40; i++) {
		if ((pid[0] = fork()) == -1) e(9);
		if (pid[0] == 0) {
			fd = open_sound(O_WRONLY, 0);
			for (;;)
				write(fd, sound, sizeof(sound));
		}
		usleep(20000);
		kill(pid[0], SIGKILL);
		if (waitpid(pid[0], &status, 0) != pid[0]) e(10);
	}
	usleep(300000);			/* they still play what they had */
	if (close(open_sound(O_WRONLY, 0)) != 0) e(11);
}

static void
test_record(void)
{
	struct pollfd p;
	double t;
	ssize_t n;
	size_t all;
	int fd, caps;

	subtest = 5;
	fd = open_sound(O_WRONLY, 0);
	if (ioctl(fd, SNDCTL_DSP_GETCAPS, &caps) != 0) e(1);
	close(fd);
	if (!(caps & DSP_CAP_INPUT)) {
		if (open("/dev/audio", O_RDONLY) != -1 || errno != ENXIO) e(2);
		return;
	}
	/* Half a second takes that long. */
	fd = open_sound(O_RDONLY, 0);
	t = now();
	for (all = 0; all < sizeof(sound) / 2; all += n)
		if ((n = read(fd, sound, 4096)) != 4096) {
			e(3);
			break;
		}
	t = now() - t;
	if (t < 0.4 || t > 0.8) e(4);
	if (write(fd, sound, 4) != -1) e(5);
	p.fd = fd;
	p.events = POLLIN;
	if (poll(&p, 1, 1000) != 1 || !(p.revents & POLLIN)) e(6);
	close(fd);

	/* Both at the same time. */
	fd = open_sound(O_RDWR, 0);
	memset(sound, 0, sizeof(sound));
	for (all = 0; all < 20; all++) {
		if (write(fd, sound, 4096) != 4096) e(7);
		if (read(fd, sound + 4096, 4096) != 4096) e(8);
	}
	close(fd);
}

static oss_mixer_enuminfo targets;

static void
test_mixer(void)
{
	int fd, fd2, devs, old, mute, v;

	subtest = 6;
	if ((fd = open("/dev/mixer", O_RDWR)) < 0) e(1);
	if (ioctl(fd, SOUND_MIXER_READ_DEVMASK, &devs) != 0) e(2);
	if (!(devs & SOUND_MASK_VOLUME)) e(3);
	if (ioctl(fd, SOUND_MIXER_READ_VOLUME, &old) != 0) e(4);
	if (ioctl(fd, SOUND_MIXER_READ_MUTE, &mute) != 0) e(5);
	v = 30 | 40 << 8;
	if (ioctl(fd, SOUND_MIXER_WRITE_VOLUME, &v) != 0) e(6);
	v = 0;
	if (ioctl(fd, SOUND_MIXER_READ_VOLUME, &v) != 0) e(7);
	if (v != (30 | 40 << 8)) e(8);
	if (set(fd, SOUND_MIXER_WRITE_VOLUME, 0xffff) != (100 | 100 << 8))
		e(9);
	if (set(fd, SOUND_MIXER_WRITE_MUTE, 1) != 1) e(10);
	if (set(fd, SOUND_MIXER_WRITE_MUTE, mute) != mute) e(11);
	if (set(fd, SOUND_MIXER_WRITE_VOLUME, old) != old) e(12);
	v = 0;
	if (ioctl(fd, SNDCTL_DSP_SPEED, &v) != -1) e(13);

	/* The volume of one program is its own. */
	fd2 = open_sound(O_WRONLY, 0);
	if (set(fd2, SNDCTL_DSP_SETPLAYVOL, 20 | 20 << 8) != (20 | 20 << 8))
		e(14);
	if (ioctl(fd, SOUND_MIXER_READ_VOLUME, &v) != 0 || v != old) e(15);
	close(fd2);
	fd2 = open_sound(O_WRONLY, 0);
	if (ioctl(fd2, SNDCTL_DSP_GETPLAYVOL, &v) != 0) e(16);
	if (v != (100 | 100 << 8)) e(17);

	/* Where the sound goes: choose each, also while it plays. */
	if (ioctl(fd, SNDCTL_DSP_GET_PLAYTGT, &old) != 0) e(18);
	if (ioctl(fd, SNDCTL_DSP_GET_PLAYTGT_NAMES, &targets) != 0) e(19);
	if (targets.nvalues < 2 || targets.nvalues > OSS_ENUM_MAXVALUE) e(20);
	if (strcmp(targets.strings + targets.strindex[0], "auto") != 0) e(21);
	if (old < 0 || old >= targets.nvalues) e(22);
	if (write(fd2, sound, 20000) != 20000) e(23);
	for (v = 0; v < targets.nvalues; v++) {
		if (targets.strindex[v] < 0 ||
		    targets.strindex[v] >= (int)sizeof(targets.strings)) e(24);
		if (set(fd, SNDCTL_DSP_SET_PLAYTGT, v) != v) e(25);
		if (ioctl(fd, SNDCTL_DSP_GET_PLAYTGT, &devs) != 0) e(26);
		if (devs != v) e(27);
	}
	v = targets.nvalues;
	if (ioctl(fd, SNDCTL_DSP_SET_PLAYTGT, &v) != -1) e(28);
	v = -1;
	if (ioctl(fd, SNDCTL_DSP_SET_PLAYTGT, &v) != -1) e(29);
	if (set(fd, SNDCTL_DSP_SET_PLAYTGT, old) != old) e(30);
	if (ioctl(fd2, SNDCTL_DSP_SYNC, NULL) != 0) e(31);
	close(fd2);
	close(fd);
}

/*
 * In a sandbox that allows it, a process may play, but neither record nor change
 * the volume or the output for everybody.
 */
static void
sandboxed(int mixer)
{
	struct sandbox_rule rule;
	audio_buf_info info;
	int fd, v;

	rule.path = "/dev/audio";
	rule.access = SANDBOX_WRITE;
	if (sandbox_enter(&rule, 1, 0) != 0) e(10);

	if (open("/dev/audio", O_RDONLY) != -1 || errno != EACCES) e(11);
	if (open("/dev/audio", O_RDWR) != -1 || errno != EACCES) e(12);
	if (open("/dev/mixer", O_RDONLY) != -1 || errno != ENOENT) e(13);

	fd = open_sound(O_WRONLY, 4 << 16 | 12);
	if (ioctl(fd, SNDCTL_DSP_GETOSPACE, &info) != 0) e(14);
	if (info.fragsize != 4096) e(15);
	if (write(fd, sound, 4096) != 4096) e(16);
	if (ioctl(fd, SNDCTL_DSP_GETODELAY, &v) != 0) e(17);
	if (ioctl(fd, SNDCTL_DSP_SYNC, NULL) != 0) e(18);
	if (ioctl(fd, SNDCTL_DSP_HALT, NULL) != 0) e(19);

	v = 0;
	if (ioctl(fd, SNDCTL_DSP_SET_PLAYTGT, &v) != -1 || errno != EPERM)
		e(20);
	if (ioctl(mixer, SOUND_MIXER_READ_VOLUME, &v) != 0) e(21);
	if (ioctl(mixer, SOUND_MIXER_WRITE_VOLUME, &v) != -1 ||
	    errno != EPERM) e(22);
	close(fd);
}

static void
test_sandbox(void)
{
	pid_t pid;
	int mixer, status;

	subtest = 7;
	if ((mixer = open("/dev/mixer", O_RDWR)) < 0) e(1);
	if ((pid = fork()) < 0) e(2);
	if (pid == 0) {
		errct = 0;
		sandboxed(mixer);
		_exit(errct > 0);
	}
	if (waitpid(pid, &status, 0) != pid) e(3);
	if (status != 0) e(4);
	close(mixer);
}

int
main(int argc, char **argv)
{
	int fd, i, m = 0xFFFF;

	start(136);
	if (argc == 2)
		m = atoi(argv[1]);

	if ((fd = open("/dev/audio", O_WRONLY)) < 0) {
		/* No hardware, or no driver running. */
		if (errno != ENXIO && errno != ENOENT && errno != EIO) e(1);
		quit();
	}
	close(fd);

	/* A soft tone of 375 Hz. */
	for (i = 0; i < RATE; i++)
		sound[2 * i] = sound[2 * i + 1] =
		    (i % 128 < 64 ? i % 128 : 128 - i % 128) * 64 - 2048;

	if (m & 01) test_format();
	if (m & 02) test_time();
	if (m & 04) test_wait();
	if (m & 010) test_many();
	if (m & 020) test_record();
	if (m & 040) test_mixer();
	if (m & 0100) test_sandbox();

	quit();
}
