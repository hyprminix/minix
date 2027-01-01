#	$NetBSD: Makefile,v 1.6 2013/08/05 00:08:58 matt Exp $

.include <bsd.own.mk>

TOP=		${NETBSDSRCDIR}/external/gpl3/binutils

.include "${.CURDIR}/../common/Makefile.inc"
.include "${.CURDIR}/arch/${BINUTILS_MACHINE_ARCH}/defs.mk"

TEXINFO=	binutils.texi
INFOFLAGS=	-I${DIST}/binutils/doc -I${DIST}/libiberty -I.

.PATH: ${DIST} ${DIST}/binutils/doc

${TEXINFO}: bfdver.texi

bfdver.texi: ${.CURDIR}/arch/${BINUTILS_MACHINE_ARCH}/defs.mk
	${_MKTARGET_CREATE}
	rm -f ${.TARGET}
	(echo "@set VERSION ${G_VERSION}"; \
	echo "@set VERSION_PACKAGE (MINIX)"; \
	echo "@set BUGURL @uref{https://github.com/hyprminix/minix/issues}" \
	) > ${.TARGET}

CLEANFILES+=	bfdver.texi

.include <bsd.info.mk>
