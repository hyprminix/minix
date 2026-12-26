# $NetBSD: Makefile,v 1.37 2026/03/18 23:56:51 christos Exp $

USE_SHLIBDIR=	yes

.include <bsd.own.mk>

USE_FORT?=	yes	# network protocol library

# __MINIX: no remote capture (rpcap), and libpcap's own bpf_filter.c.
WARNS?=		3
SRCDIR=		${.CURDIR}/../dist
.PATH:		${SRCDIR}

LIB=		pcap

MAN3= \
pcap_activate.3pcap \
pcap_breakloop.3pcap \
pcap_can_set_rfmon.3pcap \
pcap_close.3pcap \
pcap_create.3pcap \
pcap_datalink_name_to_val.3pcap \
pcap_datalink_val_to_name.3pcap \
pcap_dump.3pcap \
pcap_dump_close.3pcap \
pcap_dump_file.3pcap \
pcap_dump_flush.3pcap \
pcap_dump_ftell.3pcap \
pcap_file.3pcap \
pcap_fileno.3pcap \
pcap_findalldevs.3pcap \
pcap_freecode.3pcap \
pcap_get_required_select_timeout.3pcap \
pcap_get_selectable_fd.3pcap \
pcap_geterr.3pcap \
pcap_init.3pcap \
pcap_inject.3pcap \
pcap_is_swapped.3pcap \
pcap_lib_version.3pcap \
pcap_lookupdev.3pcap \
pcap_lookupnet.3pcap \
pcap_loop.3pcap \
pcap_major_version.3pcap \
pcap_next_ex.3pcap \
pcap_offline_filter.3pcap \
pcap_open_live.3pcap \
pcap_set_buffer_size.3pcap \
pcap_set_datalink.3pcap \
pcap_set_promisc.3pcap \
pcap_set_protocol_linux.3pcap \
pcap_set_rfmon.3pcap \
pcap_set_snaplen.3pcap \
pcap_set_timeout.3pcap \
pcap_setdirection.3pcap \
pcap_setfilter.3pcap \
pcap_setnonblock.3pcap \
pcap_snapshot.3pcap \
pcap_stats.3pcap \
pcap_statustostr.3pcap \
pcap_strerror.3pcap \
pcap_tstamp_type_name_to_val.3pcap \
pcap_tstamp_type_val_to_name.3pcap

MAN3IN= \
pcap.3pcap.in \
pcap_compile.3pcap.in \
pcap_datalink.3pcap.in \
pcap_dump_open.3pcap.in \
pcap_get_tstamp_precision.3pcap.in \
pcap_list_datalinks.3pcap.in \
pcap_list_tstamp_types.3pcap.in \
pcap_open_dead.3pcap.in \
pcap_open_offline.3pcap.in \
pcap_set_immediate_mode.3pcap.in \
pcap_set_tstamp_precision.3pcap.in \
pcap_set_tstamp_type.3pcap.in

MANMISCIN= \
pcap-filter.manmisc.in \
pcap-linktype.manmisc.in \
pcap-tstamp.manmisc.in
MANFILEIN= pcap-savefile.manfile.in

MAN=	${MAN3:S/3pcap/3/g} ${MAN3IN:S/3pcap.in/3/g} \
	${MANMISCIN:S/manmisc.in/7/g} ${MANFILEIN:S/manfile.in/5/g}
CLEANFILES+= ${MAN}

