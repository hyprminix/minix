/*
 * The codec side of the hda driver.  A codec is a graph of widgets:
 * converters (DAC, ADC), mixers, selectors and pins.  The firmware describes
 * in each pin what is connected to it.  For every output worth having a path
 * to a DAC is searched, all of them play the same stereo stream, and the
 * speakers are silent while headphones are plugged in.  For recording one
 * input is used at a time: the best one that is plugged in.
 *
 * HDMI and DisplayPort outputs, mostly in codecs of their own, have a
 * converter for each pin.  One of them plays at a time.  What screen is there,
 * and whether it takes sound, the codec only knows if the graphics card was
 * told to pass that on, which is up to the firmware or a display driver.
 *
 * There are no tables of models: a machine that needs more than its firmware
 * says (an amplifier behind a GPIO, for instance) stays silent.
 */

#include <string.h>

#include "hdareg.h"
#include "codec.h"

static uint32_t
param(struct codec *c, int nid, int p)
{
	uint32_t v = c->cmd(c->arg, nid, VERB(V_GET_PARAM, p));

	return v == 0xffffffffU ? 0 : v;
}

const char *
codec_dev_name(int dev)
{
	switch (dev) {
	case DEV_LINE_OUT:	return "line out";
	case DEV_SPEAKER:	return "speaker";
	case DEV_HP:		return "headphones";
	case DEV_LINE_IN:	return "line in";
	case DEV_AUX:		return "aux";
	case DEV_MIC:		return "microphone";
	default:		return "?";
	}
}

static struct widget *
widget(struct codec *c, int nid)
{
	return nid >= c->first && nid <= c->last ? &c->w[nid] : NULL;
}

static void
read_conns(struct codec *c, int nid, struct widget *w)
{
	uint32_t len, v = 0;
	int i, k, n, prev = 0, wide;

	if (!(w->caps & WC_CONN))
		return;
	len = param(c, nid, P_CONNLEN);
	wide = (len & 0x80) != 0;		/* 16-bit entries */
	n = len & 0x7f;
	for (i = 0; i < n; i++) {
		int per = wide ? 2 : 4, bits = wide ? 16 : 8, e, range;

		if (i % per == 0)
			v = c->cmd(c->arg, nid, VERB(V_GET_CONN_LIST, i));
		e = (v >> (i % per * bits)) & ((1 << bits) - 1);
		range = e >> (bits - 1);
		e &= (1 << (bits - 1)) - 1;
		if (e >= CODEC_WIDGETS)
			break;
		/* A range: all from the entry before up to this one. */
		for (k = range && prev ? prev + 1 : e;
		    k <= e && w->nconn < CODEC_CONNS; k++)
			w->conn[w->nconn++] = k;
		prev = e;
	}
}

/*
 * The shortest way from widget "from", against the flow of the sound, to
 * widget "to", or if that is 0 to any DAC.  Only mixers and selectors are
 * passed.  A widget that is on the way of another path keeps its input.
 */
static int
find_path(struct codec *c, int from, int to, struct jack *j)
{
	uint8_t queue[CODEC_WIDGETS], prev[CODEC_WIDGETS];
	uint8_t depth[CODEC_WIDGETS];
	int i, nid, x, type, head = 0, tail = 0;
	struct widget *w, *o;

	memset(depth, 0, sizeof(depth));	/* 0: not seen yet */
	memset(prev, 0, sizeof(prev));
	queue[tail++] = from;
	depth[from] = 1;
	while (head < tail) {
		nid = queue[head++];
		w = &c->w[nid];
		for (i = 0; i < w->nconn; i++) {
			x = w->conn[i];
			if (w->route >= 0 && i != w->route)
				continue;
			if ((o = widget(c, x)) == NULL || depth[x] != 0 ||
			    depth[nid] >= CODEC_DEPTH)
				continue;
			depth[x] = depth[nid] + 1;
			prev[x] = nid;
			type = W_TYPE(o->caps);
			if (to ? x == to : type == WT_DAC &&
			    !(o->caps & WC_DIGITAL)) {
				j->n = depth[x];
				for (i = j->n - 1; i >= 0; i--) {
					j->path[i] = x;
					x = prev[x];
				}
				return 1;
			}
			if (type == WT_MIXER || type == WT_SELECTOR)
				queue[tail++] = x;
		}
	}
	return 0;
}

