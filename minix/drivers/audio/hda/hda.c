/*
 * hda - Intel High Definition Audio, the sound of most PCs since 2004 (and of
 * QEMU: -device intel-hda -device hda-duplex), with the OSS interface of
 * <sys/soundcard.h>: /dev/audio (minor 0) and /dev/mixer (minor 1).
 *
 * Every open of /dev/audio gets a channel of its own (a cloned minor).  The
 * hardware runs at one rate only, and mix.c adds up what all channels play,
 * so programs need not know of each other.  codec.c finds out how the sound
 * gets to the jacks.
 *
 * A computer can have several controllers with one or more codecs each: one
 * with jacks and speakers, and the HDMI and DisplayPort outputs of the graphics
 * cards.  Sound goes to one of these targets at a time.  A program (mixer(1))
 * chooses it, or the driver does.
 *
 * Two rings are shared with the hardware, one to play and one to record.
 * The hardware goes round in them and interrupts after every period (5.3 ms).
 * What is played is mixed LEAD periods before the hardware gets there; that
 * is the time a sound takes from a program to the jack, apart from what the
 * program itself has in its buffer.  The hardware only runs while somebody
 * plays or records.
 */

#include <minix/drivers.h>
#include <minix/chardriver.h>
#include <minix/sysutil.h>
#include <minix/vm.h>
#include <machine/pci.h>
#include <sys/mman.h>
#include <sys/soundcard.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>

#include "hdareg.h"
#include "codec.h"
#include "mix.h"

#define MINOR_AUDIO	0
#define MINOR_MIXER	1
#define MINOR_CHAN	16		/* the first channel */
#define NR_CHANS	32

#define PERIOD		256		/* frames between interrupts */
#define PERIODS		16
#define FRAMES		(PERIOD * PERIODS)
#define LEAD		4		/* periods mixed in advance */
#define HW_FRAME	4		/* bytes: 16 bits, 2 channels */
#define RING_BYTES	(FRAMES * HW_FRAME)
#define IDLE_PERIODS	(HW_RATE / PERIOD)	/* periods until it stops */
#define DEAD		5		/* seconds standing still: broken */

#define BUF_MAX		(256 * 1024)	/* buffer of a channel */
#define FRAG_SHIFT_MIN	4
#define FRAG_SHIFT_MAX	16

#define PLAY_TAG	1		/* numbers on the link */
#define REC_TAG		2

/* Memory shared with the hardware, in one piece. */
struct shared {
	u32_t corb[256];
	u32_t rirb[256][2];
	u32_t bdl[2][PERIODS][4];
	u32_t pos[32];
	u32_t pad[32 * 4];
} __aligned(128);

#define NR_CTLS		4		/* graphics cards have one, too */
#define NR_UNITS	6
#define NR_TARGETS	24

/* A controller: a PCI device. */
struct ctl {
	volatile u8_t *regs;
	size_t regs_size;
	int devind, irq, irq_hook;
	u16_t vid, did;
	struct shared *sh;
	phys_bytes sh_phys;
	int corb_ok, rirb_rp;
	int dead;			/* answers no command at all */
	int lost_irq, irqs;
	int silent;			/* alarms without an interrupt */
};

/* A codec on the link of a controller. */
struct unit {
	struct ctl *k;
	int addr;
	struct codec codec;
};

/* Where sound can go to: the jacks and speakers, or a screen. */
struct target {
	struct unit *u;
	int hdmi;			/* its number there, or -1 */
	char name[16];
};

/* One direction of the hardware. */
struct stream {
	struct ctl *k;
	int sd;				/* its registers */
	int tag;
	int running;
	i16_t *ring;
	phys_bytes ring_phys;
	u32_t last;			/* frame in the ring, as seen last */
	u64_t pos;			/* frames since the start */
	clock_t moved;			/* when the hardware last did */
};

static struct {
	struct ctl ctl[NR_CTLS];
	int nctl;
	struct unit unit[NR_UNITS];
	int nunit;
	struct target target[NR_TARGETS];
	int ntarget;
	int choice;			/* target to use plus one; 0: we choose */
	struct target *cur;		/* the one in use */
	struct unit *in;		/* for recording, or NULL */
	struct stream play, rec;
	u64_t mixed;			/* frames mixed since the start */
	int idle;			/* periods without a sound */
	int jack_wait;			/* periods until a look at the jacks */
	int ticks;			/* of the alarm */
	int alarm_on;
	u32_t late;			/* times that we were too late */
} hda;

struct request {
	endpoint_t endpt;		/* NONE: none */
	cdev_id_t id;
	cp_grant_id_t grant;
	size_t size, done;
};

/* One direction of a channel. */
struct side {
	int on;				/* opened for this */
	int enabled;			/* PCM_ENABLE_... */
	int running;
	struct ring ring;
	struct resampler rs;
	struct request req;
	int vol[2];
	size_t low_water;
	u64_t start;			/* ring position at the last reset */
	u64_t blocks;			/* fragments told of by GETxPTR */
	int xruns;
};

static struct chan {
	int used, closing;
	struct format fmt;
	int frag_shift, frag_count;	/* as asked for; 0: our choice */
	size_t frag;
	int ready;			/* buffers are made */
	struct side play, rec;
	u64_t until;			/* its last sound in frames of play */
	int post;			/* start now, little as it is */
	struct request sync;
	endpoint_t sel_endpt;
	unsigned int sel_ops;
} chans[NR_CHANS];

static int master[2] = { 80, 80 }, reclev[2] = { 100, 100 };
static int muted, mix_changes;

static float bus[2 * PERIOD];

static void work(void);

/*===========================================================================*
 *				Registers				     *
 *===========================================================================*/
static inline u8_t rd8(const struct ctl *k, int r) { return *(k->regs + r); }
static inline u16_t rd16(const struct ctl *k, int r)
{
	return *(volatile u16_t *)(k->regs + r);
}
static inline u32_t rd32(const struct ctl *k, int r)
{
	return *(volatile u32_t *)(k->regs + r);
}
static inline void wr8(const struct ctl *k, int r, u8_t v) { *(k->regs + r) = v; }
static inline void wr16(const struct ctl *k, int r, u16_t v)
{
	*(volatile u16_t *)(k->regs + r) = v;
}
static inline void wr32(const struct ctl *k, int r, u32_t v)
{
	*(volatile u32_t *)(k->regs + r) = v;
}

/* Wait until the bits of mask have this value: up to 100 ms. */
static int wait32(const struct ctl *k, int r, u32_t mask, u32_t value)
{
	int i;

	for (i = 0; i < 1000; i++) {
		if ((rd32(k, r) & mask) == value)
			return OK;
		micro_delay(100);
	}
	return ETIMEDOUT;
}

/*===========================================================================*
 *				Commands to the codec			     *
 *===========================================================================*/
static u32_t command_immediate(struct ctl *k, u32_t cmd)
{
	int i;

	for (i = 0; i < 1000 && (rd16(k, HDA_ICS) & ICS_ICB); i++)
		micro_delay(10);
	wr16(k, HDA_ICS, ICS_IRV);
	wr32(k, HDA_IC, cmd);
	wr16(k, HDA_ICS, ICS_ICB);
	for (i = 0; i < 1000; i++) {
		if ((rd16(k, HDA_ICS) & (ICS_IRV | ICS_ICB)) == ICS_IRV)
			return rd32(k, HDA_IR);
		micro_delay(10);
	}
	/* A graphics card may have been switched off: do not wait again. */
	printf("hda: %04x:%04x does not answer\n", k->vid, k->did);
	k->dead = 1;
	return 0xffffffffU;
}