MLINKS+=	pcap_datalink_val_to_name.3 pcap_datalink_val_to_description.3
MLINKS+=	pcap_datalink_val_to_name.3 pcap_datalink_val_to_description_or_dlt.3
MLINKS+=	pcap_dump_open.3 pcap_dump_fopen.3
MLINKS+=	pcap_findalldevs.3 pcap_freealldevs.3
MLINKS+=	pcap_geterr.3 pcap_perror.3
MLINKS+=	pcap_inject.3 pcap_sendpacket.3
MLINKS+=	pcap_list_datalinks.3 pcap_free_datalinks.3
MLINKS+=	pcap_list_tstamp_types.3 pcap_free_tstamp_types.3
MLINKS+=	pcap_loop.3 pcap_dispatch.3
MLINKS+=	pcap_major_version.3 pcap_minor_version.3
MLINKS+=	pcap_next_ex.3 pcap_next.3
MLINKS+=	pcap_open_dead.3 pcap_open_dead_with_tstamp_precision.3
MLINKS+=	pcap_open_offline.3 pcap_open_offline_with_tstamp_precision.3
MLINKS+=	pcap_open_offline.3 pcap_fopen_offline.3
MLINKS+=	pcap_open_offline.3 pcap_fopen_offline_with_tstamp_precision.3
MLINKS+=	pcap_tstamp_type_val_to_name.3 pcap_tstamp_type_val_to_description.3
MLINKS+=	pcap_setnonblock.3 pcap_getnonblock.3

__sed: .USE
	@rm -f ${.TARGET}
	${TOOL_SED} -e 's,@MAN_FILE_FORMATS@,5,g' \
	    -e 's,@MAN_MISC_INFO@,7,g' -e 's,@MAN_ADMIN_COMMANDS@,8,g' \
	    -e 's,3PCAP,3,g' < ${.ALLSRC} > ${.TARGET}

.for i in ${MAN3}
${i:S/pcap$//}: ${i} __sed
.endfor

.for i in ${MAN3IN}
${i:S/pcap.in//}: ${i} __sed
.endfor

.for i in ${MANMISCIN}
${i:S/manmisc.in/7/}: ${i} __sed
.endfor

.for i in ${MANFILEIN}
${i:S/manfile.in/5/}: ${i} __sed
.endfor

CPPFLAGS+=	-I${.CURDIR}/../include -I${.OBJDIR} -I${SRCDIR}
CPPFLAGS+=	-DBUILDING_PCAP -Dpcap_EXPORTS -DHAVE_CONFIG_H
CPPFLAGS+=	-DYYBISON
COPTS+=		-fvisibility=hidden
LPREFIX=	pcap_
YPREFIX=	pcap_
YHEADER=	1
LFLAGS+=	--header-file=scanner.h --nounput

SRCS=	bpf_dump.c bpf_filter.c bpf_image.c etherent.c fad-getad.c \
	fmtutils.c gencode.c grammar.y nametoaddr.c optimize.c pcap-bpf.c \
	pcap-common.c pcap-new.c pcap-util.c pcap.c savefile.c scanner.l \
	sf-pcap.c sf-pcapng.c

INCS=		pcap/compiler-tests.h pcap/dlt.h pcap/funcattrs.h \
		pcap/namedb.h pcap/pcap-inttypes.h pcap/pcap.h pcap/socket.h
INCSDIR=	/usr/include
INCSYMLINKS+=	../net/bpf.h ${INCSDIR}/pcap/bpf.h
INCSYMLINKS+=	pcap/pcap.h ${INCSDIR}/pcap.h
INCSYMLINKS+=	pcap/namedb.h ${INCSDIR}/pcap-namedb.h

grammar.y: grammar.y.in
	${_MKTARGET_CREATE}
	${TOOL_SED} -e 's/@REENTRANT_PARSER@/%pure-parser/g' < ${.ALLSRC} > ${.TARGET}

scanner.h: scanner.c
gencode.d gencode.o gencode.pico gencode.po gencode.bc: scanner.h grammar.h
grammar.d grammar.o grammar.pico grammar.po grammar.bc: scanner.h
scanner.d scanner.o scanner.pico scanner.po scanner.bc: grammar.h

CLEANFILES+=	scanner.h grammar.y

CWARNFLAGS.clang+=	-Wno-format-extra-args \
			-Wno-unneeded-internal-declaration
COPTS.bpf_image.c+=	-Wno-format-nonliteral
CWARNFLAGS+=		-Wno-cast-qual
# DLT_IEEE802_15_4: the same number in <net/dlt.h>, written differently.
CWARNFLAGS.clang+=	-Wno-macro-redefined

.include <bsd.lib.mk>
