/*
 * Tests of the parts of the hda driver that need no hardware.  Runs on the
 * build machine (test/run.sh) as well as on MINIX.
 *   test mix                  formats, rates, volumes
 *   test codec FILE OUT... -- IN... -- HDMI...
 *                             a codec as Linux shows it in
 *                             /proc/asound/card0/codec#0, and the pins that
 *                             should be used.  VENDOR=<hex> in the environment
 *                             makes it one of somebody else.
 */
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/soundcard.h>

#include "../hdareg.h"
#include "../codec.h"
#include "../mix.h"

static int bad;

static void
check(int ok, const char *what)
{
	printf("%s %s\n", ok ? "ok  " : "FAIL", what);
	bad += !ok;
}

/* ---- mixer -------------------------------------------------------- */

/* Level of a tone in x (stereo, channel ch), and of all that is not it. */
static void
tone(const float *x, int n, int ch, double f, double *level, double *rest)
{
	double s = 0, c = 0, e = 0, ss = 0, cc = 0, sc = 0, xs = 0, xc = 0;
	double a, d;
	int i;

	/* The best fit of both, whatever part of a period n is. */

	for (i = 0; i < n; i++) {
		a = 2 * M_PI * f * i;
		xs += x[2 * i + ch] * sin(a);
		xc += x[2 * i + ch] * cos(a);
		ss += sin(a) * sin(a);
		cc += cos(a) * cos(a);
		sc += sin(a) * cos(a);
	}
	d = ss * cc - sc * sc;
	s = (xs * cc - xc * sc) / d;
	c = (xc * ss - xs * sc) / d;
	for (i = 0; i < n; i++) {
		a = 2 * M_PI * f * i;
		a = x[2 * i + ch] - s * sin(a) - c * cos(a);
		e += a * a;
	}
	*level = sqrt(s * s + c * c);
	*rest = sqrt(2 * e / n);
}

static void
put_sample(uint8_t *p, int fmt, double v)
{
	int16_t s = lrint(v * 32767);
	int32_t l = lrint(v * 2147483000.0);
	float f = v;

	switch (fmt) {
	case AFMT_U8: *p = lrint(v * 127) + 128; break;
	case AFMT_S16_LE: memcpy(p, &s, 2); break;
	case AFMT_S16_BE: p[0] = s >> 8; p[1] = s; break;
	case AFMT_S32_LE: memcpy(p, &l, 4); break;
	case AFMT_FLOAT: memcpy(p, &f, 4); break;
	}
}

static double
get_sample(const uint8_t *p, int fmt)
{
	int16_t s;
	int32_t l;
	float f;

	switch (fmt) {
	case AFMT_U8: return (*p - 128) / 128.0;
	case AFMT_S16_LE: memcpy(&s, p, 2); return s / 32768.0;
	case AFMT_S16_BE: return (int16_t)(p[0] << 8 | p[1]) / 32768.0;
	case AFMT_S32_LE: memcpy(&l, p, 4); return l / 2147483648.0;
	default: memcpy(&f, p, 4); return f;
	}
}

static void
play(int fmt, int chans, int rate, double hz, double want, double noise)
{
	struct format f = { fmt, chans, rate };
	struct resampler rs = { 0 };
	struct ring r = { 0 };
	static float bus[2 * 48000];
	int i, n = rate, sb = fmt_bytes(fmt), fb = sb * chans;
	double l, e, l2, e2;
	size_t got, all = 0;
	char s[200];

	r.size = (n + 1000) * fb;
	r.buf = malloc(r.size);
	r.rd = r.wr = 7 * fb;
	for (i = 0; i < n; i++, r.wr += fb) {
		put_sample(&r.buf[r.wr % r.size], fmt,
		    0.5 * sin(2 * M_PI * hz * i / rate));
		if (chans == 2)
			put_sample(&r.buf[r.wr % r.size + sb], fmt, 0);
	}
	rs_init(&rs, rate, HW_RATE);
	memset(bus, 0, sizeof(bus));
	for (i = 0; i < 48000; i += got) {
		got = 48000 - i < 256 ? 48000 - i : 256;
		all += mix_play(&f, &rs, &r, bus + 2 * i, got, 1, 0.5);
	}
	tone(bus + 2 * 2000, 44000, 0, hz / HW_RATE, &l, &e);
	tone(bus + 2 * 2000, 44000, 1, hz / HW_RATE, &l2, &e2);
	snprintf(s, sizeof(s), "play fmt %x chans %d rate %d %.0f Hz: "
	    "level %.4f, rest %.1f dB, right %.4f, frames %zu", fmt, chans,
	    rate, hz, l, 20 * log10(e / 0.5 + 1e-9), l2, all);
	check(fabs(l - 0.5 * want) < 0.01 && 20 * log10(e / 0.5 + 1e-9) < noise
	    && fabs(l2 - (chans == 1 ? 0.25 * want : 0)) < 0.01 &&
	    all >= 47900, s);
	rs_free(&rs);
	free(r.buf);
}