static u32_t command(void *arg, int nid, u32_t verb)
{
	const struct unit *u = arg;
	struct ctl *k = u->k;
	u32_t cmd = (u32_t)u->addr << 28 | (u32_t)nid << 20 | verb;
	u32_t ext;
	int i, wp;

	if (k->dead)
		return 0xffffffffU;
	if (!k->corb_ok)
		return command_immediate(k, cmd);

	wp = (rd16(k, HDA_CORBWP) + 1) & 0xff;
	k->sh->corb[wp] = cmd;
	__sync_synchronize();
	wr16(k, HDA_CORBWP, wp);
	for (i = 0; i < 5000; i++) {
		if ((rd16(k, HDA_RIRBWP) & 0xff) == k->rirb_rp) {
			micro_delay(i < 100 ? 1 : 10);
			continue;
		}
		k->rirb_rp = (k->rirb_rp + 1) & 0xff;
		__sync_synchronize();
		ext = ((volatile u32_t *)k->sh->rirb[k->rirb_rp])[1];
		wr8(k, HDA_RIRBSTS, 0x05);
		/* An answer to nothing, or from another codec? */
		if ((ext & 0x10) || (int)(ext & 0xf) != u->addr)
			continue;
		return ((volatile u32_t *)k->sh->rirb[k->rirb_rp])[0];
	}
	printf("hda: no answer to command %08x, trying without DMA\n", cmd);
	wr8(k, HDA_CORBCTL, 0);
	wr8(k, HDA_RIRBCTL, 0);
	k->corb_ok = 0;
	return command_immediate(k, cmd);
}

static void commands_init(struct ctl *k)
{
	phys_bytes corb, rirb;
	int i;

	wr8(k, HDA_CORBCTL, 0);
	wr8(k, HDA_RIRBCTL, 0);
	/* Only controllers with room for 256 entries: all that we know of. */
	k->corb_ok = (rd8(k, HDA_CORBSIZE) & 0x40) && (rd8(k, HDA_RIRBSIZE) & 0x40);
	if (!k->corb_ok)
		return;
	corb = k->sh_phys + offsetof(struct shared, corb);
	rirb = k->sh_phys + offsetof(struct shared, rirb);
	wr32(k, HDA_CORBLBASE, (u32_t)corb);
	wr32(k, HDA_CORBUBASE, (u32_t)((u64_t)corb >> 32));
	wr8(k, HDA_CORBSIZE, 0x02);
	wr16(k, HDA_CORBWP, 0);
	/* Some want to see the bit go on and off, others do not show it. */
	wr16(k, HDA_CORBRP, CORBRP_RST);
	for (i = 0; i < 100 && !(rd16(k, HDA_CORBRP) & CORBRP_RST); i++)
		micro_delay(10);
	wr16(k, HDA_CORBRP, 0);
	for (i = 0; i < 100 && (rd16(k, HDA_CORBRP) & CORBRP_RST); i++)
		micro_delay(10);
	wr32(k, HDA_RIRBLBASE, (u32_t)rirb);
	wr32(k, HDA_RIRBUBASE, (u32_t)((u64_t)rirb >> 32));
	wr8(k, HDA_RIRBSIZE, 0x02);
	wr16(k, HDA_RIRBWP, RIRBWP_RST);
	/* QEMU stops after this many answers until HDA_RIRBSTS is cleared, and
	 * still counts those to the driver before us.  So not just one.
	 */
	wr16(k, HDA_RINTCNT, 255);
	k->rirb_rp = 0;
	wr8(k, HDA_CORBCTL, CORBCTL_RUN);
	/* No interrupt comes of it, as HDA_INTCTL does not let it pass. */
	wr8(k, HDA_RIRBCTL, RIRBCTL_RUN | RIRBCTL_INT);
}

/*===========================================================================*
 *				Streams					     *
 *===========================================================================*/
static void stream_stop(struct stream *s)
{
	const struct ctl *k = s->k;
	int b = HDA_SD(s->sd);

	if (k == NULL)
		return;
	s->running = 0;
	wr32(k, HDA_INTCTL, rd32(k, HDA_INTCTL) & ~(1U << s->sd));
	wr32(k, b + SD_CTL, rd32(k, b + SD_CTL) & 0xffffff & ~(SDCTL_RUN |
	    SDCTL_IOCE));
	(void)wait32(k, b + SD_CTL, SDCTL_RUN, 0);
	wr8(k, b + SD_STS, SDSTS_ALL);
}

/* Make it ready to run from the start of its ring. */
static void stream_setup(struct stream *s, int which)
{
	const struct ctl *k = s->k;
	int i, b = HDA_SD(s->sd);
	u32_t (*bdl)[4] = k->sh->bdl[which];
	phys_bytes p;

	stream_stop(s);
	wr32(k, b + SD_CTL, SDCTL_SRST);
	/* (QEMU does not show the bit.) */
	for (i = 0; i < 100 && !(rd32(k, b + SD_CTL) & SDCTL_SRST); i++)
		micro_delay(3);
	wr32(k, b + SD_CTL, 0);
	(void)wait32(k, b + SD_CTL, SDCTL_SRST, 0);

	for (i = 0; i < PERIODS; i++) {
		p = s->ring_phys + i * PERIOD * HW_FRAME;
		bdl[i][0] = (u32_t)p;
		bdl[i][1] = (u32_t)((u64_t)p >> 32);
		bdl[i][2] = PERIOD * HW_FRAME;
		bdl[i][3] = 1;		/* interrupt when done */
	}
	p = k->sh_phys + offsetof(struct shared, bdl) +
	    which * sizeof(k->sh->bdl[0]);
	__sync_synchronize();
	wr32(k, b + SD_CTL, SDCTL_STRM(s->tag));
	wr32(k, b + SD_CBL, RING_BYTES);
	wr16(k, b + SD_LVI, PERIODS - 1);
	wr16(k, b + SD_FMT, FMT_48K_S16_2);
	wr32(k, b + SD_BDPL, (u32_t)p);
	wr32(k, b + SD_BDPU, (u32_t)((u64_t)p >> 32));
	memset(s->ring, 0, RING_BYTES);
	k->sh->pos[2 * s->sd] = 0;
	s->last = 0;
	s->pos = 0;
}

static void stream_run(struct stream *s)
{
	struct ctl *k = s->k;
	int b = HDA_SD(s->sd);

	__sync_synchronize();
	wr32(k, HDA_INTCTL, rd32(k, HDA_INTCTL) | INT_GIE | 1U << s->sd);
	wr32(k, b + SD_CTL, SDCTL_STRM(s->tag) | SDCTL_RUN | SDCTL_IOCE);
	s->running = 1;
	s->moved = getticks();
	hda.jack_wait = IDLE_PERIODS;	/* a second */
	k->irqs = k->silent = 0;
	if (!hda.alarm_on) {
		hda.alarm_on = 1;
		sys_setalarm(hda.ticks, 0);
	}
}

/* How many frames has the hardware gone on since the last time? */
static u32_t stream_advance(struct stream *s)
{
	const struct ctl *k = s->k;
	u32_t now, n;

	/* To play, the position on the link: memory was read before that.  To
	 * record, what has arrived in memory, if the hardware tells us.
	 */
	now = rd32(k, HDA_SD(s->sd) + SD_LPIB);
	if (s == &hda.rec &&
	    ((volatile u32_t *)k->sh->pos)[2 * s->sd] != 0)
		now = ((volatile u32_t *)k->sh->pos)[2 * s->sd];
	now = now / HW_FRAME % FRAMES;
	n = (now + FRAMES - s->last) % FRAMES;
	s->last = now;
	s->pos += n;
	if (n > 0)
		s->moved = getticks();
	return n;
}

/*===========================================================================*
 *				Where the sound goes			     *
 *===========================================================================*/
/* The target to use: the one that was chosen; or jacks and speakers, if there
 * is something plugged in; or a screen that takes sound.
 */
static struct target *pick_target(void)
{
	struct target *t, *analog = NULL, *best = NULL;
	int state;

	if (hda.choice > 0)
		return &hda.target[hda.choice - 1];
	for (t = hda.target; t < &hda.target[hda.ntarget]; t++) {
		if (t->hdmi < 0) {
			analog = t;
			if (codec_out_plugged(&t->u->codec))
				return t;
			continue;
		}
		state = t->u->codec.hdmi[t->hdmi].state;
		if (state == HDMI_SOUND && (best == NULL || t == hda.cur))
			best = t;
	}
	if (best == NULL)
		best = analog;
	for (t = hda.target; best == NULL && t < &hda.target[hda.ntarget]; t++)
		if (t->u->codec.hdmi[t->hdmi].state != HDMI_NONE)
			best = t;
	return best != NULL ? best : hda.target;
}