/* Remember which inputs the paths of the outputs use. */
static void
set_routes(struct codec *c)
{
	struct widget *w;
	int i, k, n;

	for (i = 0; i < c->nout; i++) {
		struct jack *j = &c->out[i];

		for (k = 0; k + 1 < j->n; k++) {
			w = &c->w[j->path[k]];
			for (n = 0; n < w->nconn; n++)
				if (w->conn[n] == j->path[k + 1]) {
					w->route = n;
					break;
				}
		}
	}
}

static int
wanted_output(struct codec *c, int nid)
{
	struct widget *w = &c->w[nid], *o;
	int n, dev = DC_DEV(w->defcfg);

	if (W_TYPE(w->caps) != WT_PIN || (w->caps & WC_DIGITAL) ||
	    !(w->pincap & PC_OUT) || DC_PORT(w->defcfg) == PORT_NONE)
		return 0;
	if (dev == DEV_SPEAKER || dev == DEV_HP)
		return 1;
	if (dev != DEV_LINE_OUT)
		return 0;
	/* Of the jacks for surround sound only the front ones. */
	for (n = c->first; n <= c->last; n++) {
		o = &c->w[n];
		if (n != nid && W_TYPE(o->caps) == WT_PIN &&
		    DC_PORT(o->defcfg) != PORT_NONE &&
		    !(o->caps & WC_DIGITAL) &&
		    DC_DEV(o->defcfg) == DEV_LINE_OUT &&
		    DC_ASSOC(o->defcfg) == DC_ASSOC(w->defcfg) &&
		    DC_SEQ(o->defcfg) < DC_SEQ(w->defcfg))
			return 0;
	}
	return 1;
}

static int
wanted_input(struct widget *w)
{
	int dev = DC_DEV(w->defcfg);

	return W_TYPE(w->caps) == WT_PIN && !(w->caps & WC_DIGITAL) &&
	    (w->pincap & PC_IN) && DC_PORT(w->defcfg) != PORT_NONE &&
	    (dev == DEV_MIC || dev == DEV_LINE_IN || dev == DEV_AUX);
}

/*
 * Read the codec.  Returns how good it is for us, without the HDMI outputs:
 * 0 if nothing can be heard.
 */
