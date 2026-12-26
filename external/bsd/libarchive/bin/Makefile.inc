# $NetBSD: Makefile.inc,v 1.7 2024/11/02 22:02:39 christos Exp $

.include "../Makefile.inc"

BINDIR=		/bin

.if (${MKDYNAMICROOT} == "no")
LDSTATIC?=	-static
.endif

# __MINIX: libarchive is built without libcrypto, expat, zstd, and threads.
DPADD+=	${LIBARCHIVE_FE} ${LIBARCHIVE} ${LIBBZ2} ${LIBLZMA} ${LIBZ}
LDADD+=	-L${LIBARCHIVE_FE_DIR} -larchive_fe -larchive -lbz2 -llzma -lz

CPPFLAGS+=	-I${LIBARCHIVEDIR}/libarchive_fe