/* Look at the plugs and screens.  Returns 1 if something has changed. */
static int look_around(int names)
{
	struct target *t;
	struct codec *c;
	int old, changed = 0;

	for (t = hda.target; t < &hda.target[hda.ntarget]; t++) {
		c = &t->u->codec;
		if (t->hdmi < 0) {
			if (hda.in != t->u)
				changed |= codec_poll(c);
			continue;
		}
		old = c->hdmi[t->hdmi].state;
		changed |= codec_look_hdmi(c, t->hdmi, names) != old;
	}
	if (hda.in != NULL)
		changed |= codec_poll(&hda.in->codec);
	return changed;
}

/* Connect the playing stream to this target. */
static void use_target(struct target *t)
{
	struct target *old = hda.cur;

	if (t == old)
		return;
	if (old != NULL) {
		if (old->hdmi < 0)
			codec_play(&old->u->codec, 0);
		else
			codec_play_hdmi(&old->u->codec, -1, 0);
	}
	hda.cur = t;
	hda.play.k = t->u->k;
	/* The registers of the inputs come first. */
	hda.play.sd = GCAP_ISS(rd16(t->u->k, HDA_GCAP));
	if (t->hdmi < 0)
		codec_play(&t->u->codec, PLAY_TAG);
	else
		codec_play_hdmi(&t->u->codec, t->hdmi, PLAY_TAG);
	mix_changes++;
}

/*===========================================================================*
 *				Channels				     *
 *===========================================================================*/
static inline size_t frame_bytes(const struct chan *c)
{
	return fmt_bytes(c->fmt.fmt) * c->fmt.chans;
}

static void side_reset(struct side *s)
{
	s->running = 0;
	s->ring.rd = s->ring.wr = 0;
	s->start = s->blocks = 0;
	s->xruns = 0;
	rs_reset(&s->rs);
}

static void side_free(struct side *s)
{
	free(s->ring.buf);
	s->ring.buf = NULL;
	rs_free(&s->rs);
}

/* Forget the buffers: the format has changed. */
static void chan_unready(struct chan *c)
{
	side_reset(&c->play);
	side_reset(&c->rec);
	side_free(&c->play);
	side_free(&c->rec);
	c->until = 0;
	c->post = 0;
	c->ready = 0;
}

/* Choose the size of the buffers and make them. */
static int chan_ready(struct chan *c)
{
	size_t fb = frame_bytes(c), sec = fb * c->fmt.rate, size;
	int shift, count;

	if (c->ready)
		return OK;
	if ((shift = c->frag_shift) == 0) {
		/* 10 to 20 ms.  All of it is a third of a second or more: on
		 * a busy computer a program may not run for 200 ms.  (The
		 * volume is applied after this, so that is never late.)
		 */
		for (shift = FRAG_SHIFT_MIN; (2U << shift) <= sec / 50;)
			shift++;
		count = 32;
	} else
		count = c->frag_count;
	while ((1U << shift) < 8 * fb)
		shift++;
	if (shift > FRAG_SHIFT_MAX)
		shift = FRAG_SHIFT_MAX;
	if (count < 2)
		count = 2;
	/* We take a period at a time: less than three are never enough. */
	while ((size_t)count << shift < 3 * sec / (HW_RATE / PERIOD))
		count++;
	if (count > BUF_MAX >> shift)
		count = BUF_MAX >> shift;
	/* It is played to its end, even if the program was stopped. */
	while (count > 2 && (size_t)count << shift > 4 * sec)
		count--;
	c->frag = (size_t)1 << shift;
	size = (size_t)count << shift;
	if (c->play.on) {
		c->play.ring.size = size;
		if ((c->play.ring.buf = malloc(size)) == NULL ||
		    rs_init(&c->play.rs, c->fmt.rate, HW_RATE) != 0)
			goto nomem;
	}
	if (c->rec.on) {
		c->rec.ring.size = size;
		if ((c->rec.ring.buf = malloc(size)) == NULL ||
		    rs_init(&c->rec.rs, HW_RATE, c->fmt.rate) != 0)
			goto nomem;
	}
	c->play.low_water = c->rec.low_water = c->frag;
	c->ready = 1;
	return OK;
nomem:
	side_free(&c->play);
	side_free(&c->rec);
	return ENOMEM;
}

/* Frames of the hardware until the last sound of this channel is heard. */
static u64_t chan_ahead(const struct chan *c)
{
	return hda.play.running && c->until > hda.play.pos ?
	    c->until - hda.play.pos : 0;
}

static int play_done(const struct chan *c)
{
	return ring_used(&c->play.ring) < frame_bytes(c) &&
	    chan_ahead(c) == 0;
}

/* Start the hardware, or start it again at another target. */
static void play_run(void)
{
	struct chan *c;

	stream_stop(&hda.play);
	use_target(pick_target());
	stream_setup(&hda.play, 0);
	hda.mixed = 0;
	hda.idle = 0;
	for (c = chans; c < &chans[NR_CHANS]; c++)
		c->until = 0;
	work();				/* fill the first periods */
	stream_run(&hda.play);
}

/* Let what was written be heard, if it is enough. */
static void play_start(struct chan *c)
{
	size_t used;

	if (!c->ready || c->play.running || !c->play.enabled)
		return;
	used = ring_used(&c->play.ring);
	if (used < frame_bytes(c) || (used < 2 * c->frag && !c->post &&
	    ring_space(&c->play.ring) > 0))
		return;
	c->play.running = 1;
	if (!hda.play.running) {
		(void)look_around(0);
		play_run();
	}
}

static void rec_start(struct chan *c)
{
	if (!c->ready || c->rec.running || !c->rec.enabled)
		return;
	c->rec.running = 1;
	if (!hda.rec.running) {
		(void)codec_poll(&hda.in->codec);
		stream_setup(&hda.rec, 1);
		stream_run(&hda.rec);
	}
}

/* Copy between a program and a ring; n is at most what fits. */
static int copy_user(struct request *q, struct ring *r, size_t n, int in)
{
	size_t at, k;
	int e;

	while (n > 0) {
		at = (size_t)((in ? r->wr : r->rd) % r->size);
		k = MIN(n, r->size - at);
		e = in ? sys_safecopyfrom(q->endpt, q->grant, q->done,
		    (vir_bytes)&r->buf[at], k) :
		    sys_safecopyto(q->endpt, q->grant, q->done,
		    (vir_bytes)&r->buf[at], k);
		if (e != OK)
			return e;
		if (in)
			r->wr += k;
		else
			r->rd += k;
		q->done += k;
		n -= k;
	}
	return OK;
}

/* Go on with a write.  Returns what to answer, or EDONTREPLY. */
static int write_on(struct chan *c, struct request *q)
{
	size_t n = MIN(q->size - q->done, ring_space(&c->play.ring));
	int r;

	if ((r = copy_user(q, &c->play.ring, n, 1)) != OK)
		return q->done > 0 ? (int)q->done : r;
	play_start(c);
	return q->done == q->size ? (int)q->done : EDONTREPLY;
}

/* A read gets all it wants, or with now what is there: whole frames. */
static int read_on(struct chan *c, struct request *q, int now)
{
	size_t fb = frame_bytes(c), want = q->size - q->size % fb, n;
	int r;

	n = MIN(want - q->done, ring_used(&c->rec.ring));
	n -= n % fb;
	if ((r = copy_user(q, &c->rec.ring, n, 0)) != OK)
		return q->done > 0 ? (int)q->done : r;
	return q->done == want || (now && q->done > 0) ? (int)q->done :
	    EDONTREPLY;
}

static unsigned int chan_poll(struct chan *c, unsigned int ops)
{
	unsigned int r = 0;

	if ((ops & CDEV_OP_WR) && c->play.on &&
	    ring_space(&c->play.ring) >= c->play.low_water)
		r |= CDEV_OP_WR;
	if ((ops & CDEV_OP_RD) && c->rec.on &&
	    ring_used(&c->rec.ring) >= c->rec.low_water)
		r |= CDEV_OP_RD;
	return r;
}

static void chan_free(struct chan *c)
{
	chan_unready(c);
	c->used = 0;
}