static void
record(int fmt, int chans, int rate, double hz, double noise)
{
	struct format f = { fmt, chans, rate };
	struct resampler rs = { 0 };
	struct ring r = { 0 };
	static int16_t in[2 * 48000];
	static float x[2 * 200000];
	int i, n, sb = fmt_bytes(fmt), fb = sb * chans;
	size_t lost = 0;
	double l, e;
	char s[200];

	for (i = 0; i < 48000; i++) {
		in[2 * i] = lrint(16000 * sin(2 * M_PI * hz * i / HW_RATE));
		in[2 * i + 1] = chans == 1 ? in[2 * i] : 0;
	}
	r.size = (rate + 100) * fb;
	r.buf = malloc(r.size);
	rs_init(&rs, HW_RATE, rate);
	for (i = 0; i < 48000; i += 128)
		lost += mix_record(&f, &rs, &r, in + 2 * i, 128, 1, 1);
	n = r.wr / fb;
	for (i = 0; i < n; i++)
		x[2 * i] = get_sample(&r.buf[i * fb], fmt);
	tone(x + 2 * 200, n - 400, 0, hz / rate, &l, &e);
	snprintf(s, sizeof(s), "record fmt %x chans %d rate %d %.0f Hz: "
	    "level %.4f, rest %.1f dB, %d frames, lost %zu", fmt, chans, rate,
	    hz, l, 20 * log10(e / 0.49 + 1e-9), n, lost);
	check(fabs(l - 16000 / 32768.0) < 0.01 &&
	    20 * log10(e / 0.49 + 1e-9) < noise && abs(n - rate) <= 1 &&
	    lost == 0, s);
	rs_free(&rs);
	free(r.buf);
}

static void
test_mix(void)
{
	static const int fmts[] = { AFMT_U8, AFMT_S16_LE, AFMT_S16_BE,
	    AFMT_S32_LE, AFMT_FLOAT };
	static const int rates[] = { 4000, 8000, 11025, 16000, 22050, 32000,
	    44100, 47999, 48000, 88200, 96000, 176400, 192000 };
	struct format f = { AFMT_FLOAT, 1, 48000 };
	struct resampler rs = { 0 };
	struct ring r = { 0 };
	float nan[4] = { NAN, INFINITY, 1e30f, 0.25f }, bus[8] = { 0 };
	float loud[4] = { 3, -3, 0.5f, -0.5f };
	int16_t out[8];
	size_t i, j;

	for (i = 0; i < 5; i++)
		for (j = 1; j <= 2; j++) {
			double q = fmts[i] == AFMT_U8 ? -40 : -85;

			play(fmts[i], j, 44100, 1000, 1, q > -50 ? q : -70);
			play(fmts[i], j, 48000, 1000, 1, q);
			record(fmts[i], j, 44100, 1000, q > -50 ? q : -70);
			record(fmts[i], j, 48000, 1000, q);
		}
	for (i = 0; i < sizeof(rates) / sizeof(rates[0]); i++) {
		play(AFMT_S16_LE, 2, rates[i], 440, 1, -70);
		play(AFMT_S16_LE, 2, rates[i], rates[i] >= 44100 ? 17000 :
		    rates[i] * 0.38, 1, -65);
		record(AFMT_S16_LE, 2, rates[i], 440, -65);
	}
	/* What 48000 samples a second cannot carry must not come back. */
	play(AFMT_S16_LE, 2, 96000, 40000, 0, -65);
	play(AFMT_S16_LE, 2, 192000, 70000, 0, -65);

	r.buf = (uint8_t *)nan;
	r.size = r.wr = sizeof(nan);
	rs_init(&rs, 48000, 48000);
	i = mix_play(&f, &rs, &r, bus, 4, 1, 1);
	check(i == 4 && bus[0] == 0 && bus[2] == 0 && bus[4] == 0 &&
	    bus[6] == 0.25f, "not a number is silence");
	mix_out(loud, out, 2, 1, 1);
	check(out[0] == 32767 && out[1] == -32768 && out[2] == 16384 &&
	    out[3] == -16384, "too loud is cut, not turned over");
	check(mix_gain(100) == 1 && mix_gain(0) == 0 && mix_gain(500) == 1 &&
	    mix_gain(-3) == 0 && mix_gain(50) == 0.25f, "volumes");
}

