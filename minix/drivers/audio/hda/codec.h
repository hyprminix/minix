/* What is wired to a codec, and how the sound gets there. */
#ifndef CODEC_H
#define CODEC_H

#include <stdint.h>

#define CODEC_WIDGETS	128
#define CODEC_CONNS	32
#define CODEC_DEPTH	8
#define CODEC_JACKS	12
#define CODEC_HDMI	12

struct widget {
	uint32_t caps, pincap, defcfg, ampin, ampout;
	uint8_t nconn;
	uint8_t conn[CODEC_CONNS];
	int8_t route;		/* its input on the way of a path, or -1 */
};

/* A pin and the widgets between it and a converter, from the pin on. */
struct jack {
	uint8_t pin, dev;
	uint8_t n;
	uint8_t path[CODEC_DEPTH];
	int8_t on;		/* as set last; -1: not yet */
};

/* An output that goes with the picture.  One of them at a time plays. */
struct hdmi {
	uint8_t pin, dac;
	int8_t dp;		/* DisplayPort */
	int8_t state;		/* HDMI_..., as seen last */
	char name[20];		/* of the screen, if it says so */
};
#define HDMI_NONE	0	/* nothing there, as far as we are told */
#define HDMI_MUTE	1	/* a screen, nothing known about sound */
#define HDMI_SOUND	2	/* a screen that takes sound */

struct codec {
	/* Sends a verb to a node and returns the answer (all ones: none). */
	uint32_t (*cmd)(void *arg, int nid, uint32_t verb);
	void *arg;

	uint32_t vendor;
	int afg, first, last;
	struct widget w[CODEC_WIDGETS];
	struct jack out[CODEC_JACKS], in[CODEC_JACKS];
	int nout, nin;
	struct hdmi hdmi[CODEC_HDMI];
	int nhdmi;
	int cur_hdmi;		/* the one that plays, or -1 */
	int fmt;
	int cur_in;		/* the input in use, or -1 */
	int rec_tag;
};

int codec_probe(struct codec *c);
void codec_start(struct codec *c, int play_tag, int rec_tag, int fmt);
void codec_play(struct codec *c, int tag);
void codec_play_hdmi(struct codec *c, int n, int tag);
int codec_poll(struct codec *c);
int codec_out_plugged(struct codec *c);
int codec_look_hdmi(struct codec *c, int n, int now);
const char *codec_dev_name(int dev);

#endif