/* Something has moved: who was waiting for it? */
static void chan_wake(struct chan *c)
{
	unsigned int ops;
	devminor_t minor = MINOR_CHAN + (c - chans);
	int r;

	if (c->play.req.endpt != NONE &&
	    (r = write_on(c, &c->play.req)) != EDONTREPLY) {
		chardriver_reply_task(c->play.req.endpt, c->play.req.id, r);
		c->play.req.endpt = NONE;
	}
	if (c->rec.req.endpt != NONE &&
	    (r = read_on(c, &c->rec.req, 0)) != EDONTREPLY) {
		chardriver_reply_task(c->rec.req.endpt, c->rec.req.id, r);
		c->rec.req.endpt = NONE;
	}
	if (c->sync.endpt != NONE && play_done(c)) {
		chardriver_reply_task(c->sync.endpt, c->sync.id, OK);
		c->sync.endpt = NONE;
	}
	if (c->sel_ops != 0 && (ops = chan_poll(c, c->sel_ops)) != 0) {
		chardriver_reply_select(c->sel_endpt, minor, ops);
		c->sel_ops &= ~ops;
	}
	if (c->closing && play_done(c))
		chan_free(c);
}

/*===========================================================================*
 *				Moving the sound			     *
 *===========================================================================*/
static void mix_period(void)
{
	struct chan *c;
	float g[2];
	size_t got;
	int i, any = 0;

	memset(bus, 0, sizeof(bus));
	for (c = chans; c < &chans[NR_CHANS]; c++) {
		if (!c->used || !c->play.running)
			continue;
		any = 1;
		got = mix_play(&c->fmt, &c->play.rs, &c->play.ring, bus,
		    PERIOD, mix_gain(c->play.vol[0]),
		    mix_gain(c->play.vol[1]));
		c->until = hda.mixed + got;
		if (got < PERIOD) {
			/* It starts again when there is enough. */
			c->play.running = 0;
			if (!c->post && !c->closing && c->sync.endpt == NONE)
				c->play.xruns++;
			c->post = 0;
		}
	}
	hda.idle = any ? 0 : hda.idle + 1;
	for (i = 0; i < 2; i++)
		g[i] = muted & SOUND_MASK_VOLUME ? 0 : mix_gain(master[i]);
	mix_out(bus, hda.play.ring + 2 * (hda.mixed % FRAMES), PERIOD,
	    g[0], g[1]);
	__sync_synchronize();
	hda.mixed += PERIOD;
}

static void record_frames(u32_t from, u32_t n)
{
	struct chan *c;
	int i, any = 0;
	float g[2];

	for (i = 0; i < 2; i++)
		g[i] = muted & SOUND_MASK_RECLEV ? 0 : mix_gain(reclev[i]);
	for (c = chans; c < &chans[NR_CHANS]; c++) {
		if (!c->used || !c->rec.running)
			continue;
		any = 1;
		if (mix_record(&c->fmt, &c->rec.rs, &c->rec.ring,
		    hda.rec.ring + 2 * from, n,
		    g[0] * mix_gain(c->rec.vol[0]),
		    g[1] * mix_gain(c->rec.vol[1])) > 0)
			c->rec.xruns++;
	}
	if (!any)
		stream_stop(&hda.rec);
}

/* Bring the rings up to date with the hardware. */
static void work(void)
{
	u32_t n, k, at;

	if (hda.play.running) {
		at = hda.play.last;
		n = stream_advance(&hda.play);
		/* What was heard must not be heard again if we are late. */
		for (; n > 0; n -= k, at = 0) {
			k = MIN(n, FRAMES - at);
			memset(hda.play.ring + 2 * at, 0, k * HW_FRAME);
		}
		if (hda.play.pos > hda.mixed) {
			hda.late++;
			hda.mixed = (hda.play.pos / PERIOD + 1) * PERIOD;
		}
	}
	while (hda.mixed < hda.play.pos + LEAD * PERIOD)
		mix_period();
	if (hda.play.running && hda.idle > IDLE_PERIODS)
		stream_stop(&hda.play);

	if (hda.rec.running) {
		at = hda.rec.last;
		for (n = stream_advance(&hda.rec); n > 0; n -= k, at = 0) {
			k = MIN(n, FRAMES - at);
			if (hda.rec.running)
				record_frames(at, k);
		}
	}
}

/* The hardware stands still: nobody has to wait for it. */
static void give_up(struct stream *s, int play)
{
	struct chan *c;
	struct side *d;

	printf("hda: %s has stopped\n", play ? "playing" : "recording");
	stream_stop(s);
	for (c = chans; c < &chans[NR_CHANS]; c++) {
		if (!c->used)
			continue;
		d = play ? &c->play : &c->rec;
		d->running = 0;
		d->ring.rd = d->ring.wr;
		if (d->req.endpt != NONE) {
			chardriver_reply_task(d->req.endpt, d->req.id,
			    !play && d->req.done > 0 ? (int)d->req.done : EIO);
			d->req.endpt = NONE;
		}
		if (play)
			chan_wake(c);
	}
}

static void update(void)
{
	struct chan *c;

	work();
	for (c = chans; c < &chans[NR_CHANS]; c++)
		if (c->used)
			chan_wake(c);
	if ((hda.play.running || hda.rec.running) && --hda.jack_wait < 0) {
		hda.jack_wait = IDLE_PERIODS;
		if (look_around(0))
			mix_changes++;
		if (hda.play.running && pick_target() != hda.cur)
			play_run();
	}
}

/* Is one of the streams at work on this controller? */
static int is_busy(const struct ctl *k)
{
	return (hda.play.running && hda.play.k == k) ||
	    (hda.rec.running && hda.rec.k == k);
}

/* Tell the hardware that we have seen it.  QEMU does not go on before that. */
static int acknowledge(struct ctl *k)
{
	u32_t sts = rd32(k, HDA_INTSTS), mine = 0;

	if (hda.play.k == k)
		mine |= 1U << hda.play.sd;
	if (hda.rec.k == k)
		mine |= 1U << hda.rec.sd;
	if (sts & mine & 1U << hda.play.sd)
		wr8(k, HDA_SD(hda.play.sd) + SD_STS, SDSTS_ALL);
	if (sts & mine & 1U << hda.rec.sd)
		wr8(k, HDA_SD(hda.rec.sd) + SD_STS, SDSTS_ALL);
	return (sts & mine) != 0;
}

static void hda_intr(unsigned int mask)
{
	struct ctl *k;
	int any = 0;

	for (k = hda.ctl; k < &hda.ctl[hda.nctl]; k++)
		if ((mask & 1U << (k - hda.ctl)) && acknowledge(k)) {
			k->irqs++;
			k->lost_irq = 0;
			any = 1;
		}
	if (any)
		update();
	for (k = hda.ctl; k < &hda.ctl[hda.nctl]; k++)
		if ((mask & 1U << (k - hda.ctl)) &&
		    sys_irqenable(&k->irq_hook) != OK)
			panic("hda: unable to enable the interrupt");
}

/*
 * The alarm looks after two things: a sound too short to start by itself, and
 * computers whose interrupts do not arrive, where it does their work.
 */
static void hda_alarm(clock_t UNUSED(stamp))
{
	struct chan *c;
	struct ctl *k;
	int again = hda.play.running || hda.rec.running, lost = 0;

	for (k = hda.ctl; k < &hda.ctl[hda.nctl]; k++) {
		k->silent = is_busy(k) && k->irqs == 0 ? k->silent + 1 : 0;
		if (k->silent == 4 && !k->lost_irq) {
			printf("hda: no interrupts from IRQ %d, using the "
			    "clock\n", k->irq);
			k->lost_irq = 1;
		}
		k->irqs = 0;
		if (is_busy(k) && k->lost_irq) {
			(void)acknowledge(k);
			lost = 1;
		}
	}
	for (c = chans; c < &chans[NR_CHANS]; c++) {
		if (!c->used || !c->ready || c->play.running ||
		    !c->play.enabled ||
		    ring_used(&c->play.ring) < frame_bytes(c))
			continue;
		c->post = 1;
		play_start(c);
		again = 1;
	}
	if (lost)
		update();
	if (hda.play.running && getticks() - hda.play.moved > DEAD * sys_hz())
		give_up(&hda.play, 1);
	if (hda.rec.running && getticks() - hda.rec.moved > DEAD * sys_hz())
		give_up(&hda.rec, 0);
	hda.alarm_on = again;
	if (again)
		sys_setalarm(lost ? 1 : hda.ticks, 0);
}