/* ---- codecs ------------------------------------------------------- */

static struct node {
	int there;
	uint32_t caps, pincap, defcfg, ampin, ampout;
	int nconn, conn[64];
	int pinctl, sel, stream, eapd, amp[2][16], fmt;
	int digital, chans, dipidx, xmit, sink, ca;
	uint8_t dip[32];
} node[256];
static uint32_t vendor;
static int afg = 1, plug[256];
static long cmds;
/* A screen called "Test TV" that takes one format. */
static const uint8_t eld[] = { 0x10, 0, 7, 0, 0x67, 0x10, 0, 1, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 'T', 'e', 's', 't', ' ', 'T', 'V', 9, 7, 7, 0, 0 };

static uint32_t
command(void *arg, int nid, uint32_t verb)
{
	struct node *o = &node[nid];
	int v = verb >> 8, d = verb & 0xff, i, lo = 0, hi = 0;
	uint32_t r = 0;

	(void)arg;
	cmds++;
	if (verb >> 16 == V4_SET_FORMAT) {
		o->fmt = verb & 0xffff;
		return 0;
	}
	if (verb >> 16 == V4_SET_AMP) {
		if (verb & AMP_SET_OUT)
			o->amp[0][0] = verb & 0xff;
		if (verb & AMP_SET_IN)
			o->amp[1][(verb >> 8) & 15] = verb & 0xff;
		return 0;
	}
	for (i = 2; i < 256; i++)
		if (node[i].there) {
			lo = lo ? lo : i;
			hi = i;
		}
	switch (v) {
	case V_GET_PARAM:
		switch (d) {
		case P_VENDOR: return vendor;
		case P_NODES:
			return nid == 0 ? (uint32_t)afg << 16 | 1 :
			    (uint32_t)lo << 16 | (hi - lo + 1);
		case P_FG_TYPE: return 1;
		case P_WCAPS: return o->there ? o->caps : 0xf00000;
		case P_PINCAP: return o->pincap;
		case P_AMPIN: return o->ampin;
		case P_AMPOUT: return o->ampout;
		case P_CONNLEN: return o->nconn;
		}
		return 0;
	case V_GET_CONN_LIST:
		for (i = 0; i < 4 && d + i < o->nconn; i++)
			r |= (uint32_t)o->conn[d + i] << (8 * i);
		return r;
	case V_GET_DEFCFG: return o->defcfg;
	case V_GET_PINSENSE: return plug[nid] ? 0x80000000U : 0;
	case V_SET_CONN_SEL: o->sel = d; return 0;
	case V_SET_PINCTL: o->pinctl = d; return 0;
	case V_SET_STREAM: o->stream = d; return 0;
	case V_SET_EAPD: o->eapd = d; return 0;
	case V_SET_DIGITAL: o->digital = d; return 0;
	case V_SET_CHAN_COUNT: o->chans = d; return 0;
	case V_SET_DIP_INDEX: o->dipidx = d; return 0;
	case V_SET_DIP_DATA: o->dip[o->dipidx++ & 31] = d; return 0;
	case V_SET_DIP_XMIT: o->xmit = d; return 0;
	case V_GET_DIP_SIZE:
		return plug[nid] && d == DIP_SIZE_ELD ? sizeof(eld) : 0;
	case V_GET_ELD:
		return plug[nid] && d < (int)sizeof(eld) ?
		    ELD_VALID | eld[d] : 0;
	case V_ATI_SET_CA: o->ca = d; return 0;
	case V_ATI_SET_SINK_INDEX: o->sink = d; return 0;
	case V_ATI_GET_SPEAKERS: return plug[nid] ? 0x101 : 0;
	case V_ATI_GET_SINK:
		return !plug[nid] ? 0 : o->sink == ATI_SINK_NAME_LEN ? 7 :
		    o->sink >= ATI_SINK_NAME && o->sink < ATI_SINK_NAME + 7 ?
		    (uint8_t)"Test TV"[o->sink - ATI_SINK_NAME] : 0;
	}
	return 0;
}