int
codec_probe(struct codec *c)
{
	uint32_t v, ampin, ampout;
	struct widget *w;
	int i, n, fg, nfg;

	c->nout = c->nin = c->nhdmi = 0;
	c->cur_in = c->cur_hdmi = -1;
	c->afg = 0;
	c->vendor = param(c, 0, P_VENDOR);
	v = param(c, 0, P_NODES);
	fg = (v >> 16) & 0xff;
	nfg = v & 0xff;
	for (i = 0; i < nfg; i++)
		if ((param(c, fg + i, P_FG_TYPE) & 0xff) == FG_AUDIO) {
			c->afg = fg + i;
			break;
		}
	if (c->afg == 0)
		return 0;
	c->cmd(c->arg, c->afg, VERB(V_SET_POWER, 0));

	v = param(c, c->afg, P_NODES);
	c->first = (v >> 16) & 0xff;
	n = v & 0xff;
	if (c->first == 0 || n == 0 || c->first + n > CODEC_WIDGETS)
		return 0;
	c->last = c->first + n - 1;
	ampin = param(c, c->afg, P_AMPIN);
	ampout = param(c, c->afg, P_AMPOUT);

	for (n = c->first; n <= c->last; n++) {
		w = &c->w[n];
		memset(w, 0, sizeof(*w));
		w->route = -1;
		w->caps = param(c, n, P_WCAPS);
		if (w->caps & WC_AMPIN)
			w->ampin = w->caps & WC_AMPOVR ?
			    param(c, n, P_AMPIN) : ampin;
		if (w->caps & WC_AMPOUT)
			w->ampout = w->caps & WC_AMPOVR ?
			    param(c, n, P_AMPOUT) : ampout;
		if (W_TYPE(w->caps) == WT_PIN) {
			w->pincap = param(c, n, P_PINCAP);
			w->defcfg = c->cmd(c->arg, n, VERB(V_GET_DEFCFG, 0));
		}
		read_conns(c, n, w);
	}

	for (n = c->first; n <= c->last && c->nout < CODEC_JACKS; n++) {
		struct jack *j = &c->out[c->nout];

		if (!wanted_output(c, n))
			continue;
		memset(j, 0, sizeof(*j));
		j->pin = n;
		j->dev = DC_DEV(c->w[n].defcfg);
		j->on = -1;
		if (find_path(c, n, 0, j)) {
			c->nout++;
			set_routes(c);
		}
	}

	for (n = c->first; n <= c->last && c->nin < CODEC_JACKS; n++) {
		struct jack *j = &c->in[c->nin];

		if (!wanted_input(&c->w[n]))
			continue;
		memset(j, 0, sizeof(*j));
		j->pin = n;
		j->dev = DC_DEV(c->w[n].defcfg);
		for (i = c->first; i <= c->last; i++) {
			w = &c->w[i];
			if (W_TYPE(w->caps) == WT_ADC &&
			    !(w->caps & WC_DIGITAL) &&
			    find_path(c, i, n, j)) {
				c->nin++;
				break;
			}
		}
	}

	for (n = c->first; n <= c->last && c->nhdmi < CODEC_HDMI; n++) {
		struct hdmi *h = &c->hdmi[c->nhdmi];
		struct widget *o;

		w = &c->w[n];
		if (W_TYPE(w->caps) != WT_PIN || !(w->caps & WC_DIGITAL) ||
		    !(w->pincap & PC_OUT) || !(w->pincap & (PC_HDMI | PC_DP)) ||
		    DC_PORT(w->defcfg) == PORT_NONE)
			continue;
		for (i = 0; i < w->nconn; i++) {
			o = widget(c, w->conn[i]);
			if (o != NULL && W_TYPE(o->caps) == WT_DAC &&
			    (o->caps & WC_DIGITAL))
				break;
		}
		if (i == w->nconn)
			continue;
		memset(h, 0, sizeof(*h));
		h->pin = n;
		h->dac = w->conn[i];
		h->dp = !(w->pincap & PC_HDMI);
		c->nhdmi++;
	}

	return c->nout > 0 ? 2 + (c->nin > 0) : c->nin > 0;
}

/* ---- setting it up ------------------------------------------------ */

static void
amp(struct codec *c, int nid, int dir, int idx, uint32_t caps, int gain,
	int mute)
{
	uint32_t v = dir | AMP_SET_LR | AMP_SET_IDX(idx);

	if (gain > (int)AMP_STEPS(caps))
		gain = AMP_STEPS(caps);
	v |= gain;
	if (mute)
		v |= AMP_MUTE(caps) ? AMP_SET_MUTE : 0;
	c->cmd(c->arg, nid, VERB4(V4_SET_AMP, v));
}

static void
power(struct codec *c, int nid)
{
	if (c->w[nid].caps & WC_POWER)
		c->cmd(c->arg, nid, VERB(V_SET_POWER, 0));
}

/* Let widget nid take its sound from its input number idx, at 0 dB. */
static void
take(struct codec *c, int nid, int idx)
{
	struct widget *w = &c->w[nid];
	int i;

	if (w->nconn > 1 && W_TYPE(w->caps) != WT_MIXER)
		c->cmd(c->arg, nid, VERB(V_SET_CONN_SEL, idx));
	if (!(w->caps & WC_AMPIN) || W_TYPE(w->caps) == WT_PIN)
		return;
	if (W_TYPE(w->caps) == WT_ADC && w->nconn <= 1)
		idx = 0;
	for (i = 0; i < w->nconn && i < 16; i++)
		if (i != idx && W_TYPE(w->caps) == WT_MIXER)
			amp(c, nid, AMP_SET_IN, i, w->ampin, 0, 1);
	amp(c, nid, AMP_SET_IN, idx, w->ampin, AMP_OFFSET(w->ampin), 0);
}

static int
index_of(struct codec *c, int nid, int from)
{
	int i;

	for (i = 0; i < c->w[nid].nconn; i++)
		if (c->w[nid].conn[i] == from)
			return i;
	return 0;
}

/* Is there a plug in this pin?  No answer means no. */
static uint32_t
sense(struct codec *c, int pin)
{
	uint32_t v = c->cmd(c->arg, pin, VERB(V_GET_PINSENSE, 0));

	return v != 0xffffffffU && v >> 31;
}