/*===========================================================================*
 *				Mixer					     *
 *===========================================================================*/
static int vol_get(const int *v)
{
	return v[0] | v[1] << 8;
}

static void vol_set(int *v, int x)
{
	v[0] = MIN(x & 0xff, 100);
	v[1] = MIN((x >> 8) & 0xff, 100);
}

/* The controls of everybody; on /dev/audio PCM is the program's own. */
static int mixer(unsigned long request, endpoint_t endpt, cp_grant_id_t grant,
	struct chan *c)
{
	const int devs = SOUND_MASK_VOLUME |
	    (hda.in != NULL ? SOUND_MASK_RECLEV : 0) |
	    (c != NULL ? SOUND_MASK_PCM : 0);
	mixer_info mi;
	int r, v = 0, *vol = NULL;

	if (request == SOUND_MIXER_INFO) {
		memset(&mi, 0, sizeof(mi));
		strlcpy(mi.id, "hda", sizeof(mi.id));
		strlcpy(mi.name, "HD Audio", sizeof(mi.name));
		mi.modify_counter = mix_changes;
		if (hda.cur != NULL)
			strlcpy(mi.handle, hda.cur->name, sizeof(mi.handle));
		return sys_safecopyto(endpt, grant, 0, (vir_bytes)&mi,
		    sizeof(mi));
	}
	if (request == OSS_GETVERSION) {
		v = OSS_VERSION;
		return sys_safecopyto(endpt, grant, 0, (vir_bytes)&v,
		    sizeof(v));
	}
	if (_MINIX_IOCTL_SIZE(request) != sizeof(int))
		return ENOTTY;

	switch (request & 0xff) {
	case SOUND_MIXER_VOLUME:	vol = master; break;
	case SOUND_MIXER_RECLEV:	vol = reclev; break;
	case SOUND_MIXER_PCM:		vol = c ? c->play.vol : NULL; break;
	}
	if (_MINIX_IOCTL_IOW(request)) {
		if ((r = sys_safecopyfrom(endpt, grant, 0, (vir_bytes)&v,
		    sizeof(v))) != OK)
			return r;
		if (vol != NULL)
			vol_set(vol, v);
		else if ((request & 0xff) == SOUND_MIXER_MUTE)
			muted = v & devs & ~SOUND_MASK_PCM;
		else if ((request & 0xff) != SOUND_MIXER_RECSRC)
			return EINVAL;
		mix_changes++;
	}
	if (_MINIX_IOCTL_IOR(request)) {
		switch (request & 0xff) {
		case SOUND_MIXER_MUTE:		v = muted; break;
		case SOUND_MIXER_DEVMASK:
		case SOUND_MIXER_STEREODEVS:	v = devs; break;
		case SOUND_MIXER_RECMASK:
		case SOUND_MIXER_RECSRC:
			v = devs & SOUND_MASK_RECLEV;
			break;
		case SOUND_MIXER_CAPS:		v = 0; break;
		default:
			if (vol == NULL)
				return EINVAL;
			v = vol_get(vol);
		}
		return sys_safecopyto(endpt, grant, 0, (vir_bytes)&v,
		    sizeof(v));
	}
	return OK;
}

/*===========================================================================*
 *				Calls					     *
 *===========================================================================*/
static struct chan *get_chan(devminor_t minor)
{
	if (minor < MINOR_CHAN || minor >= MINOR_CHAN + NR_CHANS ||
	    !chans[minor - MINOR_CHAN].used ||
	    chans[minor - MINOR_CHAN].closing)
		return NULL;
	return &chans[minor - MINOR_CHAN];
}

static int hda_open(devminor_t minor, int access, endpoint_t UNUSED(user))
{
	struct chan *c;
	int i;

	if (minor == MINOR_MIXER)
		return OK;
	if (minor != MINOR_AUDIO)
		return ENXIO;
	/* A program that wants both also gets one of them. */
	if (!((access & CDEV_W_BIT) && hda.ntarget > 0) &&
	    !((access & CDEV_R_BIT) && hda.in != NULL))
		return ENXIO;
	for (i = 0; i < NR_CHANS && chans[i].used; i++)
		;
	if (i == NR_CHANS)
		return EBUSY;
	c = &chans[i];
	memset(c, 0, sizeof(*c));
	c->used = 1;
	c->fmt.fmt = AFMT_U8;		/* as OSS has always started */
	c->fmt.chans = 1;
	c->fmt.rate = 8000;
	c->play.on = (access & CDEV_W_BIT) && hda.ntarget > 0;
	c->rec.on = (access & CDEV_R_BIT) && hda.in != NULL;
	c->play.enabled = c->rec.enabled = 1;
	c->play.vol[0] = c->play.vol[1] = 100;
	c->rec.vol[0] = c->rec.vol[1] = 100;
	c->play.req.endpt = c->rec.req.endpt = c->sync.endpt = NONE;
	return CDEV_CLONED | (MINOR_CHAN + i);
}

static int hda_close(devminor_t minor)
{
	struct chan *c;

	if (minor == MINOR_MIXER)
		return OK;
	if ((c = get_chan(minor)) == NULL)
		return ENXIO;
	c->rec.running = 0;
	c->sel_ops = 0;
	/* What was written is still played. */
	if (c->ready && c->play.on && c->play.enabled && !play_done(c)) {
		c->closing = 1;
		c->post = 1;
		play_start(c);
	} else
		chan_free(c);
	return OK;
}

static ssize_t hda_write(devminor_t minor, u64_t UNUSED(pos),
	endpoint_t endpt, cp_grant_id_t grant, size_t size, int flags,
	cdev_id_t id)
{
	struct request q = { endpt, id, grant, size, 0 };
	struct chan *c;
	int r;

	if ((c = get_chan(minor)) == NULL || !c->play.on)
		return ENXIO;
	if (c->play.req.endpt != NONE)
		return EBUSY;
	if (size == 0)
		return 0;
	if ((r = chan_ready(c)) != OK)
		return r;
	c->post = 0;
	r = write_on(c, &q);
	if (!c->play.running && !hda.alarm_on) {
		hda.alarm_on = 1;
		sys_setalarm(hda.ticks, 0);
	}
	if (r != EDONTREPLY)
		return r;
	if (flags & CDEV_NONBLOCK)
		return q.done > 0 ? (ssize_t)q.done : EAGAIN;
	c->play.req = q;
	return EDONTREPLY;
}

static ssize_t hda_read(devminor_t minor, u64_t UNUSED(pos), endpoint_t endpt,
	cp_grant_id_t grant, size_t size, int flags, cdev_id_t id)
{
	struct request q = { endpt, id, grant, size, 0 };
	struct chan *c;
	int r;

	if ((c = get_chan(minor)) == NULL || !c->rec.on)
		return ENXIO;
	if (c->rec.req.endpt != NONE)
		return EBUSY;
	if ((r = chan_ready(c)) != OK)
		return r;
	if (size < frame_bytes(c))
		return size == 0 ? 0 : EINVAL;
	rec_start(c);
	if ((r = read_on(c, &q, flags & CDEV_NONBLOCK)) != EDONTREPLY)
		return r;
	if (flags & CDEV_NONBLOCK)
		return EAGAIN;
	c->rec.req = q;
	return EDONTREPLY;
}

static int hda_cancel(devminor_t minor, endpoint_t endpt, cdev_id_t id)
{
	struct chan *c;
	struct request *q[3];
	int i, r;

	if ((c = get_chan(minor)) == NULL)
		return EDONTREPLY;
	q[0] = &c->play.req;
	q[1] = &c->rec.req;
	q[2] = &c->sync;
	for (i = 0; i < 3; i++)
		if (q[i]->endpt == endpt && q[i]->id == id) {
			r = q[i]->done > 0 ? (int)q[i]->done : EINTR;
			q[i]->endpt = NONE;
			return r;
		}
	return EDONTREPLY;
}

