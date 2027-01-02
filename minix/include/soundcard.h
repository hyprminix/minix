/*
 * <sys/soundcard.h> - the Open Sound System (OSS) interface of /dev/audio
 * (also /dev/dsp) and /dev/mixer, as far as MINIX has it.
 *
 * Every program that opens /dev/audio has the device for itself: the driver
 * mixes what they play and converts sample rates and formats.  Samples are
 * interleaved, left first.
 */
#ifndef _SOUNDCARD_H_
#define _SOUNDCARD_H_

#include <sys/types.h>
#include <sys/ioccom.h>

#define SOUND_VERSION		0x040000
#define OSS_VERSION		SOUND_VERSION

/* ---- /dev/audio ---------------------------------------------------- */

#define SNDCTL_DSP_HALT		_IO('P', 0)	/* stop, forget the rest */
#define SNDCTL_DSP_RESET	SNDCTL_DSP_HALT
#define SNDCTL_DSP_SYNC		_IO('P', 1)	/* wait until all is played */
#define SNDCTL_DSP_SPEED	_IOWR('P', 2, int)	/* samples a second */
#define SNDCTL_DSP_STEREO	_IOWR('P', 3, int)	/* 0 or 1 */
#define SNDCTL_DSP_GETBLKSIZE	_IOWR('P', 4, int)	/* fragment size */
#define SNDCTL_DSP_SETFMT	_IOWR('P', 5, int)	/* AFMT_... */
#define SNDCTL_DSP_SAMPLESIZE	SNDCTL_DSP_SETFMT
#define SNDCTL_DSP_CHANNELS	_IOWR('P', 6, int)
#define SNDCTL_DSP_POST		_IO('P', 8)	/* a pause comes: start */
#define SNDCTL_DSP_SETFRAGMENT	_IOWR('P', 10, int) /* count << 16 | log2 */
#define SNDCTL_DSP_GETFMTS	_IOR('P', 11, int)	/* set of AFMT_... */
#define SNDCTL_DSP_GETOSPACE	_IOR('P', 12, audio_buf_info)
#define SNDCTL_DSP_GETISPACE	_IOR('P', 13, audio_buf_info)
#define SNDCTL_DSP_NONBLOCK	_IO('P', 14)
#define SNDCTL_DSP_GETCAPS	_IOR('P', 15, int)	/* set of DSP_CAP_... */
#define SNDCTL_DSP_GETTRIGGER	_IOR('P', 16, int)
#define SNDCTL_DSP_SETTRIGGER	_IOW('P', 16, int)	/* PCM_ENABLE_... */
#define SNDCTL_DSP_GETIPTR	_IOR('P', 17, count_info)
#define SNDCTL_DSP_GETOPTR	_IOR('P', 18, count_info)
#define SNDCTL_DSP_SETDUPLEX	_IO('P', 22)
#define SNDCTL_DSP_GETODELAY	_IOR('P', 23, int)  /* bytes not heard yet */
#define SNDCTL_DSP_GETPLAYVOL	_IOR('P', 24, int)  /* of this program */
#define SNDCTL_DSP_SETPLAYVOL	_IOWR('P', 24, int)
#define SNDCTL_DSP_GETERROR	_IOR('P', 25, audio_errinfo)
#define SNDCTL_DSP_GETRECVOL	_IOR('P', 30, int)
#define SNDCTL_DSP_SETRECVOL	_IOWR('P', 30, int)
#define SNDCTL_DSP_HALT_INPUT	_IO('P', 33)
#define SNDCTL_DSP_HALT_OUTPUT	_IO('P', 34)
#define SNDCTL_DSP_LOW_WATER	_IOW('P', 34, int)  /* for select and poll */
#define SNDCTL_DSP_CURRENT_IPTR	_IOR('P', 35, oss_count_t)
#define SNDCTL_DSP_CURRENT_OPTR	_IOR('P', 36, oss_count_t)
#define OSS_GETVERSION		_IOR('M', 118, int)

/* Where the sound goes, for all programs; also on /dev/mixer.  A target is a
 * number in the list of names, in which the first word is a short name.  0 is
 * "auto": the driver chooses; mixer_info.handle tells what it has chosen.
 */
#define SNDCTL_DSP_GET_PLAYTGT_NAMES _IOR('P', 39, oss_mixer_enuminfo)
#define SNDCTL_DSP_GET_PLAYTGT	_IOR('P', 40, int)
#define SNDCTL_DSP_SET_PLAYTGT	_IOW('P', 40, int)