static void
load(const char *file)
{
	FILE *f = fopen(file, "r");
	char l[1000], *p;
	int nid = 0, conn = 0, in = 0;
	unsigned a, b, c, d;

	if (f == NULL) {
		perror(file);
		exit(1);
	}
	memset(node, 0, sizeof(node));
	memset(plug, 0, sizeof(plug));
	while (fgets(l, sizeof(l), f) != NULL) {
		if (sscanf(l, "Vendor Id: %x", &a) == 1)
			vendor = a;
		else if (sscanf(l, "Node %x [%*[^]]] wcaps %x", &a, &b) == 2) {
			nid = a;
			node[nid].there = 1;
			node[nid].caps = b;
			node[nid].sel = -1;
		} else if ((p = strstr(l, "Amp-In caps: ofs")) != NULL ||
		    (p = strstr(l, "Amp-Out caps: ofs")) != NULL) {
			if (sscanf(strchr(p, ':'), ": ofs=%x, nsteps=%x, "
			    "stepsize=%x, mute=%x", &a, &b, &c, &d) == 4) {
				a |= b << 8 | c << 16 | d << 31;
				in = p[4] == 'I';
				if (in)
					node[nid].ampin = a;
				else
					node[nid].ampout = a;
			}
		} else if (sscanf(l, " Pincap %x", &a) == 1)
			node[nid].pincap = a;
		else if (sscanf(l, " Pin Default %x", &a) == 1)
			node[nid].defcfg = a;
		else if (sscanf(l, " Connection: %u", &a) == 1)
			conn = a;
		else if (conn > 0) {
			for (p = l; (p = strstr(p, "0x")) != NULL; p += 2)
				node[nid].conn[node[nid].nconn++] =
				    strtol(p, NULL, 16);
			conn = 0;
		}
	}
	fclose(f);
}

/* Follow the sound back from a pin.  Returns the converter, or 0. */
static int
heard(int nid, int depth)
{
	struct node *o = &node[nid];
	int i, r, type = W_TYPE(o->caps), from = 0;

	if (depth > 10)
		return 0;
	if ((o->caps & WC_AMPOUT) && (o->amp[0][0] & 0x80) &&
	    (o->ampout >> 31))
		return 0;
	if (type == WT_DAC)
		return o->stream == 1 << 4 && o->fmt == FMT_48K_S16_2 ? nid : 0;
	if (type == WT_MIXER) {
		for (i = 0; i < o->nconn; i++)
			if (!(o->amp[1][i] & 0x80) &&
			    (r = heard(o->conn[i], depth + 1)) != 0)
				from = r;
		return from;
	}
	i = o->nconn > 1 ? o->sel : 0;
	return i < 0 || i >= o->nconn ? 0 : heard(o->conn[i], depth + 1);
}

static struct codec cod;

static int
set_is(const char *what, int want[], int n)
{
	int i, k, ok = 1, got = 0;

	for (i = 0; i < 256; i++) {
		int on = node[i].there && W_TYPE(node[i].caps) == WT_PIN &&
		    (node[i].pinctl & PINCTL_OUT) && heard(i, 0);

		got += on;
		for (k = 0; k < n && want[k] != i; k++)
			;
		if (on != (k < n))
			ok = 0;
	}
	printf("%s %s: heard on %d of %d pins\n", ok ? "ok  " : "FAIL", what,
	    got, n);
	bad += !ok;
	return ok;
}

/* Exactly one of the HDMI pins gets everything that it needs; 0: none. */
static int
hdmi_plays(int pin)
{
	int i, sum, on;

	for (i = 0; i < cod.nhdmi; i++) {
		struct node *p = &node[cod.hdmi[i].pin];
		struct node *d = &node[cod.hdmi[i].dac];

		on = (p->pinctl & PINCTL_OUT) && d->stream == 1 << 4 &&
		    d->fmt == FMT_48K_S16_2 && d->digital == 1 && d->chans == 1;
		if (on && vendor >> 16 != VID_ATI) {
			for (sum = on = 0; on < 32; on++)
				sum += p->dip[on];
			on = p->xmit == DIP_XMIT_ON && p->dip[0] == 0x84 &&
			    (sum & 0xff) == 0;
		}
		if (on != (cod.hdmi[i].pin == pin) ||
		    (!on && ((p->pinctl & PINCTL_OUT) || d->stream != 0)))
			return 0;
	}
	return 1;
}

