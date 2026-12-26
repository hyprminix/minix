# $NetBSD: Makefile,v 1.2 2011/08/18 11:29:27 christos Exp $

# __MINIX: this is the unzip of libarchive, which comes from the one of NetBSD
# and FreeBSD, and which does not extract links to outside the directory.
.include "${.CURDIR}/../../external/bsd/libarchive/Makefile.inc"

PROG=	unzip
SRCS=	bsdunzip.c cmdline.c

.PATH:	${LIBARCHIVEDIR}/unzip ${LIBARCHIVEDIR}/libarchive_fe

DPADD+=		${LIBARCHIVE_FE} ${LIBARCHIVE} ${LIBZ} ${LIBBZ2} ${LIBLZMA}
LDADD+=		-L${LIBARCHIVE_FE_DIR} -larchive_fe -larchive -lz -lbz2 -llzma

CPPFLAGS+=	-I${LIBARCHIVEDIR}/libarchive_fe

COPTS.bsdunzip.c+=	-Wno-format-nonliteral
CWARNFLAGS.clang+=	-Wno-missing-noreturn

CLEANFILES+=	unzip.1

unzip.1: ${LIBARCHIVEDIR}/unzip/bsdunzip.1
	${TOOL_SED} -e 's/BSDUNZIP/UNZIP/g' -e 's/bsdunzip/unzip/g' \
	    ${LIBARCHIVEDIR}/unzip/bsdunzip.1 > $@

.include <bsd.prog.mk>