/* Sample formats. */
#define AFMT_QUERY		0x00000000	/* only tell the present one */
#define AFMT_MU_LAW		0x00000001
#define AFMT_A_LAW		0x00000002
#define AFMT_IMA_ADPCM		0x00000004
#define AFMT_U8			0x00000008
#define AFMT_S16_LE		0x00000010
#define AFMT_S16_BE		0x00000020
#define AFMT_S8			0x00000040
#define AFMT_U16_LE		0x00000080
#define AFMT_U16_BE		0x00000100
#define AFMT_MPEG		0x00000200
#define AFMT_AC3		0x00000400
#define AFMT_S32_LE		0x00001000
#define AFMT_S32_BE		0x00002000
#define AFMT_FLOAT		0x00004000	/* float of the machine, +-1 */
#define AFMT_S24_LE		0x00008000	/* low 24 of 32 bits */
#define AFMT_S24_BE		0x00010000
#if defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
#define AFMT_S16_NE		AFMT_S16_BE
#define AFMT_S24_NE		AFMT_S24_BE
#define AFMT_S32_NE		AFMT_S32_BE
#else
#define AFMT_S16_NE		AFMT_S16_LE
#define AFMT_S24_NE		AFMT_S24_LE
#define AFMT_S32_NE		AFMT_S32_LE
#endif

#define DSP_CAP_REVISION	0x000000ff
#define DSP_CAP_DUPLEX		0x00000100	/* play and record at once */
#define DSP_CAP_REALTIME	0x00000200	/* GETODELAY is exact */
#define DSP_CAP_BATCH		0x00000400
#define DSP_CAP_COPROC		0x00000800
#define DSP_CAP_TRIGGER		0x00001000
#define DSP_CAP_MMAP		0x00002000	/* not here */
#define DSP_CAP_MULTI		0x00004000	/* several programs */
#define DSP_CAP_INPUT		0x00010000
#define DSP_CAP_OUTPUT		0x00020000
#define PCM_CAP_DUPLEX		DSP_CAP_DUPLEX
#define PCM_CAP_REALTIME	DSP_CAP_REALTIME
#define PCM_CAP_TRIGGER		DSP_CAP_TRIGGER
#define PCM_CAP_MMAP		DSP_CAP_MMAP
#define PCM_CAP_MULTI		DSP_CAP_MULTI
#define PCM_CAP_INPUT		DSP_CAP_INPUT
#define PCM_CAP_OUTPUT		DSP_CAP_OUTPUT

#define PCM_ENABLE_INPUT	0x01
#define PCM_ENABLE_OUTPUT	0x02

typedef struct audio_buf_info {
	int fragments;		/* whole fragments without waiting */
	int fragstotal;
	int fragsize;
	int bytes;		/* bytes without waiting */
} audio_buf_info;

typedef struct count_info {
	int bytes;		/* played or recorded since the start */
	int blocks;		/* fragments since the last call */
	int ptr;		/* position in the buffer */
} count_info;

typedef struct {
	long long samples;	/* played or recorded since the start */
	int fifo_samples;	/* and those still on the way */
	int filler[32];
} oss_count_t;

#define OSS_ENUM_MAXVALUE	255
#define OSS_ENUM_STRINGSIZE	3000
typedef struct oss_mixer_enuminfo {
	int dev;
	int ctrl;
	int nvalues;
	int version;
	short strindex[OSS_ENUM_MAXVALUE];	/* where in strings */
	char strings[OSS_ENUM_STRINGSIZE];
} oss_mixer_enuminfo;

typedef struct audio_errinfo {	/* since the last call */
	int play_underruns;
	int rec_overruns;
	unsigned int play_ptradjust;
	unsigned int rec_ptradjust;
	int play_errorcount;
	int rec_errorcount;
	int play_lasterror;
	int rec_lasterror;
	long play_errorparm;
	long rec_errorparm;
	int filler[16];
} audio_errinfo;

/* ---- /dev/mixer (and /dev/audio) ----------------------------------- */