static int
plugged(struct codec *c, struct jack *j)
{
	struct widget *w = &c->w[j->pin];

	if (DC_PORT(w->defcfg) == PORT_FIXED || !(w->pincap & PC_DETECT) ||
	    DC_NODETECT(w->defcfg))
		return 1;
	return sense(c, j->pin);
}

/* Does it say so itself, or do we only not know better? */
static int
detects(struct codec *c, struct jack *j)
{
	struct widget *w = &c->w[j->pin];

	return DC_PORT(w->defcfg) != PORT_FIXED && (w->pincap & PC_DETECT) &&
	    !DC_NODETECT(w->defcfg);
}

static void
output(struct codec *c, struct jack *j, int on)
{
	struct widget *w = &c->w[j->pin];

	if (j->on == on)
		return;
	j->on = on;
	if (w->caps & WC_AMPOUT)
		amp(c, j->pin, AMP_SET_OUT, 0, w->ampout,
		    AMP_OFFSET(w->ampout), !on);
	c->cmd(c->arg, j->pin, VERB(V_SET_PINCTL, !on ? 0 : PINCTL_OUT |
	    (j->dev == DEV_HP && (w->pincap & PC_HP) ? PINCTL_HP : 0)));
}

static void
input(struct codec *c, int n)
{
	struct jack *j;
	struct widget *w;
	int k, ctl;

	if (n == c->cur_in)
		return;
	/* Two converters must not talk on the same stream. */
	if (c->cur_in >= 0) {
		j = &c->in[c->cur_in];
		c->cmd(c->arg, j->path[0], VERB(V_SET_STREAM, 0));
		c->cmd(c->arg, j->pin, VERB(V_SET_PINCTL, 0));
	}
	c->cur_in = n;
	if (n < 0)
		return;
	j = &c->in[n];
	w = &c->w[j->pin];
	ctl = PINCTL_IN;
	if (j->dev == DEV_MIC)
		ctl |= w->pincap & PC_VREF_80 ? PINCTL_VREF_80 :
		    w->pincap & PC_VREF_50 ? PINCTL_VREF_50 : 0;
	c->cmd(c->arg, j->pin, VERB(V_SET_PINCTL, ctl));
	/* A microphone needs some of the gain of its pin. */
	if (w->caps & WC_AMPIN)
		amp(c, j->pin, AMP_SET_IN, 0, w->ampin,
		    AMP_OFFSET(w->ampin) + (j->dev == DEV_MIC), 0);
	for (k = j->n - 2; k >= 0; k--) {
		struct widget *x = &c->w[j->path[k]];

		power(c, j->path[k]);
		take(c, j->path[k], index_of(c, j->path[k], j->path[k + 1]));
		if (x->caps & WC_AMPOUT)
			amp(c, j->path[k], AMP_SET_OUT, 0, x->ampout,
			    AMP_OFFSET(x->ampout), 0);
	}
	c->cmd(c->arg, j->path[0], VERB(V_SET_STREAM, c->rec_tag << 4));
}

/* Is there anything that we know of that plays? */
int
codec_out_plugged(struct codec *c)
{
	int i;

	for (i = 0; i < c->nout; i++)
		if (plugged(c, &c->out[i]))
			return 1;
	return 0;
}

/* Look at the jacks.  Returns 1 if something has changed. */
int
codec_poll(struct codec *c)
{
	int i, best = -1, score = -1, hp = 0, changed = 0, old = c->cur_in;

	for (i = 0; i < c->nout; i++)
		if (c->out[i].dev == DEV_HP && detects(c, &c->out[i]) &&
		    plugged(c, &c->out[i]))
			hp = 1;
	for (i = 0; i < c->nout; i++) {
		int on = !(hp && c->out[i].dev == DEV_SPEAKER);

		changed |= c->out[i].on != on;
		output(c, &c->out[i], on);
	}

	for (i = 0; i < c->nin; i++) {
		struct jack *j = &c->in[i];
		int s;

		if (!plugged(c, j))
			s = 0;
		else if (j->dev == DEV_MIC)
			s = detects(c, j) ? 4 : 3;
		else
			s = detects(c, j) ? 2 : 1;
		if (s > score) {
			score = s;
			best = i;
		}
	}
	input(c, best);
	return changed || old != c->cur_in;
}

