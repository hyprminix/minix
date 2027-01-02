/* Registers and verbs of Intel High Definition Audio (specification 1.0a). */
#ifndef HDAREG_H
#define HDAREG_H

/* Controller registers. */
#define HDA_GCAP	0x00	/* 16: capabilities */
#define  GCAP_64OK	0x0001
#define  GCAP_ISS(x)	(((x) >> 8) & 0xf)
#define  GCAP_OSS(x)	(((x) >> 12) & 0xf)
#define HDA_GCTL	0x08	/* 32 */
#define  GCTL_CRST	0x00000001
#define HDA_WAKEEN	0x0c	/* 16 */
#define HDA_STATESTS	0x0e	/* 16: codecs that are there */
#define HDA_INTCTL	0x20	/* 32 */
#define  INT_GIE	0x80000000U
#define HDA_INTSTS	0x24	/* 32 */
#define HDA_CORBLBASE	0x40
#define HDA_CORBUBASE	0x44
#define HDA_CORBWP	0x48	/* 16 */
#define HDA_CORBRP	0x4a	/* 16 */
#define  CORBRP_RST	0x8000
#define HDA_CORBCTL	0x4c	/* 8 */
#define  CORBCTL_RUN	0x02
#define HDA_CORBSIZE	0x4e	/* 8 */
#define HDA_RIRBLBASE	0x50
#define HDA_RIRBUBASE	0x54
#define HDA_RIRBWP	0x58	/* 16 */
#define  RIRBWP_RST	0x8000
#define HDA_RINTCNT	0x5a	/* 16 */
#define HDA_RIRBCTL	0x5c	/* 8 */
#define  RIRBCTL_INT	0x01	/* set HDA_RIRBSTS after RINTCNT answers */
#define  RIRBCTL_RUN	0x02
#define HDA_RIRBSTS	0x5d	/* 8 */
#define HDA_RIRBSIZE	0x5e	/* 8 */
#define HDA_IC		0x60	/* 32: immediate command */
#define HDA_IR		0x64	/* 32: its answer */
#define HDA_ICS		0x68	/* 16 */
#define  ICS_ICB	0x0001	/* busy */
#define  ICS_IRV	0x0002	/* answer is there */
#define HDA_DPLBASE	0x70
#define HDA_DPUBASE	0x74

/* Stream descriptors. */
#define HDA_SD(n)	(0x80 + (n) * 0x20)
#define SD_CTL		0x00	/* 24, with SD_STS in the top byte */
#define  SDCTL_SRST	0x00000001
#define  SDCTL_RUN	0x00000002
#define  SDCTL_IOCE	0x00000004
#define  SDCTL_STRM(t)	((uint32_t)(t) << 20)
#define SD_STS		0x03	/* 8 */
#define  SDSTS_ALL	0x1c	/* BCIS, FIFOE, DESE: write 1 to clear */
#define SD_LPIB		0x04	/* 32: position in the buffer */
#define SD_CBL		0x08	/* 32: length of the buffer */
#define SD_LVI		0x0c	/* 16: last entry of the list */
#define SD_FMT		0x12	/* 16 */
#define  FMT_48K_S16_2	0x0011	/* 48000 Hz, 16 bits, 2 channels */
#define SD_BDPL		0x18
#define SD_BDPU		0x1c

/* PCI configuration of some chipsets: let DMA see the caches. */
#define PCI_TCSEL	0x44	/* Intel: traffic class 0 */
#define VID_ATI		0x1002
#define VID_AMD		0x1022
#define VID_NVIDIA	0x10de
#define VID_INTEL	0x8086
#define PCI_ATI_MISC2	0x42	/* AMD: snoop */
#define PCI_INTEL_DEVC	0x78	/* Intel PCH: bit 11, no snoop */
#define PCI_NV_TRANSREG	0x4e	/* NVIDIA: snoop */