static int hda_select(devminor_t minor, unsigned int ops, endpoint_t endpt)
{
	struct chan *c;
	unsigned int ready, want;
	int r;

	if (minor == MINOR_MIXER)
		return ops & (CDEV_OP_RD | CDEV_OP_WR);
	if ((c = get_chan(minor)) == NULL)
		return ENXIO;
	if ((r = chan_ready(c)) != OK)
		return r;
	if ((ops & CDEV_OP_RD) && c->rec.on)
		rec_start(c);
	want = ops & (CDEV_OP_RD | CDEV_OP_WR);
	ready = chan_poll(c, want);
	want &= ~ready;
	if ((ops & CDEV_NOTIFY) && want) {
		c->sel_ops |= want;
		c->sel_endpt = endpt;
	}
	return ready;
}

/* Take a wish for the format; the buffers are made anew if it is another. */
static void set_format(struct chan *c, int fmt, int nch, int rate)
{
	if (fmt == c->fmt.fmt && nch == c->fmt.chans && rate == c->fmt.rate)
		return;
	chan_unready(c);
	c->fmt.fmt = fmt;
	c->fmt.chans = nch;
	c->fmt.rate = rate;
}

/* Frames of the hardware in frames of the channel. */
static int to_chan(const struct chan *c, u64_t frames)
{
	return (int)(frames * c->fmt.rate / HW_RATE);
}

/* The list of targets for a program: first the name that mixer(1) takes. */
static int target_names(endpoint_t endpt, cp_grant_id_t grant)
{
	static oss_mixer_enuminfo ei;
	const struct target *t;
	const struct hdmi *h;
	size_t at = 0;
	int i;

	memset(&ei, 0, sizeof(ei));
	if (look_around(1))
		mix_changes++;
	ei.nvalues = hda.ntarget + 1;
	strlcpy(ei.strings, "auto", sizeof(ei.strings));
	for (i = 1; i <= hda.ntarget; i++) {
		at += strlen(&ei.strings[at]) + 1;
		ei.strindex[i] = at;
		t = &hda.target[i - 1];
		h = t->hdmi < 0 ? NULL : &t->u->codec.hdmi[t->hdmi];
		snprintf(&ei.strings[at], sizeof(ei.strings) - at, "%s %s",
		    t->name, h == NULL ?
		    codec_dev_name(t->u->codec.out[0].dev) :
		    h->state == HDMI_NONE ? "(no screen)" :
		    h->name[0] != '\0' ? h->name :
		    h->dp ? "(DisplayPort screen)" : "(HDMI screen)");
	}
	return sys_safecopyto(endpt, grant, 0, (vir_bytes)&ei, sizeof(ei));
}

static int set_target(endpoint_t endpt, cp_grant_id_t grant)
{
	int r, v;

	if ((r = sys_safecopyfrom(endpt, grant, 0, (vir_bytes)&v,
	    sizeof(v))) != OK)
		return r;
	if (v < 0 || v > hda.ntarget)
		return EINVAL;
	hda.choice = v;
	mix_changes++;
	if (hda.ntarget == 0)
		return OK;
	(void)look_around(0);
	if (hda.play.running) {
		if (pick_target() != hda.cur)
			play_run();
	} else
		use_target(pick_target());
	return OK;
}