/* Let the analog outputs play the stream with this number; 0: none. */
void
codec_play(struct codec *c, int tag)
{
	int i;

	for (i = 0; i < c->nout; i++)
		c->cmd(c->arg, c->out[i].path[c->out[i].n - 1],
		    VERB(V_SET_STREAM, tag << 4));
}

/* ---- HDMI --------------------------------------------------------- */

/* The name of the screen and if it takes sound: from its ELD. */
static int
read_eld(struct codec *c, struct hdmi *h)
{
	uint32_t v;
	uint8_t eld[20 + 31];
	int i, n, ok;
	char *p = h->name;

	memset(eld, 0, sizeof(eld));
	if (c->vendor >> 16 == VID_ATI) {
		v = c->cmd(c->arg, h->pin, VERB(V_ATI_GET_SPEAKERS, 0));
		ok = v != 0xffffffffU && (v & 0x7f) != 0;
		c->cmd(c->arg, h->pin, VERB(V_ATI_SET_SINK_INDEX,
		    ATI_SINK_NAME_LEN));
		v = c->cmd(c->arg, h->pin, VERB(V_ATI_GET_SINK, 0));
		n = v > 18 ? 0 : v;
		for (i = 0; ok && i < n; i++) {
			c->cmd(c->arg, h->pin, VERB(V_ATI_SET_SINK_INDEX,
			    ATI_SINK_NAME + i));
			eld[20 + i] = c->cmd(c->arg, h->pin,
			    VERB(V_ATI_GET_SINK, 0));
		}
	} else {
		v = c->cmd(c->arg, h->pin, VERB(V_GET_DIP_SIZE, DIP_SIZE_ELD));
		n = v == 0xffffffffU ? 0 : v & 0xff;
		for (i = 0; i < n && i < (int)sizeof(eld); i++) {
			v = c->cmd(c->arg, h->pin, VERB(V_GET_ELD, i));
			if (v == 0xffffffffU || !(v & ELD_VALID))
				break;
			eld[i] = v;
		}
		ok = i > 20 && (eld[5] >> 4) != 0;	/* formats */
		n = i > 20 ? eld[4] & 0x1f : 0;
	}
	for (i = 0; i < n && i < (int)sizeof(h->name) - 1; i++)
		if (eld[20 + i] >= ' ' && eld[20 + i] < 127)
			*p++ = eld[20 + i];
	while (p > h->name && p[-1] == ' ')
		p--;
	*p = '\0';
	return ok;
}

/* What is at this output?  Returns HDMI_...  The name of a screen is read when
 * it appears; or now.
 */
int
codec_look_hdmi(struct codec *c, int n, int now)
{
	struct hdmi *h = &c->hdmi[n];
	int old = h->state;

	if (!sense(c, h->pin)) {
		h->state = HDMI_NONE;
		h->name[0] = '\0';
	} else if (now || old != HDMI_SOUND)
		h->state = read_eld(c, h) ? HDMI_SOUND : HDMI_MUTE;
	/* A screen that was off has forgotten. */
	if (n == c->cur_hdmi && old == HDMI_NONE && h->state != HDMI_NONE)
		codec_play_hdmi(c, n, -1);
	return h->state;
}

/* Tell the screen what comes: two channels, left and right. */
static void
info_frame(struct codec *c, struct hdmi *h)
{
	uint8_t f[14];
	int i, sum = 0;

	memset(f, 0, sizeof(f));
	f[0] = 0x84;			/* audio */
	/* NVIDIA wants it in the order of HDMI for both. */
	if (!h->dp || c->vendor >> 16 == VID_NVIDIA) {
		f[1] = h->dp ? 0x1b : 1;	/* version, length, checksum */
		f[2] = h->dp ? 0x11 << 2 : 10;
		f[4] = 1;		/* channels less one */
		for (i = 0; i < (int)sizeof(f); i++)
			sum += f[i];
		f[3] = -sum;
	} else {
		f[1] = 0x1b;
		f[2] = 0x11 << 2;
		f[3] = 1;
	}
	c->cmd(c->arg, h->pin, VERB(V_SET_DIP_INDEX, 0));
	c->cmd(c->arg, h->pin, VERB(V_SET_DIP_XMIT, DIP_XMIT_OFF));
	for (i = 0; i < (int)sizeof(f); i++) {
		c->cmd(c->arg, h->pin, VERB(V_SET_DIP_INDEX, i));
		c->cmd(c->arg, h->pin, VERB(V_SET_DIP_DATA, f[i]));
	}
	c->cmd(c->arg, h->pin, VERB(V_SET_DIP_INDEX, 0));
	c->cmd(c->arg, h->pin, VERB(V_SET_DIP_XMIT, DIP_XMIT_ON));
}