/* Verbs with 8 bits of data, and the two with 16. */
#define V_GET_PARAM		0xf00
#define V_GET_CONN_LIST		0xf02
#define V_SET_CONN_SEL		0x701
#define V_SET_POWER		0x705
#define V_SET_STREAM		0x706
#define V_SET_PINCTL		0x707
#define V_GET_PINSENSE		0xf09
#define V_SET_EAPD		0x70c
#define V_GET_DEFCFG		0xf1c
#define V_SET_DIGITAL		0x70d
#define  DIGITAL_ON		0x01
#define V4_SET_FORMAT		0x2
#define V4_SET_AMP		0x3
#define VERB(v, d)	((uint32_t)(v) << 8 | ((d) & 0xff))
#define VERB4(v, d)	((uint32_t)(v) << 16 | ((d) & 0xffff))

/* Verbs of HDMI and DisplayPort outputs. */
#define V_SET_CHAN_COUNT	0x72d	/* less one */
#define V_SET_DIP_INDEX		0x730	/* info frame: which byte next */
#define V_SET_DIP_DATA		0x731
#define V_SET_DIP_XMIT		0x732
#define  DIP_XMIT_OFF		0x00
#define  DIP_XMIT_ON		0xc0	/* with every frame */
#define V_SET_ASP_MAP		0x734	/* channel << 4 | slot */
#define V_GET_DIP_SIZE		0xf2e
#define  DIP_SIZE_ELD		0x08
#define V_GET_ELD		0xf2f	/* a byte, valid if bit 31 is set */
#define  ELD_VALID		0x80000000U
/* AMD has its own ways. */
#define V_ATI_SET_CA		0x771	/* which speakers */
#define V_ATI_SET_SINK_INDEX	0x780
#define  ATI_SINK_NAME_LEN	2
#define  ATI_SINK_NAME		5
#define V_ATI_GET_SPEAKERS	0xf70
#define V_ATI_GET_SINK		0xf81

/* Parameters. */
#define P_VENDOR		0x00
#define P_NODES			0x04
#define P_FG_TYPE		0x05
#define  FG_AUDIO		0x01
#define P_WCAPS			0x09
#define P_PINCAP		0x0c
#define P_AMPIN			0x0d
#define P_CONNLEN		0x0e
#define P_AMPOUT		0x12

#define W_TYPE(c)	(((c) >> 20) & 0xf)
#define  WT_DAC		0
#define  WT_ADC		1
#define  WT_MIXER	2
#define  WT_SELECTOR	3
#define  WT_PIN		4
#define WC_AMPIN	0x002
#define WC_AMPOUT	0x004
#define WC_AMPOVR	0x008
#define WC_CONN		0x100
#define WC_DIGITAL	0x200
#define WC_POWER	0x400

#define AMP_OFFSET(c)	((c) & 0x7f)		/* the step of 0 dB */
#define AMP_STEPS(c)	(((c) >> 8) & 0x7f)
#define AMP_MUTE(c)	((c) >> 31)
#define AMP_SET_OUT	0x8000
#define AMP_SET_IN	0x4000
#define AMP_SET_LR	0x3000
#define AMP_SET_IDX(i)	(((i) & 0xf) << 8)
#define AMP_SET_MUTE	0x80

#define PC_DETECT	0x00000004
#define PC_HP		0x00000008
#define PC_OUT		0x00000010
#define PC_IN		0x00000020
#define PC_VREF_50	0x00000200
#define PC_VREF_80	0x00001000
#define PC_HDMI		0x00000080
#define PC_EAPD		0x00010000
#define PC_DP		0x01000000

#define PINCTL_HP	0x80
#define PINCTL_OUT	0x40
#define PINCTL_IN	0x20
#define PINCTL_VREF_50	0x01
#define PINCTL_VREF_80	0x04

#define DC_PORT(c)	((c) >> 30)
#define  PORT_NONE	1
#define  PORT_FIXED	2
#define DC_DEV(c)	(((c) >> 20) & 0xf)
#define  DEV_LINE_OUT	0x0
#define  DEV_SPEAKER	0x1
#define  DEV_HP		0x2
#define  DEV_LINE_IN	0x8
#define  DEV_AUX	0x9
#define  DEV_MIC	0xa
#define DC_NODETECT(c)	(((c) >> 8) & 1)
#define DC_ASSOC(c)	(((c) >> 4) & 0xf)
#define DC_SEQ(c)	((c) & 0xf)

#endif