static int hda_ioctl(devminor_t minor, unsigned long request, endpoint_t endpt,
	cp_grant_id_t grant, int UNUSED(flags), endpoint_t UNUSED(user),
	cdev_id_t id)
{
	union {
		int i;
		audio_buf_info bi;
		count_info ci;
		oss_count_t oc;
		audio_errinfo ei;
	} u;
	size_t size = _MINIX_IOCTL_SIZE(request), fb;
	struct chan *c;
	struct side *s;
	int r, in, v;

	if (((request >> 8) & 0xff) == 'M')
		return mixer(request, endpt, grant, get_chan(minor));
	switch (request) {
	/* For all programs, on both devices. */
	case SNDCTL_DSP_GET_PLAYTGT_NAMES:
		return target_names(endpt, grant);
	case SNDCTL_DSP_GET_PLAYTGT:
		return sys_safecopyto(endpt, grant, 0, (vir_bytes)&hda.choice,
		    sizeof(hda.choice));
	case SNDCTL_DSP_SET_PLAYTGT:
		return set_target(endpt, grant);
	}
	if ((c = get_chan(minor)) == NULL)
		return minor == MINOR_MIXER ? ENOTTY : ENXIO;
	if (size > sizeof(u))
		return ENOTTY;
	memset(&u, 0, sizeof(u));
	if (_MINIX_IOCTL_IOW(request) && (r = sys_safecopyfrom(endpt, grant, 0,
	    (vir_bytes)&u, size)) != OK)
		return r;
	v = u.i;
	fb = frame_bytes(c);

	switch (request) {
	/* These need the buffers and the present position. */
	case SNDCTL_DSP_GETBLKSIZE:
	case SNDCTL_DSP_GETOSPACE:
	case SNDCTL_DSP_GETISPACE:
	case SNDCTL_DSP_LOW_WATER:
	case SNDCTL_DSP_SETTRIGGER:
	case SNDCTL_DSP_GETODELAY:
	case SNDCTL_DSP_GETIPTR:
	case SNDCTL_DSP_GETOPTR:
	case SNDCTL_DSP_CURRENT_IPTR:
	case SNDCTL_DSP_CURRENT_OPTR:
		if ((r = chan_ready(c)) != OK)
			return r;
		if (hda.play.running || hda.rec.running)
			work();
		break;
	/* These make the buffers anew: not while somebody waits for them. */
	case SNDCTL_DSP_SPEED:
	case SNDCTL_DSP_STEREO:
	case SNDCTL_DSP_CHANNELS:
	case SNDCTL_DSP_SETFMT:
	case SNDCTL_DSP_SETFRAGMENT:
		if (c->play.req.endpt != NONE || c->rec.req.endpt != NONE)
			return EBUSY;
		break;
	}

	in = request == SNDCTL_DSP_GETISPACE ||
	    request == SNDCTL_DSP_GETIPTR ||
	    request == SNDCTL_DSP_CURRENT_IPTR ||
	    request == SNDCTL_DSP_SETRECVOL ||
	    request == SNDCTL_DSP_GETRECVOL;
	s = in ? &c->rec : &c->play;

	switch (request) {
	case SNDCTL_DSP_HALT:
	case SNDCTL_DSP_HALT_OUTPUT:
	case SNDCTL_DSP_HALT_INPUT:
		if (request != SNDCTL_DSP_HALT_INPUT) {
			side_reset(&c->play);
			c->until = 0;
			c->post = 0;
		}
		if (request != SNDCTL_DSP_HALT_OUTPUT)
			side_reset(&c->rec);
		chan_wake(c);
		return OK;
	case SNDCTL_DSP_SYNC:
		if (!c->play.on || !c->ready || !c->play.enabled)
			return OK;
		if (c->sync.endpt != NONE)
			return EBUSY;
		work();
		c->post = 1;
		play_start(c);
		if (play_done(c))
			return OK;
		c->sync.endpt = endpt;
		c->sync.id = id;
		c->sync.done = 0;
		return EDONTREPLY;
	case SNDCTL_DSP_POST:
		c->post = 1;
		play_start(c);
		return OK;
	case SNDCTL_DSP_NONBLOCK:	/* that is for fcntl() */
	case SNDCTL_DSP_SETDUPLEX:
		return OK;

	case SNDCTL_DSP_SPEED:
		if (v > 0) {
			v = v < RATE_MIN ? RATE_MIN : MIN(v, RATE_MAX);
			set_format(c, c->fmt.fmt, c->fmt.chans, v);
		}
		u.i = c->fmt.rate;
		break;
	case SNDCTL_DSP_STEREO:
		set_format(c, c->fmt.fmt, v ? 2 : 1, c->fmt.rate);
		u.i = c->fmt.chans - 1;
		break;
	case SNDCTL_DSP_CHANNELS:
		if (v > 0)
			set_format(c, c->fmt.fmt, MIN(v, 2), c->fmt.rate);
		u.i = c->fmt.chans;
		break;
	case SNDCTL_DSP_SETFMT:
		if (v != AFMT_QUERY)
			set_format(c, fmt_bytes(v) ? v : AFMT_S16_LE,
			    c->fmt.chans, c->fmt.rate);
		u.i = c->fmt.fmt;
		break;
	case SNDCTL_DSP_GETFMTS:
		u.i = FORMATS;
		break;
	case SNDCTL_DSP_SETFRAGMENT:
		/* Too late once there is something in the buffer. */
		if (c->ready && (c->play.running || c->rec.running ||
		    ring_used(&c->play.ring) > 0))
			return EINVAL;
		chan_unready(c);
		c->frag_shift = MAX(v & 0xffff, FRAG_SHIFT_MIN);
		c->frag_shift = MIN(c->frag_shift, FRAG_SHIFT_MAX);
		c->frag_count = (v >> 16) & 0xffff;
		if ((r = chan_ready(c)) != OK)
			return r;
		size = c->play.on ? c->play.ring.size : c->rec.ring.size;
		u.i = (int)(size / c->frag) << 16;
		for (v = 0; (size_t)1 << v < c->frag; v++)
			;
		u.i |= v;
		size = sizeof(int);
		break;
	case SNDCTL_DSP_GETBLKSIZE:
		u.i = c->frag;
		break;
	case SNDCTL_DSP_GETOSPACE:
	case SNDCTL_DSP_GETISPACE:
		if (!s->on)
			return EINVAL;
		u.bi.fragsize = c->frag;
		u.bi.fragstotal = s->ring.size / c->frag;
		u.bi.bytes = in ? ring_used(&s->ring) : ring_space(&s->ring);
		u.bi.fragments = u.bi.bytes / c->frag;
		break;
	case SNDCTL_DSP_GETCAPS:
		u.i = 1 | DSP_CAP_REALTIME | DSP_CAP_TRIGGER | DSP_CAP_MULTI |
		    (hda.ntarget > 0 ? DSP_CAP_OUTPUT : 0) |
		    (hda.in != NULL ? DSP_CAP_INPUT : 0);
		if (hda.ntarget > 0 && hda.in != NULL)
			u.i |= DSP_CAP_DUPLEX;
		break;
	case SNDCTL_DSP_GETTRIGGER:
		u.i = (c->play.on && c->play.enabled ? PCM_ENABLE_OUTPUT : 0) |
		    (c->rec.on && c->rec.enabled ? PCM_ENABLE_INPUT : 0);
		break;
	case SNDCTL_DSP_SETTRIGGER:
		if (c->play.on) {
			c->play.enabled = !!(v & PCM_ENABLE_OUTPUT);
			if (!c->play.enabled) {
				side_reset(&c->play);
				c->until = 0;
			} else {
				c->post = 1;
				play_start(c);
				c->post = 0;
			}
		}
		if (c->rec.on) {
			c->rec.enabled = !!(v & PCM_ENABLE_INPUT);
			if (!c->rec.enabled)
				side_reset(&c->rec);
			else
				rec_start(c);
		}
		chan_wake(c);
		return OK;
	case SNDCTL_DSP_LOW_WATER:
		if (v < 1)
			return EINVAL;
		size = c->play.on ? c->play.ring.size : c->rec.ring.size;
		c->play.low_water = c->rec.low_water = MIN((size_t)v, size);
		return OK;

	case SNDCTL_DSP_GETODELAY:
		if (!s->on)
			return EINVAL;
		u.i = ring_used(&s->ring) + to_chan(c, chan_ahead(c)) * fb;
		break;
	case SNDCTL_DSP_GETIPTR:
	case SNDCTL_DSP_GETOPTR:
		if (!s->on)
			return EINVAL;
		u.ci.bytes = (int)((in ? s->ring.wr : s->ring.rd) &
		    0x7fffffff);
		u.ci.ptr = (in ? s->ring.wr : s->ring.rd) % s->ring.size;
		u.ci.blocks = (int)((in ? s->ring.wr : s->ring.rd) / c->frag -
		    s->blocks);
		s->blocks += u.ci.blocks;
		break;
	case SNDCTL_DSP_CURRENT_IPTR:
	case SNDCTL_DSP_CURRENT_OPTR:
		if (!s->on)
			return EINVAL;
		u.oc.fifo_samples = ring_used(&s->ring) / fb;
		u.oc.samples = (in ? s->ring.wr : s->ring.rd) / fb;
		if (!in) {
			v = to_chan(c, chan_ahead(c));
			u.oc.fifo_samples += v;
			u.oc.samples -= MIN((long long)v, u.oc.samples);
		}
		break;
	case SNDCTL_DSP_GETERROR:
		u.ei.play_underruns = c->play.xruns;
		u.ei.rec_overruns = c->rec.xruns;
		c->play.xruns = c->rec.xruns = 0;
		break;
	case SNDCTL_DSP_SETPLAYVOL:
	case SNDCTL_DSP_SETRECVOL:
		vol_set(s->vol, v);
		/* FALLTHROUGH */
	case SNDCTL_DSP_GETPLAYVOL:
	case SNDCTL_DSP_GETRECVOL:
		u.i = vol_get(s->vol);
		break;
	default:
		return ENOTTY;
	}
	return sys_safecopyto(endpt, grant, 0, (vir_bytes)&u, size);
}

/*===========================================================================*
 *				Start and end				     *
 *===========================================================================*/
/* Reset the controller.  Returns the set of codecs, or -1. */
static int controller_reset(struct ctl *k)
{
	int i, set;

	wr32(k, HDA_INTCTL, 0);
	wr32(k, HDA_GCTL, rd32(k, HDA_GCTL) & ~GCTL_CRST);
	if (wait32(k, HDA_GCTL, GCTL_CRST, 0) != OK)
		return -1;
	micro_delay(200);
	wr32(k, HDA_GCTL, rd32(k, HDA_GCTL) | GCTL_CRST);
	if (wait32(k, HDA_GCTL, GCTL_CRST, GCTL_CRST) != OK)
		return -1;
	/* The codecs report within 521 us; some take their time. */
	for (i = set = 0; i < 20 && set == 0; i++) {
		micro_delay(1000);
		set = rd16(k, HDA_STATESTS) & 0x7fff;
	}
	wr16(k, HDA_STATESTS, 0x7fff);
	return set;
}

/* DMA has to go through the caches. */
static void controller_snoop(const struct ctl *k)
{
	int d = k->devind;

	switch (k->vid) {
	case VID_INTEL:
		pci_attr_w8(d, PCI_TCSEL, pci_attr_r8(d, PCI_TCSEL) & ~0x07);
		pci_attr_w16(d, PCI_INTEL_DEVC,
		    pci_attr_r16(d, PCI_INTEL_DEVC) & ~0x0800);
		break;
	case VID_ATI:
	case VID_AMD:
		pci_attr_w8(d, PCI_ATI_MISC2,
		    (pci_attr_r8(d, PCI_ATI_MISC2) & ~0x07) | 0x02);
		break;
	case VID_NVIDIA:
		pci_attr_w8(d, PCI_NV_TRANSREG,
		    pci_attr_r8(d, PCI_NV_TRANSREG) | 0x0f);
		break;
	}
}

static void controller_leave(struct ctl *k)
{
	if (k->regs != NULL) {
		wr32(k, HDA_INTCTL, 0);
		wr8(k, HDA_CORBCTL, 0);
		wr8(k, HDA_RIRBCTL, 0);
		wr32(k, HDA_DPLBASE, 0);
		wr32(k, HDA_GCTL, rd32(k, HDA_GCTL) & ~GCTL_CRST);
	}
}