/* Let HDMI output n play the stream with this number (-1: the same as
 * before); n is -1 to play on none.
 */
void
codec_play_hdmi(struct codec *c, int n, int tag)
{
	struct hdmi *h;
	struct widget *w;
	int i;

	if (c->cur_hdmi >= 0 && n != c->cur_hdmi) {
		h = &c->hdmi[c->cur_hdmi];
		c->cmd(c->arg, h->dac, VERB(V_SET_STREAM, 0));
		c->cmd(c->arg, h->pin, VERB(V_SET_DIP_XMIT, DIP_XMIT_OFF));
		c->cmd(c->arg, h->pin, VERB(V_SET_PINCTL, 0));
	}
	c->cur_hdmi = n;
	if (n < 0)
		return;
	h = &c->hdmi[n];
	w = &c->w[h->pin];
	power(c, h->pin);
	power(c, h->dac);
	if (w->nconn > 1)
		c->cmd(c->arg, h->pin, VERB(V_SET_CONN_SEL,
		    index_of(c, h->pin, h->dac)));
	if (w->caps & WC_AMPOUT)
		amp(c, h->pin, AMP_SET_OUT, 0, w->ampout,
		    AMP_OFFSET(w->ampout), 0);
	c->cmd(c->arg, h->dac, VERB4(V4_SET_FORMAT, c->fmt));
	c->cmd(c->arg, h->dac, VERB(V_SET_CHAN_COUNT, 1));
	c->cmd(c->arg, h->dac, VERB(V_SET_DIGITAL, DIGITAL_ON));
	if (tag >= 0)
		c->cmd(c->arg, h->dac, VERB(V_SET_STREAM, tag << 4));
	c->cmd(c->arg, h->pin, VERB(V_SET_PINCTL, PINCTL_OUT));
	if (c->vendor >> 16 == VID_ATI)
		/* The graphics card itself makes the info frame of this. */
		c->cmd(c->arg, h->pin, VERB(V_ATI_SET_CA, 0));
	else {
		for (i = 0; i < 8; i++)
			c->cmd(c->arg, h->pin, VERB(V_SET_ASP_MAP,
			    (i < 2 ? i : 15) << 4 | i));
		info_frame(c, h);
	}
}

/* ---- start -------------------------------------------------------- */

/* Connect the converters to the streams with these numbers, and all the rest
 * of the way.  (The HDMI outputs wait for codec_play_hdmi().)
 */
void
codec_start(struct codec *c, int play_tag, int rec_tag, int fmt)
{
	struct widget *w;
	int i, k, nid;

	c->fmt = fmt;
	for (i = 0; i < c->nout; i++) {
		struct jack *j = &c->out[i];

		for (k = j->n - 1; k >= 0; k--) {
			nid = j->path[k];
			w = &c->w[nid];
			power(c, nid);
			if (k == j->n - 1) {
				c->cmd(c->arg, nid,
				    VERB4(V4_SET_FORMAT, fmt));
				c->cmd(c->arg, nid,
				    VERB(V_SET_STREAM, play_tag << 4));
			} else
				take(c, nid, index_of(c, nid, j->path[k + 1]));
			if (k > 0 && (w->caps & WC_AMPOUT))
				amp(c, nid, AMP_SET_OUT, 0, w->ampout,
				    AMP_OFFSET(w->ampout), 0);
		}
		if (c->w[j->pin].pincap & PC_EAPD)
			c->cmd(c->arg, j->pin, VERB(V_SET_EAPD, 0x02));
		j->on = -1;
	}
	for (i = 0; i < c->nin; i++) {
		power(c, c->in[i].pin);
		nid = c->in[i].path[0];
		power(c, nid);
		c->cmd(c->arg, nid, VERB4(V4_SET_FORMAT, fmt));
		c->cmd(c->arg, nid, VERB(V_SET_STREAM, 0));
	}
	c->rec_tag = rec_tag;
	c->cur_in = -1;
	codec_poll(c);
}