static void
test_hdmi(int want[], int n)
{
	char s[100];
	int i, pin;

	check(cod.nhdmi == n, "number of HDMI outputs");
	for (i = 0; i < n && i < cod.nhdmi; i++) {
		pin = cod.hdmi[i].pin;
		snprintf(s, sizeof(s), "HDMI pin %02x", want[i]);
		check(pin == want[i], s);
		check(codec_look_hdmi(&cod, i, 0) == HDMI_NONE &&
		    cod.hdmi[i].name[0] == '\0', "  no screen");
		codec_play_hdmi(&cod, i, 1);
		check(hdmi_plays(pin), "  plays alone");
		plug[pin] = 1;
		node[pin].pinctl = 0;		/* as if it was switched off */
		check(codec_look_hdmi(&cod, i, 0) == HDMI_SOUND &&
		    strcmp(cod.hdmi[i].name, "Test TV") == 0,
		    "  a screen appears, and its name");
		check(hdmi_plays(pin), "  is set up again for it");
		plug[pin] = 0;
		check(codec_look_hdmi(&cod, i, 0) == HDMI_NONE,
		    "  the screen is gone");
	}
	codec_play_hdmi(&cod, -1, 0);
	check(hdmi_plays(0), "no HDMI output plays in the end");
}

static void
test_codec(int argc, char **argv)
{
	int want[32], n = 0, i, k, in[32], nin = 0, adcs, hp, spk[32], ns;
	int hdmi[32], nh = 0;
	char s[200];

	load(argv[0]);
	for (i = 1; i < argc && strcmp(argv[i], "--") != 0; i++)
		want[n++] = strtol(argv[i], NULL, 16);
	for (i++; i < argc && strcmp(argv[i], "--") != 0; i++)
		in[nin++] = strtol(argv[i], NULL, 16);
	for (i++; i < argc; i++)
		hdmi[nh++] = strtol(argv[i], NULL, 16);
	if (getenv("VENDOR") != NULL)
		vendor = strtoul(getenv("VENDOR"), NULL, 16);

	memset(&cod, 0, sizeof(cod));
	cod.cmd = command;
	cmds = 0;
	k = codec_probe(&cod);
	printf("%s: %08x, worth %d, %ld commands\n", argv[0], vendor, k, cmds);
	for (i = 0; i < cod.nout + cod.nin; i++) {
		struct jack *j = i < cod.nout ? &cod.out[i] :
		    &cod.in[i - cod.nout];
		printf("    %-3s pin %02x %-10s", i < cod.nout ? "out" : "in",
		    j->pin, codec_dev_name(j->dev));
		for (k = 0; k < j->n; k++)
			printf(" %02x", j->path[k]);
		printf("\n");
	}
	codec_start(&cod, 0, 2, FMT_48K_S16_2);
	set_is("no stream", want, 0);
	test_hdmi(hdmi, nh);
	if (n == 0) {
		check(cod.nout == 0, "no jacks or speakers");
		return;
	}
	codec_play(&cod, 1);
	set_is("nothing plugged in", want, n);

	/* Headphones turn the speakers off and on again. */
	for (hp = -1, ns = i = 0; i < cod.nout; i++) {
		if (cod.out[i].dev == DEV_HP)
			hp = cod.out[i].pin;
		if (cod.out[i].dev != DEV_SPEAKER)
			spk[ns++] = cod.out[i].pin;
	}
	if (hp > 0) {
		plug[hp] = 1;
		codec_poll(&cod);
		set_is("headphones in", spk, ns);
		plug[hp] = 0;
		codec_poll(&cod);
		set_is("headphones out again", want, n);
	}

	check(cod.nin == nin, "number of inputs");
	for (i = 0; i < nin; i++) {
		struct node *p = &node[in[i]];

		plug[in[i]] = 1;
		codec_poll(&cod);
		for (adcs = 0, k = 0; k < 256; k++)
			if (node[k].there && W_TYPE(node[k].caps) == WT_ADC &&
			    node[k].stream == 2 << 4)
				adcs++;
		snprintf(s, sizeof(s), "input %02x when plugged in, by one "
		    "converter", in[i]);
		check(cod.cur_in >= 0 && cod.in[cod.cur_in].pin == in[i] &&
		    (p->pinctl & PINCTL_IN) && adcs == 1, s);
		plug[in[i]] = 0;
	}
}

int
main(int argc, char **argv)
{
	if (argc == 2 && strcmp(argv[1], "mix") == 0)
		test_mix();
	else if (argc > 2 && strcmp(argv[1], "codec") == 0)
		test_codec(argc - 2, argv + 2);
	else
		return 2;
	printf("%d failed\n", bad);
	return bad != 0;
}