/* Take a controller and read its codecs.  Returns how many we can use. */
static int controller_open(struct ctl *k, int devind, phys_bytes rings)
{
	struct unit *u;
	u32_t base, size;
	u16_t gcap;
	int ioflag, set, i, n = 0;
	void *v;

	if (pci_reserve_ok(devind) != OK)
		return 0;
	if (pci_get_bar(devind, PCI_BAR, &base, &size, &ioflag) != OK ||
	    ioflag || ((pci_attr_r32(devind, PCI_BAR) & 6) == 4 &&
	    pci_attr_r32(devind, PCI_BAR + 4) != 0)) {
		printf("hda: %s: registers out of reach\n",
		    pci_slot_name(devind));
		return 0;
	}
	memset(k, 0, sizeof(*k));
	k->devind = devind;
	pci_ids(devind, &k->vid, &k->did);
	if ((k->sh = alloc_contig(sizeof(struct shared), AC_ALIGN4K,
	    &k->sh_phys)) == NULL)
		return 0;
	memset(k->sh, 0, sizeof(*k->sh));
	v = vm_map_phys(SELF, (void *)(phys_bytes)base, size);
	if (v == MAP_FAILED)
		panic("hda: unable to map the registers");
	k->regs = v;
	k->regs_size = size;
	pci_attr_w16(devind, PCI_CR, pci_attr_r16(devind, PCI_CR) |
	    PCI_CR_MEM_EN | PCI_CR_MAST_EN);
	controller_snoop(k);

	gcap = rd16(k, HDA_GCAP);
	if (!(gcap & GCAP_64OK) &&
	    ((u64_t)rings + 2 * RING_BYTES > 0x100000000ULL ||
	    (u64_t)k->sh_phys + sizeof(*k->sh) > 0x100000000ULL))
		printf("hda: memory out of reach of %04x:%04x\n", k->vid,
		    k->did);
	else if ((set = controller_reset(k)) > 0) {
		commands_init(k);
		for (i = 0; i < 15 && hda.nunit < NR_UNITS; i++) {
			if (!(set & 1 << i))
				continue;
			u = &hda.unit[hda.nunit];
			u->k = k;
			u->addr = i;
			u->codec.cmd = command;
			u->codec.arg = u;
			(void)codec_probe(&u->codec);
			if (GCAP_OSS(gcap) == 0)
				u->codec.nout = u->codec.nhdmi = 0;
			if (GCAP_ISS(gcap) == 0)
				u->codec.nin = 0;
			if (u->codec.nout + u->codec.nin + u->codec.nhdmi > 0) {
				hda.nunit++;
				n++;
			}
			/* It may have nothing behind an address. */
			k->dead = 0;
		}
	}
	if (n == 0) {
		controller_leave(k);
		vm_unmap_phys(SELF, v, size);
		free_contig(k->sh, sizeof(*k->sh));
		memset(k, 0, sizeof(*k));
	}
	return n;
}

/* Make the list of targets, and find an input. */
static void find_targets(void)
{
	struct unit *u, *best = NULL;
	struct target *t = hda.target;
	int i, n = 0;

	/* One codec is for the jacks and speakers; it is good if it also
	 * records.
	 */
	for (u = hda.unit; u < &hda.unit[hda.nunit]; u++)
		if (u->codec.nout > 0 && (best == NULL ||
		    (best->codec.nin == 0 && u->codec.nin > 0)))
			best = u;
	if (best != NULL) {
		t->u = best;
		t->hdmi = -1;
		strlcpy(t->name, "analog", sizeof(t->name));
		t++;
	}
	if (best != NULL && best->codec.nin > 0)
		hda.in = best;
	for (u = hda.unit; u < &hda.unit[hda.nunit]; u++) {
		if (hda.in == NULL && u->codec.nin > 0)
			hda.in = u;
		for (i = 0; i < u->codec.nhdmi &&
		    t < &hda.target[NR_TARGETS]; i++, t++) {
			t->u = u;
			t->hdmi = i;
			snprintf(t->name, sizeof(t->name), "hdmi%d", ++n);
		}
	}
	hda.ntarget = t - hda.target;
}

static int hda_probe(void)
{
	struct unit *u;
	struct ctl *k;
	struct codec *c;
	int devind, r, i, n;
	u16_t vid, did;
	phys_bytes p;
	void *v;

	memset(&hda.ctl, 0, sizeof(hda.ctl));
	if ((v = alloc_contig(2 * RING_BYTES, AC_ALIGN4K, &p)) == NULL)
		return ENOMEM;
	hda.play.ring = v;
	hda.play.ring_phys = p;
	hda.play.tag = PLAY_TAG;
	hda.rec.ring = hda.play.ring + RING_BYTES / sizeof(i16_t);
	hda.rec.ring_phys = p + RING_BYTES;
	hda.rec.tag = REC_TAG;

	/* Graphics cards have a controller too, for the sound on HDMI. */
	pci_init();
	for (r = pci_first_dev(&devind, &vid, &did); r > 0 &&
	    hda.nctl < NR_CTLS; r = pci_next_dev(&devind, &vid, &did)) {
		if (pci_attr_r8(devind, PCI_BCR) != 0x04 ||
		    pci_attr_r8(devind, PCI_SCR) != 0x03)
			continue;
		if (controller_open(&hda.ctl[hda.nctl], devind, p) > 0)
			hda.nctl++;
	}
	find_targets();
	if (hda.ntarget == 0 && hda.in == NULL) {
		printf("hda: no sound hardware that can be used\n");
		return ENODEV;
	}

	for (k = hda.ctl; k < &hda.ctl[hda.nctl]; k++) {
		p = k->sh_phys + offsetof(struct shared, pos);
		wr32(k, HDA_DPUBASE, (u32_t)((u64_t)p >> 32));
		wr32(k, HDA_DPLBASE, (u32_t)p | 1);

		k->irq = pci_attr_r8(k->devind, PCI_ILR);
		k->irq_hook = k - hda.ctl;	/* the bit in hda_intr() */
		if (sys_irqsetpolicy(k->irq, 0, &k->irq_hook) != OK ||
		    sys_irqenable(&k->irq_hook) != OK) {
			printf("hda: no IRQ %d, using the clock\n", k->irq);
			k->lost_irq = 1;
		}
	}
	for (u = hda.unit; u < &hda.unit[hda.nunit]; u++) {
		c = &u->codec;
		codec_start(c, 0, REC_TAG, FMT_48K_S16_2);
		printf("hda: %04x:%04x, codec %04x:%04x:", u->k->vid,
		    u->k->did, c->vendor >> 16, c->vendor & 0xffff);
		for (i = n = 0; i < c->nout; i++)
			printf("%s %s", n++ ? "," : "",
			    codec_dev_name(c->out[i].dev));
		for (i = 0; i < c->nin; i++)
			printf("%s %s", n++ ? "," : "",
			    codec_dev_name(c->in[i].dev));
		if (c->nhdmi > 0)
			printf("%s %d HDMI", n++ ? "," : "", c->nhdmi);
		printf("\n");
	}
	if (hda.in != NULL) {
		hda.rec.k = hda.in->k;
		hda.rec.sd = 0;
	}
	if (hda.ntarget > 0) {
		(void)look_around(0);
		use_target(pick_target());
	}
	return OK;
}

static struct chardriver hda_tab = {
	.cdr_open	= hda_open,
	.cdr_close	= hda_close,
	.cdr_read	= hda_read,
	.cdr_write	= hda_write,
	.cdr_ioctl	= hda_ioctl,
	.cdr_cancel	= hda_cancel,
	.cdr_select	= hda_select,
	.cdr_intr	= hda_intr,
	.cdr_alarm	= hda_alarm,
};

static int sef_cb_init_fresh(int UNUSED(type), sef_init_info_t *UNUSED(info))
{
	int r;

	hda.ticks = MAX(sys_hz() / 20, 1);	/* 50 ms */
	if ((r = hda_probe()) != OK)
		return r;
	chardriver_announce();
	return OK;
}

static void sef_cb_signal_handler(int signo)
{
	struct ctl *k;

	if (signo != SIGTERM)
		return;
	/* The hardware must not go on with memory that is no longer ours. */
	stream_stop(&hda.play);
	stream_stop(&hda.rec);
	for (k = hda.ctl; k < &hda.ctl[hda.nctl]; k++)
		controller_leave(k);
	chardriver_terminate();
}

int main(void)
{
	sef_setcb_init_fresh(sef_cb_init_fresh);
	sef_setcb_init_restart(sef_cb_init_fresh);
	sef_setcb_signal_handler(sef_cb_signal_handler);
	sef_startup();

	chardriver_task(&hda_tab);
	return 0;
}