#define SOUND_MIXER_NRDEVICES	25
#define SOUND_MIXER_VOLUME	0	/* what everybody hears */
#define SOUND_MIXER_BASS	1
#define SOUND_MIXER_TREBLE	2
#define SOUND_MIXER_SYNTH	3
#define SOUND_MIXER_PCM		4
#define SOUND_MIXER_SPEAKER	5
#define SOUND_MIXER_LINE	6
#define SOUND_MIXER_MIC		7
#define SOUND_MIXER_CD		8
#define SOUND_MIXER_IMIX	9
#define SOUND_MIXER_ALTPCM	10
#define SOUND_MIXER_RECLEV	11	/* recording */
#define SOUND_MIXER_IGAIN	12
#define SOUND_MIXER_OGAIN	13
#define SOUND_MIXER_NONE	31
#define SOUND_MIXER_MUTE	28	/* a set of the above that are off */
#define SOUND_MIXER_CAPS	0xfc
#define SOUND_MIXER_STEREODEVS	0xfb
#define SOUND_MIXER_RECMASK	0xfd
#define SOUND_MIXER_DEVMASK	0xfe
#define SOUND_MIXER_RECSRC	0xff

#define SOUND_MASK_VOLUME	(1 << SOUND_MIXER_VOLUME)
#define SOUND_MASK_PCM		(1 << SOUND_MIXER_PCM)
#define SOUND_MASK_LINE		(1 << SOUND_MIXER_LINE)
#define SOUND_MASK_MIC		(1 << SOUND_MIXER_MIC)
#define SOUND_MASK_RECLEV	(1 << SOUND_MIXER_RECLEV)

/* Volumes are 0 to 100, left | right << 8. */
#define MIXER_READ(dev)		_IOR('M', dev, int)
#define MIXER_WRITE(dev)	_IOWR('M', dev, int)
#define SOUND_MIXER_READ_VOLUME		MIXER_READ(SOUND_MIXER_VOLUME)
#define SOUND_MIXER_READ_PCM		MIXER_READ(SOUND_MIXER_PCM)
#define SOUND_MIXER_READ_RECLEV		MIXER_READ(SOUND_MIXER_RECLEV)
#define SOUND_MIXER_READ_MUTE		MIXER_READ(SOUND_MIXER_MUTE)
#define SOUND_MIXER_READ_RECSRC		MIXER_READ(SOUND_MIXER_RECSRC)
#define SOUND_MIXER_READ_DEVMASK	MIXER_READ(SOUND_MIXER_DEVMASK)
#define SOUND_MIXER_READ_RECMASK	MIXER_READ(SOUND_MIXER_RECMASK)
#define SOUND_MIXER_READ_STEREODEVS	MIXER_READ(SOUND_MIXER_STEREODEVS)
#define SOUND_MIXER_READ_CAPS		MIXER_READ(SOUND_MIXER_CAPS)
#define SOUND_MIXER_WRITE_VOLUME	MIXER_WRITE(SOUND_MIXER_VOLUME)
#define SOUND_MIXER_WRITE_PCM		MIXER_WRITE(SOUND_MIXER_PCM)
#define SOUND_MIXER_WRITE_RECLEV	MIXER_WRITE(SOUND_MIXER_RECLEV)
#define SOUND_MIXER_WRITE_MUTE		MIXER_WRITE(SOUND_MIXER_MUTE)
#define SOUND_MIXER_WRITE_RECSRC	MIXER_WRITE(SOUND_MIXER_RECSRC)

typedef struct mixer_info {
	char id[16];
	char name[32];
	int modify_counter;	/* grows with every change */
	int card_number;
	int port_number;
	char handle[32];	/* the target in use */
} mixer_info;
#define SOUND_MIXER_INFO	_IOR('M', 101, mixer_info)

#define SOUND_DEVICE_LABELS { "Vol  ", "Bass ", "Trebl", "Synth", "Pcm  ", \
	"Spkr ", "Line ", "Mic  ", "CD   ", "Mix  ", "Pcm2 ", "Rec  ", \
	"IGain", "OGain", "Line1", "Line2", "Line3", "Digital1", "Digital2", \
	"Digital3", "PhoneIn", "PhoneOut", "Video", "Radio", "Monitor" }
#define SOUND_DEVICE_NAMES { "vol", "bass", "treble", "synth", "pcm", \
	"speaker", "line", "mic", "cd", "mix", "pcm2", "rec", \
	"igain", "ogain", "line1", "line2", "line3", "dig1", "dig2", \
	"dig3", "phin", "phout", "video", "radio", "monitor" }

#endif /* _SOUNDCARD_H_ */
