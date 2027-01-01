#	$NetBSD: Makefile,v 1.13 2015/03/28 07:03:23 matt Exp $

NOLINKLIB=	# defined
NOLINT=		# defined
NOMAN=		# defined
NOPROFILE=	# defined
NOCLANGERROR=	# defined

.include <bsd.own.mk>

# If the platform does not support shared libraries, we need to supply
# *something* for BFD-using programs to link against.  Also provide an
# empty libinstall target so that libbfd.a does not get installed.
.if ${MKPIC} == "no"
MKLINKLIB=	yes
libinstall:	# do nothing
.endif

LIB=		bfd

BFD_MACHINE_ARCH?=	${MACHINE_ARCH:C/armv[4-7]/arm/}

DEFS_MK=${.CURDIR}/arch/${BFD_MACHINE_ARCH}/defs.mk

.if exists(${DEFS_MK})
.include "${DEFS_MK}"

DIST=		${NETBSDSRCDIR}/external/gpl3/binutils/dist

.if defined(__MINIX)
# MINIX: make sure sources are fetched, even when tools not built earlier
GNUHOSTDIST=	${DIST}
.include "${.CURDIR}/../../../../../minix/Makefile.fetchgnu"
.endif # defined(__MINIX)

SHLIB_MAJOR=	14
SHLIB_MINOR=	0

LIBDPLIBS+=	z	${.CURDIR}/../../../../../lib/libz

GCPPFLAGS=	${G_DEFS} ${G_HAVEVECS} ${G_TDEFAULTS}
CPPFLAGS+=	-I${.CURDIR}/arch/${BFD_MACHINE_ARCH} -I${DIST}/include -I. \
		-I${DIST}/bfd ${GCPPFLAGS:M-D*} \
		-DOBJ_MAYBE_ELF_SFRAME -DOBJ_MAYBE_ELF \
		-DBINDIR=\"/usr/bin\" -DLIBDIR=\"/usr/lib\" \
		-DDEBUGDIR=\"${DEBUGDIR}\"

# libsframe is part of libbfd here: all that need it also use libbfd.
GSRCS=		${G_libbfd_la_OBJECTS:libbfd.lo=lib_bfd.lo} \
		${G_libbfd_la_DEPENDENCIES:M*.lo}
SRCS=		${GSRCS:.lo=.c} ${G_libsframe_la_SOURCES}
CPPFLAGS.sframe.c+=	-I${DIST}/libctf	# swap.h

DPSRCS+=	elf32-target.h elf64-target.h targmatch.h
CLEANFILES+=	elf32-target.h elf64-target.h targmatch.h

TEXINFO=	bfd.texi
INFOFLAGS=	-I${DIST}/bfd/doc

.PATH: ${DIST}/bfd ${DIST}/bfd/doc ${DIST}/libsframe

.include <bsd.lib.mk>
.include <bsd.info.mk>

${OBJS} ${SOBJS}: elf32-target.h elf64-target.h
targets.o targets.pico: targmatch.h Makefile
.else
.include <bsd.prog.mk> # do nothing
.endif

targmatch.h: config.bfd targmatch.sed
	${_MKTARGET_CREATE}
	${TOOL_SED} -f ${.ALLSRC:M*.sed} ${.ALLSRC:M*.bfd} >$@

elf32-target.h: elfxx-target.h
	${_MKTARGET_CREATE}
	${TOOL_SED} -e s/NN/32/g < $> > $@

elf64-target.h: elfxx-target.h
	${_MKTARGET_CREATE}
	${TOOL_SED} -e s/NN/64/g < $> > $@

.if defined(__MINIX) && ${USETOOLS} != "yes"
# Trigger the fetch phase, even when not building tools
${SRCS} realdepend realall realinstall: ${fetch_done}
.endif # defined(__MINIX)
